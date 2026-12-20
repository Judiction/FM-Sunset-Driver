/* FM1 Sunset Driver - the browser simulator's side of the firmware: the same core, compiled to WebAssembly.
 * The page (shell.html) calls these exports: it feeds the virtual FM-1's knobs, keys and buttons in, shows g_fb
 * on a 240 x 240 canvas, and plays what wasm_audio renders through an AudioWorklet. */
#include "sd_core.h"
#include "sd_gfx.h"
#include "sd_audio.h"

#define EXPORT __attribute__((visibility("default")))
#define IMPORT(name) __attribute__((import_module("env"), import_name(name)))

/* the compiler may call these for struct copies and clears */
void *memset(void *d, int c, size_t n)
{
    uint8_t *p = (uint8_t *)d;
    while (n--)
        *p++ = (uint8_t)c;
    return d;
}
void *memcpy(void *d, const void *s, size_t n)
{
    uint8_t *p = (uint8_t *)d;
    const uint8_t *q = (const uint8_t *)s;
    while (n--)
        *p++ = *q++;
    return d;
}
void *memmove(void *d, const void *s, size_t n)
{
    uint8_t *p = (uint8_t *)d;
    const uint8_t *q = (const uint8_t *)s;
    if (p < q)
        while (n--)
            *p++ = *q++;
    else
        while (n--)
            p[n] = q[n];
    return d;
}

/* storage lives in the browser's localStorage */
IMPORT("js_store_load") int js_store_load(int slot, void *buf, uint32_t n);
IMPORT("js_store_save") int js_store_save(int slot, const void *buf, uint32_t n);
int sd_store_load(int slot, void *buf, uint32_t n) { return js_store_load(slot, buf, n); }
int sd_store_save(int slot, const void *buf, uint32_t n) { return js_store_save(slot, buf, n); }

static float audio_buf[2 * 4096];
static sd_input_t in;

EXPORT void wasm_init(void) { sd_init(); }
EXPORT float *wasm_audio(uint32_t n)
{
    if (n > 4096u)
        n = 4096u;
    sd_render(audio_buf, n);
    return audio_buf;
}
EXPORT void wasm_input(uint32_t buttons, uint32_t keys)
{
    in.buttons = buttons;
    in.keys = keys;
}
EXPORT void wasm_enc(int i, int d)
{
    if (i >= 0 && i < SDE_N)
        in.enc[i] += d;
}
EXPORT uint16_t *wasm_frame(float dt, uint32_t latency)
{
    int i;
    sd_frame(&in, dt, latency);
    for (i = 0; i < SDE_N; i++)
        in.enc[i] = 0;
    return g_fb;
}
EXPORT uint32_t wasm_lights(int which)
{
    uint32_t b, k, bd, kd;
    sd_lights(&b, &k, &bd, &kd);
    return which == 0 ? b : which == 1 ? k : which == 2 ? bd : kd;
}
/* for the page's readout */
EXPORT int wasm_param(int el, int i) { return g_scene.v[el][i]; }
EXPORT float wasm_hour(void) { return g_ui.hour; }
EXPORT int wasm_mood(void) { return g_pub.mood; }
EXPORT int wasm_mode(void) { return g_pub.mode; }
EXPORT int wasm_tonic(void) { return g_pub.tonic; }
EXPORT float wasm_drive(void) { return g_pub.drive; }
