/* The Paper Dancers: the ice caps level

   demo/thepaperdancers/pd_world_ice.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   What the player sees: a field of pale ice floes packed edge to edge with no water between them, each floe its own
   shade of white or soft blue, and here and there a soft blue pool of open water that deepens a little toward its
   edge. The field scrolls under the formation and fades into a pink haze far ahead. Above it, a twilight sky in hard bands from
   deep navy down to pink, a big striped pink moon sinking into a bank of mist on the horizon, a row of icebergs under
   the moon, and snow streaming past the planes.

   HOW THE FLOES ARE MADE (once, when the level loads)
     1. 32 points are spread over a 256 x 256 square that tiles. For each point, the SH-4 works out how far its cell
        reaches in 20 directions (the distance to the nearest half-way line to another point), and from that six
        rings inside the cell. Every ring of a floe takes the floe's own shade, so each floe is one flat patch that
        meets its neighbours along the half-way lines.
     2. The PVR draws each point as a flat cone into a 256 x 256 render target (include/sh4der_cells.h): 1/w falls in a
        straight line from the point outwards, the depth compare GREATER with the depth write on keeps the nearest
        point at each pixel, and points near an edge are drawn again across it so the picture tiles: angular floes
        with straight borders. The pools of open water are drawn with table fog on, so they deepen toward their rims
        (the fog table read as the distance from the point, sh4der_cells_fog_table).
     3. The picture is read back by DMA (sh4der_pvrx_vram_download), box-filtered into every mip level on the SH-4,
        twiddled and loaded as one mipmapped texture (the layout of include/sh4der_mipmask.h). The render target is
        then given back. Far ice takes the small levels, so the floes do not shimmer as they scroll.
   If the DMA fails the ground is textured straight from the render target (no mip levels); if the render target
   cannot be drawn into, the ground is plain ice.

   EACH FRAME
     draw_op  The sky's bands, the moon and the icebergs, all flat on the screen and behind everything, and the haze
              carried down from the horizon to the screen's bottom edge; then the ground: rows from the bottom of the
              screen to the farthest ice the eye can see, their texture coordinates taken from the world position, so
              the picture stays fixed to the world and scrolls at exactly the formation's speed. Table fog fades the
              ground into the haze by distance, per pixel.
     draw_pt  The snow (include/sh4der_motes.h): world-fixed fields of falling specks along the way, with a head wind
              toward the camera, so the flakes stream past faster than the ground. Near flakes are white; flakes
              near the end of their life turn pink.
     draw_tr  A soft pink glow round the moon, added; then the mist bank (include/sh4der_mist.h): eight upright
              sheets of drifting noise from 56 m to 88 m ahead, kept at that distance, standing on the ice up to the
              horizon.

   THE CURVE. The ice is drawn on a small planet (pd_curve.h, radius ICE_CURVE_R): flat out to 20 m from the point
   under the eye, then falling away, so the horizon is an arc under the flat one. Every ground corner and every corner
   of the mist's sheets is lowered by the drop at its own place, and a corner past the farthest ice the eye can see is
   pulled back onto it. The moon and the icebergs stand on the arc; the sky's haze shows between the arc and the flat
   horizon.

   THE FOG TABLE. It is written twice in the level's first pre_pass, with the PVR idle: the pools' curve (darker with
   the distance from the point) for the floes' picture, then the distance curve for the screen. It holds the distance
   curve for the rest of the level; any other module that turns table fog on draws with it.

   THE MOON. The level's loud pink (the palette's accent) is a low moon ahead, not the sun: the sun that lights the
   models and casts the shadows is fixed high behind the camera's left shoulder (PD_SUN_X, _Y, _Z), so a sun ahead
   would cast the shadows the wrong way.

   Colours: a night field, dark enough that the planes and the shots stand out against it: ice 8FB4D6 to 6A94C0 by floe,
   pool 3A6FA8 deepening to 28548C, moon FF7AA8, haze 8A5A86 (the moon's pink over the dark ice). */

#include <kos.h>
#include <malloc.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#include "pd.h"
#include "pd_curve.h"
#include "sh4der_cells.h"
#include "sh4der_guard.h"
#include "sh4der_mipmask.h"
#include "sh4der_mist.h"
#include "sh4der_motes.h"
#include "sh4der_pvrx.h"

/* ---- the colours (0xRRGGBB) ---- */

#define ICE_C_ICE       0x8fb4d6u
#define ICE_C_EDGE      0x3f8fc0u
#define ICE_C_WATER     0x1b3a8cu
#define ICE_C_SEAM      0x0b1440u
#define ICE_C_THIN      0x5e93c4u           /* thin ice: the edge's blue over the ice */
#define ICE_C_POOL      0x3a6fa8u           /* a pool of open water: deep blue */
#define ICE_C_POOL_RIM  0x28548cu           /* the pool's edge, where the fog takes it */
#define ICE_C_MOON      0xff7aa8u
#define ICE_C_MOON_TOP  0xffd8e6u           /* the moon's top, paler */
#define ICE_C_HAZE      0x8a5a86u           /* far ice and the lowest sky: a dusky mauve */
#define ICE_C_MIST      0x9fb6d0u           /* the mist bank: cool grey blue over the haze */
#define ICE_C_BERG_LIT  0xb8a9c4u           /* the icebergs' sunlit faces, hazed */
#define ICE_C_BERG_SHD  0x6f8fb4u           /* their shaded faces */

/* the sky's bands from the horizon up: the bottom edge of each, pixels above the horizon, and its colour */
static const float ice_band_at[7] = { 0.0f, 5.0f, 12.0f, 21.0f, 32.0f, 46.0f, 64.0f };
static const uint32_t ice_band_rgb[7] = { ICE_C_HAZE, ICE_C_MOON, 0xc66aa1u, 0x8d5a9au, 0x544a93u, ICE_C_WATER, ICE_C_SEAM };

/* ---- the floes' picture ---- */

