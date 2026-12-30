# RETINA operator manual

## The idea in one minute

<p align="center"><img src="screenshots/boot.png" width="320" alt="The boot screen: an eye whose iris is made of bars like a sound's harmonics, orange and blue; RETINA"></p>

RETINA gives the FM-1 **an eye**: your phone's camera. What the eye sees **is the sound**, and it is **the sequence**.

- A **line** lies across the picture. The light and dark along it are **one cycle of the wave** you hear. Move the line
  (SCAN), turn it (ANGLE), or point the camera at something else, and the sound changes.
- A second eye reads **the whole picture as a sequence**: left to right is time, higher is higher. Whatever stands out in
  the picture plays, always in the scale.
- Each eye has **an eyelid**: **SEL**. Shut, it keeps what it saw. Freeze a sequence you like and go on changing the sound
  while it plays, or the other way round. With both shut you can unplug the phone and play on.
- **No phone? It plays anyway**: ten pictures are built in.

```
                     ┌─► the SOUND eye ────► a line across it ──► the wave ──► the voices ─► FX ─► out
 the camera (phone) ─┤       (SEL on HOME)                                      ▲
 or a picture        │                                         the keys, MIDI, ARP
 (PRESETS)           └─► the SEQUENCE eye ─► the whole picture ──► the steps ──┘
                             (SEL on SEQ)
```

## The first minute

1. Switch it on and play: that is **HALO**, the first picture. Turn **PRESETS**: every picture sounds different.
2. Turn knob 1 (**SCAN**): the line moves over the picture and the sound with it. Turn knob 3 (**FOCUS**): soft, sharp.
3. Turn **ALGORITHM**: the same picture read another way.
4. Press **SEQ**, then **PLAY**: the picture plays. Turn knob 1 (**NOTES**): how many notes a step may have.
5. Now the phone. Press **GLO three times**: a QR code. Scan it with an Android phone and open the page in Chrome.

## The phone

<p align="center"><img src="screenshots/phone.png" width="320" alt="The PHONE page: a large QR code, the address jaak-stjaaques.github.io/Retina, THE PHONE IS HERE"></p>

You need an **Android phone with Chrome**, or a computer with a camera and Chrome or Edge, and a **USB-C cable**. An
iPhone cannot do it: no browser on it can talk to a USB instrument.

1. On the FM-1 press **GLO** three times and scan the code (or open **jaak-stjaaques.github.io/Retina**).
2. Plug the FM-1 into the phone. If the phone asks what to use USB for, choose **MIDI**.
3. Press **Start** and allow the camera and MIDI.
4. The FM-1 says **THE PHONE IS HERE: LOOK!** and opens the eye of the page you are on. **SEL** shuts it and opens it again.
   The other eye has its own: go to its page and press **SEL** there.

On the page:

| Button | What it does |
| --- | --- |
| **Snap** | Holds the picture still. Again: go on. |
| **Ink** | Turns a drawing into clean black on white, for DRAWN and for drawn sequences. |
| **Light** | The phone's lamp (if it has one the browser may use). |
| **Flip** | The other camera. |
| **Photo** | A picture you already have. |

The page also shows the FM-1's line, or its notes, over the camera's picture. Hold the phone sideways: it sees more. The
pictures go over the cable to your FM-1 and nowhere else. If the phone is unplugged, open eyes simply keep the last picture.

## The buttons

| Button | What it does |
| --- | --- |
| **HOME** | The sound eye: SCAN, ANGLE, FOCUS, AFTERIMAGE. |
| **EDIT** | CONTRAST, WIDTH, DRIFT, SUB. |
| **ENV** | ATTACK, DECAY, SUSTAIN, RELEASE. |
| **FX** | SPACE, REVERB, ECHO TIME, ECHO. |
| **LFO** | TARGET, RATE, DEPTH, SHAPE. LFO again: on / off. |
| **ARP** | PATTERN, RATE, RANGE, TRAVEL. ARP again: on / off. **Hold ARP: LATCH.** |
| **SEQ** | The sequence eye: NOTES, DENSITY, STEPS, RATE. SEQ again: GATE, SWING, OCTAVE. **Hold SEQ: your own notes are cleared.** |
| **GLO** | The keys choose the KEY. SCALE, GLIDE, TEMPO. Again: CONCERT, MIDI CH, SYNC. Again: the phone's QR code. |
| **SEL** | **The eyelid** of the page you are on: the sequence eye's on SEQ, the sound eye's everywhere else. Lit: open. |
| **PLAY** | The sequence, start and stop. |
| **REC** | Your own notes, on top of the picture's. |
| **SAVE** | Asks for a USER slot; **SAVE again**: saved. |
| **OCT− / OCT+** | The keys an octave down or up; on SEQ the sequence. |

