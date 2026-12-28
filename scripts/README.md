# FastMD build and release scripts

These PowerShell scripts are Windows/MSVC release tooling for FastMD. Run them
from the repository root unless noted otherwise.

## Quick reference

| Script | Purpose |
| --- | --- |
| `build.ps1` | Configure and build the CMake/Ninja application executable. |
| `run-tests.ps1` | Build the tests and run all of them in parallel. |
| `build-and-create-portable-app.ps1` | Build FastMD, assemble a self-contained portable distribution, and create a ZIP archive. |
| `build-msix.ps1` | Build the app, create and validate an MSIX package, and sign it with a local test certificate. |
| `build-store-release.ps1` | Build x64 and Arm64 Store packages locally; never publish. |
| `build-all-and-publish-to-github.ps1` | Release command: preflight, build (Store packages and portable ZIPs), push `main`, tag `vX.Y.Z`, create the GitHub Release with the Store launcher copy and the portable ZIPs as assets. |
| `sync-bundled-tools.ps1` | Download or build the pinned Weavon and AnyDoc binaries. See `dev-docs/BUNDLED_TOOLS.md`. |
| `enable-crash-dumps.ps1` | Optional, manual: turn Windows Error Reporting full dumps for `FastMD.exe` on or off on this machine. See `dev-docs/CRASH_DIAGNOSTICS.md`. |

## `build.ps1`

