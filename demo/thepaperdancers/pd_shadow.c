/* The Paper Dancers: the shadows on the ground (route B)

   demo/thepaperdancers/pd_shadow.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   What this module does (pd.h, "pd_shadow.c"): the SH-4 draws every caster, seen from the fixed sun, into a 128 x 128
   depth map in RAM held over a square of ground under the formation (include/sh4der_psm_raster.h, the uniform map,
   its centre moved by whole texels so no edge crawls). A grid of points over the square is then compared with the map,
   one byte per point, and only the grid's cells with some shadow are sent, untextured, in the screen's translucent
   list, multiplied over what is there. The PVR draws no map and reads no texture for it: its only work is those cells.

   The models are placed by the PVR, so the SH-4 never has their corners. Each object instead casts a small stand-in
   outline from its mesh (pd_models.h: a plane's eight wing triangles, an enemy's top or its belt, a shot's two wings),
   turned on the SH-4 by its yaw, pitch and roll, so a banking plane's shadow narrows and a barrel roll's flickers.

   The casters are the planes, the enemies with the guardian's parts, and the shots (PD_SLOT_PLANES, _ENEMIES,
   _SHOTS); pickups cast nothing. A shadow fades out over PD_SH_FADE_M before the square's edge instead of being cut by
   it.

   The square sits where the formation's shadows fall: the centre pd_main gives (the formation's middle on the ground),
   moved along the sun's direction by the planes' flying height. It lies inside the curved world's flat middle
   (pd_curve.h), so its points are not lowered.

   On the ocean the waves rise and fall about the ground's plane, and a crest in front of the cells would hide them with
   their depth test. There the grid lies on a plane just over the highest crest (PD_SH_SEA_LIFT), so the shadow lies
   whole over the swells; the grid is compared at that height, so the shadows stay where the sun puts them.

   STATIC LIGHT: the sun is fixed at build time (PD_SUN_X, _Y, _Z). The map is fitted again only when the square moves
   by a texel; the casters are drawn into it every frame. */

#include <kos.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "pd.h"
#include "pd_models.h"
#include "sh4der_guard.h"
#include "sh4der_psm_raster.h"

#define PD_SH_HALF      5.6f                /* the square's half side, metres: the outer seats and their bank */
#define PD_SH_FADE_M    1.2f                /* a shadow fades out over this, metres, before the square's edge */
#define PD_SH_LIFT      0.03f               /* the grid's height over the ground, metres */
#define PD_SH_SEA_LIFT  0.9f                /* on the ocean: over the highest crest, so no swell hides the shadow */
#define PD_SH_SIZE      128u                /* the depth map's side, texels */
#define PD_SH_GRID      48u                 /* the grid's cells across the square, each way: about 0.23 m a cell */
#define PD_SH_PTS       (PD_SH_GRID + 1u)
#define PD_SH_BIAS_A    0.02f               /* the compare's bias: metres, plus PD_SH_BIAS_B x the ground a texel covers */
#define PD_SH_BIAS_B    1.0f
#define PD_SH_LIT_MIN   250u                /* a cell is sent when a corner's byte is under this */
#define PD_SH_BASE      0.42f               /* the shadow's level: this plus PD_SH_TINT x the world's deep colour */
#define PD_SH_TINT      0.30f
#define PD_SH_V         480u                /* corners per slot */
#define PD_SH_T         400u                /* triangles per slot */
#define PD_SH_OBJ       64u                 /* objects per slot */

typedef struct {
    uint16_t t0, nt;                        /* its triangles in the slot */
    float foot[2];                          /* where its centre's shadow falls on the ground: x, z */
    float reach;                            /* its radius, metres */
} sh_obj_t;

typedef struct {
    float pos[PD_SH_V][3];
    uint16_t idx[PD_SH_T][3];
    sh_obj_t obj[PD_SH_OBJ];
    unsigned nv, nt, no;
} sh_slot_t;

