#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""RETINA's sound check: the firmware on the computer (the host build), driven through the FM-1's panel, with a pretend
phone on its USB (tests/host.c).

  python3 tests/sound_check.py

  SILENT    power-on: silence, and nothing plays by itself
  TUNE      a key plays its own note, on every algorithm; OCT, KEY and SCALE move it
  SHARP     FOCUS: a soft picture has few harmonics, a sharp one many; SCAN changes the sound
  ALIAS     the highest keys: nothing but the note and its harmonics
  PICTURES  every built-in picture, a chord: LEVEL (RMS), PEAK, DC
  BLANK     the phone looks at a blank wall: silence
  PEN       DRAWN finds the three pen lines
  READ      a picture with known dots plays exactly those notes, at those steps
  NOTES     never more notes a step than NOTES allows
  LIDS      shut eyes keep the sound and the sequence whatever the phone sees; each eye by itself; pulling the phone out
            changes nothing
  PLUGGED   with the phone plugged in: keys, chords, the ARP and the sequence start and stop as they should, nothing hangs
  APART     PRESETS on HOME never touches the sequence, stopped or playing; on SEQ never the sound; on GLO it changes both
  REC       a recorded note comes round every time, and hold SEQ clears it; the recorded SCAN moves the sound
  SAVE      a USER slot brings back the sound and the sequence note for note
  ARP       the held notes, one at a time; LATCH goes on when the keys are let go; off with one press
  STEREO    WIDTH: the two ears differ; WIDTH at 0: they do not
  WORST     everything up: eight notes a step, the ARP, long releases, echo and reverb
