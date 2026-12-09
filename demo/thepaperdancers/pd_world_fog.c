/* The Paper Dancers: the fog shaft level, a canyon at sunset

   demo/thepaperdancers/pd_world_fog.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   What the player sees: a canyon at sunset, flown down its length. Its floor is mauve and striped, running toward the
   camera. The right wall is lit by the sun; the left wall is in shade, and every few slabs its rim has a notch that
   lets a shaft of sunlight through. Each shaft slants ahead and down across the canyon, and the planes fly through it.
   Far away the walls and floor fade into a peach haze. Above them a sky in bands, from peach at the horizon to deep
   plum overhead, with six flat mesas on the horizon.

   THE FOG. The world loads one fog table in init (sh4der_fogcurve.h, the smooth curve, far depth 128 m). Its values are
   clear up to 2 m, and rise to their top at 48 m. Three things read it:
     - the floor and the walls, in table fog: each pixel fades toward the haze by its distance;
     - the two haze sheets over the floor, and the shafts, in fog mode 2: each pixel's colour is the haze and its alpha is
       the table's value at that pixel's own depth. A shaft is therefore clear right in front of the camera, and gets
       stronger as the planes fly away from it, so it fades in as they come into it.
   Nothing else writes the fog registers during the level.

   HOW IT IS DRAWN, in the lists the game opens (pd_main.c):
     draw_op  The sky bands and mesas, then the floor and walls, all in table fog (the walls are cut into slabs that
              scroll with the camera: the canyon itself does not move).
     draw_tr  The two haze sheets, then each shaft's sides that face the eye (added), then a patch of light on the floor
              for each shaft (blended, with its own alpha).

   THE CURVE. The canyon is drawn on a small planet (pd_curve.h, radius FOG_CURVE_R): every corner of the floor, the
   walls, the sheets and the shafts is lowered by the drop at its own place, so a wall's foot stays on the floor, and a
   corner past the farthest ground the eye can see is pulled back onto it. The mesas stand on the bent horizon, and the
   haze carries the sky down to the screen's bottom edge, under the floor.

   Every quad goes out through the store queues (sh4der_sqsend.h) as one strip of two rows, and a triangle with no area
   on screen is left out. A quad cut by the near plane is sent as two or one quads. Nothing here waits for the PVR:
   pd_main.c does that between the frames. */

#include <kos.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#include "pd.h"
#include "pd_world_fog.h"
#include "pd_curve.h"
#include "sh4der_fogcurve.h"
#include "sh4der_guard.h"
#include "sh4der_sqsend.h"

/* ---- the colours (0xRRGGBB) ---- */

#define FOG_C_HAZE      0xf29c66u           /* the haze: the table fog's colour, and the lowest sky band */
#define FOG_C_SKY0      0x3b1f5eu           /* the sky, from the top down */
#define FOG_C_SKY1      0x7a2f6eu
#define FOG_C_SKY2      0xd2506au
#define FOG_C_SKY3      0xff8a5cu
#define FOG_C_LIT       0xe2622au           /* the right wall, in the sun */
#define FOG_C_LIT_END   0xa8401fu           /* and its end faces */
#define FOG_C_SHADE     0x5e2a66u           /* the left wall, in shade */
#define FOG_C_SHADE_END 0x47204fu
#define FOG_C_FLOOR_A   0x7c3358u           /* the floor's stripes */
#define FOG_C_FLOOR_B   0x6a2b4cu
#define FOG_C_GOLD      0xffd27au           /* a shaft's patch of light on the floor */
#define FOG_C_MESA      0x8a3a6au
#define FOG_C_TEAL      0x1fd6c4u           /* the enemies' paint */

#define FOG_Z_SKY       0.0002f             /* the sky lies just in front of KallistiOS's background plane */
#define FOG_Z_MESA      0.00025f
#define FOG_LIT_A       0.4f                /* a patch of light's alpha on the floor */
#define FOG_SKY_LEFT    (-8.0f)             /* the sky runs a little past the screen on each side */
#define FOG_SKY_RIGHT   648.0f
#define FOG_SKY_TOP     (-8.0f)
#define FOG_SKY_BOTTOM  488.0f
#define FOG_CF_MIN      0.02f               /* the camera must look this far forward (along the ground) to have a horizon */
#define FOG_MESAS       6u
#define FOG_SHEET_AHEAD 2.0f                /* the haze sheets start this far behind the camera (the near plane cuts them) */
#define FOG_CURVE_R     600.0f              /* metres: the planet's radius as it looks (pd_curve_planet) */
#define FOG_CURVE_START 20.0f               /* metres from the point under the eye where the ground starts to fall */
#define FOG_CURVE_SIDE  1.0f                /* a round planet */

