/* SPDX-License-Identifier: GPL-3.0-only */
/* The phone's pictures over the wire (firmware/src/eye_link.h): whole fields arrive as sent, a lost or cut part never
 * makes half a field, the two buffers take turns, other SysEx is left alone.
 *   eye_link_test            the checks
 *   eye_link_test WIRE PIC   a recording of what docs/index.html sent, and the picture it was showing: the same? */
#define DINGHY_HOST
#include "eye_link.h"
#include <stdio.h>
#include <string.h>
static int bad;
static void ok(int c, const char *what) { printf("%s  %s\n", c ? "ok   " : "FAIL ", what); bad |= !c; }
static uint32_t feed(const uint8_t *p, uint32_t n) { uint32_t i, k = 0; for (i = 0; i < n; i++) k += eye_rx(p[i]); return k; }
static void part(uint32_t i, uint8_t v, uint32_t len)
{
    uint8_t m[140] = {0xF0, 0x7D, 'R', 'T', 2};
    m[5] = (uint8_t)i; memset(m + 6, v, 120); m[6] = (uint8_t)i;
    m[6 + len] = 0xF7;
    feed(m, 7 + len);
}
static void end(uint8_t f, uint8_t n) { uint8_t m[8] = {0xF0, 0x7D, 'R', 'T', 3, f, n, 0xF7}; feed(m, 8); }
static void field(uint8_t f, uint8_t n, uint8_t v) { uint32_t i; for (i = 0; i < 30; i++) part(i, v, 120); end(f, n); }

int main(int argc, char **argv)
{
    uint32_t i;
    if (argc == 3) {
        static uint8_t pic[12800], want[12800];
        FILE *a = fopen(argv[1], "rb"), *b = fopen(argv[2], "rb");
        int c; uint32_t side = 0, fields = 0, d = 0, x, y;
        if (!a || !b || fread(want, 1, sizeof want, b) != sizeof want) return 2;
        while ((c = fgetc(a)) != EOF) {
            eye_rx((uint32_t)c);
            if (!rx_full[side]) continue;
            for (i = 0, y = rx_field[side] >> 1; y < 80; y += 2) for (x = rx_field[side] & 1; x < 160; x += 2) pic[y * 160 + x] = rx_buf[side][i++];
            rx_full[side] = 0; side ^= 1; fields++;
        }
        for (i = 0; i < sizeof pic; i++) { int e = pic[i] - want[i]; d += e > 1 || e < -1; }
        printf("%u fields, %u missed, %u points differ\n", fields, rx_missed, d);
        return fields < 8 || rx_missed || d;
    }
    field(2, 5, 77);
    ok(rx_full[0] && rx_field[0] == 2 && rx_num[0] == 5 && rx_buf[0][0] == 0 && rx_buf[0][121] == 77 && rx_buf[0][29 * 120] == 29, "a field arrives as it was sent");
    field(1, 6, 50);
    ok(rx_full[1] && rx_field[1] == 1 && rx_buf[1][5] == 50 && rx_buf[0][5] == 77, "the next goes to the other buffer");
    field(0, 7, 9);
    ok(rx_missed == 1 && rx_buf[0][5] == 77, "no room: missed, what waits is not touched");
    rx_full[0] = 0;
    field(3, 8, 33);
    ok(rx_full[0] && rx_buf[0][5] == 33, "room again: taken");
    rx_full[0] = rx_full[1] = 0;
    for (i = 0; i < 30; i++) if (i != 11) part(i, 1, 120);
    end(0, 9);
    ok(!rx_full[1] && rx_missed == 2, "a part lost: no field");
    for (i = 0; i < 30; i++) part(i, 1, i == 4 ? 90 : 120);
    end(0, 10);
    ok(!rx_full[1] && rx_missed == 3, "a part cut short: no field");
    field(0, 11, 2);
    ok(rx_full[1], "and the next whole one is taken");
    { static const uint8_t o[] = {0xF0, 0x7D, 'R', 'M', 0, 0xF7, 0xF0, 0x7D, 'F', 'S', 1, 0xF7, 0xF0, 0x22, 0x24, 0x35, 0x7F, 0xF7};
      ok(feed(o, sizeof o) == 0, "the backup's, the mirror's and the updater's SysEx pass by"); }
    { uint8_t h[6] = {0xF0, 0x7D, 'R', 'T', 1, 0xF7}; uint32_t was = rx_hello; feed(h, 6); ok(rx_hello == was + 1, "hello"); }
    return bad;
}
