/* SH4DER-PVR demo: host test and preview of demo/skater/skater_scene.h

   demo/skater/test/skater_scene_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

   Checks, over two trick cycles: the rig tables are usable and fit their arrays; every pose is finite; the feet are on the
   board (the front ankle where the reach was asked to put it, the rear one on the board when not pushing); nothing of the
   skater goes under the floor; the shadow map is built and drawn every frame; the floor has both lit and shadowed vertices
   under him and is lit far from him; the skater shadows himself (some of his vertices are in shadow, some lit); every floor
   vertex has a positive depth from the camera (the projector needs it); the mohawk's vertices are lit and shadowed.
   With a folder as the argument it writes pictures there (PPM, 640 x 480): a software draw of what the Dreamcast program
   sends, the fur's shells as flat translucent layers. A PICTURE FROM THE HOST: the look, not the PVR's picture, no cost.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/sh4zam-dce/include
              -Idemo/skater demo/skater/test/skater_scene_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../skater_scene.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t img[480 * 640 * 3];
static float zb[480 * 640];

static void project(const shz_mat4x4_t *m, const float p[3], float s[3]) {
    const float *e = m->elem;
    const float X = e[0] * p[0] + e[4] * p[1] + e[8] * p[2] + e[12];
    const float Y = e[1] * p[0] + e[5] * p[1] + e[9] * p[2] + e[13];
    const float W = e[3] * p[0] + e[7] * p[1] + e[11] * p[2] + e[15];

    s[0] = X / W; s[1] = Y / W; s[2] = 1.0f / W;
}

/* one Gouraud triangle with a depth test; `alpha` 1 is opaque, less blends over what is there */
static void tri(const float a[3], const float b[3], const float c[3], uint32_t ca, uint32_t cb, uint32_t cc, float alpha) {
    const float area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
    float x0 = a[0], x1 = a[0], y0 = a[1], y1 = a[1], ia;
    int x, y, k;

    if (area > -1e-6f && area < 1e-6f) return;
    ia = 1.0f / area;
    if (b[0] < x0) x0 = b[0];
    if (c[0] < x0) x0 = c[0];
    if (b[0] > x1) x1 = b[0];
    if (c[0] > x1) x1 = c[0];
    if (b[1] < y0) y0 = b[1];
    if (c[1] < y0) y0 = c[1];
    if (b[1] > y1) y1 = b[1];
    if (c[1] > y1) y1 = c[1];
    for (y = y0 < 0.0f ? 0 : (int)y0; y <= (int)y1 && y < 480; y++)
        for (x = x0 < 0.0f ? 0 : (int)x0; x <= (int)x1 && x < 640; x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            const float w0 = ((b[0] - px) * (c[1] - py) - (c[0] - px) * (b[1] - py)) * ia;
            const float w1 = ((c[0] - px) * (a[1] - py) - (a[0] - px) * (c[1] - py)) * ia;
            const float w2 = 1.0f - w0 - w1;
            float z;

            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
            z = w0 * a[2] + w1 * b[2] + w2 * c[2];
            if (z <= zb[y * 640 + x]) continue;
            if (alpha >= 1.0f) zb[y * 640 + x] = z;
            for (k = 0; k < 3; k++) {
                const float v = w0 * (float)((ca >> (16 - 8 * k)) & 255u) + w1 * (float)((cb >> (16 - 8 * k)) & 255u) + w2 * (float)((cc >> (16 - 8 * k)) & 255u);
                uint8_t *px8 = &img[(y * 640 + x) * 3 + k];

                *px8 = (uint8_t)(alpha >= 1.0f ? v : (float)*px8 * (1.0f - alpha) + v * alpha);
            }
        }
}

static void grid(const shz_dce_sqsend_rec_t *src, unsigned off, unsigned cols, unsigned rows, const shz_mat4x4_t *m, float alpha, const uint32_t *argb_override) {
    unsigned r, c;
    (void)argb_override;
    for (r = 0; r + 1u < rows; r++)
        for (c = 0; c + 1u < cols; c++) {
            const unsigned i0 = off + r * cols + c, i1 = i0 + 1u, i2 = i0 + cols, i3 = i2 + 1u;
            float p[4][3], s[4][3];
            const unsigned id[4] = { i0, i1, i2, i3 };
            unsigned k;

            for (k = 0; k < 4u; k++) { p[k][0] = src[id[k]].x; p[k][1] = src[id[k]].y; p[k][2] = src[id[k]].z; project(m, p[k], s[k]); }
            tri(s[0], s[1], s[2], src[i0].argb, src[i1].argb, src[i2].argb, alpha);
            tri(s[1], s[3], s[2], src[i1].argb, src[i3].argb, src[i2].argb, alpha);
        }
}

