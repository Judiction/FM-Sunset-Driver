/* FM1 Sunset Driver - the scene (see sd_scene.h).
 *
 * The road is drawn the way the arcade racers drew it: one scanline at a time, from the car to the horizon. Each
 * line has a depth z (the ground at that line), the road segment it shows, and the road's sideways shift there,
 * built up from the curvature of every segment between the car and that line. What stands on the segments is then
 * drawn from the far end towards the car, scaled by 1 / z. */
#include "sd_scene.h"
#include "sd_gfx.h"
#include "sd_sprites.h"
#include "sd_synth.h"

#define KC_CURVE 0.026f                  /* curvature to sideways bend, per world unit squared */
#define DRAW_SEGS 92                     /* how far ahead things are drawn, in segments */
#define LANE (0.5f * SD_ROADW)           /* we drive in the right lane */
#define CAMX (LANE * 0.62f)              /* the camera sits a little left of the car */
#define NCLOUD 14
#define NPART 72

/* ------------------------------------------------------------- the light --- */
/* colours by the hour: sky top, horizon, sun, ambient light, grass light / dark, road, mountains far / mid / near,
 * cloud lit / shaded */
enum { LC_TOP, LC_HOR, LC_SUN, LC_AMB, LC_GRA, LC_GRB, LC_ROAD, LC_MF, LC_MM, LC_MN, LC_CL, LC_CS, LC_N };
static const float KH[12] = {0.0f, 4.8f, 6.0f, 7.2f, 10.0f, 15.0f, 17.6f, 18.9f, 19.7f, 20.6f, 22.0f, 24.0f};
static const uint32_t KCOL[12][LC_N] = {
    {0x06091c, 0x1c2448, 0xf0f0ff, 0x404a78, 0x0c2420, 0x0a1e1c, 0x22242e, 0x1a2240, 0x141c34, 0x0e1a24, 0x50587c, 0x1c2038},
    {0x0c1234, 0x3a3060, 0xffd0a0, 0x4a4c80, 0x10282a, 0x0e2224, 0x282a36, 0x2a2c58, 0x1e2446, 0x14222c, 0x6a6090, 0x2a2848},
    {0x3a4c90, 0xf6a878, 0xffd890, 0xb0909c, 0x3a6a3a, 0x326034, 0x4a4652, 0x7a6a98, 0x5a5a80, 0x2f4a3a, 0xffc8b0, 0x8a7090},
    {0x4a80d0, 0xf2d0b0, 0xfff0c0, 0xe0d8d0, 0x4e9a40, 0x448c3a, 0x5a5a62, 0x8a96c0, 0x6a84a0, 0x3c6c3c, 0xfff4ea, 0xa8b0c8},
    {0x3070d8, 0xa8d4f4, 0xffffe8, 0xffffff, 0x58b040, 0x4ca238, 0x62626a, 0x8aa4d0, 0x6a90b0, 0x3e7c3a, 0xffffff, 0xb8c8dc},
    {0x2c6cd4, 0xb4dcf4, 0xfffff0, 0xfffaf0, 0x5aac3c, 0x4e9c34, 0x646068, 0x90a4cc, 0x6c8eaa, 0x427a36, 0xffffff, 0xc0c8d8},
    {0x3a64c0, 0xf0dcb0, 0xfff0b0, 0xffe8c8, 0x6ca438, 0x609630, 0x6a6064, 0x9a98c0, 0x7c84a4, 0x52763a, 0xfff0d0, 0xc0b0b8},
    {0x3a4aa0, 0xffb070, 0xffc060, 0xffc0a0, 0x6a8a30, 0x5e7c2c, 0x6a5560, 0xa07ab0, 0x7a6090, 0x4a5c34, 0xffd0a0, 0xb07890},
    {0x3a2a80, 0xff6a6a, 0xff8050, 0xd08ab0, 0x3a5040, 0x304638, 0x4a3c58, 0x8a4c9c, 0x6a3a84, 0x2c3040, 0xffa0a0, 0x8a4a8a},
    {0x1e1450, 0xc04888, 0xff6050, 0x7a5aa0, 0x1a3038, 0x162a32, 0x30283e, 0x50306c, 0x3c2858, 0x1a2030, 0xc070a8, 0x4a2c6a},
    {0x0a0c2c, 0x2c2458, 0xf0f0ff, 0x4a4c88, 0x0e2624, 0x0c2020, 0x24242e, 0x222650, 0x1a1e40, 0x101a24, 0x5a5888, 0x222448},
    {0x06091c, 0x1c2448, 0xf0f0ff, 0x404a78, 0x0c2420, 0x0a1e1c, 0x22242e, 0x1a2240, 0x141c34, 0x0e1a24, 0x50587c, 0x1c2038},
};

typedef struct {
    rgb_t c[LC_N];
    rgb_t fog;                           /* what the distance fades to */
    rgb_t lamp;                          /* the streetlamps' light */
    float neon, night, day, golden, moon;
    float rain, fog_k, haze, flash, wind;
} light_t;
static light_t L;

static struct {
    float bg;                            /* the background's sideways scroll (pixels), from the bends */
    float drift;                         /* the clouds' own drift */
    float steer;                         /* the road's bend at the car, smoothed */
    float prof[3][512];                  /* the mountain ranges' ridges, 0..1 */
    uint32_t prof_key;
    int tbl_pending;
    float tbl_wait;
    struct {
        float x, y, w;
        uint32_t h;
    } cloud[NCLOUD];
    uint32_t cloud_key;
    float sun_shade;
    uint32_t last_road, last_player;
    int primed;
    sd_atmos_t at;
    float t;
} S;

static float sintab[512];
static float row_z[SD_H], row_xw[SD_H], row_cx[SD_H];
static uint32_t row_seg[SD_H];
static float row_fr[SD_H];
static uint16_t pal[128];
static const sd_view_t *V;

static inline float hlv(int el) { return (V && V->sel == el) ? V->hl : 0.0f; }
static inline float tsin(float turns)
{
    return sintab[(int)(sd_fract(turns) * 512.0f) & 511];
}

static rgb_t mixkey(int k, float t, int i) { return cmix(rgbh(KCOL[k][i]), rgbh(KCOL[k + 1][i]), t); }

static float lum(rgb_t c) { return c.r * 0.3f + c.g * 0.55f + c.b * 0.15f; }

static void light_update(const sd_view_t *v)
{
    float h = v->hour, t, glow = pf(EL_SKY, SKY_GLOW), over, flash = 0.0f;
    int k = 0, i;
    uint32_t bar, st, b;
    while (k < 10 && h >= KH[k + 1])
        k++;
    t = sd_smooth((h - KH[k]) / (KH[k + 1] - KH[k]));
    for (i = 0; i < LC_N; i++)
        L.c[i] = mixkey(k, t, i);
    sd_atmos(h, &S.at);
    L.night = S.at.night;
    L.day = S.at.day;
    L.golden = S.at.golden;
    L.neon = sd_clampf(S.at.neon * (0.25f + 1.1f * glow), 0.0f, 1.0f);
    L.moon = S.at.moon_el > 0.0f ? sd_smooth(S.at.moon_el * 4.0f) * (0.25f + 0.19f * (float)PV(EL_SKY, SKY_MOON)) : 0.0f;
    L.rain = pf(EL_WEATHER, WEA_RAIN);
    L.wind = pf(EL_WEATHER, WEA_WIND);
    L.fog_k = pf(EL_WEATHER, WEA_FOG);
    L.haze = pf(EL_MOUNTAINS, MTN_HAZE);
    /* the neon hour: a pink horizon, a violet zenith */
    L.c[LC_HOR] = cmix(L.c[LC_HOR], rgbh(0xff4fa0), L.neon * 0.3f);
    L.c[LC_TOP] = cmix(L.c[LC_TOP], rgbh(0x2a1470), L.neon * 0.25f);
    /* overcast: grey and darker */
    over = sd_maxf(sd_maxf(L.rain * 0.85f, pf(EL_WEATHER, WEA_STORM) * 0.9f), pf(EL_CLOUDS, CLD_COVER) * 0.25f);
    for (i = 0; i < LC_N; i++) {
        if (i == LC_SUN)
            continue;
        {
            float g = lum(L.c[i]);
            L.c[i] = cmix(L.c[i], rgbf(g * 0.9f, g * 0.92f, g), over * (i == LC_TOP || i == LC_HOR ? 0.75f : 0.45f));
        }
    }
    L.c[LC_AMB] = cscale(L.c[LC_AMB], 1.0f - over * 0.3f);
    /* moonlight lifts the night */
    L.c[LC_AMB] = cadd(L.c[LC_AMB], cscale(rgbf(0.18f, 0.22f, 0.34f), L.moon * L.night));
    /* lightning */
    bar = v->amb_i >> 4;
    for (b = bar - 1u; b != bar + 1u; b++)
        if (sd_lightning(b, &st) && (int32_t)(v->amb_i - st) >= 0) {
            float age = (float)(v->amb_i - st) + v->amb_f;
            if (age < 8.0f)
                flash = sd_maxf(flash, fm_expf(-age * 1.1f) * (age < 0.5f || (age > 1.0f && age < 1.4f) ? 1.0f : 0.6f));
        }
    L.flash = flash;
    if (flash > 0.0f)
        L.c[LC_AMB] = cadd(L.c[LC_AMB], cscale(rgbf(0.6f, 0.65f, 0.8f), flash));
    {
        float g = lum(L.c[LC_HOR]);
        L.fog = cmix(L.c[LC_HOR], rgbf(g, g * 1.02f, g * 1.06f), 0.45f);
    }
    {
        float tint = pf(EL_NIGHT, NGT_TINT);
        L.lamp = tint < 0.5f ? cmix(rgbh(0xffa850), rgbh(0xf0f4ff), tint * 2.0f)
                             : cmix(rgbh(0xf0f4ff), rgbh(0xc070ff), (tint - 0.5f) * 2.0f);
    }
}

