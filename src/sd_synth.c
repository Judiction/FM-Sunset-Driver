/* FM1 Sunset Driver - the synthesiser (see sd_synth.h).
 *
 * Buses: the "music" bus (lead, pads, bells) goes through chorus and phaser; drums, bass and textures are dry.
 * Everything sends to a ping-pong delay and a stereo reverb (a 4-line feedback delay network). The pump (the
 * kick's sidechain) ducks the music bus and the bass. The master runs through tape (wow, flutter, saturation), the
 * fog's low-pass, a width control and a soft clipper. */
#include "sd_synth.h"
#include "sd_params.h"

/* ------------------------------------------------------------- primitives --- */
typedef struct { float ic1, ic2; } svf_t;
typedef struct { float k, a1, a2, a3; } svfc_t;

static void svfc_set(svfc_t *c, float fc, float q)
{
    float g;
    fc = sd_clampf(fc, 16.0f, 18500.0f);
    g = fm_tanf(3.14159265f * fc * SD_ISR);
    c->k = 1.0f / q;
    c->a1 = 1.0f / (1.0f + g * (g + c->k));
    c->a2 = g * c->a1;
    c->a3 = g * c->a2;
}
/* one step of the state-variable filter: low-pass returned, band-pass in *bp */
static inline float svf_step(svf_t *s, const svfc_t *c, float x, float *bp)
{
    float v3 = x - s->ic2;
    float v1 = c->a1 * s->ic1 + c->a2 * v3;
    float v2 = s->ic2 + c->a2 * s->ic1 + c->a3 * v3;
    s->ic1 = 2.0f * v1 - s->ic1 + 1e-20f;
    s->ic2 = 2.0f * v2 - s->ic2 + 1e-20f;
    if (bp)
        *bp = v1;
    return v2;
}

static uint32_t nz_state = 0x1234567u;
static inline float noise(void)
{
    uint32_t x = nz_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    nz_state = x;
    return (float)(int32_t)x * (1.0f / 2147483648.0f);
}

static inline float blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
static inline float osc_saw(float ph, float dt) { return 2.0f * ph - 1.0f - blep(ph, dt); }
static inline float osc_pulse(float ph, float dt, float pw)
{
    float s = ph < pw ? 1.0f : -1.0f, t = ph - pw;
    if (t < 0.0f)
        t += 1.0f;
    return s + blep(ph, dt) - blep(t, dt);
}
static inline float wrap1(float p) { return p >= 1.0f ? p - 1.0f : p; }

enum { E_IDLE, E_ATT, E_DEC, E_SUS, E_REL };
typedef struct {
    float v, att, dec, sus, rel;
    int st;
} adsr_t;
static void adsr_set(adsr_t *e, float a, float d, float s, float r)
{
    e->att = 1.0f / (a * SD_SR + 1.0f);
    e->dec = fm_expf(-1.0f / (d * SD_SR + 1.0f));
    e->sus = s;
    e->rel = fm_expf(-1.0f / (r * SD_SR + 1.0f));
}
static inline float adsr_tick(adsr_t *e)
{
    switch (e->st) {
    case E_ATT:
        e->v += e->att;
        if (e->v >= 1.0f) {
            e->v = 1.0f;
            e->st = E_DEC;
        }
        break;
    case E_DEC:
        e->v = e->sus + (e->v - e->sus) * e->dec;
        if (e->v - e->sus < 1e-4f)
            e->st = E_SUS;
        break;
    case E_REL:
        e->v *= e->rel;
        if (e->v < 1e-5f) {
            e->v = 0.0f;
            e->st = E_IDLE;
        }
        break;
    default:
        break;
    }
    return e->v;
}

/* ---------------------------------------------------------------- buses --- */
static float bus_mus[2][SD_CTL], bus_dry[2][SD_CTL], bus_bass[SD_CTL], send_dly[2][SD_CTL], send_rev[2][SD_CTL];

static inline void to_music(int i, float s, float pan, float dly, float rev)
{
    float l = s * (0.5f - 0.5f * pan) * 1.41f, r = s * (0.5f + 0.5f * pan) * 1.41f;
    bus_mus[0][i] += l;
    bus_mus[1][i] += r;
    send_dly[0][i] += l * dly;
    send_dly[1][i] += r * dly;
    send_rev[0][i] += l * rev;
    send_rev[1][i] += r * rev;
}
static inline void to_dry(int i, float l, float r, float rev)
{
    bus_dry[0][i] += l;
    bus_dry[1][i] += r;
    send_rev[0][i] += l * rev;
    send_rev[1][i] += r * rev;
}

/* ----------------------------------------------------------------- lead --- */
typedef struct {
    int on;
    float note, pitch, vel;
    float ph[3], phm, sub;
    adsr_t env;
    float fenv, fmenv, lfo;
    svf_t f;
} lead_t;
static lead_t leads[SD_LEADS];

void synth_lead_on(int v, float note, float vel, int glide)
{
    lead_t *l = &leads[v];
    int legato = glide && l->env.st != E_IDLE && l->env.st != E_REL;
    l->note = note;
    l->vel = vel;
    if (!legato) {
        if (l->env.st == E_IDLE)
            l->pitch = note;
        else if (!glide)
            l->pitch = note;
        l->env.st = E_ATT;
        l->fenv = 1.0f;
        l->fmenv = 1.0f;
    } else {
        l->fenv = sd_maxf(l->fenv, 0.5f);
    }
    l->on = 1;
}
void synth_lead_off(int v)
{
    if (leads[v].env.st != E_IDLE)
        leads[v].env.st = E_REL;
    leads[v].on = 0;
}
int synth_lead_active(int v) { return leads[v].on; }

static void lead_block(lead_t *l, const sd_ctl_t *c, uint32_t n, float pan)
{
    float freq, dt, dt1, dt2, cut, fold, pw, s, out, g;
    float vib = sd_sin(l->lfo) * c->lead_vib * 0.35f;
    svfc_t fc;
    uint32_t i;
    int col = c->lead_color;
    if (l->env.st == E_IDLE)
        return;
    l->pitch += (l->note - l->pitch) * (c->lead_glide > 0.001f ? sd_coef(c->lead_glide, SD_SR / SD_CTL) : 1.0f);
    l->lfo = sd_fract(l->lfo + 5.2f * SD_CTL * SD_ISR);
    freq = sd_mtof(l->pitch + vib);
    dt = freq * SD_ISR;
    dt1 = dt * 1.0049f;                                  /* +8.5 cents */
    dt2 = dt * 0.9946f;
    cut = sd_minf(c->lead_cut * (1.0f + c->lead_env * 2.0f * l->fenv), 6500.0f);
    if (col == COL_GREEN || col == COL_BLUE || col == COL_WHITE)
        cut = sd_maxf(cut, 3800.0f);
    svfc_set(&fc, cut, c->lead_res);
    l->fenv *= 0.985f;                                   /* ~50 ms per block ... about 0.3 s */
    l->fmenv *= 0.97f;
    fold = 1.1f + 1.6f * (c->lead_cut / 4000.0f);
    pw = 0.5f + 0.38f * sd_sin(l->lfo * 0.13f + 0.25f);
    g = l->vel * c->lead_level;
    for (i = 0; i < n; i++) {
        float e = adsr_tick(&l->env), p0 = l->ph[0];
        switch (col) {
        case COL_RED:                                    /* saw, a second one beside it */
            s = osc_saw(p0, dt) * 0.75f + osc_saw(l->ph[1], dt1) * 0.35f;
            break;
        case COL_ORANGE:
            s = osc_pulse(p0, dt, 0.5f) * 0.65f;
            break;
        case COL_YELLOW:                                 /* triangle with a breath */
            s = (1.0f - 4.0f * sd_absf(p0 - 0.5f)) * 0.95f + noise() * 0.03f * e;
            break;
        case COL_GREEN: {                                /* two-operator FM: an electric piano / bell */
            float idx = 0.35f + 1.9f * l->fmenv;
            s = sd_sin(p0 + 0.16f * idx * sd_sin(l->phm)) * 0.9f;
            break;
        }
        case COL_TEAL:                                   /* pulse, its width breathing */
            s = (osc_pulse(p0, dt, pw) - (2.0f * pw - 1.0f)) * 0.65f;   /* (less its DC) */
            break;
        case COL_BLUE:                                   /* sine and a sub octave */
            s = sd_sin(p0) * 0.8f + sd_sin(l->sub) * 0.45f;
            break;
        case COL_PURPLE:                                 /* three detuned saws */
            s = (osc_saw(p0, dt) + osc_saw(l->ph[1], dt1) + osc_saw(l->ph[2], dt2)) * 0.36f;
            break;
        case COL_WHITE:                                  /* drawbars 1-2-3-4 */
            s = (sd_sin(p0) + 0.6f * sd_sin(2.0f * p0) + 0.33f * sd_sin(3.0f * p0) + 0.18f * sd_sin(4.0f * p0)) * 0.5f;
            break;
        default:                                         /* BLACK: a wavefolded sine */
            s = sd_sin(0.25f * fold * sd_sin(p0)) * 0.75f;
            break;
        }
        out = svf_step(&l->f, &fc, s, 0) * e * g;
        to_music((int)i, out, pan, c->lead_echo, 0.22f + c->night * 0.15f);
        l->ph[0] = wrap1(p0 + dt);
        l->ph[1] = wrap1(l->ph[1] + dt1);
        l->ph[2] = wrap1(l->ph[2] + dt2);
        l->phm = wrap1(l->phm + dt * 2.0f);
        l->sub = wrap1(l->sub + dt * 0.5f);
    }
}

