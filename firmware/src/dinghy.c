/* SPDX-License-Identifier: GPL-3.0-only */
/* RETINA: an FM-1 firmware on Dinghy. The phone's camera is an eye, and what it sees is the sound and the sequence.
 *
 *   HOME  the sound eye. SCAN (where the line lies), ANGLE, FOCUS (soft .. sharp), AFTERIMAGE (how slowly the sound follows)
 *   EDIT  CONTRAST, WIDTH (each ear its own line), DRIFT (the line trembles), SUB
 *   ENV   ATTACK, DECAY, SUSTAIN, RELEASE
 *   FX    SPACE, REVERB, ECHO TIME, ECHO
 *   LFO   TARGET, RATE, DEPTH, SHAPE. LFO again: on / off
 *   ARP   PATTERN, RATE, RANGE, TRAVEL (every note moves the line along). ARP again: on / off, hold: LATCH
 *   SEQ   the sequence eye. NOTES, DENSITY, STEPS, RATE; SEQ again: GATE, SWING, OCTAVE. Hold SEQ: your notes are cleared
 *   GLO   the keys set the KEY. SCALE, GLIDE, TEMPO; again: CONCERT, MIDI CH, SYNC; again: PHONE (the QR code)
 *   SEL   opens and shuts the eye of the page you are on (SEQ: the sequence eye, the others: the sound eye)
 *   PLAY  the sequence.  REC: what you play goes into it, on top of the picture's notes
 *   SAVE  twice: the pictures, the sound and the sequence into a USER slot (PRESETS chooses it in between)
 *   SELECT ZOOM.  ALGORITHM how the picture is read (WAVE, SPECTRUM, DRAWN).  PRESETS the pictures
 *
 * The files: eye_link.h (the phone's pictures coming in), eye.h (from a picture to a sound and a sequence), retina.h (the
 * voices, the ARP, the sequence, the space, the limiter; the audio interrupt), scale.h (the scales), this file (the
 * settings, the keys, the pages). platform.c and the kit_*.h are Dinghy's. */
#include <stdint.h>
#define APP_NAME "RETINA"
static void app_idle(void);
static void clock_rt(uint32_t st);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI in */
#define MIDI_RT_HOOK(st) clock_rt(st)           /* clock and transport as they arrive: kit_clock.h */
#define LCD_MIRROR 1                            /* FM-1 Mirror: kit_mirror.h */
#define CV_MAX (240u * 72u)
#define BACKUP_TAG0 'R'
#define BACKUP_TAG1 'T'
#include "eye_link.h"
#define SYSEX_RX_HOOK(b) eye_rx(b)              /* the phone's pictures, as they arrive */
#include "platform.c"
#if BOARD_SMK37
#include "smk_wheel.h"
#endif

#include "kit_clock.h"
#include "retina.h"
#include "scale.h"
#include "eye.h"

static void live_note(uint32_t on, uint32_t note, uint32_t vel);
static void live_panic(void);
static void midi_program(uint32_t p);
static void midi_cc(uint32_t n, uint32_t v);
#define MIDI_NOTE(on, note, vel) live_note(on, note, vel)
#define MIDI_PANIC() live_panic()
#define MIDI_PROGRAM(p) midi_program(p)
#define MIDI_CC(n, v) midi_cc(n, v)
#include "kit_midi.h"

static void app_audio(int32_t *out, uint32_t frames)
{
    clock_audio(frames);
    retina_block(out, frames);
    int32_t vol = midi_vol_q15();
    for (uint32_t i = 0; i < 2u * frames; i++) out[i] = (out[i] * (vol >> 2)) >> 13;
}

#include "kit_mirror.h"
#define BACKUP_STOP() (live_panic(), clock_stop())
#include "kit_backup.h"

/* ---------------------------------------------------------------------------------------------- settings
 * How you play. Kept in flash (written with SAVE). */
#define LONG_MS 700u
#define SCALE_DEFAULT 4u                        /* MINOR PENT: whatever the eye sees, it sounds together */
#define SET_VER 1u
static struct {
    uint8_t ver, ch, sync_int, tempo, scale, key;
    int8_t octave, concert;                     /* OCT- / OCT+ (the keys); CONCERT: the whole instrument, in cents */
} set = {SET_VER, 0, 0, 100, SCALE_DEFAULT, 0, 0, 0};

static char *put_num(char *p, int32_t v, int sign)
{
    char tmp[12];
    uint32_t n = 0, u = (uint32_t)(v < 0 ? -v : v);
    if (v < 0) *p++ = '-';
    else if (sign && v > 0) *p++ = '+';
    do { tmp[n++] = (char)('0' + u % 10u); u /= 10u; } while (u);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}
static char *put_str(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}
static const char *const pc_names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

/* the scale stands on C; the KEY moves everything (the keys, the ARP, the sequence) at most six semitones */
static int32_t xpose(void) { return ((int32_t)set.key + 6) % 12 - 6; }
static int32_t step_pitch(int32_t step) { return scale_step_pitch(step) + xpose() * 256 + set.concert * 256 / 100; }
static int32_t note_pitch(int32_t note) { return step_pitch(scale_note_step(note)); }
static int32_t lowest_note(void) { return 53 + 12 * set.octave; }   /* F3 (the lowest key), by OCT- / OCT+ */

static const char *message;
static uint32_t message_at;
static void say(const char *text) { message = text; message_at = fm1_ms; }

/* ---------------------------------------------------------------------------------------------- a patch
 * Every setting of the sound and of the sequence is one byte in pat.v[]. */
enum {
    PR_SCAN = 0, PR_ANGLE, PR_FOCUS, PR_AFTER,
    PR_CONTRAST, PR_EYES, PR_DRIFT, PR_SUB,
    PR_ATK, PR_DEC, PR_SUS, PR_REL,
    PR_SPACE, PR_REVERB, PR_ECHO_TIME, PR_ECHO,
    PR_LFO_TGT, PR_LFO_RATE, PR_LFO_DEPTH, PR_LFO_SHAPE, PR_LFO_ON,
    PR_ARP_PAT, PR_ARP_RATE, PR_ARP_OCT, PR_ARP_TRAVEL, PR_ARP_ON, PR_ARP_LATCH,
    PR_MODE, PR_ZOOM, PR_GLIDE,
    PR_NOTES, PR_DENSITY, PR_STEPS, PR_RATE,    /* the sequence's, from here on */
    PR_GATE, PR_SWING, PR_SOCT,
    NPARAM
};
#define PR_SEQ_FIRST PR_NOTES
#define SOCT_0 2u                               /* PR_SOCT: 0..4 is -2..+2 octaves */
static const char *const echo_time_names[] = {"1/16", "1/8", "1/8 D", "1/4", "1/4 D", "1/2", "1/2 D"};
static const uint16_t echo_quarters_q8[] = {64, 128, 192, 256, 384, 512, 768};
#define ECHO_TIMES 7u

typedef struct { uint8_t lo, hi, step; } pdef_t;
static pdef_t pdef[NPARAM];
static void pdef_set(uint32_t id, uint32_t n, uint8_t lo, uint8_t hi, uint8_t step)
{
    for (uint32_t k = 0; k < n; k++) { pdef[id + k].lo = lo; pdef[id + k].hi = hi; pdef[id + k].step = step; }
}
static void pdef_init(void)
{
    pdef_set(0, NPARAM, 0, 100, 2);             /* (a percentage, unless said otherwise) */
    pdef_set(PR_SCAN, 1, 0, 100, 1);
    pdef_set(PR_ANGLE, 1, 0, 180, 3);           /* (90: level) */
    pdef_set(PR_ECHO_TIME, 1, 0, ECHO_TIMES - 1, 1);
    pdef_set(PR_LFO_TGT, 1, 0, LFO_TARGETS - 1, 1);
    pdef_set(PR_LFO_SHAPE, 1, 0, LFO_SHAPES - 1, 1);
    pdef_set(PR_LFO_ON, 1, 0, 1, 1);
    pdef_set(PR_ARP_PAT, 1, 0, ARP_PATTERNS - 1, 1);
    pdef_set(PR_ARP_RATE, 1, 0, ARP_RATES - 1, 1);
    pdef_set(PR_ARP_OCT, 1, 1, 3, 1);
    pdef_set(PR_ARP_ON, 2, 0, 1, 1);
    pdef_set(PR_MODE, 1, 0, MODES - 1, 1);
    pdef_set(PR_NOTES, 1, 0, 8, 1);
    pdef_set(PR_STEPS, 1, 2, STEPS_MAX, 1);
    pdef_set(PR_RATE, 1, 0, ARP_RATES - 1, 1);
    pdef_set(PR_GATE, 1, 5, 100, 5);
    pdef_set(PR_SOCT, 1, 0, 4, 1);
}
typedef struct { uint8_t v[NPARAM]; } patch_t;
static patch_t pat;
static int patch_ok(const patch_t *p)           /* read from flash: checked value by value */
{
    for (uint32_t i = 0; i < NPARAM; i++) if (p->v[i] < pdef[i].lo || p->v[i] > pdef[i].hi) return 0;
    return 1;
}
static void defaults_into(patch_t *p)
{
    static const uint8_t d[NPARAM] = {
        [PR_SCAN] = 50, [PR_ANGLE] = 90, [PR_FOCUS] = 62, [PR_AFTER] = 20, [PR_SUB] = 0,
        [PR_ATK] = 10, [PR_DEC] = 50, [PR_SUS] = 80, [PR_REL] = 34, [PR_SPACE] = 76, [PR_REVERB] = 34, [PR_ECHO_TIME] = 2,
        [PR_LFO_TGT] = LT_SCAN, [PR_LFO_RATE] = 48, [PR_LFO_DEPTH] = 30,
        [PR_ARP_RATE] = 4, [PR_ARP_OCT] = 1, [PR_ZOOM] = 0,
        [PR_NOTES] = 2, [PR_DENSITY] = 50, [PR_STEPS] = 16, [PR_RATE] = 4, [PR_GATE] = 70, [PR_SOCT] = SOCT_0,
    };
    for (uint32_t k = 0; k < NPARAM; k++) p->v[k] = d[k];
}
/* how each built-in picture is played: the defaults, then these settings changed (number, value; 0xFF ends it) */
static const uint8_t picture_diff[PICTURES][28] = {
    /* HALO */ {PR_SCAN, 40, PR_FOCUS, 66, PR_EYES, 24, PR_REVERB, 44, PR_ATK, 16, PR_REL, 46, 0xFF},
    /* TIDE */ {PR_SCAN, 40, PR_ANGLE, 126, PR_FOCUS, 56, PR_LFO_ON, 1, PR_LFO_RATE, 16, PR_LFO_DEPTH, 24, PR_AFTER, 50,
                PR_ATK, 46, PR_REL, 60, PR_REVERB, 60, PR_EYES, 40, 0xFF},
    /* PLANES */ {PR_SCAN, 42, PR_FOCUS, 72, PR_SUS, 40, PR_DEC, 34, PR_ECHO, 26, PR_NOTES, 1, 0xFF},
    /* RIPPLE */ {PR_MODE, M_SPECTRUM, PR_FOCUS, 76, PR_CONTRAST, 30, PR_EYES, 24, PR_ATK, 14, PR_NOTES, 1, PR_DENSITY, 40, 0xFF},
    /* BARK */ {PR_FOCUS, 80, PR_DRIFT, 30, PR_SUB, 40, PR_AFTER, 40, PR_CONTRAST, 24, PR_NOTES, 1, PR_GATE, 50, 0xFF},
    /* SIGNALS */ {PR_MODE, M_SPECTRUM, PR_SCAN, 70, PR_FOCUS, 82, PR_EYES, 50, PR_REL, 56, PR_REVERB, 56, PR_ECHO, 40, 0xFF},
    /* AWNING */ {PR_SCAN, 50, PR_FOCUS, 78, PR_SUS, 60, PR_SUB, 30, PR_LFO_TGT, LT_FOCUS, PR_LFO_ON, 1, PR_LFO_RATE, 34, PR_LFO_DEPTH, 40, 0xFF},
    /* FERNS */ {PR_MODE, M_SPECTRUM, PR_FOCUS, 70, PR_DRIFT, 44, PR_AFTER, 56, PR_ATK, 50, PR_REL, 64, PR_REVERB, 62, PR_EYES, 60, 0xFF},
    /* PEN WAVES */ {PR_MODE, M_DRAWN, PR_SCAN, 0, PR_FOCUS, 78, PR_ECHO, 20, 0xFF},
    /* CONFETTI */ {PR_SCAN, 28, PR_FOCUS, 66, PR_SUS, 40, PR_DEC, 40, PR_REL, 44, PR_ECHO, 44, PR_NOTES, 1, 0xFF},
};

