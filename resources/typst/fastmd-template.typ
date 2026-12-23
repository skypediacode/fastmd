// ============================================================================
// FastMD Professional PDF template (template interface 1)
// Adapted from the md2pdf template by the FastMD author.
//
// FastMD writes `fastmd-settings` (Page Setup, Header & Footer, document
// metadata) above this template and applies it below with
//   #show: fastmd-template.with(fastmd-settings)
// so the exported .typ compiles on its own: `typst compile Report.typ`
// (add --font-path "<FastMD folder>\typst\fonts" for the bundled fonts).
//
// To customize: File > Preferences > Files > Edit Template. Change the values
// in the "Design" section; keep the name `fastmd-template` and its two
// parameters. Margins, spacing, headings, headers and footers can change
// while the Font profile keeps choosing the fonts. Restore Template brings
// this version back; changing the Font profile never edits this file.
// ============================================================================

// Fonts. FastMD writes `settings.fonts` from Preferences > Files > Font
// profile: one coordinated set (Academic, Windows Native, Modern or Typst
// Built-in) that it has checked is complete for your Typst. Text lists name
// the math font second, for symbols the text face lacks (arrows, ∀ ∈ ≤ √),
// and every list ends with a font built into Typst, so the .typ still
// compiles on a computer without the profile's fonts. With
// "Template-defined" `settings.fonts` is none and these defaults are used
// instead (the Academic set).
//
// STIX Two and Source Sans 3 (variable fonts) come with FastMD (its typst\fonts folder) and
// are passed to Typst with --font-path; they are not installed in Windows.
#let fastmd-default-fonts = (
  serif: ("STIX Two Text", "STIX Two Math", "Libertinus Serif"),
  sans: ("SourceSans3VF", "STIX Two Math", "Libertinus Serif"),
  mono: ("DejaVu Sans Mono",),
  math: ("STIX Two Math", "New Computer Modern Math"),
  body: "serif",    // "serif" or "sans": paragraphs, lists, tables
  heading: "serif", // "serif" or "sans": headings
)

// Colors for screen and print, matching FastMD's preview and Standard PDF.
#let fastmd-colors = (
  link: rgb("#0969da"),
  muted: rgb("#57606a"),      // quotes, struck-out text
  code-fill: rgb("#ececef"),  // inline code, keys
  block-fill: rgb("#f7f7f7"), // code blocks
  border: rgb("#d0d7de"),     // code blocks, keys
  head-fill: rgb("#f0f2f4"),  // table header row
  mark: rgb("#fff3b8"),       // ==highlighted text==
  code-label: rgb("#6e7681").transparentize(30%), // code block language
)

// Alerts (> [!NOTE] and the like): rule, title and background colors. FastMD
// labels these quotes <fastmd-callout-note>, <fastmd-callout-tip>...
#let fastmd-callouts = (
  note: (rule: rgb("#2f81f7"), title: rgb("#0969da"), fill: rgb("#eef6ff")),
  tip: (rule: rgb("#3fb950"), title: rgb("#238636"), fill: rgb("#effaf0")),
  important: (rule: rgb("#a371f7"), title: rgb("#8250df"), fill: rgb("#f6f0ff")),
  warning: (rule: rgb("#d29922"), title: rgb("#9a6700"), fill: rgb("#fff8e6")),
  caution: (rule: rgb("#f85149"), title: rgb("#cf222e"), fill: rgb("#fff1f0")),
)

// The task mark ("☐", "☑") a list item starts with, and the item without it.
#let fastmd-task(body) = {
  let parts = if body.has("children") { body.children } else { (body,) }
  if parts.len() == 0 or not parts.first().has("text") or parts.first().func() != text { return none }
  let first = parts.first().text
  for mark in ("☐", "☑", "☒") {
    if first == mark or first.starts-with(mark + " ") {
      let rest = first.slice(mark.len()).trim(at: start)
      return (mark: mark, body: (if rest == "" { [] } else { text(rest) }) + parts.slice(1).join())
    }
  }
  none
}

// Horizontal rules. Weavon writes `#divider()`, an element Typst added in
// 0.15; this definition gives every supported version the same thin rule.
#let divider(..args) = block(
  above: 1.1em,
  below: 1.1em,
  line(length: 100%, stroke: 0.4pt + luma(55%)),
)

