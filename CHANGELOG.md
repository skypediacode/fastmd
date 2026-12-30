# FastMD Changelog

## [3.10.9] - 2026-12-30

### Fixed
- The default Name column in the Workspace file list fits the panel beside the Reveal button, so the button no longer runs past the edge of the list.

## [3.10.8] - 2026-12-28

### Added
- Drag files and folders onto the Start Page. Drop zones show what FastMD can open, import or both, and name the items each zone leaves out. Several files are imported one after another.

### Changed
- Text PDFs are converted by Weavon, which keeps their text as it is. Scanned and mixed PDFs are still converted by AnyDoc, checked page by page.
- A page that cannot be read is marked in the Markdown and reported to you. It is never dropped silently.

### Fixed
- A Latin OCR language is no longer used for text in another language. English text prefers an English recognizer, and Vietnamese uses a Vietnamese one. When the language is not certain, FastMD tells you which one it used.
- When Windows has no OCR language installed for scanned pages, FastMD names it and says how to add it.
- A text PDF that Weavon cannot convert falls back to AnyDoc, so no pages are missing.
- A converter that fails to start is reported as an error, not as an empty document.
- Forms with spaced dot leaders (. . . .) are no longer treated as garbled text and sent to OCR.

## [3.10.7] - 2026-12-28

### Added
- Import more formats as Markdown with File ▸ Import as Markdown: HTML, LaTeX, reStructuredText, Org, AsciiDoc, Typst, wiki markups, DocBook, FB2, Jupyter notebooks and others. Files keep their extension-based conversion, and Word, PDF and other formats are converted as before.
- Imported files are read on their own. Files they include or reference are not read, raw HTML and links or images to local paths are removed, and UTF-16 text is read correctly. An existing Markdown file is never overwritten.

## [3.10.6] - 2026-12-27

### Added
- Set image sizes with Pandoc attributes, such as `![Diagram](diagram.png){width=45%}` or `{width=5cm height=3cm}`. The size applies in the preview, Browser Preview, printing, and PDF and HTML export. A sizing block with an invalid value stays as plain text, and code is never changed.
- Professional PDF applies the same image sizes.

### Changed
- The built-in document converter is updated to Weavon 0.3.3. Its Visual C++ runtime is linked into the converter, so FastMD no longer ships a separate runtime file.
- Display math keeps its line breaks in Professional PDF and other converter exports, and nested fractions are set correctly.

### Fixed
- Headings and the table of contents omit image sizing blocks.

## [3.10.5] - 2026-12-27

### Added
- Set a default print font size for plain text documents, and open the print dialog when printing plain text.
- Choose print typography for Markdown documents and keep the selected setting with the document.

## [3.10.4] - 2026-12-25

A security and reliability update, recommended for everyone.

### Security
- Scripts in a Markdown document no longer run in the preview, or when you print, open Browser Preview or export to PDF. HTML and SVG files opened in FastMD can no longer read other files on your computer.
- FastMD asks before it exports or prints a document that uses images from a network server. The `fastmd` command stops with a message instead.
- Showing a folder in Source Control no longer runs programs named in its Git settings, contacts its remote, or uses a `git.exe` from the document's folder. Git LFS and other clean/smudge filters still run.
- Exported mind maps contain everything they need, work offline and load nothing from other servers.
- Updated Mermaid to 11.16.1, which fixes known vulnerabilities.

### Added
- `fastmd notes.md` offers to create the file if it does not exist.
- Buttons in the Workspace, Source Control, Terminal, Find and outline panels have names for screen readers.

### Changed
- Older text files that use your Windows code page open and save correctly. FastMD offers UTF-8 when new text does not fit, and opens files it cannot save exactly as read-only.
- Embedded objects and local frames in raw HTML no longer appear in PDFs, as in the preview.
- In a partial Git clone, changes whose contents were never downloaded are not shown until you fetch them.

### Fixed
- Saving keeps non-breaking spaces and other special characters, and keeps the file's permissions and attributes.
- When an open file is deleted or moved by another program, its tab counts as unsaved and FastMD asks before closing it. Unsaved edits also survive deleting the file in the Workspace panel.
- A failed export or image save no longer damages the existing file, and every failure is reported.
- A second FastMD process no longer offers or deletes the recovery files of the first.
- The preview comes back after a WebView2 crash, and the terminal explains what happened.
- With the terminal left open, typing at startup goes to the editor again.
- Browser Preview and Print use a separate temporary file each time and remove old ones.
- The Workspace panel can change only the case of a file name, and says why a rename failed.
- Source Control detects a merge in progress in linked worktrees and submodules.

## [3.10.3] - 2026-12-24

### Added
- Drag terminal session rows in the session list to reorder them. Running shells are not affected.
- Right-click a terminal tab for Rename Terminal and Close Terminal, without switching to that tab.
- Drop files and folders onto the terminal to insert their paths, quoted for the session's shell: PowerShell, cmd, Git Bash or WSL. Nothing is run and the clipboard is not used.

## [3.10.2] - 2026-12-23

### Changed
- Professional PDF typography is refined for each font profile: type scale, leading, titles and table styles.
- Tables fit the page using their measured content. Wide tables continue on the next page under a repeated header, with repeated labels or numbered rows; long URLs and identifiers break at separators.
- Compact tables such as answer keys use equal value columns.
- Unedited built-in Professional PDF templates from 3.10.0 and 3.10.1 upgrade automatically.

### Fixed
- Headings of levels 2 to 6 keep their Professional PDF styles.
- Bold lead-ins and callout titles stay with the content that follows them.
- Text edges in Professional PDF keep their baselines next to inline math, and header and footer text is no longer shifted.

## [3.10.1] - 2026-12-22

### Changed
- Updated the bundled Weavon document converter to 0.3.2.
- Professional PDF shows a code block's language as Standard PDF does: top right, in subtle regular-weight uppercase. Unedited built-in templates upgrade automatically.
- As in Preview, `%20` in an image link means a space in exports. A file whose name literally contains `%20` must be referenced as `%2520`.

### Fixed
- Images in files or folders with spaces in their names are now embedded in DOCX, ODT and RTF exports, and found by the exported Typst source.

## [3.10.0] - 2026-12-21

### Added
- Smart links: follow a link to a file FastMD can show in FastMD, reusing an open tab and jumping to a heading if the link has one. Other files open in their default application, folders in File Explorer and web links in your browser. Hold Ctrl and click a link in the editor, or click it in the preview. Both context menus gain link actions.

### Changed
- Professional PDF (Typst 0.15.1 or later) now typesets chemistry, more equations, HTML tables and definition lists, and exports Mermaid diagrams as vector images. It handles larger documents, links, inline code, alerts, images and repeated footnotes. Keep the generated `.typ` and any `.assets` folder alongside the PDF to rebuild it.
- Professional PDF styling is closer to Standard PDF: coloured links and footnote marks, shaded inline code, bordered code blocks, coloured alerts, task checkboxes and shaded table headers. Running heads and folios are refined.
- Existing font profiles and custom templates are preserved, and built-in templates upgrade automatically. Standard PDF continues to print the preview.

### Fixed
- Standard PDF exports very large documents without failing on fixed 15 s and 30 s limits, and reports WebView2 crashes at once.
- Kept colon-separated text such as `a:b:c`, URLs and code literal in Professional PDF, and matched emoji shortcodes to Preview.
- Preview links to relative files and non-ASCII heading anchors now work.
- Closing the Start Page after hiding Home returns to the previously active tab.

## [3.9.1] - 2026-12-20

### Changed
- Updated Typst to 0.15.1 and switched Professional PDF typography to variable fonts.

## [3.9.0] - 2026-12-20

### Added
- Professional PDF now offers coordinated font profiles for academic, Windows, modern, and Typst built-in typography. FastMD bundles licensed STIX Two and Source Sans 3 fonts for consistent output, and explains each profile in Preferences.

### Changed
- Refined Professional PDF heading spacing and the gap below the document header.

## [3.8.9] - 2026-12-19

### Added
- File > Export PDF > Professional PDF (Typst)... typesets the document with an installed Typst 0.13 or later (not bundled) and writes the PDF together with its self-contained Typst source and, when needed, an assets folder. FastMD finds Typst on first use, or offers to install it with WinGet, copy the command, or locate it. Page Setup supplies paper, margins and header/footer; an editable template (Preferences > Files > Export) supplies fonts and spacing.
- File > Export As > Typst (.typ) writes a standalone Typst source file (not compiled), with native math, tables, images and page breaks.
- File > Export As > Other Formats... exports to any format Weavon supports for documents (AsciiDoc, Org Mode, reStructuredText, DocBook, JATS, MediaWiki, Textile, Djot, GitHub Markdown, OPML, Texinfo, ConTeXt, FictionBook, ICML, Jira, flat ODT and the Export As formats). The format comes from the typed file extension (any case, with common aliases) or from the selected file type. Unknown, ambiguous and mismatched extensions ask instead of guessing.
- The Command Palette opens with your five most recently used palette commands under Recently Used, kept across restarts, followed by All Commands. Until you run one, it suggests Import as Markdown (file or URL), Professional PDF, Other Formats and Print. Typing a query still searches every command.

## [3.8.8] - 2026-12-18

### Changed
- The Workspace document filter now includes LaTeX (.tex) and Typst (.typ, .typst) source files.

## [3.8.7] - 2026-12-18

### Added
- Set separate history and Start Page display limits for recent files and folders. Pinned items are always kept and shown.
- The Start Page has direct quick actions for importing a file or URL as Markdown.

### Changed
- Reorganized Preferences into General, Files, Editor and Typography tabs, with related controls grouped and Restore Defaults available from every tab.
- Adjusted the Preferences layout and width, and made Start Page quick actions adapt to available space.

## [3.8.6] - 2026-12-17

### Fixed
- URL imports preserve TeX from MathJax, KaTeX, and annotated MathML using portable Markdown math delimiters.

## [3.8.5] - 2026-12-15

### Added
- Import web pages into a new Markdown tab with File ▸ Import as Markdown ▸ From URL (Ctrl+Shift+U). Choose the main article or the full page; Ctrl+Shift+I still imports files.
- The Start Page's Import as Markdown button opens a menu with From File and From URL.

### Changed
- Start Page quick actions are cleaner: larger labels and icons, with shortcuts shown in tooltips.

### Fixed
- Help ▸ Keyboard Shortcuts now lists both Import as Markdown shortcuts.

## [3.8.4] - 2026-12-15

