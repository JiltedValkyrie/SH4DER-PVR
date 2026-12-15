/* SH4DER-PVR: host test of include/sh4der_ripple.h (light rings)

   test/ripple_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   Checks the texel bytes, the word, Q from an age, that the crests of the ring pattern sit at the phase Q gives and
   move out as Q grows, that the two-centre pattern equals the two sets of rings added, that every pattern's phase runs
   smoothly between neighbouring texels (and across the stripes' tiling edge), the band, the disc's records and its
   cells' corners.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              test/ripple_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <math.h>
#include <string.h>
#include "sh4der_ripple.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define SIDE SH4DER_RIPPLE_TEX
static uint16_t tex[SIDE * SIDE];

static unsigned circ(unsigned a, unsigned b) { const unsigned d = (a - b) & 255u; return d > 128u ? 256u - d : d; }

static void texel_and_word(void) {
    unsigned i;

    CHECK(sh4der_ripple_texel(0.0f, 1.0f) == 0x0000u);
    CHECK(sh4der_ripple_texel(0.5f, 1.0f) == 0x0080u);
    CHECK(sh4der_ripple_texel(2.25f, 1.0f) == 0x0040u);
    CHECK(sh4der_ripple_texel(-0.25f, 1.0f) == 0x00c0u);
    CHECK(sh4der_ripple_texel(0.0f, 0.0f) == 0xff00u);
    CHECK((sh4der_ripple_texel(0.0f, 0.5f) >> 8) == 170u);   /* acos 0.5 = 60 degrees: two thirds of the way up */
    CHECK(sh4der_ripple_word(0.5f, 7u) == 0x80007f07u);
    CHECK(sh4der_ripple_word(1.0f, 300u) == 0x0000ff2cu);
    CHECK(sh4der_ripple_word(0.0f, 0u) == 0xff000000u);
    for (i = 0; i <= 20u; i++) {
        const uint32_t w = sh4der_ripple_word((float)i * 0.05f, 0u);

        CHECK((w >> 24) + ((w >> 8) & 255u) == 255u && ((w >> 16) & 255u) == 0u);
    }
    CHECK(sh4der_ripple_q(0.0f, 3.0f) == 0u);
    CHECK(sh4der_ripple_q(0.25f, 1.0f) == 64u);
    CHECK(sh4der_ripple_q(0.25f, -1.0f) == 192u);
    CHECK(sh4der_ripple_q(10.5f, 2.0f) == 0u);
    /* a crest is 1, a trough at contrast 0.5 is 1 / 255, at contrast 0.25 half way */
    CHECK(fabsf(sh4der_ripple_level(0x0040u, sh4der_ripple_word(0.5f, 64u)) - 1.0f) < 1e-5f);
    CHECK(fabsf(sh4der_ripple_level(0x00c0u, sh4der_ripple_word(0.5f, 64u)) - 1.0f / 255.0f) < 1e-5f);
    CHECK(fabsf(sh4der_ripple_level(0x00c0u, sh4der_ripple_word(0.25f, 64u)) - 127.0f / 255.0f) < 1e-5f);
    CHECK(sh4der_ripple_level(0x00c0u, sh4der_ripple_word(1.0f, 64u)) == 0.0f);
    /* a texel with no wave (elevation 255) stays at K1 */
    CHECK(fabsf(sh4der_ripple_level(0xff00u, sh4der_ripple_word(0.5f, 0u)) - 128.0f / 255.0f) < 1e-3f);
}

/* every twiddled place written once, and the bytes those of the phase at (x, y) */
static void texels(void) {
    static uint8_t seen[SIDE * SIDE];
    unsigned p, x, y, bad = 0u;

    for (p = 0; p < SH4DER_RIPPLE_PATTERNS; p++) {
        memset(seen, 0, sizeof seen);
        sh4der_ripple_texels(tex, SIDE, p, SH4DER_RIPPLE_WAVE);
        for (y = 0; y < SIDE; y++)
            for (x = 0; x < SIDE; x++) {
                float amp;
                const unsigned at = sh4der_normalmap_twiddle(x, y);
                const float ph = sh4der_ripple_phase(p, x, y, SIDE, SH4DER_RIPPLE_WAVE, &amp);

                if (at >= SIDE * SIDE || seen[at]) { bad++; continue; }
                seen[at] = 1u;
                if (tex[at] != sh4der_ripple_texel(ph, amp)) bad++;
            }
    }
    CHECK(bad == 0u);
}

/* the rings: along row SIDE / 2 from the middle out, the brightest texel in the first wave sits at Q's place and moves
   out one texel for every 256 / 16 of Q */