| Encoder, on every page | |
| --- | --- |
| **ALGORITHM** | How the picture is read: WAVE, SPECTRUM, DRAWN. |
| **PRESETS** | The pictures: ten built in, then USER 1 to 8. On SEQ for the sequence, on GLO for both, elsewhere for the sound. |
| **SELECT** | ZOOM: the line gets shorter, so a small part of the picture fills the whole wave. |

## HOME: the sound eye

<p align="center"><img src="screenshots/home.png" width="320" alt="HOME: planes of colour with a glowing wave along a line across them; a shut eye, a phone, the level; SCAN 42%, ANGLE LEVEL, FOCUS 72%, AFTERIMAGE 59 MS">
<img src="screenshots/home-phone.png" width="320" alt="HOME with a phone: the eye is open, the phone lit; THE PHONE IS HERE: LOOK!"></p>

The picture, the line across it, and the wave it makes, drawn on the line. On the right: the eye (open or shut), the
phone (lit when it is there) and the level. Everything lit takes its colour from the picture.

| Knob | | |
| --- | --- | --- |
| 1 | **SCAN** | Where the line lies, from the top of the picture to the bottom. |
| 2 | **ANGLE** | Turns the line. At 90 degrees it stands upright and SCAN moves it sideways. |
| 3 | **FOCUS** | From soft (dark, round) to sharp (bright, every detail). This is the filter. |
| 4 | **AFTERIMAGE** | How slowly the sound follows what the eye sees: from at once to a few seconds. |

A blank wall is silent. That is not a fault: there is nothing to see.

### ALGORITHM: three ways to read a picture

<p align="center"><img src="screenshots/spectrum.png" width="320" alt="SPECTRUM on bars of light in the dark"> <img src="screenshots/drawn.png" width="320" alt="DRAWN: three pen lines on paper, the chosen one red"></p>

- **WAVE**: the light and dark along the line is the wave itself.
- **SPECTRUM**: the line shows how loud each harmonic is, low on the left, high on the right.
- **DRAWN**: draw waves with a thick pen on light paper, one under another, left to right. Each is one cycle; SCAN goes
  smoothly from one to the next. ANGLE leans the wave. On the page, press **Ink** for a clean line.

## EDIT

<p align="center"><img src="screenshots/edit.png" width="320" alt="EDIT: the wave each ear hears; CONTRAST, WIDTH, DRIFT, SUB"></p>

The wave you hear. With WIDTH or DRIFT up there are two: one for the left ear, one for the right.

| Knob | | |
| --- | --- | --- |
| 1 | **CONTRAST** | As a photo's: from soft greys to hard black and white, from gentle to harsh. On SPECTRUM only the brightest harmonics stay. |
| 2 | **WIDTH** | Stereo. The line splits in two, one for each ear, further and further apart in the picture: the two ears hear the same note with a different tone. Best on headphones. |
| 3 | **DRIFT** | The line trembles, so the sound is never quite still. |
| 4 | **SUB** | A pure tone an octave below. |

## ENV

<p align="center"><img src="screenshots/env.png" width="320" alt="ENV: a note's loudness while held and after letting go"></p>

**ATTACK** (how fast a note comes in), **DECAY** (how fast it falls to the held level), **SUSTAIN** (that level),
**RELEASE** (how long it rings when you let go). For the keys, the ARP and the sequence alike.

## FX

<p align="center"><img src="screenshots/fx.png" width="320" alt="FX: an arch for the space, bars for the echoes"></p>

**SPACE** (how large the room is), **REVERB** (how much of it), **ECHO TIME** (in beats: it keeps the tempo), **ECHO** (how
much, and how long it goes on).

## LFO

<p align="center"><img src="screenshots/lfo.png" width="320" alt="LFO: its shape with a dot where it is"></p>

A slow hand on the picture. **TARGET**: SCAN (the line sweeps), ANGLE (it turns), FOCUS, ZOOM, or VIBRATO (the pitch).
**RATE**, **DEPTH**, **SHAPE**. Press LFO again to switch it on or off; turning DEPTH up switches it on.

## ARP

<p align="center"><img src="screenshots/arp.png" width="320" alt="ARP: the held notes as steps, the one sounding white"></p>

Press ARP, press it again for **ON**, and hold some keys. **Hold ARP** for **LATCH**: it plays on when you let go.

**PATTERN** (UP, DOWN, UP DOWN, RANDOM, AS PLAYED), **RATE**, **RANGE** (1 to 3 octaves), and **TRAVEL**: every note moves
the line further along the picture, there and back, so every note sounds different.

## SEQ: the sequence eye

<p align="center"><img src="screenshots/seq.png" width="320" alt="SEQ: a sheet of coloured dots, each a note; the step now playing lit">
<img src="screenshots/seq-phone.png" width="320" alt="SEQ with a phone looking at glowing ovals: the notes it found"></p>

