# PDF to Markdown benchmark (2026-12-28)

Input: a private, born-digital `test.pdf` of 11 A4 pages in Vietnamese with
mathematical notation, vector figures and tables. Its content is deliberately not
reproduced here. Machine: i7-12700KF, 32 GB, RTX 4060,
Windows 11. Everything ran locally; the PDF was not uploaded anywhere.

**Verified** means reproduced here. **Hypothesis** and **not tested** are labelled.

## Summary

- **AnyDoc's bad Vietnamese is caused by a bug in its PDF library, not by the
  PDF.** `pdf-inspector` treats a spaced dot leader (`. . . . .`, as on form
  fill-in lines) as garbled text. Pages 1 and 5 are flagged, and the wrapper
  then reads them with **Windows OCR in `en-US`**. Windows OCR here has no
  Vietnamese recognizer.
- A one-line patch removes the fallback: Vietnamese word recall on the whole
  document goes from 84.6% to 100%.
- For this born-digital file, **bundled Weavon** is the best practical choice:
  0.025 s, 7 MB of memory, correct Vietnamese, all reference-grid rows. It is weak on
  formulas and writes no headings or images.
- **MinerU** is the only tool that rebuilt every checked formula as LaTeX. It
  needs gigabytes, and it dropped diacritics in some lines.
- Recommendation: use Weavon for PDFs with a text layer, keep a fixed AnyDoc for
  scanned pages, and do not bundle an ML converter.

## 1. The document

Verified with `pdfinfo`, `pdffonts`, `pdfimages` and page renders:

- Born-digital, not scanned. `pdfimages -list` shows **no raster images**; every
  figure is vector drawing.
- Pages 1–8 use TeX fonts (VNR Vietnamese Computer Modern, CM maths) as embedded
  Type 1 subsets; pages 9–11 use TrueType fonts. All fonts report a `ToUnicode`
  map.
- Poppler's extraction is NFC, with no combining marks, U+FFFD or private-use
  characters. Font encoding and normalization are **not** the problem.
- Created by Adobe Acrobat Pro DC; untagged.

## 2. Why AnyDoc performs worse (confirmed)

### Pipeline

`ImportManager` sends `.pdf` to `fastmd-anydoc.exe`. **FastMD never uses Weavon
for PDF**, and Weavon's `--compat=pandoc` mode (used by the import fallback)
rejects PDF input. The better Weavon result comes from its native CLI.

1. `anydoc 0.2.5` calls `pdf-inspector` (locked at 1.17.0).
2. `analyze_text_quality` runs `is_cid_garbage` → `is_garbage_text` on **each text
   item**: 50 or more counted characters, under half alphanumeric, means garbage.
3. `.`, `_`, `·` are exempt only in runs of **3 or more consecutive** characters.
   Spaces are not counted but still break the run, so `. . . . .` is not exempt.
4. One such item marks the page `suspected_garbled_text`.
5. AnyDoc returns `NeedsOcr` for the whole document.
6. FastMD's wrapper (`ocr.rs`) keeps native text for unflagged pages and OCRs the
   flagged ones with `OcrEngine::TryCreateFromUserProfileLanguages()`.

### Evidence

`probe/` on `test.pdf`:

```
page 1 item: 52 visible, 0 alphanumeric: . . . . . . . . . .
page 1 item: 62 visible, 0 alphanumeric: . . . . . . . . . .
page 5 item: 52 visible, 0 alphanumeric: . . . . . . . . . .
page 5 item: 62 visible, 0 alphanumeric: . . . . . . . . . .
detector_flags(1-based)=[1, 5]   reasons: suspected_garbled_text
```

Bundled wrapper: `{"ocrPages":2,"ocrLanguage":"en-US"}`.

Minimal cases (`repro/make_repro.py`: one ASCII page in Helvetica):

