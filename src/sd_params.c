/* FM1 Sunset Driver - the scene's parameter table, defaults, display text, editing and the "new trip" recipes. */
#include "sd_params.h"

static const char *const L_COLOR[] = {"RED", "ORANGE", "YELLOW", "GREEN", "TEAL", "BLUE", "PURPLE", "WHITE", "BLACK"};
static const char *const L_SURFACE[] = {"SMOOTH", "ASPHALT", "GRAVEL", "BRICK"};
static const char *const L_RUMBLE[] = {"OFF", "ROOTS", "PULSE", "OCTAVES", "WALK", "FUNK"};
static const char *const L_STRIPES[] = {"NONE", "LONG", "DASHED", "OFFBEAT", "BUSY", "SHUFFLE"};
static const char *const L_KICK[] = {"OFF", "FOUR", "HALF", "BROKEN", "DRIFT"};
static const char *const L_SNARE[] = {"OFF", "BACKBEAT", "HALFTIME", "CLAPS", "BREAK"};
static const char *const L_STYLE[] = {"WOOD", "STEEL", "STONE", "NEON"};
static const char *const L_KIND[] = {"DAISY", "TULIP", "BLUEBELL", "SUNFLOWR", "LAVENDER", "MEADOW"};
static const char *const L_CHORDS[] = {"SLOW", "CALM", "FLOW", "BUSY"};
static const char *const L_LAYERS[] = {"ONE", "TWO", "THREE"};
static const char *const L_JOURNEY[] = {"OFF", "60 MIN", "30 MIN", "10 MIN", "3 MIN"};
static const char *const L_MOON[] = {"NEW", "CRESCENT", "HALF", "GIBBOUS", "FULL"};
static const char *const L_KEY[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const L_LAMPS[] = {"OFF", "SPARSE", "BAR", "HALF", "BEAT"};
static const char *const L_DELAY[] = {"1/8", "1/8 DOT", "1/4", "1/4 DOT"};
static const char *const L_SCALE[] = {"AUTO", "MAJOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYD", "MINOR"};

#define PCT(n, d) {n, PT_PCT, 0, 0, 100, d, 0}
#define ENU(n, L, d, w) {n, PT_ENUM, w, 0, (int16_t)(sizeof L / sizeof L[0] - 1), d, L}

const sd_edef_t SD_ELEMS[EL_COUNT] = {
    {"CAR", "LEAD SYNTH", 8, {ENU("COLOR", L_COLOR, COL_RED, 1), PCT("MELODY", 45), {"OCTAVE", PT_SIGNED, 0, -1, 2, 0, 0},
                              PCT("GLIDE", 20), PCT("TONE", 45), PCT("ECHO", 35), PCT("VIBRATO", 25), PCT("LEVEL", 70)}},
    {"ROAD", "BASS, HATS & CURVES", 8, {PCT("CURVES", 45), PCT("BENDS", 35), ENU("SURFACE", L_SURFACE, SURF_ASPHALT, 0),
                                        ENU("RUMBLE", L_RUMBLE, RUMBLE_PULSE, 0), ENU("STRIPES", L_STRIPES, STRIPE_DASHED, 0),
                                        PCT("HAT TONE", 35), PCT("BASS LVL", 70), PCT("HATS LVL", 55)}},
    {"FENCE", "DRUMS", 8, {ENU("KICK", L_KICK, KICK_FOUR, 0), ENU("SNARE", L_SNARE, SNARE_BACKBEAT, 0),
                           ENU("STYLE", L_STYLE, STYLE_WOOD, 0), PCT("FILLS", 25), PCT("PUNCH", 55), PCT("SNAP", 50),
                           PCT("SWING", 10), PCT("LEVEL", 70)}},
    {"FLOWERS", "BELLS & GLINTS", 8, {PCT("DENSITY", 40), ENU("KIND", L_KIND, KIND_MEADOW, 0), PCT("HEIGHT", 55),
                                      PCT("SCATTER", 35), PCT("RING", 50), PCT("ECHO", 45), PCT("BREEZE", 30),
                                      PCT("LEVEL", 55)}},
    {"MOUNTAINS", "PADS & CHORDS", 8, {PCT("SHAPE", 45), PCT("HEIGHT", 50), PCT("SNOW", 30),
                                       ENU("CHORDS", L_CHORDS, CHORDS_CALM, 0), PCT("SWELL", 55), PCT("HAZE", 35),
                                       ENU("LAYERS", L_LAYERS, 2, 0), PCT("LEVEL", 60)}},
    {"CLOUDS", "SPACE & AIR", 4, {PCT("COVER", 35), PCT("FLUFF", 60), PCT("DRIFT", 30), PCT("SOFTNESS", 40)}},
    {"SKY", "TIME & MOOD", 4, {{"TIME", PT_TIME, 1, 0, 1439, 18 * 60 + 50, 0}, ENU("JOURNEY", L_JOURNEY, 0, 0),
                               ENU("MOON", L_MOON, MOON_FULL, 0), PCT("GLOW", 50)}},
    {"DRIVE", "TEMPO & KEY", 4, {{"SPEED", PT_BPM, 0, 60, 150, 108, 0}, ENU("KEY", L_KEY, 0, 1), PCT("ENGINE", 30),
                                 PCT("WANDER", 35)}},
    {"WEATHER", "RAIN, FOG & WIND", 4, {PCT("RAIN", 0), PCT("FOG", 0), PCT("WIND", 20), PCT("STORM", 0)}},
    {"TRAFFIC", "CARS & BIRDS", 4, {PCT("CARS", 25), PCT("BIRDS", 30), PCT("BIRDSONG", 50), PCT("LEVEL", 60)}},
    {"NIGHT", "LAMPS & STARS", 4, {ENU("LAMPS", L_LAMPS, LAMPS_BAR, 0), PCT("STARS", 50), PCT("TINT", 30),
                                   PCT("LEVEL", 55)}},
    {"STUDIO", "ECHO, PUMP & TAPE", 8, {ENU("DELAY", L_DELAY, 1, 0), PCT("FEEDBACK", 40), PCT("PUMP", 35),
                                        PCT("TAPE", 15), PCT("REVERB", 55), PCT("PHASER", 35), PCT("WIDTH", 60),
                                        ENU("SCALE", L_SCALE, SCALE_AUTO, 0)}},
};

sd_scene_t g_scene;

void sd_scene_defaults(sd_scene_t *s)
{
    int e, i;
    sd_memset(s, 0, sizeof *s);
    s->magic = SD_SCENE_MAGIC;
    s->version = SD_SCENE_VERSION;
    s->seed = 0x5D5D1985u;
    for (e = 0; e < EL_COUNT; e++)
        for (i = 0; i < SD_ELEMS[e].npar; i++)
            s->v[e][i] = SD_ELEMS[e].p[i].def;
}

int sd_scene_valid(const sd_scene_t *s) { return s->magic == SD_SCENE_MAGIC && s->version == SD_SCENE_VERSION; }

void sd_scene_fix(sd_scene_t *s)
{
    int e, i;
    for (e = 0; e < EL_COUNT; e++)
        for (i = 0; i < SD_PPE; i++) {
            if (i >= SD_ELEMS[e].npar) {
                s->v[e][i] = 0;
                continue;
            }
            s->v[e][i] = (int16_t)sd_clampi(s->v[e][i], SD_ELEMS[e].p[i].min, SD_ELEMS[e].p[i].max);
        }
}

static void put_int(char **o, int32_t v, int width)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    while (n < width)
        t[n++] = '0';
    if (v < 0)
        *(*o)++ = '-';
    while (n)
        *(*o)++ = t[--n];
}
static void put_str(char **o, const char *s)
{
    while (*s)
        *(*o)++ = *s++;
}

