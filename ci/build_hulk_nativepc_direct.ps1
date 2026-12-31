[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$GameXex,
    [Parameter(Mandatory=$true)][string]$EorPack,
    [Parameter(Mandatory=$true)][string]$PcUiBank,
    [Parameter(Mandatory=$true)][string]$OutputZip,
    [Parameter(Mandatory=$true)][string]$SourceSha,
    [Parameter(Mandatory=$true)][string]$SourceTree,
    [switch]$AllowXexRecompQaCandidate
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$ProgressPreference = 'SilentlyContinue'
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

# This script still compiles and executes the USA PPC guest through XEXRecomp.
# It is retained only for explicitly requested developer/research QA. The
# NativePC release workflow must never invoke it as a finished native build.
if (-not $AllowXexRecompQaCandidate) {
    throw 'Blocked: this builder embeds and executes the USA XEX guest and requires Xbox-format runtime services. It is not a zero-Xbox NativePC build. Use -AllowXexRecompQaCandidate only for explicit developer QA; do not package its output as the finished port.'
}
$XexProject = Join-Path $RepoRoot 'native_port/recompiler'
$XexAssets = Join-Path $XexProject 'assets'
$BuildDir = Join-Path $env:RUNNER_TEMP 'hulk-nativepc-build'
$EorSource = Join-Path $env:RUNNER_TEMP 'hulk-direct-nativepc-eor-source'
$DiligentCommit = '074060cfd1db73064d7a18cf40df86af6531520c'
$DiligentRoot = if ($env:HULK_NATIVE_DILIGENT_SOURCE_DIR) {
    (Resolve-Path -LiteralPath $env:HULK_NATIVE_DILIGENT_SOURCE_DIR).Path
} else {
    Join-Path $env:RUNNER_TEMP 'hulk-diligent-core'
}
$ExpectedXex = '346A73690303F6633BFDAF9850E78793FE07CDBFB8F849B89FBEE320630B11F0'
$CpuBaseline = '-march=x86-64 -mno-avx -mno-avx2'
$StagedProjectAssets = $false

. (Join-Path $PSScriptRoot 'hulk_native_process_capture.ps1')

function Invoke-Checked {
    param(
        [Parameter(Mandatory=$true)][string]$Executable,
        [Parameter(Mandatory=$true)][AllowEmptyCollection()][string[]]$Arguments,
        [string]$WorkingDirectory = $RepoRoot
    )
    Push-Location -LiteralPath $WorkingDirectory
    try {
        Write-Host ("RUN: " + $Executable + " " + ($Arguments -join ' '))
        $stageArgs = @($Arguments | Where-Object {
            $_ -notmatch '^[A-Z]:\\'
        } | Select-Object -First 4)
        Write-Host ("[HULK/DIRECT-STAGE] command-start executable=" + $Executable +
            " args=" + ($stageArgs -join ' '))

        # Do not invoke native stderr through PowerShell's error stream. In Windows PowerShell 5.1,
        # stderr records can interrupt array capture before $LASTEXITCODE is read.
        $captured = Invoke-CapturedNativeProcess -Executable $Executable -Arguments $Arguments -WorkingDirectory (Get-Location).Path
        $code = [int]$captured.ExitCode
        $output = @($captured.Output)
        if ($code -ne 0) {
            Write-Host ("[HULK/DIRECT-STAGE] command-failed executable=" +
                $Executable + " exit=" + $code + " output-lines=" + $output.Count)
            # Compiler output can contain thousands of routine warnings before
            # the first hard error. Never stop after the first 50 matches: that
            # used to hide the actual CMake/Ninja failure behind clang-cl /MP noise.
            $diagnosticPattern = '(?i)(Traceback \(most recent call last\)|AssertionError|ImportError|ModuleNotFoundError|FAILED \(|Ran [0-9]+ tests?|CMake Error|CMake Warning|Could NOT|fatal error:|fatal:|error:|warning:|note:|FAILED:|ninja: error:|undefined reference|unresolved external|linker command failed|exception|not found|did not create|failed at line|Error:)'
            $criticalPattern = '(?i)(Traceback \(most recent call last\)|AssertionError|ImportError|ModuleNotFoundError|FAILED \(|CMake Error|Could NOT|fatal error:|fatal:|error:|FAILED:|ninja: error:|undefined reference|unresolved external|linker command failed|exception|not found|did not create|failed at line|Error:)'
            $diagnostics = @($output | ForEach-Object { [string]$_ } |
                Where-Object { $_ -match $diagnosticPattern })
            $critical = @($diagnostics | Where-Object {
                $_ -match $criticalPattern -and $_ -notmatch '(?i)\bwarning\b|\bnote\s*:'
            })
            if ($critical.Count -gt 0) {
                foreach ($line in ($critical | Select-Object -Last 80)) {
                    $safe = $line -replace '(?i)[A-Z]:\\[^\\\s:]+(?:\\[^\\\s:]+)*', '<absolute-path>'
                    Write-Host ("[HULK/DIRECT-STAGE] failure-output " + $safe)
                }
            } elseif ($diagnostics.Count -gt 0) {
                foreach ($line in ($diagnostics | Select-Object -Last 40)) {
                    $safe = $line -replace '(?i)[A-Z]:\\[^\\\s:]+(?:\\[^\\\s:]+)*', '<absolute-path>'
                    Write-Host ("[HULK/DIRECT-STAGE] failure-output " + $safe)
                }
            }
            # Always retain the final command context; this includes Ninja's
            # terminal summary and the compiler's final note after its errors.
            foreach ($item in ($output | Select-Object -Last 24)) {
                $line = [string]$item
                $safe = $line -replace '(?i)[A-Z]:\\[^\\\s:]+(?:\\[^\\\s:]+)*', '<absolute-path>'
                Write-Host ("[HULK/DIRECT-STAGE] failure-context " + $safe)
            }
            throw ("Command failed with exit code " + $code + ": " + $Executable)
        }
        Write-Host ("[HULK/DIRECT-STAGE] command-complete executable=" + $Executable)
    } finally {
        Pop-Location
    }
}

function Invoke-CheckedWithSafeDiagnostics {
    param(
        [Parameter(Mandatory=$true)][string]$Executable,
        [Parameter(Mandatory=$true)][AllowEmptyCollection()][string[]]$Arguments,
        [Parameter(Mandatory=$true)][string]$FailureLabel,
        [string]$WorkingDirectory = $RepoRoot
    )
    Push-Location -LiteralPath $WorkingDirectory
    try {
        Write-Host ("RUN: " + $Executable + " " + ($Arguments -join ' '))
        $captured = Invoke-CapturedNativeProcess -Executable $Executable -Arguments $Arguments -WorkingDirectory (Get-Location).Path
        $code = [int]$captured.ExitCode
        $output = @($captured.Output)
        if ($code -ne 0) {
            $reported = 0
            foreach ($item in $output) {
                $line = [string]$item
                if ($line -match '(?i)(CMake Error|CMake Warning|Could NOT|Could not|fatal error:|fatal:|error:|warning:|note:|FAILED:|ninja: error:|undefined reference|unresolved external|linker command failed|RPC failed|SSL certificate|unable to access|Failed to connect|Native Havok CPU job queue regression failed at line)') {
                    # Preserve source file/line and diagnostic text, but remove
                    # runner-specific absolute paths and environment locations.
                    $safe = $line -replace '(?i)[A-Z]:\\[^\s:]+', '<absolute-path>'
                    Write-Host ("[HULK/NATIVE-COMPILE] " + $safe)
                    $reported++
                    if ($reported -ge 40) { break }
                }
            }
            if ($reported -eq 0) {
                Write-Host ("[HULK/NATIVE-COMPILE] no allowlisted diagnostic lines; output-lines=" + $output.Count)
                foreach ($item in ($output | Select-Object -Last 8)) {
                    $line = [string]$item
                    $safe = $line -replace '(?i)[A-Z]:\\[^\s:]+', '<absolute-path>'
                    Write-Host ("[HULK/NATIVE-COMPILE-CONTEXT] " + $safe)
                }
            }
            throw ($FailureLabel + " failed with exit code " + $code)
        }
    } finally {
        Pop-Location
    }
}

function Write-SafeNativePcSessionCtestFailures {
    $failedLog = Join-Path $NativePcGraphBuildDir 'Testing/Temporary/LastTestsFailed.log'
    if (-not (Test-Path -LiteralPath $failedLog -PathType Leaf)) {
        Write-Host '[HULK/NATIVEPC-CTEST-FAIL] failed-test=unavailable'
        return
    }
    $allowed = @(
        'eor_native_pc_game_runtime_link_test',
        'eor_native_pc_original_arc_runtime_test',
        'eor_native_pc_archive_source_test',
        'eor_native_dataset_reference_resolver_test',
        'eor_native_original_class_catalog_test',
        'eor_native_pc_texture_source_test',
        'eor_native_scene_submission_test',
        'eor_native_world_stream_test'
    )
    $reported = @()
    foreach ($line in Get-Content -LiteralPath $failedLog -ErrorAction Stop) {
        if ($line -match '^\s*\d+\s*:\s*([A-Za-z0-9_]+)\s*$') {
            $name = $Matches[1]
            if ($allowed -contains $name) { $reported += $name }
        }
    }
    if ($reported.Count) {
        foreach ($name in ($reported | Sort-Object -Unique)) {
            Write-Host ("[HULK/NATIVEPC-CTEST-FAIL] failed-test=" + $name)
        }
    } else {
        Write-Host '[HULK/NATIVEPC-CTEST-FAIL] failed-test=unclassified'
    }
}

function Write-SafeNativeHavokCtestFailures {
    $failedLog = Join-Path $BuildDir 'Testing/Temporary/LastTestsFailed.log'
    if (-not (Test-Path -LiteralPath $failedLog -PathType Leaf)) {
        Write-Host '[HULK/CTEST-FAIL] failed-test=unavailable'
        return
    }
    $allowed = @(
        'eor_native_havok_heap_test',
        'eor_native_havok_backend_test',
        'eor_native_havok_packfile_image_test',
        'eor_native_havok_scheduler_test',
        'eor_native_havok_fixed_provider_test',
        'eor_native_havok_worker_context_test',
        'eor_native_havok_thread_memory_test',
        'eor_native_havok_job_queue_test'
    )
    $reported = @()
    foreach ($line in Get-Content -LiteralPath $failedLog -ErrorAction Stop) {
        if ($line -match '^\s*\d+\s*:\s*([A-Za-z0-9_]+)\s*$') {
            $name = $Matches[1]
            if ($allowed -contains $name) { $reported += $name }
        }
    }
    if ($reported.Count) {
        foreach ($name in ($reported | Sort-Object -Unique)) {
            Write-Host ("[HULK/CTEST-FAIL] failed-test=" + $name)
        }
    } else {
        Write-Host '[HULK/CTEST-FAIL] failed-test=unclassified'
    }

    # CTest's console summary names a failed test but omits its process stderr.
    # LastTest.log retains the exact test output (including case/line assertions).
    # Emit only the failed test block, bounded and path-scrubbed.
    $detailLog = Join-Path $BuildDir 'Testing/Temporary/LastTest.log'
    if (-not (Test-Path -LiteralPath $detailLog -PathType Leaf)) {
        Write-Host '[HULK/CTEST-DIAGNOSTIC] last-test-log=unavailable'
        return
    }
    $detailText = Get-Content -LiteralPath $detailLog -Raw -ErrorAction Stop
    foreach ($name in ($reported | Sort-Object -Unique)) {
        $marker = "Test: " + $name
        $start = $detailText.IndexOf($marker, [StringComparison]::Ordinal)
        if ($start -lt 0) {
            Write-Host ("[HULK/CTEST-DIAGNOSTIC] test-block-missing=" + $name)
            continue
        }
        $next = $detailText.IndexOf("Test: ", $start + $marker.Length, [StringComparison]::Ordinal)
        $block = if ($next -gt $start) { $detailText.Substring($start, $next - $start) } else { $detailText.Substring($start) }
        $lines = @($block -split '\r?\n')
        $outputIndex = -1
        for ($index = 0; $index -lt $lines.Count; $index++) {
            if ($lines[$index] -match '^\s*Output:\s*
function Write-SafeNativeXexCtestFailures {
    $failedLog = Join-Path $BuildDir 'Testing/Temporary/LastTestsFailed.log'
    if (-not (Test-Path -LiteralPath $failedLog -PathType Leaf)) {
        Write-Host '[HULK/XEX-CTEST-FAIL] failed-test=unavailable'
        return
    }
    $reported = @()
    foreach ($line in Get-Content -LiteralPath $failedLog -ErrorAction Stop) {
        if ($line -match '^\s*\d+\s*:\s*(hulk_xex_[A-Za-z0-9_]+)\s*$') {
            $reported += $Matches[1]
        }
    }
    if ($reported.Count) {
        foreach ($name in ($reported | Sort-Object -Unique)) {
            Write-Host ("[HULK/XEX-CTEST-FAIL] failed-test=" + $name)
        }
    } else {
        Write-Host '[HULK/XEX-CTEST-FAIL] failed-test=unclassified'
    }
}

try {
    Write-Host '[HULK/DIRECT-STAGE] entered-builder'
    foreach ($command in @('git','cmake','ctest','ninja','clang-cl','clang++','python','dumpbin')) {
        if (-not (Get-Command $command -ErrorAction SilentlyContinue)) {
            throw ("Required Windows build tool is missing: " + $command)
        }
    }

    Write-Host '[HULK/DIRECT-STAGE] toolchain-check-passed'
    if (-not $env:RUNNER_TEMP) {
        throw 'RUNNER_TEMP is unavailable; a short Windows build workspace is required.'
    }
    Write-Host '[HULK/DIRECT-STAGE] runner-temp-validated'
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

    Write-Host '[HULK/DIRECT-STAGE] path-budget-passed'
    # Compile and execute the source-derived x64 Havok thread-memory owner
    # before any Xbox/XEX SDK configure, codegen or game build. This keeps the
    # worker-stack/cache regression independently verifiable even though the
    # transitional executable is intentionally rejected by the zero-Xbox gate.
    $NativeHavokSource = Join-Path $RepoRoot 'native_port/src'
    Write-Host '[HULK/DIRECT-STAGE] starting-thread-memory-test'
    $NativeHavokTest = Join-Path $RepoRoot 'ci/eor_native_havok_thread_memory_test.cpp'
    $NativeHavokExe = Join-Path $env:RUNNER_TEMP 'eor-native-havok-thread-memory-test.exe'
    Invoke-CheckedWithSafeDiagnostics 'clang++' @(
        '-std=c++23','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',
        '-I',$NativeHavokSource,
        $NativeHavokTest,
        (Join-Path $NativeHavokSource 'eor_havok_native_memory_context.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_packfile_image.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_packfile.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_thread_memory.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_backend.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_heap.cpp'),
        '-o',$NativeHavokExe
    ) -FailureLabel 'Native x64 Havok thread-memory regression compile'
    Invoke-CheckedWithSafeDiagnostics $NativeHavokExe @() -FailureLabel 'Native x64 Havok thread-memory regression execution'
    Write-Host '[HULK/NATIVE-HAVOK-STACK] x64 cache ownership, worker stack prefix, setStackArea, overflow/underflow and bump allocation regressions passed.'
    Write-Host '[HULK/DIRECT-STAGE] thread-memory-test-passed'

    # Also compile the real root provider/context composition and its
    # provider/heap/TLS regressions independently of the transitional EXE.
    $NativeHavokProviderTest = Join-Path $RepoRoot 'ci/eor_native_havok_fixed_provider_test.cpp'
    Write-Host '[HULK/DIRECT-STAGE] starting-root-provider-test'
    $NativeHavokProviderExe = Join-Path $env:RUNNER_TEMP 'eor-native-havok-root-provider-test.exe'
    $NativeHavokProviderArguments = @(
        '-std=c++23','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',
        '-I',$NativeHavokSource,
        $NativeHavokProviderTest,
        (Join-Path $NativeHavokSource 'eor_havok_native_memory_context.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_packfile_image.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_packfile.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_thread_memory.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_backend.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_heap.cpp'),
        '-o',$NativeHavokProviderExe
    )
    Write-Host '[HULK/DIRECT-STAGE] root-provider-arguments-built'
    Invoke-CheckedWithSafeDiagnostics 'clang++' $NativeHavokProviderArguments -FailureLabel 'Native x64 Havok root-provider regression compile'
    Write-Host '[HULK/DIRECT-STAGE] root-provider-compile-passed'
    Invoke-CheckedWithSafeDiagnostics $NativeHavokProviderExe @() -FailureLabel 'Native x64 Havok root-provider regression execution'
    Write-Host '[HULK/NATIVE-HAVOK-ROOT] fixed provider, 26 MiB root context, root TLS owner and root stack regressions passed.'
    Write-Host '[HULK/DIRECT-STAGE] root-provider-test-passed'

    # Exercise the source-derived CPU queue independently before XEX SDK configure.
    $NativeHavokQueueTest = Join-Path $RepoRoot 'ci/eor_native_havok_job_queue_test.cpp'
    $NativeHavokQueueExe = Join-Path $env:RUNNER_TEMP 'eor-native-havok-job-queue-test.exe'
    $NativeHavokQueueArguments = @(
        '-std=c++23','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',
        '-I',$NativeHavokSource,
        $NativeHavokQueueTest,
        (Join-Path $NativeHavokSource 'eor_havok_native_job_queue.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_finish_dispatch.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_job_pop_dispatch.cpp'),
        # These two owners are part of hulk_native_core and are referenced by
        # the real queue/pop dispatcher; the standalone regression must link
        # the same source closure as the production core.
        (Join-Path $NativeHavokSource 'eor_havok_native_dynamic_job_batch.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_solver_export.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_motion_accumulator.cpp'),
        '-o',$NativeHavokQueueExe
    )
    Write-Host '[HULK/DIRECT-STAGE] native-job-queue-arguments-built'
    Write-Host '[HULK/DIRECT-STAGE] starting-native-job-queue-test'
    Invoke-CheckedWithSafeDiagnostics 'clang++' $NativeHavokQueueArguments -FailureLabel 'Native x64 Havok CPU job-queue regression compile'
    Write-Host '[HULK/DIRECT-STAGE] native-job-queue-compile-passed'
    Invoke-CheckedWithSafeDiagnostics $NativeHavokQueueExe @() -FailureLabel 'Native x64 Havok CPU job-queue regression execution'
    Write-Host '[HULK/NATIVE-HAVOK-QUEUE] ring growth, CPU priority rules, pop/finish callbacks, active-job accounting and worker wake-up regressions passed.'
    Write-Host '[HULK/DIRECT-STAGE] native-job-queue-test-passed'

    $sourceShaValid = $SourceSha -match '^[0-9a-f]{40}$'
    $sourceTreeValid = $SourceTree -match '^[0-9a-f]{40}$'
    Write-Host ("[HULK/DIRECT-STAGE] provenance-check sha-valid=" + $sourceShaValid + " tree-valid=" + $sourceTreeValid)
    if (-not $sourceShaValid -or -not $sourceTreeValid) {
        throw 'Release source commit/tree provenance is invalid.'
    }
    Write-Host '[HULK/DIRECT-STAGE] provenance-check-passed'

    $gameXexExists = Test-Path -LiteralPath $GameXex -PathType Leaf
    Write-Host ("[HULK/DIRECT-STAGE] USA-XEX-input exists=" + $gameXexExists)
    if (-not $gameXexExists) {
        throw 'Authenticated USA build-input XEX is missing.'
    }
    $xexSha = (Get-FileHash -LiteralPath $GameXex -Algorithm SHA256).Hash.ToUpperInvariant()
    Write-Host ("[HULK/DIRECT-STAGE] USA-XEX-sha-matches=" + ($xexSha -ceq $ExpectedXex))
    if ($xexSha -cne $ExpectedXex) {
        throw 'Direct NativePC requires the pinned original USA XEX.'
    }
    Write-Host '[HULK/DIRECT-STAGE] USA-XEX-authentication-passed'

    $eorPackExists = Test-Path -LiteralPath $EorPack -PathType Leaf
    $pcUiExists = Test-Path -LiteralPath $PcUiBank -PathType Leaf
    Write-Host ("[HULK/DIRECT-STAGE] EOR-inputs pack=" + $eorPackExists + " pc-ui=" + $pcUiExists)
    if (-not $eorPackExists -or -not $pcUiExists) {
        throw 'Authenticated EoR source pack or original PC UI bank is missing.'
    }
    Write-Host '[HULK/DIRECT-STAGE] EOR-inputs-presence-passed'

    # The authenticated USA XEX remains a private build-time PPC translation input.
    # Original Xbox DATA/ARC/IND is never staged into the NativePC runtime ZIP.
    if (Test-Path -LiteralPath $XexAssets) {
        $stagedEntries = @(Get-ChildItem -LiteralPath $XexAssets -Force)
        Write-Host ("[HULK/DIRECT-STAGE] XEX-staging-entry-count=" + $stagedEntries.Count)
        if ($stagedEntries.Count -ne 0) {
            Write-Host ("[HULK/DIRECT-STAGE] XEX-staging-first-entry=" + $stagedEntries[0].Name)
            throw 'Refusing to overlay a non-empty XEXRecomp image staging directory.'
        }
    } else {
        New-Item -ItemType Directory -Path $XexAssets -Force | Out-Null
        Write-Host '[HULK/DIRECT-STAGE] XEX-staging-directory-created'
    }
    Write-Host '[HULK/DIRECT-STAGE] preconfigure-input-gates-passed'
    $StagedProjectAssets = $true
    Copy-Item -LiteralPath $GameXex -Destination (Join-Path $XexAssets 'default.xex') -Force

    # The Windows runner checks out the exact reviewed DiligentCore commit
    # with recursive submodules via actions/checkout. Do not perform a second
    # network clone from this build script.
    if (-not (Test-Path -LiteralPath (Join-Path $DiligentRoot '.git')) -or
        -not (Test-Path -LiteralPath (Join-Path $DiligentRoot 'CMakeLists.txt'))) {
        throw 'Pinned DiligentCore checkout or root CMakeLists.txt is missing.'
    }
    Write-Host '[HULK/DIRECT-STAGE] diligent-checkout-verify-start'
    $actualDiligent = (& git -C $DiligentRoot rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $actualDiligent -cne $DiligentCommit) {
        throw 'Standalone DiligentCore checkout does not match the reviewed Vulkan revision.'
    }
    $diligentSubmodules = @(& git -C $DiligentRoot submodule status --recursive 2>&1)
    if ($LASTEXITCODE -ne 0) {
        throw 'DiligentCore recursive submodule status check failed.'
    }
    $uninitialized = @($diligentSubmodules | Where-Object { ([string]$_) -match '^[-+U]' })
    if ($uninitialized.Count -ne 0) {
        foreach ($line in $uninitialized) {
            Write-Host ('[HULK/DIRECT-DILIGENT-SUBMODULE] ' + [string]$line)
        }
        throw 'DiligentCore has uninitialized or mismatched recursive submodules.'
    }
    Write-Host '[HULK/DIRECT-STAGE] diligent-checkout-verified'

    # Compile the actual zero-Xbox NativePC resource/session graph in the SAME
    # Windows workflow as the executable candidate. This is not a second
    # release product: it builds the canonical original IND/ARC runtime,
    # full AOT metadata package, and their link/stream/scene contract tests.
    # The graph has no XEX guest, ReXGlue, NativeX, or PPC code generation.
    $NativePcSource = Join-Path $RepoRoot 'native_port'
    # Reuse the USA XEX authenticated above. Restore its PE file image and
    # regenerate the 715-class catalog through PE PointerToRawData mapping.
    $NativeClassCatalogMapped = Join-Path $env:RUNNER_TEMP 'hulk-usa-class-catalog-mapped.bin'
    $NativeClassCatalogInclude = Join-Path $NativePcSource 'src/eor_native_original_class_catalog_data.inc'
    try {
        Invoke-CheckedWithSafeDiagnostics 'python' @(
            (Join-Path $RepoRoot 'ci/restore_usa_mapped_image.py'),$GameXex,$NativeClassCatalogMapped
        ) -FailureLabel 'USA class catalog PE restoration'
        Invoke-CheckedWithSafeDiagnostics 'python' @(
            (Join-Path $RepoRoot 'ci/generate_usa_native_class_catalog.py'),
            '--mapped-image',$NativeClassCatalogMapped,'--output',$NativeClassCatalogInclude
        ) -FailureLabel 'USA native class catalog generation'
        if (-not (Test-Path -LiteralPath $NativeClassCatalogInclude -PathType Leaf)) {
            throw 'USA native class catalog include was not generated.'
        }
        Write-Host '[HULK/CLASS-CATALOG] 715 USA registrations authenticated; PPC callbacks remain opaque tokens.'
    } finally {
        if (Test-Path -LiteralPath $NativeClassCatalogMapped -PathType Leaf) {
            Remove-Item -LiteralPath $NativeClassCatalogMapped -Force
        }
    }
    $NativePcGraphBuildDir = Join-Path $env:RUNNER_TEMP 'hulk-nativepc-session-graph'
    if (Test-Path -LiteralPath $NativePcGraphBuildDir) {
        Remove-Item -LiteralPath $NativePcGraphBuildDir -Recurse -Force
    }
    $nativePcCmakeArgs = @(
        '-S',$NativePcSource,'-B',$NativePcGraphBuildDir,'-G','Ninja',
        '-DCMAKE_C_COMPILER=clang-cl',
        '-DCMAKE_CXX_COMPILER=clang-cl',
        '-DCMAKE_BUILD_TYPE=Release',
        "-DCMAKE_C_FLAGS=$CpuBaseline",
        "-DCMAKE_CXX_FLAGS=$CpuBaseline",
        '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
        '-DBUILD_TESTING=ON',
        '-DHULK_NATIVE_EOR_VULKAN_ONLY=ON',
        '-DHULK_NATIVE_EOR_PC_GPU_ONLY=ON',
        '-DHULK_NATIVE_AVX2=OFF',
        "-DHULK_NATIVE_DILIGENT_SOURCE_DIR=$DiligentRoot"
    )
    if ($env:HULK_SCCACHE_EXE) {
        if (-not (Test-Path -LiteralPath $env:HULK_SCCACHE_EXE -PathType Leaf)) {
            throw 'Configured private sccache executable is missing.'
        }
        $nativePcCmakeArgs += "-DCMAKE_C_COMPILER_LAUNCHER=$($env:HULK_SCCACHE_EXE)"
        $nativePcCmakeArgs += "-DCMAKE_CXX_COMPILER_LAUNCHER=$($env:HULK_SCCACHE_EXE)"
    }
    Write-Host '[HULK/NATIVEPC-SESSION] configure original-ARC + AOT + Vulkan host graph'
    Invoke-CheckedWithSafeDiagnostics 'cmake' $nativePcCmakeArgs -FailureLabel 'NativePC original-ARC session configure'
    $nativePcTargets = @(
        'eor_native_pc_game_runtime_link_test',
        'eor_native_pc_original_arc_runtime_test',
        'eor_native_pc_archive_source_test',
        'eor_native_dataset_reference_resolver_test',
        'eor_native_original_class_catalog_test',
        'eor_native_pc_texture_source_test',
        'eor_native_scene_submission_test',
        'eor_native_world_stream_test'
    )
    Write-Host '[HULK/NATIVEPC-SESSION] build integrated runtime and scene/stream contract tests'
    Invoke-CheckedWithSafeDiagnostics 'cmake' (@('--build',$NativePcGraphBuildDir,'--target') + $nativePcTargets + @('--parallel','2')) -FailureLabel 'NativePC original-ARC session build'
    try {
        Invoke-CheckedWithSafeDiagnostics 'ctest' @(
            '--test-dir',$NativePcGraphBuildDir,
            '-R','^(eor_native_pc_game_runtime_link_test|eor_native_pc_original_arc_runtime_test|eor_native_pc_archive_source_test|eor_native_dataset_reference_resolver_test|eor_native_original_class_catalog_test|eor_native_pc_texture_source_test|eor_native_scene_submission_test|eor_native_world_stream_test)$',
            '--output-on-failure'
        ) -FailureLabel 'NativePC original-ARC session CTest'
    } catch {
        Write-SafeNativePcSessionCtestFailures
        throw
    }
    Write-Host '[HULK/NATIVEPC-SESSION] canonical ARC runtime + AOT composition + source/archive/texture/stream/scene tests passed'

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
    Write-Host '[HULK/DIRECT-STAGE] cmake-configure-start'
    $cmakeOutput = @()
    $cmakeCode = 1
    $cmakeProcess = $null
    try {
        # Invoke CMake through ProcessStartInfo instead of PowerShell's native
        # stderr stream. CMake configure runs Python unittest fixtures whose
        # normal progress output is written to stderr; the native-command
        # pipeline can surface that text as an ErrorRecord before CMake exits.
        $cmakeCommand = Get-Command 'cmake' -CommandType Application -ErrorAction Stop |
            Select-Object -First 1
        $cmakeExecutable = [string]$cmakeCommand.Path
        if ([string]::IsNullOrWhiteSpace($cmakeExecutable) -or
            -not (Test-Path -LiteralPath $cmakeExecutable -PathType Leaf)) {
            throw ('PowerShell resolved cmake but its ApplicationInfo.Path is not an executable file: ' + $cmakeExecutable)
        }
        Write-Host '[HULK/DIRECT-STAGE] cmake-executable-resolved'
        $startInfo = [System.Diagnostics.ProcessStartInfo]::new()
        $cmakeWorkingDirectory = [string]$env:RUNNER_TEMP
        if ([string]::IsNullOrWhiteSpace($cmakeWorkingDirectory) -or
            -not (Test-Path -LiteralPath $cmakeWorkingDirectory -PathType Container)) {
            throw 'CMake child-process working directory is missing or invalid.'
        }
        $startInfo.FileName = $cmakeExecutable
        # CMake receives absolute -S/-B paths. Launch from the verified short
        # runner temp directory so a mapped/long checkout path is never required
        # as the child process current directory.
        $startInfo.WorkingDirectory = $cmakeWorkingDirectory
        $startInfo.UseShellExecute = $false
        $startInfo.CreateNoWindow = $true
        $startInfo.RedirectStandardOutput = $true
        $startInfo.RedirectStandardError = $true
        $encodedArguments = foreach ($argument in $cmakeArgs) {
            ConvertTo-WindowsProcessArgument -Value ([string]$argument)
        }
        $startInfo.Arguments = $encodedArguments -join ' '

        Write-Host '[HULK/DIRECT-STAGE] cmake-launch-preflight executable-present=true working-directory-present=true'
        $cmakeProcess = [System.Diagnostics.Process]::new()
        $cmakeProcess.StartInfo = $startInfo
        if (-not $cmakeProcess.Start()) {
            throw 'Unable to start the CMake configure process.'
        }
        # Drain both pipes asynchronously before waiting to avoid pipe deadlocks.
        $stdoutTask = $cmakeProcess.StandardOutput.ReadToEndAsync()
        $stderrTask = $cmakeProcess.StandardError.ReadToEndAsync()
        $cmakeProcess.WaitForExit()
        $cmakeCode = $cmakeProcess.ExitCode
        $cmakeStdout = $stdoutTask.GetAwaiter().GetResult()
        $cmakeStderr = $stderrTask.GetAwaiter().GetResult()
        $cmakeOutput = [System.Collections.Generic.List[string]]::new()
        $cmakeStdoutLines = [System.Text.RegularExpressions.Regex]::Split($cmakeStdout, '\r?\n')
        $cmakeStderrLines = [System.Text.RegularExpressions.Regex]::Split($cmakeStderr, '\r?\n')
        foreach ($line in $cmakeStdoutLines) {
            if (-not [string]::IsNullOrWhiteSpace($line)) {
                [void]$cmakeOutput.Add('[stdout] ' + $line)
            }
        }
        foreach ($line in $cmakeStderrLines) {
            if (-not [string]::IsNullOrWhiteSpace($line)) {
                [void]$cmakeOutput.Add('[stderr] ' + $line)
            }
        }
        Write-Host ('[HULK/CMAKE-PROCESS] stdout-lines=' + $cmakeStdoutLines.Count + ' stderr-lines=' + $cmakeStderrLines.Count + ' preserved-lines=' + $cmakeOutput.Count)
        Write-Host '[HULK/DIRECT-STAGE] cmake-process-streams-captured'
    } catch {
        $exception = $_.Exception
        $rootException = $exception
        while ($rootException.InnerException) { $rootException = $rootException.InnerException }
        $cmakeException = ([string]$rootException.Message) -replace '(?i)[A-Z]:\\[^\\\s]+', '<absolute-path>'
        Write-Host ('[HULK/CMAKE-POWERSHELL] ' + $cmakeException)
        Write-Host ('[HULK/CMAKE-POWERSHELL] exception-type=' + $rootException.GetType().FullName)
        Write-Host ('[HULK/CMAKE-POWERSHELL] hresult=' + $rootException.HResult)
        if ($rootException -is [System.ComponentModel.Win32Exception]) {
            Write-Host ('[HULK/CMAKE-POWERSHELL] win32-error=' + $rootException.NativeErrorCode)
        }
        throw 'Direct XEXRecomp CMake configure process could not be started or collected.'
    } finally {
        if ($cmakeProcess) { $cmakeProcess.Dispose() }
    }
    if ($cmakeCode -ne 0) {
        Write-Host ('[HULK/DIRECT-STAGE] cmake-configure-failed exit=' + $cmakeCode)
        foreach ($item in ($cmakeOutput | Select-Object -Last 60)) {
            $line = [string]$item
            $safe = $line -replace '(?i)[A-Z]:\\[^\\\s]+', '<absolute-path>'
            Write-Host ('[HULK/CMAKE-OUTPUT] ' + $safe)
        }
        throw ('Direct XEXRecomp CMake configure failed with exit code ' + $cmakeCode)
    }
    Write-Host '[HULK/DIRECT-STAGE] cmake-configure-complete'

    $compileDb = Join-Path $BuildDir 'compile_commands.json'
    if (-not (Test-Path -LiteralPath $compileDb -PathType Leaf)) {
        throw 'Direct XEXRecomp configure did not emit compile_commands.json.'
    }
    # Audit the actual generated commands, not just CMake source or properties.
    Invoke-Checked 'python' @('ci/replay_diligent_compile.py',$compileDb,'--audit-launcher-only')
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
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_zero_xbox_gate.py')

    # Match the upstream XEXRecomp build model: the CMake target graph owns
    # scanner -> PPC translation -> generated C++ -> final EXE dependencies.
    # Build the bounded validation targets and the game in one Ninja invocation;
    # --parallel 2 limits memory pressure without manually rebuilding each phase.
    $buildTargets = @(
        'eor_native_havok_heap_test',
        'eor_native_havok_backend_test',
        'eor_native_havok_packfile_image_test',
        'eor_native_havok_scheduler_test',
        'eor_native_havok_fixed_provider_test',
        'eor_native_havok_worker_context_test',
        'eor_native_havok_job_queue_test',
        'eor_native_havok_thread_memory_test',
        'hulk_cloud_vulkan_pixel_test',
        'hulk_original_target_graph_test',
        'hulk_xex_abi_tests',
        'incredible_hulk'
    )
    $buildArguments = @('--build',$BuildDir,'--target') + $buildTargets + @('--parallel','2')
    Invoke-Checked 'cmake' $buildArguments

    try {
        Invoke-CheckedWithSafeDiagnostics 'ctest' @(
            '--test-dir',$BuildDir,
            '-R','^eor_native_havok_(heap|backend|packfile_image|scheduler|fixed_provider|worker_context|thread_memory|job_queue)_test',
            '--output-on-failure'
        ) -FailureLabel 'Native Havok CTest regressions'
    } catch {
        Write-SafeNativeHavokCtestFailures
        throw
    }
    Write-Host '[HULK/NATIVE-HAVOK-OWNER] native heap, backend, immutable packfile ownership, 60 Hz scheduler, fixed-region provider, prepared worker-context ABI and per-thread cache/stack-header regressions passed.'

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

    try {
        Invoke-Checked 'ctest' @('--test-dir',$BuildDir,'-R','^hulk_xex_','--output-on-failure')
    } catch {
        Write-SafeNativeXexCtestFailures
        throw
    }

    $exe = Join-Path $BuildDir 'incredible_hulk.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw 'Unified direct runtime did not link incredible_hulk.exe.'
    }
    if (Test-Path -LiteralPath (Join-Path $BuildDir 'incredible_hulk.dll')) {
        throw 'Static USA guest build unexpectedly emitted an incredible_hulk.dll sidecar.'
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
        'native_port/recompiler/tools/package_xexrecomp_qa.py',
        '--build',$BuildDir,
        '--crt',$crt,
        '--project',$XexProject,
        '--output',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree,
        '--eor-source',$EorSource,
        '--game-code-linkage','static_builtin'
    )
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_xexrecomp_qa.py',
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
    Write-Host '[HULK/XEXRECOMP-QA] Direct XEXRecomp USA guest + NativePort EoR Vulkan host candidate packaged and audited; NOT zero-Xbox and NOT gameplay-certified.'
} finally {
    if ($StagedProjectAssets -and (Test-Path -LiteralPath $XexAssets)) {
        Remove-Item -LiteralPath $XexAssets -Recurse -Force
    }
}

) { $outputIndex = $index; break }
        }
        if ($outputIndex -ge 0) { $lines = @($lines | Select-Object -Skip ($outputIndex + 1)) }
        $emitted = 0
        foreach ($lineValue in $lines) {
            $line = [string]$lineValue
            if ($line -match '^\s*<end of output>\s*
function Write-SafeNativeXexCtestFailures {
    $failedLog = Join-Path $BuildDir 'Testing/Temporary/LastTestsFailed.log'
    if (-not (Test-Path -LiteralPath $failedLog -PathType Leaf)) {
        Write-Host '[HULK/XEX-CTEST-FAIL] failed-test=unavailable'
        return
    }
    $reported = @()
    foreach ($line in Get-Content -LiteralPath $failedLog -ErrorAction Stop) {
        if ($line -match '^\s*\d+\s*:\s*(hulk_xex_[A-Za-z0-9_]+)\s*$') {
            $reported += $Matches[1]
        }
    }
    if ($reported.Count) {
        foreach ($name in ($reported | Sort-Object -Unique)) {
            Write-Host ("[HULK/XEX-CTEST-FAIL] failed-test=" + $name)
        }
    } else {
        Write-Host '[HULK/XEX-CTEST-FAIL] failed-test=unclassified'
    }
}

try {
    Write-Host '[HULK/DIRECT-STAGE] entered-builder'
    foreach ($command in @('git','cmake','ctest','ninja','clang-cl','clang++','python','dumpbin')) {
        if (-not (Get-Command $command -ErrorAction SilentlyContinue)) {
            throw ("Required Windows build tool is missing: " + $command)
        }
    }

    Write-Host '[HULK/DIRECT-STAGE] toolchain-check-passed'
    if (-not $env:RUNNER_TEMP) {
        throw 'RUNNER_TEMP is unavailable; a short Windows build workspace is required.'
    }
    Write-Host '[HULK/DIRECT-STAGE] runner-temp-validated'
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

    Write-Host '[HULK/DIRECT-STAGE] path-budget-passed'
    # Compile and execute the source-derived x64 Havok thread-memory owner
    # before any Xbox/XEX SDK configure, codegen or game build. This keeps the
    # worker-stack/cache regression independently verifiable even though the
    # transitional executable is intentionally rejected by the zero-Xbox gate.
    $NativeHavokSource = Join-Path $RepoRoot 'native_port/src'
    Write-Host '[HULK/DIRECT-STAGE] starting-thread-memory-test'
    $NativeHavokTest = Join-Path $RepoRoot 'ci/eor_native_havok_thread_memory_test.cpp'
    $NativeHavokExe = Join-Path $env:RUNNER_TEMP 'eor-native-havok-thread-memory-test.exe'
    Invoke-CheckedWithSafeDiagnostics 'clang++' @(
        '-std=c++23','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',
        '-I',$NativeHavokSource,
        $NativeHavokTest,
        (Join-Path $NativeHavokSource 'eor_havok_native_memory_context.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_packfile_image.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_packfile.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_thread_memory.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_backend.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_heap.cpp'),
        '-o',$NativeHavokExe
    ) -FailureLabel 'Native x64 Havok thread-memory regression compile'
    Invoke-CheckedWithSafeDiagnostics $NativeHavokExe @() -FailureLabel 'Native x64 Havok thread-memory regression execution'
    Write-Host '[HULK/NATIVE-HAVOK-STACK] x64 cache ownership, worker stack prefix, setStackArea, overflow/underflow and bump allocation regressions passed.'
    Write-Host '[HULK/DIRECT-STAGE] thread-memory-test-passed'

    # Also compile the real root provider/context composition and its
    # provider/heap/TLS regressions independently of the transitional EXE.
    $NativeHavokProviderTest = Join-Path $RepoRoot 'ci/eor_native_havok_fixed_provider_test.cpp'
    Write-Host '[HULK/DIRECT-STAGE] starting-root-provider-test'
    $NativeHavokProviderExe = Join-Path $env:RUNNER_TEMP 'eor-native-havok-root-provider-test.exe'
    $NativeHavokProviderArguments = @(
        '-std=c++23','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',
        '-I',$NativeHavokSource,
        $NativeHavokProviderTest,
        (Join-Path $NativeHavokSource 'eor_havok_native_memory_context.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_packfile_image.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_packfile.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_thread_memory.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_backend.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_heap.cpp'),
        '-o',$NativeHavokProviderExe
    )
    Write-Host '[HULK/DIRECT-STAGE] root-provider-arguments-built'
    Invoke-CheckedWithSafeDiagnostics 'clang++' $NativeHavokProviderArguments -FailureLabel 'Native x64 Havok root-provider regression compile'
    Write-Host '[HULK/DIRECT-STAGE] root-provider-compile-passed'
    Invoke-CheckedWithSafeDiagnostics $NativeHavokProviderExe @() -FailureLabel 'Native x64 Havok root-provider regression execution'
    Write-Host '[HULK/NATIVE-HAVOK-ROOT] fixed provider, 26 MiB root context, root TLS owner and root stack regressions passed.'
    Write-Host '[HULK/DIRECT-STAGE] root-provider-test-passed'

    # Exercise the source-derived CPU queue independently before XEX SDK configure.
    $NativeHavokQueueTest = Join-Path $RepoRoot 'ci/eor_native_havok_job_queue_test.cpp'
    $NativeHavokQueueExe = Join-Path $env:RUNNER_TEMP 'eor-native-havok-job-queue-test.exe'
    $NativeHavokQueueArguments = @(
        '-std=c++23','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',
        '-I',$NativeHavokSource,
        $NativeHavokQueueTest,
        (Join-Path $NativeHavokSource 'eor_havok_native_job_queue.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_finish_dispatch.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_job_pop_dispatch.cpp'),
        # These two owners are part of hulk_native_core and are referenced by
        # the real queue/pop dispatcher; the standalone regression must link
        # the same source closure as the production core.
        (Join-Path $NativeHavokSource 'eor_havok_native_dynamic_job_batch.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_solver_export.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_motion_accumulator.cpp'),
        '-o',$NativeHavokQueueExe
    )
    Write-Host '[HULK/DIRECT-STAGE] native-job-queue-arguments-built'
    Write-Host '[HULK/DIRECT-STAGE] starting-native-job-queue-test'
    Invoke-CheckedWithSafeDiagnostics 'clang++' $NativeHavokQueueArguments -FailureLabel 'Native x64 Havok CPU job-queue regression compile'
    Write-Host '[HULK/DIRECT-STAGE] native-job-queue-compile-passed'
    Invoke-CheckedWithSafeDiagnostics $NativeHavokQueueExe @() -FailureLabel 'Native x64 Havok CPU job-queue regression execution'
    Write-Host '[HULK/NATIVE-HAVOK-QUEUE] ring growth, CPU priority rules, pop/finish callbacks, active-job accounting and worker wake-up regressions passed.'
    Write-Host '[HULK/DIRECT-STAGE] native-job-queue-test-passed'

    $sourceShaValid = $SourceSha -match '^[0-9a-f]{40}$'
    $sourceTreeValid = $SourceTree -match '^[0-9a-f]{40}$'
    Write-Host ("[HULK/DIRECT-STAGE] provenance-check sha-valid=" + $sourceShaValid + " tree-valid=" + $sourceTreeValid)
    if (-not $sourceShaValid -or -not $sourceTreeValid) {
        throw 'Release source commit/tree provenance is invalid.'
    }
    Write-Host '[HULK/DIRECT-STAGE] provenance-check-passed'

    $gameXexExists = Test-Path -LiteralPath $GameXex -PathType Leaf
    Write-Host ("[HULK/DIRECT-STAGE] USA-XEX-input exists=" + $gameXexExists)
    if (-not $gameXexExists) {
        throw 'Authenticated USA build-input XEX is missing.'
    }
    $xexSha = (Get-FileHash -LiteralPath $GameXex -Algorithm SHA256).Hash.ToUpperInvariant()
    Write-Host ("[HULK/DIRECT-STAGE] USA-XEX-sha-matches=" + ($xexSha -ceq $ExpectedXex))
    if ($xexSha -cne $ExpectedXex) {
        throw 'Direct NativePC requires the pinned original USA XEX.'
    }
    Write-Host '[HULK/DIRECT-STAGE] USA-XEX-authentication-passed'

    $eorPackExists = Test-Path -LiteralPath $EorPack -PathType Leaf
    $pcUiExists = Test-Path -LiteralPath $PcUiBank -PathType Leaf
    Write-Host ("[HULK/DIRECT-STAGE] EOR-inputs pack=" + $eorPackExists + " pc-ui=" + $pcUiExists)
    if (-not $eorPackExists -or -not $pcUiExists) {
        throw 'Authenticated EoR source pack or original PC UI bank is missing.'
    }
    Write-Host '[HULK/DIRECT-STAGE] EOR-inputs-presence-passed'

    # The authenticated USA XEX remains a private build-time PPC translation input.
    # Original Xbox DATA/ARC/IND is never staged into the NativePC runtime ZIP.
    if (Test-Path -LiteralPath $XexAssets) {
        $stagedEntries = @(Get-ChildItem -LiteralPath $XexAssets -Force)
        Write-Host ("[HULK/DIRECT-STAGE] XEX-staging-entry-count=" + $stagedEntries.Count)
        if ($stagedEntries.Count -ne 0) {
            Write-Host ("[HULK/DIRECT-STAGE] XEX-staging-first-entry=" + $stagedEntries[0].Name)
            throw 'Refusing to overlay a non-empty XEXRecomp image staging directory.'
        }
    } else {
        New-Item -ItemType Directory -Path $XexAssets -Force | Out-Null
        Write-Host '[HULK/DIRECT-STAGE] XEX-staging-directory-created'
    }
    Write-Host '[HULK/DIRECT-STAGE] preconfigure-input-gates-passed'
    $StagedProjectAssets = $true
    Copy-Item -LiteralPath $GameXex -Destination (Join-Path $XexAssets 'default.xex') -Force

    # The Windows runner checks out the exact reviewed DiligentCore commit
    # with recursive submodules via actions/checkout. Do not perform a second
    # network clone from this build script.
    if (-not (Test-Path -LiteralPath (Join-Path $DiligentRoot '.git')) -or
        -not (Test-Path -LiteralPath (Join-Path $DiligentRoot 'CMakeLists.txt'))) {
        throw 'Pinned DiligentCore checkout or root CMakeLists.txt is missing.'
    }
    Write-Host '[HULK/DIRECT-STAGE] diligent-checkout-verify-start'
    $actualDiligent = (& git -C $DiligentRoot rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $actualDiligent -cne $DiligentCommit) {
        throw 'Standalone DiligentCore checkout does not match the reviewed Vulkan revision.'
    }
    $diligentSubmodules = @(& git -C $DiligentRoot submodule status --recursive 2>&1)
    if ($LASTEXITCODE -ne 0) {
        throw 'DiligentCore recursive submodule status check failed.'
    }
    $uninitialized = @($diligentSubmodules | Where-Object { ([string]$_) -match '^[-+U]' })
    if ($uninitialized.Count -ne 0) {
        foreach ($line in $uninitialized) {
            Write-Host ('[HULK/DIRECT-DILIGENT-SUBMODULE] ' + [string]$line)
        }
        throw 'DiligentCore has uninitialized or mismatched recursive submodules.'
    }
    Write-Host '[HULK/DIRECT-STAGE] diligent-checkout-verified'

    # Compile the actual zero-Xbox NativePC resource/session graph in the SAME
    # Windows workflow as the executable candidate. This is not a second
    # release product: it builds the canonical original IND/ARC runtime,
    # full AOT metadata package, and their link/stream/scene contract tests.
    # The graph has no XEX guest, ReXGlue, NativeX, or PPC code generation.
    $NativePcSource = Join-Path $RepoRoot 'native_port'
    # Reuse the USA XEX authenticated above. Restore its PE file image and
    # regenerate the 715-class catalog through PE PointerToRawData mapping.
    $NativeClassCatalogMapped = Join-Path $env:RUNNER_TEMP 'hulk-usa-class-catalog-mapped.bin'
    $NativeClassCatalogInclude = Join-Path $NativePcSource 'src/eor_native_original_class_catalog_data.inc'
    try {
        Invoke-CheckedWithSafeDiagnostics 'python' @(
            (Join-Path $RepoRoot 'ci/restore_usa_mapped_image.py'),$GameXex,$NativeClassCatalogMapped
        ) -FailureLabel 'USA class catalog PE restoration'
        Invoke-CheckedWithSafeDiagnostics 'python' @(
            (Join-Path $RepoRoot 'ci/generate_usa_native_class_catalog.py'),
            '--mapped-image',$NativeClassCatalogMapped,'--output',$NativeClassCatalogInclude
        ) -FailureLabel 'USA native class catalog generation'
        if (-not (Test-Path -LiteralPath $NativeClassCatalogInclude -PathType Leaf)) {
            throw 'USA native class catalog include was not generated.'
        }
        Write-Host '[HULK/CLASS-CATALOG] 715 USA registrations authenticated; PPC callbacks remain opaque tokens.'
    } finally {
        if (Test-Path -LiteralPath $NativeClassCatalogMapped -PathType Leaf) {
            Remove-Item -LiteralPath $NativeClassCatalogMapped -Force
        }
    }
    $NativePcGraphBuildDir = Join-Path $env:RUNNER_TEMP 'hulk-nativepc-session-graph'
    if (Test-Path -LiteralPath $NativePcGraphBuildDir) {
        Remove-Item -LiteralPath $NativePcGraphBuildDir -Recurse -Force
    }
    $nativePcCmakeArgs = @(
        '-S',$NativePcSource,'-B',$NativePcGraphBuildDir,'-G','Ninja',
        '-DCMAKE_C_COMPILER=clang-cl',
        '-DCMAKE_CXX_COMPILER=clang-cl',
        '-DCMAKE_BUILD_TYPE=Release',
        "-DCMAKE_C_FLAGS=$CpuBaseline",
        "-DCMAKE_CXX_FLAGS=$CpuBaseline",
        '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
        '-DBUILD_TESTING=ON',
        '-DHULK_NATIVE_EOR_VULKAN_ONLY=ON',
        '-DHULK_NATIVE_EOR_PC_GPU_ONLY=ON',
        '-DHULK_NATIVE_AVX2=OFF',
        "-DHULK_NATIVE_DILIGENT_SOURCE_DIR=$DiligentRoot"
    )
    if ($env:HULK_SCCACHE_EXE) {
        if (-not (Test-Path -LiteralPath $env:HULK_SCCACHE_EXE -PathType Leaf)) {
            throw 'Configured private sccache executable is missing.'
        }
        $nativePcCmakeArgs += "-DCMAKE_C_COMPILER_LAUNCHER=$($env:HULK_SCCACHE_EXE)"
        $nativePcCmakeArgs += "-DCMAKE_CXX_COMPILER_LAUNCHER=$($env:HULK_SCCACHE_EXE)"
    }
    Write-Host '[HULK/NATIVEPC-SESSION] configure original-ARC + AOT + Vulkan host graph'
    Invoke-CheckedWithSafeDiagnostics 'cmake' $nativePcCmakeArgs -FailureLabel 'NativePC original-ARC session configure'
    $nativePcTargets = @(
        'eor_native_pc_game_runtime_link_test',
        'eor_native_pc_original_arc_runtime_test',
        'eor_native_pc_archive_source_test',
        'eor_native_dataset_reference_resolver_test',
        'eor_native_original_class_catalog_test',
        'eor_native_pc_texture_source_test',
        'eor_native_scene_submission_test',
        'eor_native_world_stream_test'
    )
    Write-Host '[HULK/NATIVEPC-SESSION] build integrated runtime and scene/stream contract tests'
    Invoke-CheckedWithSafeDiagnostics 'cmake' (@('--build',$NativePcGraphBuildDir,'--target') + $nativePcTargets + @('--parallel','2')) -FailureLabel 'NativePC original-ARC session build'
    try {
        Invoke-CheckedWithSafeDiagnostics 'ctest' @(
            '--test-dir',$NativePcGraphBuildDir,
            '-R','^(eor_native_pc_game_runtime_link_test|eor_native_pc_original_arc_runtime_test|eor_native_pc_archive_source_test|eor_native_dataset_reference_resolver_test|eor_native_original_class_catalog_test|eor_native_pc_texture_source_test|eor_native_scene_submission_test|eor_native_world_stream_test)$',
            '--output-on-failure'
        ) -FailureLabel 'NativePC original-ARC session CTest'
    } catch {
        Write-SafeNativePcSessionCtestFailures
        throw
    }
    Write-Host '[HULK/NATIVEPC-SESSION] canonical ARC runtime + AOT composition + source/archive/texture/stream/scene tests passed'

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
    Write-Host '[HULK/DIRECT-STAGE] cmake-configure-start'
    $cmakeOutput = @()
    $cmakeCode = 1
    $cmakeProcess = $null
    try {
        # Invoke CMake through ProcessStartInfo instead of PowerShell's native
        # stderr stream. CMake configure runs Python unittest fixtures whose
        # normal progress output is written to stderr; the native-command
        # pipeline can surface that text as an ErrorRecord before CMake exits.
        $cmakeCommand = Get-Command 'cmake' -CommandType Application -ErrorAction Stop |
            Select-Object -First 1
        $cmakeExecutable = [string]$cmakeCommand.Path
        if ([string]::IsNullOrWhiteSpace($cmakeExecutable) -or
            -not (Test-Path -LiteralPath $cmakeExecutable -PathType Leaf)) {
            throw ('PowerShell resolved cmake but its ApplicationInfo.Path is not an executable file: ' + $cmakeExecutable)
        }
        Write-Host '[HULK/DIRECT-STAGE] cmake-executable-resolved'
        $startInfo = [System.Diagnostics.ProcessStartInfo]::new()
        $cmakeWorkingDirectory = [string]$env:RUNNER_TEMP
        if ([string]::IsNullOrWhiteSpace($cmakeWorkingDirectory) -or
            -not (Test-Path -LiteralPath $cmakeWorkingDirectory -PathType Container)) {
            throw 'CMake child-process working directory is missing or invalid.'
        }
        $startInfo.FileName = $cmakeExecutable
        # CMake receives absolute -S/-B paths. Launch from the verified short
        # runner temp directory so a mapped/long checkout path is never required
        # as the child process current directory.
        $startInfo.WorkingDirectory = $cmakeWorkingDirectory
        $startInfo.UseShellExecute = $false
        $startInfo.CreateNoWindow = $true
        $startInfo.RedirectStandardOutput = $true
        $startInfo.RedirectStandardError = $true
        $encodedArguments = foreach ($argument in $cmakeArgs) {
            ConvertTo-WindowsProcessArgument -Value ([string]$argument)
        }
        $startInfo.Arguments = $encodedArguments -join ' '

        Write-Host '[HULK/DIRECT-STAGE] cmake-launch-preflight executable-present=true working-directory-present=true'
        $cmakeProcess = [System.Diagnostics.Process]::new()
        $cmakeProcess.StartInfo = $startInfo
        if (-not $cmakeProcess.Start()) {
            throw 'Unable to start the CMake configure process.'
        }
        # Drain both pipes asynchronously before waiting to avoid pipe deadlocks.
        $stdoutTask = $cmakeProcess.StandardOutput.ReadToEndAsync()
        $stderrTask = $cmakeProcess.StandardError.ReadToEndAsync()
        $cmakeProcess.WaitForExit()
        $cmakeCode = $cmakeProcess.ExitCode
        $cmakeStdout = $stdoutTask.GetAwaiter().GetResult()
        $cmakeStderr = $stderrTask.GetAwaiter().GetResult()
        $cmakeOutput = [System.Collections.Generic.List[string]]::new()
        $cmakeStdoutLines = [System.Text.RegularExpressions.Regex]::Split($cmakeStdout, '\r?\n')
        $cmakeStderrLines = [System.Text.RegularExpressions.Regex]::Split($cmakeStderr, '\r?\n')
        foreach ($line in $cmakeStdoutLines) {
            if (-not [string]::IsNullOrWhiteSpace($line)) {
                [void]$cmakeOutput.Add('[stdout] ' + $line)
            }
        }
        foreach ($line in $cmakeStderrLines) {
            if (-not [string]::IsNullOrWhiteSpace($line)) {
                [void]$cmakeOutput.Add('[stderr] ' + $line)
            }
        }
        Write-Host ('[HULK/CMAKE-PROCESS] stdout-lines=' + $cmakeStdoutLines.Count + ' stderr-lines=' + $cmakeStderrLines.Count + ' preserved-lines=' + $cmakeOutput.Count)
        Write-Host '[HULK/DIRECT-STAGE] cmake-process-streams-captured'
    } catch {
        $exception = $_.Exception
        $rootException = $exception
        while ($rootException.InnerException) { $rootException = $rootException.InnerException }
        $cmakeException = ([string]$rootException.Message) -replace '(?i)[A-Z]:\\[^\\\s]+', '<absolute-path>'
        Write-Host ('[HULK/CMAKE-POWERSHELL] ' + $cmakeException)
        Write-Host ('[HULK/CMAKE-POWERSHELL] exception-type=' + $rootException.GetType().FullName)
        Write-Host ('[HULK/CMAKE-POWERSHELL] hresult=' + $rootException.HResult)
        if ($rootException -is [System.ComponentModel.Win32Exception]) {
            Write-Host ('[HULK/CMAKE-POWERSHELL] win32-error=' + $rootException.NativeErrorCode)
        }
        throw 'Direct XEXRecomp CMake configure process could not be started or collected.'
    } finally {
        if ($cmakeProcess) { $cmakeProcess.Dispose() }
    }
    if ($cmakeCode -ne 0) {
        Write-Host ('[HULK/DIRECT-STAGE] cmake-configure-failed exit=' + $cmakeCode)
        foreach ($item in ($cmakeOutput | Select-Object -Last 60)) {
            $line = [string]$item
            $safe = $line -replace '(?i)[A-Z]:\\[^\\\s]+', '<absolute-path>'
            Write-Host ('[HULK/CMAKE-OUTPUT] ' + $safe)
        }
        throw ('Direct XEXRecomp CMake configure failed with exit code ' + $cmakeCode)
    }
    Write-Host '[HULK/DIRECT-STAGE] cmake-configure-complete'

    $compileDb = Join-Path $BuildDir 'compile_commands.json'
    if (-not (Test-Path -LiteralPath $compileDb -PathType Leaf)) {
        throw 'Direct XEXRecomp configure did not emit compile_commands.json.'
    }
    # Audit the actual generated commands, not just CMake source or properties.
    Invoke-Checked 'python' @('ci/replay_diligent_compile.py',$compileDb,'--audit-launcher-only')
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
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_zero_xbox_gate.py')

    # Match the upstream XEXRecomp build model: the CMake target graph owns
    # scanner -> PPC translation -> generated C++ -> final EXE dependencies.
    # Build the bounded validation targets and the game in one Ninja invocation;
    # --parallel 2 limits memory pressure without manually rebuilding each phase.
    $buildTargets = @(
        'eor_native_havok_heap_test',
        'eor_native_havok_backend_test',
        'eor_native_havok_packfile_image_test',
        'eor_native_havok_scheduler_test',
        'eor_native_havok_fixed_provider_test',
        'eor_native_havok_worker_context_test',
        'eor_native_havok_job_queue_test',
        'eor_native_havok_thread_memory_test',
        'hulk_cloud_vulkan_pixel_test',
        'hulk_original_target_graph_test',
        'hulk_xex_abi_tests',
        'incredible_hulk'
    )
    $buildArguments = @('--build',$BuildDir,'--target') + $buildTargets + @('--parallel','2')
    Invoke-Checked 'cmake' $buildArguments

    try {
        Invoke-CheckedWithSafeDiagnostics 'ctest' @(
            '--test-dir',$BuildDir,
            '-R','^eor_native_havok_(heap|backend|packfile_image|scheduler|fixed_provider|worker_context|thread_memory|job_queue)_test',
            '--output-on-failure'
        ) -FailureLabel 'Native Havok CTest regressions'
    } catch {
        Write-SafeNativeHavokCtestFailures
        throw
    }
    Write-Host '[HULK/NATIVE-HAVOK-OWNER] native heap, backend, immutable packfile ownership, 60 Hz scheduler, fixed-region provider, prepared worker-context ABI and per-thread cache/stack-header regressions passed.'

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

    try {
        Invoke-Checked 'ctest' @('--test-dir',$BuildDir,'-R','^hulk_xex_','--output-on-failure')
    } catch {
        Write-SafeNativeXexCtestFailures
        throw
    }

    $exe = Join-Path $BuildDir 'incredible_hulk.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw 'Unified direct runtime did not link incredible_hulk.exe.'
    }
    if (Test-Path -LiteralPath (Join-Path $BuildDir 'incredible_hulk.dll')) {
        throw 'Static USA guest build unexpectedly emitted an incredible_hulk.dll sidecar.'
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
        'native_port/recompiler/tools/package_xexrecomp_qa.py',
        '--build',$BuildDir,
        '--crt',$crt,
        '--project',$XexProject,
        '--output',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree,
        '--eor-source',$EorSource,
        '--game-code-linkage','static_builtin'
    )
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_xexrecomp_qa.py',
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
    Write-Host '[HULK/XEXRECOMP-QA] Direct XEXRecomp USA guest + NativePort EoR Vulkan host candidate packaged and audited; NOT zero-Xbox and NOT gameplay-certified.'
} finally {
    if ($StagedProjectAssets -and (Test-Path -LiteralPath $XexAssets)) {
        Remove-Item -LiteralPath $XexAssets -Recurse -Force
    }
}

) { break }
            if ($line.Length -gt 600) { $line = $line.Substring(0,600) + ' <truncated>' }
            $safe = $line -replace '(?i)[A-Z]:\\[^\s"''<>]+', '<absolute-path>'
            Write-Host ("[HULK/CTEST-DIAGNOSTIC] " + $safe)
            $emitted++
            if ($emitted -ge 80) {
                Write-Host '[HULK/CTEST-DIAGNOSTIC] remaining-output-truncated'
                break
            }
        }
        if ($emitted -eq 0) { Write-Host ("[HULK/CTEST-DIAGNOSTIC] output-empty=" + $name) }
    }
}