/* ---------------------------------------------------------------------------------------------- your notes
 * What REC wrote: up to four notes a step (as the keys were played, before the scale and the KEY), how long, and SCAN. */
typedef struct { uint8_t note[STEPS_MAX][4], len[STEPS_MAX][4], scan[STEPS_MAX]; } rec_t;   /* note 0: none; scan 0: none */
static rec_t rec;
static uint8_t rec_on;
static uint32_t rec_ver;
static uint32_t rec_count(void)
{
    uint32_t n = 0;
    for (uint32_t s = 0; s < STEPS_MAX; s++) for (uint32_t k = 0; k < 4u; k++) n += rec.note[s][k] != 0;
    return n;
}
static void rec_clear(void) { uint8_t *b = (uint8_t *)&rec; for (uint32_t i = 0; i < sizeof rec; i++) b[i] = 0; rec_ver++; }
static struct { uint8_t note, step, slot; uint32_t at; } rec_held[8];   /* keys down now, and where they went */

static void rec_key(uint8_t on, uint8_t note)
{
    int32_t s = seq_step_pub;
    uint32_t N = pat.v[PR_STEPS];
    if (on) {
        if (!rec_on || s < 0 || !note) return;
        uint32_t ahead = seq_frac_q8 > 128u;    /* past the middle of a step: it belongs to the next */
        uint32_t st = ((uint32_t)s + ahead) % N, slot = 4;
        for (uint32_t k = 0; k < 4u && slot == 4u; k++) if (rec.note[st][k] == note) slot = k;
        for (uint32_t k = 0; k < 4u && slot == 4u; k++) if (!rec.note[st][k]) slot = k;
        if (slot == 4u) { say("FOUR OF YOUR NOTES A STEP"); return; }
        rec.note[st][slot] = note;
        rec.len[st][slot] = 1;
        rec_skip[st][slot] = (uint8_t)ahead;
        for (uint32_t i = 0; i < 8u; i++)
            if (!rec_held[i].note) { rec_held[i].note = note; rec_held[i].step = (uint8_t)st; rec_held[i].slot = (uint8_t)slot; rec_held[i].at = fm1_ms; break; }
        rec_ver++;
    } else
        for (uint32_t i = 0; i < 8u; i++) {
            if (rec_held[i].note != note) continue;
            rec_held[i].note = 0;
            if (rec.note[rec_held[i].step][rec_held[i].slot] != note) continue;
            uint32_t ms = seq_step_frames() * 10u / 441u, len = ms ? (fm1_ms - rec_held[i].at + ms / 2u) / ms : 1u;
            rec.len[rec_held[i].step][rec_held[i].slot] = (uint8_t)(len < 1u ? 1u : len > N ? N : len);
            rec_ver++;
        }
}

/* ------------------------------------------------------------------------------------- the derived settings */
static uint32_t blocks_of(uint32_t ms) { uint32_t b = ms * 2756u / 1000u; return b ? b : 1u; }
static uint32_t lfo_mhz(void)                   /* 0.02 .. 10 Hz, in thousandths */
{
    uint32_t e = pat.v[PR_LFO_RATE] * 9u * 768u / 100u, oct = e / 768u;
    return ((20u * (exp2_q30[e % 768u] >> 14)) >> 16) << oct;
}
static uint32_t bpm_now(void) { uint32_t b = (clock_bpm10() + 5u) / 10u; return b < 30u ? 30u : b > 300u ? 300u : b; }
static uint32_t echo_samples(void)
{
    uint32_t s = 2646000u / bpm_now() * echo_quarters_q8[pat.v[PR_ECHO_TIME] % ECHO_TIMES] >> 8;
    return s > ECHO_N - 8u ? ECHO_N - 8u : s;
}
static uint32_t atk_index(void) { return pat.v[PR_ATK] * 88u / 100u; }
static uint32_t dec_index(void) { return 20u + pat.v[PR_DEC] * 72u / 100u; }
static uint32_t rel_index(void) { return 14u + pat.v[PR_REL] * 84u / 100u; }

static void sound_publish(void)
{
    stereo_now = pat.v[PR_EYES] || pat.v[PR_DRIFT];
    sub_q15 = pat.v[PR_SUB] * 260;
    after_now = after_k[pat.v[PR_AFTER] % 101u];
    glide_now = glide_k[pat.v[PR_GLIDE] % 101u];
    atk_step = (int32_t)(32767u / blocks_of(time_ms[atk_index()]));
    if (!atk_step) atk_step = 1;
    dec_fall = (int32_t)fall_q24[dec_index()];
    sus_q15 = pat.v[PR_SUS] * 327;
    rel_fall = (int32_t)fall_q24[rel_index()];
    lfo_inc = lfo_mhz() * 97392u / 1000u;
    lfo_on_now = pat.v[PR_LFO_ON];
    lfo_depth_q15 = pat.v[PR_LFO_DEPTH] * 327;
    lfo_target = pat.v[PR_LFO_TGT];
    lfo_shape = pat.v[PR_LFO_SHAPE];
    rev_size_q15 = pat.v[PR_SPACE] * 327;
    rev_mix_q15 = pat.v[PR_REVERB] * 327;
    echo_len = (int32_t)echo_samples();
    echo_mix_q15 = pat.v[PR_ECHO] * 327;
    echo_fb_q15 = 6000 + pat.v[PR_ECHO] * 180;
    arp_on = pat.v[PR_ARP_ON];
    arp_pattern = pat.v[PR_ARP_PAT];
    arp_rate = pat.v[PR_ARP_RATE];
    arp_octaves = pat.v[PR_ARP_OCT];
    arp_gate_q8 = 200;
    seq_steps = pat.v[PR_STEPS];
    seq_rate = pat.v[PR_RATE];
    seq_gate_q8 = pat.v[PR_GATE] * 256u / 100u;
    seq_swing_q8 = pat.v[PR_SWING] * 128u / 100u;
    fx_bpm = bpm_now();
}

/* ---------------------------------------------------------------------------------------------- the eyes at work */
static uint32_t phone_at, phone_on;             /* the last word from the phone; 1: it is there */
static look_t look_now;                         /* how the sound eye looks, this moment */
static int32_t scan_moves(void)                 /* SCAN with everything that moves it: the recording, the ARP's TRAVEL, the LFO */
{
    int32_t s = (seq_scan_pub >= 0 && !rec_on ? seq_scan_pub : pat.v[PR_SCAN]) * 328;
    if (pat.v[PR_ARP_ON] && pat.v[PR_ARP_TRAVEL] && arp_fires > 1u) {   /* there and back across the picture */
        uint32_t t = ((uint32_t)s + (arp_fires - 1u) * pat.v[PR_ARP_TRAVEL] * 82u) & 65535u;
        s = (int32_t)(t < 32768u ? t : 65535u - t);
    }
    if (pat.v[PR_LFO_TGT] == LT_SCAN) s += lfo_now_pub >> 1;
    return s;
}
static void sound_eye(uint8_t force)
{
    static look_t was;
    look_t k;
    int32_t s = scan_moves(), d = pat.v[PR_EYES] * 90, t = pat.v[PR_LFO_TGT], l = lfo_now_pub;
    uint8_t *raw = (uint8_t *)&k;
    for (uint32_t i = 0; i < sizeof k; i++) raw[i] = 0;
    k.mode = pat.v[PR_MODE];
    int32_t ang = ((int32_t)pat.v[PR_ANGLE] - 90) * 182 + (t == LT_ANGLE ? l >> 1 : 0);   /* (65536 a turn) */
    int32_t dr[2] = {0, 0};
    if (pat.v[PR_DRIFT])                        /* DRIFT: each ear's line trembles its own way, never the same twice */
        for (uint32_t e = 0; e < 2u; e++) {
            uint32_t m = fm1_ms + e * 77777u;
            int32_t w = sinq(m * 1431000u) + sinq(m * 3770000u + 9u) / 2 + sinq(m * 11930000u) / 4 + sinq(m * 28100000u) / 8;
            dr[e] = (int32_t)(((int64_t)w * pat.v[PR_DRIFT]) >> 9);
        }
    k.scan[0] = clampi(s - d + dr[0], 0, Q15);
    k.scan[1] = clampi(s + d + dr[1], 0, Q15);
    k.angle = (uint32_t)ang << 16;
    k.lean = clampi(ang * 2, -Q15, Q15);
    k.zoom = clampi(Q15 - pat.v[PR_ZOOM] * 300 - (t == LT_ZOOM ? (l + (l < 0 ? -l : l)) / 2 : 0), 2400, Q15);
    k.focus = clampi(pat.v[PR_FOCUS] * 256 + (t == LT_FOCUS ? l * 25 / 64 : 0), 0, 25600);
    k.contrast = pat.v[PR_CONTRAST];
    uint8_t *old = (uint8_t *)&was, diff = force | eye_new[E_SOUND];
    if (eye_new[E_SOUND] && k.mode == M_DRAWN) find_traces(&eye[E_SOUND]);
    else if (k.mode == M_DRAWN && was.mode != M_DRAWN) find_traces(&eye[E_SOUND]);
    for (uint32_t i = 0; i < sizeof k; i++) if (raw[i] != old[i]) diff = 1;
    if (!diff) return;
    if (eye_new[E_SOUND]) { eye_new[E_SOUND] = 0; eye_tint(&eye[E_SOUND]); }
    was = k;
    look_now = k;
    sound_look(0, &k);
    if (k.scan[0] != k.scan[1]) sound_look(1, &k);
    else for (uint32_t m = 0; m < TSETS; m++) for (uint32_t i = 0; i < TL; i++) tab_to[1][m][i] = tab_to[0][m][i];
}

static uint32_t seq_fp;                         /* the settings the grid was read with */
static uint32_t grid_settings(void) { return pat.v[PR_NOTES] | (uint32_t)pat.v[PR_DENSITY] << 8 | (uint32_t)pat.v[PR_STEPS] << 16 | 1u << 24; }
static void sequence_eye(void)
{
    static uint32_t had;
    uint32_t fp = grid_settings();
    if (eye_new[E_SEQ] || fp != seq_fp) {
        seq_look(pat.v[PR_STEPS], pat.v[PR_NOTES], pat.v[PR_DENSITY], eye_new[E_SEQ] && eye_open[E_SEQ] && fp == seq_fp);
        eye_new[E_SEQ] = 0;
        seq_fp = fp;
    }
    uint32_t h = cells_ver * 2654435761u ^ rec_ver * 40503u ^ (uint32_t)set.key << 8 ^ (uint32_t)set.scale << 12 ^
                 (uint32_t)(uint8_t)set.concert << 18 ^ (uint32_t)pat.v[PR_SOCT] << 26;
    if (h == had) return;
    had = h;
    uint32_t side = seq_side ^ 1u, N = pat.v[PR_STEPS];
    for (uint32_t s = 0; s < STEPS_MAX; s++) seq_buf[side][s].n = 0;
    int32_t oct = ((int32_t)pat.v[PR_SOCT] - (int32_t)SOCT_0) * 12 * 256;
    for (uint32_t r = 0; r < ROWS; r++)
        for (uint32_t s = 0; s < N;) {          /* a long line is held for up to four steps, then struck again */
            if (!cells[r][s]) { s++; continue; }
            uint32_t l = 1;
            while (l < 4u && s + l < N && cells[r][s + l - 1u] == 2u && cells[r][s + l]) l++;
            sstep_t *q = &seq_buf[side][s];
            snote_t n = {(int16_t)(step_pitch((int32_t)r) + oct), (uint8_t)l, 0};
            if (q->n < STEP_NOTES) q->note[q->n++] = n;
            s += l;
        }
    for (uint32_t s = 0; s < STEPS_MAX; s++) {
        sstep_t *q = &seq_buf[side][s];
        q->scan = rec.scan[s] ? (uint8_t)(rec.scan[s] - 1u) : 255u;
        for (uint32_t k = 0; k < 4u; k++) {
            if (!rec.note[s][k]) continue;
            snote_t n = {(int16_t)note_pitch(rec.note[s][k]), rec.len[s][k], (uint8_t)(k + 1u)};
            uint32_t dup = 0;
            for (uint32_t i = 0; i < q->n; i++) if (q->note[i].pitch == n.pitch && !q->note[i].rec) { q->note[i] = n; dup = 1; }
            if (!dup && q->n < STEP_NOTES) q->note[q->n++] = n;
        }
    }
    RING_PUBLISH();
    seq_side = side;
}

/* ---------------------------------------------------------------------------------------------- pictures and slots
 * PRESETS: the built-in pictures, then USER 1..8. A picture comes with the way it is played. The sound's pages change the
 * sound alone, SEQ the sequence alone, GLO both: a whole USER slot, with its KEY, SCALE and TEMPO. */