/* the sky's bands: pixels above the horizon at each band's top edge, and the colour of each band (lowest first) */
static const float fog_band_at[6] = { 0.0f, 22.0f, 60.0f, 120.0f, 200.0f, 900.0f };
static const uint32_t fog_band_rgb[5] = { FOG_C_HAZE, FOG_C_SKY3, FOG_C_SKY2, FOG_C_SKY1, FOG_C_SKY0 };

/* ---- the headers: the sky and the floor (opaque), the sheets and shafts (fog mode 2), the patches of light ---- */

static pvr_poly_hdr_t hdr_sky, hdr_floor, hdr_sheet, hdr_shaft, hdr_lit;

/* the store queue's state between a header and the end of its strips */
static uint32_t fog_sq;

static int hdr_send(const pvr_poly_hdr_t *h) {
    if (!sh4der_poly_hdr_ok((const uint32_t *)(const void *)h)) return 0;
    pvr_prim((void *)h, sizeof *h);
    return 1;
}

static inline void rec_set(sh4der_sqsend_rec_t *r, float x, float y, float z, uint32_t argb) {
    r->flags = SH4DER_SQSEND_CMD_VTX;
    r->x = x; r->y = y; r->z = z;
    r->u = r->v = 0.0f;
    r->argb = argb;
    r->oargb = 0u;
}

/* One quad a, b, c, d (in ring order) on screen. It goes out as a strip of two rows, a and b on the first, d and c on
   the second: the strip's triangles are a d b and d b c. A triangle with no area on screen is left out. When both
   are kept they go out through the store queues as one strip; when one is kept it goes out alone through pvr_prim
   (the store queue is ended round it and begun again). */
static void quad_send(const sh4der_sqsend_rec_t *a, const sh4der_sqsend_rec_t *b, const sh4der_sqsend_rec_t *c, const sh4der_sqsend_rec_t *d) {
    sh4der_sqsend_rec_t row0[2], row1[2], tri[3];
    uint8_t keep[2];
    unsigned kept, t;

    row0[0] = *a; row0[1] = *b;
    row1[0] = *d; row1[1] = *c;
    kept = sh4der_strip_rows_keep(&row0[0].x, &row1[0].x, 8u, 2u, SH4DER_GUARD_MIN_AREA2_PX, keep);
    if (!kept) return;
    if (kept == 2u) {
        row1[1].flags = SH4DER_SQSEND_CMD_EOL;
        fog_sq = sh4der_sqsend_ground(fog_sq, row0, row1, 2u);
        return;
    }
    sh4der_sqsend_end(fog_sq);
    for (t = 0; t < 2u; t++) {
        if (!keep[t]) continue;
        if (t == 0u) { tri[0] = row0[0]; tri[1] = row1[0]; tri[2] = row0[1]; }
        else         { tri[0] = row1[0]; tri[1] = row0[1]; tri[2] = row1[1]; }
        tri[0].flags = SH4DER_SQSEND_CMD_VTX;
        tri[1].flags = SH4DER_SQSEND_CMD_VTX;
        tri[2].flags = SH4DER_SQSEND_CMD_EOL;
        pvr_prim(tri, sizeof tri);
    }
    fog_sq = sh4der_sqsend_begin();
}

/* A world quad (corners in ring order, argb with its alpha), each corner pulled back onto the farthest ground the eye
   can see and lowered by the curve's drop there, cut at the near plane, projected and sent. A cut quad has three or
   five corners left: three is a quad with its last corner repeated, five is two quads. */