// Typography of each Font profile: the design values that depend on the
// fonts' metrics and character. `neutral` is used for "Template-defined" and
// unknown profiles: plain Typst-like settings with no editorial decisions.
// `em` sizes follow the body text; `headings`, `title` and `gaps` are
// multiples of the body size.
#let fastmd-profile = (
  spread: true, // wide tables of short values: equal columns across the page
  labels: true, // keep a bold label line with the list or table it introduces
  edges: (top-edge: 0.78em, bottom-edge: -0.22em),
  heading-par: (justify: false, leading: 0.3em),
  minor-italic: true, // levels 5 and 6
  gaps: (
    (above: 1.8, below: 0.85),
    (above: 1.55, below: 0.7),
    (above: 1.2, below: 0.55),
    (above: 1, below: 0.5),
  ),
  list: (indent: 0.4em, body-indent: 0.55em, marker: ([•], [–], [∘])),
  enum: (indent: 0.4em, body-indent: 0.55em),
  terms: (hanging-indent: 1.4em),
  equation: (above: 1em, below: 1em, breakable: true),
  inset: (x: 0.6em, y: 0.36em),
  cell-text: (size: 0.95em),
  cell-par: (justify: false, leading: 0.5em),
  hline: (stroke: 0.5pt + luma(25%)),
  figure: (above: 1.1em, below: 1.1em),
  caption: 0.9em,
)

// `code` is relative to Typst's 0.8em for code and keeps the x-height of the
// monospace font between 90% and 100% of the text's.
#let fastmd-styles = (
  // STIX Two: a textbook page. Centered title, justified text, open tables.
  academic: (
    ..fastmd-profile,
    size: 11pt, leading: 0.36em, spacing: 0.72em, justify: true, math-scale: 1em,
    center-title: true, title: 1.65, headings: (1.45, 1.27, 1.1, 1, 1, 1),
    weights: ("bold", "bold", "bold", "semibold", "semibold", "semibold"),
    tables: "open", code: 1.075em, // 0.86em: DejaVu Sans Mono beside STIX Two
  ),
  // Cambria and Calibri: a word-processor document with ruled tables.
  "windows-native": (
    ..fastmd-profile,
    size: 11pt, leading: 0.38em, spacing: 0.75em, justify: true, math-scale: 1em,
    center-title: false, title: 1.75, headings: (1.5, 1.3, 1.14, 1, 1, 1),
    weights: ("bold", "bold", "bold", "bold", "bold", "bold"),
    tables: "grid", code: 1.075em, // 0.86em: Consolas beside Cambria (90%)
  ),
  // Segoe UI: large x-height, so smaller and looser; ragged right. Cambria
  // Math is scaled up to match the x-height.
  modern: (
    ..fastmd-profile,
    size: 10.5pt, leading: 0.45em, spacing: 0.85em, justify: false, math-scale: 1.05em,
    center-title: false, title: 1.8, headings: (1.5, 1.3, 1.14, 1, 1, 1),
    weights: ("bold", "semibold", "semibold", "semibold", "semibold", "semibold"),
    tables: "rows", code: 1.15em, // 0.92em: Consolas beside Segoe UI (90%)
  ),
  // New Computer Modern: LaTeX proportions.
  "typst-built-in": (
    ..fastmd-profile,
    size: 11pt, leading: 0.34em, spacing: 0.7em, justify: true, math-scale: 1em,
    center-title: true, title: 1.7, headings: (1.44, 1.3, 1.15, 1, 1, 1),
    weights: ("bold", "bold", "bold", "bold", "bold", "bold"),
    tables: "open", code: 0.9875em, // 0.79em: DejaVu Sans Mono beside New CM
  ),
  neutral: (
    spread: false, labels: false, edges: (:), heading-par: (:), minor-italic: false,
    size: 11pt, leading: 0.65em, spacing: 0.75em, justify: true, math-scale: 1em,
    center-title: false, title: none,
    headings: (17 / 11, 14 / 11, 12 / 11, 1, 1, 1),
    weights: ("bold", "semibold", "semibold", "semibold", "semibold", "semibold"),
    gaps: (
      (above: 1.55 * 17 / 11, below: 0.7 * 17 / 11),
      (above: 1.3 * 14 / 11, below: 0.6 * 14 / 11),
      (above: 1.05 * 12 / 11, below: 0.5 * 12 / 11),
      (above: 0.9, below: 0.45),
    ),
    list: (:), enum: (:), terms: (:), equation: (:),
    tables: "legacy", inset: (x: 5pt, y: 4.5pt), cell-text: (:), cell-par: (justify: false),
    hline: (:), figure: (:), caption: 10pt, code: 9.5pt,
  ),
)

// ---- Layout helpers ---------------------------------------------------------

#let fastmd-space = [ ].func()