/* ----------------------------------------------------------------- bass --- */
static struct {
    float note, vel, gate, ph, phm;
    adsr_t env;
    float fenv;
    svf_t f;
} bass;

void synth_bass_on(float note, float vel, float gate_s)
{
    bass.note = note;
    bass.vel = vel;
    bass.gate = gate_s * SD_SR;
    bass.env.st = E_ATT;
    bass.fenv = 1.0f;
}

static void bass_block(const sd_ctl_t *c, uint32_t n)
{
    float freq = sd_mtof(bass.note), dt = freq * SD_ISR, cut, s, out;
    int surf = c->bass_surface;
    svfc_t fc;
    uint32_t i;
    if (bass.env.st == E_IDLE)
        return;
    cut = c->bass_cut * (1.0f + 4.0f * bass.fenv * (surf == SURF_SMOOTH ? 0.2f : 1.0f));
    svfc_set(&fc, cut, surf == SURF_ASPHALT ? 1.6f : 0.9f);
    bass.fenv *= surf == SURF_BRICK ? 0.93f : 0.975f;
    for (i = 0; i < n; i++) {
        float e;
        if (bass.gate > 0.0f && (bass.gate -= 1.0f) <= 0.0f)
            bass.env.st = E_REL;
        e = adsr_tick(&bass.env);
        switch (surf) {
        case SURF_SMOOTH:                                /* a round sub */
            s = fm_tanhf(1.6f * (sd_sin(bass.ph) + 0.25f * sd_sin(2.0f * bass.ph)));
            break;
        case SURF_ASPHALT:                               /* the synthwave saw */
            s = osc_saw(bass.ph, dt) * 0.9f;
            break;
        case SURF_GRAVEL:                                /* a gritty square */
            s = fm_tanhf(osc_pulse(bass.ph, dt, 0.42f) * 1.4f) * 0.85f;
            break;
        default:                                         /* BRICK: a plucked FM bass */
            s = sd_sin(bass.ph + 0.16f * (0.4f + 2.6f * bass.fenv) * sd_sin(bass.phm)) * 0.95f;
            break;
        }
        out = svf_step(&bass.f, &fc, s, 0) * e * bass.vel * c->bass_level;
        bus_bass[i] += out;
        bass.ph = wrap1(bass.ph + dt);
        bass.phm = wrap1(bass.phm + dt);
    }
}

/* ---------------------------------------------------- the second core's part --- */
/* The pads and the bells render into buses of their own (vb2), on the FM-1's second core when the platform hands
 * it the job (sd_par_run), while the first core renders the rest; the first core waits, then mixes them in. */
typedef struct {
    float mus[2][SD_CTL], dly[2][SD_CTL], rev[2][SD_CTL];
} vbus_t;
static vbus_t vb2;
int (*sd_par_run)(void (*job)(void));
int (*sd_par_wait)(void);

/* ----------------------------------------------------------------- pads --- */
#define NPAD 10
#define NPAD_MAX NPAD
static int pad_cap, q_fx;                /* (the load governor's: below) */
typedef struct {
    int st;                              /* 0 idle, 1 sounding, 2 releasing */
    float note, sx, sy, env, age;         /* sx, sy: the shimmer an octave up, a turning phasor */
    uint32_t ph[2];                      /* the oscillators' phases, a whole turn = 2^32 */
} pad_t;
static pad_t pads[NPAD];
static float pad_tbl[2][256];
static int pad_cur;                      /* the table in use */
static volatile int pad_new;             /* a table waits in the other slot */
static float pad_xf;                     /* 0..1 fade to the waiting table */
static svf_t pad_fl, pad_fr;

int synth_pad_table_busy(void) { return pad_new; }
void synth_pad_table(const float *t)
{
    int i;
    if (pad_new)
        return;
    for (i = 0; i < 256; i++)
        pad_tbl[pad_cur ^ 1][i] = t[i];
    pad_xf = 0.0f;
    pad_new = 1;
}

void synth_pad_chord(const float *notes, int n)
{
    int i, j, keep[NPAD] = {0};
    for (j = 0; j < n; j++) {
        int found = -1;
        for (i = 0; i < NPAD; i++)
            if (pads[i].st == 1 && !keep[i] && sd_absf(pads[i].note - notes[j]) < 0.01f) {
                found = i;
                break;
            }
        if (found < 0) {                                 /* a free voice, else the quietest releasing one */
            float least = 9.0f;
            for (i = 0; i < NPAD; i++)
                if (pads[i].st == 0) {
                    found = i;
                    break;
                }
            if (found >= 0) {                            /* a free one, if the governor lets that many sound */
                int on = 0;
                for (i = 0; i < NPAD; i++)
                    on += pads[i].st != 0;
                if (on >= pad_cap)
                    found = -1;
            }
            if (found < 0)
                for (i = 0; i < NPAD; i++)
                    if (pads[i].st == 2 && pads[i].env < least) {
                        least = pads[i].env;
                        found = i;
                    }
            if (found < 0)
                continue;
            pads[found].st = 1;
            pads[found].note = notes[j];
            pads[found].env = 0.0f;
            pads[found].age = 0.0f;
            pads[found].ph[0] = sd_hash((uint32_t)found * 77u + (uint32_t)(notes[j] * 8.0f)) >> 8 << 8;   /* (sd_unit's 24 bits) */
            pads[found].ph[1] = sd_hash((uint32_t)found * 91u + 3u) >> 8 << 8;
            pads[found].sx = 1.0f;
            pads[found].sy = 0.0f;
        }
        keep[found] = 1;
    }
    for (i = 0; i < NPAD; i++)
        if (pads[i].st == 1 && !keep[i])
            pads[i].st = 2;
}

