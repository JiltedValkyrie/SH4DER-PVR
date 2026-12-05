/* SH4DER-PVR demo: the weather scene (data and the scene's own build): a night street with one lamp, a house whose
   doorway opens on a dry room, two placed puddles, the gust schedule, and the cost run's settings, moves and walk

   demo/weather/weather_scene.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   weather.c draws this with the library's weather: the effect world (include/sh4der_fxbase.h), the rain
   (include/sh4der_emit.h, RAIN), the splashes (include/sh4der_splash.h) and the puddles (include/sh4der_puddle.h), and
   times it with the library's cost sweep (include/sh4der_costsweep.h) over the moves of include/sh4der_campath.h. This
   file is the scene only: where the boxes, the house, the lamp and the puddles stand, the street's quads and their
   colours, the gust schedule (a table: the gusts are the game's input, and a game takes them from its audio), the run's
   tables. Plain C, host tested (demo/weather/test/weather_scene_test.c).

   The street: 30 x 30 m of ground in 2 m cells, lit at load by the one lamp (a fixed light). The house: 10 x 6 x 4 m,
   its front wall at z = 8 with a doorway 1.5 m wide and 2.2 m high; inside is a dry box, so no rain falls in the room.
   The rain box covers the street, 22 x 22 m at full weight, feathered over 4 m beyond to the ground's edge. Two placed
   puddles; the hashed ones at the puddle record's defaults.

   The camera is the effect world's, set at the cost sweep's poses by include/sh4der_fxcam.h (sh4der_fxcam_pose); the
   street's quads go through sh4der_fxcam_quad with the same world, cut at WX_NEAR.

   Every value here is invented for the test scene, to tune by eye. */

#ifndef WEATHER_SCENE_H
#define WEATHER_SCENE_H

#include <stdint.h>
#include "sh4der_fxbase.h"
#include "sh4der_emit.h"
#include "sh4der_splash.h"
#include "sh4der_puddle.h"
#include "sh4der_costsweep.h"
#include "sh4der_fxcam.h"

#define WX_DT        (1.0f / 30.0f)     /* the effect world's step a frame, seconds: the campath speeds are a frame at 30 a second */
#define WX_W         640
#define WX_H         480
#define WX_EYE_Y     1.7f               /* the eye's height, metres */
#define WX_PITCH     (-0.12f)           /* radians, a little down */
#define WX_FOV_Y     0.9f               /* radians, vertical */
#define WX_NEAR      0.1f               /* the street's quads are cut this far in front of the eye, metres */
static const float wx_uv0[4][2] = { { 0.0f, 0.0f } };   /* the street is untextured: every texture place 0 */
#define WX_SEED      5

/* the wind: its direction (degrees, 0 blows toward +z), calm and gust speeds, m/s */
#define WX_WIND_DIR  30.0f
#define WX_WIND_BASE 1.5f
#define WX_WIND_PEAK 8.0f

/* the boxes */
#define WX_RAIN_HX   11.0f              /* the rain box's half sizes, metres; its centre is the origin; the feather is outside them */
#define WX_RAIN_HY   6.0f
#define WX_RAIN_HZ   11.0f
#define WX_RAIN_FEATHER 4.0f
#define WX_HOUSE_X0  (-5.0f)            /* the house */
#define WX_HOUSE_X1  5.0f
#define WX_HOUSE_Z0  8.0f
#define WX_HOUSE_Z1  14.0f
#define WX_HOUSE_Y1  4.0f
#define WX_DOOR_HW   0.75f              /* the doorway's half width and its height, metres */
#define WX_DOOR_H    2.2f
#define WX_ROOM_FEATHER 0.3f            /* the dry box's edge */

/* the lamp: a fixed light at load */
#define WX_LAMP_X    4.0f
#define WX_LAMP_Y    4.5f
#define WX_LAMP_Z    2.0f
#define WX_LAMP_REACH 9.0f              /* the lamp's light on the ground ends here, metres */

#define WX_GROUND_HALF 15.0f            /* the ground's half size and cell, metres */
#define WX_GROUND_CELL 2.0f
#define WX_QUADS_MAX 320u

/* one quad of the street: four corners in order round it, a colour each */
typedef struct wx_quad {
    float p[4][3];
    uint32_t argb[4];
} wx_quad_t;

static wx_quad_t wx_quad[WX_QUADS_MAX];
static unsigned wx_nquad;