static uint16_t depth[PD_SH_SIZE * PD_SH_SIZE] __attribute__((aligned(32)));
static float grid[PD_SH_PTS * PD_SH_PTS][4] __attribute__((aligned(32)));   /* the grid's points in the world, x y z . */
static uint8_t lit[PD_SH_PTS * PD_SH_PTS];  /* 255 lit .. 0 shadowed */
static sh_slot_t slot[PD_SLOTS];
static sh4der_psm_raster_t ras;
static sh4der_psm_t map;
static sh4der_psm_hold_t hold;
static pvr_poly_hdr_t hdr;
static float ground_now;
static float patch[3];                      /* this frame's square: its centre on the ground */
static float shade[3];                      /* the full shadow's level per channel */
static int have, pass_ok;

int pd_shadow_init(void) {
    pvr_poly_cxt_t cxt;

    have = pass_ok = 0;
    memset(slot, 0, sizeof slot);
    memset(&hold, 0, sizeof hold);
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* the cells: their colour times what is on screen */
    cxt.blend.src = PVR_BLEND_DESTCOLOR;
    cxt.blend.dst = PVR_BLEND_ZERO;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr, &cxt);
    if (!sh4der_poly_hdr_ok((const uint32_t *)&hdr)) return 0;
    have = 1;
    return 1;
}

void pd_shadow_fini(void) {
    have = pass_ok = 0;
}

void pd_shadow_begin(void) {
    const pd_world_t *w = pd_world_now();
    unsigned s;

    if (w) ground_now = w->ground_y;        /* for the casts' footprints; the pass is given the scroll's own */
    for (s = 0; s < PD_SLOTS; s++) slot[s].nv = slot[s].nt = slot[s].no = 0u;
}

int pd_shadow_cast(unsigned s, unsigned kind, const float pos[3], float yaw, float pitch, float roll) {
    const pd_mesh_t *m = pd_model_mesh(kind);
    sh_slot_t *sl;
    sh_obj_t *o;
    float r[9], h;
    unsigned i, k, base;

    if (!have || s >= PD_SLOTS || s == PD_SLOT_PICKUPS || !pos || !m || !m->ns) return 0;
    sl = &slot[s];
    if (sl->no >= PD_SH_OBJ || sl->nv + m->nv > PD_SH_V || sl->nt + m->ns > PD_SH_T) return 0;
    pd_model_turn(yaw, pitch, roll, r);
    base = sl->nv;
    for (i = 0; i < m->nv; i++) {           /* the corners in the world: the centre plus the turned corner times the radius */
        const float *v = m->v[i];

        for (k = 0; k < 3u; k++) sl->pos[base + i][k] = pos[k] + m->radius * (r[3u * k] * v[0] + r[3u * k + 1u] * v[1] + r[3u * k + 2u] * v[2]);
    }
    o = &sl->obj[sl->no++];
    o->t0 = (uint16_t)sl->nt;
    o->nt = (uint16_t)m->ns;
    for (i = 0; i < m->ns; i++, sl->nt++)
        for (k = 0; k < 3u; k++) sl->idx[sl->nt][k] = (uint16_t)(base + m->s[i][k]);
    sl->nv += m->nv;
    h = shz_fmaxf(pos[1] - ground_now, 0.0f) * sh4der_recip_pos_(PD_SUN_Y);   /* the centre's shadow on the ground */
    o->foot[0] = pos[0] - h * PD_SUN_X;
    o->foot[1] = pos[2] - h * PD_SUN_Z;
    o->reach = m->radius;
    return 1;
}

/* 1 when any part of an object's shadow can fall inside the square */
static int in_square_(const sh_obj_t *o) {
    const float dx = o->foot[0] - patch[0], dz = o->foot[1] - patch[2];

    return shz_fmaxf(dx < 0.0f ? -dx : dx, dz < 0.0f ? -dz : dz) - o->reach < PD_SH_HALF;
}

