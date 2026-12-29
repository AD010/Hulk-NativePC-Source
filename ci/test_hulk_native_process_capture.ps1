$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'hulk_native_process_capture.ps1')

$python = Get-Command 'python' -CommandType Application -ErrorAction Stop |
    Select-Object -First 1
if (-not $python -or -not $python.Path) {
    throw 'Python application path did not resolve for the native process capture test.'
}

$work = Join-Path ([System.IO.Path]::GetTempPath()) 'hulk native process capture regression'
New-Item -ItemType Directory -Force -Path $work | Out-Null
try {
    $child = Join-Path $work 'emit_both_streams.py'
    @'
import sys

for index in range(12000):
    print(f"stdout-{index:05d}")
    print(f"stderr-{index:05d}", file=sys.stderr)

sys.exit(7)
'@ | Set-Content -LiteralPath $child -Encoding utf8

    $result = Invoke-CapturedNativeProcess -Executable 'python' -Arguments @($child) -WorkingDirectory $work
    if ($result.ExitCode -ne 7) {
        throw ("Native process exit code was not preserved; expected 7, got " + $result.ExitCode)
    }
    if (-not $result.Stdout.Contains('stdout-11999')) {
        throw 'Native process stdout tail was truncated.'
    }
    if (-not $result.Stderr.Contains('stderr-11999')) {
        throw 'Native process stderr tail was truncated.'
    }
    $stdoutLines = @($result.Output | Where-Object { $_.StartsWith('[stdout] ') })
    $stderrLines = @($result.Output | Where-Object { $_.StartsWith('[stderr] ') })
    if ($stdoutLines.Count -ne 12000 -or $stderrLines.Count -ne 12000) {
        throw ("Native process line capture mismatch: stdout=" + $stdoutLines.Count +
            " stderr=" + $stderrLines.Count)
    }
    Write-Host '[HULK/PROCESS-CAPTURE] PASS: 12000 stdout lines, 12000 stderr lines, exit code 7.'
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
