[CmdletBinding()]
param([string]$OutputRoot = (Join-Path $env:USERPROFILE 'Documents\HulkPC-ASI-Builds'))
$ErrorActionPreference = 'Stop'
$source = $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) {
    throw 'Visual Studio Build Tools with Desktop development with C++ and Windows SDK are required.'
}
$instances = @(& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -format json | ConvertFrom-Json)
if ($LASTEXITCODE -ne 0 -or $instances.Count -ne 1) { throw 'No compatible MSVC x86 installation found.' }
$vs = $instances[0]
$major = ([version]$vs.installationVersion).Major
$generator = switch ($major) {
    17 { 'Visual Studio 17 2022' }
    18 { 'Visual Studio 18 2026' }
    default { throw "Unsupported Visual Studio major version: $major" }
}
$cm = Get-Command cmake.exe -ErrorAction SilentlyContinue
$cmake = if ($cm) { $cm.Source } else {
    Join-Path $vs.installationPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
}
if (-not (Test-Path -LiteralPath $cmake)) { throw 'Install the C++ CMake tools for Windows or CMake.' }
$ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
if (-not (Test-Path -LiteralPath $ctest)) { throw 'CTest not found.' }
function Invoke-Checked([string]$Exe, [string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Command failed (exit $LASTEXITCODE): $Exe" }
}
function Assert-X86Dll([string]$Path) {
    $stream = [IO.File]::OpenRead($Path)
    try {
        $r = [IO.BinaryReader]::new($stream)
        if ($stream.Length -lt 256 -or $r.ReadUInt16() -ne 0x5A4D) { throw "Not an MZ DLL: $Path" }
        $stream.Position = 0x3c
        $pe = $r.ReadUInt32()
        if ($pe -gt ($stream.Length - 26)) { throw "Invalid PE offset: $Path" }
        $stream.Position = $pe
        if ($r.ReadUInt32() -ne 0x4550 -or $r.ReadUInt16() -ne 0x14c) { throw "Not i386 PE: $Path" }
        $stream.Position = $pe + 22
        if (($r.ReadUInt16() -band 0x2000) -eq 0 -or $r.ReadUInt16() -ne 0x10b) { throw "Not PE32 DLL: $Path" }
    } finally { $stream.Dispose() }
}
$build = Join-Path ([IO.Path]::GetTempPath()) ('HulkPC-ASI-' + [guid]::NewGuid().ToString('N'))
function Get-SourceHashes {
    # Enumerate again for every snapshot; a newly added or removed source
    # must invalidate the candidate just as a modified source does.
    $sourceFiles = @('CMakeLists.txt','HulkPC.ini','Build-PC-ASI.ps1','Install-PC-ASI.ps1') + @(
        foreach ($relative in @('src','smoke','tests','bridge/src','bridge/tests','bridge/tools','profiles','tools')) {
            Get-ChildItem -LiteralPath (Join-Path $source $relative) -Recurse -File |
                Where-Object { $_.Extension -in @('.h','.hpp','.c','.cpp','.def','.py','.ini','.ps1','.cmd') } |
                ForEach-Object { $_.FullName.Substring($source.Length + 1).Replace('\','/') }
        }
    )
    @($sourceFiles | Sort-Object -Unique | ForEach-Object {
        $f = Join-Path $source $_
        [ordered]@{ path = $_; sha256 = (Get-FileHash -LiteralPath $f -Algorithm SHA256).Hash.ToLowerInvariant() }
    })
}
$before = @(Get-SourceHashes)
Invoke-Checked $cmake @('-S',$source,'-B',$build,'-G',$generator,'-A','Win32',
    "-DCMAKE_GENERATOR_INSTANCE=$($vs.installationPath)",'-DBUILD_TESTING=ON')
Invoke-Checked $cmake @('--build',$build,'--config','Release','--parallel')
Invoke-Checked $ctest @('--test-dir',$build,'-C','Release','--output-on-failure','--no-tests=error')
$after = @(Get-SourceHashes)
if (($before | ConvertTo-Json -Compress) -ne ($after | ConvertTo-Json -Compress)) { throw 'Source changed during build.' }
$names = @('HulkPC.asi','dinput8.dll')
$release = Join-Path $build 'Release'
foreach ($name in $names) { Assert-X86Dll (Join-Path $release $name) }
$OutputRoot = [IO.Path]::GetFullPath($OutputRoot)
New-Item -ItemType Directory -Path $OutputRoot -Force | Out-Null
$id = [guid]::NewGuid().ToString('N')
$destination = Join-Path $OutputRoot ('Candidate-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '-' + $id.Substring(0,8))
# Stage outside the candidate namespace. Publish only after the copied DLLs
# pass architecture, hash and loader checks in a clean executable directory.
$stage = Join-Path $OutputRoot ('.stage-' + $id)
New-Item -ItemType Directory -Path $stage -ErrorAction Stop | Out-Null
try {
    $files = @(foreach ($name in @($names + 'HulkPC.ini')) {
        $origin = if ($name -eq 'HulkPC.ini') { Join-Path $source $name } else { Join-Path $release $name }
        $target = Join-Path $stage $name
        $expected = (Get-FileHash -LiteralPath $origin -Algorithm SHA256).Hash.ToLowerInvariant()
        Copy-Item -LiteralPath $origin -Destination $target
        $actual = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($expected -ne $actual) { throw "Candidate copy SHA256 mismatch: $name" }
        if ($name -ne 'HulkPC.ini') { Assert-X86Dll $target }
        [ordered]@{ path = $name; sha256 = $actual }
    })
    $loader = Join-Path $stage 'hulkpc_loader_test.exe'
    Copy-Item -LiteralPath (Join-Path $release 'hulkpc_loader_test.exe') -Destination $loader
    Invoke-Checked $loader @((Join-Path $stage 'HulkPC.asi'),(Join-Path $stage 'dinput8.dll'))
    Remove-Item -LiteralPath $loader -Force
    foreach ($file in $files) {
        if ((Get-FileHash -LiteralPath (Join-Path $stage $file.path) -Algorithm SHA256).Hash.ToLowerInvariant() -ne $file.sha256) {
            throw "Candidate changed during staged loader test: $($file.path)"
        }
    }
    $after = @(Get-SourceHashes)
    if (($before | ConvertTo-Json -Compress) -ne ($after | ConvertTo-Json -Compress)) { throw 'Source changed during candidate staging.' }
    [ordered]@{
        kind = 'PC ASI test candidate; NOT a validated game release'
        architecture = 'PE32/i386'
        visual_game_acceptance = $false
        build_tests = 'CTest succeeded in Release'
        sources = $before
        files = $files
    } | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $stage 'manifest.json') -Encoding UTF8
    [IO.Directory]::Move($stage,$destination)
} finally {
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
}
Write-Host "Candidate files: $destination"
Write-Host 'Original game, DXVK, saves and existing ASI files were not modified.'
Write-Host 'Do not call this a final release until gameplay and HUD are verified.'