static inline float fogz(float z)
{
    float a = z / (z + 90.0f) * (0.3f + 0.35f * L.haze);
    float f = 1.0f - fm_expf(-z * L.fog_k * L.fog_k * 0.35f);
    return 1.0f - (1.0f - a) * (1.0f - f);
}

/* an object's colour: lit by the time of day, faded by the distance */
static inline rgb_t litc(uint32_t hex, float fm) { return cmix(cmul(rgbh(hex), L.c[LC_AMB]), L.fog, fm); }
static inline rgb_t emitc(uint32_t hex, float fm) { return cmix(rgbh(hex), L.fog, fm * 0.6f); }
#define PSET(ch, col) (pal[(unsigned char)(ch)] = c565(col))

/* ------------------------------------------------------------ helpers --- */
static void pat4(rgb_t c, int y, uint16_t p[4])
{
    int i;
    for (i = 0; i < 4; i++)
        p[i] = c565d(c, i, y);
}
static void span4(int x0, int x1, int y, const uint16_t p[4])
{
    uint16_t *row = g_fb + y * SD_W;
    if (x0 < 0)
        x0 = 0;
    if (x1 > SD_W)
        x1 = SD_W;
    for (; x0 < x1; x0++)
        row[x0] = p[x0 & 3];
}
static void span_add4(int x0, int x1, int y, const uint16_t p[4])
{
    uint16_t *row = g_fb + y * SD_W;
    if (x0 < 0)
        x0 = 0;
    if (x1 > SD_W)
        x1 = SD_W;
    for (; x0 < x1; x0++)
        row[x0] = add565(row[x0], p[x0 & 3]);
}
/* one row of a soft round glow: brightness (a - u^2)^2 across the row (u = -1..1 over the half width hw), in rings
 * so there is no hard edge; a = 1 - v^2 is how far the row is from the glow's centre the other way */
static void glow_row(float xc, float hw, int y, rgb_t c, float a)
{
    enum { NB = 7 };
    float ra, e0, e1;
    int i, l0, l1, r0, r1;
    if (a <= 0.0f || hw < 0.5f)
        return;
    ra = fm_sqrtf(a);
    for (i = 0; i < NB; i++) {
        uint16_t p[4];
        float u0 = (float)i / NB, u1 = (float)(i + 1) / NB, um = (u0 + u1) * 0.5f, q = 1.0f - um * um;
        e0 = u0 * ra * hw;
        e1 = u1 * ra * hw;
        pat4(cscale(c, a * a * q * q), y, p);
        l0 = (int)fm_floorf(xc - e1 + 0.5f);
        l1 = (int)fm_floorf(xc - e0 + 0.5f);
        r0 = (int)fm_floorf(xc + e0 + 0.5f);
        r1 = (int)fm_floorf(xc + e1 + 0.5f);
        if (i == 0) {                    /* the centre ring is one span */
            span_add4(l0, r1, y, p);
        } else {
            span_add4(l0, l1, y, p);
            span_add4(r0, r1, y, p);
        }
    }
}
static void sparkle(int x, int y, int r, uint16_t c)
{
    int i;
    px_add(x, y, c);
    for (i = 1; i <= r; i++) {
        px_add(x + i, y, c);
        px_add(x - i, y, c);
        px_add(x, y + i, c);
        px_add(x, y - i, c);
    }
}

/* the road's centre on screen at a (fractional) row */
static float center_at(float yf)
{
    int y;
    float t;
    if (yf >= (float)(SD_H - 1))
        return row_cx[SD_H - 1] + (row_cx[SD_H - 1] - row_cx[SD_H - 2]) * (yf - (float)(SD_H - 1));
    if (yf <= (float)(SD_HORIZON + 1))
        return row_cx[SD_HORIZON + 1];
    y = (int)yf;
    t = yf - (float)y;
    return row_cx[y] + (row_cx[y + 1] - row_cx[y]) * t;
}

/* ---------------------------------------------------- particles (sparks) --- */
typedef struct {
    float x, y, vx, vy, life, max;
    uint16_t col;
    uint8_t kind;                        /* 0 sparkle, 1 note, 2 puff, 3 petal */
} part_t;
static part_t parts[NPART];

static void spawn(float x, float y, float vx, float vy, float life, uint16_t col, int kind)
{
    int i, best = 0;
    float least = 1e9f;
    for (i = 0; i < NPART; i++) {
        if (parts[i].life <= 0.0f) {
            best = i;
            break;
        }
        if (parts[i].life < least) {
            least = parts[i].life;
            best = i;
        }
    }
    parts[best].x = x;
    parts[best].y = y;
    parts[best].vx = vx;
    parts[best].vy = vy;
    parts[best].life = parts[best].max = life;
    parts[best].col = col;
    parts[best].kind = (uint8_t)kind;
}

static void parts_draw(float dt)
{
    int i;
    for (i = 0; i < NPART; i++) {
        part_t *p = &parts[i];
        float k;
        if (p->life <= 0.0f)
            continue;
        p->life -= dt;
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        k = p->life / p->max;
        switch (p->kind) {
        case 0:
            sparkle((int)p->x, (int)p->y, k > 0.6f ? 2 : (k > 0.25f ? 1 : 0), blend565(0, p->col, (int)(k * 32.0f)));
            break;
        case 1: {                                            /* a quaver */
            int x = (int)p->x, y = (int)p->y, t = (int)(sd_minf(k * 2.0f, 1.0f) * 32.0f);
            px_blend(x, y, p->col, t);
            px_blend(x + 1, y, p->col, t);
            px_blend(x, y + 1, p->col, t);
            px_blend(x + 1, y + 1, p->col, t);
            px_blend(x + 2, y, p->col, t);
            px_blend(x + 2, y - 1, p->col, t);
            px_blend(x + 2, y - 2, p->col, t);
            px_blend(x + 2, y - 3, p->col, t);
            px_blend(x + 3, y - 3, p->col, t);
            px_blend(x + 4, y - 2, p->col, t);
            p->vx *= 0.98f;
            break;
        }
        case 2:
            gfx_ellipse_blend(p->x, p->y, 1.5f + 5.0f * (1.0f - k), 1.0f + 3.0f * (1.0f - k), p->col, (int)(k * 12.0f));
            break;
        default:
            px_blend((int)p->x, (int)p->y, p->col, (int)(k * 32.0f));
            p->vy += 30.0f * dt;
            break;
        }
    }
}

/* ------------------------------------------------------------------- sky --- */
static void draw_sky(void)
{
    int y;
    uint16_t p[4];
    rgb_t top = L.c[LC_TOP], hor = L.c[LC_HOR];
    for (y = 0; y < SD_HORIZON + 1; y++) {
        float t = (float)y / (float)SD_HORIZON, tt = t * t * (0.35f + 0.65f * t);
        rgb_t c = cmix(top, hor, sd_clampf(tt * 1.15f, 0.0f, 1.0f));
        c = cmix(c, L.fog, L.fog_k * t * t * 0.8f);
        if (L.neon > 0.0f)                                   /* a hot band low in the sky */
            c = cadd(c, cscale(rgbh(0xff3a8a), L.neon * 0.22f * tt * tt * tt));
        pat4(c, y, p);
        span4(0, SD_W, y, p);
    }
}

static void star_pos(uint32_t i, int *x, int *y)
{
    float pan = sd_unit(sd_hash(i * 31u + 7u)) * 1.6f - 0.8f;     /* where its glint sounds */
    *x = 120 + (int)(pan * 137.0f);
    *y = 4 + (int)(sd_hash(i * 17u + 3u) % (uint32_t)(SD_HORIZON - 30));
}

static void draw_stars(const sd_view_t *v)
{
    float vis = L.night * (1.0f - 0.85f * L.rain) * (1.0f - L.fog_k * 0.8f), amt = pf(EL_NIGHT, NGT_STARS);
    float h = hlv(EL_NIGHT);
    uint32_t i, n, s;
    if (vis < 0.02f)
        return;
    n = (uint32_t)(amt * (float)SD_NSTARS + 0.5f);
    for (i = 0; i < n; i++) {
        uint32_t hs = sd_hash(i * 977u + 5u);
        int x, y;
        float b = vis * (0.35f + 0.65f * sd_unit(hs)) * (0.7f + 0.3f * tsin(S.t * (0.3f + sd_unit(hs >> 3)) + sd_unit(hs >> 7)));
        rgb_t c = (hs & 3u) == 0u ? rgbf(0.75f, 0.85f, 1.0f) : (hs & 3u) == 1u ? rgbf(1.0f, 0.92f, 0.8f) : rgbf(1, 1, 1);
        b = sd_minf(b * (1.0f + h), 1.0f);
        star_pos(i, &x, &y);
        px_add(x, y, c565(cscale(c, b)));
        if ((hs & 7u) == 7u)
            sparkle(x, y, 1, c565(cscale(c, b * 0.45f)));
    }
    /* glints: the stars that are ringing */
    for (s = v->amb_i - 8u; s != v->amb_i + 1u; s++) {
        uint32_t star;
        if (sd_star_glint(s, L.night, &star)) {
            float age = (float)(v->amb_i - s) + v->amb_f, k = fm_expf(-age * 0.45f);
            int x, y;
            star_pos(star, &x, &y);
            gfx_glow((float)x, (float)y, 6.0f + 5.0f * k, rgbf(0.6f, 0.75f, 1.0f), 0.5f * k);
            sparkle(x, y, 1 + (int)(4.0f * k), c565(cscale(rgbf(0.9f, 0.95f, 1.0f), 0.4f + 0.6f * k)));
        }
    }
}

