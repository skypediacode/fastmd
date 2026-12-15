# DESIGN.md — FastMD UI Design Guidelines

**Notepad speed. Markdown superpowers.** FastMD should look and feel like a
modern, quiet, native Windows 11 desktop app: the document is the hero, the
chrome recedes, and nothing about the UI costs typing or startup time.

This is the authoritative UI/UX reference. It records the conventions FastMD
already follows, where they live in the code, and where future work should go.
The source files named here own the actual values; when this document and the
code disagree, the code wins and this document should be fixed.
`AGENTS.md` keeps the project-wide rules; subsystem invariants are in
`dev-docs/ARCHITECTURE.md`. Qt UI pitfalls (QSS scoping traps, DPI
alignment, rounded-corner masks) are in §14 below.

Labels used below:

- **Established**: current, intentional convention. Follow it.
- **Recommended**: direction for new or reworked UI. Apply it when you touch
  that area; do not sweep the codebase to apply it.
- **Legacy**: an existing inconsistency. Do not copy it into new UI.

---

## 1. Principles

1. **One environment, two document surfaces.** Window chrome, toolbar, tab
   row, status bar, Workspace, Outline and Terminal share one `Canvas` colour.
   Only the content surfaces (Editor, Preview, and pages that stand in for a
   document, such as the Start Page) are filled differently. Do not reintroduce
   grey secondary panels or beige backgrounds.
2. **Shape comes from thin borders and rounded cards, not from fills or
   shadows.** Give a region its extent with a 1px `Border` card edge. The
   current document tab's one-row shadow is the only shadow.
3. **Quiet by default, clear on interaction.** Secondary actions (Clear, pin,
   row actions, close glyphs) stay low-contrast or hidden until hover or focus.
   States are soft fills, not outlines or colour inversions.
4. **Native first.** Use Qt Widgets, Segoe UI, Windows-like metrics and
   keyboard behaviour. No web-dashboard aesthetics: no hero banners, gradients,
   oversized cards, decorative illustrations or animated flourishes.
5. **Fast is a design property.** A UI that stalls is a bad UI. Never put shell
   calls, file probes, font enumeration, WebView2 or heavy model work on
   startup, paint or keystroke paths to make something look nicer.
6. **Visual judgement over numbers.** The tokens below are shared conventions.
   Everything else should be chosen by looking at the result next to its
   neighbours, at more than one DPI and in both themes.

## 2. Theme and colour

**Established.**

- `src/ThemePalette.h` is the single semantic palette for both themes. QSS
  uses `@token@` placeholders that `ThemePalette::resolve()` expands, and C++
  painting calls `ThemePalette::color(role, dark)`. Never hardcode a colour
  that has a role.
- Read light/dark from `ApplicationTheme::isDark()` (`src/ApplicationTheme.h`).
  Never infer it from a widget's palette: QSS changes palettes locally.
- Key roles:

  | Role | Use |
  |---|---|
  | `Canvas` / `Surface` | window background, chrome, secondary panels (deliberately equal) |
  | `Editor` / `Preview` | primary content cards (white in Light, deeper in Dark) |
  | `Elevated` | menus, popups, dialogs, tooltips, current document tab (Light) |
  | `Border` | card edges, field borders, separators |
  | `Hover`, `Active`, `Pressed` | neutral interaction fills, from light to strong |
  | `Text`, `TextSecondary`, `Disabled` | primary text, metadata and captions, disabled text |
  | `Accent` (+`Hover`/`Pressed`) | focus rings, checked controls, primary buttons, links |
  | `RowHover`, `RowSelected`, `RowSelectedInactive` | list and tree rows |

- Dark-theme values live in `src/DarkTheme.h`; light values are in the table
  in `ThemePalette::rgb()`. `Preview` must stay equal to `preview.css --bg`.
- Theme changes go through `ApplicationTheme::apply()`, which reinstalls the
  stylesheet only when light/dark changes. Custom-painted widgets must read the
  theme at paint time (or refresh on `QEvent::StyleChange`) rather than cache it.

**Recommended.**

