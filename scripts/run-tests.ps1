# Builds the x64 tests and runs all of them in parallel, then the Rust tests of
# the AnyDoc wrapper (named AnyDocWrapper for -Filter; skipped without cargo).
#   .\scripts\run-tests.ps1                 everything
#   .\scripts\run-tests.ps1 -Filter Pdf     tests whose name matches a pattern
#   .\scripts\run-tests.ps1 -NoBuild        without building first
param(
    [string]$Filter,
    [switch]$NoBuild,
    [int]$Jobs = [Math]::Max(1, [int]([Environment]::ProcessorCount / 3))
)

$ErrorActionPreference = "Stop"
$Root = Split-Path $PSScriptRoot -Parent
$buildDir = Join-Path $Root "build"

if (!$NoBuild) { & (Join-Path $PSScriptRoot "build.ps1") -Tests }

$QtRoot = if ($env:FASTMD_QT_ROOT) { $env:FASTMD_QT_ROOT } else { "C:\Qt" }
$ctest = Join-Path $QtRoot "Tools\CMake_64\bin\ctest.exe"
if (!(Test-Path $ctest)) { $ctest = (Get-Command ctest -ErrorAction Stop).Source }

$wrapper = !$Filter -or "AnyDocWrapper" -match $Filter
# A pattern naming only the wrapper matches no ctest test.
$noTests = if ($Filter -and $wrapper) { "ignore" } else { "error" }

$arguments = @("--test-dir", $buildDir, "--output-on-failure", "--no-tests=$noTests", "-j", $Jobs)
if ($Filter) { $arguments += @("-R", $Filter) }
& $ctest @arguments
$result = $LASTEXITCODE

if ($wrapper) {
    $cargo = (Get-Command cargo -ErrorAction SilentlyContinue).Source
    if (!$cargo) {
        $fallback = Join-Path $env:USERPROFILE ".cargo\bin\cargo.exe"
        if (Test-Path $fallback) { $cargo = $fallback }
    }
    if ($cargo) {
        Write-Host "`nAnyDocWrapper: cargo test" -ForegroundColor Cyan
        # From the wrapper directory, so a rust-toolchain.toml there is honoured.
        Push-Location (Join-Path $Root "tools\anydoc-wrapper")
        try { & $cargo test --locked }
        finally { Pop-Location }
        if ($LASTEXITCODE -ne 0) {
            Write-Host "AnyDocWrapper tests FAILED." -ForegroundColor Red
            if ($result -eq 0) { $result = $LASTEXITCODE }
        }
    } else {
        Write-Warning "Rust toolchain not found - the AnyDoc wrapper tests were NOT run."
    }
}
exit $result