static void draw_sun(const sd_view_t *v)
{
    float sx = S.at.sun_x - S.steer * 18.0f, sy = S.at.sun_y, r = 11.0f + 5.0f * L.golden, hs = hlv(EL_SKY);
    rgb_t sun = L.c[LC_SUN];
    int y;
    if (S.at.sun_el < -0.16f)
        goto moon;
    for (y = (int)(sy - r); y <= (int)(sy + r); y++) {
        float dy = ((float)y + 0.5f - sy) / r, w, rel;
        rgb_t c;
        if (dy <= -1.0f || dy >= 1.0f || y >= SD_HORIZON + 1)
            continue;
        rel = (dy + 1.0f) * 0.5f;
        /* the synthwave sun: gaps cut through its lower half */
        if (L.neon > 0.2f && rel > 0.5f) {
            float k = (rel - 0.5f) * 2.0f;
            if (sd_fract(rel * 7.0f) < k * 0.65f * L.neon)
                continue;
        }
        w = r * fm_sqrtf(1.0f - dy * dy);
        c = cmix(cmix(rgbf(1.0f, 1.0f, 0.92f), sun, 0.35f + 0.5f * L.golden),
                 cmix(sun, rgbh(0xff3080), L.neon), rel * (0.3f + 0.7f * sd_maxf(L.golden, L.neon)));
        {
            uint16_t p[4];
            pat4(c, y, p);
            span4((int)(sx - w + 0.5f), (int)(sx + w + 0.5f), y, p);
        }
    }
moon:
    if (S.at.moon_el > -0.1f) {
        float mx = S.at.moon_x - S.steer * 18.0f, my = S.at.moon_y, mr = 8.0f;
        float ph = (float)PV(EL_SKY, SKY_MOON) * 0.25f;   /* 0 new .. 1 full */
        float vis = sd_clampf(1.0f - L.day * 0.75f, 0.0f, 1.0f);
        rgb_t lit = cmix(L.c[LC_TOP], rgbh(0xf4f0dc), vis), dark = cmix(L.c[LC_TOP], rgbh(0x3a405a), vis * 0.5f);
        gfx_glow(mx, my, 22.0f + 12.0f * ph + 10.0f * hs, rgbf(0.55f, 0.6f, 0.8f), (0.1f + 0.2f * ph) * L.night * (1.0f - 0.7f * S.sun_shade) + 0.25f * hs);
        for (y = (int)(my - mr); y <= (int)(my + mr); y++) {
            float dy = ((float)y + 0.5f - my) / mr, w, xt;
            int x;
            if (dy <= -1.0f || dy >= 1.0f || y >= SD_HORIZON + 1)
                continue;
            w = mr * fm_sqrtf(1.0f - dy * dy);
            xt = mx + w * (1.0f - 2.0f * ph);            /* the terminator */
            for (x = (int)(mx - w + 0.5f); x < (int)(mx + w + 0.5f); x++) {
                rgb_t c = ((float)x + 0.5f >= xt) ? lit : dark;
                if (((x * 7 + y * 13) % 23) == 0 && (float)x + 0.5f >= xt)
                    c = cscale(c, 0.85f);                /* a crater or two */
                px(x, y, c565d(c, x, y));
            }
        }
    }
}

/* the sun's light, drawn over the mountains: it spills across the ridges when it is low */
static void draw_sun_glow(const sd_view_t *v)
{
    float sx = S.at.sun_x - S.steer * 18.0f, sy = S.at.sun_y, hs = hlv(EL_SKY);
    if (S.at.sun_el < -0.16f)
        return;
    gfx_glow(sx, sy, 34.0f + 50.0f * L.golden + 55.0f * L.neon + 20.0f * hs,
             cmix(L.c[LC_SUN], rgbh(0xff4fa0), L.neon * 0.6f),
             (0.22f + 0.3f * L.golden + 0.3f * L.neon) * (1.0f - 0.7f * S.sun_shade) * sd_clampf((S.at.sun_el + 0.16f) * 5.0f, 0.0f, 1.0f) +
                 0.15f * v->chord_pulse + 0.3f * hs);
}

static void clouds_gen(void)
{
    sd_rng_t r;
    int i;
    r.s = g_scene.seed ^ 0xC10D5u;
    sd_rand(&r);
    for (i = 0; i < NCLOUD; i++) {
        S.cloud[i].x = sd_randf(&r) * 480.0f;
        S.cloud[i].y = 10.0f + sd_randf(&r) * 70.0f;
        S.cloud[i].w = 26.0f + sd_randf(&r) * 46.0f;
        S.cloud[i].h = sd_rand(&r);
    }
    S.cloud_key = g_scene.seed;
}

static void draw_clouds(void)
{
    float cover = sd_maxf(pf(EL_CLOUDS, CLD_COVER), sd_maxf(L.rain * 0.9f, pf(EL_WEATHER, WEA_STORM)));
    float fluff = pf(EL_CLOUDS, CLD_FLUFF), soft = pf(EL_CLOUDS, CLD_SOFT), h = hlv(EL_CLOUDS);
    int n = (int)(cover * (float)NCLOUD + 0.5f), i, alpha = 30 - (int)(soft * 16.0f);
    float shade = 0.0f, sx = S.at.sun_el > -0.05f ? S.at.sun_x - S.steer * 18.0f : S.at.moon_x - S.steer * 18.0f;
    float sy = S.at.sun_el > -0.05f ? S.at.sun_y : S.at.moon_y;
    rgb_t litc_ = cmix(L.c[LC_CL], rgbf(1, 1, 1), h * 0.5f), shc = L.c[LC_CS];
    if (L.rain > 0.0f || pf(EL_WEATHER, WEA_STORM) > 0.0f) {
        float d = sd_maxf(L.rain, pf(EL_WEATHER, WEA_STORM));
        litc_ = cmix(litc_, cscale(shc, 0.95f), d * 0.6f);
        shc = cscale(shc, 1.0f - 0.45f * d);
    }
    if (L.flash > 0.0f) {
        litc_ = cadd(litc_, cscale(rgbf(0.8f, 0.85f, 1.0f), L.flash));
        shc = cadd(shc, cscale(rgbf(0.5f, 0.55f, 0.8f), L.flash));
    }
    /* far (low) clouds first */
    for (i = 0; i < NCLOUD; i++) {
        int j, np, k;
        float cx, cy, w, sc;
        uint32_t hh;
        uint16_t c_lit, c_sh;
        /* draw order: by height, lowest (farthest) first */
        k = i;
        if (k >= n)
            continue;
        hh = S.cloud[k].h;
        cy = S.cloud[k].y;
        sc = 0.45f + 0.75f * (1.0f - cy / 90.0f);
        w = S.cloud[k].w * sc;
        cx = S.cloud[k].x - S.drift * (0.5f + 0.5f * sc) - S.bg * 0.12f * sc;
        cx -= fm_floorf(cx / 480.0f) * 480.0f;
        cx -= 90.0f;
        if (cx < -w || cx > (float)SD_W + w)
            continue;
        np = 3 + (int)(hh % 3u) + (int)(fluff * 2.0f);
        c_lit = c565(cmix(litc_, L.c[LC_HOR], (1.0f - sc) * 0.35f));
        c_sh = c565(cmix(shc, L.c[LC_HOR], (1.0f - sc) * 0.25f));
        for (j = 0; j < np; j++) {
            float u = np > 1 ? (float)j / (float)(np - 1) : 0.5f, uu = sd_unit(sd_hash(hh + (uint32_t)j * 77u));
            float ox = (u - 0.5f) * w, rx, ry, oy;
            rx = w * (0.2f + 0.14f * uu) * (0.55f + 0.7f * fluff);
            ry = rx * (0.22f + 0.55f * fluff);
            oy = -fm_sinf(3.14159f * u) * ry * 0.9f * fluff;
            gfx_ellipse_blend(cx + ox, cy + oy + ry * 0.3f, rx, ry * 0.85f, c_sh, alpha);
            gfx_ellipse_blend(cx + ox - rx * 0.05f, cy + oy - ry * 0.18f, rx * 0.86f, ry * 0.7f, c_lit, alpha);
            {
                float dx = (sx - (cx + ox)) / rx, dy = (sy - (cy + oy)) / ry;
                if (dx * dx + dy * dy < 1.3f)
                    shade = sd_maxf(shade, (float)alpha / 30.0f);
            }
        }
    }
    S.sun_shade = shade;
}

/* ------------------------------------------------------------- mountains --- */
static void profiles_gen(void)
{
    float shape = pf(EL_MOUNTAINS, MTN_SHAPE);
    int l, k, x;
    for (l = 0; l < 3; l++) {
        sd_rng_t r;
        float a[16], ph[16], mx = 0.0f, mn = 1e9f, env_ph;
        r.s = g_scene.seed ^ (0x9E37u * (uint32_t)(l + 1)) ^ 0x1234u;
        sd_rand(&r);
        for (k = 0; k < 16; k++) {
            a[k] = fm_powf((float)(k + 1), -(2.2f - 1.35f * shape)) * (0.35f + 0.65f * sd_randf(&r));
            ph[k] = sd_randf(&r);
        }
        env_ph = sd_randf(&r);
        for (x = 0; x < 512; x++) {
            float n = 0.0f;
            for (k = 0; k < 16; k++)
                n += a[k] * sintab[((k + 1) * x + (int)(ph[k] * 512.0f)) & 511];
            S.prof[l][x] = n;
            if (sd_absf(n) > mx)
                mx = sd_absf(n);
        }
        for (x = 0; x < 512; x++) {
            float n = S.prof[l][x] / (mx + 1e-6f), round_ = 0.5f + 0.5f * n, ridge = 1.0f - sd_absf(n), v, env;
            ridge = ridge * ridge;
            v = sd_lerp(round_, ridge, shape);
            env = 0.55f + 0.45f * (0.5f + 0.5f * sintab[(x + (int)(env_ph * 512.0f)) & 511]);
            v *= env;
            S.prof[l][x] = v;
        }
        mx = 0.0f;
        mn = 1e9f;
        for (x = 0; x < 512; x++) {
            if (S.prof[l][x] > mx)
                mx = S.prof[l][x];
            if (S.prof[l][x] < mn)
                mn = S.prof[l][x];
        }
        for (x = 0; x < 512; x++)
            S.prof[l][x] = (S.prof[l][x] - mn) / (mx - mn + 1e-6f);
    }
    S.prof_key = g_scene.seed ^ ((uint32_t)PV(EL_MOUNTAINS, MTN_SHAPE) * 7919u);
    S.tbl_pending = 1;
    S.tbl_wait = 0.15f;
}