A scenario FAILS when PEAK > 17500 (the soft ceiling sits at 16000), the DC > 300, a sound is silent, or something above
does not happen. The WAVs: build/host/check/."""
import array
import math
import re
import subprocess
import sys
import wave
from pathlib import Path

import eye
import gen_pictures
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build/host/check"
BIN = OUT / "dinghy"
FS = 44100

OCT_DN, OCT_UP, FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC = range(14)
E_SEL, E_ALG, K1, K2, K3, K4, E_PRE = range(7)
NAMES = [n for n, _ in gen_pictures.PICTURES]
C4, DS4, G4, C5 = 1 << 7, 1 << 10, 1 << 14, 1 << 19
PENT = [0, 3, 5, 7, 10]
fails = []


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    subprocess.run(["cc", "-O2", "-Wall", "-Wno-unused-function", "-DDINGHY_HOST", '-DAPP_VER="check"',
                    "-Ifirmware/hal", "-Ifirmware/src", "-Ifirmware/gen", "-o", str(BIN), "firmware/src/dinghy.c"],
                   cwd=ROOT, check=True)


def run(name, lines, end):
    """-> left, right, the notes sent ([ms, on, note])"""
    script = OUT / f"{name}.txt"
    script.write_text("\n".join(lines + [f"{end} end"]) + "\n")
    p = subprocess.run([str(BIN), str(OUT / name), str(script)], cwd=ROOT, check=True, capture_output=True, text=True, timeout=120)
    with wave.open(str(OUT / f"{name}.wav")) as w:
        a = array.array("h", w.readframes(w.getnframes()))
    notes = [(int(t), s == "90", int(n)) for t, s, n in re.findall(r"(\d+) ms  MIDI out (90|80) (\d+)", p.stdout)]
    return a[0::2], a[1::2], notes


def cam(name, im):
    f = OUT / f"{name}.eye"
    f.write_bytes(eye.raw(im))
    return str(f)


def seg(x, t0, t1):
    return x[int(t0 * FS):int(t1 * FS)]


def rms(x):
    return math.sqrt(sum(v * v for v in x) / len(x)) if len(x) else 0.0


def peak(x):
    return max((abs(v) for v in x), default=0)


def dc(x):
    return abs(sum(x) / len(x)) if len(x) else 0.0


def check(name, ok, detail):
    print(("ok    " if ok else "FAIL  ") + f"{name}: {detail}", flush=True)
    if not ok:
        fails.append(name)


def tone(x, f):
    k = 2 * math.cos(2 * math.pi * f / FS)
    s1 = s2 = 0.0
    n = len(x)
    for i, v in enumerate(x):
        s0 = v * (0.5 - 0.5 * math.cos(2 * math.pi * i / n)) + k * s1 - s2
        s2, s1 = s1, s0
    return math.sqrt(max(0.0, s1 * s1 + s2 * s2 - k * s1 * s2)) / n * 4


def hz(n):
    return 440 * 2 ** ((n - 69) / 12)


def pitch(x):
    """the note: the shortest lag at which the sound repeats itself"""
    a = np.asarray(x[:6000], float)              # (eight points a sample: a lag is seldom a whole number of samples)
    a = np.interp(np.arange(0, len(a) - 1, 1 / 8), np.arange(len(a)), a)
    n = len(a) // 2
    best = [(float(np.dot(a[:n], a[k:k + n]) / math.sqrt(np.dot(a[:n], a[:n]) * np.dot(a[k:k + n], a[k:k + n]))), k) for k in range(120, 5600, 2)]
    top = max(c for c, _ in best)
    k = next(k for i, (c, k) in enumerate(best) if c > top - .03 and c >= best[min(i + 1, len(best) - 1)][0])
    return round(69 + 12 * math.log2(FS * 8 / k / 440))


def bright(x, note):
    a = [tone(x, hz(note) * h) for h in range(1, 33) if hz(note) * h < 20000]
    return sum(h * v for h, v in enumerate(a, 1)) / (sum(a) + 1e-9)


def ons(notes, t0=0, t1=10 ** 9):
    return [(t, n) for t, on, n in notes if on and t0 <= t < t1]


def cycle(notes, start, ms=2400):
    """what sounds in one round of the sequence: (step, note) pairs (16 steps at 100 BPM, 1/16)"""
    return sorted((round((t - start) / (ms / 16)) % 16, n) for t, n in ons(notes, start - 40, start + ms - 40))


def preset(t, k, page=None):
    return ([f"{t} btn {page}"] if page is not None else []) + [f"{t + 20} enc {E_PRE} {k}"]


def main():
    build()
    x, _, notes = run("silent", [], 4000)
    check("SILENT", peak(x) == 0 and not notes, f"peak {peak(x)}, {len(notes)} notes in 4 s")

    x, _, _ = run("tune", ["1000 keys 0x80", f"2000 enc {E_ALG} 1", "3000 keys 0", f"3050 enc {E_ALG} -1", f"3100 btn {OCT_UP}", "4000 keys 0x80", "5000 keys 0",
                           f"5100 btn {OCT_DN}", f"5200 btn {GLO}", "5300 keys 0x1", "5400 keys 0", f"5500 btn {HOME}", "6000 keys 0x80", "7000 keys 0"], 7500)
    got = [pitch(seg(x, a, a + .3)) for a in (1.5, 2.5, 4.5, 6.5)]
    check("TUNE", got == [60, 60, 72, 65], f"C4 on WAVE, SPECTRUM, an octave up, in the KEY of F (its C key plays F): {got}")

    x, _, _ = run("sharp", preset(500, 2) + ["1000 keys 0x80", f"1500 enc {K3} -40", f"3000 enc {K3} 50", f"4500 enc {K1} 20", "6000 keys 0"], 6500)
    a, b, c = seg(x, 2.4, 2.7), seg(x, 4, 4.3), seg(x, 5.5, 5.8)
    ba, bb = bright(a, 60), bright(b, 60)
    diff = sum(abs(tone(b, hz(60) * h) / rms(b) - tone(c, hz(60) * h) / rms(c)) for h in range(1, 12))
    check("SHARP", ba < 2.5 and bb > 3 * ba and diff > .3, f"brightness {ba:.2f} soft, {bb:.2f} sharp; SCAN moves the harmonics by {diff:.2f}")

    x, _, _ = run("alias", preset(500, 2) + [f"600 enc {K3} 50", f"700 btn {FX}", f"750 enc {K2} -50", f"760 enc {K4} -50", f"800 btn {OCT_UP}", f"850 btn {OCT_UP}", f"900 btn {OCT_UP}", f"1000 keys {1 << 19:#x}", "2200 keys 0"], 2500)
    s = seg(x, 1.7, 2.0)
    f0 = hz(96)
    inh = max(tone(s, f0 * h) for h in (.37, .61, .83, 1.29, 1.71, 2.43))
    check("ALIAS", inh < .01 * tone(s, f0) + 3 and pitch(seg(x, 1.7, 1.9)) == 96, f"C7: {tone(s, f0):.0f}, between its harmonics at most {inh:.1f}")

    for i, n in enumerate(NAMES):
        x, _, _ = run(f"picture{i}", preset(500, i) + [f"1000 keys {C4 | DS4 | G4:#x}", "4000 keys 0"], 5000)
        s = seg(x, 2, 4)
        check(f"PICTURE {n}", rms(s) > 500 and peak(x) <= 17500 and dc(s) < 300, f"LEVEL {rms(s):.0f}  PEAK {peak(x)}  DC {dc(s):.1f}")

    wall = cam("wall", Image.new("RGB", (640, 320), (180, 176, 168)))
    x, _, _ = run("blank", [f"1000 cam {wall}", "3000 keys 0x80", "5000 keys 0"], 5500)
    check("BLANK", rms(seg(x, 4, 5)) < 40, f"a blank wall: RMS {rms(seg(x, 4, 5)):.1f}")

    x, _, _ = run("pen", preset(500, 8) + ["1000 keys 0x80", f"2000 enc {K1} 50", f"3000 enc {K1} 50", "4000 keys 0"], 4500)
    w = [seg(x, t, t + .3) for t in (1.6, 2.6, 3.6)]
    odd = [tone(s, hz(60) * 6) / rms(s) for s in w]
    check("PEN", all(rms(s) > 500 for s in w) and odd[2] > 2.5 * odd[1], f"three pen lines: levels {[round(rms(s)) for s in w]}, the sixth harmonic {[round(v, 3) for v in odd]} (only the last has it)")

    # the dots of CONFETTI (tools/gen_pictures.py): step, row -> the note of the row in C minor pentatonic
    spots = [(0, 1), (2, 4), (3, 6), (4, 2), (6, 5), (7, 3), (8, 1), (8, 7), (10, 4), (11, 6), (12, 2), (13, 5), (14, 3), (15, 6)]
    want = sorted((s, 48 + PENT[r % 5] + 12 * (r // 5)) for s, r in spots if (s, r) != (8, 7))
    both = sorted((s, 48 + PENT[r % 5] + 12 * (r // 5)) for s, r in spots)
    _, _, notes = run("read", preset(500, 9, SEQ) + [f"900 enc {K1} 1", f"1000 btn {PLAY}"], 6000)
    t0 = ons(notes)[0][0]
    got = cycle(notes, t0)
    check("READ", got == both, f"{len(got)} notes, {len(set(got) ^ set(both))} wrong" + ("" if got == both else f": {got}"))

    worst = {}
    for limit in (1, 2, 4, 8):
        lines = [f"1000 cam {cam('bark', gen_pictures.bark())}", f"1100 btn {SEQ}", f"1200 btn {SEL}", f"1300 enc {K1} -8", f"1400 enc {K1} {limit}", f"1450 enc {K2} 25", f"2500 btn {PLAY}"]
        _, _, notes = run(f"notes{limit}", lines, 9000)
        at = {}
        for t, n in ons(notes):
            at.setdefault(round(t / 20), set()).add(n)
        worst[limit] = max(len(v) for v in at.values())
    check("NOTES", all(worst[k] <= k for k in worst) and worst[4] > 1, f"bark, the most notes at once for 1, 2, 4, 8: {list(worst.values())}")

    a, b = cam("planes", gen_pictures.planes()), cam("signals", gen_pictures.signals())
    # both eyes open on A; shut the sequence eye, look at B: the sequence stays, the sound changes; shut the sound eye, back to A
    lines = [f"1000 cam {a}", f"1500 btn {SEQ}", f"1600 btn {SEL}", f"2500 btn {PLAY}", f"5500 btn {SEL}", f"5600 cam {b}", "13000 cam off"]
    _, _, notes = run("lids", lines, 20000)
    t0 = ons(notes)[0][0]
    c = [cycle(notes, t0 + 2400 * k) for k in (2, 3, 5, 6)]
    x, _, _ = run("lids2", [f"1000 cam {a}", "2000 keys 0x80", f"4000 btn {SEL}", f"5000 cam {b}", "7500 cam off", "9000 keys 0"], 9500)
    y, _, _ = run("lids3", [f"1000 cam {a}", "2000 keys 0x80", f"5000 cam {b}", "9000 keys 0"], 9500)

    def spectrum(s):
        return [tone(s, hz(60) * h) / rms(s) for h in range(1, 12)]

    def far(p, q):
        return sum(abs(i - j) for i, j in zip(spectrum(p), spectrum(q)))
    kept, moved = far(seg(x, 3.5, 3.8), seg(x, 8.5, 8.8)), far(seg(y, 3.5, 3.8), seg(y, 8.5, 8.8))
    check("LIDS sequence", len(c[0]) > 4 and all(k == c[0] for k in c), f"{len(c[0])} notes, the same after the picture changed and the phone left: {[k == c[0] for k in c]}")
    check("LIDS sound", kept < .05 and moved > .3, f"shut: the harmonics moved by {kept:.3f}; open: {moved:.2f}")

    lines = [f"1000 cam {a}", "2000 keys 0x80", "2400 keys 0", f"2800 keys {C4 | DS4 | G4:#x}", "3200 keys 0", f"4000 btn {ARP}", f"4100 btn {ARP}",
             f"4200 keys {C4 | G4:#x}", "5200 keys 0", f"5400 btn {ARP}", f"6000 btn {SEQ}", f"6100 btn {SEL}", f"6500 btn {PLAY}", f"11000 btn {PLAY}"]
    x, _, notes = run("plugged", lines, 15000)
    down = {}
    for _, on, n in notes:
        down[n] = down.get(n, 0) + (1 if on else -1)
    first = [(on, n) for t, on, n in notes if t < 3900]
    check("PLUGGED", first == [(True, 60), (False, 60)] + [(True, n) for n in (60, 63, 67)] + [(False, n) for n in (60, 63, 67)] and not any(down.values())
          and len(ons(notes, 6500, 11000)) > 10 and rms(seg(x, 14, 15)) < 60,
          f"a key, a chord, the ARP ({len(ons(notes, 4000, 5400))} notes), the sequence ({len(ons(notes, 6500, 11000))}): every note let go, silence at the end")

    lines = [f"1000 cam {a}", f"1500 btn {SEQ}", f"1600 btn {SEL}", f"3000 btn {SEL}", f"3100 btn {PLAY}", f"8200 btn {PLAY}", f"8500 btn {HOME}", f"8600 enc {E_PRE} 4", f"9000 btn {PLAY}",
             f"11600 enc {E_PRE} 1", f"14500 btn {PLAY}", "18000 keys 0x80", "19000 keys 0", f"19100 btn {SEQ}", f"19200 enc {E_PRE} 9", f"19300 btn {HOME}", "20500 keys 0x80", "21500 keys 0",
             f"21600 btn {GLO}", f"21700 enc {E_PRE} -5", f"21800 btn {HOME}", "23000 keys 0x80", "24000 keys 0", f"24100 btn {PLAY}"]
    x, _, notes = run("apart", lines, 28000)
    p = [ons(notes, t0, t1) for t0, t1 in ((3000, 8200), (8900, 14500), (24000, 28000))]
    c = [cycle(notes, p[0][0][0]), cycle(notes, p[1][0][0]), cycle(notes, p[1][0][0] + 2400), cycle(notes, p[2][0][0])]
    same, other = far(seg(x, 18.6, 18.9), seg(x, 21.1, 21.4)), far(seg(x, 18.6, 18.9), seg(x, 23.6, 23.9))
    check("APART", len(c[0]) > 4 and c[1] == c[0] and c[2] == c[0] and c[3] != c[0] and same < .05 and other > .1,
          f"HOME's PRESETS stopped and playing: the sequence stays {c[1] == c[0]} {c[2] == c[0]}; SEQ's: the sound moves by {same:.3f}; GLO's changes both ({c[3] != c[0]}, {other:.2f})")

    # REC on an empty picture (NOTES at 0): one key on the beat
    base = [f"500 btn {SEQ}", f"600 enc {K1} -8"]
    _, _, notes = run("rec", base + [f"1000 btn {REC}", "1620 keys 0x80", "1900 keys 0", f"3200 btn {REC}", f"9000 btndown {SEQ}", f"10000 btnup {SEQ}"], 14000)
    t = [k for k, n in ons(notes) if n == 60]
    gaps = [round((q - p) / 10) * 10 for p, q in zip(t[1:], t[2:])]
    check("REC", len(t) == 4 and all(abs(g - 2400) < 30 for g in gaps), f"the note came at {t} ms (the first by hand), nothing after the clear at 9700")
    x, _, _ = run("recscan", preset(300, 2) + base + [f"900 btn {HOME}", f"1000 btn {REC}", "1050 keys 0x80", f"1100 enc {K1} -42", f"2300 enc {K1} 90", f"3300 btn {REC}"], 10500)
    q = far(seg(x, 5.95, 6.25), seg(x, 7.15, 7.45))
    check("REC SCAN", q > .3, f"the recorded SCAN moves the held sound's harmonics by {q:.2f} from one half of the loop to the other")

    lines = [f"1000 cam {a}", f"1500 btn {SEQ}", f"1600 btn {SEL}", f"3000 btn {SEL}", f"3050 btn {HOME}", f"3100 btn {SEL}", "3200 cam off", f"3300 enc {K1} 7",
             "4000 keys 0x80", "5000 keys 0", f"5100 btn {PLAY}", f"10000 btn {PLAY}", f"10500 btn {SAVE}", f"10700 btn {SAVE}",
             f"10900 btn {GLO}", f"11000 enc {E_PRE} -30", f"11100 btn {HOME}", "11500 keys 0x80", "12500 keys 0", f"12900 btn {GLO}", f"13000 enc {E_PRE} 10", f"13100 btn {HOME}", "14000 keys 0x80", "15000 keys 0", f"15100 btn {PLAY}"]
    x, _, notes = run("save", lines, 20000)
    n1, n2 = [n for n in ons(notes, 5090, 10000)], [n for n in ons(notes, 15090, 20000)]
    s1, s2 = cycle(notes, n1[0][0]), cycle(notes, n2[0][0])
    same, other = far(seg(x, 4.5, 4.8), seg(x, 14.5, 14.8)), far(seg(x, 4.5, 4.8), seg(x, 12, 12.3))
    check("SAVE", s1 == s2 and len(s1) > 4 and same < .03 and other > .1, f"{len(s1)} notes back as they were: {s1 == s2}; the sound {same:.3f} away (another picture: {other:.2f})")

    _, _, notes = run("arp", [f"1000 btn {ARP}", f"1100 btn {ARP}", f"1500 keys {C4 | DS4 | G4:#x}", "3000 keys 0", f"4000 btndown {ARP}", f"5000 btnup {ARP}",
                              f"5500 keys {C4 | G4:#x}", "6000 keys 0", f"9000 btn {ARP}"], 11000)
    p1, gap, p2, end = ons(notes, 1500, 3000), ons(notes, 3100, 5400), ons(notes, 6200, 8900), ons(notes, 9200)
    check("ARP", [n for _, n in p1[:4]] == [60, 63, 67, 60] and not gap and len(p2) > 15 and {n for _, n in p2} == {60, 67} and not end,
          f"{[n for _, n in p1[:6]]}, then silence; LATCH: {len(p2)} notes with the keys let go; {len(end)} once it is off")

    left, right, _ = run("stereo", preset(300, 2) + [f"400 btn {FX}", f"450 enc {K2} -50", f"500 btn {HOME}", "1000 keys 0x80", f"1800 btn {EDIT}", f"1900 enc {K2} 30", "4000 keys 0"], 4500)
    d0 = rms([p - q for p, q in zip(seg(left, 1.2, 1.7), seg(right, 1.2, 1.7))])
    d1 = rms([p - q for p, q in zip(seg(left, 3, 3.8), seg(right, 3, 3.8))])
    check("STEREO", d1 > 3 * d0 and d1 > 300, f"the ears differ by {d0:.0f} with one line, {d1:.0f} with WIDTH")

    lines = preset(300, 4) + [f"400 btn {ENV}", f"420 enc {K3} 50", f"440 enc {K4} 40", f"460 btn {FX}", f"480 enc {K1} 50", f"500 enc {K2} 50", f"520 enc {K4} 50",
                              f"540 btn {EDIT}", f"560 enc {K1} 50", f"580 enc {K2} 30", f"600 enc {K4} 50", f"620 btn {SEQ}", f"640 enc {K1} 8", f"660 enc {K2} 50",
                              f"700 btn {ARP}", f"800 btn {ARP}", "900 keys 0x24924", f"1000 btn {PLAY}"]
    x, r, _ = run("worst", lines, 12000)
    pk = max(peak(x), peak(r))
    check("WORST", pk <= 17500 and rms(seg(x, 6, 11)) > 2000, f"PEAK {pk}, LEVEL {rms(seg(x, 6, 11)):.0f}")

    print("the sound check " + ("passed" if not fails else f"FAILED: {', '.join(fails)}"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
