/* Convoy Dash: the 3D picture: ground, road, posts, gate, craft, beams, sky and sun

   demo/convoydash/cv_world.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   THE GROUND is one flat sheet of quads under the planet's own mipmapped ground texture (cv_planets.h). The sheet is
   fixed in the drawing frame (cv_rules.h); the texture slides and turns under it as the craft flies, through one
   mapping for every quad (cv_ground_uv). Its rows are CV_QZ_M deep out to CV_FLOOR_Z1 and CV_QZ_FAR_M deep beyond.
   Every planet's texture is in video memory from the start; the ground changes to the next planet's when the craft
   passes the gate.

   THE HAZE. The ground, the road, the posts, the rocks and the craft fade into the horizon's colour with distance
   through the PVR's fog table (include/sh4der_fogcurve.h): 0 at CV_FOG_NEAR_M, the whole colour at CV_FOG_FULL_M.
   cv_world_sync sets the colour each frame, with the PVR idle.

   THE SKY is drawn first in the opaque list, with no depth test and no depth write, so the world drawn after it is
   always in front: the bands, the ringed planet, the sun, the haze under the horizon, then the mesas, each over the
   one before.

   THE ROAD is drawn over the ground: a strip of flat quads between the middle line's samples, in two shades that
   alternate with the road's own steps, so the stripes run toward the camera at the craft's speed. Edge strips, the
   middle line's dashes, the posts and the checkpoint gate are built from the same samples.

   ROCKS stand beside the road beyond the posts, each three flat faces in two of the planet's colours, placed by a
   hash of the road's step, so a planet's rocks are where they were on the lap before. Nothing collides with them.

   A RINGED PLANET hangs in the sky to the right: two discs that leave a lit crescent, and a tilted ring whose far
   half is drawn behind the discs and whose near half in front. It slides a little as the road turns.

   THE SUN IS THE CLOCK. It stands high with CV_SUN_FULL_S seconds or more left and sinks to the horizon as the time
   runs out. Nothing in the picture is lit by it.

   Everything is built once per frame into one array of vertices (cv_world_build), projected in one call
   (ksma_pvr_project), and sent through the store-queue sender. */

#include <kos.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_pvr.h>

#include "cv.h"
#include "sh4der_mipmask.h"
#include "sh4der_fogcurve.h"
#include "sh4der_negative.h"
#include "sh4der_chase.h"
#include "sh4der_sqsend.h"
#include "sh4der_guard.h"

#define CV_V_MAX       6144u
#define CV_POLY_MAX    1792u
#define CV_POLY_N_MAX  8u                   /* corners of a polygon at most */
#define CV_NEAR_M      0.3f
#define CV_FOCAL       600.0f               /* pixels: about 56 degrees across the screen */
#define CV_BG_Z        0.0001f              /* KallistiOS's background plane depth */
#define CV_PI          3.14159265f
#define CV_FLOOR_X     48.0f                /* the ground sheet, in the drawing frame */
#define CV_FLOOR_Z0    8.0f
#define CV_FLOOR_Z1    (-150.0f)            /* the fine rows end here */
#define CV_FLOOR_Z2    (-250.0f)            /* the ground's far edge, past the fog's full colour */
#define CV_QX_M        8.0f                 /* the ground's quads */
#define CV_QZ_M        6.0f
#define CV_QZ_FAR_M    25.0f                /* the rows past CV_FLOOR_Z1 */
#define CV_FOG_NEAR_M  70.0f                /* the haze starts this far from the eye */
#define CV_FOG_FULL_M  175.0f               /* and is whole from here */
#define CV_FOG_FAR_M   400.0f               /* the fog table's far depth */
#define CV_EYE_Y       3.4f
#define CV_EYE_Z       10.5f
#define CV_HOVER_M     0.55f
#define CV_CRAFT_S     1.5f                 /* the craft's size over the shape's numbers */
#define CV_REACH_M     15.0f                /* a headlight beam's length */
#define CV_SPREAD      0.3f                 /* its half width at its reach, over its reach */
#define CV_SUN_SIDES   24u
#define CV_SUN_R       44.0f
#define CV_ORB_SIDES   20u                  /* the ringed planet's discs */
#define CV_ORB_R       40.0f
#define CV_RING_SEGS   16u
#define CV_RING_TILT   (-0.35f)             /* the ring's tilt on the screen, radians */
#define CV_RING_FLAT   0.28f                /* its height over its width */
#define CV_ROCK_ONE_IN 5u                   /* a rock on one road step in this many, each side */
#define CV_ROLL_AT     0.86f                /* the sky's colours cross over to the next planet's from here in a zone */
#define CV_C_ROAD_A    0x2b2540u
#define CV_C_ROAD_B    0x221d34u
#define CV_C_DASH      0xffe84au
#define CV_C_BEAM      0x6adcffu
#define CV_C_TAIL      0xff2e6au
#define CV_C_LAMP      0xe8fdffu
#define CV_C_SHADOW    0x70000000u
#define CV_CMD_VERTEX  0xe0000000u

enum { P_SKY, P_RING_BACK, P_RING_FRONT, P_MESA, P_FLOOR, P_ROAD, P_SOLID, P_GLOW, P_SHADOW, P_N };

typedef struct { uint16_t off; uint8_t n, pass; } poly_t;

