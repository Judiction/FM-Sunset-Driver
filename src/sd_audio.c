/* FM1 Sunset Driver - the engine (see sd_audio.h).
 *
 * Two clocks run at the tempo: the music's (chords, melody, sky events: it never stops) and the road's (the car's
 * position: it slows to a halt when PLAY stops the car, and locks back onto the music's bar when it cruises again).
 * Every road segment the car passes plays what stands on it. */
#include "sd_audio.h"
#include "sd_synth.h"

sd_pub_t g_pub;
sd_uin_t g_ui = {18.8f, 0.0f, 1, 0, 0, 0};

/* ------------------------------------------------------------ commands --- */
#define CMDQ 64u
static struct {
    uint8_t type, a;
} cmdq[CMDQ];
static volatile uint32_t cmd_w, cmd_r;
void sd_cmd(int type, int a)
{
    uint32_t w = cmd_w;
    if (w - cmd_r >= CMDQ)
        return;
    cmdq[w & (CMDQ - 1u)].type = (uint8_t)type;
    cmdq[w & (CMDQ - 1u)].a = (uint8_t)a;
    cmd_w = w + 1u;
}

/* ------------------------------------------------------------ composer --- */
#define NO_NOTE (-128)
typedef struct {
    int8_t deg[32];
    uint8_t len[32], vel[32];
} phrase_t;

static struct {
    int mode, tonic, mood;
    uint8_t prog[4];
    int prog_i, deg, have;
    int half_bars_left;
    float voicing[6];
    int nvoice;
    phrase_t phr[3];                     /* A, B and the A of before (variations) */
    int sect_bar;                        /* bar within the 8-bar section */
    int last_deg;
    int phr_ok;                          /* a first phrase has been written */
    float lead_gate;                     /* samples until the generated note ends */
    uint32_t user_step;                  /* the music step the player last played */
    int key_voice[15];                   /* the lead voice each playing key holds (0: none) */
    float key_note[15];
    int next_voice;
    uint32_t arp_i;
    float player_gate[SD_LEADS];
    sd_rng_t rng;
} cp;

static struct {
    uint32_t road_step, amb_step;        /* the next step to play */
    uint32_t road_i, amb_i;              /* the positions, in steps: whole and fraction (no doubles: the */
    float road_f, amb_f;                 /* FM-1's FPU is single precision only) */
    float drive, bpm;
    float wander[4], wph[4];
    float curve;                         /* the road's curvature at the car */
} clk;

static sd_atmos_t at;
static sd_ctl_t ctl;

static int tonic_near(int base)          /* the tonic's MIDI note at or just above base */
{
    return base + (((cp.tonic - base) % 12) + 12) % 12;
}
static float deg_note(int base, int deg) { return (float)(tonic_near(base) + sd_degree_semi(cp.mode, deg)); }

static void phrase_gen(phrase_t *p, float dens, int start, int lift)
{
    static const int8_t MOVES[10] = {-2, -1, -1, 0, 1, 1, 2, 3, -3, 1};
    int i, cur = start, last = -1;
    for (i = 0; i < 32; i++)
        p->deg[i] = NO_NOTE;
    for (i = 0; i < 32; i++) {
        float w = (i & 7) == 0 ? 1.0f : (i & 3) == 0 ? 0.72f : (i & 1) == 0 ? 0.45f : 0.16f;
        float prob = dens * w * 1.15f;
        if (i == 0 && dens > 0.2f)
            prob = 0.85f;
        if (sd_randf(&cp.rng) >= prob)
            continue;
        cur += MOVES[sd_rand(&cp.rng) % 10u];
        if (cur > 9 + lift)
            cur -= 3;
        if (cur < -2 + lift)
            cur += 3;
        p->deg[i] = (int8_t)cur;
        p->vel[i] = (uint8_t)(78 + sd_rand(&cp.rng) % 30u + ((i & 7) == 0 ? 15 : 0));
        if (last >= 0)
            p->len[last] = (uint8_t)sd_clampi(i - last, 1, 8);
        last = i;
    }
    if (last >= 0)
        p->len[last] = (uint8_t)sd_clampi(32 - last, 2, 8);
    for (i = 0; i < 32; i++)                                /* some notes short and detached */
        if (p->deg[i] != NO_NOTE && p->len[i] > 2 && sd_randf(&cp.rng) < 0.3f)
            p->len[i] = (uint8_t)(1 + sd_rand(&cp.rng) % 2u);
    cp.last_deg = cur;
    cp.phr_ok = 1;
}

