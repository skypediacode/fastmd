# FastMD Editor Comparison: Methodology and Tested Versions

This document explains how the figures and feature ratings on the FastMD website were produced: the test environment, application versions, measurement methods, feature-rating notes and limitations. It does not contain per-run measurements.

## Test environment

Benchmarked on Windows 11 using an Intel Core i7-12700KF, 32 GB RAM, and an NVIDIA RTX 4060 on December 15, 2026. Startup figures are the median of 10 warm launches, measured until the document window appears. Idle memory is the median of three samples taken 30 seconds after launch, with no document or workspace open, and includes attributable subprocesses. Installed sizes are unpacked application footprints.

| Item         | Value |
|--------------|-------|
| Test date    | December 15, 2026 (local time, UTC+07:00) |
| Operating system | Windows 11 Pro, version 10.0.26300 (build 26300) |
| CPU          | Intel Core i7-12700KF (12 cores, 20 logical processors) |
| RAM          | 31.8 GiB |
| GPU          | NVIDIA GeForce RTX 4060, driver 32.0.16.1714 |
| Power mode   | Balanced |
| Architecture | Native x64 builds of every application |
| Documents    | Startup: `benchmarks/fixtures/benchmark-fixture.md` (552 bytes): headings, emphasis, list, task item, block quote, fenced code, table, footnote. Idle memory: no document or workspace opened. |

## Application versions

| Application      | Version tested | Distribution |
|------------------|----------------|--------------|
| FastMD           | 3.8.3.0 (Release build) | Portable folder |
| Windows Notepad  | 11.2609.11.0 | Windows package (OS component) |
| Notepad++        | 8.9.9.1 | Official portable ZIP, SHA-256 verified against the GitHub release digest |
| VS Code          | 1.150.0 | Installed |
| Zed              | 1.32.0 | Installed (per-user) |
| MarkText         | 0.24.0 | Installed (per-user) |
| Typora           | 1.14.18 | Installed (per-user) |
| Markdown Monster | 5.0.0.2 | Installed; unregistered beta (window title reads "Beta (unregistered)") |

Notes on versions:

- FastMD: the portable Release folder was measured. Its `FastMD.exe` matches the size and timestamp of the Release build output. The Microsoft Store (MSIX) package of the same version was not measured.
- Notepad++: only a 32-bit build (8.9.7) was installed. The latest stable x64 portable build was downloaded from the official GitHub release for testing and removed afterwards. For the no-document idle run the same 8.9.9.1 x64 portable ZIP was downloaded again, with its SHA-256 checked against the GitHub digest, and removed after the run.
- Typora: the license state of the installed copy was not checked.

## Measurement methods

### Startup time

- Each run starts the application through its normal launcher with the fixture path as its argument.
- The timer starts immediately before launch. It stops when a visible top-level window whose title contains `benchmark-fixture.md` is owned by a new process of that application. The window is polled about every 5 ms.
- Two unrecorded warm-up runs precede ten measured runs. The reported value is the median of the ten measured runs.
- After each run the application is closed through its main window, and any leftover processes are force-stopped. A run counts as clean only when no processes of that application remain. All 80 measured runs closed cleanly.

### Idle memory (no document)

- Each application is launched with no file or folder argument. No document, tab, project or workspace is opened. Default blank documents, Start Pages and welcome screens are permitted.
- Readiness is the first visible top-level window owned by a new process of the application. After readiness, each application waits 30 seconds to settle. Three samples are then taken at 0, 5 and 10 seconds.
- Each sample sums the private working set (valid pages not marked shared, read with `QueryWorkingSetEx`) across the application's processes. These are the processes whose executable lies under the install directory (for VS Code: processes whose command line contains its isolated profile path), plus all their descendants, such as renderer, GPU and WebView2 host processes.
- The reported value is the median of the three samples. The visible window titles at the last sample are recorded with the raw results as the idle-state check.
- Previous document-open figures (the fixture open) are retained as historical measurements in `editor-comparison.md`, section 4.

### Installed size

- The recursive sum of file sizes in the install folder, measured before any application was launched. Shared OS runtimes and user data are excluded.
- FastMD's total includes its bundled converter tools (Weavon, 13.8 MB; AnyDoc, 8.3 MB). The shared WebView2 runtime is excluded, as required by FastMD's packaging rules.
- Notepad's value is its Windows package folder, an OS component that may not be typical. Notepad++ is measured from its portable archive, not an installer.
- Values are unpacked sizes, not installer sizes.

## Notes on the published comparison

- Startup time stops when a window titled with the test file appears. This is an external proxy for readiness, not guaranteed input readiness.
- Each application ran with its existing configuration (defaults where unchanged). The reported figures were not taken with preview panels disabled, and the configurations are not identical. For idle memory, Zed, MarkText and Markdown Monster were set not to restore previous content on startup, and their settings were restored afterwards.
- Markdown Monster was tested as its unregistered beta build (5.0.0.2). Its figures come from that copy.
- Typora's license state on the tested installation has not been verified.
- Idle memory is the private working set with no document or workspace open, including attributable child processes such as WebView2 and renderer processes. FastMD's idle state is its Start Page, which creates no preview host. Memory during document editing may be higher. Installed sizes are unpacked folders: Notepad's is an OS package folder, and FastMD excludes the shared WebView2 runtime.
- Some feature ratings are inherited from earlier research and were not re-tested. The MarkText printing rating was checked from its source code, not in the app. The VS Code import entry remains unconfirmed.
- Measured on one Windows 11 machine, on the Balanced power plan, in a single session. Results may vary on other systems.

