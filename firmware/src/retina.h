/* SPDX-License-Identifier: GPL-3.0-only */
/* RETINA's sound. Everything here runs in the audio interrupt (or is set up for it by the main loop).
 *
 *   THE TABLES    one cycle of sound, as the sound eye reads it off its picture (eye.h, the main loop): for each ear five
 *                 versions with 64, 32, 16, 8 and 4 harmonics, so no note ever has more than it can hold. The voices play
 *                 tables that follow them, slowly or fast: AFTERIMAGE
 *   THE VOICES    ten, each reading the left ear's cycle and (WIDTH up) the right ear's, with an envelope, GLIDE and a sine
 *                 an octave below (SUB). The keys, MIDI, the ARP and the sequence all play them
 *   THE ARP       on the clock's ticks while it runs, else on its own grid. Every note moves the line along (TRAVEL)
 *   THE SEQUENCE  what the sequence eye reads off its picture, and the notes you recorded: up to 32 steps, on the clock
 *   THE SPACE     a reverb and a tempo echo, in parallel
 *   THE LIMITER   last: a DC blocker, a smooth peak limiter, clean up to a soft shoulder under the ceiling
 *
 * Every number is an integer (no FPU): pitches in 1/256 semitone (Q8), levels Q15 (32768 = 1.0), phases 32-bit (2^32 a
 * cycle), the tables Q13 (8192 = 1.0: a sharp picture's peaks go past 1). The control rate is a block of 16 frames. */
#include "retina_tables.h"

#define SUB 16u
#define Q15 32767
#define NV 10u                                  /* voices */
#define ECHO_N 65536u                           /* the echo: 1.49 s, mu-law */
#define TL 512u                                 /* a table's length */
#define TSETS 5u                                /* the tables of an ear: 64, 32, 16, 8, 4 harmonics */

#ifdef DINGHY_HOST
#define POOL
#else
#define POOL __attribute__((section(".pool")))
#endif

static inline int32_t sinq(uint32_t ph)         /* 2^32 a cycle -> -32767..32767 */
{
    uint32_t i = ph >> 22, f = (ph >> 6) & 0xFFFFu;
    int32_t a = sine1k[i], b = sine1k[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 16);
}
static inline int32_t cosq(uint32_t ph) { return sinq(ph + 0x40000000u); }
static inline int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int32_t mul15(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 15); }
static inline int32_t softq(int32_t v)          /* tanh-like, Q15 in (+-4.0 = +-131072) -> Q15 out (+-32767) */
{
    v = clampi(v, -131072, 131071) + 131072;
    uint32_t i = (uint32_t)v >> 8, f = (uint32_t)v & 255u;
    int32_t a = soft_tab[i], b = soft_tab[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 8);
}
static uint32_t rnd_next(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 16; }   /* 0..65535 */
static inline uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }

static uint32_t pitch_inc(int32_t p)            /* a pitch (Q8 semitones) -> the phase step a 44.1 kHz frame */
{
    p = clampi(p, 0, 135 * 256);
    uint32_t oct = (uint32_t)p / 3072u, r = (uint32_t)p - oct * 3072u, i = r >> 2, f = r & 3u;
    uint32_t a = exp2_q30[i], ratio = a + (((exp2_q30[i + 1u] - a) * f) >> 2);
    return (uint32_t)(((uint64_t)INC_NOTE0 * ratio) >> 30) << oct;
}
static uint32_t ratio_q16(int32_t st)           /* semitones (Q8, -60 .. +37) -> 2^(st/12), Q16 */
{
    st = clampi(st, -60 * 256, 37 * 256) + 60 * 256;   /* (1/32 .. a little over 8 times: the top with its flutter) */
    uint32_t oct = (uint32_t)st / 3072u, r = (uint32_t)st - oct * 3072u;
    uint32_t q = exp2_q30[r >> 2] >> 14;        /* 1.0 .. 2.0, Q16 */
    return oct >= 5u ? q << (oct - 5u) : q >> (5u - oct);
}

static inline uint8_t ulaw_enc(int32_t x)       /* Q15 -> a mu-law code (G.711) */
{
    uint32_t sign = 0;
    if (x < 0) { x = -x; sign = 0x80u; }
    if (x > 32635) x = 32635;
    x += 0x84;
    uint32_t e = ulaw_exp[((uint32_t)x >> 7) & 0xFFu];
    uint32_t man = ((uint32_t)x >> (e + 3u)) & 15u;
    return (uint8_t)~(sign | e << 4 | man);
}
#define ULAW_ZERO 0xFFu

