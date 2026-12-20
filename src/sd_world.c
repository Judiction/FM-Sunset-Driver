/* FM1 Sunset Driver - the world's pure functions (see sd_world.h). */
#include "sd_world.h"

sd_geo_t g_geo = {1.0f / 64.0f, 0.0f, 0.4f};

/* ------------------------------------------------------------------ road --- */
void sd_geo_update(float road_pos, float dt)
{
    float bends = pf(EL_ROAD, ROAD_BENDS), curves = pf(EL_ROAD, ROAD_CURVES);
    float f = fm_exp2f(-8.0f + bends * 4.0f);            /* one bend every 256 .. 16 segments */
    if (sd_absf(f - g_geo.freq) > 1e-7f) {
        /* keep the noise's argument where the car is: only the road ahead changes */
        g_geo.off += road_pos * (g_geo.freq - f);
        g_geo.off -= fm_floorf(g_geo.off * (1.0f / 4096.0f)) * 4096.0f;
        g_geo.freq = f;
    }
    g_geo.amp += (curves - g_geo.amp) * sd_clampf(dt * 1.5f, 0.0f, 1.0f);
}

float sd_curve(float u)
{
    float n = sd_vnoise(u * g_geo.freq + g_geo.off, g_scene.seed ^ 0xC0FFEEu), a = sd_absf(n), k;
    a = a * 1.35f;                                        /* noise rarely reaches 1 */
    k = a < 0.22f ? 0.0f : sd_minf((a - 0.22f) / 0.78f, 1.0f);   /* straights between the bends */
    k = k * (2.0f - k);
    return (n < 0.0f ? -k : k) * g_geo.amp;
}

/* ---------------------------------------------------------------- rhythm --- */
static const uint16_t KICK_PAT[5] = {0x0000, 0x1111, 0x0401, 0x0441, 0x0909};
static const uint16_t SNARE_PAT[5] = {0x0000, 0x1010, 0x0100, 0x1010, 0x9090};
static const uint16_t HAT_PAT[6] = {0x0000, 0x1111, 0x5555, 0x4444, 0xFFFF, 0x9999};

uint32_t sd_kick_at(uint32_t s)
{
    int k = PV(EL_FENCE, FEN_KICK);
    uint32_t i = s & 15u, bar = s >> 4;
    uint32_t p = KICK_PAT[k];
    if (!k)
        return 0;
    if (k == KICK_BROKEN && (bar & 3u) == 3u)
        p |= 1u << 14;
    if (k == KICK_DRIFT && (bar & 1u))
        p = 0x0889u;                                      /* 0, 3, 7, 11 */
    if (k == KICK_HALF && (bar & 3u) == 3u)
        p |= 1u << 14;
    if (!(p >> i & 1u))
        return 0;
    return i == 0 ? 127u : (i & 3u) ? 100u : 116u;
}

uint32_t sd_snare_at(uint32_t s)
{
    int k = PV(EL_FENCE, FEN_SNARE);
    uint32_t i = s & 15u, bar = s >> 4, clap;
    uint32_t p = SNARE_PAT[k];
    if (!k)
        return 0;
    clap = (k == SNARE_CLAPS || PV(EL_FENCE, FEN_STYLE) == STYLE_STONE) ? 0x100u : 0u;
    if (k == SNARE_CLAPS && (bar & 1u))
        p |= 1u << 15;
    if (!(p >> i & 1u))
        return 0;
    if (k == SNARE_BREAK && (i == 7u || i == 15u))
        return 70u | clap;
    if (k == SNARE_CLAPS && i == 15u)
        return 64u | clap;
    return 112u | clap;
}

