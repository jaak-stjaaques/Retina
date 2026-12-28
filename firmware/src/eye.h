/* SPDX-License-Identifier: GPL-3.0-only */
/* RETINA's two eyes: from a picture to a sound, and from a picture to a sequence. All of it runs in the main loop.
 *
 *   A PICTURE     160 x 80 points of brightness, 40 x 20 of colour (eye_link.h). Each eye keeps its own: open, it takes
 *                 every field the phone sends; shut, it keeps what it has
 *   THE LINE      SCAN moves it across the picture, ANGLE turns it, ZOOM makes it short. What lies under it is the sound:
 *     WAVE        the brightness along the line is one cycle of the wave
 *     SPECTRUM    the brightness along the line is how loud each harmonic is, the lowest first
 *     DRAWN       curves drawn with a pen: each is one cycle, SCAN goes from one to the next
 *                 then CONTRAST, and FOCUS: a soft picture loses its high harmonics. Each ear can read a line of its own
 *   THE GRID      the whole picture, left to right in time, a row a note of the scale, higher is higher. What stands out
 *                 (darker than round it, or colourful; at night what is lit) sounds: DENSITY says how much must stand out,
 *                 NOTES how many a step may have: the strongest */
#include "retina_pictures.h"

#define EW 160
#define EH 80
#define CW 40
#define CH 20
#define HW 80                                   /* the sequence works on a picture half as large */
#define HH 40
typedef struct { uint8_t y[EH][EW]; uint8_t c[CH][CW][2]; } __attribute__((aligned(4))) eye_t;
enum { E_SOUND, E_SEQ };
static eye_t eye[2] POOL;
static uint8_t eye_open[2];
static uint8_t eye_new[2] = {1, 1};             /* the picture changed: read it again */
static uint32_t eye_count[2];                   /* pictures taken in, for the screen */

/* ---------------------------------------------------------------------------------- packing (USER slots, flash) */
static void unpack7(const uint8_t *p, uint8_t *o, uint32_t n)   /* seven bytes -> eight 7-bit values */
{
    uint32_t acc = 0, bits = 0;
    for (uint32_t i = 0; i < n; i++) {
        while (bits < 7u) { acc |= (uint32_t)*p++ << bits; bits += 8u; }
        o[i] = acc & 127u;
        acc >>= 7; bits -= 7u;
    }
}
static void pack7(const uint8_t *v, uint8_t *o, uint32_t n)
{
    uint32_t acc = 0, bits = 0;
    for (uint32_t i = 0; i < n; i++) {
        acc |= (uint32_t)(v[i] & 127u) << bits; bits += 7u;
        while (bits >= 8u) { *o++ = (uint8_t)acc; acc >>= 8; bits -= 8u; }
    }
    if (bits) *o = (uint8_t)acc;
}
/* a colour value (0..127, 64 = none) <-> four bits, finer where there is little colour */
static const uint8_t col_lev[8] = {0, 2, 5, 10, 17, 27, 41, 60};
static uint8_t col4(uint8_t c)
{
    int32_t d = (int32_t)c - 64, a = d < 0 ? -d : d;
    uint8_t k = 0;
    while (k < 7u && a * 2 > col_lev[k] + col_lev[k + 1u]) k++;
    return (uint8_t)(d < 0 ? 8u | k : k);
}
static uint8_t col7(uint8_t q) { return (uint8_t)(q & 8u ? 64 - col_lev[q & 7u] : 64 + col_lev[q & 7u]); }

static void picture_builtin(uint32_t e, uint32_t i)
{
    const uint8_t *p = picture_data[i % PICTURES];
    unpack7(p, &eye[e].y[0][0], EW * EH);
    unpack7(p + EW * EH * 7 / 8, &eye[e].c[0][0][0], CW * CH * 2);
    eye_new[e] = 1;
    eye_count[e]++;
}

/* ---------------------------------------------------------------------------------- the phone's fields
 * Where the picture stands still the four fields make it whole; where a point moved since its last field, its three
 * neighbours (from older fields) are out of date and take its value, so an edge on the move is coarse for a moment, never a
 * comb. The phone's picture is put together here whether an eye is open or not; an open eye takes a copy. */
#define MOVED 9
static eye_t live POOL, live_raw POOL;          /* the picture, and its points just as they came */
static uint32_t live_fields;