static void world_quad(const pd_cam_t *cam, const float p[4][3], uint32_t argb) {
    sh4der_chase_vert_t in[4], out[SH4DER_CHASE_CLIP_MAX];
    sh4der_sqsend_rec_t v[5];
    uint32_t m, i;

    for (i = 0; i < 4u; i++) {
        in[i].p[0] = p[i][0]; in[i].p[2] = p[i][2];
        pd_curve_hold(&in[i].p[0], &in[i].p[2]);
        in[i].p[1] = p[i][1] - pd_curve_drop(in[i].p[0], in[i].p[2]);
        in[i].u = in[i].v = 0.0f;
        in[i].argb = argb;
    }
    m = sh4der_chase_cam_clip(&cam->view, cam->near, in, 4u, out);
    if (m < 3u || m > 5u) return;
    for (i = 0; i < m; i++) {
        float scr[3];

        (void)pd_cam_point(cam, out[i].p, scr);
        rec_set(&v[i], scr[0], scr[1], scr[2], out[i].argb);
    }
    if (m == 3u) {
        v[3] = v[2];
        quad_send(&v[0], &v[1], &v[2], &v[3]);
    } else if (m == 4u) {
        quad_send(&v[0], &v[1], &v[2], &v[3]);
    } else {
        quad_send(&v[0], &v[1], &v[2], &v[3]);
        quad_send(&v[0], &v[3], &v[4], &v[4]);
    }
}

/* the level's forward along the ground and the horizon's row on screen; 0 when the camera looks almost straight down */
static int fog_horizon(const pd_cam_t *cam, float hf[3], float *row) {
    const float *f = cam->view.f, *u = cam->view.u;
    float cf;

    hf[0] = f[0]; hf[1] = 0.0f; hf[2] = f[2];
    if (hf[0] * hf[0] + hf[2] * hf[2] < 1.0e-6f) return 0;
    sh4der_norm3_(hf);
    cf = sh4der_dot3_(f, hf);
    if (!(cf > FOG_CF_MIN)) return 0;
    *row = 240.0f - cam->focal * sh4der_dot3_(u, hf) * sh4der_recip_pos_(cf);
    return 1;
}

/* one band of the sky across the whole screen between rows y0 (top) and y1 (bottom), in one colour */
static void band_send(float y0, float y1, float z, uint32_t argb) {
    sh4der_sqsend_rec_t a[4];

    if (y0 < FOG_SKY_TOP) y0 = FOG_SKY_TOP;
    if (y1 > FOG_SKY_BOTTOM) y1 = FOG_SKY_BOTTOM;
    if (!(y1 > y0)) return;
    rec_set(&a[0], FOG_SKY_LEFT, y0, z, argb);
    rec_set(&a[1], FOG_SKY_RIGHT, y0, z, argb);
    rec_set(&a[2], FOG_SKY_RIGHT, y1, z, argb);
    rec_set(&a[3], FOG_SKY_LEFT, y1, z, argb);
    quad_send(&a[0], &a[1], &a[2], &a[3]);
}

/* the sky: the bands from the flat horizon up, the haze from there down to the screen's bottom edge (the floor covers
   it down from the bent horizon), and six flat mesas standing on the bent horizon */
static void fog_sky(float h) {
    unsigned b;

    if (!hdr_send(&hdr_sky)) return;
    fog_sq = sh4der_sqsend_begin();
    for (b = 0; b < 5u; b++) {
        const float bottom = h - fog_band_at[b], top = h - fog_band_at[b + 1u];

        if (bottom <= FOG_SKY_TOP) break;
        band_send(top, bottom, FOG_Z_SKY, 0xff000000u | fog_band_rgb[b]);
    }
    band_send(h, FOG_SKY_BOTTOM, FOG_Z_SKY, 0xff000000u | FOG_C_HAZE);
    for (b = 0; b < FOG_MESAS; b++) {
        const float cx = 170.0f + 60.0f * (float)b + 20.0f * fog_rand(b, 71u);
        const float w = 18.0f + 22.0f * fog_rand(b, 72u);
        const float top = pd_curve_arc_y(cx) - 8.0f - 16.0f * fog_rand(b, 73u);
        const uint32_t argb = 0xff000000u | fog_mix(FOG_C_MESA, FOG_C_HAZE, 0.45f + 0.2f * fog_rand(b, 74u));
        sh4der_sqsend_rec_t a[4];

        rec_set(&a[0], cx - w, pd_curve_arc_y(cx - w) + 1.0f, FOG_Z_MESA, argb);
        rec_set(&a[1], cx + w, pd_curve_arc_y(cx + w) + 1.0f, FOG_Z_MESA, argb);
        rec_set(&a[2], cx + 0.6f * w, top, FOG_Z_MESA, argb);
        rec_set(&a[3], cx - 0.6f * w, top, FOG_Z_MESA, argb);
        quad_send(&a[0], &a[1], &a[2], &a[3]);
    }
    sh4der_sqsend_end(fog_sq);
}

