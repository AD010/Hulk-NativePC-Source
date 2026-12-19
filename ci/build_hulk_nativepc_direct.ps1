[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$GameXex,
    [Parameter(Mandatory=$true)][string]$EorPack,
    [Parameter(Mandatory=$true)][string]$PcUiBank,
    [Parameter(Mandatory=$true)][string]$OutputZip,
    [Parameter(Mandatory=$true)][string]$SourceSha,
    [Parameter(Mandatory=$true)][string]$SourceTree
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$ProgressPreference = 'SilentlyContinue'
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$XexProject = Join-Path $RepoRoot 'native_port/recompiler'
$XexAssets = Join-Path $XexProject 'assets'
$BuildDir = Join-Path $env:RUNNER_TEMP 'hulk-nativepc-build'
$EorSource = Join-Path $env:RUNNER_TEMP 'hulk-direct-nativepc-eor-source'
$DiligentCommit = '074060cfd1db73064d7a18cf40df86af6531520c'
$DiligentRoot = Join-Path $env:RUNNER_TEMP 'hulk-diligent-core'
$ExpectedXex = '346A73690303F6633BFDAF9850E78793FE07CDBFB8F849B89FBEE320630B11F0'
$CpuBaseline = '-march=x86-64-v2 -mno-avx -mno-avx2'
$StagedProjectAssets = $false

function Invoke-Checked {
    param(
        [Parameter(Mandatory=$true)][string]$Executable,
        [Parameter(Mandatory=$true)][string[]]$Arguments,
        [string]$WorkingDirectory = $RepoRoot
    )
    Push-Location -LiteralPath $WorkingDirectory
    try {
        Write-Host ("RUN: " + $Executable + " " + ($Arguments -join ' '))
        & $Executable @Arguments
        $code = $LASTEXITCODE
        if ($code -ne 0) {
            throw ("Command failed with exit code " + $code + ": " + $Executable)
        }
    } finally {
        Pop-Location
    }
}

try {
    foreach ($command in @('git','cmake','ctest','ninja','clang-cl','clang++','python','dumpbin')) {
        if (-not (Get-Command $command -ErrorAction SilentlyContinue)) {
            throw ("Required Windows build tool is missing: " + $command)
        }
    }

    if (-not $env:RUNNER_TEMP) {
        throw 'RUNNER_TEMP is unavailable; a short Windows build workspace is required.'
    }
    # Ninja's MSVC /showIncludes dependency scanner rejected a 285-character
    # Diligent include path in the previous repository-local build tree.
    # Check the raw (not normalized) paths that appear in Ninja diagnostics
    # before downloading dependencies or starting the expensive compilation.
    $PathBudget = 240
    $PathWitnesses = [ordered]@{
        'Diligent include dependency' = $DiligentRoot + '\Graphics\GraphicsAccessories\interface\../../../Common/interface\../../Graphics/GraphicsEngine/interface\../../../Common/interface\../../Primitives/interface/DefineInterfaceHelperMacros.h'
        'Diligent object output' = $BuildDir + '\hulk_native_eor\hulk_native_eor_diligent\Graphics\GraphicsAccessories\CMakeFiles\Diligent-GraphicsAccessories.dir\src\ColorConversion.cpp.obj'
        'Diligent PDB output' = $BuildDir + '\hulk_native_eor\hulk_native_eor_diligent\Graphics\GraphicsAccessories\CMakeFiles\Diligent-GraphicsAccessories.dir\Diligent-GraphicsAccessories.pdb'
    }
    foreach ($entry in $PathWitnesses.GetEnumerator()) {
        if ($entry.Value.Length -ge $PathBudget) {
            throw ("Windows path budget exceeded for " + $entry.Key + ": " + $entry.Value.Length + " >= " + $PathBudget)
        }
        Write-Host ("[HULK/DIRECT-PATHS] " + $entry.Key + ": " + $entry.Value.Length + "/" + $PathBudget)
    }

    if ($SourceSha -notmatch '^[0-9a-f]{40}$' -or $SourceTree -notmatch '^[0-9a-f]{40}$') {
        throw 'Release source commit/tree provenance is invalid.'
    }
    if (-not (Test-Path -LiteralPath $GameXex -PathType Leaf)) {
        throw 'Authenticated USA build-input XEX is missing.'
    }
    $xexSha = (Get-FileHash -LiteralPath $GameXex -Algorithm SHA256).Hash.ToUpperInvariant()
    if ($xexSha -cne $ExpectedXex) {
        throw 'Direct NativePC requires the pinned original USA XEX.'
    }
    if (-not (Test-Path -LiteralPath $EorPack -PathType Leaf) -or
        -not (Test-Path -LiteralPath $PcUiBank -PathType Leaf)) {
        throw 'Authenticated EoR source pack or original PC UI bank is missing.'
    }

    # The authenticated USA XEX remains a private build-time PPC translation input.
    # Original Xbox DATA/ARC/IND is never staged into the NativePC runtime ZIP.
    if (Test-Path -LiteralPath $XexAssets) {
        if (@(Get-ChildItem -LiteralPath $XexAssets -Force).Count -ne 0) {
            throw 'Refusing to overlay a non-empty XEXRecomp image staging directory.'
        }
    } else {
        New-Item -ItemType Directory -Path $XexAssets -Force | Out-Null
    }
    $StagedProjectAssets = $true
    Copy-Item -LiteralPath $GameXex -Destination (Join-Path $XexAssets 'default.xex') -Force

    # The direct runtime and the existing NativePort EoR renderer use this
    # same pinned standalone DiligentCore source tree, not NativeX submodules.
    if (-not (Test-Path -LiteralPath (Join-Path $DiligentRoot '.git'))) {
        if (Test-Path -LiteralPath $DiligentRoot) {
            if (@(Get-ChildItem -LiteralPath $DiligentRoot -Force).Count -ne 0) {
                throw 'DiligentCore staging path exists but is not the expected git checkout.'
            }
            Remove-Item -LiteralPath $DiligentRoot -Force
        }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $DiligentRoot) | Out-Null
        Invoke-Checked 'git' @('clone','--no-checkout','https://github.com/DiligentGraphics/DiligentCore.git',$DiligentRoot)
    }
    Invoke-Checked 'git' @('-C',$DiligentRoot,'fetch','--depth','1','origin',$DiligentCommit)
    Invoke-Checked 'git' @('-C',$DiligentRoot,'checkout','--detach',$DiligentCommit)
    Invoke-Checked 'git' @('-C',$DiligentRoot,'submodule','update','--init','--recursive')
    $actualDiligent = (& git -C $DiligentRoot rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $actualDiligent -cne $DiligentCommit) {
        throw 'Standalone DiligentCore checkout does not match the reviewed Vulkan revision.'
    }

    # XEXRecomp requires the clang-cl MSVC frontend and the initialized Windows SDK.
    $cmakeArgs = @(
        '-S',$XexProject,'-B',$BuildDir,'-G','Ninja',
        '-DCMAKE_C_COMPILER=clang-cl',
        '-DCMAKE_CXX_COMPILER=clang-cl',
        '-DCMAKE_BUILD_TYPE=Release',
        "-DCMAKE_C_FLAGS=$CpuBaseline",
        "-DCMAKE_CXX_FLAGS=$CpuBaseline",
        '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
        '-DBUILD_TESTING=ON',
        '-DHULK_XEX_BUILD_RUNTIME=ON',
        '-DHULK_XEX_BUILD_CERTIFIED=OFF',
        "-DHULK_XEX_DILIGENT_SOURCE_DIR=$DiligentRoot"
    )
    if ($env:HULK_SCCACHE_EXE) {
        if (-not (Test-Path -LiteralPath $env:HULK_SCCACHE_EXE -PathType Leaf)) {
            throw 'Configured private sccache executable is missing.'
        }
        $cmakeArgs += "-DCMAKE_C_COMPILER_LAUNCHER=$($env:HULK_SCCACHE_EXE)"
        $cmakeArgs += "-DCMAKE_CXX_COMPILER_LAUNCHER=$($env:HULK_SCCACHE_EXE)"
    }

    # Never reuse a CMake generator/compiler cache from the previous ReX build.
    if (Test-Path -LiteralPath $BuildDir) {
        Remove-Item -LiteralPath $BuildDir -Recurse -Force
    }
    Invoke-Checked 'cmake' $cmakeArgs

    $compileDb = Join-Path $BuildDir 'compile_commands.json'
    if (-not (Test-Path -LiteralPath $compileDb -PathType Leaf)) {
        throw 'Direct XEXRecomp configure did not emit compile_commands.json.'
    }
    # Audit the actual generated commands, not just CMake source or properties.
    Invoke-Checked 'python' @('ci/replay_diligent_compile.py',$compileDb,'--audit-launcher-only')
    Invoke-Checked 'python' @('ci/test_hulk_nativepc_direct_paths.py')
    # Compile and execute the real C++ path-normalization regression on the
    # Windows runner. The Vulkan-only CMake branch returns before the generic
    # CTest registration block, so keep this gate explicit here.
    Invoke-Checked 'python' @('ci/test_hulk_game_data_root_layout.py')
    Invoke-Checked 'python' @('ci/test_hulk_xma2_context.py')
    Invoke-Checked 'python' @('ci/test_hulk_xma_packet_stream.py')
    Invoke-Checked 'python' @('ci/test_audit_hulk_cpu_baseline.py')
    Invoke-Checked 'python' @('ci/audit_hulk_cpu_baseline.py',$compileDb,$RepoRoot)
    Invoke-Checked 'python' @('ci/test_report_hulk_compiler_failure.py')
    Invoke-Checked 'python' @('ci/test_replay_diligent_compile.py')
    # Keep the Windows guest-memory boundary tied to the canonical
    # incredible_hulk target; stale pre-rename target expectations must fail
    # before the expensive Vulkan/XEX build stages start.
    Invoke-Checked 'python' @('ci/test_hulk_xex_context_bridge.py')
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_patch_sdk_static_dispatch.py')
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_patch_sdk_rtl_compare_memory.py')
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_patch_sdk_usa_kernel_imports.py')
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_patch_sdk_nt_pulse_signal_wait.py')
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_patch_sdk_xmsg_system_process_call.py')
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_hulk_eor_source_scope_hooks.py')
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_package_runtime.py')

    # Follow the previously used staged build order: validate the ABI first,
    # complete the XDK scanner, compile the PPC recompiler, generate the USA
    # translation units, and only then compile/link the final host executable.
    # Keeping these Ninja phases separate prevents the final host target from
    # launching the scanner, recompiler and thousands of generated units in one
    # unconstrained dependency wave.
    #
    # The production EoR Vulkan readback is still a hard gate before packaging.
    # Use two compiler workers for the heavy dependency graph; retry only the
    # pixel-test target serially if the hosted Windows runner loses a worker.
    try {
        Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_cloud_vulkan_pixel_test','--parallel','2')
    } catch {
        Write-Warning '[HULK/DILIGENT] Two-worker Vulkan pixel-test build failed; retrying the same target with one compiler process.'
        try {
            Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_cloud_vulkan_pixel_test','--parallel','1')
            Write-Host '[HULK/DILIGENT] Serial Vulkan pixel-test compile retry succeeded.'
        } catch {
            Write-Warning '[HULK/DILIGENT] Serial Ninja build failed; replaying the two failed DiligentCore compiler commands directly, without sccache.'
            Invoke-Checked 'python' @('ci/replay_diligent_compile.py',$compileDb)
            Write-Host '[HULK/DILIGENT] Direct clang-cl replay succeeded; retrying target link/build serially.'
            Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_cloud_vulkan_pixel_test','--parallel','1')
        }
    }
    $pixelCandidates = @(Get-ChildItem -LiteralPath $BuildDir -Filter 'hulk_cloud_vulkan_pixel_test.exe' -File -Recurse)
    if ($pixelCandidates.Count -ne 1) {
        throw ("Expected one linked production Vulkan pixel test, found " + $pixelCandidates.Count)
    }
    $rectLog = Join-Path $env:RUNNER_TEMP 'hulk-direct-nativepc-vulkan-readback.log'
    Invoke-Checked 'python' @(
        'ci/run_hulk_rectlist_gpu_preflight.py',
        '--exe',$pixelCandidates[0].FullName,
        '--pack',$EorPack,
        '--log',$rectLog
    )

    # Carry forward only source-authenticated initialization from a real prior
    # Present. The test exercises persistent target identity and Resolve gating.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_original_target_graph_test','--parallel','1')
    $targetGraphCandidates = @(Get-ChildItem -LiteralPath $BuildDir -Filter 'hulk_original_target_graph_test.exe' -File -Recurse)
    if ($targetGraphCandidates.Count -ne 1) {
        throw ("Expected one original target graph regression executable, found " + $targetGraphCandidates.Count)
    }
    try {
        Invoke-Checked $targetGraphCandidates[0].FullName @()
    } catch {
        Write-Host '[HULK/EOR-TARGET-CONTENT] regression_executable_failed; see private build log for bounded diagnostic.'
        throw
    }
    Write-Host '[HULK/EOR-TARGET-CONTENT] persistent Clear/Resolve initialization inherited only across exact target storage and successful Present.'

    # Test the actual native x64 Havok memory and serialized-packfile owner in
    # this direct Windows CMake configuration; no PPC object is constructed.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','eor_native_havok_heap_test','--parallel','1')
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','eor_native_havok_packfile_image_test','--parallel','1')
    Invoke-Checked 'ctest' @('--test-dir',$BuildDir,'-R','^eor_native_havok_(heap|packfile_image)_test','--output-on-failure')
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_xex_abi_tests','--parallel','2')
    Invoke-Checked 'ctest' @('--test-dir',$BuildDir,'-R','^hulk_xex_','--output-on-failure')

    # The USA scanner must finish before PPC recompilation. The custom target
    # performs the pinned symbol scan and verifies the original USA profile.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_xex_scan','--parallel','2')

    # Compile the pinned PPC-to-C++ recompiler as its own stage. A failure here
    # is now distinct from generated-source or final host compile/link failures.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','xex_recomp','--parallel','2')

    # Generated USA code must exist before the host link starts. The target
    # also rechecks the content-addressed override inventory and scanner stamp.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','recompile_incredible_hulk','--parallel','2')
    # Regression for the exact first-start guest trap: the USA import thunk
    # must survive code generation even though its VA is outside .text/.pdata.
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_hulk_import_thunk_codegen.py')

    # The canonical NativePC target and sole product executable are both
    # incredible_hulk / incredible_hulk.exe. The final host build consumes the
    # completed ABI, scanner, recompiler and codegen stages.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','incredible_hulk','--parallel','2')
    $exe = Join-Path $BuildDir 'incredible_hulk.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw 'Unified direct runtime did not link incredible_hulk.exe.'
    }
    if (Test-Path -LiteralPath (Join-Path $BuildDir 'HulkXexNative.exe')) {
        throw 'A second HulkXexNative.exe product was generated.'
    }

    if (Test-Path -LiteralPath $EorSource) {
        Remove-Item -LiteralPath $EorSource -Recurse -Force
    }
    Invoke-Checked 'python' @(
        'ci/stage_hulk_private_eor_pack.py',
        '--extract-pack',$EorPack,
        '--output-directory',$EorSource
    )
    Copy-Item -LiteralPath $PcUiBank -Destination (Join-Path $EorSource 'HEORPCU1.bin') -Force

    if (-not $env:VCToolsRedistDir) {
        throw 'MSVC VCToolsRedistDir is unavailable for app-local CRT staging.'
    }
    $crt = Join-Path $env:VCToolsRedistDir 'x64/Microsoft.VC143.CRT'
    foreach ($name in @('msvcp140.dll','msvcp140_atomic_wait.dll','vcruntime140.dll','vcruntime140_1.dll')) {
        if (-not (Test-Path -LiteralPath (Join-Path $crt $name) -PathType Leaf)) {
            throw ("Required x64 VC143 CRT redistributable is missing: " + $name)
        }
    }

    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $OutputZip) | Out-Null
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_runtime.py',
        '--build',$BuildDir,
        '--crt',$crt,
        '--project',$XexProject,
        '--output',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree,
        '--eor-source',$EorSource
    )
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_runtime.py',
        '--verify-archive',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree
    )

    $auditRoot = Join-Path $env:RUNNER_TEMP 'hulk-direct-nativepc-import-audit'
    if (Test-Path -LiteralPath $auditRoot) {
        Remove-Item -LiteralPath $auditRoot -Recurse -Force
    }
    Expand-Archive -LiteralPath $OutputZip -DestinationPath $auditRoot -Force
    Invoke-Checked 'python' @('ci/audit_hulk_runtime_imports.py',$auditRoot,'--strict')
    Write-Host '[HULK/NATIVEPC-DIRECT] Static USA guest, production EoR Vulkan, USA data, EoR banks, PE imports and manifest verified.'
} finally {
    if ($StagedProjectAssets -and (Test-Path -LiteralPath $XexAssets)) {
        Remove-Item -LiteralPath $XexAssets -Recurse -Force
    }
}
,'--output-on-failure')
    Write-Host '[HULK/NATIVE-HAVOK-OWNER] native heap and immutable packfile ownership regressions passed.'

    # ABI tests precede every scanner/codegen action and keep assertions active
    # in Release. Do not fold these into the final host build.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_xex_abi_tests','--parallel','2')
    Invoke-Checked 'ctest' @('--test-dir',$BuildDir,'-R','^hulk_xex_','--output-on-failure')

    # The USA scanner must finish before PPC recompilation. The custom target
    # performs the pinned symbol scan and verifies the original USA profile.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_xex_scan','--parallel','2')

    # Compile the pinned PPC-to-C++ recompiler as its own stage. A failure here
    # is now distinct from generated-source or final host compile/link failures.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','xex_recomp','--parallel','2')

    # Generated USA code must exist before the host link starts. The target
    # also rechecks the content-addressed override inventory and scanner stamp.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','recompile_incredible_hulk','--parallel','2')
    # Regression for the exact first-start guest trap: the USA import thunk
    # must survive code generation even though its VA is outside .text/.pdata.
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_hulk_import_thunk_codegen.py')

    # The canonical NativePC target and sole product executable are both
    # incredible_hulk / incredible_hulk.exe. The final host build consumes the
    # completed ABI, scanner, recompiler and codegen stages.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','incredible_hulk','--parallel','2')
    $exe = Join-Path $BuildDir 'incredible_hulk.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw 'Unified direct runtime did not link incredible_hulk.exe.'
    }
    if (Test-Path -LiteralPath (Join-Path $BuildDir 'HulkXexNative.exe')) {
        throw 'A second HulkXexNative.exe product was generated.'
    }

    if (Test-Path -LiteralPath $EorSource) {
        Remove-Item -LiteralPath $EorSource -Recurse -Force
    }
    Invoke-Checked 'python' @(
        'ci/stage_hulk_private_eor_pack.py',
        '--extract-pack',$EorPack,
        '--output-directory',$EorSource
    )
    Copy-Item -LiteralPath $PcUiBank -Destination (Join-Path $EorSource 'HEORPCU1.bin') -Force

    if (-not $env:VCToolsRedistDir) {
        throw 'MSVC VCToolsRedistDir is unavailable for app-local CRT staging.'
    }
    $crt = Join-Path $env:VCToolsRedistDir 'x64/Microsoft.VC143.CRT'
    foreach ($name in @('msvcp140.dll','msvcp140_atomic_wait.dll','vcruntime140.dll','vcruntime140_1.dll')) {
        if (-not (Test-Path -LiteralPath (Join-Path $crt $name) -PathType Leaf)) {
            throw ("Required x64 VC143 CRT redistributable is missing: " + $name)
        }
    }

    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $OutputZip) | Out-Null
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_runtime.py',
        '--build',$BuildDir,
        '--crt',$crt,
        '--project',$XexProject,
        '--output',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree,
        '--eor-source',$EorSource
    )
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_runtime.py',
        '--verify-archive',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree
    )

    $auditRoot = Join-Path $env:RUNNER_TEMP 'hulk-direct-nativepc-import-audit'
    if (Test-Path -LiteralPath $auditRoot) {
        Remove-Item -LiteralPath $auditRoot -Recurse -Force
    }
    Expand-Archive -LiteralPath $OutputZip -DestinationPath $auditRoot -Force
    Invoke-Checked 'python' @('ci/audit_hulk_runtime_imports.py',$auditRoot,'--strict')
    Write-Host '[HULK/NATIVEPC-DIRECT] Static USA guest, production EoR Vulkan, USA data, EoR banks, PE imports and manifest verified.'
} finally {
    if ($StagedProjectAssets -and (Test-Path -LiteralPath $XexAssets)) {
        Remove-Item -LiteralPath $XexAssets -Recurse -Force
    }
}
,'--output-on-failure')
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_xex_abi_tests','--parallel','2')
    Invoke-Checked 'ctest' @('--test-dir',$BuildDir,'-R','^hulk_xex_','--output-on-failure')

    # The USA scanner must finish before PPC recompilation. The custom target
    # performs the pinned symbol scan and verifies the original USA profile.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_xex_scan','--parallel','2')

    # Compile the pinned PPC-to-C++ recompiler as its own stage. A failure here
    # is now distinct from generated-source or final host compile/link failures.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','xex_recomp','--parallel','2')

    # Generated USA code must exist before the host link starts. The target
    # also rechecks the content-addressed override inventory and scanner stamp.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','recompile_incredible_hulk','--parallel','2')
    # Regression for the exact first-start guest trap: the USA import thunk
    # must survive code generation even though its VA is outside .text/.pdata.
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_hulk_import_thunk_codegen.py')

    # The canonical NativePC target and sole product executable are both
    # incredible_hulk / incredible_hulk.exe. The final host build consumes the
    # completed ABI, scanner, recompiler and codegen stages.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','incredible_hulk','--parallel','2')
    $exe = Join-Path $BuildDir 'incredible_hulk.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw 'Unified direct runtime did not link incredible_hulk.exe.'
    }
    if (Test-Path -LiteralPath (Join-Path $BuildDir 'HulkXexNative.exe')) {
        throw 'A second HulkXexNative.exe product was generated.'
    }

    if (Test-Path -LiteralPath $EorSource) {
        Remove-Item -LiteralPath $EorSource -Recurse -Force
    }
    Invoke-Checked 'python' @(
        'ci/stage_hulk_private_eor_pack.py',
        '--extract-pack',$EorPack,
        '--output-directory',$EorSource
    )
    Copy-Item -LiteralPath $PcUiBank -Destination (Join-Path $EorSource 'HEORPCU1.bin') -Force

    if (-not $env:VCToolsRedistDir) {
        throw 'MSVC VCToolsRedistDir is unavailable for app-local CRT staging.'
    }
    $crt = Join-Path $env:VCToolsRedistDir 'x64/Microsoft.VC143.CRT'
    foreach ($name in @('msvcp140.dll','msvcp140_atomic_wait.dll','vcruntime140.dll','vcruntime140_1.dll')) {
        if (-not (Test-Path -LiteralPath (Join-Path $crt $name) -PathType Leaf)) {
            throw ("Required x64 VC143 CRT redistributable is missing: " + $name)
        }
    }

    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $OutputZip) | Out-Null
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_runtime.py',
        '--build',$BuildDir,
        '--crt',$crt,
        '--project',$XexProject,
        '--output',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree,
        '--eor-source',$EorSource
    )
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_runtime.py',
        '--verify-archive',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree
    )

    $auditRoot = Join-Path $env:RUNNER_TEMP 'hulk-direct-nativepc-import-audit'
    if (Test-Path -LiteralPath $auditRoot) {
        Remove-Item -LiteralPath $auditRoot -Recurse -Force
    }
    Expand-Archive -LiteralPath $OutputZip -DestinationPath $auditRoot -Force
    Invoke-Checked 'python' @('ci/audit_hulk_runtime_imports.py',$auditRoot,'--strict')
    Write-Host '[HULK/NATIVEPC-DIRECT] Static USA guest, production EoR Vulkan, USA data, EoR banks, PE imports and manifest verified.'
} finally {
    if ($StagedProjectAssets -and (Test-Path -LiteralPath $XexAssets)) {
        Remove-Item -LiteralPath $XexAssets -Recurse -Force
    }
}
,'--output-on-failure')
    Write-Host '[HULK/NATIVE-HAVOK-OWNER] native heap and immutable packfile ownership regressions passed.'

    # ABI tests precede every scanner/codegen action and keep assertions active
    # in Release. Do not fold these into the final host build.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_xex_abi_tests','--parallel','2')
    Invoke-Checked 'ctest' @('--test-dir',$BuildDir,'-R','^hulk_xex_','--output-on-failure')

    # The USA scanner must finish before PPC recompilation. The custom target
    # performs the pinned symbol scan and verifies the original USA profile.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_xex_scan','--parallel','2')

    # Compile the pinned PPC-to-C++ recompiler as its own stage. A failure here
    # is now distinct from generated-source or final host compile/link failures.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','xex_recomp','--parallel','2')

    # Generated USA code must exist before the host link starts. The target
    # also rechecks the content-addressed override inventory and scanner stamp.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','recompile_incredible_hulk','--parallel','2')
    # Regression for the exact first-start guest trap: the USA import thunk
    # must survive code generation even though its VA is outside .text/.pdata.
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_hulk_import_thunk_codegen.py')

    # The canonical NativePC target and sole product executable are both
    # incredible_hulk / incredible_hulk.exe. The final host build consumes the
    # completed ABI, scanner, recompiler and codegen stages.
    Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','incredible_hulk','--parallel','2')
    $exe = Join-Path $BuildDir 'incredible_hulk.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw 'Unified direct runtime did not link incredible_hulk.exe.'
    }
    if (Test-Path -LiteralPath (Join-Path $BuildDir 'HulkXexNative.exe')) {
        throw 'A second HulkXexNative.exe product was generated.'
    }

    if (Test-Path -LiteralPath $EorSource) {
        Remove-Item -LiteralPath $EorSource -Recurse -Force
    }
    Invoke-Checked 'python' @(
        'ci/stage_hulk_private_eor_pack.py',
        '--extract-pack',$EorPack,
        '--output-directory',$EorSource
    )
    Copy-Item -LiteralPath $PcUiBank -Destination (Join-Path $EorSource 'HEORPCU1.bin') -Force

    if (-not $env:VCToolsRedistDir) {
        throw 'MSVC VCToolsRedistDir is unavailable for app-local CRT staging.'
    }
    $crt = Join-Path $env:VCToolsRedistDir 'x64/Microsoft.VC143.CRT'
    foreach ($name in @('msvcp140.dll','msvcp140_atomic_wait.dll','vcruntime140.dll','vcruntime140_1.dll')) {
        if (-not (Test-Path -LiteralPath (Join-Path $crt $name) -PathType Leaf)) {
            throw ("Required x64 VC143 CRT redistributable is missing: " + $name)
        }
    }

    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $OutputZip) | Out-Null
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_runtime.py',
        '--build',$BuildDir,
        '--crt',$crt,
        '--project',$XexProject,
        '--output',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree,
        '--eor-source',$EorSource
    )
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_runtime.py',
        '--verify-archive',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree
    )

    $auditRoot = Join-Path $env:RUNNER_TEMP 'hulk-direct-nativepc-import-audit'
    if (Test-Path -LiteralPath $auditRoot) {
        Remove-Item -LiteralPath $auditRoot -Recurse -Force
    }
    Expand-Archive -LiteralPath $OutputZip -DestinationPath $auditRoot -Force
    Invoke-Checked 'python' @('ci/audit_hulk_runtime_imports.py',$auditRoot,'--strict')
    Write-Host '[HULK/NATIVEPC-DIRECT] Static USA guest, production EoR Vulkan, USA data, EoR banks, PE imports and manifest verified.'
} finally {
    if ($StagedProjectAssets -and (Test-Path -LiteralPath $XexAssets)) {
        Remove-Item -LiteralPath $XexAssets -Recurse -Force
    }
}
