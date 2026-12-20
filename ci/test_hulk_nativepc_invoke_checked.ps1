$ErrorActionPreference = 'Stop'
$builder = Join-Path $PSScriptRoot 'build_hulk_nativepc_direct.ps1'
$tokens = $null
$parseErrors = $null
$ast = [System.Management.Automation.Language.Parser]::ParseFile(
    $builder, [ref]$tokens, [ref]$parseErrors)
if ($parseErrors.Count) { throw 'NativePC builder could not be parsed.' }
$functions = @($ast.FindAll({ param($node)
    $node -is [System.Management.Automation.Language.FunctionDefinitionAst] -and
    $node.Name -eq 'Invoke-Checked'
}, $true))
if ($functions.Count -ne 1) { throw 'Expected one Invoke-Checked definition.' }
. ([scriptblock]::Create($functions[0].Extent.Text))
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$originalLocation = (Get-Location).Path
$whoami = (Get-Command whoami.exe -ErrorAction Stop).Source
Invoke-Checked $whoami @()
if ((Get-Location).Path -ne $originalLocation) { throw 'Successful invocation changed location.' }
$pwsh = (Get-Command pwsh -ErrorAction Stop).Source
$failedAsExpected = $false
try {
    Invoke-Checked $pwsh @('-NoProfile','-NonInteractive','-Command','exit 7')
} catch {
    if ($_.Exception.Message -notmatch 'Command failed with exit code 7:') { throw }
    $failedAsExpected = $true
}
if (-not $failedAsExpected) { throw 'Nonzero exit was not rejected.' }
if ((Get-Location).Path -ne $originalLocation) { throw 'Failed invocation changed location.' }
Write-Host '[HULK/INVOKE-CHECKED] Empty arguments and failure propagation passed.'
