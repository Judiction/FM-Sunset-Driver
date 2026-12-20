/* FM1 Sunset Driver - what a platform (the FM-1, the browser simulator, the test harness) calls, and what it must
 * provide. Everything else is portable C with no library at all. */
#pragma once
#include "sd_base.h"

/* buttons, in the FM-1's order (fm1-base's B_*) */
enum { SDB_FX, SDB_SEL, SDB_ENV, SDB_LFO, SDB_EDIT, SDB_GLO, SDB_HOME, SDB_SAVE, SDB_ARP, SDB_SEQ, SDB_PLAY, SDB_REC,
       SDB_OCTDN, SDB_OCTUP, SDB_N };
/* encoders (fm1-base's EN_*) */
enum { SDE_SELECT, SDE_ALGO, SDE_PRESET, SDE_K1, SDE_K2, SDE_K3, SDE_K4, SDE_N };
#define SD_NKEYS 27                      /* F3 .. G5 */
#define SD_VERSION "V0.2"                /* on the start screen */

typedef struct {
    uint32_t buttons;                    /* held: bit SDB_* */
    uint32_t keys;                       /* held: bit k = key k (0 = F3) */
    int32_t enc[SDE_N];                  /* detents turned since the last frame (+ clockwise) */
    int32_t cpu;                         /* the audio's share of the CPU, percent + 1 (0: not known, as on a computer) */
    uint32_t xruns;                      /* audio blocks missed so far (the FM-1) */
    int32_t cores;                       /* the cores rendering the sound: 2 with the second core (the FM-1), 0 not known */
} sd_input_t;

void sd_init(void);
/* once a frame: read the input, run the interface, draw the screen into g_fb (sd_gfx.h). latency: samples between
 * what sd_render has made and what is being heard now (the screen shows what is heard) */
void sd_frame(const sd_input_t *in, float dt, uint32_t latency);
/* the sound: n stereo frames, interleaved float, -1..1 */
void sd_render(float *lr, uint32_t n);

/* lights: bit SDB_* / bit key; *_dim: the ones to show half lit */
void sd_lights(uint32_t *buttons, uint32_t *keys, uint32_t *buttons_dim, uint32_t *keys_dim);

/* the platform's storage: slot 0 is the autosave, 1..8 the saved routes. 1 = done */
int sd_store_load(int slot, void *buf, uint32_t n);
int sd_store_save(int slot, const void *buf, uint32_t n);
