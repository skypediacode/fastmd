# Builds the x64 tests and runs all of them in parallel.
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

$arguments = @("--test-dir", $buildDir, "--output-on-failure", "--no-tests=error", "-j", $Jobs)
if ($Filter) { $arguments += @("-R", $Filter) }
& $ctest @arguments
exit $LASTEXITCODE
