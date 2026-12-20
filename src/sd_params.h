/* FM1 Sunset Driver - the scene: every element on screen and the parameters that shape its look and its sound.
 * One table describes them all (names, ranges, defaults, how they are shown), so the UI, the saved routes and the
 * "new trip" randomiser are all driven from it. */
#pragma once
#include "sd_base.h"

enum {
    EL_CAR, EL_ROAD, EL_FENCE, EL_FLOWERS, EL_MOUNTAINS, EL_CLOUDS, EL_SKY,
    EL_DRIVE, EL_WEATHER, EL_TRAFFIC, EL_NIGHT, EL_STUDIO, EL_COUNT
};
#define SD_PPE 8                         /* parameters per element (two pages of four) */

/* parameter indices, per element */
enum { CAR_COLOR, CAR_MELODY, CAR_OCTAVE, CAR_GLIDE, CAR_TONE, CAR_ECHO, CAR_VIBRATO, CAR_LEVEL };
enum { ROAD_CURVES, ROAD_BENDS, ROAD_SURFACE, ROAD_RUMBLE, ROAD_STRIPES, ROAD_HATTONE, ROAD_BASSLVL, ROAD_HATLVL };
enum { FEN_KICK, FEN_SNARE, FEN_STYLE, FEN_FILLS, FEN_PUNCH, FEN_SNAP, FEN_SWING, FEN_LEVEL };
enum { FLO_DENSITY, FLO_KIND, FLO_HEIGHT, FLO_SCATTER, FLO_RING, FLO_ECHO, FLO_BREEZE, FLO_LEVEL };
enum { MTN_SHAPE, MTN_HEIGHT, MTN_SNOW, MTN_CHORDS, MTN_SWELL, MTN_HAZE, MTN_LAYERS, MTN_LEVEL };
enum { CLD_COVER, CLD_FLUFF, CLD_DRIFT, CLD_SOFT };
enum { SKY_TIME, SKY_JOURNEY, SKY_MOON, SKY_GLOW };
enum { DRV_SPEED, DRV_KEY, DRV_ENGINE, DRV_WANDER };
enum { WEA_RAIN, WEA_FOG, WEA_WIND, WEA_STORM };
enum { TRF_CARS, TRF_BIRDS, TRF_SONG, TRF_LEVEL };
enum { NGT_LAMPS, NGT_STARS, NGT_TINT, NGT_LEVEL };
enum { STU_DELAY, STU_FEEDBACK, STU_PUMP, STU_TAPE, STU_REVERB, STU_PHASER, STU_WIDTH, STU_SCALE };

/* enum values that the engine tests by name */
enum { COL_RED, COL_ORANGE, COL_YELLOW, COL_GREEN, COL_TEAL, COL_BLUE, COL_PURPLE, COL_WHITE, COL_BLACK, COL_N };
enum { SURF_SMOOTH, SURF_ASPHALT, SURF_GRAVEL, SURF_BRICK };
enum { RUMBLE_OFF, RUMBLE_ROOTS, RUMBLE_PULSE, RUMBLE_OCTAVES, RUMBLE_WALK, RUMBLE_FUNK };
enum { STRIPE_NONE, STRIPE_LONG, STRIPE_DASHED, STRIPE_OFFBEAT, STRIPE_BUSY, STRIPE_SHUFFLE };
enum { KICK_OFF, KICK_FOUR, KICK_HALF, KICK_BROKEN, KICK_DRIFT };
enum { SNARE_OFF, SNARE_BACKBEAT, SNARE_HALFTIME, SNARE_CLAPS, SNARE_BREAK };
enum { STYLE_WOOD, STYLE_STEEL, STYLE_STONE, STYLE_NEON };
enum { KIND_DAISY, KIND_TULIP, KIND_BLUEBELL, KIND_SUNFLOWER, KIND_LAVENDER, KIND_MEADOW };
enum { CHORDS_SLOW, CHORDS_CALM, CHORDS_FLOW, CHORDS_BUSY };
enum { MOON_NEW, MOON_CRESCENT, MOON_HALF, MOON_GIBBOUS, MOON_FULL };
enum { LAMPS_OFF, LAMPS_SPARSE, LAMPS_BAR, LAMPS_HALF, LAMPS_BEAT };
enum { SCALE_AUTO, SCALE_MAJOR, SCALE_DORIAN, SCALE_PHRYGIAN, SCALE_LYDIAN, SCALE_MIXO, SCALE_MINOR };

enum { PT_PCT, PT_ENUM, PT_TIME, PT_BPM, PT_SIGNED };

typedef struct {
    const char *name;                    /* up to 9 characters: it fits a quarter of the overlay */
    uint8_t type, wrap;                  /* PT_*; wrap: turning past an end comes round (colours, keys, the clock) */
    int16_t min, max, def;
    const char *const *labels;           /* PT_ENUM */
} sd_pdef_t;

typedef struct {
    const char *name;                    /* "CAR" */
    const char *what;                    /* what it plays, for the overlay's title */
    uint8_t npar;                        /* 4 or 8 */
    sd_pdef_t p[SD_PPE];
} sd_edef_t;

extern const sd_edef_t SD_ELEMS[EL_COUNT];

#define SD_SCENE_MAGIC 0x56524453u       /* "SDRV" */
#define SD_SCENE_VERSION 1u
typedef struct {
    uint32_t magic;
    uint16_t version, rsv;
    uint32_t seed;                       /* the world's layout: curves, mountains, flowers, clouds */
    int16_t v[EL_COUNT][SD_PPE];
} sd_scene_t;

extern sd_scene_t g_scene;               /* the live scene (the UI writes, the sound and the screen read) */
#define PV(el, i) (g_scene.v[(el)][(i)])
static inline float pf(int el, int i) { return (float)g_scene.v[el][i] * 0.01f; }   /* a PT_PCT as 0..1 */

void sd_scene_defaults(sd_scene_t *s);
int sd_scene_valid(const sd_scene_t *s);
void sd_scene_fix(sd_scene_t *s);        /* clamps every value into its range */
void sd_param_text(int el, int i, int16_t v, char *out);   /* "19:30", "RED", "64", "112 KM/H" */
int sd_param_step(int el, int i, int32_t detents, int fast);   /* 1 = changed */
const char *sd_trip_new(sd_scene_t *s, uint32_t seed);   /* a tasteful random scene; returns its recipe's name */
