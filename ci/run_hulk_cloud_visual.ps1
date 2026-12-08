param(
  [Parameter(Mandatory=$true)][string]$Workspace,
  [Parameter(Mandatory=$true)][string]$Scratch,
  [switch]$HostOnly
)
$ErrorActionPreference = 'Stop'
$report = Join-Path $Scratch 'report'
New-Item -ItemType Directory -Force -Path $report | Out-Null
$status = [ordered]@{ source_sha=$env:GITHUB_SHA; software_vulkan='not_run'; game='not_run'; frames=0; visual_acceptance=$false; note='No hardware performance or HDR acceptance' }
$game = $null
$instrumentedStage = $false
$oldCapture=$env:HULK_QA_CAPTURE_DIR
$oldLiveFifo=$env:HULK_EOR_LIVE_FIFO
$signalMigration=$env:HULK_QA_SIGNAL_MIGRATION -eq '1'
$oldDriver = $env:VK_DRIVER_FILES
$oldIcd = $env:VK_ICD_FILENAMES
$oldPath = $env:PATH
# Supplemental offscreen tests do not require or read any original assets.
function Invoke-CloudPixelTest {
  param([string]$Name,[string]$ExpectedAdapter)
  $result=[ordered]@{state='not_run';exit_code=$null;validation_errors=$null}
  $proc=$null
  try {
    $out=Join-Path $report "$Name.stdout.txt"
    $err=Join-Path $report "$Name.stderr.txt"
    $proc=Start-Process -FilePath (Join-Path $probe 'hulk_cloud_vulkan_pixel_test.exe') -ArgumentList '--mixed-targets' -WorkingDirectory $probe -RedirectStandardOutput $out -RedirectStandardError $err -PassThru
    if(-not $proc.WaitForExit(120000)){$result.state='timeout';return $result}
    $result.exit_code=$proc.ExitCode
    $adapter=@(Select-String -LiteralPath $out -Pattern $ExpectedAdapter)
    if($adapter.Count -eq 0){$result.state='adapter_not_verified'}
    elseif($proc.ExitCode -eq 0){$result.state='pixel_readback_passed'}
    else{$result.state='pixel_readback_failed'}
    $result.validation_errors=@(Select-String -LiteralPath $out,$err -Pattern 'Validation Error','SYNC-HAZARD-' -ErrorAction SilentlyContinue).Count
  } catch {$result.state='execution_error';$result['error']=$_.Exception.Message}
  finally {
    if($proc -and -not $proc.HasExited){
      Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
      [void]$proc.WaitForExit(10000)
    }
  }
  return $result
}
# A bounded child process is used for capture/replay only, never the
# uninstrumented acceptance run. Preserve partial traces from a hang.
function Invoke-CloudTraceProcess {
  param([string]$Exe,[string]$Working,[string]$LogDir,[string]$Name,
        [string[]]$Arguments=@(),[int]$Seconds=90,[string]$CaptureDir='', [string]$BudgetFile='')
  $result=[ordered]@{state='not_started';exit_code=$null;trace_bytes=0}
  $proc=$null
  try {
    $params=@{FilePath=$Exe;WorkingDirectory=$Working;RedirectStandardOutput=(Join-Path $LogDir "$Name.stdout.txt");RedirectStandardError=(Join-Path $LogDir "$Name.stderr.txt");PassThru=$true}
    if($Arguments.Count){$params.ArgumentList=$Arguments}
    $proc=Start-Process @params
    $timer=[Diagnostics.Stopwatch]::StartNew()
    while(-not $proc.WaitForExit(500)) {
      if($CaptureDir) {
        $bytes=(@(Get-ChildItem -LiteralPath $CaptureDir -Filter '*.gfxr' -File) | Measure-Object Length -Sum).Sum
        if($bytes -gt 256MB){$result.state='trace_budget_reached';break}
      }
      if($BudgetFile -and (Test-Path -LiteralPath $BudgetFile -PathType Leaf) -and
         (Get-Item -LiteralPath $BudgetFile).Length -gt 32MB){$result.state='output_budget_reached';break}
      if($timer.Elapsed.TotalSeconds -ge $Seconds){$result.state='timeout';break}
    }
    if($proc.HasExited){
      $proc.WaitForExit();$result.exit_code=$proc.ExitCode
      if($result.state -eq 'not_started'){$result.state=if($proc.ExitCode -eq 0){'exited_ok'}else{'exited_error'}}
    }
  }catch{$result.state='execution_error';$result['error']=$_.Exception.Message}
  finally{
    if($proc -and -not $proc.HasExited){Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue;[void]$proc.WaitForExit(10000)}
    if($BudgetFile -and (Test-Path -LiteralPath $BudgetFile -PathType Leaf) -and
       (Get-Item -LiteralPath $BudgetFile).Length -gt 32MB){
      Remove-Item -LiteralPath $BudgetFile -Force
      $result.state='output_budget_exceeded_discarded'
    }
    if($CaptureDir){
      $result.trace_bytes=[long]((@(Get-ChildItem -LiteralPath $CaptureDir -Filter '*.gfxr' -File) | Measure-Object Length -Sum).Sum)
      # The sampling interval is not a hard disk quota. Do not upload an
      # oversized incomplete trace even when a single write crosses the cap.
      if($result.trace_bytes -gt 256MB){
        Get-ChildItem -LiteralPath $CaptureDir -Filter '*.gfxr' -File | Remove-Item -Force
        $result.state='trace_budget_exceeded_discarded'
      }
    }
  }
  return $result
}
function Find-CloudGfxRecon {
  param([string]$Root)
  if(-not $Root -or -not (Test-Path -LiteralPath $Root -PathType Container)){return}
  $manifests=@(Get-ChildItem -LiteralPath $Root -Filter '*gfxreconstruct*.json' -File -Recurse -ErrorAction SilentlyContinue)
  foreach($manifest in $manifests){
    try {
      $layer=(Get-Content -LiteralPath $manifest.FullName -Raw | ConvertFrom-Json).layer
      if($layer.name -ne 'VK_LAYER_LUNARG_gfxreconstruct'){continue}
      $dll=if([IO.Path]::IsPathRooted($layer.library_path)){$layer.library_path}else{Join-Path $manifest.DirectoryName $layer.library_path}
      if(-not (Test-Path -LiteralPath $dll -PathType Leaf)){continue}
      $replay=@(Get-ChildItem -LiteralPath $Root -Filter 'gfxrecon-replay.exe' -File -Recurse)
      $info=@(Get-ChildItem -LiteralPath $Root -Filter 'gfxrecon-info.exe' -File -Recurse)
      if($replay.Count -eq 1 -and $info.Count -eq 1){
        $convert=@(Get-ChildItem -LiteralPath $Root -Filter 'gfxrecon-convert.exe' -File -Recurse)
        return @{layer_dir=$manifest.DirectoryName;replay=$replay[0].FullName;info=$info[0].FullName;
                 convert=if($convert.Count -eq 1){$convert[0].FullName}else{''}}
      }
    }catch{continue}
  }
}
function Invoke-CloudGfxCapture {
  param($Tools,[string]$Exe,[string]$Working,[string]$TraceDir,[int]$Seconds)
  New-Item -ItemType Directory -Force -Path $TraceDir | Out-Null
  # No environment contents are serialized. Only this child inherits the
  # capture layer; the genuine acceptance run keeps its original settings.
  $settings=@{
    VK_LAYER_PATH=$Tools.layer_dir;VK_INSTANCE_LAYERS='VK_LAYER_LUNARG_gfxreconstruct'
    GFXRECON_CAPTURE_FILE=(Join-Path $TraceDir 'capture.gfxr')
    GFXRECON_CAPTURE_FILE_TIMESTAMP='false';GFXRECON_CAPTURE_FILE_FLUSH='true'
    GFXRECON_CAPTURE_FRAMES='';GFXRECON_CAPTURE_TRIGGER=''
    GFXRECON_CAPTURE_ENVIRONMENT='';GFXRECON_CAPTURE_USE_ASSET_FILE='false'
    HULK_QA_CAPTURE_DIR=''
  }
  $saved=@{}
  try {
    foreach($key in $settings.Keys){
      $saved[$key]=[Environment]::GetEnvironmentVariable($key,'Process')
      [Environment]::SetEnvironmentVariable($key,[string]$settings[$key],'Process')
    }
    $capture=Invoke-CloudTraceProcess -Exe $Exe -Working $Working -LogDir $TraceDir -Name 'capture' -Seconds $Seconds -CaptureDir $TraceDir
  }finally{
    foreach($key in $saved.Keys){[Environment]::SetEnvironmentVariable($key,$saved[$key],'Process')}
  }
  $file=@(Get-ChildItem -LiteralPath $TraceDir -Filter '*.gfxr' -File | Where-Object Length -gt 0)
  if($file.Count -ne 1){return @{capture=$capture;state='no_unique_trace'}}
  $traceArguments=@(('"{0}"' -f $file[0].FullName))
  $info=Invoke-CloudTraceProcess -Exe $Tools.info -Working $TraceDir -LogDir $TraceDir -Name 'info' -Arguments $traceArguments -Seconds 45
  # A valid replay is evidence for captured Vulkan calls only, not the
  # original engine's missing draws. Never replay a force-killed trace.
  $replay=@{state='not_run'}
  if($capture.state -eq 'exited_ok' -and $info.state -eq 'exited_ok'){
    $replay=Invoke-CloudTraceProcess -Exe $Tools.replay -Working $TraceDir -LogDir $TraceDir -Name 'replay' -Arguments $traceArguments -Seconds 120
  }
  # Convert even a force-stopped capture for metadata when info was able
  # to open it. Partial conversion is explicitly marked, never certified.
  $conversion=@{state='not_run'}
  if($Tools.convert -and $info.state -eq 'exited_ok' -and $file[0].Length -le 16MB){
    $jsonl=Join-Path $TraceDir 'capture.jsonl'
    $conversion=Invoke-CloudTraceProcess -Exe $Tools.convert -Working $TraceDir -LogDir $TraceDir -Name 'convert' -Arguments @('--format','jsonl','--output',('"{0}"' -f $jsonl),$traceArguments[0]) -Seconds 45 -BudgetFile $jsonl
  }
  return @{capture=$capture;info=$info;replay=$replay;conversion=$conversion;state='trace_recorded'}
}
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
  # Exercise actual native targets, FP16 MSAA, partial Resolve and exact
  # pixel readback on independent drivers, before the original game run.
  # A supplemental tool failure is recorded without hiding gameplay QA.
  $status['offscreen']=[ordered]@{}
  try {
    & cmake --build $build --target hulk_cloud_vulkan_pixel_test *> (Join-Path $report 'pixel-build.log')
    if($LASTEXITCODE -ne 0){throw 'Cloud pixel regression compile failed'}
    Copy-Item -LiteralPath (Join-Path $build 'hulk_cloud_vulkan_pixel_test.exe') -Destination $probe
    $status.offscreen['swiftshader']=Invoke-CloudPixelTest -Name 'pixel-swiftshader' -ExpectedAdapter 'SwiftShader'
    $swiftIcd=$env:VK_DRIVER_FILES
    try {
      $mesa=Join-Path $Scratch 'lavapipe'
      $mesaArchive=Join-Path $Scratch 'mesa-lavapipe-x64-26.3.1.7z'
      New-Item -ItemType Directory -Force -Path $mesa | Out-Null
      Invoke-WebRequest -Uri 'https://github.com/mmozeiko/build-mesa/releases/download/26.3.1/mesa-lavapipe-x64-26.3.1.7z' -OutFile $mesaArchive -TimeoutSec 120
      if((Get-FileHash -LiteralPath $mesaArchive -Algorithm SHA256).Hash -ne 'EDBF9DC491E346F725730A7CC264E16BABA1A7E8DF9789153BBD38FB26AB9D3D'){throw 'Pinned Lavapipe archive digest mismatch'}
      $sevenZip=Get-Command 7z.exe -ErrorAction Stop
      & $sevenZip.Source x -y "-o$mesa" $mesaArchive *> (Join-Path $report 'mesa-extract.log')
      if($LASTEXITCODE -ne 0){throw 'Lavapipe extraction failed'}
      $manifest=Join-Path $mesa 'lvp_icd.x86_64.json'
      if(-not (Test-Path -LiteralPath $manifest -PathType Leaf) -or
         -not (Test-Path -LiteralPath (Join-Path $mesa 'vulkan_lvp.dll') -PathType Leaf)){throw 'Lavapipe ICD files missing'}
      $env:VK_DRIVER_FILES=$manifest;$env:VK_ICD_FILENAMES=$manifest
      $status.offscreen['lavapipe']=Invoke-CloudPixelTest -Name 'pixel-lavapipe' -ExpectedAdapter 'llvmpipe|lavapipe'
    } catch {$status.offscreen['lavapipe']=[ordered]@{state='unavailable';error=$_.Exception.Message}}
    finally {$env:VK_DRIVER_FILES=$swiftIcd;$env:VK_ICD_FILENAMES=$swiftIcd}
    # Use an installed Vulkan SDK layer, if available. No system-wide
    # driver registration, no release DLLs, and no assumed layer success.
    $oldLayerPath=$env:VK_LAYER_PATH;$oldLayers=$env:VK_INSTANCE_LAYERS
    $oldEnables=$env:VK_LAYER_ENABLES;$oldLoaderDebug=$env:VK_LOADER_DEBUG
    try {
      $layerDir=if($env:VULKAN_SDK){Join-Path $env:VULKAN_SDK 'Bin'}else{''}
      if($layerDir -and (Test-Path -LiteralPath (Join-Path $layerDir 'VkLayer_khronos_validation.json') -PathType Leaf) -and
          (Test-Path -LiteralPath (Join-Path $layerDir 'VkLayer_khronos_validation.dll') -PathType Leaf)) {
        $env:VK_LAYER_PATH=$layerDir;$env:VK_INSTANCE_LAYERS='VK_LAYER_KHRONOS_validation'
        $env:VK_LAYER_ENABLES='VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT'
        $env:VK_LOADER_DEBUG='layer'
        $validation=Invoke-CloudPixelTest -Name 'pixel-validation-sync' -ExpectedAdapter 'SwiftShader'
        $loaded=@(Select-String -LiteralPath (Join-Path $report 'pixel-validation-sync.stderr.txt'),(Join-Path $report 'pixel-validation-sync.stdout.txt') -Pattern 'Insert instance layer.*VK_LAYER_KHRONOS_validation' -ErrorAction SilentlyContinue)
        if($loaded.Count -eq 0){$validation.state='layer_activation_unconfirmed'}
        elseif($validation.validation_errors -gt 0){$validation.state='validation_errors'}
        $status.offscreen['validation_sync']=$validation
      }else{$status.offscreen['validation_sync']=[ordered]@{state='sdk_layer_unavailable'}}
    }catch{$status.offscreen['validation_sync']=[ordered]@{state='execution_error';error=$_.Exception.Message}}
    finally {
      $env:VK_LAYER_PATH=$oldLayerPath;$env:VK_INSTANCE_LAYERS=$oldLayers
      $env:VK_LAYER_ENABLES=$oldEnables;$env:VK_LOADER_DEBUG=$oldLoaderDebug
    }
  }catch{$status.offscreen['setup']=[ordered]@{state='unavailable';error=$_.Exception.Message}}
  foreach($key in $status.offscreen.Keys){
    Write-Host ("[HULK/CLOUD-PIXELS] {0}: {1}; validation_errors={2}" -f $key,$status.offscreen[$key].state,$status.offscreen[$key].validation_errors)
  }
  # Prefer the runner's existing SDK. Fall back to an exact official
  # LunarG desktop release, not an unreviewed third-party installer.
  $gfxTools=$null
  $status['gfxreconstruct']=[ordered]@{state='unavailable'}
  try {
    if($env:VULKAN_SDK){$gfxTools=Find-CloudGfxRecon -Root (Join-Path $env:VULKAN_SDK 'Bin')}
    if(-not $gfxTools){
      $gfxRoot=Join-Path $Scratch 'gfxreconstruct'
      $gfxZip=Join-Path $Scratch 'gfxreconstruct-v1.0.4-windows-msvc.zip'
      Invoke-WebRequest -Uri 'https://github.com/LunarG/gfxreconstruct/releases/download/v1.0.4/gfxreconstruct-v1.0.4-windows-msvc.zip' -OutFile $gfxZip -TimeoutSec 120
      if((Get-Item -LiteralPath $gfxZip).Length -ne 12158497){throw 'Unexpected official GFXReconstruct archive size'}
      # This older official release does not publish a SHA-256. Record the
      # exact downloaded digest for reproducibility, not a verification claim.
      $status.gfxreconstruct['download_sha256']=(Get-FileHash -LiteralPath $gfxZip -Algorithm SHA256).Hash
      Expand-Archive -LiteralPath $gfxZip -DestinationPath $gfxRoot -Force
      $gfxTools=Find-CloudGfxRecon -Root $gfxRoot
    }
    if($gfxTools){
      $status.gfxreconstruct.state='available'
      $status.gfxreconstruct['probe']=Invoke-CloudGfxCapture -Tools $gfxTools -Exe (Join-Path $probe 'hulk_cloud_vulkan_probe.exe') -Working $probe -TraceDir (Join-Path $report 'gfxrecon-probe') -Seconds 60
    }
    $vulkanInfo=if($env:VULKAN_SDK){Join-Path $env:VULKAN_SDK 'Bin/vulkaninfo.exe'}else{''}
    if($vulkanInfo -and (Test-Path -LiteralPath $vulkanInfo -PathType Leaf)){
      $status['vulkaninfo']=Invoke-CloudTraceProcess -Exe $vulkanInfo -Working $probe -LogDir $report -Name 'vulkaninfo' -Arguments @('--summary') -Seconds 30
    }
  }catch{$status.gfxreconstruct['error']=$_.Exception.Message}
  Write-Host ("[HULK/GFXRECON] tool={0}; probe={1}" -f $status.gfxreconstruct.state,$status.gfxreconstruct.probe.state)
  # Workflow verification is authoritative. A failed or skipped input
  # check cannot authorize an extracted directory, a partial download,
  # or an automatic second multi-gigabyte transfer.
  if($HostOnly) {
    $status.game='blocked_unverified_full_game_data'
    return
  }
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
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk,byte scan,uint flags,UIntPtr extra);
}
'@
    $desktopCapture=$true
  } catch {
    $status['desktop_capture_error']=$_.Exception.Message
  }
  # Only send real PC keyboard input to the disposable game's own
  # foreground window. No save injection, memory writes, or fake state.
  function Send-CloudKey {
    param($Process,[byte]$Key,[int]$Milliseconds=350)
    $Process.Refresh()
    if($Process.HasExited){return $false}
    $window=$Process.MainWindowHandle
    if($window -eq [IntPtr]::Zero){return $false}
    if([HulkCloudWindow]::GetForegroundWindow() -ne $window){
      [void][HulkCloudWindow]::SetForegroundWindow($window)
      Start-Sleep -Milliseconds 150
    }
    if([HulkCloudWindow]::GetForegroundWindow() -ne $window){return $false}
    [HulkCloudWindow]::keybd_event($Key,0,0,[UIntPtr]::Zero)
    try {Start-Sleep -Milliseconds $Milliseconds}
    finally {[HulkCloudWindow]::keybd_event($Key,0,2,[UIntPtr]::Zero)}
    return $true
  }
  function Get-CloudPhaseEvidence {
    param([string]$Directory,[int]$Width,[int]$Height)
    $json=& python (Join-Path $Workspace 'ci/configure_hulk_cloud_case.py') --phase-evidence $Directory $Width $Height
    if($LASTEXITCODE -ne 0){throw 'Phase evidence analysis failed'}
    return ($json | ConvertFrom-Json)
  }
  # Reproduce the owner's exact missing-USM startup in the temporary
  # extracted disc, not by faking engine state or a successful frame.
  # Keep a normal complete-disc case and restore each original file.
  function Restore-CloudIntroFiles {
    param($Moved)
    foreach($entry in $Moved) {
      if(Test-Path -LiteralPath $entry.original){throw 'Original intro path unexpectedly occupied'}
      if(-not (Test-Path -LiteralPath $entry.hold -PathType Leaf)){throw 'Original intro backup missing'}
      Move-Item -LiteralPath $entry.hold -Destination $entry.original -ErrorAction Stop
    }
    $Moved.Clear()
  }
  function Hide-CloudIntroFiles {
    param([string]$GameRoot,[string]$DataRoot,$Moved)
    $basePath=[IO.Path]::GetFullPath($DataRoot).TrimEnd([char[]]@('\','/'))+'\'
    $actualRoot=[IO.Path]::GetFullPath($GameRoot).TrimEnd([char[]]@('\','/'))+'\'
    if(-not $actualRoot.StartsWith($basePath,[StringComparison]::OrdinalIgnoreCase)){
      throw 'Intro reproduction must use private disposable disc extraction'
    }
    # Match the original lookup plus every explicitly supported alternate
    # intro path. Never touch levels, saves, or arbitrary USM cutscenes.
    $dirs=@('DATA/XENON/MOVIES','MOVIES','DATA/MOVIES','XENON/MOVIES',
            'ASSETS/MOVIES','DATA/XENON/USENGLISH/MOVIES')
    foreach($dir in $dirs){
      foreach($name in @('SEGA.USM','EOR.USM','MARVEL.USM','CRI.USM')){
        $file=Join-Path (Join-Path $GameRoot $dir) $name
        if(-not (Test-Path -LiteralPath $file -PathType Leaf)){continue}
        $item=Get-Item -LiteralPath $file
        if($item.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Unexpected linked intro input'}
        $hold=$item.FullName+'.hulk-qa-hold'
        if(Test-Path -LiteralPath $hold){throw 'Unexpected existing intro backup'}
        Move-Item -LiteralPath $item.FullName -Destination $hold -ErrorAction Stop
        $Moved.Add(@{original=$item.FullName;hold=$hold})
      }
    }
  }
  $status['cases']=[ordered]@{}
  $status.game='cases_started_no_visual_acceptance'
  # Resolve the same ordered matrix used by the configuration validator.
  $caseJson = & python (Join-Path $Workspace 'ci/configure_hulk_cloud_case.py') --list-cases
  if($LASTEXITCODE -ne 0){throw 'Cloud QA matrix retrieval failed'}
  $caseDefinitions = @($caseJson | ConvertFrom-Json)
  if($caseDefinitions.Count -ne 4){throw 'Expected four native QA viewports'}
  # The owner's 2560x1600 failure takes priority over long CPU-decoded
  # logo videos. Keep the declared matrix for final acceptance.
  $executionOrder=@($caseDefinitions | Sort-Object @{Expression={if($_.id -eq 'native-16x10-full'){0}else{1}}})
  foreach($case in $executionOrder) {
    $captureThisCase=$desktopCapture
    $caseReport=Join-Path $report $case.id
    New-Item -ItemType Directory -Force -Path $caseReport | Out-Null
    $caseResult=[ordered]@{width=$case.width;height=$case.height;state='not_started';desktop_frames=0;resolved_eor_frames=0;matching_eor_frames=0;visible_eor_frames=0;exit_probe='not_started';native_menu_pages=@()}
    $status.cases[$case.id]=$caseResult
    $caseResult['phase']='intro'
    $caseResult['menu_observed']=$false
    $caseResult['frontend_owner_active']=$false
    $caseResult['frontend_mode']=''
    $caseResult['pause_observed']=$false
    $caseResult['movement_sent']=$false
    $caseResult['resume_movement_sent']=$false
    $caseResult['start_attempts']=0
    $caseResult['phase_evidence']=$null
    $caseResult['input_events']=@()
    $caseResult['intro_layout']=if($case.missing_intro){'owner_missing_usm_reproduction'}else{'complete_original_disc'}
    $caseResult['hidden_intro_files']=0
    $caseResult['missing_intro_verified']=$false
    $hiddenIntro=[System.Collections.Generic.List[object]]::new()
    $phaseFile=Join-Path $caseReport 'qa-phase.txt'
    Set-Content -LiteralPath $phaseFile -Value 'intro' -Encoding ascii
    $phaseTick=0
    $pauseBaseline=0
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
      if($case.missing_intro){
        Hide-CloudIntroFiles -GameRoot $root -DataRoot $data -Moved $hiddenIntro
        $caseResult.hidden_intro_files=$hiddenIntro.Count
      }
      # Generate from the pristine shipped TOML each time. Validate the
      # actual parsed values, including CRLF checkout and arbitrary paths.
      $signalArgs=@()
      if($signalMigration){$signalArgs+= '--signal-migration'}
      & python (Join-Path $Workspace 'ci/configure_hulk_cloud_case.py') $originalConfig $config $root $case.width $case.height @signalArgs
      if($LASTEXITCODE -ne 0){throw 'Cloud case configuration rejected'}
      # Save evidence separately; never overwrite prior run's images/logs.
      $env:HULK_QA_CAPTURE_DIR=$caseReport
      if($signalMigration){$env:HULK_EOR_LIVE_FIFO='1'}
      $caseResult['signal_migration_requested']=$signalMigration
      $caseStarted=Get-Date
      $game=Start-Process -FilePath (Join-Path $stage 'incredible_hulk.exe') -WorkingDirectory $stage -RedirectStandardOutput (Join-Path $caseReport 'game.stdout.txt') -RedirectStandardError (Join-Path $caseReport 'game.stderr.txt') -PassThru
      $env:HULK_QA_CAPTURE_DIR=$oldCapture
      $env:HULK_EOR_LIVE_FIFO=$oldLiveFifo
      $caseResult.state='started'
      for($i=0;$i -lt $case.samples;$i++) {
    Start-Sleep -Seconds 6
    $game.Refresh()
    if ($game.HasExited) {
      $game.WaitForExit()
      $caseResult.state='process_exited'
      $caseResult['exit_code']=$game.ExitCode
      break
    }
    # State-aware navigation, not a fixed-duration splash recording.
    # Bounded retries allow the original game's menus to continue even
    # if a rendering regression prevents the expected 3D image.
    if($desktopCapture) {
      try {
        $logs=@(Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse)
        # Preserve the original UI lifecycle independently of the extra
        # Exit widget. A verified entry is not proof of correct pixels.
        $marks=@(foreach($log in $logs) {
          Select-String -LiteralPath $log.FullName -Pattern '\[HULK/QA-FRONTEND(?:-OWNER)?\] (?:mode|state)=(title|confirm|entered|left)' |
            ForEach-Object { $_.Matches[0].Groups[1].Value }
        })
        $mode=''
        $ownerActive=$false
        foreach($mark in $marks){
          switch($mark){
            'entered' {$ownerActive=$true;$mode=''}
            'left' {$ownerActive=$false;$mode=''}
            'title' {$ownerActive=$true;$mode='title'}
            'confirm' {$ownerActive=$true;$mode='confirm'}
          }
        }
        $caseResult.frontend_owner_active=$ownerActive
        $caseResult.frontend_mode=$mode
        $pauseMarks=@(foreach($log in $logs) {
          Select-String -LiteralPath $log.FullName -Pattern 'owner_page=UIPage_Pause_(Settings|GameSettings|AudioSettings|CameraSettings) '
        })
        $elapsed=$i-$phaseTick
        $nextPhase=''
        if($caseResult.phase -eq 'intro'){
          if($ownerActive -and $mode -ne 'confirm'){
            $caseResult.menu_observed=$true
            $nextPhase='menu'
          }elseif($i -ge 3 -and $i%3 -eq 0 -and $caseResult.start_attempts -lt 6){
            $key=if($caseResult.start_attempts%2 -eq 0){13}else{32}
            if(Send-CloudKey $game $key){$caseResult.start_attempts++;$caseResult.input_events+=("intro_key_"+$key+":"+$i)}
          }
        }elseif($caseResult.phase -eq 'menu'){
          # Capture menu before accepting SinglePlayer; retain the existing
          # Escape/cancel test on the baseline case.
          if($elapsed -ge 2 -and $case.id -eq 'source-aspect' -and $caseResult.exit_probe -eq 'not_started' -and $mode -eq 'title'){
            if(Send-CloudKey $game 27){$caseResult.exit_probe='escape_sent'}
          }elseif($caseResult.exit_probe -eq 'escape_sent' -and $mode -eq 'confirm'){
            if(Send-CloudKey $game 78){$caseResult.exit_probe='cancel_sent'}
          }elseif($caseResult.exit_probe -eq 'cancel_sent' -and $mode -eq 'title'){
            $caseResult.exit_probe='cancelled'
          }
          if($elapsed -ge 7 -and $ownerActive -and $mode -ne 'confirm' -and
             ($case.id -ne 'source-aspect' -or $caseResult.exit_probe -eq 'cancelled' -or $elapsed -ge 12)){
            if(Send-CloudKey $game 32){$caseResult.input_events+=("singleplayer_accept:"+$i);$nextPhase='play'}
          }
        }elseif($caseResult.phase -eq 'play'){
          # Space is the game's original accept binding. A bounded pair
          # of further accepts can traverse New Game/difficulty prompts.
          if($elapsed -in @(2,4)){
            if(Send-CloudKey $game 32){$caseResult.input_events+=("game_accept:"+$i)}
          }
          if($elapsed -ge 5){
            $ev=Get-CloudPhaseEvidence $caseReport $case.width $case.height
            if($ev.play.archive_3d -ge 1 -or $elapsed -ge 18){
              if(Send-CloudKey $game 87 1200){
                $caseResult.movement_sent=$true;$caseResult.input_events+=("move_w:"+$i)
                $nextPhase='move'
              }
            }
          }
        }elseif($caseResult.phase -eq 'move'){
          if($elapsed -ge 4){
            $ev=Get-CloudPhaseEvidence $caseReport $case.width $case.height
            if($ev.move.new_archive_grids -ge 1 -or $elapsed -ge 18){
              $pauseBaseline=$pauseMarks.Count
              if(Send-CloudKey $game 13){$caseResult.input_events+=("pause_enter:"+$i);$nextPhase='pause'}
            }
          }
        }elseif($caseResult.phase -eq 'pause'){
          if($pauseMarks.Count -gt $pauseBaseline){$caseResult.pause_observed=$true}
          if($elapsed -eq 2 -and -not $caseResult.pause_observed){
            if(Send-CloudKey $game 27){$caseResult.input_events+=("pause_settings:"+$i)}
          }
          if($caseResult.pause_observed -and $elapsed -ge 4){
            if(Send-CloudKey $game 27){$caseResult.input_events+=("pause_back:"+$i)}
            if(Send-CloudKey $game 13){$caseResult.input_events+=("resume_enter:"+$i);$nextPhase='resume'}
          }
        }elseif($caseResult.phase -eq 'resume'){
          if(-not $caseResult.resume_movement_sent -and $elapsed -ge 2){
            if(Send-CloudKey $game 68 1200){$caseResult.resume_movement_sent=$true;$caseResult.input_events+=("move_d:"+$i)}
          }
          if($elapsed -ge 7){
            $ev=Get-CloudPhaseEvidence $caseReport $case.width $case.height
            if($ev.resume.distinct_archive_3d -ge 2){break}
          }
        }
        if($nextPhase){
          $caseResult.phase=$nextPhase;$phaseTick=$i
          Set-Content -LiteralPath $phaseFile -Value $nextPhase -Encoding ascii
        }
      } catch {$caseResult['input_probe_error']=$_.Exception.Message}
    }
    if (-not $captureThisCase -or $i%4 -ne 0) { continue }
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
      $captureThisCase=$false
      $status['desktop_capture_error']=$_.Exception.Message
      # Keep the game alive for the rest of the bounded capture window.
    }
      }
    } catch {
      $caseResult.state='error'
      $caseResult['error']=$_.Exception.Message
    } finally {
      $env:HULK_QA_CAPTURE_DIR=$oldCapture
      $env:HULK_EOR_LIVE_FIFO=$oldLiveFifo
      if($game -and -not $game.HasExited) {
        Stop-Process -Id $game.Id -Force -ErrorAction SilentlyContinue
        if(-not $game.WaitForExit(10000)){throw 'Previous cloud game process did not stop'}
      }
      # Restoration always follows process termination, including a failed
      # launch or a partially completed hide operation.
      Restore-CloudIntroFiles -Moved $hiddenIntro
      $caseResult.resolved_eor_frames=@(Get-ChildItem -LiteralPath $caseReport -Filter 'eor-source-*.bmp' -File).Count
      # Do not let a clamped desktop/window mode silently pass a different
      # native physical-resolution test. The complete source BMP is evidence.
      try {
        $matching = & python (Join-Path $Workspace 'ci/configure_hulk_cloud_case.py') --count-frames $caseReport $case.width $case.height
        if($LASTEXITCODE -ne 0){throw 'Native frame dimension check failed'}
        $caseResult.matching_eor_frames=[int]$matching
        $visible = & python (Join-Path $Workspace 'ci/configure_hulk_cloud_case.py') --count-visible-frames $caseReport $case.width $case.height
        if($LASTEXITCODE -ne 0){throw 'Native frame content check failed'}
        $caseResult.visible_eor_frames=[int]$visible
        $caseResult.phase_evidence=Get-CloudPhaseEvidence $caseReport $case.width $case.height
      } catch {
        $caseResult.state='error'
        $caseResult['error']=$_.Exception.Message
      }
      if($caseResult.state -eq 'started') {
        $caseResult.state=if($caseResult.visible_eor_frames -gt 0){'resolved_eor_pixels_pending_review'}elseif($caseResult.matching_eor_frames -gt 0){'blank_or_flat_native_frames'}elseif($caseResult.resolved_eor_frames -gt 0){'native_extent_mismatch'}elseif($caseResult.desktop_frames -gt 0){'desktop_pixels_pending_review'}else{'no_frames_observed'}
      }
      if($logsIsolated) {
        $pages=@(foreach($log in @(Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse)) {
          Select-String -LiteralPath $log.FullName -Pattern '\[HULK/QA-PC-PAGE\] title=(PC Settings|Graphics|Controls|Display|Audio|Enhancements|Exit to Windows\?)' |
            ForEach-Object { $_.Matches[0].Groups[1].Value }
        })
        $caseResult.native_menu_pages=@($pages | Sort-Object -Unique)
        if($case.missing_intro){
          $failedMovies=@(foreach($log in @(Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse)){
            Select-String -LiteralPath $log.FullName -Pattern '\[NtCreateFile\] FAILED:.*[\\/](SEGA|EOR|MARVEL|CRI)\.USM.*0xc000000f' |
              ForEach-Object { $_.Matches[0].Groups[1].Value.ToUpperInvariant() }
          })
          $caseResult.missing_intro_verified=@($failedMovies | Sort-Object -Unique).Count -eq 4
          Write-Host ("[HULK/CLOUD-OWNER-REPRO] {0}: missing_four_usm={1}; hidden_files={2}" -f $case.id,$caseResult.missing_intro_verified,$caseResult.hidden_intro_files)
        }
      }
      if($caseResult.phase_evidence){
        $ev=$caseResult.phase_evidence
        $caseResult['menu_3d_candidate']=($caseResult.menu_observed -and $ev.menu.perspective -ge 2 -and $ev.menu.distinct_3d -ge 2)
        $caseResult['gameplay_3d_candidate']=($caseResult.menu_3d_candidate -and
          $caseResult.movement_sent -and $caseResult.pause_observed -and
          $caseResult.resume_movement_sent -and $ev.play.archive_3d -ge 1 -and
          $ev.move.new_archive_grids -ge 1 -and $ev.pause.visible -ge 1 -and
          $ev.resume.distinct_archive_3d -ge 2 -and $ev.resume.new_archive_grids -ge 1)
        Write-Host ("[HULK/CLOUD-STAGES] {0}: menu_3d={1}; play_3d={2}; post_move_3d={3}; pause_owner={4}; resume_3d={5}; gameplay_candidate={6}" -f $case.id,$ev.menu.perspective,$ev.play.archive_3d,$ev.move.archive_3d,$caseResult.pause_observed,$ev.resume.archive_3d,$caseResult.gameplay_3d_candidate)
      }
      $status.frames+=$caseResult.desktop_frames
      $caseResult['source_sha']=$env:GITHUB_SHA
      # Report only fixed case labels and numeric process/frame results.
      # Raw game logs, data paths and source assets stay private.
      $exitCode=if($caseResult.Contains('exit_code')){[string]$caseResult.exit_code}else{'not_exited'}
      Write-Host ("[HULK/CLOUD-CASE] {0}: requested={1}x{2}; state={3}; exit={4}; native_frames={5}; matching_native_frames={6}; desktop_frames={7}" -f $case.id,$case.width,$case.height,$caseResult.state,$exitCode,$caseResult.resolved_eor_frames,$caseResult.matching_eor_frames,$caseResult.desktop_frames)
      Write-Host ("[HULK/CLOUD-CONTENT] {0}: nonflat_native_frames={1}; exit_probe={2}; native_pages={3}" -f $case.id,$caseResult.visible_eor_frames,$caseResult.exit_probe,($caseResult.native_menu_pages -join ','))
      Write-Host ("[HULK/CLOUD-NAV] {0}: phase={1}; original_menu={2}; owner_active={3}; widget_mode={4}; intro_key_attempts={5}; input_error={6}" -f $case.id,$caseResult.phase,$caseResult.menu_observed,$caseResult.frontend_owner_active,$caseResult.frontend_mode,$caseResult.start_attempts,$caseResult.Contains('input_probe_error'))
      # Preserve the text crash report privately before the next launch
      # overwrites it. Never copy the minidump into the release archive.
      if($logsIsolated) {
        $crash=Join-Path $stage 'crash-report.txt'
        if(Test-Path -LiteralPath $crash -PathType Leaf) {
          Copy-Item -LiteralPath $crash -Destination $caseReport -Force
        }
        $dump=Join-Path $stage 'crash-report.dmp'
        if(Test-Path -LiteralPath $dump -PathType Leaf) {
          & python (Join-Path $Workspace 'ci/analyze_hulk_cloud_dump.py') $dump (Join-Path $caseReport 'crash-metadata.json') --minidump
          $caseResult['dump_metadata']=if($LASTEXITCODE -eq 0){'parsed'}else{'unavailable'}
        }
      }
      if($game -and $caseResult.state -eq 'process_exited') {
        # Match the exact process and start time; emit only sanitized metadata.
        try {
          $events=Get-WinEvent -FilterHashtable @{LogName='Application';Id=1000;StartTime=$caseStarted} -MaxEvents 32 -ErrorAction Stop
          foreach($event in $events) {
            $eventFields=@{}
            $eventXml=[xml]($event.ToXml())
            foreach($field in $eventXml.Event.EventData.Data) {
              if($field.Name){$eventFields[[string]$field.Name]=[string]$field.'#text'}
            }
            $pidText=[string]$eventFields['ProcessId']
            if($pidText -notmatch '^(?:0x[0-9A-Fa-f]+|[0-9]+)$'){continue}
            $eventPid=if($pidText.StartsWith('0x')){[Convert]::ToUInt64($pidText.Substring(2),16)}else{[uint64]$pidText}
            if($eventPid -ne $game.Id -or $eventFields['AppName'] -ne 'incredible_hulk.exe'){continue}
            $module=[string]$eventFields['ModuleName']
            $code=[string]$eventFields['ExceptionCode']
            $offset=[string]$eventFields['FaultingOffset']
            if($module -match '^[A-Za-z0-9_.-]{1,96}$' -and $code -match '^(?:0x)?[0-9A-Fa-f]{8}$' -and $offset -match '^(?:0x)?[0-9A-Fa-f]{1,16}$') {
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
  # On an actual failed source-frame test, capture one independent
  # short reproduction at the original aspect ratio. Do not replace
  # existing per-case evidence or mix instrumented frames with QA.
  if($gfxTools -and @($status.cases.Values | Where-Object {-not $_.gameplay_3d_candidate}).Count -gt 0){
    try {
      & python (Join-Path $Workspace 'ci/configure_hulk_cloud_case.py') $originalConfig $config $root 1280 720
      if($LASTEXITCODE -ne 0){throw 'Trace reproduction config rejected'}
      $traceDir=Join-Path $report 'gfxrecon-game-failure'
      New-Item -ItemType Directory -Force -Path $traceDir | Out-Null
      # Preserve the final uninstrumented logs before the trace launch.
      # The report root remains the baseline even if capture fails or hangs.
      Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse |
        Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $report -Force }
      $instrumentedStage=$true
      Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse | Remove-Item -Force
      $status.gfxreconstruct['game_failure']=Invoke-CloudGfxCapture -Tools $gfxTools -Exe (Join-Path $stage 'incredible_hulk.exe') -Working $stage -TraceDir $traceDir -Seconds 90
      Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse | Select-Object -First 8 | Copy-Item -Destination $traceDir -Force
      Write-Host ("[HULK/GFXRECON] failure_trace={0}" -f $status.gfxreconstruct.game_failure.state)
    }catch{$status.gfxreconstruct['game_failure']=[ordered]@{state='execution_error';error=$_.Exception.Message}}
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
  # Only the uninstrumented case directories can contribute frame evidence.
  $sourceFrames=@(foreach($case in $caseDefinitions){
    $caseDir=Join-Path $report $case.id
    if(Test-Path -LiteralPath $caseDir){Get-ChildItem -LiteralPath $caseDir -Filter 'eor-source-*.bmp' -File -Recurse}
  })
  $status['resolved_eor_frames']=$sourceFrames.Count
  if(-not $instrumentedStage -and (Test-Path variable:stage) -and (Test-Path -LiteralPath $stage)) {
    Get-ChildItem -LiteralPath $stage -Filter 'incredible_hulk*.log' -File -Recurse -ErrorAction SilentlyContinue |
      Select-Object -First 8 | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $report -Force -ErrorAction SilentlyContinue }
  }
  $env:VK_DRIVER_FILES=$oldDriver; $env:VK_ICD_FILENAMES=$oldIcd; $env:PATH=$oldPath
  if(Test-Path variable:oldCapture) { $env:HULK_QA_CAPTURE_DIR=$oldCapture }
  $env:HULK_EOR_LIVE_FIFO=$oldLiveFifo
  $status | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $report 'status.json') -Encoding utf8
  # Aggregate the actual private evidence. This is not an acceptance gate.
  # No raw logs, resource identities or crash details are printed publicly.
  try {
    & python (Join-Path $Workspace 'ci/analyze_hulk_cloud_dump.py') $report (Join-Path $report 'analysis.json')
    if($LASTEXITCODE -ne 0){Write-Host '[HULK/QA-DUMP] Private analysis incomplete.'}
  }catch{Write-Host '[HULK/QA-DUMP] Private analysis unavailable.'}
  Write-Host ("[HULK/CLOUD-QA] Vulkan={0}; game={1}; desktop_frames={2}; resolved_eor_frames={3}; no visual certification" -f $status.software_vulkan,$status.game,$status.frames,$status.resolved_eor_frames)
  # A smoke test selected by the owner must never return a green check
  # when only a clear probe ran, original data was unavailable, or the
  # independent renderer produced no resolved source frame. The finally
  # block writes the private report BEFORE failing the workflow.
  $sourceGate=$status.software_vulkan -eq 'clear_present_returned_success' -and
      $status.game -eq 'cases_finished_pending_review' -and
      $null -ne $status.cases
  if($sourceGate) {
    foreach($case in $caseDefinitions) {
      $id=$case.id
      if(-not $status.cases.Contains($id) -or
         $status.cases[$id].state -ne 'resolved_eor_pixels_pending_review' -or
         $status.cases[$id].visible_eor_frames -lt 1 -or
         -not $status.cases[$id].menu_3d_candidate -or
         -not $status.cases[$id].gameplay_3d_candidate -or
         ($case.missing_intro -and -not $status.cases[$id].missing_intro_verified)) {
        $sourceGate=$false;break
      }
    }
  }
  if(-not $sourceGate){throw 'Cloud game smoke test did not verify original 3D menu and post-pause gameplay frame evidence in every requested resolution; see private diagnostics. Compiled ZIP is a candidate, not a validated game.'}
  if($status.cases['source-aspect'].exit_probe -ne 'cancelled'){
    throw 'Native keyboard Escape and cancellation not verified on the original title UI. Candidate only.'
  }
}