## Reading the comparison

- Bold blue marks the lowest measured value in each performance row, regardless of which application it belongs to.
- Feature ratings: ✓ built-in; ◐ partial support; EXT extension or external tool required; — no verified support. Ratings describe out-of-the-box functionality on Windows.

## Feature rating notes

- **Notepad, direct printing (◐):** the fixture opened in Notepad's "Markdown syntax" view, which shows raw source. Ctrl+P opens a print dialog that reads "This app doesn't support print preview." Printed output of Notepad's formatted view was not tested, so the rating stays partial.
- **MarkText, direct printing (✓):** verified from MarkText's print service source and its export documentation. The application was not used to print, so this rating is source-verified, not UI-tested.
- **VS Code, Import as Markdown (EXT\*):** a candidate extension, OneClick Markdown Converter (Marketplace ID `luckyXmobile.document-md-converter`), was identified from its repository and package metadata. It converts Word, Excel and PowerPoint files to Markdown or text; its PDF output is plain text. The extension was not installed or tested, and the Marketplace listing was not checked directly. The entry is therefore unconfirmed and carries an asterisk.
- **Other entries:** existing entries are preserved from earlier research and were not re-verified in this run, except where noted above.

Sources consulted for feature entries:

- https://code.visualstudio.com/docs/languages/markdown
- https://marketplace.visualstudio.com/items?itemName=adhunna.markdown-previewedit
- https://nea.github.io/MarkdownViewerPlusPlus/
- https://github.com/notepad-plus-plus/nppPluginList
- https://zed.dev/releases
- https://github.com/marktext/marktext
- https://docs.typora.io/guide/export
- https://markdownmonster.west-wind.com/docs/Features.html
- https://github.com/notepad-plus-plus/notepad-plus-plus/releases/tag/v8.9.9.1
- https://www.windowscentral.com/microsoft/windows-11/how-to-get-started-with-markdown-in-notepad-app-for-windows-11
- https://github.com/hddevteam/vscode-md-converter
- https://support.typora.io/License-Agreement/
- https://markdownmonster.west-wind.com/license.txt

## Limitations

- **Idle no-document run:** Idle memory measures the application with no document or workspace open. Memory during document editing may be higher. FastMD's no-document state is the Start Page, with no editor or preview host, so its process count is lower than in the earlier document-open run. Zed, MarkText and Markdown Monster restore previous content on startup by default. For this run their startup restore was turned off temporarily and the original settings were restored byte-identical. Other applications were running and were not stopped. They are not attributable to any measured app, so they are not counted.
- **Startup readiness:** the window title is a consistent external proxy for when the document opens. For Electron and WebView2 applications it is not identical to first input readiness. It is not compared with any application's internal timers, so startup time is not guaranteed input readiness.
- **Configurations:** FastMD, Notepad, Zed, MarkText, Typora and Markdown Monster used their existing configurations (defaults where the user had not changed them). Temporary settings edits were reverted from backups and confirmed byte-identical afterwards. VS Code used an isolated profile, deleted after testing. Notepad++ used its portable configuration. The applications were not tested with identical settings.
- **Preview panels:** the reported figures were not taken with preview panels disabled.
  - FastMD: setting `previewVisible` to 0 for one idle run did not change the process set or the memory figure, so either the setting does not control the preview or the WebView2 host is created regardless. The reported figure includes the preview host. The visible state of the preview pane was not verified.
  - Markdown Monster: setting `IsPreviewVisible` to false lowered the idle figure, but the visual state was not verified. The reported figure uses default settings, which include the preview.
- **Zed workspace (document-open benchmark):** a first run opened the fixture inside the repository's own workspace, which inflated the idle figure to reflect the repository's size. The reported figures come from a rerun with `zed -n` in a fixtures-only workspace.
- **Recent-file lists:** opening the fixture may add it to each application's recent-files list. This was not checked and was not reverted.
- **Shared runtime accounting:** idle memory includes attributable child processes, such as WebView2 hosts, renderers and GPU processes. Installed size excludes shared OS runtimes.
- **Single machine and session:** results come from one machine on the Balanced power plan, in a single session. They were not repeated across power plans or hardware.

## Licensing and evaluation state

- **Markdown Monster:** the installed copy identifies itself as "Beta (unregistered)". Its license file describes an evaluation mode that shows notices and states that continued use requires purchase. It places no restriction on publishing measurements. The figures come from this evaluation copy.
- **Typora:** the EULA limits trial use to 15 days and bars commercial use of a trial without a license. It contains no restriction on publishing measurements. The license state of the tested installation was not checked. In the no-document run a "License Info" window was visible at startup. It was not dismissed or changed.
- No licenses were purchased and no restrictions were bypassed.

## Unresolved items

- **VS Code, Import as Markdown (EXT\*):** the candidate extension is not installed or tested. Its Marketplace listing and conversion output still need confirmation.
- **Notepad, direct printing (◐):** the printed output of the formatted view is untested.