/* the floor and the walls of every slab the camera can see, in table fog (the header is the opaque floor's) */
static void fog_ground(const pd_cam_t *cam) {
    const int kf = fog_first_slab(cam->eye[2]);
    unsigned i, s;

    if (!hdr_send(&hdr_floor)) return;
    fog_sq = sh4der_sqsend_begin();
    for (i = 0; i < FOG_SEGS; i++) {
        const int k = kf + (int)i;
        const float zn = fog_slab_near(k), zf = zn - FOG_SEG;
        const float x = FOG_FLOOR_X;
        const float floor_q[4][3] = { { -x, 0.0f, zn }, { x, 0.0f, zn }, { x, 0.0f, zf }, { -x, 0.0f, zf } };

        if (cam->eye[2] - zn > pd_curve.reach) break;   /* this slab and every one after it is over the horizon */
        world_quad(cam, floor_q, 0xff000000u | ((k & 1) ? FOG_C_FLOOR_B : FOG_C_FLOOR_A));
        for (s = 0; s < 2u; s++) {
            const int side = s ? 1 : -1;
            const float xin = fog_wall_x(k, side), xout = (float)side * (FOG_W + FOG_OUT), h = fog_rim(k, side);
            const float tone = fog_tone(k, side);
            const uint32_t face = fog_tone_rgb(side > 0 ? FOG_C_LIT : FOG_C_SHADE, tone);
            const uint32_t end = fog_tone_rgb(side > 0 ? FOG_C_LIT_END : FOG_C_SHADE_END, tone);
            const float wall[4][3] = { { xin, 0.0f, zn }, { xin, h, zn }, { xin, h, zf }, { xin, 0.0f, zf } };
            const float cap[4][3] = { { xin, 0.0f, zn }, { xout, 0.0f, zn }, { xout, h, zn }, { xin, h, zn } };

            world_quad(cam, wall, 0xff000000u | face);
            world_quad(cam, cap, 0xff000000u | end);
        }
    }
    sh4der_sqsend_end(fog_sq);
}

/* the two haze sheets over the floor, from just behind the camera to the far end of the canyon drawn or the horizon,
   in rows a slab long so they bend with the floor */
static void fog_sheets(const pd_cam_t *cam) {
    const float x = FOG_FLOOR_X, zn = cam->eye[2] + FOG_SHEET_AHEAD;
    const float zf = cam->eye[2] - shz_fminf(FOG_SEG * (float)FOG_SEGS, pd_curve.reach);
    const float ys[2] = { FOG_SHEET_Y0, FOG_SHEET_Y1 };
    unsigned s;

    if (!hdr_send(&hdr_sheet)) return;
    fog_sq = sh4der_sqsend_begin();
    for (s = 0; s < 2u; s++) {
        float z0;

        for (z0 = zn; z0 > zf; z0 -= FOG_SEG) {
            const float z1 = shz_fmaxf(z0 - FOG_SEG, zf);
            const float q[4][3] = { { -x, ys[s], z0 }, { x, ys[s], z0 }, { x, ys[s], z1 }, { -x, ys[s], z1 } };

            world_quad(cam, q, 0xff000000u | FOG_C_HAZE);
        }
    }
    sh4der_sqsend_end(fog_sq);
}

/* the shafts: first the sides of each box that face the eye (in fog mode 2, added), then the patch of light each
   shaft throws on the floor (blended) */