/* the pads' wavetable: the far ridge's shape, as harmonics (a rounded range sounds soft, a jagged one bright) */
static void pad_table_send(void)
{
    static float tbl[256];
    float mag[25], phs[25], peak = 0.0f;
    int k, x, i;
    const float *p = S.prof[0];
    for (k = 1; k <= 24; k++) {
        float re = 0.0f, im = 0.0f;
        for (x = 0; x < 512; x++) {
            int idx = (k * x) & 511;
            re += p[x] * sintab[(idx + 128) & 511];
            im += p[x] * sintab[idx];
        }
        mag[k] = fm_sqrtf(re * re + im * im) * fm_powf((float)k, 0.55f);
        phs[k] = 0.0f;
        {
            /* the phase, as a fraction of a turn (atan2 without libm) */
            float ax = sd_absf(re), ay = sd_absf(im), a = (ax > ay) ? ay / (ax + 1e-9f) : ax / (ay + 1e-9f);
            float ang = a * (0.1591549f - 0.0447f * (a - 1.0f) * a);   /* approx atan(a) / 2pi on [0, 1] */
            if (ay > ax)
                ang = 0.25f - ang;
            if (re < 0.0f)
                ang = 0.5f - ang;
            if (im < 0.0f)
                ang = -ang;
            phs[k] = ang;
        }
    }
    for (i = 0; i < 256; i++) {
        float s = 0.0f;
        for (k = 1; k <= 24; k++)
            s += mag[k] * sintab[(k * i * 2 + (int)(phs[k] * 512.0f) + 512 * 4) & 511];
        tbl[i] = s;
        if (sd_absf(s) > peak)
            peak = sd_absf(s);
    }
    for (i = 0; i < 256; i++)
        tbl[i] /= (peak + 1e-6f);
    synth_pad_table(tbl);
}

static void draw_mountains(void)
{
    static const float PAR[3] = {0.18f, 0.32f, 0.55f};
    float height = pf(EL_MOUNTAINS, MTN_HEIGHT), snow = pf(EL_MOUNTAINS, MTN_SNOW), h = hlv(EL_MOUNTAINS);
    float H0 = 12.0f + 50.0f * height, Hs[3];
    int layers = PV(EL_MOUNTAINS, MTN_LAYERS) + 1, l, x;
    float sundir = ((S.at.sun_el > -0.1f ? S.at.sun_x : S.at.moon_x) - 120.0f) / 120.0f;
    rgb_t base[3] = {L.c[LC_MF], L.c[LC_MM], L.c[LC_MN]};
    rgb_t rim = cmix(rgbh(0xff40c0), rgbh(0x40e0ff), 0.3f);
    rgb_t snowc = cmix(cmul(rgbh(0xf4f6ff), L.c[LC_AMB]), rgbh(0xffb0d0), L.neon * 0.4f);
    Hs[0] = H0;
    Hs[1] = H0 * 0.6f + 6.0f;
    Hs[2] = H0 * 0.3f + 5.0f;
    for (l = 0; l < layers; l++) {
        float hz = (l == 0 ? 0.62f : l == 1 ? 0.42f : 0.2f) * (0.4f + 0.9f * L.haze) + L.fog_k * (0.75f - 0.2f * (float)l);
        rgb_t dark = cmix(cscale(base[l], 0.72f), L.c[LC_HOR], sd_minf(hz, 0.95f));
        rgb_t lite = cmix(cmix(base[l], L.c[LC_SUN], 0.18f * L.day + 0.25f * L.golden), L.c[LC_HOR], sd_minf(hz * 0.9f, 0.95f));
        rgb_t foot = cmix(dark, L.c[LC_HOR], 0.35f + 0.3f * L.haze);
        rgb_t sn = cmix(snowc, L.c[LC_HOR], sd_minf(hz * 0.8f, 0.9f));
        float sh = S.bg * PAR[l] + (float)(l * 137);
        float snowline = 1.0f - snow * 0.55f;
        uint16_t rimc = c565(cmix(cmix(lite, rim, L.neon * (1.0f - 0.3f * (float)l)), rgbf(1, 1, 1), h * 0.8f));
        int do_rim = (L.neon > 0.08f || h > 0.02f);
        for (x = 0; x < SD_W; x++) {
            float fx = (float)x + sh, fl = fm_floorf(fx), t = fx - fl;
            int i0 = (int)((int32_t)fl & 511), i1 = (i0 + 1) & 511;
            float v = S.prof[l][i0] + (S.prof[l][i1] - S.prof[l][i0]) * t;
            float slope = S.prof[l][(i0 + 3) & 511] - S.prof[l][(i0 - 3) & 511];
            float lightk = sd_clampf(0.5f - slope * Hs[l] * 0.09f * (sundir < 0.0f ? -1.0f : 1.0f) * (0.4f + sd_absf(sundir)), 0.0f, 1.0f);
            float top = (float)SD_HORIZON - v * Hs[l];
            int yt = (int)(top + 0.5f), y, ysnow = -1;
            rgb_t c0 = cmix(dark, lite, lightk);
            float span = (float)SD_HORIZON - top;
            if (l < 2 && v > snowline) {
                float d = (v - snowline) * Hs[l] * 0.9f;
                d += sd_unit(sd_hash((uint32_t)i0 * 3u + (uint32_t)l)) * 2.0f - 1.0f;
                ysnow = yt + (int)d;
            }
            for (y = yt; y <= SD_HORIZON; y++) {
                float k = span > 0.5f ? ((float)y - top) / span : 1.0f;
                rgb_t c = y < ysnow ? cmix(sn, cscale(sn, 0.78f), 1.0f - lightk) : cmix(c0, foot, k * k);
                px(x, y, c565d(c, x, y));
            }
            if (do_rim && yt <= SD_HORIZON)
                px(x, yt, h > 0.02f ? rimc : blend565(g_fb[yt * SD_W + x], rimc, (int)(L.neon * 28.0f)));
        }
    }
}

/* -------------------------------------------------------------- the road --- */
/* where the car is drawn across the screen (it leans a little into the bends) */
static float car_screen_x(void) { return 120.0f + (LANE - CAMX) * SD_FOCAL / SD_ZCAR - S.steer * 3.0f; }