#define ICE_TW          256u                /* the picture's side, pixels */
#define ICE_N           32u                 /* points: one floe or pool each */
#define ICE_SPACING     30.0f               /* the least distance between two points, pixels */
#define ICE_SIDES       20u                 /* sides of a cone */
#define ICE_TURN        0.1f                /* every cone's first corner, radians */
#define ICE_R_REF       56.0f               /* the radius over which 1/w falls from SH4DER_CELLS_TIP_W to _RIM_W */
#define ICE_R_MAX       60.0f               /* the largest cone */
#define ICE_SLOPE       ((SH4DER_CELLS_TIP_W - SH4DER_CELLS_RIM_W) / ICE_R_REF)   /* 1/w lost per pixel */
#define ICE_RINGS       6u                  /* ice ends, rim starts, rim ends, water starts, water ends, seam starts */
#define ICE_NB_MAX      64u                 /* neighbours a point's cell is cut by, with the tiling's copies */
#define ICE_ROW_MAX     (ICE_SIDES + 1u)    /* the most points in one row sent as a strip */
#define ICE_STRIP_MAX   (2u * ICE_ROW_MAX)  /* the most points in one strip */
#define ICE_POOL_FOG0   8.0f                /* a pool darkens from this far from its point, pixels .. */
#define ICE_POOL_FOG1   40.0f               /* .. to ICE_C_POOL_RIM here */
#define ICE_MIP_BYTES   174784u             /* sh4der_mipmask_bytes(256), 174,768, rounded up to 32 */

/* what a point is */
enum { ICE_FLOE, ICE_THIN, ICE_OPEN, ICE_KINDS };

/* the floes' shades, white to soft blue: each floe takes one by its number, so neighbours differ and no gap is
   needed to tell them apart */
static const uint32_t ice_floe_rgb[4] = { ICE_C_ICE, 0x82a9cfu, 0x769ec8u, 0x6a94c0u };

typedef struct {
    float x, y;                             /* the point, pixels */
    float ext;                              /* how far its cell reaches at most, pixels */
    float r;                                /* its cone's radius, pixels */
    unsigned kind;                          /* ICE_FLOE, _THIN or _OPEN */
    float rho[ICE_RINGS][ICE_SIDES];        /* each ring's radius in each direction, pixels */
} ice_floe_t;

/* ---- the ground, the fog and the far things ---- */

#define ICE_TILE_M      26.0f               /* metres of ground one copy of the picture covers */
#define ICE_GROUND_ROWS 14u                 /* close together near the camera, wider far off: enough to bend */
#define ICE_GROUND_COLS 12u
#define ICE_CURVE_R     600.0f              /* metres: the planet's radius as it looks (pd_curve_planet) */
#define ICE_CURVE_START 20.0f               /* metres from the point under the eye where the ice starts to fall */
#define ICE_CURVE_SIDE  1.0f                /* a round planet */
#define ICE_FOG_FAR     256.0f              /* pvr_fog_far_depth on screen: a depth of d metres reads the table at 256 / d */
#define ICE_FOG_NEAR_M  40.0f               /* clear ice up to here .. */
#define ICE_FOG_FULL_M  190.0f              /* .. all haze from here */
#define ICE_Z_SKY       0.0002f             /* the sky, just in front of KallistiOS's background plane */
#define ICE_Z_MOON      0.00025f
#define ICE_Z_BERG      0.0003f

#define ICE_MOON_X      448.0f              /* the moon's middle across the screen, pixels */
#define ICE_MOON_UP     36.0f               /* its middle above the horizon */
#define ICE_MOON_R      26.0f               /* its radius */
#define ICE_MOON_GAPS   4u                  /* the stripes cut across its lower half */
#define ICE_GLOW_SIDES  20u
#define ICE_GLOW_REACH  2.3f                /* the glow's outer edge, moon radii */
#define ICE_GLOW_ALPHA  0.25f               /* the glow's strength at the moon's edge */

#define ICE_BERGS       6u

/* the mist bank on the horizon */
#define ICE_MIST_AHEAD  56.0f               /* the bank's near face, metres ahead of the eye */
#define ICE_MIST_DEPTH  32.0f               /* from its first sheet to its last: the last on the horizon */
#define ICE_MIST_COLS   13u                 /* each sheet cut into columns across, so it bends with the ice */
#define ICE_MIST_SLICES 8u
#define ICE_MIST_HALF_W 170.0f              /* half its width, metres */
#define ICE_MIST_TOP    14.0f               /* its top, metres above the ice: above the eye, so it crosses the horizon */
#define ICE_MIST_FEATHER 8.0f
#define ICE_MIST_OPACITY 0.7f
#define ICE_MIST_DRIFT  0.012f
#define ICE_MIST_TILE   34.0f
#define ICE_MIST_SEED   7u
#define ICE_MIST_SIDE   64u                 /* the noise texture's side, texels */

/* the snow */
#define ICE_SNOW_STEP   24.0f               /* metres between two snow fields along the way */
#define ICE_SNOW_FIELDS 6u                  /* fields drawn: from just behind the eye to about 110 m ahead */
#define ICE_SNOW_BEHIND 12.0f               /* the first field's anchor may be this far behind the eye */
#define ICE_SNOW_SEED   1000u               /* seeds of two fields this far apart */

/* ---- the level's state ---- */

enum { ICE_BUILT_NOT, ICE_BUILT_MIP, ICE_BUILT_TARGET, ICE_BUILT_FLAT };

static struct {
    pvr_ptr_t target;                       /* the floes' render target, 128 KB, while it is needed */
    pvr_ptr_t mip_tex;                      /* the floes as a mipmapped texture, 171 KB */
    pvr_ptr_t mist_tex;                     /* the mist's noise, 64 x 64 ARGB4444, 8 KB */
    pvr_ptr_t mask_tex;                     /* the snow's round dot, 16 x 16 ARGB1555, 512 B */
    int built;                              /* ICE_BUILT_*: what the ground is drawn with */
    int snow_ok;
    float t;                                /* seconds since the level started */
    sh4der_motes_params_t snow;
    sh4der_motes_draw_t snow_out[SH4DER_MOTES_DRAW_MAX];
} ice;

static ice_floe_t ice_floe[ICE_N];
static float ice_cs[ICE_SIDES + 1u], ice_sn[ICE_SIDES + 1u];   /* the cones' corner directions, the first again last */

static pvr_poly_hdr_t hdr_cone[2];          /* the cones: table fog off (floes), on (pools) */
static pvr_poly_hdr_t hdr_ground_mip, hdr_ground_rt, hdr_ground_flat;
static pvr_poly_hdr_t hdr_sky, hdr_glow, hdr_mist;

/* ---- small helpers ---- */

static inline uint32_t ice_hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}

static inline float ice_rand(uint32_t k, uint32_t salt) {
    return (float)(ice_hash(k * 0x9e3779b9u + salt) >> 8) * (1.0f / 16777216.0f);
}

