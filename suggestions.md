# FastMD audit: findings and recommendations

Audit of FastMD 3.10.3 (commit `cd75ca2`), December 25, 2026. The work was done
on the `comprehensive-audit` branch, which is now part of `main`, and is released
in FastMD 3.10.4.

## Executive summary

FastMD is in good condition overall. It starts in about 150 ms, all of its
self-contained automated tests pass, and its interface is consistent in light
and dark themes. The audit found no reason for a redesign, a restructuring or
more startup work.

It did find serious problems at the edges, where documents from other people
meet the system and where text is written back to disk. The most important:

1. **Untrusted documents can read local files.** Exporting a Markdown file to
   PDF (SEC-01), or opening an HTML file (SEC-02), lets the document read any
   file the user can read and send it elsewhere.
2. **Saving changes the text.** Non-breaking spaces become ordinary spaces on
   every save (DAT-01), and files in older encodings are damaged (DAT-02).
3. **Opening a folder can run its programs** through Git (SEC-05, SEC-06).
4. **Typing can go to the wrong place.** A restored terminal takes the keyboard
   at startup (UX-01).

All of this is fixed in FastMD 3.10.4. Users of 3.10.3 and earlier should update.

## Outcome

All 26 recommendations are implemented, each in its own commit. Five were added while the others were being
implemented or reviewed: SEC-08, DAT-06, UX-05, QA-02 and BLD-02. The final
review also led to corrections of UX-02 and SEC-04.

| Measurement | 3.10.3 | After |
|---|---|---|
| Warm start until a key is handled | 152.4 ms | 146.2 ms (difference -7.5 ms, 95% interval -20.2 to -1.0) |
| Warm start until the editor is painted | 124.4 ms | 119.2 ms (no measurable difference) |
| Preview conversion, 14 MB document | 1,347 ms | 1,364 ms |
| Open / save conversion, 14 MB document | 14.2 ms / 13.8 ms | 14.4 ms / 13.7 ms |
| `FastMD.exe` size, x64 | 8,695,296 bytes | 8,747,008 bytes |
| Automated tests | 78 programs, started one by one | 96 tests with one command, all passing in 70 s |

Both versions were measured one after the other on the machine below. No
speed improvement was intended. The x64 version builds from a fresh clone
without compiler warnings in FastMD's own code, and the Arm64 version builds.

### Final review for 3.10.4

All changes from `cb8f447` on were read again, with attention to security, data
integrity and compatibility with existing files. Two corrections were needed,
each in its own commit:

- **SEC-04:** some unusual ways to name a network server were not recognized, so
  the question was not asked. Fixed and tested through the whole check.
- **SEC-06:** in a partial clone, showing a repository could still make Git
  contact the remote with the repository's settings. Fixed and tested.

| Check | Result |
|---|---|
| `scripts/run-tests.ps1`, version 3.10.4 | 96 of 96 tests pass in 65 s |
| `tests/ReleaseWorkflowTest.ps1` | Passes |
| Compiler warnings in FastMD's code, x64 | None |
| Settings and sessions | No key or format changed |
| Recovery files | Format extended at the end only; files of older versions are read (`DocumentFileTest`) |

FastMD 3.10.4 was built from commit `8a4cd2e` (tag `v3.10.4`) and published on
GitHub on December 25, 2026. The x64 and Arm64 packages have the right version,
contents and signatures, and the files on GitHub match the build. The packaged
x64 program was started and exported documents; the Arm64 one could not be run.
The Store packages still have to be submitted, so Store users get the update
only after Microsoft has certified it.

Known limitations:

- Clean/smudge filters named in a repository still run (see SEC-06).
- Git releases that do not know `GIT_NO_LAZY_FETCH` ignore it, so partial clones
  are protected only with a current Git.
- In a partial clone, a change whose content was never downloaded is not shown
  until the user fetches it.
- After a crash of the terminal display, FastMD must be restarted to use the terminal
  again.

Still to be checked by a person:

- The question before a document uses images from a network server (SEC-04), the
  offer to save as UTF-8 (DAT-02), and the messages after a preview or terminal
  crash (REL-01), in daily use.
- Saving on a network drive and in a OneDrive folder (DAT-06).
- The Store package: installing, updating from 3.10.3, printing and Browser
  Preview from inside it.
- FastMD on an Arm64 computer, and the panels with a screen reader.

## Baseline measurements

Machine: Intel Core i7-12700KF, Windows 11 build 26300, two monitors. Release
build, x64 unless noted.

| Measurement | Result |
|---|---|
| Warm start until a key is handled | 150.8 ms median (134.6 to 178.1), 12 runs |
| Warm start until the editor is painted | 123.2 ms median |
| Same build measured against itself | +3.9 ms, 95% interval -0.9 to +15.1 (noise level) |
| Preview conversion, 14 MB document | 1,220 ms |
| Open / save conversion, 14 MB document | 15.0 ms / 14.0 ms |
| `FastMD.exe` size | 8,695,296 bytes |
| Automated tests | 76 self-contained programs and 2 script-driven PDF programs, all passing |
| Arm64 build | Succeeds; cannot be run on this machine |

Startup was measured with the Start Page switched off, as the project's own
script does, and with the terminal and Workspace panel visible.

## Recommendations at a glance

Listed in implementation order.

