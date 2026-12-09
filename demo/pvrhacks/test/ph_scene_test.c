/* SH4DER-PVR demo: the PVR hacks disc's first scene, host check

   demo/pvrhacks/test/ph_scene_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM

   Runs demo/pvrhacks/ph_scene.h on SH4ZAM's software back end, a frame every 1/30 s over two loops:
     - nothing is refused for want of room, and every vertex is in front of the eye (the projector needs a positive depth);
     - the hen's feet and toe bones stay above the ground, and no corner of her jumps between frames (no pop at the loop's end);
     - through the opaque list's depth test in plain code (include/sh4der_xray.h) at 320 x 240: with the hen in the open no bone and no
       ghost pixel shows; behind the fence both show and the hen shows in the gaps; the model sent first shows bones in the
       open too; the roles turned round show a skeleton in the open and no hen there;
     - the polygons sent as strips (the order pvrhacks.c sends) cover what the fans cover.
   -ppm <dir> writes the look at a few times as 640 x 480 pictures (<dir>/ph_<variant>_<t>.ppm): the host preview.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              -Idemo/pvrhacks demo/pvrhacks/test/ph_scene_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ksma_pvr.h>
#include "../ph_scene.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define MW 320u
#define MH 240u
static uint16_t ids[640u * 480u], ids2[MW * MH];
static float zs[640u * 480u];

static void project(void) {
    shz_xmtrx_load_4x4(&ph_f.mtx);
    ksma_pvr_project(ph_v.scr, ph_v.src, ph_nv);
}

static void frame(float t) {
    ph_build(t);
    project();
}

/* the depth of every vertex in front of the eye, and the lowest point of the feet and toe bones */
static void scan(float t, float *min_depth, float *min_foot) {
    unsigned i, b;
    float c[8][3];

    frame(t);
    *min_depth = 1e9f;
    for (i = 0; i < ph_nv; i++) {
        const float d[3] = { ph_v.src[i].x - ph_f.eye[0], ph_v.src[i].y - ph_f.eye[1], ph_v.src[i].z - ph_f.eye[2] };
        const float depth = sh4der_dot3_(d, ph_f.cam.f);

        if (depth < *min_depth) *min_depth = depth;
    }
    *min_foot = 1e9f;
    for (b = 0; b < PH_BONES; b++) {
        ph_bone_corners(b, c);
        for (i = 0; i < 8u; i++) if (c[i][1] < *min_foot) *min_foot = c[i][1];
    }
    for (b = PH_H_FOOT_L; b <= PH_H_FOOT_R; b++) {
        sh4der_boxfig_corners(&ph_hen_rig[b], &ph_hw[b], c);
        for (i = 0; i < 8u; i++) if (c[i][1] < *min_foot) *min_foot = c[i][1];
    }
}

static void motion(void) {
    float t, worst_depth = 1e9f, worst_foot = 1e9f, prev[PH_H_N][8][3], jump = 0.0f;
    unsigned full = 0, most_v = 0, most_p = 0, p, k;
    int have = 0;

    for (t = 0.0f; t < 2.0f * PH_LOOP_S; t += 1.0f / 30.0f) {
        float d, f, c[8][3];

        scan(t, &d, &f);
        full += ph_full;
        if (ph_nv > most_v) most_v = ph_nv;
        if (ph_npoly > most_p) most_p = ph_npoly;
        if (d < worst_depth) worst_depth = d;
        if (f < worst_foot) worst_foot = f;
        for (p = 0; p < PH_H_N; p++) {
            sh4der_boxfig_corners(&ph_hen_rig[p], &ph_hw[p], c);
            for (k = 0; k < 8u; k++) {
                if (have) {
                    const float dx = c[k][0] - prev[p][k][0], dy = c[k][1] - prev[p][k][1], dz = c[k][2] - prev[p][k][2];
                    const float m = sh4der_sqrt_(dx * dx + dy * dy + dz * dz);

                    if (m > jump) jump = m;
                }
                prev[p][k][0] = c[k][0]; prev[p][k][1] = c[k][1]; prev[p][k][2] = c[k][2];
            }
        }
        have = 1;
    }
    printf("ph_scene: most %u vertices, %u polygons; nearest vertex %.2f m; lowest foot or toe %.4f m; largest corner step %.3f m\n",
           most_v, most_p, (double)worst_depth, (double)worst_foot, (double)jump);
    CHECK(full == 0u);
    CHECK(worst_depth >= PH_NEAR_M);
    CHECK(worst_foot > 0.0f);
    CHECK(jump < 0.08f);                     /* at 30 frames a second: the comb in a peck is the fastest part */
}

