# Source-only MSVC regression objects: one compile per shared translation unit
# within this job step. No persistent artifacts, no proprietary sources.
# Dot-source once in the regression step; keep every independent executable.
$script:HulkRegressionCl = (Get-Command cl.exe -CommandType Application -ErrorAction Stop).Source
$script:HulkRegressionObjectRoot = Join-Path $env:RUNNER_TEMP ("hulk-msvc-regression-" + [Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $script:HulkRegressionObjectRoot | Out-Null
$script:HulkRegressionObjects = @{}
$script:HulkRegressionHits = 0
$script:HulkRegressionShared = @(
  'native_port/src/eor_aot_draw_bridge.cpp'
  'native_port/src/eor_archive.cpp'
  'native_port/src/eor_font_pack.cpp'
  'native_port/src/eor_model_material_refs.cpp'
  'native_port/src/eor_model_resource.cpp'
  'native_port/src/eor_model_surface_materials.cpp'
  'native_port/src/eor_model_surfaces.cpp'
  'native_port/src/eor_native_attributes.cpp'
  'native_port/src/eor_native_raster.cpp'
  'native_port/src/eor_native_frame.cpp'
  'native_port/src/eor_native_lod.cpp'
  'native_port/src/eor_native_mesh_geometry.cpp'
  'native_port/src/eor_native_mesh_upload.cpp'
  'native_port/src/eor_original_model_upload.cpp'
  'native_port/src/eor_original_texture_gpu_layout.cpp'
  'native_port/src/eor_original_texture_mip_ranges.cpp'
  'native_port/src/eor_original_texture_streams.cpp'
  'native_port/src/eor_spirv_bank.cpp'
  'native_port/src/eor_spirv_texture_bindings.cpp'
  'native_port/src/eor_verified_sampler_bindings.cpp'
  'native_port/src/eor_xdk_draw_capture.cpp'
  'native_port/src/eor_xenos_texture_mips.cpp'
  'native_port/src/native_game_data_root_store.cpp'
)
function Invoke-HulkRegressionCl {
  # Accept the unchanged original cl.exe argument list, including splats.
  [string[]]$original = $args
  $flags = @('/nologo','/std:c++20','/EHsc','/W4','/WX','/utf-8')
  $canReuse = $original.Count -ge 8 -and -not $env:CL -and -not $env:_CL_
  if ($canReuse) {
    for ($i = 0; $i -lt $flags.Count; $i++) {
      if ($original[$i] -cne $flags[$i]) { $canReuse = $false; break }
    }
  }
  if ($canReuse) {
    $canReuse = $original[6].StartsWith('/Fe:', [StringComparison]::Ordinal) -and
      @($original[7..($original.Count-1)] | Where-Object {
        $_ -cnotmatch '^(native_port/src|ci)/[A-Za-z0-9_/]+[.]cpp$'
      }).Count -eq 0
  }
  if (-not $canReuse) {
    # Any nonstandard option, compile-only invocation or custom flag takes
    # the untouched path; never reuse an object with different semantics.
    & $script:HulkRegressionCl @original
    $global:LASTEXITCODE = $LASTEXITCODE
    return
  }
  $link = @($flags) + @($original[6])
  foreach ($source in $original[7..($original.Count-1)]) {
    if ($source -cnotin $script:HulkRegressionShared) {
      $link += $source
      continue
    }
    if (-not $script:HulkRegressionObjects.ContainsKey($source)) {
      $object = Join-Path $script:HulkRegressionObjectRoot (($source -replace '/', '_') + '.obj')
      & $script:HulkRegressionCl @flags /c $source "/Fo:$object"
      $rc = $LASTEXITCODE
      if ($rc -ne 0) { $global:LASTEXITCODE = $rc; return }
      if (-not (Test-Path -LiteralPath $object -PathType Leaf)) {
        throw 'MSVC shared regression compile did not produce an object'
      }
      $script:HulkRegressionObjects[$source] = $object
    } else {
      $script:HulkRegressionHits++
    }
    $link += $script:HulkRegressionObjects[$source]
  }
  & $script:HulkRegressionCl @link
  $global:LASTEXITCODE = $LASTEXITCODE
}
