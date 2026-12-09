/* SH4DER-PVR demo: the PVR hacks disc's third scene, host check

   demo/pvrhacks/test/ph_blocks_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_blocks.h on SH4ZAM's software back end, a frame every 1/30 s over one loop:
     - every block is on the belt, its sun above its own horizon, and no block jumps between frames except where the belt
       wraps it round;
     - nothing is refused for want of room, and no face turned away from the eye is sent;
     - the model of the render target is within a code of the true half-Lambert light with the dials plain, and within
       3 codes with the lift;
     - spinning each block's light and rounding its height make the light wrong (against the truth), as the scene shows.
   -ppm <dir> writes the look at a few times as 640 x 480 pictures (<dir>/phb_<t>.ppm): the host preview, each face its
   paint times the level the target holds for it.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_blocks_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ksma_pvr.h>
#include "sh4der_xray.h"
#include "../ph_blocks.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint16_t rb[PHB_RT * PHB_RT], rb_plain[PHB_RT * PHB_RT];
static const phb_dial_t plain = { SH4DER_BUMPLIT_STRENGTH, SH4DER_BUMPLIT_LIFT, 0, 0u, 0 };

static void frame(float t, const phb_dial_t *d) {
    phb_build(t, d);
    phb_model_target(rb);
    shz_xmtrx_load_4x4(&phb_f.mtx);
    ksma_pvr_project(phb_v.scr, phb_v.src, phb_nv_world);
    phb_after_project();
}

/* the motion over one loop */
static void motion(void) {
    float last[PHB_N][3];
    int had[PHB_N] = { 0 };
    unsigned step, k, jumps = 0, below = 0, off = 0, full = 0, away = 0, faces = 0;
    const unsigned steps = (unsigned)(PHB_LOOP_S * 30.0f);

    for (step = 0; step <= steps; step++) {
        frame((float)step * (1.0f / 30.0f), &plain);
        full += phb_full;
        for (k = 0; k < PHB_N; k++) {
            const phb_block_t *b = &phb_f.b[k];

            if (!b->on) { off++; had[k] = 0; continue; }
            if (!(b->l[1] > 0.05f)) below++;
            if (had[k]) {
                const float dx = b->c[0] - last[k][0], dy = b->c[1] - last[k][1], dz = b->c[2] - last[k][2];
                const int wrap = dz < -PHB_BELT_L + 1.0f;   /* off the near end, back on at the far end */

                if (!wrap && (dx * dx + dy * dy > 0.09f || dz < -0.1f || dz > 0.1f)) jumps++;
            }
            memcpy(last[k], b->c, sizeof last[k]);
            had[k] = 1;
        }
        for (k = 0; k < phb_npoly_world; k++) {
            const ksma_sqsend_rec_t *v = &phb_v.scr[phb_poly[k].off];
            const float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y);

            if (phb_poly[k].pass != PHB_P_BLOCK) continue;
            faces++;
            if (area > 0.0f) away++;        /* the loops wind one way seen from outside: the other way is a back face */
        }
    }
    printf("ph_blocks: %u frames, %u faces sent, %u back faces, %u blocks off the belt, %u jumps\n", steps + 1u, faces, away, off, jumps);
    CHECK(full == 0u);
    CHECK(below == 0u);
    CHECK(jumps == 0u);
    CHECK(faces > 0u && away == 0u);
}

static uint32_t face_colour(const ksma_sqsend_rec_t *v, unsigned n);

/* the target's model against the truth, and the dials */
static void light(void) {
    static const struct { phb_dial_t d; unsigned most_true; int worse; const char *name; } set[] = {
        { { 0.5f, 0.0f, 0, 0u, 0 }, 1u, 0, "plain" },
        { { 0.5f, 0.2f, 0, 0u, 0 }, 3u, 0, "lift 0.2" },
        { { 0.8f, 0.0f, 0, 0u, 0 }, 2u, 0, "strength 0.8" },
        { { 0.5f, 0.0f, 1, 0u, 0 }, 63u, 1, "spin" },
        { { 0.5f, 0.0f, 0, 4u, 0 }, 63u, 1, "4 steps" },
    };
    unsigned i, step;

    for (i = 0; i < sizeof set / sizeof set[0]; i++) {
        unsigned worst_m = 0, worst_t = 0, n = 0;

        for (step = 0; step < 90u; step++) {
            unsigned wm, wt, tx;

            frame(0.37f * (float)step, &set[i].d);
            phb_compare(rb, rb, &set[i].d, &wm, &wt, &tx);
            n += tx;
            if (wm > worst_m) worst_m = wm;
            if (wt > worst_t) worst_t = wt;
        }
        printf("ph_blocks: %-12s worst against the truth %u codes over %u pixels\n", set[i].name, worst_t, n);
        CHECK(worst_m == 0u);
        CHECK(worst_t <= set[i].most_true);
        if (set[i].worse) CHECK(worst_t >= 6u);
    }
    {   /* the SH-4's true colours land on the same faces as the target's levels */
        unsigned i, worst = 0, n = 0;

        frame(6.0f, &plain);
        for (i = 0; i < phb_npoly_world; i++) {
            const ksma_sqsend_rec_t *v = &phb_v.src[phb_poly[i].off];

            if (phb_poly[i].pass == PHB_P_BLOCK) phb_v.scr[phb_poly[i].off].argb = face_colour(v, 1u);
        }
        phb_true_colours(&plain);
        for (i = 0; i < phb_npoly_world; i++) {
            const uint32_t a = phb_v.scr[phb_poly[i].off].argb, b = phb_v.src[phb_poly[i].off].argb;
            unsigned c;

            if (phb_poly[i].pass != PHB_P_BLOCK) continue;
            n++;
            for (c = 0; c < 24u; c += 8u) {
                const unsigned x = (a >> c) & 255u, y = (b >> c) & 255u, dd = x > y ? x - y : y - x;

                if (dd > worst) worst = dd;
            }
        }
        printf("ph_blocks: true colours against the target's, worst %u of 255 over %u faces\n", worst, n);
        CHECK(n > 0u && worst <= 8u);
    }
    frame(5.0f, &plain);                    /* a read-back with one pixel off by 4 codes is caught */
    memcpy(rb_plain, rb, sizeof rb);
    rb_plain[3] = (uint16_t)(rb_plain[3] ^ (4u << 5));
    {
        unsigned wm, wt, tx;

        phb_compare(rb_plain, rb, &plain, &wm, &wt, &tx);
        CHECK(wm == 4u);
    }
}

