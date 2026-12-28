"""`weavon extract --ocr` hook: one-page PDF on stdin, plain text on stdout.
Usage: ocr_page.py TESSERACT TESSDATA"""
import pathlib
import subprocess
import sys
import tempfile

import pypdfium2

with tempfile.TemporaryDirectory() as scratch:
    image = pathlib.Path(scratch) / "page.png"
    pypdfium2.PdfDocument(sys.stdin.buffer.read())[0].render(scale=300 / 72).to_pil().save(image)
    done = subprocess.run([sys.argv[1], str(image), "stdout", "-l", "vie+eng",
                           "--tessdata-dir", sys.argv[2]], capture_output=True, check=True)
    sys.stdout.buffer.write(done.stdout)