static void eye_copy(uint32_t e)
{
    const uint32_t *a = (const uint32_t *)&live;
    uint32_t *b = (uint32_t *)&eye[e];
    for (uint32_t i = 0; i < sizeof live / 4u; i++) b[i] = a[i];
    eye_new[e] = 1;
    eye_count[e]++;
}
static void live_take_field(const uint8_t *b, uint32_t field)
{
    uint32_t kx = field & 1u, ky = field >> 1 & 1u;
    for (uint32_t y = 0; y < EH; y += 2u) {
        uint8_t *r0 = live.y[y], *r1 = live.y[y + 1u], *r = ky ? r1 : r0, *was = live_raw.y[y + ky];
        for (uint32_t x = 0; x < EW; x += 2u) {
            uint8_t v = *b++;
            int32_t d = (int32_t)v - was[x + kx];
            was[x + kx] = v;
            if (d > MOVED || d < -MOVED || !live_fields) r0[x] = r0[x + 1u] = r1[x] = r1[x + 1u] = v;
            else r[x + kx] = v;
        }
    }
    for (uint32_t y = 0; y < CH; y += 2u)
        for (uint32_t x = 0; x < CW; x += 2u, b += 2) {
            uint8_t *w = live_raw.c[y + ky][x + kx], *p = live.c[y + ky][x + kx];
            int32_t d0 = (int32_t)b[0] - w[0], d1 = (int32_t)b[1] - w[1];
            w[0] = b[0]; w[1] = b[1];
            if (d0 > 6 || d0 < -6 || d1 > 6 || d1 < -6 || !live_fields)
                for (uint32_t k = 0; k < 4u; k++) { uint8_t *q = live.c[y + (k >> 1)][x + (k & 1u)]; q[0] = b[0]; q[1] = b[1]; }
            else { p[0] = b[0]; p[1] = b[1]; }
        }
    live_fields++;
}

/* ---------------------------------------------------------------------------------- what the picture is made of */
static uint32_t eye_isqrt(uint32_t v)
{
    uint32_t r = 0, b = 1u << 30;
    while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; }
    return r;
}

/* the picture's own colour: its strongest hue, as a light tint (r, g, b 0..255). A grey picture: a warm white */
static int32_t tint_a, tint_b;                  /* Cb, Cr, x 16 */
static void eye_tint(const eye_t *p)
{
    int32_t A = 0, B = 0, W = 1;
    for (uint32_t y = 0; y < CH; y++)
        for (uint32_t x = 0; x < CW; x++) {
            int32_t a = (int32_t)p->c[y][x][0] - 64, b = (int32_t)p->c[y][x][1] - 64, w = a * a + b * b;
            A += a * w >> 4; B += b * w >> 4; W += w >> 4;
        }
    A = A / W; B = B / W;
    int32_t m = (int32_t)eye_isqrt((uint32_t)((A * A + B * B) * 256));   /* x 16 */
    if (W < 1200 || m < 80) { tint_a = -40; tint_b = 24; return; }
    tint_a = A * 16 * 25 * 16 / m;
    tint_b = B * 16 * 25 * 16 / m;
}
static uint16_t yuv565(int32_t y, int32_t a, int32_t b)   /* y 0..255; a, b: Cb, Cr / 2, x 16 */
{
    int32_t r = y + (b * 45 >> 8), g = y - (a * 11 >> 8) - (b * 23 >> 8), l = y + (a * 57 >> 8);
    r = clampi(r, 0, 255); g = clampi(g, 0, 255); l = clampi(l, 0, 255);
    return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | l >> 3);
}

/* what stands out: 1 where a point is darker than what is round it (r points each way) by th (Q8), or, in a dark
 * picture, brighter; or where sat says so. src: 7-bit brightness, w x h (w <= 160) */