/* ============================================================================ the main loop's settings (published) */
enum { LT_SCAN, LT_ANGLE, LT_FOCUS, LT_ZOOM, LT_VIBRATO, LFO_TARGETS };
static const char *const lfo_target_names[LFO_TARGETS] = {"SCAN", "ANGLE", "FOCUS", "ZOOM", "VIBRATO"};
enum { LS_SINE, LS_TRIANGLE, LS_SQUARE, LS_RANDOM, LFO_SHAPES };
static const char *const lfo_shape_names[LFO_SHAPES] = {"SINE", "TRIANGLE", "SQUARE", "RANDOM"};

static volatile int32_t stereo_now;             /* WIDTH: the right ear reads its own line */
static volatile int32_t sub_q15;                /* SUB: the sine an octave below */
static volatile uint32_t after_now = 60000;     /* AFTERIMAGE (after_k) */
static volatile int32_t glide_now = 32768;      /* GLIDE (glide_k) */
static volatile int32_t atk_step = 400, dec_fall = 16700000, sus_q15 = 26000, rel_fall = 16740000;   /* ENV */
static volatile uint32_t lfo_inc, lfo_on_now;
static volatile int32_t lfo_depth_q15, lfo_target, lfo_shape;
static volatile int32_t rev_size_q15 = 26000, rev_mix_q15 = 14000;
static volatile int32_t echo_len = 22050, echo_fb_q15, echo_mix_q15;
static volatile uint32_t fx_bpm = 90;

/* for the screen and the eyes */
static volatile int32_t out_lev_pub, lim_pub = Q15;
static volatile uint32_t lfo_ph_pub;
static volatile int32_t lfo_now_pub;            /* the LFO now, its DEPTH in it (Q15) */
static volatile uint32_t voices_pub;            /* the voices sounding */

/* the tables: where the sound is going (the main loop writes these), where it is, and the same as the voices read it */
static int16_t tab_to[2][TSETS][TL] POOL;
static int32_t tab_cur[2][TSETS][TL] POOL;      /* (x 256: slow afterimages move by less than one) */
static int16_t tab[2][TSETS][TL + 1u] POOL;

/* the notes the ARP and the sequence play, for MIDI out (the interrupt cannot send: the main loop does) */
#define NPLAYED 64u
static uint8_t played_q[NPLAYED][2];
static volatile uint32_t played_w, played_r;
static void played_put(uint32_t on, int32_t pitch)
{
    if (played_w - played_r >= NPLAYED) return;
    played_q[played_w % NPLAYED][0] = (uint8_t)on;
    played_q[played_w % NPLAYED][1] = (uint8_t)clampi((pitch + 128) >> 8, 0, 127);
    played_w++;
}

/* ======================================================================================= the notes (queue) */
enum { EV_OFF, EV_ON, EV_ALL_OFF };
typedef struct { uint8_t type, pad; uint16_t id; int16_t pitch; int16_t vel; } nev_t;   /* pitch Q8 */
#define NQ 64u
static nev_t nq[NQ];
static volatile uint32_t nq_w, nq_r;
static void ev_send(uint8_t type, uint16_t id, int32_t pitch)   /* (the main loop) */
{
    if (nq_w - nq_r >= NQ) return;
    nev_t e = {type, 0, id, (int16_t)pitch, 0};
    nq[nq_w % NQ] = e;
    nq_w++;
}

/* ============================================================================================== the voices */
typedef struct {
    uint32_t ph, sph;                           /* the cycle's phase, SUB's */
    int32_t pitch, to;                          /* now and where GLIDE takes it (Q16 semitones) */
    int32_t env, amp;                           /* Q15; amp: as last block left it */
    uint32_t age;
    uint16_t id;
    uint8_t gate, stage;                        /* stage: 0 release (and silent: as zeroed), 1 attack, 2 decay/sustain */
} voice_t;
static voice_t vo[NV];
static uint32_t v_clock;
static int32_t v_last;                          /* the last note's pitch: GLIDE starts there */