void sd_param_text(int el, int i, int16_t v, char *out)
{
    const sd_pdef_t *p = &SD_ELEMS[el].p[i];
    char *o = out;
    switch (p->type) {
    case PT_ENUM:
        put_str(&o, p->labels[sd_clampi(v, p->min, p->max)]);
        break;
    case PT_TIME:
        put_int(&o, v / 60, 2);
        *o++ = ':';
        put_int(&o, v % 60, 2);
        break;
    case PT_BPM:
        put_int(&o, v, 1);
        put_str(&o, " KM/H");
        break;
    case PT_SIGNED:
        if (v > 0)
            *o++ = '+';
        put_int(&o, v, 1);
        break;
    default:
        put_int(&o, v, 1);
        break;
    }
    *o = 0;
}

int sd_param_step(int el, int i, int32_t detents, int fast)
{
    const sd_pdef_t *p;
    int32_t v, step = 1, span;
    if (el < 0 || el >= EL_COUNT || i < 0 || i >= SD_ELEMS[el].npar || !detents)
        return 0;
    p = &SD_ELEMS[el].p[i];
    if (p->type == PT_PCT)
        step = fast ? 4 : 1;
    else if (p->type == PT_TIME)
        step = fast ? 20 : 5;
    else if (p->type == PT_BPM)
        step = fast ? 3 : 1;
    v = g_scene.v[el][i] + detents * step;
    if (p->wrap) {
        span = p->max - p->min + 1;
        v = p->min + (((v - p->min) % span) + span) % span;
    } else {
        v = sd_clampi(v, p->min, p->max);
    }
    if (v == g_scene.v[el][i])
        return 0;
    g_scene.v[el][i] = (int16_t)v;
    return 1;
}