static void crests(void) {
    unsigned q, x, worst = 0u, last = 0u, back = 0u;
    const unsigned row = SIDE / 2u;

    sh4der_ripple_texels(tex, SIDE, SH4DER_RIPPLE_CIRCLES, SH4DER_RIPPLE_WAVE);
    for (q = 0; q < 256u; q += 4u) {
        const uint32_t w = sh4der_ripple_word(0.5f, q);
        float best = -1.0f;
        unsigned at = 0u, want, d;

        for (x = SIDE / 2u; x < SIDE / 2u + 16u; x++) {
            const float l = sh4der_ripple_level(tex[sh4der_normalmap_twiddle(x, row)], w);

            if (l > best) { best = l; at = x - SIDE / 2u; }
        }
        want = (unsigned)((float)q * (16.0f / 256.0f));   /* the texel whose middle (at + 0.5, + 0.5) is nearest phase q */
        d = at > want ? at - want : want - at;
        if (d > worst && d < 15u) worst = d;
        if (q && at < last && !(last >= 14u && at <= 1u)) back++;
        last = at;
        CHECK(best > 0.98f);
    }
    printf("ripple: the crest within %u texel of its place, %u steps back as Q grew\n", worst, back);
    CHECK(worst <= 1u && back == 0u);
}

/* the two-centre pattern: amp cos(2 pi m - Q) is half the sum of the two ring sets' cosines, before the bytes */
static void two(void) {
    unsigned x, y, i;
    float worst = 0.0f, worst_q = 0.0f;

    sh4der_ripple_texels(tex, SIDE, SH4DER_RIPPLE_TWO, SH4DER_RIPPLE_WAVE);
    for (y = 0; y < SIDE; y += 3u)
        for (x = 0; x < SIDE; x += 3u)
            for (i = 0; i < 4u; i++) {
                const float Q = (float)i * 1.3f, o = (float)SIDE / 6.0f, hx = (float)x + 0.5f - 0.5f * (float)SIDE, hy = (float)y + 0.5f - 0.5f * (float)SIDE;
                const float a = sqrtf((hx + o) * (hx + o) + hy * hy) / SH4DER_RIPPLE_WAVE, b = sqrtf((hx - o) * (hx - o) + hy * hy) / SH4DER_RIPPLE_WAVE;
                const float want = 0.5f * (cosf(2.0f * 3.14159265f * a - Q) + cosf(2.0f * 3.14159265f * b - Q));
                float amp;
                const float m = sh4der_ripple_phase(SH4DER_RIPPLE_TWO, x, y, SIDE, SH4DER_RIPPLE_WAVE, &amp);
                const float got = amp * cosf(2.0f * 3.14159265f * m - Q);
                const uint16_t t = tex[sh4der_normalmap_twiddle(x, y)];
                const float S = (float)(t >> 8) * (0.5f * 3.14159265f / 255.0f), R = (float)(t & 255u) * (2.0f * 3.14159265f / 256.0f);
                const float bytes = cosf(S) * cosf(R - Q);

                if (fabsf(got - want) > worst) worst = fabsf(got - want);
                if (fabsf(bytes - want) > worst_q) worst_q = fabsf(bytes - want);
            }
    printf("ripple: two centres against the sum of two ring sets: worst %.2g, from the bytes %.3f\n", (double)worst, (double)worst_q);
    CHECK(worst < 2e-4f && worst_q < 0.02f);
}

/* neighbouring texels' phases differ by under a wave's share (no seam), across the stripes' tile edge too */
static void smooth(void) {
    unsigned p, x, y, worst[SH4DER_RIPPLE_PATTERNS] = { 0u, 0u, 0u, 0u };
    const unsigned lim = (unsigned)(256.0f / SH4DER_RIPPLE_WAVE * 1.5f) + 2u;

    for (p = 0; p < SH4DER_RIPPLE_PATTERNS; p++) {
        sh4der_ripple_texels(tex, SIDE, p, SH4DER_RIPPLE_WAVE);
        for (y = 0; y < SIDE; y++)
            for (x = 0; x < SIDE; x++) {
                const uint16_t a = tex[sh4der_normalmap_twiddle(x, y)], b = tex[sh4der_normalmap_twiddle((x + 1u) % SIDE, y)];
                const uint16_t c = tex[sh4der_normalmap_twiddle(x, (y + 1u) % SIDE)];
                const int edge = x + 1u == SIDE || y + 1u == SIDE;
                const float hx = (float)x - 0.5f * (float)SIDE, hy = (float)y - 0.5f * (float)SIDE;
                unsigned d;

                if (p != SH4DER_RIPPLE_STRIPES && edge) continue;             /* only the stripes tile */
                if (p == SH4DER_RIPPLE_SPIRAL && hx * hx + hy * hy < 64.0f) continue;   /* the spiral's eye */
                if (p == SH4DER_RIPPLE_TWO && ((a >> 8) > 200u || (b >> 8) > 200u || (c >> 8) > 200u)) continue;   /* the still lines */
                d = circ(a & 255u, b & 255u);
                if (circ(a & 255u, c & 255u) > d) d = circ(a & 255u, c & 255u);
                if (d > worst[p]) worst[p] = d;
            }
        printf("ripple: pattern %u, the largest step between neighbours %u of 256 (limit %u)\n", p, worst[p], lim);
        CHECK(worst[p] <= lim);
    }
}