function Write-SafeNativeXexCtestFailures {
    $failedLog = Join-Path $BuildDir 'Testing/Temporary/LastTestsFailed.log'
    if (-not (Test-Path -LiteralPath $failedLog -PathType Leaf)) {
        Write-Host '[HULK/XEX-CTEST-FAIL] failed-test=unavailable'
        return
    }
    $reported = @()
    foreach ($line in Get-Content -LiteralPath $failedLog -ErrorAction Stop) {
        if ($line -match '^\s*\d+\s*:\s*(hulk_xex_[A-Za-z0-9_]+)\s*$') {
            $reported += $Matches[1]
        }
    }
    if ($reported.Count) {
        foreach ($name in ($reported | Sort-Object -Unique)) {
            Write-Host ("[HULK/XEX-CTEST-FAIL] failed-test=" + $name)
        }
    } else {
        Write-Host '[HULK/XEX-CTEST-FAIL] failed-test=unclassified'
    }
}

try {
    Write-Host '[HULK/DIRECT-STAGE] entered-builder'
    foreach ($command in @('git','cmake','ctest','ninja','clang-cl','clang++','python','dumpbin')) {
        if (-not (Get-Command $command -ErrorAction SilentlyContinue)) {
            throw ("Required Windows build tool is missing: " + $command)
        }
    }

    Write-Host '[HULK/DIRECT-STAGE] toolchain-check-passed'
    if (-not $env:RUNNER_TEMP) {
        throw 'RUNNER_TEMP is unavailable; a short Windows build workspace is required.'
    }
    Write-Host '[HULK/DIRECT-STAGE] runner-temp-validated'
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

    Write-Host '[HULK/DIRECT-STAGE] path-budget-passed'
    # Compile and execute the source-derived x64 Havok thread-memory owner
    # before any Xbox/XEX SDK configure, codegen or game build. This keeps the
    # worker-stack/cache regression independently verifiable even though the
    # transitional executable is intentionally rejected by the zero-Xbox gate.
    $NativeHavokSource = Join-Path $RepoRoot 'native_port/src'
    Write-Host '[HULK/DIRECT-STAGE] starting-thread-memory-test'
    $NativeHavokTest = Join-Path $RepoRoot 'ci/eor_native_havok_thread_memory_test.cpp'
    $NativeHavokExe = Join-Path $env:RUNNER_TEMP 'eor-native-havok-thread-memory-test.exe'
    Invoke-CheckedWithSafeDiagnostics 'clang++' @(
        '-std=c++23','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',
        '-I',$NativeHavokSource,
        $NativeHavokTest,
        (Join-Path $NativeHavokSource 'eor_havok_native_memory_context.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_packfile_image.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_packfile.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_thread_memory.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_backend.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_heap.cpp'),
        '-o',$NativeHavokExe
    ) -FailureLabel 'Native x64 Havok thread-memory regression compile'
    Invoke-CheckedWithSafeDiagnostics $NativeHavokExe @() -FailureLabel 'Native x64 Havok thread-memory regression execution'
    Write-Host '[HULK/NATIVE-HAVOK-STACK] x64 cache ownership, worker stack prefix, setStackArea, overflow/underflow and bump allocation regressions passed.'
    Write-Host '[HULK/DIRECT-STAGE] thread-memory-test-passed'

    # Also compile the real root provider/context composition and its
    # provider/heap/TLS regressions independently of the transitional EXE.
    $NativeHavokProviderTest = Join-Path $RepoRoot 'ci/eor_native_havok_fixed_provider_test.cpp'
    Write-Host '[HULK/DIRECT-STAGE] starting-root-provider-test'
    $NativeHavokProviderExe = Join-Path $env:RUNNER_TEMP 'eor-native-havok-root-provider-test.exe'
    $NativeHavokProviderArguments = @(
        '-std=c++23','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',
        '-I',$NativeHavokSource,
        $NativeHavokProviderTest,
        (Join-Path $NativeHavokSource 'eor_havok_native_memory_context.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_packfile_image.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_packfile.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_thread_memory.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_backend.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_heap.cpp'),
        '-o',$NativeHavokProviderExe
    )
    Write-Host '[HULK/DIRECT-STAGE] root-provider-arguments-built'
    Invoke-CheckedWithSafeDiagnostics 'clang++' $NativeHavokProviderArguments -FailureLabel 'Native x64 Havok root-provider regression compile'
    Write-Host '[HULK/DIRECT-STAGE] root-provider-compile-passed'
    Invoke-CheckedWithSafeDiagnostics $NativeHavokProviderExe @() -FailureLabel 'Native x64 Havok root-provider regression execution'
    Write-Host '[HULK/NATIVE-HAVOK-ROOT] fixed provider, 26 MiB root context, root TLS owner and root stack regressions passed.'
    Write-Host '[HULK/DIRECT-STAGE] root-provider-test-passed'

    # Exercise the source-derived CPU queue independently before XEX SDK configure.
    $NativeHavokQueueTest = Join-Path $RepoRoot 'ci/eor_native_havok_job_queue_test.cpp'
    $NativeHavokQueueExe = Join-Path $env:RUNNER_TEMP 'eor-native-havok-job-queue-test.exe'
    $NativeHavokQueueArguments = @(
        '-std=c++23','-O2','-UNDEBUG','-Wall','-Wextra','-Werror',
        '-I',$NativeHavokSource,
        $NativeHavokQueueTest,
        (Join-Path $NativeHavokSource 'eor_havok_native_job_queue.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_finish_dispatch.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_native_job_pop_dispatch.cpp'),
        # These two owners are part of hulk_native_core and are referenced by
        # the real queue/pop dispatcher; the standalone regression must link
        # the same source closure as the production core.
        (Join-Path $NativeHavokSource 'eor_havok_native_dynamic_job_batch.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_solver_export.cpp'),
        (Join-Path $NativeHavokSource 'eor_havok_motion_accumulator.cpp'),
        '-o',$NativeHavokQueueExe
    )
    Write-Host '[HULK/DIRECT-STAGE] native-job-queue-arguments-built'
    Write-Host '[HULK/DIRECT-STAGE] starting-native-job-queue-test'
    Invoke-CheckedWithSafeDiagnostics 'clang++' $NativeHavokQueueArguments -FailureLabel 'Native x64 Havok CPU job-queue regression compile'
    Write-Host '[HULK/DIRECT-STAGE] native-job-queue-compile-passed'
    Invoke-CheckedWithSafeDiagnostics $NativeHavokQueueExe @() -FailureLabel 'Native x64 Havok CPU job-queue regression execution'
    Write-Host '[HULK/NATIVE-HAVOK-QUEUE] ring growth, CPU priority rules, pop/finish callbacks, active-job accounting and worker wake-up regressions passed.'
    Write-Host '[HULK/DIRECT-STAGE] native-job-queue-test-passed'

    $sourceShaValid = $SourceSha -match '^[0-9a-f]{40}$'
    $sourceTreeValid = $SourceTree -match '^[0-9a-f]{40}$'
    Write-Host ("[HULK/DIRECT-STAGE] provenance-check sha-valid=" + $sourceShaValid + " tree-valid=" + $sourceTreeValid)
    if (-not $sourceShaValid -or -not $sourceTreeValid) {
        throw 'Release source commit/tree provenance is invalid.'
    }
    Write-Host '[HULK/DIRECT-STAGE] provenance-check-passed'

    $gameXexExists = Test-Path -LiteralPath $GameXex -PathType Leaf
    Write-Host ("[HULK/DIRECT-STAGE] USA-XEX-input exists=" + $gameXexExists)
    if (-not $gameXexExists) {
        throw 'Authenticated USA build-input XEX is missing.'
    }
    $xexSha = (Get-FileHash -LiteralPath $GameXex -Algorithm SHA256).Hash.ToUpperInvariant()
    Write-Host ("[HULK/DIRECT-STAGE] USA-XEX-sha-matches=" + ($xexSha -ceq $ExpectedXex))
    if ($xexSha -cne $ExpectedXex) {
        throw 'Direct NativePC requires the pinned original USA XEX.'
    }
    Write-Host '[HULK/DIRECT-STAGE] USA-XEX-authentication-passed'

    $eorPackExists = Test-Path -LiteralPath $EorPack -PathType Leaf
    $pcUiExists = Test-Path -LiteralPath $PcUiBank -PathType Leaf
    Write-Host ("[HULK/DIRECT-STAGE] EOR-inputs pack=" + $eorPackExists + " pc-ui=" + $pcUiExists)
    if (-not $eorPackExists -or -not $pcUiExists) {
        throw 'Authenticated EoR source pack or original PC UI bank is missing.'
    }
    Write-Host '[HULK/DIRECT-STAGE] EOR-inputs-presence-passed'

    # The authenticated USA XEX remains a private build-time PPC translation input.
    # Original Xbox DATA/ARC/IND is never staged into the NativePC runtime ZIP.
    if (Test-Path -LiteralPath $XexAssets) {
        $stagedEntries = @(Get-ChildItem -LiteralPath $XexAssets -Force)
        Write-Host ("[HULK/DIRECT-STAGE] XEX-staging-entry-count=" + $stagedEntries.Count)
        if ($stagedEntries.Count -ne 0) {
            Write-Host ("[HULK/DIRECT-STAGE] XEX-staging-first-entry=" + $stagedEntries[0].Name)
            throw 'Refusing to overlay a non-empty XEXRecomp image staging directory.'
        }
    } else {
        New-Item -ItemType Directory -Path $XexAssets -Force | Out-Null
        Write-Host '[HULK/DIRECT-STAGE] XEX-staging-directory-created'
    }
    Write-Host '[HULK/DIRECT-STAGE] preconfigure-input-gates-passed'
    $StagedProjectAssets = $true
    Copy-Item -LiteralPath $GameXex -Destination (Join-Path $XexAssets 'default.xex') -Force

    # The Windows runner checks out the exact reviewed DiligentCore commit
    # with recursive submodules via actions/checkout. Do not perform a second
    # network clone from this build script.
    if (-not (Test-Path -LiteralPath (Join-Path $DiligentRoot '.git')) -or
        -not (Test-Path -LiteralPath (Join-Path $DiligentRoot 'CMakeLists.txt'))) {
        throw 'Pinned DiligentCore checkout or root CMakeLists.txt is missing.'
    }
    Write-Host '[HULK/DIRECT-STAGE] diligent-checkout-verify-start'
    $actualDiligent = (& git -C $DiligentRoot rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $actualDiligent -cne $DiligentCommit) {
        throw 'Standalone DiligentCore checkout does not match the reviewed Vulkan revision.'
    }
    $diligentSubmodules = @(& git -C $DiligentRoot submodule status --recursive 2>&1)
    if ($LASTEXITCODE -ne 0) {
        throw 'DiligentCore recursive submodule status check failed.'
    }
    $uninitialized = @($diligentSubmodules | Where-Object { ([string]$_) -match '^[-+U]' })
    if ($uninitialized.Count -ne 0) {
        foreach ($line in $uninitialized) {
            Write-Host ('[HULK/DIRECT-DILIGENT-SUBMODULE] ' + [string]$line)
        }
        throw 'DiligentCore has uninitialized or mismatched recursive submodules.'
    }
    Write-Host '[HULK/DIRECT-STAGE] diligent-checkout-verified'

    # Compile the actual zero-Xbox NativePC resource/session graph in the SAME
    # Windows workflow as the executable candidate. This is not a second
    # release product: it builds the canonical original IND/ARC runtime,
    # full AOT metadata package, and their link/stream/scene contract tests.
    # The graph has no XEX guest, ReXGlue, NativeX, or PPC code generation.
    $NativePcSource = Join-Path $RepoRoot 'native_port'
    # Reuse the USA XEX authenticated above. Restore its PE file image and
    # regenerate the 715-class catalog through PE PointerToRawData mapping.
    $NativeClassCatalogMapped = Join-Path $env:RUNNER_TEMP 'hulk-usa-class-catalog-mapped.bin'
    $NativeClassCatalogInclude = Join-Path $NativePcSource 'src/eor_native_original_class_catalog_data.inc'
    try {
        Invoke-CheckedWithSafeDiagnostics 'python' @(
            (Join-Path $RepoRoot 'ci/restore_usa_mapped_image.py'),$GameXex,$NativeClassCatalogMapped
        ) -FailureLabel 'USA class catalog PE restoration'
        Invoke-CheckedWithSafeDiagnostics 'python' @(
            (Join-Path $RepoRoot 'ci/generate_usa_native_class_catalog.py'),
            '--mapped-image',$NativeClassCatalogMapped,'--output',$NativeClassCatalogInclude
        ) -FailureLabel 'USA native class catalog generation'
        if (-not (Test-Path -LiteralPath $NativeClassCatalogInclude -PathType Leaf)) {
            throw 'USA native class catalog include was not generated.'
        }
        Write-Host '[HULK/CLASS-CATALOG] 715 USA registrations authenticated; PPC callbacks remain opaque tokens.'
    } finally {
        if (Test-Path -LiteralPath $NativeClassCatalogMapped -PathType Leaf) {
            Remove-Item -LiteralPath $NativeClassCatalogMapped -Force
        }
    }
    $NativePcGraphBuildDir = Join-Path $env:RUNNER_TEMP 'hulk-nativepc-session-graph'
    if (Test-Path -LiteralPath $NativePcGraphBuildDir) {
        Remove-Item -LiteralPath $NativePcGraphBuildDir -Recurse -Force
    }
    $nativePcCmakeArgs = @(
        '-S',$NativePcSource,'-B',$NativePcGraphBuildDir,'-G','Ninja',
        '-DCMAKE_C_COMPILER=clang-cl',
        '-DCMAKE_CXX_COMPILER=clang-cl',
        '-DCMAKE_BUILD_TYPE=Release',
        "-DCMAKE_C_FLAGS=$CpuBaseline",
        "-DCMAKE_CXX_FLAGS=$CpuBaseline",
        '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
        '-DBUILD_TESTING=ON',
        '-DHULK_NATIVE_EOR_VULKAN_ONLY=ON',
        '-DHULK_NATIVE_EOR_PC_GPU_ONLY=ON',
        '-DHULK_NATIVE_AVX2=OFF',
        "-DHULK_NATIVE_DILIGENT_SOURCE_DIR=$DiligentRoot"
    )
    if ($env:HULK_SCCACHE_EXE) {
        if (-not (Test-Path -LiteralPath $env:HULK_SCCACHE_EXE -PathType Leaf)) {
            throw 'Configured private sccache executable is missing.'
        }
        $nativePcCmakeArgs += "-DCMAKE_C_COMPILER_LAUNCHER=$($env:HULK_SCCACHE_EXE)"
        $nativePcCmakeArgs += "-DCMAKE_CXX_COMPILER_LAUNCHER=$($env:HULK_SCCACHE_EXE)"
    }
    Write-Host '[HULK/NATIVEPC-SESSION] configure original-ARC + AOT + Vulkan host graph'
    Invoke-CheckedWithSafeDiagnostics 'cmake' $nativePcCmakeArgs -FailureLabel 'NativePC original-ARC session configure'
    $nativePcTargets = @(
        'eor_native_pc_game_runtime_link_test',
        'eor_native_pc_original_arc_runtime_test',
        'eor_native_pc_archive_source_test',
        'eor_native_dataset_reference_resolver_test',
        'eor_native_original_class_catalog_test',
        'eor_native_pc_texture_source_test',
        'eor_native_scene_submission_test',
        'eor_native_world_stream_test'
    )
    Write-Host '[HULK/NATIVEPC-SESSION] build integrated runtime and scene/stream contract tests'
    Invoke-CheckedWithSafeDiagnostics 'cmake' (@('--build',$NativePcGraphBuildDir,'--target') + $nativePcTargets + @('--parallel','2')) -FailureLabel 'NativePC original-ARC session build'
    try {
        Invoke-CheckedWithSafeDiagnostics 'ctest' @(
            '--test-dir',$NativePcGraphBuildDir,
            '-R','^(eor_native_pc_game_runtime_link_test|eor_native_pc_original_arc_runtime_test|eor_native_pc_archive_source_test|eor_native_dataset_reference_resolver_test|eor_native_original_class_catalog_test|eor_native_pc_texture_source_test|eor_native_scene_submission_test|eor_native_world_stream_test)$',
            '--output-on-failure'
        ) -FailureLabel 'NativePC original-ARC session CTest'
    } catch {
        Write-SafeNativePcSessionCtestFailures
        throw
    }
    Write-Host '[HULK/NATIVEPC-SESSION] canonical ARC runtime + AOT composition + source/archive/texture/stream/scene tests passed'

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
    Write-Host '[HULK/DIRECT-STAGE] cmake-configure-start'
    $cmakeOutput = @()
    $cmakeCode = 1
    $cmakeProcess = $null
    try {
        # Invoke CMake through ProcessStartInfo instead of PowerShell's native
        # stderr stream. CMake configure runs Python unittest fixtures whose
        # normal progress output is written to stderr; the native-command
        # pipeline can surface that text as an ErrorRecord before CMake exits.
        $cmakeCommand = Get-Command 'cmake' -CommandType Application -ErrorAction Stop |
            Select-Object -First 1
        $cmakeExecutable = [string]$cmakeCommand.Path
        if ([string]::IsNullOrWhiteSpace($cmakeExecutable) -or
            -not (Test-Path -LiteralPath $cmakeExecutable -PathType Leaf)) {
            throw ('PowerShell resolved cmake but its ApplicationInfo.Path is not an executable file: ' + $cmakeExecutable)
        }
        Write-Host '[HULK/DIRECT-STAGE] cmake-executable-resolved'
        $startInfo = [System.Diagnostics.ProcessStartInfo]::new()
        $cmakeWorkingDirectory = [string]$env:RUNNER_TEMP
        if ([string]::IsNullOrWhiteSpace($cmakeWorkingDirectory) -or
            -not (Test-Path -LiteralPath $cmakeWorkingDirectory -PathType Container)) {
            throw 'CMake child-process working directory is missing or invalid.'
        }
        $startInfo.FileName = $cmakeExecutable
        # CMake receives absolute -S/-B paths. Launch from the verified short
        # runner temp directory so a mapped/long checkout path is never required
        # as the child process current directory.
        $startInfo.WorkingDirectory = $cmakeWorkingDirectory
        $startInfo.UseShellExecute = $false
        $startInfo.CreateNoWindow = $true
        $startInfo.RedirectStandardOutput = $true
        $startInfo.RedirectStandardError = $true
        $encodedArguments = foreach ($argument in $cmakeArgs) {
            ConvertTo-WindowsProcessArgument -Value ([string]$argument)
        }
        $startInfo.Arguments = $encodedArguments -join ' '

        Write-Host '[HULK/DIRECT-STAGE] cmake-launch-preflight executable-present=true working-directory-present=true'
        $cmakeProcess = [System.Diagnostics.Process]::new()
        $cmakeProcess.StartInfo = $startInfo
        if (-not $cmakeProcess.Start()) {
            throw 'Unable to start the CMake configure process.'
        }
        # Drain both pipes asynchronously before waiting to avoid pipe deadlocks.
        $stdoutTask = $cmakeProcess.StandardOutput.ReadToEndAsync()
        $stderrTask = $cmakeProcess.StandardError.ReadToEndAsync()
        $cmakeProcess.WaitForExit()
        $cmakeCode = $cmakeProcess.ExitCode
        $cmakeStdout = $stdoutTask.GetAwaiter().GetResult()
        $cmakeStderr = $stderrTask.GetAwaiter().GetResult()
        $cmakeOutput = [System.Collections.Generic.List[string]]::new()
        $cmakeStdoutLines = [System.Text.RegularExpressions.Regex]::Split($cmakeStdout, '\r?\n')
        $cmakeStderrLines = [System.Text.RegularExpressions.Regex]::Split($cmakeStderr, '\r?\n')
        foreach ($line in $cmakeStdoutLines) {
            if (-not [string]::IsNullOrWhiteSpace($line)) {
                [void]$cmakeOutput.Add('[stdout] ' + $line)
            }
        }
        foreach ($line in $cmakeStderrLines) {
            if (-not [string]::IsNullOrWhiteSpace($line)) {
                [void]$cmakeOutput.Add('[stderr] ' + $line)
            }
        }
        Write-Host ('[HULK/CMAKE-PROCESS] stdout-lines=' + $cmakeStdoutLines.Count + ' stderr-lines=' + $cmakeStderrLines.Count + ' preserved-lines=' + $cmakeOutput.Count)
        Write-Host '[HULK/DIRECT-STAGE] cmake-process-streams-captured'
    } catch {
        $exception = $_.Exception
        $rootException = $exception
        while ($rootException.InnerException) { $rootException = $rootException.InnerException }
        $cmakeException = ([string]$rootException.Message) -replace '(?i)[A-Z]:\\[^\\\s]+', '<absolute-path>'
        Write-Host ('[HULK/CMAKE-POWERSHELL] ' + $cmakeException)
        Write-Host ('[HULK/CMAKE-POWERSHELL] exception-type=' + $rootException.GetType().FullName)
        Write-Host ('[HULK/CMAKE-POWERSHELL] hresult=' + $rootException.HResult)
        if ($rootException -is [System.ComponentModel.Win32Exception]) {
            Write-Host ('[HULK/CMAKE-POWERSHELL] win32-error=' + $rootException.NativeErrorCode)
        }
        throw 'Direct XEXRecomp CMake configure process could not be started or collected.'
    } finally {
        if ($cmakeProcess) { $cmakeProcess.Dispose() }
    }
    if ($cmakeCode -ne 0) {
        Write-Host ('[HULK/DIRECT-STAGE] cmake-configure-failed exit=' + $cmakeCode)
        foreach ($item in ($cmakeOutput | Select-Object -Last 60)) {
            $line = [string]$item
            $safe = $line -replace '(?i)[A-Z]:\\[^\\\s]+', '<absolute-path>'
            Write-Host ('[HULK/CMAKE-OUTPUT] ' + $safe)
        }
        throw ('Direct XEXRecomp CMake configure failed with exit code ' + $cmakeCode)
    }
    Write-Host '[HULK/DIRECT-STAGE] cmake-configure-complete'

    $compileDb = Join-Path $BuildDir 'compile_commands.json'
    if (-not (Test-Path -LiteralPath $compileDb -PathType Leaf)) {
        throw 'Direct XEXRecomp configure did not emit compile_commands.json.'
    }
    # Audit the actual generated commands, not just CMake source or properties.
    Invoke-Checked 'python' @('ci/replay_diligent_compile.py',$compileDb,'--audit-launcher-only')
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
    Invoke-Checked 'python' @('native_port/recompiler/tools/test_zero_xbox_gate.py')

    # Match the upstream XEXRecomp build model: the CMake target graph owns
    # scanner -> PPC translation -> generated C++ -> final EXE dependencies.
    # Build the bounded validation targets and the game in one Ninja invocation;
    # --parallel 2 limits memory pressure without manually rebuilding each phase.
    $buildTargets = @(
        'eor_native_havok_heap_test',
        'eor_native_havok_backend_test',
        'eor_native_havok_packfile_image_test',
        'eor_native_havok_scheduler_test',
        'eor_native_havok_fixed_provider_test',
        'eor_native_havok_worker_context_test',
        'eor_native_havok_job_queue_test',
        'eor_native_havok_thread_memory_test',
        'hulk_cloud_vulkan_pixel_test',
        'hulk_original_target_graph_test',
        'hulk_xex_abi_tests',
        'incredible_hulk'
    )
    $buildArguments = @('--build',$BuildDir,'--target') + $buildTargets + @('--parallel','2')
    Invoke-Checked 'cmake' $buildArguments

    try {
        Invoke-CheckedWithSafeDiagnostics 'ctest' @(
            '--test-dir',$BuildDir,
            '-R','^eor_native_havok_(heap|backend|packfile_image|scheduler|fixed_provider|worker_context|thread_memory|job_queue)_test',
            '--output-on-failure'
        ) -FailureLabel 'Native Havok CTest regressions'
    } catch {
        Write-SafeNativeHavokCtestFailures
        throw
    }
    Write-Host '[HULK/NATIVE-HAVOK-OWNER] native heap, backend, immutable packfile ownership, 60 Hz scheduler, fixed-region provider, prepared worker-context ABI and per-thread cache/stack-header regressions passed.'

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

    try {
        Invoke-Checked 'ctest' @('--test-dir',$BuildDir,'-R','^hulk_xex_','--output-on-failure')
    } catch {
        Write-SafeNativeXexCtestFailures
        throw
    }

    $exe = Join-Path $BuildDir 'incredible_hulk.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
        throw 'Unified direct runtime did not link incredible_hulk.exe.'
    }
    if (Test-Path -LiteralPath (Join-Path $BuildDir 'incredible_hulk.dll')) {
        throw 'Static USA guest build unexpectedly emitted an incredible_hulk.dll sidecar.'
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
        'native_port/recompiler/tools/package_xexrecomp_qa.py',
        '--build',$BuildDir,
        '--crt',$crt,
        '--project',$XexProject,
        '--output',$OutputZip,
        '--revision',$SourceSha,
        '--source-tree',$SourceTree,
        '--eor-source',$EorSource,
        '--game-code-linkage','static_builtin'
    )
    Invoke-Checked 'python' @(
        'native_port/recompiler/tools/package_xexrecomp_qa.py',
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
    Write-Host '[HULK/XEXRECOMP-QA] Direct XEXRecomp USA guest + NativePort EoR Vulkan host candidate packaged and audited; NOT zero-Xbox and NOT gameplay-certified.'
} finally {
    if ($StagedProjectAssets -and (Test-Path -LiteralPath $XexAssets)) {
        Remove-Item -LiteralPath $XexAssets -Recurse -Force
    }
}