### Added
- Import a web page into a new Markdown tab with File ▸ Import as Markdown ▸ From URL. Choose the main content or the full page. Ctrl+Shift+I still imports a file.

## [3.8.3] - 2026-12-14

### Added
- Added a fixed Home tab that opens the Start Page and stays visible as document tabs scroll. You can hide it in Preferences under General ▸ Tabs.

## [3.8.2] - 2026-12-14

### Added
- Added a Start Page with recent files, recent folders, pinned items, and a startup preference.
- Added subtle row hover fades and improved motion across menus, popups, and workspace controls.

### Changed
- Large documents open, save and refresh the Preview faster, and the word count updates with less delay after typing.
- DOCX, EPUB, ODT, RTF, LaTeX and Plain Text exports now use the bundled Weavon converter, reducing export time and package size.
- Refined window and detached Terminal maximize/restore behavior across display scales.

### Fixed
- Fixed window geometry drifting downward after maximized launches or detached Terminal restores.
- Improved hover animation cleanup and toolbar/popup alignment.

## [3.8.1] - 2026-12-13

### Added
- Added a Start Page with recent files, recent folders, pinned items, and a startup preference.

### Changed
- Import as Markdown now uses Ctrl+Shift+I; Insert Markdown Image moves to Ctrl+Alt+I.
- Large documents open, save and refresh the Preview faster, and the word count updates with much less delay after typing.
- DOCX, EPUB, ODT, RTF, LaTeX and Plain Text exports now use the bundled Weavon converter in place of Pandoc. Exports are several times faster, and the installation is about 200 MB smaller.

### Fixed
- Word exports from the portable app and Microsoft Store package use FastMD's Word styles again; the template was missing from those packages.
- EPUB exports of unsaved documents no longer put a temporary folder path in the book's title.
- RTF exports now embed images referenced by web address.
- ODT exports keep `==highlighted==` text highlighted, and center display math that sits inside a paragraph.

## [3.8.0] - 2026-12-11

### Added
- **Import as Markdown** and **Insert Content from File** now recognize text in scanned PDF pages with Windows OCR, offline. Text pages are extracted directly and mixed PDFs keep their page order.
- **Edit > Paste as Plain Text** (`Ctrl+Shift+V`) pastes clipboard text without Smart Paste's Markdown conversion.

### Added
- **Edit > Paste as Plain Text** (`Ctrl+Shift+V`) pastes the clipboard's text exactly as it is, without Smart Paste's Markdown conversion.

## [3.7.9] - 2026-12-11

### Added
- **Import as Markdown** and **Insert Content from File** now read scanned PDF pages with the text recognition built into Windows, offline. Text pages are still extracted directly, and mixed PDFs keep their page order.

## [3.7.8] - 2026-12-10

### Changed
- Tightened the spacing between a paragraph and the list it introduces across Preview, Browser Preview, HTML, print, and PDF.

## [3.7.7] - 2026-12-06

### Added
- Added smooth editor scrolling for mouse-wheel notches, with immediate pixel-accurate scrolling for touchpads and synchronized preview scrolling.
- Added toolbar-only formatting and insertion commands to the menus and Shortcuts dialog.

### Changed
- Slimmed the main toolbar and completed the Format and Insert menus, with the table picker anchored to its toolbar button.
- The System theme now follows the Windows app mode and updates when Windows switches between light and dark.

### Fixed
- Fixed toolbar hover highlights that could remain visible after the cursor left.

## [3.7.6] - 2026-12-03

### Fixed
- Keep the Microsoft Store and portable builds separate when both are installed on the same PC: single-instance launches, recovery snapshots, and WebView2 and export browser profiles no longer cross between them.

### Changed
- The build script finds `rustup` in `%USERPROFILE%\.cargo\bin` when it is not on `PATH`, so AnyDoc tool sync works from a fresh shell.

## [3.7.5] - 2026-11-27

### Changed
- GitHub version releases now attach the Store installer and portable ZIPs for x64 and Arm64, with SmartScreen guidance for the portable build.

### Fixed
- Fixed the Command Palette placeholder showing underneath IME composition text, such as Vietnamese Telex input.
- Corrected the User Guide's bullet and numbered list shortcuts to `Ctrl+Shift+8` and `Ctrl+Shift+7`.

## [3.7.4] - 2026-11-24

### Added
- Render GitHub-style tables that interrupt paragraphs, including inside list items, while keeping lists tight.

### Changed
- Refreshed the website screenshots and third-party notices.

## [3.7.3] - 2026-11-24

### Added
- Added configurable line, paragraph, and list spacing in Preferences ▸ Typography ▸ Document Spacing.

### Fixed
- Fixed currency amounts being mistaken for inline math in Preview and exports; single-dollar math now follows Markdown flanking and block boundaries.

### Changed
- Updated the bundled Pandoc export and AnyDoc import tools.
- Refined heading typography across Preview, Browser Preview, HTML, print, and PDF, with sizes that follow the selected font size.
- Reduced Workspace startup stalls by deferring shell icon warm-up and tree construction until after the first window paint.
- Aligned checkmarks in Workspace sort and column menus for a cleaner, consistent appearance.

## [3.7.2] - 2026-11-07

### Fixed
- Fixed duplicate paste events when right-clicking in the integrated Terminal.
- Corrected the detached Terminal toolbar button order so Hide Terminal Panel follows Attach Terminal.

## [3.7.1] - 2026-11-06

### Added
- Added PDF search with match counts, previous/next navigation, and keyboard shortcuts.

### Changed
- Positioned the PDF Find bar within the viewer for a more familiar search experience.


## [3.7.0] - 2026-10-30

### Fixed
- Fixed a Source Control panel teardown crash caused by model reset callbacks reaching destroyed row-action widgets.

## [3.6.9] - 2026-10-30

### Added
- Added searchable font preferences for the editor, preview, and print/PDF output, with Vietnamese font rendering support.
- Added Settings commands that open Preferences directly on the relevant control.

### Changed
- Improved font preference persistence and preview rendering consistency.

## [3.6.8] - 2026-10-28

### Added
- Ctrl+Click Terminal links to open web URLs, local files, folders, and file locations with line and column navigation.
- Track shell working directories from OSC 7, OSC 9;9, and OSC 633 reports for relative Terminal links.

### Changed
- Terminal links now use hover underlining and require Ctrl+Click to activate.

### Fixed
- Keep Terminal link handling safe by validating targets and revealing unsupported local files in Explorer instead of launching them.


## [3.6.7] - 2026-10-28

### Changed
- Improved active-tab visibility with a softer, subtler border shadow.
- Refined dragged-tab rendering and hid the insertion marker when it overlaps the dragged tab.

## [3.6.6] - 2026-10-27

### Added
- PDF exports now include navigable bookmarks for rendered Markdown headings, including nested headings and Setext headings.

## [3.6.5] - 2026-10-26

### Added
- Added `Ctrl+4`, `Ctrl+5`, and `Ctrl+6` shortcuts to apply Markdown Heading 4, 5, and 6 formatting. Find all six heading actions in the Command Palette and Shortcuts dialog.

## [3.6.4] - 2026-10-19

### Added
- Added Terminal actions to the Command Palette, including shell profile selection, session controls, font sizing, and theme choices.

### Changed
- Improved startup responsiveness by skipping Qt's unnecessary Direct3D 9 GPU probe when creating the first window.

## [3.6.3] - 2026-10-18

### Added
- Added editor syntax highlighting for more fenced-code language tags, including `rb`, `rs`, `kt`, `tsx`, `jsx`, `lua`, `perl`, `tex`, and `diff`.

### Changed
- Updated the bundled Pandoc to 3.12.1 for EPUB, RTF, ODT, LaTeX, and plain-text export.
- Preview and exports load highlight.js only when a fenced code block has a language label.
- A Microsoft Store update that you postpone now installs when FastMD exits.
- The Workspace layout toggle tooltip now shows its F8 shortcut.

### Fixed
- Restart to Update now reopens FastMD after a Microsoft Store update instead of leaving it closed.

## [3.6.2] - 2026-10-17

### Added
- Added VS Code-style layout toggles to the title bar for the Workspace panel, Preview, and Notepad Mode, using Codicon icons that show their state.

### Changed
- Moved the Workspace toggle from the document tab row into the title bar, and removed the toolbar Preview button in favor of the new title bar toggle.
- Reduced the document tab corner radius from 10px to 8px.

## [3.6.1] - 2026-10-16

### Added
- Added a background Microsoft Store update download with progress, cancellation, and a separate restart-to-install step that preserves unsaved work and reopens FastMD afterward.
- Added clearer update progress and restart actions in the status bar and Help menu.

### Changed
- Refreshed document tabs, toolbar controls, and Workspace surfaces with consistent sizing, spacing, and rounded styling.
- Kept Workspace colors synchronized when switching themes while the app is running.

## [3.6.0] - 2026-10-15

### Added
- Added configurable headers and footers for Markdown and plain-text printing and PDF export, with presets, a live preview, and `{file}`, `{title}`, `{date}`, `{time}`, `{page}`, and `{pages}` tokens.
- Added an animated FastMD trailer and its Microsoft Store publishing assets.

### Changed
- Print, GUI PDF export, and command-line PDF export now share matching page header and footer settings.

## [3.5.9] - 2026-10-12

### Fixed
- Prevented toolbar and menu glyphs from clipping at common Windows display scales, including the Highlight and Format menu icons.
- Made the Workspace Outline persistence test compare rendered icons and locate Qt's offscreen platform plugin when available.

## [3.5.8] - 2026-10-10

### Added
- Added Search in Files seeding from a single-line editor selection.
- Added whole-marker Backspace/Delete behavior for standalone Page Breaks.

### Changed
- Support ChatGPT-copied braced math subscripts in doubled-backslash bracket equations while preserving literal TeX and code examples.
- Move Page Break insertion to the caret, splitting the current line there.
- Swap the Save As and Save All shortcuts: Save As is Ctrl+Alt+S and Save All is Ctrl+Shift+S.

## [3.5.7] - 2026-10-09

### Fixed
- Fixed Markdown-escaped `\\[...\\]` and `\\(...\\)` math delimiters so equations render correctly without leaking internal placeholders into Preview or exports.
- Preserved literal backslashes and source-line mapping while handling math delimiters across Markdown structures, with expanded incremental-render coverage.

## [3.5.6] - 2026-10-07

### Changed
- Improved Alt+mouse column selection editing: typing, paste, Tab, Backspace, and Delete keep the column caret active across all selected lines for repeated edits.
- Preserved visual alignment across tabs and lines shorter than the caret column, and grouped each multi-line edit into one undo step.