/* a colour between a and b (0xRRGGBB) */
static uint32_t ice_mix(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0u;
    int s;

    t = sh4der_sat_(t);
    for (s = 16; s >= 0; s -= 8) {
        const float ca = (float)((a >> s) & 255u), cb = (float)((b >> s) & 255u);

        out |= (uint32_t)sh4der_fma_(cb - ca, t, ca + 0.5f) << s;
    }
    return out;
}

static void ice_fog_colour(uint32_t rgb) {
    pvr_fog_table_color(1.0f, (float)((rgb >> 16) & 255u) * (1.0f / 255.0f), (float)((rgb >> 8) & 255u) * (1.0f / 255.0f),
                        (float)(rgb & 255u) * (1.0f / 255.0f));
}

static int hdr_send(const pvr_poly_hdr_t *h) {
    if (!sh4der_poly_hdr_ok((const uint32_t *)(const void *)h)) return 0;
    pvr_prim((void *)h, sizeof *h);
    return 1;
}

/* n points as one strip (header already sent; the points' flags are rewritten): triangle t is points t, t + 1, t + 2;
   triangles with no area on screen are left out, the strip cut round them. */
static void strip_send(pvr_vertex_t *seq, unsigned n) {
    uint8_t keep[ICE_STRIP_MAX];
    unsigned t = 0u, first, len, i;

    if (n < 3u || n > ICE_STRIP_MAX) return;
    for (i = 0; i + 2u < n; i++)
        keep[i] = (uint8_t)sh4der_tri_area_px_ok(seq[i].x, seq[i].y, seq[i + 1u].x, seq[i + 1u].y, seq[i + 2u].x, seq[i + 2u].y,
                                                 SH4DER_GUARD_MIN_AREA2_PX);
    while ((len = sh4der_strip_run(keep, n - 2u, &t, &first)) > 0u) {
        for (i = 0; i < len + 2u; i++) seq[first + i].flags = i + 1u == len + 2u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        pvr_prim(&seq[first], (len + 2u) * sizeof seq[0]);
    }
}

/* Two rows of n points as a strip that zigzags between them (point i is column i / 2 of row0 when even, of row1 when
   odd), so each pair of columns is a quad. */
static void rows_send(const pvr_vertex_t *row0, const pvr_vertex_t *row1, unsigned n) {
    pvr_vertex_t seq[ICE_STRIP_MAX];
    unsigned i;

    if (n < 2u || 2u * n > ICE_STRIP_MAX) return;
    for (i = 0; i < 2u * n; i++) seq[i] = (i & 1u) ? row1[i >> 1] : row0[i >> 1];
    strip_send(seq, 2u * n);
}

/* A fan round `centre` through the n points of `ring` as one strip: the centre comes again after every second ring
   point (centre, r0, r1, centre, r2, r3, ..), so every triangle is one of the fan's or the same one twice, and none is
   thin to nothing. */
static void fan_send(const pvr_vertex_t *centre, const pvr_vertex_t *ring, unsigned n) {
    pvr_vertex_t seq[ICE_STRIP_MAX];
    unsigned i, m = 0u;

    for (i = 0; i < n && m + 2u <= ICE_STRIP_MAX; i++) {
        if (!(i & 1u)) seq[m++] = *centre;
        seq[m++] = ring[i];
    }
    strip_send(seq, m);
}

static inline void vtx_set(pvr_vertex_t *v, float x, float y, float z, uint32_t argb) {
    v->flags = PVR_CMD_VERTEX;
    v->x = x; v->y = y; v->z = z;
    v->u = v->v = 0.0f;
    v->argb = argb;
    v->oargb = 0u;
}

/* ---- the floes: where the points are and how far each cell reaches ---- */

static void floes_place(void) {
    uint32_t tries = 0u;
    unsigned i, j;

    for (i = 0; i < ICE_N; i++) {
        float x = 0.0f, y = 0.0f;

        for (;;) {
            int ok = 1;

            x = ice_rand(tries, 11u) * (float)ICE_TW;
            y = ice_rand(tries, 12u) * (float)ICE_TW;
            tries++;
            for (j = 0; j < i && ok; j++) {
                float dx = x - ice_floe[j].x, dy = y - ice_floe[j].y;

                dx -= (float)ICE_TW * sh4der_floor_(dx * (1.0f / (float)ICE_TW) + 0.5f);   /* the short way round */
                dy -= (float)ICE_TW * sh4der_floor_(dy * (1.0f / (float)ICE_TW) + 0.5f);
                ok = dx * dx + dy * dy >= ICE_SPACING * ICE_SPACING;
            }
            if (ok || tries > 20000u) break;
        }
        ice_floe[i].x = x;
        ice_floe[i].y = y;
        ice_floe[i].kind = i % 13u == 6u ? ICE_OPEN : i % 7u == 3u ? ICE_THIN : ICE_FLOE;
    }
}

/* each cell's rings: in each direction, the distance to the nearest half-way line moved in by each ring's inset */
static void floes_rings(void) {
    float nx[ICE_NB_MAX], ny[ICE_NB_MAX], nh[ICE_NB_MAX];
    unsigned i, j, k, m, n, nb;
    int ox, oy;

    for (k = 0; k <= ICE_SIDES; k++)
        sh4der_sincos_(ICE_TURN + (float)(k % ICE_SIDES) * (2.0f * SH4DER_CELLS_PI_ / (float)ICE_SIDES), &ice_sn[k], &ice_cs[k]);
    for (i = 0; i < ICE_N; i++) {
        ice_floe_t *f = &ice_floe[i];
        const float wt = 1.8f + 3.0f * ice_rand(i, 21u);     /* how far the rings sit in from the border, pixels */
        const float inset[ICE_RINGS] = { wt + 2.4f, wt + 1.3f, wt, wt - 0.7f, 0.9f, 0.35f };
        float ext = 0.0f;

        nb = 0u;
        for (j = 0; j < ICE_N; j++)
            for (ox = -1; ox <= 1; ox++)
                for (oy = -1; oy <= 1; oy++) {
                    const float dx = ice_floe[j].x + (float)ox * (float)ICE_TW - f->x, dy = ice_floe[j].y + (float)oy * (float)ICE_TW - f->y;
                    const float l2 = dx * dx + dy * dy;
                    float inv;

                    if (l2 < 1.0f || l2 > 4.0f * ICE_R_MAX * ICE_R_MAX || nb >= ICE_NB_MAX) continue;
                    inv = shz_inv_sqrtf(l2);
                    nx[nb] = dx * inv;
                    ny[nb] = dy * inv;
                    nh[nb] = 0.5f * l2 * inv;       /* half the distance: the half-way line */
                    nb++;
                }
        for (k = 0; k < ICE_SIDES; k++) {
            float border = ICE_R_MAX, ring[ICE_RINGS];

            for (m = 0; m < ICE_RINGS; m++) ring[m] = ICE_R_MAX;
            for (n = 0; n < nb; n++) {
                const float c = nx[n] * ice_cs[k] + ny[n] * ice_sn[k];
                float ic;

                if (c < 1.0e-3f) continue;          /* this neighbour's line is not ahead in this direction */
                ic = sh4der_recip_pos_(c);
                border = shz_fminf(border, nh[n] * ic);
                for (m = 0; m < ICE_RINGS; m++) ring[m] = shz_fminf(ring[m], (nh[n] - inset[m]) * ic);
            }
            ext = shz_fmaxf(ext, border);
            for (m = 0; m < ICE_RINGS; m++) f->rho[m][k] = ring[m];
        }
        f->ext = ext;
        f->r = shz_fminf(ext + 4.0f, ICE_R_MAX);
        for (k = 0; k < ICE_SIDES; k++) {           /* each ring outside the one before, all inside the cone */
            float at = 0.4f;

            for (m = 0; m < ICE_RINGS; m++) {
                at = shz_fminf(shz_fmaxf(f->rho[m][k], at), f->r - 0.4f);
                f->rho[m][k] = at;
            }
        }
    }
}

