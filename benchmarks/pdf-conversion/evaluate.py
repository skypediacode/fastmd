"""Score raw outputs (never modified). Needs PyMuPDF (the pymupdf4llm venv).

Usage: python evaluate.py --pdf test.pdf --poppler PDFTOTEXT
Writes results/scores.json and results/summary.md.
"""
import argparse
import collections
import difflib
import html
import json
import pathlib
import re
import subprocess
import unicodedata

import pymupdf

HERE = pathlib.Path(__file__).resolve().parent


def normalize(text):
    text = unicodedata.normalize("NFC", html.unescape(text))
    text = re.sub(r"<!--.*?-->|</?[A-Za-z][^>]*>|!\[[^\]]*\]\([^)]*\)", " ", text, flags=re.S)
    text = re.sub(r"^\s*[+|:\-= ]{3,}\s*$", " ", text, flags=re.M)  # table rules
    text = re.sub(r"[*_|#\\`]", " ", text)
    return " ".join(text.split())


def words(text):
    return re.findall(r"[^\W\d_]+", normalize(text).lower())


def vietnamese(word):
    return any(ord(c) > 127 for c in word) and all(
        c == "đ" or unicodedata.normalize("NFD", c)[0].isascii() for c in word)


def overlap(reference, found):
    return sum(min(n, found[w]) for w, n in reference.items())


def lcs(a, b):
    row = [0] * (len(b) + 1)
    for x in a:
        previous = 0
        for j, y in enumerate(b, 1):
            previous, row[j] = row[j], previous + 1 if x == y else max(row[j], row[j - 1])
    return row[-1]


def answer_key_rows(pdf, first, last):
    """Rows of the grid tables on pages first..last (1-based), from word positions."""
    rows = []
    for page in pymupdf.open(pdf).pages(first - 1, last):
        lines = collections.defaultdict(list)
        for x0, y0, _, y1, word, *_ in page.get_text("words"):
            lines[round((y0 + y1) / 8)].append((x0, word))
        for _, items in sorted(lines.items()):
            tokens = [w for _, w in sorted(items)]
            if len(tokens) >= 5:
                rows.append(" ".join(tokens))
    return rows


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--pdf", required=True)
    parser.add_argument("--poppler", required=True)
    parser.add_argument("--outputs", type=pathlib.Path, default=HERE / "outputs")
    parser.add_argument("--label", default="", help="suffix for the measurement and result files")
    args = parser.parse_args()
    truth = json.loads((HERE / "ground_truth.json").read_text("utf-8"))
    reference_text = subprocess.run([args.poppler, "-enc", "UTF-8", args.pdf, "-"],
                                    capture_output=True, check=True).stdout.decode("utf-8")
    reference = collections.Counter(words(reference_text))
    reference_vi = collections.Counter({w: n for w, n in reference.items() if vietnamese(w)})
    key_rows = answer_key_rows(args.pdf, *truth["grid_pages"])

    scores = {}
    for folder in sorted(args.outputs.iterdir()):
        if folder.name == "scanned":
            continue
        files = sorted(folder.rglob("*.md"))
        if not files:
            scores[folder.name] = {"failed": True}
            continue
        raw = files[0].read_text("utf-8", errors="replace")
        text = normalize(raw)
        found = collections.Counter(words(raw))
        found_vi = collections.Counter({w: n for w, n in found.items() if vietnamese(w)})
        markers = [int(n) for n in re.findall(truth["question_pattern"], text)]
        scores[folder.name] = {
            "chars": len(raw),
            "vi_recall": overlap(reference_vi, found_vi) / sum(reference_vi.values()),
            "vi_precision": overlap(reference_vi, found_vi) / max(1, sum(found_vi.values())),
            "word_recall": overlap(reference, found) / sum(reference.values()),
            "phrases": sum(normalize(p) in text for p in truth["phrases"]),
            "questions_in_order": lcs(truth["question_numbers"], markers),
            "data_rows": sum(f" {r} " in f" {text} " for r in truth["data_rows"]),
            "answer_rows": sum(f" {normalize(r)} " in f" {text} " for r in key_rows),
            "headings": len(re.findall(r"^#{1,6} ", raw, re.M)),
            "math_dollars": len(re.findall(r"\$[^$\n]+\$", raw)),
            "latex_fractions": raw.count("\\frac"),
            "image_links": len(re.findall(r"!\[", raw)),
            "embedded_images": raw.count("](data:image/"),
            "image_files": sum(f.suffix.lower() in (".png", ".jpg", ".jpeg") for f in folder.rglob("*")),
            "html_tags": len(re.findall(r"</?[A-Za-z][^>]*>", raw)),
            "bad_chars": sum(c == "\ufffd" or 0xE000 <= ord(c) <= 0xF8FF for c in raw),
        }
    totals = {"phrases": len(truth["phrases"]), "questions_in_order": len(truth["question_numbers"]),
              "data_rows": len(truth["data_rows"]), "answer_rows": len(key_rows),
              "figures": truth["figures"], "vietnamese_words": sum(reference_vi.values()),
              "words": sum(reference.values())}
    out = HERE / "results"
    (out / f"scores{args.label}.json").write_text(json.dumps({"totals": totals, "scores": scores}, indent=1), "utf-8")

    measured = {}
    for name in ("measurements", "startup"):
        path = out / f"{name}{args.label}.json"
        measured[name] = json.loads(path.read_text("utf-8")) if path.exists() else {}
    lines = ["| Config | VI recall | VI precision | Phrases | Questions | Data rows | Key rows "
             "| Images | Time s | 1-page s | Peak RSS MB | Commit MB |",
             "|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|"]
    for name, s in scores.items():
        m = measured["measurements"].get(name, {})
        small = measured["startup"].get(name, {})
        cost = (f"{m.get('median_seconds', '—')} | {small.get('median_seconds', '—')} | "
                f"{m.get('peak_rss_mb', '—')} | {m.get('peak_commit_mb', '—')}")
        if s.get("failed"):
            lines.append(f"| {name} | failed | | | | | | | — | — | — | — |")
            continue
        lines.append(
            f"| {name} | {s['vi_recall']:.1%} | {s['vi_precision']:.1%} "
            f"| {s['phrases']}/{totals['phrases']} "
            f"| {s['questions_in_order']}/{totals['questions_in_order']} "
            f"| {s['data_rows']}/{totals['data_rows']} | {s['answer_rows']}/{totals['answer_rows']} "
            f"| {s['image_files'] + s['embedded_images']} | {cost} |")
    (out / f"summary{args.label}.md").write_text("\n".join(lines) + "\n", "utf-8", newline="\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
