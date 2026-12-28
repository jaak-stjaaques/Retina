#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""RETINA's built-in pictures, all drawn here by code: firmware/gen/retina_pictures.h, and assets/pictures.png to look
at them. What the instrument plays before a phone is plugged in.

A picture on the FM-1: 160 x 80 points of brightness (0..127), and its colour at a quarter of that size, 40 x 20 pairs
of Cb, Cr (0..127, 64 = none). Packed as eight 7-bit values in seven bytes, as in the USER slots."""
import math
import random
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

root = Path(__file__).resolve().parent.parent
W, H, K = 160, 80, 4                    # drawn K times larger, then shrunk
w, h = W * K, H * K


def canvas(c):
    im = Image.new("RGB", (w, h), c)
    return im, ImageDraw.Draw(im)


def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


def arches():
    """two sets of arches, one rising, one hanging, each band lit from one side"""
    y, x = np.mgrid[0:h, 0:w].astype(float)
    im = np.ones((h, w, 3)) * [30, 26, 62] + (y / h)[..., None] * [40, 12, 26]
    warm = [(112, 44, 104), (206, 66, 92), (244, 118, 74), (252, 186, 110), (250, 230, 196), (58, 62, 122)]
    cool = [(34, 74, 120), (42, 126, 146), (122, 190, 178), (238, 224, 190), (232, 130, 104), (70, 38, 92)]
    for cx, cy, r0, cols in ((.70 * w, -.06 * h, .98 * h, cool), (.27 * w, 1.05 * h, 1.02 * h, warm)):
        d, side = np.hypot(x - cx, y - cy), np.arctan2(np.abs(y - cy), x - cx) / math.pi    # 0 on the right .. 1 on the left
        for i, c in enumerate(cols):
            r, b = r0 * (1 - i / 6.6), r0 / 6.6
            k = 1 / (1 + np.exp(np.clip((d - r) * .55, -40, 40)))[..., None]
            lit = .66 + .40 * side + .16 * np.clip((r - d) / b, 0, 1)
            im = im * (1 - k) + np.array(c, float) * lit[..., None] * k
    return Image.fromarray(np.clip(im, 0, 255).astype("uint8"))


def tide():
    y, x = np.mgrid[0:h, 0:w].astype(float)
    u, v = x / w, y / h
    ph = v * 34 + 2.2 * np.sin(u * 5 + v * 3) + 1.1 * np.sin(u * 11 - v * 6)
    s = (np.sin(ph) * .5 + .5) ** 1.7
    sea, foam, sand = np.array([18, 84, 116.]), np.array([238, 246, 240.]), np.array([228, 170, 112.])
    t = np.clip((v - .52 + .10 * np.sin(u * 7)) * 3, 0, 1)[..., None]
    a = sea * (.45 + .9 * s[..., None]) + 30 * s[..., None]
    b = sand * (.62 + .45 * s[..., None])
    im = a * (1 - t) + b * t
    edge = np.exp(-((v - .56 + .10 * np.sin(u * 7) + .015 * np.sin(u * 60)) / .035) ** 2)[..., None]
    return Image.fromarray(np.clip(im * (1 - edge) + foam * edge, 0, 255).astype("uint8"))


def planes():
    """large sheets of coloured glass, lying over one another"""
    im = np.ones((h, w, 3)) * [240, 230, 212]
    sheets = [([(0, 0), (.34, 0), (.16, 1), (0, 1)], (232, 92, 60)), ([(.20, 0), (.62, 0), (.40, 1), (.08, 1)], (246, 188, 92)),
              ([(.46, 0), (.70, 0), (.92, 1), (.52, 1)], (38, 120, 140)), ([(.30, .42), (1, .10), (1, .58), (.24, .86)], (232, 128, 142)),
              ([(.66, 0), (1, 0), (1, .74)], (30, 62, 118)), ([(0, .62), (.46, .74), (.60, 1), (0, 1)], (52, 58, 104)),
              ([(.70, 1), (.86, .30), (1, .50), (1, 1)], (244, 164, 84))]
    for pts, c in sheets:
        m = Image.new("L", (w, h), 0)
        ImageDraw.Draw(m).polygon([(px * w, py * h) for px, py in pts], fill=255)
        k = np.asarray(m.filter(ImageFilter.GaussianBlur(1.5))).astype(float)[..., None] / 255
        ys, xs = np.mgrid[0:h, 0:w]
        k = k * (.72 + .26 * (xs / w * .6 + ys / h * .4))[..., None]
        glass = im * np.array(c, float) / 255 * .72 + np.array(c, float) * .28     # half paint, half glass
        im = im * (1 - k) + glass * k
    return Image.fromarray(np.clip(im, 0, 255).astype("uint8"))


def ripple():
    """thin lines that swell and lean together, as op art has them"""
    y, x = np.mgrid[0:h, 0:w].astype(float)
    u, v = x / w, y / h
    bend = .055 * np.sin(v * 5.2 + 1.1) * np.sin(u * 4.1 + .4) + .03 * np.sin(v * 9 - u * 6)
    ph = (u + bend) * 26 * math.tau / (1 + .35 * np.sin(u * math.pi))
    width = .5 + .36 * np.sin(u * 5.5 + v * 3.4)
    k = 1 / (1 + np.exp(-(np.sin(ph) + 1 - 2 * width) * 7))
    a = np.stack([250 - 30 * v, 214 - 74 * v + 12 * u, 196 - 30 * v + 30 * u], -1)      # shell to rose
    b = np.stack([30 + 92 * u, 34 + 8 * v, 84 + 34 * (1 - u)], -1)                      # ink to plum
    return Image.fromarray(np.clip(a * k[..., None] + b * (1 - k[..., None]), 0, 255).astype("uint8"))


def bark():
    r = random.Random(7)
    im, d = canvas((108, 80, 56))
    for i in range(900):
        x, y, n = r.random() * w, r.random() * h, 40 + r.random() * 150
        dark = r.random() < .55
        c = mix((36, 24, 16), (70, 48, 30), r.random()) if dark else mix((150, 118, 84), (196, 164, 120), r.random())
        pts = [(x + math.sin(y / 40 + k * .9 + i) * 7 + k * r.uniform(-1.5, 1.5), y + n * k / 6) for k in range(7)]
        d.line(pts, fill=c, width=r.choice([2, 3, 5, 8, 11]), joint="curve")
    for i in range(26):
        x, y, s = r.random() * w, r.random() * h, 8 + r.random() * 20
        d.ellipse([x - s, y - s * .7, x + s, y + s * .7], fill=mix((110, 138, 76), (168, 178, 104), r.random()))
    return im.filter(ImageFilter.GaussianBlur(1.2))


def signals():
    """bars of light in the dark, long and short, in rows"""
    r = random.Random(29)
    im, d = canvas((12, 14, 28))
    glow = Image.new("RGB", (w, h), (0, 0, 0))
    g = ImageDraw.Draw(glow)
    cols = [(255, 176, 96), (255, 108, 92), (112, 206, 214), (238, 232, 214), (150, 128, 236)]
    for row in range(16):
        y, t = row * 20 + 4, 12 if row % 2 == 0 else 4
        x = r.uniform(-40, 30)
        while x < w:
            ln = r.choice([12, 12, 20, 34, 60, 118])
            if r.random() < (.42 if t > 4 else .55):
                c = mix((12, 14, 28), r.choice(cols), r.uniform(.55, 1) if t > 4 else r.uniform(.2, .5))
                d.rectangle([x, y, x + ln, y + t], fill=c)
                g.rectangle([x, y, x + ln, y + t], fill=c)
            x += ln + r.choice([10, 16, 28, 52])
    a = np.asarray(im).astype(float) + np.asarray(glow.filter(ImageFilter.GaussianBlur(11))).astype(float) * .55
    return Image.fromarray(np.clip(a, 0, 255).astype("uint8"))


def stripes():
    im, d = canvas((244, 240, 228))
    cols = [(214, 50, 43), (242, 184, 36), (35, 85, 181), (24, 140, 120)]
    x, i, r = 0, 0, random.Random(4)
    while x < w:
        bw = r.choice([14, 22, 34, 48, 60])
        if i % 2 == 0:
            d.polygon([(x, 0), (x + bw, 0), (x + bw - 60, h), (x - 60, h)], fill=cols[(i // 2) % 4])
        x += bw
        i += 1
    d.polygon([(w, 0), (w + 60, 0), (w, h), (w - 60, h)], fill=cols[1])
    a = np.asarray(im).astype(float)
    y = np.linspace(0, 1, h)[:, None, None]
    return Image.fromarray(np.clip(a * (1.05 - .5 * y), 0, 255).astype("uint8"))


def fern():
    r = random.Random(5)
    im, d = canvas((14, 34, 30))
    for f in range(11):
        x0, y0 = r.uniform(-.05, 1.05) * w, h * 1.12
        ang = -math.pi / 2 + r.uniform(-.55, .55)
        bend = r.uniform(-.018, .018)
        c0 = mix((52, 122, 62), (176, 208, 92), r.random())
        x, y = x0, y0
        n = 62
        for k in range(n):
            nx, ny = x + math.cos(ang) * 7, y + math.sin(ang) * 7
            d.line([(x, y), (nx, ny)], fill=mix(c0, (0, 0, 0), .35), width=3)
            ln = 58 * math.sin(math.pi * (.12 + .88 * k / n)) + 4
            for s in (-1, 1):
                a = ang + s * 1.15
                d.line([(x, y), (x + math.cos(a) * ln, y + math.sin(a) * ln)], fill=mix(c0, (0, 0, 0) if s < 0 else (255, 255, 200), .22), width=4)
            x, y, ang = nx, ny, ang + bend
    return im


def paper(seed):
    r = np.random.default_rng(seed)
    y, x = np.mgrid[0:h, 0:w].astype(float)
    g = 238 - 26 * (x / w) - 22 * (y / h) + r.normal(0, 3, (h, w))
    return Image.fromarray(np.clip(np.stack([g, g * .985, g * .94], -1), 0, 255).astype("uint8"))


def pen_waves():
    im = paper(1)
    d = ImageDraw.Draw(im)
    f = [lambda t: math.sin(math.tau * t) * .8 + math.sin(math.tau * 2 * t + .6) * .2,
         lambda t: 1 - 4 * abs(t - .25) if t < .5 else -1 + 4 * abs(t - .75),
         lambda t: (.55 if t < .5 else -.55) * (1 - .25 * (t * 2 % 1)) + .35 * math.sin(math.tau * 6 * t) * (1 - t)]
    for i, g in enumerate(f):
        pts = [(46 + x, h * (.18 + .32 * i) - g(x / 548) * 46 + math.sin(x * .05 + i) * 1.6) for x in range(0, 549, 4)]
        d.line(pts, fill=[(28, 30, 44), (30, 60, 150), (168, 34, 40)][i], width=11, joint="curve")
    return im


def confetti():
    r = random.Random(41)
    im = paper(2)
    d = ImageDraw.Draw(im)
    cols = [(224, 52, 60), (30, 104, 190), (246, 176, 30), (20, 142, 110), (32, 32, 44), (230, 110, 160)]
    spots = [(0, 1), (2, 4), (3, 6), (4, 2), (6, 5), (7, 3), (8, 1), (8, 7), (10, 4), (11, 6), (12, 2), (13, 5), (14, 3), (15, 6)]
    for s, n in spots:
        x, y, q = (s + .5) * w / 16, h - (n + .5) * h / 8, r.uniform(13, 18)
        d.ellipse([x - q, y - q, x + q, y + q], fill=r.choice(cols))
    return im


PICTURES = [("ARCHES", arches), ("TIDE", tide), ("PLANES", planes), ("RIPPLE", ripple), ("BARK", bark),
            ("SIGNALS", signals), ("AWNING", stripes), ("FERNS", fern), ("PEN WAVES", pen_waves), ("CONFETTI", confetti)]


def pack(v):                            # eight 7-bit values -> seven bytes, the lowest first
    b = bytearray()
    for i in range(0, len(v), 8):
        n = 0
        for k, x in enumerate(v[i:i + 8]):
            n |= int(x) << (7 * k)
        b += n.to_bytes(7, "little")
    return bytes(b)


def eye(im):
    a = np.asarray(im.resize((W, H), Image.LANCZOS)).astype(float)
    y = a @ [.299, .587, .114]
    cb = 64 + (a[..., 2] - y) * .564 / 2
    cr = 64 + (a[..., 0] - y) * .713 / 2
    q = lambda c: c.reshape(H // 4, 4, W // 4, 4).mean((1, 3))
    c = np.stack([q(cb), q(cr)], -1)
    return np.clip(np.round(y / 2), 0, 127).astype(int).ravel(), np.clip(np.round(c), 0, 127).astype(int).ravel()


def main():
    out = ["/* Generated by tools/gen_pictures.py: do not edit. */", "#pragma once", "",
           f"#define PICTURES {len(PICTURES)}u", "#define PICTURE_BYTES 12600u",
           "static const char *const picture_names[PICTURES] = {" + ", ".join(f'"{n}"' for n, _ in PICTURES) + "};",
           "static const uint8_t picture_data[PICTURES][PICTURE_BYTES] = {"]
    sheet = Image.new("RGB", (2 * 330 + 10, 5 * 170 + 10), (17, 21, 29))
    for i, (name, f) in enumerate(PICTURES):
        im = f()
        y, c = eye(im)
        b = pack(y) + pack(c)
        assert len(b) == 12600
        out.append(f"    {{   /* {name} */")
        for k in range(0, len(b), 40):
            out.append("    " + ",".join(map(str, b[k:k + 40])) + ",")
        out.append("    },")
        sheet.paste(im.resize((320, 160), Image.LANCZOS), (10 + (i % 2) * 330, 10 + (i // 2) * 170))
    out.append("};")
    (root / "firmware/gen/retina_pictures.h").write_text("\n".join(out) + "\n")
    sheet.save(root / "assets/pictures.png")
    print("firmware/gen/retina_pictures.h, assets/pictures.png")


if __name__ == "__main__":
    main()