### Fixed
- Kept column carets blinking together and prevented repeated edits from collapsing to a single caret.

## [3.5.5] - 2026-10-05

### Fixed
- Kept standalone Page Break markers isolated as Markdown blocks even when placed directly beside headings, lists, quotes, tables, fences, or paragraphs, while preserving preview source mapping.
- Corrected soft-break regression assertions and added native/browser coverage for mapped preview output, line shifts, and incremental updates.

## [3.5.4] - 2026-10-03

### Changed
- Improved editor responsiveness when opening large Markdown files by avoiding duplicate initial highlighting and processing large-document highlighting in time slices.
- Improved live Preview updates for large documents: line shifts retain matching rendered blocks, only changed blocks are sent to the browser, and interrupted decoration work continues on the next render.

## [3.5.3] - 2026-10-03

### Added
- Added command-line PDF export with `fastmd <input.md> -o <output.pdf> [--force]`, including clear exit codes and support for document-relative resources.

### Changed
- Made the `fastmd` command wait for command-line PDF exports and return their exit status, while normal app launches remain graphical.
- Improved PDF export reliability for read-only source files and temporary render storage.
- Preserved Workspace search state when switching panel modes.

### Fixed
- Fixed terminal Escape handling under ConPTY so Escape reaches console applications as a key event.
- Fixed Workspace Outline splitter restoration after hidden startup.

## [3.5.2] - 2026-10-01

### Added
- Added line-number gutter selection: click to place the caret, double-click to select a logical line, and drag to select multiple lines, including autoscroll beyond the visible editor.

### Changed
- Refreshed the Light and Dark themes with coordinated canvas and card surfaces across the editor, Preview, tabs, Workspace, Terminal, and dialogs.
- Updated tab styling, active-tab connection to the editor card, panel spacing, and splitter grips for a more consistent layout.
- Aligned Workspace search and Git input surfaces with the active theme.

### Fixed
- Bounded gutter drag selection at the end of the final line's text.

## [3.5.1] - 2026-10-01

### Added
- Added **Search in Files** to the Workspace panel, with case-sensitive, whole-word, and regular-expression options, grouped results, match previews, and navigation to source. Open documents are searched from their current editor buffers.
- Added **Replace in Files** for replacing one match, a file's matches, or matches across the workspace, with replacement previews and optional Preserve Case behavior.

### Changed
- Refined Workspace search and replace controls, result presentation, and keyboard shortcut behavior, including `Ctrl+Shift+F` for Search in Files and `Ctrl+Shift+H` for Replace in Files.
- Improved command-palette search alignment and clear controls, and made Explorer and Terminal actions respect their UI scope.

### Fixed
- Preserved the Workspace Outline splitter size across hidden startup restoration.
- Corrected search and replace behavior for current document contents, text encodings, line endings, and stale search results.

## [3.5.0] - 2026-09-28

### Added
- Added **Search in Files**: a third Workspace panel mode (`Ctrl+Shift+F`, or the magnifier in the Workspace header) with Match Case, Whole Word and Regular Expression, results grouped by file with highlighted previews, and click-to-jump. Open documents are searched from their unsaved editor buffers.
- Added **Replace in Files** (`Ctrl+Shift+H`) to replace one result, every result in a file, or every result in the workspace. Open documents are edited in place as a single undo step; other files are rewritten with their own encoding and line endings, and replacing across several files asks first.

### Changed
- The Workspace header now shows the folder name instead of the full path; the full path is in its tooltip.
- `Ctrl+Shift+H` now opens Replace in Files. **Export HTML** no longer has a keyboard shortcut and remains in the File menu and the Command Palette.

### Fixed
- Fixed stale pointing-hand cursors across native Qt windows after the first WebView2 host is created.

## [3.4.9] - 2026-09-26

### Added
- Added direct keyboard mnemonics to action dialogs, with visible underlines and sensible fallbacks for translated button labels.

### Changed
- Synchronized sidebar View actions when entering or leaving Notepad Mode.
- Matched Terminal dialog themes to the owning docked or detached surface, while keeping detached window chrome aligned with the app theme.

### Fixed
- Show a warning when FastMD cannot open the current folder in an external terminal.

## [3.4.8] - 2026-09-24

### Fixed
- Fixed the custom title bar Close button hit area along the native window's right edge, including fractional-DPI rounding.
- Restored the native top-right resize corner for normal windows while keeping the Close button accessible at the window edge.

## [3.4.7] - 2026-09-23

### Changed
- Changed the default shortcuts for inserting bullet and numbered lists to `Ctrl+Shift+8` and `Ctrl+Shift+7`.

### Fixed
- Fixed page-break markers appearing as raw HTML in the in-app Preview when Markdown rendering changes harmless whitespace or attribute formatting.

## [3.4.6] - 2026-09-22

### Added
- Added a compact custom title bar that keeps FastMD's existing menus in place while preserving native Windows resizing, snapping, system-menu, and caption behavior.
- Added Source Control history parsing improvements, including multi-file commit rows and natural file-type sorting.
- Added automated coverage for the custom window chrome, shortcut context behavior, menu visibility, Git parsing, and Markdown compatibility.

### Changed
- Refined title-bar icon and caption-button alignment, glyph rendering, document context display, active/inactive states, and DPI behavior.
- Kept Refresh, Workspace search, and editing shortcuts discoverable and context-aware without exposing transient actions in the View menu; fixed background Workspace panels swallowing editor clipboard and delete keys.

### Fixed
- Fixed KaTeX parsing after fenced code blocks.
- Fixed Source Control multi-file row actions and related history/file interactions.

## [3.4.5] - 2026-09-20

### Added
- Added Workspace duplication for files and folders, with shared collision handling and asynchronous copy behavior.
- Added the `--notepad` command-line option to start directly in Notepad Mode, and documented supported launch arguments.
- Centralized default keyboard shortcut definitions across commands and native/WebView2 surfaces.

### Changed
- Improved Workspace paste targeting and refined the Terminal pane frame, corners, scrollback, and typography.
- Adjusted Workspace Outline indentation and heading toolbar icon alignment.

## [3.4.4] - 2026-09-18

### Added
- Added a collapsible Workspace Outline section that follows the active Markdown document and jumps to headings.
- Added inline Terminal session renaming with F2 or double-click, plus Shift+F1 Workspace file-search access from native and WebView2 focus surfaces.

### Changed
- Open Folder's split arrow now opens recent folders directly, with aligned Workspace search-result metrics and improved narrow-panel behavior.
- Unified Terminal, Workspace Outline, and Source Control Graph header heights and splitter geometry for consistent resizing and borders.

### Fixed
- Fixed long Workspace root paths from increasing the panel's minimum width.
- Refined Close All Terminals confirmation so single-session closes are immediate while multi-session closes retain the opt-out confirmation.
- Fixed inline Terminal rename text clipping and sidebar item cursors outside text-selection interactions.

## [3.4.3] - 2026-09-18

### Added
- Added inline Terminal session renaming with F2 or double-click, including commit and cancel behavior without changing the underlying process.
- Added Shift+F1 to reveal and focus Workspace file search from both native and WebView2 focus surfaces.

### Changed
- Open Folder's split arrow now opens the existing recent-folders menu directly.
- Aligned Workspace search-result row icons and padding with the main Workspace tree.

### Fixed
- Prevented long Workspace root paths from increasing the panel's minimum width.
- Refined Close All Terminals confirmation so a single session closes without a prompt while multi-session closes retain the opt-out preference.
- Fixed inline Terminal session rename text clipping in compact rows.

## [3.4.2] - 2026-09-18

### Fixed
- Fixed the Terminal's default cursor appearing as an I-beam outside text-selection interactions.
- Preserved the user's docked editor/Terminal split ratio when resizing, maximizing, restoring, or reattaching the Terminal.

## [3.4.1] - 2026-09-18

### Added
- Added a separate Terminal **Hide** action so hiding the panel leaves running sessions intact.
- Added a **Close All Terminals** action with an opt-out confirmation preference, including safe cancellation of pending startup sessions.

### Changed
- Improved Store rating prompt reliability by preventing duplicate requests, delaying startup prompts, and limiting repeated postponements.
- Reduced the minimum window size to keep FastMD usable on narrower screens, including the Command Palette width.

### Fixed
- Tuned the active editor-line highlight for light and dark themes.
- Restored the tab-bar bottom border beneath the New Tab button.

## [3.4.0] - 2026-09-16

### Added
- Added a native, multi-session integrated Terminal powered by Windows ConPTY and xterm.js, with profile selection, per-terminal themes, font-size controls, and direct “Open Folder in Terminal” actions.
- Added a detachable Terminal window with attach/detach, minimize, maximize, resize, session-list close controls, and Command Palette actions.
- Added Markdown text highlighting (`==text==`) across the editor, preview, and supported exports.
- Added an optional export-completion dialog preference.

### Changed
- Terminal sessions now open detached by default and restore lazily after first paint, preserving startup responsiveness.
- Improved startup performance by warming font services off the UI thread, avoiding unnecessary preview native-window creation, and using the editor’s primary font family.

### Fixed
- Improved Terminal reliability for shell exits, failed launches, control-sequence handling, focus, scrolling, detached-window behavior, and saved visibility/layout preferences.

## [3.3.3] - 2026-09-06

### Added
- Added scoped F5 refresh commands for the Preview and Source Control panel, with discoverable Refresh context-menu entries.
- Added persisted Changes-list sorting by name, path, or status.
- Added per-tab Word Wrap support to read-only Source Control diff documents.

### Fixed
- Fixed background tabs showing stale Preview content after an external file reload.

## [3.3.2] - 2026-09-03

### Fixed
- Added an **All Supported Files** filter to the Open dialog and made it the default, so Markdown, text, PDF, HTML, and supported image files are visible together.
- Fixed opening a file from Open, Recent Files, drag-and-drop, navigation, Workspace, or Source Control from silently changing the Workspace root.
- Fixed long Markdown tables being pushed to a new page during PDF export and printing; tables now split across pages with repeated headers and safer row boundaries.
- Improved Source Control selected-row status colors and compacted file-action icons for clearer, more consistent contrast.

## [3.3.1] - 2026-09-01

### Fixed
- Fixed the **Edit with FastMD** Explorer command being hidden when right-clicking empty space in a folder. The command now resolves the browsed folder through Explorer's folder view site when no item is selected.

## [3.3.0] - 2026-09-01