static void ink_map(const uint8_t *src, uint32_t w, uint32_t h, int32_t r, int32_t th, const uint8_t *sat, int32_t sat_th, uint8_t *o)
{
    static uint16_t col[EW];
    uint32_t total = 0;
    for (uint32_t i = 0; i < w * h; i++) total += src[i];
    uint32_t dark = total / (w * h) < 38u;
    for (uint32_t x = 0; x < w; x++) { col[x] = 0; for (int32_t y = 0; y < r; y++) col[x] = (uint16_t)(col[x] + src[(uint32_t)y * w + x]); }
    for (int32_t y = 0; y < (int32_t)h; y++) {
        if (y + r < (int32_t)h) for (uint32_t x = 0; x < w; x++) col[x] = (uint16_t)(col[x] + src[(uint32_t)(y + r) * w + x]);
        if (y - r - 1 >= 0) for (uint32_t x = 0; x < w; x++) col[x] = (uint16_t)(col[x] - src[(uint32_t)(y - r - 1) * w + x]);
        int32_t rows = (y + r < (int32_t)h ? y + r : (int32_t)h - 1) - (y > r ? y - r : 0) + 1;
        int32_t sum = 0, cols = 0;
        for (int32_t x = 0; x < r; x++) { sum += col[x]; cols++; }
        for (int32_t x = 0; x < (int32_t)w; x++) {
            if (x + r < (int32_t)w) { sum += col[x + r]; cols++; }
            if (x - r - 1 >= 0) { sum -= col[x - r - 1]; cols--; }
            uint32_t i = (uint32_t)y * w + (uint32_t)x;
            int32_t v = src[i] * rows * cols;   /* (against the sum, not the mean: no division) */
            int32_t lim = (int32_t)(((int64_t)sum * th) >> 8);
            uint8_t k = dark ? v > sum + lim + 6 * rows * cols : v < sum - lim;
            o[i] = (uint8_t)(k || (sat && sat[i] > sat_th));
        }
    }
}

/* ---------------------------------------------------------------------------------- the sound eye */
enum { M_WAVE, M_SPECTRUM, M_DRAWN, MODES };
static const char *const mode_names[MODES] = {"WAVE", "SPECTRUM", "DRAWN"};
#define NH 64u                                  /* harmonics */

typedef struct {                                /* how the sound eye looks (all of it already moved by the LFO ...) */
    uint8_t mode;
    int32_t scan[2];                            /* each ear's line, 0..32767 across the picture */
    uint32_t angle;                             /* a phase: 2^32 a turn */
    int32_t lean;                               /* the same for DRAWN: -32767..32767 */
    int32_t zoom;                               /* the part of the line it reads: Q15 */
    int32_t focus;                              /* 0..100 x 256 */
    int32_t contrast;                           /* 0..100 */
} look_t;

typedef struct { int32_t x0, y0, x1, y1; } line_t;   /* its ends, Q8 points */
static void line_ends(int32_t scan, uint32_t angle, int32_t zoom, line_t *l)
{
    int32_t c = cosq(angle), s = sinq(angle), ac = c < 0 ? -c : c, as = s < 0 ? -s : s;
    int32_t ext = (EW * as + EH * ac) >> 7;     /* how wide the picture is across the line (Q8) */
    int32_t o = (int32_t)(((int64_t)(scan - 16384) * ext * 60) >> 21);   /* (0.94 of it) */
    int32_t L = 0x7FFFFFF;
    if (ac > 256) L = (int32_t)(((uint32_t)(EW / 2) << 23) / (uint32_t)ac);
    if (as > 256) { int32_t k = (int32_t)(((uint32_t)(EH / 2) << 23) / (uint32_t)as); if (k < L) L = k; }
    L = mul15(L, zoom);
    int32_t x = (EW / 2 << 8) - mul15(o, s), y = (EH / 2 << 8) + mul15(o, c);
    l->x0 = x - mul15(L, c); l->y0 = y - mul15(L, s);
    l->x1 = x + mul15(L, c); l->y1 = y + mul15(L, s);
}
static int32_t eye_at(const eye_t *p, int32_t x, int32_t y)   /* the brightness at a point (Q8), 0..32512 */
{
    x = clampi(x - 128, 0, (EW - 1) * 256 - 1);
    y = clampi(y - 128, 0, (EH - 1) * 256 - 1);
    int32_t f = x & 255, g = y & 255;
    const uint8_t *a = &p->y[y >> 8][x >> 8], *b = a + EW;
    int32_t u = a[0] * (256 - f) + a[1] * f, v = b[0] * (256 - f) + b[1] * f;
    return (u * (256 - g) + v * g) >> 8;
}
static void line_read(const eye_t *p, const line_t *l, int32_t *o, uint32_t n)
{
    int32_t dx = (l->x1 - l->x0) * 256 / (int32_t)n, dy = (l->y1 - l->y0) * 256 / (int32_t)n;
    int32_t x = l->x0 * 256 + dx / 2, y = l->y0 * 256 + dy / 2;
    for (uint32_t i = 0; i < n; i++, x += dx, y += dy) o[i] = eye_at(p, x >> 8, y >> 8);
}