#define USERS NSLOT
#define SLOT_VER 0x31415452u                    /* "RTA1" */
typedef struct {
    uint32_t ver;
    patch_t pat;
    uint8_t key, scale, tempo, name;
    rec_t rec;
    uint8_t cells[ROWS][STEPS_MAX / 4u];        /* the notes the grid read, two bits each: it comes back just as it was */
    uint8_t snd_y[EW * EH * 7 / 8], snd_c[CW * CH];   /* the sound's picture: seven bits a point, four a colour */
    uint8_t seq_y[HW * HH * 7 / 8], seq_c[CW * CH];   /* the sequence's: half as large, all the grid reads */
} slot_t;
_Static_assert(sizeof(slot_t) <= SLOT_MAX, "a USER slot holds a slot_t");
static slot_t slot POOL;
static uint8_t slot_used;                       /* bit u: USER u + 1 holds something */
static uint8_t preset[2], shown[2];             /* what PRESETS stands on for each eye; the picture it shows (its preset, 255: the phone's) */

static void colours4(const uint8_t *c, uint8_t *o) { for (uint32_t i = 0; i < CW * CH; i++) o[i] = (uint8_t)(col4(c[2u * i]) | col4(c[2u * i + 1u]) << 4); }
static void colours7(const uint8_t *p, uint8_t *c) { for (uint32_t i = 0; i < CW * CH; i++) { c[2u * i] = col7(p[i] & 15u); c[2u * i + 1u] = col7(p[i] >> 4); } }

static void preset_name(uint8_t p, char *b)
{
    if (p == 255u) { put_str(b, "THE PHONE'S PICTURE"); return; }
    if (p < PICTURES) { put_str(b, picture_names[p]); return; }
    b = put_num(put_str(b, "USER "), p - PICTURES + 1, 0);
    if (!(slot_used >> (p - PICTURES) & 1u)) put_str(b, " EMPTY");
}

static void scale_apply(void);
static void eye_shut(uint32_t e) { eye_open[e] = 0; }

static void preset_load(uint8_t p, uint32_t eyes)   /* eyes: bit E_SOUND, bit E_SEQ: what to change */
{
    patch_t next;
    uint8_t first = 0, last = NPARAM, user = p >= PICTURES;
    for (uint32_t e = 0; e < 2u; e++) if (eyes >> e & 1u) preset[e] = p;
    if (user) {
        if (!(slot_used >> (p - PICTURES) & 1u)) return;
        if (slot_load(p - PICTURES, &slot, sizeof slot) < 0 || slot.ver != SLOT_VER || !patch_ok(&slot.pat)) { say("COULD NOT READ THAT ONE"); return; }
        next = slot.pat;
    } else {
        defaults_into(&next);
        const uint8_t *d = picture_diff[p];
        for (uint32_t k = 0; k + 1u < sizeof picture_diff[0] && d[k] != 0xFF; k += 2) next.v[d[k]] = d[k + 1u];
        next.v[PR_GLIDE] = pat.v[PR_GLIDE];
    }
    if (!(eyes & 1u << E_SOUND)) first = PR_SEQ_FIRST;
    if (!(eyes & 1u << E_SEQ)) last = PR_SEQ_FIRST;
    next.v[PR_ARP_ON] = pat.v[PR_ARP_ON]; next.v[PR_ARP_LATCH] = pat.v[PR_ARP_LATCH];   /* (what you are holding goes on) */
    for (uint32_t k = first; k < last; k++) pat.v[k] = next.v[k];
    if (eyes & 1u << E_SOUND) {
        eye_shut(E_SOUND);
        if (user) { unpack7(slot.snd_y, &eye[E_SOUND].y[0][0], EW * EH); colours7(slot.snd_c, &eye[E_SOUND].c[0][0][0]); eye_new[E_SOUND] = 1; eye_count[E_SOUND]++; }
        else picture_builtin(E_SOUND, p);
        shown[E_SOUND] = p;
    }
    if (eyes & 1u << E_SEQ) {
        eye_shut(E_SEQ);
        if (user) {
            unpack7(slot.seq_y, half_y, HW * HH);
            for (uint32_t y = 0; y < EH; y++) for (uint32_t x = 0; x < EW; x++) eye[E_SEQ].y[y][x] = half_y[(y >> 1) * HW + (x >> 1)];
            colours7(slot.seq_c, &eye[E_SEQ].c[0][0][0]);
            for (uint32_t r = 0; r < ROWS; r++) for (uint32_t s = 0; s < STEPS_MAX; s++) cells[r][s] = slot.cells[r][s >> 2] >> (s & 3u) * 2u & 3u;
            cells_ver++;
            eye_new[E_SEQ] = 0;
            eye_count[E_SEQ]++;
            seq_fp = grid_settings();
            rec = slot.rec;
            for (uint32_t s = 0; s < STEPS_MAX; s++) for (uint32_t k = 0; k < 4u; k++) if (rec.note[s][k] > 127u) rec.note[s][k] = 0;
        } else {
            picture_builtin(E_SEQ, p);
            rec_clear();
        }
        rec_ver++;
        shown[E_SEQ] = p;
    }
    if (user && eyes == 3u) {
        if (slot.key < 12u) set.key = slot.key;
        if (slot.scale < SCALE_COUNT) set.scale = slot.scale;
        if (slot.tempo >= 40u && slot.tempo <= 240u) { set.tempo = slot.tempo; clk_tempo = set.tempo; }
        scale_apply();
    }
}

static int user_save(uint32_t u)
{
    uint8_t *b = (uint8_t *)&slot;
    for (uint32_t i = 0; i < sizeof slot; i++) b[i] = 0;
    slot.ver = SLOT_VER;
    slot.pat = pat;
    slot.pat.v[PR_ARP_ON] = 0; slot.pat.v[PR_ARP_LATCH] = 0;
    slot.key = set.key; slot.scale = set.scale; slot.tempo = set.tempo;
    slot.rec = rec;
    for (uint32_t r = 0; r < ROWS; r++) for (uint32_t s = 0; s < STEPS_MAX; s++) slot.cells[r][s >> 2] |= (uint8_t)(cells[r][s] << (s & 3u) * 2u);
    pack7(&eye[E_SOUND].y[0][0], slot.snd_y, EW * EH);
    colours4(&eye[E_SOUND].c[0][0][0], slot.snd_c);
    pack7(half_y, slot.seq_y, HW * HH);
    colours4(&eye[E_SEQ].c[0][0][0], slot.seq_c);
    int ok = slot_save(u, &slot, sizeof slot) >= 0;
    settings_save(&set, sizeof set);
    if (ok) { slot_used |= (uint8_t)(1u << u); for (uint32_t e = 0; e < 2u; e++) { preset[e] = (uint8_t)(PICTURES + u); if (!eye_open[e]) shown[e] = preset[e]; } }
    return ok;
}
static void users_look(void)                    /* at power-on: which USER slots hold something */
{
    for (uint32_t u = 0; u < USERS; u++) if (slot_load(u, &slot, sizeof slot) >= 0 && slot.ver == SLOT_VER) slot_used |= (uint8_t)(1u << u);
}
static uint8_t on_seq_page, on_glo_page;        /* the page: SEQ (the sequence eye), GLO (both), any other (the sound eye) */
static uint32_t eyes_to_change(void) { return on_glo_page ? 3u : on_seq_page ? 1u << E_SEQ : 1u << E_SOUND; }
static void midi_program(uint32_t p) { preset_load((uint8_t)(p % (PICTURES + USERS)), eyes_to_change()); }

/* ---------------------------------------------------------------------------------------------- playing
 * A key or MIDI: its note in the scale and the KEY to the voices, or into the held list the ARP plays from (ARP on). */
static uint8_t held_note[16], held_n;
static void held_publish(void)
{
    uint8_t m = 0;
    held_pub.n = 0;
    for (uint8_t i = 0; i < held_n && m < HELD_MAX; i++) held_pub.pitch[m++] = (int16_t)note_pitch(held_note[i]);
    held_pub.n = m;
    held_seq++;
}
static void held_add(uint8_t note)
{
    for (uint8_t i = 0; i < held_n; i++) if (held_note[i] == note) return;
    if (held_n < 16u) held_note[held_n++] = note;
    held_publish();
}
static void held_remove(uint8_t note)
{
    for (uint8_t i = 0; i < held_n; i++)
        if (held_note[i] == note) { for (uint8_t j = i; j + 1u < held_n; j++) held_note[j] = held_note[j + 1u]; held_n--; break; }
    held_publish();
}
static uint8_t down_map[128 / 8];
static uint32_t down_count(void)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < sizeof down_map; i++) for (uint8_t b = down_map[i]; b; b &= (uint8_t)(b - 1u)) n++;
    return n;
}
static void arp_take(uint8_t on, uint8_t note)
{
    uint8_t was_down = (down_map[note / 8u] >> (note % 8u)) & 1u;
    if (on && pat.v[PR_ARP_LATCH] && !down_count()) { held_n = 0; held_publish(); }
    if (on) down_map[note / 8u] |= (uint8_t)(1u << (note % 8u));
    else down_map[note / 8u] &= (uint8_t)~(1u << (note % 8u));
    if (on) held_add(note);
    else if (was_down && !pat.v[PR_ARP_LATCH]) held_remove(note);
}
static void arp_unlatch(void)
{
    uint8_t keep[16], n = 0;
    for (uint8_t i = 0; i < held_n; i++) if ((down_map[held_note[i] / 8u] >> (held_note[i] % 8u)) & 1u) keep[n++] = held_note[i];
    for (uint8_t i = 0; i < n; i++) held_note[i] = keep[i];
    held_n = n;
    held_publish();
}
static uint8_t note_out[128];                       /* the MIDI note a key sent out, + 1 */
static void play(uint8_t on, uint8_t note)
{
    uint32_t ch_out = midi_out_ch();
    note &= 127u;
    if (pat.v[PR_ARP_ON]) { arp_take(on, note); return; }
    if (on) {
        int32_t p = note_pitch(note);
        ev_send(EV_ON, note, p);
        uint8_t mn = (uint8_t)clampi((p + 128) >> 8, 0, 127);
        note_out[note] = (uint8_t)(mn + 1u);
        midi_send(0x90u | ch_out, mn, 100u);
        rec_key(1, note);
    } else {
        ev_send(EV_OFF, note, 0);
        if (note_out[note]) midi_send(0x80u | ch_out, note_out[note] - 1u, 0);
        note_out[note] = 0;
        rec_key(0, note);
    }
}
static void all_off(void)
{
    held_n = 0;
    for (uint32_t i = 0; i < sizeof down_map; i++) down_map[i] = 0;
    held_publish();
    ev_send(EV_ALL_OFF, 0, 0);
}
static void scale_apply(void) { scale_select(set.scale); held_publish(); }

/* ---------------------------------------------------------------------------------------------- MIDI in */
static void live_note(uint32_t on, uint32_t note, uint32_t vel) { (void)vel; play((uint8_t)(on != 0), (uint8_t)note); }
static void live_panic(void) { all_off(); }
static void midi_cc(uint32_t n, uint32_t v)
{
    uint8_t p = (uint8_t)(v * 100u / 127u);
    if (n == 1u) { pat.v[PR_LFO_DEPTH] = p; if (v) pat.v[PR_LFO_ON] = 1; }   /* the mod wheel */
    if (n >= 20u && n <= 27u) pat.v[PR_SCAN + n - 20u] = n == 21u ? (uint8_t)(v * 180u / 127u) : p;   /* HOME's four, EDIT's four */
    if (n == 28u) pat.v[PR_ZOOM] = p;
    if (n == 29u) pat.v[PR_REVERB] = p;
    if (n == 30u) pat.v[PR_ECHO] = p;
    if (n == 31u) pat.v[PR_DENSITY] = p;
}
static void midi_out_queue(void)                /* what the ARP and the sequence played */
{
    while (played_r != played_w) {
        uint8_t on = played_q[played_r % NPLAYED][0], n = played_q[played_r % NPLAYED][1];
        played_r++;
        midi_send((on ? 0x90u : 0x80u) | midi_out_ch(), n, on ? 100u : 0u);
    }
}

