"""Write minimal one-page born-digital ASCII PDFs (stdlib only) that isolate the
pdf-inspector rule behind AnyDoc's OCR fallback. Usage: make_repro.py OUTDIR"""
import pathlib
import sys

BODY = [
    "The quick brown fox jumps over the lazy dog near the river bank.",
    "Students answer twelve questions in ninety minutes of exam time.",
    "This page has a valid text layer and needs no recognition at all.",
]

def pdf(lines):
    ops = ["BT /F1 11 Tf 50 780 Td 16 TL"]
    for line in lines:
        esc = line.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)")
        ops.append(f"({esc}) Tj T*")
    ops.append("ET")
    stream = "\n".join(ops).encode("ascii")
    objs = [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] "
        b"/Resources << /Font << /F1 4 0 R >> >> /Contents 5 0 R >>",
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>",
        b"<< /Length %d >>\nstream\n" % len(stream) + stream + b"\nendstream",
    ]
    out = bytearray(b"%PDF-1.4\n")
    offsets = []
    for number, body in enumerate(objs, 1):
        offsets.append(len(out))
        out += b"%d 0 obj\n" % number + body + b"\nendobj\n"
    xref = len(out)
    out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
    out += b"".join(b"%010d 00000 n \n" % off for off in offsets)
    out += b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, xref)
    return bytes(out)

def spaced(count):
    return "Name: " + " ".join(["."] * count)

CASES = {
    "clean": BODY,
    "contiguous-dots-120": BODY + ["Name: " + "." * 120],
    "spaced-dots-44": BODY + [spaced(44)],
    "spaced-dots-48": BODY + [spaced(48)],
    "spaced-dots-52": BODY + [spaced(52)],
    "spaced-dots-80": BODY + [spaced(80)],
}

out = pathlib.Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
for name, lines in CASES.items():
    (out / f"{name}.pdf").write_bytes(pdf(lines))