static inline uint32_t wx_rgb_(float r, float g, float b) {
    return 0xFF000000u | ((uint32_t)(sh4der_sat_(r) * 255.0f + 0.5f) << 16) | ((uint32_t)(sh4der_sat_(g) * 255.0f + 0.5f) << 8) |
           (uint32_t)(sh4der_sat_(b) * 255.0f + 0.5f);
}

/* a colour lit by the lamp at a point: the base dark, plus the lamp's warm light falling off to its reach */
static inline uint32_t wx_lit_(float r, float g, float b, float x, float y, float z) {
    const float d = sh4der_sqrt_(sh4der_len2_(x - WX_LAMP_X, z - WX_LAMP_Z) + (y - WX_LAMP_Y) * (y - WX_LAMP_Y));
    const float k = sh4der_sat_(1.0f - d * (1.0f / WX_LAMP_REACH));
    const float l = k * k * 1.6f;

    return wx_rgb_(r * (0.25f + l), g * (0.25f + 0.85f * l), b * (0.25f + 0.55f * l));
}

static inline void wx_add_(float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2,
                           float x3, float y3, float z3, float r, float g, float b) {
    wx_quad_t *q;
    unsigned i;

    if (wx_nquad >= WX_QUADS_MAX) return;
    q = &wx_quad[wx_nquad++];
    q->p[0][0] = x0; q->p[0][1] = y0; q->p[0][2] = z0;
    q->p[1][0] = x1; q->p[1][1] = y1; q->p[1][2] = z1;
    q->p[2][0] = x2; q->p[2][1] = y2; q->p[2][2] = z2;
    q->p[3][0] = x3; q->p[3][1] = y3; q->p[3][2] = z3;
    for (i = 0; i < 4u; i++) q->argb[i] = wx_lit_(r, g, b, q->p[i][0], q->p[i][1], q->p[i][2]);
}

/* an upright wall from (x0, z0) to (x1, z1), y0 .. y1 */
static inline void wx_wall_(float x0, float z0, float x1, float z1, float y0, float y1, float r, float g, float b) {
    wx_add_(x0, y0, z0, x1, y0, z1, x1, y1, z1, x0, y1, z0, r, g, b);
}

/* a box's four sides and its top */
static inline void wx_box_(float x0, float x1, float y0, float y1, float z0, float z1, float r, float g, float b) {
    wx_wall_(x0, z0, x1, z0, y0, y1, r, g, b);
    wx_wall_(x1, z0, x1, z1, y0, y1, r, g, b);
    wx_wall_(x1, z1, x0, z1, y0, y1, r, g, b);
    wx_wall_(x0, z1, x0, z0, y0, y1, r, g, b);
    wx_add_(x0, y1, z0, x1, y1, z0, x1, y1, z1, x0, y1, z1, r, g, b);
}

