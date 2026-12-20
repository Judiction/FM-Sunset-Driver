/* FM1 Sunset Driver - shared base: sizes, maths helpers, hashing, random numbers.
 *
 * The whole core is portable C99 with no libc: it builds for the browser simulator (clang -> WebAssembly) and for the
 * FM-1 (fm1-base, JieLi pi32v2 clang) unchanged. Maths comes from fm1-base's fastmath.h (float-only, no libm), which
 * is what the device uses, so the simulator computes the same samples. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "fastmath.h"

/* the device build has app/ on its include path: it places the big buffers and the audio code */
#if defined(__has_include)
#if __has_include("sd_fm1_config.h")
#include "sd_fm1_config.h"
#endif
#endif

#ifndef SD_BIG
#define SD_BIG                      /* the platform may put big buffers somewhere special (device: PLAT_POOL) */
#endif
#ifndef SD_DSP
#define SD_DSP                      /* the platform may put the audio path in fast RAM (device: PLAT_RAM_CODE) */
#endif

#define SD_W 240
#define SD_H 240
#define SD_SR 44100.0f
#define SD_ISR (1.0f / 44100.0f)

static inline float sd_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline int32_t sd_clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float sd_minf(float a, float b) { return a < b ? a : b; }
static inline float sd_maxf(float a, float b) { return a > b ? a : b; }
static inline float sd_absf(float x) { return x < 0.0f ? -x : x; }
static inline float sd_lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float sd_fract(float x) { return x - fm_floorf(x); }
static inline float sd_smooth(float t)
{
    t = sd_clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
/* a bump: 0 outside [a, d], 1 inside [b, c], smooth ramps between (for time-of-day curves) */
static inline float sd_window(float x, float a, float b, float c, float d)
{
    if (x <= a || x >= d)
        return 0.0f;
    if (x < b)
        return sd_smooth((x - a) / (b - a));
    if (x > c)
        return 1.0f - sd_smooth((x - c) / (d - c));
    return 1.0f;
}
static inline float sd_mtof(float note) { return 440.0f * fm_exp2f((note - 69.0f) * (1.0f / 12.0f)); }
static inline float sd_sin(float turns) { return fm_sin_turns(turns); }
/* one-pole smoothing coefficient for a time constant in seconds at rate r (per-call update) */
static inline float sd_coef(float seconds, float rate)
{
    if (seconds <= 0.0f)
        return 1.0f;
    return 1.0f - fm_expf(-1.0f / (seconds * rate));
}

/* integer hash (lowbias32): every "random" object of the world is a hash of its place, so the screen and the sound
 * always agree on what is there without sharing any state */
static inline uint32_t sd_hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}
static inline uint32_t sd_hash2(uint32_t a, uint32_t b) { return sd_hash(a * 0x9E3779B1u ^ sd_hash(b + 0x7F4A7C15u)); }
static inline uint32_t sd_hash3(uint32_t a, uint32_t b, uint32_t c) { return sd_hash2(sd_hash2(a, b), c); }
static inline float sd_unit(uint32_t h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }   /* [0, 1) */
static inline float sd_bi(uint32_t h) { return sd_unit(h) * 2.0f - 1.0f; }                   /* [-1, 1) */

typedef struct {
    uint32_t s;
} sd_rng_t;
static inline uint32_t sd_rand(sd_rng_t *r)
{
    uint32_t x = r->s ? r->s : 0x2545F491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    r->s = x;
    return x;
}
static inline float sd_randf(sd_rng_t *r) { return sd_unit(sd_rand(r)); }
static inline float sd_randbi(sd_rng_t *r) { return sd_bi(sd_rand(r)); }
static inline int32_t sd_randi(sd_rng_t *r, int32_t lo, int32_t hi)   /* lo..hi inclusive */
{
    return lo + (int32_t)(sd_rand(r) % (uint32_t)(hi - lo + 1));
}

/* smooth 1-D value noise in [-1, 1] */
static inline float sd_vnoise(float x, uint32_t seed)
{
    float f = fm_floorf(x), t = x - f, a, b;
    int32_t i = (int32_t)f;
    a = sd_unit(sd_hash2((uint32_t)i, seed));
    b = sd_unit(sd_hash2((uint32_t)(i + 1), seed));
    t = t * t * (3.0f - 2.0f * t);
    return (a + (b - a) * t) * 2.0f - 1.0f;
}

static inline void sd_memset(void *d, int v, uint32_t n)
{
    uint8_t *p = (uint8_t *)d;
    while (n--)
        *p++ = (uint8_t)v;
}
static inline void sd_memcpy(void *d, const void *s, uint32_t n)
{
    uint8_t *p = (uint8_t *)d;
    const uint8_t *q = (const uint8_t *)s;
    while (n--)
        *p++ = *q++;
}
static inline uint32_t sd_strlen(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}