| ID | Recommendation | Priority | Complexity | Status |
|---|---|---|---|---|
| SEC-01 | Scripts in a document can read local files during PDF export | Critical | Medium | Done |
| SEC-02 | An HTML or SVG file opened in FastMD can read local files | Critical | Low | Done |
| DAT-01 | Saving replaces non-breaking spaces with ordinary spaces | Critical | Low | Done |
| SEC-03 | Event handlers in Markdown raw HTML run in the live preview | High | Low | Done |
| SEC-04 | PDF export connects to network shares named in a document | High | Medium | Done |
| SEC-05 | Programs planted beside a document can be run by FastMD | High | Low | Done |
| SEC-06 | Viewing a repository can run commands from its configuration | High | Low | Done |
| DAT-02 | Files that are not Unicode are damaged when saved | High | Medium | Done |
| DAT-06 | Saving a document removes its permissions | High | Medium | Done |
| UX-01 | A restored terminal takes the keyboard at startup | High | Low | Done |
| REL-01 | The preview and terminal stay blank after a WebView2 crash | High | Medium | Done |
| QA-01 | There is no single command to run the tests | Medium | Medium | Done |
| QA-02 | Fifteen tests each compile the whole application | Medium | Low | Done |
| DAT-03 | Failed exports and image saves can look successful or destroy the old file | Medium | Low | Done |
| DAT-04 | Text can be lost when an open file is deleted | Medium | Medium | Done |
| DAT-05 | A second FastMD process offers or deletes the first one's recovery files | Medium | Low | Done |
| REL-02 | A failed export is not reported when another export is running | Medium | Low | Done |
| SEC-07 | Exported mind maps load scripts from a third-party server | Medium | Low | Done |
| SEC-08 | The bundled Mermaid has known vulnerabilities | Medium | Low | Done |
| UX-02 | `fastmd new-file.md` does nothing useful | Medium | Low | Done |
| UX-03 | Print and browser preview share fixed temporary files | Low | Low | Done |
| UX-04 | Changing only the case of a file name is refused in the Workspace | Low | Low | Done |
| UX-05 | Panel buttons have no name for screen readers | Low | Low | Done |
| REL-03 | A merge in progress is not detected in Git worktrees | Low | Low | Done |
| BLD-01 | Build dependencies are downloaded without verification | Low | Low | Done |
| BLD-02 | An unused, broken source file is in the repository | Low | Low | Done |

Security and data loss come first, by priority. QA-01 comes before the medium
items so that the rest can be checked with one command. SEC-04 and UX-03 build on
SEC-01, and DAT-02 on DAT-01.

## Details

"Confirmed problem" means it was reproduced, or follows directly from code that
was read. "Improvement" means the current behavior is intended but can be better.

### SEC-01: Scripts in a document can read local files during PDF export

- **Status:** Done
- **Category:** Security (confirmed problem)
- **Priority:** Critical. **Complexity:** Medium. **Depends on:** None
- **Current behavior:** A Markdown file can contain raw HTML with event handlers. When it is exported to PDF, those handlers run in a page that may read any file the user can read, and may contact any server.
- **Evidence:** Proof: exporting a Markdown file with an `<img onerror>` handler (`FastMD.exe evil.md -o evil.pdf`) put the text of an unrelated local file in the PDF and sent it to a local HTTP listener. Exit code 0, nothing shown to the user. Sources: `src/PdfExportHost.cpp` (`--allow-file-access-from-files`), `src/ExportManagerPdf.cpp` (`exportPdfViaBrowser`, `exportPdfHtml`, `renderHtmlToPng`), `src/ExportManager.cpp` (`buildPreviewHtml`, `buildMindMapRenderHtml`).
- **Cause:** The render page has no Content Security Policy, and the browser is started with file access enabled for `file:` pages.
- **Proposal:** Give every page FastMD renders for PDF, print, mind map images and diagrams a policy that runs only FastMD's own scripts and allows no connections or local frames. Stop passing `--allow-file-access-from-files`, and inline the KaTeX styles that needed it.
- **Benefit:** Exporting a document someone else wrote is safe.
- **Risks:** Images, fonts, math, Mermaid or the readiness signal could stop working in PDF output.
- **Acceptance:** The proof document exports without reading or sending anything. Code, math, Mermaid, local images, headers and outlines still render.
- **Verification:** New automated test in the PDF export tests, the existing PDF test scripts, and the original proof.
- **Result:** Pages rendered for PDF, print, mind map images and diagrams carry a policy with a one-time code for FastMD's own scripts. File access is no longer enabled, and a page can no longer redirect itself through `meta refresh`. `PdfExportSecurityTest` covers both export routes, and the original proof now reads and sends nothing. PDFs of seven sample documents are pixel-identical to 3.10.3, apart from the random commit names Mermaid draws in Git graphs. One change to know: `<object>` and local `<iframe>` content no longer appears in PDFs; it never appeared in the preview.

### SEC-02: An HTML or SVG file opened in FastMD can read local files

- **Status:** Done
- **Category:** Security (confirmed problem)
- **Priority:** Critical. **Complexity:** Low. **Depends on:** None
- **Current behavior:** FastMD opens `.html` and `.svg` files in a viewer tab, where their scripts run as in a browser. Unlike in a browser, those scripts can fetch any file on any drive.
- **Evidence:** Proof: a test page opened in the viewer fetched a file through `https://fastmd.drive-c/...` and read its text. Source: `src/PreviewWidget.cpp` (`applyLocalDriveMappings()`, `applyDocMapping()`, `setup()`).
- **Cause:** The drive and document-folder virtual hosts, needed by the Markdown preview for images, are mapped with `ACCESS_KIND_ALLOW` (any origin may read them) and stay mapped while an untrusted page is open.
- **Proposal:** Remove the drive and document hosts while a file viewer is open. Map all of them so that other origins cannot read them.
- **Benefit:** Opening an HTML file has no more access than in a browser.
- **Risks:** Preview images with absolute paths, or returning from a viewer to a Markdown preview, could break.
- **Acceptance:** A script in a viewer page cannot read any FastMD virtual host. Images still load in the Markdown preview.
- **Verification:** New cases in `PreviewLinkActivationTest`, which drives a real WebView2.
- **Result:** The document and drive hosts exist only while a Markdown preview is shown, and no origin may read any of FastMD's hosts. `PreviewLinkActivationTest` proves in a real WebView2 that a page's script reads nothing, and that relative and absolute images still load after returning from a viewer. One known effect: a mind map exported by an older version and opened *inside* FastMD shows formulas in a substitute font; in a browser it is unchanged. New exports are not affected (SEC-07).