### Added
- Added native Windows on Arm (Arm64) builds and Microsoft Store packaging, with architecture-specific AnyDoc wrappers and package dependency validation.
- Added an editable Welcome document for first launch and an automatic What's New tab after updates.

### Fixed
- Source Control now refreshes after successful saves inside the active repository, while remaining quiet for paths outside it.
- Improved dark-theme consistency for the title bar, Split Lines dialog, status-bar separators, and Source Control selections.

### Changed
- Refined startup-tab handling so Welcome and What's New flows do not interfere with explicit file opens.
- Release builds now stage and validate native dependencies separately for x64 and Arm64.

## [3.2.0] - 2026-08-31

### Added
- **Source Control:** Added a lazy Workspace Source Control mode with staged and unstaged changes, read-only diff documents, commit history with graph lanes, branch switching, stash and remote management, and cancellable fetch, pull, and push operations.
- **Spell Check:** Added native spell checking for Markdown and plain text documents, backed by the spelling languages installed in Windows. Off by default, with a Preferences section, an Edit > Spell Check submenu, a clickable status-bar indicator, right-click suggestions with Ignore and Add to Dictionary, and Command Palette commands.
- **Fix All Misspellings:** Added a document-wide review dialog that groups repeated misspellings, lets each one be re-targeted or excluded, and applies every accepted correction as a single undoable edit.
- **Editor Line Operations:** Added standalone Markdown numbering, join/split lines, sorting, reversing, duplicate removal, whitespace cleanup, custom split delimiters, and Insert > Content from File.

### Fixed
- **Async Lifecycle Safety:** Hardened asynchronous export, save, Git, workspace, and file-change operations against stale results, cancellation, tab closure, and shutdown races.
- **Spell Check Persistence:** The spell check On/Off choice and selected language now survive a restart. They (and the View > Status Bar toggle) were written to settings but not included in the startup snapshot, so every launch read the default and wrote it back.
- **Status Bar Height:** Restored the compact status bar (40px back to 28px). The toolbar's `min-height` style rule was also reaching the clickable language, line-ending, encoding, and spell indicators, making them taller than the text segments beside them and inflating the whole bar.

### Changed
- **Bundled Tools:** Updated the bundled Pandoc and AnyDoc tools.
- **Spell Check Settings:** Opening spell check settings now lands directly on the Editor page of Preferences.
- **Spell Check Menu:** Renamed `Ignore` to `Ignore Word` and made the first (best) suggestion bold.
- **Fix All Misspellings:** Enlarged the dialog by ~20%, raised the description, header and row text by 1px, gave the suggestion dropdowns a 32px height with 8px of vertical spacing between rows so adjacent ones no longer touch, and switched the suggestion dropdown to FastMD's standard combo box styling in both light and dark themes.

## [3.1.2] - 2026-08-23

### Added
- **Unsaved Changes Shortcuts:** Added direct `S`, `D`, and `C` keyboard shortcuts for Save, Discard, and Cancel, with visible mnemonic underlines.

### Changed
- **Status Bar Popups:** Fixed language, line-ending, and encoding menus so dismissing a popup by clicking its status-bar button does not immediately reopen it.
- **Format Menu:** Moved Auto Format Document into the dedicated Format menu while preserving its shortcut and shared action behavior.

## [3.1.1] - 2026-08-21

### Added
- **Notepad Mode:** Added an editor-only layout with F12, Command Palette support, shortcut-dialog visibility, and persistence across launches.
- **Export Progress:** Added simulated percentage feedback in the status bar while exports run, reaching 100% only when the export completes.

### Changed
- **View Menu:** Reorganized related layout and view commands, and removed Mind Map and Reading Mode buttons from the main toolbar while retaining their menu, shortcut, and palette access.
- **Mode Behavior:** Reading Mode and Notepad Mode now coordinate their layout overrides and preserve the user's underlying Workspace, Preview, and splitter preferences.

## [3.1.0] - 2026-08-19

### Added
- **Markdown Alignment:** Added left, center, right, and justified alignment commands through the new Format menu and toolbar controls.
- **Store Rating Prompt:** Added an eligibility-gated Microsoft Store rating prompt for packaged installations.

### Changed
- **Preview Responsiveness:** Rendered changed preview blocks immediately before asynchronously loading and applying highlight.js, KaTeX, and Mermaid decorations.
- **Export Performance:** Made document exports asynchronous, isolated export work on dedicated thread pools, and added persistent warmed browser infrastructure.
- **PDF Export:** Routed PDF rendering through FastMD's native WebView2 preview pipeline for visual parity with live preview, with a browser fallback.
- **Image Resources:** Improved handling of absolute and relative local images in browser preview, printing, and exports.
- **Auto Save:** Expanded the available automatic-save delay options.

### Fixed
- Improved export shutdown and recovery behavior, including bounded waits and handling for crashed persistent browser profiles.
- Improved workspace search and update-flow reliability, and added compatibility and PDF metadata regression coverage.

## [3.0.6] - 2026-08-13

### Added
**Command Palette Conversions:** Added searchable commands for 
- Converting document line endings to Windows (CRLF), Unix (LF), or Mac (CR)
- converting text encoding to UTF-8, UTF-8 with BOM, UTF-16 LE, or UTF-16 BE, Clear Recent Files / Folders
- Insert Matrix
- Browse Image
- Indent / Unindent Selection
- Copy File Path

### Fixed
- **Editor Alignment:** Removed the extra code-fence inset and aligned the line-number gutter and fenced-code background with the editor text.

## [3.0.5] - 2026-08-13

### Added
- **Insert Reference Links:** Added numbered Markdown reference-link insertion with validation, source-safe rendering, and editor guidance.
- **Preview in Browser:** Added a File-menu and toolbar action for opening the current preview in the default browser.
- **Preview Link Destinations:** Added native status-bar feedback for hovered preview links.

### Changed
- **Insert Menu:** Promoted Insert to a top-level menu and reorganized code, links, footnotes, callouts, date/time, and table-of-contents commands into clearer groups.
- **Toolbar Overflow:** Preserved shortcut labels for toolbar actions in the overflow menu and refined code/link insertion actions.

## [3.0.4] - 2026-08-12

### Added
- **Reading Mode:** Added a distraction-free preview layout with F11, a toolbar action, Command Palette support, and in-preview find for rendered Markdown.
- **Bundled User Guide:** Added Help > User Guide, an offline read-only guide that opens directly in Reading Mode.
- **Mind Map Toolbar Action:** Added the Mind Map action back to the main toolbar.

### Changed
- **Reading Mode Activation:** New tabs opened while Reading Mode is active now start directly in the preview without a split-layout flash.
- **Command Palette:** Removed the redundant View-menu entry while retaining the F1 shortcut and palette functionality.
- **Toolbar Feedback:** Restored hover feedback for checked toolbar buttons.

## [3.0.3] - 2026-08-12

### Added
- **User Guide:** Added Help > User Guide, which opens a bundled, offline, read-only Markdown guide in a new tab, in Reading Mode, without changing Reading Mode or panel preferences for other tabs.
- **GitHub Callouts:** Added Note, Tip, Important, Warning, and Caution insertion commands under Insert, with selectable templates, selected-text conversion, toolbar/menu actions, and Command Palette entries.
- **Horizontal Rule Toolbar Command:** Added a toolbar action for inserting Markdown horizontal rules with blank-line separation that avoids Setext heading parsing.

### Fixed
- **Preview Source Mapping:** Preserved source-line provenance through table-of-contents expansion, math and footnote processing, definition lists, callouts, Mermaid, and fenced-code highlighting so Preview and Go to Source navigate to the correct Markdown lines.
- **Callout Rendering:** Restored live preview rendering for GitHub callouts when source mapping spans surround their markers.

## [3.0.2] - 2026-08-11

### Added
- **Document Format Indicators:** Added per-document line-ending and text-encoding indicators to the status bar, with menus for changing the format used on save.

### Changed
- **Page Break Shortcut:** Ctrl+Enter now works with both the main Enter key and the numeric keypad Enter key.
- **Update Safety:** Updates now detect unsaved documents, offer Save All or Cancel, use the normal Save As flow for untitled documents, and stop installation when saving is cancelled or fails.
- **About Dialog:** Adjusted spacing and margins for a more balanced layout.

## [3.0.1] - 2026-08-10

### Added
- **Go To Outline:** Added a hierarchical Outline tab for searching and navigating document headings.
- **Shared Heading Model:** Unified heading detection and filtering between Go To and the preview outline.

### Changed
- **Outline Navigation:** Added cursor-aware heading selection and keyboard navigation for the Outline tab.
- **Go To Line Dialog:** Improved input-field sizing and alignment across Windows display scales.

## [3.0.0] - 2026-08-10

### Added
- **Workspace Shortcuts:** Added F8 to toggle the Workspace panel and listed it in the Keyboard Shortcuts dialog.
- **Workspace Toolbar Actions:** Added toolbar buttons to reveal the current file in Explorer and open its folder in Terminal, using the Workspace root for unsaved documents.

### Fixed
- **Save and Undo Reliability:** Saving and Auto Save now preserve the editor's exact text and undo/redo history instead of normalizing and replacing the Markdown buffer.

## [2.9.9] - 2026-08-09

### Fixed
- **Preview Source Navigation:** Double-clicking text in a multi-line paragraph, list item, or heading now flashes the exact Markdown source line instead of the block's first line.

## [2.9.8] - 2026-08-06

### Added
- **Import as Markdown:** Import Office, OpenDocument, RTF, EPUB, CSV, text-based PDF, and other supported documents through the bundled native AnyDoc converter.
- **Import Image Handling:** Imported embedded images are preserved as alt text, with a status message when image assets are omitted.

### Changed
- **Import Workflow:** Imported Markdown is saved beside the source with collision-safe naming and opened as a normal document without a Save As step.
- **Bundled Tools:** Centralized Pandoc and AnyDoc version and integrity management for repeatable packaging and release builds.
- **Editor and Menus:** Improved folder-operation and editing shortcuts, added Ctrl+numpad-plus zoom support, removed unintended Markdown editor top margin, and reordered Import as Markdown above Export in the File menu.

## [2.9.7] - 2026-08-06

### Added
- **Tab Bar New Tab Control:** Added a theme-aware trailing “+” button and an empty-area context menu for creating or reopening tabs.
- **Full Closed-Tab Restoration:** Reopen Closed Tab now restores tab position, cursor and scroll state, language selection, preview state, and unsaved untitled documents, while avoiding duplicate open files.

### Changed
- **New Tab Shortcuts:** Added Ctrl+T as an alternate shortcut for New and included all supported New shortcuts in the Keyboard Shortcuts dialog.