static void disc(void) {
    static sh4der_sqsend_rec_t v[SH4DER_RIPPLE_VERTS];
    const float c[3] = { 1.0f, 0.0f, -2.0f }, au[3] = { 2.0f, 0.0f, 0.0f }, av[3] = { 0.0f, 0.0f, -2.0f };
    const uint32_t w = sh4der_ripple_word(0.5f, 33u);
    const unsigned n = SH4DER_RIPPLE_SECTORS + 1u;
    unsigned j, k, i, bad = 0u, cells = 0u;

    sh4der_ripple_disc(v, c, au, av, 0.5f, SH4DER_RIPPLE_WIDTH, 0.8f, 0xff80c0e0u, w);
    for (k = 0; k < n; k++) bad += v[k].x != c[0] || v[k].z != c[2] || fabsf(v[k].u - 0.5f) > 1e-6f || fabsf(v[k].v - 0.5f) > 1e-6f;
    for (j = 0; j <= SH4DER_RIPPLE_BANDS; j++) {
        const float r = (float)j / (float)SH4DER_RIPPLE_BANDS, e = sh4der_exp_(-((r - 0.5f) / SH4DER_RIPPLE_WIDTH) * ((r - 0.5f) / SH4DER_RIPPLE_WIDTH));   /* SH4ZAM's exp, as the disc's */
        const unsigned want = j == SH4DER_RIPPLE_BANDS ? 0u : (unsigned)(e * 0.8f * 255.0f + 0.5f);

        for (k = 0; k < n; k++) {
            const sh4der_sqsend_rec_t *p = &v[j * n + k];
            const float dx = p->x - c[0], dz = p->z - c[2];

            bad += circ(p->argb >> 24, want) > 1u || (p->argb & 0xffffffu) != 0x80c0e0u || p->oargb != w || p->flags != 0xe0000000u;
            bad += fabsf(sqrtf(dx * dx + dz * dz) - 2.0f * r) > 1e-4f || p->y != 0.0f;
            bad += fabsf(p->u - (0.5f + 0.25f * dx)) > 1e-4f || fabsf(p->v - (0.5f - 0.25f * dz)) > 1e-4f;   /* 0.5 + 0.5 r cos, sin */
        }
        bad += fabsf(v[j * n].x - v[j * n + SH4DER_RIPPLE_SECTORS].x) > 1e-4f || fabsf(v[j * n].z - v[j * n + SH4DER_RIPPLE_SECTORS].z) > 1e-4f;
    }
    /* the band against libm's exp: SH4ZAM's exp is a few percent off (0.971 at 0 on the software back end) */
    CHECK(fabsf(sh4der_ripple_envelope(0.5f, 0.5f, 0.25f) - 1.0f) < 0.04f);
    CHECK(fabsf(sh4der_ripple_envelope(0.75f, 0.5f, 0.25f) - expf(-1.0f)) < 0.04f);
    CHECK(sh4der_ripple_envelope(0.5f, 0.5f, 0.25f) > sh4der_ripple_envelope(0.6f, 0.5f, 0.25f));
    /* every cell's corners go one way round (in the texture's u, v), inside the records */
    for (j = 0; j < SH4DER_RIPPLE_BANDS; j++)
        for (k = 0; k < SH4DER_RIPPLE_SECTORS; k++) {
            unsigned idx[4];
            const unsigned m = sh4der_ripple_cell(j, k, idx);
            float area = 0.0f;

            bad += m != (j ? 4u : 3u);
            for (i = 0; i < m; i++) {
                const sh4der_sqsend_rec_t *a = &v[idx[i]], *b = &v[idx[(i + 1u) % m]];

                bad += idx[i] >= SH4DER_RIPPLE_VERTS;
                area += a->u * b->v - b->u * a->v;
            }
            bad += !(area > 0.0f);
            cells++;
        }
    CHECK(bad == 0u && cells == SH4DER_RIPPLE_CELLS);
    /* band width 0: the whole disc at fade, the rim still 0 */
    sh4der_ripple_disc(v, c, au, av, 0.0f, 0.0f, 1.0f, 0xffffffu, w);
    CHECK((v[n * 3u].argb >> 24) == 255u && (v[n * SH4DER_RIPPLE_BANDS].argb >> 24) == 0u);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    texel_and_word();
    texels();
    crests();
    two();
    smooth();
    disc();
    if (fails) { fprintf(stderr, "ripple_test: %d failed\n", fails); return 1; }
    printf("ripple_test: ok\n");
    return 0;
}