static void pad_block(const sd_ctl_t *c, uint32_t n, vbus_t *vb)
{
    float pl[SD_CTL], pr[SD_CTL];
    const float *ta = pad_tbl[pad_cur], *tb = pad_tbl[pad_cur ^ 1];
    float xf = pad_xf, att = sd_coef(c->pad_att, SD_SR / SD_CTL), rel = sd_coef(c->pad_rel, SD_SR / SD_CTL);
    svfc_t fc;
    uint32_t i;
    int v;
    for (i = 0; i < n; i++)
        pl[i] = pr[i] = 0.0f;
    for (v = 0; v < NPAD; v++) {
        pad_t *p = &pads[v];
        float dt, dta, dtb, sh, e0, e1, de, w = c->pad_width;
        if (!p->st)
            continue;
        e0 = p->env;
        if (p->st == 1)
            p->env += (1.0f - p->env) * att;
        else {
            p->env -= p->env * rel;
            if (p->env < 0.0005f) {
                p->st = 0;
                p->env = 0.0f;
                continue;
            }
        }
        e1 = p->env;
        de = (e1 - e0) / (float)n;
        dt = sd_mtof(p->note) * SD_ISR;
        dta = dt * 1.0035f;
        dtb = dt * 0.9965f;
        sh = c->pad_shimmer;
        {
        /* the two detuned oscillators' phases: 32-bit, a whole turn = 2^32 (the table's step in the top 8 bits) */
        float scs = sd_sin(dt * 2.0f + 0.25f), ssn = sd_sin(dt * 2.0f), sx = p->sx, sy = p->sy;
        float wa = 0.5f + 0.5f * w, wb = 0.5f - 0.5f * w, e = e0;
        uint32_t pa = p->ph[0], pb = p->ph[1], ia = (uint32_t)(dta * 4294967296.0f), ib = (uint32_t)(dtb * 4294967296.0f);
        const float FR = 1.0f / 16777216.0f;
        if (xf <= 0.0f && sh > 0.001f) {                 /* the usual: one table, the shimmer on */
            for (i = 0; i < n; i++) {
                uint32_t ja = pa >> 24, jb = pb >> 24;
                float fa = (float)(pa & 0xFFFFFFu) * FR, fb = (float)(pb & 0xFFFFFFu) * FR, a, b, t, s2;
                a = ta[ja] + (ta[(ja + 1u) & 255u] - ta[ja]) * fa;
                b = ta[jb] + (ta[(jb + 1u) & 255u] - ta[jb]) * fb;
                t = sx * scs - sy * ssn;
                sy = sx * ssn + sy * scs;
                sx = t;
                s2 = sy * sh;
                a += s2;
                b += s2;
                pl[i] += (a * wa + b * wb) * e;
                pr[i] += (b * wa + a * wb) * e;
                e += de;
                pa += ia;
                pb += ib;
            }
        } else {                                         /* a fade to a new mountain range, or no shimmer */
            for (i = 0; i < n; i++) {
                uint32_t ja = pa >> 24, jb = pb >> 24;
                float fa = (float)(pa & 0xFFFFFFu) * FR, fb = (float)(pb & 0xFFFFFFu) * FR, a, b;
                a = ta[ja] + (ta[(ja + 1u) & 255u] - ta[ja]) * fa;
                b = ta[jb] + (ta[(jb + 1u) & 255u] - ta[jb]) * fb;
                if (xf > 0.0f) {
                    a += (tb[ja] + (tb[(ja + 1u) & 255u] - tb[ja]) * fa - a) * xf;
                    b += (tb[jb] + (tb[(jb + 1u) & 255u] - tb[jb]) * fb - b) * xf;
                }
                if (sh > 0.001f) {
                    float t = sx * scs - sy * ssn, s2;
                    sy = sx * ssn + sy * scs;
                    sx = t;
                    s2 = sy * sh;
                    a += s2;
                    b += s2;
                }
                pl[i] += (a * wa + b * wb) * e;
                pr[i] += (b * wa + a * wb) * e;
                e += de;
                pa += ia;
                pb += ib;
            }
        }
        p->ph[0] = pa;
        p->ph[1] = pb;
        {
            float q = 1.5f - 0.5f * (sx * sx + sy * sy);
            p->sx = sx * q;
            p->sy = sy * q;
        }
        }
    }
    if (pad_new) {                                       /* the fade to a new mountain range */
        pad_xf += (float)n / (0.6f * SD_SR);
        if (pad_xf >= 1.0f) {
            pad_cur ^= 1;
            pad_xf = 0.0f;
            pad_new = 0;
        }
    }
    svfc_set(&fc, c->pad_cut, 0.75f);
    for (i = 0; i < n; i++) {
        float l = svf_step(&pad_fl, &fc, pl[i], 0) * c->pad_level, r = svf_step(&pad_fr, &fc, pr[i], 0) * c->pad_level;
        vb->mus[0][i] += l;
        vb->mus[1][i] += r;
        vb->rev[0][i] += l * (0.35f + 0.3f * c->night + c->pad_shimmer);
        vb->rev[1][i] += r * (0.35f + 0.3f * c->night + c->pad_shimmer);
        vb->dly[0][i] += l * 0.06f;
        vb->dly[1][i] += r * 0.06f;
    }
}

/* ---------------------------------------------------------------- pings --- */
/* A bell is three partials, each a phasor turned a little every sample (x, y rotated by the angle of its frequency:
 * four multiplies, no sine and no branch): the fundamental, an overtone (r2), and a bright partial a sideband away
 * (1 + rm) that fades fast, as an FM bell's brightness does. The pan is applied once a block. */
#define NPING 14
typedef struct {
    int on, type;
    float x[3], y[3];                    /* the partials' phasors (unit length) */
    float note, amp, dec, a2, dec2, idx, idec, rm, r2, penv, pdec, psemi, pan, rev, dly;
    int32_t wait;
    float att, attv, bend_at, bend_semi, bend;
} ping_t;
static ping_t pings[NPING];
static const struct {
    float r2, a2, d2, rm, idx, idec, dec, psemi, pdec, gain;
} PT[PING_N] = {
    {2.756f, 0.30f, 0.30f, 1.0f, 0.25f, 0.10f, 1.3f, 0.0f, 0.0f, 1.0f},     /* GLASS (daisies) */
    {3.932f, 0.28f, 0.05f, 1.0f, 0.90f, 0.03f, 0.45f, 0.0f, 0.0f, 1.15f},   /* MARIMBA (tulips) */
    {2.0f, 0.22f, 0.60f, 4.0f, 0.60f, 0.05f, 1.6f, 0.0f, 0.0f, 0.9f},       /* MUSIC BOX (bluebells) */
    {6.27f, 0.18f, 0.10f, 1.0f, 1.40f, 0.025f, 0.85f, 0.0f, 0.0f, 1.0f},    /* KALIMBA (sunflowers) */
    {2.40f, 0.45f, 1.40f, 3.17f, 0.20f, 0.40f, 3.0f, 0.0f, 0.0f, 0.8f},     /* CHIME (lavender) */
    {2.0f, 0.15f, 0.25f, 1.0f, 2.20f, 0.12f, 0.9f, 0.0f, 0.0f, 0.9f},       /* PLUCK (lamps) */
    {4.0f, 0.07f, 0.40f, 1.0f, 0.0f, 0.10f, 2.4f, 0.0f, 0.0f, 0.7f},        /* STAR */
    {2.0f, 0.10f, 0.05f, 2.0f, 0.35f, 0.20f, 0.10f, 7.0f, 0.03f, 0.75f},    /* BIRD */
    {1.5f, 0.0f, 0.05f, 1.0f, 0.0f, 0.10f, 0.08f, 12.0f, 0.012f, 0.7f},     /* DROP (rain) */
    {2.0f, 0.30f, 2.00f, 1.0f, 0.90f, 4.0f, 1.2f, 0.0f, 0.0f, 0.8f},        /* SWELL (a passing car) */
};

static int ping_cap = 11;                /* how many may ring at once (the load governor lowers it) */
void synth_quality(int q)
{
    static const int PC[SD_QMAX + 1] = {11, 8, 6, 4, 3}, PD[SD_QMAX + 1] = {10, 8, 6, 5, 4};
    q = sd_clampi(q, 0, SD_QMAX);
    ping_cap = PC[q];
    pad_cap = PD[q];
    q_fx = q;
}
static ping_t *ping_alloc(void)
{
    int i, best = 0, n = 0, free_i = -1;
    float least = 9.0f;
    for (i = 0; i < NPING; i++) {
        if (!pings[i].on) {
            if (free_i < 0)
                free_i = i;
            continue;
        }
        n++;
        if (pings[i].amp < least) {
            least = pings[i].amp;
            best = i;
        }
    }
    return (free_i >= 0 && n < ping_cap) ? &pings[free_i] : &pings[best];   /* else the quietest one gives way */
}