/* every cone into the render target's open opaque list: the floes, then the pools under the fog header */
static void cones_draw(void) {
    pvr_vertex_t row[ICE_RINGS + 2u][ICE_ROW_MAX];
    unsigned pass, i, c, m, k;

    for (pass = 0; pass < 2u; pass++) {
        int sent = 0;

        for (i = 0; i < ICE_N; i++) {
            const ice_floe_t *f = &ice_floe[i];
            const uint32_t rgb = f->kind == ICE_OPEN ? ICE_C_POOL : f->kind == ICE_THIN ? ICE_C_THIN
                               : ice_floe_rgb[(uint32_t)(ice_rand(i, 23u) * 4.0f) % 4u];
            float ox[4], oy[4];
            unsigned copies;

            if ((f->kind == ICE_OPEN) != (pass == 1u)) continue;
            if (!sent) {
                if (!hdr_send(&hdr_cone[pass])) break;
                sent = 1;
            }
            copies = sh4der_cells_wraps(f->x, f->y, f->ext + 3.0f, (float)ICE_TW, ox, oy);
            for (c = 0; c < copies; c++) {
                for (m = 0; m < ICE_RINGS + 2u; m++)
                    for (k = 0; k < ICE_SIDES; k++) {
                        const float rho = m == 0u ? 0.0f : m <= ICE_RINGS ? f->rho[m - 1u][k] : f->r;

                        vtx_set(&row[m][k], ox[c] + rho * ice_cs[k], oy[c] + rho * ice_sn[k], SH4DER_CELLS_TIP_W - ICE_SLOPE * rho,
                                0xff000000u | rgb);
                    }
                for (m = 0; m < ICE_RINGS + 2u; m++) row[m][ICE_SIDES] = row[m][0];
                fan_send(&row[0][0], row[1], ICE_SIDES + 1u);
                for (m = 1; m + 1u < ICE_RINGS + 2u; m++) rows_send(row[m], row[m + 1u], ICE_SIDES + 1u);
            }
        }
    }
}

/* the picture read back, box-filtered into every level, twiddled and loaded; 1 when the mipmapped texture is ready */
static int mips_make(void) {
    uint16_t *rb = memalign(32, ICE_TW * ICE_TW * 2u);
    uint16_t *tex = memalign(32, ICE_MIP_BYTES);
    unsigned side = ICE_TW, level = 0u, x, y;
    int ok = 0;

    if (rb && tex && sh4der_mipmask_bytes(ICE_TW) <= ICE_MIP_BYTES &&
        sh4der_pvrx_vram_download(rb, ice.target, ICE_TW * ICE_TW * 2u, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US) >= 0) {
        memset(tex, 0, ICE_MIP_BYTES);
        for (;;) {
            const unsigned half = side >> 1;

            for (y = 0; y < side; y++)
                for (x = 0; x < side; x++) tex[sh4der_mipmask_index(ICE_TW, level, x, y)] = rb[y * side + x];
            if (!half) break;
            for (y = 0; y < half; y++)              /* the next level in place: each texel the mean of four */
                for (x = 0; x < half; x++) {
                    const uint16_t a = rb[2u * y * side + 2u * x], b = rb[2u * y * side + 2u * x + 1u];
                    const uint16_t c = rb[(2u * y + 1u) * side + 2u * x], d = rb[(2u * y + 1u) * side + 2u * x + 1u];
                    const unsigned r = ((a >> 11) + (b >> 11) + (c >> 11) + (d >> 11) + 2u) >> 2;
                    const unsigned g = (((a >> 5) & 63u) + ((b >> 5) & 63u) + ((c >> 5) & 63u) + ((d >> 5) & 63u) + 2u) >> 2;
                    const unsigned bl = ((a & 31u) + (b & 31u) + (c & 31u) + (d & 31u) + 2u) >> 2;

                    rb[y * half + x] = (uint16_t)((r << 11) | (g << 5) | bl);
                }
            side = half;
            level++;
        }
        pvr_txr_load(tex, ice.mip_tex, ICE_MIP_BYTES);
        ok = 1;
    }
    free(rb);
    free(tex);
    return ok;
}

/* the screen's fog: clear ice near, all haze far, by the depth of each pixel */
static void fog_screen_load(void) {
    float tbl[SH4DER_CELLS_TABLE];
    unsigned k;

    for (k = 0; k < SH4DER_CELLS_TABLE; k++) {   /* entry k is read at 1/w x far = 2^(k / 16) x (1 + (k % 16) / 16) */
        const float x = (float)(1u << (k >> 4)) * (float)(16u + (k & 15u)) * (1.0f / 16.0f);
        const float d = sh4der_div_(ICE_FOG_FAR, x);
        const float s = sh4der_sat_(sh4der_div_(d - ICE_FOG_NEAR_M, ICE_FOG_FULL_M - ICE_FOG_NEAR_M));

        tbl[k] = 1.0f - (1.0f - s) * (1.0f - s);
    }
    ice_fog_colour(ICE_C_HAZE);
    pvr_fog_far_depth(ICE_FOG_FAR);
    pvr_fog_table_custom(tbl);
}

