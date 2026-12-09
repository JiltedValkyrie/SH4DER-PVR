/* The Paper Dancers: the neon grid level

   demo/thepaperdancers/pd_world_neon.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   What this module does (pd.h, "the worlds"): an 80s sunset over a black floor ruled with neon lines. A striped sun
   sits on the horizon between two ranges of purple mountains, and a pink haze lies over the floor. Everything moves to
   the level song.

   THE GRID. 32 lines along the floor and 16 across it, 2.5 m and 3.65 m apart. The SH-4 never divides to put a corner
   on the screen: for each of the 512 corners it works out two numbers per screen axis (a multiply and two adds), and
   the PVR's texture interpolation does the divide across a one-pixel triangle in a 64 x 32 render target
   (include/sh4der_quaddiv.h). The target is read back by DMA, and its pixels are the corners' places on the screen.
   The function texture's 64-step row is used, so every corner lands on a coarse lattice of the screen and the lines
   jump from step to step like a pencil sketch.

   ON THE BEAT. The place heard in the song (pd_music_level_ms) gives the beat (include/sh4der_beat.h):
     - the grid steps one line toward the camera on each beat, moving over the first quarter of the beat and then
       standing still. One line per beat at 114.91 beats per minute is the level's flying speed, 7 m/s;
     - the lines flare white and widen on each beat;
     - on the first beat of each bar the lattice drops to 16 steps for a moment, so the whole grid snaps hard, a ripple
       runs out across the floor from under the formation, and the lines change colour (magenta, cyan, violet);
     - the sun's stripes slide down one step per beat.
   While the level song is not heard (the title song in the attract mode, a song switch, no music) the level's own clock
   stands in for it at the same tempo.

   THE FOG. Two see-through sheets over the floor drawn in the fog unit's mode 2 (include/sh4der_fogcurve.h): each
   pixel's alpha is the fog table's value at that pixel's own depth. The table is a curve of rings, so the haze lies in
   bands. The bands move one ring toward the camera on each beat, and the whole curve swells on the beat and settles
   over half a beat, so the haze pumps with the percussion.

   FLASHES. The flare is the only flash, once per beat, under two per second at this tempo. A song of more than 180
   beats per minute would flare on every second beat only, so the flashes stay at three per second or fewer.

   THE CURVED FLOOR. The floor is drawn as the top of a small planet (include/sh4der_curve.h): flat out to 20 m from
   the point under the eye, past the formation's shadows, then falling away by its squared distance, so the horizon is
   an arc. The level gives its planet to the game's shared bend (pd_curve.h) in init, and the game makes the frame's
   bend from the camera before anything is placed. Every grid corner and every fog sheet corner is lowered by its drop
   before it is projected. Nothing is drawn past the horizon: the corners beyond it are hidden, and the sheets end on
   it. The floor, the haze, the mountains and the sun stand on the bent horizon, and the sky reaches down to the
   screen's bottom edge, under the floor, so the bend uncovers sky. The world's rules stay flat: only the drawn places
   move.

   The floor is the plane y = 0 (pd_world_neon.ground_y); the ripple lifts the lines at most 0.6 m off it.

   Colours: floor 0B0119, lines FF2BD6 / 2AF6FF / 8A2CFF, haze FF3AA8, sky 0D0322 to 7A1468, sun FFE14A to E8338F. */

#include <kos.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#include "pd.h"
#include "sh4der_beat.h"
#include "sh4der_quaddiv.h"
#include "sh4der_fogcurve.h"
#include "sh4der_pvrx.h"
#include "sh4der_guard.h"
#include "sh4der_sqsend.h"
#include "pd_curve.h"

/* ---- the look ---------------------------------------------------------------------------------------------------- */

#define NE_SKY0         0x0d0322u           /* the sky, top */
#define NE_SKY1         0x260845u
#define NE_SKY2         0x4a0d63u
#define NE_SKY3         0x7a1468u           /* the sky over the horizon */
#define NE_FLOOR        0x0b0119u
#define NE_FAR          0x8a2cffu           /* the lines far off */
#define NE_HAZE         0xff3aa8u           /* the haze over the horizon, and the fog sheets */
#define NE_MTN_B        0x3a0f5fu           /* the far range */
#define NE_MTN_F        0x1c0636u           /* the near range */
#define NE_CYAN         0x2af6ffu
#define NE_GROUND_Y     0.0f

static const uint32_t ne_line_rgb[3] = { 0xff2bd6u, NE_CYAN, 0x8a2cffu };   /* the lines' colour, one bar each in turn */
static const uint32_t ne_sun_rgb[5] = { 0xffe14au, 0xffb236u, 0xff7a3au, 0xff4a6au, 0xe8338fu };

/* depth keys of the flat things, nearer than KallistiOS's background plane (1e-4) and behind every model */
#define NE_Z_SKY        0.00012f
#define NE_Z_SUN        0.00014f
#define NE_Z_MTN_B      0.00016f
#define NE_Z_MTN_F      0.00018f
#define NE_Z_FLOOR      0.00020f            /* in front of the sky, the sun and the mountains: it cuts them at the arc */
#define NE_Z_HAZE       0.00025f
#define NE_Z_LINE       0.00030f

/* ---- the beat ---------------------------------------------------------------------------------------------------- */

