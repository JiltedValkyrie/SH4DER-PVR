/* Host check, before any 16-bit UV sender: what the PVR's 16-bit UVs would do to the closed square's ground.
   With UV_16b (ISP/TSP word bit 22) a vertex carries one word for its u and v: the PVR takes u = word & 0xffff0000 and
   v = word << 16, each the upper half of an IEEE single (sign, exponent, 7 mantissa bits), so a value keeps 8 significant
   bits (skmp's polly2-rtl model, rtl/v1/tsp/p2_tsp_pfetch.sv lines 163-164 and docs/spec/tsp.md line 164, commit 53a62f59;
   a model of the chip read for reference, not a console result). The error grows with |u|: at most 2^-9 |u| rounded,
   2^-8 |u| with the low half cut off.

   The views are psm_gsize_test's: the closed square with PSM_WORLD_BOUND, route A, the boot pose at the boot pitch, the full
   lattice (size 0: 4,612 triangles) and the coarsest (size 3: 424), then 240 poses of a walk over the square at the boot
   pitch. The strips are the ones psm_send_ground sends (the same cells, checked by the vertex count). For each vertex, the
   error of the rounded value (and of the cut-off one) in texels, and how far that moves the picture on the screen (pixels,
   640 x 480, through the frame's camera; vertices less than 0.5 m in front of the eye left out of the pixel figures):
     the screen ground: u = x / 3 m, v = z / 3 m (PSM_TOWN_GROUND_UV) on the 64 x 64 paving, point sampled, wrapping, so a
       whole number of repeats can come off:
         raw: the value as it is;
         frame: one base a frame, the lattice centre's (gc) repeat, the same for every strip: no cut, the packed value of a
           vertex fixed while the lattice stands;
         B spokes: a base a strip and a block of B spokes, from a lattice point fixed in the world (the strip's inner ring at
           the block's first spoke), the strip cut at each block's edge (2 vertices a cut, counted);
     route A's layer: the map coordinates (0 .. 1, clamped, so nothing can come off), as map texels at the map's 256 and at
       512, and on the screen (the map's world footprint from its matrix).
   The picture under a fixed ground point jumps when the lattice moves (the eye crosses a 0.25 m snap and every vertex moves
   to a new point): by at most twice the worst error. Plain C; it prints, and checks only that the strips are
   psm_send_ground's and that there was something to measure.

   Why it was asked: a ground sender with the two UVs in one word would read 20 bytes a vertex (x, y, iw, argb and
   the packed UVs) against the 32-byte record's, so a cold send might be cheaper. That gain is an ESTIMATE: no such sender
   was written and nothing was timed. What this test found (2026-11-28, host, DERIVED): route A's layer must stay at 32-bit
   UVs (map 256: worst half a texel, 17 to 32 pixels near the eye); the screen ground needs one base a frame (worst about
   3 pixels, a jump at every 0.25 m lattice move, a likely crawl while walking: ESTIMATE, not seen on a console) or a base
   a block of spokes (+11 to +23 % vertices). The kernel and its spike are on hold: the owner stopped store-queue speed work
   after the console check unless something is badly broken. */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../psm_scene.h"
#include "../psm_sky.h"

static unsigned sink_v;
#define PSM_SINK_HDR(kind) ((void)(kind))
#define PSM_SINK_VTX(eol, X, Y, Z, U, V, ARGB, OARGB) (sink_v++)
#include "../psm_send.h"
#define VC_PART 9
#include "../psm_viewcost.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static psm_scene_t scene;
static psm_frame_t frame;

static float uv16_round(float x) {                     /* the nearest value the PVR can hold: what a sender should pack */
    uint32_t b;
    memcpy(&b, &x, 4);
    b = (b + 0x8000u) & 0xffff0000u;
    memcpy(&x, &b, 4);
    return x;
}
static float uv16_cut(float x) {                       /* the low half dropped: a packer that only shifts */
    uint32_t b;
    memcpy(&b, &x, 4);
    b &= 0xffff0000u;
    memcpy(&x, &b, 4);
    return x;
}

typedef struct {
    double max_abs, max_round, max_cut, sum_round, max_px, sum_px;
    unsigned n, over8, over4, npx, px_half, px_one, cuts;
} st_t;