/* the floes' picture, drawn once (the PVR idle on entry and on return) */
static int floes_build(void) {
    float tbl[SH4DER_CELLS_TABLE];
    int built = ICE_BUILT_FLAT;

    sh4der_cells_fog_table(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, ICE_POOL_FOG0 * (1.0f / ICE_R_REF),
                           ICE_POOL_FOG1 * (1.0f / ICE_R_REF), 0u);
    ice_fog_colour(ICE_C_POOL_RIM);
    pvr_fog_far_depth(SH4DER_CELLS_FAR);
    pvr_fog_table_custom(tbl);
    if (ice.target && sh4der_pvrx_scene_begin_rtt(ice.target, ICE_TW, ICE_TW, ICE_TW) >= 0) {
        pvr_list_begin(PVR_LIST_OP_POLY);
        cones_draw();
        pvr_list_finish();
        sh4der_pvrx_scene_finish();
        sh4der_pvrx_wait_idle();
        if (ice.mip_tex && mips_make()) {
            pvr_mem_free(ice.target);
            ice.target = NULL;
            built = ICE_BUILT_MIP;
        } else {
            built = ICE_BUILT_TARGET;
        }
    }
    fog_screen_load();
    return built;
}

/* ---- the screen: the sky, the moon, the icebergs, the ground ---- */

/* the camera's level forward and right on the ground, and the horizon's height on screen; 0 when the camera looks
   straight down and has no horizon */
static int ice_level_axes(const pd_cam_t *cam, float hf[3], float hr[3], float *horizon) {
    const float *f = cam->view.f, *u = cam->view.u;
    float cf;

    hf[0] = f[0]; hf[1] = 0.0f; hf[2] = f[2];
    if (hf[0] * hf[0] + hf[2] * hf[2] < 1.0e-6f) return 0;
    sh4der_norm3_(hf);
    hr[0] = -hf[2]; hr[1] = 0.0f; hr[2] = hf[0];
    cf = sh4der_dot3_(f, hf);
    if (!(cf > 0.02f)) return 0;
    *horizon = 240.0f - cam->focal * sh4der_dot3_(u, hf) * sh4der_recip_pos_(cf);
    return 1;
}

/* one flat band of the screen from y0 down to y1 (pixels), behind everything */
static void band_draw(float y0, float y1, float z, uint32_t top_rgb, uint32_t bottom_rgb) {
    pvr_vertex_t a[2], b[2];

    if (y0 < -8.0f) y0 = -8.0f;
    if (y1 > 488.0f) y1 = 488.0f;
    if (!(y1 > y0)) return;
    vtx_set(&a[0], -8.0f, y0, z, 0xff000000u | top_rgb);
    vtx_set(&a[1], -8.0f, y1, z, 0xff000000u | bottom_rgb);
    vtx_set(&b[0], 648.0f, y0, z, 0xff000000u | top_rgb);
    vtx_set(&b[1], 648.0f, y1, z, 0xff000000u | bottom_rgb);
    rows_send(a, b, 2u);
}

static void sky_draw(float h) {
    unsigned b;

    for (b = 0; b < 7u; b++) {
        const float bottom = h - ice_band_at[b], top = b + 1u < 7u ? h - ice_band_at[b + 1u] : -8.0f;

        band_draw(top, bottom, ICE_Z_SKY, ice_band_rgb[b], ice_band_rgb[b]);
    }
    band_draw(h, 488.0f, ICE_Z_SKY, ICE_C_HAZE, ICE_C_HAZE);   /* down to the bottom edge: the ice covers it from the arc */
}

/* the moon: a disc paling toward its top, its lower half cut by stripes that widen downwards, standing over the bent
   horizon */
static void moon_draw(void) {
    const float cx = ICE_MOON_X, cy = pd_curve_arc_y(ICE_MOON_X) - ICE_MOON_UP, r = ICE_MOON_R;
    pvr_vertex_t left[ICE_ROW_MAX], right[ICE_ROW_MAX];
    float from = cy - r;
    unsigned g;

    if (cy + r < 0.0f) return;
    for (g = 0; g <= ICE_MOON_GAPS; g++) {
        const float gap_mid = cy + r * (0.12f + 0.2f * (float)g), gap_half = 0.6f + 0.55f * (float)g;
        const float to = g < ICE_MOON_GAPS ? gap_mid - gap_half : cy + r;
        const float span = to - from;
        unsigned n = (unsigned)(span * (1.0f / 3.0f)) + 2u, i;

        if (n > ICE_ROW_MAX) n = ICE_ROW_MAX;
        if (span > 0.25f) {
            for (i = 0; i < n; i++) {
                const float y = from + span * (float)i * sh4der_recip_pos_((float)(n - 1u)), dy = y - cy;
                const float w = sh4der_sqrt_(shz_fmaxf(r * r - dy * dy, 0.0f));
                const uint32_t rgb = ice_mix(ICE_C_MOON_TOP, ICE_C_MOON, (y - (cy - r)) * (0.5f / r));

                vtx_set(&left[i], cx - w, y, ICE_Z_MOON, 0xff000000u | rgb);
                vtx_set(&right[i], cx + w, y, ICE_Z_MOON, 0xff000000u | rgb);
            }
            rows_send(left, right, n);
        }
        if (g < ICE_MOON_GAPS) from = gap_mid + gap_half;
    }
}

/* the icebergs standing on the bent horizon: a sunlit face on the left (the sun is behind the left shoulder), a shaded
   one on the right */
static void bergs_draw(void) {
    static const float berg[ICE_BERGS][4] = {   /* middle across, half width, height, where the peak is (0 .. 1) */
        { 40.0f, 50.0f, 17.0f, 0.42f }, { 152.0f, 28.0f, 9.0f, 0.6f }, { 300.0f, 70.0f, 25.0f, 0.45f },
        { 428.0f, 22.0f, 7.0f, 0.5f },  { 540.0f, 46.0f, 15.0f, 0.36f }, { 622.0f, 34.0f, 11.0f, 0.55f },
    };
    unsigned b, s;

    for (b = 0; b < ICE_BERGS; b++) {
        const float x0 = berg[b][0] - berg[b][1], x1 = berg[b][0] + berg[b][1], px = x0 + berg[b][3] * (x1 - x0);
        const float top = pd_curve_arc_y(px) - berg[b][2];

        for (s = 0; s < 2u; s++) {
            const uint32_t argb = 0xff000000u | (s ? ICE_C_BERG_SHD : ICE_C_BERG_LIT);
            const float xa = s ? px : x0, xb = s ? x1 : px;
            pvr_vertex_t v[3];

            vtx_set(&v[0], xa, pd_curve_arc_y(xa) + 1.0f, ICE_Z_BERG, argb);
            vtx_set(&v[1], px, top, ICE_Z_BERG, argb);
            vtx_set(&v[2], xb, pd_curve_arc_y(xb) + 1.0f, ICE_Z_BERG, argb);
            v[2].flags = PVR_CMD_VERTEX_EOL;
            if (sh4der_tri_area_px_ok(v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y, SH4DER_GUARD_MIN_AREA2_PX)) pvr_prim(v, sizeof v);
        }
    }
}

