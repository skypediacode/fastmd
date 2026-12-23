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
  set text(font: font, size: 9pt, weight: "regular", fill: luma(20%), number-type: "lining")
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
  let body-size = 11pt
  let heading-sizes = (17pt, 14pt, 12pt, 11pt, 11pt, 11pt)
  let heading-weights = ("bold", "semibold", "semibold", "semibold", "semibold", "semibold")
  // Space above and below headings, levels 1 to 4 (5 and 6 reuse level 4).
  let heading-gaps = (
    (above: 1.55em, below: 0.7em),
    (above: 1.3em, below: 0.6em),
    (above: 1.05em, below: 0.5em),
    (above: 0.9em, below: 0.45em),
  )
  let number-headings = false // true: 1., 1.1., like LaTeX \section
  let justify = true

  // Fonts: the Font profile chosen in Preferences, else the defaults above.
  let fonts = settings.at("fonts", default: none)
  if fonts == none { fonts = fastmd-default-fonts }
  // Your own fonts take precedence over any profile when set here, e.g.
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

  // Text and paragraphs: close to Typst's defaults.
  set text(font: body-font, size: body-size, lang: doc.lang)
  set par(justify: justify, first-line-indent: 0pt, leading: 0.65em, spacing: 0.75em)

  // Headings: more room above than below, so each heading belongs to the text
  // it introduces. Levels 5 and 6 use the level 4 spacing.
  set heading(numbering: if number-headings { "1.1." } else { none })
  show heading: it => {
    let i = calc.min(it.level, 6) - 1
    let gap = heading-gaps.at(calc.min(i, 3))
    set text(font: heading-font, size: heading-sizes.at(i), weight: heading-weights.at(i))
    set block(above: gap.above, below: gap.below, sticky: true)
    it
  }

  // Math. Inline formulas take their real height (fractions, roots, systems)
  // instead of the text height, so only lines that hold one grow.
  show math.equation: set text(font: math-font)
  show math.equation.where(block: false): set text(top-edge: "bounds", bottom-edge: "bounds")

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

  // Tables: thin rules, shaded bold header row, cells vertically centered (the
  // Markdown column alignment is kept), no stretched words in narrow cells.
  // Long tables continue on the next page with their header repeated.
  // A Markdown table always starts with its header row.
  set table(
    stroke: 0.35pt + luma(62%),
    inset: (x: 5pt, y: 4.5pt),
    fill: (_, y) => if y == 0 { fastmd-colors.head-fill },
  )
  show table.cell.where(y: 0): set text(weight: "semibold")
  show table.cell: set par(justify: false)
  show table.cell: set align(horizon)
  show figure.where(kind: table): set block(breakable: true)

  show figure.caption: set text(size: 10pt)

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
  show raw: set text(font: mono, size: 9.5pt)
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

  body
}