| Extra line on a clean page | Flagged, then OCR'd |
|---|---|
| none | no |
| 120 contiguous dots | no |
| 44 spaced dots | no |
| 48, 52 or 80 spaced dots | **yes** |

The bug is therefore independent of Vietnamese. It hits any language; Vietnamese
suffers most because the OCR fallback cannot write it.

### OCR language

`ocr_languages.ps1` on this machine: available `en-US` only, profile engine
`en-US`, `IsLanguageSupported(vi-VN) = False`. **Hypothesis:** Windows offers no
Vietnamese OCR pack at all, so other machines behave the same. I found no official
list to confirm it.

### Upstream

- AnyDoc 0.2.5 is the latest release. Its Python wheel fails the same file with
  `NeedsOcrError: pages 1, 5 of 11 need OCR`.
- `pdf-inspector` 1.27.2 (latest crate) flags the same pages and the same minimal
  cases.
- I found no upstream report of this trigger.
  [pdf-inspector #528](https://github.com/firecrawl/pdf-inspector/issues/528) is a
  different false `suspected_garbled_text`;
  [anydoc #153](https://github.com/firecrawl/anydoc/pull/153) proposes keeping the
  readable pages. `fix/UPSTREAM_ISSUE.md` is a draft, **not filed**.

### Fixes tested

| Approach | Result |
|---|---|
| Patch `is_garbage_text` to ignore whitespace (`fix/spaced-dot-leaders.patch`) | `ocrPages: 0`, VI recall 100%, 0.065 s instead of 0.8 s |
| No patch: take `process_pdf_mem().markdown`, which AnyDoc discards | **Byte-identical** to the patched output |
| Another OCR language in Windows | Not possible here (no Vietnamese) |
| Upgrade `pdf-inspector` | Does not help |

The patch leaves the crate's library tests unchanged: 1015 pass and the same 14
fail with and without it (those 14 also fail unpatched from the published crate).

### Defects that remain after the fix

- **Exponents and primes are torn out of place.** They are written ahead of the
  paragraph, so the expression left behind loses its power or prime. This
  silently changes the maths.
- **One large grid table is corrupted**: whole columns are packed into
  single cells; 53 of 70 rows survive.

## 3. Method

- `ground_truth.json`: 35 phrases, 44 question numbers, 4 data-table rows,
  transcribed by hand from page renders, independent of every tool. It and
  `formula_scores.json` quote the document, so both stay local and untracked.
- **VI recall / precision**: multiset of words with Vietnamese letters, against
  Poppler's text. Poppler therefore scores 100% by construction.
- **Key rows**: 70 rows of grid tables rebuilt from word positions.
- **Formulas**: six, judged by me from the raw output (`formula_scores.json`).
- **Time**: median of 3 runs, new process each time, model downloads blocked
  (`HF_HUB_OFFLINE=1`; this is not a network sandbox). Warm file cache, not a cold
  boot. Formula enrichment and scanned runs are single runs.
- **1-page s**: the same command on a tiny one-page PDF, as a startup-latency
  measure.
- **Memory**: summed peak working set (50 ms sampling) and Job Object peak commit
  for the process tree. GPU memory was not measured.
- Raw outputs are in `outputs/` (not committed), unedited.

### Versions

AnyDoc 0.2.5 (pdf-inspector 1.17.0), Weavon 0.3.3, MarkItDown 0.1.10, PyMuPDF4LLM
2.3 (PyMuPDF 2.3, layout 2.3), Docling 2.159.2, Marker 2.2.1 (Surya 0.24.1),
MinerU 4.5.6, Poppler 26.12.0, Tesseract 5.5.6 with `tessdata_best` vie+eng.
Python 3.12.12, torch 2.11.0+cu128. Full lists: `environments/`. Exact commands:
`results/measurements*.json`.

## 4. Results: the original PDF

| Config | VI recall | VI prec. | Phrases /35 | Questions /44 | Key rows /70 | Formulas /12 | Time s | 1-page s | Peak RSS MB |
|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|
| anydoc-bundled | 84.6% | 91.4% | 20 | 32 | 47 | – | 0.80 | 0.02 | 167 |
| anydoc-patched | 100% | 100% | 34 | 44 | 53 | 3 | 0.07 | 0.02 | 13 |
| weavon-default | 99.2% | 100% | 35 | 44 | 70 | 6 | 0.025 | 0.008 | 7 |
| weavon-gfm | 99.2% | 100% | 35 | 44 | 70 | – | 0.025 | 0.009 | 7 |
| markitdown | 99.2% | 99.8% | 35 | 44 | 70 | 6 | 1.07 | 0.53 | 104 |
| pymupdf4llm-default | 80.9% | 84.5% | 16 | 44 | 70 | – | 5.8 | 1.1 | 329 |
| pymupdf4llm-ocr-vie | 82.1% | 81.7% | 16 | 44 | 70 | – | 6.5 | 1.0 | 339 |
| docling-default-cpu | 98.8% | 100% | 35 | 44 | 70 | – | 32.8 | 8.0 | 2550 |
| docling-native-cpu | 98.8% | 100% | 35 | 44 | 70 | – | 26.0 | 7.7 | 2375 |
| docling-native-gpu | 98.8% | 100% | 35 | 44 | 70 | 3 | 13.5 | 8.0 | 2203 |
| docling-formula-cpu | 98.8% | 100% | 35 | 44 | 70 | 8 | 975 | – | 4285 |
| docling-tesseract-vie (forced OCR) | 91.3% | 97.2% | 26 | 31 | 21 | – | 46.7 | 8.8 | 2594 |
| marker-noocr-cpu | 96.3% | 99.6% | 30 | 44 | 68 | 3 | 6.9 | 4.9 | 839 |
| marker-default-cpu | 93.0% | 95.4% | 24 | 42 | 69 | 7 | 14.2 | 4.9 | 961 |
| mineru-flash | 96.5% | 99.7% | 34 | 44 | 70 | – | 8.6 | 1.8 | 1076 |
| mineru-basic-cpu | 97.7% | 99.2% | 34 | 43 | 70 | – | 26.3 | 4.0 | 3666 |
| mineru-basic-gpu | 97.7% | 99.1% | 34 | 44 | 70 | **12** | 11.4 | 4.7 | 2451 |
| mineru-standard-gpu | 97.7% | 99.0% | 34 | 44 | 70 | **12** | 15.7 | 8.2 | 2380 |
| mineru-basic-ocr-gpu (forced OCR) | 35.8% | 62.6% | 1 | 44 | 56 | – | 14.6 | 4.8 | 2472 |
| poppler | 100%* | 100%* | 35 | 44 | 46 | – | 0.05 | 0.015 | 8 |
| poppler-layout | 100%* | 100%* | 35 | 44 | 70 | – | 0.05 | 0.015 | 8 |
| tesseract-vie-eng | 86.8% | 96.9% | 25 | 26 | 0 | – | 19.9 | 0.7 | 206 |

\* By construction. "–": formulas not judged. The four data-table rows were found
by every configuration except `poppler` (3/4). Commit sizes, `weavon-extract`,
`weavon-ocr-tesseract`, `pymupdf4llm-images`, `marker-default-gpu` and
`docling-default-gpu` are in `results/summary.md`.

Failures: upstream AnyDoc (`NeedsOcr`); Docling formula enrichment on CUDA
(`No module named 'triton'`; it works on CPU).

### Quality notes

- **Silent number corruption, Marker default:** digits changed inside fractions.
  It re-reads clean pages with OCR and also introduced misspellings.
- **MinerU** lost diacritics in some formula-heavy lines even on its default path.
- **PyMuPDF4LLM** joins adjacent Vietnamese words.
- **Weavon** drops running footers and writes no headings. Fractions are
  scattered over several lines, which can mislead.
- **Weavon default** output uses Pandoc grid tables, which FastMD's MD4C preview
  does not parse. Use GFM; that output has many spurious layout tables around
  figures and fractions.
- **MarkItDown** turns multi-column regions into large sparse tables (81 table
  separators; unreadable as Markdown although the text is right).
- **Docling** without formula enrichment writes `<!-- formula-not-decoded -->`
  and drops that content.
- **Figures:** MinerU embeds them as base64 (229 KB Markdown); PyMuPDF4LLM can
  write image files; the others gave none. There are no raster images to extract,
  so `--extract-media` in Weavon yields nothing.

## 5. Results: simulated scan

`make_scanned.py`: 200 dpi grayscale, ±0.6° skew, noise, JPEG. This is **one
synthetic scan**, not a real scanner or phone photo.

| Config | VI recall | VI prec. | Phrases /35 | Questions /44 | Key rows /70 | Time s |
|---|--:|--:|--:|--:|--:|--:|
| docling-tesseract-vie | 91.2% | 98.2% | 23 | 29 | 13 | 48.6 |
| mineru-standard-gpu (VLM) | 90.4% | 95.5% | 28 | 44 | 58 | 43.4 |
| marker-default-cpu | 88.0% | 95.2% | 25 | 42 | 49 | 14.2 |
| tesseract-vie-eng | 88.0% | 97.5% | 22 | 31 | 0 | 25.5 |
| weavon-ocr-tesseract | 88.0% | 97.5% | 22 | 31 | 0 | 27.3 |
| pymupdf4llm-ocr-vie | 84.0% | 96.4% | 25 | 30 | 0 | 43.1 |
| mineru-basic-gpu | 33.6% | 51.5% | 1 | 43 | 56 | 15.9 |
| docling-default-gpu (RapidOCR) | 32.8% | 52.8% | 1 | 38 | 56 | 21.4 |
| anydoc-bundled (Windows OCR en-US) | 0.6% | 1.3% | 0 | 0 | 3 | 2.6 |
| weavon, markitdown, pymupdf4llm default, poppler | ~0% | – | 0 | 0 | 0 | – |

Vietnamese OCR needs a Vietnamese model. Tools that returned nothing exit with
code 0; Weavon at least warns `W_PDF_SCANNED_PAGE_NEEDS_OCR` per page.

## 6. Footprint, platforms, licences

| Tool | Disk (MB) | Models (MB) | Licence | Windows ARM64 |
|---|--:|--:|---|---|
| AnyDoc wrapper | 10 | 0 | MIT | Built and bundled |
| Weavon | 16 | 0 | MIT OR Apache-2.0 | Built and bundled |
| Poppler + Tesseract (conda env) | 608 | 37 | GPL (Poppler); Apache-2.0 | Not checked |
| MarkItDown | 175 | 0 | MIT | Likely (wheels exist) |
| PyMuPDF4LLM | 213 | 0 | PyMuPDF **AGPL-3.0 or commercial**; layout package declares none | Likely |
| Docling | 5003 | ~1200 shared with Marker | MIT code; model terms vary | No torch wheel on PyPI |
| Marker | 4805 | (shared) | Apache-2.0 code; Surya weights modified OpenRAIL-M, free under $5M | No torch wheel on PyPI |
| MinerU | 4801 | 1617 | Apache-2.0 plus terms (100M MAU / $20M a month; attribution for online services) | No torch wheel on PyPI |

Disk sizes include CUDA torch where present; CPU-only builds would be smaller
(not measured). The Tesseract figure is a whole conda environment, not a minimal
redistribution. **Nothing was run on ARM64 hardware.**

### Security and maintenance

- Weavon and AnyDoc are single native processes; Weavon offers `--sandbox`.
- The Python tools bring hundreds of packages and fetch models at first run.
  Docling's CUDA formula run also downloaded Python kernel code from Hugging Face
  (`kernels-community/liger-kernels`) and imported it.
- MinerU 4 has a `--remote` option that uploads documents to mineru.net, and
  telemetry. Neither was used (`MINERU_TELEMETRY_DISABLED=1`).
- Marker's full VLM mode needs Docker or llama.cpp; **not tested**. Its results
  here are the in-process fallback.

## 7. Recommendations

### Ranking for this document

My judgement from the tables and outputs, not a computed score.

1. MinerU basic/standard: best structure and formulas; diacritic drops; very heavy.
2. Weavon: best text and tables for the cost; weak maths layout.
3. MarkItDown: accurate text, unreadable layout tables.
4. Docling: good text; formulas missing unless very slow enrichment.
5. Marker: LaTeX output, but silent wrong numbers in default mode.
6. AnyDoc patched: fast, misplaces exponents, one broken table.
7. PyMuPDF4LLM: joined words.
8. AnyDoc bundled: two pages unreadable.

| Category | Choice |
|---|---|
| Best overall quality | MinerU (basic or standard, GPU) |
| Best lightweight offline | Weavon |
| Best for Vietnamese (born-digital) | Weavon |
| Best for scanned PDFs | MinerU standard for structure; Tesseract `vie` for a small install |
| Best for FastMD | Weavon for text PDFs + fixed AnyDoc for scans |

### What to do in FastMD

Steps 1–3 were implemented after this benchmark; see "PDF routing" and
"Upgrading AnyDoc" in `dev-docs/BUNDLED_TOOLS.md`. The implementation detects the
text's script rather than only Vietnamese letters, and marks each unread page.

1. **Fix AnyDoc first** (small, high value). Vendor the patch through
   `[patch.crates-io]` and file it upstream. Add the four minimal cases to the
   wrapper's tests.
2. **Never OCR in a language the text is not in.** In the wrapper, if the native
   text holds Vietnamese letters and the recognizer is not Vietnamese, keep the
   native whole-document Markdown and say which pages may be incomplete. This is a
   heuristic: a truly garbled layer could slip through.
3. **Route text PDFs to Weavon**, without `--compat`:

   ```
   weavon --sandbox INPUT -f pdf -t gfm+tex_math_dollars-tex_math_gfm-raw_html
          --wrap=none --eol=lf --lua-filter=filter.lua
   ```

   Verified: it runs with the current import filter; a non-PDF exits 64. If stderr
   reports `W_PDF_SCANNED_PAGE_NEEDS_OCR`, fall back to AnyDoc, which mixes native
   and OCR text per page (step 1 is required for that to be safe).
4. **Before switching the default**, run both on a wider set: two-column papers,
   Word exports, forms, encrypted and mixed files. One document cannot settle it.
5. **Vietnamese scans** have no good built-in answer. Options: tell the user
   Windows cannot read them, or use a user-installed Tesseract (as Typst is used
   today) through `weavon extract --ocr` (88% VI recall here).
6. **Do not bundle** Docling, Marker, MinerU or PyMuPDF4LLM: size, ARM64,
   licensing and startup time all rule them out for FastMD. MinerU suits users who
   need maths and install it themselves.

Trade-off to accept with step 3: AnyDoc (patched) writes headings (10) and keeps
page footers; Weavon writes no headings and drops footers, but keeps most exponents
in place and every reference-grid row.

## 8. Limitations

- One document, one synthetic scan, one machine.
- I wrote the ground truth and judged the formulas; no second reviewer.
- Text metrics ignore layout; figure fidelity was only counted, not compared.
- No tool was tuned beyond the listed options. Not tested: Marker VLM, MinerU
  "advanced" tier, Docling VLM pipeline and EasyOCR Vietnamese, CPU-only torch.
- `setup.ps1` was fixed after its first run (the Tesseract `tsv` config, skipping
  an existing `native` environment) and has not been re-run from empty.
