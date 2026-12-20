// ============================================================================
// FastMD Professional PDF template (template interface 1)
// Adapted from the md2pdf template by the FastMD author.
//
// FastMD writes `fastmd-settings` (Page Setup, Header & Footer, document
// metadata) above this template and applies it below with
//   #show: fastmd-template.with(fastmd-settings)
// so the exported .typ compiles on its own: `typst compile Report.typ`.
//
// To customize: File > Preferences > Files > Edit Template. Change the values
// in the "Design" section; keep the name `fastmd-template` and its two
// parameters. Restore Template brings this version back.
// ============================================================================

// Font candidates, first available wins. Libertinus Serif, New Computer
// Modern Math and DejaVu Sans Mono are built into Typst, so every list ends
// with a font that always exists. FastMD lists the optional families missing
// on this computer in `settings.missing-fonts` and they are skipped, which
// avoids "unknown font family" warnings.
#let fastmd-fonts = (
  serif: ("STIX Two Text", "Times New Roman", "Libertinus Serif"),
  sans: ("Source Sans 3", "Segoe UI", "Arial", "Libertinus Serif"),
  mono: ("DejaVu Sans Mono", "Consolas", "Courier New"),
  math: ("STIX Two Math", "New Computer Modern Math"),
)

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

#let fastmd-band(slots, font, rule: none) = context {
  set text(font: font, size: 9pt, fill: luma(30%))
  set par(justify: false, first-line-indent: 0pt)
  grid(
    columns: (1fr, 1fr, 1fr),
    align: (left + horizon, center + horizon, right + horizon),
    fastmd-slot(slots.left), fastmd-slot(slots.center), fastmd-slot(slots.right),
  )
  if rule == "below" {
    v(2pt, weak: true)
    line(length: 100%, stroke: 0.35pt + luma(45%))
  }
}

#let fastmd-template(settings, body) = {
  assert(
    settings.at("interface", default: 0) == 1,
    message: "This template expects FastMD template interface 1.",
  )

  // ---- Design ---------------------------------------------------------------
  let body-size = 11pt
  let heading-sizes = (14.4pt, 13pt, 11pt, 11pt, 11pt, 11pt)
  let heading-weights = ("bold", "semibold", "semibold", "semibold", "semibold", "semibold")
  // Space above and below headings, levels 1 to 4 (5 and 6 reuse level 4).
  let heading-gaps = (
    (above: 2em, below: 1em),
    (above: 1.2em, below: 0.8em),
    (above: 1.0em, below: 0.7em),
    (above: 0.9em, below: 0.6em),
  )
  let number-headings = false // true: 1., 1.1., like LaTeX \section
  let justify = true
  // ---------------------------------------------------------------------------

  let missing = settings.at("missing-fonts", default: ())
  let pick(candidates) = {
    let found = candidates.filter(f => f not in missing)
    if found.len() == 0 { candidates } else { found }
  }
  let serif = pick(fastmd-fonts.serif)
  let sans = pick(fastmd-fonts.sans)
  let mono = pick(fastmd-fonts.mono)
  let math-font = pick(fastmd-fonts.math)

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
    header-ascent: 40%,
    header: if settings.header != none {
      fastmd-band(settings.header, sans, rule: "below")
    },
    footer: if settings.footer != none { fastmd-band(settings.footer, sans) },
  )

  // Text and paragraphs: close to Typst's defaults.
  set text(font: serif, size: body-size, lang: doc.lang)
  set par(justify: justify, first-line-indent: 0pt, leading: 0.65em, spacing: 0.8em)

  // Headings: more room above than below, so each heading belongs to the text
  // it introduces. Levels 5 and 6 use the level 4 spacing.
  set heading(numbering: if number-headings { "1.1." } else { none })
  show heading: it => {
    let i = calc.min(it.level, 6) - 1
    let gap = heading-gaps.at(calc.min(i, 3))
    set text(font: serif, size: heading-sizes.at(i), weight: heading-weights.at(i))
    set block(above: gap.above, below: gap.below, sticky: true)
    it
  }

  // Math. Inline formulas take their real height (fractions, roots, systems)
  // instead of the text height, so only lines that hold one grow.
  show math.equation: set text(font: math-font)
  show math.equation.where(block: false): set text(top-edge: "bounds", bottom-edge: "bounds")

  // Tables: thin rules, bold header row, cells vertically centered (the
  // Markdown column alignment is kept), no stretched words in narrow cells.
  // Long tables continue on the next page with their header repeated.
  // A Markdown table always starts with its header row.
  set table(stroke: 0.4pt + luma(45%), inset: (x: 6pt, y: 4pt))
  show table.cell.where(y: 0): set text(weight: "semibold")
  show table.cell: set par(justify: false)
  show table.cell: set align(horizon)
  show figure.where(kind: table): set block(breakable: true)

  show figure.caption: set text(size: 10pt)

  // Images wider than the text area shrink to fit it.
  show image: it => layout(size => {
    if measure(it).width > size.width {
      image(it.source, width: size.width, alt: it.alt)
    } else {
      it
    }
  })

  // Code.
  show raw: set text(font: mono, size: 9.5pt)
  show raw.where(block: true): it => block(
    width: 100%,
    fill: luma(247),
    inset: (x: 8pt, y: 6pt),
    radius: 2pt,
    it,
  )

  // Block quotes: indented with a thin rule. The spacing matches paragraphs,
  // so a heading above a quote keeps its gap as it does above a paragraph.
  show quote.where(block: true): it => block(
    above: 0.8em,
    below: 0.8em,
    inset: (left: 10pt, y: 2pt),
    stroke: (left: 1.2pt + luma(65%)),
    it.body,
  )

  body
}