/* DRAWN: the pen lines. Each column's runs of ink, followed left and right from a few starting columns */
#define TRACES 8u
#define COL_RUNS 6u
typedef struct { uint8_t lo, hi; int16_t mean; int16_t y[EW]; } trace_t;   /* y, mean: Q4 lines */
static trace_t trace[TRACES] POOL;
static uint32_t traces;
static uint8_t ink[EH * EW] POOL;
static uint8_t runs[EW][COL_RUNS][2] POOL, run_n[EW];

static int32_t run_gap(const uint8_t *a, const uint8_t *b)   /* how far apart two runs are (Q4 lines), and a little for the middles */
{
    int32_t g = 0;
    if (a[0] > b[1]) g = a[0] - b[1]; else if (b[0] > a[1]) g = b[0] - a[1];
    int32_t m = (a[0] + a[1]) - (b[0] + b[1]);
    return g * 16 + (m < 0 ? -m : m) / 6;
}
static void find_traces(const eye_t *p)
{
    static const uint8_t from[5] = {80, 53, 107, 37, 123};
    static uint8_t owner[EW][COL_RUNS];
    ink_map(&p->y[0][0], EW, EH, 13, 62, 0, 0, ink);
    for (uint32_t x = 0; x < EW; x++) {
        int32_t s = -1;
        run_n[x] = 0;
        for (uint32_t y = 0; y <= EH; y++) {
            uint32_t k = y < EH && ink[y * EW + x];
            if (k && s < 0) s = (int32_t)y;
            if (!k && s >= 0) {
                if (run_n[x] < COL_RUNS) { runs[x][run_n[x]][0] = (uint8_t)s; runs[x][run_n[x]][1] = (uint8_t)(y - 1u); owner[x][run_n[x]] = 0; run_n[x]++; }
                s = -1;
            }
        }
    }
    traces = 0;
    for (uint32_t c = 0; c < 5u; c++)
        for (uint32_t q = 0; q < run_n[from[c]] && traces < TRACES; q++) {
            uint32_t x0 = from[c];
            if (owner[x0][q]) continue;
            trace_t *t = &trace[traces];
            for (uint32_t x = 0; x < EW; x++) t->y[x] = -1;
            uint32_t thick = 0, cnt = 0, lo = x0, hi = x0;
            for (int32_t d = -1; d <= 1; d += 2) {
                uint8_t at[2] = {runs[x0][q][0], runs[x0][q][1]};
                int32_t miss = 0;
                for (int32_t x = (int32_t)x0 + (d < 0 ? 0 : 1); x >= 0 && x < EW; x += d) {
                    int32_t best = -1, g = (3 + miss) * 16;
                    for (uint32_t k = 0; k < run_n[x]; k++) { int32_t e = run_gap(at, runs[x][k]); if (e < g) { g = e; best = (int32_t)k; } }
                    if (best < 0) { if (++miss > 4) break; continue; }
                    miss = 0;
                    at[0] = runs[x][best][0]; at[1] = runs[x][best][1];
                    owner[x][best] = (uint8_t)(traces + 1u);
                    t->y[x] = (int16_t)((at[0] + at[1]) * 8);
                    thick += (uint32_t)(at[1] - at[0]) + 1u; cnt++;
                    if (d < 0) lo = (uint32_t)x; else hi = (uint32_t)x;
                }
            }
            if (hi - lo < EW * 2 / 5 || !cnt || thick / cnt > 9u) continue;   /* too short, or an edge and not a pen line */
            int32_t last = t->y[lo], sum = 0;
            for (uint32_t x = lo; x <= hi; x++) { if (t->y[x] < 0) t->y[x] = (int16_t)last; else last = t->y[x]; sum += last; }
            t->lo = (uint8_t)lo; t->hi = (uint8_t)hi; t->mean = (int16_t)(sum / (int32_t)(hi - lo + 1u));
            traces++;
        }
    for (uint32_t i = 1; i < traces; i++)       /* from the top down */
        for (uint32_t j = i; j && trace[j].mean < trace[j - 1u].mean; j--) { trace_t t = trace[j]; trace[j] = trace[j - 1u]; trace[j - 1u] = t; }
}
static void trace_read(const trace_t *t, int32_t zoom, int32_t *o)   /* 256 points of one, its middle taken out, peak 16384 */
{
    int32_t span = mul15((t->hi - t->lo) << 8, zoom), x = ((t->lo + t->hi) << 7) - span / 2, m = 0, pk = 1;
    for (uint32_t i = 0; i < 256u; i++) {
        int32_t p = x + (span * (int32_t)i >> 8), k = p >> 8, k1 = k < t->hi ? k + 1 : k;
        o[i] = -(t->y[k] * 256 + (t->y[k1] - t->y[k]) * (p & 255));
        m += o[i] >> 8;
    }
    for (uint32_t i = 0; i < 256u; i++) { o[i] -= m; int32_t a = o[i] < 0 ? -o[i] : o[i]; if (a > pk) pk = a; }
    int32_t g = (16384 << 12) / (pk < 2048 ? 2048 : pk);
    for (uint32_t i = 0; i < 256u; i++) o[i] = (int32_t)(((int64_t)o[i] * g) >> 12);
}

