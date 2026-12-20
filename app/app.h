/* FM1 Sunset Driver - the app's half of fm1-base's contract (see vendor/fm1-base/template/app.h).
 * Built with build_fm1.bat (fm1-base tools/build.py in WSL). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "SUNSET DRIVER"
#define APP_SPLASH_RGB RGB(255, 112, 150)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */

/* the store: our routes (the autosave and 8 saved routes, one object), the panel calibration (the platform's), and
 * Bluetooth's (unused, kept where the template has it) */
enum { OBJ_ROUTES, OBJ_PANEL, OBJ_BLE, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