#define NE_BPM          114.91f             /* MUSIC3.ADP */
#define NE_FIRST_MS     218.5f
#define NE_MOVE         0.25f               /* the share of a beat the grid takes to move one line */
#define NE_FLARE        0.5f                /* the share of a beat the lines' flare lasts */
#define NE_SNAP         0.18f               /* the share of a bar's first beat the lattice drops to 16 steps */
#define NE_FLASH_MIN_MS 334.0f              /* a beat shorter than this flares only every second beat: 3 per second */

/* ---- the grid ---------------------------------------------------------------------------------------------------- */

#define NE_COLS         32u                 /* lines along the floor */
#define NE_ROWS         16u                 /* lines across it */
#define NE_NV           (NE_COLS * NE_ROWS)
#define NE_DX           2.5f                /* metres between two lines along the floor */
#define NE_DZ           3.65f               /* metres between two lines across it: 7 m/s for one beat */
#define NE_TW           64u                 /* the target: x of every corner in its left half, y in its right */
#define NE_TH           32u                 /* its top 16 rows are used */
#define NE_RB_BYTES     (NE_TW * NE_ROWS * 2u)
#define NE_ROW_SKETCH   2u                  /* the function texture's 64-step row */
#define NE_ROW_SNAP     3u                  /* its 16-step row */
#define NE_X_LO         (-400.0f)           /* the corners' screen range: past each side of the screen, */
#define NE_X_HI         1040.0f
#define NE_Y_UP         8.0f                /* from just over the horizon */
#define NE_Y_DOWN       640.0f              /* to this far under it */
#define NE_NEAREST      2.5f                /* metres: the nearest row is never closer to the eye than this */
#define NE_HALF         1.4f                /* a line's half width in pixels between beats */
#define NE_HALF_FLARE   2.2f                /* and how much the flare adds */
#define NE_WHITE        0.55f               /* how far the flare takes a line toward white */
#define NE_RIPPLE_UP    0.6f                /* the ripple's height, metres */
#define NE_RIPPLE_W     2.5f                /* its half width, metres */
#define NE_RIPPLE_V     16.0f               /* its speed, metres per second */
#define NE_RIPPLE_BACK  9.0f                /* where it starts: this far ahead of the eye, under the formation */

#define NE_LINES_MAX    ((NE_COLS - 1u) * NE_ROWS + NE_COLS * (NE_ROWS - 1u))
#define NE_RIDGES_MAX   36u                 /* the near range's two ridges per peak */
#define NE_LV_MAX       ((NE_LINES_MAX + NE_RIDGES_MAX) * 6u)

/* ---- the fog ----------------------------------------------------------------------------------------------------- */

#define NE_FOG_FAR      128.0f              /* the far depth: held exactly by the register */
#define NE_FOG_NEAR     4.0f                /* metres: the haze is clear up to here */
#define NE_FOG_THICK    60.0f               /* and at its peak from here */
#define NE_FOG_PEAK     0.30f               /* the curve's top between beats */
#define NE_FOG_SWELL    0.45f               /* and how much a beat adds */
#define NE_SHEET_ROWS   8u
#define NE_SHEET_COLS   4u
#define NE_SHEET_FAR    140.0f              /* metres: the sheets' far edge */

/* ---- the sky ----------------------------------------------------------------------------------------------------- */

#define NE_SUN_R        0.16f               /* the sun's radius and height, radians */
#define NE_SUN_EL       0.10f
#define NE_SUN_SLICES   12u
#define NE_STARS        28u

/* ---- the curve ------------------------------------------------------------------------------------------------- */

#define NE_CURVE_RADIUS 400.0f              /* metres: the strongest bend of the five planets */
#define NE_CURVE_START  20.0f               /* metres: past the formation's shadow square */
#define NE_CURVE_SIDE   1.0f                /* a round planet: the horizon is an arc */

/* ---- state ------------------------------------------------------------------------------------------------------- */

static struct {
    float t;                                /* seconds since the level started, from the steps */
    sh4der_beat_t beat;
    sh4der_beat_at_t at;
    float step;                             /* beats so far, moved over NE_MOVE of each */
    float flare;                            /* 0 .. 1: the flare of this beat */
    float snap;                             /* 1 while the lattice is at 16 steps */
    unsigned row;                           /* the function texture's row the divides read now */
    uint32_t rgb;                           /* the lines' colour this bar */
    int view_ok;                            /* the camera sees a horizon */
    float hz;                               /* the horizon on the screen, pixels */
    float focal;                            /* the camera's focal length this frame, pixels */
    float d_bot;                            /* metres ahead of the eye where the screen's bottom edge meets the floor */
    unsigned nl;                            /* line vertices built */
    unsigned rtt_fail, dma_fail;
    int have_target;
} ne;

static pvr_ptr_t ne_target, ne_ftex;
static pvr_poly_hdr_t ne_hdr_div, ne_hdr_op, ne_hdr_add, ne_hdr_sheet[2];
static sh4der_quaddiv_range_t ne_rx, ne_ry;
static sh4der_sqsend_rec_t ne_tri[2][NE_NV][3] __attribute__((aligned(32)));   /* [x, y][corner]: each a divide */
static uint16_t ne_rb[NE_TW * NE_ROWS] __attribute__((aligned(32)));
static float ne_px[NE_NV], ne_py[NE_NV];    /* where each corner lands on the screen */
static uint8_t ne_in[NE_NV];                /* the corner is inside both ranges */
static uint32_t ne_argb[NE_NV];
static float ne_wx[NE_NV], ne_wy[NE_NV], ne_wz[NE_NV];   /* each corner in the camera's frame, for the fallback */
static pvr_vertex_t ne_lv[NE_LV_MAX] __attribute__((aligned(32)));
static float ne_fog[SH4DER_FOGCURVE_TABLE];

