# Updating the bundled external tools

FastMD bundles two external tools. Neither binary is committed to git (the
repo's `*.exe` rule excludes them); both are produced by
`scripts\sync-bundled-tools.ps1` at packaging time.

| Tool       | What it powers            | Where it comes from                                  |
| ---------- | ------------------------- | ---------------------------------------------------- |
| **Weavon** | Export DOCX/EPUB/RTF/ODT/LaTeX/Plain Text; Import of formats AnyDoc cannot read | Official x64 release; ARM64 built from the pinned upstream source |
| **AnyDoc** | File ▸ Import as Markdown | A crates.io **library**, compiled into our own wrapper (`tools/anydoc-wrapper/`) with `cargo` |

Weavon x64 is downloaded; Weavon ARM64 and AnyDoc are built locally.

### The document converter

FastMD runs `tools\weavon\weavon.exe --compat=pandoc ...` from
`ExportManager::exportViaConverter()` (`src/ExportManagerConverter.cpp`).
`--compat=pandoc` selects Weavon's Pandoc-compatible command line and
Pandoc-flavoured Markdown reader, which is the dialect FastMD writes. The
executable is the only converter FastMD looks for: there is no Pandoc fallback,
no `PATH` lookup and no preference, so a missing file is reported as a broken
installation. Releases before the Weavon migration bundled Pandoc 3.14 at
`tools\pandoc\`; `scripts\sync-bundled-tools.ps1` and the CMake post-build step
delete that folder from old build trees.

Weavon is MIT OR Apache-2.0. Its release archive carries `LICENSE-MIT`,
`LICENSE-APACHE`, `THIRD_PARTY_NOTICES.md`, `THIRD_PARTY_LICENSES.html` and
`third_party/`; the sync copies all of them into `tools\weavon\` and packaging
ships them beside the executable. The reference documents in
`resources/docx/`, `resources/odt/` and the RTF template are still derived from
Pandoc's own data files, which is why Help ▸ Licenses keeps a separate
"Pandoc reference documents" (GPL-2.0-or-later) entry.

### Import fallback

AnyDoc converts every extension in `ImportManager::supportedExtensions()`.
`ImportManager::weavonReader()` maps the further extensions Weavon reads to a
`-f` reader; any other file still goes to AnyDoc, which sniffs content. A
failed conversion is never retried with the other tool, except for PDF (below).
Insert ▸ Content from File uses only the AnyDoc list.

### PDF routing

`ImportManager` first runs the AnyDoc wrapper with `--route-text-pdf`
(`tools/anydoc-wrapper/src/pdf.rs`):

- **Every page with content has a reliable text layer:** the wrapper writes
  nothing and replies `"route":"text"`; Weavon converts the file (`--sandbox`,
  `-f pdf`, the same Lua filter and temporary folder, no `--compat=pandoc`,
  which has no PDF reader). If Weavon fails, returns nothing, or reports
  `W_PDF_SCANNED_PAGE_NEEDS_OCR`, AnyDoc converts it instead. A timeout or
  cancellation is final.
- **Any page needs OCR** (scanned or mixed): AnyDoc handles the whole document,
  one source per page. Every page is checked, because AnyDoc alone reports no
  error for image-only pages in a mostly-text PDF. Pages that draw nothing are
  ignored.
- A page neither source can read is marked in the Markdown, counted in
  `skippedPages`, and reported to the user. It is never dropped silently.

OCR language: detected from the text of the pages that need no OCR, and only a
recognizer that can read that script is used. Latin text is not one language:
Vietnamese needs a `vi` recognizer, text recognised as English prefers `en`, and
any other Latin text takes the user's Latin recognizer. The user is told which
language was used whenever it is not certain: unidentified Latin, Cyrillic,
Arabic, Devanagari or Chinese text, an English document with no `en`
recognizer, or a fully scanned one. With no suitable recognizer, text pages are
still imported and scanned pages are marked.

Weavon runs as `--compat=pandoc --sandbox` from an empty temporary folder, with
`resources/import/fastmd-import.lua` (a Qt resource) cleaning the result. Keep
`--sandbox`: without it 0.3.3 copies local files into the output (LaTeX `\input`,
reST/Org includes, man `.so`) and fetches HTML iframes. UTF-16 input is
transcoded first because Weavon reads it as Latin-1. After a Weavon bump run
`ImportConversionTest`, and compare `--list-input-formats` with the map.

Deliberately unmapped: Markdown dialects, `.xml`, `.json`, `.asc`, man section
numbers, and bibliography formats (no body text).

### Typst (not bundled)

*Professional PDF (Typst)* uses Weavon's `typst` writer with
the Lua filters in `resources/typst/` and compiles with a Typst the user
installed (minimum 0.15.1; `winget install typst` is offered). Typst is never
bundled, downloaded or pinned. `fastmd-typst.lua` and `resources/typst/fastmd-template.typ`
are adapted from the md2pdf project's filter and template, with the same logic; packaging
copies `resources/typst/` next to the executable like the other export styling.

### Professional PDF fonts (bundled)

`resources/typst/fonts/` holds the static OTF files of
[STIX Two](https://github.com/stipub/stixfonts) 2.13 b171 (`zipfiles/static_otf.zip`
at tag `v2.13b171`: Text Regular, Italic, Medium, MediumItalic, SemiBold,
SemiBoldItalic, Bold, BoldItalic, and Math Regular) and
[Source Sans 3](https://github.com/adobe-fonts/source-sans) 3.052R
(`OTF-source-sans-3.052R.zip`: Regular, It, Medium, MediumIt, Semibold,
SemiboldIt, Bold, BoldIt), each with its upstream licence file (`OFL.txt`,
`LICENSE.md`, SIL OFL 1.1; also in `resources/licenses/` for Help ▸ Third-Party
Licenses). Static rather than variable fonts: Typst 0.13 reads only the default
instance of a variable font, so bold would be synthesized. DejaVu Sans Mono,
Libertinus Serif, New Computer Modern and New Computer Modern Math are embedded
in the official Typst CLI (0.13.1 and 0.15.1 checked) and are not duplicated;
the Typst Built-in profile uses only those. Size: 17 font files, 5.63 MB (about 3.6 MB
zipped). The fonts are only passed to Typst with `--font-path` during export;
they are never installed or loaded at startup. To update, replace the files from
the upstream release archives, keep the file names, and update the versions in
`LicensesDialog.cpp`, the README credits and `docs/licenses.html`.

### URL import

AnyDoc 0.2.5 has no HTML reader. The same wrapper runs a separate offline
path using dom_smoothie (Readability extraction), dom_query (HTML5 parsing and Markdown), url (link resolution)
and encoding_rs (character sets). Rebuild both targets after wrapper edits
with the sync commands below and `-Force`. Run `cargo test --locked` inside
`tools/anydoc-wrapper`. Qt Network handles HTTP and HTTPS in FastMD, with
a 30-second deadline for each of download and conversion. The helper reads
the final URL and charset on two lines followed by raw HTML on stdin in
`--web-main` or `--web-full` mode. Stdout is UTF-8 Markdown. Exit 2 indicates
a size limit. The file protocol is unchanged.

Math is protected before anything can escape or remove it (`src/math.rs`).
Right after parsing, each expression is replaced by an alphanumeric
placeholder whose prefix does not occur in the page or URL, so it survives
script and hidden-node removal, Readability and Markdown escaping in both
modes. Sources: text `\(...\)`, `\[...\]`, `$$...$$` and Pandoc-rule
`$...$` outside `pre`/`code`/`kbd`/`samp`/`textarea` (partner delimiter in the
same text node); `script[type^="math/tex"]` (`mode=display` is display; the
`.MathJax*` typeset copies are then removed); KaTeX `.katex-display`/`.katex`
and `<math>` with an `application/x-tex` (or `TeX`) annotation, replacing the
whole node so the visible copy is not duplicated. One linear scan after
serialization writes `$tex$`, or `$$`/tex/`$$` on their own lines (keeping
quote and list indentation) when display math stands alone. The TeX is copied
verbatim; inline math is trimmed and kept on one line, and display math drops
whitespace-only lines. A payload containing `$`, ending in `\`, or (inline)
followed by a digit falls back to unescaped `\(...\)`/`\[...\]`. MathML
without TeX, AsciiMath scripts and math images keep the generic conversion.
Delimiters split across elements and `|` inside math in table cells are not
handled.

The crate notices are in `resources/licenses/anydoc-helper-crates.txt`. They
are shown in Help ▸ Third-Party Licenses and packaged beside the helper as
`THIRD_PARTY_LICENSES.txt`. Regenerate them whenever `tools/anydoc-wrapper/Cargo.lock`
changes. The list is the crate set `cargo tree --locked -e normal --prefix none`
reports for `x86_64-pc-windows-msvc` and `aarch64-pc-windows-msvc`, and each
licence text and copyright line is taken from the crate's own files. Keep
the Readability attribution (dom_smoothie) and the MPL-2.0 source pointers.

### Why AnyDoc is not downloaded like Weavon

AnyDoc *does* have a GitHub releases page, and it looks like it should work the
same way — it doesn't. Checked at v0.2.4, the release assets are:

- 7 × `anydoc.<platform>.node` — Node.js N-API native addons
- 7 × `firecrawl_anydoc-*.whl` — Python wheels
- 1 × source tarball

There is **no standalone executable**. The `npx @firecrawl/anydoc` CLI in the
project's README is a Node package that loads `anydoc.win32-x64-msvc.node`, so
using it would mean shipping Node — one of FastMD's hard exclusions (AGENTS.md
Rule 1). Compiling the crate into our own wrapper is what keeps the importer
native and Node-free. Do not "simplify" this into a download step.

The releases page is still the best place to *watch* for new versions;
`-Check` below reads it for you.

---

## The routine update

### 0. Is there a new version?

```powershell
.\scripts\sync-bundled-tools.ps1 -Check
```

Reads both upstream release feeds and reports what you have pinned against
what's available. Changes nothing.

```
  Weavon  0.3.3 is current.
  AnyDoc  0.2.5 is current.
```

### 1. Change one number

Open **`scripts\sync-bundled-tools.ps1`** and edit the param block at the top:

```powershell
[string]$WeavonVersion = "0.3.3",   # https://github.com/weavon/weavon/releases
[string]$WeavonArchiveSha256 = "a163fe04...", # SHA256SUMS.txt of that release
[string]$WeavonCommit = "39604831f1d3eed8cd201f3ef252cf891015748b",
[string]$AnyDocVersion = "0.2.5",   # https://crates.io/crates/anydoc/versions
```

A Weavon bump changes the version, source commit, and SHA-256 of
`weavon-v<version>-x86_64-pc-windows-msvc.zip`, copied from the release's
`SHA256SUMS.txt`. The sync refuses an archive whose hash differs and leaves the
installed copy alone.

This is the only place these versions are written. Do not edit them in
`build-and-create-portable-app.ps1`, in `Cargo.toml`, or in the Licenses
dialog — all three are updated for you.

### 2. Run it

```powershell
.\scripts\sync-bundled-tools.ps1
```

You can limit it to one tool or force a refetch:

```powershell
.\scripts\sync-bundled-tools.ps1 -Tool weavon
.\scripts\sync-bundled-tools.ps1 -Tool anydoc -Force
```

It is idempotent: when the pinned version is already in place it prints one
line and exits, so it costs nothing on a normal release build.

What it does:

- **Weavon** — downloads `weavon-v<version>-x86_64-pc-windows-msvc.zip`,
  verifies its SHA-256 against the pinned value, installs `weavon.exe` and its
  licence and notice files to `tools\weavon\`, verifies that
  `weavon.exe --version` reports the version you asked for, and removes a
  legacy `tools\pandoc\` folder.
  For `-Architecture arm64`, it additionally fetches the annotated tag, checks
  that it resolves to the pinned commit, and builds its unmodified source with
  the upstream `Cargo.lock` into `tools\weavon-arm64\`. The build cache is
  `build-weavon-source/`; neither it nor the x64 executable ships in ARM64
  packages. Each package contains one executable at `tools/weavon/weavon.exe`.
- **AnyDoc** — rewrites the `anydoc = "=x.y.z"` pin in
  `tools\anydoc-wrapper\Cargo.toml`, then builds the requested explicit Rust
  target: x64 uses `x86_64-pc-windows-msvc`; Arm64 uses
  `aarch64-pc-windows-msvc`. The outputs are installed at
  `tools\anydoc\x64\fastmd-anydoc.exe` and
  `tools\anydoc\arm64\fastmd-anydoc.exe`, respectively, with a separate
  `SHA256.txt` beside each. `VERSION.txt` stays shared because the pinned crate
  version is shared.
- **Both** — updates their version metadata and SHA-256 files (AnyDoc keeps a
  shared `VERSION.txt` plus one hash per architecture; packaging re-verifies
  those hashes), and regenerates
  `src\BundledToolVersions.h`, which is what Help ▸ Licenses displays.

### 3. Build, smoke-test, commit

```powershell
.\scripts\build.ps1
```

Then check the tool you touched — for Weavon, build and run
`ConverterExportTest` (below); for AnyDoc, import a `.docx` — and commit the
files the sync changed. Build both AnyDoc targets
before a release:

```powershell
.\scripts\sync-bundled-tools.ps1 -Tool anydoc -Architecture x64
.\scripts\sync-bundled-tools.ps1 -Tool anydoc -Architecture arm64
```

```
tools/weavon/VERSION.txt          tools/anydoc/VERSION.txt
tools/weavon/SHA256.txt           tools/anydoc/x64/SHA256.txt
tools/weavon/THIRD_PARTY_*        tools/weavon/third_party/licences/*
tools/weavon/LICENSE-*            tools/weavon/NOTICE.txt
                                  tools/anydoc/arm64/SHA256.txt
                                  tools/anydoc-wrapper/Cargo.toml
                                  tools/anydoc-wrapper/Cargo.lock
src/BundledToolVersions.h
scripts/sync-bundled-tools.ps1
```

A Store release (`scripts\build-store-release.ps1`, also available through the
legacy `build-all-and-publish-to-github.ps1` wrapper) runs the sync first, so it also picks up a version bump on its own — step 1 above is still
the only edit you make.

---

## Requirements

- **Weavon x64** needs only a network connection. ARM64 additionally needs
  Git, the Rust version named in upstream's `rust-toolchain.toml` (1.99.1 for
  v0.3.3) with the `aarch64-pc-windows-msvc` target, and the MSVC
  ARM64 cross compiler and Windows SDK. No Rust tooling ships to users.

  The ARM64 sync uses upstream v0.3.3 commit
  `39604831f1d3eed8cd201f3ef252cf891015748b`, default features, and the
  `dist` profile. It sets `WEAVON_ZOPFLI=1` and `RUSTFLAGS` to
  `-Cllvm-args=-homogeneous-prolog-epilog -Cllvm-args=-machine-outliner-reruns=1 -C target-feature=+crt-static -C link-arg=/DELAYLOAD:ws2_32.dll -C link-arg=delayimp.lib -C link-arg=/OPT:REF -C link-arg=/OPT:ICF=5 -C link-arg=/INCREMENTAL:NO -C link-arg=/DEBUG:NONE`, plus `--remap-path-prefix` for the Cargo registry
  and source folder (as upstream does, so the binary does not name the builder's
  profile), then runs:

  ```powershell
  cargo +1.99.1 build --locked --profile dist --target aarch64-pc-windows-msvc -p weavon-cli --bin weavon
  ```

  Default features since v0.3.2 include `pdf-edit`, `office-edit` and `index`,
  which FastMD does not call; they are kept so both architectures ship the same
  program. `build-weavon-source/` must be a git checkout or absent.
  Upstream's own release recipe (`tools/measure/dist_build.py`) also rebuilds
  the standard library with unstable options to shrink the binary; the ARM64
  sync stays on stable Cargo and copies only its link behaviour (static C
  runtime, delay-loaded `ws2_32.dll`).
  The script reads the toolchain from the checked-out source and stops with the
  `rustup toolchain install` command when it is missing. Reassess the release
  workflow and supported targets when upgrading Weavon.
  The ARM64 executable's SHA-256 is recorded in `tools\weavon-arm64\SHA256.txt`.
  Since 0.3.3 the converter links the Visual C++ runtime statically on both
  architectures, so no private `vcruntime140.dll` ships in `tools\weavon\`
  (FastMD keeps its own copy beside `FastMD.exe`). The MSIX validator rejects a
  converter that imports it.

  Packaging checks the executable hash and PE machine type. Re-run
  `sync-bundled-tools.ps1 -Tool weavon -Architecture arm64` after changing
  the tag, commit and x64 archive pin. When upstream ships an ARM64 release,
  the architecture-specific artifact can instead be populated from its
  verified archive. Cross-compilation does not verify ARM64 runtime behavior;
  run `ConverterExportTest` on Windows ARM64 before release.
- **AnyDoc** needs the Rust toolchain ([rustup.rs](https://rustup.rs `winget install Rustlang.Rustup`), 1.88+) and both targets on the toolchain selected for `tools\anydoc-wrapper`:
  `x86_64-pc-windows-msvc` and `aarch64-pc-windows-msvc`. The sync script checks
  that exact selected toolchain and prints the precise `rustup target add ... --toolchain ...`
  command when one is missing.
  Without it the sync prints a warning and skips the wrapper; FastMD builds and
  runs fine, and Import as Markdown reports that the converter is missing. Rust
  is **not** a FastMD build requirement — only a requirement for shipping the
  importer.

---

## What can still go wrong

Most upgrades are boring. These are the ones that aren't.

### Weavon: the download 404s or the hash is refused

The release has no `x86_64-pc-windows-msvc.zip` asset, the version doesn't
exist, or the pinned hash was not updated with the version. Check the
[releases page](https://github.com/weavon/weavon/releases) — the tag carries a
`v` prefix (`v0.3.3`) and `SHA256SUMS.txt` lists the archive hash.

### Weavon: a new version changes output

The sync only checks that the binary *is* the version you asked for. Exports
depend on the compatibility CLI, the Pandoc-Markdown reader, the reference
documents, and the Lua filters in `resources/odt/`. After every bump run the
regression test against the real pipeline:

```powershell
cmake -S . -B build-tests -G Ninja -DCMAKE_BUILD_TYPE=Release -DFASTMD_BUILD_TESTS=ON
cmake --build build-tests --target ConverterExportTest
build-tests\ConverterExportTest.exe
```

(from a shell with the MSVC environment and the Qt `bin` folder on `PATH`).
It exports every format through `ExportManager::exportViaConverter()` with the
arguments `MainWindow` passes and checks styling, math, images (local and
remote), footnotes, EPUB titles and the absence of private temp paths. Set
`FASTMD_EXPORT_PERF_DOCUMENT` to a Markdown file to time and keep its six
exports, and `FASTMD_EXPORT_OUTPUT_DIR` to keep all outputs for inspection.
Also build and run `TypstExportTest`: it checks the Typst writer output against
the md2pdf regression patterns (math environments, decimal commas, table
columns) and compiles it when Typst is installed. Its loopback HTTP fixture
checks Professional PDF's Qt Network image handling and standalone compilation
from the published assets. `FASTMD_TYPST_TEST_KEEP` keeps sample PDFs.

Known differences from the Pandoc 3.14 output FastMD shipped before, all
reviewed: ODT bookmark ids lose Pandoc's `id_` prefix for headings that start
with a digit (links still resolve), a block-level HTML element starts a
`Text body` paragraph rather than `First paragraph`, a list item that ends with
a line break followed by display math keeps one paragraph, RTF keeps typed line
breaks inside unrendered display math as `\line`, an SVG that RTF cannot embed
is named by its extracted path (`[image: media/x.svg]`), and photos are
re-encoded at a different JPEG size.

The ODT filters run only when their respective source markers are present.
Literal markers in code or prose can still trigger a pass. The cost depends on
document structure. In a 1 MiB fixture with roughly 5,500 short paragraphs,
highlighting added about 0.09 s and display-math splitting added about 4.2 s.
Documents without these markers skip both Lua passes and the display-math
preprocessor.

Weavon v0.3.3 uses `curl.exe` from `PATH` (Windows ships one) to download images. Export runs on the
export thread pool. On application shutdown or converter timeout, FastMD stops
the converter and its downloaders and discards staged output. Failed downloads
can still produce a document with missing images. Weavon's warnings are logged
and the GUI currently reports success if the file was produced.

Since v0.3.2 the writers decode `%xx` in image paths, so images in folders or
files with spaces embed in DOCX, ODT and RTF (guarded by
`ConverterExportTest::encodedImagePaths`). The Typst writer decodes web
addresses too, which breaks signed URLs, so `fastmd-typst.lua` escapes `%` in
image sources before the writer sees them; `TypstExportTest` checks the request
that reaches the server. One case changed for the worse, as in Pandoc: a file
literally named with `%20` is found only when referenced as `%2520`.

Checked against v0.3.3 and still needed: the RTF and ODT table patches, the RTF
`<mark>` sentinel, and the `\displaystyle` and `#divider()` handling in
`resources/typst/`. The nested `\frac` rewrite was removed: 0.3.3 brackets
nested fractions itself (guarded by `TypstExportTest`).

Since v0.3.3 (Pandoc 3.15 output) LaTeX, Plain Text, RTF, EPUB and ODT keep the
line breaks inside display math, and metadata keeps source key order.

### Rolling back to Pandoc

Revert the migration commit and run `.\scripts\sync-bundled-tools.ps1 -Tool pandoc`
from that checkout; it reinstalls Pandoc 3.14 at `tools\pandoc\`. Rebuild,
and remove `tools\weavon\` from any build tree (`build\tools\weavon`), since
the old post-build step does not know about it. Never ship both.

### AnyDoc: `cargo build` fails after the bump

The crate moved its API. `tools/anydoc-wrapper/src/main.rs` uses
`Format::from_bytes`, `Format::from_path`, `to_document`, `to_markdown_bytes`,
`Error::code()`, and `Document::assets` — fix whichever moved. This one is loud
and safe: you cannot ship a wrapper that doesn't compile.

### AnyDoc: error codes get renamed — *silent*

`ImportManager::errorMessage()` (`src/ImportManager.cpp`) matches the wrapper's
error codes as **strings**: `unsupported`, `encrypted`, `resourceLimit`,
`outputConflict`, `assetSupportUnavailable`. If upstream renames one, nothing
fails to compile — the user just gets raw untranslated crate English instead of
FastMD's message. Diff the crate's error codes on every bump.

This is not hypothetical: v0.1.6's own release note was *"binding error codes"*
([#25](https://github.com/firecrawl/anydoc/pull/25)), so it is an actively
changing surface. Read the release notes for this specifically.

`needsOcr` is different: the wrapper consumes `ConvertError::NeedsOcr` itself
and reads those pages with Windows OCR (`tools/anydoc-wrapper/src/ocr.rs`), so
renaming that variant fails the build. The wrapper's own codes are
`ocrUnavailable`, `ocrNoText` and `ocrFailed`.

### Upgrading AnyDoc: the patched `pdf-inspector`

The wrapper builds AnyDoc's PDF backend from
`tools/anydoc-wrapper/vendor/pdf-inspector`: the crates.io 1.17.0 sources plus
`patches/pdf-inspector-spaced-dot-leaders.patch`. Without it, a form with spaced
dot leaders (`. . . .`) is judged garbled and sent to OCR. `[patch.crates-io]`
in `Cargo.toml` selects the copy, and the wrapper also names the crate with an
exact version so Cargo cannot pick an unpatched newer release. The trimmed copy
holds `Cargo.toml`, `LICENSE`, `docs/rust-api.md`, `src/` and `external/bcmaps/`.

Cargo only *warns* when a patch goes unused, so two guards exist: the sync
script refuses to build if `Cargo.lock` takes the crate from the registry, and
the `spaced_dot_leaders_are_not_garbled_text` test fails without the fix.

On every AnyDoc bump:

1. Check whether upstream `is_garbage_text` (`src/text_quality.rs`) now ignores
   whitespace between leader characters. If the test passes against the
   registry crate, delete `vendor/`, `patches/`, the `[patch]` and
   `[workspace]` tables, and the guard in `sync-bundled-tools.ps1`.
2. Otherwise find the `pdf-inspector` version the new AnyDoc requires
   (`cargo info anydoc@x.y.z`), replace `vendor/pdf-inspector` with those
   sources, and from the repository root run
   `git apply --directory=tools/anydoc-wrapper/vendor/pdf-inspector tools/anydoc-wrapper/patches/pdf-inspector-spaced-dot-leaders.patch`.
3. Set the same exact version in `Cargo.toml`, run `cargo test`, then the sync
   script for both architectures, then `ImportConversionTest`.
4. Regenerate the crate notices.

`run-tests.ps1` runs `cargo test --locked` after ctest (`-Filter AnyDocWrapper`
for only that); without Rust it warns that they were skipped.

### AnyDoc: new formats appear — *silent*

A new version may support formats that `ImportManager::supportedExtensions()`
doesn't list, which makes them invisible in the Import dialog. That list is the
only place to add them: the Import and Insert file filters and
`handlesExtension()` are all derived from it, and `tests/ImportManagerTest.cpp`
iterates it rather than repeating it. Remove a newly supported extension from the
Weavon map at the same time, so AnyDoc takes it over.

Removing an extension from it has a second effect worth knowing:
`Insert ▸ Content from File…` routes on `handlesExtension()`, so a format that
leaves the list is no longer converted — it is offered to
`loadEditableTextFile()` and inserted verbatim if it decodes as text. That is
correct for a format AnyDoc genuinely dropped, but it is why `rtf` and `csv`
must stay listed even though both are plain text.

### Either: the license text changes

`resources/licenses/weavon-MIT-OR-Apache-2.0.txt`,
`resources/licenses/pandoc-reference-documents-GPL-2.0.txt` and
`resources/licenses/anydoc-MIT.txt` are committed copies. On a bump, confirm
upstream's licence and copyright year still match. Weavon's own licence and
third-party notice files in `tools/weavon/` come from the release archive and
are refreshed by the sync; the two `NOTICE.txt` files are curated by hand and
are deliberately not overwritten.

---

## The upgrade that isn't routine: AnyDoc asset support

Embedded images currently become **alt text** and the bytes are dropped. That is
upstream behavior, not a FastMD choice — `render_image()` in the crate renders
`ImageSource::Asset` as bare alt text, with the comment *"Markdown cannot embed
bytes, and the bytes stay available in `Document::assets`."*

We cannot work around it from outside the crate. `to_document()` hands back a
`Document` whose `assets` and `blocks` are fully public, so the image sources
*could* be rewritten to point at extracted files — but `mod render;` is
**private**, so there is no way to render a modified `Document` back to Markdown.
The only public entry points are `to_markdown`, `to_markdown_bytes` and
`to_document`. Extracting the bytes anyway would just leave orphan files that no
Markdown references.

So the wrapper reports `droppedImages` (the `Document::assets` count) and FastMD
says so in the status bar. Watch for either of these upstream:

- `render` becoming public, or
- an asset-aware serializer entry point.

Either one makes real extraction possible, and that is a code change rather than
a version bump: extract to a `<name>.assets` folder resolved with
`WorkspaceFileOps::uniqueDestinationPath()` (same base name as the `.md`, so
`Report (2).md` pairs with `Report (2).assets`), rewrite the image sources to
URL-encoded relative paths, and drop `droppedImages`. Until then, do not add
`.assets` plumbing that can only ever produce empty folders.