/* ---------------------------------------------------------------------------------------------- the phone */
static uint8_t phone_said;                      /* it asks for an answer; the number of the field it wants to hear about */
static uint8_t phone_num;
static void phone_answer(void)                  /* 'S': what the page on the phone draws over the camera's picture */
{
    static uint8_t m[24 + 2 * STEPS_MAX];
    uint32_t w = 0, N = pat.v[PR_STEPS];
    int32_t st = seq_step_pub;
    m[w++] = 0xF0; m[w++] = 0x7D; m[w++] = 'R'; m[w++] = 'T'; m[w++] = 'S';
    m[w++] = phone_num;
    m[w++] = (uint8_t)(eye_open[0] | eye_open[1] << 1);
    m[w++] = on_seq_page;
    m[w++] = pat.v[PR_MODE];
    m[w++] = (uint8_t)(look_now.scan[0] >> 8);
    m[w++] = (uint8_t)clampi(64 + ((int32_t)look_now.angle >> 24), 0, 127);   /* (64: level; 256 a turn) */
    m[w++] = (uint8_t)(look_now.zoom >> 8);
    m[w++] = (uint8_t)N;
    m[w++] = (uint8_t)(st < 0 ? 127 : st);
    m[w++] = (uint8_t)(rx_missed & 127u);
    if (on_seq_page)
        for (uint32_t s = 0; s < N; s++) {
            uint32_t b = 0;
            for (uint32_t r = 0; r < ROWS; r++) b |= (uint32_t)(cells[r][s] != 0) << r;
            m[w++] = b & 127u; m[w++] = (uint8_t)(b >> 7);
        }
    m[w++] = 0xF7;
#ifndef DINGHY_HOST
    if (usb.config) ota_wire_send(m, w);
#else
    host_phone(m, w);
#endif
}
static void phone_poll(void)
{
    static uint32_t hello, bye, any, side;
    uint32_t now = fm1_ms;
    if (rx_any != any) { any = rx_any; phone_at = now; }
    if (rx_bye != bye) { bye = rx_bye; phone_at = now - 5000u; phone_on = 0; say("THE PHONE HAS LEFT"); }
    if (rx_hello != hello) {
        hello = rx_hello;
        phone_num = 127;
        phone_said = 1;
        if (!phone_on) {
            phone_on = 1;
            live_fields = 0;
            if (!eye_open[0] && !eye_open[1]) { eye_open[on_seq_page] = 1; shown[on_seq_page] = 255; }   /* (the eye of the page you are on opens) */
            say("THE PHONE IS HERE: LOOK!");
        }
    }
    for (uint32_t k = 0; k < 2u && rx_full[side]; k++) {
        phone_on = 1;
        live_take_field(rx_buf[side], rx_field[side]);
        for (uint32_t e = 0; e < 2u; e++) if (eye_open[e]) eye_copy(e);
        phone_num = rx_num[side];
        RING_PUBLISH();
        rx_full[side] = 0;
        side ^= 1u;
        phone_said = 1;
    }
    if (phone_said) { phone_said = 0; phone_answer(); }
    if (phone_on && now - phone_at > 3000u) { phone_on = 0; say("NO PHONE: THE EYE KEEPS WHAT IT SAW"); }
}

/* -------------------------------------------------------------------------------------------- the screen
 * As the family (LOOPHEADS, SWELL, REMANENCE...): IBM Plex Mono, the title and the battery on top, a picture, the four
 * knobs numbered underneath, a hint at the bottom. RETINA's own: what the eye sees fills the picture, and the colour of
 * everything that is lit is the colour of what it sees. */
#include "ui_font.h"
#include "retina_boot_logo.h"
#include "retina_qr.h"

#define C_BG RGB(17, 21, 29)
#define C_INK RGB(236, 230, 214)
#define C_INK_DIM RGB(120, 118, 112)
#define C_RED RGB(255, 92, 72)
#define C_OFF RGB(136, 142, 158)
#define C_RULE RGB(40, 46, 64)
#define C_GRAPH RGB(28, 34, 46)
#define UI_LEFT 15u
#define UI_WIDTH 210u
#define UI_FOOTER_Y 218u
#define UI_BATTERY_WIDTH 27u
#define LINE_Y 46u
#define PIC_Y 66u
#define PIC_H 64u
#define EYE_Y 44u                               /* HOME and SEQ: the eye's picture, 176 x 88 */
#define EYE_W 176
#define EYE_H 88
#define ROW_Y 136u
#define ROW_H 19u
#define BOOT_LOGO_MS 1800u

enum { P_HOME, P_FX, P_EDIT, P_ENV, P_LFO, P_ARP, P_SEQ, P_GLO };
static uint8_t glo_page, seq_page2, save_ask, save_slot;
static uint16_t c_eye = RGB(255, 190, 130);     /* the picture's colour (eye_tint), taken over in steps */
static uint32_t c_eye_ver;

static void ui_text(uint32_t x, uint32_t y, uint32_t width, const felucca_font_t *font, const char *text, uint16_t color, int align)
{
    draw_text_box_bg(x, y, width, font, text, color, align, C_BG);
}
static void ui_divider(uint32_t y, uint16_t color) { lcd_fill(UI_LEFT, y, UI_WIDTH, 1, color); }
static void ui_footer(const char *hint, uint16_t color) { ui_text(UI_LEFT, UI_FOOTER_Y, UI_WIDTH, &UI_SMALL, hint, color, 1); }
static void ui_row(uint32_t knob, const char *label, const char *value, uint16_t value_colour)
{
    char n[3] = {(char)('1' + knob), ' ', 0};
    cv_begin(UI_WIDTH, UI_BODY.h, C_BG);
    if (*label || *value) {
        int32_t x = cv_text(0, 0, &UI_BODY, n, C_OFF, C_BG);
        if (*label) x = cv_text(x, 0, &UI_BODY, label, C_INK, C_BG);
        int32_t w = text_w(&UI_BODY, value);
        if (w <= (int32_t)UI_WIDTH - x) cv_text((int32_t)UI_WIDTH - w, 0, &UI_BODY, value, value_colour, C_BG);
        else cv_text((int32_t)UI_WIDTH - text_w(&UI_SMALL, value), ((int32_t)UI_BODY.h - (int32_t)UI_SMALL.h) / 2, &UI_SMALL, value, value_colour, C_BG);
    }
    cv_blit(UI_LEFT, ROW_Y + knob * ROW_H);
}
#if !BOARD_SMK37
static uint8_t read_battery_level(uint32_t now)
{
    static uint32_t last_read;
    static int32_t average;
    static uint8_t level = UINT8_MAX;
    if (now - last_read >= 250u) {
        last_read = now;
        int32_t raw = fm1_adc_read(FM1_ADC_BATT);
        if (raw > 0) {
            average = average ? average + (raw * 16 - average) / 4 : raw * 16;
            level = average >= 591 * 16 ? 3 : average >= 561 * 16 ? 2 : average >= 531 * 16 ? 1 : 0;
        }
    }
    return level;
}
static void draw_battery(uint8_t level)
{
    uint16_t outline = level == UINT8_MAX ? C_RULE : C_OFF;
    cv_begin(UI_BATTERY_WIDTH, 12, C_BG);
    cv_rect(0, 0, 24, 12, outline);
    cv_rect(1, 1, 22, 10, C_BG);
    cv_rect(24, 4, 3, 4, outline);
    if (level != UINT8_MAX)
        for (uint32_t i = 0; i < level; i++) cv_rect(3 + i * 6, 3, 5, 6, c_eye);
    cv_blit(UI_LEFT + UI_WIDTH - UI_BATTERY_WIDTH, 17);
}
#endif
static void draw_boot_logo(void)
{
    lcd_fill(0, 0, 240, 240, C_BG);
    uint32_t run = 0, remaining = 0;
    uint16_t color = 0;
    for (uint32_t y = 0; y < BOOT_LOGO_HEIGHT; y += cv_h) {
        cv_begin(BOOT_LOGO_WIDTH, BOOT_LOGO_HEIGHT - y, C_BG);
        uint16_t *pixel = cv_px;
        uint32_t pixels = cv_w * cv_h;
        while (pixels) {
            if (!remaining) {
                remaining = boot_logo_runs[run++];
                color = swap16(boot_logo_runs[run++]);
            }
            uint32_t count = remaining < pixels ? remaining : pixels;
            remaining -= count;
            pixels -= count;
            while (count--) *pixel++ = color;
        }
        cv_blit(BOOT_LOGO_X, BOOT_LOGO_Y + y);
    }
    ui_text(UI_LEFT, 214, UI_WIDTH, &UI_SMALL, "v" APP_VER, C_OFF, 1);
}
static void fmt(char *b, int32_t v, const char *unit) { put_str(put_num(b, v, 0), unit); }
static void fmt_ms(char *b, uint32_t ms)
{
    if (ms < 1000u) { fmt(b, (int32_t)ms, " MS"); return; }
    char *p = put_num(b, (int32_t)(ms / 1000u), 0);
    if (ms < 10000u && ms % 1000u) { *p++ = '.'; *p++ = (char)('0' + ms % 1000u / 100u); }
    put_str(p, " S");
}
static void fmt_hz(char *b, uint32_t mhz)
{
    char *p;
    if (mhz < 1000u) { p = put_str(b, "0."); *p++ = (char)('0' + mhz / 100u); *p++ = (char)('0' + mhz / 10u % 10u); put_str(p, " HZ"); return; }
    p = put_num(b, (int32_t)(mhz / 1000u), 0);
    *p++ = '.'; *p++ = (char)('0' + mhz % 1000u / 100u);
    put_str(p, " HZ");
}
static void cv_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    for (int32_t dy = -r; dy <= r; dy++)
        for (int32_t dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r + r / 2) cv_pset(cx + dx, cy + dy, c);
}
static uint16_t blend(uint16_t a, uint16_t b, int32_t t)   /* RGB565: a .. b, t 0 .. 256 */
{
    t = clampi(t, 0, 256);
    int32_t ra = a >> 11, ga = (a >> 5) & 63, ba = a & 31, rb = b >> 11, gb = (b >> 5) & 63, bb = b & 31;
    return (uint16_t)(((ra + (rb - ra) * t / 256) << 11) | ((ga + (gb - ga) * t / 256) << 5) | (ba + (bb - ba) * t / 256));
}

static void eye_colour(uint32_t now)            /* the lit colour follows the picture, a clear step at a time */
{
    static int32_t a = -40, b = 24, sa = 9999, sb;
    static uint32_t at;
    if (now - at < 250u) return;
    at = now;
    a += (tint_a - a) / 2; b += (tint_b - b) / 2;
    int32_t da = a - sa, db = b - sb;
    if (da * da + db * db < 80 * 80) return;
    sa = a; sb = b;
    c_eye = yuv565(182, a, b);
    c_eye_ver++;
}

/* --- values as words */
static void fmt_param(char *b, uint8_t id)
{
    uint8_t v = pat.v[id];
    switch (id) {
    case PR_ANGLE: if (v == 90u) put_str(b, "LEVEL"); else put_str(put_num(b, (int32_t)v - 90, 1), " DEGREES"); return;
    case PR_AFTER: fmt_ms(b, 3804250u / after_k[v % 101u]); return;
    case PR_GLIDE: if (!v) put_str(b, "OFF"); else fmt_ms(b, 11888u / (glide_k[v % 101u] ? glide_k[v % 101u] : 1u)); return;
    case PR_EYES: if (!v) put_str(b, "OFF"); else fmt(b, v, "%"); return;
    case PR_CONTRAST: if (!v) put_str(b, "AS IT IS"); else fmt(b, v, "%"); return;
    case PR_DRIFT: case PR_SUB: case PR_ECHO: case PR_SWING: case PR_ARP_TRAVEL: case PR_REVERB:
        if (!v) put_str(b, "OFF"); else fmt(b, v, "%");
        return;
    case PR_ATK: fmt_ms(b, time_ms[atk_index()]); return;
    case PR_DEC: fmt_ms(b, time_ms[dec_index()]); return;
    case PR_REL: fmt_ms(b, time_ms[rel_index()]); return;
    case PR_ECHO_TIME: put_str(b, echo_time_names[v % ECHO_TIMES]); return;
    case PR_LFO_TGT: put_str(b, lfo_target_names[v % LFO_TARGETS]); return;
    case PR_LFO_RATE: fmt_hz(b, lfo_mhz()); return;
    case PR_LFO_SHAPE: put_str(b, lfo_shape_names[v % LFO_SHAPES]); return;
    case PR_ARP_PAT: put_str(b, arp_pattern_names[v % ARP_PATTERNS]); return;
    case PR_ARP_RATE: case PR_RATE: put_str(b, arp_rate_names[v % ARP_RATES]); return;
    case PR_ARP_OCT: fmt(b, v, v == 1u ? " OCTAVE" : " OCTAVES"); return;
    case PR_NOTES: if (!v) put_str(b, "ONLY YOURS"); else fmt(b, v, " A STEP"); return;
    case PR_STEPS: fmt(b, v, ""); return;
    case PR_SOCT: if (v == SOCT_0) put_str(b, "0"); else put_num(b, (int32_t)v - (int32_t)SOCT_0, 1); return;
    default: fmt(b, v, "%"); return;
    }
}
static const char *param_label(uint8_t id)
{
    static const char *const n[NPARAM] = {
        "SCAN", "ANGLE", "FOCUS", "AFTERIMAGE", "CONTRAST", "WIDTH", "DRIFT", "SUB", "ATTACK", "DECAY", "SUSTAIN", "RELEASE",
        "SPACE", "REVERB", "ECHO TIME", "ECHO", "TARGET", "RATE", "DEPTH", "SHAPE", "LFO", "PATTERN", "RATE", "RANGE", "TRAVEL",
        "ARP", "LATCH", "ALGORITHM", "ZOOM", "GLIDE", "NOTES", "DENSITY", "STEPS", "RATE", "GATE", "SWING", "OCTAVE",
    };
    return n[id % NPARAM];
}
static void param_row(uint32_t knob, uint8_t id, uint16_t colour)
{
    char v[24];
    fmt_param(v, id);
    ui_row(knob, param_label(id), v, colour);
}

