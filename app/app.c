/* FM1 Sunset Driver - the FM-1 side: fm1-base's app contract around the portable core (src/). Part of fm1-base's
 * unity build (after the platform: lcd_blit, plat_* are in scope); the core's files are compiled at -O2 (fm1.toml o2).
 * Built with build_fm1.bat; run on fm1-base's host simulator by tools/host_test.sh. */
#include "sd_core.h"
#include "sd_gfx.h"
#include "sd_audio.h"
#include "sd_synth.h"

#define SD_NSLOT 9                          /* the autosave and 8 routes, kept as one object in the store */

static float sd_abuf[2 * APP_BLOCK];
static sd_scene_t sd_slots[SD_NSLOT];
static int sd_slots_ok;

/* ---------------------------------------------------------------- store --- */
static void sd_slots_load(void)
{
    if (plat_store_load(OBJ_ROUTES, sd_slots, sizeof sd_slots) != (int)sizeof sd_slots)
        sd_memset(sd_slots, 0, sizeof sd_slots);
    sd_slots_ok = 1;
}
int sd_store_load(int slot, void *buf, uint32_t n)
{
    if (!sd_slots_ok)
        sd_slots_load();
    if (slot < 0 || slot >= SD_NSLOT || n != sizeof(sd_scene_t) || sd_slots[slot].magic != SD_SCENE_MAGIC)
        return 0;
    sd_memcpy(buf, &sd_slots[slot], n);
    return 1;
}
int sd_store_save(int slot, const void *buf, uint32_t n)
{
    if (slot < 0 || slot >= SD_NSLOT || n != sizeof(sd_scene_t))
        return 0;
    sd_memcpy(&sd_slots[slot], buf, n);
    return plat_store_save(OBJ_ROUTES, sd_slots, sizeof sd_slots) == 0;   /* (the flash erase pauses the sound briefly) */
}

/* ---------------------------------------------------------------- sound --- */
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    float g = (float)master_q12 / 4096.0f * 8300000.0f;    /* MASTER, to 24 bits */
    while (n) {
        uint32_t m = n > APP_BLOCK ? APP_BLOCK : n, i;
        sd_render(sd_abuf, m);
        for (i = 0; i < 2u * m; i++)
            lr[i] = (int32_t)(sd_abuf[i] * g);
        lr += 2u * m;
        n -= m;
    }
}

void app_panic(void) { sd_cmd(CMD_PANIC, 0); }

/* -------------------------------------------------------- the second core --- */
/* The pads and the bells of each block run on the chip's second core while this one renders the rest (sd_synth.c
 * job_voices). fm1.toml cpu2_fallback: on a unit whose second core misreads, it is given up and everything runs here,
 * with no restart (sd_par_wait returns -1 for the dropped job, and the engine renders it itself). */
static void (*volatile sd_job_fn)(void);  /* the job, set before it is handed over (plat_cpu2_run publishes it) */
static void sd_job_call(uint32_t arg) { (void)arg, sd_job_fn(); }
static int sd_cpu2_run(void (*job)(void))
{
    if (!plat_cpu2_on())
        return 0;
    sd_job_fn = job;
    return plat_cpu2_run(sd_job_call, 0);
}
static int sd_cpu2_wait(void) { return plat_cpu2_wait(); }

/* ------------------------------------------------------------------- UI --- */
void app_init(void)
{
    plat_usb_audio_full(1);              /* USB-C recording at full level: MASTER sets the speaker and headphones only */
    if (plat_cpu2_set(1) == 0) {         /* the second core: only now, before the audio starts */
        sd_par_run = sd_cpu2_run;
        sd_par_wait = sd_cpu2_wait;
    }
    sd_slots_load();
    sd_init();
}

void app_ui_init(void) { lcd_fill(0, 0, 240, 240, 0); }

/* the panel takes its pixels byte-swapped; every frame redraws the whole screen, so they are swapped in place */
static void sd_swap_rows(uint32_t y0, uint32_t y1)
{
    uint32_t *p = (uint32_t *)(void *)&g_fb[y0 * SD_W], *e = (uint32_t *)(void *)&g_fb[y1 * SD_W];
    for (; p < e; p++) {                 /* two pixels at a time */
        uint32_t v = *p;
        *p = ((v & 0x00FF00FFu) << 8) | ((v >> 8) & 0x00FF00FFu);
    }
}

void app_frame(void)
{
    static uint32_t last;
    uint32_t now = plat_ms(), i, b, k, bd, kd;
    float dt = last ? (float)(now - last) * 0.001f : 1.0f / 60.0f;
    sd_input_t in;
    last = now;
    in.buttons = plat_buttons();
    in.keys = plat_keys();
    for (i = 0; i < SDE_N; i++)
        in.enc[i] = plat_enc((int)i);
    in.cpu = (int32_t)plat_cpu_pct() + 1;   /* (+1: 0 means "not known" to the core; the meter shows it less 1) */
    in.xruns = plat_xruns();
    in.cores = plat_cpu2_on() ? 2 : 1;
    /* the last frame's DMA may still be reading g_fb: wait for it before drawing over it */
    lcd_sync();
    sd_frame(&in, dt, APP_BLOCK);
    /* the top half goes out while the bottom half is swapped */
    sd_swap_rows(0, SD_H / 2u);
    lcd_blit(0, 0, SD_W, SD_H / 2u, g_fb);
    sd_swap_rows(SD_H / 2u, SD_H);
    lcd_blit(0, SD_H / 2u, SD_W, SD_H / 2u, g_fb + SD_W * (SD_H / 2u));
    sd_lights(&b, &k, &bd, &kd);
    plat_lights(b, k, bd, kd, 1);
}

void app_input_only(void) {}
void app_say(const char *a, const char *b) {}