void pd_shadow_pass(const pd_cam_t *cam, const float centre[3], float ground_y) {
    static const float sun[3] = { PD_SUN_X, PD_SUN_Y, PD_SUN_Z }, ax[3] = { 1.0f, 0.0f, 0.0f }, az[3] = { 0.0f, 0.0f, 1.0f };
    const pd_world_t *w = pd_world_now();
    const uint32_t deep = w ? w->pal[PD_PAL_DEEP] : 0u;
    const float lift = w == &pd_world_ocean ? PD_SH_SEA_LIFT : PD_SH_LIFT;
    const float step = 2.0f * PD_SH_HALF * (1.0f / (float)PD_SH_GRID);
    float pts[8][3], lean, lo = 1e30f, hi = -1e30f;
    unsigned s, i, j, t, n = 0u;

    (void)cam;
    pass_ok = 0;
    ground_now = ground_y;
    if (!have || !centre) return;
    shade[0] = PD_SH_BASE + PD_SH_TINT * (float)((deep >> 16) & 255u) * (1.0f / 255.0f);
    shade[1] = PD_SH_BASE + PD_SH_TINT * (float)((deep >> 8) & 255u) * (1.0f / 255.0f);
    shade[2] = PD_SH_BASE + PD_SH_TINT * (float)(deep & 255u) * (1.0f / 255.0f);
    lean = PD_FLY_Y * sh4der_recip_pos_(PD_SUN_Y);          /* the square follows the formation's shadows, not its feet */
    patch[0] = centre[0] - lean * PD_SUN_X;
    patch[1] = ground_y;
    patch[2] = centre[2] - lean * PD_SUN_Z;

    for (i = 0; i < 8u; i++) {              /* the map over the receiving slab: the square, from just under the ground to the grid */
        pts[i][0] = patch[0] + ((i & 1u) ? PD_SH_HALF : -PD_SH_HALF);
        pts[i][1] = ground_y + ((i & 2u) ? lift + 0.3f : -0.1f);
        pts[i][2] = patch[2] + ((i & 4u) ? PD_SH_HALF : -PD_SH_HALF);
    }
    if (!sh4der_psm_build_uniform_held(&map, sun, &pts[0][0], 8u, PD_SH_SIZE, &hold, 0.99999f)) return;

    for (s = 0; s < PD_SLOTS; s++) {        /* the casters' range of depth toward the sun */
        float a, b;

        if (slot[s].nv && sh4der_psm_raster_key_range(sun, &slot[s].pos[0][0], 3u * sizeof(float), slot[s].nv, &a, &b)) {
            lo = shz_fminf(lo, a);
            hi = shz_fmaxf(hi, b);
            n++;
        }
    }
    if (!n) { lo = 0.0f; hi = 1.0f; }       /* nothing casts: an empty map, every point lit */
    if (hi - lo < 0.5f) hi = lo + 0.5f;
    if (!sh4der_psm_raster_begin(&ras, &map, depth, PD_SH_SIZE, lo, hi)) return;
    for (s = 0; s < PD_SLOTS; s++) {
        const sh_slot_t *sl = &slot[s];

        for (i = 0; i < sl->no; i++) {
            const sh_obj_t *o = &sl->obj[i];

            if (!in_square_(o)) continue;
            for (t = o->t0; t < (unsigned)o->t0 + o->nt; t++)
                sh4der_psm_raster_tri(&ras, sl->pos[sl->idx[t][0]], sl->pos[sl->idx[t][1]], sl->pos[sl->idx[t][2]]);
        }
    }

    for (j = 0; j < PD_SH_PTS; j++)         /* the grid, and each point's light */
        for (i = 0; i < PD_SH_PTS; i++) {
            float *p = grid[j * PD_SH_PTS + i];

            p[0] = patch[0] - PD_SH_HALF + step * (float)i;
            p[1] = ground_y + lift;
            p[2] = patch[2] - PD_SH_HALF + step * (float)j;
            p[3] = 0.0f;
        }
    if (ras.drawn) {
        sh4der_psm_raster_lit_n(&ras, &grid[0][0], 4u * sizeof(float), PD_SH_PTS * PD_SH_PTS, ax, az,
                                PD_SH_BIAS_A, PD_SH_BIAS_B, 1, lit, 1u);
    } else {
        memset(lit, 255, sizeof lit);       /* no caster reached the map */
    }
    pass_ok = ras.drawn != 0u;
}