/* --- the little eye: open, its iris the picture's colour; shut, a lid with lashes. 25 x 15 round (cx, cy) */
static void draw_eye(int32_t cx, int32_t cy, uint32_t open, uint16_t bg)
{
    for (int32_t x = -12; x <= 12; x++) {
        int32_t h = (144 - x * x) * 7 / 144;    /* (two arcs that meet at the corners) */
        if (open) {
            for (int32_t y = -h; y <= h; y++) cv_pset(cx + x, cy + y, blend(bg, C_INK, 236));
        } else { cv_pset(cx + x, cy + h - 2, C_OFF); cv_pset(cx + x, cy + h - 1, C_OFF); }
    }
    if (open) {
        cv_disc(cx, cy, 6, c_eye);
        cv_disc(cx, cy, 2, C_BG);
        cv_pset(cx + 2, cy - 3, C_WHITE); cv_pset(cx + 3, cy - 3, C_WHITE);
    } else for (int32_t k = -2; k <= 2; k++) cv_line(cx + k * 4, cy + 6 - (k * k) * 3 / 4, cx + k * 5, cy + 9 - (k * k) * 3 / 4, C_OFF);
}
static void draw_phone(int32_t x, int32_t y)    /* a phone, 11 x 17: there, or not yet */
{
    uint16_t c = phone_on ? c_eye : C_RULE;
    cv_rect(x, y, 11, 17, c);
    cv_rect(x + 2, y + 2, 7, 11, C_BG);
    if (phone_on) cv_disc(x + 5, y + 7, 2, C_INK);
    cv_rect(x + 4, y + 14, 3, 1, C_BG);
}

/* --- the SOUND LINE, on the pages without the big picture: the picture's name, the two eyes, the output level */
static void draw_sound_line(void)
{
    char b[32];
    cv_begin(UI_WIDTH, 16, C_BG);
    preset_name(shown[E_SOUND], b);
    cv_text(0, 1, &UI_SMALL, b, C_INK, C_BG);
    for (uint32_t e = 0; e < 2u; e++) {
        int32_t cx = (int32_t)UI_WIDTH - 54 + (int32_t)e * 14;
        if (eye_open[e]) { cv_disc(cx, 8, 5, C_INK); cv_disc(cx, 8, 3, c_eye); cv_disc(cx, 8, 1, C_BG); }
        else for (int32_t x = -5; x <= 5; x++) cv_rect(cx + x, 9 + (25 - x * x) / 12, 1, 1, C_OFF);
    }
    int32_t w = 26, x0 = (int32_t)UI_WIDTH - w, lv = clampi(out_lev_pub * w / 20000, 0, w);
    cv_rect(x0, 6, w, 5, C_GRAPH);
    cv_rect(x0, 6, lv, 5, lim_pub < 24000 ? C_RED : blend(C_BG, c_eye, 150));
    cv_rect(x0 + 12000 * w / 20000, 3, 1, 11, C_OFF);
    cv_blit(UI_LEFT, LINE_Y);
}

/* --- what an eye sees, 176 x 88, in its colours; dim: 256 as it is .. 0 black */
static void draw_view(uint32_t e, int32_t dim)
{
    const eye_t *p = &eye[e];
    cv_begin(EYE_W, EYE_H, C_BG);
    uint16_t *o = cv_px;
    for (int32_t y = 0; y < EYE_H; y++) {
        int32_t sy = clampi((y * 2 + 1) * EH * 128 / EYE_H - 128, 0, (EH - 1) * 256 - 1), g = sy & 255;
        const uint8_t *a = p->y[sy >> 8], *b = p->y[(sy >> 8) + 1];
        const uint8_t (*cl)[2] = p->c[(sy + 128) >> 10];
        int32_t had = -1, rr = 0, gg = 0, bb = 0;
        for (int32_t x = 0; x < EYE_W; x++) {
            int32_t sx = (x * 2 + 1) * (EW * 128 / EYE_W) + x * 72 / 100 - 128;   /* (160 x 256 / 176 = 232.7 a point) */
            sx = clampi(sx, 0, (EW - 1) * 256 - 1);
            int32_t i = sx >> 8, f = sx & 255;
            int32_t u = a[i] * (256 - f) + a[i + 1] * f, v = b[i] * (256 - f) + b[i + 1] * f;
            int32_t l = (u * (256 - g) + v * g) >> 15;   /* 0..254 */
            int32_t ci = (sx + 128) >> 10;
            if (ci != had) {                    /* (the colour once for its four points) */
                had = ci;
                int32_t cb = ((int32_t)cl[ci][0] - 64) * dim >> 4, cr = ((int32_t)cl[ci][1] - 64) * dim >> 4;
                rr = cr * 45 >> 8; gg = -((cb * 11 + cr * 23) >> 8); bb = cb * 57 >> 8;
            }
            l = l * dim >> 8;
            int32_t R = clampi(l + rr, 0, 255), G = clampi(l + gg, 0, 255), B = clampi(l + bb, 0, 255);
            *o++ = swap16((uint32_t)((R >> 3) << 11 | (G >> 2) << 5 | B >> 3));
        }
    }
}
static int32_t view_x(int32_t q8) { return (q8 * 11 / 10) >> 8; }   /* a point of the picture (Q8) -> of the view */

static void glow_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    static const int8_t d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (uint32_t k = 0; k < 4u; k++) cv_line(x0 + d[k][0] * 2, y0 + d[k][1] * 2, x1 + d[k][0] * 2, y1 + d[k][1] * 2, C_BG);
    (void)c;
}
/* the line, and the wave that comes out of it standing on it */
static void draw_line_wave(uint32_t ear, uint16_t c, uint32_t wave)
{
    line_t l;
    line_ends(look_now.scan[ear], look_now.angle, look_now.zoom, &l);
    int32_t x0 = view_x(l.x0), y0 = view_x(l.y0), x1 = view_x(l.x1), y1 = view_x(l.y1);
    if (!wave) { cv_line(x0, y0, x1, y1, c); return; }
    int32_t nx = -sinq(look_now.angle), ny = cosq(look_now.angle);
    for (uint32_t pass = 0; pass < 2u; pass++) {
        int32_t px = 0, py = 0;
        for (int32_t i = 0; i <= 88; i++) {
            int32_t v = clampi(tab[ear][0][(i * 512 / 88) & 511], -14000, 14000) / 800;
            int32_t x = x0 + (x1 - x0) * i / 88 - nx * v / 32768, y = y0 + (y1 - y0) * i / 88 - ny * v / 32768;
            if (i) { if (pass) { cv_line(px, py, x, y, c); cv_line(px, py + 1, x, y + 1, c); } else glow_line(px, py, x, y, c); }
            px = x; py = y;
        }
    }
}
static void draw_eye_column(uint32_t e)         /* right of the view: the eye of this page, the phone, the level */
{
    cv_begin(26, EYE_H, C_BG);
    draw_eye(13, 9, eye_open[e], C_BG);
    draw_phone(8, 25);
    int32_t h = 40, y0 = EYE_H - h, lv = clampi(out_lev_pub * h / 20000, 0, h);
    cv_rect(11, y0, 5, h, C_GRAPH);
    cv_rect(11, y0 + h - lv, 5, lv, lim_pub < 24000 ? C_RED : c_eye);
    cv_rect(8, y0 + h - 12000 * h / 20000, 11, 1, C_OFF);
    cv_blit(UI_LEFT + EYE_W + 8u, EYE_Y);
}
static void view_note(const char *a, const char *b)   /* words over the bottom of the view */
{
    cv_rect(0, EYE_H - 30, EYE_W, 30, C_BG);
    cv_text(6, EYE_H - 29, &UI_SMALL, a, C_INK, C_BG);
    cv_text(6, EYE_H - 16, &UI_SMALL, b, c_eye, C_BG);
}
static void draw_home_pic(void)
{
    draw_view(E_SOUND, 256);
    if (look_now.mode == M_DRAWN) {
        int32_t pos = look_now.scan[0] * (int32_t)(traces ? traces - 1u : 0u), i = pos >> 15, f = pos & 32767;
        for (uint32_t k = 0; k < traces; k++) {
            const trace_t *t = &trace[k];
            uint32_t lit = (int32_t)k == i || ((int32_t)k == i + 1 && f > 300);
            for (uint32_t x = t->lo; x + 3u <= t->hi; x += 3u) {
                int32_t xa = view_x((int32_t)x << 8), ya = view_x(t->y[x] * 16 + 128), xb = view_x((int32_t)(x + 3u) << 8), yb = view_x(t->y[x + 3u] * 16 + 128);
                cv_line(xa, ya, xb, yb, lit ? C_RED : C_OFF);
                if (lit) cv_line(xa, ya + 1, xb, yb + 1, C_RED);
            }
        }
        if (!traces) view_note("NO PEN LINE FOUND", "A THICK PEN ON LIGHT PAPER");
    } else {
        if (look_now.scan[0] != look_now.scan[1]) draw_line_wave(1, C_INK, 0);
        draw_line_wave(0, c_eye, 1);
    }
    if (eye_open[E_SOUND] && !phone_on) view_note("NO PHONE YET", "PRESS GLO THREE TIMES");
    cv_blit(UI_LEFT, EYE_Y);
}

/* --- SEQ: the grid over what the sequence eye sees: a cell that sounds shows its picture, in a frame; yours are white */
static void draw_seq_pic(void)
{
    draw_view(E_SEQ, 110);
    uint32_t N = pat.v[PR_STEPS];
    int32_t st = seq_step_pub;
    const sstep_t *b = seq_buf[seq_side & 1u];
    if (st >= 0) {
        int32_t x0 = st * EYE_W / (int32_t)N, x1 = (st + 1) * EYE_W / (int32_t)N;
        for (int32_t y = 0; y < EYE_H; y++) for (int32_t x = x0; x < x1; x++) {
            uint16_t *q = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
            *q = swap16(blend(swap16(*q), C_INK, 90));
        }
    }
    for (uint32_t r = 0; r < ROWS; r++)
        for (uint32_t s = 0; s < N; s++) {
            if (!cells[r][s]) continue;
            int32_t x0 = (int32_t)(s * EYE_W / N) + 1, x1 = (int32_t)((s + 1u) * EYE_W / N) - 1, y0 = (int32_t)(7u - r) * 11 + 1;
            if (cells[r][s] == 2u) x1 += 2;
            uint32_t now_on = (int32_t)s == st;
            cv_rect(x0, y0, x1 - x0, 9, now_on ? C_WHITE : c_eye);
            if (x1 - x0 > 5 && !now_on) cv_rect(x0 + 2, y0 + 2, x1 - x0 - 4, 5, blend(c_eye, C_BG, 90));
        }
    int32_t base = step_pitch(0) + ((int32_t)pat.v[PR_SOCT] - (int32_t)SOCT_0) * 3072;
    int32_t top = step_pitch(7) + ((int32_t)pat.v[PR_SOCT] - (int32_t)SOCT_0) * 3072;
    for (uint32_t s = 0; s < N; s++)            /* your notes: dots, as high as they sound */
        for (uint32_t k = 0; k < b[s].n && k < STEP_NOTES; k++) {
            if (!b[s].note[k].rec) continue;
            int32_t y = 82 - (b[s].note[k].pitch - base) * 77 / (top - base ? top - base : 1);
            int32_t x = (int32_t)((s * 2u + 1u) * EYE_W / (2u * N));
            cv_disc(x, clampi(y, 3, EYE_H - 4), 4, C_BG);
            cv_disc(x, clampi(y, 3, EYE_H - 4), 3, C_INK);
        }
    if (eye_open[E_SEQ] && !phone_on) view_note("NO PHONE YET", "PRESS GLO THREE TIMES");
    cv_blit(UI_LEFT, EYE_Y);
}
static void draw_seq_rows(void)
{
    if (!seq_page2) { for (uint32_t k = 0; k < 4u; k++) param_row(k, (uint8_t)(PR_NOTES + k), k ? C_INK : c_eye); return; }
    for (uint32_t k = 0; k < 3u; k++) param_row(k, (uint8_t)(PR_GATE + k), C_INK);
    char v[24];
    uint32_t n = rec_count();
    if (n) fmt(v, (int32_t)n, ""); else put_str(v, "NONE");
    ui_row(3, "YOUR NOTES", v, n ? C_INK : C_OFF);
}