/* the street's quads, once at load; returns how many */
static inline unsigned wx_build(void) {
    const unsigned n = (unsigned)(2.0f * WX_GROUND_HALF / WX_GROUND_CELL + 0.5f);
    unsigned i, j;

    wx_nquad = 0u;
    for (j = 0; j < n; j++)
        for (i = 0; i < n; i++) {
            const float x0 = -WX_GROUND_HALF + (float)i * WX_GROUND_CELL, z0 = -WX_GROUND_HALF + (float)j * WX_GROUND_CELL;
            const float x1 = x0 + WX_GROUND_CELL, z1 = z0 + WX_GROUND_CELL;
            const int floor = x0 >= WX_HOUSE_X0 && x1 <= WX_HOUSE_X1 && z0 >= WX_HOUSE_Z0 && z1 <= WX_HOUSE_Z1;

            if (floor) wx_add_(x0, 0.0f, z0, x1, 0.0f, z0, x1, 0.0f, z1, x0, 0.0f, z1, 0.45f, 0.36f, 0.28f);   /* the room's boards */
            else wx_add_(x0, 0.0f, z0, x1, 0.0f, z0, x1, 0.0f, z1, x0, 0.0f, z1, 0.20f, 0.21f, 0.24f);       /* wet asphalt */
        }
    /* the house: the front wall round the doorway, the other three, the roof */
    wx_wall_(WX_HOUSE_X0, WX_HOUSE_Z0, -WX_DOOR_HW, WX_HOUSE_Z0, 0.0f, WX_HOUSE_Y1, 0.55f, 0.50f, 0.46f);
    wx_wall_(WX_DOOR_HW, WX_HOUSE_Z0, WX_HOUSE_X1, WX_HOUSE_Z0, 0.0f, WX_HOUSE_Y1, 0.55f, 0.50f, 0.46f);
    wx_wall_(-WX_DOOR_HW, WX_HOUSE_Z0, WX_DOOR_HW, WX_HOUSE_Z0, WX_DOOR_H, WX_HOUSE_Y1, 0.55f, 0.50f, 0.46f);
    wx_wall_(WX_HOUSE_X1, WX_HOUSE_Z0, WX_HOUSE_X1, WX_HOUSE_Z1, 0.0f, WX_HOUSE_Y1, 0.50f, 0.46f, 0.42f);
    wx_wall_(WX_HOUSE_X1, WX_HOUSE_Z1, WX_HOUSE_X0, WX_HOUSE_Z1, 0.0f, WX_HOUSE_Y1, 0.50f, 0.46f, 0.42f);
    wx_wall_(WX_HOUSE_X0, WX_HOUSE_Z1, WX_HOUSE_X0, WX_HOUSE_Z0, 0.0f, WX_HOUSE_Y1, 0.50f, 0.46f, 0.42f);
    wx_add_(WX_HOUSE_X0, WX_HOUSE_Y1, WX_HOUSE_Z0, WX_HOUSE_X1, WX_HOUSE_Y1, WX_HOUSE_Z0, WX_HOUSE_X1, WX_HOUSE_Y1, WX_HOUSE_Z1,
            WX_HOUSE_X0, WX_HOUSE_Y1, WX_HOUSE_Z1, 0.30f, 0.22f, 0.20f);
    /* the lamp: a post and a head */
    wx_box_(WX_LAMP_X - 0.07f, WX_LAMP_X + 0.07f, 0.0f, WX_LAMP_Y - 0.15f, WX_LAMP_Z - 0.07f, WX_LAMP_Z + 0.07f, 0.12f, 0.12f, 0.13f);
    wx_box_(WX_LAMP_X - 0.25f, WX_LAMP_X + 0.25f, WX_LAMP_Y - 0.15f, WX_LAMP_Y + 0.05f, WX_LAMP_Z - 0.25f, WX_LAMP_Z + 0.25f, 1.0f, 0.85f, 0.55f);
    return wx_nquad;
}

/* the effect world's boxes: the rain over the street, the dry room */
static inline void wx_world(sh4der_fxworld_t *w) {
    sh4der_fx_init(w, WX_SEED);
    sh4der_fx_volume(w, 0, 0.0f, WX_RAIN_HY, 0.0f, WX_RAIN_HX, WX_RAIN_HY, WX_RAIN_HZ, WX_RAIN_FEATHER, 1.0f, 0);
    sh4der_fx_volume(w, 1, 0.5f * (WX_HOUSE_X0 + WX_HOUSE_X1), 0.5f * WX_HOUSE_Y1, 0.5f * (WX_HOUSE_Z0 + WX_HOUSE_Z1),
                     0.5f * (WX_HOUSE_X1 - WX_HOUSE_X0), 0.5f * WX_HOUSE_Y1, 0.5f * (WX_HOUSE_Z1 - WX_HOUSE_Z0), WX_ROOM_FEATHER, 1.0f, 1);
}

/* the two placed puddles: one under the lamp's light, one by the doorstep */
static inline void wx_puddles(sh4der_puddle_t *p) {
    sh4der_puddle_place(p, 0, 2.5f, 0.0f, 1.0f, 1.3f);
    sh4der_puddle_place(p, 1, -2.0f, 0.0f, 5.5f, 0.9f);
}

/* ---- the gust schedule: (seconds, gust 0..1), read with a straight line between, the last back to the first ---- */
static const float wx_gusts[][2] = {
    { 0.0f, 0.10f }, { 4.0f, 0.15f }, { 6.0f, 0.90f }, { 8.0f, 0.70f }, { 10.0f, 0.20f },
    { 14.0f, 0.10f }, { 15.5f, 0.60f }, { 17.0f, 0.25f }, { 20.0f, 0.10f },
};
#define WX_GUSTS (sizeof wx_gusts / sizeof wx_gusts[0])
#define WX_GUST_PERIOD 20.0f