### DAT-01: Saving replaces non-breaking spaces with ordinary spaces

- **Status:** Done
- **Category:** Data integrity (confirmed problem)
- **Priority:** Critical. **Complexity:** Low. **Depends on:** None
- **Current behavior:** Opening and saving a file changes every non-breaking space (U+00A0) into an ordinary space, and a line separator (U+2028) into a line break. Auto Save does it without any action. French typography, and text pasted from the web or Word, uses these characters.
- **Evidence:** Proof: a probe on Qt 6.11.1 showed `QPlainTextEdit::toPlainText()` returning U+0020 for U+00A0. Every save, recovery and formatting path uses it (`src/MainWindowFile.cpp`, `src/MainWindowAutoSave.cpp`, `src/MarkdownFormatting.cpp`).
- **Cause:** Qt's plain-text conversion is meant for display and is not exact.
- **Proposal:** Give `MarkdownEditor` an exact `toPlainText()` that all callers use, with the same length and positions as before.
- **Benefit:** FastMD saves what the user has, as `AGENTS.md` requires.
- **Risks:** Typing-path cost: this runs on each preview refresh.
- **Acceptance:** U+00A0, U+202F and U+2028 survive open, edit, save, recovery, formatting, cut and paste. No measurable slowdown.
- **Verification:** New round-trip test; `TextPathBench` before and after.
- **Result:** `MarkdownEditor::toPlainText()` now returns the exact text, and code that only has a document uses `exactDocumentText()`. Save, Auto Save, recovery, search, formatting, cut and drag are covered. `MarkdownEditorPasteTest` checks non-breaking and narrow spaces, line separators and emoji. The conversion takes 0.5 ms instead of 1.2 ms for a million characters, so typing is not slower. A paragraph separator (U+2029), which Qt uses internally between lines, still becomes a line break.

### SEC-03: Event handlers in Markdown raw HTML run in the live preview

- **Status:** Done
- **Category:** Security (confirmed problem)
- **Priority:** High. **Complexity:** Low. **Depends on:** None
- **Current behavior:** `<img onerror=...>` or `<svg onload=...>` in a Markdown file runs as script in the preview's own trusted page as soon as the file is opened.
- **Evidence:** Proof: a test document set a page variable through `onerror`. Sources: `resources/preview/preview.html` (`script-src 'self' 'unsafe-inline'`). `mindmap.html` and `terminal.html` already forbid inline script.
- **Cause:** One inline theme script made `'unsafe-inline'` necessary, which also allows handlers written in the document.
- **Proposal:** Move the theme script to a file and drop `'unsafe-inline'` from `script-src`.
- **Benefit:** Opening a Markdown file never runs its code, so it cannot send messages that FastMD trusts, such as task-list edits.
- **Risks:** A flash of the wrong theme on first paint if the script loads late.
- **Acceptance:** No handler or `javascript:` link in a document runs. Theme and font size are still set before the first paint.
- **Verification:** New case in `PreviewLinkActivationTest`; adapt the case that relied on handlers running.
- **Result:** The theme script moved to `preview-theme.js`, and the page no longer allows inline scripts. `PreviewLinkActivationTest` checks `onerror`, `onload` and `javascript:` links. Both themes were checked in screenshots.

### SEC-04: PDF export connects to network shares named in a document

- **Status:** Done
- **Category:** Security and privacy (confirmed problem)
- **Priority:** High. **Complexity:** Medium. **Depends on:** SEC-01
- **Current behavior:** An image such as `![x](//server/share/a.png)` makes PDF export open that network share. Windows then offers the user's sign-in details to the server.
- **Evidence:** Proof: an image given as `//127.0.0.1/C$/...` was loaded over the share and appeared in the PDF. FastMD already asks before following such a *link* (`src/MainWindowLinks.cpp`), so images are inconsistent with the product's own rule.
- **Cause:** Export pages load from `file:`, where `//server/x` means a network share, not a web address.
- **Proposal:** Block requests to network shares from the render page unless the document itself is on that server. Treat `//host/image` as a web address, as the live preview does.
- **Benefit:** Exporting a document does not reveal Windows sign-in details.
- **Risks:** Documents stored on a network share must keep their images.
- **Acceptance:** The proof image is not loaded. A document on a share still shows images from that share.
- **Verification:** Automated test with a loopback share, skipped where that is unavailable.
- **Result:** All export formats were affected, not only PDF, and so were printing and Browser Preview. Before any of them starts, FastMD now looks for images, styles and other resources on network servers and asks, with the same wording as for links. The command line has nobody to ask, so it stops with a message naming the server. Images on the document's own server are used without a question. Rewriting `//host/image` as a web address was dropped: it would break documents that really use a share. `LinkNavigationTest` covers 30 ways to write such an address, including encoded ones. The check reads the document in one pass, so a crafted one cannot delay the export. The final review added pages inside frames, animated images and more spellings.

### SEC-05: Programs planted beside a document can be run by FastMD

