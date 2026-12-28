# Draft issue for firecrawl/pdf-inspector (not filed)

**Title:** Spaced dot leaders (`. . . .`) mark a clean page `suspected_garbled_text`

A born-digital page with a form fill-in line of 48 or more *spaced* dots is
flagged for OCR and returns empty Markdown. Contiguous dots (`......`) and 44 or
fewer spaced dots are fine. Reproduced on 1.17.0 and 1.27.2.

Cause: `is_garbage_text` exempts leaders only when `.`, `_` or `·` repeat 3 or
more times *consecutively*. Whitespace is skipped by the counters but still
breaks the run, so every spaced dot counts as non-alphanumeric.
`text_span_decoding_issue_kind` applies this to single text items, so one TeX
`\dotfill` line condemns the page.

Impact: AnyDoc turns any flagged page into `NeedsOcr` for the whole document.

Repro: `python make_repro.py out/` (ASCII, Helvetica, no ToUnicode subtleties);
compare `out/spaced-dots-44.pdf` with `out/spaced-dots-48.pdf`.

Suggested fix: `spaced-dot-leaders.patch` (drop whitespace before run detection).