static inline float wx_gust_at(float t) {
    unsigned i;

    t -= WX_GUST_PERIOD * shz_floorf(t * (1.0f / WX_GUST_PERIOD));
    for (i = 1u; i < WX_GUSTS; i++)
        if (t <= wx_gusts[i][0]) {
            const float a = wx_gusts[i - 1u][0], k = (t - a) * sh4der_div_(1.0f, wx_gusts[i][0] - a);

            return sh4der_lerp_(wx_gusts[i - 1u][1], wx_gusts[i][1], k);
        }
    return wx_gusts[WX_GUSTS - 1u][1];
}

/* a frame's wind from the schedule at frame f: the gust now and SH4DER_FX_AHEAD_FRAMES ahead */
static inline void wx_wind(sh4der_fxworld_t *w, unsigned f) {
    sh4der_fx_wind(w, wx_gust_at((float)f * WX_DT), wx_gust_at((float)(f + SH4DER_FX_AHEAD_FRAMES) * WX_DT), WX_WIND_DIR, WX_WIND_BASE, WX_WIND_PEAK);
}

/* ---- the cost run ---- */

/* the settings: the weather's draw weight (value) and mode (flags: 0 TRI, 1 QUAD); OFF is the reference, no weather */
#define WX_MODE_QUAD 1u
static const sh4der_costsweep_set_t wx_set[] = {
    { "OFF",  0.0f,  0u, 0 },
    { "T25",  0.25f, 0u, 1 },
    { "T50",  0.5f,  0u, 1 },
    { "T100", 1.0f,  0u, 1 },
    { "Q25",  0.25f, WX_MODE_QUAD, 1 },
    { "Q50",  0.5f,  WX_MODE_QUAD, 1 },
    { "Q100", 1.0f,  WX_MODE_QUAD, 1 },
};
#define WX_SETS (sizeof wx_set / sizeof wx_set[0])
#define WX_REF  0u

/* the moves, in the street in front of the house (campath yaw PI faces +z, the house) */
static const sh4der_campath_move_t wx_move[] = {
    { SH4DER_CAMPATH_LINE,   0.0f, -6.0f, SHZ_F_PI, 8.0f, SH4DER_CAMPATH_WALK, 1, SH4DER_CAMPATH_LEAD },
    { SH4DER_CAMPATH_SPIN,   0.0f, -1.0f, SHZ_F_PI, SH4DER_CAMPATH_PI2, SH4DER_CAMPATH_TURN, 1, SH4DER_CAMPATH_LEAD },
    { SH4DER_CAMPATH_CIRCLE, 0.0f, -3.0f, SHZ_F_PI, 4.0f, SH4DER_CAMPATH_WALK, 1, SH4DER_CAMPATH_LEAD },
};
#define WX_MOVES (sizeof wx_move / sizeof wx_move[0])

/* the walk into the feather, after the sweep, at T100: from the room (z 12) out through the doorway and across the
   street to the ground's edge (z -15, the feather's end), and back; out: the frame time, back: every render waited for */
static const sh4der_campath_move_t wx_walk = { SH4DER_CAMPATH_LINE, 0.0f, 12.0f, 0.0f, 27.0f, SH4DER_CAMPATH_WALK, 1, SH4DER_CAMPATH_LEAD };
#define WX_WALK_SET 3u                  /* T100 */
#define WX_BINS 8u

typedef struct wx_bin {
    unsigned n_out, n_back;
    float weight, drops;                /* sums, outward */
    uint64_t frame_us, pvr_us;          /* sums: outward frame times, return renders */
} wx_bin_t;

/* the bin of a place on the walk: by distance from its start */
static inline unsigned wx_walk_bin(const sh4der_campath_pose_t *p) {
    const float d = sh4der_abs_(p->z - wx_walk.z0) * (1.0f / wx_walk.len);
    unsigned b = (unsigned)(d * (float)WX_BINS);

    return b >= WX_BINS ? WX_BINS - 1u : b;
}

#define WX_TITLE "WEATHER: rain, splash, puddles, night street, gust table"
static const char *const wx_lines[] = {
    "shd here: the weather's own PVR ms (OFF: no weather). map: 0.",
    "T TRI, Q QUAD; 25/50/100 the weight. Puddles held wet (1).",
    "Walk 0.12 m, turn 0.073 rad a frame; world step 1/30 s.",
};
#define WX_LINES (sizeof wx_lines / sizeof wx_lines[0])

#endif /* WEATHER_SCENE_H */