/* ---------------------------------------------------------------- new trip --- */
/* A random scene that still sounds good: a recipe picks the mood (time, tempo, groove), the rest is drawn from
 * ranges that keep the mix uncluttered. */
typedef struct {
    const char *name;
    int16_t t0, t1;                      /* time of day, minutes */
    uint8_t bpm0, bpm1;
    uint8_t colors[4];
    uint8_t kicks[2], snares[2], rumbles[2], stripes[2];
    uint8_t style, rain, fog, storm;     /* rain/fog/storm: maximum % */
} sd_recipe_t;

static const sd_recipe_t RECIPES[] = {
    {"SUNSET RUN", 18 * 60 + 40, 20 * 60 + 10, 98, 118, {COL_RED, COL_PURPLE, COL_TEAL, COL_RED},
     {KICK_FOUR, KICK_FOUR}, {SNARE_BACKBEAT, SNARE_CLAPS}, {RUMBLE_PULSE, RUMBLE_OCTAVES},
     {STRIPE_DASHED, STRIPE_OFFBEAT}, STYLE_NEON, 0, 15, 0},
    {"CITY POP NOON", 10 * 60 + 30, 15 * 60, 100, 122, {COL_WHITE, COL_GREEN, COL_YELLOW, COL_TEAL},
     {KICK_FOUR, KICK_BROKEN}, {SNARE_BACKBEAT, SNARE_BACKBEAT}, {RUMBLE_FUNK, RUMBLE_WALK},
     {STRIPE_BUSY, STRIPE_SHUFFLE}, STYLE_STEEL, 0, 0, 0},
    {"MOONLIGHT DRIVE", 22 * 60, 27 * 60, 70, 92, {COL_BLUE, COL_BLACK, COL_WHITE, COL_PURPLE},
     {KICK_HALF, KICK_OFF}, {SNARE_HALFTIME, SNARE_OFF}, {RUMBLE_ROOTS, RUMBLE_ROOTS},
     {STRIPE_LONG, STRIPE_OFFBEAT}, STYLE_STONE, 0, 35, 0},
    {"RAINY NIGHT", 20 * 60 + 30, 23 * 60 + 30, 74, 96, {COL_TEAL, COL_BLUE, COL_PURPLE, COL_BLACK},
     {KICK_DRIFT, KICK_HALF}, {SNARE_HALFTIME, SNARE_BACKBEAT}, {RUMBLE_ROOTS, RUMBLE_WALK},
     {STRIPE_DASHED, STRIPE_LONG}, STYLE_STEEL, 90, 50, 40},
    {"MORNING BREEZE", 6 * 60, 9 * 60, 84, 104, {COL_YELLOW, COL_TEAL, COL_GREEN, COL_WHITE},
     {KICK_BROKEN, KICK_HALF}, {SNARE_BACKBEAT, SNARE_HALFTIME}, {RUMBLE_ROOTS, RUMBLE_WALK},
     {STRIPE_LONG, STRIPE_DASHED}, STYLE_WOOD, 0, 20, 0},
    {"DESERT HEAT", 13 * 60, 17 * 60 + 30, 108, 132, {COL_ORANGE, COL_RED, COL_BLACK, COL_YELLOW},
     {KICK_FOUR, KICK_DRIFT}, {SNARE_BREAK, SNARE_BACKBEAT}, {RUMBLE_OCTAVES, RUMBLE_FUNK},
     {STRIPE_OFFBEAT, STRIPE_BUSY}, STYLE_STONE, 0, 0, 0},
};

