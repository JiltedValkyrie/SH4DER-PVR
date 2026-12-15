/* Host test for include/sh4der_tri_split.h.
   For every n: the pieces number n * n, each keeps the original's winding, and points spread
   over the original triangle each lie in exactly one piece (no gap, no overlap). The
   perspective unpack gives back each original corner's u and v, and the value a perspective-
   correct interpolation gives at a piece corner inside the triangle. */
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include "sh4der_tri_split.h"

#define PIECES_MAX (SH4DER_TRI_SPLIT_MAX * SH4DER_TRI_SPLIT_MAX)
#define SAMPLES 61u        /* sample points per side of the barycentric grid */
#define SAMPLE_SHIFT 0.37f /* moves the samples off the pieces' edges */
#define UV_TOLERANCE 1e-4f

/* Twice the signed area of a, b, c in x and y: its sign is the winding. */
static float signed_area2(const float *a, const float *b, const float *c) {
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
}

/* 1 when point p lies strictly inside triangle t (nine floats), either winding. */
static int inside(const float *t, const float *p) {
    const float d0 = signed_area2(t, t + 3, p);
    const float d1 = signed_area2(t + 3, t + 6, p);
    const float d2 = signed_area2(t + 6, t, p);

    return (d0 > 0.0f && d1 > 0.0f && d2 > 0.0f) || (d0 < 0.0f && d1 < 0.0f && d2 < 0.0f);
}

static int check_winding(const float *abc, const float *out, uint32_t got, uint32_t n) {
    const float want = signed_area2(abc, abc + 3, abc + 6);
    uint32_t t;

    for (t = 0u; t < got; t++) {
        const float *p = out + t * SH4DER_TRI_SPLIT_VALUES;

        if (signed_area2(p, p + 3, p + 6) * want <= 0.0f) {
            printf("n %u: piece %u is wound the other way\n", n, t);
            return 1;
        }
    }
    return 0;
}

/* Every sample point inside the original lies in exactly one piece. */
static int check_cover(const float *abc, const float *out, uint32_t got, uint32_t n) {
    uint32_t i;
    uint32_t j;

    for (i = 0u; i < SAMPLES; i++) {
        for (j = 0u; i + j < SAMPLES; j++) {
            const float s = ((float)i + SAMPLE_SHIFT) / (float)(SAMPLES + 1u);
            const float r = ((float)j + SAMPLE_SHIFT) / (float)(SAMPLES + 1u);
            float p[2];
            uint32_t hits = 0u;
            uint32_t t;

            p[0] = abc[0] + (abc[3] - abc[0]) * s + (abc[6] - abc[0]) * r;
            p[1] = abc[1] + (abc[4] - abc[1]) * s + (abc[7] - abc[1]) * r;
            if (!inside(abc, p))
                continue;
            for (t = 0u; t < got; t++)
                hits += (uint32_t)inside(out + t * SH4DER_TRI_SPLIT_VALUES, p);
            if (hits != 1u) {
                printf("n %u: point %f, %f lies in %u pieces\n", n, p[0], p[1], hits);
                return 1;
            }
        }
    }
    return 0;
}

static int close_to(float a, float b) {
    return fabsf(a - b) <= UV_TOLERANCE * (1.0f + fabsf(b));
}

/* Corners at 1/w 1, 0.25 and 0.5 with texture coordinates: the unpack gives back each corner,
   and at the midpoint of a and b (n = 2) the perspective-correct u, not the plain average. */
static int check_unpack(void) {
    const float invw[3] = { 1.0f, 0.25f, 0.5f };
    const float uv[6] = { 0.0f, 0.0f, 8.0f, 0.0f, 0.0f, 4.0f };
    float packed[9];
    float out[4u * SH4DER_TRI_SPLIT_VALUES];
    float back[4u * 6u];
    uint32_t k;
    float want_u;

    for (k = 0u; k < 3u; k++) {
        packed[k * 3u] = uv[k * 2u] * invw[k];
        packed[k * 3u + 1u] = uv[k * 2u + 1u] * invw[k];
        packed[k * 3u + 2u] = invw[k];
    }
    sh4der_tri_split_xyz(out, packed, 1u);
    sh4der_tri_split_unpack(back, out, 1u);
    for (k = 0u; k < 6u; k++) {
        if (!close_to(back[k], uv[k])) {
            printf("unpack: value %u is %f, want %f\n", k, back[k], uv[k]);
            return 1;
        }
    }
    /* n = 2: the first piece's second corner is the midpoint of a and b. */
    sh4der_tri_split_xyz(out, packed, 2u);
    sh4der_tri_split_unpack(back, out, 4u);
    want_u = (0.5f * uv[0] * invw[0] + 0.5f * uv[2] * invw[1]) / (0.5f * invw[0] + 0.5f * invw[1]);
    if (!close_to(back[2], want_u)) {
        printf("unpack: midpoint u %f, want %f\n", back[2], want_u);
        return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    const float abc[9] = { -100.0f, -80.0f, 0.5f, 740.0f, -60.0f, 0.25f, -40.0f, 560.0f, 0.1f };
    const float cba[9] = { -40.0f, 560.0f, 0.1f, 740.0f, -60.0f, 0.25f, -100.0f, -80.0f, 0.5f };
    const float *const tris[2] = { abc, cba };
    static float out[PIECES_MAX * SH4DER_TRI_SPLIT_VALUES];
    uint32_t n;
    uint32_t w;
    int bad = 0;

    for (w = 0u; w < 2u; w++) {
        for (n = 1u; n <= SH4DER_TRI_SPLIT_MAX; n++) {
            const uint32_t got = sh4der_tri_split_xyz(out, tris[w], n);

            if (got != sh4der_tri_split_count(n)) {
                printf("n %u: %u pieces\n", n, got);
                bad++;
                continue;
            }
            bad += check_winding(tris[w], out, got, n);
            bad += check_cover(tris[w], out, got, n);
        }
    }
    bad += check_unpack();
    if (sh4der_tri_split_xyz(out, abc, 0u) != 0u || sh4der_tri_split_xyz(out, abc, 99u) != 0u) {
        printf("bad n accepted\n");
        bad++;
    }
    printf(bad ? "tri_split_test FAILED\n" : "tri_split_test ok\n");
    return bad != 0;
}