static void voice_on(uint16_t id, int32_t pitch)
{
    uint32_t best = 0, best_score = 0;
    for (uint32_t i = 0; i < NV; i++) {         /* the same note again, else a silent voice, else the quietest oldest */
        voice_t *v = &vo[i];
        if (v->id == id && (v->gate || v->env)) { best = i; break; }
        uint32_t score = v->gate ? 65536u - (uint32_t)(v->env >> 1) + (v_clock - v->age) / 64u
                                 : 0x40000000u - (uint32_t)v->env;
        if (score > best_score) { best_score = score; best = i; }
    }
    voice_t *v = &vo[best];
    if (!v->env) v->ph = v->sph = 0;
    v->id = id;
    v->to = clampi(pitch, 12 * 256, 120 * 256) << 8;
    v->pitch = v_last && glide_now < 32768 ? v_last : v->to;
    v_last = v->to;
    v->gate = 1;
    v->stage = 1;
    v->age = v_clock++;
}
static void voice_off(uint16_t id)
{
    for (uint32_t i = 0; i < NV; i++) if (vo[i].id == id && vo[i].gate) { vo[i].gate = 0; vo[i].stage = 0; }
}
static void voice_all_off(void) { for (uint32_t i = 0; i < NV; i++) { vo[i].gate = 0; vo[i].stage = 0; } }