static void model_at(float t, int var, unsigned taken[PH_P_N]) {
    sh4der_xray_buf_t b;

    frame(t);
    sh4der_xray_buf_init(&b, ids, zs, MW, MH, 2.0f, 0.75f);
    ph_model(&b, var, PH_L_BOTH, ph_id565, taken);
}

static unsigned count(uint16_t id) {
    unsigned i, n = 0;

    for (i = 0; i < MW * MH; i++) n += ids[i] == id;
    return n;
}

static void xray(void) {
    unsigned tk[PH_P_N], open_t, i;
    float x, yaw, s, ph;
    float behind = -1.0f, open = -1.0f;

    /* a time with her wholly behind the fence and one wholly in the open */
    for (open_t = 0; open_t < 600u; open_t++) {
        const float t = (float)open_t * (PH_LOOP_S / 600.0f);

        ph_hen_track(t, &x, &yaw, &s, &ph);
        if (behind < 0.0f && x > 1.0f && x < 1.6f && s > 0.9f) behind = t;
        if (open < 0.0f && t > 18.5f && x < -0.8f) open = t;
    }
    CHECK(behind >= 0.0f && open >= 0.0f);

    model_at(open, PH_V_RIGHT, tk);
    CHECK(count(ph_id565[PH_P_BONES]) == 0u && count(ph_id565[PH_P_GHOST]) == 0u);
    CHECK(count(ph_id565[PH_P_HEN]) > 500u);
    model_at(behind, PH_V_RIGHT, tk);
    printf("ph_scene: behind the fence at %.2f s: bones %u, ghost %u, hen %u pixels of %u x %u\n", (double)behind,
           count(ph_id565[PH_P_BONES]), count(ph_id565[PH_P_GHOST]), count(ph_id565[PH_P_HEN]), MW, MH);
    CHECK(count(ph_id565[PH_P_BONES]) > 100u && count(ph_id565[PH_P_GHOST]) > 100u);
    CHECK(count(ph_id565[PH_P_HEN]) > 50u);          /* in the gaps between the planks */
    model_at(open, PH_V_WRONG, tk);
    CHECK(count(ph_id565[PH_P_BONES]) > 100u);        /* the model first: X-rayed in the open */
    model_at(open, PH_V_LIFE, tk);
    printf("ph_scene: roles turned, in the open: bones %u, hen %u\n", count(ph_id565[PH_P_BONES]), count(ph_id565[PH_P_HEN]));
    CHECK(count(ph_id565[PH_P_BONES]) > 100u && count(ph_id565[PH_P_HEN]) == 0u);

    /* the strips pvrhacks.c sends cover what the fans cover */
    model_at(behind, PH_V_RIGHT, tk);
    {
        sh4der_xray_buf_t b;
        unsigned d, e, s2, k;

        sh4der_xray_buf_init(&b, ids2, zs, MW, MH, 2.0f, 0.75f);
        sh4der_xray_clear(&b, PH_BG_Z, ph_id565[PH_P_SKY]);
        for (s2 = 0; s2 < PH_P_N; s2++) {
            const ph_step_t st = ph_order[PH_V_RIGHT][s2];

            for (i = 0; i < ph_npoly; i++)
                if (ph_poly[i].pass == st.pass) {
                    float strip[PH_POLY_N_MAX][3];

                    for (k = 0; k < ph_poly[i].n; k++) {
                        const ksma_sqsend_rec_t *v = &ph_v.scr[ph_poly[i].off + ph_strip[ph_poly[i].n][k]];

                        strip[k][0] = v->x; strip[k][1] = v->y; strip[k][2] = v->z;
                    }
                    sh4der_xray_strip(&b, &strip[0][0], 3, ph_poly[i].n, st.kind == SH4DER_XRAY_HIDDEN ? SH4DER_XRAY_CMP_LESS : SH4DER_XRAY_CMP_GREATER,
                                      st.kind == SH4DER_XRAY_SOLID, ph_id565[st.pass]);
                }
        }
        sh4der_xray_diff(ids, ids2, MW, MH, &d, &e);
        printf("ph_scene: strips against fans: %u differ, %u on an edge\n", d, e);
        CHECK(d == 0u);
    }
}

