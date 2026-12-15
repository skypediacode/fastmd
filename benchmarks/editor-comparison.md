# FastMD Editor Comparison and Performance Benchmark

Test date: 2026-12-15 (local time, UTC+07:00). Platform: Windows 11 Pro, native x64 applications.

## 1. Final comparison table

### Measured performance

Median of the measured runs. Lower is better for all three metrics. Startup time and installed size are unchanged from the previous benchmark. Idle memory was re-measured with no document or workspace open; the earlier document-open figures are kept in section 4. Individual measurements are in section 4.

| Metric                                | FastMD | Notepad | Notepad++ | VS Code | Zed   | MarkText | Typora | Markdown Monster |
|---------------------------------------|--------|---------|-----------|---------|-------|----------|--------|------------------|
| Startup time (median ms, 10 runs)     | 93.8   | 325.0   | 194.7     | 743.5   | 485.3 | 595.5    | 682.9  | 1343.2           |
| Idle memory (no document, median MiB) | 15.9   | 38.9    | 17.8      | 574.4   | 62.5  | 170.1    | 193.1  | 188.2            |
| Installed size (unpacked MiB)         | 103.2  | 17.7    | 26.4      | 1027.0  | 268.2 | 500.5    | 391.7  | 87.8             |

### Feature table

Existing entries are preserved from the project's prior research. The three remaining checks are updated where verified; changed cells are marked "(changed from ?)" and explained in section 5.

| Feature               | FastMD    | Notepad  | Notepad++ | VS Code    | Zed       | MarkText           | Typora    | Markdown Monster |
|-----------------------|-----------|----------|-----------|------------|-----------|--------------------|-----------|------------------|
| Startup time          | 93.8 ms   | 325.0 ms | 194.7 ms  | 743.5 ms   | 485.3 ms  | 595.5 ms           | 682.9 ms  | 1343.2 ms        |
| Idle memory (no document) | 15.9 MiB | 38.9 MiB | 17.8 MiB | 574.4 MiB | 62.5 MiB | 170.1 MiB | 193.1 MiB | 188.2 MiB |
| Installed size        | 103.2 MiB | 17.7 MiB | 26.4 MiB  | 1027.0 MiB | 268.2 MiB | 500.5 MiB          | 391.7 MiB | 87.8 MiB         |
| Live Markdown preview | ✓         | ◐        | EXT       | ✓          | ✓         | ✓                  | ✓         | ✓                |
| LaTeX & Mermaid       | ✓         | —        | —         | ✓          | ◐         | ✓                  | ✓         | ✓                |
| Folder workspace      | ✓         | —        | ✓         | ✓          | ✓         | ✓                  | ✓         | ✓                |
| Git & Terminal        | ✓         | —        | EXT       | ✓          | ✓         | —                  | —         | ◐                |
| PDF & Word export     | ✓         | —        | EXT       | EXT        | —         | ◐                  | ◐         | ◐                |
| Import as Markdown    | ✓         | —        | —         | EXT       | —         | —                  | EXT       | —                |
| Direct printing       | ✓         | ◐        | ◐         | EXT        | —         | ✓  | ✓         | ✓                |
| Free to use           | ✓         | ✓        | ✓         | ✓          | ✓         | ✓                  | —         | —                |

Legend: ✓ built-in; ◐ partial; EXT extension or external tool required; — no verified support;

## 2. Application versions and benchmark environment

### Hardware and system

| Item         | Value                                                                                                                                  |
|--------------|----------------------------------------------------------------------------------------------------------------------------------------|
| CPU          | Intel Core i7-12700KF (12 cores, 20 logical processors)                                                                                |
| RAM          | 31.8 GiB                                                                                                                               |
| GPU          | NVIDIA GeForce RTX 4060, driver 32.0.16.1714                                                                                           |
| OS           | Windows 11 Pro, version 10.0.26300, build 26300                                                                                        |
| Power mode   | Balanced (`381b4222-f694-41f0-9685-ff5bb260df2e`)                                                                                      |
| Test date    | 2026-12-15                                                                                                                             |
| Test fixture | Startup: `benchmarks/fixtures/benchmark-fixture.md` (552 bytes; headings, emphasis, list, task item, block quote, fenced code, table, footnote). Idle memory: no document or workspace opened. |

