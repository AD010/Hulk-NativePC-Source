param([Parameter(Mandatory=$true)][string]$Scratch)
$ErrorActionPreference='Stop'
$report=Join-Path $Scratch 'report'
New-Item -ItemType Directory -Force -Path $report | Out-Null
$log=Join-Path $report 'drive-input.log'
$stage='descriptor'
$inputStatus=[ordered]@{state='not_verified';stage=$stage;attempts=@();expected_bytes=5814940958}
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
    $downloadExit=$LASTEXITCODE
    $finalBytes=if(Test-Path -LiteralPath $archive -PathType Leaf){[long](Get-Item -LiteralPath $archive).Length}else{0L}
    $inputStatus.attempts+=@{attempt=$attempt;exit_code=$downloadExit;final_bytes=$finalBytes}
    if($downloadExit -eq 0 -and (Test-Path -LiteralPath $archive -PathType Leaf) -and
       (Get-Item -LiteralPath $archive).Length -eq [long]$cfg.archive_bytes) {
      $downloaded=$true;break
    }
    if($attempt -lt 3) { Start-Sleep -Seconds (5*$attempt) }
  }
  if(-not $downloaded) { throw 'Existing Drive archive download incomplete after bounded retries (access, quota or transport)' }
  Write-Host '[HULK/CLOUD-INPUT] Original archive byte length verified.'
  $stage='drive_archive_digest'
  # Read from the existing owner's Drive metadata. This identifies the
  # exact 7z generation before unpacking, in addition to the XEX and ARC
  # checks performed on the extracted original disc.
  $expectedArchive='2c73688e4d7875d080bfd8fe35fd8534cb07122dc39d477f74368e8d30c1fd05'
  $actualArchive=(Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
  if($actualArchive -ne $expectedArchive){throw 'Original Drive archive fingerprint mismatch'}
  $inputStatus['archive_sha256']=$actualArchive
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
  $stage='source_xex'
  $xex=@(Get-ChildItem -LiteralPath $data -Filter default.xex -File -Recurse)
  if($xex.Count -ne 1) { throw 'Extracted original executable count mismatch' }
  $actualXex=(Get-FileHash -LiteralPath $xex[0].FullName -Algorithm SHA256).Hash
  $observed=[ordered]@{xex_sha256=$actualXex;archives=[ordered]@{};index_candidates=@()}
  $fingerprintReport=Join-Path $report 'original-source-fingerprints.json'
  $observed | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $fingerprintReport -Encoding utf8
  if($actualXex -ne $cfg.xex_sha256) { throw 'Extracted USA executable fingerprint mismatch' }
  $gameRoot=$xex[0].Directory.FullName
  $stage='source_index'
  # Mirror Index::LoadPinnedUsaGraphicsArchive: BOTH exact original
  # index variants are supported by the renderer, not arbitrary regions.
  $indexPins=@('ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
               '46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820')
  $indexNames=@('INDEX.IND','indexXBOX360.ind','index(1).ind','index(2).ind')
  $indexes=@(Get-ChildItem -LiteralPath $gameRoot -File -Recurse |
    Where-Object {$_.Name -in $indexNames -and $_.Length -eq 534176})
  $families=@()
  foreach($index in $indexes) {
    $digest=(Get-FileHash -LiteralPath $index.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    $observed.index_candidates+=@{bytes=$index.Length;sha256=$digest;accepted=($digest -in $indexPins)}
    if($digest -notin $indexPins){continue}
    $dirs=@($index.Directory)
    if($index.Directory.Name -in @('USENGLISH','UKENGLISH')){$dirs+=@($index.Directory.Parent)}
    foreach($dir in $dirs) {
      $models=Join-Path $dir.FullName 'MODELS.ARC'
      $textures=Join-Path $dir.FullName 'TEXTURES.ARC'
      if(!(Test-Path -LiteralPath $models -PathType Leaf) -or !(Test-Path -LiteralPath $textures -PathType Leaf)){continue}
      $stream=$null
      foreach($name in @('TEXSTREAMS.ARC','TEXSTREAM.ARC','TexStreams.arc','TEXSTREA.ARC')) {
        $candidate=Join-Path $dir.FullName $name
        if(Test-Path -LiteralPath $candidate -PathType Leaf){$stream=$candidate;break}
      }
      $families+=@{index=$index.FullName;sha=$digest;models=$models;textures=$textures;streams=$stream}
    }
  }
  $observed | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $fingerprintReport -Encoding utf8
  if(!($observed.index_candidates | Where-Object {$_.accepted})){throw 'No supported original USA graphics index'}
  $stage='source_archive_family'
  # Prefer a complete family just as FindAutomaticArchives does. Never
  # select a stream archive from an unrelated directory.
  $family=$families | Where-Object {$_.streams} | Select-Object -First 1
  if(!$family){$family=$families | Select-Object -First 1}
  if(!$family){throw 'No coherent original graphics archive family'}
  $observed['usa_index_sha256']=$family.sha
  # Earlier local source archive hashes are recorded for comparison, not
  # universal disc pins. Only an explicitly supplied owner pin is a
  # mandatory full-file digest. The exact original index and XEX remain
  # mandatory; the runtime authenticates the indexed resource records.
  $stage='source_archive_fingerprints'
  $files=[ordered]@{'MODELS.ARC'=$family.models;'TEXTURES.ARC'=$family.textures}
  if($family.streams){$files['TEXSTREAMS.ARC']=$family.streams}
  $required=@{'MODELS.ARC'=$cfg.models_arc_sha256;'TEXTURES.ARC'=$cfg.textures_arc_sha256;'TEXSTREAMS.ARC'=$cfg.texstreams_arc_sha256}
  $reference=@{'MODELS.ARC'='dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c'}
  foreach($name in $files.Keys) {
    $file=Get-Item -LiteralPath $files[$name]
    if($file.Length -le 0){throw 'Empty original graphics archive'}
    $actual=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    $pin=$required[$name]
    $observed.archives[$name]=[ordered]@{bytes=$file.Length;sha256=$actual;reference_match=($actual -eq $reference[$name]);independent_pin_verified=($null -ne $pin -and $actual -eq $pin)}
    $observed | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $fingerprintReport -Encoding utf8
    if($null -ne $pin -and ($pin -notmatch '^[0-9a-fA-F]{64}$' -or $actual -ne $pin)){throw 'Explicit owner graphics archive fingerprint mismatch'}
  }
  if($cfg.texstreams_arc_sha256 -and !$family.streams){throw 'Explicitly pinned texture stream archive missing'}
  $stage='source_archive_ranges'
  # Reuse the existing EoR index parser to ensure every indexed graphics
  # resource lies within the same selected physical archive. No fake mips.
  & python (Join-Path $PSScriptRoot 'verify_hulk_cloud_archive_ranges.py') $family.index $family.models $family.textures $(if($family.streams){$family.streams}else{'-'})
  if($LASTEXITCODE -ne 0){throw 'Original graphics archive indexed ranges invalid'}
  $stage='source_gameplay_family'
  & python (Join-Path $PSScriptRoot 'verify_hulk_cloud_archive_ranges.py') --game-root $gameRoot
  if($LASTEXITCODE -ne 0){throw 'Original USA gameplay archive family mismatch'}
  $inputStatus.state='verified'
  Write-Host '[HULK/CLOUD-INPUT] Original USA XEX and coherent gameplay/graphics archive family verified.'
} catch {
  $inputStatus.state='failed'
  # Publish only a fixed stage identifier, not private paths, Drive IDs,
  # archive contents or raw transport errors. The detailed report remains private.
  Write-Host "[HULK/CLOUD-INPUT] Failed stage=$stage"
  throw
 } finally {
  # Fixed fields only: never serialize Drive identifiers, transport text,
  # private paths or original resource contents. Preserve the real stage
  # even if no game executable could be launched.
  $inputStatus.stage=$stage
  $inputStatus | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $report 'input-status.json') -Encoding utf8
  foreach($leaf in @('source.7z','disc','xdvdfs','xdvdfs.zip')) {
    Remove-Item -LiteralPath (Join-Path $Scratch $leaf) -Recurse -Force -ErrorAction SilentlyContinue
  }
  Remove-Item -LiteralPath (Join-Path $Scratch 'private-drive-source.json') -Force -ErrorAction SilentlyContinue
}