/* ---- the preview: a z-buffered flat-colour picture through the depth-test model ---- */

static uint16_t ids[640u * 480u];
static float    zs[640u * 480u];
static uint32_t rgb[640u * 480u], pal[PHB_POLY_MAX + 1u];

static void fill(sh4der_xray_buf_t *b, const ksma_sqsend_rec_t *v, unsigned n, uint16_t id, int cmp, int write) {
    float q[PH_POLY_N_MAX][3];
    unsigned k;

    for (k = 0; k < n; k++) { q[k][0] = v[k].x; q[k][1] = v[k].y; q[k][2] = v[k].z; }
    for (k = 1; k + 1u < n; k++) (void)sh4der_xray_tri(b, q[0], q[k], q[k + 1u], cmp, write, id);
}

/* a face's colour: its paint times the grey the target holds at its middle */
static uint32_t face_colour(const ksma_sqsend_rec_t *v, unsigned n) {
    float u = 0.0f, w = 0.0f;
    unsigned k, x, y, g;

    for (k = 0; k < n; k++) { u += v[k].u; w += v[k].v; }
    x = (unsigned)(u / (float)n * (float)PHB_RT);
    y = (unsigned)(w / (float)n * (float)PHB_RT);
    g = (rb[y * PHB_RT + x] >> 5) & 63u;
    return ph_shade(v[0].argb, (float)g * (1.0f / 63.0f));
}

static void ppm(const char *dir, float t) {
    sh4der_xray_buf_t b;
    char path[512];
    FILE *f;
    unsigned i, p, pass;
    uint16_t id = 1u;

    frame(t, &plain);
    sh4der_xray_buf_init(&b, ids, zs, 640u, 480u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (pass = 0; pass < PHB_P_N; pass++) {
        if (pass == PHB_P_BLOB) continue;
        for (i = 0; i < phb_npoly; i++) {
            const ksma_sqsend_rec_t *v = &phb_v.scr[phb_poly[i].off];

            if (phb_poly[i].pass != pass) continue;
            pal[id] = pass == PHB_P_BLOCK ? face_colour(v, phb_poly[i].n) : v[0].argb;
            fill(&b, v, phb_poly[i].n, id++, SH4DER_XRAY_CMP_GEQUAL, 1);
        }
    }
    for (p = 0; p < 640u * 480u; p++) rgb[p] = ids[p] ? pal[ids[p]] & 0xffffffu : 0u;
    for (i = 0; i < phb_npoly; i++) {       /* the blobs, blended where nothing stands in front */
        const ksma_sqsend_rec_t *v = &phb_v.scr[phb_poly[i].off];
        const float a = (float)(v[0].argb >> 24) * (1.0f / 255.0f);

        if (phb_poly[i].pass != PHB_P_BLOB) continue;
        memset(ids, 0, sizeof ids);         /* against the depth the opaque passes left, never written */
        fill(&b, v, phb_poly[i].n, 1u, SH4DER_XRAY_CMP_GEQUAL, 0);
        for (p = 0; p < 640u * 480u; p++)
            if (ids[p]) rgb[p] = ph_mix(rgb[p], v[0].argb & 0xffffffu, a);
    }
    snprintf(path, sizeof path, "%s/phb_%04.1f.ppm", dir, (double)t);
    f = fopen(path, "rb");
    if (f) { fclose(f); fprintf(stderr, "ph_blocks: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_blocks: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n640 480\n255\n");
    for (p = 0; p < 640u * 480u; p++) {
        const unsigned char px[3] = { (unsigned char)(rgb[p] >> 16), (unsigned char)(rgb[p] >> 8), (unsigned char)rgb[p] };

        fwrite(px, 1, 3, f);
    }
    fclose(f);
    printf("ph_blocks: wrote %s\n", path);
}

int main(int argc, char **argv) {
    if (!phb_init()) { fprintf(stderr, "FAIL: set up\n"); return 1; }
    motion();
    light();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        static const float times[] = { 0.0f, 3.3f, 7.0f, 11.5f };
        unsigned i;

        for (i = 0; i < sizeof times / sizeof times[0]; i++) ppm(argv[2], times[i]);
    }
    if (fails) { fprintf(stderr, "ph_blocks_test: %d failed\n", fails); return 1; }
    printf("ph_blocks_test: ok\n");
    return 0;
}