### Application versions

| Application      | Version tested                                     | Architecture | Distribution                                              | Location                                                                                |
|------------------|----------------------------------------------------|--------------|-----------------------------------------------------------|-----------------------------------------------------------------------------------------|
| FastMD           | 3.8.3.0 (Release build)                            | x64          | Portable folder                                           | `E:\myApps\fastmd\dist\FastMD`                                                          |
| Windows Notepad  | 11.2609.11.0                                       | x64          | Windows package (OS component)                            | `C:\Program Files\WindowsApps\Microsoft.WindowsNotepad_11.2609.11.0_x64__8wekyb3d8bbwe` |
| Notepad++        | 8.9.9.1                                            | x64          | Official portable ZIP (downloaded, removed after testing) | SHA-256 verified against GitHub release digest                                          |
| VS Code          | 1.150.0                                            | x64          | Installed                                                 | `C:\Program Files\Microsoft VS Code`                                                    |
| Zed              | 1.32.0                                             | x64          | Installed (per-user)                                      | `%LOCALAPPDATA%\Programs\Zed`                                                           |
| MarkText         | 0.24.0                                             | x64          | Installed (per-user)                                      | `%LOCALAPPDATA%\Programs\marktext`                                                      |
| Typora           | 1.14.18                                            | x64          | Installed (per-user)                                      | `%LOCALAPPDATA%\Programs\Typora`                                                        |
| Markdown Monster | 5.0.0.2 (window title reads "Beta (unregistered)") | x64          | Installed                                                 | `C:\Program Files\Markdown Monster`                                                     |

Notes on versions:

- FastMD: the portable Release folder was used. Its `FastMD.exe` is byte-identical in size and timestamp to `build\FastMD.exe` (Release, `CMAKE_BUILD_TYPE=Release`). The Store/MSIX package of the same version was not measured.
- Notepad++: only a 32-bit build (8.9.7) was installed. Because the brief calls for native x64 releases, the latest stable x64 portable build was downloaded from the official GitHub release. It was deleted after testing. For the no-document idle run the same 8.9.9.1 x64 portable ZIP was downloaded again from the same release. Its SHA-256 matched the GitHub digest (`cbcefa34…b47779`). It was extracted to a scratch folder and deleted after the run.

## 3. Benchmark methodology

Script: `benchmarks/scripts/Measure-EditorBenchmark.ps1`. Raw data: `benchmarks/results/`.

**Startup time.** Each run launches the app through its normal launcher with the fixture path as the argument. The timer starts immediately before launch. It stops when a visible top-level window whose title contains `benchmark-fixture.md` is owned by a new process of that application (polled every ~5 ms). Two unrecorded warm-up runs precede ten measured runs. After each run the app is closed through `CloseMainWindow`, any leftover processes are force-stopped, and the run is only counted as clean when no processes of that app remain. The median is reported and every measurement is retained.

**Scope of each figure.** Startup time still measures application launch with the Markdown fixture. Idle memory now measures each application with no document or workspace open. Installed size is unchanged. Default blank documents and welcome screens are permitted. Memory during document editing may be higher than the idle figures.

**Idle memory (no document).** Each app is launched with no file or folder argument, and no document, tab, project or workspace is opened. Readiness is the first visible top-level window owned by a new process of that app. The app then waits 30 s to settle, and three samples are taken at 0, 5 and 10 s. Each sample sums the private working set (valid pages not marked shared, via `QueryWorkingSetEx`) across the app's processes. Those processes are the ones whose executable lies under the install directory (for VS Code: whose command line contains the isolated profile path), plus all their descendants. Descendants include renderers, GPU processes and WebView2 hosts. The median of the three samples is reported. The visible windows at the last sample are recorded in section 4 as the idle-state check. Each app is closed before the next starts, and no leftover process is counted. No preview engine or background service was disabled. Where an app restores previous documents on startup, that setting was changed temporarily and restored byte-identical afterwards (section 6).