static void phrase_vary(phrase_t *dst, const phrase_t *src)
{
    int i, n = 0;
    *dst = *src;
    for (i = 31; i >= 0 && n < 2; i--)
        if (dst->deg[i] != NO_NOTE) {
            dst->deg[i] = (int8_t)(dst->deg[i] + (int)(sd_rand(&cp.rng) % 5u) - 2);
            n++;
        }
}

static float density(void)
{
    return sd_clampf(pf(EL_CAR, CAR_MELODY) * (1.0f + clk.wander[2] * 0.4f), 0.0f, 1.0f);
}

/* the pad's voicing: the chord's tones, close, the inversion nearest the last chord */
static void voice_chord(void)
{
    int n = 3 + PV(EL_MOUNTAINS, MTN_LAYERS), i, inv, best_inv = 0, oct;
    float center = 52.0f + pf(EL_MOUNTAINS, MTN_HEIGHT) * 14.0f, best = 1e9f;
    float tones[6], cand[6], pick[6];
    static const int ADD[5] = {0, 2, 4, 6, 8};
    if (n > 5)
        n = 5;
    for (i = 0; i < n; i++)
        tones[i] = (float)(cp.tonic + sd_degree_semi(cp.mode, cp.deg + ADD[i]));
    for (inv = 0; inv < n; inv++)
        for (oct = -1; oct <= 1; oct++) {
            float cost = 0.0f, mean = 0.0f, prev = -99.0f;
            int j;
            for (j = 0; j < n; j++) {
                float t = tones[(inv + j) % n] + (float)(12 * ((inv + j) / n));
                while (t <= prev)
                    t += 12.0f;
                prev = t;
                cand[j] = t;
            }
            for (j = 0; j < n; j++) {                       /* place around the centre */
                cand[j] += 12.0f * (float)oct + 12.0f * fm_floorf((center - cand[0] - 3.0f) / 12.0f + 0.5f);
                mean += cand[j];
            }
            mean /= (float)n;
            cost = sd_absf(mean - center) * 0.6f;
            if (cp.nvoice == n)
                for (j = 0; j < n; j++)
                    cost += sd_absf(cand[j] - cp.voicing[j]);
            if (cost < best) {
                best = cost;
                best_inv = inv * 3 + oct + 1;
                for (j = 0; j < n; j++)
                    pick[j] = cand[j];
            }
        }
    (void)best_inv;
    if (pf(EL_MOUNTAINS, MTN_HEIGHT) > 0.62f && n >= 4)    /* tall mountains: an open voicing (drop 2) */
        pick[n - 2] -= 12.0f;
    for (i = 0; i < n; i++)
        cp.voicing[i] = pick[i];
    cp.nvoice = n;
    synth_pad_chord(cp.voicing, n);
}

static void publish_harmony(void)
{
    uint32_t pcs = 0, sc = 0;
    int i;
    for (i = 0; i < 4; i++)
        pcs |= 1u << ((cp.tonic + sd_degree_semi(cp.mode, cp.deg + 2 * i)) % 12);
    for (i = 0; i < 7; i++)
        sc |= 1u << ((cp.tonic + SD_MODE_STEPS[cp.mode][i]) % 12);
    g_pub.mood = cp.mood;
    g_pub.mode = cp.mode;
    g_pub.tonic = cp.tonic;
    g_pub.chord_deg = cp.deg;
    g_pub.chord_pcs = pcs;
    g_pub.scale_pcs = sc;
}

