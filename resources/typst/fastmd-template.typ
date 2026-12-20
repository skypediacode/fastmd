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
  let sans = fonts.sans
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
    header-ascent: 40%,
    header: if settings.header != none {
      fastmd-band(settings.header, sans, rule: "below")
    },
    footer: if settings.footer != none { fastmd-band(settings.footer, sans) },
  )

  // Text and paragraphs: close to Typst's defaults.
  set text(font: body-font, size: body-size, lang: doc.lang)
  set par(justify: justify, first-line-indent: 0pt, leading: 0.65em, spacing: 0.8em)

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
