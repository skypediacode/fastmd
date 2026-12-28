# FastMD

**Notepad speed, professional Markdown editing.** FastMD is a fast, native Markdown, plain text, and code editor for Windows. It shows a live preview beside the editor and exports documents without a cloud converter.

- **Native and lightweight:** quick startup, responsive typing, and native x64 and Arm64 builds.
- **Free and offline:** no ads, account, or subscription. Rendering and conversion run on your PC.
- **Everything in one window:** Explorer-style Workspace, Git source control, an integrated Terminal, and viewers for PDF, HTML, SVG, and images.

*Write faster. Preview instantly. Export beautifully.*

[Microsoft Store](https://apps.microsoft.com/detail/9N4DSD4WNZ9D) · [Website](https://skypediacode.github.io/fastmd/) · [Screenshots](https://skypediacode.github.io/fastmd/screenshots.html) · [Changelog](CHANGELOG.md) · [Privacy policy](https://skypediacode.github.io/fastmd/privacy-policy.html)

![FastMD with a native Workspace panel, Markdown source, and live preview](docs/screenshots/hero.png)

## Download


| Channel                                                                                                              | What you get                                                                                                                                                                |
| ---------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **[Microsoft Store](https://apps.microsoft.com/detail/9N4DSD4WNZ9D)**                                                | The primary install and automatic update channel.                                                                                                                           |
| **[Store installer](https://github.com/skypediacode/fastmd/releases/download/store-installer/FastMD.Installer.exe)** | A small, permanent launcher that installs the version currently available to your account from Microsoft Store. Requires Store access; not an offline installer. |
| **[GitHub Releases](https://github.com/skypediacode/fastmd/releases)**                                               | Release notes for every version, with the Store installer and x64 and arm64 portable ZIPs attached. No MSI packages.                                 |

**Portable ZIP (optional):** extract `FastMD-Portable-<version>-x64.zip` (or `-arm64` on ARM64 Windows) from the [latest GitHub release](https://github.com/skypediacode/fastmd/releases/latest) and run `FastMD.exe`. Nothing is installed, and Microsoft Store still handles updates. If SmartScreen warns about the unsigned download, select **More info**, then **Run anyway**.

See the [changelog](CHANGELOG.md) for version history and [release information](RELEASES.md) for distribution and packaging details.

## Main Features

**📊 How FastMD Compares**


| Feature               | **FastMD** | Notepad    | Notepad++ | VS Code  | Zed     | MarkText | Typora  | Markdown Monster |
| ----------------------- | ------------ | ------------ | ----------- | ---------- | --------- | ---------- | --------- | ------------------ |
| Startup time          | **94 ms**  | 325 ms     | 195 ms    | 744 ms   | 485 ms  | 596 ms   | 683 ms  | 1343 ms          |
| Idle memory           | **16 MiB** | 39 MiB     | 18 MiB    | 574 MiB  | 63 MiB  | 170 MiB  | 193 MiB | 188 MiB          |
| Installed size        | 103 MiB    | **18 MiB** | 26 MiB    | 1027 MiB | 268 MiB | 501 MiB  | 392 MiB | 88 MiB           |
| Live Markdown preview | ✓         | ◐         | EXT       | ✓       | ✓      | ✓       | ✓      | ✓               |
| LaTeX & Mermaid       | ✓         | ✗         | ✗        | ✓       | ◐      | ✓       | ✓      | ✓               |
| Folder workspace      | ✓         | ✗         | ✓        | ✓       | ✓      | ✓       | ✓      | ✓               |
| Git & Terminal        | ✓         | ✗         | EXT       | ✓       | ✓      | ✗       | ✗      | ◐               |
| PDF & Word export     | ✓         | ✗         | EXT       | EXT      | ✗      | ◐       | ◐      | ◐               |
| Free to use           | ✓         | ✓         | ✓        | ✓       | ✓      | ✓       | ✗      | ✗               |

✓ Built-in · ◐ Partial · EXT Add-on or external tool · ✗ No support. [Methodology](https://github.com/skypediacode/fastmd/blob/main/benchmarks/editor-comparison-methodology.md)

- **Writing**: GitHub-flavored Markdown; syntax highlighting for code, math, and chemistry; formatting toolbars; spell checking; Auto Save; crash recovery.
- **Preview**: Live, synced preview with offline math, Mermaid diagrams, and an interactive mind map (`F10`).
- **Export and import**: PDF, Word, HTML, EPUB, and more. Import Word, PowerPoint, Excel, PDF, HTML, LaTeX, and many other files as Markdown.
- **Workspace, Git, and Terminal**: Explorer-style file tree, file search, and multiple tabs. Source Control (`F7`) and an integrated Terminal.
- **Viewers and shortcuts**: built-in PDF, HTML, SVG, and image viewers. Command palette (`F1`) for every command; optimized for keyboard use.

**⌨️ Command line**

```bat
fastmd
fastmd README.md
fastmd file1.md file2.md
fastmd C:\Project
fastmd notes.md -o notes.pdf
```

Files open as tabs; a folder sets the Workspace root. With `-o`, FastMD exports a Markdown document to PDF and returns the exit status to the shell.


| Math and chemistry                                                                                          | Mermaid diagrams                                                                       |
| ------------------------------------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------- |
| ![LaTeX equations and a balanced chemical reaction rendered in FastMD](docs/screenshots/math-chemistry.png) | ![Mermaid flowchart rendered beside its Markdown source](docs/screenshots/mermaid.png) |


| Interactive mind map                                                                      | Command palette                                                                                      |
| ------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| ![A writing project visualized as an interactive mind map](docs/screenshots/mind-map.png) | ![FastMD command palette with searchable application commands](docs/screenshots/command-palette.png) |

[View full-size screenshots and capture details](https://skypediacode.github.io/fastmd/screenshots.html). All five are real Windows captures using the [public demo documents](docs/screenshots/samples). No UI has been generated or composited.

## System requirements

- **OS:** Windows 10 version 1809 or later, or Windows 11.
- **Architectures:** x64 and Arm64.
- **Microsoft Edge WebView2 Runtime** (Evergreen): needed for the live preview, browser-based exports, and the Terminal. It ships with Windows 11 and many Windows 10 systems. Without it, the editor still works; the preview shows a message.

## Native by design

FastMD is written in C++20 with Qt 6 Widgets, and its editor and UI are native. The Markdown preview uses the shared Evergreen Microsoft Edge WebView2 runtime, created lazily and never bundled. FastMD includes no Chromium and uses neither Electron nor Qt WebEngine.

Markdown parsing, preview assets, and document conversion run locally. Microsoft Store handles installation and updates. External links and explicit Git operations can use the network.

## Building from source

Building is supported on Windows 10/11 x64. Arm64 packages are cross-compiled from x64 (see below).

### Requirements

- **Visual Studio 2022** (Build Tools or a full edition) with the *Desktop development with C++* workload.
- **Qt 6.11.1** with the `MSVC 2022 64-bit` kit, plus **CMake** and **Ninja** from the same Qt Online Installer. Default location `C:\Qt`; set `FASTMD_QT_ROOT` if installed elsewhere.
- **Git** and internet access. The build downloads md4c, KDE syntax-highlighting and Extra CMake Modules from GitHub, and the WebView2 SDK from NuGet.

### Build

```powershell
git clone https://github.com/skypediacode/fastmd.git C:\src\fastmd
cd C:\src\fastmd
.\scripts\build.ps1
```

The result is `build\FastMD.exe`; it needs the WebView2 Runtime (see [System requirements](#system-requirements)).

> **Keep the clone path short**, for example `C:\src\fastmd`. A source path of about 150 characters failed with `C1083: Cannot open compiler generated file`; the same source in a short path built.

No Git? Download the source ZIP from the repository page and extract it to a short path. The build does not need the `.git` folder.

### Other options

```powershell
.\scripts\build.ps1 -Architecture arm64  # build-arm64\FastMD.exe. Requires the Qt MSVC 2022 ARM64 kit, the
                                         # ARM64 MSVC build tools, and a completed x64 build first.
.\scripts\build.ps1 -Clean               # delete the build folder first
.\scripts\sync-bundled-tools.ps1         # optional: Weavon and AnyDoc (see below)
```

**Weavon and AnyDoc (optional).** DOCX, EPUB, ODT, RTF, LaTeX, and Plain Text exports and *Import as Markdown* need two bundled tools that are not in the repository. Without them the build succeeds, but those features won't work. `scripts\sync-bundled-tools.ps1` downloads Weavon (checked against its pinned SHA-256) and builds AnyDoc with `cargo`. A different Rust toolchain changes AnyDoc's hash, so `git status` may show updated hash files. For Arm64, add `-Architecture arm64`. See [dev-docs/BUNDLED_TOOLS.md](dev-docs/BUNDLED_TOOLS.md).

**Advanced: CMake directly.** `build.ps1` only loads the MSVC environment and calls CMake. From a *Developer PowerShell for VS 2022* you can run the same configuration yourself; see `scripts\build.ps1` for the arguments.

## Credits

<details>
<summary><strong>Open-source components</strong> (click to expand)</summary>

FastMD builds on these open-source components:


| Component                                                                           | Use                                                                    | License             |
| ------------------------------------------------------------------------------------- | ------------------------------------------------------------------------ | --------------------- |
| [Qt](https://www.qt.io) 6.11                                                        | Application framework                                                  | LGPL v3             |
| [md4c](https://github.com/mity/md4c) 0.5.2                                          | Markdown parser                                                        | MIT                 |
| [KSyntaxHighlighting](https://invent.kde.org/frameworks/syntax-highlighting) 6.28   | Editor syntax highlighting                                             | MIT                 |
| [KaTeX](https://katex.org)                                                          | Math rendering                                                         | MIT                 |
| [highlight.js](https://highlightjs.org)                                             | Code block highlighting                                                | BSD 3-Clause        |
| [Mermaid](https://mermaid.js.org)                                                   | Diagrams                                                               | MIT                 |
| [Markmap](https://markmap.js.org)                                                   | Mind maps                                                              | MIT                 |
| [D3](https://d3js.org)                                                              | Mind-map layout (with Markmap)                                         | ISC                 |
| [xterm.js](https://xtermjs.org)                                                     | Terminal                                                               | MIT                 |
| [Weavon](https://github.com/weavon/weavon)                                          | Document conversion (bundled tool)                                     | MIT or Apache 2.0   |
| [Pandoc](https://pandoc.org) reference documents                                    | Default DOCX/ODT/RTF styles that FastMD's export templates derive from | GPL v2 or later     |
| [AnyDoc](https://github.com/firecrawl/anydoc)                                       | Document import (bundled tool)                                         | MIT                 |
| [dom_smoothie](https://github.com/niklak/dom_smoothie), a port of [Mozilla Readability](https://github.com/mozilla/readability), and other Rust crates | Web page import and AnyDoc helper (bundled tool) | MIT, Apache 2.0, MPL 2.0 and others |
| [Material Icons](https://fonts.google.com/icons)                                    | UI icons                                                               | Apache 2.0          |
| [Codicons](https://github.com/microsoft/vscode-codicons)                            | Title-bar icons                                                        | CC BY 4.0           |
| [STIX Two Text and STIX Two Math](https://github.com/stipub/stixfonts) 2.13 b171, © The STIX Fonts Project Authors | Bundled fonts for Professional PDF (Academic font profile) | SIL OFL 1.1 |
| [Source Sans 3](https://github.com/adobe-fonts/source-sans) 3.052R, © Adobe         | Bundled font for Professional PDF (Academic font profile)              | SIL OFL 1.1         |
| [Microsoft Edge WebView2](https://developer.microsoft.com/microsoft-edge/webview2/) | Preview and Terminal host (runtime installed separately, not bundled)  | Microsoft SDK Terms |

Full notices are in the app under **Help → Third-Party Licenses**, and on the [third-party notices page](https://skypediacode.github.io/fastmd/licenses.html).

</details>

## License

FastMD is open source software released under the [MIT License](LICENSE). You may use, copy, modify, merge, publish, distribute, sublicense, and sell it. Every copy or substantial portion of the source must keep the copyright notice and license text.

The fonts bundled in `typst\fonts` for Professional PDF export (STIX Two Text, STIX Two Math and Source Sans 3) are not covered by the MIT License: they keep their own SIL Open Font License 1.1, whose full text ships beside them (`typst\fonts\STIXTwo\OFL.txt`, `typst\fonts\SourceSans3\LICENSE.md`) and in [`resources/licenses`](resources/licenses).