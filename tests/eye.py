#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""What a phone would send: a picture file -> 14400 bytes for tests/host.c's "cam" line.

  python3 tests/eye.py PICTURE OUT.eye        (any picture; the middle of it, twice as wide as high)"""
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import gen_pictures  # noqa: E402


def raw(im):
    im = im.convert("RGB")
    w, h = im.size
    cw, ch = min(w, h * 2), min(h, w // 2)
    im = im.crop(((w - cw) // 2, (h - ch) // 2, (w + cw) // 2, (h + ch) // 2))
    y, c = gen_pictures.eye(im)
    return bytes(int(v) for v in y) + bytes(int(v) for v in c)


if __name__ == "__main__":
    Path(sys.argv[2]).write_bytes(raw(Image.open(sys.argv[1])))
