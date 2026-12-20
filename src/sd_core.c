/* FM1 Sunset Driver - the interface: keys, knobs and buttons; the overlay panel; routes; help; lights.
 *
 *   lower octave (F3..E4)  white: CAR ROAD FENCE FLOWERS MOUNTAINS CLOUDS SKY   black: DRIVE WEATHER TRAFFIC NIGHT STUDIO
 *   upper octave (F4..G5)  play along, always in the scale of the moment
 *   K1..K4                 the selected element's four values (SEL or ALGO: its second page)
 *   SELECT                 the next / previous element        PRESET  browse the saved routes (loads when you stop)
 *   PLAY drive / park      REC detour, hold: new trip         SAVE save to a route (press twice)
 *   ARP arpeggiate keys    SEQ journey (time passes)          LFO wander (slow drift)
 *   FX studio              GLO drive                          ENV clock & speed   EDIT pin the panel
 *   OCT- / OCT+ your keys' octave                             HOME clean view, hold: help */
#include "sd_core.h"
#include "sd_audio.h"
#include "sd_scene.h"
#include "sd_gfx.h"
#include "sd_synth.h"

#define NROUTES 8
#define PANEL_S 3.5f                     /* the panel stays this long after the last touch */
#define HOLD_S 0.7f

/* lower-octave keys 0..11 (F3..E4) to elements */
static const int8_t KEY_EL[12] = {EL_CAR, EL_DRIVE, EL_ROAD, EL_WEATHER, EL_FENCE, EL_TRAFFIC,
                                  EL_FLOWERS, EL_MOUNTAINS, EL_NIGHT, EL_CLOUDS, EL_STUDIO, EL_SKY};
static const uint32_t EL_ACCENT[EL_COUNT] = {0xff6058, 0xf0f0f0, 0xd8a060, 0xff90c8, 0x9ab0ff, 0xe8f0ff,
                                             0xffc860, 0x80ffb0, 0x90d0ff, 0xffe080, 0xc8a0ff, 0xff70e0};
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const MODE_LONG[MODE_N] = {"MAJOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYDIAN", "MINOR"};

static struct {
    int sel, page;
    float since_edit;
    int pinned, clean, hud, help;
    float hour, journey_acc;
    char toast[44];
    float toast_t;
    int ban_mood, ban_mode, ban_tonic, ban_init;
    float ban_t, intro_t;
    int title;                           /* the start screen: up until PLAY (or any other touch) */
    int save_mode, save_slot, last_slot;
    int browsing, browse_slot;
    float browse_t;
    sd_scene_t routes[NROUTES + 1];
    int route_ok[NROUTES + 1];
    uint32_t prev_btn, prev_keys;
    float btn_t[SDB_N];
    int btn_long[SDB_N];
    int dirty;
    float dirty_t;
    float lead_p, player_p, chord_p;
    uint32_t lead_n, chord_n;
    float t, shade;
    int16_t last_journey, last_wander;
    /* the load governor (the FM-1) and its meter on the help page */
    int q, cpu_now, cpu_known, cores;
    float cpu_s, q_t, fps_s, down_hold, since_down;   /* down_hold: how long it waits to take a level back */
    uint32_t xr_last, xruns;
    int octave, arp, playing;
    uint32_t seed_mix;
} U;

