[CmdletBinding(DefaultParameterSetName='Install')]
param(
    [Parameter(Mandatory=$true,ParameterSetName='Install')][string]$CandidateDir,
    [Parameter(Mandatory=$true,ParameterSetName='Install')][string]$GameDir,
    [Parameter(ParameterSetName='Install')][string]$ResourcePreviewDir,
    [Parameter(Mandatory=$true,ParameterSetName='Restore')][string]$RestoreFrom
)
$ErrorActionPreference='Stop'
$expectedExe='6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
$names=@('HulkPC.asi','dinput8.dll','HulkPC.ini')
function Hash([string]$Path) {
    (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}
function Check-Game([string]$Folder) {
    if((Hash (Join-Path $Folder 'HULK.EXE')) -ne $expectedExe) {
        throw 'Unsupported original HULK.EXE; no game files changed.'
    }
    if(Get-Process HULK -ErrorAction SilentlyContinue) {
        throw 'Close Hulk before installing or restoring.'
    }
}
function Assert-Names($Entries) {
    $actual=@($Entries | ForEach-Object { $_.path })
    if($actual.Count -ne $names.Count -or @(Compare-Object $names $actual).Count -ne 0) {
        throw 'Unexpected module manifest.'
    }
}
function Assert-FileDigest([string]$Path,[string]$Digest) {
    if($Digest -notmatch '^[0-9a-fA-F]{64}$' -or (Hash $Path) -ne $Digest) {
        throw "SHA256 mismatch: $Path"
    }
}
function Invoke-ResourceInstaller([string[]]$Arguments) {
    $python=Get-Command python.exe -CommandType Application -ErrorAction Stop
    & $python.Source (Join-Path $PSScriptRoot 'bridge\tools\install_pc_resources.py') @Arguments
    if($LASTEXITCODE -ne 0) { throw 'Resource candidate transaction failed; inspect staging and backup directories.' }
}
if($PSCmdlet.ParameterSetName -eq 'Restore') {
    $backup=[IO.Path]::GetFullPath($RestoreFrom)
    $ledger=Get-Content -LiteralPath (Join-Path $backup 'restore.json') -Raw | ConvertFrom-Json
    $folder=[IO.Path]::GetFullPath([string]$ledger.game_dir)
    Check-Game $folder
    if($ledger.format -eq 'HulkPC-resource-install-v1') {
        Invoke-ResourceInstaller @('restore','--backup',$backup)
        return
    }
    if($ledger.format -ne 'HulkPC-ASI-backup-v1' -or $ledger.exe_sha256 -ne $expectedExe) {
        throw 'Invalid backup manifest.'
    }
    Assert-Names $ledger.files
    # Check all files before changing any. Refuse to overwrite later edits.
    foreach($entry in $ledger.files) {
        Assert-FileDigest (Join-Path $folder $entry.path) $entry.installed_sha256
        if($entry.had_original) {
            Assert-FileDigest (Join-Path $backup $entry.path) $entry.original_sha256
        }
    }
    foreach($entry in $ledger.files) {
        $target=Join-Path $folder $entry.path
        if($entry.had_original) {
            [IO.File]::Copy((Join-Path $backup $entry.path),$target,$true)
        } else {
            Remove-Item -LiteralPath $target
        }
    }
    Write-Host 'Original local modules/settings restored. DXVK and game data untouched.'
    return
}
$folder=[IO.Path]::GetFullPath($GameDir)
$candidate=[IO.Path]::GetFullPath($CandidateDir)
Check-Game $folder
if($ResourcePreviewDir) {
    $preview=[IO.Path]::GetFullPath($ResourcePreviewDir)
    Invoke-ResourceInstaller @('install','--candidate',$candidate,'--preview',$preview,'--game',$folder)
    return
}
$manifest=Get-Content -LiteralPath (Join-Path $candidate 'manifest.json') -Raw | ConvertFrom-Json
if($manifest.architecture -ne 'PE32/i386') {throw 'Expected original PC x86 ASI candidate.'}
Assert-Names $manifest.files
foreach($entry in $manifest.files) {
    Assert-FileDigest (Join-Path $candidate $entry.path) $entry.sha256
}
foreach($legacy in @('HulkBridge.asi','HulkShader.asi')) {
    if(Test-Path -LiteralPath (Join-Path $folder $legacy)) {
        throw "Legacy module $legacy is installed. Restore its previous backup first."
    }
}
# Never overwrite an unknown third-party loader or ASI. A prior unified
# installation can be upgraded only when its exact module hashes are known.
$trusted=@{}
foreach($dir in @(Get-ChildItem -LiteralPath $folder -Directory -Filter 'HulkPC_backup_*')) {
    $ledgerPath=Join-Path $dir.FullName 'restore.json'
    if(!(Test-Path -LiteralPath $ledgerPath -PathType Leaf)){continue}
    try {
        $previous=Get-Content -LiteralPath $ledgerPath -Raw | ConvertFrom-Json
        if($previous.format -ne 'HulkPC-ASI-backup-v1' -or
           $previous.exe_sha256 -ne $expectedExe -or $previous.game_dir -ne $folder){continue}
        Assert-Names $previous.files
        foreach($entry in $previous.files) {
            if($entry.installed_sha256 -match '^[0-9a-fA-F]{64}$') {
                $trusted[($entry.path+':'+$entry.installed_sha256)]=1
            }
        }
    } catch {continue}
}
foreach($entry in $manifest.files) {
    $target=Join-Path $folder $entry.path
    if($entry.path -eq 'HulkPC.ini' -or !(Test-Path -LiteralPath $target)){continue}
    $actual=Hash $target
    if($actual -ne $entry.sha256 -and !$trusted.ContainsKey(($entry.path+':'+$actual))) {
        throw "Unknown existing $($entry.path); no files changed."
    }
}
$backup=Join-Path $folder ('HulkPC_backup_'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $backup | Out-Null
$entries=@(foreach($entry in $manifest.files) {
    $target=Join-Path $folder $entry.path
    $had=Test-Path -LiteralPath $target -PathType Leaf
    $old=$null
    if($had) {
        [IO.File]::Copy($target,(Join-Path $backup $entry.path),$false)
        $old=Hash (Join-Path $backup $entry.path)
        Assert-FileDigest $target $old
    }
    [ordered]@{path=$entry.path;had_original=[bool]$had;original_sha256=$old;installed_sha256=$entry.sha256}
})
$ledger=[ordered]@{format='HulkPC-ASI-backup-v1';game_dir=$folder;exe_sha256=$expectedExe;files=$entries}
$ledger | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $backup 'restore.json') -Encoding UTF8
$changed=[System.Collections.Generic.List[object]]::new()
try {
    foreach($entry in $entries) {
        $target=Join-Path $folder $entry.path
        $src=Join-Path $candidate $entry.path
        # Prepare a sibling file, verify its hash, then publish atomically.
        $temp=Join-Path $folder ('.hulkpc-'+[guid]::NewGuid().ToString('N'))
        try {
            [IO.File]::Copy($src,$temp,$false)
            Assert-FileDigest $temp $entry.installed_sha256
            if($entry.had_original) {
                Assert-FileDigest $target $entry.original_sha256
                [IO.File]::Replace($temp,$target,$null)
            } else {
                [IO.File]::Move($temp,$target)
            }
            $changed.Add($entry)
            Assert-FileDigest $target $entry.installed_sha256
        } finally {
            if(Test-Path -LiteralPath $temp){Remove-Item -LiteralPath $temp}
        }
    }
} catch {
    $failure=$_
    foreach($entry in $changed) {
        $target=Join-Path $folder $entry.path
        if($entry.had_original) {
            [IO.File]::Copy((Join-Path $backup $entry.path),$target,$true)
        } else {
            Remove-Item -LiteralPath $target
        }
    }
    throw $failure
}
Write-Host "Installed unified original PC candidate. Backup: $backup"
Write-Host 'HULK.EXE, d3d9.dll, game archives and saves were not changed.'
Write-Host 'Default INI remains conservative; this is not GPU acceptance.'
