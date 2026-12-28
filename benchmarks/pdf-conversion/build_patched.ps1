# Builds the two experimental binaries into $Work\patched, outside the repository:
# the AnyDoc wrapper with fix\spaced-dot-leaders.patch, and the pdf-inspector probe.
# Needs cargo, git and a prior build of tools\anydoc-wrapper (for the crate source).
param([Parameter(Mandatory)][string]$Work)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$wrapper = Resolve-Path "$PSScriptRoot\..\..\tools\anydoc-wrapper"
$crate = Get-Item "$env:USERPROFILE\.cargo\registry\src\*\pdf-inspector-1.17.0" | Select-Object -First 1
$build = "$Work\patch-build"
New-Item -ItemType Directory -Force $build, "$Work\patched" | Out-Null
Copy-Item -Recurse -Force "$wrapper\Cargo.toml", "$wrapper\Cargo.lock", "$wrapper\src" $build
Remove-Item -Recurse -Force "$build\pdf-inspector" -ErrorAction SilentlyContinue
Copy-Item -Recurse $crate "$build\pdf-inspector"
git -C "$build\pdf-inspector" init --quiet
git -C "$build\pdf-inspector" apply "$PSScriptRoot\fix\spaced-dot-leaders.patch"
Add-Content "$build\Cargo.toml" "`n[patch.crates-io]`npdf-inspector = { path = `"pdf-inspector`" }`n`n[workspace]`nexclude = [`"pdf-inspector`"]"
$env:CARGO_TARGET_DIR = "$Work\target-patched"
cargo build --release --manifest-path "$build\Cargo.toml"
Copy-Item "$env:CARGO_TARGET_DIR\release\fastmd-anydoc.exe" "$Work\patched"
$env:CARGO_TARGET_DIR = "$Work\target-probe"
cargo build --release --manifest-path "$PSScriptRoot\probe\Cargo.toml"
Copy-Item "$env:CARGO_TARGET_DIR\release\pdfprobe.exe" "$Work\patched"