/* ---- the ARP (in the ISR: on the clock's ticks while it runs, else on its own grid at the tempo) */
enum { AP_UP, AP_DOWN, AP_UPDOWN, AP_RANDOM, AP_ORDER, ARP_PATTERNS };
static const char *const arp_pattern_names[ARP_PATTERNS] = {"UP", "DOWN", "UP DOWN", "RANDOM", "AS PLAYED"};
static const uint8_t arp_div[] = {24, 16, 12, 8, 6, 4, 3};      /* ticks of 24 a quarter */
static const char *const arp_rate_names[] = {"1/4", "1/4 T", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"};
#define ARP_RATES (sizeof arp_div)
#define HELD_MAX 24u
static struct { int16_t pitch[HELD_MAX]; uint8_t n; } held_pub;   /* the notes the ARP plays (the main loop) */
static volatile uint32_t held_seq;
static volatile uint32_t arp_on, arp_pattern, arp_rate = 4, arp_octaves = 1, arp_gate_q8 = 128;
static uint32_t arp_pos, arp_rnd = 0x2545F491u, arp_grid, arp_last_clk = ~0u, arp_gate_left;
static uint8_t arp_note_on;
static uint16_t arp_sounding;
static int32_t arp_pitch;
static volatile uint32_t arp_fires;             /* notes since the keys went down: TRAVEL */
static volatile int32_t arp_step_pub = -1;
#define ARP_ID 0x8000u

static void arp_quiet(void)
{
    if (!arp_note_on) return;
    voice_off(arp_sounding);
    played_put(0, arp_pitch);
    arp_note_on = 0;
}
static void arp_fire(void)
{
    uint8_t n = held_pub.n;
    arp_quiet();
    if (!n) return;
    uint8_t idx[HELD_MAX];                      /* the held notes, low to high (or as played) */
    for (uint8_t i = 0; i < n; i++) idx[i] = i;
    if (arp_pattern != AP_ORDER)
        for (uint8_t i = 1; i < n; i++) { uint8_t t = idx[i]; int8_t j = (int8_t)i - 1;
            while (j >= 0 && held_pub.pitch[idx[j]] > held_pub.pitch[t]) { idx[j + 1] = idx[j]; j--; } idx[j + 1] = t; }
    uint32_t oct = arp_octaves ? arp_octaves : 1u, len = n * oct, i;
    switch (arp_pattern) {
    case AP_DOWN: i = len - 1u - arp_pos % len; break;
    case AP_UPDOWN: { uint32_t per = len > 1u ? 2u * len - 2u : 1u, p = arp_pos % per; i = p < len ? p : per - p; break; }
    case AP_RANDOM: i = rnd_next(&arp_rnd) % len; break;
    default: i = arp_pos % len; break;
    }
    arp_pos++;
    uint8_t k = idx[i % n];
    int32_t pitch = held_pub.pitch[k] + (int32_t)(i / n) * 3072;
    arp_sounding = (uint16_t)(ARP_ID | (arp_pos & 0xFFu));
    voice_on(arp_sounding, pitch);
    played_put(1, pitch);
    arp_pitch = pitch;
    arp_fires++;
    arp_note_on = 1;
    arp_step_pub = (int32_t)i;
}

static void arp_block(uint32_t n)
{
    uint32_t bpm = fx_bpm ? fx_bpm : 120u;
    uint32_t step_frames = 110250u * arp_div[arp_rate % ARP_RATES] / bpm;   /* 44100 x 60 / 24 / bpm x ticks */
    uint8_t tick = 0;
    if (clk_run) {
        uint32_t t = clk_tick / arp_div[arp_rate % ARP_RATES];
        if (t != arp_last_clk) { arp_last_clk = t; tick = 1; arp_grid = 0; } else arp_grid += n;
    } else {
        arp_last_clk = ~0u;
        arp_grid += n;
        if (arp_grid >= step_frames) { arp_grid -= step_frames; if (arp_grid >= step_frames) arp_grid = 0; tick = 1; }
    }
    static uint8_t had_notes;
    uint8_t notes = held_pub.n != 0 && arp_on;
    if (notes && !had_notes) { arp_pos = 0; arp_fires = 0; arp_fire(); arp_gate_left = step_frames * arp_gate_q8 >> 8; tick = 0; }
    if (!notes && had_notes) { arp_quiet(); arp_step_pub = -1; arp_fires = 0; }
    had_notes = notes;
    if (notes && tick) { arp_fire(); arp_gate_left = step_frames * arp_gate_q8 >> 8; }
    if (arp_note_on) { if (arp_gate_left > n) arp_gate_left -= n; else arp_quiet(); }
}

/* ============================================================================================== the LFO */
static uint32_t lfo_ph, lfo_rnd = 0x1234567u;
static int32_t lfo_hold, lfo_prev_half;
static int32_t lfo_value(uint32_t ph)           /* -32767 .. 32767 */
{
    switch (lfo_shape) {
    case LS_TRIANGLE: { int32_t t = (int32_t)(ph >> 16); return t < 32768 ? t * 2 - 32767 : (65535 - t) * 2 - 32767; }
    case LS_SQUARE: return ph < 0x80000000u ? 32767 : -32767;
    case LS_RANDOM:
        if ((int32_t)(ph >> 31) != lfo_prev_half) { lfo_prev_half = (int32_t)(ph >> 31); lfo_hold = (int32_t)rnd_next(&lfo_rnd) - 32768; }
        return lfo_hold;
    default: return sinq(ph);
    }
}

/* ========================================================================================= the sequence
 * What the main loop reads off the sequence eye's picture, with the notes you recorded, a step at a time. It writes the
 * buffer that is not playing, then swaps them. */
#define STEPS_MAX 32u
#define STEP_NOTES 12u                          /* eight of the picture's, four of yours */
typedef struct { int16_t pitch; uint8_t len, rec; } snote_t;   /* len in steps; rec: 1..4, one of yours */
typedef struct { uint8_t n, scan; snote_t note[STEP_NOTES]; } sstep_t;   /* scan: where SCAN was as you recorded, 255: not */
static sstep_t seq_buf[2][STEPS_MAX] POOL;
static volatile uint32_t seq_side;
static volatile uint32_t seq_steps = 16, seq_rate = 4, seq_gate_q8 = 160, seq_swing_q8;
static volatile uint8_t rec_skip[STEPS_MAX][4];  /* just played by hand and recorded a little ahead: not again this time */
static volatile int32_t seq_step_pub = -1;      /* the step sounding (-1: stopped) */
static volatile uint32_t seq_frac_q8;           /* how far into it we are */
static volatile int32_t seq_scan_pub = -1;      /* the recorded SCAN of the last step that had one */
#define SEQ_ID 0x4000u
#define SEQ_LIVE 24u
static struct { uint32_t left; uint16_t id; int16_t pitch; } seq_live[SEQ_LIVE];
static uint32_t seq_last = ~0u, seq_wait, seq_in, seq_ids;
static int32_t seq_due = -1;

static uint32_t seq_step_frames(void) { uint32_t bpm = fx_bpm ? fx_bpm : 120u; return 110250u * arp_div[seq_rate % ARP_RATES] / bpm; }

static void seq_quiet(uint32_t i)
{
    voice_off(seq_live[i].id);
    played_put(0, seq_live[i].pitch);
    seq_live[i].left = 0;
}
static void seq_fire(uint32_t s, uint32_t frames)
{
    const sstep_t *p = &seq_buf[seq_side & 1u][s % STEPS_MAX];
    if (p->scan != 255u) seq_scan_pub = p->scan;
    for (uint32_t k = 0; k < p->n && k < STEP_NOTES; k++) {
        const snote_t *q = &p->note[k];
        if (q->rec && rec_skip[s % STEPS_MAX][q->rec - 1u]) { rec_skip[s % STEPS_MAX][q->rec - 1u] = 0; continue; }
        uint32_t slot = SEQ_LIVE, len = q->len ? q->len : 1u;
        for (uint32_t i = 0; i < SEQ_LIVE; i++) {   /* the same note still held: it ends here */
            if (seq_live[i].left && seq_live[i].pitch == q->pitch) seq_quiet(i);
            if (!seq_live[i].left && slot == SEQ_LIVE) slot = i;
        }
        if (slot == SEQ_LIVE) continue;
        seq_live[slot].id = (uint16_t)(SEQ_ID | (seq_ids++ & 0x3FFFu));
        seq_live[slot].pitch = q->pitch;
        seq_live[slot].left = frames * (len - 1u) + (frames * seq_gate_q8 >> 8) + 1u;
        voice_on(seq_live[slot].id, q->pitch);
        played_put(1, q->pitch);
    }
}
static void seq_block(uint32_t n)
{
    for (uint32_t i = 0; i < SEQ_LIVE; i++) {
        if (!seq_live[i].left) continue;
        if (seq_live[i].left > n && clk_run) seq_live[i].left -= n; else seq_quiet(i);
    }
    if (!clk_run) { seq_last = ~0u; seq_step_pub = -1; seq_scan_pub = -1; seq_due = -1; return; }
    uint32_t frames = seq_step_frames(), t = clk_tick / arp_div[seq_rate % ARP_RATES], N = seq_steps ? seq_steps : 16u;
    if (t != seq_last) {
        seq_last = t;
        seq_in = 0;
        seq_due = (int32_t)(t % N);
        seq_wait = t & 1u ? frames * seq_swing_q8 >> 8 : 0u;   /* SWING: every other step a little late */
    } else seq_in += n;
    if (seq_due >= 0) {
        if (seq_wait > n) seq_wait -= n;
        else { seq_step_pub = seq_due; seq_fire((uint32_t)seq_due, frames); seq_due = -1; }
    }
    uint32_t f = (seq_in << 8) / (frames ? frames : 1u);
    seq_frac_q8 = f > 255u ? 255u : f;
}

/* ============================================================================================== the space */
#define RV_C 4u
#define RV_A 4u
static const uint16_t rv_comb_len[RV_C] = {3203, 3407, 2957, 3613};
static const uint16_t rv_ap_len[RV_A] = {556, 441, 579, 337};
static int16_t rv_comb[RV_C][4096] POOL;
static int16_t rv_ap[RV_A][1024] POOL;
static uint32_t rv_w;
static int32_t rv_lp[RV_C];
static uint8_t echo_buf[ECHO_N] POOL;
static uint32_t echo_w;
static int32_t echo_lp;

static inline int32_t allpass(uint32_t i, int32_t x)
{
    uint32_t L = rv_ap_len[i];
    int32_t d = rv_ap[i][(rv_w - L) & 1023u];
    int32_t v = x + (d >> 1);
    rv_ap[i][rv_w & 1023u] = (int16_t)clampi(v, -32767, 32767);
    return d - (v >> 1);
}

/* ================================================================================================ the block */
#define MIX_Q15 6600                            /* the voices' sum */
#define LIM_T 12500                             /* the limiter's threshold */
#define KNEE 13500                              /* clean below; above it a soft shoulder up to 16000 */
static int32_t out_dc[2], lim_env, lim_g = Q15;

static void retina_init(void)                   /* (the main loop, at power-on, before the sound starts) */
{
    for (uint32_t i = 0; i < NV; i++) { vo[i].stage = 0; vo[i].gate = 0; vo[i].env = 0; vo[i].id = 0xFFFFu; }
    for (uint32_t i = 0; i < ECHO_N; i++) echo_buf[i] = ULAW_ZERO;   /* (mu-law's silence is 0xFF, not 0) */
    for (uint32_t e = 0; e < 2u; e++)
        for (uint32_t m = 0; m < TSETS; m++)
            for (uint32_t i = 0; i <= TL; i++) { if (i < TL) tab_to[e][m][i] = 0, tab_cur[e][m][i] = 0; tab[e][m][i] = 0; }
}

/* AFTERIMAGE: one of the ten tables a block, so each moves every 160 frames */
static void tables_follow(void)
{
    static uint32_t which;
    uint32_t e = which / TSETS, m = which % TSETS;
    which = which + 1u < 2u * TSETS ? which + 1u : 0u;
    int32_t k = (int32_t)after_now;
    int32_t *cur = tab_cur[e][m];
    int16_t *o = tab[e][m];
    const int16_t *to = tab_to[e][m];
    for (uint32_t i = 0; i < TL; i++) {
        cur[i] += (int32_t)(((int64_t)(to[i] * 256 - cur[i]) * k) >> 20);
        o[i] = (int16_t)(cur[i] >> 8);
    }
    o[TL] = o[0];
}

static void retina_block(int32_t *out, uint32_t frames)
{
    /* ---- the events from the main loop */
    while (nq_r != nq_w) {
        nev_t e = nq[nq_r % NQ];
        nq_r++;
        switch (e.type) {
        case EV_ON: voice_on(e.id, e.pitch); break;
        case EV_OFF: voice_off(e.id); break;
        default: voice_all_off(); break;
        }
    }

    for (uint32_t b = 0; b < frames; b += SUB) {
        uint32_t n = frames - b < SUB ? frames - b : SUB;
        arp_block(n);
        seq_block(n);
        tables_follow();

        /* ---- the LFO */
        lfo_ph += lfo_inc * n;
        lfo_ph_pub = lfo_ph;
        int32_t lfo = lfo_on_now ? mul15(lfo_value(lfo_ph), lfo_depth_q15) : 0;
        lfo_now_pub = lfo;
        int32_t vib = lfo_target == LT_VIBRATO ? lfo * 2 : 0;   /* (Q16: a semitone either way) */

        /* ---- the voices: their envelopes and their numbers for this block */
        int32_t a0[NV], astep[NV], gk = glide_now, sl = sub_q15;
        uint32_t inc[NV], live[NV], nl = 0;
        uint8_t ms[NV];
        uint32_t sounding = 0;
        for (uint32_t i = 0; i < NV; i++) {
            voice_t *v = &vo[i];
            if (v->stage == 1) {
                v->env += atk_step;
                if (v->env >= Q15) { v->env = Q15; v->stage = 2; }
            } else if (v->stage == 2) {
                if (v->env > sus_q15) v->env = sus_q15 + (int32_t)(((int64_t)(v->env - sus_q15) * (dec_fall >> 9)) >> 15);
                else v->env = sus_q15;
            } else {
                v->env = (int32_t)(((int64_t)v->env * (rel_fall >> 9)) >> 15);
                if (v->env < 16) v->env = 0;
            }
            a0[i] = v->amp;
            astep[i] = (v->env - v->amp) / (int32_t)SUB;
            v->amp = v->env;
            if (!v->env && !a0[i]) continue;
            sounding++;
            if (gk >= 32768) v->pitch = v->to;
            else {
                int32_t d = v->to - v->pitch;
                v->pitch += (int32_t)(((int64_t)d * gk) >> 15);
                if (d < 400 && d > -400) v->pitch = v->to;
            }
            uint32_t ic = pitch_inc((v->pitch + vib + 128) >> 8), m = 0;
            while (m + 1u < TSETS && ic > 30870077u << m) m++;   /* (0.46 of the sample rate over 64, 32, ... harmonics) */
            inc[i] = ic;
            ms[i] = (uint8_t)m;
            live[nl++] = i;
        }
        voices_pub = sounding;

        int32_t rsize = rev_size_q15, rmix = rev_mix_q15;
        int32_t rfb = 23500 + (int32_t)(((int64_t)rsize * 8600) >> 15);
        int32_t rdamp = 7000 + (int32_t)(((int64_t)(Q15 - rsize) * 12000) >> 15);
        uint32_t rlen[RV_C];
        for (uint32_t c = 0; c < RV_C; c++) rlen[c] = 900u + (uint32_t)(((uint64_t)(rv_comb_len[c] - 900u) * (uint32_t)rsize) >> 15);
        uint32_t elen = (uint32_t)clampi(echo_len, 64, (int32_t)ECHO_N - 4);
        int32_t efb = echo_fb_q15, emix = echo_mix_q15;

        /* ---- the voices, one after the other over the block */
        int32_t suml[SUB], sumr[SUB];
        for (uint32_t s = 0; s < SUB; s++) suml[s] = sumr[s] = 0;
        uint32_t st = stereo_now != 0;
        for (uint32_t q = 0; q < nl; q++) {
            uint32_t i = live[q], ph = vo[i].ph, sp = vo[i].sph, ic = inc[i];
            const int16_t *tl = tab[0][ms[i]], *tr = tab[1][ms[i]];
            int32_t a = a0[i], as = astep[i];
            for (uint32_t s = 0; s < n; s++) {
                uint32_t x = ph >> 23;
                int32_t f = (int32_t)(ph >> 8 & 0x7FFFu);
                int32_t y = tl[x] + (((tl[x + 1u] - tl[x]) * f) >> 15);
                int32_t l = (y * a) >> 13, r = l;
                if (st) { y = tr[x] + (((tr[x + 1u] - tr[x]) * f) >> 15); r = (y * a) >> 13; }
                if (sl) {
                    int32_t z = (((sine1k[sp >> 22] * sl) >> 15) * a) >> 15;
                    l += z; r += z;
                    sp += ic >> 1;
                }
                suml[s] += l; sumr[s] += r;
                ph += ic;
                a += as;
            }
            vo[i].ph = ph;
            vo[i].sph = sp;
        }

        for (uint32_t s = 0; s < n; s++) {
            int32_t dl = mul15(suml[s], MIX_Q15), dr = mul15(sumr[s], MIX_Q15), mono = (dl + dr) >> 1;
            /* the reverb */
            int32_t rin = mono >> 2, racc = 0;
            for (uint32_t c = 0; c < RV_C; c++) {
                int32_t d = rv_comb[c][(rv_w - rlen[c]) & 4095u];
                rv_lp[c] += (int32_t)(((int64_t)(d - rv_lp[c]) * (Q15 - rdamp)) >> 15);
                rv_comb[c][rv_w & 4095u] = (int16_t)clampi(rin + mul15(rv_lp[c], rfb), -32767, 32767);
                racc += d;
            }
            racc >>= 1;
            int32_t rl = allpass(1, allpass(0, racc)), rr = allpass(3, allpass(2, racc));
            rv_w++;
            /* the echo */
            int32_t e = ulaw_dec[echo_buf[(echo_w - elen) & (ECHO_N - 1u)]] * 2;
            echo_lp += (e - echo_lp) >> 1;
            e = echo_lp;
            echo_buf[echo_w & (ECHO_N - 1u)] = ulaw_enc(softq(mono + mul15(e, efb)) >> 1);
            echo_w++;
            int32_t o[2], wet_e = mul15(e, emix), pk = 0;
            o[0] = dl + mul15(rl, rmix) * 2 + wet_e;
            o[1] = dr + mul15(rr, rmix) * 2 + wet_e;
            for (uint32_t c = 0; c < 2u; c++) {
                o[c] = mul15(o[c], 26000);
                out_dc[c] += o[c] - (out_dc[c] >> 9);
                o[c] -= out_dc[c] >> 9;
                int32_t a = o[c] < 0 ? -o[c] : o[c];
                if (a > pk) pk = a;
            }
            /* the limiter: the peak at once, the gain down in a third of a millisecond and back up slowly */
            if (pk > lim_env) lim_env = pk; else lim_env -= lim_env >> 13;
            int32_t gt = lim_env > LIM_T ? (int32_t)((uint32_t)LIM_T * 32768u / (uint32_t)lim_env) : Q15;
            lim_g += gt < lim_g ? (gt - lim_g) >> 4 : (gt - lim_g) >> 11;
            for (uint32_t c = 0; c < 2u; c++) {
                int32_t v = mul15(o[c], lim_g), a = v < 0 ? -v : v;
                if (a > KNEE) {
                    int32_t ee = clampi(a - KNEE, 0, 16383);
                    a = KNEE + mul15(softq(ee << 3), 16000 - KNEE);
                    v = v < 0 ? -a : a;
                }
                out[2u * (b + s) + c] += v;
            }
        }
        static uint32_t win;
        win += n;
        if (win >= 2048u) { win = 0; out_lev_pub = lim_env; lim_pub = lim_g; }
    }
}
