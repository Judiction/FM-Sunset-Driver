/* FM1 Sunset Driver - the world, as pure functions of a place on the road and of the scene.
 *
 * The road is the sequencer: one road segment is one 16th note, so the car passes four segments a beat and the
 * speed IS the tempo. What stands on a segment (a fence post, a flower, a lamp, a red rumble block, a lane dash) is a
 * hash of the segment's number and the scene, so the screen draws exactly what the sound will play, and the music
 * you are about to hear is visible coming towards you. */
#pragma once
#include "sd_params.h"

/* ---- the view's geometry (pseudo-3D road, as the arcade racers drew it) ---- */
#define SD_HORIZON 118                   /* the horizon's screen row */
#define SD_FOCAL 120.0f                  /* the projection's focal length, pixels */
#define SD_CAMH 1.0f                     /* the camera's height, world units */
#define SD_SEGLEN 0.42f                  /* one segment (a 16th note), world units */
#define SD_ROADW 1.18f                   /* half the road's width, world units */
#define SD_CARY 225                      /* where the car's wheels touch the road (screen row) */
#define SD_ZCAR (SD_CAMH * SD_FOCAL / (float)(SD_CARY - SD_HORIZON))   /* camera to car, world units */
#define SD_DCAR (SD_ZCAR / SD_SEGLEN)    /* .. in segments */

/* the road's bends: curvature along the road, a smooth noise whose rate and depth the ROAD element sets. The UI
 * keeps freq / off continuous where the car is when BENDS changes, so the road never jumps under the car */
typedef struct {
    float freq, off;                     /* noise argument = position * freq + off */
    float amp;                           /* depth, smoothed (0..1) */
} sd_geo_t;
extern sd_geo_t g_geo;
void sd_geo_update(float road_pos, float dt);    /* UI thread, each frame */
float sd_curve(float u);                 /* curvature at road position u (segments), -1..1 times depth */

/* ---- what stands on road segment s ---- */
uint32_t sd_kick_at(uint32_t s);         /* velocity 0..127 (0: none): a fence post on the left */
uint32_t sd_snare_at(uint32_t s);        /* velocity | 0x100 for a clap: a white marker on the right */
uint32_t sd_ghost_at(uint32_t s);        /* velocity: a small stake (fills, ghost notes) */
uint32_t sd_hat_at(uint32_t s);          /* velocity | 0x80 open: a dash of the centre line */
uint32_t sd_bass_at(uint32_t s);         /* 0 none, else BASS_*: a red block of the rumble strip */
float sd_bass_gate(void);                /* how long the rumble's notes hold, in steps */
enum { BASS_NONE, BASS_ROOT, BASS_FIFTH, BASS_OCT, BASS_THIRD, BASS_APPROACH };
float sd_swing(uint32_t s);              /* where in the segment its notes sound (0 .. 0.33 of a step) */

typedef struct {
    uint8_t kind;                        /* KIND_* (0..4): the bloom and its timbre */
    uint8_t tone;                        /* arpeggio (0..4: chord tones) or scattered (scale degree 0..6) */
    uint8_t scattered;
    float lat;                           /* 0..1: how far from the road it grows (its pitch rises outwards) */
    float vel;
} sd_flower_t;
int sd_flower_at(uint32_t s, int side, sd_flower_t *f);   /* side 0 left, 1 right */
int sd_lamp_at(uint32_t s);              /* a streetlamp on the right */
int sd_oncoming(uint32_t bar, uint32_t *meet, uint32_t *color);   /* a car on the other lane meets us at step meet */

/* ---- the sky's events, on the music's clock (they go on when the car stops) ---- */
typedef struct {
    uint8_t dir, n;                      /* dir 0: left to right; n birds */
    float y;                             /* height in the sky */
} sd_flock_t;
int sd_flock(uint32_t slot, sd_flock_t *f);         /* slot = music step / 32: a flock crossing in those 2 bars */
int sd_chirp(uint32_t slot, uint32_t i);            /* 0..31: a bird sings on that step */
int sd_star_glint(uint32_t step, float night, uint32_t *star);
int sd_lightning(uint32_t bar, uint32_t *step);
#define SD_NSTARS 72

/* ---- time of day: light and mood ---- */
typedef struct {
    float hour;
    float sun_el, moon_el;               /* elevation, -1..1 (0: on the horizon) */
    float sun_x, sun_y, moon_x, moon_y;  /* screen position */
    float day;                           /* 0 night .. 1 full daylight */
    float night;                         /* 0 .. 1 deep night */
    float neon;                          /* 0 .. 1 the sunset's synthwave glow */
    float golden;                        /* 0 .. 1 warm low sun */
} sd_atmos_t;
void sd_atmos(float hour, sd_atmos_t *a);
#define SD_SUNRISE 6.0f
#define SD_SUNSET 19.75f

/* ---- harmony ---- */
enum { MODE_IONIAN, MODE_DORIAN, MODE_PHRYGIAN, MODE_LYDIAN, MODE_MIXO, MODE_AEOLIAN, MODE_N };
extern const int8_t SD_MODE_STEPS[MODE_N][7];
extern const int8_t SD_MODE_FROM_KEY[MODE_N];   /* relative modes: tonic = key + this */
extern const char *const SD_MODE_NAME[MODE_N];
enum { MOOD_NIGHT, MOOD_DAWN, MOOD_MORNING, MOOD_MIDDAY, MOOD_AFTERNOON, MOOD_GOLDEN, MOOD_SUNSET, MOOD_DUSK, MOOD_N };
extern const char *const SD_MOOD_NAME[MOOD_N];
int sd_mood_at(float hour);
void sd_mood_music(int mood, int moon, int scale, uint8_t *mode, uint8_t prog[4]);
/* a scale degree (any integer, octaves wrap) of a mode as semitones above its tonic */
static inline int32_t sd_degree_semi(int mode, int32_t deg)
{
    int32_t o = deg >= 0 ? deg / 7 : -((6 - deg) / 7);
    return SD_MODE_STEPS[mode][deg - o * 7] + 12 * o;
}