// The first element that puts something on the page, looking into wrappers.
#let fastmd-first(node) = {
  if node.has("children") {
    for child in node.children {
      if child.func() in (fastmd-space, parbreak, metadata, pagebreak) { continue }
      let found = fastmd-first(child)
      if found != none { return found }
    }
    none
  } else if node.has("child") {
    fastmd-first(node.child)
  } else if node.func() in (align, block) and node.has("body") and node.body != none {
    fastmd-first(node.body)
  } else {
    node
  }
}

#let fastmd-titles(node) = {
  if node.func() == heading {
    if node.fields().at("level", default: auto) == 1 or node.fields().at("depth", default: 0) == 1 { 1 } else { 0 }
  } else if node.has("children") {
    node.children.map(fastmd-titles).sum(default: 0)
  } else if node.has("child") {
    fastmd-titles(node.child)
  } else if node.has("body") and type(node.body) == content {
    fastmd-titles(node.body)
  } else { 0 }
}

// The visible text of some content, to see how it ends.
#let fastmd-plain(node) = {
  if node.has("text") and type(node.text) == str { node.text }
  else if node.has("children") { node.children.map(fastmd-plain).sum(default: "") }
  else if node.has("body") and type(node.body) == content { fastmd-plain(node.body) }
  else if node.has("child") { fastmd-plain(node.child) }
  else if node.func() == fastmd-space { " " }
  else { "" }
}

// A label is a paragraph of its own, all bold, that does not end a sentence
// and is directly followed by the list, table, figure, code, formula or quote
// it introduces. Only top-level paragraphs qualify, so bold text in list
// items, quotes and alerts is left alone.
#let fastmd-keep-labels(body) = {
  if not body.has("children") { return body }
  let items = body.children
  let skip = (fastmd-space, metadata)
  let introduced = (list.item, enum.item, terms.item, list, enum, terms, figure, table, image, align, quote)
  let is-block(node) = node.func() in (math.equation, raw) and node.fields().at("block", default: false)
  let out = ()
  for (i, node) in items.enumerate() {
    let label = false
    if node.func() == strong {
      let text = fastmd-plain(node).trim()
      let before = i - 1
      while before >= 0 and items.at(before).func() in skip { before -= 1 }
      let after = i + 1
      while after < items.len() and items.at(after).func() in (..skip, parbreak) { after += 1 }
      label = (
        (before < 0 or items.at(before).func() in (parbreak, heading, ..introduced) or is-block(items.at(before)))
          and after < items.len()
          and (items.at(after).func() in introduced or is-block(items.at(after)))
          and text.len() > 0 and text.match(regex("[.!?。！？…]$")) == none
          and not node.body.fields().at("children", default: ()).any(c => c.func() == linebreak)
      )
    }
    out.push(if label [#block(node)<fastmd-lead>] else { node })
  }
  out.join()
}

// Long identifiers, paths and URLs may also break after their separators.
#let fastmd-word = regex("[\p{Han}\p{Hiragana}\p{Katakana}\p{Thai}]|[^ \t\n\p{Han}\p{Hiragana}\p{Katakana}\p{Thai}]*?\p{L}-|[^ \t\n\p{Han}\p{Hiragana}\p{Katakana}\p{Thai}]+")
#let fastmd-long = regex("[^\\s\u{200b}]{16,}")
#let fastmd-parts = regex("[^/\\\\_.?&=]*[/\\\\_.?&=]+|[^/\\\\_.?&=]+")

// The pieces of a cell that cannot be broken across lines: words, formulas,
// images. Used to find how narrow a column may become. `natural` also splits
// long tokens at their separators.
#let fastmd-atoms(node, natural) = {
  let kind = node.func()
  let inner(child) = fastmd-atoms(child, natural)
  if node.has("text") and type(node.text) == str {
    let words = node.text
      .matches(fastmd-word)
      .map(m => m.text)
    if natural {
      words = words.map(w => if w.clusters().len() < 16 { (w,) } else {
        w.matches(fastmd-parts).map(m => m.text)
      }).sum(default: ())
    }
    words.map(w => if kind == raw { raw(w) } else { [#w] })
  } else if node.has("children") {
    node.children.map(inner).sum(default: ())
  } else if node.has("child") {
    inner(node.child)
  } else if kind == strong {
    inner(node.body).map(strong)
  } else if kind in (emph, link, underline, strike, highlight, super, sub, smallcaps, align) {
    inner(node.body)
  } else if kind in (fastmd-space, linebreak, parbreak, metadata) {
    ()
  } else {
    (node,)
  }
}

// Columns the Markdown left without an alignment (the converter notes them in
// the first header cell).
#let fastmd-unaligned(node) = {
  if node.func() == metadata and node.at("label", default: none) == <fastmd-unaligned> { node.value }
  else if node.has("children") { node.children.map(fastmd-unaligned).sum(default: ()) }
  else if node.has("body") and type(node.body) == content { fastmd-unaligned(node.body) }
  else { () }
}

// Every cell of a table with the column it starts in, in layout order.
#let fastmd-cells(children, columns) = {
  let cells = ()
  let taken = (:)
  let (x, y) = (0, 0)
  let flat = children.map(c => if c.func() in (table.header, table.footer) { c.children } else { (c,) }).sum(default: ())
  for cell in flat {
    if cell.func() != table.cell { continue }
    while str(y) + "," + str(x) in taken {
      x += 1
      if x >= columns { (x, y) = (0, y + 1) }
    }
    let across = cell.fields().at("colspan", default: 1)
    let down = cell.fields().at("rowspan", default: 1)
    cells.push((x: x, y: y, across: across, down: down, body: cell.body))
    if down > 1 {
      for row in range(1, down) {
        for column in range(x, x + across) { taken.insert(str(y + row) + "," + str(column), true) }
      }
    }
    x += across
    if x >= columns { (x, y) = (0, y + 1) }
  }
  cells
}

// Column widths from those of the single cells, `single`; a merged cell that
// needs more than its columns have spreads the difference over them.
#let fastmd-spread(single, merged, width) = {
  let widest = single
  for cell in merged {
    let span = range(cell.x, calc.min(cell.x + cell.across, single.len()))
    let short = width(cell) - span.map(i => widest.at(i)).sum()
    if short > 0pt {
      for i in span { widest.at(i) += short / span.len() }
    }
  }
  widest
}

