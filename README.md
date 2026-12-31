# RETINA

<p align="center">
  <img src="docs/screenshots/boot.png" width="320" alt="RETINA's boot screen: an eye whose iris is made of bars like a sound's harmonics">
  <img src="docs/screenshots/home.png" width="320" alt="HOME: an abstract picture of coloured planes, a line across it and the wave it makes; SCAN, ANGLE, FOCUS, AFTERIMAGE">
</p>
<p align="center">
  <img src="docs/screenshots/seq-phone.png" width="320" alt="SEQ: the notes found in what the phone sees; NOTES, DENSITY, STEPS, RATE">
  <img src="docs/screenshots/spectrum.png" width="320" alt="SPECTRUM: bars of light in the dark, read as harmonics">
</p>

> [!WARNING]
> Tested on a real FM-1, but use at your own risk.

RETINA gives the **M‑VAVE FM‑1** an eye: **your phone's camera**. What it sees is the sound, and it is the sequence.

- **The sound eye**: a line across the picture is **one cycle of the wave** (WAVE), or its **harmonics** (SPECTRUM), or you
  draw waves with a pen and it plays them (DRAWN). SCAN, ANGLE and ZOOM move the line; **FOCUS** is the filter;
  **AFTERIMAGE** lets the sound follow slowly; each ear can read a line of its own.
- **The sequence eye**: the whole picture as 2 to 32 steps, left to right in time, higher is higher, up to eight notes a
  step, always in the scale. Point it at your room. **REC** adds your own notes on top.
- **Two eyelids** (SEL): shut, an eye keeps what it saw. Freeze the sequence and change the sound while it plays, or the
  other way round; shut both and unplug the phone. What you do on HOME never touches the sequence.
- **Ten built-in pictures** play without a phone; eight USER slots keep your own, with the sound and the sequence.
- ENV, LFO (it can sweep the line), ARP with LATCH and TRAVEL (every note moves the line), reverb, tempo echo, 49 scales.
- **Dinghy inside**: MIDI clock sync, MIDI in and out, USB audio, FM‑1 Mirror, the backup page.

**The camera page**: [jaak-stjaaques.github.io/Retina](https://jaak-stjaaques.github.io/Retina/), in Chrome on an
Android phone or on a computer, with the FM‑1 on a USB‑C cable. On the FM‑1, GLO three times shows it as a QR code. iPhones
cannot do it: no browser there can talk to a USB instrument. The pictures go to your FM‑1 and nowhere else.

[Read the operator manual](docs/OPERATOR-MANUAL.md) · [Credits and licenses](LICENSING.md) · [Changelog](CHANGELOG.md)

**Version 0.0.4** builds as `retina_0.0.4.fwsc` (on the `build` branch; a tagged release: `retina-0.0.4.fwsc`).

## Build

RETINA builds like [Dinghy](https://github.com/zvenson/dinghy), the platform it is written on: Python 3 with
Pillow and NumPy, the JieLi toolchain (`tools/get_toolchain.sh`) and three files of the JieLi AC79 SDK, then `sh build.sh`
(macOS: through Docker). `sh tests/run_host.sh` runs RETINA on your computer: the screens as PNG, the sound as WAV;
`python3 tests/sound_check.py` checks
the tuning, how every picture sounds, that known dots are read as the right notes, the two eyelids, REC, SAVE, the ARP and
the worst case, with a pretend phone.
Every push to `main` builds the package on GitHub and leaves it on the `build` branch. A release is a pull request that
raises the version and adds to the changelog: merging it tags it and publishes the release.

## Credits

RETINA is written on [Dinghy](https://github.com/zvenson/dinghy) by zvenson (its platform, MIDI clock sync, MIDI, mirror and
backup kit), which carries the [Felucca](https://github.com/hugelton/Felucca) and
[SLOOP](https://github.com/isod89/sloop-fm1) platform work. Its pages, the scales, the ARP, the reverb, the echo and the
limiter come from [REMANENCE](https://github.com/jaak-stjaaques/Remanence) and the firmwares before it. The screen font is
[IBM Plex Mono](https://github.com/IBM/plex). The built-in pictures are drawn by code (`tools/gen_pictures.py`).

The firmware is distributed under [GPL-3.0-only](LICENSE). The [full credits](LICENSING.md) keep the upstream notices and
list the separately licensed assets.
