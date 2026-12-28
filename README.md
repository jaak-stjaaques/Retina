# SYMPATHY

A firmware for two M-VAVE FM-1s that feel each other. Side by side their loops lock together; apart, they drift.

**So far this is only a signal-strength test.** It shows how strongly one FM-1 hears the other by radio, to find out
whether the distance between them can be a control. It has not been tested on a real FM-1 yet: use at your own risk.

## The test

Install the same package on both FM-1s and switch both on. They look for each other by themselves: no router, no pairing.

| On the screen | |
| --- | --- |
| The big number | How strongly this FM-1 hears the other (dBm): about -30 very near, -80 far |
| IT HEARS | What the other one says it hears |
| PER SEC | Messages heard each second (20 are sent) |
| The square | The same signal, from FAR to NEAR |
| The curve | The last 22 seconds |
| 1 to 4 | The spots measured: the average, and under it how much it wandered (smaller is steadier) |

| Button | |
| --- | --- |
| PLAY | Measure this spot for 5 seconds |
| REC | Clear the spots |
| SEL | A sound on / off: two tones, in tune when near, beating when far |

The messages are open: they hold only the signal's number, and any FM-1 with this firmware in range takes part.

## Build

GitHub builds every push; the latest package is on the branch `build`. On your own machine: `./build.sh`, and
`./tests.sh` for the simulator. Built on [fm1-base](https://github.com/charlesvestal/fm1-base) (`base/`).

## Licence and credits

GPL-3.0-only. The platform is Charles Vestal's fm1-base, on felucca-bsp by Leo Kuroshita (Hügelton Instruments); its
Wi-Fi and FM-1 to FM-1 radio are Henri David's, from [Optimist](https://github.com/w0ts/optimist). Their notices are in
`base/`.