static void draw_ground(const sd_view_t *v, float camx)
{
    int y;
    float x = 0.0f, dx = 0.0f, zprev = 0.0f, xcar;
    rgb_t gra = L.c[LC_GRA], grb = L.c[LC_GRB], road = L.c[LC_ROAD];
    rgb_t red = cmul(rgbh(0xd02828), L.c[LC_AMB]), white = cmul(rgbh(0xe8e8e8), L.c[LC_AMB]);
    rgb_t line = cmul(rgbh(0xf4f4f0), L.c[LC_AMB]), yel = cmul(rgbh(0xf8c838), L.c[LC_AMB]);
    rgb_t grid = cmix(rgbh(0xff40c0), rgbh(0x40d0ff), 0.35f);
    int surface = PV(EL_ROAD, ROAD_SURFACE), prev_band = -1;
    float hr = hlv(EL_ROAD), wet = L.rain, neon = L.neon * (0.5f + 0.5f * pf(EL_SKY, SKY_GLOW));
    float night_l = sd_clampf((L.night - 0.15f) * 1.3f, 0.0f, 1.0f);
    float carx_w = LANE, beam_conv, beam_fix;
    /* at night the markings glow in the headlights a little */
    line = cmix(line, rgbh(0xf4f4f0), night_l * 0.25f);
    red = cmix(red, rgbh(0xff3030), night_l * 0.2f);
    if (hr > 0.0f) {
        line = cmix(line, rgbf(1, 1, 1), hr * 0.6f);
        red = cmix(red, rgbh(0xff6060), hr * 0.6f);
        white = cmix(white, rgbf(1, 1, 1), hr * 0.5f);
    }
    /* depth, segment and the bend's sideways shift of every row */
    for (y = SD_H - 1; y > SD_HORIZON; y--) {
        float z = SD_CAMH * SD_FOCAL / (float)(y - SD_HORIZON);
        float rel = v->road_f - SD_DCAR + z / SD_SEGLEN, fl = fm_floorf(rel);
        uint32_t seg = v->road_i + (uint32_t)(int32_t)fl;
        float fr = rel - fl, c = sd_curve((float)(seg & 0xFFFFFu) + fr) * KC_CURVE;
        if (y < SD_H - 1) {
            float dz = z - zprev;
            dx += c * dz;
            x += dx * dz;
        }
        zprev = z;
        row_z[y] = z;
        row_seg[y] = seg;
        row_fr[y] = fr;
        row_xw[y] = x;
    }
    xcar = row_xw[SD_CARY];
    for (y = SD_H - 1; y > SD_HORIZON; y--)
        row_cx[y] = 120.0f + (row_xw[y] - xcar - camx) * SD_FOCAL / row_z[y];
    /* the headlights: how far the lane centre at the car is from where the car is drawn, and from the screen's centre */
    beam_conv = (row_cx[SD_CARY] + carx_w * SD_FOCAL / SD_ZCAR) - 120.0f;
    beam_fix = car_screen_x() - (row_cx[SD_CARY] + carx_w * SD_FOCAL / SD_ZCAR);
    /* paint, near to far */
    for (y = SD_H - 1; y > SD_HORIZON; y--) {
        float z = row_z[y], s = SD_FOCAL / z, cx = row_cx[y], hw = SD_ROADW * s, rw = hw * 0.13f + 0.5f;
        float fm = fogz(z);
        uint32_t seg = row_seg[y];
        int band = (int)((seg >> 2) & 1u), x0, x1;
        uint16_t pg[4], pr[4], c;
        rgb_t g = band ? gra : cscale(grb, 0.86f), r = (seg & 1u) ? road : cscale(road, 0.93f);
        int under = (seg == v->road_i || seg + 1u == v->road_i);   /* the segment the car is on: it sounds */
        if (surface == SURF_SMOOTH)
            r = cmix(r, L.c[LC_HOR], 0.14f);
        if (wet > 0.0f)
            r = cmix(cscale(r, 1.0f - 0.25f * wet), L.c[LC_HOR], wet * 0.38f * z / (z + 6.0f));
        g = cmix(g, L.fog, fm);
        r = cmix(r, L.fog, fm);
        pat4(g, y, pg);
        pat4(r, y, pr);
        /* grass, then the road over it */
        span4(0, SD_W, y, pg);
        x0 = (int)(cx - hw + 0.5f);
        x1 = (int)(cx + hw + 0.5f);
        span4(x0, x1, y, pr);
        /* the neon hour draws the grid of an 80s horizon into the grass */
        if (neon > 0.05f) {
            int gb = (int)(seg >> 2), k;
            uint16_t gc = c565(cmix(g, grid, neon * 0.75f * (1.0f - fm)));
            if (prev_band >= 0 && gb != prev_band) {
                gfx_hspan(0, (int)(cx - hw - rw), y, gc);
                gfx_hspan((int)(cx + hw + rw) + 1, SD_W, y, gc);
            }
            prev_band = gb;
            for (k = 0; k < 6; k++) {
                float xw = SD_ROADW + 0.45f + (float)k * 0.95f;
                px((int)(cx - xw * s), y, gc);
                px((int)(cx + xw * s), y, gc);
            }
        }
        /* surface texture */
        if (hw > 3.0f && surface != SURF_SMOOTH) {
            int n = surface == SURF_GRAVEL ? (int)(hw * 0.35f) : surface == SURF_ASPHALT ? (int)(hw * 0.08f) : 0, i;
            uint16_t dk = c565(cscale(r, 0.8f)), lt = c565(cmix(r, rgbf(1, 1, 1), 0.12f));
            for (i = 0; i < n; i++) {
                uint32_t hh = sd_hash3(seg, (uint32_t)i, (uint32_t)(row_fr[y] * 6.0f));
                px(x0 + (int)(sd_unit(hh) * (float)(x1 - x0)), y, (hh & 1u) ? dk : lt);
            }
            if (surface == SURF_BRICK) {
                int edge = (y < SD_H - 1 && row_seg[y + 1] != seg) || (y < SD_H - 1 && (row_fr[y] >= 0.5f) != (row_fr[y + 1] >= 0.5f));
                if (edge)
                    gfx_hspan(x0, x1, y, dk);
                else {
                    float off = (row_fr[y] >= 0.5f) ? 0.125f : 0.0f;
                    for (i = 0; i < 8; i++)
                        px((int)(cx - hw + (((float)i / 8.0f) + off) * 2.0f * hw), y, dk);
                }
            }
        }
        /* the rumble strips: red where the bass plays, white between */
        {
            rgb_t rc = sd_bass_at(seg) ? red : ((seg & 1u) ? white : cscale(white, 0.82f));
            if (under && sd_bass_at(seg))
                rc = cmix(rc, rgbh(0xff8080), 0.5f);
            c = c565(cmix(rc, L.fog, fm));
            gfx_hspan((int)(cx - hw - rw + 0.5f), x0, y, c);
            gfx_hspan(x1, (int)(cx + hw + rw + 0.5f), y, c);
        }
        /* the centre line: a dash where a hi-hat plays, yellow and doubled for an open one */
        {
            uint32_t hat = sd_hat_at(seg);
            if (hat && row_fr[y] < 0.58f) {
                float lw = sd_maxf(hw * 0.03f, 0.6f);
                rgb_t lc = (hat & 0x80u) ? yel : line;
                if (under)
                    lc = cmix(lc, rgbf(1, 1, 1), 0.6f);
                c = c565(cmix(lc, L.fog, fm));
                if (hat & 0x80u) {
                    gfx_hspan((int)(cx - lw * 2.2f), (int)(cx - lw * 0.9f) + 1, y, c);
                    gfx_hspan((int)(cx + lw * 0.9f), (int)(cx + lw * 2.2f) + 1, y, c);
                } else {
                    gfx_hspan((int)(cx - lw + 0.5f), (int)(cx + lw + 0.5f) + 1, y, c);
                }
            }
        }
        /* streetlamps' pools of light */
        if (L.night > 0.1f && PV(EL_NIGHT, NGT_LAMPS)) {
            int d;
            for (d = -3; d <= 3; d++) {
                uint32_t ls = seg + (uint32_t)d;
                if (sd_lamp_at(ls)) {
                    /* a round pool on the ground under the lamp's head, brightest in the middle */
                    float du = ((float)(int32_t)(seg - ls) + row_fr[y] - 0.2f) / 2.7f, a = 1.0f - du * du;
                    if (a > 0.0f) {
                        float lx = cx + SD_ROADW * 0.62f * s;
                        glow_row(lx, SD_ROADW * 1.6f * s, y, cscale(L.lamp, 0.42f * L.night * (1.0f - fm)), a);
                    }
                }
            }
        }
        /* our headlights */
        /* two cones, one from each lamp, widening ahead and meeting far off */
        /* they start at the car's nose (hidden under it) and follow the road, but stay lined up with the car on
         * screen instead of sliding toward the camera's vanishing point, which sits left of the car */
        if (L.night > 0.08f && z > SD_ZCAR + 0.2f && z < SD_ZCAR + 3.6f) {
            float d = z - SD_ZCAR - 0.2f, dz = d / 3.4f, k = (1.0f - dz), w = (0.02f + d * 0.24f) * s;
            float shift = beam_fix + beam_conv * (1.0f - SD_ZCAR / z) * 0.8f;
            uint16_t pc[4], pm[4], po[4];
            int side;
            k = k * sd_minf(d * 4.0f, 1.0f) * L.night * 0.36f;
            pat4(cscale(rgbh(0xfff2d0), k), y, pc);
            pat4(cscale(rgbh(0xfff2d0), k * 0.5f), y, pm);
            pat4(cscale(rgbh(0xffe8c0), k * 0.2f), y, po);
            for (side = -1; side <= 1; side += 2) {
                float bx = cx + shift + (carx_w + 0.13f * (float)side + d * 0.26f * (float)side) * s;
                span_add4((int)(bx - w * 0.45f), (int)(bx + w * 0.45f), y, pc);
                span_add4((int)(bx - w), (int)(bx - w * 0.45f), y, pm);
                span_add4((int)(bx + w * 0.45f), (int)(bx + w), y, pm);
                span_add4((int)(bx - w * 1.5f), (int)(bx - w), y, po);
                span_add4((int)(bx + w), (int)(bx + w * 1.5f), y, po);
            }
        }
    }
}

/* ---------------------------------------------------- roadside objects --- */
/* the props' size near the camera: they grow as they come closer, but not without limit (true perspective makes the
 * nearest ones balloon as they slide off the edge of the screen) */
static inline float psc(float sc) { return sc < 60.0f ? sc : 60.0f + (sc - 60.0f) * 0.25f; }
static inline float rail_w(float post_px) { return sd_clampf(post_px * 0.06f, 1.0f, 2.6f); }

/* a rail: a line whose thickness goes from w0 at one end to w1 at the other */
static void rail(float x0, float y0, float w0, float x1, float y1, float w1, uint16_t c)
{
    float dx = x1 - x0, dy = y1 - y0;
    int n = (int)(sd_maxf(sd_absf(dx), sd_absf(dy)) + 1.0f), i, j;
    if (n > 400)
        n = 400;
    for (i = 0; i <= n; i++) {
        float t = (float)i / (float)n, x = x0 + dx * t, y = y0 + dy * t, w = w0 + (w1 - w0) * t;
        int h = (int)(w + 0.5f);
        if (h < 1)
            h = 1;
        for (j = 0; j < h; j++)
            px((int)x, (int)y - h / 2 + j, c);
    }
}
typedef struct {
    float z;
    uint32_t col;
} onc_t;

