# Store distribution and releases

FastMD ships through Microsoft Store. This repository (`skypediacode/fastmd`)
holds the application source, build scripts, website (`docs/`), maintainer
documentation (`dev-docs/`) and release notes. See
[script usage](../scripts/README.md#store-release-workflow) for the commands.

## Workflow

- `scripts/build-store-release.ps1` derives the version from `CMakeLists.txt`,
  rejects a conflicting explicit version, syncs bundled tools for both
  architectures and builds x64 then Arm64 Store packages. It never publishes.
- `scripts/build-all-and-publish-to-github.ps1` wraps it: preflight, build and
  validate, push `main` (fast-forward only), push the annotated `vX.Y.Z` tag, and
  download the Store launcher from the `store-installer` release (checked against its
  pinned SHA-256), build the portable ZIPs for x64 and Arm64, and create a GitHub
  Release from that tag carrying the changelog section as notes and three assets:
  `FastMD.Installer.exe`, `FastMD-Portable-<version>-x64.zip` and
  `FastMD-Portable-<version>-arm64.zip`. It never commits.
- MSIX packaging stages runtime assets and the shell extension, creates PRI and
  manifest data, validates packages and native dependencies, signs locally with a
  test certificate, archives symbols and writes MSIX and MSIXUPLOAD files.
  The MSIX packaging reuses the deployment helper with `-SkipArchive`; the portable
  ZIPs come from `build-and-create-portable-app.ps1`, once per architecture.
- Store submission to Partner Center is manual.

## Permanent installer

`FastMD.Installer.exe` is a permanent Store launcher attached once to the
`store-installer` release. It installs the version currently available to the
user through Microsoft Store and is not a standalone installer.
`https://github.com/skypediacode/fastmd/releases/download/store-installer/FastMD.Installer.exe`
(SHA-256 `bbefb47d09f82c88f28c4be25ae32dc2d7d5e45781633d5373e985f925a20a2b`).
Routine tooling only reads that asset: it downloads it to attach a copy to each
version release, checked against the pinned hash, and never changes it.

## What a clone needs

The packaging scripts and the logos under
`windows-store-images/PackageAssets` are tracked. These inputs are not:

- `cert/`: a local test certificate, generated on first use.
- Converter binaries: `scripts/sync-bundled-tools.ps1` downloads or builds them
  from pinned versions.
- Qt 6.11.1 (`FASTMD_QT_ROOT`, default `C:\Qt`), Visual Studio 2022 with C++
  tools, a Windows 10/11 SDK, and Rust for AnyDoc and ARM64 Weavon.

Qt and the bundled tools are pinned. MSVC, the VC++ runtime and the Windows SDK
are whatever is newest on the build machine, and x64 `windeployqt` adds
`dxcompiler.dll`/`dxil.dll` only when it can find them, so two machines can
produce different packages. `dist/build-receipt.json` records what was released.

The manifest carries the Partner Center publisher and package identity. A fork
must replace them in `scripts/build-msix.ps1`.

## ARM64 runtime validation (outstanding)

ARM64 packages are cross-compiled on x64. A successful build, packaging run and
dependency check show that the files are present and have the right
architecture, **not** that the app runs. No ARM64 runtime validation is recorded,
including for 3.10.1 and 3.10.2.

On Windows 11 ARM64 hardware or a VM, using the Store or MSIX build and the
portable ZIP:

1. Install, launch, and confirm Task Manager shows the process as ARM64.
2. Open, edit and save a Markdown file; check the preview, math and Mermaid
   (WebView2), and light and dark themes.
3. Export HTML, PDF (Standard and Professional) and DOCX (Weavon), and use
   Import as Markdown (AnyDoc).
4. Open PNG, WebP, TIFF and SVG files; open the Terminal and Source Control.
5. Check `fastmd .` from a terminal and Explorer's "Edit with FastMD" (MSIX only).
6. Upgrade from the previous Store version and confirm settings survive.

Record the version, device, Windows build and result here.

## Validation

`tests/ReleaseWorkflowTest.ps1` exercises the release script with temporary
repositories and a mocked `gh`. Run it under PowerShell 7 and Windows PowerShell
5.1, together with `scripts/build-store-release.ps1 -WhatIf`. A local build does
not prove Store certification or installer behavior.