/* the source and the projected vertices half an operand cache apart at equal offsets (ksma_pvr.h, "Placing") */
static struct { sh4der_sqsend_rec_t src[CV_V_MAX]; sh4der_sqsend_rec_t pad[256]; sh4der_sqsend_rec_t scr[CV_V_MAX]; } vb;
static struct { sh4der_sqsend_rec_t src[8]; sh4der_sqsend_rec_t pad; sh4der_sqsend_rec_t scr[8]; } bb;
static poly_t poly[CV_POLY_MAX];
static unsigned npoly, nv, nv_world, nfull, nbeam;
static uint16_t strip[CV_POLY_N_MAX + 1u][CV_POLY_N_MAX];
static const uint16_t order4[4] = { 0u, 1u, 2u, 3u };
static sh4der_sqsend_rec_t sun[CV_SUN_SIDES] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t orb[2][CV_ORB_SIDES] __attribute__((aligned(32)));
static unsigned nsun, norb[2];

static uint16_t pic[CV_WORDS] __attribute__((aligned(32)));   /* one planet's texture, made at load */
static uint16_t beam_tab[SH4DER_MIPMASK_CURVE_TEX * SH4DER_MIPMASK_CURVE_TEX] __attribute__((aligned(32)));
static pvr_ptr_t tex[CV_PLANETS], tex_beam;
static pvr_poly_hdr_t hdr_sky, hdr_op, hdr_floor[CV_PLANETS], hdr_blend, hdr_beam;
static unsigned floor_planet;               /* the planet whose ground is drawn this frame */

static struct {
    float eye[3], target[3], horizon, sun_x, sun_y, turn;
    sh4der_chase_cam_t cam;
    shz_mat4x4_t mtx;
    uint32_t haze, sky[4], sunc, mesa, pole[2], rock[2];
    float gsn, gcs;                         /* the ground mapping's turn */
} f;

static const uint32_t hulls[6] = { 0x22d3eeu, 0xff3d8bu, 0xffd23fu, 0x7cff6bu, 0xff8a2au, 0xb48cffu };

/* ---- the vertex array ---- */

static sh4der_sqsend_rec_t *add(unsigned pass, unsigned n) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    if (n < 3u || n > CV_POLY_N_MAX || npoly >= CV_POLY_MAX || nv + n > CV_V_MAX) { nfull++; return NULL; }
    poly[npoly].off = (uint16_t)nv; poly[npoly].n = (uint8_t)n; poly[npoly].pass = (uint8_t)pass;
    npoly++;
    v = &vb.src[nv];
    nv += n;
    for (i = 0; i < n; i++) { v[i].flags = CV_CMD_VERTEX; v[i].u = v[i].v = 0.0f; v[i].oargb = 0u; }
    return v;
}

static inline int ahead(const float *p) {
    const float d[3] = { p[0] - f.eye[0], p[1] - f.eye[1], p[2] - f.eye[2] };

    return sh4der_dot3_(d, f.cam.f) > CV_NEAR_M;
}

/* a world polygon of n corners in one colour, skipped when a corner is behind the near plane */
static void flat(unsigned pass, unsigned n, const float (*p)[3], uint32_t argb) {
    sh4der_sqsend_rec_t *v;
    unsigned i;

    for (i = 0; i < n; i++) if (!ahead(p[i])) return;
    v = add(pass, n);
    if (!v) return;
    for (i = 0; i < n; i++) { v[i].x = p[i][0]; v[i].y = p[i][1]; v[i].z = p[i][2]; v[i].argb = argb; }
}

/* a colour 0xRRGGBB as an opaque vertex colour; the distance haze is the fog table's (cv_world_sync) */
static inline uint32_t solid(uint32_t rgb) { return 0xff000000u | (rgb & 0xffffffu); }

static inline uint32_t shade(uint32_t rgb, float k) {
    const float r = (float)((rgb >> 16) & 255u) * k, g = (float)((rgb >> 8) & 255u) * k, b = (float)(rgb & 255u) * k;

    return ((uint32_t)sh4der_clamp_(r, 0.0f, 255.0f) << 16) | ((uint32_t)sh4der_clamp_(g, 0.0f, 255.0f) << 8) | (uint32_t)sh4der_clamp_(b, 0.0f, 255.0f);
}