/* the look, as the console draws it, from the model with one ID a polygon */
static void ppm(const char *dir, int var, float t) {
    sh4der_xray_buf_t b;
    static uint16_t pid[PH_P_N];
    char path[512];
    FILE *f;
    unsigned s, i, y, x;

    frame(t);
    sh4der_xray_buf_init(&b, ids, zs, 640u, 480u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, PH_BG_Z, 0u);
    for (s = 0; s < PH_P_N; s++) {
        const ph_step_t st = ph_order[var][s];

        if (st.kind == 0xff) continue;
        for (i = 0; i < ph_npoly; i++)
            if (ph_poly[i].pass == st.pass)
                (void)ph_model_poly(&b, i, st.kind == SH4DER_XRAY_HIDDEN ? SH4DER_XRAY_CMP_LESS : SH4DER_XRAY_CMP_GREATER,
                                    st.kind == SH4DER_XRAY_SOLID, (uint16_t)(i + 1u));
    }
    (void)pid;
    snprintf(path, sizeof path, "%s/ph_%s_%04.1f.ppm", dir, var == PH_V_RIGHT ? "right" : var == PH_V_WRONG ? "first" : var == PH_V_LIFE ? "life" : "sorted", (double)t);
    for (i = 0; path[i]; i++) if (path[i] == ' ') path[i] = '_';
    f = fopen(path, "rb");
    if (f) { fclose(f); fprintf(stderr, "ph_scene: %s is there already, not overwritten\n", path); return; }
    f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ph_scene: cannot write %s\n", path); fails++; return; }
    fprintf(f, "P6\n640 480\n255\n");
    for (y = 0; y < 480u; y++)
        for (x = 0; x < 640u; x++) {
            const uint16_t id = ids[y * 640u + x];
            const uint32_t c = id ? ph_v.scr[ph_poly[id - 1u].off].argb : 0u;
            const unsigned char px[3] = { (unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c };

            fwrite(px, 1, 3, f);
        }
    fclose(f);
    printf("ph_scene: wrote %s\n", path);
}

int main(int argc, char **argv) {
    if (!ph_init()) { fprintf(stderr, "FAIL: the rig\n"); return 1; }
    motion();
    xray();
    if (argc == 3 && !strcmp(argv[1], "-ppm")) {
        static const float times[] = { 2.5f, 4.4f, 5.6f, 9.4f, 12.0f, 19.4f };
        unsigned i;

        for (i = 0; i < sizeof times / sizeof times[0]; i++) ppm(argv[2], PH_V_RIGHT, times[i]);
        ppm(argv[2], PH_V_WRONG, 19.4f);
        ppm(argv[2], PH_V_LIFE, 4.4f);
        ppm(argv[2], PH_V_LIFE, 19.4f);
    }
    if (fails) { fprintf(stderr, "ph_scene_test: %d failed\n", fails); return 1; }
    printf("ph_scene_test: ok\n");
    return 0;
}
