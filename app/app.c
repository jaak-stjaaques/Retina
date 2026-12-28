/* SPDX-License-Identifier: GPL-3.0-only
 * SYMPATHY's signal-strength test: is the radio's signal steady enough to be a control?
 * Both FM-1s send a small message 20 times a second straight to each other (fm1-base's MODE JANK: no router, no
 * pairing). Each one shows how strongly it hears the other (dBm: -30 is very near, -80 is far), smoothed, and what
 * the other one says it hears.
 *   PLAY   measure this spot for 5 seconds (four spots are kept on the screen): its average and how much it wandered
 *   REC    clear the four spots
 *   SEL    a sound on / off: two tones, in tune when near, beating apart when far
 * Part of the unity build, after the platform: gfx.c is in scope. */
#include "fastmath.h"

#define SY_GROUP 9                               /* fm1-base's group (channel 11): not the first, which jams use */
#define SY_PORT 29071u
#define SY_MCAST 0xEFFF5359u                     /* 239.255.83.89 */
#define SEND_MS 50u
#define LOST_MS 2000u
#define NEAR_DB (-30)
#define FAR_DB (-85)
#define NSPOT 4
#define SPOT_MS 5000u
#define HIST 220

static struct {
    uint32_t btn, t_send, t_draw, t_heard, t_rate, n_rate, rate, seen, peer;
    int32_t med[5], nmed;                        /* the last five readings: their middle one drops the odd wild one */
    int32_t sm;                                  /* smoothed, dBm x 256 */
    int32_t theirs;                              /* what the other hears, dBm (0 not told yet) */
    uint8_t heard, sound;
    int8_t hist[HIST];                           /* the graph, 10 a second; 0 nothing heard */
    uint32_t hpos;
    int16_t avg[NSPOT], lo[NSPOT], hi[NSPOT];
    uint8_t nspot, meas;
    uint32_t t_meas, mn;
    int32_t msum, mlo, mhi;
} sy;

/* ---- the sound: the main loop sets how far apart the tones are */
static volatile float snd_beat;                  /* Hz */
static volatile uint32_t snd_on;
static float snd_a, snd_b, snd_lv;
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    float g = (float)master_q12 / 4096.0f * 8300000.0f * 0.16f, want = snd_on ? 1.0f : 0.0f;
    float ia = 220.0f / 44100.0f, ib = (220.0f + snd_beat) / 44100.0f;
    uint32_t i;
    for (i = 0; i < n; i++) {
        snd_lv += (want - snd_lv) * 0.0005f;
        snd_a += ia;
        if (snd_a >= 1.0f)
            snd_a -= 1.0f;
        snd_b += ib;
        if (snd_b >= 1.0f)
            snd_b -= 1.0f;
        lr[2 * i] = lr[2 * i + 1] =
            (int32_t)((fm_sinf(snd_a * 6.2831853f) + fm_sinf(snd_b * 6.2831853f)) * snd_lv * g);
    }
}
void app_panic(void) { snd_on = 0; sy.sound = 0; }
void app_init(void) {}
void app_say(const char *a, const char *b) { (void)a, (void)b; }

/* ---- the radio */
static int32_t sm_db(void) { return (sy.sm - 128) / 256; }

static void reading(int32_t db)
{
    int32_t s[5], i, j, t;
    if (!sy.heard) {                             /* found (again): start from here */
        sy.nmed = 0;
        sy.sm = db * 256;
        sy.heard = 1;
    }
    for (i = 4; i > 0; i--)
        sy.med[i] = sy.med[i - 1];
    sy.med[0] = db;
    if (sy.nmed < 5)
        sy.nmed++;
    for (i = 0; i < sy.nmed; i++) {
        t = sy.med[i];
        for (j = i; j > 0 && s[j - 1] > t; j--)
            s[j] = s[j - 1];
        s[j] = t;
    }
    sy.sm += (s[sy.nmed / 2] * 256 - sy.sm) / 8;  /* about half a second */
    if (sy.meas) {
        int32_t v = sm_db();
        sy.msum += db;
        sy.mn++;
        if (v < sy.mlo)
            sy.mlo = v;
        if (v > sy.mhi)
            sy.mhi = v;
    }
}

