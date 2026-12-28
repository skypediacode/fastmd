"""Turn a born-digital PDF into an image-only "scan": 200 dpi grayscale, a small
alternating skew, sensor noise and JPEG compression. Usage: make_scanned.py IN OUT"""
import random
import sys

import pypdfium2
from PIL import Image

random.seed(7)
pages = []
for index, page in enumerate(pypdfium2.PdfDocument(sys.argv[1])):
    image = page.render(scale=200 / 72).to_pil().convert("L")
    image = image.rotate(0.6 if index % 2 else -0.6, resample=Image.BICUBIC, fillcolor=255)
    noise = Image.frombytes("L", image.size, random.randbytes(image.width * image.height))
    pages.append(Image.blend(image, noise, 0.06))
pages[0].save(sys.argv[2], save_all=True, append_images=pages[1:], resolution=200, quality=70)