/* --- EDIT: the cycle each ear hears */
static void draw_edit_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint32_t two = stereo_now != 0;
    int32_t w = two ? 99 : 210, mid = 39;
    for (uint32_t e = 0; e <= two; e++) {
        int32_t x0 = (int32_t)e * 111, prev = 0;
        cv_text(x0, 0, &UI_SMALL, !two ? "BOTH EARS" : e ? "RIGHT EAR" : "LEFT EAR", C_OFF, C_BG);
        cv_rect(x0, mid, w, 1, C_RULE);
        for (int32_t x = 0; x < w; x++) {
            int32_t y = mid - clampi(tab[e][0][(x * (int32_t)TL / w) & 511], -15800, 15800) / 700;
            if (x) { cv_line(x0 + x - 1, prev, x0 + x, y, c_eye); cv_line(x0 + x - 1, prev + 1, x0 + x, y + 1, c_eye); }
            prev = y;
        }
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_env_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t W = (int32_t)UI_WIDTH, base = PIC_H - 2, H = PIC_H - 16;
    uint32_t atk_ms = time_ms[atk_index()];
    int64_t a = 0, sus = (int64_t)pat.v[PR_SUS] * ((int64_t)1 << 24) / 100;
    uint32_t dfall = fall_q24[dec_index()], rfall = fall_q24[rel_index()];
    cv_rect(0, base, W, 1, C_RULE);
    for (int32_t x = 0; x < W; x++) {
        uint32_t t_ms = (uint32_t)x * 4000u / (uint32_t)W;
        if (t_ms < atk_ms && t_ms < 2000u) a = (int64_t)((t_ms << 16) / atk_ms) << 8;
        else if (t_ms < 2000u) { for (uint32_t k = 0; k < 52u; k++) a = a > sus ? sus + (((a - sus) * dfall) >> 24) : sus; }
        else for (uint32_t k = 0; k < 52u; k++) a = (a * rfall) >> 24;   /* (a pixel: 19 ms, 52 blocks) */
        int32_t h = (int32_t)((a * H) >> 24);
        if (h) cv_rect(x, base - h, 1, h, blend(C_GRAPH, c_eye, 90 + h * 140 / H));
    }
    cv_rect(W / 2, 12, 1, PIC_H - 14, C_RULE);
    cv_text(0, 0, &UI_SMALL, "HELD", C_OFF, C_BG);
    cv_text(W / 2 + 4, 0, &UI_SMALL, "LET GO", C_OFF, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}
static void draw_fx_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    int32_t base = PIC_H - 4, W = (int32_t)UI_WIDTH;
    int32_t r = 14 + pat.v[PR_SPACE] * 28 / 100, cx = 50;
    uint16_t c = blend(C_GRAPH, c_eye, 60 + pat.v[PR_REVERB] * 196 / 100);
    for (int32_t dx = -r; dx <= r; dx++) {
        int32_t hgt = (int32_t)eye_isqrt((uint32_t)(r * r - dx * dx));
        cv_rect(cx + dx, base - hgt, 1, 2, c);
    }
    cv_rect(0, base, W, 1, C_RULE);
    int32_t step = 10 + pat.v[PR_ECHO_TIME] * 4, x = 108, h = 26;
    cv_rect(x, base - h, 5, h, C_INK);
    x += step;
    h = 4 + 22 * pat.v[PR_ECHO] / 100;
    int32_t fb = 6000 + pat.v[PR_ECHO] * 180;
    for (uint32_t k = 0; k < 12u && x < W - 5 && h > 1 && pat.v[PR_ECHO]; k++) {
        cv_rect(x, base - h, 5, h, c_eye);
        x += step;
        h = h * fb >> 15;
    }
    cv_text(0, 0, &UI_SMALL, "SPACE", C_OFF, C_BG);
    cv_text(108, 0, &UI_SMALL, "ECHO", C_OFF, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}
static int32_t lfo_shape_at(uint32_t ph, uint8_t shape)
{
    switch (shape) {
    case LS_TRIANGLE: { int32_t t = (int32_t)(ph >> 16); return t < 32768 ? t * 2 - 32767 : (65535 - t) * 2 - 32767; }
    case LS_SQUARE: return ph < 0x80000000u ? 32767 : -32767;
    case LS_RANDOM: { uint32_t s = (ph >> 29) * 2654435761u; return (int32_t)(s >> 16) - 32768; }
    default: return sinq(ph);
    }
}
static void draw_lfo_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint8_t shape = pat.v[PR_LFO_SHAPE];
    int32_t mid = PIC_H / 2, depth = pat.v[PR_LFO_ON] ? pat.v[PR_LFO_DEPTH] : 0, prev = mid, amp = depth ? 4 + depth * 24 / 100 : 14;
    uint16_t c = depth ? C_INK : C_INK_DIM;
    for (uint32_t x = 0; x < UI_WIDTH; x++) {
        int32_t y = mid - lfo_shape_at(x * (0xFFFFFFFFu / UI_WIDTH), shape) * amp / 32768;
        if (x) cv_line((int32_t)x - 1, prev, (int32_t)x, y, c);
        prev = y;
    }
    uint32_t ph = lfo_ph_pub;
    int32_t x = (int32_t)((ph >> 16) * UI_WIDTH >> 16);
    cv_disc(x, mid - lfo_shape_at(ph, shape) * amp / 32768, 3, c_eye);
    cv_blit(UI_LEFT, PIC_Y);
}
static void draw_arp_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint32_t n = held_pub.n, oct = pat.v[PR_ARP_OCT], len = n * oct;
    if (!pat.v[PR_ARP_ON]) cv_text(0, 20, &UI_SMALL, "ARP AGAIN: ON", c_eye, C_BG);
    else if (!n) cv_text(0, 20, &UI_SMALL, "HOLD SOME KEYS", C_OFF, C_BG);
    else {
        if (len > 24u) len = 24u;
        int32_t cw = (int32_t)UI_WIDTH / (int32_t)(len ? len : 1u);
        if (cw > 24) cw = 24;
        int32_t srt[HELD_MAX];
        for (uint32_t i = 0; i < n; i++) srt[i] = held_pub.pitch[i];
        if (pat.v[PR_ARP_PAT] != AP_ORDER)
            for (uint32_t i = 1; i < n; i++) { int32_t t = srt[i], j = (int32_t)i - 1; while (j >= 0 && srt[j] > t) { srt[j + 1] = srt[j]; j--; } srt[j + 1] = t; }
        int32_t lo = 0x7FFFFFFF, hi = -0x7FFFFFFF;
        for (uint32_t i = 0; i < n; i++) { if (srt[i] < lo) lo = srt[i]; if (srt[i] > hi) hi = srt[i]; }
        hi += 3072 * ((int32_t)oct - 1);
        for (uint32_t i = 0; i < len; i++) {
            int32_t p = srt[i % n] + 3072 * (int32_t)(i / n);
            int32_t y = PIC_H - 6 - (p - lo) * (PIC_H - 24) / (hi - lo ? hi - lo : 1);
            uint8_t cur = arp_step_pub == (int32_t)i;
            cv_rect((int32_t)i * cw + 1, y, cw - 2, 5, cur ? C_INK : blend(C_BG, c_eye, 120));
        }
        cv_text(0, 0, &UI_SMALL, "THE HELD NOTES", C_OFF, C_BG);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

/* --- GLO: the KEY, and the scale's notes on a keyboard */
static void draw_glo_pic(void)
{
    char b[24];
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    if (glo_page) {
        fmt(b, (int32_t)bpm_now(), clk_ext() ? " BPM MIDI" : " BPM");
        cv_text(0, 6, &UI_LARGE, b, C_INK, C_BG);
        cv_text(0, 44, &UI_SMALL, "GLO AGAIN: THE PHONE'S PAGE", C_OFF, C_BG);
        cv_blit(UI_LEFT, PIC_Y);
        return;
    }
    int32_t x = cv_text(0, 0, &UI_LARGE, pc_names[set.key % 12u], c_eye, C_BG);
    cv_text(x + 10, 5, &UI_SMALL, scales[scale_now.scale].name, C_INK, C_BG);
    static const uint8_t white[7] = {0, 2, 4, 5, 7, 9, 11}, black[5] = {1, 3, 6, 8, 10}, at[5] = {1, 2, 4, 5, 6};
    for (uint32_t o = 0; o < 2u; o++) {
        for (uint32_t k = 0; k < 7u; k++) {
            uint32_t pc = white[k], in = scale_contains((uint8_t)((pc + 12u - set.key) % 12u));
            cv_rect((int32_t)(o * 7u + k) * 15, 26, 14, 38, pc == set.key ? c_eye : in ? blend(C_BG, C_INK, 200) : C_RULE);
        }
        for (uint32_t k = 0; k < 5u; k++) {
            uint32_t pc = black[k], in = scale_contains((uint8_t)((pc + 12u - set.key) % 12u));
            int32_t bx = (int32_t)(o * 7u + at[k]) * 15 - 5;
            cv_rect(bx - 1, 26, 11, 23, C_BG);
            cv_rect(bx, 26, 9, 22, pc == set.key ? c_eye : in ? blend(C_BG, C_INK, 170) : C_GRAPH);
        }
    }
    cv_blit(UI_LEFT, PIC_Y);
}
static void draw_glo_rows(void)
{
    char v[24];
    if (glo_page) {
        put_str(put_num(v, set.concert, 1), " CENTS");
        ui_row(0, "CONCERT", set.concert ? v : "A = 440", set.concert ? c_eye : C_INK);
        if (set.ch) fmt(v, set.ch, "");
        ui_row(1, "MIDI CH", set.ch ? v : "OMNI", C_INK);
        ui_row(2, "SYNC", set.sync_int ? "INTERNAL" : "AUTO", C_INK);
        ui_row(3, "", "", C_INK);
        return;
    }
    ui_row(0, "KEY", pc_names[set.key % 12u], c_eye);
    const char *sn = scales[scale_now.scale].name;
    uint32_t len = 0;
    while (sn[len]) len++;
    ui_row(1, len > 12u ? "" : "SCALE", sn, c_eye);
    param_row(2, PR_GLIDE, C_INK);
    fmt(v, (int32_t)bpm_now(), clk_ext() ? " MIDI" : " BPM");
    ui_row(3, "TEMPO", v, C_INK);
}

/* --- GLO, the third page: the camera page's address as a QR code (black on white, as phones like it), and the phone */
static void draw_phone_page(void)
{
    lcd_fill(0, 0, 240, 240, C_WHITE);
    for (uint32_t r = 0; r < QR_N; r++)
        for (uint32_t c = 0; c < QR_N;) {
            if (!(qr_code[r] >> c & 1u)) { c++; continue; }
            uint32_t n = 1;
            while (c + n < QR_N && qr_code[r] >> (c + n) & 1u) n++;
            lcd_fill(33u + c * 6u, 14u + r * 6u, n * 6u, 6, C_BLACK);
            c += n;
        }
    draw_text_box_bg(0, 197, 240, &UI_SMALL, QR_TEXT, C_BLACK, 1, C_WHITE);
}
static void draw_phone_words(void)
{
    const char *t = phone_on ? "THE PHONE IS HERE" : usb.config ? "SCAN IT, OPEN IT IN CHROME" : "PLUG IN YOUR ANDROID PHONE";
    draw_text_box_bg(0, 215, 240, &UI_SMALL, t, phone_on ? RGB(0, 120, 60) : RGB(110, 110, 110), 1, C_WHITE);
}

/* ------------------------------------------------------------------------------------- knobs and keys */
static int32_t step_clamp(int32_t v, int32_t d, int32_t lo, int32_t hi)
{
    v += d;
    return v < lo ? lo : v > hi ? hi : v;
}
static void param_turn(uint8_t id, int32_t d)
{
    if (!d || id >= NPARAM) return;
    if (id == PR_SCAN && seq_scan_pub >= 0) { pat.v[PR_SCAN] = (uint8_t)seq_scan_pub; seq_scan_pub = -1; }   /* (your hand takes over from the recording) */
    pat.v[id] = (uint8_t)step_clamp(pat.v[id], d * pdef[id].step, pdef[id].lo, pdef[id].hi);
    if (id == PR_LFO_DEPTH && d > 0) pat.v[PR_LFO_ON] = 1;
    if (id == PR_SCAN && rec_on && seq_step_pub >= 0) { rec.scan[seq_step_pub % (int32_t)STEPS_MAX] = (uint8_t)(pat.v[PR_SCAN] + 1u); rec_ver++; }
}
static int8_t knob_param(uint8_t page, uint32_t k)   /* the setting a knob turns on a page (-1: not a patch's) */
{
    switch (page) {
    case P_HOME: return (int8_t)(PR_SCAN + k);
    case P_EDIT: return (int8_t)(PR_CONTRAST + k);
    case P_ENV: return (int8_t)(PR_ATK + k);
    case P_FX: return (int8_t)(PR_SPACE + k);
    case P_LFO: return (int8_t)(PR_LFO_TGT + k);
    case P_ARP: return (int8_t)(PR_ARP_PAT + k);
    case P_SEQ: return !seq_page2 ? (int8_t)(PR_NOTES + k) : k < 3u ? (int8_t)(PR_GATE + k) : -1;
    default: return !glo_page && k == 2u ? PR_GLIDE : -1;
    }
}
static void edit_page(uint8_t page, const int32_t s[4])
{
    for (uint32_t k = 0; k < 4u; k++) {
        if (!s[k]) continue;
        int8_t id = knob_param(page, k);
        if (id >= 0) { param_turn((uint8_t)id, s[k]); continue; }
        if (page != P_GLO || glo_page == 2u) continue;
        if (glo_page) {
            if (k == 0) { set.concert = (int8_t)step_clamp(set.concert, s[k], -50, 50); held_publish(); }
            if (k == 1) { set.ch = (uint8_t)step_clamp(set.ch, s[k], 0, 16); midi_ch = set.ch; }
            if (k == 2) { set.sync_int = s[k] > 0; clock_set_sync(set.sync_int); }
        } else {
            if (k == 0) { set.key = (uint8_t)(((int32_t)set.key + 120 + s[k]) % 12); held_publish(); }
            if (k == 1) { set.scale = (uint8_t)(((int32_t)set.scale + (int32_t)SCALE_COUNT * 4 + s[k]) % (int32_t)SCALE_COUNT); scale_apply(); }
            if (k == 3) { set.tempo = (uint8_t)step_clamp(set.tempo, s[k], 40, 240); clk_tempo = set.tempo; }
        }
    }
}
static uint8_t button_page(uint32_t button)
{
    switch (button) {
    case BTN_HOME: return P_HOME;
    case BTN_FX: return P_FX;
    case BTN_EDIT: return P_EDIT;
    case BTN_ENV: return P_ENV;
    case BTN_LFO: return P_LFO;
    case BTN_ARP: return P_ARP;
    case BTN_SEQ: return P_SEQ;
    case BTN_GLO: return P_GLO;
    default: return 0xFF;
    }
}
static const char *page_title(uint8_t page)
{
    switch (page) {
    case P_HOME: return "RETINA";
    case P_FX: return "FX";
    case P_EDIT: return "EDIT";
    case P_ENV: return "ENV";
    case P_LFO: return pat.v[PR_LFO_ON] ? "LFO  ON" : "LFO  OFF";
    case P_ARP: return !pat.v[PR_ARP_ON] ? "ARP  OFF" : pat.v[PR_ARP_LATCH] ? "ARP  LATCH" : "ARP  ON";
    case P_SEQ: return rec_on ? "SEQ  REC" : clk_run ? "SEQ  PLAYING" : seq_page2 ? "SEQ  2" : "SEQ";
    default: return glo_page ? "GLO  2" : "GLO";
    }
}
static uint16_t title_colour(uint8_t page) { return page == P_SEQ && rec_on ? C_RED : page == P_HOME ? c_eye : C_INK; }

static void draw_footer(uint8_t page)
{
    char b[40];
    if (save_ask) {
        char *p = put_num(put_str(b, slot_used >> save_slot & 1u ? "REPLACE USER " : "SAVE TO USER "), save_slot + 1, 0);
        put_str(p, "?  SAVE: YES");
        ui_footer(b, C_RED);
        return;
    }
    switch (page) {
    case P_HOME: ui_footer(eye_open[E_SEQ] && phone_on ? "THE SEQUENCE FOLLOWS THE PHONE" : eye_open[E_SOUND] ? "SEL: SHUT THE EYE" : "SEL: OPEN THE EYE", C_OFF); break;
    case P_FX: ui_footer("THE ECHO KEEPS THE TEMPO", C_OFF); break;
    case P_EDIT: ui_footer("ALGO: HOW IT READS THE PICTURE", C_OFF); break;
    case P_ENV: ui_footer("EVERY NOTE'S LOUDNESS", C_OFF); break;
    case P_LFO: ui_footer("LFO: ON / OFF", C_OFF); break;
    case P_ARP: ui_footer(pat.v[PR_ARP_LATCH] ? "HOLD ARP: LATCH OFF" : "ARP: ON/OFF  HOLD: LATCH", C_OFF); break;
    case P_SEQ:
        if (seq_page2) ui_footer("HOLD SEQ: CLEAR YOUR NOTES", C_OFF);
        else ui_footer(eye_open[E_SEQ] ? "SEL: SHUT THE EYE  PLAY" : "SEL: OPEN THE EYE  PLAY", C_OFF);
        break;
    default: ui_footer(glo_page ? "GLO: THE PHONE" : "THE KEYS: KEY  GLO: MORE", C_OFF); break;
    }
}

#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
static uint32_t page_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    MIX(set.scale); MIX(set.key); MIX(set.concert); MIX(c_eye_ver); MIX(phone_on);
    for (uint32_t i = 0; i < NPARAM; i++) MIX(pat.v[i]);
    switch (page) {
    case P_HOME:
        MIX(eye_count[0]); MIX(eye_open[0]); MIX(look_now.scan[0] >> 6); MIX(look_now.scan[1] >> 6); MIX(look_now.angle >> 22); MIX(look_now.zoom >> 7); MIX(traces);
        for (uint32_t i = 0; i < TL; i += 23u) MIX(tab[0][0][i] >> 7);
        break;
    case P_SEQ: MIX(eye_count[1]); MIX(eye_open[1]); MIX(cells_ver); MIX(rec_ver); MIX(seq_step_pub); break;
    case P_EDIT: for (uint32_t i = 0; i < TL; i += 23u) { MIX(tab[0][0][i] >> 7); MIX(tab[1][0][i] >> 7); } break;
    case P_GLO: MIX(glo_page); MIX(bpm_now()); break;
    case P_LFO: MIX(lfo_ph_pub >> 25); break;
    case P_ARP: MIX(held_seq); MIX(arp_step_pub); break;
    default: break;
    }
    return h;
}
static uint32_t row_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    MIX(glo_page); MIX(seq_page2); MIX(set.concert); MIX(set.scale); MIX(set.key); MIX(c_eye_ver);
    for (uint32_t i = 0; i < NPARAM; i++) MIX(pat.v[i]);
    if (page == P_SEQ) MIX(rec_ver);
    if (page == P_HOME) MIX(seq_scan_pub);
    if (page == P_GLO) { MIX(set.tempo); MIX(set.ch); MIX(set.sync_int); MIX(bpm_now()); MIX(clk_ext()); }
    return h;
}
#undef MIX