static void on_msg(void *ctx, uint32_t ip, uint16_t port, const uint8_t *p, uint32_t n, int64_t at)
{
    (void)ctx, (void)ip, (void)port, (void)at;
    if (n >= 5u && p[0] == 'S' && p[1] == 'Y' && p[2] == 'M' && p[3] == 1u)
        sy.theirs = (int8_t)p[4];
}

static void radio(void)
{
    uint32_t v[4], now = plat_ms(), best = 0, age = LOST_MS;
    int i, up = plat_wifi_jank() >= 0;
    if (up)
        for (i = 1; plat_wifi_jank_stat(i, v); i++)   /* the unit heard last (there should be only one) */
            if (v[3] < age) {
                age = v[3];
                best = (uint32_t)i;
            }
    if (best && plat_wifi_jank_stat((int)best, v)) {
        if (v[0] != sy.peer) {
            sy.peer = v[0];
            sy.seen = v[1] - 1u;
            sy.heard = 0;
        }
        if (v[1] != sy.seen) {
            sy.n_rate += v[1] - sy.seen;
            sy.seen = v[1];
            sy.t_heard = now;
            if (v[2])
                reading(-(int32_t)v[2]);
        }
    }
    if (sy.heard && now - sy.t_heard > LOST_MS) {
        sy.heard = 0;
        sy.theirs = 0;
    }
    if (now - sy.t_rate >= 1000u) {
        sy.t_rate = now;
        sy.rate = sy.n_rate;
        sy.n_rate = 0;
    }
    if (up && now - sy.t_send >= SEND_MS) {
        uint8_t m[5] = {'S', 'Y', 'M', 1u, 0};
        sy.t_send = now;
        m[4] = (uint8_t)(int8_t)(sy.heard ? sm_db() : 0);
        plat_net_udp_send(SY_PORT, SY_MCAST, SY_PORT, m, sizeof m);
    }
    if (sy.meas && now - sy.t_meas >= SPOT_MS) {
        if (sy.mn >= 5u) {
            sy.avg[sy.nspot] = (int16_t)(sy.msum / (int32_t)sy.mn);
            sy.lo[sy.nspot] = (int16_t)sy.mlo;
            sy.hi[sy.nspot] = (int16_t)sy.mhi;
            sy.nspot++;
        }
        sy.meas = 0;
    }
}

/* ---- the screen */
static char *num(char *b, int32_t v)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    if (v < 0)
        *b++ = '-';
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    while (n)
        *b++ = t[--n];
    *b = 0;
    return b;
}
static int32_t span(int32_t db, int32_t w)       /* 0 far .. w near */
{
    int32_t x = (db - FAR_DB) * w / (NEAR_DB - FAR_DB);
    return x < 0 ? 0 : x > w ? w : x;
}

