/* FM1 Sunset Driver - the engine: the clocks, the composer, and what each passing object plays. Runs in the audio
 * callback (the device: its audio interrupt). The UI talks to it through g_ui and a small command queue, and reads
 * what it did from g_pub. */
#pragma once
#include "sd_world.h"

/* what the engine publishes (written by the audio side only) */
typedef struct {
    volatile uint32_t road_step, amb_step;    /* the road's segment under the car; the music's 16th */
    volatile float road_frac, amb_frac;
    volatile float road_rate, amb_rate;       /* steps per second */
    volatile float drive;                     /* 0 stopped .. 1 cruising */
    volatile int mood, mode, tonic, chord_deg;
    volatile uint32_t chord_pcs, scale_pcs;   /* pitch classes, bit 0 = C */
    volatile uint32_t kick_n, snare_n, lead_n, bass_n, chord_n, player_n;
    volatile float lead_note;
    volatile uint32_t flash_n, flash_step;    /* lightning */
    volatile uint32_t frames;
    volatile uint32_t key_lit;                /* the playing keys to light (bit k = upper key k) */
} sd_pub_t;
extern sd_pub_t g_pub;

/* what the UI tells it (written by the UI only) */
typedef struct {
    volatile float hour;                      /* the time of day as shown (smoothed) */
    volatile float sun_shade;                 /* 0..1 a cloud in front of the sun */
    volatile int playing;                     /* PLAY: the car drives */
    volatile int octave;                      /* the playing keys' octave, -2..2 */
    volatile int arp;
    volatile int quality;                     /* the load governor's level, 0 everything .. SD_QMAX */
} sd_uin_t;
extern sd_uin_t g_ui;

enum { CMD_KEY_ON, CMD_KEY_OFF, CMD_PANIC, CMD_NEW_TABLE };
void sd_cmd(int type, int a);

void sd_audio_init(void);
void sd_audio_render(float *lr, uint32_t n);
