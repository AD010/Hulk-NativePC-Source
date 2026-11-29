param(
  [Parameter(Mandatory=$true)][string]$Workspace,
  [Parameter(Mandatory=$true)][string]$Scratch
)
$ErrorActionPreference = 'Stop'
$report = Join-Path $Scratch 'report'
New-Item -ItemType Directory -Force -Path $report | Out-Null
$status = [ordered]@{ source_sha=$env:GITHUB_SHA; software_vulkan='not_run'; game='not_run'; frames=0; visual_acceptance=$false; note='No hardware performance or HDR acceptance' }
$game = $null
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
  $driver = Join-Path $chrome 'chrome-win64'
  foreach ($file in @('vulkan-1.dll','vk_swiftshader.dll','vk_swiftshader_icd.json')) {
    if (-not (Test-Path -LiteralPath (Join-Path $driver $file) -PathType Leaf)) { throw "Missing test Vulkan component: $file" }
  }
  $status['driver_archive_sha256'] = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash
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
  if (Test-Path -LiteralPath $dataZip) {
    Expand-Archive -LiteralPath $dataZip -DestinationPath $data -Force
  } elseif (Test-Path -LiteralPath (Join-Path $Scratch 'private-drive-source.json')) {
    $status.game='preparing_existing_drive_input'
    # This runs only after the actual software Vulkan probe passed, and
    # after publishing the unchanged game ZIP. No game bytes leave QA.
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
  $root=$xex[0].Directory.FullName.Replace('\','/')
  $toml=Get-Content -LiteralPath $config -Raw
  if ($toml -notmatch '(?m)^game_data_root = ""\s*$') { throw 'Unexpected test config' }
  $toml=$toml -replace '(?m)^game_data_root = ""[ \t]*$', ('game_data_root = "'+$root+'"')
  # Only this isolated copy uses a small software-rendered window.
  $toml=$toml -replace '(?m)^window_width = 0$','window_width = 640' -replace '(?m)^window_height = 0$','window_height = 400' -replace '(?m)^fullscreen = true$','fullscreen = false'
  Set-Content -LiteralPath $config -Value $toml -Encoding utf8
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
  $oldCapture=$env:HULK_QA_CAPTURE_DIR
  $env:HULK_QA_CAPTURE_DIR=$report
  $game=Start-Process -FilePath (Join-Path $stage 'incredible_hulk.exe') -WorkingDirectory $stage -RedirectStandardOutput (Join-Path $report 'game.stdout.txt') -RedirectStandardError (Join-Path $report 'game.stderr.txt') -PassThru
  $env:HULK_QA_CAPTURE_DIR=$oldCapture
  $status.game='started_no_visual_acceptance'
  for($i=0;$i -lt 12;$i++) {
    Start-Sleep -Seconds 10
    $game.Refresh()
    if ($game.HasExited) { $status.game='process_exited'; $status['game_exit_code']=$game.ExitCode; break }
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
        $bitmap.Save((Join-Path $report ("frame-{0:D2}.png" -f $i)),[Drawing.Imaging.ImageFormat]::Png)
        $status.frames++
      }
    } finally { $graphics.Dispose(); $bitmap.Dispose() }
    } catch {
      $desktopCapture=$false
      $status['desktop_capture_error']=$_.Exception.Message
      # Keep the game alive for the rest of the bounded capture window.
    }
  }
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
  $sourceFrames=@(Get-ChildItem -LiteralPath $report -Filter 'eor-source-*.bmp' -File)
  $status['resolved_eor_frames']=$sourceFrames.Count
  if($status.game -eq 'started_no_visual_acceptance') {
    if($sourceFrames.Count -gt 0) { $status.game='resolved_eor_pixels_pending_review' }
    elseif($status.frames -gt 0) { $status.game='desktop_frames_pending_review' }
  }
  if((Test-Path variable:stage) -and (Test-Path -LiteralPath $stage)) {
    Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
      Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $report -Force -ErrorAction SilentlyContinue }
  }
  $env:VK_DRIVER_FILES=$oldDriver; $env:VK_ICD_FILENAMES=$oldIcd; $env:PATH=$oldPath
  if(Test-Path variable:oldCapture) { $env:HULK_QA_CAPTURE_DIR=$oldCapture }
  $status | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $report 'status.json') -Encoding utf8
  Write-Host ("[HULK/CLOUD-QA] Vulkan={0}; game={1}; frames={2}; no visual certification" -f $status.software_vulkan,$status.game,$status.frames)
}