## [2.9.6] - 2026-08-05

### Fixed
- **Command Palette Shortcut:** Restored the F1 shortcut in the main menu and preview so it consistently opens the command palette.
- **Markdown Preview:** Unlabelled fenced code blocks now remain plain code instead of being auto-detected and shown with a false language badge.
- **Store Update Dialog:** Fixed overlapping text by reserving the full wrapped height for installation guidance.

## [2.9.5] - 2026-08-05

### Added
- **Mind Maps:** Added an offline Markmap-powered mind-map presentation for Markdown, with source navigation, fit-to-window, cursor-centered wheel zoom, and interactive standalone HTML export.
- **Mind Map Exports:** Added source-based SVG, PDF, and DOCX export paths with deterministic headless rendering, KaTeX support, relative-image handling, and cropped DOCX raster output.
- **SVG Viewer:** Added a read-only WebView2 viewer for SVG files, including native zoom, printing, copying, and external-navigation handling.

### Changed
- **Preview and Export Reliability:** Preserved mind-map state across edits, fixed source mapping for headings, lists, tables, code, CRLF, and front matter, and made Pandoc report failed conversions and missing resources.
- **Interaction and UI:** Added a Fit Mind Map command, stabilized wheel zoom behavior, reorganized View menu actions, and fixed initial Workspace header icons.

## [2.9.0] - 2026-08-04

### Changed
- **Startup Performance:** Deferred Workspace construction and other optional startup work until after first paint, avoided unnecessary syntax setup for blank tabs, and coalesced settings maintenance.
- **Editor Performance:** Limited fenced-code painting to visible blocks and removed redundant whole-document scans and scroll-sync updates during editing.
- **Preview Performance:** Reused rendered preview state, reduced repeated feature and math scans, and safely discarded stale asynchronous conversions while keeping preview results current.
- **Workspace Performance:** Moved filesystem probing off the UI thread and cached extension/filter data used during tree filtering.
- **Packaging:** Reduced the deployed footprint by excluding unused Qt graphics and compiler runtime DLLs.

### Fixed
- Preserved preview correctness across tab switches and theme changes, prevented recursive highlighter construction, flushed pending splitter settings when closing, and removed transient math-decoration state.

## [2.8.6] - 2026-08-04

### Added
- **Release Notes:** Added a Help > Release Notes dialog backed by the project changelog, with the current release history embedded in the application.
- **Command Palette Shortcut:** Added the Command Palette shortcut to the Keyboard Shortcuts dialog.

### Changed
- **Markdown Formatting:** Auto Format Document now repairs numbering in ordered lists while preserving the list's starting number, indentation, delimiter style, and separate list runs.
- **Workspace Defaults:** New installations now show the Workspace panel by default and sort its entries by file type; existing saved preferences remain unchanged.
- **Update Experience:** Store updates now explain the possible application shutdown, verify the Store operation's completion state, and offer Restart Now/Later when FastMD remains open.
- **Terminology and Dialog Polish:** Renamed Document Summary to Document Statistics and fixed uneven Keyboard Shortcuts row spacing.

## [2.8.5] - 2026-08-03

### Changed
- **Auto Format Document — Table Prettifier:** Auto Format Document/Selection now aligns Markdown tables, padding every cell so column separators line up vertically. Alignment markers (`---`, `:---`, `---:`, `:---:`), tables with or without leading/trailing pipes, escaped pipes (`\|`), pipes inside inline code, and wide/combining Unicode are all handled; content is never changed beyond surrounding whitespace.
- **Large-document Preview Performance:** Large Markdown documents now refresh asynchronously, with incremental preview updates and targeted syntax/math/diagram decoration so typing remains responsive.
- **Command Palette:** Added a lazy VS Code-style command palette opened with F1 or the toolbar launcher, including fuzzy search, aliases, matched-text highlighting, and automatic menu/toolbar command discovery.
- **Workspace and Toolbar Polish:** Increased the Workspace panel width with a double-click reset, improved rename selection behavior, refined toolbar overflow and the Insert Image menu, and clarified the Show All filter tooltip.

### Fixed
- Fixed false external-change conflicts caused by asset drops.
- Fixed automatic restart after resetting application settings and restored print page-size/margin settings correctly.
- Open as Source is now offered only when a file would not already open as editable source, avoiding redundant actions for Markdown, text, and code files.

## [2.8.4] - 2026-08-02

### Added
- **YAML Front Matter & Export Metadata:** Exporting to PDF or HTML now parses leading YAML front matter (`title`, `author`, `description`, `keywords`), embedding metadata into HTML `<head>` meta tags and native PDF Document Properties while stripping the raw front-matter block from the document body in preview and exports.
- **Workspace Navigation:** Added Enter key support in the Workspace tree panel to expand/collapse folders or open files (matching double-click behavior).

### Changed
- **File Explorer Parity:** Enhanced "Reveal in File Explorer" to scroll target files into view in Windows File Explorer and removed the redundant "Open Containing Folder" context menu entry.
- **External Change Detection:** Improved file-change watching by monitoring parent directories so external file replacements (such as atomic temp-file rename operations from external tools and AI agents) cleanly trigger automatic tab reloads.
- **Updater & Installation UX:** Refined update installation progress bar visibility and suppressed unnecessary Microsoft Store popups during update installation.

## [2.8.3] - 2026-08-02

### Added
- **Context-Menu Command Bar:** Added a Notepad-style command strip to Editor and Workspace context menus with quick Cut, Copy, Paste, Select All, and Delete actions.

### Changed
- **Menu Interactions:** Added smooth fade-and-slide opening animations and eased hover transitions across context menus throughout the app.
- **Startup Experience:** Removed the post-update startup dialog; manual update checking remains available.

### Fixed
- Fixed the Auto Format Document keyboard shortcut

## [2.8.2] - 2026-08-01

### Added
- **Markdown Insert Commands:** Added an Insert menu for date/time, footnotes, horizontal rules, and page breaks, plus toolbar actions and shortcuts for subscript and superscript; Page Break now shares one action between the menu and toolbar. Insertion commands are disabled in code/plain-text documents.
- **Image Viewer Toolbar:** Added a floating, auto-hiding image-viewer toolbar with Zoom Out/In, zoom percentage, Fit to Window, Actual Size (1:1), Rotate 90° Right, and a leftmost Copy Image action. Rotation is view-only.
- **Safer File Renaming:** Renaming a Workspace item to a name that already exists now prompts for conflict resolution instead of failing silently or overwriting.

### Changed
- **Preview Panel Layout:** Moved the in-page Outline button from bottom-right to top-right of the preview, and anchored the native Find/Replace overlay to the editor pane so it no longer competes with the Outline button or floats over the preview.
- **Scrollbars:** Thickened the Editor and Preview scrollbars by 2px and rounded the Workspace panel's scrollbar thumbs to match.
- **File Change Detection:** Reduced the external file-change debounce from 400ms to 100ms for faster reload/conflict detection.
- **Preview Panel Context Menu:** Right-aligned the keyboard shortcut column in the Preview panel's right-click context menu.

### Fixed
- Fixed the Find/Replace overlay not repositioning when toggling the Preview panel's splitter.
- Fixed named footnote ID validation to avoid duplicate definitions, and prevented timestamp values from being misread as emoji shortcodes.

## [2.8.0] - 2026-07-31

### Added
- **Explorer Integration:** Added the packaged “Edit with FastMD” Windows context-menu command for files, folders, and unsupported file types, with raw-source opening for command-line and shell activations.
- **Editor Productivity:** Added document statistics, per-document language selection, broader source-file associations, Find/Replace result flashing, and session-only per-window Back/Forward navigation history.
- **Preview and Export:** Added consistent preview/export rendering, fenced-code language badges, and editor-to-preview navigation with source highlighting.
- **Workspace and Tabs:** Added safer cross-window tab dragging, duplicate-path handling, project-asset image pasting, and improved Workspace file operations and filtering.

### Changed
- **Startup and Runtime Performance:** Reduced startup settings work, narrowed the application event filter, reused settings snapshots, pre-warmed syntax highlighting and WebView2 at idle, rendered notation icons on demand, and removed stale deployed syntax definitions.
- **Editing and File Handling:** Added language-aware saving and source highlighting, preserved preview state across refreshes and image updates, and improved context menus and menu transitions.
- **Preview and Printing:** Unified the live preview, browser preview, HTML export, PDF export, and printing shell; corrected Page Setup margins for Mermaid documents and preserved preview scroll state.
- **Windows Packaging:** Expanded the MSIX shell command registration and kept the Qt-free shell extension isolated to the MSIX package.

### Fixed
- Fixed dragged-tab source-window closure crashes and duplicate-path transfer edge cases.
- Fixed Workspace Show All fallback persistence, workspace toggle hover sizing, notation icon aspect-ratio distortion, and toolbar/outline/menu flicker.
- Fixed print/PDF page size and margin handling for Mermaid documents.

## [2.7.0] - 2026-07-29

### Added
- **Math & Chemistry Toolbars:** Added dedicated symbol toolbars with searchable, categorized popups for formulas, matrices, calculus, functions, accents, chemistry notation, reaction arrows, and physical states.
- **Visible Soft Breaks:** Added a preference to render single-line Markdown breaks visibly and apply the setting consistently to preview, printing, and exports.
- **Toolbar Customization:** Added native context menus for toolbar visibility and overflow controls, with wrapping layouts for the Math and Chemistry toolbars.
- **Character Count:** Added total character count to the status bar.

### Changed
- **Math Rendering Performance:** Replaced repeated live icon rendering with baked PNG assets and improved popup sizing, hover transitions, and cross-toolbar navigation.
- **Startup Performance:** Deferred optional toolbar, preview, workspace, recovery, and session work; restored tabs incrementally and moved session file loading off the UI thread.
- **Math Insertion:** Improved selection wrapping, math-region detection, list Enter behavior, and notation insertion consistency.
- **Update Experience:** Refined the Microsoft Store update dialog and toolbar overflow spacing.

### Fixed
- Fixed duplicate windows during single-instance file forwarding.
- Fixed WebView2 initialization for read-only viewers and Matrix previews.
- Fixed stale or duplicated toolbar hover highlights and popup dismissal behavior.
- Fixed live theme refresh for Matrix dialog controls and the incorrect Enter behavior inside Markdown lists.
- Fixed math delimiter scanning for unclosed dollar delimiters and dollar signs inside backtick code spans.

## [2.6.3] - 2026-07-25