uint32_t sd_ghost_at(uint32_t s)
{
    float f = pf(EL_FENCE, FEN_FILLS);
    uint32_t i = s & 15u, bar = s >> 4, h;
    if (f <= 0.0f || sd_snare_at(s) || sd_kick_at(s))
        return 0;
    h = sd_hash3(s, g_scene.seed, 0x6057u);
    /* a fill at the end of every 4th bar, more likely with more FILLS */
    if ((bar & 3u) == 3u && i >= 12u && sd_unit(sd_hash2(bar, g_scene.seed ^ 0xF111u)) < f * 0.8f)
        return 50u + (i - 12u) * 18u;
    if ((i & 1u) && sd_unit(h) < f * 0.22f)
        return 34u + (h >> 28);
    return 0;
}

uint32_t sd_hat_at(uint32_t s)
{
    int k = PV(EL_ROAD, ROAD_STRIPES);
    uint32_t i = s & 15u, bar = s >> 4, v;
    if (!k || !(HAT_PAT[k] >> i & 1u))
        return 0;
    v = (i & 3u) == 0u ? 110u : (i & 1u) ? 70u : 92u;
    if (k == STRIPE_OFFBEAT)
        return 100u | 0x80u;
    if (k == STRIPE_BUSY && i == 14u && (bar & 1u))
        return 90u | 0x80u;
    if (k == STRIPE_SHUFFLE && (i & 3u) == 3u)
        v = 64u;
    return v;
}

uint32_t sd_bass_at(uint32_t s)
{
    static const uint8_t WALK[4] = {BASS_ROOT, BASS_THIRD, BASS_FIFTH, BASS_APPROACH};
    static const uint8_t FUNK[16] = {1, 0, 0, 3, 0, 0, 1, 0, 2, 0, 1, 3, 0, 0, 5, 0};
    int k = PV(EL_ROAD, ROAD_RUMBLE);
    uint32_t i = s & 15u;
    switch (k) {
    case RUMBLE_ROOTS:
        return (i == 0u || (i == 8u && PV(EL_MOUNTAINS, MTN_CHORDS) == CHORDS_BUSY) || (i == 10u && (s >> 4 & 1u)))
                   ? BASS_ROOT : 0u;
    case RUMBLE_PULSE:
        return (i & 1u) ? 0u : BASS_ROOT;
    case RUMBLE_OCTAVES:
        return (i & 1u) ? 0u : ((i >> 1) & 1u) ? BASS_OCT : BASS_ROOT;
    case RUMBLE_WALK:
        return (i & 3u) ? 0u : WALK[i >> 2];
    case RUMBLE_FUNK:
        return FUNK[i];
    default:
        return 0;
    }
}

float sd_bass_gate(void)
{
    static const float G[6] = {0.0f, 9.0f, 1.3f, 1.3f, 3.4f, 1.0f};
    return G[sd_clampi(PV(EL_ROAD, ROAD_RUMBLE), 0, 5)];
}

float sd_swing(uint32_t s) { return (s & 1u) ? pf(EL_FENCE, FEN_SWING) * 0.33f : 0.0f; }

/* --------------------------------------------------------------- objects --- */
int sd_flower_at(uint32_t s, int side, sd_flower_t *f)
{
    float dens = pf(EL_FLOWERS, FLO_DENSITY), w;
    uint32_t h;
    int kind = PV(EL_FLOWERS, FLO_KIND);
    if (dens <= 0.0f)
        return 0;
    h = sd_hash3(s, (uint32_t)side + 11u, g_scene.seed);
    w = (s & 1u) ? 0.42f : ((s & 3u) == 2u ? 0.8f : 1.0f);   /* more on the beat, fewer on the 16ths */
    if (sd_unit(h) >= dens * 0.62f * w)
        return 0;
    if (f) {
        uint32_t h2 = sd_hash(h ^ 0x5A5Au);
        f->scattered = sd_unit(h2) < pf(EL_FLOWERS, FLO_SCATTER);
        if (!f->scattered) {                               /* rows: the flowers step outwards as an arpeggio */
            f->tone = (uint8_t)(((s >> 1) + (uint32_t)side * 2u) % 5u);
            f->lat = (float)f->tone * 0.25f;
        } else {
            f->tone = (uint8_t)(sd_hash(h2) % 7u);
            f->lat = sd_unit(sd_hash(h2 + 7u));
        }
        f->kind = (uint8_t)(kind == KIND_MEADOW ? (h2 >> 3) % 5u : (uint32_t)kind);
        f->vel = 0.55f + 0.45f * sd_unit(sd_hash(h2 + 99u));
    }
    return 1;
}

