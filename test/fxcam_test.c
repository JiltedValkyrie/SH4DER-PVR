/* SH4DER-PVR: fxcam host test

   fxcam_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   On SH4ZAM's software back end, through test/fx_harness.h: the yaw turned and turned back, a walk's step going the
   way the world's camera faces at every yaw, the chase kit putting a point where the quad does, a quad wholly in front
   as one strip of 4, a quad cut at the near plane (3 to 5 records, none nearer than the plane), a quad behind and a near
   of 0 sending nothing, a colour carried each channel along the cut, and XMTRX kept. */

#include "sh4der_fxcam.h"
#include "fx_harness.h"

/* fabsf: the test's own reference check, apart from the library's maths */
static int near_(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static const float uv_[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };

/* a ground square at height y round (x, z), half size h, corners in order round it */
static void square_(float x, float y, float z, float h, float p[4][3]) {
    p[0][0] = x - h; p[0][1] = y; p[0][2] = z - h;
    p[1][0] = x + h; p[1][1] = y; p[1][2] = z - h;
    p[2][0] = x + h; p[2][1] = y; p[2][2] = z + h;
    p[3][0] = x - h; p[3][1] = y; p[3][2] = z + h;
}

/* the strip's flags: every record a vertex, the last ended */
static int flags_ok_(const sh4der_emit_rec_t *r, unsigned n) {
    unsigned i;

    for (i = 0; i < n; i++) if (r[i].flags != (i + 1u == n ? 0xF0000000u : 0xE0000000u)) return 0;
    return 1;
}

static void yaw(void) {
    sh4der_fxworld_t w;
    unsigned k, f, bad = 0u;

    for (k = 0; k < 64u; k++) {
        const float y = -3.0f + 6.0f * (float)k / 63.0f;

        if (!near_(sh4der_fxcam_yaw(sh4der_fxcam_yaw(y)), y, 1e-5f)) bad++;
    }
    FXH_CHECK(bad == 0u, "the yaw turned and turned back (%u of 64 differ)", bad);

    /* a LINE's step goes the way the world's camera faces, at 16 headings */
    bad = 0u;
    fxh_world(&w);
    for (k = 0; k < 16u; k++) {
        const sh4der_campath_move_t m = { SH4DER_CAMPATH_LINE, 1.0f, -2.0f, (float)k * (SH4DER_CAMPATH_PI2 / 16.0f), 4.0f,
                                          SH4DER_CAMPATH_WALK, 1, 0u };
        sh4der_campath_pose_t a, b;

        for (f = 1; f < 10u; f++) {
            float dx, dz, inv;

            sh4der_campath_pose(&m, f - 1u, &a);
            sh4der_campath_pose(&m, f, &b);
            FXH_CHECK(sh4der_fxcam_pose(&w, &a, 1.7f, 0.0f, 1.0f, 640, 480), "camera at heading %u", k);
            dx = b.x - a.x; dz = b.z - a.z;
            inv = 1.0f / sqrtf(dx * dx + dz * dz);   /* sqrtf: the test's own reference */
            if (!near_(dx * inv, w.fwd[0], 1e-4f) || !near_(dz * inv, w.fwd[2], 1e-4f)) bad++;
            if (!near_(w.eye[0], a.x, 1e-6f) || !near_(w.eye[1], 1.7f, 1e-6f) || !near_(w.eye[2], a.z, 1e-6f)) bad++;
        }
    }
    FXH_CHECK(bad == 0u, "the world's camera faces the way the walk steps (%u steps not)", bad);
}

static void chase(void) {
    sh4der_fxworld_t w;
    sh4der_chase_cam_t c;
    const sh4der_campath_pose_t pose = { 0.5f, -1.0f, 2.7f };
    const uint32_t col[4] = { 0xFF808080u, 0xFF808080u, 0xFF808080u, 0xFF808080u };
    float p[4][3], s[3];
    sh4der_emit_rec_t r[5];
    unsigned n, i, bad = 0u;

    fxh_world(&w);
    sh4der_fxcam_pose(&w, &pose, 1.7f, -0.3f, 1.0f, 640, 480);
    sh4der_fxcam_chase(&w, &c);
    square_(0.5f + 3.0f * sinf(SHZ_F_PI - 2.7f), 0.0f, -1.0f + 3.0f * cosf(SHZ_F_PI - 2.7f), 0.5f, p);
    n = sh4der_fxcam_quad(&w, (const float (*)[3])p, uv_, col, 0.1f, r);
    FXH_CHECK(n == 4u, "a square ahead is one strip of 4 (%u)", n);
    /* the strip's order: corners 0, 1, 3, 2 */
    for (i = 0; i < n; i++) {
        static const unsigned at[4] = { 0u, 1u, 3u, 2u };

        sh4der_chase_cam_point(&c, p[at[i]], s);
        if (!near_(s[0], r[i].x, 1e-2f) || !near_(s[1], r[i].y, 1e-2f) || !near_(s[2], r[i].z, 1e-5f)) bad++;
    }
    FXH_CHECK(bad == 0u, "the chase kit puts the corners where the quad does (%u differ)", bad);
}

static void quads(void) {
    sh4der_fxworld_t w;
    const uint32_t col[4] = { 0xFF000000u, 0xFFFFFFFFu, 0x80FF0000u, 0xFF00FF00u };
    const uint32_t same[4] = { 0xC0123456u, 0xC0123456u, 0xC0123456u, 0xC0123456u };
    float p[4][3];
    sh4der_emit_rec_t r[5];
    unsigned n, i, k, cut = 0u, sent = 0u, bad = 0u, odd = 0u;

    fxh_world(&w);
    fxh_xm_load();

    /* wholly in front: 4 records, the texture places as given, the colours as given */
    square_(0.0f, 0.0f, 6.0f, 1.0f, p);
    n = sh4der_fxcam_quad(&w, (const float (*)[3])p, uv_, col, 0.1f, r);
    FXH_CHECK(n == 4u && flags_ok_(r, n), "a quad in front: one strip of 4, the last ended (%u)", n);
    FXH_CHECK(r[2].argb == col[3] && r[3].argb == col[2] && r[2].u == uv_[3][0] && r[3].v == uv_[2][1] && r[0].oargb == 0u,
              "the corners in strip order with their own places and colours");

    /* wholly behind, and a near of 0 or less or not a number */
    square_(0.0f, 0.0f, -6.0f, 1.0f, p);
    FXH_CHECK(sh4der_fxcam_quad(&w, (const float (*)[3])p, uv_, col, 0.1f, r) == 0u, "a quad behind sends nothing");
    square_(0.0f, 0.0f, 6.0f, 1.0f, p);
    FXH_CHECK(sh4der_fxcam_quad(&w, (const float (*)[3])p, uv_, col, 0.0f, r) == 0u
              && sh4der_fxcam_quad(&w, (const float (*)[3])p, uv_, col, -1.0f, r) == 0u
              && sh4der_fxcam_quad(&w, (const float (*)[3])p, uv_, col, sqrtf(-1.0f), r) == 0u, "a near not above 0 sends nothing");

    /* squares round the eye, each turned its own way: every cut one 3 to 5 records, none nearer than the plane, every
       value finite; a cut one has a record on the plane */
    {
        unsigned by_n[6] = { 0 };

        for (k = 0; k < 400u; k++) {
            const float x = -3.0f + 6.0f * (float)(k % 20u) / 19.0f, z = -3.0f + 6.0f * (float)(k / 20u) / 19.0f;
            const float a = 0.37f * (float)k, ca = 0.8f * cosf(a), sa = 0.8f * sinf(a), y = 1.0f + 0.05f * (float)(k % 7u);
            const float q[4][3] = { { x + ca, y, z + sa }, { x - sa, y, z + ca }, { x - ca, y, z - sa }, { x + sa, y, z - ca } };
            unsigned on = 0u;

            n = sh4der_fxcam_quad(&w, q, uv_, col, 0.25f, r);
            if (n == 0u) continue;
            sent++;
            by_n[n < 6u ? n : 0u]++;
            if (n < 3u || n > 5u || !flags_ok_(r, n)) odd++;
            for (i = 0; i < n; i++) {
                if (!sh4der_finite_(r[i].x) || !sh4der_finite_(r[i].y) || !(r[i].z <= 1.0f / 0.25f + 1e-4f) || !(r[i].z > 0.0f)) bad++;
                if (near_(r[i].z, 1.0f / 0.25f, 1e-4f)) on = 1u;
            }
            cut += on;
        }
        FXH_CHECK(cut > 0u && by_n[3] > 0u && by_n[5] > 0u && odd == 0u && bad == 0u,
                  "cut quads: %u of %u sent cut (%u of 3, %u of 5), %u strips wrong, %u records past the plane",
                  cut, sent, by_n[3], by_n[5], odd, bad);
        printf("fxcam: 400 squares round the eye, %u sent, %u cut at the near plane (strips of 3, 4, 5: %u, %u, %u)\n",
               sent, cut, by_n[3], by_n[4], by_n[5]);
    }

    /* the colour along a cut: each channel between its two corners, the same colour unchanged */
    {
        const float q[4][3] = { { -1.0f, 1.0f, -1.0f }, { 1.0f, 1.0f, -1.0f }, { 1.0f, 1.0f, 3.0f }, { -1.0f, 1.0f, 3.0f } };

        n = sh4der_fxcam_quad(&w, q, uv_, same, 0.5f, r);
        for (i = 0, bad = 0u; i < n; i++) if (r[i].argb != same[0]) bad++;
        FXH_CHECK(n == 4u && bad == 0u, "a cut quad of one colour keeps it (%u records, %u changed)", n, bad);
        n = sh4der_fxcam_quad(&w, q, uv_, col, 0.5f, r);
        /* depths -1, -1, 3, 3: the cut points lie 0.375 along 1-2 and 0.625 along 3-0; the strip is cut 1-2, corner 2,
           cut 3-0, corner 3 */
        FXH_CHECK(n == 4u && r[1].argb == col[2] && r[3].argb == col[3], "the corners in front keep their colours");
        FXH_CHECK(near_((float)(r[0].argb >> 24), 255.0f - 127.0f * 0.375f, 1.0f) && ((r[0].argb >> 16) & 0xFFu) == 0xFFu
                  && near_((float)((r[0].argb >> 8) & 0xFFu), 255.0f * 0.625f, 1.0f) && near_((float)(r[0].argb & 0xFFu), 255.0f * 0.625f, 1.0f)
                  && (r[2].argb >> 24) == 0xFFu && ((r[2].argb >> 16) & 0xFFu) == 0u && near_((float)((r[2].argb >> 8) & 0xFFu), 255.0f * 0.375f, 1.0f),
                  "the cut points' channels between their corners (%08x %08x)", (unsigned)r[0].argb, (unsigned)r[2].argb);
        FXH_CHECK(near_(r[0].u, 1.0f, 1e-6f) && near_(r[0].v, 0.375f, 1e-5f) && near_(r[2].u, 0.0f, 1e-6f) && near_(r[2].v, 0.375f, 1e-5f),
                  "the texture place along the cut");
    }
    FXH_CHECK(fxh_xm_same(), "XMTRX kept");
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    yaw();
    chase();
    quads();
    printf("fxcam_test: %s\n", fxh_fails ? "FAIL" : "ok");
    return fxh_fails ? 1 : 0;
}