### Added
- **Go to Source:** Added a Preview context-menu action that navigates selected mapped content to its source line in the editor.
- **Line Movement:** Added VS Code-style Alt+Up/Alt+Down commands for moving current or selected lines while preserving selection and undo behavior.

### Changed
- **Edit Menu Organization:** Grouped line editing commands into a dedicated Line submenu and listed the new movement shortcuts in Keyboard Shortcuts.
- **Workspace Rename Editing:** Preserved standard copy, cut, paste, select-all, and undo shortcuts while renaming Workspace items.

### Fixed
- **Footnote Preview:** Preserved paragraph text surrounding inline footnote references.

## [2.6.2] - 2026-07-24

### Added
- **All-Languages Preview Highlighting:** Expanded the bundled highlight.js build to support 192 programming languages in the live WebView2 preview.
- **Chemical Formula Rendering:** Added KaTeX mhchem support for chemical formulas and equations in the live preview, portable HTML, and browser/PDF exports.

### Fixed
- **Window Activation State:** Fixed single-instance file activation so an already-running window is restored only when minimized, preserving its existing state otherwise.

## [2.6.1] - 2026-07-24

### Fixed
- **MSIX/Store Markdown Highlighting:** Bundled the KSyntaxHighlighting definitions and themes with portable and MSIX distributions, restoring Markdown and fenced-code syntax highlighting after installation.

## [2.6.0] - 2026-07-23

### Added
- **KSyntaxHighlighting Integration:** Migrated editor syntax highlighting to KDE Frameworks `KSyntaxHighlighting` library. Includes bundled language definitions and light/dark Markdown themes for real language-aware syntax highlighting inside fenced code blocks.
- **Generic Source File Editing:** Added language-aware highlighting and editable UTF-8 fallback handling for supported source/text files, with automatic source-highlighter switching in plain-text mode.
- **Home Folder Workspace Feature:** Introduced a dedicated Home Folder feature for the Workspace panel with a toolbar action button, configurable Home Folder path in Preferences, and smooth navigation.
- **Workspace Explorer Columns & Natural Sorting:** Added persistent Workspace metadata columns (File Type, Date Modified, Size) with localized human-readable formatting, Explorer-style natural sorting with folders kept first, and toolbar/header sort controls.
- **Per-Workspace Filtering:** Persisted the Workspace “Show All” setting independently for each normalized workspace root, while retaining the global fallback for new workspaces and drive-list mode.
- **Preview HTML Refresh Flag & Optimization:** Optimized WebView2 preview HTML update logic by introducing a refresh flag to prevent redundant full-body updates when switching tabs or re-rendering unmodified documents.
- **Apache 2.0 Material Icons Licensing:** Added official Apache 2.0 license declaration for Material Icons in the Open Source Licenses dialog.

### Changed
- **Workspace Navigation & Casing:** Preserved case-sensitivity in Workspace root folder display to match Windows Explorer naming while maintaining case-insensitive path lookup.
- **Toolbar & Action Layout:** Reorganized Open Folder actions, manage separator visibility dynamically, updated icon styles for inline workspace open actions, and updated UI terminology from "Text" to "Code/Text".
- **Editor Zoom Synchronization:** Synchronized editor zoom changes across open editable tabs and routed source/preview zoom commands through the active window.

### Fixed
- **Editor Dirty State Transition:** Fixed a false dirty-state transition bug in `src/MarkdownEditor.cpp` during syntax highlighting initialization.

### Refactored
- **Deferred KSyntaxHighlighting Initialization:** Deferred syntax highlighter setup for new empty Markdown editor instances to optimize tab creation performance.

## [2.5.2] - 2026-07-23

### Added
- **Native Read-Only PDF Viewer:** Introduced `EditorMode::Pdf` to open `.pdf` files directly in FastMD as read-only tabs using the embedded Edge WebView2 PDF engine. Includes session restoration, external file-change watching, native PDF printing via `ShowPrintUI`, and an `openPdfExternally` preference setting in Preferences and context menus.
- **Native Read-Only HTML Viewer:** Introduced `EditorMode::Html` to open `.html` and `.htm` files directly in FastMD rendered via Edge WebView2.
- **HTML Viewer Controls & Context Menu:** Added custom context menu for HTML viewer tabs supporting Zoom In (`Ctrl+=`), Zoom Out (`Ctrl+-`), Reset Zoom (`Ctrl+0`), Print (`Ctrl+P`), Copy (`Ctrl+C`), and Select All (`Ctrl+A`).
- **Workspace "Open as Text" Option:** Added context menu action in the Workspace panel to force-open HTML files in raw text editor mode when editing HTML source code.
- **External Viewer & Browser Preferences:** Added `openPdfExternally` and `openHtmlExternally` options in General Preferences to choose between opening PDF/HTML files in native FastMD tabs or sending them to default system apps/browsers.
- **WebView2 Dark Theme Synchronization:** Propagated application light/dark theme to the WebView2 profile's `PreferredColorScheme`, allowing Edge's native PDF viewer to follow app theme colors.

### Changed
- **Export Auto-Open in FastMD:** Connected PDF and HTML export completion actions to reopen exported PDF and HTML files directly in FastMD's native read-only viewer tabs.

### Refactored
- **Tab Context Menu Styling:** Streamlined tab context menu actions by removing `IconHelper` icon rendering for a cleaner, native UI appearance.

## [2.5.1] - 2026-07-22

### Added
- **Recycle Bin Deletion & Del Key Support:** Workspace panel file/folder deletions now move items to the OS Recycle Bin (`moveToTrash`) instead of permanently deleting them. Added support for pressing the `Delete` key on items in the Workspace tree.
- **New Plain Text File Action:** Added "New Plain Text File" creation option (`Untitled.txt`) to the Workspace toolbar dropdown menu and Workspace panel context menu.
- **Global Reveal Shortcut & Menu Actions:** Added global `Shift+Alt+R` shortcut ("Reveal in Explorer") across both the editor and Workspace tree selection. Added "Open Folder in Terminal" and "Copy Path" options to the Workspace context menu.

### Changed
- **Non-Intrusive External File Change Handling:** Implemented VS Code-style external file change handling:
  - Clean tabs reload silently on external changes while preserving cursor, selection, and scroll position.
  - Edits with identical disk content (metadata-only changes or identical tool rewrites) are ignored without prompts or refreshes.
  - Dirty tabs flag external conflict warnings, pause AutoSave for the tab, and prompt with a non-blocking dialog (Reload from Disk / Keep My Version / Decide Later).
- **Workspace Context Menu Restructure:** Moved Cut, Copy, Paste, Delete, and Rename above file creation, and collapsed standalone file/folder actions into a clean "New" submenu.
- **Uniform Table Styling Across Exports & Preview:**
  - Added uniform soft table cell borders across WebView2 live preview, HTML export, DOCX (`reference-fastmd.docx`), ODT (`patchOdtTableBorders`), and RTF (`patchRtfTableStyling`) exports.
  - Wrapped preview/HTML content tables in `<div class="table-wrap">` to fix `border-radius` clipping issues in Chromium/WebView2.
- **AutoSave Preferences Default:** Changed default AutoSave setting to disabled (`False`) for new installations.

### Fixed
- **Editor Focus Loss After Preview Selection:** Fixed issue where selecting text inside the WebView2 live preview caused the editor to lose keyboard focus. Introduced `MarkdownEditor::restoreKeyboardFocus()` to restore native window focus prior to Qt widget focus across clicks, tab switches, and drag paths.

## [2.5.0] - 2026-07-21

### Added
- **Explorer-Style Workspace Browser:** Redesigned the Workspace panel into a persistent file browser with an explicit root directory, lazy `QFileSystemModel` tree, virtual parent folder (`..`), recent folders integration, filter mode toggles, Show All option, custom chevrons, compact path bar action buttons, and inline file/folder renaming.
- **Workspace Operations & Search:** Added recursive debounced search view with native file icons and centered empty states. Implemented full file operations including create, rename, delete, copy, cut, paste, internal move, and external Explorer drag/drop import.
- **GitHub-Style Callouts:** Render `NOTE`, `TIP`, `WARNING`, `IMPORTANT`, and `CAUTION` callout blocks consistently across live preview, HTML export, PDF export, and Pandoc exports.
- **Interactive Preview Checkboxes:** Checkboxes in the live WebView2 preview can now be clicked directly to update mapped task list items in the underlying Markdown source document without displacing the editor cursor.
- **Extended Markdown Syntax:** Added support for Footnotes (parsing, numbering, popover previews, backlinks), Definition Lists (multiline and multi-definition support), Text Highlights (`==highlight==`), Subscripts (`~sub~`), Superscripts (`^super^`), and Emojis.
- **Dynamic & Static Table of Contents:** Added `Insert > Table of Content` to compile and insert a hierarchical Table of Contents at the cursor or replace `[TOC]` / `[[TOC]]` placeholders with live heading anchors.
- **Format Document & Selection:** Added conservative Markdown-aware document and selection formatting (`Shift+Alt+F` / Edit menu / Editor context menu).
- **Mermaid Preview Context Menu:** Added preview context menu for Mermaid diagrams with options to `Copy Image` (PNG), `Copy SVG`, `Save Image As...`, and `Save SVG As...`.
- **Editor Context Menu & Terminal Access:** Added `Copy File Path`, `Reveal in Explorer`, and `Open Containing Folder in Terminal` (launches Windows Terminal `wt.exe` or Command Prompt `cmd.exe`) to the editor context menu and Workspace tree.
- **Chrome-Like Tab Dragging:** Added cross-window tab dragging, tab detachment into new app windows, and `Close Tabs to the Left` in the tab context menu.
- **Plain Text & Association Modes:** Added support for Plain Text mode for non-Markdown files (`.txt`, `.text`, `.json`, `.toml`) which hides preview and disables formatting. Unsupported/binary files open in the OS default application.

### Changed
- **Portable HTML Exports:** Embedded KaTeX CSS, JS, and font resources directly into exported HTML documents for complete offline portability.
- **Preferences Dialog Reorganization:** Grouped preferences into clear General, Editor, and File Associations tabs, replacing the AutoSave delay numeric box with a styled combo box (8 presets, 2s default).
- **Session Startup Preference:** Changed the default for "Restore previous session on startup" to unchecked for new installations while preserving existing saved preferences.