/* the ground: rows from just under the bottom of the screen to the farthest ice the eye can see, each row a strip of
   columns wide enough to fill the screen at its depth; texture coordinates from the world position, so the floes stay
   put on the ground as the formation flies. Each corner past that farthest ice is pulled back onto it, then every
   corner is lowered by the curve's drop. */
static void ground_draw(const pd_cam_t *cam, const float hf[3], const float hr[3]) {
    const float *e = cam->eye, *f = cam->view.f, *u = cam->view.u;
    const float gy = pd_world_ice.ground_y, height = e[1] - gy;
    const float ou = ICE_TILE_M * sh4der_floor_(e[0] * (1.0f / ICE_TILE_M)), ov = ICE_TILE_M * sh4der_floor_(e[2] * (1.0f / ICE_TILE_M));
    const float cf = sh4der_dot3_(f, hf);
    const float wide = 340.0f * sh4der_recip_pos_(cam->focal);   /* half the screen's width plus a margin, per unit of depth */
    pvr_vertex_t row[2][ICE_GROUND_COLS + 1u];
    const pvr_poly_hdr_t *hdr;
    float h0, far, db[3];
    int ok[2] = { 0, 0 };
    unsigned k, c, i;

    if (!(height > 0.05f)) return;
    hdr = ice.built == ICE_BUILT_MIP ? &hdr_ground_mip : ice.built == ICE_BUILT_TARGET ? &hdr_ground_rt : &hdr_ground_flat;
    if (!hdr_send(hdr)) return;

    /* the first row: in front of the near plane, and no further than the bottom edge of the screen */
    h0 = sh4der_div_(1.5f * cam->near + height * f[1], cf);
    for (i = 0; i < 3u; i++) db[i] = f[i] * cam->focal - u[i] * 248.0f;
    if (db[1] < -1.0e-4f) h0 = shz_fmaxf(h0, sh4der_div_(height, -db[1]) * sh4der_dot3_(db, hf) - 1.0f);
    far = pd_curve.reach;
    if (!(h0 < far - 1.0f)) return;

    for (k = 0; k <= ICE_GROUND_ROWS; k++) {
        const float s = (float)k * (1.0f / (float)ICE_GROUND_ROWS), h = h0 + (far - h0) * s * s;
        const float depth = h * cf - height * f[1], half = depth * wide + 4.0f;
        pvr_vertex_t *v = row[k & 1u];

        ok[k & 1u] = 1;
        for (c = 0; c <= ICE_GROUND_COLS; c++) {
            const float side = -half + 2.0f * half * (float)c * (1.0f / (float)ICE_GROUND_COLS);
            float p[3], scr[3];

            p[0] = e[0] + hf[0] * h + hr[0] * side;
            p[2] = e[2] + hf[2] * h + hr[2] * side;
            pd_curve_hold(&p[0], &p[2]);
            p[1] = gy - pd_curve_drop(p[0], p[2]);
            if (!(pd_cam_point(cam, p, scr) > cam->near)) ok[k & 1u] = 0;
            vtx_set(&v[c], scr[0], scr[1], scr[2], ice.built == ICE_BUILT_FLAT ? 0xff000000u | ICE_C_ICE : 0xffffffffu);
            v[c].u = (p[0] - ou) * (1.0f / ICE_TILE_M);
            v[c].v = (p[2] - ov) * (1.0f / ICE_TILE_M);
        }
        if (k > 0u && ok[0] && ok[1]) rows_send(row[(k - 1u) & 1u], v, ICE_GROUND_COLS + 1u);
    }
}

/* the glow round the moon, added */
static void glow_draw(void) {
    const float cx = ICE_MOON_X, cy = pd_curve_arc_y(ICE_MOON_X) - ICE_MOON_UP;
    pvr_vertex_t in[ICE_GLOW_SIDES + 1u], out[ICE_GLOW_SIDES + 1u];
    const uint32_t a = (uint32_t)(ICE_GLOW_ALPHA * 255.0f);
    unsigned k;

    if (cy + ICE_GLOW_REACH * ICE_MOON_R < 0.0f || !hdr_send(&hdr_glow)) return;
    for (k = 0; k <= ICE_GLOW_SIDES; k++) {
        float s, c;

        sh4der_sincos_((float)(k % ICE_GLOW_SIDES) * (2.0f * SH4DER_CELLS_PI_ / (float)ICE_GLOW_SIDES), &s, &c);
        vtx_set(&in[k], cx + (ICE_MOON_R + 1.0f) * c, cy + (ICE_MOON_R + 1.0f) * s, ICE_Z_MOON, (a << 24) | ICE_C_MOON);
        vtx_set(&out[k], cx + ICE_GLOW_REACH * ICE_MOON_R * c, cy + ICE_GLOW_REACH * ICE_MOON_R * s, ICE_Z_MOON, ICE_C_MOON);
    }
    rows_send(in, out, ICE_GLOW_SIDES + 1u);
}

/* the mist bank: its sheets kept at the same distance ahead, far sheet first; a sheet is sent whole or not at all.
   Each sheet is cut into ICE_MIST_COLS columns across, and every corner is pulled back onto the farthest ice the eye
   can see and lowered by the curve's drop there, so the bank stands on the bent ice. */
