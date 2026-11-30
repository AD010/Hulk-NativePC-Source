param([Parameter(Mandatory=$true)][string]$Scratch)
$ErrorActionPreference='Stop'
$report=Join-Path $Scratch 'report'
$log=Join-Path $report 'drive-input.log'
$stage='descriptor'
try {
$cfg=Get-Content -LiteralPath (Join-Path $Scratch 'private-drive-source.json') -Raw | ConvertFrom-Json
if($cfg.schema -ne 1 -or $cfg.drive_file_id -notmatch '^[A-Za-z0-9_-]{10,128}$' -or
   [long]$cfg.archive_bytes -ne 5814940958 -or
   $cfg.xex_sha256 -ne $env:HULK_PINNED_XEX_SHA256) { throw 'Private cloud source descriptor mismatch' }
# The existing archive is already link-readable; do not change sharing,
# use a browser cookie or reveal the link in public logs.
Write-Output "::add-mask::$($cfg.drive_file_id)"
$stage='disk_space'
$disk=Get-Item -LiteralPath $Scratch
Write-Host ("[HULK/CLOUD-INPUT] Available scratch bytes={0}" -f $disk.PSDrive.Free)
if($disk.PSDrive.Free -lt 15GB) { throw 'Insufficient ephemeral disk for disc extraction' }
$archive=Join-Path $Scratch 'source.7z'
$unpack=Join-Path $Scratch 'disc'
$data=Join-Path $Scratch 'data'
$tool=Join-Path $Scratch 'xdvdfs'
$python=Join-Path $Scratch 'download-env/Scripts/python.exe'
$stage='downloader_setup'
  & python -m venv (Join-Path $Scratch 'download-env') *> $log
  if($LASTEXITCODE -ne 0) { throw 'Private input downloader setup failed' }
  & $python -m pip install --disable-pip-version-check 'gdown==6.5.2' *>> $log
  if($LASTEXITCODE -ne 0) { throw 'Private input downloader installation failed' }
  # Verify the installed executable and required options before attempting
  # a multi-gigabyte transfer. The pinned package installs a CLI entrypoint.
  $gdown=Join-Path $Scratch 'download-env/Scripts/gdown.exe'
  if(-not (Test-Path -LiteralPath $gdown -PathType Leaf)) { throw 'Private input downloader executable unavailable' }
  $help=(& $gdown --help 2>&1 | Out-String)
  if($LASTEXITCODE -ne 0 -or $help -notmatch '--continue' -or $help -notmatch '--retries') { throw 'Private input downloader CLI contract mismatch' }
  # Reuse the owner's existing 5.81 GB archive. A temporary transport
  # error must not force another upload or discard a resumable download.
  # Current pinned gdown validates resume responses and handles transient
  # transfer failures. Exact length and original extracted XEX/graphics
  # SHA256 checks remain mandatory. Never pass credentials to the game.
  $stage='drive_download'
  $downloaded=$false
  for($attempt=1;$attempt -le 3;$attempt++) {
    if((Test-Path -LiteralPath $archive -PathType Leaf) -and
       (Get-Item -LiteralPath $archive).Length -eq [long]$cfg.archive_bytes) {
      $downloaded=$true;break
    }
    if(Test-Path -LiteralPath $archive -PathType Leaf) {
      # A completed but wrong-length final file is not a resume fragment.
      Remove-Item -LiteralPath $archive -Force
    }
    & $gdown $cfg.drive_file_id -O $archive --quiet --continue --retries 2 *>> $log
    if($LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath $archive -PathType Leaf) -and
       (Get-Item -LiteralPath $archive).Length -eq [long]$cfg.archive_bytes) {
      $downloaded=$true;break
    }
    if($attempt -lt 3) { Start-Sleep -Seconds (5*$attempt) }
  }
  if(-not $downloaded) { throw 'Existing Drive archive download incomplete after bounded retries (access, quota or transport)' }
  Write-Host '[HULK/CLOUD-INPUT] Original archive byte length verified.'
  $stage='archive_extract'
  $seven=(Get-Command 7z.exe -ErrorAction Stop).Source
  & $seven x $archive "-o$unpack" -y *>> $log
  if($LASTEXITCODE -ne 0) { throw 'Original disc archive extraction failed' }
  Remove-Item -LiteralPath $archive -Force
  $isos=@(Get-ChildItem -LiteralPath $unpack -Filter '*.iso' -File -Recurse)
  if($isos.Count -eq 1) {
    $stage='disc_extractor_setup'
    $toolZip=Join-Path $Scratch 'xdvdfs.zip'
    Invoke-WebRequest -Uri 'https://github.com/antangelo/xdvdfs/releases/download/v0.8.3/xdvdfs-windows-1cc850bf1b3487fad7ec7c9eed01d83e8fc75ba4.zip' -OutFile $toolZip
    Expand-Archive -LiteralPath $toolZip -DestinationPath $tool -Force
    $exes=@(Get-ChildItem -LiteralPath $tool -Filter '*.exe' -File -Recurse | Where-Object {$_.Name -match '^xdvdfs(?:-cli)?\.exe$'})
    if($exes.Count -ne 1) { throw 'Pinned disc extractor executable not found' }
    New-Item -ItemType Directory -Force -Path $data | Out-Null
    $stage='disc_extract'
    & $exes[0].FullName unpack $isos[0].FullName $data *>> $log
    if($LASTEXITCODE -ne 0) { throw 'Original Xbox disc extraction failed' }
  } elseif($isos.Count -eq 0) {
    $xex=@(Get-ChildItem -LiteralPath $unpack -Filter default.xex -File -Recurse)
    if($xex.Count -ne 1) { throw 'Unrecognized original disc layout' }
    Move-Item -LiteralPath $unpack -Destination $data
  } else { throw 'Ambiguous disc image count' }
  $stage='source_fingerprints'
  $xex=@(Get-ChildItem -LiteralPath $data -Filter default.xex -File -Recurse)
  if($xex.Count -ne 1 -or (Get-FileHash -LiteralPath $xex[0].FullName -Algorithm SHA256).Hash -ne $cfg.xex_sha256) { throw 'Extracted USA executable fingerprint mismatch' }
  $gameRoot=$xex[0].Directory.FullName
  # The exact USA index is already pinned by the native archive loader.
  # Do not confuse the earlier Xbox regional index with the USA source.
  $indexSha='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
  $indexes=@(Get-ChildItem -LiteralPath $gameRoot -Filter INDEX.IND -File -Recurse |
    Where-Object {(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash -eq $indexSha})
  if($indexes.Count -lt 1) { throw 'Pinned USA global resource index unavailable' }
  # The previous TEXTURES.ARC pin contained only 58 hex characters and
  # could never match SHA256. No independently verified complete texture
  # digest is available. Record observed full digests in the private QA
  # report; optionally require an independently supplied descriptor pin.
  # Preserve the real model pin and never claim unpinned texture identity.
  $required=@{
    'MODELS.ARC'='dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c'
    'TEXTURES.ARC'=$cfg.textures_arc_sha256
  }
  $observed=[ordered]@{xex_sha256=$cfg.xex_sha256;usa_index_sha256=$indexSha;archives=[ordered]@{}}
  foreach($name in @('MODELS.ARC','TEXTURES.ARC')) {
    $matches=@(Get-ChildItem -LiteralPath $gameRoot -Filter $name -File -Recurse)
    if($matches.Count -ne 1 -or $matches[0].Length -le 0) { throw 'Missing or ambiguous original graphics archive' }
    $actual=(Get-FileHash -LiteralPath $matches[0].FullName -Algorithm SHA256).Hash
    $pin=$required[$name]
    if($null -ne $pin -and ($pin -notmatch '^[0-9a-fA-F]{64}
} catch {
  # Publish only a fixed stage identifier, not private paths, Drive IDs,
  # archive contents or raw transport errors. The detailed report remains private.
  Write-Host "[HULK/CLOUD-INPUT] Failed stage=$stage"
  throw
} finally {
  foreach($leaf in @('source.7z','disc','xdvdfs','xdvdfs.zip')) {
    Remove-Item -LiteralPath (Join-Path $Scratch $leaf) -Recurse -Force -ErrorAction SilentlyContinue
  }
  Remove-Item -LiteralPath (Join-Path $Scratch 'private-drive-source.json') -Force -ErrorAction SilentlyContinue
}
 -or $actual -ne $pin)) { throw 'Original graphics archive fingerprint mismatch' }
    $observed.archives[$name]=[ordered]@{bytes=$matches[0].Length;sha256=$actual;independent_pin_verified=($null -ne $pin)}
  }
  $observed | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $report 'original-source-fingerprints.json') -Encoding utf8
  Write-Host '[HULK/CLOUD-QA] USA XEX, global index and model pin verified; texture digest recorded privately.'
} catch {
  # Publish only a fixed stage identifier, not private paths, Drive IDs,
  # archive contents or raw transport errors. The detailed report remains private.
  Write-Host "[HULK/CLOUD-INPUT] Failed stage=$stage"
  throw
} finally {
  foreach($leaf in @('source.7z','disc','xdvdfs','xdvdfs.zip')) {
    Remove-Item -LiteralPath (Join-Path $Scratch $leaf) -Recurse -Force -ErrorAction SilentlyContinue
  }
  Remove-Item -LiteralPath (Join-Path $Scratch 'private-drive-source.json') -Force -ErrorAction SilentlyContinue
}
