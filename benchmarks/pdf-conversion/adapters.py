"""Library-only converters, one subcommand each: adapters.py NAME [flags] PDF OUTDIR."""
import argparse
import os
import pathlib
import subprocess
import tempfile


def anydoc(args):
    import anydoc as library
    return library.to_markdown(str(args.pdf))


def pymupdf4llm(args):
    import pymupdf4llm as library
    options = {}
    if args.images:
        options.update(write_images=True, image_path=str(args.out / "images"))
    if args.force_ocr:
        from pymupdf4llm.ocr import OCRMode, tesseract_api
        options.update(use_ocr=OCRMode.FORCE_DROP_OLD, ocr_language="vie+eng",
                       ocr_function=tesseract_api.exec_ocr)
    return library.to_markdown(str(args.pdf), **options)


def tesseract(args):
    import pypdfium2
    pages = []
    with tempfile.TemporaryDirectory() as scratch:
        for index, page in enumerate(pypdfium2.PdfDocument(args.pdf)):
            image = pathlib.Path(scratch) / f"{index}.png"
            page.render(scale=300 / 72).to_pil().save(image)
            done = subprocess.run(
                [args.tesseract, str(image), "stdout", "-l", "vie+eng", "--psm", "3",
                 "--tessdata-dir", args.tessdata],
                capture_output=True, check=True)
            pages.append(done.stdout.decode("utf-8"))
    return "\n\n".join(pages)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("name", choices=["anydoc", "pymupdf4llm", "tesseract"])
    parser.add_argument("--images", action="store_true")
    parser.add_argument("--force-ocr", action="store_true")
    parser.add_argument("--tesseract")
    parser.add_argument("--tessdata")
    parser.add_argument("pdf", type=pathlib.Path)
    parser.add_argument("out", type=pathlib.Path)
    args = parser.parse_args()
    os.chdir(args.out)
    text = globals()[args.name](args)
    (args.out / "out.md").write_text(text, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
