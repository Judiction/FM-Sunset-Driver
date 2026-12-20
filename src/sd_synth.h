/* FM1 Sunset Driver - the synthesiser: voices, drums, textures and effects. The engine (sd_audio.c) decides what
 * plays; this file only makes sound. */
#pragma once
#include "sd_base.h"

/* control values, recomputed by the engine every SD_CTL samples (smoothed there) */
typedef struct {
    /* lead (the car) */
    int lead_color;
    float lead_cut, lead_res, lead_level, lead_echo, lead_vib, lead_glide, lead_pan, lead_env;
    /* bass (the road surface) */
    int bass_surface;
    float bass_cut, bass_level;
    /* pads (mountains) */
    float pad_level, pad_cut, pad_att, pad_rel, pad_shimmer, pad_width;
    /* bells (flowers, lamps, stars, birds, rain) */
    float bell_level, bell_echo, bell_ring, bell_trem;
    /* drums (fence) */
    int kit;
    float punch, snap, drum_level, hat_tone, hat_level;
    /* textures */
    float rain, wind, engine, engine_note, engine_rpm, traffic_level;
    /* effects */
    float dly_time, dly_fb, dly_tone;    /* seconds */
    float rev_size, rev_damp, rev_mix;
    float cho_rate, cho_depth;
    float pha_rate, pha_depth, pha_fb;
    float pump, tape, width, master_cut, master_gain;
    float night;                         /* 0..1: softer drums, more space */
} sd_ctl_t;

#define SD_CTL 32                        /* samples per control update */

enum { PING_GLASS, PING_MARIMBA, PING_MUSICBOX, PING_KALIMBA, PING_CHIME, PING_PLUCK, PING_STAR, PING_BIRD, PING_DROP,
       PING_SWELL, PING_N };

void synth_init(void);
void synth_panic(void);
void synth_render(float *lr, uint32_t n, const sd_ctl_t *c);
/* the FM-1's second core, if the platform sets these (else all on one core): run hands it the job (1) or not (0);
 * wait returns 0 once it is done, else it was dropped and the caller does it */
extern int (*sd_par_run)(void (*job)(void));
extern int (*sd_par_wait)(void);

/* lead: voice 0 is the generated melody, 1..3 the player's keys */
#define SD_LEADS 4
void synth_lead_on(int v, float note, float vel, int glide);
void synth_lead_off(int v);
int synth_lead_active(int v);

void synth_bass_on(float note, float vel, float gate_s);
void synth_pad_chord(const float *notes, int n);    /* MIDI notes; voices that stay keep sounding */
void synth_pad_table(const float *tbl256);           /* a new wavetable (the mountains' ridge), faded in */
int synth_pad_table_busy(void);
void synth_ping(int type, float note, float vel, float pan, float delay_s, float rev, float dly);
void synth_ping_bend(int type, float note, float vel, float pan, float attack_s, float bend_at_s, float bend_semi);
void synth_kick(float vel);
void synth_snare(float vel, int clap);
void synth_hat(float vel, int open);
void synth_perc(float vel);
void synth_whoosh(float pre_s, float post_s, float pan_from, float pan_to, float vel);
void synth_thunder(float vel, float delay_s);
float synth_duck(void);                  /* the pump's envelope now, 0..1 (for the screen) */

/* the load governor (the FM-1: the audio interrupt's share of the CPU): 0 everything .. 4 the least. Each level sheds
 * what is heard least: bell and pad voices first, then (2) the tape and the chorus, then (3) the phaser. The reverb stays */
#define SD_QMAX 4
void synth_quality(int q);
