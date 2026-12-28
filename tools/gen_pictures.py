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


def iris():
    r = random.Random(3)
    im, d = canvas((26, 20, 24))
    cx, cy, R = w / 2, h / 2, h * 0.86
    for i in range(2600):
        a = r.random() * math.tau
        r0 = R * (0.30 + 0.10 * r.random())
        r1 = R * (0.55 + 0.42 * r.random())
        t = r.random()
        c = mix((236, 150, 62), (72, 140, 146), 0.5 + 0.5 * math.sin(a * 5 + t * 2)) if t < .8 else (250, 220, 160)
        c = mix(c, (30, 20, 24), r.random() * 0.55)
        wob = 0.05 * math.sin(r1 * .1)
        d.line([(cx + math.cos(a) * r0, cy + math.sin(a) * r0), (cx + math.cos(a + wob) * r1, cy + math.sin(a + wob) * r1)],
               fill=c, width=r.choice([1, 2, 2, 3]))
    d.ellipse([cx - R * .33, cy - R * .33, cx + R * .33, cy + R * .33], fill=(12, 10, 14))
    d.ellipse([cx - R * .20, cy - R * .24, cx - R * .06, cy - R * .10], fill=(244, 244, 238))
    return im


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


def bricks():
    r = random.Random(11)
    im, d = canvas((20, 20, 26))
    cols = [(201, 26, 9), (242, 205, 55), (0, 85, 191), (35, 120, 65), (244, 244, 240), (254, 138, 24), (90, 196, 220)]
    bh = h // 5
    for row in range(5):
        x = -r.choice([0, 1, 2]) * bh // 2
        last = None
        while x < w:
            n = r.choice([1, 2, 2, 3, 4])
            c = r.choice([q for q in cols if q != last])
            last = c
            bw = n * bh * 3 // 4
            y = row * bh
            d.rectangle([x, y, x + bw - 3, y + bh - 3], fill=c)
            d.rectangle([x, y + bh - 10, x + bw - 3, y + bh - 3], fill=mix(c, (0, 0, 0), .35))
            for k in range(n):
                sx = x + k * bh * 3 // 4 + 11
                d.ellipse([sx, y + 12, sx + 26, y + 38], fill=mix(c, (255, 255, 255), .35))
                d.ellipse([sx + 2, y + 16, sx + 26, y + 40], fill=mix(c, (0, 0, 0), .12))
            x += bw
    return im


def knitting():
    im, d = canvas((112, 28, 56))
    sx, sy = 32, 24
    for row in range(-1, h // sy + 2):
        for col in range(w // sx + 1):
            x, y = col * sx, row * sy
            band = (row // 2) % 4
            c = [(232, 105, 138), (232, 105, 138), (246, 226, 206), (64, 152, 160)][band]
            if band == 2 and col % 2:
                c = (64, 152, 160)
            for sgn in (-1, 1):
                p = [(x + 16 + sgn * 14, y - 8), (x + 16 + sgn * 12, y + 4), (x + 16 + sgn * 2, y + 18)]
                d.line(p, fill=mix(c, (0, 0, 0), .3), width=13, joint="curve")
                d.line([(q[0], q[1] - 2) for q in p], fill=c, width=8, joint="curve")
    return im.filter(ImageFilter.GaussianBlur(1))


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


def windows():
    r = random.Random(23)
    im, d = canvas((14, 18, 38))
    for i in range(70):
        x, y = r.random() * w, r.random() * h * .4
        d.ellipse([x, y, x + 3, y + 3], fill=(150, 160, 200))
    x = 0
    while x < w:
        bw = r.choice([72, 88, 104, 120])
        top = int(h * r.uniform(.04, .5))
        base = mix((26, 32, 62), (44, 40, 74), r.random())
        d.rectangle([x, top, x + bw - 5, h], fill=base)
        n = bw // 24
        gap = (bw - 5 - n * 13) // (n + 1)
        for yy in range(top + 12, h, 25):
            for k in range(n):
                lit = r.random()
                c = (255, 206, 104) if lit < .30 else (255, 146, 78) if lit < .38 else (140, 214, 236) if lit < .44 else mix(base, (0, 0, 0), .35)
                xx = x + gap + k * (13 + gap)
                d.rectangle([xx, yy, xx + 13, yy + 14], fill=c)
        x += bw
    return im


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


PICTURES = [("IRIS", iris), ("TIDE", tide), ("TOY BRICKS", bricks), ("KNITTING", knitting), ("BARK", bark),
            ("CITY AT NIGHT", windows), ("AWNING", stripes), ("FERNS", fern), ("PEN WAVES", pen_waves), ("CONFETTI", confetti)]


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