The whole picture is a grid: left to right is time, eight rows are eight notes of the scale, the highest on top. What
**stands out** plays: things darker than what is round them, strong colours, and in the dark, lights. Something long is held.

Open this eye (**SEL**) and point the camera at your room: it plays what it sees, and follows as you move. When you like
it, shut the eye. It plays on while you go to HOME and change the sound.

| Knob | | |
| --- | --- | --- |
| 1 | **NOTES** | The most notes a step may have, 1 to 8: the strongest stay. **ONLY YOURS** (0): the picture is silent and only what you recorded plays. |
| 2 | **DENSITY** | How easily something counts. Higher: more notes. |
| 3 | **STEPS** | 2 to 32. The picture is always read whole. |
| 4 | **RATE** | How long a step is. |

NOTES and DENSITY work on a frozen sequence too.

### Keep the sequence, change the sound

1. On SEQ, press **SEL** when you like what you hear: the eye shuts, the sequence stays.
2. Press **HOME**. Turn **PRESETS** for another picture, or press **SEL** and let the phone make the sound.

Nothing you do on HOME changes the sequence any more. If the sequence still moves with the phone, its eye is open: HOME says
**THE SEQUENCE FOLLOWS THE PHONE**. Go to SEQ and press SEL. It works the other way round too.

### SEQ again, and REC

<p align="center"><img src="screenshots/seq-rec.png" width="320" alt="SEQ, second page, recording: your notes as white dots; GATE, SWING, OCTAVE, YOUR NOTES 2"></p>

**GATE** (short to long notes), **SWING** (every other step a little late), **OCTAVE** (of the sequence; OCT− / OCT+ do the
same here).

**REC** adds what you play to the loop, round after round, on top of the picture's notes: up to four a step, shown as white
dots. If nothing is playing, REC starts it. Turn **SCAN** while recording and its movement is recorded too; turn it later
and your hand takes over until the next recorded step. REC again stops recording, the loop plays on. **Hold SEQ** clears
your notes and the recorded SCAN. (With the ARP on, REC does not record the keys.)

## GLO

<p align="center"><img src="screenshots/glo.png" width="320" alt="GLO: the KEY and the scale on a keyboard; KEY, SCALE, GLIDE, TEMPO"> <img src="screenshots/glo2.png" width="320" alt="GLO, second page: CONCERT, MIDI CH, SYNC"></p>

- **On this page the keys choose the KEY** of everything: the keys, the ARP and the sequence.
- **SCALE**: 49 of them. Every key is taken to the nearest note of the scale, so nothing clashes. **CHROMATIC** gives you all
  twelve notes.
- **GLIDE**: notes slide into one another. **TEMPO**: 40 to 240.
- GLO again: **CONCERT** (fine tuning, in cents), **MIDI CH** (OMNI or 1 to 16), **SYNC** (AUTO follows a MIDI clock).
- GLO again: the phone's QR code.

## PRESETS and SAVE

<p align="center"><img src="screenshots/save.png" width="320" alt="SAVE asks: SAVE TO USER 1? SAVE: YES"></p>

The ten pictures: **HALO**, **TIDE**, **PLANES**, **RIPPLE**, **BARK**, **SIGNALS**, **AWNING**, **FERNS**, **PEN WAVES**,
**CONFETTI**. Each comes with its own way of being played. Then **USER 1** to **8**.

**The page decides what PRESETS changes:**

| Page | What changes |
| --- | --- |
| **HOME** (and EDIT, ENV, FX, LFO, ARP) | Only the sound. The sequence stays. |
| **SEQ** | Only the sequence. The sound stays. |
| **GLO** | Both. This brings back a whole USER slot, with its KEY, SCALE and TEMPO. |

**SAVE** asks where: turn PRESETS for another slot, press **SAVE again** to save. A USER slot keeps both pictures, the sound,
the sequence with your own notes, the KEY, the SCALE and the TEMPO. The sound stops for a moment while it is written. SAVE
also remembers the GLO settings for the next time you switch on.

## MIDI

Notes in and out over USB and in over TRS; the ARP and the sequence send their notes too. MIDI clock in (SYNC AUTO).

| CC | |
| --- | --- |
| 1 | LFO DEPTH (the mod wheel) |
| 7 | Volume |
| 20, 21, 22, 23 | SCAN, ANGLE, FOCUS, AFTERIMAGE |
| 24, 25, 26, 27 | CONTRAST, WIDTH, DRIFT, SUB |
| 28, 29, 30, 31 | ZOOM, REVERB, ECHO, DENSITY |
| 64 | Sustain pedal |

Program change 1 to 18: the ten pictures, then the USER slots.