static void post_pal(int style, float fm, float h)
{
    static const uint32_t P[4][4] = {
        {0xb07a4a, 0x80562e, 0x4e3218, 0x2a1a10},            /* wood */
        {0xd8e0e8, 0x8e9aa8, 0x4a525e, 0x303840},            /* steel */
        {0xd0c8b8, 0xa0988a, 0x625c52, 0x403c36},            /* stone */
        {0x404050, 0x303040, 0x202028, 0x101018},            /* neon */
    };
    rgb_t w = rgbf(1, 1, 1);
    PSET('L', cmix(litc(P[style][0], fm), w, h * 0.5f));
    PSET('B', cmix(litc(P[style][1], fm), w, h * 0.4f));
    PSET('D', cmix(litc(P[style][2], fm), w, h * 0.3f));
    PSET('k', cmix(litc(P[style][3], fm), w, h * 0.3f));
    {
        rgb_t n = cmix(rgbh(0x30f0ff), rgbh(0xff40d0), sd_clampf(L.neon + L.night * 0.5f, 0.0f, 1.0f));
        PSET('N', cmix(cmix(cscale(n, 0.5f + 0.5f * L.night), w, h * 0.4f), L.fog, fm * 0.5f));
        PSET('W', cmix(rgbf(0.9f, 1.0f, 1.0f), L.fog, fm * 0.5f));
    }
}

static void flower_pal(int kind, float fm, float h, float lamp)
{
    static const uint32_t P[5][3] = {
        {0xf8f8f0, 0xe0d8f0, 0xf8d030}, {0xf04060, 0xc02848, 0xf8c030}, {0x6a88f8, 0x4058c8, 0xc0d0ff},
        {0xf8c820, 0xe0a010, 0x6a3a10}, {0xa878e8, 0x8050c0, 0xc0a0f0},
    };
    rgb_t w = rgbf(1, 1, 1), extra = cscale(L.lamp, lamp);
    PSET('P', cmix(cadd(litc(P[kind][0], fm), extra), w, h * 0.5f));
    PSET('Q', cmix(cadd(litc(P[kind][1], fm), extra), w, h * 0.4f));
    PSET('c', cadd(litc(P[kind][2], fm), extra));
    PSET('g', cadd(litc(0x3a8a30, fm), cscale(extra, 0.5f)));
}

static void draw_objects(const sd_view_t *v)
{
    int32_t d;
    onc_t onc[8];
    int nonc = 0, oi = 0, style = PV(EL_FENCE, FEN_STYLE);
    float hf = hlv(EL_FENCE), hfl = hlv(EL_FLOWERS), ht = hlv(EL_TRAFFIC), hn = hlv(EL_NIGHT);
    float fl_h = 0.2f + 0.18f * pf(EL_FLOWERS, FLO_HEIGHT), breeze = pf(EL_FLOWERS, FLO_BREEZE) * (0.4f + L.wind);
    float prev_px = 0, prev_py = 0, prev_ph = 0;
    int have_prev = 0;
    uint32_t b0 = (v->road_i >> 4) - 1u, b;
    const sd_sprite_t *post = style == STYLE_STEEL ? &SPR_POST_STEEL : style == STYLE_STONE ? &SPR_POST_STONE
                              : style == STYLE_NEON ? &SPR_POST_NEON : &SPR_POST_WOOD;
    float post_h = style == STYLE_STONE ? 0.24f : style == STYLE_STEEL ? 0.38f : 0.46f;
    static const uint32_t ONC_COL[6] = {0xd0d0d8, 0x3060c0, 0xc03030, 0xf0c040, 0x303038, 0x30a070};
    /* the cars coming the other way: they close at twice our speed */
    for (b = b0; b != b0 + 6u; b++) {
        uint32_t meet, col;
        if (sd_oncoming(b, &meet, &col)) {
            float z = SD_ZCAR + 2.0f * ((float)(int32_t)(meet - v->road_i) - v->road_f) * SD_SEGLEN;
            if (z > 0.35f && z < SD_ZCAR + (float)DRAW_SEGS * SD_SEGLEN && nonc < 8) {
                int i = nonc++;
                while (i > 0 && onc[i - 1].z < z) {      /* farthest first */
                    onc[i] = onc[i - 1];
                    i--;
                }
                onc[i].z = z;
                onc[i].col = ONC_COL[col % 6u];
            }
        }
    }
    for (d = DRAW_SEGS; d >= -3; d--) {
        uint32_t s = v->road_i + (uint32_t)d, kv;
        float z = SD_ZCAR + ((float)d - v->road_f) * SD_SEGLEN, sc, yf, cx, fm;
        sd_flower_t fw;
        int side;
        /* any oncoming car farther than this segment */
        while (oi < nonc && onc[oi].z >= z) {
            float zc = onc[oi].z, scc = SD_FOCAL / zc, ycc = (float)SD_HORIZON + SD_CAMH * scc;
            float xc = center_at(ycc) - LANE * scc, fmc = fogz(zc), wpx = 0.5f * scc, hpx = wpx * 11.0f / 20.0f;
            rgb_t body = litc(onc[oi].col, fmc);
            body = cmix(body, rgbf(1, 1, 1), ht * 0.5f);
            PSET('B', body);
            PSET('k', litc(0x141418, fmc));
            PSET('g', cmix(cmix(rgbh(0x203040), L.c[LC_TOP], 0.4f), L.fog, fmc));
            PSET('G', cmix(cmix(rgbh(0x8090a8), L.c[LC_HOR], 0.4f), L.fog, fmc));
            PSET('c', litc(0x282828, fmc));
            PSET('t', litc(0x101010, fmc));
            PSET('H', emitc(L.night > 0.2f ? 0xfff8d8 : 0xe0e0d0, fmc));
            if (hpx < 2.0f)
                px((int)xc, (int)ycc - 1, pal['B']);
            else {
                gfx_sprite(&SPR_ONC, (int)(xc - wpx * 0.25f), (int)ycc, (int)(wpx * 0.5f + 0.5f), (int)(hpx + 0.5f), pal, 0);
                gfx_sprite(&SPR_ONC, (int)(xc + wpx * 0.25f), (int)ycc, (int)(wpx * 0.5f + 0.5f), (int)(hpx + 0.5f), pal, 1);
            }
            if (L.night > 0.15f) {                       /* headlights */
                float k = L.night * (1.0f - fmc) * sd_minf(0.25f + wpx * 0.08f, 1.0f);
                gfx_glow(xc - wpx * 0.36f, ycc - hpx * 0.45f, 3.0f + wpx * 0.5f, rgbf(1.0f, 0.95f, 0.8f), 0.8f * k);
                gfx_glow(xc + wpx * 0.36f, ycc - hpx * 0.45f, 3.0f + wpx * 0.5f, rgbf(1.0f, 0.95f, 0.8f), 0.8f * k);
            }
            oi++;
        }
        if (z < 0.3f)
            continue;
        sc = SD_FOCAL / z;
        yf = (float)SD_HORIZON + SD_CAMH * sc;
        cx = center_at(yf);
        fm = fogz(z);
        /* grass tufts */
        for (side = 0; side < 2; side++) {
            uint32_t h = sd_hash3(s, (uint32_t)side + 40u, g_scene.seed);
            if ((h & 3u) == 0u) {
                float xw = SD_ROADW * 1.2f + 0.15f + sd_unit(h >> 4) * 2.6f, sx = cx + (side ? xw : -xw) * sc;
                float th = 0.09f * sc;
                if (th < 1.5f)
                    continue;
                PSET('g', litc(0x2e6a28, fm));
                PSET('G', litc(0x4a9038, fm));
                gfx_sprite(&SPR_TUFT, (int)sx, (int)yf, (int)(th * 1.3f + 0.5f), (int)(th + 0.5f), pal, (int)(h >> 9) & 1);
            }
        }
        /* flowers: each one a bell, its pitch rising with its distance from the road */
        for (side = 0; side < 2; side++)
            if (sd_flower_at(s, side, &fw)) {
                float xw = SD_ROADW * 1.22f + 0.25f + fw.lat * 1.4f, sx = cx + (side ? xw : -xw) * sc;
                float fh = fl_h * (0.85f + 0.3f * fw.vel) * sc, sway;
                float lamp = 0.0f;
                if (L.night > 0.1f) {                    /* lit by a lamp, or our headlights */
                    if (side && (sd_lamp_at(s) || sd_lamp_at(s - 1u) || sd_lamp_at(s + 1u)))
                        lamp += 0.35f * L.night;
                    if (z < SD_ZCAR + 10.0f)
                        lamp += 0.15f * L.night * (1.0f - (z - SD_ZCAR) / 10.0f);
                }
                flower_pal(fw.kind, fm, hfl, lamp);
                if (fh < 2.2f) {
                    px((int)sx, (int)yf - 1, pal['P']);
                    continue;
                }
                sway = tsin(S.t * 0.5f + (float)(s & 63u) * 0.13f) * breeze * fh * 0.25f;
                gfx_sprite(&SPR_FLOWER[fw.kind], (int)(sx + sway), (int)yf, (int)(fh * 5.0f / 7.0f + 0.5f), (int)(fh + 0.5f), pal, (int)(s & 1u));
                if (hfl > 0.02f)
                    gfx_glow(sx + sway, yf - fh * 0.8f, 2.0f + fh * 0.4f, rgbf(1, 1, 0.9f), hfl * 0.3f);
            }
        /* the fence: a post on the left wherever a kick drum plays, rails between them */
        if ((kv = sd_kick_at(s)) != 0) {
            float xw = SD_ROADW * 1.2f, sx = cx - xw * sc, ph = post_h * psc(sc), pw = ph * (float)post->w / (float)post->h;
            post_pal(style, fm, hf);
            /* the rails first, so the post stands in front of them; thin, and only a little thicker up close */
            if (have_prev && (style == STYLE_WOOD || style == STYLE_STEEL)) {
                uint16_t rc = style == STYLE_WOOD ? pal['L'] : pal['B'];
                rail(prev_px, prev_py - prev_ph * 0.62f, rail_w(prev_ph), sx, yf - ph * 0.62f, rail_w(ph), rc);
                if (style == STYLE_WOOD)
                    rail(prev_px, prev_py - prev_ph * 0.3f, rail_w(prev_ph), sx, yf - ph * 0.3f, rail_w(ph), pal['B']);
            }
            if (ph < 2.0f)
                px((int)sx, (int)yf - 1, pal['B']);
            else
                gfx_sprite(post, (int)sx, (int)yf, (int)sd_maxf(pw, 1.0f), (int)(ph + 0.5f), pal, 0);
            if (style == STYLE_NEON && L.night + L.neon > 0.2f)
                gfx_glow(sx, yf - ph * 0.5f, 2.0f + ph * 0.35f, cmix(rgbh(0x30f0ff), rgbh(0xff40d0), L.neon),
                         0.35f * (L.night + L.neon) * (1.0f - fm));
            prev_px = sx;
            prev_py = yf;
            prev_ph = ph;
            have_prev = 1;
        }
        /* small stakes: the ghost notes and fills */
        if ((kv = sd_ghost_at(s)) != 0) {
            float xw = SD_ROADW * 1.12f, sx = cx - xw * sc, ph = 0.16f * psc(sc);
            post_pal(STYLE_WOOD, fm, hf);
            if (ph >= 2.0f)
                gfx_sprite(&SPR_STAKE, (int)sx, (int)yf, (int)sd_maxf(ph * 0.33f, 1.0f), (int)(ph + 0.5f), pal, 0);
        }
        /* white markers on the right wherever the snare (or a clap) plays */
        if ((kv = sd_snare_at(s)) != 0) {
            float xw = SD_ROADW * 1.16f, sx = cx + xw * sc, ph = 0.34f * psc(sc);
            rgb_t w = rgbf(1, 1, 1);
            PSET('W', cmix(litc((kv & 0x100u) ? 0xf0e8d0 : 0xf0f0f0, fm), w, hf * 0.5f));
            PSET('D', litc(0x707078, fm));
            PSET('k', litc(0x181818, fm));
            PSET('R', cmix(cadd(litc(0xe02020, fm), cscale(rgbh(0xff3030), L.night * 0.7f * (1.0f - fm))), w, hf * 0.3f));
            if (ph < 2.0f)
                px((int)sx, (int)yf - 1, pal['W']);
            else
                gfx_sprite(&SPR_MARK, (int)sx, (int)yf, (int)sd_maxf(ph * 0.25f, 1.0f), (int)(ph + 0.5f), pal, 0);
        }
        /* streetlamps */
        if (sd_lamp_at(s)) {
            float xw = SD_ROADW * 1.45f, sx = cx + xw * sc, ph = 2.1f * sc, arm = 0.6f * sc;
            float lw = sd_maxf(0.05f * sc, 1.0f);
            uint16_t pc = c565(cmix(litc(0x50586a, fm), rgbf(1, 1, 1), hn * 0.4f));
            if (ph >= 3.0f) {
                gfx_line_thick(sx, yf, sx, yf - ph, lw, pc);
                gfx_line_thick(sx, yf - ph, sx - arm, yf - ph - arm * 0.15f, lw, pc);
                gfx_rect((int)(sx - arm - lw * 1.5f), (int)(yf - ph - arm * 0.15f), (int)(lw * 3.0f) + 1, (int)(lw * 1.2f) + 1,
                         L.night > 0.1f ? c565(emitc(0xfff0d0, fm)) : pc);
            } else {
                px((int)sx, (int)(yf - ph), pc);
            }
            if (L.night > 0.08f)
                gfx_glow(sx - arm, yf - ph + lw, 3.0f + 0.5f * sc, L.lamp, (0.5f + hn * 0.5f) * L.night * (1.0f - fm * 0.8f));
        }
    }
}