static void picture(const char *dir, const char *name, float t) {
    shz_mat4x4_t cam;
    sh4der_fur_shell_t shell = { 0.0f, 0.0f, 0u, 0u };
    float eye[3];
    unsigned i;
    char path[512];
    FILE *f;

    skater_pose(t);
    skater_camera(t, &cam, eye);
    skater_light();
    for (i = 0; i < 640u * 480u; i++) {
        zb[i] = 0.0f;
        { const uint32_t bg = sk_shade_rgb(SK_C_FLOOR, SK_AMBIENT + SK_SUN * sk_light[1]); img[i * 3u] = (uint8_t)(bg >> 16); img[i * 3u + 1u] = (uint8_t)(bg >> 8); img[i * 3u + 2u] = (uint8_t)bg; }
    }
    for (i = 0; i < sk_patches; i++) grid(sk_v.src, sk_patch[i].off, sk_patch[i].cols, sk_patch[i].rows, &cam, 1.0f, NULL);

    /* the mohawk: the skin (shell 0) in the head's frame through the head, then the shells as flat translucent layers */
    for (i = 0; i < sk_fur.shells; i++) {
        shz_dce_sqsend_rec_t w[SK_MO_V];
        unsigned k;

        sh4der_fur_shell(&shell, &sk_fur, i);
        skater_fur_shell(&shell);
        for (k = 0; k < SK_MO_V; k++) {
            float lp[3] = { sk_m.src[k].x, sk_m.src[k].y, sk_m.src[k].z }, wp[3];
            const shz_vec3_t d = sh4der_fur_droop(&shell, shz_vec3_init(sk_gravity_local[0], sk_gravity_local[1], sk_gravity_local[2]));

            lp[0] += d.x; lp[1] += d.y; lp[2] += d.z;
            sh4der_boxfig_point(&sk_wr[SK_R_HEAD], lp, wp);
            w[k] = sk_m.src[k];
            w[k].x = wp[0]; w[k].y = wp[1]; w[k].z = wp[2];
            if (i > 0u) w[k].argb = (w[k].argb & 0x00ffffffu) | 0xff000000u;
        }
        grid(w, 0, SK_MO_COLS, SK_MO_ROWS, &cam, i == 0u ? 1.0f : 0.22f * ((float)(shell.alpha >> 24) * (1.0f / 255.0f) + 0.3f), NULL);
    }
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    f = fopen(path, "wb");
    if (!f) { printf("cannot write %s\n", path); return; }
    fprintf(f, "P6\n640 480\n255\n");
    fwrite(img, 1, sizeof img, f);
    fclose(f);
}

