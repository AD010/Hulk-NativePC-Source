param(
  [Parameter(Mandatory=$true)][string]$Workspace,
  [Parameter(Mandatory=$true)][string]$Scratch
)
$ErrorActionPreference = 'Stop'
$report = Join-Path $Scratch 'report'
New-Item -ItemType Directory -Force -Path $report | Out-Null
$status = [ordered]@{ source_sha=$env:GITHUB_SHA; software_vulkan='not_run'; game='not_run'; frames=0; visual_acceptance=$false; note='No hardware performance or HDR acceptance' }
$game = $null
$oldCapture=$env:HULK_QA_CAPTURE_DIR
$oldDriver = $env:VK_DRIVER_FILES
$oldIcd = $env:VK_ICD_FILENAMES
$oldPath = $env:PATH
try {
  # Official Google test distribution, exact version; do not execute Chrome.
  $version = '131.0.6778.85'
  $archive = Join-Path $Scratch 'chrome-win64.zip'
  $chrome = Join-Path $Scratch 'chrome'
  Invoke-WebRequest -Uri "https://storage.googleapis.com/chrome-for-testing-public/$version/win64/chrome-win64.zip" -OutFile $archive
  Expand-Archive -LiteralPath $archive -DestinationPath $chrome -Force
  $status['driver_archive_sha256'] = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash
  Remove-Item -LiteralPath $archive -Force
  $driver = Join-Path $chrome 'chrome-win64'
  foreach ($file in @('vulkan-1.dll','vk_swiftshader.dll','vk_swiftshader_icd.json')) {
    if (-not (Test-Path -LiteralPath (Join-Path $driver $file) -PathType Leaf)) { throw "Missing test Vulkan component: $file" }
  }
  $env:VK_DRIVER_FILES = Join-Path $driver 'vk_swiftshader_icd.json'
  $env:VK_ICD_FILENAMES = $env:VK_DRIVER_FILES
  $env:PATH = "$driver;$oldPath"
  $build = Join-Path $Workspace 'native_port/out/build/win-amd64-release'
  & cmake --build $build --target hulk_cloud_vulkan_probe *> (Join-Path $report 'probe-build.log')
  if ($LASTEXITCODE -ne 0) { $status.software_vulkan='probe_compile_failed'; throw 'Cloud probe compile failed' }
  $probe = Join-Path $Scratch 'probe'
  New-Item -ItemType Directory -Force -Path $probe | Out-Null
  Copy-Item -LiteralPath (Join-Path $build 'hulk_cloud_vulkan_probe.exe') -Destination $probe
  Copy-Item -LiteralPath (Join-Path $driver 'vulkan-1.dll') -Destination $probe
  $proc=Start-Process -FilePath (Join-Path $probe 'hulk_cloud_vulkan_probe.exe') -WorkingDirectory $probe -RedirectStandardOutput (Join-Path $report 'probe.stdout.txt') -RedirectStandardError (Join-Path $report 'probe.stderr.txt') -PassThru
  if (-not $proc.WaitForExit(90000)) { Stop-Process -Id $proc.Id -Force; $status.software_vulkan='timeout'; throw 'Cloud probe timed out' }
  $status['probe_exit_code']=$proc.ExitCode
  $status.software_vulkan=if($proc.ExitCode -eq 0){'clear_present_returned_success'}else{'failed'}
  if ($proc.ExitCode -ne 0) { throw 'Software Vulkan probe did not pass' }
  $dataZip = Join-Path $Scratch 'Hulk-USA-GameData.zip'
  $data=Join-Path $Scratch 'data'
  if (Test-Path -LiteralPath $data -PathType Container) {
    $status.game='using_prepared_original_input'
  } elseif (Test-Path -LiteralPath $dataZip) {
    Expand-Archive -LiteralPath $dataZip -DestinationPath $data -Force
  } elseif (Test-Path -LiteralPath (Join-Path $Scratch 'private-drive-source.json')) {
    $status.game='preparing_existing_drive_input'
    # This runs only after the actual software Vulkan probe passed, and
    # after packaging the candidate game ZIP. No game bytes leave QA.
    & (Join-Path $Workspace 'ci/prepare_hulk_cloud_drive_input.ps1') -Scratch $Scratch
  } else { $status.game='blocked_missing_full_game_data'; return }
  $xex=@(Get-ChildItem -LiteralPath $data -Filter default.xex -File -Recurse)
  if ($xex.Count -ne 1) { throw 'Expected one original game root in private input ZIP' }
  if ((Get-FileHash -LiteralPath $xex[0].FullName -Algorithm SHA256).Hash -ne $env:HULK_PINNED_XEX_SHA256) { throw 'Private game input XEX mismatch' }
  $shortSha=$env:GITHUB_SHA.Substring(0,12)
  $release=Join-Path $Workspace "artifacts/Hulk-NativePC-Vulkan-PresentFix-$shortSha.zip"
  $stage=Join-Path $Scratch 'game'
  Expand-Archive -LiteralPath $release -DestinationPath $stage -Force
  Copy-Item -LiteralPath (Join-Path $driver 'vulkan-1.dll') -Destination $stage
  $config=Join-Path $stage 'incredible_hulk.toml'
  $root=$xex[0].Directory.FullName
  $originalConfig=Join-Path $Scratch 'original-game-config.toml'
  Copy-Item -LiteralPath $config -Destination $originalConfig
  # Desktop capture is supplementary. Hosted Windows may expose no
  # interactive desktop; that must not prevent the real GPU readback.
  $desktopCapture=$false
  try {
    Add-Type -AssemblyName System.Drawing
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class HulkCloudWindow {
  [StructLayout(LayoutKind.Sequential)] public struct RECT {public int Left,Top,Right,Bottom;}
  [StructLayout(LayoutKind.Sequential)] public struct POINT {public int X,Y;}
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h,out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h,ref POINT p);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
}
'@
    $desktopCapture=$true
  } catch {
    $status['desktop_capture_error']=$_.Exception.Message
  }
  $status['cases']=[ordered]@{}
  $status.game='cases_started_no_visual_acceptance'
  foreach($case in @(@{id='source-aspect';width=640;height=360},@{id='native-16x10';width=640;height=400})) {
    $caseReport=Join-Path $report $case.id
    New-Item -ItemType Directory -Force -Path $caseReport | Out-Null
    $caseResult=[ordered]@{width=$case.width;height=$case.height;state='not_started';desktop_frames=0;resolved_eor_frames=0}
    $status.cases[$case.id]=$caseResult
    $game=$null
    $logsIsolated=$false
    try {
      # The stage is a disposable extraction of the release, not owner data.
      # Remove prior-run logs before launching so a failed second case cannot
      # inherit evidence from the first. Abort on failure to isolate logs.
      Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse |
        ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force -ErrorAction Stop }
      # Do not let the second launch inherit the first crash report.
      foreach($name in @('crash-report.txt','crash-report.dmp')) {
        $oldReport=Join-Path $stage $name
        if(Test-Path -LiteralPath $oldReport) {Remove-Item -LiteralPath $oldReport -Force}
      }
      $logsIsolated=$true
      # Generate from the pristine shipped TOML each time. Validate the
      # actual parsed values, including CRLF checkout and arbitrary paths.
      & python (Join-Path $Workspace 'ci/configure_hulk_cloud_case.py') $originalConfig $config $root $case.width $case.height
      if($LASTEXITCODE -ne 0){throw 'Cloud case configuration rejected'}
      # Save evidence separately; never overwrite prior run's images/logs.
      $env:HULK_QA_CAPTURE_DIR=$caseReport
      $caseStarted=Get-Date
      $game=Start-Process -FilePath (Join-Path $stage 'incredible_hulk.exe') -WorkingDirectory $stage -RedirectStandardOutput (Join-Path $caseReport 'game.stdout.txt') -RedirectStandardError (Join-Path $caseReport 'game.stderr.txt') -PassThru
      $env:HULK_QA_CAPTURE_DIR=$oldCapture
      $caseResult.state='started'
      for($i=0;$i -lt 12;$i++) {
    Start-Sleep -Seconds 10
    $game.Refresh()
    if ($game.HasExited) {
      $game.WaitForExit()
      $caseResult.state='process_exited'
      $caseResult['exit_code']=$game.ExitCode
      break
    }
    if (-not $desktopCapture) { continue }
    try {
    $hwnd=$game.MainWindowHandle
    if ($hwnd -eq [IntPtr]::Zero -or [HulkCloudWindow]::GetForegroundWindow() -ne $hwnd) { continue }
    $rect=New-Object HulkCloudWindow+RECT
    $point=New-Object HulkCloudWindow+POINT
    if (-not [HulkCloudWindow]::GetClientRect($hwnd,[ref]$rect) -or -not [HulkCloudWindow]::ClientToScreen($hwnd,[ref]$point)) { continue }
    $width=$rect.Right-$rect.Left; $height=$rect.Bottom-$rect.Top
    if ($width -le 0 -or $height -le 0 -or $width -gt 4096 -or $height -gt 4096) { continue }
    $bitmap=[Drawing.Bitmap]::new($width,$height)
    $graphics=[Drawing.Graphics]::FromImage($bitmap)
    try {
      $graphics.CopyFromScreen($point.X,$point.Y,0,0,$bitmap.Size)
      if ([HulkCloudWindow]::GetForegroundWindow() -eq $hwnd) {
        $bitmap.Save((Join-Path $caseReport ("frame-{0:D2}.png" -f $i)),[Drawing.Imaging.ImageFormat]::Png)
        $caseResult.desktop_frames++
      }
    } finally { $graphics.Dispose(); $bitmap.Dispose() }
    } catch {
      $desktopCapture=$false
      $status['desktop_capture_error']=$_.Exception.Message
      # Keep the game alive for the rest of the bounded capture window.
    }
      }
    } catch {
      $caseResult.state='error'
      $caseResult['error']=$_.Exception.Message
    } finally {
      $env:HULK_QA_CAPTURE_DIR=$oldCapture
      if($game -and -not $game.HasExited) {
        Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue
        if(-not $game.WaitForExit(10000)){throw 'Previous cloud game process did not stop'}
      }
      $caseResult.resolved_eor_frames=@(Get-ChildItem -LiteralPath $caseReport -Filter 'eor-source-*.bmp' -File).Count
      if($caseResult.state -eq 'started') {
        $caseResult.state=if($caseResult.resolved_eor_frames -gt 0){'resolved_eor_pixels_pending_review'}elseif($caseResult.desktop_frames -gt 0){'desktop_pixels_pending_review'}else{'no_frames_observed'}
      }
      $status.frames+=$caseResult.desktop_frames
      $caseResult['source_sha']=$env:GITHUB_SHA
      # Report only fixed case labels and numeric process/frame results.
      # Raw game logs, data paths and source assets stay private.
      $exitCode=if($caseResult.Contains('exit_code')){[string]$caseResult.exit_code}else{'not_exited'}
      Write-Host ("[HULK/CLOUD-CASE] {0}: state={1}; exit={2}; native_frames={3}; desktop_frames={4}" -f $case.id,$caseResult.state,$exitCode,$caseResult.resolved_eor_frames,$caseResult.desktop_frames)
      # Preserve the text crash report privately before the next launch
      # overwrites it. Never copy the minidump into the release archive.
      if($logsIsolated) {
        $crash=Join-Path $stage 'crash-report.txt'
        if(Test-Path -LiteralPath $crash -PathType Leaf) {
          Copy-Item -LiteralPath $crash -Destination $caseReport -Force
        }
      }
      if($game -and $caseResult.state -eq 'process_exited') {
        # WER Event 1000 can identify startup exceptions before the game's
        # own filter is installed. Match exact process and start time.
        # Only a bounded module basename and hexadecimal code/offset leave
        # the private runner log; no paths, addresses or game bytes.
        try {
          $events=Get-WinEvent -FilterHashtable @{LogName='Application';Id=1000;StartTime=$caseStarted} -MaxEvents 32 -ErrorAction Stop
          foreach($event in $events) {
            $eventFields=@{}
            foreach($field in ([xml]$event.ToXml()).Event.EventData.Data) {
              if($field.Name){$eventFields[[string]$field.Name]=[string]$field.'#text'}
            }
            $pidText=[string]$eventFields['ProcessId']
            if($pidText -notmatch '^(?:0x[0-9A-Fa-f]+|[0-9]+)
        Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
          Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $caseReport -Force -ErrorAction SilentlyContinue }
      }
    }
  }
  $status.game='cases_finished_pending_review'
} catch {
  $status['error']=$_.Exception.Message
  Write-Host '[HULK/CLOUD-QA] Test incomplete; see private report.'
} finally {
  if($game -and -not $game.HasExited) {
    Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue
    [void]$game.WaitForExit(10000)
  }
  # Count actual files and preserve game logs even after early exit or
  # a desktop-capture error. Do not replace a crash status with success.
  $sourceFrames=@(Get-ChildItem -LiteralPath $report -Filter 'eor-source-*.bmp' -File -Recurse)
  $status['resolved_eor_frames']=$sourceFrames.Count
  if((Test-Path variable:stage) -and (Test-Path -LiteralPath $stage)) {
    Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
      Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $report -Force -ErrorAction SilentlyContinue }
  }
  $env:VK_DRIVER_FILES=$oldDriver; $env:VK_ICD_FILENAMES=$oldIcd; $env:PATH=$oldPath
  if(Test-Path variable:oldCapture) { $env:HULK_QA_CAPTURE_DIR=$oldCapture }
  $status | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $report 'status.json') -Encoding utf8
  Write-Host ("[HULK/CLOUD-QA] Vulkan={0}; game={1}; desktop_frames={2}; resolved_eor_frames={3}; no visual certification" -f $status.software_vulkan,$status.game,$status.frames,$status.resolved_eor_frames)
  # A smoke test selected by the owner must never return a green check
  # when only a clear probe ran, original data was unavailable, or the
  # independent renderer produced no resolved source frame. The finally
  # block writes the private report BEFORE failing the workflow.
  $sourceGate=$status.software_vulkan -eq 'clear_present_returned_success' -and
      $status.game -eq 'cases_finished_pending_review' -and
      $null -ne $status.cases
  if($sourceGate) {
    foreach($id in @('source-aspect','native-16x10')) {
      if(-not $status.cases.Contains($id) -or
         $status.cases[$id].state -ne 'resolved_eor_pixels_pending_review' -or
         $status.cases[$id].resolved_eor_frames -lt 1) {
        $sourceGate=$false;break
      }
    }
  }
  if(-not $sourceGate){throw 'Cloud game smoke test did not capture a native EoR frame in both cases; see private diagnostics. Compiled ZIP is a candidate, not a validated game.'}
}
){continue}
            $eventPid=if($pidText.StartsWith('0x')){[Convert]::ToUInt64($pidText.Substring(2),16)}else{[uint64]$pidText}
            if($eventPid -ne $game.Id -or $eventFields['AppName'] -ne 'incredible_hulk.exe'){continue}
            $module=[string]$eventFields['ModuleName']
            $code=[string]$eventFields['ExceptionCode']
            $offset=[string]$eventFields['FaultingOffset']
            if($module -match '^[A-Za-z0-9_.-]{1,96}
        Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
          Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $caseReport -Force -ErrorAction SilentlyContinue }
      }
    }
  }
  $status.game='cases_finished_pending_review'
} catch {
  $status['error']=$_.Exception.Message
  Write-Host '[HULK/CLOUD-QA] Test incomplete; see private report.'
} finally {
  if($game -and -not $game.HasExited) {
    Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue
    [void]$game.WaitForExit(10000)
  }
  # Count actual files and preserve game logs even after early exit or
  # a desktop-capture error. Do not replace a crash status with success.
  $sourceFrames=@(Get-ChildItem -LiteralPath $report -Filter 'eor-source-*.bmp' -File -Recurse)
  $status['resolved_eor_frames']=$sourceFrames.Count
  if((Test-Path variable:stage) -and (Test-Path -LiteralPath $stage)) {
    Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
      Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $report -Force -ErrorAction SilentlyContinue }
  }
  $env:VK_DRIVER_FILES=$oldDriver; $env:VK_ICD_FILENAMES=$oldIcd; $env:PATH=$oldPath
  if(Test-Path variable:oldCapture) { $env:HULK_QA_CAPTURE_DIR=$oldCapture }
  $status | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $report 'status.json') -Encoding utf8
  Write-Host ("[HULK/CLOUD-QA] Vulkan={0}; game={1}; desktop_frames={2}; resolved_eor_frames={3}; no visual certification" -f $status.software_vulkan,$status.game,$status.frames,$status.resolved_eor_frames)
  # A smoke test selected by the owner must never return a green check
  # when only a clear probe ran, original data was unavailable, or the
  # independent renderer produced no resolved source frame. The finally
  # block writes the private report BEFORE failing the workflow.
  $sourceGate=$status.software_vulkan -eq 'clear_present_returned_success' -and
      $status.game -eq 'cases_finished_pending_review' -and
      $null -ne $status.cases
  if($sourceGate) {
    foreach($id in @('source-aspect','native-16x10')) {
      if(-not $status.cases.Contains($id) -or
         $status.cases[$id].state -ne 'resolved_eor_pixels_pending_review' -or
         $status.cases[$id].resolved_eor_frames -lt 1) {
        $sourceGate=$false;break
      }
    }
  }
  if(-not $sourceGate){throw 'Cloud game smoke test did not capture a native EoR frame in both cases; see private diagnostics. Compiled ZIP is a candidate, not a validated game.'}
}
 -and $code -match '^(?:0x)?[0-9A-Fa-f]{8}
        Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
          Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $caseReport -Force -ErrorAction SilentlyContinue }
      }
    }
  }
  $status.game='cases_finished_pending_review'
} catch {
  $status['error']=$_.Exception.Message
  Write-Host '[HULK/CLOUD-QA] Test incomplete; see private report.'
} finally {
  if($game -and -not $game.HasExited) {
    Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue
    [void]$game.WaitForExit(10000)
  }
  # Count actual files and preserve game logs even after early exit or
  # a desktop-capture error. Do not replace a crash status with success.
  $sourceFrames=@(Get-ChildItem -LiteralPath $report -Filter 'eor-source-*.bmp' -File -Recurse)
  $status['resolved_eor_frames']=$sourceFrames.Count
  if((Test-Path variable:stage) -and (Test-Path -LiteralPath $stage)) {
    Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
      Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $report -Force -ErrorAction SilentlyContinue }
  }
  $env:VK_DRIVER_FILES=$oldDriver; $env:VK_ICD_FILENAMES=$oldIcd; $env:PATH=$oldPath
  if(Test-Path variable:oldCapture) { $env:HULK_QA_CAPTURE_DIR=$oldCapture }
  $status | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $report 'status.json') -Encoding utf8
  Write-Host ("[HULK/CLOUD-QA] Vulkan={0}; game={1}; desktop_frames={2}; resolved_eor_frames={3}; no visual certification" -f $status.software_vulkan,$status.game,$status.frames,$status.resolved_eor_frames)
  # A smoke test selected by the owner must never return a green check
  # when only a clear probe ran, original data was unavailable, or the
  # independent renderer produced no resolved source frame. The finally
  # block writes the private report BEFORE failing the workflow.
  $sourceGate=$status.software_vulkan -eq 'clear_present_returned_success' -and
      $status.game -eq 'cases_finished_pending_review' -and
      $null -ne $status.cases
  if($sourceGate) {
    foreach($id in @('source-aspect','native-16x10')) {
      if(-not $status.cases.Contains($id) -or
         $status.cases[$id].state -ne 'resolved_eor_pixels_pending_review' -or
         $status.cases[$id].resolved_eor_frames -lt 1) {
        $sourceGate=$false;break
      }
    }
  }
  if(-not $sourceGate){throw 'Cloud game smoke test did not capture a native EoR frame in both cases; see private diagnostics. Compiled ZIP is a candidate, not a validated game.'}
}
 -and $offset -match '^(?:0x)?[0-9A-Fa-f]{1,16}
        Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
          Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $caseReport -Force -ErrorAction SilentlyContinue }
      }
    }
  }
  $status.game='cases_finished_pending_review'
} catch {
  $status['error']=$_.Exception.Message
  Write-Host '[HULK/CLOUD-QA] Test incomplete; see private report.'
} finally {
  if($game -and -not $game.HasExited) {
    Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue
    [void]$game.WaitForExit(10000)
  }
  # Count actual files and preserve game logs even after early exit or
  # a desktop-capture error. Do not replace a crash status with success.
  $sourceFrames=@(Get-ChildItem -LiteralPath $report -Filter 'eor-source-*.bmp' -File -Recurse)
  $status['resolved_eor_frames']=$sourceFrames.Count
  if((Test-Path variable:stage) -and (Test-Path -LiteralPath $stage)) {
    Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
      Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $report -Force -ErrorAction SilentlyContinue }
  }
  $env:VK_DRIVER_FILES=$oldDriver; $env:VK_ICD_FILENAMES=$oldIcd; $env:PATH=$oldPath
  if(Test-Path variable:oldCapture) { $env:HULK_QA_CAPTURE_DIR=$oldCapture }
  $status | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $report 'status.json') -Encoding utf8
  Write-Host ("[HULK/CLOUD-QA] Vulkan={0}; game={1}; desktop_frames={2}; resolved_eor_frames={3}; no visual certification" -f $status.software_vulkan,$status.game,$status.frames,$status.resolved_eor_frames)
  # A smoke test selected by the owner must never return a green check
  # when only a clear probe ran, original data was unavailable, or the
  # independent renderer produced no resolved source frame. The finally
  # block writes the private report BEFORE failing the workflow.
  $sourceGate=$status.software_vulkan -eq 'clear_present_returned_success' -and
      $status.game -eq 'cases_finished_pending_review' -and
      $null -ne $status.cases
  if($sourceGate) {
    foreach($id in @('source-aspect','native-16x10')) {
      if(-not $status.cases.Contains($id) -or
         $status.cases[$id].state -ne 'resolved_eor_pixels_pending_review' -or
         $status.cases[$id].resolved_eor_frames -lt 1) {
        $sourceGate=$false;break
      }
    }
  }
  if(-not $sourceGate){throw 'Cloud game smoke test did not capture a native EoR frame in both cases; see private diagnostics. Compiled ZIP is a candidate, not a validated game.'}
}
) {
              $caseResult['fault_module']=$module
              $caseResult['fault_code']=$code
              $caseResult['fault_offset']=$offset
              Write-Host ("[HULK/CLOUD-FAULT] {0}: module={1}; code={2}; offset={3}" -f $case.id,$module,$code,$offset)
            }
            break
          }
        } catch {Write-Host '[HULK/CLOUD-FAULT] Matching Windows crash event unavailable.'}
      }
      # Copy logs before starting a second process. Retain originals in
      # the isolated game directory for any additional diagnostic read.
      if($logsIsolated) {
        Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
          Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $caseReport -Force -ErrorAction SilentlyContinue }
      }
    }
  }
  $status.game='cases_finished_pending_review'
} catch {
  $status['error']=$_.Exception.Message
  Write-Host '[HULK/CLOUD-QA] Test incomplete; see private report.'
} finally {
  if($game -and -not $game.HasExited) {
    Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue
    [void]$game.WaitForExit(10000)
  }
  # Count actual files and preserve game logs even after early exit or
  # a desktop-capture error. Do not replace a crash status with success.
  $sourceFrames=@(Get-ChildItem -LiteralPath $report -Filter 'eor-source-*.bmp' -File -Recurse)
  $status['resolved_eor_frames']=$sourceFrames.Count
  if((Test-Path variable:stage) -and (Test-Path -LiteralPath $stage)) {
    Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
      Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $report -Force -ErrorAction SilentlyContinue }
  }
  $env:VK_DRIVER_FILES=$oldDriver; $env:VK_ICD_FILENAMES=$oldIcd; $env:PATH=$oldPath
  if(Test-Path variable:oldCapture) { $env:HULK_QA_CAPTURE_DIR=$oldCapture }
  $status | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $report 'status.json') -Encoding utf8
  Write-Host ("[HULK/CLOUD-QA] Vulkan={0}; game={1}; desktop_frames={2}; resolved_eor_frames={3}; no visual certification" -f $status.software_vulkan,$status.game,$status.frames,$status.resolved_eor_frames)
  # A smoke test selected by the owner must never return a green check
  # when only a clear probe ran, original data was unavailable, or the
  # independent renderer produced no resolved source frame. The finally
  # block writes the private report BEFORE failing the workflow.
  $sourceGate=$status.software_vulkan -eq 'clear_present_returned_success' -and
      $status.game -eq 'cases_finished_pending_review' -and
      $null -ne $status.cases
  if($sourceGate) {
    foreach($id in @('source-aspect','native-16x10')) {
      if(-not $status.cases.Contains($id) -or
         $status.cases[$id].state -ne 'resolved_eor_pixels_pending_review' -or
         $status.cases[$id].resolved_eor_frames -lt 1) {
        $sourceGate=$false;break
      }
    }
  }
  if(-not $sourceGate){throw 'Cloud game smoke test did not capture a native EoR frame in both cases; see private diagnostics. Compiled ZIP is a candidate, not a validated game.'}
}
