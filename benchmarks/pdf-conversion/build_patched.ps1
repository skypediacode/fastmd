# Builds two binaries into $Work\patched, outside the repository: the AnyDoc
# wrapper with the spaced-dot-leader fix (vendored in tools\anydoc-wrapper since
# it was adopted) and the pdf-inspector probe. Needs cargo.
param([Parameter(Mandatory)][string]$Work)
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
New-Item -ItemType Directory -Force "$Work\patched" | Out-Null
$env:CARGO_TARGET_DIR = "$Work\target-patched"
cargo build --release --manifest-path "$PSScriptRoot\..\..\tools\anydoc-wrapper\Cargo.toml"
Copy-Item "$env:CARGO_TARGET_DIR\release\fastmd-anydoc.exe" "$Work\patched"
$env:CARGO_TARGET_DIR = "$Work\target-probe"
cargo build --release --manifest-path "$PSScriptRoot\probe\Cargo.toml"
Copy-Item "$env:CARGO_TARGET_DIR\release\pdfprobe.exe" "$Work\patched"