/* ---- small helpers ----------------------------------------------------------------------------------------------- */

static inline uint32_t ne_hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}
static inline float ne_rand(uint32_t k, uint32_t salt) { return (float)(ne_hash(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f); }
static inline float ne_smooth(float x) { x = sh4der_sat_(x); return x * x * (3.0f - 2.0f * x); }

static inline uint32_t ne_mix(uint32_t a, uint32_t b, float k) {
    uint32_t out = 0u;
    unsigned sh;

    k = sh4der_sat_(k);
    for (sh = 0; sh < 24u; sh += 8u) {
        const float ca = (float)((a >> sh) & 255u), cb = (float)((b >> sh) & 255u);

        out |= (uint32_t)(ca + (cb - ca) * k + 0.5f) << sh;
    }
    return out;
}

static inline uint32_t ne_argb_of(uint32_t rgb, float alpha) {
    return ((uint32_t)(255.0f * sh4der_sat_(alpha) + 0.5f) << 24) | (rgb & 0xffffffu);
}

static inline void ne_az_el(float az, float el, float d[3]) {
    float sa, ca, se, ce;

    sh4der_sincos_(az, &sa, &ca);
    sh4der_sincos_(el, &se, &ce);
    d[0] = sa * ce; d[1] = se; d[2] = -ca * ce;
}

/* one screen strip of n corners in one depth, each triangle tested */
static void ne_strip(const float *x, const float *y, const uint32_t *argb, unsigned n, float z) {
    pvr_vertex_t v[8];
    unsigned k;

    if (n < 3u || n > 8u) return;
    for (k = 0; k + 2u < n; k++)
        if (!sh4der_tri_area_px_ok(x[k], y[k], x[k + 1u], y[k + 1u], x[k + 2u], y[k + 2u], SH4DER_GUARD_MIN_AREA2_PX)) return;
    for (k = 0; k < n; k++) {
        v[k].flags = k + 1u == n ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[k].x = x[k]; v[k].y = y[k]; v[k].z = z;
        v[k].u = v[k].v = 0.0f;
        v[k].argb = argb[k];
        v[k].oargb = 0u;
    }
    pvr_prim(v, n * sizeof v[0]);
}

/* a screen rectangle, colour `top` along its top edge and `bottom` along its bottom */
static void ne_rect(float x0, float y0, float x1, float y1, float z, uint32_t top, uint32_t bottom) {
    const float x[4] = { x0, x0, x1, x1 }, y[4] = { y0, y1, y0, y1 };
    const uint32_t c[4] = { top, bottom, top, bottom };

    if (y1 - y0 < 0.5f) return;
    ne_strip(x, y, c, 4u, z);
}

/* ---- the beat ---------------------------------------------------------------------------------------------------- */

static void ne_beat_now(void) {
    float ms = pd_music_level_ms();
    unsigned every;

    if (ms < 0.0f) ms = ne.t * 1000.0f;     /* no level song heard: the level's own clock at the same tempo */
    sh4der_beat_at(&ne.beat, ms, &ne.at);
    ne.step = sh4der_beat_step(&ne.at, NE_MOVE);
    every = ne.beat.beat_ms < NE_FLASH_MIN_MS ? 2u : 1u;
    ne.flare = ((uint32_t)ne.at.beat % every) == 0u ? sh4der_beat_pulse(ne.at.phase, NE_FLARE) : 0.0f;
    ne.snap = ne.at.in_bar == 0u && ne.at.phase < NE_SNAP ? 1.0f : 0.0f;
    {
        const int32_t bar = ne.at.bar;
        const uint32_t now = (uint32_t)((bar % 3 + 3) % 3), before = (now + 2u) % 3u;
        const float k = ne.at.in_bar == 0u ? ne_smooth(ne.at.phase * (1.0f / NE_MOVE)) : 1.0f;

        ne.rgb = ne_mix(ne_line_rgb[before], ne_line_rgb[now], k);
    }
}

/* ---- the view ---------------------------------------------------------------------------------------------------- */

/* the horizon's height on the screen and where the screen's bottom edge meets the floor; 0 when the camera has no
   horizon in front of it */
static int ne_view(const pd_cam_t *cam) {
    const float *f = cam->view.f, *u = cam->view.u, *e = cam->view.e;
    float lf[3] = { f[0], 0.0f, f[2] }, a, b, ray[3], k;
    unsigned i;

    k = lf[0] * lf[0] + lf[2] * lf[2];
    if (!(k > 1.0e-4f)) return 0;
    k = shz_inv_sqrtf(k);
    lf[0] *= k; lf[2] *= k;
    a = sh4der_dot3_(lf, f);
    b = sh4der_dot3_(lf, u);
    if (!(a > 0.2f)) return 0;
    ne.hz = 240.0f - cam->focal * b * sh4der_recip_pos_(a);
    k = 240.0f * sh4der_recip_pos_(cam->focal);
    for (i = 0; i < 3u; i++) ray[i] = f[i] - k * u[i];
    if (ray[1] < -1.0e-3f && e[1] > NE_GROUND_Y) ne.d_bot = -ray[2] * sh4der_div_(NE_GROUND_Y - e[1], ray[1]);
    else ne.d_bot = 6.0f;
    if (!(ne.d_bot > NE_NEAREST)) ne.d_bot = NE_NEAREST;
    return 1;
}

/* ---- the grid and its divides ------------------------------------------------------------------------------------ */

/* every corner this frame: its place in the world (stepped on the beat, lifted by the ripple), its two divides, and
   its colour */
static void ne_grid_build(const pd_cam_t *cam) {
    const float *e = cam->view.e, fo = cam->focal;
    const float d_lo = shz_fmaxf(ne.d_bot - NE_DZ, NE_NEAREST);
    const float g = sh4der_frac_(ne.step);
    const float n0 = sh4der_floor_(d_lo * (1.0f / NE_DZ) + g) + 1.0f;
    const float c0 = sh4der_floor_(e[0] * (1.0f / NE_DX)) - (float)(NE_COLS / 2u) + 1.0f;
    const float ripple_age = ((float)ne.at.in_bar + ne.at.phase) * ne.beat.beat_ms * 0.001f;
    const float ripple_r = NE_RIPPLE_V * ripple_age, ripple_k = NE_RIPPLE_UP * (1.0f - ne.at.bar_phase);
    const float far_at = d_lo + 8.0f * NE_DZ, far_inv = 1.0f / (7.0f * NE_DZ);
    const float white = NE_WHITE * ne.flare;
    const uint32_t near_rgb = ne_mix(ne.rgb, 0xffffffu, white), far_rgb = ne_mix(NE_FAR, 0xffffffu, 0.5f * white);
    unsigned i, j;

    (void)sh4der_quaddiv_range(&ne_ry, ne.hz - NE_Y_UP, ne.hz + NE_Y_DOWN);
    for (j = 0; j < NE_ROWS; j++) {
        const float d = (n0 + (float)j - g) * NE_DZ;   /* metres ahead of the eye along the flight */
        const float far = ne_smooth((d - far_at) * far_inv);

        for (i = 0; i < NE_COLS; i++) {
            const unsigned v = j * NE_COLS + i;
            const float wx = (c0 + (float)i) * NE_DX, wz = e[2] - d;
            const float rx = wx - e[0], rz = wz - (e[2] - NE_RIPPLE_BACK);
            const float rr = sh4der_sqrt_(rx * rx + rz * rz), bump = sh4der_sat_(1.0f - sh4der_abs_(rr - ripple_r) * (1.0f / NE_RIPPLE_W));
            const float drop = pd_curve_drop(wx, wz);
            const float p[3] = { wx - e[0], NE_GROUND_Y + ripple_k * bump * bump - drop - e[1], wz - e[2] };
            const float x = sh4der_dot3_(p, cam->view.r), y = sh4der_dot3_(p, cam->view.u), z = sh4der_dot3_(p, cam->view.f);
            const float side = 1.0f - ne_smooth((sh4der_abs_((float)i - 0.5f * (float)(NE_COLS - 1u)) - 11.0f) * (1.0f / 4.5f));
            float px, qx, py, qy;
            int okx, oky;

            ne_wx[v] = x; ne_wy[v] = y; ne_wz[v] = z;
            /* x / z and y / z as screen places: n = focal x + 320 z and n = 240 z - focal y, over d = z */
            okx = sh4der_quaddiv_pq(&ne_rx, fo * x + 320.0f * z, z, &px, &qx);
            oky = sh4der_quaddiv_pq(&ne_ry, 240.0f * z - fo * y, z, &py, &qy);
            ne_in[v] = (uint8_t)(okx && oky && !pd_curve_beyond(drop));   /* past the reach is the planet's far side */
            sh4der_quaddiv_set(ne_tri[0][v], px, qx);
            sh4der_quaddiv_set(ne_tri[1][v], py, qy);
            ne_argb[v] = ne_argb_of(ne_mix(near_rgb, far_rgb, 1.25f * far), (1.0f - far) * side);
        }
    }
}

static void ne_set_row(unsigned row) {
    const float v = sh4der_quaddiv_v(row);
    unsigned a, k, c;

    for (a = 0; a < 2u; a++)
        for (k = 0; k < NE_NV; k++)
            for (c = 0; c < 3u; c++) ne_tri[a][k][c].v = v;
    ne.row = row;
}

/* the divides into the target, its read-back, and each corner's place from it; with the PVR idle. A target that could
   not be drawn or read leaves the SH-4's own projection, so the grid never blinks out. */
static void ne_grid_divide(void) {
    unsigned v;
    int got = 0;

    if (ne.have_target) {
        if (pvr_scene_begin_rtt(ne_target, NE_TW, NE_TH, NE_TW) < 0) ne.rtt_fail++;
        else {
            pvr_list_begin(PVR_LIST_OP_POLY);
            pvr_prim(&ne_hdr_div, sizeof ne_hdr_div);
            pvr_prim(ne_tri, sizeof ne_tri);
            pvr_list_finish();
            sh4der_pvrx_scene_finish();
            sh4der_pvrx_wait_idle();        /* between scenes: the target is drawn before it is read */
            if (sh4der_pvrx_vram_download(ne_rb, ne_target, NE_RB_BYTES, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL,
                                          SH4DER_PVRX_DMA_US) < 0) ne.dma_fail++;
            else got = 1;
        }
    }
    for (v = 0; v < NE_NV; v++) {
        const unsigned i = v % NE_COLS, j = v / NE_COLS;

        if (!ne_in[v]) continue;
        if (got) {
            ne_px[v] = sh4der_quaddiv_answer(&ne_rx, sh4der_quaddiv_t1(ne_rb[j * NE_TW + i]));
            ne_py[v] = sh4der_quaddiv_answer(&ne_ry, sh4der_quaddiv_t1(ne_rb[j * NE_TW + NE_COLS + i]));
        } else {
            const float iz = sh4der_recip_pos_(ne_wz[v]);   /* inside the ranges, so the depth is above 0 */

            ne_px[v] = 320.0f + ne.focal * ne_wx[v] * iz;
            ne_py[v] = 240.0f - ne.focal * ne_wy[v] * iz;
        }
    }
}

/* ---- the lines --------------------------------------------------------------------------------------------------- */

/* a line from (x0, y0) to (x1, y1) as a ribbon `half` pixels to each side, bright along its middle and clear at its
   edges, its ends pushed out by `half` so lines meet with no notch: one strip of six corners */
static void ne_line(float x0, float y0, float x1, float y1, float half, uint32_t c0, uint32_t c1) {
    const float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    pvr_vertex_t *v;
    float k, nx, ny, ex, ey, ax, ay, bx, by;
    unsigned i;

    if (!(l2 > 0.25f) || ne.nl + 6u > NE_LV_MAX) return;
    if ((x0 < -8.0f && x1 < -8.0f) || (x0 > 648.0f && x1 > 648.0f) || (y0 > 488.0f && y1 > 488.0f)) return;
    k = half * shz_inv_sqrtf(l2);
    nx = -dy * k; ny = dx * k; ex = dx * k; ey = dy * k;
    ax = x0 - ex; ay = y0 - ey; bx = x1 + ex; by = y1 + ey;
    if (!sh4der_tri_area_px_ok(ax + nx, ay + ny, bx + nx, by + ny, ax, ay, SH4DER_GUARD_MIN_AREA2_PX)) return;
    v = &ne_lv[ne.nl];
    ne.nl += 6u;
    v[0].x = ax + nx; v[0].y = ay + ny; v[0].argb = c0 & 0xffffffu;
    v[1].x = bx + nx; v[1].y = by + ny; v[1].argb = c1 & 0xffffffu;
    v[2].x = ax;      v[2].y = ay;      v[2].argb = c0;
    v[3].x = bx;      v[3].y = by;      v[3].argb = c1;
    v[4].x = ax - nx; v[4].y = ay - ny; v[4].argb = c0 & 0xffffffu;
    v[5].x = bx - nx; v[5].y = by - ny; v[5].argb = c1 & 0xffffffu;
    for (i = 0; i < 6u; i++) {
        v[i].flags = i == 5u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].z = NE_Z_LINE;
        v[i].u = v[i].v = 0.0f;
        v[i].oargb = 0u;
    }
}