int sd_lamp_at(uint32_t s)
{
    switch (PV(EL_NIGHT, NGT_LAMPS)) {
    case LAMPS_SPARSE: return (s & 31u) == 0u;
    case LAMPS_BAR: return (s & 15u) == 0u;
    case LAMPS_HALF: return (s & 7u) == 0u;
    case LAMPS_BEAT: return (s & 3u) == 2u;
    default: return 0;
    }
}

int sd_oncoming(uint32_t bar, uint32_t *meet, uint32_t *color)
{
    uint32_t h = sd_hash3(bar, g_scene.seed, 0xCA75u);
    if (sd_unit(h) >= pf(EL_TRAFFIC, TRF_CARS) * 0.75f)
        return 0;
    if (meet)
        *meet = bar * 16u + 4u * ((h >> 4) & 3u);
    if (color)
        *color = (h >> 9) % 6u;
    return 1;
}

/* ------------------------------------------------------------------- sky --- */
int sd_flock(uint32_t slot, sd_flock_t *f)
{
    uint32_t h = sd_hash3(slot, g_scene.seed, 0xB1D5u);
    if (sd_unit(h) >= pf(EL_TRAFFIC, TRF_BIRDS) * 0.7f)
        return 0;
    if (f) {
        f->dir = (uint8_t)((h >> 3) & 1u);
        f->n = (uint8_t)(3u + (h >> 5) % 5u);
        f->y = 18.0f + (float)((h >> 9) % 40u);
    }
    return 1;
}

int sd_chirp(uint32_t slot, uint32_t i)
{
    float song = pf(EL_TRAFFIC, TRF_SONG);
    if (i < 3u || i > 29u)
        return 0;
    return sd_unit(sd_hash3(slot, i, g_scene.seed ^ 0xC41Bu)) < 0.12f + song * 0.3f;
}

int sd_star_glint(uint32_t step, float night, uint32_t *star)
{
    uint32_t h = sd_hash3(step, g_scene.seed, 0x57A2u);
    if (night < 0.3f || sd_unit(h) >= pf(EL_NIGHT, NGT_STARS) * 0.16f * night)
        return 0;
    if (star)
        *star = (h >> 3) % SD_NSTARS;
    return 1;
}

int sd_lightning(uint32_t bar, uint32_t *step)
{
    uint32_t h = sd_hash3(bar, g_scene.seed, 0x7B07u);
    if (sd_unit(h) >= pf(EL_WEATHER, WEA_STORM) * 0.3f)
        return 0;
    if (step)
        *step = bar * 16u + ((h >> 5) & 15u);
    return 1;
}

/* ----------------------------------------------------------- time of day --- */
void sd_atmos(float h, sd_atmos_t *a)
{
    float u = (h - SD_SUNRISE) / (SD_SUNSET - SD_SUNRISE), m;
    a->hour = h;
    if (u >= 0.0f && u <= 1.0f)
        a->sun_el = fm_sinf(3.14159265f * u);
    else
        a->sun_el = -sd_minf(1.0f, (u < 0.0f ? -u : u - 1.0f) * (SD_SUNSET - SD_SUNRISE) / 2.0f);
    a->sun_x = 34.0f + 86.0f * sd_clampf(u, -0.1f, 1.1f);
    a->sun_y = (float)SD_HORIZON - a->sun_el * 104.0f;
    m = h - 19.4f;
    if (m < 0.0f)
        m += 24.0f;
    m /= 10.9f;                                           /* the moon: up from 19:24 to 6:18 */
    a->moon_el = (m <= 1.0f) ? fm_sinf(3.14159265f * m) : -1.0f;
    a->moon_x = 46.0f + 150.0f * sd_clampf(m, 0.0f, 1.0f);
    a->moon_y = (float)SD_HORIZON - a->moon_el * 92.0f;
    a->day = sd_smooth((a->sun_el + 0.12f) / 0.45f);
    a->night = 1.0f - sd_smooth((a->sun_el + 0.3f) / 0.32f);
    a->neon = sd_window(h, 18.2f, 19.3f, 20.5f, 22.3f);
    a->golden = sd_maxf(sd_window(h, 16.3f, 17.8f, 19.4f, 20.2f), 0.6f * sd_window(h, 5.4f, 6.2f, 7.0f, 8.3f));
}