/* one vertex: its two values (base already off), their texels a unit, and the picture's move on screen (px < 0: none) */
static void st_add(st_t *s, float a, float b, float texels, double px) {
    const float v[2] = { a, b };
    unsigned i;

    for (i = 0; i < 2u; i++) {
        const double er = fabs((double)v[i] - (double)uv16_round(v[i])) * texels, ec = fabs((double)v[i] - (double)uv16_cut(v[i])) * texels;

        if (fabs(v[i]) > s->max_abs) s->max_abs = fabs(v[i]);
        if (er > s->max_round) s->max_round = er;
        if (ec > s->max_cut) s->max_cut = ec;
        s->sum_round += er;
        s->over8 += er > 0.125;
        s->over4 += er > 0.25;
        s->n++;
    }
    if (px >= 0.0) {
        if (px > s->max_px) s->max_px = px;
        s->sum_px += px;
        s->px_half += px > 0.5;
        s->px_one += px > 1.0;
        s->npx++;
    }
}

#define NB 5u
static const int blocks[NB] = { 0, -1, 16, 8, 4 };   /* 0 raw, -1 the frame's base, else spokes a block */

typedef struct { st_t g[NB], map256, map512; unsigned verts, tris; } res_t;

static void run(psm_frame_t *f, const psm_state_t *st) {
    psm_frame_setup(f, &scene, st);
    psm_place_geo(f, &scene);
    psm_frame_unshadowed(f, &scene); psm_frame_a_casters(f, &scene); psm_frame_a_ground(f);
    psm_colour(f, &scene);
}

static int floordiv_(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

/* p on the 640 x 480 screen through the frame's camera; 0 when it is less than 0.5 m in front */
static int project_(const psm_frame_t *f, const float p[3], double out[2]) {
    const float *e = f->cam.eye, *fw = f->cam.fwd, *up = f->cam.up;
    const double right[3] = { fw[1] * up[2] - fw[2] * up[1], fw[2] * up[0] - fw[0] * up[2], fw[0] * up[1] - fw[1] * up[0] };
    const double d[3] = { p[0] - e[0], p[1] - e[1], p[2] - e[2] };
    const double x = d[0] * right[0] + d[1] * right[1] + d[2] * right[2], y = d[0] * up[0] + d[1] * up[1] + d[2] * up[2];
    const double z = d[0] * fw[0] + d[1] * fw[1] + d[2] * fw[2];

    if (z < 0.5) return 0;
    out[0] = 320.0 * (1.0 + x / (z * PSM_TAN_HALF * PSM_ASPECT));
    out[1] = 240.0 * (1.0 - y / (z * PSM_TAN_HALF));
    return 1;
}

/* the screen move of the picture at ground point p when it is read dx, dz metres off (-1: not in front) */
static double px_move_(const psm_frame_t *f, const float p[3], double dx, double dz) {
    const float q[3] = { (float)(p[0] + dx), p[1], (float)(p[2] + dz) };
    double a[2], b[2];

    if (!project_(f, p, a) || !project_(f, q, b)) return -1.0;
    return sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]));
}

static void map_uv_(const psm_xf_t *xf, const float p[3], double uv[2]) {
    float h[4];
    double iw;

    psm_xf_apply(xf, p, h);
    iw = 1.0 / (double)h[3];
    uv[0] = 0.5 * h[0] * iw + 0.5; uv[1] = 0.5 * h[1] * iw + 0.5;
}

/* the ground metres a map coordinate error (eu, ev) stands for at p: the map's Jacobian by 1 cm steps, inverted */
static int map_dworld_(const psm_xf_t *xf, const float p[3], double eu, double ev, double *dx, double *dz) {
    const float px[3] = { p[0] + 0.01f, p[1], p[2] }, pz[3] = { p[0], p[1], p[2] + 0.01f };
    double a[2], bx[2], bz[2], j00, j01, j10, j11, det;

    map_uv_(xf, p, a); map_uv_(xf, px, bx); map_uv_(xf, pz, bz);
    j00 = (bx[0] - a[0]) / 0.01; j10 = (bx[1] - a[1]) / 0.01;     /* d(u, v) / dx */
    j01 = (bz[0] - a[0]) / 0.01; j11 = (bz[1] - a[1]) / 0.01;     /* d(u, v) / dz */
    det = j00 * j11 - j01 * j10;
    if (fabs(det) < 1e-12) return 0;
    *dx = ( j11 * eu - j01 * ev) / det;
    *dz = (-j10 * eu + j00 * ev) / det;
    return 1;
}

