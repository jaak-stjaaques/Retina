/* SPDX-License-Identifier: GPL-3.0-only */
/* RETINA's eye, the receiving end: the phone's pictures over USB-MIDI SysEx (docs/index.html sends them).
 *
 * Everything is F0 7D 'R' 'T' command ... F7 (7D = non-commercial), every byte 7 bits:
 *   phone -> FM-1
 *     1 HELLO                              -> the FM-1 answers with its state
 *     2 PART   part(0..29) 120 values      one part of a field
 *     3 END    field(0..3) number(0..127)  the field is complete -> the FM-1 answers with its state and the number
 *     4 BYE                                the page is closing
 *   FM-1 -> phone
 *     'S' number eyes page mode scan angle zoom steps step missed, then for the SEQ page two bytes a step: its notes
 *
 * A picture is 160 x 80 points of brightness (0..127) and 40 x 20 pairs of Cb, Cr (64 = none). It travels as four
 * fields: field f holds every second point of every second line, from (f & 1, f >> 1): 80 x 40 of brightness, then
 * 20 x 10 pairs of colour, 3600 values, 30 parts. One field is about 40 ms on the wire, so the eye follows a moving
 * picture at once and is sharp again a moment after it stands still (eye.h puts the fields together).
 *
 * This runs in the USB interrupt, a byte at a time: two buffers, one filling while the main loop reads the other. */
#pragma once
#include <stdint.h>

#define FIELD_PARTS 30u
#define PART_BYTES 120u
#define FIELD_BYTES (FIELD_PARTS * PART_BYTES)

#ifdef DINGHY_HOST
#define EYE_POOL
#else
#define EYE_POOL __attribute__((section(".pool")))
#endif

static uint8_t rx_buf[2][FIELD_BYTES] EYE_POOL;
static volatile uint8_t rx_full[2], rx_field[2], rx_num[2];
static volatile uint32_t rx_hello, rx_bye, rx_missed, rx_any;   /* counters: the main loop compares them */
static uint32_t rx_side, rx_got, rx_pos, rx_cmd, rx_part;
static uint8_t rx_arg[2];

static uint32_t eye_rx(uint32_t b)              /* 1: the byte was ours */
{
    static const uint8_t HDR[4] = {0xF0, 0x7D, 'R', 'T'};
    if (b == 0xF0u) { rx_pos = 1; return 0; }
    if (!rx_pos) return 0;
    if (rx_pos < 4u) {                          /* (until the header is whole the others may read along) */
        if (b != HDR[rx_pos]) { rx_pos = 0; return 0; }
        rx_pos++;
        return 0;
    }
    if (b == 0xF7u) {
        uint32_t n = rx_pos - 5u;               /* the bytes after the command */
        rx_pos = 0;
        rx_any++;
        switch (rx_cmd) {
        case 1: rx_hello++; break;
        case 2: if (n == PART_BYTES + 1u && rx_part < FIELD_PARTS) rx_got |= 1u << rx_part; break;
        case 3:
            if (n == 2u && rx_got == (1u << FIELD_PARTS) - 1u && !rx_full[rx_side]) {
                rx_field[rx_side] = rx_arg[0] & 3u;
                rx_num[rx_side] = rx_arg[1];
                rx_full[rx_side] = 1;
                rx_side ^= 1u;
            } else rx_missed++;
            rx_got = 0;
            break;
        case 4: rx_bye++; break;
        default: break;
        }
        return 1;
    }
    if (b & 0x80u) { rx_pos = 0; return 1; }
    if (rx_pos == 4u) { rx_cmd = b; rx_part = FIELD_PARTS; }
    else {
        uint32_t i = rx_pos - 5u;
        if (rx_cmd == 2u) {
            if (i == 0) rx_part = rx_full[rx_side] ? FIELD_PARTS : b;   /* (no room: the field is missed) */
            else if (i <= PART_BYTES && rx_part < FIELD_PARTS) rx_buf[rx_side][rx_part * PART_BYTES + i - 1u] = (uint8_t)b;
        } else if (i < 2u) rx_arg[i] = (uint8_t)b;
    }
    if (rx_pos < 1000u) rx_pos++;
    return 1;
}