### Fixed
- **Workspace Tree Selection & Auto-Close:** Retained file selection in the tree view after renaming files from the Workspace panel and automatically closed open tabs when underlying files were deleted.
- **Checklist Cursor & Task Spacing:** Kept cursor at the end of the line when inserting checklist items and normalized task list item spacing across light/dark themes, preview, HTML, PDF, and print.
- **Math & Extension Compatibility:** Protected inline and display math expressions inside blockquotes and headers from accidental Markdown syntax extension processing.

## [2.3.0] - 2026-07-19

### Added
- **Insert TOC Command:** Added `Insert > Table of Content` to dynamically compile and insert a hierarchical Table of Contents at the cursor, or automatically replace standalone `[TOC]` or `[[TOC]]` placeholders. Works for both Markdown editor insertion and HTML/PDF exports.
- **PDF Outlines & Bookmarks:** Integrated native PDF outline (bookmarks) generation into the browser-driven PDF export pipeline, mapping document headings (`<h1>`-`<h6>`) directly into standard PDF readers.

### Changed
- **Staged Startup & Performance:** Refactored recovery scanning and session restoration to run asynchronously after the first paint, eliminating synchronous I/O bottlenecks during app startup.
- **Settings Caching:** Restored tabs now reuse a single cached settings query, avoiding redundant registry reads on launch.
- **Outline Lazy Init:** Deferred Outline panel tree compilation until first requested to speed up main window construction.

### Fixed
- **Scroll Sync Alignment:** Prevented the preview from performing unnecessary line-centering steps when restored tabs are saved at the absolute top of the document.
- **Workspace Header:** Corrected bottom border matching and removed a 4px layout inset to align the tree model properly in the light theme.
- **Preview Dark Flash:** Resolved the white flash artifact when opening new panels or tabs in the dark theme.
- **Visuals & Layout:** Made the first text line flush with the top edge for a cleaner typing view, adjusted print margins/borders for headings, and resolved constraints for the Find/Replace dialog.

## [2.2.0] - 2026-07-18

### Added
- **Mode-Aware Printing:** Printing now respects the active editor mode. Markdown documents are rendered and printed via the parser, while Plain Text files are printed exactly as typed in a `<pre>` block using the editor's monospace font.
- **Unified Print Pipeline:** Integrated WebView2 print pipeline across Ctrl+P, File -> Print, toolbar print, and the preview context menu.
- **Page Setup Integration:** Renamed "PDF Page Setup" to "Page Setup" to govern page size, orientation, and margins for both PDF exports and live printing.
- **Editing Commands:** Added `Duplicate Line` and `Delete Line` commands to the editor.

### Changed
- **Architectural Cleanup:** Cleaned up project structure and split large source files:
  - Split `ExportManager` into separate translation units for Markdown, PDF, and Pandoc exports.
  - Split `MainWindow` implementation by responsibility (File, Export, Session, AutoSave, and Tabs).
  - Extracted workspace, recent files, and update checker modules into independent components.
  - Extracted editor formatting actions and pure text transforms into dedicated files.

### Fixed
- **Keyboard Shortcuts:** Resolved conflicts between keyboard shortcuts for `Save As`, `Save All`, and `Strikethrough`.
- **Print Headers:** Blanked the print HTML document title using a zero-width space to prevent browser-native print dialogs from showing placeholder headers.

## [2.1.5] - 2026-07-18

### Added
- **Editor Utilities:** Added UPPERCASE, lowercase, Proper Case, Sentence case, empty-line removal, whitespace trimming, and Markdown-aware Join Wrapped Lines commands.
- **Current Line Highlight:** Added an optional current-line highlight with a General Preferences setting.
- **Preview Source Navigation:** Double-click mapped rendered content to flash the corresponding source line and return focus to the editor. Restored sessions now synchronize the preview to the editor's position after rendering.

### Changed
- Reorganized Edit and File menus, including Convert Case and Whitespace submenus and the Open Recent menu placement.
- Added source-line metadata to the live-preview renderer while keeping exported HTML generation unchanged.

### Fixed
- Preserved source-line mapping through multi-line math preprocessing and corrected mapping for empty blocks.
- Ensured preview-to-editor highlighting works across tabs and restores native Windows keyboard focus for immediate typing.

## [2.1.0] - 2026-07-17

### Added
- **Tab Context Menu & Rename:** Added double-click tab renaming (untitled documents invoke Save As). Added a tab context menu with Rename, Close, Close Other Tabs, Close Tabs to the Right, Copy Path, and Reveal in Explorer.
- **Go To Line:** Added Go To Line (`Ctrl+G`) with input validation and a temporary line highlight animation to locate the destination.
- **Smart URL Paste:** Automatically converts a pasted URL into a Markdown link when text is selected, or inserts a Markdown link template when nothing is selected.
- **Default Editor Mode Preference:** Added a preference to choose the default editor mode (Markdown or Plain Text) for new documents.
- **Word Wrap Persistence:** Remembers Word Wrap settings per file individually and restores them when files are reopened.
- **Reset Application Settings:** Added an option to reset all application preferences (stored via QSettings) and restore a clean first-run state.
- **Keyboard Shortcuts Dialog:** Added a dedicated reference dialog for keyboard shortcuts.

### Changed
- **Dark Theme Improvements:** Polished native dialog chrome, splitter colors, scrollbar rendering, active tab styling, outline popup, and moving the outline button into the WebView2 page to eliminate resize/hover flicker.

### Fixed
- **Syntax Highlighting & Theme Switch:** Fixed an issue where changing the theme re-ran syntax highlighting and triggered false file-change notifications on closing tabs.

### Chore
- Bumped application, installer, MSIX, and release-publishing version to 2.1.0.

## [2.0.5] - 2026-07-16

### Added
- **Auto Save:** Named documents are saved asynchronously after a configurable debounce delay, enabled by default with a 2-second delay.
- **Crash Recovery:** Private recovery snapshots preserve untitled documents and unsaved changes after unexpected shutdowns, with an optional restore flow on next launch.
- **Save State Feedback:** Added subtle icon-only unsaved, saving, and saved indicators to the status bar.

### Changed
- **Preferences:** Added a dedicated Auto Save settings tab and refined the tab layout and order.
- **Document Indicators:** Dirty document titles now use a spaced `* ` marker consistently in tabs and the window title.
- **Workspace Layout:** Refined workspace columns, header alignment, corner toggle placement, and tab layout behavior.
- **Menu Transitions:** Adjusted menu animation timing for smoother native desktop interaction.

## [2.0.2] - 2026-07-15

### Added
- **Selection Statistics:** Added real-time selection statistics displaying character and word counts of the selected text in the status bar (e.g. `Selection: 95 chars, 16 words`), dynamically visible only when there is a selection.

### Changed
- **Menu Transitions:** Reduced menu fade-in/slide animation duration from 130ms to 100ms for snappier transitions.
- **Microsoft Store Review Protocol:** Updated the `Rate on Microsoft Store` action to open the `ms-windows-store://review/` protocol directly, launching the rating/review interface within the Microsoft Store app instead of a web browser.

### Fixed
- **Tab Bar Layout Flicker:** Removed asynchronous `QTimer` layout update queue in `TabWidget` and switched to synchronous `updateTabBarLayout()` calls during tab and resize lifecycle events, completely eliminating visual flicker on tab open/close.

### Chore
- Bumped application, installer, MSIX, and release-publishing version to 2.0.2.

## [2.0.1] - 2026-07-15

### Fixed
- **Splitter between the editor and preview:** fixed the splitter unable to be grasped


## [2.0.0] - 2026-07-14

### Added

- **Edge WebView2 Live Preview:** Upgraded the Markdown preview from Qt's `QTextBrowser` to Microsoft Edge WebView2 runtime. Features browser-grade rendering, including rich CSS tables, checkboxes, task lists, and syntax-highlighted code blocks. Previews load lazily and asynchronously.
- **File Export Formats:** Added File > Export As submenu supporting export to EPUB, Plain Text, RTF, ODT, and LaTeX via Pandoc.
- **Scroll Sync:** Fractional scroll synchronization replaces scrollbar-based scrolling to align preview and editor.
- **Offline Mermaid Rendering:** Render Mermaid fenced code blocks as diagrams fully offline in the preview. Includes a modal diagram viewer with panning and wheel zoom when a diagram is clicked.

### Changed

- **Unified Export Styling:** Refreshed preview typography and applied the FastMD visual identity to Pandoc exports with bundled EPUB CSS, LaTeX headers, and RTF styling.
- **Editor/Preview Splitter:** Refined the splitter between the editor and preview with a custom transparent handle and double-click-to-reset behavior.
- **Snappy UI Transitions:** Snappier dropdown menu and context-menu fade-in animation duration reduced to 130ms. Snappy tooltips with wake-up delay reduced to 300ms.
- **Math Renderer Layout:** Refactored math engine to a dedicated `MathRenderer` class and improved formulas/symbols rendering for the PDF printing fallback engine.

### Fixed

- **WebView2 Shortcuts and Focus:** Forwarded key and scroll wheel shortcuts (Ctrl+F, Ctrl+H, Ctrl+S, Ctrl+P, Ctrl+Alt+Tab, etc.) and zoom out of WebView2 preview back to Qt host. Fixed focus issues clicking back to the editor.
- **Centered ODT Math:** Handled Word ODT import display math alignment via style references.
- **Windows Jump List Recent Files:** Fixed opened documents not appearing under Recent Files in the taskbar Jump List for installed builds. Documents are now tagged with FastMD's AppUserModelID when registered with Windows, and FastMD registers itself as a Windows application capable of handling Markdown and text files (ProgID, file associations, capabilities, and `RegisteredApplications` entry), with shell associations refreshed automatically after install so no logoff/restart is needed.
  - This fully resolves Recent Files for the **Inno Setup installer** and the portable build. For the **MSIX package**, Windows requires `.md`/`.markdown`/`.txt` to be set as FastMD's default file type via *Settings → Apps → Default Apps* before Recent Files will populate — packaged apps aren't permitted to set their own file-type defaults silently, so this step can't be automated from within the app.

### Chore

- Bumped the application, installer, MSIX, and release-publishing version to 2.0.0.

## [1.8.1] - 2026-07-13

### Changed

- **Application Menus:** Aligned keyboard shortcuts in a consistent right-hand column across File, Edit, View, Theme, Help, Recent Files, and editor context menus.
- **Menu Icons:** Improved icon and check-indicator spacing in light and dark themes, including optical vertical correction for Help-menu icons.
- **Editor Context Menu:** Reused the shared menu alignment implementation so editor context-menu shortcuts match the rest of the application.
- **Windows Packaging:** Added and tracked the generated Windows Store package artwork used by the release pipeline.