static float ping_ring = 0.5f;           /* RING, kept by the last render */
static void ping_start(ping_t *p, int type, float note, float vel, float pan, float delay_s, float rev, float dly)
{
    float dmul = (type <= PING_CHIME) ? (0.45f + 1.6f * ping_ring) : 1.0f;
    p->type = type;
    p->note = note;
    p->amp = vel * PT[type].gain;
    p->dec = fm_expf(-1.0f / (PT[type].dec * dmul * SD_SR));
    p->a2 = PT[type].a2;
    p->dec2 = fm_expf(-1.0f / (PT[type].d2 * dmul * SD_SR));
    p->idx = PT[type].idx;
    p->idec = fm_expf(-1.0f / (PT[type].idec * SD_SR));
    p->rm = PT[type].rm;
    p->r2 = PT[type].r2;
    p->psemi = PT[type].psemi;
    p->penv = 1.0f;
    p->pdec = PT[type].pdec > 0.0f ? fm_expf(-(float)SD_CTL / (PT[type].pdec * SD_SR)) : 0.0f;
    p->pan = pan;
    p->rev = rev;
    p->dly = dly;
    p->wait = (int32_t)(delay_s * SD_SR);
    p->att = 1.0f;
    p->attv = 1.0f;
    p->bend_at = -1.0f;
    p->bend = 0.0f;
    /* the partials' levels, absolute, each with its own decay a sample: the overtone at a2 of the fundamental, the
     * bright sideband at about J1 of the old FM index (its two sidebands' energy in one) */
    p->a2 = PT[type].a2 * 0.7f * p->amp;
    p->dec2 = p->dec * p->dec2;
    p->idx = sd_minf(PT[type].idx * 0.45f, 0.8f) * p->amp;
    p->idec = p->idec * p->dec;
    {
        int j;
        for (j = 0; j < 3; j++) {         /* each partial starts at a different phase, as the FM bell's did */
            p->x[j] = j == 1 ? 1.0f : 0.0f;
            p->y[j] = j == 1 ? 0.0f : 1.0f;
        }
    }
    p->on = 1;
}

void synth_ping(int type, float note, float vel, float pan, float delay_s, float rev, float dly)
{
    ping_start(ping_alloc(), type, note, vel, pan, delay_s, rev, dly);
}
void synth_ping_bend(int type, float note, float vel, float pan, float attack_s, float bend_at_s, float bend_semi)
{
    ping_t *p = ping_alloc();
    ping_start(p, type, note, vel, pan, 0.0f, 0.35f, 0.15f);
    p->att = 1.0f / (attack_s * SD_SR + 1.0f);
    p->attv = 0.0f;
    p->bend_at = bend_at_s * SD_SR;
    p->bend_semi = bend_semi;
}

static void ping_block(const sd_ctl_t *c, uint32_t n, vbus_t *vb)
{
    int k;
    float trem;
    static float tph;
    tph = sd_fract(tph + 3.1f * (float)n * SD_ISR);
    trem = 1.0f - c->bell_trem * 0.35f * (0.5f + 0.5f * sd_sin(tph));
    static float pl[SD_CTL], pr[SD_CTL], prev[SD_CTL];
    uint32_t i;
    int any = 0;
    for (i = 0; i < n; i++)
        pl[i] = pr[i] = prev[i] = 0.0f;
    for (k = 0; k < NPING; k++) {
        ping_t *p = &pings[k];
        float pitch, dt, g, gl, gr, gd, cs[3], sn[3], e0, e1, e2, d0, d1, d2, a, ainc;
        float x0, y0, x1, y1, x2, y2;   /* (the packed partials, below) */
        uint32_t i0;
        int j;
        if (!p->on)
            continue;
        if (p->bend_at >= 0.0f) {
            p->bend_at -= (float)n;
            if (p->bend_at < 0.0f)
                p->bend_at = -1.0f, p->bend = p->bend_semi;
        }
        i0 = p->wait > 0 ? (uint32_t)sd_clampi(p->wait, 0, (int32_t)n) : 0u;   /* still waiting for its moment */
        p->wait -= (int32_t)i0;
        if (i0 >= n)
            continue;
        pitch = p->note + p->psemi * p->penv + p->bend;
        p->penv *= p->pdec;
        dt = sd_mtof(pitch) * SD_ISR;
        g = (p->type == PING_SWELL) ? c->traffic_level : (p->type == PING_BIRD) ? c->traffic_level * 0.8f
                                                                                 : c->bell_level * trem;
        /* the attack (birds, a passing car): a ramp over the block, the decays held until it is done */
        a = p->attv;
        if (a < 1.0f) {
            float a1 = sd_minf(1.0f, a + p->att * (float)(n - i0));
            ainc = (a1 - a) / (float)(n - i0);
            p->attv = a1;
            d0 = d1 = d2 = 1.0f;
        } else {
            ainc = 0.0f;
            d0 = p->dec;
            d1 = p->dec2;
            d2 = p->idec;
        }
        g *= 0.78f;                          /* (the partials sum louder than the old FM bell did: matched by ear-level RMS) */
        gl = g * (0.5f - 0.5f * p->pan) * 1.41f;
        gr = g * (0.5f + 0.5f * p->pan) * 1.41f;
        gd = p->dly;
        {
            /* the partials still heard, packed: one below -80 dB (they only fade), never sounded, or past what the
             * rate can hold (none at or past 0.45 of it: it would alias) is dropped for good. Most of a bell's life
             * is its fundamental alone: the bright partials fade ten to thirty times faster. */
            const float r[3] = {1.0f, p->r2, 1.0f + p->rm};
            float *amp[3] = {&p->amp, &p->a2, &p->idx}, dd[3] = {d0, d1, d2};
            float px[3], py[3], pe[3], pd[3];
            float gv = p->rev * g, gdl = gl * gd, gdr = gr * gd;
            int map[3], na = 0, m;
            for (j = 0; j < 3; j++) {
                float f = dt * r[j];
                if (*amp[j] < 1e-4f || f > 0.45f) {
                    *amp[j] = 0.0f;
                    p->x[j] = p->y[j] = 0.0f;
                    continue;
                }
                cs[na] = sd_sin(f + 0.25f);
                sn[na] = sd_sin(f);
                px[na] = p->x[j], py[na] = p->y[j], pe[na] = *amp[j], pd[na] = dd[j];
                map[na++] = j;
            }
            for (m = na; m < 3; m++)             /* (the unused slots: silent, for the general loop) */
                cs[m] = 1.0f, sn[m] = 0.0f, px[m] = py[m] = pe[m] = 0.0f, pd[m] = 1.0f;
            x0 = px[0], y0 = py[0], x1 = px[1], y1 = py[1], x2 = px[2], y2 = py[2];
            e0 = pe[0], e1 = pe[1], e2 = pe[2];
            d0 = pd[0], d1 = pd[1], d2 = pd[2];
#define PING_OUT                                                                                                       \
    pl[i] += s * gl;                                                                                                   \
    pr[i] += s * gr;                                                                                                   \
    prev[i] += s * gv;                                                                                                 \
    vb->dly[0][i] += s * gdl;                                                                                         \
    vb->dly[1][i] += s * gdr;
            if (na == 1 && ainc == 0.0f && a >= 1.0f) {  /* the fundamental alone: most of the time */
                for (i = i0; i < n; i++) {
                    float t = x0 * cs[0] - y0 * sn[0], s;
                    y0 = x0 * sn[0] + y0 * cs[0];
                    x0 = t;
                    s = y0 * e0;
                    e0 *= d0;
                    PING_OUT
                }
            } else if (na == 2 && ainc == 0.0f && a >= 1.0f) {
                for (i = i0; i < n; i++) {
                    float t = x0 * cs[0] - y0 * sn[0], s;
                    y0 = x0 * sn[0] + y0 * cs[0];
                    x0 = t;
                    t = x1 * cs[1] - y1 * sn[1];
                    y1 = x1 * sn[1] + y1 * cs[1];
                    x1 = t;
                    s = y0 * e0 + y1 * e1;
                    e0 *= d0;
                    e1 *= d1;
                    PING_OUT
                }
            } else if (na > 0) {                 /* all three, or an attack */
                for (i = i0; i < n; i++) {
                    float t, s;
                    t = x0 * cs[0] - y0 * sn[0];
                    y0 = x0 * sn[0] + y0 * cs[0];
                    x0 = t;
                    t = x1 * cs[1] - y1 * sn[1];
                    y1 = x1 * sn[1] + y1 * cs[1];
                    x1 = t;
                    t = x2 * cs[2] - y2 * sn[2];
                    y2 = x2 * sn[2] + y2 * cs[2];
                    x2 = t;
                    s = (y0 * e0 + y1 * e1 + y2 * e2) * a;
                    e0 *= d0;
                    e1 *= d1;
                    e2 *= d2;
                    a += ainc;
                    PING_OUT
                }
            }
#undef PING_OUT
            /* keep the phasors at unit length (rounding would slowly grow or shrink them), and store them back */
            px[0] = x0, py[0] = y0, px[1] = x1, py[1] = y1, px[2] = x2, py[2] = y2;
            pe[0] = e0, pe[1] = e1, pe[2] = e2;
            for (m = 0; m < na; m++) {
                float q = 1.5f - 0.5f * (px[m] * px[m] + py[m] * py[m]);
                p->x[map[m]] = px[m] * q;
                p->y[map[m]] = py[m] * q;
                *amp[map[m]] = pe[m];
            }
        }
        any = 1;
        if (p->attv >= 1.0f && p->amp < 0.0025f && p->a2 < 0.0025f)
            p->on = 0;
    }
#ifdef SD_PROFILE
    {
        extern long long sd_prof[8];
        int q;
        for (q = 0; q < NPING; q++)
            sd_prof[7] += pings[q].on;
    }
#endif
    if (!any)
        return;
    for (i = 0; i < n; i++) {                /* into the music bus; the reverb's send in the middle */
        vb->mus[0][i] += pl[i];
        vb->mus[1][i] += pr[i];
        vb->rev[0][i] += prev[i] * 0.7f;
        vb->rev[1][i] += prev[i] * 0.7f;
    }
}