/* every line between two corners that landed inside the ranges: across the floor, then along it */
static void ne_lines_build(void) {
    const float half = NE_HALF + NE_HALF_FLARE * ne.flare;
    unsigned i, j;

    ne.nl = 0u;
    for (j = 0; j < NE_ROWS; j++)
        for (i = 0; i < NE_COLS; i++) {
            const unsigned v = j * NE_COLS + i;

            if (!ne_in[v] || !(ne_argb[v] >> 24)) continue;
            if (i + 1u < NE_COLS && ne_in[v + 1u])
                ne_line(ne_px[v], ne_py[v], ne_px[v + 1u], ne_py[v + 1u], half, ne_argb[v], ne_argb[v + 1u]);
            if (j + 1u < NE_ROWS && ne_in[v + NE_COLS])
                ne_line(ne_px[v], ne_py[v], ne_px[v + NE_COLS], ne_py[v + NE_COLS], half, ne_argb[v], ne_argb[v + NE_COLS]);
        }
}

/* ---- the fog ----------------------------------------------------------------------------------------------------- */

/* the ring curve for this moment: one ring nearer per beat, swollen on the beat; loaded with the PVR idle */
static void ne_fog_load(void) {
    sh4der_fogcurve_t c;
    const float turns = ne.step - 16.0f * sh4der_floor_(ne.step * (1.0f / 16.0f));   /* 16 rings repeat the curve */

    sh4der_fogcurve_init(&c, SH4DER_FOGCURVE_RINGS);
    c.near = NE_FOG_NEAR;
    c.thick = NE_FOG_THICK;
    c.peak = NE_FOG_PEAK + NE_FOG_SWELL * sh4der_beat_pulse(ne.at.phase, NE_FLARE);
    c.shift = turns * SH4DER_FOGCURVE_RING;
    sh4der_fogcurve_table(&c, NE_FOG_FAR, ne_fog);
    sh4der_fogcurve_load(ne_fog, NE_FOG_FAR, NE_HAZE);
}