static void mist_draw(const pd_cam_t *cam, const float hf[3]) {
    sh4der_mist_t m;
    unsigned i, k;
    int sent = 0;

    sh4der_mist_init(&m);
    m.x = cam->eye[0] + hf[0] * ICE_MIST_AHEAD;
    m.z = cam->eye[2] + hf[2] * ICE_MIST_AHEAD;
    m.dir_x = hf[0];
    m.dir_z = hf[2];
    m.half_width = ICE_MIST_HALF_W;
    m.base_y = pd_world_ice.ground_y;
    m.top_y = pd_world_ice.ground_y + ICE_MIST_TOP;
    m.feather = ICE_MIST_FEATHER;
    m.depth = ICE_MIST_DEPTH;
    m.opacity = ICE_MIST_OPACITY;
    m.drift = ICE_MIST_DRIFT;
    m.tile = ICE_MIST_TILE;
    m.slices = ICE_MIST_SLICES;
    m.seed = ICE_MIST_SEED;
    for (i = ICE_MIST_SLICES; i-- > 0u;) {
        sh4der_mist_vtx_t mv[SH4DER_MIST_SLICE_VERTS];
        pvr_vertex_t col[ICE_MIST_COLS][3];
        unsigned c;
        int ok = 1;

        if (!sh4der_mist_slice(&m, i, ice.t, cam->eye, mv)) continue;
        /* the slice's strip is left, right, left, right ..: its left column is mv[0, 2, 4], its right mv[1, 3, 5] */
        for (c = 0; c < ICE_MIST_COLS && ok; c++) {
            const float t = (float)c * (1.0f / (float)(ICE_MIST_COLS - 1u));

            for (k = 0; k < 3u; k++) {
                const sh4der_mist_vtx_t *l = &mv[2u * k], *r = &mv[2u * k + 1u];
                float p[3], scr[3];

                p[0] = l->x + (r->x - l->x) * t;
                p[2] = l->z + (r->z - l->z) * t;
                pd_curve_hold(&p[0], &p[2]);
                p[1] = l->y + (r->y - l->y) * t - pd_curve_drop(p[0], p[2]);
                if (!(pd_cam_point(cam, p, scr) > cam->near)) { ok = 0; break; }
                vtx_set(&col[c][k], scr[0], scr[1], scr[2],
                        ((uint32_t)(sh4der_sat_(l->alpha + (r->alpha - l->alpha) * t) * 255.0f + 0.5f) << 24) | ICE_C_MIST);
                col[c][k].u = l->u + (r->u - l->u) * t;
                col[c][k].v = l->v + (r->v - l->v) * t;
            }
        }
        if (!ok) continue;
        if (!sent) {
            if (!hdr_send(&hdr_mist)) return;
            sent = 1;
        }
        for (c = 0; c + 1u < ICE_MIST_COLS; c++) rows_send(col[c], col[c + 1u], 3u);
    }
}

/* ---- the snow ---- */

/* The motes work in a space whose third axis is up: a world point (x, y, z) is (x, z, y) there, and so are the
   camera's axes. */
static inline void ice_swap(const float w[3], float m[3]) { m[0] = w[0]; m[1] = w[2]; m[2] = w[1]; }

static void snow_setup(void) {
    sh4der_motes_params_t *p = &ice.snow;
    unsigned i;

    sh4der_motes_params_default(p);
    p->rate = 42.0f;                        /* specks born per second per field; 42 x 5.5 s: 231 slots */
    p->life_lo = 3.5f;
    p->life_hi = 5.5f;
    p->box_xy = 2.0f * ICE_SNOW_STEP;       /* each field 48 m across and along the way: the fields overlap */
    p->box_z_lo = 0.5f;                     /* born 0.5 to 17 m above the ice */
    p->box_z_hi = 17.0f;
    p->vel_lo[0] = -0.5f; p->vel_hi[0] = 0.5f;     /* a little across the way */
    p->vel_lo[1] = 1.0f;  p->vel_hi[1] = 2.5f;     /* a head wind: toward the camera, against the flight */
    p->vel_lo[2] = -1.6f; p->vel_hi[2] = -0.7f;    /* falling */
    for (i = 0; i < 3u; i++) { p->acc_lo[i] = 0.0f; p->acc_hi[i] = 0.0f; }
    p->acc_lo[0] = -0.4f; p->acc_hi[0] = 0.4f;     /* each flake wanders off its line */
    p->size_lo = 0.07f;
    p->size_hi = 0.15f;
    p->alpha_in = 0.12f;
    p->clip = 0.3f;
    p->col_hold = 0.55f;
    p->col_end = 1.0f;
    p->cull_k = 0.06f;
    p->lod_cut = 70.0f;
    p->min_px = 2.0f;
    p->max_px = 6.0f;
    p->big_px = 5.0f;
    p->big_k = 0.85f;
    p->flat_px = 0.0f;                      /* every flake through the round mask */
    p->max_draw = SH4DER_MOTES_DRAW_MAX;
    p->color_argb = 0xffffffffu;            /* white .. */
    p->fade_argb = 0xfff08cb8u;             /* .. turning pink as it dies */
}

static void snow_draw(const pd_cam_t *cam) {
    sh4der_motes_emitter_t em[ICE_SNOW_FIELDS];
    sh4der_spark_view_t view;
    sh4der_spark_screen_t screen;
    const float first = sh4der_floor_((-cam->eye[2] - ICE_SNOW_BEHIND) * (1.0f / ICE_SNOW_STEP));
    unsigned i, n;

    if (!ice.snow_ok) return;
    for (i = 0; i < ICE_SNOW_FIELDS; i++) {     /* fields fixed to the world, every ICE_SNOW_STEP along -z */
        const float k = first + (float)i;

        em[i].anchor[0] = 0.0f;
        em[i].anchor[1] = -k * ICE_SNOW_STEP;   /* world z */
        em[i].anchor[2] = pd_world_ice.ground_y;
        em[i].seed = (uint32_t)((int32_t)k + 4096) * ICE_SNOW_SEED;
    }
    memset(&view, 0, sizeof view);
    ice_swap(cam->view.r, view.right);
    ice_swap(cam->view.u, view.up);
    ice_swap(cam->view.f, view.fwd);
    ice_swap(cam->eye, view.eye);
    view.near_z = cam->near;
    view.focal_px = cam->focal;
    view.min_px = SH4DER_SPARK_MIN_PX;
    view.inset = SH4DER_SPARK_INSET;
    view.cols = view.rows = 1u;
    screen = sh4der_spark_screen_make(320.0f, 240.0f, cam->focal);
    n = sh4der_motes_collect(&ice.snow, em, ICE_SNOW_FIELDS, ice.t, &view, &screen, ice.snow_out);
    (void)sh4der_motes_draw_masked(ice.snow_out, n, 1, &view, &screen);
}

/* ---- the world's calls ---- */

