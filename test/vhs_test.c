/* SH4DER-PVR: vhs test

   test/vhs_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of the tape look over two minutes of 60 frames a second, 640 x 480: every frame has its mesh rows, top to
   bottom, the first at 0 and the last at the picture's foot, every shift finite and inside the overscan; outside a slip
   the rows away from the bottom sway by little (half a second after a slip, while the lock settles, not counted) and
   the bottom rows jump at the head switch; no slip before the first
   period, each slip as long as its setting and one per period; the brightness never darker than 3 % under white and
   never brighter; the wear within its quads, inside the picture, the band's noise only during a slip; the same time
   from the same start gives the same frame; a bad block (a picture taller than the mesh, no picture, null pointers)
   gives no rows.
*/

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../include/sh4der_vhs.h"

#define W 640.0f
#define H 480.0f
#define FPS 60.0f
#define RUN_FRAMES 7200u   /* two minutes */

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

/* the rows, the shifts and the wear of one frame are well formed */
static void frame_ok(const sh4der_vhs_t *v, const sh4der_vhs_frame_t *f, unsigned n) {
    unsigned r, k;

    CHECK(n == f->rows && n == (unsigned)(H / SH4DER_VHS_STEP_PX) + 1u && n <= SH4DER_VHS_ROWS_MAX);
    CHECK(f->row_y[0] == 0.0f && f->row_y[n - 1u] == H);
    for (r = 0; r < n; r++) {
        CHECK(isfinite(f->row_shift[r]) && fabsf(f->row_shift[r]) <= SH4DER_VHS_OVERSCAN);
        if (r) CHECK(f->row_y[r] > f->row_y[r - 1u]);
    }
    CHECK(f->quads <= SH4DER_VHS_QUADS_MAX);
    for (k = 0; k < f->quads; k++) {
        const sh4der_vhs_quad_t *q = &f->quad[k];

        CHECK(q->x >= 0.0f && q->x <= v->w && q->y >= 0.0f && q->y < v->h && q->w > 0.0f && q->h > 0.0f && q->y + q->h <= v->h);
        CHECK((q->argb >> 24) <= 200u);     /* never solid: a dropout streak is the brightest */
    }
}

/* two minutes of frames */
static void run(void) {
    static sh4der_vhs_t v;
    static sh4der_vhs_frame_t f;
    unsigned i, slips = 0u, slip_frames = 0u, model_off = 0u, noise_outside = 0u;
    float body = 0.0f, foot = 0.0f, lo = 1.0f;
    int was = 0;
    unsigned settle = 0u;

    sh4der_vhs_init(&v, W, H);
    for (i = 0; i < RUN_FRAMES; i++) {
        const float t = (float)i / FPS;
        const unsigned n = sh4der_vhs_frame(&v, t, &f);
        unsigned r, k;
        float m;

        frame_ok(&v, &f, n);
        if (!f.model_ok) model_off++;
        if (f.glitch) {
            slip_frames++;
            if (!was) slips++;
            CHECK(t >= SH4DER_VHS_GLITCH_EVERY_S);
            settle = (unsigned)(0.5f * FPS);
        } else if (settle) {
            settle--;
        } else {
            for (r = 0; r < n; r++) {
                const float a = fabsf(f.row_shift[r]);

                if (f.row_y[r] < H - 16.0f) { if (a > body) body = a; }
                else if (a > foot) foot = a;
            }
        }
        for (k = 0; !f.glitch && k < f.quads; k++)
            if (f.quad[k].argb == 0x60ffffffu) noise_outside++;
        was = f.glitch;
        CHECK(((f.flicker_argb >> 24) & 255u) == 255u);
        m = (float)((f.flicker_argb >> 16) & 255u) / 255.0f;
        CHECK(((f.flicker_argb >> 8) & 255u) == ((f.flicker_argb >> 16) & 255u) && (f.flicker_argb & 255u) == ((f.flicker_argb >> 16) & 255u));
        if (m < lo) lo = m;
    }
    printf("vhs: %u frames, %u slips (%u frames), rows sway %.2f px, bottom rows %.2f px, darkest %.3f, model gave no rows %u\n",
           RUN_FRAMES, slips, slip_frames, body, foot, lo, model_off);
    CHECK(slips == (unsigned)((float)RUN_FRAMES / FPS / SH4DER_VHS_GLITCH_EVERY_S));
    CHECK(slip_frames >= slips * (unsigned)(SH4DER_VHS_GLITCH_S * FPS) && slip_frames <= slips * ((unsigned)(SH4DER_VHS_GLITCH_S * FPS) + 1u));
    CHECK(body > 0.2f && body < 2.0f);      /* a sway, not a tear */
    CHECK(foot > body && foot <= SH4DER_VHS_OVERSCAN);
    CHECK(lo >= 1.0f - 2.0f * SH4DER_VHS_FLICKER - 0.01f && lo < 1.0f);
    CHECK(noise_outside == 0u);
    CHECK(model_off == 0u);
}