/* ---------------------------------------------------------------- drums --- */
static const struct {
    float f0, f1, pdec, adec, click, drive;
    float snare_tone, snare_dec, snare_fc, snare_gate;
    float hat_metal, hat_fc;
} KIT[4] = {
    {150.0f, 52.0f, 0.025f, 0.32f, 0.22f, 1.2f, 0.45f, 0.20f, 2400.0f, 0.0f, 0.15f, 4200.0f},   /* WOOD */
    {230.0f, 50.0f, 0.030f, 0.38f, 0.40f, 1.6f, 0.55f, 0.17f, 3200.0f, 0.0f, 0.55f, 6000.0f},   /* STEEL */
    {112.0f, 44.0f, 0.060f, 0.85f, 0.10f, 1.0f, 0.20f, 0.24f, 1250.0f, 0.0f, 0.6f, 5200.0f},    /* STONE */
    {185.0f, 56.0f, 0.020f, 0.26f, 0.60f, 2.0f, 0.40f, 0.70f, 2300.0f, 0.28f, 0.30f, 6500.0f},  /* NEON */
};
static struct {
    float ph, penv, amp, click, vel;
} kick;
static struct {
    float ph1, ph2, tone, amp, vel, t;
    int clap;
    svf_t f;
} snare;
static struct {
    float amp, vel, dec;
    uint32_t ph[6];                      /* the six squares' phases, a whole turn = 2^32 */
    svf_t f, f2;
} hat;
static struct {
    float amp, ph, vel;
    svf_t f;
} perc;
static float duck;

void synth_kick(float vel)
{
    kick.ph = 0.0f;
    kick.penv = 1.0f;
    kick.amp = 1.0f;
    kick.click = 1.0f;
    kick.vel = vel;
    duck = 1.0f;
}
void synth_snare(float vel, int clap)
{
    snare.amp = 1.0f;
    snare.tone = 1.0f;
    snare.vel = vel;
    snare.t = 0.0f;
    snare.clap = clap;
}
static int hat_open;
void synth_hat(float vel, int open)
{
    hat.amp = 1.0f;
    hat.vel = vel;
    hat_open = open;
}
void synth_perc(float vel)
{
    perc.amp = 1.0f;
    perc.vel = vel;
    perc.ph = 0.0f;
}
float synth_duck(void) { return duck; }

/* the kick's drive: tanh(sin * drive) over one turn, 1024 steps (and one over), built again when the drive moves */
#define KWS_N 1024
static SD_BIG float kick_ws[KWS_N + 1];
static float kick_ws_drive = -1.0f;

static void drum_block(const sd_ctl_t *c, uint32_t n)
{
    int kt = sd_clampi(c->kit, 0, 3);
    float punch = c->punch, snap = c->snap, lvl = c->drum_level * (1.0f - 0.35f * c->night);
    /* the coefficients, worked out again only when the kit or its settings change */
    static float kpdec, kadec, kcdec, sdec, stdec, hdec, pdec, drive, ck[5] = {-1.0f};
    static svfc_t sfc, hfc, pfc;
    /* the hats' six squares (205.3, 304.4, 369.6, 522.7, 540 and 800 Hz, times 1.7) as phase steps, 2^32 a turn */
    static const uint32_t HMI[6] = {33990624u, 50398179u, 61193058u, 86541156u, 89405442u, 132452506u};
    uint32_t i;
    if (ck[0] != (float)kt || ck[1] != punch || ck[2] != snap || ck[3] != c->hat_tone || ck[4] != (float)hat_open) {
        ck[0] = (float)kt, ck[1] = punch, ck[2] = snap, ck[3] = c->hat_tone, ck[4] = (float)hat_open;
        kpdec = fm_expf(-1.0f / (KIT[kt].pdec * SD_SR));
        kadec = fm_expf(-1.0f / (KIT[kt].adec * (0.6f + 0.9f * punch) * SD_SR));
        kcdec = fm_expf(-1.0f / (0.004f * SD_SR));
        sdec = fm_expf(-1.0f / (KIT[kt].snare_dec * (0.6f + 0.8f * snap) * SD_SR));
        stdec = fm_expf(-1.0f / (0.045f * SD_SR));
        hdec = fm_expf(-1.0f / ((hat_open ? 0.22f + 0.25f * c->hat_tone : 0.025f + 0.05f * c->hat_tone) * SD_SR));
        pdec = fm_expf(-1.0f / (0.035f * SD_SR));
        drive = KIT[kt].drive * (0.8f + 0.6f * punch);
        if (sd_absf(drive - kick_ws_drive) > 0.004f * drive) {   /* (a drift of the drive: rarely, a few times a minute) */
            int j;
            kick_ws_drive = drive;
            for (j = 0; j <= KWS_N; j++)
                kick_ws[j] = fm_tanhf(sd_sin((float)j * (1.0f / KWS_N)) * drive);
        }
        svfc_set(&sfc, KIT[kt].snare_fc * (0.8f + 0.5f * snap), 0.9f);
        svfc_set(&hfc, KIT[kt].hat_fc * (0.85f + 0.4f * c->hat_tone), 1.2f);
        svfc_set(&pfc, kt == STYLE_STONE ? 420.0f : 1800.0f, 3.0f);
    }
    {
    const float kf0 = KIT[kt].f0, kf1 = KIT[kt].f1, kclick = KIT[kt].click * 0.5f, sgate = KIT[kt].snare_gate;
    const float stone = KIT[kt].snare_tone, hmetal = KIT[kt].hat_metal;
    for (i = 0; i < n; i++) {
        float k = 0.0f, s = 0.0f, h = 0.0f, pc = 0.0f, bp, hp;
        if (kick.amp > 0.003f) {                        /* kick: a falling sine and a click */
            float f = kf1 + (kf0 - kf1) * kick.penv, ix = kick.ph * (float)KWS_N, fr;
            int j = (int)ix;
            fr = ix - (float)j;
            k = (kick_ws[j] + (kick_ws[j + 1] - kick_ws[j]) * fr) * kick.amp + noise() * kick.click * kclick;
            k *= kick.vel * 0.95f;
            kick.ph = wrap1(kick.ph + f * SD_ISR);
            kick.penv *= kpdec;
            kick.amp *= kadec;
            kick.click *= kcdec;
        }
        if (snare.amp > 0.003f) {                       /* snare / clap: noise through a band, and a body */
            float env = snare.amp, nz = noise();
            if (snare.clap) {                            /* three quick claps, then the tail */
                float t = snare.t;
                env = (t < 0.011f || (t > 0.012f && t < 0.021f) || (t > 0.023f && t < 0.032f)) ? 1.0f : snare.amp * 0.8f;
            }
            if (sgate > 0.0f && snare.t > sgate)
                env *= 0.0f;                             /* the 80s gate */
            svf_step(&snare.f, &sfc, nz, &bp);
            s = bp * 1.6f * (0.6f + 0.6f * snap) * env;
            if (snare.tone > 1e-4f)                     /* the body: gone after ~0.4 s, the noise rings on */
                s += (sd_sin(snare.ph1) * 0.6f + sd_sin(snare.ph2) * 0.4f) * snare.tone * stone * (snare.clap ? 0.2f : 1.0f);
            s *= snare.vel * 0.55f;
            snare.ph1 = wrap1(snare.ph1 + 185.0f * SD_ISR);
            snare.ph2 = wrap1(snare.ph2 + 330.0f * SD_ISR);
            snare.amp *= sdec;
            snare.tone *= stdec;
            snare.t += SD_ISR;
        }
        if (hat.amp > 0.003f) {                         /* hats: noise and six squares, high-passed */
            float m = 0.0f, nz = noise(), lp;
            int j;
            if (hmetal > 0.0f) {
                int32_t sum = 0;
                for (j = 0; j < 6; j++) {       /* (no branch: each phase's top bit is its square) */
                    hat.ph[j] += HMI[j];
                    sum += 1 + 2 * ((int32_t)hat.ph[j] >> 31);
                }
                m = (float)sum * 0.16f;
            }
            lp = svf_step(&hat.f, &hfc, nz * (1.0f - hmetal) + m * hmetal, &bp);
            hp = nz * (1.0f - hmetal) + m * hmetal - hfc.k * bp - lp;
            h = (hp * 0.4f + bp * 0.5f) * hat.amp * hat.vel * c->hat_level * 0.38f;
            hat.amp *= hdec;
        }
        if (perc.amp > 0.003f) {                        /* fills: a rim / shaker / conga, by kit */
            float nz = noise();
            if (kt == STYLE_STONE)
                pc = sd_sin(perc.ph) * perc.amp * 0.8f;
            else
                pc = (svf_step(&perc.f, &pfc, nz, &bp), bp * 1.4f + sd_sin(perc.ph) * 0.3f) * perc.amp;
            pc *= perc.vel * 0.4f;
            perc.ph = wrap1(perc.ph + (kt == STYLE_STONE ? 330.0f : 820.0f) * SD_ISR);
            perc.amp *= pdec;
        }
        to_dry((int)i, (k + s) * lvl + h * 0.85f + pc * lvl * 0.9f, (k + s) * lvl + h * 1.15f + pc * lvl * 1.1f,
               s * lvl * (sgate > 0.0f ? 1.1f : 0.25f) + h * 0.1f);
        duck *= 0.99985f;
    }
    }
}