Builds `build\FastMD.exe` using CMake and Ninja. It imports the selected MSVC
environment from Visual Studio Build Tools, configures CMake when needed, and
runs the selected build configuration. Arm64 builds use `build-arm64\` so they
cannot overwrite an x64 build.

Parameters:

- `-Config Release` — CMake build configuration.
- `-Architecture x64` or `-Architecture arm64` — target architecture (x64 is the default).
- `-Clean` — remove the existing `build` directory before configuring.
- `-Tests` — also build the test programs (`run-tests.ps1` does this).

Prerequisites:

- Visual Studio 2022 Build Tools with the selected C++ toolchain.
- Qt 6.11.1 at `C:\Qt\6.11.1\msvc2022_64` (x64) or
  `C:\Qt\6.11.1\msvc2022_arm64` (Arm64). Set `FASTMD_QT_ROOT` if Qt is not
  in `C:\Qt`.
- For an Arm64 cross-build, the matching x64 Qt kit and a completed x64 build
  are also required for native build-time tools.
- CMake and Ninja at the paths configured in the script.

Example:

```powershell
.\scripts\build.ps1
.\scripts\build.ps1 -Architecture arm64
.\scripts\build.ps1 -Clean
```

## `run-tests.ps1`

Builds the x64 test programs, then runs every test with CTest: the C++ tests,
the browser page tests of `tests/preview` and `tests/terminal` in headless Edge
or Chrome, and the PDF checks of `tests/pdf`; then `cargo test --locked` for the
AnyDoc wrapper (warned about and skipped without Rust). It takes about two minutes and
opens some windows briefly. The exit code is not zero when a test fails.

- `-Filter <pattern>` — run only tests whose name matches.
- `-NoBuild` — skip the build.
- `-Jobs <n>` — tests to run at once (default: a third of the processors).

The page tests need Python 3; the PDF checks also need `pip install pymupdf`.
Without them CMake leaves those tests out and says so. Pages that use documents
from `samples/`, which is not in the repository, are reported as skipped.

## `build-and-create-portable-app.ps1`

Builds the application and creates `dist\FastMD`, a portable deployment
directory containing:

- `FastMD.exe` and Qt runtime files from `windeployqt`;
- the required target-architecture Visual C++ runtime DLLs;
- `README.md` and `LICENSE`;
- bundled KaTeX assets;
- the DOCX, ODT, EPUB, LaTeX and RTF export templates;
- the bundled Weavon document converter under `tools\weavon` (with its licence
  and third-party notice files) and the matching native AnyDoc wrapper under
  `tools\anydoc`.

It installs the pinned Weavon release in `tools\weavon` when it is missing,
verifies `weavon.exe` against `tools\weavon\SHA256.txt` before copying it, fails
if any `pandoc*.exe` reaches the layout, then creates `dist\FastMD-Portable.zip`.

Pass `-Architecture arm64` to create an Arm64 portable archive at
`dist\FastMD-Portable-arm64.zip`; x64 remains the default.
The staging step selects `tools\anydoc\x64\fastmd-anydoc.exe` for
`dist\FastMD\tools\anydoc\fastmd-anydoc.exe`, and
`tools\anydoc\arm64\fastmd-anydoc.exe` for
`dist\FastMD-arm64\tools\anydoc\fastmd-anydoc.exe`. It verifies the matching
SHA-256 and PE machine type (`0x8664` / `0xAA64`) before copying.

It also archives this build's symbols, which never ship in any package, in
`dist\symbols\FastMD-<file version>-<arch>-<link timestamp>\`: the three
binaries with their full (`<name>.pdb`) and public (`<name>.public.pdb`) PDBs.
The link timestamp keeps a rebuild of an unchanged version number from
overwriting the symbols of one that shipped. Keep these folders for every
release; `dist\` is not under version control. It fails if a `.pdb` or `.ilk`
reached the deployment directory.

This script deletes and recreates the matching deployment directory, and may download a file from
the official Weavon GitHub release page (accepted only when its SHA-256 matches the pinned value). Each version release attaches its portable ZIP; `-SkipArchive` builds none (used by MSIX).

Parameters:

- `-Architecture x64` or `-Architecture arm64` — target architecture (x64 is the default).
- `-SkipToolSync` — reuse already-synced bundled tools.
- `-SkipArchive` — stage deployment and archive symbols without creating a portable ZIP (used by MSIX).
- `-Config Release` and `-Clean` — forwarded to the application build.

```powershell
.\scripts\build-and-create-portable-app.ps1
.\scripts\build-and-create-portable-app.ps1 -Architecture arm64
```

## `build-msix.ps1`

Builds the application and shared deployment (without a portable ZIP), stages an MSIX layout, copies
the Microsoft Store assets, generates `resources.pri`, writes and validates
`AppxManifest.xml`, and creates:

```text
dist\FastMD-<version>.msix
```

With `-Architecture arm64`, the output is instead
`dist\FastMD-<version>-arm64.msix`.

It also writes `dist\FastMD-<version>[-arm64].msixupload`: a zip of that signed
`.msix` and an `.appxsym` holding the public PDBs of `FastMD.exe`,
`FastMDLauncher.exe` and `FastMDShellExtension.dll`. **Upload the
`.msixupload` to Partner Center** (one per architecture, both in the same
submission) so the Health report can show symbolized stack traces. A bare
`.msix` is still accepted but carries no symbols. The script refuses to package
binaries that differ from the build directory's, and fails if any `.pdb` or
`.ilk` would ship inside the `.msix`.

The package is signed with a local self-signed test certificate. The certificate
files are stored under `cert\` and can be reused on later local builds. The
script also unpacks and validates both the unsigned and signed package, then
removes temporary staging and validation directories.

Validation also walks the DLL dependencies of every native PE in the package,
including the bundled tools. Each non-Windows dependency must resolve inside the
package to the target architecture. Missing DLLs, wrong-architecture DLLs and
debug builds fail packaging. When a new Windows system DLL is reported, add it to
the allow-list in `Test-PackageNativeDependencyClosure`.

`windeployqt` skips `qopensslbackend.dll` (FastMD uses Schannel) and
`icuuc.dll` (part of Windows). Both messages are expected.

The ARM64 deployment copies Qt files by hand, so it selects the same plugins
`windeployqt` does for x64: no debug builds, only `qwindows.dll`, no OpenSSL.

Parameters:

- `-Version 1.8.0.0` — four-part MSIX package version; defaults to the
  `CMakeLists.txt` version plus `.0`.
- `-Config Release`, `-Clean`, and `-SkipToolSync` — forwarded to deployment/build tooling.
- `-Architecture x64` or `-Architecture arm64` — package architecture (x64 is the default).

Prerequisites:

- Windows 10/11 SDK tools: `makeappx.exe`, `makepri.exe`, and `signtool.exe`.
- Store assets under `windows-store-images\PackageAssets` (tracked).
- Permission to create a current-user code-signing certificate.

```powershell
.\scripts\build-msix.ps1 -Version 1.8.0.0
.\scripts\build-msix.ps1 -Version 1.8.0.0 -Architecture arm64
```

This is for local/test signing. It does not create a production Microsoft Store
certificate.

The generated manifest also registers the `fastmd.exe` App Execution Alias.
After installing the package, `fastmd`, `fastmd .`, file paths, folder paths,
and `*.md` wildcard launches work from Command Prompt, PowerShell, and Windows
Terminal.

## Store release workflow

`build-all-and-publish-to-github.ps1` is the single routine release command. The
source, build scripts, website and releases all live in this repository
(`skypediacode/fastmd`).

1. Update `project(FastMD VERSION x.y.z ...)` in `CMakeLists.txt` and add a
   non-empty `## [x.y.z] - date` section to `CHANGELOG.md`. **Commit both on
   `main`.** The script never commits.
2. Run `.\scripts\build-all-and-publish-to-github.ps1 -WhatIf` for the read-only
   preflight and plan, then run it without `-WhatIf`.