- **Status:** Done
- **Category:** Security (confirmed problem)
- **Priority:** High. **Complexity:** Low. **Depends on:** None
- **Current behavior:** FastMD starts `git`, `explorer.exe` and `wt.exe` by name. Windows looks in the current folder before `PATH`, and the current folder is usually the folder of the file that was opened.
- **Evidence:** Proof: a Qt program started in a folder containing a fake `git.exe` ran the fake one. Sources: `src/GitRunner.cpp`, `src/WorkspaceFileOps.cpp`. A second effect: Windows refuses to rename or delete the folder FastMD was started from while it is running.
- **Cause:** The process keeps the inherited working folder, and bare program names are resolved by Windows.
- **Proposal:** After reading the command line, make FastMD's own folder the working folder. Start `git` by the full path found on `PATH`.
- **Benefit:** A downloaded folder cannot supply the programs FastMD runs, and that folder is no longer locked.
- **Risks:** Code that relies on the working folder: relative command-line paths and terminal start folders.
- **Acceptance:** Relative command-line paths still open. Git runs from `PATH` only.
- **Verification:** Automated test with a planted `git.exe` in the working folder.
- **Result:** FastMD makes the user's home folder its working folder once the command line is read, and starts Git by its full path from `PATH`. The home folder was chosen over FastMD's own, because Windows also uses the working folder as the default in some file dialogs. `GitRunnerSafetyTest` plants a `git.exe` in the working folder and checks that it is ignored.

### SEC-06: Viewing a repository can run commands from its configuration

- **Status:** Done
- **Category:** Security (confirmed problem)
- **Priority:** High. **Complexity:** Low. **Depends on:** None
- **Current behavior:** Opening Source Control on a folder runs `git status` automatically. A repository's own `.git/config` can name a program for Git to run at that point.
- **Evidence:** Proof: with `core.fsmonitor` set in a test repository, the `git status` command FastMD uses ran the configured command. Git's ownership check does not help for a folder unpacked from an archive. Source: `src/GitRunner.cpp` (`commonArgs()`), `src/MainWindowTabs.cpp` (`loadGitDiffInto()`).
- **Cause:** FastMD passes the repository configuration through unchanged for commands it runs by itself.
- **Proposal:** Switch off `core.fsmonitor` for FastMD's Git commands, and refuse external diff and text conversion programs when showing a diff.
- **Benefit:** Looking at changes does not run code from the repository.
- **Risks:** Very large repositories that use the file monitor get a slower status. Clean/smudge filters, which Git LFS needs, are still honored.
- **Acceptance:** The test repository's commands do not run on status or diff. Results are unchanged.
- **Verification:** Automated test that creates such a repository.
- **Result:** `core.fsmonitor`, external diff programs, text conversion programs and signature checks from a repository's configuration no longer run. `GitRunnerSafetyTest` sets the first three in a real repository and checks status and diff. **Remaining risk:** clean/smudge filters named in a repository's own configuration still run, as in every Git client. Blocking them would make files protected by git-crypt or Git LFS look changed, and could commit them unencrypted. Hooks run only for actions the user starts, such as commit. The final review also stopped Git from fetching missing objects of a partial clone while FastMD shows a repository.

### DAT-02: Files that are not Unicode are damaged when saved

- **Status:** Done
- **Category:** Data integrity (confirmed problem)
- **Priority:** High. **Complexity:** Medium. **Depends on:** DAT-01
- **Current behavior:** A text file in a Windows code page, opened from Explorer or the command line, shows replacement characters. Saving it destroys every accented letter. Opened with Ctrl+O, the same file is handed to another program instead. UTF-16 Markdown opened from Explorer loses its Markdown mode.
- **Evidence:** `src/MainWindowFile.cpp`: `openFilePath()` falls back to `openFileAsText()`, which uses the lossy `readTextFile()`. `src/SyntaxDefinitionResolver.cpp`: `isEditableTextFile()` knows only UTF-8, and reads the whole file a second time.
- **Cause:** Decoding errors are ignored on this path, and two functions decide separately what counts as text.
- **Proposal:** Decode such files with the Windows code page when that reproduces the bytes exactly, and save them the same way. If newly typed text does not fit the code page, say so and offer UTF-8. Open anything that cannot be reproduced as read-only. Use one check for all open paths.
- **Benefit:** Older documents open correctly and are never silently damaged. Large files are read once.
- **Risks:** The encoding value is stored in recovery files, so it must be added at the end.
- **Acceptance:** A Windows-1252 file round-trips byte for byte. A binary file cannot be saved over. UTF-16 Markdown opens as Markdown from every entry point.
- **Verification:** Text I/O tests, and window-level tests of the open paths.
- **Result:** One function, `decodeExactText()`, now decides for every open path, workspace search and the command line. It accepts Unicode, or the Windows code page when that gives back the same bytes, and the encoding menu shows which one is used. If new text does not fit, Save asks before switching to UTF-8, and Auto Save waits and says why. Anything else opens read-only: Save cannot overwrite it, Save As makes a copy. Large files opened from Explorer are read once, not twice. Also fixed: "Open as Source Code" on a document with unsaved edits discarded them. `TextPathTest` checks every byte value, and the new `DocumentFileTest` opens and saves real files in a real window.

### DAT-06: Saving a document removes its permissions