/* ------------------------------------------------------------- textures --- */
static struct {
    float lp1[2], lp2[2], hp[2];
    float wph, wgust;
    svf_t wf[2];
    float wh_t, wh_pre, wh_post, wh_from, wh_to, wh_vel;
    int wh_on;
    svf_t whf;
    float th_amp, th_wait, th_lp, th_lp2, th_vel;
    float eph, eph2, elp;
} tex;

void synth_whoosh(float pre_s, float post_s, float pan_from, float pan_to, float vel)
{
    tex.wh_t = 0.0f;
    tex.wh_pre = pre_s;
    tex.wh_post = post_s;
    tex.wh_from = pan_from;
    tex.wh_to = pan_to;
    tex.wh_vel = vel;
    tex.wh_on = 1;
}
void synth_thunder(float vel, float delay_s)
{
    tex.th_wait = delay_s > 0.0f ? delay_s * SD_SR : 0.0f;
    tex.th_vel = vel;
    tex.th_amp = delay_s > 0.0f ? 0.0f : 1.0f;
}

static void texture_block(const sd_ctl_t *c, uint32_t n)
{
    float gust, wcut, whe = 0.0f, whpan = 0.0f, whcut = 600.0f;
    svfc_t wfc, whfc;
    uint32_t i;
    /* wind: a band of noise that wanders and gusts */
    tex.wph = sd_fract(tex.wph + 0.07f * (float)n * SD_ISR);
    gust = 0.55f + 0.45f * sd_sin(tex.wph) * sd_sin(tex.wph * 2.7f + 0.3f);
    tex.wgust += (gust - tex.wgust) * 0.02f;
    wcut = 260.0f + 900.0f * tex.wgust * (0.4f + c->wind);
    svfc_set(&wfc, wcut, 2.2f);
    /* a passing car: noise swelling as it comes, a band that rises then falls as it passes */
    if (tex.wh_on) {
        float t = tex.wh_t, x;
        if (t < tex.wh_pre) {
            x = t / tex.wh_pre;
            whe = x * x * x;
            whpan = tex.wh_from + (0.0f - tex.wh_from) * x * 0.6f;
            whcut = 500.0f + 2500.0f * x * x;
        } else {
            x = (t - tex.wh_pre) / tex.wh_post;
            whe = (1.0f - x) * (1.0f - x);
            whpan = tex.wh_to * x;
            whcut = 2800.0f - 2200.0f * x;
            if (x >= 1.0f)
                tex.wh_on = 0, whe = 0.0f;
        }
        tex.wh_t += (float)n * SD_ISR;
    }
    svfc_set(&whfc, whcut, 1.5f);
    for (i = 0; i < n; i++) {
        float nl = noise(), nr = noise(), l = 0.0f, r = 0.0f, bp;
        if (c->rain > 0.001f) {                          /* rain: hiss and patter */
            int ch;
            float in[2] = {nl, nr};
            for (ch = 0; ch < 2; ch++) {
                tex.lp1[ch] += (in[ch] - tex.lp1[ch]) * 0.45f;
                tex.hp[ch] += (tex.lp1[ch] - tex.hp[ch]) * 0.02f;
            }
            l += (tex.lp1[0] - tex.hp[0]) * c->rain * 0.16f;
            r += (tex.lp1[1] - tex.hp[1]) * c->rain * 0.16f;
        }
        if (c->wind > 0.001f) {
            float wl, wr;
            svf_step(&tex.wf[0], &wfc, nl, &bp);
            wl = bp;
            svf_step(&tex.wf[1], &wfc, nr, &bp);
            wr = bp;
            l += wl * c->wind * tex.wgust * 0.22f;
            r += wr * c->wind * tex.wgust * 0.22f;
        }
        if (whe > 0.0f) {
            float w;
            svf_step(&tex.whf, &whfc, nl + nr, &bp);
            w = bp * whe * tex.wh_vel * c->traffic_level * 0.5f;
            l += w * (0.5f - 0.5f * whpan) * 1.4f;
            r += w * (0.5f + 0.5f * whpan) * 1.4f;
        }
        if (tex.th_wait > 0.0f) {                         /* thunder: a crack, then a long low roll */
            tex.th_wait -= 1.0f;
            if (tex.th_wait <= 0.0f)
                tex.th_amp = 1.0f;
        } else if (tex.th_amp > 0.0001f) {
            float t;
            tex.th_lp += (nl - tex.th_lp) * 0.012f;
            tex.th_lp2 += (tex.th_lp - tex.th_lp2) * 0.02f;
            t = (tex.th_lp2 * 9.0f + nl * 0.15f * tex.th_amp * tex.th_amp) * tex.th_amp * tex.th_vel;
            l += t;
            r += t * 0.9f;
            tex.th_amp *= 0.99995f;
        }
        if (c->engine > 0.001f) {                        /* the engine: a low hum on the key's root */
            float e, f = sd_mtof(c->engine_note);
            tex.eph = wrap1(tex.eph + f * SD_ISR);
            tex.eph2 = wrap1(tex.eph2 + c->engine_rpm * SD_ISR);
            e = osc_saw(tex.eph, f * SD_ISR) * (0.75f + 0.25f * sd_sin(tex.eph2));
            tex.elp += (e - tex.elp) * 0.025f;
            l += tex.elp * c->engine * 0.33f;
            r += tex.elp * c->engine * 0.33f;
        }
        to_dry((int)i, l, r, 0.25f);
    }
}

/* --------------------------------------------------------------- effects --- */
#define CHO_N 1024u
static float cho_buf[2][CHO_N];
static uint32_t cho_w;
static float cho_ph;

#define DLY_N 16384u                     /* half-rate, int16: 0.74 s */
static SD_BIG int16_t dly_buf[2][DLY_N];
static uint32_t dly_w;
static int dly_odd;
static float dly_acc, dly_prev[2], dly_cur[2], dly_len = 4000.0f, dly_lp[2], dly_hp[2];