/* a box from (x0, y0, z0) to (x1, y1, z1): its top, its face toward the camera and its face toward x = mid */
static void box(unsigned pass, float x0, float y0, float z0, float x1, float y1, float z1, float mid, uint32_t top, uint32_t side) {
    const float tq[4][3] = { { x0, y1, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, { x0, y1, z0 } };
    const float fq[4][3] = { { x0, y0, z1 }, { x1, y0, z1 }, { x1, y1, z1 }, { x0, y1, z1 } };
    const float xi = x0 > mid ? x0 : x1;
    const float iq[4][3] = { { xi, y0, z0 }, { xi, y0, z1 }, { xi, y1, z1 }, { xi, y1, z0 } };

    flat(pass, 4u, tq, solid(top));
    flat(pass, 4u, fq, solid(side));
    flat(pass, 4u, iq, solid(shade(side, 0.75f)));
}

/* ---- the camera and this frame's colours ---- */

static void camera(const cv_run_t *r, const cv_sample_t *sm) {
    float d[3], wob = 0.0f, dummy;

    if (r->spin > 0.0f) sh4der_sincos_(r->spin * 40.0f, &wob, &dummy);   /* a crash shakes the view */
    f.eye[0] = 0.55f * r->l + 0.25f * wob * r->spin; f.eye[1] = CV_EYE_Y; f.eye[2] = CV_EYE_Z;
    f.target[0] = 0.75f * r->l + 0.5f * sm[7].x; f.target[1] = 0.6f; f.target[2] = -18.0f;
    sh4der_chase_cam_look(&f.cam, f.eye, f.target, CV_FOCAL);
    sh4der_chase_cam_matrix(&f.cam, &f.mtx);
    d[0] = f.cam.f[0]; d[1] = 0.0f; d[2] = f.cam.f[2];
    sh4der_norm3_(d);
    f.horizon = 240.0f - CV_FOCAL * sh4der_div_(sh4der_dot3_(f.cam.u, d), sh4der_dot3_(f.cam.f, d));
    f.turn = -r->theta - sh4der_div_(f.cam.f[0], f.cam.f[2]);   /* the view's turn to the right in the world, radians */
}

static void colours(const cv_run_t *r) {
    float part;
    const unsigned cur = cv_zone_of(r->s, &part), next = (cur + 1u) % CV_PLANETS;
    const cv_planet_t *a = &cv_planet[cur], *b = &cv_planet[next];
    const float roll = cv_smooth((part - CV_ROLL_AT) * (1.0f / (1.0f - CV_ROLL_AT)));
    unsigned i;

    floor_planet = cur;
    f.haze = cv_mix(a->haze, b->haze, roll);
    for (i = 0; i < 4u; i++) f.sky[i] = cv_mix(a->sky[i], b->sky[i], roll);
    f.sunc = cv_mix(a->sun, b->sun, roll);
    f.mesa = cv_mix(a->mesa, b->mesa, roll);
    f.pole[0] = cv_mix(a->pole[0], b->pole[0], roll);
    f.pole[1] = cv_mix(a->pole[1], b->pole[1], roll);
    f.rock[0] = cv_mix(a->mid.a, b->mid.a, roll);
    f.rock[1] = cv_mix(a->near.c, b->near.c, roll);
}

/* ---- the ground, the road, the posts, the gate ---- */

static void build_floor(const cv_run_t *r) {
    const unsigned cols = (unsigned)(2.0f * CV_FLOOR_X / CV_QX_M), fine = (unsigned)((CV_FLOOR_Z0 - CV_FLOOR_Z1) / CV_QZ_M + 0.5f);
    const unsigned rows = fine + (unsigned)((CV_FLOOR_Z1 - CV_FLOOR_Z2) / CV_QZ_FAR_M + 0.5f);
    unsigned i, j, c;

    for (j = 0; j < rows; j++)
        for (i = 0; i < cols; i++) {
            const float z0 = j < fine ? CV_FLOOR_Z0 - CV_QZ_M * (float)j : CV_FLOOR_Z1 - CV_QZ_FAR_M * (float)(j - fine);
            const float x0 = -CV_FLOOR_X + CV_QX_M * (float)i, z1 = z0 - (j < fine ? CV_QZ_M : CV_QZ_FAR_M);
            const float q[4][3] = { { x0, 0.0f, z0 }, { x0 + CV_QX_M, 0.0f, z0 }, { x0 + CV_QX_M, 0.0f, z1 }, { x0, 0.0f, z1 } };
            sh4der_sqsend_rec_t *v;
            int ok = 1;

            for (c = 0; c < 4u; c++) ok &= ahead(q[c]);
            if (!ok) continue;
            v = add(P_FLOOR, 4u);
            if (!v) return;
            for (c = 0; c < 4u; c++) {
                v[c].x = q[c][0]; v[c].y = 0.0f; v[c].z = q[c][2];
                cv_ground_uv(r, f.gsn, f.gcs, q[c][0], q[c][2], &v[c].u, &v[c].v);
                v[c].argb = 0xffffffffu;
            }
        }
}

/* a quad across the road between two samples, from l0 to l1 across it, y above the ground */
static void road_quad(unsigned pass, const cv_sample_t *a, const cv_sample_t *b, float l0, float l1, float y, uint32_t argb) {
    const float q[4][3] = { { a->x + l0 * a->cs, y, a->z + l0 * a->sn }, { a->x + l1 * a->cs, y, a->z + l1 * a->sn },
                            { b->x + l1 * b->cs, y, b->z + l1 * b->sn }, { b->x + l0 * b->cs, y, b->z + l0 * b->sn } };

    flat(pass, 4u, q, argb);
}

/* a rock at (x, z), about `size` metres: a block that narrows and leans toward its top, its face toward the camera
   in one colour, its face toward the road in the other, its top lighter */
static void rock(float x, float z, float size, float lean, float mid) {
    const float w = 0.7f * size, h = size, tw = 0.4f * size, tx = x + lean * size;
    const float xi = x > mid ? -1.0f : 1.0f;        /* toward the road */
    const float fq[4][3] = { { x - w, 0.0f, z + w }, { x + w, 0.0f, z + w }, { tx + tw, h, z + tw }, { tx - tw, h, z + tw } };
    const float sq[4][3] = { { x + xi * w, 0.0f, z - w }, { x + xi * w, 0.0f, z + w }, { tx + xi * tw, h, z + tw }, { tx + xi * tw, h, z - tw } };
    const float tq[4][3] = { { tx - tw, h, z + tw }, { tx + tw, h, z + tw }, { tx + tw, h, z - tw }, { tx - tw, h, z - tw } };

    flat(P_SOLID, 4u, fq, solid(f.rock[0]));
    flat(P_SOLID, 4u, sq, solid(f.rock[1]));
    flat(P_SOLID, 4u, tq, solid(cv_mix(f.rock[1], 0xffffffu, 0.25f)));
}

static void build_road(const cv_sample_t *sm, float d0, unsigned zone) {
    unsigned i, side;

    for (i = 0; i + 1u < CV_SAMPLES; i++) {
        const cv_sample_t *a = &sm[i], *b = &sm[i + 1u];
        const float d = d0 + CV_STEP_M * (float)i;
        const unsigned odd = (unsigned)a->k & 1u;

        road_quad(P_ROAD, a, b, -CV_ROAD_W, CV_ROAD_W, 0.02f, solid(odd ? CV_C_ROAD_A : CV_C_ROAD_B));
        if (d < 110.0f) {
            road_quad(P_ROAD, a, b, -CV_ROAD_W, -CV_ROAD_W + 0.6f, 0.035f, solid(f.pole[odd]));
            road_quad(P_ROAD, a, b, CV_ROAD_W - 0.6f, CV_ROAD_W, 0.035f, solid(f.pole[odd]));
            if (!odd) road_quad(P_ROAD, a, b, -0.22f, 0.22f, 0.035f, solid(CV_C_DASH));
        }
        if (!odd && d > -4.0f)              /* a striped post either side, every second step */
            for (side = 0; side < 2u; side++) {
                const float l = side ? CV_ROAD_W + CV_EDGE_M : -(CV_ROAD_W + CV_EDGE_M);
                const float x = a->x + l * a->cs, z = a->z + l * a->sn;

                box(P_SOLID, x - 0.16f, 0.0f, z - 0.16f, x + 0.16f, 0.8f, z + 0.16f, a->x, f.pole[0], f.pole[0]);
                box(P_GLOW, x - 0.16f, 0.8f, z - 0.16f, x + 0.16f, 1.6f, z + 0.16f, a->x, f.pole[1], f.pole[1]);
            }
        if (d > 2.0f)                       /* now and then a rock, well outside the posts */
            for (side = 0; side < 2u; side++) {
                const uint32_t h = cv_hash((uint32_t)a->k * 2u + side + 7919u * zone);
                const float r1 = (float)((h >> 8) & 255u) * (1.0f / 255.0f), r2 = (float)((h >> 16) & 255u) * (1.0f / 255.0f);
                const float l = (CV_ROAD_W + CV_EDGE_M + 4.0f + 12.0f * r1) * (side ? 1.0f : -1.0f);

                if (h % CV_ROCK_ONE_IN) continue;
                rock(a->x + l * a->cs, a->z + l * a->sn, 1.2f + 2.6f * r2, 0.35f * (r1 - 0.5f), a->x);
            }
    }
}

/* the checkpoint at the zone's end: a line across the road, a pillar either side and a bar over them */
static void build_gate(const cv_run_t *r, const cv_sample_t *sm, float d0) {
    float part, pl[3], pr[3], sn, cs, d;
    const unsigned next = (cv_zone_of(r->s, &part) + 1u) % CV_PLANETS;
    const uint32_t glow = cv_planet[next].near.c;

    d = (1.0f - part) * CV_ZONE_M;
    if (d < 1.0f || d > 140.0f) return;
    if (!cv_road_at(sm, d0, d, -(CV_ROAD_W + 0.9f), pl, &sn, &cs) || !cv_road_at(sm, d0, d, CV_ROAD_W + 0.9f, pr, &sn, &cs)) return;
    {
        const float zm = 0.5f * (pl[2] + pr[2]), xm = 0.5f * (pl[0] + pr[0]);
        const float line[4][3] = { { pl[0], 0.04f, pl[2] + 0.6f }, { pr[0], 0.04f, pr[2] + 0.6f }, { pr[0], 0.04f, pr[2] - 0.6f }, { pl[0], 0.04f, pl[2] - 0.6f } };

        flat(P_ROAD, 4u, line, solid(0xf2ecd8u));
        box(P_SOLID, pl[0] - 0.3f, 0.0f, pl[2] - 0.3f, pl[0] + 0.3f, 6.0f, pl[2] + 0.3f, xm, f.pole[1], f.pole[0]);
        box(P_SOLID, pr[0] - 0.3f, 0.0f, pr[2] - 0.3f, pr[0] + 0.3f, 6.0f, pr[2] + 0.3f, xm, f.pole[1], f.pole[0]);
        box(P_GLOW, pl[0] - 0.3f, 6.0f, zm - 0.3f, pr[0] + 0.3f, 6.9f, zm + 0.3f, xm, glow, glow);
    }
}

/* ---- the craft ---- */

static float roll_s, roll_c = 1.0f;         /* the craft being built: the sine and cosine of its lean */

/* a point in a craft's frame (across, up, along its heading) into the drawing frame, leant about the heading */
static inline void local(const float p[3], float sn, float cs, float a, float up, float al, float out[3]) {
    float ra, ru;

    a *= CV_CRAFT_S; up *= CV_CRAFT_S; al *= CV_CRAFT_S;
    ra = a * roll_c + up * roll_s;
    ru = up * roll_c - a * roll_s;
    out[0] = p[0] + cs * ra + sn * al;
    out[1] = p[1] + ru;
    out[2] = p[2] + sn * ra - cs * al;
}

static void quad4(unsigned pass, const float a[3], const float b[3], const float c[3], const float d[3], uint32_t argb) {
    float q[4][3];

    memcpy(q[0], a, sizeof q[0]); memcpy(q[1], b, sizeof q[0]); memcpy(q[2], c, sizeof q[0]); memcpy(q[3], d, sizeof q[0]);
    flat(pass, 4u, (const float (*)[3])q, argb);
}

static void tri3(unsigned pass, const float a[3], const float b[3], const float c[3], uint32_t argb) {
    float q[3][3];

    memcpy(q[0], a, sizeof q[0]); memcpy(q[1], b, sizeof q[0]); memcpy(q[2], c, sizeof q[0]);
    flat(pass, 3u, (const float (*)[3])q, argb);
}

/* a craft at p heading (sn, 0, -cs), leaning `roll` radians to its right: a flat wedge with a canopy and two fins,
   tail lights and headlamps, its shadow under it, and with `beams` its two headlight beams on the ground ahead */
static void craft(const float p[3], float sn, float cs, float roll, uint32_t hull, int beams) {
    static const float hb[6][3] = {         /* across, up, along: the back at -1.2, the nose at +1.6 */
        { -0.85f, 0.0f, -1.2f }, { 0.85f, 0.0f, -1.2f }, { 0.85f, 0.42f, -1.2f }, { -0.85f, 0.42f, -1.2f },
        { -0.22f, 0.12f, 1.6f }, { 0.22f, 0.12f, 1.6f },
    };
    float w[6][3], a[3], b[3], e[3], g[3], q[8][3];
    unsigned i, k;

    sh4der_sincos_(roll, &roll_s, &roll_c);
    for (i = 0; i < 6u; i++) local(p, sn, cs, hb[i][0], hb[i][1], hb[i][2], w[i]);
    quad4(P_SOLID, w[3], w[2], w[5], w[4], solid(hull));                       /* the deck */
    quad4(P_SOLID, w[0], w[1], w[2], w[3], solid(shade(hull, 0.45f)));         /* the back */
    tri3(P_SOLID, w[0], w[3], w[4], solid(shade(hull, 0.7f)));                 /* the sides */
    tri3(P_SOLID, w[1], w[2], w[5], solid(shade(hull, 0.6f)));
    quad4(P_SOLID, w[0], w[1], w[5], w[4], solid(shade(hull, 0.3f)));          /* the belly */
    local(p, sn, cs, -0.35f, 0.42f, -0.7f, a); local(p, sn, cs, 0.35f, 0.42f, -0.7f, b);   /* the canopy */
    local(p, sn, cs, 0.0f, 0.68f, -0.4f, e); local(p, sn, cs, 0.0f, 0.3f, 0.6f, g);
    tri3(P_SOLID, a, b, e, solid(0x1b1530u));
    tri3(P_SOLID, b, g, e, solid(0x3e2f6au));
    tri3(P_SOLID, a, e, g, solid(0x2a2050u));
    for (k = 0; k < 2u; k++) {
        const float s = k ? 1.0f : -1.0f;

        local(p, sn, cs, 0.75f * s, 0.42f, -1.2f, a); local(p, sn, cs, 0.75f * s, 0.42f, -0.4f, b);   /* a fin */
        local(p, sn, cs, 0.8f * s, 0.95f, -1.3f, e);
        tri3(P_SOLID, a, b, e, solid(shade(hull, 0.85f)));
        local(p, sn, cs, 0.62f * s - 0.13f, 0.12f, -1.215f, a); local(p, sn, cs, 0.62f * s + 0.13f, 0.12f, -1.215f, b);   /* a tail light */
        local(p, sn, cs, 0.62f * s + 0.13f, 0.3f, -1.215f, e); local(p, sn, cs, 0.62f * s - 0.13f, 0.3f, -1.215f, g);
        quad4(P_GLOW, a, b, e, g, solid(CV_C_TAIL));
        local(p, sn, cs, 0.3f * s - 0.1f, 0.06f, 1.55f, a); local(p, sn, cs, 0.3f * s + 0.1f, 0.06f, 1.55f, b);           /* a headlamp */
        local(p, sn, cs, 0.3f * s + 0.1f, 0.18f, 1.55f, e); local(p, sn, cs, 0.3f * s - 0.1f, 0.18f, 1.55f, g);
        quad4(P_GLOW, a, b, e, g, solid(CV_C_LAMP));
        if (beams && nbeam < 2u) {
            const float fwd[3] = { sn, 0.0f, -cs }, right[3] = { cs, 0.0f, sn };

            local(p, sn, cs, 0.3f * s, 0.0f, 1.3f, a);
            a[1] = 0.05f;
            if (ahead(a) && sh4der_mipmask_beam(&bb.src[nbeam * 4u], a, fwd, right, CV_REACH_M, 0.12f, CV_SPREAD, 0xc8000000u | CV_C_BEAM)) nbeam++;
        }
    }
    roll_s = 0.0f; roll_c = 1.0f;
    for (k = 0; k < 8u; k++) {              /* the shadow: an octagon on the ground under the hull */
        float s, c;

        sh4der_sincos_((float)k * (CV_PI / 4.0f), &s, &c);
        local(p, sn, cs, 1.0f * c, 0.0f, 1.5f * s + 0.2f, q[k]);
        q[k][1] = 0.05f;
    }
    flat(P_SHADOW, 8u, (const float (*)[3])q, CV_C_SHADOW);
}

static void build_craft(const cv_run_t *r, const cv_sample_t *sm, float d0) {
    float p[3], sn, cs, bob, dummy, yaw;
    unsigned i;

    nbeam = 0u;
    for (i = 0; i < CV_TRAFFIC; i++) {      /* the convoy */
        const cv_traffic_t *c = &r->tr[i];

        if (!c->on || c->d < -14.0f || c->d > 146.0f || !cv_road_at(sm, d0, c->d, c->l, p, &sn, &cs)) continue;
        sh4der_sincos_(2.4f * r->t + c->phase, &bob, &dummy);
        p[1] = CV_HOVER_M + 0.08f * bob;
        sh4der_sincos_(c->phase + 0.7f * r->t, &dummy, &yaw);   /* the weave's sideways speed leans it */
        craft(p, sn, cs, 0.12f * yaw, hulls[c->hull % 6u], 0);
    }
    sh4der_sincos_(2.4f * r->t, &bob, &dummy);                  /* the player */
    p[0] = r->l; p[1] = CV_HOVER_M + 0.06f * bob; p[2] = 0.0f;
    yaw = 0.12f * r->steer + (r->spin > 0.0f ? r->spin * (4.0f * CV_PI / CV_SPIN_S) : 0.0f);
    sh4der_sincos_(yaw, &sn, &cs);
    craft(p, sn, cs, 0.3f * r->steer, 0xf2ecd8u, 1);
}

/* ---- the sky ---- */

/* the sky in screen-space bands, the sun over the horizon by the clock, and flat-topped mesas that slide as the road
   turns */
static void build_sky(float sun01) {
    static const float edge[6] = { 0.0f, 22.0f, 58.0f, 120.0f, 210.0f, 900.0f };
    const float h = f.horizon;
    sh4der_sqsend_rec_t *v;
    float sn, cs;
    unsigned b;

    for (b = 0; b < 5u; b++) {
        const float y1 = h - edge[b], y0 = h - edge[b + 1u];
        const uint32_t c = 0xff000000u | (b ? f.sky[b - 1u] : f.haze);

        if (y1 <= -8.0f) break;
        v = add(P_SKY, 4u);
        if (!v) return;
        v[0].x = -8.0f;  v[0].y = y0 < -8.0f ? -8.0f : y0;
        v[1].x = 648.0f; v[1].y = v[0].y;
        v[2].x = 648.0f; v[2].y = y1;
        v[3].x = -8.0f;  v[3].y = y1;
        v[0].z = v[1].z = v[2].z = v[3].z = 2.0f * CV_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = c;
    }
    v = add(P_MESA, 4u);                    /* under the horizon, behind the ground's far edge and in front of the sun */
    if (!v) return;
    v[0].x = -8.0f; v[0].y = h; v[1].x = 648.0f; v[1].y = h; v[2].x = 648.0f; v[2].y = 488.0f; v[3].x = -8.0f; v[3].y = 488.0f;
    v[0].z = v[1].z = v[2].z = v[3].z = 2.8f * CV_BG_Z;
    v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | f.haze;
    for (b = 0; b < 8u; b++) {              /* the mesas: a flat top and sloped sides, two shades */
        const float r1 = (float)(cv_hash(b + 91u) & 255u) * (1.0f / 255.0f), r2 = (float)(cv_hash(b + 92u) & 255u) * (1.0f / 255.0f);
        const float w = 22.0f + 26.0f * r1, top = h - 10.0f - 22.0f * r2, base = h + 1.0f;
        const uint32_t col = cv_mix(f.mesa, f.haze, 0.15f + 0.3f * r1);
        float cx = 160.0f * (float)b + 50.0f * r2 - CV_FOCAL * f.turn;

        cx -= 1280.0f * sh4der_floor_((cx + 320.0f) * (1.0f / 1280.0f));
        if (cx < -60.0f || cx > 700.0f) continue;
        v = add(P_MESA, 4u);
        if (!v) return;
        v[0].x = cx - w - 14.0f; v[0].y = base;
        v[1].x = cx - w;         v[1].y = top;
        v[2].x = cx + w;         v[2].y = top;
        v[3].x = cx + w + 14.0f; v[3].y = base;
        v[0].z = v[1].z = v[2].z = v[3].z = (3.0f + 0.1f * (float)b) * CV_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = v[3].argb = 0xff000000u | col;
        v = add(P_MESA, 3u);                /* the shaded flank */
        if (!v) return;
        v[0].x = cx + w * 0.35f; v[0].y = top; v[1].x = cx + w; v[1].y = top; v[2].x = cx + w + 14.0f; v[2].y = base;
        v[0].z = v[1].z = v[2].z = (3.05f + 0.1f * (float)b) * CV_BG_Z;
        v[0].argb = v[1].argb = v[2].argb = 0xff000000u | shade(col, 0.72f);
    }
    sh4der_sincos_(f.turn, &sn, &cs);
    f.sun_x = 320.0f - 200.0f * sn;
    f.sun_y = h + 30.0f - 140.0f * sh4der_sat_(sun01);
    nsun = sh4der_negative_iris(sun, CV_SUN_SIDES, f.sun_x, f.sun_y, CV_SUN_R, 2.5f * CV_BG_Z, 0xff000000u | f.sunc);
    {
        /* the ringed planet: the lit disc, the dark disc a little to its left over it, and the ring round both */
        const uint32_t lit = cv_mix(f.sunc, 0xff8a2au, 0.5f), dark = shade(f.sky[2], 0.7f), ring = cv_mix(f.sunc, f.sky[1], 0.25f);
        float ts, tc, ox, oy;
        unsigned i, c;

        sh4der_sincos_(f.turn + 0.6f, &sn, &cs);
        ox = 486.0f - 110.0f * sn;
        oy = h - 150.0f;
        norb[0] = sh4der_negative_iris(orb[0], CV_ORB_SIDES, ox, oy, CV_ORB_R, 2.25f * CV_BG_Z, 0xff000000u | lit);
        norb[1] = sh4der_negative_iris(orb[1], CV_ORB_SIDES, ox - 0.16f * CV_ORB_R, oy + 0.05f * CV_ORB_R, 0.92f * CV_ORB_R, 2.3f * CV_BG_Z, 0xff000000u | dark);
        sh4der_sincos_(CV_RING_TILT, &ts, &tc);
        for (i = 0; i < CV_RING_SEGS; i++) {
            const int front = i < CV_RING_SEGS / 2u;        /* the half whose sine is above 0: lower on the screen, nearer */

            v = add(front ? P_RING_FRONT : P_RING_BACK, 4u);
            if (!v) return;
            for (c = 0; c < 4u; c++) {
                const float ang = (float)(i + (c == 1u || c == 2u ? 1u : 0u)) * (2.0f * CV_PI / (float)CV_RING_SEGS);
                const float rad = (c >= 2u ? 2.05f : 1.55f) * CV_ORB_R;
                float as, ac, ex, ey;

                sh4der_sincos_(ang, &as, &ac);
                ex = rad * ac;
                ey = rad * CV_RING_FLAT * as;
                v[c].x = ox + ex * tc - ey * ts;
                v[c].y = oy + ex * ts + ey * tc;
                v[c].z = (front ? 2.35f : 2.2f) * CV_BG_Z;
                v[c].argb = 0xff000000u | ring;
            }
        }
    }
}

/* ---- the frame ---- */

void cv_world_build(const cv_game_t *g) {
    static cv_sample_t sm[CV_SAMPLES];
    const cv_run_t *r = &g->run;
    const float d0 = cv_road_d0(r->s);
    const int timed = g->state == CV_ST_RUN || g->state == CV_ST_OVER;
    unsigned i;

    npoly = nv = nfull = 0u;
    cv_road_local(r->s, sm);
    sh4der_sincos_(r->theta, &f.gsn, &f.gcs);
    camera(r, sm);
    colours(r);
    build_floor(r);
    build_road(sm, d0, cv_zone_of(r->s, NULL));
    build_gate(r, sm, d0);
    build_craft(r, sm, d0);
    nv_world = nv;
    build_sky(timed ? r->time_left * (1.0f / CV_SUN_FULL_S) : 0.8f);

    shz_xmtrx_load_4x4(&f.mtx);
    ksma_pvr_project(vb.scr, vb.src, nv_world);
    if (nbeam) ksma_pvr_project(bb.scr, bb.src, nbeam * 4u);
    for (i = nv_world; i < nv; i++) vb.scr[i] = vb.src[i];   /* the sky is in screen space already */
    cv_stats.polys = npoly; cv_stats.verts = nv; cv_stats.full = nfull;
}

uint32_t cv_world_bg(void) { return f.haze; }

void cv_world_sync(void) {
    PVR_SET(PVR_FOG_TABLE_COLOR, 0xff000000u | f.haze);   /* the haze's colour this frame; the PVR is idle */
}

/* the polygons of one pass, each as one strip, through the store queues */
static void send_pass(const pvr_poly_hdr_t *hdr, unsigned pass) {
    uint32_t sq;
    unsigned i, k;

    for (i = 0; i < npoly && poly[i].pass != pass; i++) {}
    if (i == npoly) return;
    pvr_prim((void *)hdr, sizeof *hdr);
    sq = sh4der_sqsend_begin();
    for (; i < npoly; i++) {
        const poly_t *p = &poly[i];
        const sh4der_sqsend_rec_t *q = &vb.scr[p->off];
        float a = 0.0f;

        if (p->pass != pass) continue;
        for (k = 0; k < p->n; k++) {
            const sh4der_sqsend_rec_t *s = &q[k], *e = &q[(k + 1u) % p->n];

            a += s->x * e->y - e->x * s->y;
        }
        if (sh4der_abs_(a) < SH4DER_GUARD_MIN_AREA2_PX) continue;
        sq = sh4der_sqsend_model(sq, q, strip[p->n], p->n);
    }
    sh4der_sqsend_end(sq);
}

void cv_world_draw_op(void) {
    /* the sky, back to front, writing no depth: everything after it is in front */
    send_pass(&hdr_sky, P_SKY);
    send_pass(&hdr_sky, P_RING_BACK);
    if (norb[0]) { pvr_prim(&hdr_sky, sizeof hdr_sky); pvr_prim(orb[0], norb[0] * sizeof orb[0][0]); }
    if (norb[1]) { pvr_prim(&hdr_sky, sizeof hdr_sky); pvr_prim(orb[1], norb[1] * sizeof orb[1][0]); }
    send_pass(&hdr_sky, P_RING_FRONT);
    if (nsun) { pvr_prim(&hdr_sky, sizeof hdr_sky); pvr_prim(sun, nsun * sizeof sun[0]); }
    send_pass(&hdr_sky, P_MESA);
    send_pass(&hdr_floor[floor_planet], P_FLOOR);
    send_pass(&hdr_op, P_ROAD);
    send_pass(&hdr_op, P_SOLID);
    send_pass(&hdr_op, P_GLOW);
}

void cv_world_draw_tr(void) {
    uint32_t sq;
    unsigned i;

    send_pass(&hdr_blend, P_SHADOW);
    if (!nbeam) return;
    pvr_prim(&hdr_beam, sizeof hdr_beam);
    sq = sh4der_sqsend_begin();
    for (i = 0; i < nbeam; i++) {
        const sh4der_sqsend_rec_t *v = &bb.scr[i * 4u];

        if (!sh4der_tri_area_px_ok(v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y, SH4DER_GUARD_MIN_AREA2_PX) ||
            !sh4der_tri_area_px_ok(v[1].x, v[1].y, v[2].x, v[2].y, v[3].x, v[3].y, SH4DER_GUARD_MIN_AREA2_PX)) continue;
        sq = sh4der_sqsend_model(sq, v, order4, 4u);
    }
    sh4der_sqsend_end(sq);
}

void cv_world_fini(void) {
    unsigned i;

    for (i = 0; i < CV_PLANETS; i++) { if (tex[i]) pvr_mem_free(tex[i]); tex[i] = NULL; }
    if (tex_beam) pvr_mem_free(tex_beam);
    tex_beam = NULL;
}

int cv_world_init(void) {
    static float fog[SH4DER_FOGCURVE_TABLE];
    sh4der_fogcurve_t curve;
    pvr_poly_cxt_t cxt;
    unsigned n, i;
    int ok = 1;

    for (n = 1; n <= CV_POLY_N_MAX; n++) {  /* a convex polygon's corners as one strip: 0, 1, n-1, 2, n-2 .. */
        unsigned lo = 1u, hi = n - 1u;

        strip[n][0] = 0u;
        for (i = 1; i < n; i++) strip[n][i] = (uint16_t)((i & 1u) ? lo++ : hi--);
    }
    sh4der_mipmask_curve_table(beam_tab, SH4DER_MIPMASK_CURVE_TEX, SH4DER_MIPMASK_SLAT, CV_SPREAD, SH4DER_MIPMASK_STEPS);
    tex_beam = pvr_mem_malloc(sizeof beam_tab);
    if (!tex_beam) return 0;
    pvr_txr_load(beam_tab, tex_beam, sizeof beam_tab);
    for (i = 0; i < CV_PLANETS; i++) {      /* every planet's ground, made one after the other in the one RAM buffer */
        tex[i] = pvr_mem_malloc(sh4der_mipmask_bytes(CV_TEX));
        if (!tex[i]) { cv_world_fini(); return 0; }
        cv_planet_paint(pic, i);
        pvr_txr_load(pic, tex[i], sh4der_mipmask_bytes(CV_TEX));
    }

    sh4der_fogcurve_init(&curve, SH4DER_FOGCURVE_SMOOTH);
    curve.near = CV_FOG_NEAR_M;
    curve.thick = CV_FOG_FULL_M;
    curve.peak = 1.0f;
    sh4der_fogcurve_table(&curve, CV_FOG_FAR_M, fog);
    sh4der_fogcurve_load(fog, CV_FOG_FAR_M, cv_planet[0].haze);   /* no render runs yet */

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the sky: no depth test, no depth write */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_sky, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* the world's flat colours, hazed by the fog table */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.fog_type = PVR_FOG_TABLE;
    pvr_poly_compile(&hdr_op, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_blend, &cxt);
    for (i = 0; i < CV_PLANETS; i++) {      /* a planet's ground: its mipmapped texture, bilinear, hazed */
        pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, (int)CV_TEX, (int)CV_TEX, tex[i], PVR_FILTER_BILINEAR);
        cxt.txr.mipmap = PVR_MIPMAP_ENABLE;
        cxt.txr.mipmap_bias = SH4DER_MIPMASK_BIAS_ONE;
        cxt.txr.env = PVR_TXRENV_MODULATE;
        cxt.gen.culling = PVR_CULLING_NONE;
        cxt.gen.fog_type = PVR_FOG_TABLE;
        pvr_poly_compile(&hdr_floor[i], &cxt);
        ok &= sh4der_poly_hdr_ok((const uint32_t *)&hdr_floor[i]);
    }
    sh4der_mipmask_curve_hdr(&hdr_beam, tex_beam, SH4DER_MIPMASK_CURVE_TEX, PVR_FILTER_BILINEAR);
    if (!ok || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_sky) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_op) ||
        !sh4der_poly_hdr_ok((const uint32_t *)&hdr_blend) || !sh4der_poly_hdr_ok((const uint32_t *)&hdr_beam)) {
        cv_world_fini();
        return 0;
    }
    return 1;
}