/* one see-through sheet over the floor at height h, from the screen's bottom edge to NE_SHEET_FAR, a little wider
   than the view: a strip of corners per band of rows */
static void ne_sheet(const pd_cam_t *cam, float h, const pvr_poly_hdr_t *hdr) {
    const float *e = cam->view.e;
    const float d0 = shz_fmaxf(ne.d_bot - 1.0f, NE_NEAREST), span = shz_fmaxf(shz_fminf(NE_SHEET_FAR, pd_curve.reach) - d0, 1.0f);
    float sx[NE_SHEET_ROWS + 1u][NE_SHEET_COLS + 1u], sy[NE_SHEET_ROWS + 1u][NE_SHEET_COLS + 1u], sz[NE_SHEET_ROWS + 1u][NE_SHEET_COLS + 1u];
    uint8_t ok[NE_SHEET_ROWS + 1u];
    pvr_vertex_t v[2u * (NE_SHEET_COLS + 1u)];
    unsigned r, c, k;

    for (r = 0; r <= NE_SHEET_ROWS; r++) {
        const float s = (float)r * (1.0f / (float)NE_SHEET_ROWS), d = d0 + span * s * s, hw = 3.0f + 0.75f * d;

        ok[r] = 1u;
        for (c = 0; c <= NE_SHEET_COLS; c++) {
            float p[3] = { e[0] + hw * ((float)c * (2.0f / (float)NE_SHEET_COLS) - 1.0f), h, e[2] - d }, out[3];

            pd_curve_hold(&p[0], &p[2]);    /* the sheet ends on the horizon */
            p[1] -= pd_curve_drop(p[0], p[2]);
            if (!(pd_cam_point(cam, p, out) > cam->near)) { ok[r] = 0u; break; }
            sx[r][c] = out[0]; sy[r][c] = out[1]; sz[r][c] = out[2];
        }
    }
    pvr_prim(hdr, sizeof *hdr);
    for (r = 0; r < NE_SHEET_ROWS; r++) {
        if (!ok[r] || !ok[r + 1u]) continue;
        for (c = 0, k = 0; c <= NE_SHEET_COLS; c++)
            for (unsigned a = 0; a < 2u; a++, k++) {
                v[k].flags = k + 1u == 2u * (NE_SHEET_COLS + 1u) ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                v[k].x = sx[r + a][c]; v[k].y = sy[r + a][c]; v[k].z = sz[r + a][c];
                v[k].u = v[k].v = 0.0f;
                v[k].argb = 0xffffffffu;    /* mode 2: the colour and alpha come from the fog unit */
                v[k].oargb = 0u;
            }
        if (!sh4der_tri_area_px_ok(v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y, SH4DER_GUARD_MIN_AREA2_PX)) continue;
        pvr_prim(v, sizeof v);
    }
}