/* ---------------------------------------------------------------- harmony --- */
const int8_t SD_MODE_STEPS[MODE_N][7] = {
    {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10},
    {0, 2, 4, 6, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 10},
};
const int8_t SD_MODE_FROM_KEY[MODE_N] = {0, 2, 4, 5, 7, 9};
const char *const SD_MODE_NAME[MODE_N] = {"MAJOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYDIAN", "MINOR"};
const char *const SD_MOOD_NAME[MOOD_N] = {"MOONLIGHT", "DAWN", "MORNING", "MIDDAY", "AFTERNOON", "GOLDEN HOUR",
                                          "SUNSET", "DUSK"};
static const uint8_t MODE_PROG[MODE_N][4] = {
    {0, 5, 3, 4}, {0, 3, 6, 3}, {0, 1, 0, 6}, {0, 1, 0, 4}, {0, 6, 3, 0}, {0, 5, 2, 6},
};

int sd_mood_at(float h)
{
    if (h < 4.5f || h >= 22.5f)
        return MOOD_NIGHT;
    if (h < 6.75f)
        return MOOD_DAWN;
    if (h < 10.0f)
        return MOOD_MORNING;
    if (h < 15.0f)
        return MOOD_MIDDAY;
    if (h < 17.5f)
        return MOOD_AFTERNOON;
    if (h < 19.0f)
        return MOOD_GOLDEN;
    if (h < 20.75f)
        return MOOD_SUNSET;
    return MOOD_DUSK;
}

void sd_mood_music(int mood, int moon, int scale, uint8_t *mode, uint8_t prog[4])
{
    static const uint8_t MOON_MODE[5] = {MODE_PHRYGIAN, MODE_AEOLIAN, MODE_DORIAN, MODE_IONIAN, MODE_LYDIAN};
    static const uint8_t SCALE_MODE[7] = {0, MODE_IONIAN, MODE_DORIAN, MODE_PHRYGIAN, MODE_LYDIAN, MODE_MIXO, MODE_AEOLIAN};
    static const uint8_t MOOD_MODE[MOOD_N] = {0, MODE_LYDIAN, MODE_IONIAN, MODE_IONIAN, MODE_MIXO, MODE_DORIAN,
                                              MODE_AEOLIAN, MODE_AEOLIAN};
    int m, i;
    const uint8_t *p;
    if (scale > SCALE_AUTO && scale <= SCALE_MINOR)
        m = SCALE_MODE[scale];
    else if (mood == MOOD_NIGHT)
        m = MOON_MODE[sd_clampi(moon, 0, 4)];
    else
        m = MOOD_MODE[mood];
    p = MODE_PROG[m];
    if (scale == SCALE_AUTO) {
        static const uint8_t MIDDAY[4] = {3, 4, 2, 5}, DUSK[4] = {0, 3, 5, 4};
        if (mood == MOOD_MIDDAY)
            p = MIDDAY;
        else if (mood == MOOD_DUSK)
            p = DUSK;
    }
    *mode = (uint8_t)m;
    for (i = 0; i < 4; i++)
        prog[i] = p[i];
}