static void fog_shafts(const pd_cam_t *cam) {
    const int kf = fog_first_slab(cam->eye[2]);
    const uint32_t lit = ((uint32_t)(FOG_LIT_A * 255.0f + 0.5f) << 24) | FOG_C_GOLD;
    unsigned i, c;

    if (hdr_send(&hdr_shaft)) {
        fog_sq = sh4der_sqsend_begin();
        for (i = 0; i < FOG_SEGS; i++) {
            fog_shaft_t s;
            float top[4][3], bot[4][3];

            if (cam->eye[2] - fog_slab_near(kf + (int)i) > pd_curve.reach) break;
            if (!fog_shaft(kf + (int)i, &s)) continue;
            fog_shaft_corners(&s, top, bot);
            for (c = 0; c < 4u; c++) {
                const unsigned c1 = (c + 1u) & 3u;
                float q[4][3];

                if (!fog_face_visible(top, bot, c, cam->eye)) continue;
                memcpy(q[0], top[c], sizeof q[0]);
                memcpy(q[1], top[c1], sizeof q[1]);
                memcpy(q[2], bot[c1], sizeof q[2]);
                memcpy(q[3], bot[c], sizeof q[3]);
                world_quad(cam, q, 0xff000000u | FOG_C_HAZE);
            }
        }
        sh4der_sqsend_end(fog_sq);
    }
    if (hdr_send(&hdr_lit)) {
        fog_sq = sh4der_sqsend_begin();
        for (i = 0; i < FOG_SEGS; i++) {
            fog_shaft_t s;
            float top[4][3], bot[4][3], q[4][3];
            unsigned j;

            if (cam->eye[2] - fog_slab_near(kf + (int)i) > pd_curve.reach) break;
            if (!fog_shaft(kf + (int)i, &s)) continue;
            fog_shaft_corners(&s, top, bot);
            for (j = 0; j < 4u; j++) {
                memcpy(q[j], bot[j], sizeof q[j]);
                q[j][1] = FOG_LIT_Y;
            }
            world_quad(cam, q, lit);
        }
        sh4der_sqsend_end(fog_sq);
    }
}

/* ---- the world's calls ---- */

/* the planet, the fog table, the colour it fades to, and the headers. The PVR is idle here; nothing else is held, so
   fini has nothing to give back. */
static int fog_init(void) {
    sh4der_fogcurve_t c;
    float tbl[SH4DER_FOGCURVE_TABLE], far;
    pvr_poly_cxt_t cxt;

    pd_curve_planet(FOG_CURVE_R, FOG_CURVE_START, FOG_CURVE_SIDE);

    sh4der_fogcurve_init(&c, SH4DER_FOGCURVE_SMOOTH);
    far = sh4der_fogcurve_far_held(SH4DER_FOGCURVE_FAR);
    sh4der_fogcurve_table(&c, far, tbl);
    sh4der_fogcurve_load(tbl, far, FOG_C_HAZE);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_sky, &cxt);
    cxt.gen.fog_type = PVR_FOG_TABLE;
    pvr_poly_compile(&hdr_floor, &cxt);

    sh4der_fogcurve_sheet_hdr(&hdr_sheet, 0, PVR_DEPTHCMP_GEQUAL);
    sh4der_fogcurve_sheet_hdr(&hdr_shaft, 1, PVR_DEPTHCMP_GEQUAL);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.alpha = PVR_ALPHA_ENABLE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_INVSRCALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_lit, &cxt);

    return sh4der_poly_hdr_ok((const uint32_t *)(const void *)&hdr_sky) &&
           sh4der_poly_hdr_ok((const uint32_t *)(const void *)&hdr_floor) &&
           sh4der_poly_hdr_ok((const uint32_t *)(const void *)&hdr_sheet) &&
           sh4der_poly_hdr_ok((const uint32_t *)(const void *)&hdr_shaft) &&
           sh4der_poly_hdr_ok((const uint32_t *)(const void *)&hdr_lit);
}

static void fog_fini(void) {
}

/* the canyon is a function of the camera alone (the slabs are numbered from the origin), so nothing moves here */
static void fog_step(float t, float dt, const pd_scroll_t *s) {
    (void)t;
    (void)dt;
    (void)s;
}

static void fog_draw_op(const pd_cam_t *cam) {
    float hf[3], row;

    if (fog_horizon(cam, hf, &row)) fog_sky(row);
    fog_ground(cam);
}

static void fog_draw_tr(const pd_cam_t *cam) {
    fog_sheets(cam);
    fog_shafts(cam);
}

const pd_world_t pd_world_fog = {
    "FOG SHAFTS",
    { FOG_C_FLOOR_A, FOG_C_LIT, FOG_C_SHADE, FOG_C_SKY1, FOG_C_GOLD, FOG_C_TEAL },
    FOG_C_HAZE,                             /* what the PVR clears to, under the sky */
    FOG_C_HAZE,                             /* the colour far things fade to */
    0.0f,
    fog_init, fog_fini, fog_step, NULL, fog_draw_op, NULL, fog_draw_tr,
};