#define REV_N 4096u
static SD_BIG float rev_buf[4][REV_N];
static uint32_t rev_w;
static float rev_lp[4];
#define AP_N 512u
static float ap_buf[4][AP_N];
static uint32_t ap_w;
static float rev_mph;

static float pha_s[2][4], pha_last[2], pha_ph;
#define TAPE_N 1024u
static float tape_buf[2][TAPE_N];
static uint32_t tape_w;
static float tape_ph1, tape_ph2;
static svf_t mst_f[2];
static float warm[2];

static inline float rd_frac(const float *buf, uint32_t mask, uint32_t w, float d)
{
    float p = (float)(w & mask) + (float)(mask + 1u) - d, f;   /* (d is always shorter than the buffer) */
    int32_t i;
    i = (int32_t)p;
    f = p - (float)i;
    return buf[(uint32_t)i & mask] + (buf[(uint32_t)(i + 1) & mask] - buf[(uint32_t)i & mask]) * f;
}

static void fx_block(float *lr, uint32_t n, const sd_ctl_t *c)
{
    uint32_t i;
    float cho_d = c->cho_depth * 0.0045f * SD_SR, cho_c = 0.011f * SD_SR;
    float pg, fc;
    float lfo_a, lfo_b, lfo_da, lfo_db, rm_a, rm_b, rm_da, rm_db, tp, tp_d;
    float rev_g[4], rev_fr[4];
    uint32_t rev_off[4];
    static const float RL[4] = {1559.0f, 1871.0f, 2267.0f, 2711.0f};
    static const uint32_t APL[4] = {142u, 379u, 107u, 277u};
    float size = sd_clampf(c->rev_size, 0.45f, 1.45f), t60 = 1.0f + 5.5f * (size - 0.45f);
    float dly_target = sd_clampf(c->dly_time * SD_SR * 0.5f, 400.0f, (float)DLY_N - 8.0f);
    float dly_k = 0.05f + 0.28f * c->dly_tone;
    float duckg, tdec = fm_expf(-1.0f / (0.13f * SD_SR));
    svfc_t mfc;
    int k;
    for (k = 0; k < 4; k++)                              /* each line's feedback gain for the decay time */
        rev_g[k] = fm_exp2f(-3.32193f * 3.0f * RL[k] * size / (t60 * SD_SR));
    /* phaser: the sweep, once a block */
    pha_ph = sd_fract(pha_ph + c->pha_rate * (float)n * SD_ISR);
    fc = 260.0f * fm_exp2f(3.4f * (0.5f + 0.5f * sd_sin(pha_ph)));
    {
        float t = fm_tanf(3.14159265f * fc * SD_ISR);
        pg = (t - 1.0f) / (t + 1.0f);
    }
    svfc_set(&mfc, sd_minf(c->master_cut, 13000.0f), 0.6f);
    /* the slow LFOs (chorus, the reverb's wobble, tape wow and flutter) once a block, ramped across it */
    {
        float ph1 = wrap1(cho_ph + c->cho_rate * (float)n * SD_ISR), r1 = wrap1(rev_mph + 0.31f * (float)n * SD_ISR);
        float t1 = sd_fract(tape_ph1 + 0.55f * (float)n * SD_ISR), t2 = sd_fract(tape_ph2 + 6.3f * (float)n * SD_ISR);
        float inv = 1.0f / (float)n;
        lfo_a = sd_sin(cho_ph), lfo_b = sd_sin(cho_ph + 0.25f);
        lfo_da = (sd_sin(ph1) - lfo_a) * inv, lfo_db = (sd_sin(ph1 + 0.25f) - lfo_b) * inv;
        rm_a = sd_sin(rev_mph), rm_b = sd_sin(rev_mph + 0.33f);
        rm_da = (sd_sin(r1) - rm_a) * inv, rm_db = (sd_sin(r1 + 0.33f) - rm_b) * inv;
        tp = 38.0f * sd_sin(tape_ph1) + 5.0f * sd_sin(tape_ph2);
        tp_d = (38.0f * sd_sin(t1) + 5.0f * sd_sin(t2) - tp) * inv;
        cho_ph = ph1, rev_mph = r1, tape_ph1 = t1, tape_ph2 = t2;
    }
    {   /* the reverb's four read heads, once a block: the wobble moves them < 0.01 sample in a block */
        for (k = 0; k < 4; k++) {
            float mid = (float)n * 0.5f, len = RL[k] * size + (k == 0 ? 6.0f * (rm_a + rm_da * mid) : k == 2 ? 5.0f * (rm_b + rm_db * mid) : 0.0f);
            uint32_t di = (uint32_t)len;
            rev_off[k] = di + 1u;                      /* buf[w - d] between buf[w - di - 1] and buf[w - di] */
            rev_fr[k] = 1.0f - (len - (float)di);
        }
    }
    for (i = 0; i < n; i++) {
        float ml = bus_mus[0][i], mr = bus_mus[1][i], ch[2], ol, or_, rl, rr, dl, dr;
        int s;
        /* pump: the music bus and the bass duck under the kick */
        duckg = 1.0f - c->pump * 0.62f * duck;
        (void)tdec;
        /* chorus on the music bus */
        if (q_fx < 2) {
        cho_buf[0][cho_w & (CHO_N - 1u)] = ml;
        cho_buf[1][cho_w & (CHO_N - 1u)] = mr;
        ch[0] = rd_frac(cho_buf[0], CHO_N - 1u, cho_w, cho_c + cho_d * lfo_a);
        ch[1] = rd_frac(cho_buf[1], CHO_N - 1u, cho_w, cho_c + cho_d * lfo_b);
        lfo_a += lfo_da, lfo_b += lfo_db;
        cho_w++;
        ml = ml * 0.72f + ch[0] * 0.5f * (c->cho_depth > 0.01f ? 1.0f : 0.0f);
        mr = mr * 0.72f + ch[1] * 0.5f * (c->cho_depth > 0.01f ? 1.0f : 0.0f);
        }
        /* phaser on the music bus (the governor sheds it from Q3, after chorus and tape) */
        for (s = 0; s < (q_fx < 3 ? 2 : 0); s++) {
            float x = (s ? mr : ml) + pha_last[s] * c->pha_fb, y;
            int st;
            for (st = 0; st < 4; st++) {
                y = pg * x + pha_s[s][st];
                pha_s[s][st] = x - pg * y + 1e-20f;
                x = y;
            }
            pha_last[s] = x;
            if (s)
                mr = mr * (1.0f - 0.5f * c->pha_depth) + x * 0.5f * c->pha_depth;
            else
                ml = ml * (1.0f - 0.5f * c->pha_depth) + x * 0.5f * c->pha_depth;
        }
        ol = ml * duckg + bus_bass[i] * duckg + bus_dry[0][i];
        or_ = mr * duckg + bus_bass[i] * duckg + bus_dry[1][i];
        /* delay: ping-pong at half rate */
        dly_acc += send_dly[0][i] + send_dly[1][i];
        if (dly_odd) {
            float p, f, a, b;
            int32_t j;
            dly_len += (dly_target - dly_len) * 0.002f;
            p = (float)(dly_w & (DLY_N - 1u)) + (float)DLY_N - dly_len;
            j = (int32_t)p;
            f = p - (float)j;
            for (s = 0; s < 2; s++) {
                a = (float)dly_buf[s][(uint32_t)j & (DLY_N - 1u)];
                b = (float)dly_buf[s][(uint32_t)(j + 1) & (DLY_N - 1u)];
                dly_prev[s] = dly_cur[s];
                dly_cur[s] = (a + (b - a) * f) * (1.0f / 8192.0f);
                dly_lp[s] += (dly_cur[s] - dly_lp[s]) * dly_k;
                dly_hp[s] += (dly_lp[s] - dly_hp[s]) * 0.02f;
            }
            {
                float wl = dly_acc * 0.25f + (dly_lp[1] - dly_hp[1]) * c->dly_fb;
                float wr = (dly_lp[0] - dly_hp[0]) * c->dly_fb;
                wl = fm_tanhf(wl * 0.5f) * 2.0f;
                wr = fm_tanhf(wr * 0.5f) * 2.0f;
                dly_buf[0][dly_w & (DLY_N - 1u)] = (int16_t)sd_clampf(wl * 8192.0f, -32767.0f, 32767.0f);
                dly_buf[1][dly_w & (DLY_N - 1u)] = (int16_t)sd_clampf(wr * 8192.0f, -32767.0f, 32767.0f);
                dly_w++;
            }
            dly_acc = 0.0f;
            dl = dly_cur[0];
            dr = dly_cur[1];
        } else {
            dl = (dly_prev[0] + dly_cur[0]) * 0.5f;
            dr = (dly_prev[1] + dly_cur[1]) * 0.5f;
        }
        dly_odd ^= 1;
        ol += dl * 0.8f;
        or_ += dr * 0.8f;
        /* reverb: two diffusers a side, then four lines mixed by a Hadamard matrix */
        rl = rr = 0.0f;
        {                                                /* (always: the governor never takes the reverb) */
            float in[2] = {send_rev[0][i] + dl * 0.2f, send_rev[1][i] + dr * 0.2f}, y[4], a, b, cc, d, m[4];
            int a_i;
            for (s = 0; s < 2; s++)
                for (a_i = 0; a_i < 2; a_i++) {
                    float *buf = ap_buf[s * 2 + a_i];
                    float dd = buf[(ap_w - APL[s * 2 + a_i]) & (AP_N - 1u)], v = in[s] + dd * 0.6f;
                    buf[ap_w & (AP_N - 1u)] = v;
                    in[s] = dd - v * 0.6f;
                }
            ap_w++;
            for (k = 0; k < 4; k++) {
                uint32_t j = (rev_w - rev_off[k]) & (REV_N - 1u);
                y[k] = rev_buf[k][j] + (rev_buf[k][(j + 1u) & (REV_N - 1u)] - rev_buf[k][j]) * rev_fr[k];
                rev_lp[k] += (y[k] - rev_lp[k]) * c->rev_damp;
                y[k] = rev_lp[k] * rev_g[k];
            }
            a = y[0] + y[1];
            b = y[0] - y[1];
            cc = y[2] + y[3];
            d = y[2] - y[3];
            m[0] = (a + cc) * 0.5f;
            m[1] = (b + d) * 0.5f;
            m[2] = (a - cc) * 0.5f;
            m[3] = (b - d) * 0.5f;
            rev_buf[0][rev_w & (REV_N - 1u)] = in[0] + m[0] + 1e-20f;
            rev_buf[1][rev_w & (REV_N - 1u)] = in[1] + m[1] + 1e-20f;
            rev_buf[2][rev_w & (REV_N - 1u)] = in[0] * 0.7f + m[2] + 1e-20f;
            rev_buf[3][rev_w & (REV_N - 1u)] = in[1] * 0.7f + m[3] + 1e-20f;
            rev_w++;
            rl = (y[0] + y[2] * 0.6f - y[3] * 0.3f) * c->rev_mix;
            rr = (y[1] + y[3] * 0.6f - y[2] * 0.3f) * c->rev_mix;
        }
        ol += rl;
        or_ += rr;
        /* tape: wow and flutter, then saturation */
        if (c->tape > 0.005f && q_fx < 2) {
            float d;
            tape_buf[0][tape_w & (TAPE_N - 1u)] = ol;
            tape_buf[1][tape_w & (TAPE_N - 1u)] = or_;
            d = 90.0f + c->tape * tp;
            ol = rd_frac(tape_buf[0], TAPE_N - 1u, tape_w, d);
            or_ = rd_frac(tape_buf[1], TAPE_N - 1u, tape_w, d);
            tape_w++;
            ol = fm_tanhf(ol * (1.0f + 1.4f * c->tape)) / (1.0f + 0.6f * c->tape) + noise() * 0.0015f * c->tape;
            or_ = fm_tanhf(or_ * (1.0f + 1.4f * c->tape)) / (1.0f + 0.6f * c->tape) + noise() * 0.0015f * c->tape;
        }
        tp += tp_d;
        /* the low-pass (fog closes it further), a gentle high shelf for warmth, the width, the clipper */
        ol = svf_step(&mst_f[0], &mfc, ol, 0);
        or_ = svf_step(&mst_f[1], &mfc, or_, 0);
        warm[0] += (ol - warm[0]) * 0.52f;              /* ~5 kHz one-pole */
        warm[1] += (or_ - warm[1]) * 0.52f;
        ol = warm[0] + (ol - warm[0]) * 0.55f;           /* the highs, about 5 dB down */
        or_ = warm[1] + (or_ - warm[1]) * 0.55f;
        {
            float mid = (ol + or_) * 0.5f, side = (ol - or_) * 0.5f * c->width;
            ol = (mid + side) * c->master_gain;
            or_ = (mid - side) * c->master_gain;
        }
        lr[2 * i] = fm_tanhf(ol);
        lr[2 * i + 1] = fm_tanhf(or_);
    }
}