**Installed size.** The recursive sum of file sizes in the install folder, measured before any app was launched. Shared OS runtimes and user data are excluded. FastMD's total includes its bundled Weavon (`tools\weavon\weavon.exe`, 13.8 MB) and AnyDoc (`tools\anydoc\fastmd-anydoc.exe`, 8.3 MB). Installed sizes are unpacked sizes, not installer sizes.

**Limitations of the method.** Startup readiness uses the window title, which is set once the document is open. For Electron and WebView2 apps this is a consistent external proxy, but it is not identical to first input readiness and can differ from internal instrumentation. No competitor is compared against FastMD's internal timers. Results come from one machine on the Balanced power plan. Background activity was not controlled beyond avoiding updates and running nothing else during measurement.

## 4. Raw measurements

### Startup (ms, measured runs 3–12; runs 1–2 were warm-ups)

| App              | Runs 3–12 (ms)                                                                 | Median | Range         |
|------------------|--------------------------------------------------------------------------------|--------|---------------|
| FastMD           | 96.3, 91.6, 95.4, 91.0, 92.5, 94.6, 92.6, 94.1, 93.5, 96.9                     | 93.8   | 91.0–96.9     |
| Notepad          | 337.4, 320.8, 330.8, 324.7, 327.6, 317.4, 325.4, 302.2, 331.1, 303.9           | 325.0  | 302.2–337.4   |
| Notepad++        | 185.8, 197.0, 201.0, 194.5, 216.9, 184.7, 194.9, 214.7, 192.2, 189.6           | 194.7  | 184.7–216.9   |
| VS Code          | 745.5, 741.0, 741.5, 733.7, 758.9, 740.1, 754.0, 747.5, 738.2, 754.4           | 743.5  | 733.7–758.9   |
| Zed              | 474.7, 480.2, 486.8, 477.1, 486.8, 488.5, 487.5, 488.9, 483.7, 480.4           | 485.3  | 474.7–488.9   |
| MarkText         | 603.9, 584.8, 598.5, 593.8, 584.5, 588.1, 597.1, 607.4, 591.1, 603.7           | 595.5  | 584.5–607.4   |
| Typora           | 677.9, 692.5, 687.8, 698.8, 672.4, 666.4, 688.9, 671.8, 667.0, 688.3           | 682.9  | 666.4–698.8   |
| Markdown Monster | 1347.9, 1361.4, 1361.5, 1317.2, 1331.2, 1346.4, 1325.4, 1358.4, 1339.9, 1313.1 | 1343.2 | 1313.1–1361.5 |

All 80 measured runs closed cleanly. Zed's figures come from a rerun in a fixtures-only workspace (see section 6).

### Idle memory, no document (MiB, three samples)

Raw file: `benchmarks/results/raw-20261215-113510.json` (measured 2026-12-15, 11:35 local). The median of the three samples is reported. Window titles were read from the visible top-level windows of each app's processes at the last sample. No screenshots were taken.

| App              | Samples                | Median | Processes | Idle state (window titles at last sample)                                       |
|------------------|------------------------|--------|-----------|---------------------------------------------------------------------------------|
| FastMD           | 15.89, 15.89, 15.89    | 15.9   | 1         | Start Page (no document; the Start Page has no editor or preview host)         |
| Notepad          | 38.97, 38.93, 38.93    | 38.9   | 2         | Untitled - Notepad (blank untitled document)                                    |
| Notepad++        | 17.81, 17.81, 17.81    | 17.8   | 1         | new 1 - Notepad++ (blank untitled document)                                     |
| VS Code          | 899.93, 573.30, 574.35 | 574.4  | 9         | Welcome - Visual Studio Code (isolated profile, no extensions, no folder)       |
| Zed              | 62.84, 62.53, 62.54    | 62.5   | 2         | empty project (empty window from `restore_on_startup: welcome`)                 |
| MarkText         | 171.36, 170.11, 170.11 | 170.1  | 5         | Untitled-1 - MarkText (blank untitled document)                                 |
| Typora           | 204.14, 193.13, 191.08 | 193.1  | 5         | Typora, plus a separate "License Info" window (see section 6)                   |
| Markdown Monster | 190.37, 188.18, 188.12 | 188.2  | 7         | Markdown Monster Beta (unregistered), no document (see section 6)              |