static void next_chord(void)
{
    uint8_t mode, prog[4];
    int mood = sd_mood_at(g_ui.hour), tonic, scale = PV(EL_STUDIO, STU_SCALE), key = PV(EL_DRIVE, DRV_KEY), i, same;
    sd_mood_music(mood, PV(EL_SKY, SKY_MOON), scale, &mode, prog);
    tonic = scale != SCALE_AUTO ? key : (key + SD_MODE_FROM_KEY[mode]) % 12;
    same = cp.have && mode == cp.mode && tonic == cp.tonic;
    for (i = 0; i < 4 && same; i++)
        same = prog[i] == cp.prog[i];
    cp.mood = mood;
    if (!same) {
        cp.mode = mode;
        cp.tonic = tonic;
        for (i = 0; i < 4; i++)
            cp.prog[i] = prog[i];
        cp.prog_i = 0;
    } else {
        cp.prog_i = (cp.prog_i + 1) & 3;
    }
    cp.have = 1;
    cp.deg = cp.prog[cp.prog_i];
    if (sd_randf(&cp.rng) < pf(EL_DRIVE, DRV_WANDER) * 0.22f && cp.prog_i != 0)
        cp.deg = (cp.deg + 5) % 7;                         /* wander: a third below, the relative chord */
    voice_chord();
    publish_harmony();
    g_pub.chord_n++;
}

/* --------------------------------------------------------- what plays --- */
static float step_s(void) { return 15.0f / clk.bpm; }       /* one 16th, seconds */

static float bass_note(uint32_t code)
{
    int root = cp.tonic + sd_degree_semi(cp.mode, cp.deg), n;
    n = 33 + (((root % 12) - 33 % 12) + 24) % 12;          /* the root in 33..44 */
    if (n > 42)
        n -= 12;
    switch (code) {
    case BASS_FIFTH: return (float)(n + sd_degree_semi(cp.mode, cp.deg + 4) - sd_degree_semi(cp.mode, cp.deg));
    case BASS_OCT: return (float)(n + 12);
    case BASS_THIRD: return (float)(n + sd_degree_semi(cp.mode, cp.deg + 2) - sd_degree_semi(cp.mode, cp.deg));
    case BASS_APPROACH: {
        int nd = cp.prog[(cp.prog_i + 1) & 3];
        return (float)(n + sd_degree_semi(cp.mode, nd - 1) - sd_degree_semi(cp.mode, cp.deg)) +
               (sd_degree_semi(cp.mode, nd - 1) < sd_degree_semi(cp.mode, cp.deg) - 6 ? 12.0f : 0.0f);
    }
    default: return (float)n;
    }
}

static const int PING_OF_KIND[5] = {PING_GLASS, PING_MARIMBA, PING_MUSICBOX, PING_KALIMBA, PING_CHIME};

