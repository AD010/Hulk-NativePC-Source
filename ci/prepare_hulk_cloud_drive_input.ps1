param([Parameter(Mandatory=$true)][string]$Scratch)
$ErrorActionPreference='Stop'
$report=Join-Path $Scratch 'report'
$log=Join-Path $report 'drive-input.log'
$cfg=Get-Content -LiteralPath (Join-Path $Scratch 'private-drive-source.json') -Raw | ConvertFrom-Json
if($cfg.schema -ne 1 -or $cfg.drive_file_id -notmatch '^[A-Za-z0-9_-]{10,128}$' -or
   [long]$cfg.archive_bytes -ne 5814940958 -or
   $cfg.xex_sha256 -ne $env:HULK_PINNED_XEX_SHA256) { throw 'Private cloud source descriptor mismatch' }
# The existing archive is already link-readable; do not change sharing,
# use a browser cookie or reveal the link in public logs.
Write-Output "::add-mask::$($cfg.drive_file_id)"
$disk=Get-Item -LiteralPath $Scratch
if($disk.PSDrive.Free -lt 15GB) { throw 'Insufficient ephemeral disk for disc extraction' }
$archive=Join-Path $Scratch 'source.7z'
$unpack=Join-Path $Scratch 'disc'
$data=Join-Path $Scratch 'data'
$tool=Join-Path $Scratch 'xdvdfs'
$python=Join-Path $Scratch 'download-env/Scripts/python.exe'
try {
  & python -m venv (Join-Path $Scratch 'download-env') *> $log
  if($LASTEXITCODE -ne 0) { throw 'Private input downloader setup failed' }
  & $python -m pip install --disable-pip-version-check 'gdown==5.2.0' *>> $log
  if($LASTEXITCODE -ne 0) { throw 'Private input downloader installation failed' }
  & $python -m gdown $cfg.drive_file_id -O $archive --quiet *>> $log
  if($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $archive)) { throw 'Existing Drive archive unavailable or quota exceeded' }
  if((Get-Item -LiteralPath $archive).Length -ne [long]$cfg.archive_bytes) { throw 'Existing Drive archive length mismatch' }
  $seven=(Get-Command 7z.exe -ErrorAction Stop).Source
  & $seven x $archive "-o$unpack" -y *>> $log
  if($LASTEXITCODE -ne 0) { throw 'Original disc archive extraction failed' }
  Remove-Item -LiteralPath $archive -Force
  $isos=@(Get-ChildItem -LiteralPath $unpack -Filter '*.iso' -File -Recurse)
  if($isos.Count -eq 1) {
    $toolZip=Join-Path $Scratch 'xdvdfs.zip'
    Invoke-WebRequest -Uri 'https://github.com/antangelo/xdvdfs/releases/download/v0.8.3/xdvdfs-windows-1cc850bf1b3487fad7ec7c9eed01d83e8fc75ba4.zip' -OutFile $toolZip
    Expand-Archive -LiteralPath $toolZip -DestinationPath $tool -Force
    $exes=@(Get-ChildItem -LiteralPath $tool -Filter '*.exe' -File -Recurse | Where-Object {$_.Name -match '^xdvdfs(?:-cli)?\.exe$'})
    if($exes.Count -ne 1) { throw 'Pinned disc extractor executable not found' }
    New-Item -ItemType Directory -Force -Path $data | Out-Null
    & $exes[0].FullName unpack $isos[0].FullName $data *>> $log
    if($LASTEXITCODE -ne 0) { throw 'Original Xbox disc extraction failed' }
  } elseif($isos.Count -eq 0) {
    $xex=@(Get-ChildItem -LiteralPath $unpack -Filter default.xex -File -Recurse)
    if($xex.Count -ne 1) { throw 'Unrecognized original disc layout' }
    Move-Item -LiteralPath $unpack -Destination $data
  } else { throw 'Ambiguous disc image count' }
  $xex=@(Get-ChildItem -LiteralPath $data -Filter default.xex -File -Recurse)
  if($xex.Count -ne 1 -or (Get-FileHash -LiteralPath $xex[0].FullName -Algorithm SHA256).Hash -ne $cfg.xex_sha256) { throw 'Extracted USA executable fingerprint mismatch' }
  $required=@{
    'MODELS.ARC'='dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c'
    'TEXTURES.ARC'='fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b8e'
  }
  foreach($name in $required.Keys) {
    $matches=@(Get-ChildItem -LiteralPath $xex[0].Directory.FullName -Filter $name -File -Recurse)
    if($matches.Count -ne 1 -or (Get-FileHash -LiteralPath $matches[0].FullName -Algorithm SHA256).Hash -ne $required[$name]) { throw 'Original graphics archive fingerprint mismatch' }
  }
  Write-Host '[HULK/CLOUD-QA] Existing original USA disc and graphics archives authenticated.'
} finally {
  Remove-Item -LiteralPath $archive,$unpack,$tool -Recurse -Force -ErrorAction SilentlyContinue
  Remove-Item -LiteralPath (Join-Path $Scratch 'private-drive-source.json') -Force -ErrorAction SilentlyContinue
}