VS Code's first sample was taken while it was still settling. The median of the three samples is used, as for every app. Process counts are the owned process trees at the final sample.

### Memory with Markdown document open — previous benchmark

**Historical measurements, not the current idle figures.** These were taken with `benchmarks/fixtures/benchmark-fixture.md` open, using the earlier protocol (the fixture was passed as an argument, with the same settle and sampling). They are kept unchanged for reference and are not used in the current comparison tables, except as the "previous" column in section 6.

Sources: seven apps from `benchmarks/results/raw-20261215-105252.json`. Zed from `benchmarks/results/raw-20261215-110018.json`, its fixtures-only rerun. The earlier Zed run in `raw-20261215-105252.json` (1,629 MiB) is superseded.

| App              | Samples                | Median | Processes |
|------------------|------------------------|--------|-----------|

| App              | Samples                | Median | Processes |
|------------------|------------------------|--------|-----------|
| FastMD           | 125.88, 124.54, 124.54 | 124.5  | 7         |
| Notepad          | 38.54, 38.73, 38.73    | 38.7   | 2         |
| Notepad++        | 18.29, 18.29, 18.29    | 18.3   | 1         |
| VS Code          | 902.94, 692.80, 688.33 | 692.8  | 12        |
| Zed              | 65.57, 65.34, 65.30    | 65.3   | 2         |
| MarkText         | 179.58, 178.14, 178.14 | 178.1  | 5         |
| Typora           | 205.35, 201.60, 201.61 | 201.6  | 5         |
| Markdown Monster | 344.25, 302.07, 299.84 | 302.1  | 9         |

VS Code's first sample was taken while it was still settling; the second and third are consistent. Process counts are the owned process trees at the final sample.

Preview-hidden check (see section 6): FastMD 135.44, 133.93, 133.91 (median 133.9); Markdown Monster 315.95, 287.66, 287.90 (median 287.9). These are not valid preview-off measurements.

**Source note (FastMD).** The FastMD row above (124.5 MiB) is the value published in the previous benchmark. `raw-20261215-105252.json` records this run's FastMD samples as 135.88, 134.54, 134.54 (median 134.5), which do not match the row. No raw file in `benchmarks/results/` contains the 125.88, 124.54, 124.54 samples. The published 124.5 is kept as the previous value and is not verified against raw data. The comparison in section 6 uses it as published.

### Installed size (unpacked)

| App              | Folder                                  | MiB    | Files |
|------------------|-----------------------------------------|--------|-------|
| FastMD           | `dist\FastMD`                           | 103.2  | 157   |
| Notepad          | Windows package folder                  | 17.7   | 260   |
| Notepad++        | portable 8.9.9.1 x64 folder, pre-launch | 26.4   | 221   |
| VS Code          | `C:\Program Files\Microsoft VS Code`    | 1027.0 | 3368  |
| Zed              | `%LOCALAPPDATA%\Programs\Zed`           | 268.2  | 12    |
| MarkText         | `%LOCALAPPDATA%\Programs\marktext`      | 500.5  | 115   |
| Typora           | `%LOCALAPPDATA%\Programs\Typora`        | 391.7  | 413   |
| Markdown Monster | `C:\Program Files\Markdown Monster`     | 87.8   | 462   |

## 5. Feature verification notes and sources

Owner-verified and inherited findings were not re-checked, except where noted below.