static void road_step(uint32_t s)
{
    uint32_t v, meet, col, i;
    sd_flower_t f;
    int side;
    float night = at.night;
    if ((v = sd_kick_at(s)) != 0) {
        synth_kick((float)v / 127.0f);
        g_pub.kick_n++;
    }
    if ((v = sd_snare_at(s)) != 0) {
        synth_snare((float)(v & 0xFFu) / 127.0f, (v & 0x100u) != 0);
        g_pub.snare_n++;
    }
    if ((v = sd_ghost_at(s)) != 0) {
        if (v >= 50u)
            synth_snare((float)v / 127.0f * 0.7f, PV(EL_FENCE, FEN_STYLE) == STYLE_STONE);
        else
            synth_perc((float)v / 127.0f);
    }
    if ((v = sd_hat_at(s)) != 0)
        synth_hat((float)(v & 0x7Fu) / 127.0f, (v & 0x80u) != 0);
    if ((v = sd_bass_at(s)) != 0) {
        synth_bass_on(bass_note(v), 0.85f + ((s & 3u) == 0u ? 0.15f : 0.0f), sd_bass_gate() * step_s());
        g_pub.bass_n++;
    }
    for (side = 0; side < 2; side++)
        if (sd_flower_at(s, side, &f)) {
            static const int ARP[5] = {0, 2, 4, 7, 9};
            int base = 62 + (int)(pf(EL_FLOWERS, FLO_HEIGHT) * 14.0f);
            float note = f.scattered ? deg_note(base, f.tone) : deg_note(base, cp.deg + ARP[f.tone]);
            float pan = (side ? 1.0f : -1.0f) * (0.3f + 0.6f * f.lat);
            synth_ping(PING_OF_KIND[f.kind], note, f.vel * (0.55f + 0.45f * at.day), pan, 0.0f, 0.28f + 0.25f * night,
                       ctl.bell_echo);
        }
    if (sd_lamp_at(s) && night > 0.12f) {                    /* under a lamp: a soft strummed chord */
        float lvl = pf(EL_NIGHT, NGT_LEVEL) * night * 0.55f, tint = pf(EL_NIGHT, NGT_TINT);
        int base = 62 + (tint > 0.5f ? 12 : 0);
        for (i = 0; i < 3; i++)
            synth_ping(tint > 0.5f ? PING_GLASS : PING_PLUCK, deg_note(base, cp.deg + 2 * (int)i), lvl, 0.45f,
                       0.035f * (float)i, 0.4f, 0.25f);
    }
    /* a car on the other lane, two beats from meeting us: its swell and whoosh start now */
    if (sd_oncoming((s + 8u) >> 4, &meet, &col) && meet == s + 8u) {
        float pre = 8.0f * step_s(), note = deg_note(62, cp.deg + 4 + (int)(col % 3u) * 2);
        synth_whoosh(pre, 6.0f * step_s(), -0.25f, -1.0f, 0.9f);
        synth_ping_bend(PING_SWELL, note, 0.34f, -0.45f, pre * 0.9f, pre, -2.0f);
    }
}

static void lead_note(int deg, float len_steps, float vel)
{
    int oct = PV(EL_CAR, CAR_OCTAVE), d = deg, r;
    float note;
    /* on the beat, land on a tone of the chord */
    r = (((d - cp.deg) % 7) + 7) % 7;
    if (r == 1 || r == 3 || r == 5)
        d += (sd_rand(&cp.rng) & 1u) ? 1 : -1;
    else if (r == 6)
        d += 1;
    note = deg_note(58 + 12 * oct, d);
    synth_lead_on(0, note, vel, PV(EL_CAR, CAR_GLIDE) > 0 && cp.lead_gate > 0.0f);
    cp.lead_gate = len_steps * step_s() * SD_SR * 0.92f;
    g_pub.lead_note = note;
    g_pub.lead_n++;
}