/* ---- the sky ----------------------------------------------------------------------------------------------------- */

/* the sky's bands over the flat horizon, carried on down to the screen's bottom edge (the bend uncovers it), and the
   floor from the bent horizon down */
static void ne_sky_draw(void) {
    static const uint32_t band[5] = { NE_SKY3, NE_SKY2, NE_SKY1, NE_SKY0, NE_SKY0 };
    static const float edge[5] = { 0.0f, 40.0f, 100.0f, 180.0f, 600.0f };
    const float hz = ne.hz;
    unsigned b;

    for (b = 0; b < 4u; b++) {
        const float y1 = hz - edge[b], y0 = hz - edge[b + 1u];

        if (y1 <= -8.0f) break;
        ne_rect(-8.0f, y0 < -8.0f ? -8.0f : y0, 648.0f, y1, NE_Z_SKY, 0xff000000u | band[b + 1u], 0xff000000u | band[b]);
    }
    if (hz < 488.0f) ne_rect(-8.0f, hz < -8.0f ? -8.0f : hz, 648.0f, 488.0f, NE_Z_SKY, 0xff000000u | NE_SKY3, 0xff000000u | NE_SKY3);
    pd_curve_band(0.0f, 0.0f, 1, NE_Z_FLOOR, 0xff000000u | NE_FLOOR, 0xff000000u | NE_FLOOR);
}

/* the sun ahead on the bent horizon: flat slices, solid over its middle, cut under it into stripes that slide down one
   step per beat, each gap wider than the last; nothing under the horizon */
static void ne_sun_draw(const pd_cam_t *cam) {
    const float r = cam->focal * NE_SUN_R, per = 0.16f * r, band = sh4der_recip_pos_(1.15f * r);
    float d[3], cx, cy, ys, ph, bx, by;
    unsigned b;

    pd_curve_sky(0.0f, 0.0f, d);
    if (!pd_curve_dir(cam, d, &bx, &by)) return;  /* by: the horizon under the sun */
    pd_curve_sky(0.0f, NE_SUN_EL, d);
    if (!pd_curve_dir(cam, d, &cx, &cy)) return;
    ys = cy - 0.15f * r;
    for (b = 0; b < NE_SUN_SLICES; b++) {
        const float a = cy - r + (ys - (cy - r)) * (float)b * (1.0f / (float)NE_SUN_SLICES);
        const float z = cy - r + (ys - (cy - r)) * (float)(b + 1u) * (1.0f / (float)NE_SUN_SLICES);
        const float ha = sh4der_sqrt_(shz_fmaxf(r * r - (a - cy) * (a - cy), 0.0f)), hz = sh4der_sqrt_(shz_fmaxf(r * r - (z - cy) * (z - cy), 0.0f));
        const uint32_t col = 0xff000000u | ne_sun_rgb[2u * b < NE_SUN_SLICES ? 0u : 1u];
        const float x[4] = { cx - ha, cx - hz, cx + ha, cx + hz }, y[4] = { a, z, a, z };
        const uint32_t c[4] = { col, col, col, col };

        if (z > by) break;
        ne_strip(x, y, c, 4u, NE_Z_SUN);
    }
    ph = sh4der_frac_(ne.step) * per;
    for (b = 0; b < 9u; b++) {
        const float rel = (float)b * (1.0f / 8.0f), gap = per * (0.12f + 0.5f * rel);
        float a = shz_fmaxf(ys + per * ((float)b - 1.0f) + ph, ys), z = shz_fminf(shz_fminf(ys + per * ((float)b - 1.0f) + ph + per - gap, cy + r), by);
        float ha, hz;

        if (!(z > a + 0.5f)) continue;
        ha = sh4der_sqrt_(shz_fmaxf(r * r - (a - cy) * (a - cy), 0.0f));
        hz = sh4der_sqrt_(shz_fmaxf(r * r - (z - cy) * (z - cy), 0.0f));
        {
            const uint32_t col = 0xff000000u | ne_sun_rgb[2u + (unsigned)(3.0f * sh4der_sat_((0.5f * (a + z) - ys) * band) * 0.999f)];
            const float x[4] = { cx - ha, cx - hz, cx + ha, cx + hz }, y[4] = { a, z, a, z };
            const uint32_t c[4] = { col, col, col, col };

            ne_strip(x, y, c, 4u, NE_Z_SUN);
        }
    }
}

