/* SH4DER-PVR demo: the PVR hacks disc's second scene, host check

   demo/pvrhacks/test/ph_craft_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_craft.h on SH4ZAM's software back end, a frame every 1/30 s over one loop:
     - the dart is closed (each edge between exactly two triangles) and every face points out;
     - both key tables' rows fit the 64 x 64 render target, and nothing is refused for want of room;
     - every craft is in front of the eye and on the screen, and no centre jumps between frames;
     - the route (the model of the render target, the 6-bit read-back, the tables) lands every vertex within a few pixels of
       the true projection (a share of its size: one depth for the whole craft), and draws as many front faces as the true
       shape has, give or take the faces seen edge-on;
     - the dials run: 8 keys, kept weights, dropped bits, shifted vertices.
   -ppm <dir> writes the look at a few times as 640 x 480 pictures (<dir>/phc_<t>.ppm, the reference lines on in the
   _ref pictures): the host preview.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_craft_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ksma_pvr.h>
#include "sh4der_xray.h"
#include "../ph_craft.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint16_t rb[PHC_TW * PHC_TW];
static const phc_dial_t plain = { PHC_K16, 5u, 0u, 0u };

static void frame(float t, const phc_dial_t *d) {
    phc_build(t, d, 0.5f, 0.5f);
    phc_model_target(d, rb, 0.5f, 0.5f);
    phc_route(d, rb);
    shz_xmtrx_load_4x4(&phc_f.mtx);
    ksma_pvr_project(phc_v.scr, phc_v.src, phc_nv);
}

static void mesh(void) {
    unsigned i, j, e, f, bad = 0;
    float vol = 0.0f;

    for (i = 0; i < PHC_NV; i++)
        for (j = i + 1u; j < PHC_NV; j++) {
            unsigned uses = 0, fwd = 0;

            for (f = 0; f < PHC_NT; f++)
                for (e = 0; e < 3u; e++) {
                    const unsigned a = phc_tri[f][e], b = phc_tri[f][(e + 1u) % 3u];

                    if ((a == i && b == j) || (a == j && b == i)) { uses++; fwd += a == i; }
                }
            if (uses && (uses != 2u || fwd != 1u)) bad++;   /* closed, and the two faces run the edge opposite ways */
        }
    CHECK(bad == 0u);
    for (f = 0; f < PHC_NT; f++) {
        const float *a = phc_dart_v[phc_tri[f][0]], *b = phc_dart_v[phc_tri[f][1]], *c = phc_dart_v[phc_tri[f][2]];
        float x[3];

        sh4der_cross_(b, c, x);
        vol += sh4der_dot3_(a, x) * (1.0f / 6.0f);
    }
    CHECK(vol > 0.0f);
    CHECK(phc_radius > 0.9f && phc_radius < 1.25f);
    CHECK(phc_target_rows(PHC_K16) <= PHC_TW && phc_target_rows(PHC_K8) <= PHC_TW);
    printf("ph_craft: dart %u vertices, %u faces, radius %.3f, volume %.4f; target rows %u (16 keys), %u (8 keys)\n",
           PHC_NV, PHC_NT, (double)phc_radius, (double)vol, phc_target_rows(PHC_K16), phc_target_rows(PHC_K8));
}

/* the true shape's front faces, for the count */
static unsigned true_front(void) {
    unsigned k, f, n = 0;

    for (k = 0; k < PHC_N; k++)
        for (f = 0; f < PHC_NT && phc_f.k[k].ok; f++) {
            const float *a = phc_true[k][phc_tri[f][0]], *b = phc_true[k][phc_tri[f][1]], *c = phc_true[k][phc_tri[f][2]];

            n += (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]) <= -SH4DER_GUARD_MIN_AREA2_PX;
        }
    return n;
}

