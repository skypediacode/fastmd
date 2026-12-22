# Build local Store artifacts; never publish, submit, or modify Git.
[CmdletBinding(SupportsShouldProcess)]
param(
    [ValidatePattern('^v?\d+\.\d+\.\d+$')]
    [string]$Version,
    [ValidateSet('Release')]
    [string]$Config = 'Release',
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$cmake = Get-Content (Join-Path $Root 'CMakeLists.txt') -Raw -Encoding utf8
if ($cmake -notmatch 'project\(FastMD VERSION (\d+\.\d+\.\d+)\b') {
    throw 'Cannot read the application version from CMakeLists.txt.'
}
$appVersion = $Matches[1]
if ($Version -and ($Version -replace '^v', '') -ne $appVersion) {
    throw "Requested version $Version does not match application version $appVersion. Update version files first."
}
$msixVersion = "$appVersion.0"
foreach ($part in $appVersion.Split('.')) {
    if ([long]$part -gt 65535) { throw 'MSIX version components must be at most 65535.' }
}
foreach ($script in @('sync-bundled-tools.ps1', 'build-msix.ps1')) {
    if (!(Test-Path (Join-Path $PSScriptRoot $script))) { throw "Missing $script" }
}
if (!$PSCmdlet.ShouldProcess("FastMD $msixVersion (x64 and Arm64)", 'Sync tools, build and validate Store packages with symbols')) {
    return
}
# AnyDoc is architecture-specific. Prepare both targets before packaging either;
# the deployment helpers can then safely skip their redundant sync calls.
foreach ($architecture in @('x64', 'arm64')) {
    & (Join-Path $PSScriptRoot 'sync-bundled-tools.ps1') -Architecture $architecture
}
foreach ($architecture in @('x64', 'arm64')) {
    & (Join-Path $PSScriptRoot 'build-msix.ps1') -Version $msixVersion `
        -Architecture $architecture -Config $Config -Clean:$Clean -SkipToolSync
    $suffix = if ($architecture -eq 'x64') { '' } else { '-arm64' }
    foreach ($extension in @('msix', 'msixupload')) {
        $artifact = Join-Path $Root "dist\FastMD-$msixVersion$suffix.$extension"
        if (!(Test-Path $artifact -PathType Leaf)) { throw "Missing Store artifact: $artifact" }
        Write-Host $artifact -ForegroundColor Green
    }
}
Write-Host 'Store packages are ready. Test them, then upload both .msixupload files to Partner Center.'
Write-Host 'Nothing was submitted, committed, pushed, or uploaded. Publishing is done by build-all-and-publish-to-github.ps1.'