/* ------------------------------------------------------------- helpers --- */
static void str_cat(char *d, const char *s, int max)
{
    int n = (int)sd_strlen(d);
    while (*s && n < max - 1)
        d[n++] = *s++;
    d[n] = 0;
}
static void str_int(char *d, int v, int max)
{
    char b[12];
    int n = 0, neg = v < 0;
    uint32_t u = (uint32_t)(neg ? -v : v);
    do {
        b[n++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u && n < 10);
    if (neg)
        b[n++] = '-';
    {
        char r[12];
        int i;
        for (i = 0; i < n; i++)
            r[i] = b[n - 1 - i];
        r[n] = 0;
        str_cat(d, r, max);
    }
}
static void toast(const char *a, const char *b)
{
    U.toast[0] = 0;
    str_cat(U.toast, a, sizeof U.toast);
    if (b)
        str_cat(U.toast, b, sizeof U.toast);
    U.toast_t = 2.2f;
}
static void touch(void)
{
    U.since_edit = 0.0f;
    U.clean = 0;
}
static void changed(void)
{
    U.dirty = 1;
    U.dirty_t = 0.0f;
}
static void select_el(int el)
{
    if (el == U.sel && SD_ELEMS[el].npar > 4 && U.since_edit < PANEL_S)
        U.page ^= 1;
    else
        U.page = 0;
    U.sel = el;
    touch();
}
static void calm_road(void) { g_geo.amp = 0.0f; }   /* a new road fades its bends in */

static void routes_load(void)
{
    int i;
    for (i = 0; i <= NROUTES; i++) {
        U.route_ok[i] = sd_store_load(i, &U.routes[i], sizeof(sd_scene_t)) && sd_scene_valid(&U.routes[i]);
        if (U.route_ok[i])
            sd_scene_fix(&U.routes[i]);
    }
}

/* ------------------------------------------------------------ actions --- */
static void new_trip(void)
{
    const char *name;
    U.seed_mix = sd_hash(U.seed_mix + (uint32_t)(U.t * 1000.0f) + g_pub.frames);
    name = sd_trip_new(&g_scene, U.seed_mix);
    calm_road();
    changed();
    toast("NEW TRIP: ", name);
}
static void detour(void)
{
    g_scene.seed = sd_hash(g_scene.seed + 0x9E3779B9u + (uint32_t)(U.t * 100.0f));
    calm_road();
    changed();
    toast("DETOUR", 0);
}
static void route_save(int slot)
{
    g_scene.magic = SD_SCENE_MAGIC;
    g_scene.version = SD_SCENE_VERSION;
    if (sd_store_save(slot, &g_scene, sizeof g_scene)) {
        U.routes[slot] = g_scene;
        U.route_ok[slot] = 1;
        U.last_slot = slot;
        {
            char b[24] = "SAVED TO ROUTE ";
            str_int(b, slot, sizeof b);
            toast(b, 0);
        }
    } else {
        toast("COULD NOT SAVE", 0);
    }
}
static void route_recall(int slot)
{
    char b[24] = "ROUTE ";
    if (!U.route_ok[slot])
        return;
    g_scene = U.routes[slot];
    U.last_slot = slot;
    calm_road();
    changed();
    str_int(b, slot, sizeof b);
    toast(b, 0);
}

static void button_press(int b)
{
    if (U.save_mode && b != SDB_SAVE) {
        U.save_mode = 0;
        toast("SAVE CANCELLED", 0);
        return;
    }
    if (U.help && b != SDB_HOME) {
        U.help = 0;
        return;
    }
    switch (b) {
    case SDB_FX: select_el(EL_STUDIO); break;
    case SDB_GLO: select_el(EL_DRIVE); break;
    case SDB_SEL:
        if (SD_ELEMS[U.sel].npar > 4)
            U.page ^= 1;
        touch();
        break;
    case SDB_ENV:
        U.hud ^= 1;
        toast(U.hud ? "CLOCK & SPEED ON" : "CLOCK & SPEED OFF", 0);
        break;
    case SDB_EDIT:
        U.pinned ^= 1;
        touch();
        toast(U.pinned ? "PANEL PINNED" : "PANEL HIDES ITSELF", 0);
        break;
    case SDB_LFO:
        if (PV(EL_DRIVE, DRV_WANDER) > 0) {
            U.last_wander = PV(EL_DRIVE, DRV_WANDER);
            PV(EL_DRIVE, DRV_WANDER) = 0;
            toast("WANDER OFF", 0);
        } else {
            PV(EL_DRIVE, DRV_WANDER) = U.last_wander > 0 ? U.last_wander : 35;
            toast("WANDER ON", 0);
        }
        changed();
        break;
    case SDB_SEQ:
        if (PV(EL_SKY, SKY_JOURNEY) > 0) {
            U.last_journey = PV(EL_SKY, SKY_JOURNEY);
            PV(EL_SKY, SKY_JOURNEY) = 0;
            toast("JOURNEY OFF: TIME STANDS STILL", 0);
        } else {
            char t[40] = "JOURNEY: A DAY IN ";
            PV(EL_SKY, SKY_JOURNEY) = U.last_journey > 0 ? U.last_journey : 2;
            str_cat(t, SD_ELEMS[EL_SKY].p[SKY_JOURNEY].labels[PV(EL_SKY, SKY_JOURNEY)], sizeof t);
            toast(t, 0);
        }
        changed();
        break;
    case SDB_ARP:
        U.arp ^= 1;
        sd_cmd(CMD_PANIC, 0);
        toast(U.arp ? "ARPEGGIO ON" : "ARPEGGIO OFF", 0);
        break;
    case SDB_PLAY:
        U.playing ^= 1;
        toast(U.playing ? "DRIVING" : "PARKED: THE MUSIC DRIFTS ON", U.playing && U.intro_t > 0.0f ? ". HOLD HOME FOR HELP" : 0);
        break;
    case SDB_OCTDN:
    case SDB_OCTUP: {
        char t[16] = "OCTAVE ";
        U.octave = sd_clampi(U.octave + (b == SDB_OCTUP ? 1 : -1), -2, 2);
        if (U.octave > 0)
            str_cat(t, "+", sizeof t);
        str_int(t, U.octave, sizeof t);
        toast(t, 0);
        break;
    }
    case SDB_SAVE:
        if (U.save_mode) {
            route_save(U.save_slot);
            U.save_mode = 0;
        } else {
            U.save_mode = 1;
            U.save_slot = U.last_slot > 0 ? U.last_slot : 1;
            U.browsing = 0;
        }
        break;
    default:
        break;
    }
}

static void button_hold(int b)
{
    if (b == SDB_REC)
        new_trip();
    else if (b == SDB_HOME)
        U.help = 1;
}

static void button_release_short(int b)
{
    if (b == SDB_REC)
        detour();
    else if (b == SDB_HOME) {
        if (U.help)
            U.help = 0;
        else {
            U.clean ^= 1;
            if (U.clean)
                U.since_edit = PANEL_S, U.pinned = 0;
            toast(U.clean ? "CLEAN VIEW" : "PANELS BACK", 0);
        }
    }
}

static void input(const sd_input_t *in, float dt)
{
    uint32_t pressed = in->buttons & ~U.prev_btn, released = U.prev_btn & ~in->buttons;
    uint32_t kdown = in->keys & ~U.prev_keys, kup = U.prev_keys & ~in->keys;
    int b, k, i;
    if (U.title) {                       /* any touch ends the start screen; PLAY also drives off */
        int any = pressed != 0 || (kdown & 0xFFFu) != 0;
        for (i = 0; i < SDE_N; i++)
            any |= in->enc[i] != 0;
        if (any) {
            U.title = 0;
            U.intro_t = 0.8f;
        }
    }
    for (b = 0; b < SDB_N; b++) {
        uint32_t m = 1u << b;
        int holdable = (b == SDB_REC || b == SDB_HOME);
        if (pressed & m) {
            U.btn_t[b] = 0.0f;
            U.btn_long[b] = 0;
            if (!holdable)
                button_press(b);
            else if (U.save_mode) {
                U.save_mode = 0;
                U.btn_long[b] = 1;                       /* swallowed */
                toast("SAVE CANCELLED", 0);
            }
        } else if (in->buttons & m) {
            U.btn_t[b] += dt;
            if (holdable && !U.btn_long[b] && U.btn_t[b] >= HOLD_S) {
                U.btn_long[b] = 1;
                button_hold(b);
            }
        }
        if ((released & m) && holdable && !U.btn_long[b])
            button_release_short(b);
    }
    for (k = 0; k < SD_NKEYS; k++) {
        uint32_t m = 1u << k;
        if (kdown & m) {
            if (k < 12) {
                U.help = 0;
                select_el(KEY_EL[k]);
            } else {
                sd_cmd(CMD_KEY_ON, k - 12);
            }
        }
        if ((kup & m) && k >= 12)
            sd_cmd(CMD_KEY_OFF, k - 12);
    }
    U.prev_btn = in->buttons;
    U.prev_keys = in->keys;
    /* encoders */
    if (in->enc[SDE_SELECT]) {
        if (U.save_mode)
            U.save_slot = 1 + ((U.save_slot - 1 + in->enc[SDE_SELECT]) % NROUTES + NROUTES) % NROUTES;
        else {
            U.sel = ((U.sel + in->enc[SDE_SELECT]) % EL_COUNT + EL_COUNT) % EL_COUNT;
            U.page = 0;
            touch();
        }
    }
    if (in->enc[SDE_ALGO]) {
        if (SD_ELEMS[U.sel].npar > 4)
            U.page ^= 1;
        touch();
    }
    if (in->enc[SDE_PRESET]) {
        if (U.save_mode)
            U.save_slot = 1 + ((U.save_slot - 1 + in->enc[SDE_PRESET]) % NROUTES + NROUTES) % NROUTES;
        else {
            if (!U.browsing)
                U.browse_slot = U.last_slot > 0 ? U.last_slot - (in->enc[SDE_PRESET] > 0 ? 1 : -1) : 0;
            U.browse_slot = 1 + ((U.browse_slot - 1 + in->enc[SDE_PRESET]) % NROUTES + NROUTES) % NROUTES;
            U.browsing = 1;
            U.browse_t = 0.0f;
        }
    }
    for (i = 0; i < 4; i++) {
        int32_t d = in->enc[SDE_K1 + i];
        if (!d)
            continue;
        if (U.save_mode) {
            U.save_slot = 1 + ((U.save_slot - 1 + d) % NROUTES + NROUTES) % NROUTES;
            continue;
        }
        if (sd_param_step(U.sel, U.page * 4 + i, d, d >= 2 || d <= -2))
            changed();
        touch();
    }
}

/* ------------------------------------------------------------- drawing --- */
static uint16_t fade(uint32_t hex, float a) { return c565(cscale(rgbh(hex), a)); }

static void text_c(int y, const char *s, uint16_t c, int scale)
{
    gfx_text_shadow((SD_W - gfx_text_w(s, scale)) / 2, y, s, c, scale);
}

/* the start screen, over the parked car: the name, the credit, PLAY to drive off */
static void draw_title(float a)
{
    const char *name = "Sunset Driver";
    int tw = gfx_text_w(name, 2), vw = gfx_text_w(SD_VERSION, 1), x = (SD_W - (tw + 6 + vw)) / 2;
    float pulse = 0.55f + 0.45f * sd_sin(U.t * 0.5f);
    gfx_text_alpha(a);
    gfx_text_shadow(x, 30, name, c565(rgbh(0xffb0c8)), 2);
    gfx_text_shadow(x + tw + 6, 37, SD_VERSION, c565(rgbh(0xffe0b0)), 1);
    text_c(56, "vibe-coded by", c565(rgbh(0xe0e0f0)), 1);
    text_c(67, "BE A STEREOTYPE", c565(rgbh(0xffe0b0)), 1);
    gfx_rect_blend(0, 228, SD_W, 12, c565(rgbh(0x0a0818)), (int)(a * 14.0f));
    text_c(230, "beastereotype.com", c565(rgbh(0xe0e0f0)), 1);
    gfx_text_alpha(a * pulse);
    text_c(90, "PRESS PLAY TO DRIVE", c565(rgbh(0xffffff)), 1);
    gfx_text_alpha(1.0f);
}

static void draw_panel(float a)
{
    const sd_edef_t *e = &SD_ELEMS[U.sel];
    int i, np = e->npar > 4 ? 2 : 1;
    uint32_t acc = EL_ACCENT[U.sel];
    gfx_rect_blend(0, 0, SD_W, 56, c565(rgbh(0x0a0818)), (int)(a * 24.0f));
    gfx_rect_blend(0, 56, SD_W, 1, c565(rgbh(acc)), (int)(a * 20.0f));
    {
        int x = gfx_text_shadow(6, 5, e->name, fade(acc, a), 1);
        gfx_text_shadow(x + 6, 5, e->what, fade(0x9090a8, a), 1);
    }
    if (np > 1) {                                            /* page dots */
        gfx_rect(SD_W - 18, 7, 4, 3, U.page == 0 ? fade(acc, a) : fade(0x505060, a));
        gfx_rect(SD_W - 11, 7, 4, 3, U.page == 1 ? fade(acc, a) : fade(0x505060, a));
    }
    for (i = 0; i < 4; i++) {
        int pi = U.page * 4 + i, x = 5 + i * 59;
        const sd_pdef_t *p;
        char buf[24];
        int16_t v;
        if (pi >= e->npar)
            break;
        p = &e->p[pi];
        v = g_scene.v[U.sel][pi];
        gfx_text_shadow(x, 19, p->name, fade(0x8a8aa0, a), 1);
        sd_param_text(U.sel, pi, v, buf);
        gfx_text_shadow(x, 30, buf, fade(0xffffff, a), 1);
        /* how far along its range */
        {
            float t = (float)(v - p->min) / (float)(p->max - p->min > 0 ? p->max - p->min : 1);
            int w = 52, fw = (int)(t * (float)w + 0.5f);
            if (p->type == PT_ENUM) {
                int n = p->max - p->min + 1, j, dw = (w - (n - 1) * 2) / n;
                if (dw < 2)
                    dw = 2;
                for (j = 0; j < n; j++)
                    gfx_rect(x + j * (dw + 2), 42, dw, 3, j == v - p->min ? fade(acc, a) : fade(0x404052, a));
            } else {
                gfx_rect(x, 42, w, 3, fade(0x303042, a));
                if (p->type == PT_SIGNED)
                    fw = (int)((float)(v - p->min) / (float)(p->max - p->min) * (float)w);
                gfx_rect(x, 42, fw, 3, fade(acc, a));
            }
        }
    }
}

static void draw_hud(void)
{
    char b[24];
    int m = PV(EL_SKY, SKY_TIME), hh = (int)U.hour, mm = (int)((U.hour - (float)hh) * 60.0f);
    (void)m;
    b[0] = 0;
    if (hh < 10)
        str_cat(b, "0", sizeof b);
    str_int(b, hh % 24, sizeof b);
    str_cat(b, ":", sizeof b);
    if (mm < 10)
        str_cat(b, "0", sizeof b);
    str_int(b, mm, sizeof b);
    gfx_text_shadow(5, 4, b, c565(rgbh(0xf0f0f8)), 1);
    b[0] = 0;
    str_int(b, (int)(g_pub.amb_rate * 15.0f * g_pub.drive + 0.5f), sizeof b);
    str_cat(b, " KM/H", sizeof b);
    gfx_text_shadow(SD_W - 5 - gfx_text_w(b, 1), 4, b, c565(rgbh(0xf0f0f8)), 1);
    {
        int x = 5;
        if (PV(EL_SKY, SKY_JOURNEY))
            x = gfx_text_shadow(x, 14, "JOURNEY ", c565(rgbh(0xffd080)), 1);
        if (U.arp)
            x = gfx_text_shadow(x, 14, "ARP ", c565(rgbh(0xff90c8)), 1);
        if (!U.playing)
            gfx_text_shadow(x, 14, "PARKED", c565(rgbh(0xc0c0c0)), 1);
    }
}

static void draw_box_text(int y, const char *s, uint16_t c, float a)
{
    int w = gfx_text_w(s, 1) + 12;
    gfx_rect_blend((SD_W - w) / 2, y - 4, w, 15, c565(rgbh(0x0a0818)), (int)(a * 24.0f));
    text_c(y, s, c, 1);
}

static void draw_routes(void)
{
    int slot = U.save_mode ? U.save_slot : U.browse_slot, i;
    const char *title = U.save_mode ? "SAVE TO ROUTE" : "ROUTES";
    gfx_rect_blend(20, 150, 200, 62, c565(rgbh(0x0a0818)), 26);
    text_c(156, title, c565(rgbh(U.save_mode ? 0xff9080 : 0x90d0ff)), 1);
    for (i = 1; i <= NROUTES; i++) {
        int x = 26 + (i - 1) * 24;
        uint16_t c = i == slot ? c565(rgbh(0xffffff)) : U.route_ok[i] ? c565(rgbh(0x8090c0)) : c565(rgbh(0x404058));
        char n[2] = {(char)('0' + i), 0};
        gfx_rect(x, 168, 20, 16, i == slot ? c565(rgbh(0x3a3060)) : c565(rgbh(0x14122a)));
        gfx_text(x + 7, 173, n, c, 1);
    }
    {
        char b[40];
        b[0] = 0;
        if (U.route_ok[slot]) {
            const sd_scene_t *r = &U.routes[slot];
            int tm = r->v[EL_SKY][SKY_TIME];
            if (tm / 60 < 10)
                str_cat(b, "0", sizeof b);
            str_int(b, tm / 60, sizeof b);
            str_cat(b, ":", sizeof b);
            if (tm % 60 < 10)
                str_cat(b, "0", sizeof b);
            str_int(b, tm % 60, sizeof b);
            str_cat(b, "  ", sizeof b);
            str_int(b, r->v[EL_DRIVE][DRV_SPEED], sizeof b);
            str_cat(b, " KM/H  ", sizeof b);
            str_cat(b, SD_ELEMS[EL_CAR].p[CAR_COLOR].labels[r->v[EL_CAR][CAR_COLOR]], sizeof b);
        } else {
            str_cat(b, "EMPTY", sizeof b);
        }
        text_c(192, b, c565(rgbh(0xc0c0d0)), 1);
        if (U.save_mode)
            text_c(202, "SAVE AGAIN TO CONFIRM", c565(rgbh(0x808098)), 1);
    }
}

/* The load governor: on the FM-1 the audio runs in an interrupt, and what it takes the screen cannot have. Above 72 %
 * (or after a missed block) it sheds a level of what is heard least (sd_synth.h synth_quality), at most every 0.4 s;
 * below 55 % for 5 s it takes one back (and waits longer, up to 60 s, each time one it took back proved too much). */
static void governor(const sd_input_t *in, float dt)
{
    if (dt > 0.0f)
        U.fps_s += (1.0f / dt - U.fps_s) * 0.05f;
    if (in->cpu <= 0)                       /* not known (a computer): nothing to govern */
        return;
    U.cpu_known = 1;
    U.cpu_now = in->cpu - 1;
    U.cores = in->cores;
    U.cpu_s += ((float)U.cpu_now - U.cpu_s) * sd_clampf(dt * 4.0f, 0.0f, 1.0f);
    U.q_t += dt;
    U.since_down += dt;
    if (U.down_hold < 5.0f)
        U.down_hold = 5.0f;
    if (in->xruns != U.xr_last) {
        U.xruns += in->xruns - U.xr_last;
        U.xr_last = in->xruns;
        if (U.q < SD_QMAX && U.q_t > 0.2f) {
            if (U.since_down < 3.0f)            /* it had just taken a level back: wait longer next time */
                U.down_hold = sd_minf(U.down_hold * 2.0f, 60.0f);
            U.q++;
            U.q_t = 0.0f;
        }
    } else if (U.cpu_s > 72.0f && U.q < SD_QMAX && U.q_t > 0.4f) {
        if (U.since_down < 3.0f)
            U.down_hold = sd_minf(U.down_hold * 2.0f, 60.0f);
        U.q++;
        U.q_t = 0.0f;
    } else if (U.cpu_s < 55.0f && U.q > 0 && U.q_t > U.down_hold) {   /* room: take a level back */
        U.since_down = 0.0f;
        U.q--;
        U.q_t = 0.0f;
    }
    g_ui.quality = U.q;
}

static void draw_help(void)
{
    static const char *const LINES[] = {
        "LOW WHITE KEYS  CAR ROAD FENCE", "    FLOWERS MOUNTAINS CLOUDS SKY", "LOW BLACK KEYS  DRIVE WEATHER",
        "    TRAFFIC NIGHT STUDIO", "HIGH KEYS   PLAY ALONG, IN KEY", "K1-K4       EDIT 4 VALUES",
        "SEL / ALGO  NEXT PAGE", "SELECT      NEXT THING", "PRESET      BROWSE ROUTES", "SAVE        SAVE ROUTE (TWICE)",
        "PLAY        DRIVE / PARK", "REC         DETOUR", "HOLD REC    NEW TRIP", "ARP SEQ LFO ARP JOURNEY WANDER",
        "FX / GLO    STUDIO / DRIVE", "OCT - +     OCTAVE OF YOUR KEYS", "ENV / EDIT  CLOCK / PIN PANEL",
        "HOME        CLEAN VIEW",
    };
    int i;
    gfx_rect_blend(0, 0, SD_W, SD_H, c565(rgbh(0x060414)), 27);
    text_c(6, "SUNSET DRIVER " SD_VERSION, c565(rgbh(0xff80a0)), 2);
    for (i = 0; i < (int)(sizeof LINES / sizeof LINES[0]); i++)
        gfx_text(8, 26 + i * 11, LINES[i], c565(rgbh(i == 0 || i == 2 ? 0xffe0a0 : 0xd0d0e0)), 1);
    {                                        /* the meter: the audio's CPU, the governor's level, the frame rate */
        char b[40] = "";
        if (U.cpu_known) {
            str_cat(b, "CPU ", 40);
            str_int(b, U.cpu_now, 40);
            str_cat(b, "%  Q", 40);
            str_int(b, U.q, 40);
            str_cat(b, "  XR ", 40);
            str_int(b, (int)U.xruns, 40);
            if (U.cores > 0) {
                str_cat(b, "  ", 40);
                str_int(b, U.cores, 40);
                str_cat(b, "C", 40);
            }
            str_cat(b, "  ", 40);
        }
        str_int(b, (int)(U.fps_s + 0.5f), 40);
        str_cat(b, " FPS", 40);
        text_c(229, b, c565(rgbh(0x9090b0)), 1);
    }
}

/* --------------------------------------------------------------- public --- */
void sd_init(void)
{
    sd_memset(&U, 0, sizeof U);
    routes_load();
    if (U.route_ok[0])
        g_scene = U.routes[0];
    else
        sd_scene_defaults(&g_scene);
    sd_scene_fix(&g_scene);
    U.sel = EL_CAR;
    U.since_edit = PANEL_S;
    U.hud = 1;
    U.playing = 0;                       /* parked at power-on: PLAY drives off */
    U.hour = (float)PV(EL_SKY, SKY_TIME) / 60.0f;
    U.title = 1;
    U.since_down = 99.0f;
    U.seed_mix = 0x51DE5u;
    g_ui.hour = U.hour;
    g_ui.playing = 0;
    g_geo.amp = 0.0f;
    sd_audio_init();
    scene_init();
}

void sd_render(float *lr, uint32_t n) { sd_audio_render(lr, n); }

void sd_frame(const sd_input_t *in, float dt, uint32_t latency)
{
    sd_view_t v;
    float target, diff, lat_s = (float)latency * SD_ISR, a;
    dt = sd_clampf(dt, 0.0f, 0.1f);
    U.t += dt;
    governor(in, dt);
    U.since_edit += dt;
    input(in, dt);
    /* routes: load the one browsed to once the knob rests */
    if (U.browsing && (U.browse_t += dt) > 0.5f) {
        if (U.route_ok[U.browse_slot] && U.last_slot != U.browse_slot)
            route_recall(U.browse_slot);
        if (U.browse_t > 2.5f)
            U.browsing = 0;
    }
    /* the journey: time passes by itself */
    if (PV(EL_SKY, SKY_JOURNEY) > 0) {
        static const float DAY_MIN[5] = {0.0f, 60.0f, 30.0f, 10.0f, 3.0f};
        U.journey_acc += dt * 1440.0f / (DAY_MIN[PV(EL_SKY, SKY_JOURNEY)] * 60.0f);
        while (U.journey_acc >= 1.0f) {
            U.journey_acc -= 1.0f;
            PV(EL_SKY, SKY_TIME) = (int16_t)((PV(EL_SKY, SKY_TIME) + 1) % 1440);
        }
    }
    /* the sun glides to the time set, the short way round the clock */
    target = (float)PV(EL_SKY, SKY_TIME) / 60.0f;
    diff = target - U.hour;
    if (diff > 12.0f)
        diff -= 24.0f;
    if (diff < -12.0f)
        diff += 24.0f;
    U.hour += diff * sd_clampf(dt * 3.0f, 0.0f, 1.0f);
    if (U.hour < 0.0f)
        U.hour += 24.0f;
    if (U.hour >= 24.0f)
        U.hour -= 24.0f;
    U.shade += (scene_sun_shade() - U.shade) * sd_clampf(dt * 1.5f, 0.0f, 1.0f);
    g_ui.hour = U.hour;
    g_ui.sun_shade = U.shade;
    g_ui.playing = U.playing;
    g_ui.octave = U.octave;
    g_ui.arp = U.arp;
    /* the music's flashes */
    if (g_pub.lead_n != U.lead_n)
        U.lead_p = 1.0f, U.lead_n = g_pub.lead_n;
    if (g_pub.chord_n != U.chord_n)
        U.chord_p = 1.0f, U.chord_n = g_pub.chord_n;
    U.lead_p *= fm_expf(-dt * 5.0f);
    U.chord_p *= fm_expf(-dt * 1.5f);
    /* what is heard now: the engine's positions, less the audio still queued */
    {
        uint32_t ri = g_pub.road_step, ai = g_pub.amb_step;
        float rf = g_pub.road_frac - g_pub.road_rate * lat_s, af = g_pub.amb_frac - g_pub.amb_rate * lat_s;
        while (rf < 0.0f)
            rf += 1.0f, ri--;
        while (af < 0.0f)
            af += 1.0f, ai--;
        v.road_i = ri;
        v.road_f = rf;
        v.amb_i = ai;
        v.amb_f = af;
    }
    sd_geo_update((float)(v.road_i & 0xFFFFFu) + v.road_f, dt);
    v.road_rate = g_pub.road_rate;
    v.drive = g_pub.drive;
    v.hour = U.hour;
    v.dt = dt;
    v.t = U.t;
    a = U.pinned ? 1.0f : sd_clampf((PANEL_S - U.since_edit) / 0.6f, 0.0f, 1.0f);
    if (U.clean || U.help)
        a = 0.0f;
    v.sel = a > 0.0f ? U.sel : -1;
    v.hl = a * (0.55f + 0.45f * fm_sin_turns(U.t * 1.1f)) * 0.8f;
    v.lead_pulse = U.lead_p;
    v.player_pulse = U.player_p;
    v.chord_pulse = U.chord_p;
    v.player_n = g_pub.player_n;
    v.player_note = g_pub.lead_note;
    scene_draw(&v);
    /* the mood banner, when the time of day changes the music */
    if (!U.ban_init && g_pub.chord_n) {
        U.ban_init = 1;
        U.ban_mood = g_pub.mood, U.ban_mode = g_pub.mode, U.ban_tonic = g_pub.tonic;
    } else if (U.ban_init && (g_pub.mood != U.ban_mood || g_pub.mode != U.ban_mode || g_pub.tonic != U.ban_tonic)) {
        U.ban_mood = g_pub.mood, U.ban_mode = g_pub.mode, U.ban_tonic = g_pub.tonic;
        U.ban_t = 3.5f;
    }
    /* overlays */
    if (U.help) {
        draw_help();
    } else {
        if (a > 0.0f)
            draw_panel(a);
        else if (U.hud && !U.clean && !U.title && U.intro_t <= 0.0f)
            draw_hud();
        if (U.title || U.intro_t > 0.0f) {
            if (!U.title)
                U.intro_t -= dt;
            draw_title(U.title ? 1.0f : sd_clampf(U.intro_t / 0.8f, 0.0f, 1.0f));
        } else if (U.ban_t > 0.0f && !U.clean) {
            float ba = sd_clampf(U.ban_t / 0.8f, 0.0f, 1.0f) * sd_clampf((3.5f - U.ban_t) / 0.4f, 0.0f, 1.0f);
            char b[32] = "";
            U.ban_t -= dt;
            gfx_text_alpha(ba);
            text_c(30, SD_MOOD_NAME[U.ban_mood], c565(rgbh(0xffe0b0)), 2);
            str_cat(b, MODE_LONG[U.ban_mode], sizeof b);
            str_cat(b, " IN ", sizeof b);
            str_cat(b, NOTE_NAME[U.ban_tonic % 12], sizeof b);
            text_c(50, b, c565(rgbh(0xe0e0f0)), 1);
            gfx_text_alpha(1.0f);
        }
        if (U.save_mode || (U.browsing && U.browse_t < 2.5f))
            draw_routes();
        if (U.toast_t > 0.0f) {
            float ta = sd_clampf(U.toast_t / 0.4f, 0.0f, 1.0f);
            U.toast_t -= dt;
            gfx_text_alpha(ta);
            draw_box_text(U.save_mode || U.browsing ? 132 : 196, U.toast, c565(rgbh(0xffffff)), ta);
            gfx_text_alpha(1.0f);
        }
    }
    /* autosave, a while after the last change */
    if (U.dirty && (U.dirty_t += dt) > 6.0f) {
        U.dirty = 0;
        sd_store_save(0, &g_scene, sizeof g_scene);
    }
}

void sd_lights(uint32_t *buttons, uint32_t *keys, uint32_t *buttons_dim, uint32_t *keys_dim)
{
    uint32_t b = 0, k = 0, kd = 0, bd = 0;
    int i;
    for (i = 0; i < 12; i++)
        if (KEY_EL[i] == U.sel)
            k |= 1u << i;
    k |= (g_pub.key_lit & 0x7FFFu) << 12;
    for (i = 0; i < 15; i++) {
        int r = ((i - g_pub.chord_deg) % 7 + 7) % 7;
        if (r == 0 || r == 2 || r == 4)
            kd |= 1u << (12 + i);
    }
    if (U.playing || (sd_fract(U.t * 0.8f) < 0.5f)) b |= 1u << SDB_PLAY;   /* parked: PLAY blinks */
    if (U.arp) b |= 1u << SDB_ARP;
    if (PV(EL_SKY, SKY_JOURNEY)) b |= 1u << SDB_SEQ;
    if (PV(EL_DRIVE, DRV_WANDER)) b |= 1u << SDB_LFO;
    if (U.pinned) b |= 1u << SDB_EDIT;
    if (U.hud) bd |= 1u << SDB_ENV;
    if (U.save_mode) b |= 1u << SDB_SAVE;
    if (U.sel == EL_STUDIO) b |= 1u << SDB_FX;
    if (U.sel == EL_DRIVE) b |= 1u << SDB_GLO;
    if (U.octave > 0) b |= 1u << SDB_OCTUP;
    if (U.octave < 0) b |= 1u << SDB_OCTDN;
    *buttons = b;
    *keys = k;
    *buttons_dim = bd;
    *keys_dim = kd & ~k;
}