/* harmonics (re, im: 1 .. 64) and a loudness -> an ear's five tables, FOCUS on the way */
static void tables_make(uint32_t ear, int32_t *re, int32_t *im, int32_t loud, int32_t focus)
{
    static int32_t even[TL / 2u + 1u], odd[TL / 2u + 1u];
    uint32_t fi = (uint32_t)focus >> 8, ff = (uint32_t)focus & 255u, k0 = focus_k[fi > 100u ? 100u : fi], k1 = focus_k[fi >= 100u ? 100u : fi + 1u];
    uint32_t fk = k0 - (uint32_t)(((uint64_t)(k0 - k1) * ff) >> 8);
    int32_t big = 1;
    for (uint32_t k = 1; k <= NH; k++) {
        uint32_t x = (uint32_t)(((uint64_t)(k * k) * fk) >> 16);
        int32_t g = x < 320u ? gauss[x] : 0;
        re[k] = mul15(re[k], g); im[k] = mul15(im[k], g);
        int32_t a = re[k] < 0 ? -re[k] : re[k], b = im[k] < 0 ? -im[k] : im[k];
        if (a > big) big = a;
        if (b > big) big = b;
    }
    uint32_t sh = 0, e = 1;
    while (big >> sh > 65535) sh++;
    int32_t up = (4095 << 12) / (big >> sh);    /* the largest to 4095: the squares fit */
    for (uint32_t k = 1; k <= NH; k++) {
        re[k] = (int32_t)(((int64_t)(re[k] >> sh) * up) >> 12); im[k] = (int32_t)(((int64_t)(im[k] >> sh) * up) >> 12);
        e += (uint32_t)(re[k] * re[k] + im[k] * im[k]) >> 1;
    }
    int32_t rms = (int32_t)eye_isqrt(e), G = 4506 * loud / (rms ? rms : 1);   /* (0.55 of full, Q13, the harmonics together) */
    for (uint32_t i = 0; i <= TL / 2u; i++) even[i] = odd[i] = 0;
    uint32_t k = 1;
    for (uint32_t m = TSETS; m--;) {            /* four harmonics, then four more, then eight ...: each table the last and more */
        for (; k <= NH >> m; k++) {
            int32_t a = (int32_t)(((int64_t)re[k] * G) >> 15), b = (int32_t)(((int64_t)im[k] * G) >> 15);
            if (!a && !b) continue;
            uint32_t p = 0;
            for (uint32_t i = 0; i <= TL / 2u; i++, p += k * 2u) {
                even[i] += a * sine1k[(p + 256u) & 1023u] >> 4;
                odd[i] += b * sine1k[p & 1023u] >> 4;
            }
        }
        int16_t *t = tab_to[ear][m];
        for (uint32_t i = 0; i <= TL / 2u; i++) {
            t[i & (TL - 1u)] = (int16_t)clampi((even[i] + odd[i]) >> 11, -32000, 32000);
            if (i) t[TL - i] = (int16_t)clampi((even[i] - odd[i]) >> 11, -32000, 32000);
        }
    }
}