/* the strips of psm_send_ground (ground or layer), every vertex measured */
static unsigned measure(const psm_frame_t *f, res_t *o, int layer) {
    const float gu = scene.ground_uv, m_rep = 1.0f / scene.ground_uv;
    const float fu = roundf(f->gc[0] * gu), fv = roundf(f->gc[1] * gu);
    psm_xf_t xf;
    psm_sink_t k;
    unsigned r, c, b, n = 0;

    psm_sink_reset(&k, 0, 0, 0u, NULL);
    if (layer) psm_xf_load(&xf, f->map.m);
    for (r = 0; r + 1u < f->grows; r++) {
        c = 0;
        while (c + 1u < f->gcols) {
            unsigned end, j;

            if (!psm_send_cell_(&k, f, r, c, layer)) { c++; continue; }
            end = c + 1u;
            while (end + 1u < f->gcols && psm_send_cell_(&k, f, r, end, layer)) end++;
            for (j = c; j <= end; j++) {
                const unsigned v2[2] = { (r + 1u) * f->gcols + j, r * f->gcols + j };
                unsigned q;

                for (q = 0; q < 2u; q++) {
                    const unsigned i = v2[q];
                    const float *p = f->gpos[i];

                    n++;
                    if (layer) {
                        const float u = f->guv[i][0], v = f->guv[i][1];
                        const double eu = (double)uv16_round(u) - u, ev = (double)uv16_round(v) - v;
                        double dx, dz, px = -1.0;

                        if (map_dworld_(&xf, p, eu, ev, &dx, &dz)) px = px_move_(f, p, dx, dz);
                        st_add(&o->map256, u, v, 256.0f, px);
                        st_add(&o->map512, u, v, 512.0f, px < 0.0 ? -1.0 : 2.0 * px);   /* the same coordinates, half the texel */
                        continue;
                    }
                    for (b = 0; b < NB; b++) {
                        float bu = 0.0f, bv = 0.0f, u, v;

                        if (blocks[b] < 0) { bu = fu; bv = fv; }
                        else if (blocks[b] > 0) {            /* the base: the strip's inner ring at the block's first spoke */
                            const int kk = f->gpos_k0 + (int)j, ka = floordiv_(kk, blocks[b]) * blocks[b];
                            const float rr = scene.row_r[f->gring[r]];
                            float sn, cs;

                            sh4der_sincos_((float)ka * f->g_step, &sn, &cs);
                            bu = roundf((f->gc[0] + rr * sn) * gu);
                            bv = roundf((f->gc[1] - rr * cs) * gu);
                            if (q == 0u && j > c && j < end && kk % blocks[b] == 0) o->g[b].cuts++;
                        }
                        u = p[0] * gu - bu; v = p[2] * gu - bv;
                        st_add(&o->g[b], u, v, 64.0f,
                               px_move_(f, p, ((double)uv16_round(u) - u) * m_rep, ((double)uv16_round(v) - v) * m_rep));
                    }
                }
            }
            c = end;
        }
    }
    return n;
}

static void print_st(const char *name, const st_t *s, int cuts) {
    printf("    %-14s |u|,|v| <= %6.3f  texels worst %.3f (cut off %.3f) mean %.4f, >1/8 %5.1f %%, >1/4 %5.1f %%;"
           "  pixels worst %.2f mean %.3f, >0.5 %5.2f %%, >1 %5.2f %%",
           name, s->max_abs, s->max_round, s->max_cut, s->n ? s->sum_round / s->n : 0.0,
           s->n ? 100.0 * s->over8 / s->n : 0.0, s->n ? 100.0 * s->over4 / s->n : 0.0,
           s->max_px, s->npx ? s->sum_px / s->npx : 0.0, s->npx ? 100.0 * s->px_half / s->npx : 0.0, s->npx ? 100.0 * s->px_one / s->npx : 0.0);
    if (cuts) printf(";  cuts %u (+%u vertices)", s->cuts, 2u * s->cuts);
    printf("\n");
}