**Inherited research (preserved, not re-verified):**
- Zed supports Mermaid but did not render KaTeX math (owner manual test).
- Markdown Monster exports PDF but not DOCX; has no Import as Markdown; has Git but no embedded terminal.
- Notepad++ prints raw Markdown source.
- Typora exports PDF directly; DOCX export and document import need an external Pandoc installation.
- VS Code bundles Markdown preview, KaTeX and Mermaid in recent versions.
- MarkText supports Markdown rendering, math, Mermaid and PDF export.
- FastMD bundles its document converters.

**Newly verified in this run:**

- **Notepad, direct printing: changed from ? to ◐.** The fixture opened in Notepad's "Markdown syntax" view, which shows raw source (`**bold**`, `- item`, pipe tables), and Ctrl+P opens a print dialog that reads "This app doesn't support print preview." Printing raw Markdown source counts as partial support under the brief's definition. Notepad 11 also has a formatted view that renders headings and emphasis (see the Windows Central Markdown guide below); whether that view prints rendered output was not tested, so the rating stays ◐.
- **MarkText, direct printing: changed from ? to ✓ (source-verified, not UI-tested).** MarkText's print service renders the Markdown into styled HTML in a hidden print container and prints it in-app: [printService.ts](https://github.com/marktext/marktext/blob/develop/packages/desktop/src/renderer/src/services/printService.ts). The MarkText export documentation also lists printing as a built-in option: [EXPORT.md](https://github.com/marktext/marktext/blob/develop/packages/website/content/docs/end-user/EXPORT.md).
- **VS Code, Import as Markdown: remains EXT\*, now with a candidate identified.** OneClick Markdown Converter (Marketplace ID `luckyXmobile.document-md-converter`, repository `hddevteam/vscode-md-converter`) converts Word (.docx/.doc), Excel (.xlsx/.xls/.csv) and PowerPoint (.pptx/.ppt) to Markdown or text. PDF output is plain text, not Markdown. This was taken from the project's README and `package.json`. The extension was not installed and the Marketplace listing was not opened directly, so the * confirmation remains open.

**Source URLs (preserved):**
- https://code.visualstudio.com/docs/languages/markdown
- https://marketplace.visualstudio.com/items?itemName=adhunna.markdown-previewedit
- https://nea.github.io/MarkdownViewerPlusPlus/
- https://github.com/notepad-plus-plus/nppPluginList
- https://zed.dev/releases
- https://github.com/marktext/marktext
- https://docs.typora.io/guide/export
- https://markdownmonster.west-wind.com/docs/Features.html

**Additional sources used in this run:**
- https://github.com/notepad-plus-plus/notepad-plus-plus/releases/tag/v8.9.9.1 (x64 portable ZIP and SHA-256 digest)
- https://www.windowscentral.com/microsoft/windows-11/how-to-get-started-with-markdown-in-notepad-app-for-windows-11 (Notepad formatted and Markdown views)
- https://github.com/hddevteam/vscode-md-converter (OneClick Markdown Converter)
- https://support.typora.io/License-Agreement/ (Typora EULA)
- https://markdownmonster.west-wind.com/license.txt (Markdown Monster license)

## 6. Unresolved entries, licensing concerns and measurement limitations

### Unresolved feature entries
- **VS Code Import as Markdown (EXT\*):** the candidate extension is identified from project metadata but not installed or tested. Marketplace listing and conversion output still need confirmation.
- **Notepad direct printing:** rated ◐ for the raw "Markdown syntax" view. The formatted view's printed output is untested.

### Licensing concerns
- **Markdown Monster:** the installed copy identifies itself as "Beta (unregistered)". The license file describes an evaluation mode that shows notices, and states that continued use requires purchase. It places no restriction on publishing benchmarks or measurements. The numbers come from this unregistered evaluation copy. The owner should confirm that is acceptable before publication.
- **Typora:** the EULA limits trial use to 15 days and bars commercial use of a trial without a license. It contains no restriction on publishing benchmarks or performance measurements. The license state of this installation was **not** checked. The owner should confirm it is licensed (or within a valid trial) before publishing Typora numbers. In the no-document run a "License Info" window was visible at startup. It was not dismissed or changed.
- No licenses were purchased and no restrictions were bypassed.