const char *sd_trip_new(sd_scene_t *s, uint32_t seed)
{
    sd_rng_t r;
    const sd_recipe_t *rc;
    int t;
    r.s = seed * 2654435761u + 1u;
    sd_rand(&r);
    rc = &RECIPES[sd_rand(&r) % (sizeof RECIPES / sizeof RECIPES[0])];
    sd_scene_defaults(s);
    s->seed = sd_rand(&r);
    t = sd_randi(&r, rc->t0, rc->t1);
    s->v[EL_SKY][SKY_TIME] = (int16_t)(t % 1440);
    s->v[EL_SKY][SKY_MOON] = (int16_t)sd_randi(&r, MOON_CRESCENT, MOON_FULL);
    s->v[EL_SKY][SKY_GLOW] = (int16_t)sd_randi(&r, 35, 70);
    s->v[EL_DRIVE][DRV_SPEED] = (int16_t)sd_randi(&r, rc->bpm0, rc->bpm1);
    s->v[EL_DRIVE][DRV_KEY] = (int16_t)sd_randi(&r, 0, 11);
    s->v[EL_DRIVE][DRV_ENGINE] = (int16_t)sd_randi(&r, 10, 45);
    s->v[EL_DRIVE][DRV_WANDER] = (int16_t)sd_randi(&r, 20, 55);
    s->v[EL_CAR][CAR_COLOR] = rc->colors[sd_rand(&r) & 3u];
    s->v[EL_CAR][CAR_MELODY] = (int16_t)sd_randi(&r, 25, 65);
    s->v[EL_CAR][CAR_OCTAVE] = (int16_t)sd_randi(&r, 0, 1);
    s->v[EL_CAR][CAR_GLIDE] = (int16_t)sd_randi(&r, 0, 45);
    s->v[EL_CAR][CAR_TONE] = (int16_t)sd_randi(&r, 35, 75);
    s->v[EL_CAR][CAR_ECHO] = (int16_t)sd_randi(&r, 20, 55);
    s->v[EL_CAR][CAR_VIBRATO] = (int16_t)sd_randi(&r, 10, 45);
    s->v[EL_ROAD][ROAD_CURVES] = (int16_t)sd_randi(&r, 25, 75);
    s->v[EL_ROAD][ROAD_BENDS] = (int16_t)sd_randi(&r, 15, 60);
    s->v[EL_ROAD][ROAD_SURFACE] = (int16_t)sd_randi(&r, 0, 3);
    s->v[EL_ROAD][ROAD_RUMBLE] = rc->rumbles[sd_rand(&r) & 1u];
    s->v[EL_ROAD][ROAD_STRIPES] = rc->stripes[sd_rand(&r) & 1u];
    s->v[EL_ROAD][ROAD_HATTONE] = (int16_t)sd_randi(&r, 15, 70);
    s->v[EL_FENCE][FEN_KICK] = rc->kicks[sd_rand(&r) & 1u];
    s->v[EL_FENCE][FEN_SNARE] = rc->snares[sd_rand(&r) & 1u];
    s->v[EL_FENCE][FEN_STYLE] = (sd_rand(&r) & 3u) ? rc->style : (int16_t)sd_randi(&r, 0, 3);
    s->v[EL_FENCE][FEN_FILLS] = (int16_t)sd_randi(&r, 5, 45);
    s->v[EL_FENCE][FEN_PUNCH] = (int16_t)sd_randi(&r, 35, 75);
    s->v[EL_FENCE][FEN_SNAP] = (int16_t)sd_randi(&r, 30, 70);
    s->v[EL_FENCE][FEN_SWING] = (int16_t)sd_randi(&r, 0, 35);
    s->v[EL_FLOWERS][FLO_DENSITY] = (int16_t)sd_randi(&r, 15, 65);
    s->v[EL_FLOWERS][FLO_KIND] = (int16_t)sd_randi(&r, 0, 5);
    s->v[EL_FLOWERS][FLO_HEIGHT] = (int16_t)sd_randi(&r, 30, 80);
    s->v[EL_FLOWERS][FLO_SCATTER] = (int16_t)sd_randi(&r, 10, 80);
    s->v[EL_FLOWERS][FLO_RING] = (int16_t)sd_randi(&r, 30, 75);
    s->v[EL_FLOWERS][FLO_ECHO] = (int16_t)sd_randi(&r, 20, 65);
    s->v[EL_FLOWERS][FLO_BREEZE] = (int16_t)sd_randi(&r, 10, 60);
    s->v[EL_MOUNTAINS][MTN_SHAPE] = (int16_t)sd_randi(&r, 5, 95);
    s->v[EL_MOUNTAINS][MTN_HEIGHT] = (int16_t)sd_randi(&r, 25, 85);
    s->v[EL_MOUNTAINS][MTN_SNOW] = (int16_t)sd_randi(&r, 0, 70);
    s->v[EL_MOUNTAINS][MTN_CHORDS] = (int16_t)sd_randi(&r, CHORDS_SLOW, CHORDS_FLOW);
    s->v[EL_MOUNTAINS][MTN_SWELL] = (int16_t)sd_randi(&r, 30, 80);
    s->v[EL_MOUNTAINS][MTN_HAZE] = (int16_t)sd_randi(&r, 10, 60);
    s->v[EL_MOUNTAINS][MTN_LAYERS] = (int16_t)sd_randi(&r, 1, 2);
    s->v[EL_CLOUDS][CLD_COVER] = (int16_t)sd_randi(&r, 10, 70);
    s->v[EL_CLOUDS][CLD_FLUFF] = (int16_t)sd_randi(&r, 10, 90);
    s->v[EL_CLOUDS][CLD_DRIFT] = (int16_t)sd_randi(&r, 10, 60);
    s->v[EL_CLOUDS][CLD_SOFT] = (int16_t)sd_randi(&r, 20, 60);
    s->v[EL_WEATHER][WEA_RAIN] = (int16_t)(rc->rain ? sd_randi(&r, rc->rain / 2, rc->rain) : 0);
    s->v[EL_WEATHER][WEA_FOG] = (int16_t)(rc->fog ? sd_randi(&r, 0, rc->fog) : 0);
    s->v[EL_WEATHER][WEA_WIND] = (int16_t)sd_randi(&r, 5, 45);
    s->v[EL_WEATHER][WEA_STORM] = (int16_t)(rc->storm ? sd_randi(&r, 0, rc->storm) : 0);
    s->v[EL_TRAFFIC][TRF_CARS] = (int16_t)sd_randi(&r, 5, 50);
    s->v[EL_TRAFFIC][TRF_BIRDS] = (int16_t)sd_randi(&r, 10, 60);
    s->v[EL_TRAFFIC][TRF_SONG] = (int16_t)sd_randi(&r, 25, 80);
    s->v[EL_NIGHT][NGT_LAMPS] = (int16_t)sd_randi(&r, LAMPS_SPARSE, LAMPS_HALF);
    s->v[EL_NIGHT][NGT_STARS] = (int16_t)sd_randi(&r, 25, 80);
    s->v[EL_NIGHT][NGT_TINT] = (int16_t)sd_randi(&r, 0, 80);
    s->v[EL_STUDIO][STU_DELAY] = (int16_t)sd_randi(&r, 0, 3);
    s->v[EL_STUDIO][STU_FEEDBACK] = (int16_t)sd_randi(&r, 25, 55);
    s->v[EL_STUDIO][STU_PUMP] = (int16_t)sd_randi(&r, 10, 55);
    s->v[EL_STUDIO][STU_TAPE] = (int16_t)sd_randi(&r, 5, 50);
    s->v[EL_STUDIO][STU_PHASER] = (int16_t)sd_randi(&r, 15, 60);
    sd_scene_fix(s);
    return rc->name;
}