static int32_t look_sign;                       /* (for the screen: how loud the picture is under the line, 0..Q15) */
static void sound_look(uint32_t ear, const look_t *k)
{
    static int32_t w[256], v[256], re[NH + 1u], im[NH + 1u];
    const eye_t *p = &eye[E_SOUND];
    int32_t loud = Q15;
    if (k->mode == M_SPECTRUM) {
        line_t l;
        line_ends(k->scan[ear], k->angle, k->zoom, &l);
        line_read(p, &l, w, NH);
        int32_t mn = w[0], mx = w[0];
        for (uint32_t i = 0; i < NH; i++) { if (w[i] < mn) mn = w[i]; if (w[i] > mx) mx = w[i]; }
        loud = clampi((mx - mn) * 8, 0, Q15);   /* (an eighth of the whole range: full) */
        for (uint32_t h = 1; h <= NH; h++) {
            int32_t r = (w[h - 1u] - mn) * 32767 / (mx - mn + 650), a = mul15(r, r);
            int32_t c = k->contrast;            /* CONTRAST: only the brightest stay: from the square to the sixth power */
            if (c) { int32_t a3 = mul15(mul15(a, a), a); a += (a3 - a) * c / 100; }
            a = mul15(a, spec_fall[h]);
            uint32_t ph = h * h * 1639807339u;  /* (2.399 radians x k^2: the harmonics' phases spread) */
            re[h] = mul15(a, cosq(ph)); im[h] = mul15(a, sinq(ph));
        }
    } else {
        if (k->mode == M_DRAWN) {
            if (!traces) { loud = 0; for (uint32_t i = 0; i < 256u; i++) w[i] = 0; }
            else {
                int32_t pos = k->scan[ear] * (int32_t)(traces - 1u), i = pos >> 15, f = pos & 32767;
                trace_read(&trace[i], k->zoom, w);
                if (f && (uint32_t)i + 1u < traces) { trace_read(&trace[i + 1], k->zoom, v); for (uint32_t q = 0; q < 256u; q++) w[q] += mul15(v[q] - w[q], f); }
                for (uint32_t q = 0; q < 256u; q++) w[q] += mul15(k->lean, ((int32_t)q - 128) * 160);   /* ANGLE: it leans */
            }
        } else {
            line_t l;
            line_ends(k->scan[ear], k->angle, k->zoom, &l);
            line_read(p, &l, w, 256);
            int32_t tilt = w[255] - w[0], m = 0;   /* the ends joined: no click where the cycle starts again */
            for (uint32_t i = 0; i < 256u; i++) { w[i] -= tilt * ((int32_t)i * 2 - 255) / 510; m += w[i]; }
            m >>= 8;
            uint64_t var = 0;
            for (uint32_t i = 0; i < 256u; i++) { w[i] -= m; var += (uint64_t)((int64_t)w[i] * w[i]); }
            uint32_t dev = eye_isqrt((uint32_t)(var >> 8));
            loud = clampi((int32_t)dev * 20, 0, Q15);   /* (a blank wall is silent) */
        }
        if (k->contrast) {                      /* CONTRAST: the greys go, towards black and white */
            int32_t pk = 1, g = 256 + k->contrast * k->contrast * 7 / 25;
            for (uint32_t i = 0; i < 256u; i++) { int32_t a = w[i] < 0 ? -w[i] : w[i]; if (a > pk) pk = a; }
            int32_t u = (32767 << 10) / pk;
            for (uint32_t i = 0; i < 256u; i++) w[i] = softq((int32_t)(((int64_t)w[i] * u) >> 10) * g >> 8);
        }
        for (uint32_t h = 1; h <= NH; h++) {
            int32_t a = 0, b = 0;
            for (uint32_t i = 0, q = 0; i < 256u; i++, q += h * 4u) {
                a += w[i] * sine1k[(q + 256u) & 1023u] >> 15;
                b += w[i] * sine1k[q & 1023u] >> 15;
            }
            re[h] = a; im[h] = b;               /* (the scale does not matter: tables_make levels it) */
        }
    }
    if (!ear) look_sign = loud;
    tables_make(ear, re, im, loud, k->focus);
}

/* ---------------------------------------------------------------------------------- the sequence eye */
#define ROWS 8u
static uint8_t cells[ROWS][STEPS_MAX];          /* the notes: 1 sounds, 2 tied to the next step */
static uint8_t cell_s[ROWS][STEPS_MAX], cell_t[ROWS][STEPS_MAX];   /* how much stands out there, and across the edge (Q8) */
static uint8_t half_y[HH * HW] POOL, half_s[HH * HW] POOL, half_i[HH * HW] POOL;
static uint32_t cells_ver;

