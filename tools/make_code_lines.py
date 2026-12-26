"""Copies the lines the page shows from src/filters.c into docs/code.js.

Run from the repo folder: python3 tools/make_code_lines.py
With --check it changes nothing and fails if docs/code.js is out of date.
"""

import json
import sys
from pathlib import Path

# For each filter: the start of the first line and of the last line to show.
# The search begins at the line that starts with the third text.
PARTS = {
    "invert": ("uint8_t table", "apply_table(", "static int invert("),
    "greyscale": ("int grey_of(", "}", "int grey_of("),
    "brightness": ("uint8_t table", "apply_table(", "static int brightness("),
    "contrast": ("for (int v", "}", "static int contrast("),
    "blur": ("const uint32_t *t", "p[c] =", "static int blur("),
    "sharpen": ("int difference", "out[c] =", "static void sharpen_pixel("),
    "edges": ("int gx", "out[0] =", "static void edge_pixel("),
}


def cut(lines, first, last, function):
    """Returns the line number of the first line, and the lines."""
    at = next(i for i, line in enumerate(lines) if line.startswith(function))
    start = next(i for i in range(at, len(lines)) if lines[i].strip().startswith(first))
    end = next(i for i in range(start + 1, len(lines)) if lines[i].strip().startswith(last))
    margin = len(lines[start]) - len(lines[start].lstrip())
    return {"line": start + 1, "code": [line[margin:] for line in lines[start:end + 1]]}


source = Path("src/filters.c").read_text().splitlines()
parts = {name: cut(source, *where) for name, where in PARTS.items()}
text = ("// Made from src/filters.c by tools/make_code_lines.py. Do not edit.\n"
        f"const FILTER_CODE = {json.dumps(parts, indent=2)};\n")

target = Path("docs/code.js")
if "--check" not in sys.argv:
    target.write_text(text)
elif not target.exists() or target.read_text() != text:
    sys.exit("FAIL docs/code.js is out of date. Run: python3 tools/make_code_lines.py")
else:
    print("ok   docs/code.js has the same lines as src/filters.c")
