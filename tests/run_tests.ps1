# Windows PowerShell equivalent of tests/run_tests.sh
# Run from the project root:
#   powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\run_tests.ps1
# Regenerate expected files:
#   powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\run_tests.ps1 -Update

param(
    [switch]$Update
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Binary = Join-Path $ProjectRoot 'minorb.exe'
$ExpectedDir = Join-Path $ProjectRoot 'tests\expected'
$script:FailureCount = 0
$script:CheckCount = 0
$Utf8NoBom = New-Object System.Text.UTF8Encoding($false)

if (-not (Test-Path -LiteralPath $Binary -PathType Leaf)) {
    Write-Host 'ERROR: minorb.exe was not found. Build the project first.' -ForegroundColor Red
    exit 2
}

function Invoke-MinorB {
    param(
        [Parameter(Mandatory = $true)][string]$Arguments
    )

    $startInfo = New-Object System.Diagnostics.ProcessStartInfo
    $startInfo.FileName = $script:Binary
    $startInfo.Arguments = $Arguments
    $startInfo.WorkingDirectory = $script:ProjectRoot
    $startInfo.UseShellExecute = $false
    $startInfo.CreateNoWindow = $true
    $startInfo.RedirectStandardOutput = $true
    $startInfo.RedirectStandardError = $true
    $startInfo.StandardOutputEncoding = [System.Text.Encoding]::UTF8
    $startInfo.StandardErrorEncoding = [System.Text.Encoding]::UTF8

    $process = New-Object System.Diagnostics.Process
    $process.StartInfo = $startInfo
    [void]$process.Start()
    $stdoutTask = $process.StandardOutput.ReadToEndAsync()
    $stderrTask = $process.StandardError.ReadToEndAsync()
    $process.WaitForExit()
    $stdout = $stdoutTask.Result
    $stderr = $stderrTask.Result

    return [PSCustomObject]@{
        Output = $stdout
        Error = $stderr
        ExitCode = $process.ExitCode
    }
}

function Normalize-Newlines {
    param([string]$Text)
    return $Text.Replace("`r`n", "`n").Replace("`r", "`n")
}

function Test-GoldenFile {
    param(
        [string]$Name,
        [string]$Actual,
        [string]$ExpectedPath
    )

    $script:CheckCount++
    $actualText = Normalize-Newlines $Actual

    if ($Update) {
        [System.IO.File]::WriteAllText($ExpectedPath, $actualText, $script:Utf8NoBom)
        return
    }

    if (-not (Test-Path -LiteralPath $ExpectedPath -PathType Leaf)) {
        Write-Host "FAIL: $Name (expected file missing: $ExpectedPath)" -ForegroundColor Red
        $script:FailureCount++
        return
    }

    $expectedText = Normalize-Newlines ([System.IO.File]::ReadAllText($ExpectedPath, [System.Text.Encoding]::UTF8))
    if ($actualText -cne $expectedText) {
        Write-Host "FAIL: $Name" -ForegroundColor Red
        $actualLines = $actualText -split "`n"
        $expectedLines = $expectedText -split "`n"
        $limit = [Math]::Max($actualLines.Length, $expectedLines.Length)
        $shown = 0
        for ($i = 0; $i -lt $limit -and $shown -lt 10; $i++) {
            $a = if ($i -lt $actualLines.Length) { $actualLines[$i] } else { '<missing>' }
            $e = if ($i -lt $expectedLines.Length) { $expectedLines[$i] } else { '<missing>' }
            if ($a -cne $e) {
                Write-Host "  line $($i + 1) expected: $e" -ForegroundColor DarkYellow
                Write-Host "  line $($i + 1) actual:   $a" -ForegroundColor DarkYellow
                $shown++
            }
        }
        $script:FailureCount++
    }
}

function Test-ExitCode {
    param(
        [string]$Name,
        [int]$Actual,
        [int]$Expected
    )

    $script:CheckCount++
    if (-not $Update -and $Actual -ne $Expected) {
        Write-Host "FAIL: $Name (expected exit $Expected, got $Actual)" -ForegroundColor Red
        $script:FailureCount++
    }
}

function Get-TestFiles {
    param([string]$RelativeDirectory)
    $directory = Join-Path $script:ProjectRoot $RelativeDirectory
    if (-not (Test-Path -LiteralPath $directory -PathType Container)) {
        return @()
    }
    return @(Get-ChildItem -LiteralPath $directory -Filter '*.b' -File | Sort-Object Name)
}

# Phase 1: valid programs
foreach ($file in (Get-TestFiles 'tests\valid')) {
    $base = [System.IO.Path]::GetFileNameWithoutExtension($file.Name)
    $relativeFile = 'tests/valid/' + $file.Name

    $result = Invoke-MinorB "--check `"$relativeFile`""
    if ($result.Output -match '\[(lexical|syntax)\]') {
        Write-Host "FAIL: $base should be free of lexical and syntax errors:" -ForegroundColor Red
        Write-Host $result.Output
        $script:FailureCount++
    }

    foreach ($mode in @('tokens', 'ast', 'html')) {
        $result = Invoke-MinorB "--$mode `"$relativeFile`""
        Test-GoldenFile "$base.$mode" $result.Output (Join-Path $script:ExpectedDir "$base.$mode")
    }
}

# Phase 1: invalid programs
foreach ($file in (Get-TestFiles 'tests\invalid')) {
    $base = [System.IO.Path]::GetFileNameWithoutExtension($file.Name)
    $relativeFile = 'tests/invalid/' + $file.Name

    $result = Invoke-MinorB "--check `"$relativeFile`""
    Test-ExitCode "$base.check-exit" $result.ExitCode 1
    Test-GoldenFile "$base.diag" $result.Output (Join-Path $script:ExpectedDir "$base.diag")

    foreach ($mode in @('ast', 'ansi')) {
        $result = Invoke-MinorB "--$mode `"$relativeFile`""
        Test-GoldenFile "$base.$mode" $result.Output (Join-Path $script:ExpectedDir "$base.$mode")
    }
}

# Phase 2: semantic analysis
foreach ($file in (Get-TestFiles 'tests\semantic')) {
    $base = [System.IO.Path]::GetFileNameWithoutExtension($file.Name)
    $relativeFile = 'tests/semantic/' + $file.Name

    $result = Invoke-MinorB "--check `"$relativeFile`""
    $expectedDiagPath = Join-Path $script:ExpectedDir "$base.diag"
    Test-GoldenFile "$base.diag" $result.Output $expectedDiagPath
    $expectedDiagText = [System.IO.File]::ReadAllText($expectedDiagPath, [System.Text.Encoding]::UTF8)
    $expectedExitCode = if ($expectedDiagText -match ': error \[') { 1 } else { 0 }
    Test-ExitCode "$base.check-exit" $result.ExitCode $expectedExitCode

    $result = Invoke-MinorB "--symbols `"$relativeFile`""
    Test-GoldenFile "$base.symbols" $result.Output (Join-Path $script:ExpectedDir "$base.symbols")

    $result = Invoke-MinorB "--ast `"$relativeFile`""
    Test-GoldenFile "$base.ast" $result.Output (Join-Path $script:ExpectedDir "$base.ast")
}

if ($Update) {
    Write-Host "Golden files updated ($script:CheckCount checks)." -ForegroundColor Green
    exit 0
}

if ($script:FailureCount -eq 0) {
    Write-Host "All $script:CheckCount checks passed." -ForegroundColor Green
    exit 0
}

Write-Host "$script:FailureCount failure(s) out of $script:CheckCount checks." -ForegroundColor Red
exit 1