/* the glitch clock */
static void glitch_clock(void) {
    sh4der_vhs_t v;

    sh4der_vhs_init(&v, W, H);
    CHECK(sh4der_vhs_glitch_at(&v, 0.0f) < 0.0f);
    CHECK(sh4der_vhs_glitch_at(&v, SH4DER_VHS_GLITCH_EVERY_S - 0.01f) < 0.0f);
    CHECK(sh4der_vhs_glitch_at(&v, SH4DER_VHS_GLITCH_EVERY_S + 0.01f) >= 0.0f);
    CHECK(sh4der_vhs_glitch_at(&v, SH4DER_VHS_GLITCH_EVERY_S + SH4DER_VHS_GLITCH_S + 0.01f) < 0.0f);
    CHECK(sh4der_vhs_glitch_at(&v, 2.0f * SH4DER_VHS_GLITCH_EVERY_S + 0.5f * SH4DER_VHS_GLITCH_S) > 0.4f);
    CHECK(sh4der_vhs_glitch_at(&v, NAN) < 0.0f && sh4der_vhs_glitch_at(&v, INFINITY) < 0.0f);
    v.glitch_every_s = 0.0f;
    CHECK(sh4der_vhs_glitch_at(&v, 3.0f * SH4DER_VHS_GLITCH_EVERY_S) < 0.0f);
}

/* the same start and the same times give the same frames */
static void repeat(void) {
    static sh4der_vhs_t a, b;
    static sh4der_vhs_frame_t fa, fb;
    unsigned i, same = 1u;

    sh4der_vhs_init(&a, W, H);
    sh4der_vhs_init(&b, W, H);
    for (i = 0; i < 900u; i++) {
        (void)sh4der_vhs_frame(&a, (float)i / FPS, &fa);
        (void)sh4der_vhs_frame(&b, (float)i / FPS, &fb);
        if (memcmp(fa.row_shift, fb.row_shift, sizeof fa.row_shift) || fa.quads != fb.quads || fa.flicker_argb != fb.flicker_argb) same = 0u;
    }
    CHECK(same);
}

/* a bad block gives no rows */
static void refused(void) {
    static sh4der_vhs_t v;
    static sh4der_vhs_frame_t f;

    sh4der_vhs_init(&v, W, SH4DER_VHS_STEP_PX * (float)SH4DER_VHS_ROWS_MAX);
    CHECK(sh4der_vhs_frame(&v, 1.0f, &f) == 0u);
    sh4der_vhs_init(&v, W, 0.0f);
    CHECK(sh4der_vhs_frame(&v, 1.0f, &f) == 0u);
    sh4der_vhs_init(&v, W, H);
    CHECK(sh4der_vhs_frame(&v, 1.0f, NULL) == 0u);
    CHECK(sh4der_vhs_frame(NULL, 1.0f, &f) == 0u);
    sh4der_vhs_init(NULL, W, H);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    run();
    glitch_clock();
    repeat();
    refused();
    printf("vhs: %s\n", fails ? "FAILED" : "ok");
    return fails ? 1 : 0;
}