- **Status:** Done
- **Category:** Data integrity and privacy (confirmed problem), found during implementation
- **Priority:** High. **Complexity:** Medium. **Depends on:** None
- **Current behavior:** Saving gives the file the permissions of its folder. A document that only its owner could read becomes readable by everyone the folder allows. The hidden attribute and alternate data streams are lost too.
- **Evidence:** Reproduced: a file with one permission entry had seven inherited ones after one save. `src/DocumentSaveCoordinator.h`, `src/WorkspaceSearchFiles.cpp` (Replace in Files).
- **Cause:** `QSaveFile` writes a new file and renames it over the old one.
- **Proposal:** Exchange the content with the Windows function made for this, `ReplaceFile`, and use the present method where a drive does not support it.
- **Benefit:** Private documents stay private.
- **Risks:** Saving is the most important function; a fault would affect every user.
- **Acceptance:** Permissions, attributes, streams and links survive a save. A failed save leaves the old file.
- **Verification:** Automated tests with real files.
- **Result:** Added `ReplacementFile` for all document saves. `DocumentSaveCoordinatorTest` covers permissions, the hidden attribute, streams, links, locked and read-only files, and that no temporary file remains. Exports still create new files, as before. Not tested on network drives.

### UX-01: A restored terminal takes the keyboard at startup

- **Status:** Done
- **Category:** User experience (confirmed problem)
- **Priority:** High. **Complexity:** Low. **Depends on:** None
- **Current behavior:** With the terminal left open, FastMD starts with the keyboard in the terminal. The first words the user types go to a shell, not to the document.
- **Evidence:** Measured: in 4 of 4 launches the focus moved from the FastMD window to a WebView2 control within a second, and a typed letter appeared at the shell prompt. The comments in `src/MainWindow.cpp` and `src/TerminalPanel.h` say a restore must not do this. Sources: `src/TerminalPanel.cpp:679`, `resources/terminal/terminal.js` (`showSession()`).
- **Cause:** `newTerminalWithProfile()` always focuses the terminal, which defeats the `takeFocus` flag.
- **Proposal:** Focus a new terminal only when the user asked for it.
- **Benefit:** Typing goes where the user expects.
- **Risks:** A terminal opened by the user must still take focus on every path.
- **Acceptance:** After startup the editor has focus. Opening the terminal, a new tab or a profile focuses the terminal.
- **Verification:** Focus probe on real launches, and the terminal tests.
- **Result:** A new terminal takes the keyboard only if the user asked for it. Measured with real launches: the restored terminal took the focus with the old program and left it in the FastMD window in all launches of the new one, and a terminal opened from the toolbar still gets it.

### REL-01: The preview and terminal stay blank after a WebView2 crash

- **Status:** Done
- **Category:** Reliability (confirmed problem)
- **Priority:** High. **Complexity:** Medium. **Depends on:** None
- **Current behavior:** If the WebView2 process stops, for example after a graphics driver reset or an out-of-memory error, the preview or terminal goes blank and stays so until FastMD restarts.
- **Evidence:** `add_ProcessFailed` is used only in `src/PdfExportHost.cpp`. `src/PreviewWidget.cpp` and `src/TerminalView.cpp` do not handle it.
- **Cause:** The failure event is not observed.
- **Proposal:** On failure, rebuild the preview and show the current document again, with a limit on repeated attempts. In the terminal, show the message FastMD already uses for an unavailable terminal instead of a dead pane.
- **Benefit:** The most common WebView2 failure repairs itself.
- **Risks:** Endless restart loops when a document itself causes the crash.
- **Acceptance:** After the renderer or browser process is ended, the preview shows the document again. Repeated crashes stop with a message.
- **Verification:** Test that ends the WebView2 process.
- **Result:** The preview rebuilds itself after its page process or the whole browser process ends, and shows the same document again. After the third failure within a minute it stops and offers a "Try again" link, because a document can cause the crash itself. The terminal shows a message; its shells belong to FastMD and keep running. Rebuilding the terminal display was left out, since its contents would be lost anyway. `PreviewLinkActivationTest` ends both kinds of process for real.

### QA-01: There is no single command to run the tests

- **Status:** Done
- **Category:** Testing (confirmed problem)
- **Priority:** Medium. **Complexity:** Medium. **Depends on:** None
- **Current behavior:** About 78 test programs exist, but they are not registered with CTest. Each must be found and started by hand, and the two that need arguments fail when run alone.
- **Evidence:** `CMakeLists.txt` has no `enable_testing()` or `add_test()`.
- **Cause:** Tests were added one at a time.
- **Proposal:** Register every test with CTest, with a time limit and the Qt paths they need, and add a script that runs them.
- **Benefit:** Regressions are found before a release, not after.
- **Risks:** None for the shipped application; tests stay off by default.
- **Acceptance:** One command runs all self-contained tests and reports failures.
- **Verification:** Run it.
- **Result:** `scripts/run-tests.ps1` builds and runs 93 tests in parallel in about two minutes: 77 programs, 14 browser page tests and 2 PDF checks. New `*Test` targets are registered automatically. The browser page tests had to be copied and started by hand before. All of them pass.

### QA-02: Fifteen tests each compile the whole application

- **Status:** Done
- **Category:** Testing (confirmed problem), found during implementation
- **Priority:** Medium. **Complexity:** Low. **Depends on:** QA-01
- **Current behavior:** One change to a central header takes almost five minutes to build with tests on, because 15 test programs compile their own copy of all sources.
- **Evidence:** Measured: 290 seconds after changing `ExportManager.h` and `MainWindow.h`. `CMakeLists.txt`, `_workspace_test_sources`.
- **Cause:** Each test listed the sources instead of sharing compiled objects.
- **Proposal:** Compile the sources once as an object library and link it into these tests.
- **Benefit:** Tests are run more often when they are quick to build.
- **Risks:** None for the application, which does not use the library.
- **Acceptance:** All tests still pass, and a header change rebuilds much faster.
- **Verification:** Time the same change, and run the tests.
- **Result:** A change to `MainWindow.h` now rebuilds in 29 seconds.