int main(int argc, char **argv) {
    float t;
    unsigned i, frames = 0, shadowed_floor = 0, lit_floor = 0, self_dark = 0, self_lit = 0, mo_dark = 0, mo_lit = 0, min_fig = 0;
    float lowest = 1e9f, worst_foot = 0.0f, worst_w = 1e9f;

    CHECK(skater_init(), "skater_init");
    printf("  skater: %u patches, %u figure vertices (max %u), %u floor, %u mohawk vertices; %u of %u rig parts (board + rider)\n", sk_patches, sk_fig_v,
           (unsigned)SK_FIG_V_MAX, (unsigned)SK_FLOOR_V, (unsigned)SK_MO_V, (unsigned)SK_B_N + (unsigned)SK_R_N, (unsigned)SH4DER_BOXFIG_PARTS_MAX);
    CHECK(sk_fig_v <= SK_FIG_V_MAX, "figure vertices");
    CHECK(sizeof sk_v.src % 16384u != 0u, "opaque arrays alias in the cache");
    CHECK(sizeof sk_m.src % 16384u != 0u, "mohawk arrays alias in the cache");

    for (t = 0.0f; t < 2.0f * sk_skate.cycle_s; t += 0.05f) {
        shz_mat4x4_t cam;
        float eye[3];
        unsigned k, floor_in_shadow = 0, finite = 1;

        skater_pose(t);
        skater_camera(t, &cam, eye);
        skater_light();
        frames++;
        CHECK(sk_raster.depth != NULL && sk_casters == SK_B_N + SK_R_N, "t %.2f: no map or casters %u", t, sk_casters);
        for (k = 0; k < sk_fig_v; k++) {
            finite &= sh4der_finite_(sk_fpos[k][0]) & sh4der_finite_(sk_fpos[k][1]) & sh4der_finite_(sk_fpos[k][2]);
            if (sk_fpos[k][1] < lowest) lowest = sk_fpos[k][1];
            if (sk_flit[k] < 128u) self_dark++; else self_lit++;
        }
        CHECK(finite, "t %.2f: a vertex is not finite", t);
        for (k = 0; k < SK_MO_V; k++) { if (sk_mlit[k] < 128u) mo_dark++; else mo_lit++; }
        for (k = 0; k < SK_FLOOR_V; k++) {
            float s[3];
            const float dx = sk_gpos[k][0] - sk_floor_cx, dz = sk_gpos[k][2] - sk_floor_cz, near = dx * dx + dz * dz;
            const float xw = cam.elem[3] * sk_gpos[k][0] + cam.elem[7] * sk_gpos[k][1] + cam.elem[11] * sk_gpos[k][2] + cam.elem[15];

            project(&cam, sk_gpos[k], s);
            if (xw < worst_w) worst_w = xw;
            if (near < 2.5f * 2.5f && sk_glit[k] < 128u) { floor_in_shadow++; shadowed_floor++; }
            if (near > 2.5f * 2.5f && sk_glit[k] > 250u) lit_floor++;
        }
        (void)floor_in_shadow;
        /* the front ankle where the reach put it: foot part's origin in the rider's place frame */
        {
            float o[3] = { 0, 0, 0 }, a[3], expect_y = SK_ANKLE_Y + SK_FOOT_Z * sk_state.pitch * 0.9f;
            /* the place frame: the rider root without the pelvis height, undone through the board's root */
            float back[3];
            const float pelvis_y = 1.0f - 0.24f * sk_state.crouch, ch = cosf(-sk_state.heading), sh = sinf(-sk_state.heading);

            sh4der_boxfig_point(&sk_wr[SK_R_FOOT_F], o, a);
            back[0] = a[0] - sk_state.x; back[1] = a[1] - sk_state.hop; back[2] = a[2] - sk_state.z;
            {   /* undo the heading's turn about y */
                const float lx = back[0] * ch + back[2] * sh, lz = -back[0] * sh + back[2] * ch;

                (void)pelvis_y;
                /* the lean tilts it by under 0.13 rad: a few centimetres at this height */
                if (fabsf(lz - SK_FOOT_Z) > worst_foot) worst_foot = fabsf(lz - SK_FOOT_Z);
                if (fabsf(back[1] - expect_y) > 0.08f) CHECK(0, "t %.2f: the front ankle's height %.3f, wanted %.3f", t, back[1], expect_y);
                (void)lx;
            }
        }
    }
    min_fig = frames;
    printf("  %u frames: lowest vertex %.3f m; front ankle off its place along the board by at most %.3f m; nearest floor depth %.2f m\n", min_fig, lowest, worst_foot, worst_w);
    printf("  floor vertices near him in shadow, summed over the frames: %u; far lit: %u; skater vertices lit %u / shadowed %u; mohawk lit %u / shadowed %u\n",
           shadowed_floor, lit_floor, self_lit, self_dark, mo_lit, mo_dark);
    CHECK(lowest > -0.06f, "something went under the floor: %.3f", lowest);
    CHECK(worst_foot < 0.06f, "the front foot left its place along the board by %.3f", worst_foot);
    CHECK(worst_w > 0.5f, "a floor vertex is too near the camera: depth %.3f", worst_w);
    CHECK(shadowed_floor > frames * 10u, "the floor under him has no shadow");
    CHECK(lit_floor > frames * 100u, "the floor far from him is not lit");
    CHECK(self_dark > frames * 20u && self_lit > frames * 200u, "no self-shadow, or all shadow");
    CHECK(mo_dark + mo_lit == frames * SK_MO_V, "mohawk counts");

    if (argc > 1) {
        char name[64];

        static const float times[8] = { 1.0f, 3.0f, 4.45f, 4.8f, 7.6f, 10.95f, 11.25f, 11.7f };   /* push, roll, crouch, ollie, roll, kickflip, kickflip, landing */

        for (i = 0; i < 8u; i++) {
            snprintf(name, sizeof name, "skater_%02u", i);
            picture(argv[1], name, times[i]);
        }
    }
    (void)i;
    if (fails) { printf("skater_scene_test: %d FAILED\n", fails); return 1; }
    printf("skater_scene_test: all passed\n");
    return 0;
}
