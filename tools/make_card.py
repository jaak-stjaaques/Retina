#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The screenshots (docs/screenshots/) and the FM-1 Firmware Hub card (docs/fmhub-card.png: the boot logo and three
pages, 988 x 988, as LOOPHEADS', SWELL's, REMANENCE's cards), from the host build's screens:

  python3 tools/make_card.py --pictures && APP_VER=0.0.1 sh tests/run_host.sh tests/scripts/shots.txt && python3 tools/make_card.py"""
import sys
from pathlib import Path

from PIL import Image

root = Path(__file__).resolve().parent.parent
host = root / "build/host"
if "--pictures" in sys.argv:            # what the pretend phone sees
    sys.path[:0] = [str(root / "tests"), str(root / "tools")]
    import eye
    import gen_pictures
    host.mkdir(parents=True, exist_ok=True)
    (host / "arches.eye").write_bytes(eye.raw(gen_pictures.arches()))
    sys.exit()
shots = {"boot": 900, "home": 2500, "spectrum": 3300, "drawn": 3900, "seq": 5550, "home-phone": 7000, "seq-phone": 8450,
         "seq-rec": 10300, "edit": 12700, "env": 14400, "fx": 16100, "lfo": 17900, "arp": 19800, "glo": 21500, "glo2": 23200,
         "phone": 24000, "save": 24500}
out = root / "docs/screenshots"
out.mkdir(parents=True, exist_ok=True)
for name, t in shots.items():
    Image.open(host / f"dinghy-{t}.png").convert("RGB").save(out / f"{name}.png")
    print("docs/screenshots/" + name + ".png")

card = Image.new("RGB", (988, 988), (25, 28, 32))
for i, name in enumerate(["boot", "home", "seq-phone", "spectrum"]):
    card.paste(Image.open(out / f"{name}.png").resize((480, 480), Image.NEAREST), (8 + (i % 2) * 492, 8 + (i // 2) * 492))
card.save(root / "docs/fmhub-card.png")
print("docs/fmhub-card.png")
