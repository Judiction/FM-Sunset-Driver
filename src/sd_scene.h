/* FM1 Sunset Driver - the scene on screen: sky, sun and moon, stars, clouds, mountains, the pseudo-3D road with
 * everything that stands beside it, the weather, the traffic and the car. Draws into g_fb. */
#pragma once
#include "sd_world.h"

typedef struct {
    uint32_t road_i, amb_i;              /* where the car is and where the music is (in 16ths), as heard now */
    float road_f, amb_f;
    float road_rate, drive;              /* 16ths a second; 0 parked .. 1 cruising */
    float hour;                          /* the time of day shown */
    float dt, t;                         /* seconds since the last frame; since boot */
    int sel;                             /* the element being edited (it glows), -1 none */
    float hl;                            /* 0..1 how much it glows now */
    float lead_pulse, player_pulse, chord_pulse;   /* 0..1, decaying flashes from the music */
    uint32_t player_n;                   /* notes played on the keys so far */
    float player_note;                   /* the last one (MIDI) */
} sd_view_t;

void scene_init(void);
void scene_draw(const sd_view_t *v);
float scene_sun_shade(void);             /* 0..1: a cloud in front of the sun (or the moon), for the sound */
void scene_atmos(sd_atmos_t *a);         /* the light of the last frame drawn */