static uint32_t ink_part(int32_t u0, int32_t u1, int32_t v0, int32_t v1)   /* the ink in a box (Q8 points): Q8 */
{
    uint32_t s = 0;
    for (int32_t j = 0; j < 6; j++) {
        uint32_t y = (uint32_t)(v0 + (v1 - v0) * (2 * j + 1) / 12) >> 8;
        for (int32_t i = 0; i < 6; i++) {
            uint32_t x = (uint32_t)(u0 + (u1 - u0) * (2 * i + 1) / 12) >> 8;
            s += half_i[(y < HH ? y : HH - 1u) * HW + (x < HW ? x : HW - 1u)];
        }
    }
    return s * 255u / 36u;
}
static void seq_look(uint32_t steps, uint32_t notes, uint32_t density, uint32_t live)
{
    static uint32_t had_steps;
    static int8_t col[128];                     /* a colour as a USER slot keeps it: the notes are the same when it comes back */
    const eye_t *p = &eye[E_SEQ];
    if (!col[127]) for (uint32_t i = 0; i < 128u; i++) col[i] = (int8_t)((int32_t)col7(col4((uint8_t)i)) - 64);
    for (uint32_t y = 0; y < HH; y++)
        for (uint32_t x = 0; x < HW; x++) {
            const uint8_t *a = &p->y[y * 2u][x * 2u];
            int32_t l = (a[0] + a[1] + a[EW] + a[EW + 1] + 2) >> 2;
            half_y[y * HW + x] = (uint8_t)l;
            const uint8_t *c = p->c[y >> 1][x >> 1];
            int32_t cb = col[c[0] & 127u] * 2, cr = col[c[1] & 127u] * 2;
            int32_t r = l * 2 + (cr * 359 >> 8), g = l * 2 - (cb * 88 >> 8) - (cr * 183 >> 8), b = l * 2 + (cb * 454 >> 8);
            int32_t mx = r > g ? r : g, mn = r < g ? r : g;
            if (b > mx) mx = b;
            if (b < mn) mn = b;
            if (mn < 0) mn = 0;
            half_s[y * HW + x] = (uint8_t)(mx > 40 ? clampi((mx - mn) * 255 / mx, 0, 255) : 0);
        }
    ink_map(half_y, HW, HH, 7, 107 - (int32_t)density * 92 / 100, half_s, 192 - (int32_t)density * 128 / 100, half_i);
    if (steps != had_steps) { had_steps = steps; live = 0; }
    int32_t w = (HW << 8) / (int32_t)steps, h = (HH << 8) / (int32_t)ROWS;
    for (uint32_t r = 0; r < ROWS; r++)
        for (uint32_t s = 0; s < steps; s++) {
            int32_t v = (int32_t)(ROWS - 1u - r) * h, v0 = v + h * 15 / 100, v1 = v + h * 85 / 100, u = (int32_t)s * w;
            uint32_t a = ink_part(u + w * 15 / 100, u + w * 85 / 100, v0, v1);
            uint32_t t = s + 1u < steps ? ink_part(u + w * 85 / 100, u + w * 115 / 100, v0, v1) : 0u;
            cell_s[r][s] = (uint8_t)(live ? cell_s[r][s] + ((int32_t)a - cell_s[r][s]) * 5 / 16 : (int32_t)a);
            cell_t[r][s] = (uint8_t)(live ? cell_t[r][s] + ((int32_t)t - cell_t[r][s]) * 5 / 16 : (int32_t)t);
        }
    for (uint32_t s = 0; s < STEPS_MAX; s++) {
        uint32_t pick = 0;
        for (uint32_t k = 0; k < notes && s < steps; k++) {   /* the strongest first; next door to one already picked counts less */
            int32_t best = -1, bv = -999;
            for (uint32_t r = 0; r < ROWS; r++) {
                int32_t v = cell_s[r][s] + (live && cells[r][s] ? 26 : 0);   /* (one that sounds has a small advantage: no flicker) */
                if ((pick >> r & 1u) || v <= 46) continue;
                if ((r && (pick >> (r - 1u) & 1u)) || (pick >> (r + 1u) & 1u)) v -= 90;
                if (v > bv) { bv = v; best = (int32_t)r; }
            }
            if (best < 0) break;
            pick |= 1u << best;
        }
        for (uint32_t r = 0; r < ROWS; r++) cells[r][s] = (uint8_t)(pick >> r & 1u);
    }
    for (uint32_t r = 0; r < ROWS; r++)
        for (uint32_t s = 0; s + 1u < steps; s++) if (cells[r][s] && cells[r][s + 1u] && cell_t[r][s] > 51u) cells[r][s] = 2;
    cells_ver++;
}
