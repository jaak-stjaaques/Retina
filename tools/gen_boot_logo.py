#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Draw RETINA's boot logo and pack it into a small RGB565 run-length bitmap: assets/retina-boot.png (240 x 240),
assets/logo.png (480 x 480), firmware/gen/retina_boot_logo.h (what the firmware draws) and, line for line the same, the camera
page's: docs/logo.svg (the whole) and docs/eye.svg (the eye alone). Needs fontTools for the letters.

The logo: an eye whose iris is a sound. Seventy-two bars round the pupil, as long as a wave's harmonics are strong,
warm on one side and cool on the other; two lids round it. The name, spaced, under it; no sentence."""
import math
from itertools import groupby
from pathlib import Path

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.ttLib import TTFont
from PIL import Image, ImageChops, ImageDraw, ImageFont

root = Path(__file__).resolve().parent.parent
S = 6                                   # drawn larger, then shrunk: smooth edges
BG = (17, 21, 29)                       # the firmware's C_BG
INK = (236, 230, 214)                   # C_INK
WARM = (255, 174, 112)
COOL = (92, 176, 184)


def mix(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


img = Image.new("RGB", (240 * S, 240 * S), BG)
d = ImageDraw.Draw(img)
CX, CY = 120, 92
svg = []                                # the same lines, for the camera page


def hexa(c):
    return "#%02x%02x%02x" % c


def P(x, y):
    return (x * S, y * S)


# the lids: two arcs of a large circle that meet at the corners
half, rise = 88, 47
R = (half * half + rise * rise) / (2 * rise)
for sgn in (-1, 1):
    a0 = math.asin(half / R)
    pts = []
    for i in range(121):
        a = -a0 + 2 * a0 * i / 120
        pts.append(P(CX + math.sin(a) * R, CY + sgn * (math.cos(a) * R - (R - rise))))
    d.line(pts, fill=INK, width=round(2.6 * S), joint="curve")
    svg.append(f'<path d="M{CX - half} {CY}A{R:.2f} {R:.2f} 0 0 {1 if sgn < 0 else 0} {CX + half} {CY}" fill="none" stroke="{hexa(INK)}" stroke-width="2.6" stroke-linecap="round"/>')
for sgn in (-1, 1):
    x, y = P(CX + sgn * half, CY)
    d.ellipse([x - 1.3 * S, y - 1.3 * S, x + 1.3 * S, y + 1.3 * S], fill=INK)
# the iris: a bar for each harmonic, round the pupil
N = 72
for i in range(N):
    a = math.tau * i / N
    ln = 9 + 9 * abs(math.sin(a * 1.5 + .5)) * (.55 + .45 * math.cos(a * 7)) + 5 * (math.sin(a * 11) > .2)
    r0, r1 = 14.5, 14.5 + max(5, ln)
    c = mix(COOL, WARM, .5 + .5 * math.sin(a - .7))
    d.line([P(CX + math.cos(a) * r0, CY + math.sin(a) * r0), P(CX + math.cos(a) * r1, CY + math.sin(a) * r1)], fill=c, width=round(1.7 * S))
    svg.append(f'<path d="M{CX + math.cos(a) * r0:.2f} {CY + math.sin(a) * r0:.2f}L{CX + math.cos(a) * r1:.2f} {CY + math.sin(a) * r1:.2f}" stroke="{hexa(c)}" stroke-width="1.7"/>')
x, y = P(CX, CY)
d.ellipse([x - 5 * S, y - 9 * S, x - 0 * S, y - 4 * S], fill=INK)
svg.append(f'<circle cx="{CX - 2.5}" cy="{CY - 6.5}" r="2.5" fill="{hexa(INK)}"/>')

font = ImageFont.truetype(str(root / "assets/fonts/IBMPlexMono-Medium.ttf"), 22 * S)
text, gap = "RETINA", 8 * S
widths = [d.textlength(ch, font=font) for ch in text]
x = (240 * S - sum(widths) - gap * (len(text) - 1)) / 2
tt = TTFont(root / "assets/fonts/IBMPlexMono-Medium.ttf")
glyphs, em = tt.getGlyphSet(), 22 / tt["head"].unitsPerEm
letters, base_y = [], 166 + font.getmetrics()[0] / S
for ch, w in zip(text, widths):
    pen = SVGPathPen(glyphs)
    glyphs[tt.getBestCmap()[ord(ch)]].draw(pen)
    letters.append(f'<path transform="translate({x / S:.2f} {base_y:.2f}) scale({em:.5f} {-em:.5f})" d="{pen.getCommands()}" fill="{hexa(INK)}"/>')
    d.text((x, 166 * S), ch, font=font, fill=INK)
    x += w + gap

head = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="%s">'
(root / "docs/logo.svg").write_text(head % "20 34 200 166" + "".join(svg + letters) + "</svg>\n")
(root / "docs/eye.svg").write_text(head % "28 40 184 104" + "".join(svg) + "</svg>\n")

image = img.resize((240, 240), Image.LANCZOS)
image = image.quantize(colors=96, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE).convert("RGB")
image.save(root / "assets/retina-boot.png")
image.resize((480, 480), Image.NEAREST).save(root / "assets/logo.png")

background = Image.new("RGB", image.size, image.getpixel((0, 0)))
left, top_, right, bottom = ImageChops.difference(image, background).getbbox()


def rgb565(pixel):
    red, green, blue = pixel
    return ((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3)


crop = image.crop((left, top_, right, bottom))
pixels = [rgb565(crop.getpixel((x, y))) for y in range(crop.height) for x in range(crop.width)]
base = rgb565(image.getpixel((0, 0)))
pixels = [rgb565(BG) if p == base else p for p in pixels]
runs = [(sum(1 for _ in g), c) for c, g in groupby(pixels)]
assert max(n for n, _ in runs) < 65536
lines = []
for k in range(0, len(runs), 6):
    lines.append("    " + ", ".join(f"{count}, 0x{colour:04x}" for count, colour in runs[k:k + 6]) + ",")
(root / "firmware/gen/retina_boot_logo.h").write_text(
    "/* Generated by tools/gen_boot_logo.py (assets/retina-boot.png). */\n"
    f"#define BOOT_LOGO_X {left}u\n#define BOOT_LOGO_Y {top_}u\n"
    f"#define BOOT_LOGO_WIDTH {right - left}u\n#define BOOT_LOGO_HEIGHT {bottom - top_}u\n"
    "static const uint16_t boot_logo_runs[] = {\n" + "\n".join(lines) + "\n};\n")
print(f"{len(runs)} runs, box {left},{top_} {right - left}x{bottom - top_}")
