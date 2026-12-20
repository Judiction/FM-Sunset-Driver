/* FM1 Sunset Driver - drawing: a 240 x 240 RGB565 framebuffer (the FM-1's screen format), colours, dithering,
 * shapes, scaled pixel-art sprites and a 5 x 7 pixel font. */
#pragma once
#include "sd_base.h"

extern uint16_t g_fb[SD_W * SD_H];

typedef struct {
    float r, g, b;
} rgb_t;

static inline rgb_t rgbh(uint32_t h)
{
    rgb_t c;
    c.r = (float)((h >> 16) & 255u) * (1.0f / 255.0f);
    c.g = (float)((h >> 8) & 255u) * (1.0f / 255.0f);
    c.b = (float)(h & 255u) * (1.0f / 255.0f);
    return c;
}
static inline rgb_t rgbf(float r, float g, float b)
{
    rgb_t c;
    c.r = r;
    c.g = g;
    c.b = b;
    return c;
}
static inline rgb_t cmix(rgb_t a, rgb_t b, float t)
{
    return rgbf(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t);
}
static inline rgb_t cmul(rgb_t a, rgb_t m) { return rgbf(a.r * m.r, a.g * m.g, a.b * m.b); }
static inline rgb_t cscale(rgb_t a, float k) { return rgbf(a.r * k, a.g * k, a.b * k); }
static inline rgb_t cadd(rgb_t a, rgb_t b) { return rgbf(a.r + b.r, a.g + b.g, a.b + b.b); }

static inline uint16_t c565(rgb_t c)
{
    int r = (int)(sd_clampf(c.r, 0.0f, 1.0f) * 31.0f + 0.5f);
    int g = (int)(sd_clampf(c.g, 0.0f, 1.0f) * 63.0f + 0.5f);
    int b = (int)(sd_clampf(c.b, 0.0f, 1.0f) * 31.0f + 0.5f);
    return (uint16_t)(r << 11 | g << 5 | b);
}
/* ordered (Bayer 4x4) dithering into 565: smooth gradients on a 16-bit screen, with a pixel-art texture */
extern const float SD_BAYER[16];
static inline uint16_t c565d(rgb_t c, int x, int y)
{
    float d = SD_BAYER[(y & 3) * 4 + (x & 3)];
    int r = (int)(sd_clampf(c.r, 0.0f, 1.0f) * 31.0f + d);
    int g = (int)(sd_clampf(c.g, 0.0f, 1.0f) * 63.0f + d);
    int b = (int)(sd_clampf(c.b, 0.0f, 1.0f) * 31.0f + d);
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    return (uint16_t)(r << 11 | g << 5 | b);
}
static inline rgb_t c565_rgb(uint16_t p)
{
    return rgbf((float)(p >> 11) * (1.0f / 31.0f), (float)((p >> 5) & 63u) * (1.0f / 63.0f), (float)(p & 31u) * (1.0f / 31.0f));
}
/* a + (b - a) * t / 32, per channel, on 565 pixels */
static inline uint16_t blend565(uint16_t a, uint16_t b, int t)
{
    int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
    int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    ar += ((br - ar) * t) >> 5;
    ag += ((bg - ag) * t) >> 5;
    ab += ((bb - ab) * t) >> 5;
    return (uint16_t)(ar << 11 | ag << 5 | ab);
}
static inline uint16_t add565(uint16_t a, uint16_t b)
{
    int r = (a >> 11) + (b >> 11), g = ((a >> 5) & 63) + ((b >> 5) & 63), bl = (a & 31) + (b & 31);
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (bl > 31) bl = 31;
    return (uint16_t)(r << 11 | g << 5 | bl);
}

static inline void px(int x, int y, uint16_t c)
{
    if ((unsigned)x < SD_W && (unsigned)y < SD_H)
        g_fb[y * SD_W + x] = c;
}
static inline void px_blend(int x, int y, uint16_t c, int t)
{
    if ((unsigned)x < SD_W && (unsigned)y < SD_H)
        g_fb[y * SD_W + x] = blend565(g_fb[y * SD_W + x], c, t);
}
static inline void px_add(int x, int y, uint16_t c)
{
    if ((unsigned)x < SD_W && (unsigned)y < SD_H)
        g_fb[y * SD_W + x] = add565(g_fb[y * SD_W + x], c);
}

void gfx_hspan(int x0, int x1, int y, uint16_t c);            /* [x0, x1) */
void gfx_rect(int x, int y, int w, int h, uint16_t c);
void gfx_rect_blend(int x, int y, int w, int h, uint16_t c, int t);
void gfx_ellipse(float cx, float cy, float rx, float ry, uint16_t c);
void gfx_ellipse_blend(float cx, float cy, float rx, float ry, uint16_t c, int t);
void gfx_glow(float cx, float cy, float r, rgb_t c, float amount);   /* additive soft light */
void gfx_line(int x0, int y0, int x1, int y1, uint16_t c);
void gfx_line_thick(float x0, float y0, float x1, float y1, float w, uint16_t c);

/* sprites: rows of characters, '.' transparent, every other character an index into a palette of 128 */
typedef struct {
    uint8_t w, h;
    const char *const *rows;
} sd_sprite_t;
void gfx_sprite(const sd_sprite_t *s, int cx, int by, int dw, int dh, const uint16_t *pal, int flip);
void gfx_sprite_mirror(const sd_sprite_t *half, int cx, int by, const uint16_t *pal, float shear);   /* 1:1, half drawn twice */

/* text: 5 x 7, upper case; scale 1 or 2; returns the x after it */
int gfx_text(int x, int y, const char *s, uint16_t c, int scale);
int gfx_text_shadow(int x, int y, const char *s, uint16_t c, int scale);
int gfx_text_w(const char *s, int scale);
void gfx_text_alpha(float a);           /* 0..1: how opaque the text drawn next is (1: solid) */