static void draw(void)
{
    char t[24];
    int32_t i, x, st = plat_wifi_jank();
    cv_begin(240, 120, C_BLACK);
    cv_text(10, 8, &FONT_XS, "SIGNAL TEST", C_GRAY);
    cv_text(130, 8, &FONT_XS, st == -2 ? "NO RADIO" : st < 0 ? "STARTING" : sy.heard ? "FOUND" : "SEARCHING",
            sy.heard ? C_HI : C_WHITE);
    if (sy.heard)
        num(t, sm_db());
    else
        t[0] = '-', t[1] = '-', t[2] = 0;
    cv_text(10, 30, &FONT_L, t, sy.heard ? C_WHITE : C_DIM);
    cv_text(130, 32, &FONT_XS, "IT HEARS", C_GRAY);
    if (sy.heard && sy.theirs)
        num(t, sy.theirs);
    else
        t[0] = '-', t[1] = '-', t[2] = 0;
    cv_text(204, 32, &FONT_XS, t, C_HI);
    cv_text(130, 50, &FONT_XS, "PER SEC", C_GRAY);
    num(t, (int32_t)sy.rate);
    cv_text(204, 50, &FONT_XS, t, C_HI);
    cv_text(10, 82, &FONT_XS, "FAR", C_GRAY);
    cv_text(196, 82, &FONT_XS, "NEAR", C_GRAY);
    cv_rect(10, 106, 220, 1, C_LINE);
    if (sy.heard) {
        x = 10 + span(sm_db(), 208);
        cv_rect(x, 100, 12, 12, C_HI);
    }
    cv_blit(0, 0);
    cv_begin(240, 120, C_BLACK);
    for (i = 0; i < HIST; i++) {                 /* the last 22 seconds */
        int32_t h = sy.hist[(sy.hpos + (uint32_t)i) % HIST];
        if (h)
            cv_rect(10 + i, 42 - span(h, 40), 1, 2, C_AMB);
    }
    cv_rect(10, 46, 220, 1, C_LINE);
    for (i = 0; i < NSPOT; i++) {
        x = 10 + i * 56;
        num(t, i + 1);
        cv_text(x, 54, &FONT_XS, t, C_GRAY);
        if (i < sy.nspot) {
            char *e;
            num(t, sy.avg[i]);
            cv_text(x + 14, 54, &FONT_XS, t, C_WHITE);
            e = num(t, sy.hi[i] - sy.lo[i]);
            (void)e;
            cv_text(x + 14, 70, &FONT_XS, t, C_AMB);
        } else if (i == sy.nspot && sy.meas) {
            num(t, (int32_t)((SPOT_MS - (plat_ms() - sy.t_meas)) / 1000u) + 1);
            cv_text(x + 14, 54, &FONT_XS, t, C_HI);
        }
    }
    cv_text(10, 98, &FONT_XS, "PLAY SPOT   REC CLEAR   SEL SOUND", C_DIM);
    cv_blit(0, 120);
}

static void input(void)
{
    uint32_t btn = plat_buttons(), down = btn & ~sy.btn;
    sy.btn = btn;
    if ((down >> B_PLAY & 1u) && !sy.meas && sy.heard && sy.nspot < NSPOT) {
        sy.meas = 1;
        sy.t_meas = plat_ms();
        sy.mn = 0;
        sy.msum = 0;
        sy.mlo = 127;
        sy.mhi = -127;
    }
    if (down >> B_REC & 1u)
        sy.nspot = sy.meas = 0;
    if (down >> B_SEL & 1u)
        sy.sound ^= 1u;
    snd_on = sy.sound;
    snd_beat = sy.heard ? (float)(256 * NEAR_DB - sy.sm) / 256.0f * 0.12f : 7.0f;   /* 0 near .. 6.6 Hz far */
    if (snd_beat < 0.0f)
        snd_beat = 0.0f;
    plat_leds(btn | (sy.meas ? 1u << B_PLAY : 0u) | (sy.sound ? 1u << B_SEL : 0u), 0);
}
void app_input_only(void) { input(); }

void app_ui_init(void)
{
    plat_wifi_set_group(SY_GROUP);
    plat_wifi_mode(WIFI_MODE_JANK);
    plat_net_udp_open(SY_PORT, on_msg, 0);
    plat_net_join(SY_MCAST);
    lcd_fill(0, 0, 240, 240, C_BLACK);
}
void app_frame(void)
{
    radio();
    input();
    if (plat_ms() - sy.t_draw >= 100u) {
        sy.t_draw = plat_ms();
        sy.hist[sy.hpos] = (int8_t)(sy.heard ? sm_db() : 0);
        sy.hpos = (sy.hpos + 1u) % HIST;
        draw();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "heard"))
        *got = sy.heard;
    else if (!strcmp(what, "signal"))
        *got = sm_db();
    else if (!strcmp(what, "spots"))
        *got = sy.nspot;
    else if (!strcmp(what, "spot1"))
        *got = sy.avg[0];
    else
        return 0;
    return 1;
}
#endif
