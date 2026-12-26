"""Compares image_tool with NumPy, SciPy and Pillow, which other people wrote.

Run "make" first, then: python3 tests/compare_references.py
Needs numpy, scipy and Pillow.
"""

import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageOps
from scipy import ndimage

REPO = Path(__file__).resolve().parent.parent
TOOL = REPO / "image_tool"
failures = 0


def report(ok, text):
    global failures
    failures += not ok
    print("ok  " if ok else "FAIL", text)


def run_tool(filter_name, picture, amount, folder):
    """Filters an RGB array with the C program and returns the new array."""
    Image.fromarray(picture).save(folder / "in.png")
    command = [TOOL, "apply", filter_name, folder / "in.png", folder / "out.png"]
    if amount is not None:
        command.append(str(amount))
    subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
    return np.asarray(Image.open(folder / "out.png")).astype(int)


# ---- The same filters again, written with NumPy and SciPy ----

def grey(p):
    return (299 * p[..., 0] + 587 * p[..., 1] + 114 * p[..., 2] + 500) // 1000


def grey_picture(p):
    return np.repeat(grey(p)[..., None], 3, axis=2)


def round_half_away(a):
    return (np.sign(a) * np.floor(np.abs(a) + 0.5)).astype(int)


def contrast(p, percent):
    return np.clip(128 + round_half_away((p - 128) * percent / 100), 0, 255)


def blur(p, radius):
    side = 2 * radius + 1
    total = ndimage.correlate(p, np.ones((side, side, 1), int), mode="nearest")
    return (total + side * side // 2) // (side * side)


def sharpen(p, percent):
    cross = np.array([[0, -1, 0], [-1, 4, -1], [0, -1, 0]])[..., None]
    difference = ndimage.correlate(p, cross, mode="nearest")
    return np.clip(p + round_half_away(difference * percent / 100), 0, 255)


def edges(p):
    g = grey(p).astype(float)
    strength = np.hypot(ndimage.sobel(g, axis=0, mode="nearest"),
                        ndimage.sobel(g, axis=1, mode="nearest"))
    return np.repeat(np.clip(np.floor(strength + 0.5), 0, 255).astype(int)[..., None],
                     3, axis=2)


CASES = [
    ("invert", None, lambda p, a: 255 - p),
    ("greyscale", None, lambda p, a: grey_picture(p)),
    ("brightness", 60, lambda p, a: np.clip(p + a, 0, 255)),
    ("brightness", -100, lambda p, a: np.clip(p + a, 0, 255)),
    ("contrast", 160, contrast),
    ("contrast", 35, contrast),
    ("blur", 1, blur),
    ("blur", 6, blur),
    ("blur", 50, blur),
    ("sharpen", 100, sharpen),
    ("sharpen", 170, sharpen),
    ("edges", None, lambda p, a: edges(p)),
]


def compare_filters(folder):
    random = np.random.default_rng(0)
    sample = np.asarray(Image.open(REPO / "docs/sample.jpg").resize((360, 270)))
    pictures = {
        "random 101 by 67": random.integers(0, 256, (67, 101, 3), np.uint8),
        "raccoon 360 by 270": sample,
        "one row": random.integers(0, 256, (1, 40, 3), np.uint8),
        "one column": random.integers(0, 256, (40, 1, 3), np.uint8),
    }
    for name, amount, reference in CASES:
        wrong = pixels = 0
        for picture in pictures.values():
            ours = run_tool(name, picture, amount, folder)
            theirs = reference(picture.astype(int), amount)
            wrong += int((ours != theirs).any(axis=2).sum())
            pixels += ours.shape[0] * ours.shape[1]
        label = name if amount is None else f"{name} {amount}"
        report(wrong == 0, f"{label}: {wrong} of {pixels} pixels differ from NumPy/SciPy")


def compare_png_kinds(folder):
    """Reads many kinds of PNG and compares with what Pillow reads."""
    random = np.random.default_rng(1)
    rgb = Image.fromarray(random.integers(0, 256, (33, 50, 3), np.uint8))
    rgba = Image.fromarray(random.integers(0, 256, (33, 50, 4), np.uint8))
    for name, picture in {
        "RGB": rgb, "RGBA": rgba, "grey": rgb.convert("L"), "1-bit": rgb.convert("1"),
        "palette": rgb.quantize(200), "4-bit palette": rgb.quantize(12),
        "grey and alpha": rgba.convert("LA"),
    }.items():
        picture.save(folder / "kind.png")
        subprocess.run([TOOL, "apply", "brightness", folder / "kind.png",
                        folder / "same.png", "0"], check=True, stdout=subprocess.DEVNULL)
        ours = Image.open(folder / "same.png")
        same = np.array_equal(np.asarray(ours), np.asarray(picture.convert(ours.mode)))
        report(same, f"PNG kind {name}: same pixels as Pillow")


def compare_exif(folder):
    """Turns a JPEG for each EXIF number and compares with Pillow."""
    picture = Image.open(REPO / "docs/sample.jpg").resize((160, 96))
    for number in range(1, 9):
        exif = Image.Exif()
        exif[0x0112] = number
        picture.save(folder / "turned.jpg", exif=exif, quality=95)
        subprocess.run([TOOL, "apply", "brightness", folder / "turned.jpg",
                        folder / "upright.png", "0"], check=True, stdout=subprocess.DEVNULL)
        ours = np.asarray(Image.open(folder / "upright.png")).astype(int)
        theirs = np.asarray(ImageOps.exif_transpose(
            Image.open(folder / "turned.jpg"))).astype(int)
        # Pillow may carry another JPEG library, so allow a small difference.
        largest = int(abs(ours - theirs).max()) if ours.shape == theirs.shape else 999
        report(largest <= 3, f"EXIF number {number}: largest difference from Pillow "
                             f"is {largest} of 255")


with tempfile.TemporaryDirectory() as name:
    compare_filters(Path(name))
    compare_png_kinds(Path(name))
    compare_exif(Path(name))
print(f"\n{failures} failed")
sys.exit(1 if failures else 0)