/* ---------------------------------------------------------------- render --- */
void synth_init(void)
{
    int i;
    synth_quality(0);
    sd_memset(leads, 0, sizeof leads);
    for (i = 0; i < SD_LEADS; i++)
        adsr_set(&leads[i].env, 0.008f, 0.35f, 0.72f, 0.28f);
    sd_memset(&bass, 0, sizeof bass);
    adsr_set(&bass.env, 0.003f, 0.25f, 0.65f, 0.07f);
    for (i = 0; i < 256; i++) {                          /* until the mountains give one: a soft saw */
        float x = (float)i / 256.0f;
        pad_tbl[0][i] = pad_tbl[1][i] = sd_sin(x) * 0.7f + sd_sin(2.0f * x) * 0.25f + sd_sin(3.0f * x) * 0.1f;
    }
}

void synth_panic(void)
{
    int i;
    for (i = 0; i < SD_LEADS; i++)
        synth_lead_off(i);
    bass.env.st = E_REL;
    for (i = 0; i < NPAD; i++)
        if (pads[i].st)
            pads[i].st = 2;
}

#ifdef SD_PROFILE
long long sd_prof_now(void);
long long sd_prof[8];
#define PROF(k, x) do { long long t_ = sd_prof_now(); x; sd_prof[k] += sd_prof_now() - t_; } while (0)
#else
#define PROF(k, x) x
#endif
/* the second core's job: the pads and the bells of this block, into vb2 */
static const sd_ctl_t *job_c;
static uint32_t job_n;
static void job_voices(void)
{
    uint32_t i;
    for (i = 0; i < job_n; i++)
        vb2.mus[0][i] = vb2.mus[1][i] = vb2.dly[0][i] = vb2.dly[1][i] = vb2.rev[0][i] = vb2.rev[1][i] = 0.0f;
    PROF(2, pad_block(job_c, job_n, &vb2));
    PROF(3, ping_block(job_c, job_n, &vb2));
}

void synth_render(float *lr, uint32_t n, const sd_ctl_t *c)
{
    uint32_t i;
    int v, two;
    for (i = 0; i < n; i++) {
        bus_mus[0][i] = bus_mus[1][i] = bus_dry[0][i] = bus_dry[1][i] = bus_bass[i] = 0.0f;
        send_dly[0][i] = send_dly[1][i] = send_rev[0][i] = send_rev[1][i] = 0.0f;
    }
    ping_ring = c->bell_ring;
    job_c = c;
    job_n = n;
    two = sd_par_run && sd_par_run(job_voices);          /* the pads and bells on the second core, meanwhile: */
    for (v = 0; v < SD_LEADS; v++)
        PROF(0, lead_block(&leads[v], c, n, v == 0 ? c->lead_pan : sd_clampf(c->lead_pan * 0.5f + 0.25f * (float)(v - 2), -1.0f, 1.0f)));
    PROF(1, bass_block(c, n));
    PROF(4, drum_block(c, n));
    PROF(5, texture_block(c, n));
    if (!two || sd_par_wait() != 0)                      /* (one core, or it dropped the job: here, now) */
        job_voices();
    for (i = 0; i < n; i++) {
        bus_mus[0][i] += vb2.mus[0][i];
        bus_mus[1][i] += vb2.mus[1][i];
        send_dly[0][i] += vb2.dly[0][i];
        send_dly[1][i] += vb2.dly[1][i];
        send_rev[0][i] += vb2.rev[0][i] + bus_bass[i] * 0.05f;
        send_rev[1][i] += vb2.rev[1][i] + bus_bass[i] * 0.05f;
    }
    PROF(6, fx_block(lr, n, c));
}