/* a grid point's colour: white where lit, the shadow's level where shadowed, faded out toward the square's edge */
static uint32_t point_argb_(unsigned j, unsigned i) {
    const float e = (float)(i < j ? i : j), f = (float)(PD_SH_GRID - (i > j ? i : j));
    const float edge = shz_fminf(e, f) * (2.0f * PD_SH_HALF / (float)PD_SH_GRID);
    const float s = (float)(255u - lit[j * PD_SH_PTS + i]) * (1.0f / 255.0f) * sh4der_sat_(edge * (1.0f / PD_SH_FADE_M));
    uint32_t c = 0xff000000u;
    unsigned k;

    for (k = 0; k < 3u; k++) c |= (uint32_t)(255.0f * (1.0f - s * (1.0f - shade[k])) + 0.5f) << (16u - 8u * k);
    return c;
}

void pd_shadow_layer(const pd_cam_t *cam, float ground_y) {
    static float scr[PD_SH_PTS * PD_SH_PTS][3];
    static uint8_t seen[PD_SH_PTS * PD_SH_PTS];   /* 0 not projected yet, 1 on screen, 2 nearer than the near plane */
    unsigned i, j, k, sent = 0u;

    (void)ground_y;
    if (!have || !pass_ok || !cam) return;
    memset(seen, 0, sizeof seen);
    for (j = 0; j < PD_SH_GRID; j++)
        for (i = 0; i < PD_SH_GRID; i++) {
            static const uint8_t cj[4] = { 0u, 0u, 1u, 1u }, ci[4] = { 0u, 1u, 0u, 1u };
            unsigned at[4];
            pvr_vertex_t v[4];
            int good = 1, dark = 0;

            for (k = 0; k < 4u; k++) {
                at[k] = (j + cj[k]) * PD_SH_PTS + i + ci[k];
                dark |= lit[at[k]] < PD_SH_LIT_MIN;
            }
            if (!dark) continue;            /* a lit cell changes nothing: not sent */
            for (k = 0; k < 4u && good; k++) {
                if (!seen[at[k]]) seen[at[k]] = pd_cam_point(cam, grid[at[k]], scr[at[k]]) >= cam->near ? 1u : 2u;
                good = seen[at[k]] == 1u;
            }
            if (!good) continue;
            if (!sh4der_tri_area_px_ok(scr[at[0]][0], scr[at[0]][1], scr[at[1]][0], scr[at[1]][1], scr[at[2]][0], scr[at[2]][1], SH4DER_GUARD_MIN_AREA2_PX)
                || !sh4der_tri_area_px_ok(scr[at[1]][0], scr[at[1]][1], scr[at[2]][0], scr[at[2]][1], scr[at[3]][0], scr[at[3]][1], SH4DER_GUARD_MIN_AREA2_PX))
                continue;
            if (!sent++) pvr_prim(&hdr, sizeof hdr);
            for (k = 0; k < 4u; k++) {
                v[k].flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                v[k].x = scr[at[k]][0];
                v[k].y = scr[at[k]][1];
                v[k].z = scr[at[k]][2];
                v[k].u = v[k].v = 0.0f;
                v[k].argb = point_argb_(j + cj[k], i + ci[k]);
                v[k].oargb = 0u;
            }
            pvr_prim(v, sizeof v);
        }
}