static void draw_page(uint8_t page, uint8_t pic, uint8_t rows)
{
    static const uint8_t first[] = {PR_SCAN, PR_SPACE, PR_CONTRAST, PR_ATK, PR_LFO_TGT, PR_ARP_PAT};
    if (pic) switch (page) {
        case P_HOME: draw_home_pic(); break;
        case P_FX: draw_fx_pic(); break;
        case P_EDIT: draw_edit_pic(); break;
        case P_ENV: draw_env_pic(); break;
        case P_LFO: draw_lfo_pic(); break;
        case P_ARP: draw_arp_pic(); break;
        case P_SEQ: draw_seq_pic(); break;
        default: draw_glo_pic(); break;
    }
    if (!rows) return;
    if (page == P_SEQ) draw_seq_rows();
    else if (page == P_GLO) draw_glo_rows();
    else for (uint32_t k = 0; k < 4u; k++) {
        if (page == P_HOME && k == 0 && seq_scan_pub >= 0) {   /* the recorded SCAN is playing: its value */
            char v[24];
            fmt(v, seq_scan_pub, "%");
            ui_row(0, "SCAN", v, C_RED);
        } else param_row(k, (uint8_t)(first[page] + k), page == P_HOME && !k ? c_eye : C_INK);
    }
}

static uint32_t idle_ok;
static void app_idle(void) { if (idle_ok) midi_poll(1); }

static void save_first_slot(void)
{
    save_slot = 0;
    if (preset[E_SOUND] >= PICTURES) { save_slot = (uint8_t)(preset[E_SOUND] - PICTURES); return; }
    for (uint32_t u = 0; u < USERS; u++) if (!(slot_used >> u & 1u)) { save_slot = (uint8_t)u; return; }
}