### DAT-03: Failed exports and image saves can look successful or destroy the old file

- **Status:** Done
- **Category:** Data integrity (confirmed problem)
- **Priority:** Medium. **Complexity:** Low. **Depends on:** None
- **Current behavior:** HTML export empties the existing file first and reports success even if writing failed, for example on a full disk. Saving a Mermaid or mind map image reports nothing when it fails.
- **Evidence:** `src/ExportManager.cpp` (`exportHtml()`), `src/PreviewWidget.cpp` (`saveMermaidImageAs()`, `saveMermaidSvgAs()`, `saveMindMapSvgAs()`).
- **Cause:** These paths write directly and ignore errors, unlike document saving and the other exports.
- **Proposal:** Write through `QSaveFile`, check the result, and show the standard error message.
- **Benefit:** The previous export survives a failure, and the user is told.
- **Risks:** Line endings of exported HTML must stay as they are.
- **Acceptance:** A failed write leaves the old file untouched and reports failure.
- **Verification:** Test with a locked destination.
- **Result:** HTML export and all image saves write to a temporary file first, check the result, and report failures. Line endings are unchanged. If FastMD may not create a file next to the destination, HTML export writes directly, as PDF export already did. `DocumentFileTest` exports over a locked file. Image saves were checked by code review only, because they start from a diagram's menu in the preview.

### DAT-04: Text can be lost when an open file is deleted

- **Status:** Done
- **Category:** Data integrity (confirmed problem)
- **Priority:** Medium. **Complexity:** Medium. **Depends on:** None
- **Current behavior:** If another program deletes a file that is open in FastMD, the tab still looks saved. Closing it discards the only copy without a question. Deleting a file in the Workspace panel closes its tab even when it has unsaved changes, and the Recycle Bin copy does not contain them.
- **Evidence:** `src/MainWindowFile.cpp` (`processExternalFileChange()`), `src/MainWindowTabs.cpp` (`onWorkspacePathsDeleted()`).
- **Cause:** Deletion only removes the file watch; the tab state is not updated.
- **Proposal:** Mark the tab as unsaved when its file disappears, and undo that if the same file returns, as during a Git checkout. Keep tabs with unsaved changes open after a Workspace deletion.
- **Benefit:** Closing always asks before the last copy is gone.
- **Risks:** Auto Save must not recreate a file the user deleted on purpose.
- **Acceptance:** Closing a tab whose file was deleted asks first. A checkout that replaces the file reloads quietly.
- **Verification:** Window-level tests with real files.
- **Result:** A tab whose file was deleted or moved away counts as unsaved, so closing asks, and says why. It becomes clean again when the file returns, and shows the new version if that differs. Auto Save does not bring a deleted file back. A deletion in the Workspace panel keeps tabs with unsaved changes open. Also fixed: tabs restored at startup did not notice files replaced or renamed by other programs. Covered by `DocumentFileTest` with real files.

### DAT-05: A second FastMD process offers or deletes the first one's recovery files

- **Status:** Done
- **Category:** Data integrity (confirmed problem)
- **Priority:** Medium. **Complexity:** Low. **Depends on:** None
- **Current behavior:** `--new-window` starts a separate process. If a normal launch follows, it sees the other process's live recovery files, reports an unexpected shutdown, and deletes them if the user answers No.
- **Evidence:** `src/main.cpp` (the instance check is skipped for `--new-window`), `src/MainWindowSession.cpp` (`inspectRecoveryFiles()`), `src/RecoveryManager.cpp`.
- **Cause:** A recovery file does not say which process owns it.
- **Proposal:** Record the owning process in each recovery file and ignore files whose owner is still running.
- **Benefit:** Recovery is offered only after a real crash.
- **Risks:** Files written by older versions must still be read, and the other way round.
- **Acceptance:** A live owner's file is neither offered nor deleted. Old files are still offered.
- **Verification:** Tests with a live and a dead owner.
- **Result:** Each recovery file now ends with the process id and start time of its owner, and a running owner's files are skipped. The addition is at the end of the file, so older releases still read new files and the other way round. `DocumentFileTest` checks a running owner, a reused process id and an old file.

### REL-02: A failed export is not reported when another export is running

- **Status:** Done
- **Category:** Reliability (confirmed problem)
- **Priority:** Medium. **Complexity:** Low. **Depends on:** None
- **Current behavior:** When several exports overlap, only the last one to finish reports its result. An earlier failure is shown as progress.
- **Evidence:** `src/MainWindowExport.cpp`, `runExportTask()`: it returns early while `m_runningExportCount > 0`.
- **Cause:** The early return was meant for the status text but skips the result too.
- **Proposal:** Always report failures. Keep the short status text for successes while others are running.
- **Benefit:** The user does not rely on a file that was never written.
- **Risks:** A message could appear while the user types; that already happens for single exports.
- **Acceptance:** Each failed export produces one message, in any order.
- **Verification:** Code review and a manual check; the function needs a window and real exports.
- **Result:** Every failed export shows its message, also while others are running. Overlapping successes still share the status text. `DocumentFileTest` runs a failing export during a longer one.

### SEC-07: Exported mind maps load scripts from a third-party server