static void amb_step(uint32_t s)
{
    uint32_t i = s & 15u, bar = s >> 4, star, lstep;
    sd_flock_t fl;
    float night = at.night;
    /* chords: a change every few half-bars */
    if (i == 0u || i == 8u) {
        static const int HB[4] = {8, 4, 2, 1};
        if (--cp.half_bars_left <= 0) {
            cp.half_bars_left = HB[sd_clampi(PV(EL_MOUNTAINS, MTN_CHORDS), 0, 3)];
            next_chord();
        }
    }
    /* the melody: 8-bar sections of 2-bar phrases, A A' B A'' */
    if (i == 0u) {
        if ((bar & 1u) == 0u) {
            int ph = (int)((bar >> 1) & 3u);
            if (ph == 0) {
                if (!cp.phr_ok || sd_randf(&cp.rng) < 0.35f + pf(EL_DRIVE, DRV_WANDER) * 0.5f)
                    phrase_gen(&cp.phr[0], density(), cp.deg + (int)(sd_rand(&cp.rng) % 3u) * 2, 0);
                phrase_gen(&cp.phr[1], density() * 1.1f, cp.last_deg, 2);
            } else if (ph == 1 || ph == 3) {
                phrase_vary(&cp.phr[2], &cp.phr[0]);
            }
            cp.sect_bar = ph;
        }
    }
    if (density() > 0.01f && (s - cp.user_step) > 32u && !g_ui.arp) {
        const phrase_t *p = cp.sect_bar == 0 ? &cp.phr[0] : cp.sect_bar == 2 ? &cp.phr[1] : &cp.phr[2];
        uint32_t k = s & 31u;
        if (p->deg[k] != NO_NOTE)
            lead_note(p->deg[k], (float)p->len[k], (float)p->vel[k] / 127.0f);
    }
    /* the arpeggiator: the playing keys held, one a 16th */
    if (g_ui.arp) {
        int k, held[15], n = 0;
        for (k = 0; k < 15; k++)
            if (cp.key_voice[k])
                held[n++] = k;
        if (n) {
            int k2 = held[cp.arp_i++ % (uint32_t)n];
            synth_lead_on(1, cp.key_note[k2], 0.8f, 0);
            cp.player_gate[1] = step_s() * SD_SR * 0.8f;
            g_pub.player_n++;
        }
    }
    /* stars glinting at night */
    if (sd_star_glint(s, night, &star)) {
        int base = 79 + (int)(star % 3u) * 2;
        synth_ping(PING_STAR, deg_note(base, cp.deg + 2 * (int)(star % 4u)), 0.42f * pf(EL_NIGHT, NGT_LEVEL) * night,
                   sd_unit(sd_hash(star * 31u + 7u)) * 1.6f - 0.8f, 0.0f, 0.75f, 0.45f);
    }
    /* birds crossing the sky */
    if (sd_flock(s >> 5, &fl) && sd_chirp(s >> 5, s & 31u)) {
        static const int PENTA[5] = {0, 1, 2, 4, 5};
        float t = (float)(s & 31u) / 32.0f, x = fl.dir ? 1.0f - t : t, song = pf(EL_TRAFFIC, TRF_SONG);
        uint32_t h = sd_hash3(s, g_scene.seed, 0xB1u), nn = 1u + (h >> 5) % 3u, j;
        int base = 74 + (int)(song * 7.0f);
        for (j = 0; j < nn; j++) {
            int d = song > 0.5f ? PENTA[(sd_hash(s >> 5) + j) % 5u] : PENTA[(h >> (8 + 3 * j)) % 5u];
            synth_ping(PING_BIRD, deg_note(base, d), 0.5f * (0.3f + 0.7f * at.day), x * 1.6f - 0.8f, 0.07f * (float)j,
                       0.3f, 0.2f);
        }
    }
    /* raindrops plinking */
    if (pf(EL_WEATHER, WEA_RAIN) > 0.0f && sd_unit(sd_hash3(s, g_scene.seed, 0xD4u)) < pf(EL_WEATHER, WEA_RAIN) * 0.3f) {
        uint32_t h = sd_hash3(s, 3u, 0xD5u);
        synth_ping(PING_DROP, deg_note(76, (int)(h % 7u)), 0.22f * pf(EL_WEATHER, WEA_RAIN), sd_bi(h >> 3) * 0.9f,
                   0.0f, 0.4f, 0.35f);
    }
    /* lightning, and its thunder a moment later */
    if (sd_lightning(bar, &lstep) && lstep == s) {
        g_pub.flash_step = s;
        g_pub.flash_n++;
        synth_thunder(0.55f + 0.45f * pf(EL_WEATHER, WEA_STORM), 0.0f);   /* with the flash, not after it */
    }
}