/* ---------------------------------------------------------------- birds --- */
static void draw_birds(const sd_view_t *v)
{
    uint32_t slot = v->amb_i >> 5, j;
    sd_flock_t f;
    float t, x0, ht = hlv(EL_TRAFFIC);
    uint16_t c;
    if (!sd_flock(slot, &f))
        return;
    t = ((float)(v->amb_i & 31u) + v->amb_f) / 32.0f;
    x0 = f.dir ? 250.0f - 280.0f * t : -10.0f + 280.0f * t;
    c = c565(cmix(cmix(cmix(rgbh(0x202030), rgbh(0x3a1838), L.neon), rgbh(0x9098b0), L.night * 0.5f), rgbf(1, 1, 1), ht * 0.7f));
    PSET('b', c565_rgb(c));
    for (j = 0; j < f.n; j++) {
        float back = (float)((j + 1) / 2) * 7.0f, bx = x0 + (f.dir ? back : -back);
        float by = f.y + (float)((j + 1) / 2) * ((j & 1u) ? -3.0f : 3.0f) + tsin(S.t * 0.4f + (float)j * 0.3f) * 2.0f;
        int frame = (int)(S.t * 6.0f + (float)j * 0.7f) & 1;
        gfx_sprite(&SPR_BIRD[frame], (int)bx, (int)by + 3, 5, 3, pal, 0);
    }
    /* the one singing */
    {
        uint32_t s;
        for (s = v->amb_i - 2u; s != v->amb_i + 1u; s++)
            if ((s >> 5) == slot && sd_chirp(slot, s & 31u)) {
                float age = (float)(v->amb_i - s) + v->amb_f;
                if (age < 2.5f)
                    sparkle((int)x0 + (f.dir ? -2 : 2), (int)f.y - 3, 1 + (int)(2.0f * (1.0f - age / 2.5f)),
                            c565(cscale(rgbf(1.0f, 0.95f, 0.7f), 1.0f - age / 2.5f)));
            }
    }
}

/* -------------------------------------------------------------- weather --- */
static void draw_rain(void)
{
    int n = (int)(L.rain * 120.0f), i;
    float slant = 0.15f + 0.55f * L.wind;
    uint16_t c = c565(cmix(rgbh(0xa8b8d0), L.c[LC_AMB], 0.4f));
    for (i = 0; i < n; i++) {
        uint32_t h = sd_hash((uint32_t)i * 131u + 17u);
        float sp = 1.6f + sd_unit(h >> 4) * 0.8f, y = sd_fract(S.t * sp * 0.9f + sd_unit(h >> 12)) * 270.0f - 15.0f;
        float x = (float)(h % 300u) - 30.0f - y * slant + sd_fract(S.t * 0.07f) * 0.0f;
        int k, len = 5 + (int)(h >> 28) / 4;
        for (k = 0; k < len; k++)
            px_blend((int)(x + (float)k * slant + 0.5f), (int)y - k, c, 18 - k * 2);   /* the trail, up the way it came */
    }
}

static void draw_lightning(const sd_view_t *v)
{
    uint32_t bar = v->amb_i >> 4, b, st;
    for (b = bar - 1u; b != bar + 1u; b++)
        if (sd_lightning(b, &st) && (int32_t)(v->amb_i - st) >= 0) {
            float age = (float)(v->amb_i - st) + v->amb_f;
            if (age < 1.6f) {
                uint32_t h = sd_hash(st);
                float x = 30.0f + (float)(h % 180u), y = 12.0f;
                int k;
                uint16_t c = c565(rgbf(0.95f, 0.95f, 1.0f));
                for (k = 0; k < 9; k++) {
                    float nx = x + sd_bi(sd_hash(h + (uint32_t)k)) * 9.0f, ny = y + 9.0f + sd_unit(sd_hash(h * 3u + (uint32_t)k)) * 5.0f;
                    gfx_line_thick(x, y, nx, ny, 2.0f, c);
                    x = nx;
                    y = ny;
                    if (y > (float)SD_HORIZON - 25.0f)
                        break;
                }
            }
        }
    if (L.flash > 0.05f) {                                   /* the whole world lights up */
        int i, t = (int)(L.flash * 9.0f);
        uint16_t w = c565(rgbf(0.85f, 0.88f, 1.0f));
        for (i = 0; i < SD_W * SD_H; i++)
            g_fb[i] = blend565(g_fb[i], w, t);
    }
}

static void draw_wind_streaks(float amount)
{
    int i;
    uint16_t c = c565(cmix(L.c[LC_HOR], rgbf(1, 1, 1), 0.5f));
    for (i = 0; i < 10; i++) {
        uint32_t h = sd_hash((uint32_t)i * 71u + 3u);
        float y = 20.0f + (float)(h % 190u), x = sd_fract(S.t * (0.6f + sd_unit(h >> 8) * 0.6f) + sd_unit(h >> 16)) * 320.0f - 40.0f;
        int k, len = 14 + (int)(h >> 27);
        for (k = 0; k < len; k++)
            px_blend((int)x - k, (int)y, c, (int)(amount * (float)(len - k) * 20.0f / (float)len));
    }
}

static void draw_speed_lines(float amount)
{
    int i;
    uint16_t c = c565(rgbf(1, 1, 1));
    for (i = 0; i < 14; i++) {
        uint32_t h = sd_hash((uint32_t)i * 53u + 9u);
        float ang = sd_unit(h) * 6.2831853f, r0 = sd_fract(S.t * 1.4f + sd_unit(h >> 10)) * 170.0f + 40.0f;
        float dx = fm_cosf(ang), dy = fm_sinf(ang);
        int k;
        for (k = 0; k < 18; k++)
            px_blend((int)(120.0f + dx * (r0 + (float)k)), (int)((float)SD_HORIZON + dy * (r0 + (float)k) * 0.8f), c,
                     (int)(amount * 14.0f));
    }
}

