# PDF conversion benchmark

Findings: [`REPORT.md`](REPORT.md). Research only; nothing here is built into FastMD.

## Reproduce

Needs PowerShell 7, `uv`, `cargo`, the bundled tools in `tools\`, several GB of
downloads and about 20 GB of disk. `$W` is any folder outside the repository.

```powershell
$W = 'D:\pdfbench'
cargo build --release --locked --manifest-path ..\..\tools\anydoc-wrapper\Cargo.toml  # fetches the crates
.\setup.ps1 -Work $W
.\build_patched.ps1 -Work $W
$py = "$W\envs\harness\Scripts\python.exe"

# First pass downloads models (MinerU: mineru-kit models download --tier standard,
# with MINERU_HOME=$W\models\mineru-home). Then measure offline:
& $py run_benchmark.py --pdf ..\..\test.pdf --work $W --offline
& $py make_scanned.py ..\..\test.pdf $W\test-scanned.pdf
& $py run_benchmark.py --pdf $W\test-scanned.pdf --work $W --offline --runs 1 `
    --label measurements-scanned --outputs outputs\scanned

$eval = "$W\envs\pymupdf4llm\Scripts\python.exe"
$poppler = "$W\envs\native\Library\bin\pdftotext.exe"
& $eval evaluate.py --pdf ..\..\test.pdf --poppler $poppler
& $eval evaluate.py --pdf ..\..\test.pdf --poppler $poppler --outputs outputs\scanned --label=-scanned
```

`--only REGEX` limits the configurations. `docling-formula-cpu` takes about 16
minutes per run. Startup latency: the same command on any one-page PDF with
`--label startup`.

Root cause only: `python repro\make_repro.py OUT`, then
`cargo run --release --manifest-path probe\Cargo.toml -- OUT\spaced-dots-48.pdf`.

## Layout

| Path | Contents |
|---|---|
| `outputs/` | Raw, unedited converter output and logs (not committed) |
| `results/` | Measurements, scores, summary tables |
| `ground_truth.json`, `formula_scores.json` | Hand-made reference and judgements; they quote the input, so they are not committed. Format: `ground_truth.example.json` |
| `probe/`, `repro/`, `fix/` | Root-cause probe, minimal cases, patch, draft issue |
| `environments/` | Package versions |