/* ------------------------------------------------------------ controls --- */
static void controls(void)
{
    float day, bright, tone = pf(EL_CAR, CAR_TONE), curves = pf(EL_ROAD, ROAD_CURVES), kabs;
    float fog = pf(EL_WEATHER, WEA_FOG), rain = pf(EL_WEATHER, WEA_RAIN), haze = pf(EL_MOUNTAINS, MTN_HAZE);
    float cover = pf(EL_CLOUDS, CLD_COVER), fluff = pf(EL_CLOUDS, CLD_FLUFF), beats;
    static const float DLY_BEATS[4] = {0.5f, 0.75f, 1.0f, 1.5f};
    int k;
    sd_atmos(g_ui.hour, &at);
    day = at.day;
    bright = sd_clampf(0.36f + 0.52f * day + 0.14f * at.golden - 0.22f * g_ui.sun_shade - 0.2f * rain, 0.2f, 1.0f);
    kabs = sd_absf(clk.curve);
    /* wander: four slow random walks */
    for (k = 0; k < 4; k++) {
        clk.wph[k] += (0.013f + 0.007f * (float)k) * (float)SD_CTL * SD_ISR;
        clk.wander[k] = sd_vnoise(clk.wph[k], g_scene.seed + (uint32_t)k * 101u) * pf(EL_DRIVE, DRV_WANDER);
    }
    tone = sd_clampf(tone + clk.wander[0] * 0.25f, 0.0f, 1.0f);
    ctl.lead_color = PV(EL_CAR, CAR_COLOR);
    ctl.lead_cut = (220.0f + 3600.0f * tone * tone) * (0.55f + 0.45f * bright) * (1.0f + 0.7f * kabs * curves);
    ctl.lead_res = 0.7f + 0.4f * tone;
    ctl.lead_level = pf(EL_CAR, CAR_LEVEL) * 0.5f;
    ctl.lead_echo = pf(EL_CAR, CAR_ECHO) * 0.65f;
    ctl.lead_vib = pf(EL_CAR, CAR_VIBRATO);
    ctl.lead_glide = pf(EL_CAR, CAR_GLIDE) * 0.28f;
    ctl.lead_pan = sd_clampf(clk.curve * 0.9f, -0.8f, 0.8f);
    ctl.lead_env = 0.2f + 0.35f * tone;
    ctl.bass_surface = PV(EL_ROAD, ROAD_SURFACE);
    ctl.bass_cut = (160.0f + 700.0f * bright) * (ctl.bass_surface == SURF_SMOOTH ? 2.0f : 1.0f);
    ctl.bass_level = pf(EL_ROAD, ROAD_BASSLVL) * 0.25f;
    ctl.pad_level = pf(EL_MOUNTAINS, MTN_LEVEL) * (0.17f + 0.05f * at.night) * (1.0f + clk.wander[3] * 0.2f);
    ctl.pad_cut = (450.0f + 5200.0f * pf(EL_MOUNTAINS, MTN_HEIGHT)) * (0.4f + 0.6f * bright) * (1.0f - 0.6f * haze) *
                  (1.0f + 0.9f * kabs * curves) * (1.0f - 0.5f * fog) * (1.0f + 0.35f * clk.wander[1]);
    ctl.pad_att = 0.06f + 2.6f * pf(EL_MOUNTAINS, MTN_SWELL) * pf(EL_MOUNTAINS, MTN_SWELL);
    ctl.pad_rel = 0.35f + 3.2f * pf(EL_MOUNTAINS, MTN_SWELL);
    ctl.pad_shimmer = pf(EL_MOUNTAINS, MTN_SNOW) * 0.32f;
    ctl.pad_width = 0.35f + 0.6f * pf(EL_STUDIO, STU_WIDTH);
    ctl.bell_level = pf(EL_FLOWERS, FLO_LEVEL) * 0.2f;
    ctl.bell_echo = pf(EL_FLOWERS, FLO_ECHO) * 0.7f;
    ctl.bell_ring = pf(EL_FLOWERS, FLO_RING);
    ctl.bell_trem = pf(EL_FLOWERS, FLO_BREEZE) * (0.5f + 0.5f * pf(EL_WEATHER, WEA_WIND));
    ctl.kit = PV(EL_FENCE, FEN_STYLE);
    ctl.punch = pf(EL_FENCE, FEN_PUNCH);
    ctl.snap = pf(EL_FENCE, FEN_SNAP);
    ctl.drum_level = pf(EL_FENCE, FEN_LEVEL) * 0.34f;
    ctl.hat_tone = pf(EL_ROAD, ROAD_HATTONE);
    ctl.hat_level = pf(EL_ROAD, ROAD_HATLVL) * 0.75f;
    ctl.rain = rain * rain * 0.8f + rain * 0.2f;
    ctl.wind = pf(EL_WEATHER, WEA_WIND);
    ctl.engine = pf(EL_DRIVE, DRV_ENGINE) * (0.25f + 0.75f * clk.drive);
    ctl.engine_note = (float)(28 + ((cp.tonic - 28) % 12 + 12) % 12);
    ctl.engine_rpm = 8.0f + 26.0f * clk.drive * clk.bpm / 150.0f;
    ctl.traffic_level = pf(EL_TRAFFIC, TRF_LEVEL) * 0.6f;
    beats = DLY_BEATS[sd_clampi(PV(EL_STUDIO, STU_DELAY), 0, 3)];
    ctl.dly_time = beats * 60.0f / clk.bpm;
    while (ctl.dly_time > 0.72f)
        ctl.dly_time *= 0.5f;
    ctl.dly_fb = sd_minf(pf(EL_STUDIO, STU_FEEDBACK) * 0.78f + rain * 0.1f, 0.88f);
    ctl.dly_tone = 0.25f + 0.45f * bright;
    ctl.rev_size = 0.55f + 0.7f * fluff + 0.18f * at.night;
    ctl.rev_damp = sd_clampf(0.12f + 0.3f * bright * (1.0f - 0.4f * fluff), 0.06f, 0.6f);
    ctl.rev_mix = pf(EL_STUDIO, STU_REVERB) * (0.35f + 0.65f * cover) * 0.9f + at.night * 0.12f + fog * 0.25f;
    ctl.cho_rate = 0.12f + 1.3f * pf(EL_CLOUDS, CLD_DRIFT);
    ctl.cho_depth = pf(EL_CLOUDS, CLD_SOFT);
    ctl.pha_rate = 0.04f + 0.55f * pf(EL_ROAD, ROAD_BENDS);
    ctl.pha_depth = sd_minf(pf(EL_STUDIO, STU_PHASER) * 0.6f + kabs * curves * 0.8f, 1.0f);
    ctl.pha_fb = 0.45f;
    ctl.pump = pf(EL_STUDIO, STU_PUMP);
    ctl.tape = pf(EL_STUDIO, STU_TAPE);
    ctl.width = 0.4f + 1.1f * pf(EL_STUDIO, STU_WIDTH);
    ctl.master_cut = fog > 0.0f ? 18000.0f * fm_exp2f(-3.6f * fog) : 18000.0f;
    ctl.master_gain = 1.1f;
    ctl.night = at.night;
}