- **Status:** Done
- **Category:** Security and privacy (confirmed problem)
- **Priority:** Medium. **Complexity:** Low. **Depends on:** None
- **Current behavior:** A mind map exported to HTML downloads five scripts from `cdn.jsdelivr.net` every time it is opened. It does not work offline and depends on a server FastMD does not control.
- **Evidence:** `src/ExportManager.cpp`, `buildMindMapHtml()`. Ordinary HTML export already includes everything it needs.
- **Cause:** The export kept a small file by linking to a CDN although the same files ship with FastMD.
- **Proposal:** Include the bundled scripts and styles in the exported file.
- **Benefit:** The file works offline, in the version FastMD tested, with no request to others.
- **Risks:** File size grows to roughly 2 MB.
- **Acceptance:** The file contains no external script or style address and shows the map offline.
- **Verification:** Test on the generated HTML, and a headless render of it.
- **Result:** The scripts and styles are now part of the exported file; math support is included only if the document may contain math. A map with math is 1.7 MB. `MarkdownCompatibilityTest` checks that no external file is named. An exported map with math was rendered in headless Edge with all network names blocked and looked right. The mind map inside FastMD does not use this page and is unchanged.

### SEC-08: The bundled Mermaid has known vulnerabilities

- **Status:** Done
- **Category:** Security (confirmed problem), found during implementation
- **Priority:** Medium. **Complexity:** Low. **Depends on:** None
- **Current behavior:** Mermaid 11.16.0 has five published vulnerabilities. With two of them, a document can make the preview hang; the others allow style injection and changes to shared script objects.
- **Evidence:** OSV database: GHSA-2v8p-3f2j-5mp7, GHSA-3rrr-jr9j-h3q3, GHSA-6x64-9x62-f2gx, GHSA-c4c3-pg64-4m4v, GHSA-rhh3-jpg6-66xh.
- **Cause:** The fixes were published after the bundled version.
- **Proposal:** Update to 11.16.1, the smallest version with the fixes.
- **Benefit:** Documents from others cannot use these faults.
- **Risks:** Diagrams could look different.
- **Acceptance:** No known vulnerability in the bundled version, and diagrams look the same.
- **Verification:** Compare exported diagrams, run the preview and PDF tests.
- **Result:** Updated to 11.16.1 from the official package, whose published hash was checked. PDFs of 16 kinds of diagrams are pixel-identical, apart from the random commit names in Git graphs. The other bundled libraries were checked as well, see "Unverified concerns".

### UX-02: `fastmd new-file.md` does nothing useful

- **Status:** Done
- **Category:** User experience (improvement)
- **Priority:** Medium. **Complexity:** Low. **Depends on:** SEC-05
- **Current behavior:** Naming a file that does not exist is ignored, and FastMD opens without explanation.
- **Evidence:** `src/main.cpp`, `launchPaths()`. The user guide documents this. Notepad and other editors offer to create the file.
- **Cause:** The path is dropped before the window sees it.
- **Proposal:** Offer to create the file, as Notepad does, when its folder exists.
- **Benefit:** Starting a note from a terminal works as expected.
- **Risks:** Mistyped switches must not become files.
- **Acceptance:** A missing file in an existing folder asks once. Switches, wildcards and missing folders behave as before.
- **Verification:** Unit test for the argument handling.
- **Result:** FastMD asks before creating the file, and only if its folder exists and the name is allowed. Unknown switches, wildcards and missing folders behave as before. If the file was deleted while its tab is open, that tab is shown instead: a new empty file would have replaced its text. Covered by `LaunchPathsTest` and `DocumentFileTest`; the question was checked in both themes.

### UX-03: Print and browser preview share fixed temporary files

- **Status:** Done
- **Category:** Privacy (confirmed problem)
- **Priority:** Low. **Complexity:** Low. **Depends on:** SEC-01
- **Current behavior:** Both write the document to a fixed name in the temporary folder. Two windows overwrite each other, the text stays there indefinitely, and nothing is shown if writing fails.
- **Evidence:** `src/MainWindowExport.cpp`, `printDocument()` and `doPreviewBrowser()`.
- **Cause:** The file must outlive the call because the browser opens it later, so it was never cleaned up.
- **Proposal:** Use a separate file per run in one FastMD temporary folder, remove old files on the next use and at exit, and report a failed write.
- **Benefit:** Documents do not linger, and the right document is printed.
- **Risks:** Deleting a file the browser has not loaded yet.
- **Acceptance:** Two previews produce two files. Files older than a day are removed. A failure shows a message.
- **Verification:** Unit test for naming and cleanup.
- **Result:** Each preview or print uses its own file. Files older than a day are removed on the next use and when FastMD exits, including the two old fixed names. A failed write or a missing browser shows a message. The files stay directly in the temporary folder, because Windows may hide a new folder made by the Store version from the browser. Browser Preview now also blocks scripts contained in the document, as the preview and printing already do. `DocumentFileTest` covers this; a sample with math, code and diagrams looks the same as before in Edge.

### UX-04: Changing only the case of a file name is refused in the Workspace

- **Status:** Done
- **Category:** User experience (confirmed problem)
- **Priority:** Low. **Complexity:** Low. **Depends on:** None
- **Current behavior:** Renaming `readme.md` to `README.md` in the Workspace panel offers `README (2).md` instead. Other rename failures are silent.
- **Evidence:** `src/WorkspaceRenameDelegate.cpp:172`, `src/WorkspaceFileOps.cpp` (`renamePath()`). Renaming a tab handles this correctly.
- **Cause:** The existing file is the file being renamed, because Windows ignores case.
- **Proposal:** Allow a rename when only the case differs, and show a message when a rename fails.
- **Benefit:** A common rename works.
- **Risks:** None significant.
- **Acceptance:** A case-only rename succeeds for files and folders. A locked file produces a message.
- **Verification:** File operation test.
- **Result:** Changing only the case works for files and folders, and the panel shows the new name. A failed rename and a name Windows does not allow now show a message; both were silent. `DocumentFileTest` covers this with real files, including a locked one.