/* two ranges of mountains on the horizon: peaks, the first one's direction, the step between them, the least height
   and its spread (radians), the depth and the colour */
static const struct { unsigned n; float a0, step, el, el_more, z; uint32_t rgb; } ne_range[2] = {
    { 14u, -1.40f, 0.21f, 0.050f, 0.040f, NE_Z_MTN_B, NE_MTN_B },
    { 18u, -1.45f, 0.17f, 0.028f, 0.028f, NE_Z_MTN_F, NE_MTN_F },
};

/* one peak standing on the bent horizon; for the near range its two ridges too, as glow in the translucent list
   (`ridges`) */
static __attribute__((noinline)) void ne_peak(const pd_cam_t *cam, unsigned layer, unsigned k, int ridges) {
    const float step = ne_range[layer].step;
    const float az = ne_range[layer].a0 + step * (float)k + 0.06f * ne_rand(k, 31u + layer);
    const float half = step * (0.55f + 0.35f * ne_rand(k, 41u + layer)), lean = 0.3f * half * (ne_rand(k, 51u + layer) - 0.5f);
    const float el = ne_range[layer].el + ne_range[layer].el_more * ne_rand(k, 61u + layer);
    float d[3], x[3], y[3];

    pd_curve_sky(az - half, 0.0f, d);
    if (!pd_curve_dir(cam, d, &x[0], &y[0])) return;
    pd_curve_sky(az + lean, el, d);
    if (!pd_curve_dir(cam, d, &x[1], &y[1])) return;
    pd_curve_sky(az + half, 0.0f, d);
    if (!pd_curve_dir(cam, d, &x[2], &y[2])) return;
    if (x[2] < -20.0f || x[0] > 660.0f) return;
    if (ridges) {
        const uint32_t lo = ne_argb_of(NE_HAZE, 0.06f), hi = ne_argb_of(NE_HAZE, 0.55f);

        if (ne.nl + 12u > NE_LV_MAX) return;
        ne_line(x[0], y[0], x[1], y[1], 1.0f, lo, hi);
        ne_line(x[1], y[1], x[2], y[2], 1.0f, hi, lo);
        return;
    }
    y[0] += 4.0f; y[2] += 4.0f;             /* the feet go under the floor, which is drawn in front */
    {
        const uint32_t col = 0xff000000u | ne_range[layer].rgb, c[3] = { col, col, col };

        ne_strip(x, y, c, 3u, ne_range[layer].z);
    }
}

/* the stars: small squares that twinkle, none in front of the sun, none behind the mountains (the depth test) */
static void ne_stars_draw(const pd_cam_t *cam) {
    const float sr = cam->focal * NE_SUN_R + 6.0f;
    float d[3], sunx = 0.0f, suny = 0.0f;
    unsigned b;
    int sun;

    pd_curve_sky(0.0f, NE_SUN_EL, d);
    sun = pd_curve_dir(cam, d, &sunx, &suny);

    for (b = 0; b < NE_STARS; b++) {
        const float az = -1.1f + 2.2f * ne_rand(b, 11u), el = 0.12f + 0.40f * ne_rand(b, 12u), sz = ne_rand(b, 13u) < 0.3f ? 1.5f : 1.0f;
        float s, c, sx, sy;

        ne_az_el(az, el, d);
        if (!pd_curve_dir(cam, d, &sx, &sy) || sy > pd_curve.arc_top - 4.0f) continue;
        if (sun && (sunx - sx) * (sunx - sx) + (suny - sy) * (suny - sy) < sr * sr) continue;
        sh4der_sincos_(ne.t * (1.5f + 2.0f * ne_rand(b, 14u)) + 6.0f * ne_rand(b, 15u), &s, &c);
        (void)c;
        {
            const uint32_t col = ne_argb_of(0xe8e0ffu, (150.0f + 100.0f * s) * (1.0f / 255.0f));

            ne_rect(sx - sz, sy - sz, sx + sz, sy + sz, NE_Z_SUN, col, col);
        }
    }
}

/* ---- the world's calls ------------------------------------------------------------------------------------------- */

static void neon_fini(void) {
    if (ne_target) pvr_mem_free(ne_target);
    if (ne_ftex) pvr_mem_free(ne_ftex);
    ne_target = ne_ftex = NULL;
    ne.have_target = 0;
}