/* ------------------------------------------------------------- render --- */
void sd_audio_init(void)
{
    sd_memset(&cp, 0, sizeof cp);
    sd_memset(&clk, 0, sizeof clk);
    cp.rng.s = 0xC0DE1234u;
    {
        int p, i;
        for (p = 0; p < 3; p++)
            for (i = 0; i < 32; i++)
                cp.phr[p].deg[i] = NO_NOTE;
    }
    cp.half_bars_left = 0;
    clk.bpm = (float)PV(EL_DRIVE, DRV_SPEED);
    clk.drive = 0.0f;                    /* standing still until PLAY */
    synth_init();
    controls();
}

static void commands(void)
{
    while (cmd_r != cmd_w) {
        uint8_t t = cmdq[cmd_r & (CMDQ - 1u)].type, a = cmdq[cmd_r & (CMDQ - 1u)].a;
        cmd_r++;
        if (t == CMD_KEY_ON && a < 15u) {
            float note = deg_note(58 + 12 * PV(EL_CAR, CAR_OCTAVE) + 12 * g_ui.octave, a);
            int v;
            cp.key_note[a] = note;
            cp.user_step = clk.amb_step;
            if (g_ui.arp) {
                cp.key_voice[a] = 1;
                continue;
            }
            v = 1 + cp.next_voice;
            cp.next_voice = (cp.next_voice + 1) % (SD_LEADS - 1);
            cp.key_voice[a] = v;
            synth_lead_on(v, note, 0.85f, 0);
            cp.player_gate[v] = -1.0f;
            g_pub.player_n++;
        } else if (t == CMD_KEY_OFF && a < 15u) {
            if (cp.key_voice[a] && !g_ui.arp) {
                int v = cp.key_voice[a], k, other = 0;
                for (k = 0; k < 15; k++)
                    if (k != a && cp.key_voice[k] == v)
                        other = 1;
                if (!other)
                    synth_lead_off(v);
            }
            cp.key_voice[a] = 0;
        } else if (t == CMD_PANIC) {
            int k;
            synth_panic();
            for (k = 0; k < 15; k++)
                cp.key_voice[k] = 0;
        }
    }
}