- Where a custom painter needs a type tint that has no role (for example the
  Start Page's amber folder and red PDF glyphs), keep it local to that painter
  with light/dark variants and a comment. Promote it to `ThemePalette` only when
  a second component needs it.

**Legacy.** Much of `AppStyle::light()` in `src/Stylesheet.h` still uses literal
hex values (`#333`, `#f0f0f0`, `#c4c4c4`, `rgba(0,0,0,0.07)`) where a token now
exists. In new or edited rules, use the token. Do not mass-convert unrelated rules.

## 3. Typography

**Established.** UI text is Segoe UI, set in QSS in `px`. The working scale:

| Size / weight | Used for |
|---|---|
| 11px, 700, upper case | collapsible panel section titles (`OUTLINE`, `GRAPH`) |
| 12px | secondary metadata, status bar, compact buttons, path lines |
| 13px | default UI text: menus, lists, fields, checkboxes, dialogs |
| 14px, 600 | panel titles (Workspace root header) |
| 15px, 600 | page or section headings in content surfaces (Start Page, Source Control empty states) |

- Hierarchy comes from size, weight and `Text` / `TextSecondary`, never from
  colour accents or all-caps body text.
- Monospace (Consolas, or the user's Editor font) is for document text, code,
  diffs and terminal only.
- Secondary text uses `TextSecondary`. Do not fade text with alpha on top of
  `Text`: it reads differently on hover and selection fills.
- Never set more than one family on a `QFont` (AGENTS.md Rule 15).

## 4. Spacing, density and proportions

**Established.**

- FastMD is compact-comfortable, Windows 11 density: more generous than classic
  Win32, much denser than a web dashboard.
- Chrome geometry is fixed and shared: title bar 36px
  (`WindowTitleBar::kHeight`), toolbar row 44px with 36px buttons and 24px icons,
  tab row 40px with 36px tab pills, status bar 28px, Workspace header 34px.
- Keep heights of stacked chrome **even** so later rows land on whole device
  pixels at 125%, 150% and 175%.
- Content inside a card sits `ThemeCard::Inset` (4px) from the card edge.
  Adjacent cards are separated by `ThemeCard::Gap` (4px) of canvas.
- Row highlights sit `ThemeCard::RowInset` (4px) inside the row's horizontal
  extent.

**Recommended.**

- Align text edges, not boxes. Headings, empty-state messages and checkboxes
  in a column should share the left edge of that column's row icons, as the
  Start Page does.
- Two-line rows (name plus metadata) are about 48px. Single-line list rows are
  about 24–28px in panels and 32px in dialogs.
- Content pages inside a card should cap their reading width (the Start Page
  caps at about 1050px) and centre it, and reduce side margins before
  sacrificing row width in narrow windows.

## 5. Borders, separators and radii

**Established.** Radii are sized by role (`ThemeCard` in `src/ThemePalette.h`;
QSS repeats them as literal px):

| Token | px | Used for |
|---|---|---|
| `ControlRadius` | 4 | fields, small buttons, row highlights, menu items, tooltips |
| `ButtonRadius` | 8 | 36–40px chrome controls (toolbar buttons, "+", command palette box) |
| `TabRadius` | 8 | document tab pills |
| `OverlayRadius` | 8 | menus, popups, floating overlays (4px items 4px inside stay concentric) |
| `Radius` | 10 | cards |

- Cards are painted with `ThemeCard::paint()` / `paintRounded()` (a 1px
  `Border` stroke on the half-pixel rect) by whoever owns the space around the
  content: `ThemedSplitter::setPaintsCards()`, `WorkspaceCardBackdrop`, or the
  page itself (`StartPageWidget::paintEvent`).
- A QSS `border-radius` does not clip children. See the rounded-corner and
  translucent-window notes in §14 (`CommandPaletteScrollBar`,
  `OutlinePopup`).
- Separators are 1px `Border` lines and are used sparingly: between toolbar
  groups, menu sections and splitter dividers inside a card.

**Recommended.** Do not separate list rows with lines. Spacing and the hover
pill already define rows; ruled rows read as a legacy data table.

## 6. Iconography

**Established.**

- **Material Icons** font through `IconHelper::materialIcon()` (and
  `materialIconOutlined()`, `materialIconTight()`) for toolbar, menu and
  painted UI glyphs. Icons are coloured at creation, so anything that keeps
  icons must regenerate them on theme change (toolbar: `m_tbIcons` and
  `updateToolbarIcons()`).
- **Codicons** (`resources/icons/codicons/`) for the title-bar layout toggles.
- **Native shell icons** in the Workspace tree and filename search, loaded by
  `QFileSystemModel` after `ShellWarmUp`. The shared folder icon is cached in
  `IconHelper::cache().folderIcon`.
- **KaTeX-generated PNG/SVG** artwork for Math and Chemistry notation icons
  (see `dev-docs/ARCHITECTURE.md`, Technical decisions). Never substitute
  hand-drawn approximations.
- Icon sizes: 24px in the main toolbar, 18–20px in panels and lists, 16px in
  menus and compact buttons.

**Recommended.**

- Where shell icons are off-limits (history, startup paths, anything that would
  probe paths), use Material glyphs tinted to echo the Workspace's native icons:
  amber folders and accent-blue documents, with a distinct glyph (and, for PDF,
  red) for other kinds. `paintKindIcon()` in `src/StartPage.cpp` is the
  reference.
- Use filled glyphs for state that is "on" (pinned) and outlined glyphs for the
  hover affordance that would turn it on.

## 7. Components

**Established reference implementations.** Reuse these before writing new ones.

| Need | Use |
|---|---|
| Dropdown | `CompactComboBox`; `SearchableComboBox` for long lists. Never a bare `QComboBox`. |
| Message / choice dialog | `themedMessageBox()` / `ThemedMessageBox` with `bindDialogKey()` letter shortcuts |
| Toolbar hover | `ToolbarHoverAnimation` overlay (fills only, no outlines) |
| Painted list/tree row | `ThemeCard::paintRow()` with the `Row*` roles, `RowHoverFade` |
| Scrollbar under a custom `QStyle` | `FastScrollBar` |
| Interactive widget row in a `QMenu` | `MenuCommandBar` |
| Popup with rounded corners | translucent window painting `PE_Widget` (`OutlinePopup`) |
| Search box | `CommandPalette::paintSearchBox()` |
| Splitters | `ThemedSplitter` with `HandleStyle::Gap` (between cards) or `Divider` (inside a card) |

- **Buttons.** Chrome and toolbar buttons are transparent until hover. Hover is
  a neutral fill, pressed is a stronger neutral fill, checked is a soft accent
  tint (`rgba(0,120,212,0.12)`), and borders stay transparent so states never
  change geometry. Text buttons inside content (the Start Page's Clear) are
  12px `TextSecondary` with a `RowHover` fill on hover.
- **Quick actions in a content page** (the Start Page's New File / Open File /
  Open Folder / Import as Markdown) are painted buttons that only trigger the
  existing `QAction`s and mirror their enabled state. They have equal size and
  together span the content width, edge to edge with the row highlights below.
  Each is one centred group: a 22px outlined Material glyph, 8px gap, then a
  14px semibold label that wraps at word boundaries when narrow. Shortcuts are
  not painted; they live in the tooltip (`Open File (Ctrl+O)`) and the
  accessible description. A button that opens a menu (Import as Markdown) adds a
  16px `TextSecondary` `expand_more` chevron 4px after the label, pops up the
  application's existing menu (here File ▸ Import as Markdown) anchored to its
  bottom-left edge, lists each item's shortcut in its tooltip, and is enabled
  while any item is. 64px tall at 100%, `ButtonRadius`, 1px `Border` outline; at
  most one gets the accent treatment (soft `Accent` tint, accent glyph). They
  take focus from Tab only, so the `Accent` focus border never lingers after a
  click; opening the menu from the keyboard highlights its first item.
- **Lists and trees.** Hover is `RowHover`. Selection is a soft `RowSelected`
  accent tint, and the text keeps its normal colour. An unfocused selection uses
  `RowSelectedInactive`. Never use white-on-blue rows.
- **Tabs.** Self-contained `TabRadius` pills. Inactive tabs are plain labels with
  a translucent hover pill. The current tab is painted by `TabBar::paintCurrentTab()`.
- **Menus.** `Elevated` fill, `Border` edge, 8px radius, 4px items with 4px radius.
- **Dialogs.** Themed through the application stylesheet. A dialog owned by a
  detached surface takes its theme from `ThemedMessageBox::setDarkTheme()`.
- **Empty states.** One plain `TextSecondary` line where the content would be.
  No illustrations.

**Legacy.** `QMenu::item:selected` is still an accent fill with white text, unlike
the soft row selection. Leave menus as they are unless a task explicitly
revisits them; do not copy the inverted style into lists.

## 8. Interaction states

| State | Treatment |
|---|---|
| Hover | `RowHover` / `Hover` fill (rounded, inset). Reveal hidden row actions. |
| Pressed | one step stronger neutral fill (`Active` / `Pressed`) |
| Selected / current | `RowSelected` tint, text unchanged |
| Keyboard focus | a list shows its current row with the `RowSelected` tint only while it has focus. Buttons and fields get a 1px `Accent` border. Never draw the native dotted focus rect. |
| Disabled | `Disabled` text, no hover fill, geometry unchanged |
| Checked toggle | soft accent tint, no outline |

- Show focus only on the focused widget: two lists must never both display a
  "current" row at once.
- A secondary action inside a row (pin, reveal, open) gets its own
  `ControlRadius` hover box, so the user can see that it is a separate target
  from the row.

### Motion

- Only hover fills fade, with the affordance that appears with them. Selection,
  pressed, checked and keyboard focus change immediately. No movement, scaling
  or bounce.
- One timing everywhere: `Motion::HoverInMs` (120) and `Motion::HoverOutMs`
  (170), `OutCubic`. With Windows "Animation effects" off (`Motion::enabled()`),
  changes are instant.
- Item views use `RowHoverFade` and pass its `level()` to
  `ThemeCard::paintRow()`. It snaps instead of fading while scrolling; a view
  inside a scrolling page calls `resync()` when the page scrolls. Single
  painted controls run one cached `QVariantAnimation`; toolbar buttons use
  `ToolbarHoverAnimation`.
- Popup and overlay open/close motion (menus, Math/Chemistry, Outline, Find),
  the image viewer toolbar fade and editor smooth scrolling obey
  `Motion::enabled()` too; never query the Windows setting elsewhere. The Go to
  Line flash carries information and stays.
- Keyboard-driven lists (Command Palette), tabs and their close buttons, dialog
  controls and native menu behaviour are left as they are. Do not add fades to
  them without a reason.

## 9. Light and dark consistency

- Every new surface must be checked in both themes. Build both from roles, never
  from one theme's literals with an `if (dark)` patch.
- Dark relies on lightness steps (`Editor` < `Canvas` < `Elevated` < `Hover`),
  not borders alone. Light relies on the white `Editor` against the faintly off-white
  `Canvas` plus `Border`.
- Accent tints must stay readable behind `Text` in both themes; check selected
  and hovered rows for contrast.

## 10. Responsive layout and DPI

**Established.** Details are in §14:

- Design in logical pixels and verify at 100%, 125%, 150% and 200%, and on a
  secondary monitor whenever you position overlays.
- Keep stacked chrome heights even. Do not use `mapToGlobal()` for points on or
  past a widget's edge, and do not use it for overlay alignment at fractional scale.
- Material glyph pixmaps: no `setDevicePixelRatio` on the pixmap (§14).

**Recommended.**

- Content pages switch layout on the width they actually have (the scroll
  area's viewport), not the window width. The Workspace panel and the Terminal
  change it independently.
- Prefer one breakpoint and a fluid layout on either side of it. The Start Page
  uses two columns from 760px of viewport, stacked below that, with side
  margins that shrink before rows do.
- An action grid uses as many columns as its widest item's measured width
  allows, dropping from four to two to one so no item is ever orphaned. Measuring
  the content covers zoom without more breakpoints.
- Fixed captions (action labels, headings, checkbox text) wrap rather than clip
  when a zoomed page is very narrow. Inside a fixed-height scrolled page, insert
  the line breaks yourself: a word-wrapping `QLabel` makes the layout misjudge
  the page height.
- Elide data rather than wrap it. Names are elided at the end and paths in the middle,
  and the full text goes in a tooltip.
- A content page that grows taller than its card scrolls; give its content a
  fixed vertical size policy so layouts never squeeze one column's rows and
  misalign it with its neighbour.

**Content zoom (Recommended).** A content page with its own zoom (the Start
Page) follows these rules:

- It reuses View ▸ Zoom In / Zoom Out / Reset Zoom and their shortcuts:
  `MainWindow::zoomIn()` and its siblings dispatch to the current surface. Ctrl+Wheel
  anywhere on the page goes through the same commands, accumulating
  high-resolution deltas into 120-unit notches. It adds no commands, toolbar
  or Preferences control.
- The level is its own, independent of editor, preview and application fonts,
  persisted once for all windows (a `kStartupKeys` entry) and cleared by
  Restore Defaults.
- Zoom scales everything inside the card: fonts, icons, buttons, row heights,
  paddings, spacing, the reading-width cap and the layout breakpoints. Only
  the card chrome (`Inset`, border, radius) stays fixed. Text-only zoom is not
  acceptable.
- Write geometry as 100% logical values multiplied by the zoom factor. Because
  QSS overrides `setFont()`, zoomed font sizes go in a page-local stylesheet
  that holds sizes only, and is empty at 100%. Never multiply by
  `devicePixelRatio`; Windows DPI scaling is Qt's and composes with zoom on its
  own.

## 11. Keyboard and accessibility

- Everything reachable by mouse is reachable by keyboard: Tab order follows
  reading order, Enter activates, the context-menu key opens the row menu, and
  Escape dismisses overlays.
- Set `accessibleName` on icon-only buttons and on lists. Give painted rows
  `Qt::AccessibleTextRole` text that includes state ("(pinned)").
- Dialog choices get letter shortcuts via `bindDialogKey()` (§14).
- Do not convey state by colour alone: pinned is a filled glyph, not only a
  tint, and errors carry text.
- All UI strings go through `tr()`.

## 12. Performance and implementation

- Native Qt Widgets only. Prefer shared QSS (`src/Stylesheet.h`; rules used by
  both themes go in `AppStyle::common()` with tokens). Use narrow custom
  painting where QSS cannot express the result (rounded inset rows, hover
  sub-targets, cards).
- Remember that bare type selectors in QSS are global (`QToolButton { min-height }`).
  Give new widgets an `objectName` and scope rules to it.
- Delegates paint from data already in the model. They must not touch the
  filesystem, the shell or the network, or build `QRegularExpression`s.
- No `QGraphicsEffect` shadows or blurs, and no per-frame animations, on
  surfaces that repaint often. The existing fades (`ToolbarHoverAnimation`,
  `ImageViewerToolbar`) cache their animation objects. Follow that pattern if
  animation is truly needed.
- Build optional UI lazily (on first show or first use), never on the startup path.

## 13. Visual verification

UI work is not done when it builds:

1. Capture the current state before changing anything.
2. Build with `.\scripts\build.ps1`, launch, and inspect real screenshots
   (WinApp `winapp ui screenshot`; see *WinApp UI testing* below).
3. Check light and dark themes, wide and narrow windows, Workspace shown and
   hidden, populated and empty data, long names and paths, and hover, focus,
   selected and disabled states.
4. Compare the screenshot with a neighbouring well-designed surface (a document
   card, the Workspace tree, the tab row) at the same zoom, and judge the whole
   composition as well as the parts.
5. Fix, rebuild, re-capture. Repeat until it is demonstrably better.
6. Back up and restore user settings (`HKCU\Software\FastMD`) around manual
   testing, and leave no test documents or changed history behind.
7. For offscreen layout checks, `QWidget::grab()` in a QtTest works, but test
   binaries do not link the app's resources (icon font, checkmark), so judge
   icons and checkboxes only in the real app.

### WinApp UI testing

Priority: (1) UIA semantic interaction by name/AutomationId; (2) FastMD
keyboard shortcuts; (3) screenshots for visual checks or non-inspectable
content; (4) coordinates as a last resort.

- Keep UIA queries targeted; don't dump the whole tree.
- Re-query after significant UI changes (selectors go stale).
- Prefer UIA `set-value`/`get-value` for Qt edit controls.
- UIA focus success doesn't prove Qt keyboard focus; verify before typing.
- Screenshot only for genuinely visual properties; Preview and Terminal
  (WebView2) usually need screenshots.
- Leave FastMD clean; don't save temporary test content.

If you learn a general rule while doing this, add it here.

## 14. Qt UI implementation pitfalls

**Established.** Non-obvious traps in this codebase. Read before touching
themes, chrome, popups, combo boxes, menus or overlay positioning.

### Theme switching and chrome tokens

- `ApplicationTheme` is the single theme authority. `applyTheme()` sets the
  stylesheet and `updateToolbarIcons(dark)`. System follows the Windows app
  mode via `QStyleHints::colorScheme()`, never `SystemUsesLightTheme` or
  `QApplication::palette()`. While System is selected, `colorSchemeChanged`
  re-applies queued; `setTheme()` re-themes every `MainWindow`. (Known: under
  explicit Dark on light Windows, Qt resets the frame's dark attribute;
  cosmetic.) `ApplicationThemeSwitchTest` uses `QStyleHints::setColorScheme()`.
- Shared QSS: `AppStyle::light()`/`dark()` both build on `AppStyle::common()`.
- Card owners: `ThemedSplitter::setPaintsCards()` with `ThemeCard::setRole()`,
  `WorkspaceCardBackdrop`, QSS on `#terminalPanel` (flat when detached).
  `ThemeCard::Inset` keeps square children (incl. WebView2) off rounded
  corners; `Inset` (4) is tied to `Radius` by a `static_assert`. Between
  cards, `HandleStyle::Gap` is transparent with a three-dot grip and drag
  target `ThemeCard::CardSplitterHandle`.
- Tabs: no tab-strip surface; the row spans both cards, `ThemeCard::TabGap`
  above the cards. No concave joins, card-edge openings, accent strokes or
  corner widget. `TabBar::paintCurrentTab()` paints the current tab
  (`Elevated` in Light, `Hover` in Dark, `Border`/`Active` outline, one-row
  shadow, clipped to `TabBar::tabArea()`). Close glyphs follow the label
  colour and share one hover fill with `+`. `kTabSpacing`,
  `ThemeCard::TabTopMargin` (0) and `TabGap` must match the QSS margins. Tab
  row 40px (36px box + 4px gap); the Workspace tree's column header stays
  31px (the root header bar above it is 34px).
- Toolbar padding is scoped to `QToolBar#mainToolbar`. The command palette
  box shares the button height (`CommandPalette::BoxHeight`), its right edge
  on the cards' right edge. No "on selection" icon variants for rows.
- Opaque top-levels show square corners: make them translucent and paint
  `PE_Widget` (`OutlinePopup`).

### Windows, popups and native handles

- Never `setWindowFlags()` on a visible widget (AGENTS.md Rule 11). Keep
  `Qt::UI_AnimateMenu`/`UI_FadeMenu`/`UI_FadeTooltip`/`UI_AnimateTooltip`
  disabled in `main.cpp` to avoid popup flicker.
- **Native promotion strands the cursor:** the first WebView2 host's
  `winId()` turns the alien tree into native children, and a hovered widget's
  cursor can stick on the top-level. `NativeWindowCursorSync::schedule()`
  (`src/NativeWindowCursorSync.h`) must follow every such `winId()`. Don't
  patch with `setCursor()`.
- **Rounded corners don't clip children:** give a child reaching a rounded
  corner a matching mask, applied after final show/layout and refreshed on
  resize, `Polish` and `StyleChange` (reference: `CommandPaletteScrollBar`).

### QSS and widget traps

- **QSS never reaches the subtree of a widget with a custom `QStyle`**
  (including internal scrollbars); resetting a child's style doesn't help.
  Paint the look directly, as `FastScrollBar` (`src/FastScrollBar.h`) does
  for `WorkspaceTreeView`.
- **Bare `QToolButton { min-height: 28px }` in `AppStyle` is global.**
  Status-bar `QToolButton` rules need `min-height: 0px` (otherwise the bar
  grows 28 → 40px). `sizeHint()` overrides and `setFixedHeight()` don't work
  (QSS applies at polish). Check generic type rules first when sizing looks
  wrong.
- **`QWidgetAction` in a `QMenu`:** disabling the carrier greys the widget,
  and popup widgets never get `hasFocus()`. Use the `MenuCommandBar` pattern
  (`src/MenuCommandBar.*`): keep the action enabled, drive navigation from a
  menu event filter (hand Up/Down back with `setActiveAction()`), paint the
  highlight from an owned index.
- **Tree rows hosting a widget** take their height from that widget: the Fix
  All table is tuned through the combo's own QSS (`min-height` for the 32px
  box, `margin: 0px 0px 8px 0px` for the gap; keep the margin below so text
  and combo align).
- **One dropdown class:** `CompactComboBox` (`src/CompactComboBox.h`,
  `QComboBox#compactCombo`, fixed-height delegate, painted chevron,
  `::down-arrow { image: none; }`). No bare or locally restyled `QComboBox`.
  `showPopup()` caps at `maxVisibleItems()`. Long lists use
  `SearchableComboBox` (lazy `Qt::Popup` child with a search field over a
  filter proxy, `SetNoConstraint`). `SearchableComboBoxTest`
  (`FASTMD_TEST_NATIVE=1` for the Windows platform).
- **Material Icons:** `QFont::setPixelSize` on a `QPixmap` painter is
  physical pixels; never `setDevicePixelRatio` on that pixmap.

### DPI and pixel alignment

- **`mapToGlobal()` is only reliable for points inside the widget** (edge
  points may resolve to the neighbouring screen). Map the top-left and add
  `width()`/`height()`.
- **Fractional-DPI alignment:** don't locate an anchor sub-rectangle with
  `mapToGlobal()` (double rounding). Use
  `anchor->window()->geometry().topLeft() + anchor->mapTo(anchor->window(), local)`
  (`updateGeometryForAnchor()`). Windows are quantized to whole logical
  pixels, so `SetWindowPos` can't fix sub-pixel offsets; instead
  `anchorSubPixelOffset()` measures the gap (both positions as Win32 screen
  coordinates; `logicalTop * dpr` is wrong off the primary monitor) and the
  search row draws pixmaps at fractional coordinates.
- Text that must share a baseline with a `QLineEdit` uses its formula
  `y + (height - fm.height() + 1) / 2 + fm.ascent()`
  (`CommandPalette::textBaseline()`), never a nudge constant.
- **Diagnosing "shifts a pixel when it opens":** measure, don't guess.
  Screenshot the same crop in both states from a per-monitor-DPI-aware
  process (`SetThreadDpiAwarenessContext(-4)`), compare per-row dark pixel
  counts, column-limited to the magnifier pixmap. Known causes:
  `mapToGlobal()` anchors, different centering formulas plus nudges, an
  odd-height widget above, sub-pixel window residual, mismatched fonts.
  Verify at two scale factors and on a secondary monitor.

### Dialog keyboard shortcuts

- Choice dialogs get unmodified letter shortcuts per clear action (initials,
  e.g. `S`/`D`/`C`; distinct obvious mnemonics on collisions, e.g. `A` Close
  All, `C` Cancel). Bind with `bindDialogKey()` (`src/ThemedMessageBox.h`),
  which sets the button's `&` mnemonic (or a ` (&X)` suffix) with a visible
  underline; no extra `QShortcut`. Keep default/cancel behavior; none on
  informational dialogs; never a key that could trigger the wrong destructive
  action.
- `themedMessageBox()` already binds `Y`/`N`; custom `ThemedMessageBox`es use
  `bindDialogKey()`.