### UX-05: Panel buttons have no name for screen readers

- **Status:** Done
- **Category:** Accessibility (confirmed problem), found during implementation
- **Priority:** Low. **Complexity:** Low. **Depends on:** None
- **Current behavior:** In the Workspace, Source Control and Terminal panels, in Find and in the outline popup, buttons that show only an icon are announced as an unnamed button.
- **Evidence:** Seen through UI Automation while checking UX-01. `DESIGN.md` section 11 requires a name; the main toolbar already has them.
- **Cause:** The buttons have a tooltip, which Qt does not use as the name.
- **Proposal:** Use the tooltip as the name, also when it changes with the button's state.
- **Benefit:** These panels can be used with a screen reader.
- **Risks:** None significant.
- **Acceptance:** No icon-only button of FastMD is without a name.
- **Verification:** Automated test that opens the panels and looks at every button.
- **Result:** Added in one small helper. `DocumentFileTest` checks every button of the main window and these panels. Not listened to with a real screen reader.

### REL-03: A merge in progress is not detected in Git worktrees

- **Status:** Done
- **Category:** Reliability (confirmed problem)
- **Priority:** Low. **Complexity:** Low. **Depends on:** None
- **Current behavior:** In a linked worktree or submodule, `.git` is a file, so the merge banner never appears.
- **Evidence:** `src/SourceControlPanel.cpp:1228` checks `<root>/.git/MERGE_HEAD`.
- **Cause:** The path assumes `.git` is a folder.
- **Proposal:** Follow the `gitdir:` line when `.git` is a file.
- **Benefit:** The panel shows the true state.
- **Risks:** None significant.
- **Acceptance:** Both layouts are detected.
- **Verification:** Unit test in `GitParsingTest`.
- **Result:** The panel now follows the folder named in `.git`, with a full or relative path. `GitParsingTest` covers a normal repository, both kinds of link and an unreadable file.

### BLD-01: Build dependencies are downloaded without verification

- **Status:** Done
- **Category:** Build (confirmed problem)
- **Priority:** Low. **Complexity:** Low. **Depends on:** None
- **Current behavior:** The WebView2 SDK is downloaded without a checksum, and three Git dependencies are named by tag, which can be moved.
- **Evidence:** `CMakeLists.txt`: `webview2`, `md4c`, `extra-cmake-modules`, `ksyntaxhighlighting`. Weavon and AnyDoc are already verified by hash.
- **Cause:** The versions are fixed but the content is not.
- **Proposal:** Add the SHA-256 of the SDK package and name the exact commits, keeping the versions in comments.
- **Benefit:** A build uses exactly the code that was reviewed.
- **Risks:** A clean build needs the same network access as today.
- **Acceptance:** The configure step succeeds with the pinned values and fails with a wrong hash.
- **Verification:** Configure and build both architectures.
- **Result:** The SDK package is checked by SHA-256, and the three Git dependencies are named by commit. The hash belongs to a package that is identical, file by file, to the one already in use, and the commits are the ones the upstream version tags point to. Configuring with a wrong hash fails.

### BLD-02: An unused, broken source file is in the repository

- **Status:** Done
- **Category:** Maintenance (confirmed problem), found during implementation
- **Priority:** Low. **Complexity:** Low. **Depends on:** None
- **Current behavior:** `src/test_paste.cpp` is a small paste experiment. It is not part of the build and could not be compiled, because its quotation marks are doubled.
- **Evidence:** No reference in `CMakeLists.txt` or elsewhere. `MarkdownEditorPasteTest` covers pasting.
- **Cause:** Most likely left over from a manual test.
- **Proposal:** Delete it.
- **Benefit:** Less confusion.
- **Risks:** None. Git keeps the content.
- **Acceptance:** The file is gone and everything builds.
- **Verification:** Build.
- **Result:** Deleted in `bbeafa5`. Nothing else in the repository refers to it, and the application and all tests build.

## Reviewed, no change recommended

| Area | Finding |
|---|---|
| Startup | Optional parts are already created late and measured. No bottleneck was found that would justify more change. |
| Typing and large files | Text scanning, highlighting and preview updates are incremental or off the main thread, with benchmarks. |
| Visual design | Toolbar, panels, tabs and status bar were checked in screenshots of both themes. Consistent; no redesign. |
| Links in documents | Programs, scripts, device names and unknown servers are already blocked or confirmed. |
| Terminal processes | Each shell and its children end with their tab. Page messages are accepted only from FastMD's own page. |
| URL import | Size, time and redirect limits are in place, and a downgrade to HTTP is refused. |
| Updates | Installation goes through the Microsoft Store; nothing is downloaded and run by FastMD. |
| `MainWindow` size | Large, but split into files by topic. A rewrite would add risk without a user benefit. |
| Exported HTML | Raw HTML written by the author, including scripts, is kept. It is the author's own page and is opened in a browser. |

## Unverified concerns

These were not reproduced and are not scheduled.

- **Bundled web libraries.** Checked against the OSV database on 2026-12-25.
  highlight.js 11.9.0, D3 7.8.5, Markmap 0.18.12 and xterm.js 5.5.0 have no
  entries. KaTeX
  0.16.11 has two, for its `trust` option, which FastMD does not use, and for
  pages that are already compromised. DOMPurify 3.4.0 inside Mermaid has
  several, mostly for modes that the bundled Mermaid never switches on. Newer
  versions of both can come with a normal library update.
- **Real hardware.** Arm64 can be built but not run here. Mixed-DPI changes,
  screen readers, Store installation and upgrades were not tested.