static void motion(void) {
    float last[PHC_N][2], worst = 0.0f, err_max = 0.0f, err_sum = 0.0f, jump = 0.0f, min_px = 1e9f, max_px = 0.0f;
    unsigned f, k, n = 0, face_diff = 0, faces = 0, full = 0, off = 0, notok = 0;

    for (f = 0; f <= (unsigned)(PHC_LOOP_S * 30.0f); f++) {
        const float t = (float)f / 30.0f;
        unsigned i, drawn = 0;

        frame(t, &plain);
        full += phc_full;
        for (i = 0; i < phc_nspoly; i++) drawn += phc_spoly[i].pass == PHC_P_CRAFT;
        faces = true_front();
        face_diff += drawn > faces ? drawn - faces : faces - drawn;
        if (phc_err_max > err_max) err_max = phc_err_max;
        err_sum += phc_err_sum;
        n += phc_err_n;
        for (k = 0; k < PHC_N; k++) {
            const phc_craft_t *c = &phc_f.k[k];
            const float px = c->depth > 0.0f ? PH_FOCAL * phc_radius / c->depth : 0.0f;

            if (!c->ok) { notok++; continue; }
            if (c->X < 20.0f || c->X > 620.0f || c->Y < 20.0f || c->Y > 460.0f) off++;
            if (px < min_px) min_px = px;
            if (px > max_px) max_px = px;
            if (f) {
                const float d = sh4der_sqrt_((c->X - last[k][0]) * (c->X - last[k][0]) + (c->Y - last[k][1]) * (c->Y - last[k][1]));

                if (d > jump) jump = d;
            }
            last[k][0] = c->X; last[k][1] = c->Y;
        }
        (void)worst;
    }
    printf("ph_craft: over the loop: craft %.0f to %.0f pixels in radius; route against the true projection worst %.2f px, mean %.2f px;"
           " front faces differ by %u over %u frames; largest centre step %.2f px\n",
           (double)min_px, (double)max_px, (double)err_max, (double)(err_sum / (float)n), face_diff, (unsigned)(PHC_LOOP_S * 30.0f) + 1u, (double)jump);
    CHECK(full == 0u);
    CHECK(notok == 0u);
    CHECK(off == 0u);
    CHECK(err_max < 0.12f * max_px && err_sum / (float)n < 2.0f);   /* one depth a craft: the error grows with its size */
    CHECK(jump < 8.0f);
    CHECK(face_diff < (unsigned)(PHC_LOOP_S * 30.0f) * 3u);         /* faces seen edge-on, a few a frame */
}

static void dials(void) {
    static const phc_dial_t set[] = { { PHC_K8, 5u, 0u, 0u }, { PHC_K16, 0u, 0u, 0u }, { PHC_K16, 2u, 0u, 0u }, { PHC_K16, 5u, 3u, 0u },
                                      { PHC_K16, 5u, 0u, 1u }, { PHC_K8, 0u, 4u, 3u } };
    unsigned i, used;

    for (i = 0; i < sizeof set / sizeof set[0]; i++) {
        frame(7.3f, &set[i]);
        CHECK(phc_full == 0u);
        CHECK(phc_target_diff(rb, rb, set[i].keys, &used) == 0u && used > 0u);
        printf("ph_craft: dial keys %u bits %u drop %u shift %u: route worst %.1f px, mean %.1f px\n", set[i].keys ? 8u : 16u,
               set[i].frac_bits, set[i].drop, set[i].shift, (double)phc_err_max, (double)(phc_err_sum / (float)(phc_err_n ? phc_err_n : 1u)));
    }
}

/* ---- the preview: a z-buffered flat-colour picture through the depth-test model ---- */

static uint16_t ids[640u * 480u];
static float    zs[640u * 480u];
static uint32_t rgb[640u * 480u], pal[PHC_S_MAX + PHC_POLY_MAX + 1u];