3. Test the packages in `dist\`, then upload both `.msixupload` files to the same
   Microsoft Partner Center submission. Nothing is submitted by the script.

What the script does:

- **Preflight, before building:** current branch is `main`; the working tree is
  clean (untracked files count); `origin` is `skypediacode/fastmd`; the active
  `gh` account is `skypediacode`; local `main` is not behind or diverged from
  remote `main` (read with `git ls-remote`; a remote commit missing locally counts
  as behind); the version is read from `CMakeLists.txt`; `CHANGELOG.md` has
  exactly one non-empty section for it; the tag and release states are compatible
  with the rerun rules below.
- **Build:** records `HEAD`, calls `build-store-release.ps1` (tool sync for both
  architectures, x64 and Arm64 MSIX/MSIXUPLOAD, validation, signing, symbol
  archival), requires `HEAD` and the tree to be unchanged, downloads
  `FastMD.Installer.exe` from the `store-installer` release and refuses it unless
  its SHA-256 matches the pinned launcher hash, builds the portable ZIPs for x64
  and Arm64 with `build-and-create-portable-app.ps1 -SkipToolSync`, copies them to
  `FastMD-Portable-<version>-x64.zip` and `-arm64.zip`, and writes
  `dist\build-receipt.json` (version, commit, package and asset hashes).
- **Publish:** fast-forward push of the recorded commit to `main` (never forced);
  create and push only the annotated tag `vX.Y.Z` (never `--tags`); then
  `gh release create vX.Y.Z --verify-tag --title "FastMD X.Y.Z"` with the matching
  changelog section as UTF-8 notes and the three assets above. An existing release
  missing some of them gets those uploaded with `gh release upload` (no
  `--clobber`).
- **Reruns:** tag absent: created. Local tag on the recorded commit but not
  pushed: pushed. Tag on the commit but no release: release created. Tag and
  release both present with all three assets: success, nothing changed, no build.
  A release missing assets: built again (unless `-SkipBuild`) and the missing
  assets uploaded. A draft release, a release without a tag, or a tag on another
  commit fails without overwriting.
- **`-SkipBuild`:** resumes after a publish failure. It requires the receipt to
  match the version and `HEAD` and every package and asset hash to match.
- **`-WhatIf`:** read-only. No build, fetch, push, tag, release, file or local ref
  changes; it runs the preflight (using `git ls-remote` and read-only `gh api`
  calls) and prints the planned actions.

```powershell
.\scripts\build-all-and-publish-to-github.ps1 -WhatIf
.\scripts\build-all-and-publish-to-github.ps1
.\scripts\build-all-and-publish-to-github.ps1 -SkipBuild   # resume after a publish failure
.\scripts\build-store-release.ps1 -WhatIf                  # packages only; never publishes
```

`-Version` is optional and must match `CMakeLists.txt`. Only `-Config Release` is
accepted; `-Clean` cleans each architecture through `build.ps1`. Both scripts
support PowerShell 7 and Windows PowerShell 5.1.

Outputs: `dist\FastMD-<version>.0.msix`, `dist\FastMD-<version>.0-arm64.msix` and
the matching `.msixupload` files. The GitHub Release takes `dist\FastMD.Installer.exe`
and the versioned `dist\FastMD-Portable-<version>-x64.zip` and `-arm64.zip`; the
unversioned `dist\FastMD-Portable*.zip` files are staging copies. Local deployment
and symbol directories remain because Store packaging needs them.

### Signing

Packages are signed with a local, self-signed test certificate under the
git-ignored `cert\` directory. `build-msix.ps1` reads its password from the
`FASTMD_TEST_CERT_PASSWORD` environment variable or the ignored file
`cert\test-cert-password.txt`, and generates a random one when it creates a new
certificate. Microsoft Store re-signs submitted packages.

## Permanent Store launcher (one-time setup only)

Release tag: `store-installer`. Asset name: `FastMD.Installer.exe`.
Permanent download:
<https://github.com/skypediacode/fastmd/releases/download/store-installer/FastMD.Installer.exe>

The launcher installs the version currently available to the user through
Microsoft Store. It is not a versioned standalone installer. Neither the build
nor the release script reads, regenerates, overwrites, or uploads it, and
version releases never touch the `store-installer` tag, release or asset. A
version release may become GitHub's "Latest"; the permanent URL is tag-based and
unaffected. Its description is `docs/docs/store-installer.md`.

## Safe workflow validation

```powershell
.\tests\ReleaseWorkflowTest.ps1
.\scripts\build-store-release.ps1 -WhatIf
.\scripts\build-all-and-publish-to-github.ps1 -WhatIf
```

The workflow tests use temporary repositories, a bare repository standing in for
GitHub and a mocked `gh`; no real build, Store submission, GitHub publication, or
network operation runs.