static void ice_fini(void) {
    if (ice.target) pvr_mem_free(ice.target);
    if (ice.mip_tex) pvr_mem_free(ice.mip_tex);
    if (ice.mist_tex) pvr_mem_free(ice.mist_tex);
    if (ice.mask_tex) pvr_mem_free(ice.mask_tex);
    ice.target = ice.mip_tex = ice.mist_tex = ice.mask_tex = NULL;
    ice.built = ICE_BUILT_NOT;
    ice.snow_ok = 0;
}

/* the mist's noise as alpha over white, and the snow's dot; 0 when there was no room */
static int small_textures(void) {
    uint8_t *noise = memalign(32, ICE_MIST_SIDE * ICE_MIST_SIDE);
    uint16_t *px = memalign(32, ICE_MIST_SIDE * ICE_MIST_SIDE * 2u);
    uint16_t mask[SH4DER_MOTES_MASK_SIDE * SH4DER_MOTES_MASK_SIDE];
    unsigned i;
    int ok = 0;

    ice.mist_tex = pvr_mem_malloc(ICE_MIST_SIDE * ICE_MIST_SIDE * 2u);
    ice.mask_tex = pvr_mem_malloc(sizeof mask);
    if (noise && px && ice.mist_tex && ice.mask_tex && sh4der_mist_noise(noise, ICE_MIST_SIDE, ICE_MIST_SIDE, ICE_MIST_SEED)) {
        for (i = 0; i < ICE_MIST_SIDE * ICE_MIST_SIDE; i++) px[i] = (uint16_t)(((uint32_t)(noise[i] >> 4) << 12) | 0x0fffu);
        pvr_txr_load_ex(px, ice.mist_tex, ICE_MIST_SIDE, ICE_MIST_SIDE, PVR_TXRLOAD_16BPP);
        sh4der_motes_mask_make(mask);
        pvr_txr_load_ex(mask, ice.mask_tex, SH4DER_MOTES_MASK_SIDE, SH4DER_MOTES_MASK_SIDE, PVR_TXRLOAD_16BPP);
        ok = 1;
    }
    free(noise);
    free(px);
    return ok;
}

static void headers_make(void) {
    pvr_poly_cxt_t c;

    sh4der_cells_hdr(&hdr_cone[0], 0);
    sh4der_cells_hdr(&hdr_cone[1], 1);

    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, ICE_TW, ICE_TW, ice.mip_tex, PVR_FILTER_BILINEAR);
    c.txr.mipmap = PVR_MIPMAP_ENABLE;
    c.txr.mipmap_bias = PVR_MIPBIAS_NORMAL;
    c.txr.env = PVR_TXRENV_MODULATE;
    c.gen.fog_type = PVR_FOG_TABLE;
    c.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_ground_mip, &c);

    pvr_poly_cxt_txr(&c, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, ICE_TW, ICE_TW, ice.target, PVR_FILTER_BILINEAR);
    c.txr.env = PVR_TXRENV_MODULATE;
    c.gen.fog_type = PVR_FOG_TABLE;
    c.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_ground_rt, &c);

    pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY);
    c.gen.fog_type = PVR_FOG_TABLE;
    c.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_ground_flat, &c);

    pvr_poly_cxt_col(&c, PVR_LIST_OP_POLY);
    c.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_sky, &c);

    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
    c.blend.src = PVR_BLEND_SRCALPHA;
    c.blend.dst = PVR_BLEND_ONE;
    c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_glow, &c);

    if (ice.mist_tex) {                     /* the sheets: the noise's alpha times the vertex alpha, blended, not written */
        pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_TWIDDLED, ICE_MIST_SIDE, ICE_MIST_SIDE, ice.mist_tex,
                         PVR_FILTER_BILINEAR);
        c.gen.alpha = PVR_ALPHA_ENABLE;
        c.gen.culling = PVR_CULLING_NONE;
        c.gen.fog_type = PVR_FOG_DISABLE;
        c.txr.env = PVR_TXRENV_MODULATEALPHA;
        c.blend.src = PVR_BLEND_SRCALPHA;
        c.blend.dst = PVR_BLEND_INVSRCALPHA;
        c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&hdr_mist, &c);
    }
}

static int ice_init(void) {
    pd_curve_planet(ICE_CURVE_R, ICE_CURVE_START, ICE_CURVE_SIDE);
    memset(&ice, 0, sizeof ice);
    memset(&hdr_mist, 0, sizeof hdr_mist);
    ice.target = pvr_mem_malloc(ICE_TW * ICE_TW * 2u);
    ice.mip_tex = pvr_mem_malloc(ICE_MIP_BYTES);
    if (!ice.target) {
        ice_fini();
        return 0;
    }
    floes_place();
    floes_rings();
    ice.snow_ok = small_textures();
    headers_make();
    snow_setup();
    if (ice.snow_ok) ice.snow_ok = sh4der_motes_init_masked(ice.mask_tex, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_TWIDDLED);
    return 1;
}

static void ice_step(float t, float dt, const pd_scroll_t *s) {
    (void)dt;
    (void)s;
    ice.t = t > 0.0f ? t : 0.0f;
}

static void ice_pre_pass(const pd_cam_t *cam) {
    (void)cam;
    if (ice.built == ICE_BUILT_NOT) ice.built = floes_build();
}

static void ice_draw_op(const pd_cam_t *cam) {
    float hf[3], hr[3], h;

    if (!ice_level_axes(cam, hf, hr, &h)) return;
    if (hdr_send(&hdr_sky)) {
        sky_draw(h);
        moon_draw();
        bergs_draw();
    }
    ground_draw(cam, hf, hr);
}

static void ice_draw_pt(const pd_cam_t *cam) { snow_draw(cam); }

static void ice_draw_tr(const pd_cam_t *cam) {
    float hf[3], hr[3], h;

    if (!ice_level_axes(cam, hf, hr, &h)) return;
    (void)h;
    glow_draw();
    mist_draw(cam, hf);
}

const pd_world_t pd_world_ice = {
    "ICE CAPS",
    { ICE_C_ICE, ICE_C_EDGE, ICE_C_WATER, ICE_C_SEAM, ICE_C_MOON, ICE_C_MOON },
    ICE_C_SEAM,                             /* what the PVR clears to, under the sky */
    ICE_C_HAZE,                             /* the far ice and the lowest sky */
    0.0f,
    ice_init, ice_fini, ice_step, ice_pre_pass, ice_draw_op, ice_draw_pt, ice_draw_tr,
};
