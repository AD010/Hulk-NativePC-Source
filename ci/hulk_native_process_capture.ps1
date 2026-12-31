function ConvertTo-WindowsProcessArgument {
    param([Parameter(Mandatory=$true)][AllowEmptyString()][string]$Value)
    if ($Value.Length -gt 0 -and $Value -notmatch '[\s"]') { return $Value }

    # Quote for the Windows CRT command-line parser (also valid in .NET Framework).
    $quoted = [System.Text.StringBuilder]::new()
    [void]$quoted.Append('"')
    $backslashCount = 0
    foreach ($character in $Value.ToCharArray()) {
        if ([int]$character -eq 92) {
            $backslashCount++
            continue
        }
        if ([int]$character -eq 34) {
            [void]$quoted.Append(('\' * (2 * $backslashCount + 1)))
            [void]$quoted.Append('"')
            $backslashCount = 0
            continue
        }
        if ($backslashCount -gt 0) {
            [void]$quoted.Append(('\' * $backslashCount))
            $backslashCount = 0
        }
        [void]$quoted.Append($character)
    }
    if ($backslashCount -gt 0) {
        [void]$quoted.Append(('\' * (2 * $backslashCount)))
    }
    [void]$quoted.Append('"')
    return $quoted.ToString()
}

function Invoke-CapturedNativeProcess {
    param(
        [Parameter(Mandatory=$true)][string]$Executable,
        [Parameter(Mandatory=$true)][AllowEmptyCollection()][string[]]$Arguments,
        [Parameter(Mandatory=$true)][string]$WorkingDirectory
    )

    $application = Get-Command $Executable -CommandType Application -ErrorAction Stop |
        Select-Object -First 1
    $executablePath = [string]$application.Path
    if ([string]::IsNullOrWhiteSpace($executablePath) -or
        -not (Test-Path -LiteralPath $executablePath -PathType Leaf)) {
        throw ("Native executable did not resolve to an existing file: " + $Executable)
    }
    if ([string]::IsNullOrWhiteSpace($WorkingDirectory) -or
        -not (Test-Path -LiteralPath $WorkingDirectory -PathType Container)) {
        throw ("Native process working directory is missing: " + $WorkingDirectory)
    }

    $startInfo = [System.Diagnostics.ProcessStartInfo]::new()
    $startInfo.FileName = $executablePath
    $startInfo.WorkingDirectory = (Resolve-Path -LiteralPath $WorkingDirectory).Path
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true
    $encodedArguments = foreach ($argument in $Arguments) {
        ConvertTo-WindowsProcessArgument -Value ([string]$argument)
    }
    $startInfo.Arguments = $encodedArguments -join ' '

    $process = [System.Diagnostics.Process]::new()
    try {
        $process.StartInfo = $startInfo
        if (-not $process.Start()) {
            throw ("Unable to start native process: " + $Executable)
        }

        # Start both readers before waiting. This prevents either redirected
        # pipe from filling while the child is still writing to the other.
        $stdoutTask = $process.StandardOutput.ReadToEndAsync()
        $stderrTask = $process.StandardError.ReadToEndAsync()
        $process.WaitForExit()
        $stdout = $stdoutTask.GetAwaiter().GetResult()
        $stderr = $stderrTask.GetAwaiter().GetResult()
        $output = [System.Collections.Generic.List[string]]::new()
        foreach ($line in [System.Text.RegularExpressions.Regex]::Split([string]$stdout, '\r\n|\n|\r')) {
            if (-not [string]::IsNullOrWhiteSpace($line)) {
                [void]$output.Add('[stdout] ' + $line)
            }
        }
        foreach ($line in [System.Text.RegularExpressions.Regex]::Split([string]$stderr, '\r\n|\n|\r')) {
            if (-not [string]::IsNullOrWhiteSpace($line)) {
                [void]$output.Add('[stderr] ' + $line)
            }
        }

        return [pscustomobject]@{
            ExitCode = [int]$process.ExitCode
            Output = $output.ToArray()
            Stdout = [string]$stdout
            Stderr = [string]$stderr
        }
    } finally {
        $process.Dispose()
    }
}
