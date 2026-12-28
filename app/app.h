/* SPDX-License-Identifier: GPL-3.0-only
 * SYMPATHY: the signal-strength test (0.0.1). Two FM-1s hear each other by radio and show how strongly. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "SYMPATHY"
#define APP_SPLASH_RGB RGB(150, 225, 255)
#define APP_BLOCK 256u
#define APP_BLE_AT_BOOT 0                        /* no Bluetooth: the radio is for the other FM-1 */

enum { OBJ_PANEL, OBJ_BLE, OBJ_WIFI, OBJ_NOBJ };
#define APP_STORE_MAP {0xDC000u, 0xDE000u, 0xDA000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