### Chore

- Bumped the application, installer, MSIX, and release-publishing version to 1.8.1.

## [1.8.0] - 2026-07-12

### Added

- **Outline Improvements:** Added searchable, pinnable document outline behavior with improved selection tracking and inline controls.
- **Find/Replace Selection:** Opening Find or Replace now pre-fills the search field from the current editor selection.
- **DOCX Math Export:** DOCX export now passes original Markdown to Pandoc with TeX math extensions so equations become editable native Word OMML equations.
- **Windows Dark Title Bar:** The native Windows title bar now follows FastMD's dark/light theme, including explicit caption colors.
- **MSIX Packaging:** Added scaled splash-screen assets and package validation for Windows MSIX builds.
- **Single-Instance Opening:** File launches from Explorer, Open With, drag-and-drop, the Jump List, and the command line now forward paths to the existing FastMD window.
- **New Window:** Added an explicit File → New Window command with `Ctrl+Shift+N`.
- **Find and Replace Workflow:** Added compact Find and Replace tabs with selection prefill, case-sensitive and whole-word search, and conventional navigation shortcuts.
- **Editor Context Menu:** Added synchronized Word Wrap and Toggle Preview controls to the editor context menu.

### Changed

- **HTML/PDF Export:** Added document titles based on the source filename, improved heading sizing and spacing, and increased blockquote text contrast.
- **Toolbar Layout:** Extended toolbar borders across the full window and tightened the editor-mode button width.
- **Tab bar**: enhance TabBar styling with custom scroller and button hover effects
- **Find and Replace Layout:** Rebuilt the dialog around a shared grid with aligned fields, compact action buttons, responsive spacing, and improved status messaging.
- **Dialog Tab Styling:** Vertically centered Preferences and Find/Replace tab labels while preserving the themed active-tab indicator.
- **Version:** Bumped the application and packaging version to 1.8.0.

## [1.7.6] - 2026-07-06

### Added

- **File Drag-and-Drop:** Dropping local files onto the app window now opens them directly, while editor drops keep their existing markdown/image behavior.
- **Reopen Last Recent File:** Added `Ctrl+Shift+T` to reopen the most recently used file from the Recent Files list.

### Changed

- **Table Shortcut:** Moved table insertion to `Ctrl+Alt+T` so it no longer conflicts with reopening the last recent file.
- **Heading Highlighting:** Updated the editor syntax colors so heading levels 1-3 use the blue heading style.

### Fixed

- **Update Dialog Download:** Restored the update dialog's direct download selection so setup executables are preferred again when a newer version is available.

## [1.7.5] - 2026-07-04

### Added

- **Rectangular Selection:** Added editor support for column-style selection so multi-line blocks can be edited as a rectangle.

### Changed

- **Word Wrap Controls:** Added a Word Wrap toggle under the View menu with persisted state, synchronized tab settings, and Shift+mouse-wheel horizontal scrolling when wrapping is disabled.
- **Markdown Highlighting:** Refined the editor's syntax colors for headings, links, images, inline code, fenced code blocks, strikethrough, lists, blockquotes, and horizontal rules.
- **Preview Styling:** Tuned fenced code block spacing and code font handling in the preview/export HTML pipeline so wrapped and non-wrapped views render more consistently.

### Fixed

- **Preview Code Blocks:** Adjusted preview code block margins to avoid the extra blank-band effect while keeping fenced blocks visually compact.

## [1.7.3] - 2026-07-03

### Fixed

- **Preview Code Blocks:** Removed the extra blank band at the bottom of fenced code blocks in the in-app preview by trimming the preserved terminal newline inside the rendered code block.

## [1.7.2] - 2026-07-02

### Changed

- **LaTeX Math Rendering:** Expanded inline math rendering with support for spacing macros (`\ `, `\,`, `\;`, `\:`, `\!`) and comprehensive set of LaTeX commands including Greek letters, mathematical operators, and symbols. Improved command parsing to correctly handle macro arguments and ambiguous command boundaries.

### Fixed

- **Copy Behavior:** Fixed QPlainTextEdit's default copy to prevent placing HTML-formatted content on the clipboard, which caused extra paragraph margins to render as blank lines in applications that prefer the HTML flavor.

## [1.7.1] - 2026-07-01

### Changed

- **DOCX Task Lists:** Improved DOCX export so Markdown task lists render as readable checkbox markers in Word.
- **Find and Replace UI:** Refined the Find/Replace dialog into tabbed Find and Replace modes with clearer labels.
- **Toolbar Print Action:** Added a dedicated Print button to the toolbar alongside the existing print command.

## [1.7.0] - 2026-07-01

### Added

- **Outline Navigator:** Anchor a small desktop-style Outline edge button to the upper-right edge of the preview. Displays a tree representing the Markdown document's heading hierarchy (`#`–`######`) with filtering support, current editor cursor position highlighting, and synchronized scroll-to-heading.
- **Export DOCX via Pandoc:** Wire up Export DOCX in the File menu, toolbar, and `Ctrl+Shift+D`. Pandoc is executed as an external process, falling back to PATH if the bundled executable is not found.
- **Paste Image Support:** Allow pasting bitmap images from clipboard or file Explorer. Automatically save files to an `images/` directory next to the saved Markdown file, or a temporary folder for unsaved documents (which are migrated automatically upon save).
- **Open Exported HTML Dialog:** Added a non-intrusive confirmation dialog after exporting HTML to immediately open the HTML in the browser.
- **Open Source Licenses Dialog:** Replaced the Help menu's "About Qt" with a consolidated "Open Source Licenses..." dialog showing licensing details for FastMD, Qt, Pandoc, md4c, and KaTeX.

### Fixed

- **Toolbar Sizing:** Prevented toolbar from wrapping and fixed native overflow menu behavior.

## [1.6.5] - 2026-07-01

### Added

- **Browser-Driven Printing:** Print documents via browser preview with `Ctrl+P`, enabling standard page layouts and offline KaTeX rendering.
- **Keep Open Preference:** Option under Preferences -> General to prevent the application from closing when the last tab is closed (automatically spawns a new document instead).
- **Post-Export PDF Dialog:** Non-intrusive dialog after exporting a PDF to immediately open the PDF or show it in its containing folder.
- **PDF Write Check:** Verifies destination file write permissions before PDF export to prevent silent failures if the file is locked or open in another application.

### Changed

- **Shortcut Adjustment:** Reassigned the Markdown Preview Toggle shortcut to `Ctrl+Shift+V` to avoid conflict with the print shortcut (`Ctrl+P`).
- **Improved Font Scale for Printing:** Print stylesheet scales body text to 87.5% (approx. 14px) and automatically migrates legacy 12px print/PDF settings to 14px.
- **Compact Editor Mode Button:** Reduced the width of the Switch Editor Mode button on the toolbar for a cleaner layout.
- **Enhanced PDF Styling:** Improved styling of links (GitHub-like blue, underlined) and inline code (black text on a light gray background with padding and rounded corners) in exported PDFs.

## [1.6.1] - 2026-06-29

### Added

- **Table Size Picker:** The toolbar table button now opens an 8x8 grid picker so you can insert custom table dimensions instead of a fixed 3x3 table
- **Separate Find Actions:** The toolbar now exposes distinct Find and Find and Replace buttons with matching shortcuts

### Changed

- Export dialogs now prefill a sensible filename based on the current document and remember the last open/export folders
- PDF export now prefers browser-backed rendering when Chrome or Edge is available, which improves fidelity and page-breaking behavior
- Markdown-only formatting actions are disabled in Plain Text mode so the toolbar and shortcuts stay consistent with the active file type

## [1.6.0] - 2026-06-29

### Added

- **LaTeX Math Rendering:** Render LaTeX math expressions with bundled KaTeX in browser preview and exports
- **Clear Recent Files Action:** New separator and clear action in the Recent Files toolbar menu
- **Save All Action:** Save all modified files at once using the Ctrl+Shift+S keyboard shortcut
- **Inline & Block Math Toolbar Buttons:** Two new toolbar buttons to insert inline math (`$...$`, Ctrl+Shift+M) and block math (`$$...$$`, Ctrl+Shift+B)
- **Default Save Folder:** New Preferences option to set a fixed default folder for the Save dialog; falls back to the last-used save location across sessions when not configured

### Changed

- Improved startup performance through lazy initialization of Find dialog and workspace model

## [1.5.0] - 2026-06-29

### Added

- **Workspace Tree:** Browse and open files from a folder tree panel with toggleable visibility
- **Plain Text Mode:** Dedicated mode for editing plain text files (.txt, .log, .csv, etc.) alongside Markdown
- **Session Restore:** Automatically save and restore open files, tab order, cursor position, and editor mode on startup
- **Preferences Dialog:** User-configurable settings for startup behavior and session restore options
- **File Type Association:** Associate common text and markdown file types with FastMD from Preferences
- **Check for Updates:** Built-in GitHub release checker via Help menu with update notifications
- **Workspace Memory:** Remember workspace tree width and visibility between sessions

### Changed

- Improved editor layout and tab bar positioning to eliminate overlaps
- Enhanced mode toggle button design and accessibility (16px text, better sizing)
- Updated SVG and ICO application graphics for better visual quality
- Improved markdown syntax highlighting accuracy
- Enhanced HTML and PDF export functionality

### Fixed

- Fixed tab bar overlap with workspace tree toggle button
- Fixed mode toggle button sizing inconsistencies
- Improved layout handling when toggling workspace tree visibility

### Chore

- Removed obsolete `package.ps1` build script
- Updated `.gitignore` to properly exclude build artifacts and agent-generated files
- Removed `AGENTS.md` (documentation moved inline)

## [1.0.0] - 2026-06-25

### Added

- Initial stable release
- Native C++20 and Qt 6 Widgets implementation
- Core Markdown editing with CommonMark support via MD4C
- Live Markdown preview with synchronized scrolling
- HTML export with clean, self-contained output
- PDF export with configurable pages, margins, and fonts
- Light and Dark themes
- Material Icons toolbar
- Tabbed interface for managing multiple files
- Quick Open dialog
- Find and Replace functionality
- Zoom controls for editor and preview
- Version checking infrastructure

### Features

- Ultra-fast startup (< 0.1s)
- Minimal memory footprint (~50 MB idle)
- Small executable size (~1 MB)
- Distraction-free writing environment
- Syntax highlighting for Markdown
- Auto-detection of file encodings
- Session state preservation (zoom levels, theme)

---

**FastMD:** Lightning-fast, native Markdown editing for Windows.