void sd_audio_render(float *lr, uint32_t n)
{
    uint32_t off = 0;
    commands();
    {
        static int q_now;
        if (g_ui.quality != q_now) {         /* the governor moved: shed (or take back) voices and effects */
            q_now = g_ui.quality;
            synth_quality(q_now);
        }
    }
    while (off < n) {
        uint32_t m = n - off > SD_CTL ? SD_CTL : n - off, k, lit = 0;
        float rate, road_rate, dt = (float)m * SD_ISR, bpm_t = (float)PV(EL_DRIVE, DRV_SPEED);
        float dtarget = g_ui.playing ? 1.0f : 0.0f;
        /* tempo and the car's speed */
        clk.bpm += (bpm_t - clk.bpm) * sd_clampf(dt * 2.5f, 0.0f, 1.0f);
        if (dtarget > clk.drive)
            clk.drive = sd_minf(dtarget, clk.drive + dt * (0.12f + 0.35f * clk.drive));
        else
            clk.drive = sd_maxf(dtarget, clk.drive - dt * (0.07f + 0.3f * clk.drive));
        rate = clk.bpm / 15.0f;                              /* 16ths a second */
        road_rate = rate * clk.drive;
        if (clk.drive > 0.97f) {                             /* cruising: lock onto the music's bar */
            float err = (float)((clk.amb_i - clk.road_i) & 15u) + clk.amb_f - clk.road_f;
            if (err >= 8.0f)
                err -= 16.0f;
            road_rate *= 1.0f + sd_clampf(err * 0.12f, -0.18f, 0.18f);
        }
        clk.curve = sd_curve((float)(clk.road_i & 0xFFFFFu) + clk.road_f);
        /* what passes in this block */
        clk.amb_f += rate * dt;
        while (clk.amb_f >= 1.0f)
            clk.amb_f -= 1.0f, clk.amb_i++;
        clk.road_f += road_rate * dt;
        while (clk.road_f >= 1.0f)
            clk.road_f -= 1.0f, clk.road_i++;
        while ((int32_t)(clk.amb_i - clk.amb_step) >= 0)
            amb_step(clk.amb_step++);
        while ((int32_t)(clk.road_i - clk.road_step) > 0 ||
               (clk.road_i == clk.road_step && clk.road_f >= sd_swing(clk.road_step)))
            road_step(clk.road_step++);
        /* note lengths */
        if (cp.lead_gate > 0.0f && (cp.lead_gate -= (float)m) <= 0.0f)
            synth_lead_off(0);
        for (k = 1; k < SD_LEADS; k++)
            if (cp.player_gate[k] > 0.0f && (cp.player_gate[k] -= (float)m) <= 0.0f)
                synth_lead_off((int)k);
        controls();
        synth_render(lr + 2u * off, m, &ctl);
        off += m;
        /* what the screen reads */
        g_pub.road_step = clk.road_i;
        g_pub.road_frac = clk.road_f;
        g_pub.amb_step = clk.amb_i;
        g_pub.amb_frac = clk.amb_f;
        g_pub.road_rate = road_rate;
        g_pub.amb_rate = rate;
        g_pub.drive = clk.drive;
        for (k = 0; k < 15; k++)
            if (cp.key_voice[k])
                lit |= 1u << k;
        g_pub.key_lit = lit;
    }
    g_pub.frames += n;
}