static void print_res(const char *what, const res_t *o) {
    unsigned b;

    printf("  %s: %u ground vertices, %u triangles\n", what, o->verts, o->tris);
    printf("   screen ground (64 texels a repeat of 3 m), rounded:\n");
    for (b = 0; b < NB; b++) {
        char name[24];

        if (blocks[b] > 0) snprintf(name, sizeof name, "base %2d spokes", blocks[b]);
        else snprintf(name, sizeof name, blocks[b] ? "frame base" : "raw");
        print_st(name, &o->g[b], blocks[b] > 0);
    }
    printf("   route A layer (map coordinates 0 .. 1, clamped), rounded:\n");
    print_st("map 256", &o->map256, 0);
    print_st("map 512", &o->map512, 0);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    psm_state_t st;
    unsigned g;

    psm_scene_init_town(&scene);
    for (g = 0; g < 4u; g += 3u) {
        static res_t boot, walk;
        const unsigned opt = VC_G(g);
        unsigned poses = 0, mism = 0;
        float x, z;
        int yi;

        memset(&boot, 0, sizeof boot); memset(&walk, 0, sizeof walk);
        memset(&frame, 0, sizeof frame);
        frame.world_opt = PSM_WORLD_BOUND; frame.place_opt = 7u | PSM_PLACE_GROUND; frame.keep_opt = PSM_KEEP_SUN;
        frame.colour_opt = PSM_COLOUR_TABLE | PSM_COLOUR_SEEN;
        frame.g_rk = vc_ground_rk(opt); frame.g_ck = vc_ground_ck(opt);
        {                                                             /* the boot view, as the view cost test sees it */
            psm_sink_t k;

            psm_state_town(&st);
            st.route = PSM_ROUTE_A; st.pitch = VC_PITCH_BOOT;
            psm_town_update(&scene, &st, VC_DT);
            run(&frame, &st);
            psm_sink_reset(&k, 1, 0, 0u, NULL);
            sink_v = 0;
            psm_send_ground(&k, &frame, &scene, 0);
            boot.tris = k.kt[frame.dist > 0.0f ? PSM_HK_GROUND_FOG : PSM_HK_GROUND];
            boot.verts = measure(&frame, &boot, 0);
            mism += boot.verts != sink_v;
            if (frame.built) measure(&frame, &boot, 1);
        }
        for (x = scene.x0; x <= scene.x1 + 0.01f; x += 5.3f)
            for (z = scene.z0; z <= scene.z1 + 0.01f; z += 5.9f)
                for (yi = 0; yi < 12; yi++) {
                    psm_sink_t k;
                    unsigned n;

                    psm_state_town(&st);
                    st.x = x; st.z = z; st.pitch = VC_PITCH_BOOT; st.yaw = 0.5236f * (float)yi;
                    st.route = PSM_ROUTE_A;
                    psm_town_update(&scene, &st, VC_DT);
                    run(&frame, &st);
                    psm_sink_reset(&k, 1, 0, 0u, NULL);
                    sink_v = 0;
                    psm_send_ground(&k, &frame, &scene, 0);
                    n = measure(&frame, &walk, 0);
                    mism += n != sink_v;
                    walk.verts += n;
                    walk.tris += k.kt[frame.dist > 0.0f ? PSM_HK_GROUND_FOG : PSM_HK_GROUND];
                    if (frame.built) measure(&frame, &walk, 1);
                    poses++;
                }
        printf("psm_uv16_test: size %u (rings x %.1f, spokes x %u)\n", g, (double)frame.g_rk, frame.g_ck);
        print_res("boot view", &boot);
        print_res("the walk, every pose", &walk);
        printf("  %u poses; strips that differ from psm_send_ground: %u\n", poses, mism);
        CHECK(mism == 0u);
        CHECK(boot.verts > 100u && boot.map256.n > 100u && poses > 100u);
    }
    printf(fails ? "psm_uv16_test: %d FAILED\n" : "psm_uv16_test: ok\n", fails);
    return fails != 0;
}