### Idle memory (no document): scope and limitations
- **Idle state, not editing.** Each figure is the app with no document or workspace open. Memory during editing may be higher.
- **FastMD.** The no-document state is the Start Page, which has no editor or preview. No WebView2 host was created, so the figure has one process. Earlier document-open figures included the preview host. This is a real difference in state, not a fault in the measurement.
- **Markdown Monster.** Readiness first detected its "Please wait while the application opens" splash. The main window ("Markdown Monster Beta (unregistered)") was visible at the last sample, after the 30 s settle.
- **Typora.** A separate "License Info" window was visible at startup alongside the main window. Both are inside the measurement. It was not dismissed or changed, and no license state was checked or bypassed.
- **Zed, MarkText, Markdown Monster startup restore.** These apps restore previous content on startup by default. For the run, Zed's `restore_on_startup` was set to `welcome`, MarkText's `startUpAction` to `blank`, and Markdown Monster's `OpenDocuments` list was emptied. The three original files were backed up beforehand, restored after the run, and verified by SHA-256 to be byte-identical. FastMD's session restore is off by default and was not changed.
- **FastMD Workspace panel.** The panel is visible with its saved root (`samples`). It shows a folder tree, not an open document or project, and the panel layout was not changed. It is the user's normal layout.
- **Notepad++.** A fresh copy of the portable build was used, so no session or user settings from earlier runs were present.
- **Other running software.** The user's normal VS Code instance, Codex, and other background processes were running and were not stopped. They are not attributable to any measured app, so they are not counted. The isolated VS Code profile was empty before and after the run and its process tree was counted separately.
- **Single run.** The no-document figures come from one three-sample run. They were not repeated.

### Limitations of the previous document-open benchmark
- **FastMD preview not closed.** FastMD's `previewVisible` setting was set to 0 for one idle run. The process set (7 processes, including WebView2 `msedgewebview2.exe` hosts) and memory (123.9 vs 124.5 MiB) did not change. Either the setting does not control the preview, or the WebView2 host is created regardless. The reported FastMD idle figure therefore includes the preview host, with the default settings. The visible state of the preview pane was not verified.
- **Markdown Monster preview not closed.** Setting `IsPreviewVisible` to false lowered the median from 302.1 to 287.9 MiB. The visual state was not verified. The reported figure uses the default settings, which include the preview.
- **Zed workspace.** A first run opened the fixture inside the repository's own `fastmd` workspace, which produced 1,629 MiB idle. That reflected the repository's size, not the editor. Zed was rerun with `zed -n` in a fixtures-only workspace. Only the rerun's startup and idle figures are reported. The initial run's data (`raw-20261215-105252.json`) is superseded.
- **Existing user settings.** FastMD, Notepad, Zed, MarkText, Typora and Markdown Monster used their existing configurations (defaults where not changed by the user). The temporary settings edits were reverted from backups and confirmed byte-identical afterwards. VS Code used the isolated profile `C:\temp\vscode-test`, which was deleted after testing. Notepad++ used its portable configuration.
- **Recent-file lists.** Opening the fixture may add it to each application's recent-files list. This was not checked and was not reverted.
- **Readiness criterion.** The window title is a consistent external proxy, but for Electron and WebView2 apps it is not identical to first input readiness.
- **Installed size.** Notepad's size is the Windows package folder, which is an OS component and may not be typical. FastMD excludes the shared WebView2 runtime, per the project's packaging rules. Notepad++ is the portable archive, not the installer.
- **Single machine and single session.** Results were not repeated across power plans or hardware.

## 7. Website-ready footnote

> Feature comparisons are based on out-of-the-box functionality on Windows. Additional extensions or external tools are indicated where required. Startup times are measured with a Markdown document open. Idle memory is measured with no document or workspace open, allowing default blank documents and welcome screens; memory during document editing may be higher. Performance results were measured on the same hardware and may vary across systems.