/* ----------------------------------------------------------------------------------------------- the loop */
#define NBTN 18u
static void app_main(void)
{
    uint32_t held_since[NBTN] = {0};
    uint32_t long_done = 0, was_on_page = 0;
    uint8_t page = P_HOME, drawn_page = 0xFF;
    uint32_t prev_keys = 0, drawn_state = 0, drawn_rows = 0, drawn_footer = ~0u, title_state = ~0u, drawn_line = ~0u, drawn_words = ~0u, pic_at = 0, save_at = 0;
    static char msg[48];
#if !BOARD_SMK37
    uint8_t battery_drawn = UINT8_MAX;
#endif

    retina_init();
    pdef_init();
    {
        static struct { uint8_t b[sizeof set]; } s;
        uint8_t *d = (uint8_t *)&set;
        if (settings_load(&s, sizeof s) >= 0 && s.b[0] == SET_VER) for (uint32_t i = 0; i < sizeof set; i++) d[i] = s.b[i];
    }
    if (set.ch > 16u) set.ch = 0;
    if (set.tempo < 40u || set.tempo > 240u) set.tempo = 100;
    if (set.scale >= SCALE_COUNT) set.scale = SCALE_DEFAULT;
    if (set.key > 11u) set.key = 0;
    if (set.octave < -2 || set.octave > 2) set.octave = 0;
    if (set.concert < -50 || set.concert > 50) set.concert = 0;
    set.sync_int = set.sync_int != 0;
    midi_ch = set.ch;
    clk_tempo = set.tempo;
    clock_set_sync(set.sync_int);
    scale_now.transpose = 0;                    /* (the scale stands on C; the KEY moves the notes) */
    scale_apply();
    users_look();
    defaults_into(&pat);
    preset_load(0, 3u);
    sound_publish();
    sound_eye(1);
    sequence_eye();

    draw_boot_logo();
    uint32_t boot_started = fm1_ms;
    for (;;) {
        phone_poll();
        if (mirror_poll()) drawn_page = 0xFF;
        if (backup_poll()) { platform_poll(); continue; }
        platform_poll();
        clock_poll();
        uint32_t now = fm1_ms, rel;
        uint32_t b = fm1_input_edges(&rel);
        uint32_t held_b = fm1_in.buttons;

        /* ---- buttons: pages on press; holds; taps on release */
        for (uint32_t i = 0; i < NBTN; i++) {
            uint32_t bit = 1u << i;
            if (b & bit) {
                held_since[i] = now;
                long_done &= ~bit;
                uint8_t to = button_page(i);
                if (to != 0xFF) {
                    if (page == to) was_on_page |= bit; else was_on_page &= ~bit;
                    page = to;
                    save_ask = 0;
                }
                if (i == BTN_OCT_DOWN || i == BTN_OCT_UP) {
                    int32_t d = i == BTN_OCT_UP ? 1 : -1;
                    char *p;
                    if (page == P_SEQ) {        /* (on the SEQ page: the sequence's octave) */
                        param_turn(PR_SOCT, d);
                        p = put_str(msg, "SEQUENCE: OCTAVE ");
                        d = (int32_t)pat.v[PR_SOCT] - (int32_t)SOCT_0;
                    } else {
                        set.octave = (int8_t)step_clamp(set.octave, d, -2, 2);
                        p = put_str(msg, "KEYS: OCTAVE ");
                        d = set.octave;
                    }
                    if (d) put_num(p, d, 1); else put_str(p, "0");
                    say(msg);
                }
                if (i == BTN_SEL) {             /* the eye of this page: open, shut */
                    uint32_t e = page == P_SEQ ? E_SEQ : E_SOUND;
                    eye_open[e] = !eye_open[e];
                    if (eye_open[e]) {
                        if (phone_on && live_fields) { shown[e] = 255; eye_copy(e); }
                        say(!phone_on ? "NO PHONE YET: GLO THREE TIMES" : e ? "SEQUENCE EYE OPEN" : "SOUND EYE OPEN");
                    } else say(e ? "SEQUENCE EYE SHUT: IT STAYS" : "SOUND EYE SHUT: IT STAYS");
                }
                if (i == BTN_SAVE) {
                    if (!save_ask) { save_ask = 1; save_at = now; save_first_slot(); }
                    else {
                        save_ask = 0;
                        all_off();
                        put_num(put_str(msg, user_save(save_slot) ? "SAVED TO USER " : "COULD NOT SAVE TO USER "), save_slot + 1, 0);
                        say(msg);
                    }
                }
                if (i == BTN_PLAY) {
                    clock_toggle();
                    if (clk_run) rec_on = 0;
                    say(clk_run ? "STOP" : "PLAY");
                }
                if (i == BTN_REC) {
                    rec_on = !rec_on;
                    if (rec_on && !clk_run) clock_start();
                    say(!rec_on ? "REC OFF: IT PLAYS ON" : pat.v[PR_ARP_ON] ? "REC: TURN THE ARP OFF FIRST" : "REC: PLAY, AND TURN SCAN");
                }
            }
            if ((held_b & bit) && !(long_done & bit) && !(b & bit) && now - held_since[i] >= LONG_MS) {
                if (i == BTN_SEQ) { long_done |= bit; rec_clear(); say("YOUR NOTES ARE CLEARED"); }
                if (i == BTN_ARP) {
                    long_done |= bit;
                    pat.v[PR_ARP_LATCH] = !pat.v[PR_ARP_LATCH];
                    if (pat.v[PR_ARP_LATCH]) { pat.v[PR_ARP_ON] = 1; say("ARP LATCH: LET GO, IT PLAYS ON"); }
                    else { arp_unlatch(); say("ARP LATCH OFF"); }
                }
            }
            if ((rel & bit) && !(long_done & bit) && (was_on_page & bit)) {
                if (i == BTN_GLO) { glo_page = (uint8_t)((glo_page + 1u) % 3u); drawn_page = 0xFE; }
                if (i == BTN_SEQ) { seq_page2 = !seq_page2; }
                if (i == BTN_LFO) { pat.v[PR_LFO_ON] = !pat.v[PR_LFO_ON]; say(pat.v[PR_LFO_ON] ? "LFO ON" : "LFO OFF"); }
                if (i == BTN_ARP) {
                    all_off();
                    pat.v[PR_ARP_ON] = !pat.v[PR_ARP_ON];
                    if (!pat.v[PR_ARP_ON]) pat.v[PR_ARP_LATCH] = 0;
                    say(pat.v[PR_ARP_ON] ? "ARP ON" : "ARP OFF");
                }
            }
        }
        if (page != P_GLO) glo_page = 0;
        if (page != P_SEQ) seq_page2 = 0;
        if (save_ask && now - save_at > 8000u) save_ask = 0;
        on_seq_page = page == P_SEQ;
        on_glo_page = page == P_GLO;

        /* ---- encoders: SELECT the ZOOM; ALGORITHM how the picture is read; PRESETS a picture (SAVE asked: the slot) */
        int32_t e = fm1_enc_take(ENC_SELECT);
        if (e) {
            param_turn(PR_ZOOM, e);
            uint32_t z = 32767u * 10u / (uint32_t)(Q15 - pat.v[PR_ZOOM] * 300);
            char *p = put_num(put_str(msg, "ZOOM "), (int32_t)(z / 10u), 0);
            *p++ = '.'; *p++ = (char)('0' + z % 10u);
            put_str(p, " X");
            say(msg);
        }
        e = fm1_enc_take(ENC_ALGORITHM);
        if (e) {
            static const char *const how[MODES] = {"WAVE: THE LINE IS THE WAVE", "SPECTRUM: LINE = HARMONICS", "DRAWN: PEN LINES ARE WAVES"};
            param_turn(PR_MODE, e > 0 ? 1 : -1);
            say(how[pat.v[PR_MODE] % MODES]);
        }
        e = fm1_enc_take(ENC_PRESETS);
        if (e && save_ask) { save_slot = (uint8_t)step_clamp(save_slot, e, 0, USERS - 1); save_at = now; }
        else if (e) {
            uint32_t eyes = eyes_to_change();
            uint8_t was = preset[eyes == 1u << E_SEQ ? E_SEQ : E_SOUND], p = (uint8_t)step_clamp(was, e, 0, PICTURES + USERS - 1);
            message = 0;
            if (p != was) preset_load(p, eyes);
            if (!message) { preset_name(p, put_str(msg, eyes == 3u ? "BOTH: " : eyes == 1u << E_SEQ ? "SEQ: " : "SOUND: ")); say(msg); }
        }
        int32_t steps[4];
        for (uint32_t k = 0; k < 4; k++) steps[k] = fm1_enc_take(ENC_KNOB1 + k);
        if (steps[0] || steps[1] || steps[2] || steps[3]) edit_page(page, steps);

        /* ---- the keys: the voices (GLO: the KEY) */
        uint32_t keys = fm1_in.notes, down = keys & ~prev_keys, up = prev_keys & ~keys;
        static uint8_t key_note_of[27];         /* (the note each key plays: OCT may move while it is down) */
        prev_keys = keys;
        for (uint32_t k = 0; k < 27u; k++) {
            int32_t note = lowest_note() + (int32_t)k;
            if ((up >> k & 1u) && key_note_of[k]) { play(0, key_note_of[k]); key_note_of[k] = 0; }
            if (down >> k & 1u) {
                if (page == P_GLO) {
                    if (glo_page < 2u) { set.key = (uint8_t)(note % 12); held_publish(); put_str(put_str(msg, "KEY: "), pc_names[set.key]); say(msg); }
                } else { key_note_of[k] = (uint8_t)note; play(1, (uint8_t)note); }
            }
        }

        midi_poll(0);
        midi_out_queue();
        sound_publish();
        sound_eye(0);
        sequence_eye();
        eye_colour(now);
        if (message && now - message_at > 1500u) message = 0;

        /* ---- LEDs: the keys held lit, the scale's notes glow (GLO: the KEY). SEL: lit while this page's eye is open. PLAY:
         * lit on every fourth step while it plays. REC: lit while it records */
        for (uint32_t k = 0; k < 27u; k++) {
            int32_t n = lowest_note() + (int32_t)k;
            uint32_t is_key = (uint32_t)(n % 12) == set.key;
            fm1_led_key(KEY_LED(k), keys >> k & 1u || (page == P_GLO && is_key));
            fm1_led_key_glow(KEY_LED(k), page == P_GLO ? 0u : scale_contains((uint8_t)((n + 1200) % 12)));
        }
        fm1_led_key(BTN_FX, page == P_FX);
        fm1_led_key_glow(BTN_FX, pat.v[PR_REVERB] || pat.v[PR_ECHO]);
        fm1_led_key(BTN_SEL, eye_open[on_seq_page]);
        fm1_led_key_glow(BTN_SEL, eye_open[0] || eye_open[1]);
        fm1_led_key(BTN_SAVE, save_ask && (now / 200u) % 2u == 0);
        fm1_led_key(BTN_OCT_UP, page == P_SEQ ? pat.v[PR_SOCT] > SOCT_0 : set.octave > 0);
        fm1_led_key(BTN_OCT_DOWN, page == P_SEQ ? pat.v[PR_SOCT] < SOCT_0 : set.octave < 0);
        fm1_led_key(BTN_PLAY, clk_run && seq_step_pub >= 0 && seq_step_pub % 4 == 0);
        fm1_led_key_glow(BTN_PLAY, clk_run);
        fm1_led_key(BTN_REC, rec_on && (now / 300u) % 2u == 0);
        fm1_led_key(BTN_HOME, page == P_HOME || lim_pub < 26000);
        fm1_led_key(BTN_SEQ, page == P_SEQ);
        fm1_led_key_glow(BTN_SEQ, clk_run);
        fm1_led_key(BTN_EDIT, page == P_EDIT);
        fm1_led_key(BTN_ENV, page == P_ENV);
        fm1_led_key(BTN_LFO, page == P_LFO);
        fm1_led_key_glow(BTN_LFO, pat.v[PR_LFO_ON] && pat.v[PR_LFO_DEPTH]);
        fm1_led_key(BTN_ARP, page == P_ARP);
        fm1_led_key_glow(BTN_ARP, pat.v[PR_ARP_ON]);
        fm1_led_key(BTN_GLO, page == P_GLO);

        /* ---- the screen */
        if (drawn_page == 0xFF && now - boot_started < BOOT_LOGO_MS && !b && !keys) continue;
        idle_ok = 1;
        uint8_t whole = page != drawn_page;
        if (page == P_GLO && glo_page == 2u) {  /* the QR code: the whole screen */
            if (whole) { draw_phone_page(); drawn_page = page; drawn_words = ~0u; }
            uint32_t ws = phone_on | (uint32_t)(usb.config != 0) << 1;
            if (ws != drawn_words) { draw_phone_words(); drawn_words = ws; }
            idle_ok = 0;
            continue;
        }
        uint8_t big = page == P_HOME || page == P_SEQ;
        if (whole) {
            lcd_fill(0, 0, 240, 240, C_BG);
            ui_divider(40, C_RULE);
            ui_divider(211, C_RULE);
            drawn_page = page;
            drawn_footer = drawn_line = title_state = ~0u;
#if !BOARD_SMK37
            battery_drawn = UINT8_MAX - 1u;
#endif
        }
        const char *title = page_title(page);
        uint32_t ts = 2166136261u;
        for (const char *c = title; *c; c++) ts = (ts ^ (uint8_t)*c) * 16777619u;
        ts ^= (uint32_t)page << 24 ^ (uint32_t)title_colour(page) * 31u ^ (uint32_t)pat.v[PR_MODE] << 20;
        if (ts != title_state) {
            lcd_fill(UI_LEFT, 10, UI_WIDTH - UI_BATTERY_WIDTH - 4u, 26, C_BG);
            ui_text(UI_LEFT, 13, UI_WIDTH - UI_BATTERY_WIDTH - 8u, &UI_LARGE, title, title_colour(page), 0);
            if (page == P_HOME) ui_text(UI_LEFT + 98u, 18, 74, &UI_SMALL, mode_names[pat.v[PR_MODE] % MODES], C_OFF, 2);
            title_state = ts;
        }
        uint32_t ls = (uint32_t)(out_lev_pub >> 9) ^ (uint32_t)(lim_pub < 24000) << 8 ^ (uint32_t)shown[0] << 9 ^ (uint32_t)eye_open[0] << 17 ^
                      (uint32_t)eye_open[1] << 18 ^ phone_on << 19 ^ c_eye_ver << 20;
        if (ls != drawn_line) { if (big) draw_eye_column(page == P_SEQ ? E_SEQ : E_SOUND); else draw_sound_line(); drawn_line = ls; }
        uint32_t ps = page_state(page), rs = row_state(page);
        uint8_t rows = whole || rs != drawn_rows, pic = whole || (ps != drawn_state && (!big || now - pic_at >= 40u));
        if (pic || rows) {
            draw_page(page, pic, rows);
            if (pic) { drawn_state = ps; pic_at = now; }
            drawn_rows = rs;
        }
        uint32_t fs = (uint32_t)(uintptr_t)message ^ message_at * 31u ^ (uint32_t)page << 3 ^ (uint32_t)eye_open[0] << 9 ^ (uint32_t)eye_open[1] << 10 ^
                      (uint32_t)glo_page << 14 ^ (uint32_t)seq_page2 << 16 ^ (uint32_t)save_ask << 17 ^ (uint32_t)save_slot << 18 ^ (uint32_t)pat.v[PR_ARP_LATCH] << 22 ^ phone_on << 23;
        if (fs != drawn_footer) {
            if (message && !save_ask) ui_footer(message, C_INK); else draw_footer(page);
            drawn_footer = fs;
        }
#if !BOARD_SMK37
        uint8_t battery_level = read_battery_level(now);
        if (battery_drawn != battery_level) { draw_battery(battery_level); battery_drawn = battery_level; }
#endif
        idle_ok = 0;
    }
}