static int neon_init(void) {
    static uint16_t texels[SH4DER_QUADDIV_TW * SH4DER_QUADDIV_TH] __attribute__((aligned(32)));
    pvr_poly_cxt_t cxt;
    unsigned a, v;

    memset(&ne, 0, sizeof ne);
    pd_curve_planet(NE_CURVE_RADIUS, NE_CURVE_START, NE_CURVE_SIDE);   /* the game makes the frame's bend from it */
    ne_target = ne_ftex = NULL;
    if (!sh4der_beat_init(&ne.beat, NE_BPM, NE_FIRST_MS, 4u)) return 0;
    if (!sh4der_quaddiv_range(&ne_rx, NE_X_LO, NE_X_HI) || !sh4der_quaddiv_range(&ne_ry, 0.0f, 480.0f)) return 0;
    for (a = 0; a < 2u; a++)                /* x of corner (i, j) on pixel (i, j), its y on pixel (32 + i, j) */
        for (v = 0; v < NE_NV; v++)
            sh4der_quaddiv_tri(ne_tri[a][v], (float)(a * NE_COLS + v % NE_COLS), (float)(v / NE_COLS), 1u, NE_ROW_SKETCH);
    ne.row = NE_ROW_SKETCH;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky, the sun, the mountains and the floor */
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&ne_hdr_op, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* the lines, the haze, the stars, the ridges: added light */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&ne_hdr_add, &cxt);

    sh4der_fogcurve_sheet_hdr(&ne_hdr_sheet[0], 0, PVR_DEPTHCMP_GEQUAL);   /* the low sheet: haze, blended */
    sh4der_fogcurve_sheet_hdr(&ne_hdr_sheet[1], 1, PVR_DEPTHCMP_GEQUAL);   /* the high one: glow, added */
    if (!sh4der_poly_hdr_ok((const uint32_t *)&ne_hdr_op) || !sh4der_poly_hdr_ok((const uint32_t *)&ne_hdr_add) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&ne_hdr_sheet[0]) || !sh4der_poly_hdr_ok((const uint32_t *)&ne_hdr_sheet[1]))
        return 0;

    /* the divider: 16 KB of function texture and a 4 KB target. Without them the grid is placed by the SH-4. */
    ne_target = pvr_mem_malloc(NE_TW * NE_TH * 2u);
    ne_ftex = pvr_mem_malloc(sizeof texels);
    if (ne_target && ne_ftex) {
        sh4der_quaddiv_texels(texels);
        pvr_txr_load(texels, ne_ftex, sizeof texels);   /* twiddled as it was written */
        sh4der_quaddiv_hdr(&ne_hdr_div, ne_ftex, 1u);
        ne.have_target = sh4der_poly_hdr_ok((const uint32_t *)&ne_hdr_div);
    }
    if (!ne.have_target) {
        printf("paperdancers: no video memory for the neon grid's divider; the SH-4 places the grid\n");
        neon_fini();
    }
    ne_beat_now();
    ne_fog_load();                          /* the PVR is idle in init */
    return 1;
}

static void neon_step(float t, float dt, const pd_scroll_t *s) {
    (void)dt;
    (void)s;
    ne.t = t;
}

/* with the PVR idle: the beat, the fog table, the grid's divides and their read-back, and the lines */
static void neon_pre_pass(const pd_cam_t *cam) {
    ne_beat_now();
    ne_fog_load();
    ne.focal = cam->focal;
    ne.view_ok = ne_view(cam);
    ne.nl = 0u;
    if (!ne.view_ok) return;
    {
        const unsigned row = ne.snap > 0.5f ? NE_ROW_SNAP : NE_ROW_SKETCH;

        if (row != ne.row) ne_set_row(row);
    }
    ne_grid_build(cam);
    ne_grid_divide();
    ne_lines_build();
}

static void neon_draw_op(const pd_cam_t *cam) {
    unsigned layer, k;

    if (!ne.view_ok) return;
    pvr_prim(&ne_hdr_op, sizeof ne_hdr_op);
    ne_sky_draw();
    ne_sun_draw(cam);
    for (layer = 0; layer < 2u; layer++)
        for (k = 0; k < ne_range[layer].n; k++) ne_peak(cam, layer, k, 0);
}

static void neon_draw_tr(const pd_cam_t *cam) {
    unsigned k;

    if (!ne.view_ok) return;
    for (k = 0; k < ne_range[1].n; k++) ne_peak(cam, 1u, k, 1);   /* the near ridges' glow, sent with the grid's lines */
    pvr_prim(&ne_hdr_add, sizeof ne_hdr_add);
    pd_curve_band(14.0f, 0.0f, 0, NE_Z_HAZE, ne_argb_of(NE_HAZE, 0.0f), ne_argb_of(NE_HAZE, 0.55f));   /* the haze on the arc */
    pd_curve_band(0.0f, 54.0f, 0, NE_Z_HAZE, ne_argb_of(NE_HAZE, 0.55f), ne_argb_of(NE_HAZE, 0.0f));
    ne_stars_draw(cam);
    if (ne.nl) pvr_prim(ne_lv, ne.nl * sizeof ne_lv[0]);
    ne_sheet(cam, 0.3f, &ne_hdr_sheet[0]);
    ne_sheet(cam, 1.5f, &ne_hdr_sheet[1]);
}

const pd_world_t pd_world_neon = {
    "NEON GRID",
    { NE_FLOOR, 0xff2bd6u, NE_MTN_F, NE_SKY1, 0xffb236u, NE_CYAN },
    NE_SKY0,                                /* the night over the sunset */
    NE_HAZE,
    NE_GROUND_Y,
    neon_init, neon_fini, neon_step, neon_pre_pass, neon_draw_op, NULL, neon_draw_tr,
};
