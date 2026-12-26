"""Checks that the command line tool never destroys a picture.

Run "make" first, then: python3 tests/cli_test.py   (Linux or macOS)
"""

import os
import resource
import shutil
import signal
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
failures = 0


def report(ok, text):
    global failures
    failures += not ok
    print("ok  " if ok else "FAIL", text)


def small_disk():
    """Lets the program write only 1000 bytes to a file, like a full disk."""
    signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
    resource.setrlimit(resource.RLIMIT_FSIZE, (1000, 1000))


def invert(source, target, folder, before=None):
    return subprocess.run([REPO / "image_tool", "invert", source, target], cwd=folder,
                          capture_output=True, text=True, preexec_fn=before)


with tempfile.TemporaryDirectory() as name:
    folder = Path(name)
    picture = folder / "a.bmp"
    shutil.copy(REPO / "test_images/sample.bmp", picture)
    original = picture.read_bytes()
    os.link(picture, folder / "hard.bmp")
    os.symlink("a.bmp", folder / "soft.bmp")

    for target in ("a.bmp", "./a.bmp", str(picture), "hard.bmp", "soft.bmp"):
        run = invert("a.bmp", target, folder)
        kind = "full path" if target.startswith("/") else target
        report(run.returncode != 0 and "same file" in run.stderr
               and picture.read_bytes() == original, f"a.bmp to {kind}: refused, a.bmp is unchanged")

    old = folder / "old.bmp"
    old.write_bytes(b"something to keep")
    run = invert("a.bmp", "old.bmp", folder, small_disk)
    report(run.returncode != 0 and old.read_bytes() == b"something to keep",
           f"a save that fails keeps the old file: {run.stderr.strip()}")
    report(not list(folder.glob("*.part")), "a save that fails leaves nothing behind")

    run = invert("a.bmp", "old.bmp", folder)
    report(run.returncode == 0 and len(old.read_bytes()) == len(original)
           and not list(folder.glob("*.part")), "a save that works replaces the old file")

    (folder / "new.bmp.part").write_bytes(b"mine")
    run = invert("a.bmp", "new.bmp", folder)
    report(run.returncode != 0 and (folder / "new.bmp.part").read_bytes() == b"mine",
           "a file already called new.bmp.part is not touched")

print(f"\n{failures} failed")
sys.exit(1 if failures else 0)
