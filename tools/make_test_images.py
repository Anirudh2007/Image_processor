"""Makes two small pictures for the tests from docs/sample.jpg and a formula.

Run from the repo folder: python3 tools/make_test_images.py  (numpy, Pillow)
"""

import numpy as np
from PIL import Image

# subsampling=0 stores the colours at full size. tests/compare_wasm.js says why.
Image.open("docs/sample.jpg").resize((240, 180), Image.LANCZOS).save(
    "test_images/full_colour.jpg", quality=90, subsampling=0)

# Every level of transparency, from invisible on the left to solid.
random = np.random.default_rng(7)
ramp = np.zeros((48, 64, 4), np.uint8)
ramp[..., 0] = np.arange(64) * 4
ramp[..., 1] = np.arange(48)[:, None] * 5
ramp[..., 2] = random.integers(0, 256, (48, 64))
ramp[..., 3] = np.clip(np.arange(64) * 5 - 20, 0, 255)
Image.fromarray(ramp).save("test_images/transparent.png")
