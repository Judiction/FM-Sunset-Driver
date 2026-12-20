/* FM1 Sunset Driver - pixel art. Each sprite is rows of characters: '.' is transparent, every other character
 * picks a colour from the palette the scene builds for it (lit by the time of day, faded by the fog). */
#pragma once
#include "sd_gfx.h"

/* the player's car, from behind and a little above (the arcade view: roof, rear window, louvred engine deck,
 * spoiler, a black tail-light band): the left half, the right is its mirror. 60 x 34 on screen, drawn 1:1.
 * k outline, L/B/D body light / base / dark, g/G glass and its reflection, r/R tail lights, c slats,
 * p/P plate, t/T tyre, x exhaust */
static const char *const CAR_ROWS[34] = {
    "................kkkkkkkkkkkkkk",
    "...............kLLLLLLLLLLLLLL",
    "..............kLLLLLLLLLLLLLLL",
    ".............kBLLLLLLLLLLLLLLL",
    "............kBBBBBBBBBBBBBBBBB",
    "...........kBkkkkkkkkkkkkkkkkk",
    "..........kBBkgGGggggggggggggg",
    ".........kBBkggGGggggggggggggg",
    "........kBBkgggGGggggggggggggg",
    ".......kBBkggggGGggggggggggggg",
    "......kBBBkkkkkkkkkkkkkkkkkkkk",
    ".....kBBBBBBBBBBBBBBBBBBBBBBBB",
    "....kBDDDDDDDDDDDDDDDDDDDDDDDD",
    "...kBBBBBBBBBBBBBBBBBBBBBBBBBB",
    "...kBDDDDDDDDDDDDDDDDDDDDDDDDD",
    "..kBBBBBBBBBBBBBBBBBBBBBBBBBBB",
    "..kBDDDDDDDDDDDDDDDDDDDDDDDDDD",
    ".kLLLLLLLLLLLLLLLLLLLLLLLLLLLL",
    ".kBBBBBBBBBBBBBBBBBBBBBBBBBBBB",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "krRRRRRRRRrkcccccccccccccccccc",
    "krRRRRRRRRrkkkkkkkkkkkkkkkkkkk",
    "krRRRRRRRRrkcccccccccccccccccc",
    "krrrrrrrrrrkkkkkkkkkkkkkkkkkkk",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    "kBBBBBBBBBBBBBBBBBBBBBBkkkkkkk",
    "kDDDDDDDDDDDDDDDDDDDDDDkpppppp",
    "kDDDDDDDDDDDDDDDDDDDDDDkpPpPPp",
    "kDDDDDDDDDDDDDDDDDDDDDDkkkkkkk",
    "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk",
    ".tttttttttt..kxxk.............",
    ".tTtTtTtTtt..kxxk.............",
    ".tttttttttt...................",
    "..tTtTtTtTt...................",
};
static const sd_sprite_t SPR_CAR = {30, 34, CAR_ROWS};

/* a car on the other lane, from the front (left half, 20 x 11), H headlights */
static const char *const ONC_ROWS[11] = {
    "....kkkkkk", "...kgggggg", "..kgGggggg", ".kkkkkkkkk", "kBBBBBBBBB", "kHHBBBcccc",
    "kHHBBBkkkk", "kBBBBBBBBB", "kkkkkkkkkk", ".tt.......", ".tt.......",
};
static const sd_sprite_t SPR_ONC = {10, 11, ONC_ROWS};

/* fence posts: the left side, one per kick. L/B/D wood or stone, k band */
static const char *const POST_WOOD_ROWS[14] = {
    ".LB.", "LBBD", "LBBD", "kkkk", "LBBD", "LBBD", "LBBD", "kkkk", "LBBD", "LBBD", "LBBD", "LBBD", "DDDD", "DDDD",
};
static const sd_sprite_t SPR_POST_WOOD = {4, 14, POST_WOOD_ROWS};
static const char *const POST_STEEL_ROWS[12] = {
    "kkk", "LBD", "LBD", "LBD", "LBD", "LBD", "LBD", "LBD", "LBD", "LBD", "LBD", "DDD",
};
static const sd_sprite_t SPR_POST_STEEL = {3, 12, POST_STEEL_ROWS};
static const char *const POST_STONE_ROWS[8] = {
    "..LL..", ".LLBB.", "LLBBBD", "LBBBBD", "LBBBBD", "LBBBBD", "LBBBDD", "DDDDDD",
};
static const sd_sprite_t SPR_POST_STONE = {6, 8, POST_STONE_ROWS};
static const char *const POST_NEON_ROWS[14] = {
    ".W.", "NWN", "NWN", "NWN", "NWN", "NWN", "NWN", "NWN", "NWN", "NWN", "NWN", "NWN", "NWN", "kkk",
};
static const sd_sprite_t SPR_POST_NEON = {3, 14, POST_NEON_ROWS};

/* the right side's markers, one per snare: a white post, a black band, a red reflector */
static const char *const MARK_ROWS[12] = {
    ".W.", "WWW", "WRW", "WRW", "WWW", "kkk", "WWW", "WWW", "WWW", "WWW", "WWW", "DDD",
};
static const sd_sprite_t SPR_MARK = {3, 12, MARK_ROWS};

/* a small stake: fills and ghost notes */
static const char *const STAKE_ROWS[6] = {"LB", "LB", "LB", "LB", "LB", "DD"};
static const sd_sprite_t SPR_STAKE = {2, 6, STAKE_ROWS};

/* flowers (5 x 7): P/Q petals, c centre, g stem */
static const char *const FL_DAISY[7] = {".P.P.", "PPcPP", ".PPP.", "..g..", ".gg..", "..g..", "..g.."};
static const char *const FL_TULIP[7] = {".P.P.", ".PPP.", ".QPP.", "..g..", ".gg..", "..gg.", "..g.."};
static const char *const FL_BELL[7] = {"..P..", ".PQP.", "PPQPP", ".P.P.", "..g..", ".gg..", "..g.."};
static const char *const FL_SUN[7] = {".PPP.", "PcccP", "PcccP", ".PPP.", "..g..", "ggg..", "..g.."};
static const char *const FL_LAV[7] = {"..P..", ".PQ..", "..PP.", ".PQ..", "..Pg.", "..g..", ".gg.."};
static const sd_sprite_t SPR_FLOWER[5] = {
    {5, 7, FL_DAISY}, {5, 7, FL_TULIP}, {5, 7, FL_BELL}, {5, 7, FL_SUN}, {5, 7, FL_LAV},
};

/* a tuft of grass */
static const char *const TUFT_ROWS[4] = {"..g..", "g.g.g", "gGgGg", "GGGGG"};
static const sd_sprite_t SPR_TUFT = {5, 4, TUFT_ROWS};

/* a bird, wings up and wings level */
static const char *const BIRD_A[3] = {"b...b", ".b.b.", "..b.."};
static const char *const BIRD_B[3] = {".....", "bb.bb", "..b.."};
static const sd_sprite_t SPR_BIRD[2] = {{5, 3, BIRD_A}, {5, 3, BIRD_B}};