// Widths that give every column its narrowest size and share what is left in
// proportion to how much more each column would like.
#let fastmd-share(narrow, wide, available) = {
  let spare = available - narrow.sum()
  let wants = narrow.zip(wide).map(((n, w)) => calc.max(0pt, w - n))
  let total = wants.sum()
  narrow.zip(wants).map(((n, w)) => n + if total > 0pt { spare * (w / total) } else { spare / narrow.len() })
}

// Sizes the columns of a table the converter left automatic, by measuring it
// in the space it has. Typst's own layout is kept whenever nothing would
// overflow. `style.spread` allows the equal-column layout of value grids.
#let fastmd-fit(it, available, style) = {
  let columns = it.columns.len()
  let grid-wanted = style.spread and columns >= 7
  let fields = it.fields()
  let children = fields.remove("children")
  let _ = fields.remove("label", default: none)
  let _ = fields.remove("columns", default: none)
  let align = fields.remove("align", default: auto)
  let cells = fastmd-cells(children, columns)
  let merged = cells.filter(c => c.across > 1)
  let single = ((),) * columns
  for cell in cells {
    if cell.across == 1 { single.at(cell.x).push(cell) }
  }
  let padding = 2 * style.inset.x.to-absolute()
  // Measured with the cell's text style and padding.
  let size-of(body, head) = {
    let weight = if head { (weight: "semibold") } else { (:) }
    measure({ set par(justify: false, linebreaks: "simple"); text(..style.cell-text, ..weight, body) }).width + padding
  }
  // The widest of many pieces from one measurement: each on a line of its own.
  // Measuring them one by one costs seconds in table-heavy documents.
  let longest(pieces, head) = if pieces.len() == 0 { 0pt } else { size-of(pieces.join(linebreak()), head) }
  let widest(list, pieces) = calc.max(
    longest(list.filter(c => c.y == 0).map(pieces).sum(default: ()), true),
    longest(list.filter(c => c.y != 0).map(pieces).sum(default: ()), false),
  )
  let body-width = single.map(list => widest(list, c => (c.body,)))
  let wide = fastmd-spread(body-width, merged, c => size-of(c.body, c.y == 0))
  let natural = wide.sum()
  if not grid-wanted and natural <= available { return it }

  // `keep` lists the columns of one part. With `numbered`, each row starts with
  // its number, so that parts without a key column can still be read across.
  let header = children.any(c => c.func() == table.header)
  let build(widths, keep, align, numbered: false) = {
    let pick(array) = keep.map(i => array.at(calc.rem(i, array.len())))
    let parts = children
    if keep.len() < columns {
      // Leave out the other columns' cells; `index` follows the cell order.
      let index = 0
      parts = ()
      for child in children {
        let grouped = child.func() in (table.header, table.footer)
        let own = if grouped { child.fields() }
        let chosen = ()
        for part in if grouped { own.remove("children") } else { (child,) } {
          if part.func() != table.cell {
            chosen.push(part)
          } else {
            let at = cells.at(index)
            if numbered and at.x == 0 {
              chosen.push(table.cell(if child.func() == table.footer { [] }
                else if header and at.y == 0 { [\#] }
                else { str(if header { at.y } else { at.y + 1 }) }))
            }
            if at.x in keep { chosen.push(part) }
            index += 1
          }
        }
        if grouped { parts.push((child.func())(..own, ..chosen)) } else { parts += chosen }
      }
    }
    let alignment = if type(align) == array { pick(align) } else { align }
    if numbered {
      alignment = (right,) + if type(alignment) == array { alignment } else { (alignment,) * keep.len() }
    }
    [#table(..fields, align: alignment, columns: widths, ..parts)<fastmd-fitted>]
  }
  let all = range(columns)

  // Equal value columns, when every value fits one.
  if grid-wanted {
    let first = calc.max(wide.first(), available * 1.5 / (columns + 0.5))
    let value = (available - first) / (columns - 1)
    if (body-width.slice(1).all(w => w <= value)
        and merged.all(c => c.x == 0 or size-of(c.body, c.y == 0) <= value * c.across)) {
      let free = children.map(c => if c.func() == table.header { c.children.map(fastmd-unaligned).sum(default: ()) } else { () }).sum(default: ())
      let centered = if type(align) == array {
        align.enumerate().map(((i, a)) => if i in free { center } else { a })
      } else { align }
      return build((first,) + (value,) * (columns - 1), all, centered)
    }
    if natural <= available { return it }
  }

  // Narrowest width of each column: its longest unbreakable piece. A picture
  // without a set width may shrink to an equal share.
  let loose(piece) = piece.func() == image and type(piece.fields().at("width", default: auto)) != length
  let narrowest(split) = {
    // Text pieces are measured together, pictures one by one.
    let parts(list) = {
      let (head, body, pictures) = ((), (), 0pt)
      for c in list {
        for piece in fastmd-atoms(c.body, split) {
          if loose(piece) {
            pictures = calc.max(pictures, calc.min(size-of(piece, c.y == 0), available / columns))
          } else if c.y == 0 { head.push(piece) } else { body.push(piece) }
        }
      }
      calc.max(longest(head, true), longest(body, false), pictures)
    }
    fastmd-spread(single.map(parts), merged, c => parts((c,)))
  }
  let narrow = narrowest(false)

  if narrow.sum() <= available {
    // Typst gives columns below an equal share their width and splits the
    // rest evenly. Keep that unless it would squeeze a column too far.
    let (left, open, done) = (available, columns, (:))
    while open > 0 {
      let fair = left / open
      let fitting = all.filter(i => str(i) not in done and wide.at(i) <= fair)
      if fitting.len() == 0 { break }
      for i in fitting {
        done.insert(str(i), true)
        left -= wide.at(i)
        open -= 1
      }
    }
    if all.all(i => str(i) in done or narrow.at(i) <= left / open) { return it }
    return build(fastmd-share(narrow, wide, available), all, align)
  }

  // Words alone do not fit: let long identifiers and URLs break at separators.
  let separable(body) = {
    show fastmd-long: token => token.text.matches(fastmd-parts).map(m => m.text).join("\u{200b}")
    body
  }
  narrow = narrowest(true)
  if narrow.sum() <= available { return separable(build(fastmd-share(narrow, wide, available), all, align)) }

  // Still too wide: continue the columns in further tables below, each under
  // the header row. The first column is repeated only when it identifies the
  // rows (filled, never the same twice, not too wide); otherwise the rows of
  // every part are numbered.
  if columns > 2 and cells.all(c => c.across == 1 and c.down == 1) {
    let seen = (:)
    let key = narrow.first() <= available / 3
    for cell in single.first() {
      if not key or (header and cell.y == 0) { continue }
      let value = fastmd-plain(cell.body).trim()
      key = value != "" and value not in seen
      if key { seen.insert(value, true) }
    }
    let label = if key {
      calc.max(narrow.first(), calc.min(wide.first(), available / 3))
    } else {
      size-of([#(cells.last().y + 1)], false)
    }
    let room = available - label
    let rest = if key { range(1, columns) } else { all }
    if rest.all(i => narrow.at(i) <= room) {
      let groups = ()
      let (group, used) = ((), 0pt)
      for i in rest {
        if group.len() > 0 and used + narrow.at(i) > room {
          groups.push(group)
          (group, used) = ((), 0pt)
        }
        group.push(i)
        used += narrow.at(i)
      }
      groups.push(group)
      // Prefer groups of near-equal size over one that holds a leftover column.
      let (size, extra) = (calc.quo(rest.len(), groups.len()), calc.rem(rest.len(), groups.len()))
      let even = range(groups.len()).map(g => {
        let from = g * size + calc.min(g, extra)
        rest.slice(from, from + size + if g < extra { 1 } else { 0 })
      })
      if even.all(g => g.map(i => narrow.at(i)).sum() <= room) { groups = even }
      let most = calc.max(..groups.map(g => g.len()))
      return separable(groups.map(g => {
        let equal = room / most
        let widths = if g.all(i => wide.at(i) <= equal) { (equal,) * g.len() } else {
          fastmd-share(g.map(i => narrow.at(i)), g.map(i => wide.at(i)), room)
        }
        build((label,) + widths, if key { (0,) + g } else { g }, align, numbered: not key)
      }).join(v(0.8em, weak: true)))
    }
  }

  // Last resort (merged cells, or one column wider than the page): shrink only
  // the widest columns, to a common cap, and break inside only those words that
  // are wider than their column.
  let (left, open) = (available, columns)
  for width in narrow.sorted() {
    if width > left / open { break }
    left -= width
    open -= 1
  }
  let cap = if open > 0 { left / open } else { available }
  let widths = narrow.map(n => calc.min(n, cap))
  let long = (:)
  for cell in cells {
    let room = widths.slice(cell.x, calc.min(cell.x + cell.across, columns)).sum()
    for piece in fastmd-atoms(cell.body, true) {
      let word = fastmd-plain(piece)
      if word.clusters().len() > 1 and size-of(piece, cell.y == 0) > room + 0.1pt {
        long.insert(word.replace(regex("[\\\\.+*?()\\[\\]{}|^$#&~-]"), m => "\\" + m.text), word.clusters().len())
      }
    }
  }
  let broken(body) = {
    if long.len() == 0 { return body }
    // Past a few hundred words the pattern would exceed the regex size limit.
    let pattern = if long.len() <= 200 { long.keys().sorted(key: k => -k.len()).join("|") } else {
      "[^\\s\\u{200b}]{" + str(long.values().fold(1000, calc.min)) + ",}"
    }
    show regex(pattern): word => word.text.clusters().join("\u{200b}")
    body
  }
  separable(broken(build(widths, all, align)))
}

// One header/footer slot: literal text plus {page} / {pages} counters.
#let fastmd-slot(parts) = {
  for part in parts {
    if type(part) == str {
      part
    } else if part.counter == "page" {
      counter(page).display("1")
    } else {
      str(counter(page).final().first())
    }
  }
}

#let fastmd-band(slots, font) = context {
  set text(font: font, size: 9pt, weight: "regular", fill: luma(20%), number-type: "lining",
    top-edge: "cap-height", bottom-edge: "baseline")
  set par(justify: false, first-line-indent: 0pt)
  grid(
    columns: (1fr, 1fr, 1fr),
    align: (left + horizon, center + horizon, right + horizon),
    fastmd-slot(slots.left), fastmd-slot(slots.center), fastmd-slot(slots.right),
  )
}

#let fastmd-template(settings, body) = {
  assert(
    settings.at("interface", default: 0) == 1,
    message: "This template expects FastMD template interface 1.",
  )

  // ---- Design ---------------------------------------------------------------
  // The Font profile picks the typography (fastmd-styles above); "Template-
  // defined" and unknown profiles get the neutral style.
  let chosen = settings.at("fonts", default: none)
  let style = fastmd-styles.at(
    if chosen == none { "neutral" } else { chosen.at("profile", default: "neutral") },
    default: fastmd-styles.neutral,
  )
  // Change any value of the style here, for example
  //   style = (..style, size: 12pt, justify: false)
  let number-headings = false // true: 1., 1.1., like LaTeX \section
  let body-size = style.size

  // Fonts: the Font profile chosen in Preferences, else the defaults above.
  let fonts = settings.at("fonts", default: none)
  if fonts == none { fonts = fastmd-default-fonts }
  // Your own fonts take precedence over any profile when set here. They change
  // the typefaces only: sizes and spacing stay those of `style` above. E.g.
  //   fonts = (..fonts, serif: ("Georgia", "Libertinus Serif"))
  //   fonts = (..fonts, mono: ("Cascadia Mono", "DejaVu Sans Mono"))
  //   fonts = (..fonts, body: "sans", heading: "sans")
  // To change the defaults only, edit fastmd-default-fonts and choose
  // "Template-defined" in Preferences.
  // ---------------------------------------------------------------------------

  let body-font = fonts.at(fonts.at("body", default: "serif"))
  let heading-font = fonts.at(fonts.at("heading", default: "serif"))
  let mono = fonts.mono
  let math-font = fonts.math

  let doc = settings.document
  set document(
    title: doc.title,
    author: doc.author,
    keywords: doc.keywords,
  )

  // Page: size, margins, header and footer all come from FastMD.
  let pg = settings.page
  set page(
    width: pg.width,
    height: pg.height,
    flipped: pg.landscape,
    margin: pg.margin,
    // Separate the running text from the body within the existing margins.
    header-ascent: 40%,
    footer-descent: 40%,
    header: if settings.header != none { fastmd-band(settings.header, body-font) },
    footer: if settings.footer != none { fastmd-band(settings.footer, body-font) },
  )

  // Text and paragraphs. A profile fixes the text edges (one em per line) so
  // baselines stay even; only a formula taller than that moves its line apart.
  set text(font: body-font, size: body-size, lang: doc.lang, ..style.edges)
  set par(justify: style.justify, first-line-indent: 0pt, leading: style.leading, spacing: style.spacing)

  // Headings stay with what they introduce. Levels 5 and 6 use the level 4
  // spacing. A level 1 heading that opens the document and is the only one is
  // its title: larger and never numbered.
  let first = if style.title != none { fastmd-first(body) }
  let titled = (
    first != none and first.func() == heading and fastmd-titles(first) == 1 and fastmd-titles(body) == 1
  )
  set heading(numbering: if not number-headings { none } else if titled {
    (..n) => if n.pos().len() > 1 { numbering("1.1.", ..n.pos().slice(1)) }
  } else { "1.1." })
  show heading.where(level: if titled { 1 } else { 99 }): set heading(numbering: none)
  show heading: it => {
    let i = calc.min(it.level, 6) - 1
    let gap = style.gaps.at(calc.min(i, 3))
    let is-title = titled and it.level == 1
    set text(font: heading-font, weight: style.weights.at(i),
      size: (if is-title { style.title } else { style.headings.at(i) }) * body-size)
    set par(..style.heading-par)
    set text(style: "italic") if style.minor-italic and it.level > 4
    set align(center) if is-title and style.center-title
    set block(above: gap.above * body-size, below: gap.below * body-size, sticky: true)
    it
  }

  // A bold line of its own that introduces what follows.
  show <fastmd-lead>: set block(above: 1em, below: style.leading + 0.15em, sticky: true)

  set list(..style.list)
  set enum(..style.enum)
  set terms(..style.terms)

  // Math. Inline formulas take their real height (fractions, roots, systems),
  // so only lines that hold a tall one grow.
  show math.equation: set text(font: math-font)
  show math.equation: set text(size: style.math-scale) if style.math-scale != 1em
  show math.equation.where(block: false): set text(top-edge: "bounds", bottom-edge: "bounds")
  show math.equation.where(block: true): set block(..style.equation)

  // Links are colored like the preview's; footnote numbers are links too.
  show link: set text(fill: fastmd-colors.link)
  show footnote: set text(fill: fastmd-colors.link)

  // ==Highlighted== and ~~struck-out~~ text.
  set highlight(fill: fastmd-colors.mark)
  show strike: set text(fill: fastmd-colors.muted)

  // Task lists: the checkbox takes the place of the bullet.
  show list: it => {
    let tasks = it.children.map(item => fastmd-task(item.body))
    if tasks.all(task => task == none) { return it }
    stack(
      spacing: if it.tight { par.leading } else { par.spacing },
      ..it.children.zip(tasks).map(((item, task)) => if task == none {
        list(item.body)
      } else {
        list(marker: text(font: "DejaVu Sans Mono", task.mark), task.body)
      }),
    )
  }

  // Tables, by profile: "open" has rules above and below and hairlines between
  // rows (as in books), "grid" rules every cell, "rows" only rules rows; the
  // rule under a header is the table's own hline. Cells are vertically
  // centered (the Markdown column alignment is kept), without stretched words.
  // Long tables continue with their header repeated, and columns are sized to
  // the space available (fastmd-fit).
  let hairline = 0.4pt + luma(80%)
  set table(
    stroke: if style.tables == "grid" { 0.4pt + luma(62%) }
      else if style.tables == "legacy" { 0.35pt + luma(62%) }
      else { (_, y) => (top: if y > 0 { hairline }, bottom: none, x: none) },
    inset: style.inset,
    fill: (_, y) => if y == 0 and style.tables != "open" { fastmd-colors.head-fill },
  )
  set table.hline(..style.hline)
  let ruled(it) = {
    if style.tables not in ("open", "rows") { return it }
    let rule = if style.tables == "open" { 0.9pt + luma(15%) } else { 0.6pt + luma(55%) }
    block(stroke: (top: rule, bottom: rule), it)
  }
  show table: it => {
    if (it.at("label", default: none) == <fastmd-fitted> or it.columns.len() < 2
        or it.columns.any(c => c != auto)) {
      return ruled(it)
    }
    layout(size => {
      let fitted = fastmd-fit(it, size.width - 0.5pt, style)
      if fitted == it { ruled(it) } else { fitted }
    })
  }
  show table.cell: set text(..style.cell-text)
  show table.cell.where(y: 0): set text(weight: "semibold")
  show table.cell: set par(..style.cell-par)
  show table.cell: set align(horizon)
  // A cell holding only a formula still takes a full line, so it shares the
  // baseline of the text beside it.
  show table.cell: it => {
    if style.edges == (:) { return it }
    show math.equation.where(block: false): m => m + text(..style.edges, "\u{2060}")
    it
  }
  show figure.where(kind: table): set block(breakable: true)
  show figure: set block(..style.figure)

  show figure.caption: set text(size: style.caption)

  // Limit the image box to the available width and page height, preserving
  // both its proportions and the fit policy inside it.
  let image-height = 0.9 * ((if pg.landscape { pg.width } else { pg.height }) - pg.margin.top - pg.margin.bottom)
  set image(fit: "contain")
  show image: it => layout(size => {
    let natural = measure(it)
    if natural.width > size.width or natural.height > image-height {
      let scale = calc.min(size.width / natural.width, image-height / natural.height)
      image(it.source, width: natural.width * scale, height: natural.height * scale, fit: it.fit, alt: it.alt)
    } else {
      it
    }
  })

  // Code. Inline code uses a highlight rather than a box so long code still
  // breaks across lines; <fastmd-kbd> marks a <kbd> key.
  show raw: set text(font: mono, size: style.code)
  show raw.where(block: false): it => {
    if it.at("label", default: none) == <fastmd-kbd> {
      box(
        fill: fastmd-colors.block-fill,
        stroke: 0.5pt + fastmd-colors.border.darken(15%),
        inset: (x: 3pt),
        outset: (y: 2.5pt),
        radius: 2pt,
        it,
      )
    } else {
      highlight(
        fill: fastmd-colors.code-fill,
        top-edge: "ascender",
        bottom-edge: "descender",
        extent: 1pt,
        radius: 1.5pt,
        it,
      )
    }
  }
  show raw.where(block: true): it => {
    set par(justify: false)
    // Long identifiers and URLs need break opportunities within a page.
    let zero-width-space = "\u{200b}"
    show regex("[^\\s" + zero-width-space + "]{24,}"): token => token.text.clusters().join(zero-width-space)
    block(
      width: 100%,
      breakable: true,
      fill: fastmd-colors.block-fill,
      stroke: 0.5pt + fastmd-colors.border,
      inset: (x: 8pt, y: 6pt),
      radius: 2pt,
      {
        if it.lang != none and it.lang != "" {
          // Its own row, so it never covers code or narrows the code lines.
          block(sticky: true, width: 100%, below: 4pt, align(right, text(font: fonts.sans,
            size: 8pt, weight: "regular", tracking: 0.04em, fill: fastmd-colors.code-label,
            upper(it.lang))))
        }
        it
      },
    )
  }

  // Block quotes: indented with a thin rule. The spacing matches paragraphs,
  // so a heading above a quote keeps its gap as it does above a paragraph.
  // Alerts are quotes with a <fastmd-callout-*> label and a title.
  show quote.where(block: true): it => {
    set block(spacing: 0.8em) // Typst gives blocks inside a quote wider gaps
    let kind = str(it.at("label", default: <none>)).trim("fastmd-callout-", at: start)
    let callout = fastmd-callouts.at(kind, default: none)
    if callout == none {
      block(
        above: 0.8em,
        below: 0.8em,
        inset: (left: 10pt, y: 2pt),
        stroke: (left: 1.2pt + luma(65%)),
        text(fill: fastmd-colors.muted, it.body),
      )
    } else {
      show <fastmd-callout-title>: set text(fill: callout.title)
      // The title never ends a page without the text it announces.
      show <fastmd-callout-title>: title => if style.labels { block(sticky: true, title) } else { title }
      block(
        above: 1em,
        below: 1em,
        width: 100%,
        inset: (x: 10pt, y: 8pt),
        fill: callout.fill,
        stroke: (left: 2pt + callout.rule),
        it.body,
      )
    }
  }

  if style.labels { fastmd-keep-labels(body) } else { body }
}