static void fill(sh4der_xray_buf_t *b, const ksma_sqsend_rec_t *v, unsigned n, uint16_t id, int cmp, int write) {
    float q[PH_POLY_N_MAX][3];
    unsigned k;

    for (k = 0; k < n; k++) { q[k][0] = v[k].x; q[k][1] = v[k].y; q[k][2] = v[k].z; }
    for (k = 1; k + 1u < n; k++) (void)sh4der_xray_tri(b, q[0], q[k], q[k + 1u], cmp, write, id);
}

static void ppm(const char *dir, float t, int ref) {
    sh4der_xray_buf_t b;
    char path[512];
    FILE *f;
    unsigned i, p, pass;
    uint16_t id = 1u;

    frame(t, &plain);
    if (ref) phc_wire();
    sh4der_xray_buf_init(&b, ids, zs, 640u, 480u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (pass = 0; pass < PHC_P_N; pass++) {
        if (pass == PHC_P_BLOB || pass == PHC_P_WIRE) continue;
        for (i = 0; i < phc_npoly; i++)
            if (phc_poly[i].pass == pass) { pal[id] = phc_v.scr[phc_poly[i].off].argb; fill(&b, &phc_v.scr[phc_poly[i].off], phc_poly[i].n, id++, SH4DER_XRAY_CMP_GEQUAL, 1); }
        for (i = 0; i < phc_nspoly; i++)
            if (phc_spoly[i].pass == pass) { pal[id] = phc_s[phc_spoly[i].off].argb; fill(&b, &phc_s[phc_spoly[i].off], phc_spoly[i].n, id++, SH4DER_XRAY_CMP_GEQUAL, 1); }
    }
    for (p = 0; p < 640u * 480u; p++) rgb[p] = ids[p] ? pal[ids[p]] & 0xffffffu : 0u;
    for (pass = PHC_P_BLOB; pass <= PHC_P_WIRE; pass++) {   /* blended on top, each its own alpha */
        const unsigned np = pass == PHC_P_BLOB ? phc_npoly : phc_nspoly;

        for (i = 0; i < np; i++) {
            const ph_poly_t *q = pass == PHC_P_BLOB ? &phc_poly[i] : &phc_spoly[i];
            const ksma_sqsend_rec_t *v = pass == PHC_P_BLOB ? &phc_v.scr[q->off] : &phc_s[q->off];
            const float a = (float)(v[0].argb >> 24) * (1.0f / 255.0f);

            if (q->pass != pass) continue;
            memset(ids, 0, sizeof ids);
            for (p = 0; p < 640u * 480u; p++) zs[p] = 0.0f;
            fill(&b, v, q->n, 1u, SH4DER_XRAY_CMP_ALWAYS, 0);
            for (p = 0; p < 640u * 480u; p++)
                if (ids[p]) rgb[p] = ph_mix(rgb[p], v[0].argb & 0xffffffu, a);
        }
    }
    snprintf(path, sizeof path, "%s/phc_%04.1f%s.ppm", dir, (double)t, ref ? "_ref" : "");
    f = fopen(path, "rb");
    if (f) { fclose(f); fprintf(stderr, "ph_craft: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_craft: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n640 480\n255\n");
    for (p = 0; p < 640u * 480u; p++) {
        const unsigned char px[3] = { (unsigned char)(rgb[p] >> 16), (unsigned char)(rgb[p] >> 8), (unsigned char)rgb[p] };

        fwrite(px, 1, 3, f);
    }
    fclose(f);
    printf("ph_craft: wrote %s\n", path);
}

int main(int argc, char **argv) {
    if (!phc_init()) { fprintf(stderr, "FAIL: set up\n"); return 1; }
    mesh();
    motion();
    dials();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        static const float times[] = { 0.0f, 4.0f, 9.0f, 15.0f, 21.0f };
        unsigned i;

        for (i = 0; i < sizeof times / sizeof times[0]; i++) ppm(argv[2], times[i], 0);
        ppm(argv[2], 9.0f, 1);
    }
    if (fails) { fprintf(stderr, "ph_craft_test: %d failed\n", fails); return 1; }
    printf("ph_craft_test: ok\n");
    return 0;
}