/* ---------------------------------------------------------------- the car --- */
static void draw_car(const sd_view_t *v)
{
    static const uint32_t BODY[COL_N] = {0xd82828, 0xf07818, 0xf0c820, 0x30b048, 0x20b0a8, 0x2858d8, 0x8838c8, 0xe8e8f0, 0x2a2a34};
    int col = PV(EL_CAR, CAR_COLOR);
    float h = hlv(EL_CAR), kick = 0.0f, carx, bounce;
    uint32_t d;
    int by;
    rgb_t base = rgbh(BODY[sd_clampi(col, 0, COL_N - 1)]), amb = L.c[LC_AMB], w = rgbf(1, 1, 1);
    rgb_t sky = L.c[LC_TOP], tail;
    /* the kick drum bounces the suspension */
    for (d = 0; d < 3u; d++)
        if (sd_kick_at(v->road_i - d)) {
            kick = sd_maxf(kick, 1.0f - ((float)d + v->road_f) / 1.6f);
            break;
        }
    bounce = kick > 0.45f ? 1.0f : 0.0f;
    carx = car_screen_x();
    by = 230 + (int)bounce;
    if (h > 0.0f)
        gfx_glow(carx, (float)by - 12.0f, 46.0f, rgbf(1.0f, 0.95f, 0.85f), h * 0.35f);
    /* its shadow */
    gfx_ellipse_blend(carx, (float)by - 1.0f, 33.0f, 3.5f, c565(cscale(L.c[LC_ROAD], 0.35f)), 20);
    PSET('k', cmul(rgbh(0x101014), amb));
    PSET('L', cmix(cmix(cmul(cmix(base, w, 0.35f), amb), rgbh(0xff60c0), L.neon * 0.35f), w, h * 0.3f));
    PSET('B', cmix(cmul(base, amb), w, h * 0.2f));
    PSET('D', cmul(cscale(base, 0.55f), amb));
    PSET('g', cmix(cmul(rgbh(0x1a2030), amb), sky, 0.35f));
    PSET('G', cmix(cmix(cmul(rgbh(0x1a2030), amb), sky, 0.35f), w, 0.45f * (0.3f + 0.7f * L.day) + 0.2f * L.neon));
    tail = cmix(rgbh(0x901414), rgbh(0xff4848), 0.35f + 0.65f * sd_maxf(v->lead_pulse, L.night * 0.5f));
    PSET('r', cscale(tail, 0.7f));
    PSET('R', tail);
    PSET('c', cmul(rgbh(0x222226), amb));
    PSET('p', cmul(rgbh(0xe0e0d0), cadd(amb, rgbf(0.2f, 0.2f, 0.2f))));
    PSET('P', cmul(rgbh(0x303040), amb));
    PSET('t', cmul(rgbh(0x141414), amb));
    PSET('T', cmul(rgbh(0x34343a), amb));
    PSET('x', cmul(rgbh(0x58585e), amb));
    gfx_sprite_mirror(&SPR_CAR, (int)carx, by, pal, -S.steer * 3.0f);
    /* the tail lights shine with the melody */
    if (L.night > 0.1f || v->lead_pulse > 0.05f) {
        float k = 0.25f * L.night + 0.5f * v->lead_pulse;
        gfx_glow(carx - 24.0f, (float)by - 12.0f, 7.0f + 6.0f * v->lead_pulse, rgbf(1.0f, 0.15f, 0.1f), k);
        gfx_glow(carx + 24.0f, (float)by - 12.0f, 7.0f + 6.0f * v->lead_pulse, rgbf(1.0f, 0.15f, 0.1f), k);
    }
    /* exhaust */
    {
        float eng = pf(EL_DRIVE, DRV_ENGINE) * (0.3f + 0.7f * v->drive);
        if (sd_unit(sd_hash((uint32_t)(S.t * 60.0f) * 7u)) < eng * 0.35f)
            spawn(carx - 15.5f, (float)by - 3.0f, -6.0f - 10.0f * sd_unit(sd_hash((uint32_t)(S.t * 977.0f))), 6.0f, 0.7f,
                  c565(cmul(rgbh(0xb0b0b8), amb)), 2);
    }
    /* the keys you play rise from the car as notes */
    if (v->player_n != S.last_player) {
        uint32_t n = v->player_n - S.last_player;
        if (n > 4u)
            n = 4u;
        while (n--) {
            uint32_t hh = sd_hash(v->player_n * 13u + n);
            spawn(carx - 8.0f + (float)(hh % 16u), (float)by - 36.0f, sd_bi(hh >> 8) * 18.0f, -38.0f - 10.0f * sd_unit(hh >> 4),
                  1.6f, c565(cmix(base, w, 0.45f)), 1);
        }
        S.last_player = v->player_n;
    }
}

/* the flowers' bells: sparks where they pass the car */
static void flower_sparks(const sd_view_t *v)
{
    uint32_t s;
    if (!S.primed) {
        S.last_road = v->road_i;
        S.last_player = v->player_n;
        S.primed = 1;
        return;
    }
    if ((int32_t)(v->road_i - S.last_road) > 8 || (int32_t)(v->road_i - S.last_road) < 0)
        S.last_road = v->road_i;
    for (s = S.last_road + 1u; (int32_t)(v->road_i - s) >= 0; s++) {
        int side;
        sd_flower_t fw;
        for (side = 0; side < 2; side++)
            if (sd_flower_at(s, side, &fw)) {
                static const uint32_t PET[5] = {0xfffff0, 0xff6080, 0x90a8ff, 0xffd840, 0xc090ff};
                float x = side ? 226.0f - fw.lat * 18.0f : 14.0f + fw.lat * 18.0f;
                int k;
                for (k = 0; k < 3; k++) {
                    uint32_t hh = sd_hash3(s, (uint32_t)side, (uint32_t)k);
                    spawn(x + sd_bi(hh) * 6.0f, 214.0f - fw.lat * 30.0f + sd_bi(hh >> 8) * 6.0f, (side ? -1.0f : 1.0f) * (8.0f + 14.0f * sd_unit(hh >> 3)),
                          -22.0f - 30.0f * sd_unit(hh >> 12), 0.5f + 0.5f * fw.vel, c565(rgbh(PET[fw.kind % 5u])), 0);
                }
            }
    }
    S.last_road = v->road_i;
}

/* --------------------------------------------------------------- public --- */
void scene_init(void)
{
    int i;
    sd_memset(&S, 0, sizeof S);
    sd_memset(parts, 0, sizeof parts);
    for (i = 0; i < 512; i++)
        sintab[i] = fm_sin_turns((float)i / 512.0f);
    profiles_gen();
    clouds_gen();
}

float scene_sun_shade(void) { return S.sun_shade; }
void scene_atmos(sd_atmos_t *a) { *a = S.at; }

#ifdef SD_PROFILE
long long sd_gprof[12];
long long sd_prof_now(void);
#define GPROF(k, x) do { long long t_ = sd_prof_now(); x; sd_gprof[k] += sd_prof_now() - t_; } while (0)
#else
#define GPROF(k, x) x
#endif
void scene_draw(const sd_view_t *v)
{
    float dt = sd_clampf(v->dt, 0.0f, 0.1f), curve, camx;
    uint32_t key = g_scene.seed ^ ((uint32_t)PV(EL_MOUNTAINS, MTN_SHAPE) * 7919u);
    V = v;
    S.t = v->t;
    if (key != S.prof_key)
        profiles_gen();
    if (S.tbl_pending && (S.tbl_wait -= dt) <= 0.0f && !synth_pad_table_busy()) {
        pad_table_send();
        S.tbl_pending = 0;
    }
    if (S.cloud_key != g_scene.seed)
        clouds_gen();
    light_update(v);
    /* the bend under the car turns the world: the background slides, the car leans */
    curve = sd_curve((float)(v->road_i & 0xFFFFFu) + v->road_f);
    S.steer += (curve - S.steer) * sd_clampf(dt * 4.0f, 0.0f, 1.0f);
    S.bg += S.steer * v->road_rate * dt * 2.4f;
    S.bg -= fm_floorf(S.bg / 4096.0f) * 4096.0f;
    S.drift += dt * (1.0f + 11.0f * pf(EL_CLOUDS, CLD_DRIFT)) * (0.6f + 0.8f * L.wind);
    S.drift -= fm_floorf(S.drift / 480.0f) * 480.0f;
    camx = CAMX - S.steer * 0.14f;

    GPROF(0, draw_sky());
    GPROF(1, draw_stars(v));
    GPROF(1, draw_sun(v));
    GPROF(2, draw_clouds());
    GPROF(1, draw_birds(v));
    GPROF(3, draw_mountains());
    GPROF(4, draw_sun_glow(v));
    GPROF(5, draw_ground(v, camx));
    GPROF(6, draw_objects(v));
    GPROF(6, flower_sparks(v));
    if (L.rain > 0.0f)
        GPROF(7, draw_rain());
    GPROF(8, draw_car(v));
    GPROF(9, parts_draw(dt));
    if (hlv(EL_DRIVE) > 0.02f)
        draw_speed_lines(hlv(EL_DRIVE));
    if (hlv(EL_WEATHER) > 0.02f || L.wind > 0.6f)
        draw_wind_streaks(sd_maxf(hlv(EL_WEATHER), (L.wind - 0.6f) * 1.2f));
    if (hlv(EL_STUDIO) > 0.02f) {
        uint16_t c = c565(cmix(rgbh(0xff60c0), rgbh(0x60e0ff), 0.5f + 0.5f * tsin(S.t * 0.5f)));
        int t = (int)(hlv(EL_STUDIO) * 24.0f), i;
        for (i = 0; i < SD_W; i++) {
            px_blend(i, 0, c, t);
            px_blend(i, 1, c, t / 2);
            px_blend(i, SD_H - 1, c, t);
            px_blend(i, SD_H - 2, c, t / 2);
            px_blend(0, i, c, t);
            px_blend(1, i, c, t / 2);
            px_blend(SD_W - 1, i, c, t);
            px_blend(SD_W - 2, i, c, t / 2);
        }
    }
    draw_lightning(v);
}
