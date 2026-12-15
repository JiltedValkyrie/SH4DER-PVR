/* SH4DER-PVR

   test/glow_test.c
   Copyright (c) 2026 Jilted Valkyrie

   Host check of the glow maths: the threshold table, the texel pack, the
   4 x 4 shrink, the halo split, the darken balance (a neutral scene keeps
   its mean), the ray scales and weights, the ray mapping (the sun maps to
   itself), the distance and sun-share fades, and the map build
   (sh4der_glow_build_map): its texels, shrink and mean against the cell rule,
   the ease, and the texels it leaves alone.

   The queued path runs on a made-up transfer channel. The queue call returns at once; the
   copies' done flags are set as the channel ends them, as for any queue job; a paused queue
   holds its jobs; the draw keeps its texture until both copies have ended; a failed copy leaves
   its texture as it was; and a refused job leaves nothing queued.
*/

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../include/sh4der_glow.h"

#ifndef SH4DER_TEST_TOL
#define SH4DER_TEST_TOL 0.0002f
#endif

static int fail(const char *msg) {
    fprintf(stderr, "FAIL %s\n", msg);
    return 1;
}

static int near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

/* Checks the threshold table: its ends, zero below the threshold, the half-way value, and that it never falls. */
static int threshold_table(void) {
    uint8_t lut[256];
    int i;
    sh4der_glow_lut(lut);
    if (lut[0] != 0 || lut[255] != 255)
        return fail("lut ends");
    /* At the threshold (0.62 = 158 / 255) the weight is 0. */
    if (lut[158] != 0 || lut[157] != 0)
        return fail("lut below threshold is not zero");
    /* a half-way luma above the threshold: t = 0.5, weight 0.25 (power 2) */
    {
        const float y = SH4DER_GLOW_THRESHOLD + 0.5f * (1.0f - SH4DER_GLOW_THRESHOLD);
        const float w = sh4der_glow_bright_(y);
        if (!near(w, 0.25f, SH4DER_TEST_TOL))
            return fail("bright: half-way is 0.25 at power 2");
        if (!near((float)lut[(int)(y * 255.0f + 0.5f)] / 255.0f, 0.25f, 0.01f))
            return fail("lut matches bright");
    }
    for (i = 1; i < 256; i++)
        if (lut[i] < lut[i - 1])
            return fail("lut is not monotonic");
    return 0;
}

/* Checks the texel pack: white, black and dim texels, the RGB565 channel ends, and a bright yellow texel glowing. */
static int texel_pack(void) {
    uint8_t lut[256];
    uint16_t white = 0xffffu, black = 0x0000u, dim = 0x2104u;   /* dim: about luma 0.13: below threshold */
    sh4der_glow_lut(lut);
    if (sh4der_glow_texel(white, lut) != 0xffffu)
        return fail("white stays white");
    if (sh4der_glow_texel(black, lut) != 0)
        return fail("black stays black");
    if (sh4der_glow_texel(dim, lut) != 0)
        return fail("below threshold: no glow");
    if (sh4der_glow_pack565(255, 255, 255) != 0xffffu || sh4der_glow_pack565(0, 0, 0) != 0)
        return fail("pack565 ends");
    if (sh4der_glow_pack565(0xf8, 0, 0) != 0xf800u || sh4der_glow_pack565(0, 0xfc, 0) != 0x07e0u || sh4der_glow_pack565(0, 0, 0xf8) != 0x001fu)
        return fail("pack565 channels");
    /* a red pixel at full brightness: luma 77/255 is 0.30 (below threshold): no glow; a yellow one: luma 0.89, weight 0.68 */
    if (sh4der_glow_texel(0xffe0u, lut) == 0)
        return fail("bright yellow glows");
    return 0;
}

/* Checks the 4 x 4 shrink: a flat frame stays flat, and one hot texel contributes its mean to its own cell only. */
static int shrink(void) {
    uint16_t src[SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y];
    uint16_t dst[SH4DER_GLOW_SMALL_X * SH4DER_GLOW_SMALL_Y];
    uint16_t out[SH4DER_GLOW_SMALL_TEX_W * SH4DER_GLOW_SMALL_TEX_H];
    unsigned i;
    for (i = 0; i < sizeof(src) / sizeof(src[0]); i++) src[i] = 0x7bef;   /* grey: 15, 31, 15 */
    sh4der_glow_shrink4(src, SH4DER_GLOW_GRID_X, dst, SH4DER_GLOW_SMALL_X);
    if (dst[0] != 0x7bef || dst[SH4DER_GLOW_SMALL_X * SH4DER_GLOW_SMALL_Y - 1] != 0x7bef)
        return fail("shrink of a flat frame is flat");
    /* one white texel in the first 4 x 4 block: 1 / 16 of its value in that cell */
    for (i = 0; i < sizeof(src) / sizeof(src[0]); i++) src[i] = 0;
    src[0] = 0xffff;
    sh4der_glow_shrink4(src, SH4DER_GLOW_GRID_X, dst, SH4DER_GLOW_SMALL_X);
    if (dst[0] != 0x1082u)   /* one white texel in 16: r 31 / 16 -> 2, g 63 / 16 -> 4, b 31 / 16 -> 2 */
        return fail("shrink of one hot texel is its mean");
    if (dst[1] != 0)
        return fail("shrink leaks past its block");
    (void)out;
    return 0;
}

/* Checks the halo split of a strength between the map and the shrink: half, both ends, and that the two sum to the strength. */
static int halo_split(void) {
    float big, small;
    sh4der_glow_halo(0.5f, 0.5f, &big, &small);
    if (!near(big, 0.25f, 1e-6f) || !near(small, 0.25f, 1e-6f))
        return fail("halo split at half radius");
    sh4der_glow_halo(0.6f, 0.0f, &big, &small);
    if (!near(big, 0.6f, 1e-6f) || small != 0.0f)
        return fail("halo radius 0: all on the map");
    sh4der_glow_halo(0.6f, 1.0f, &big, &small);
    if (big != 0.0f || !near(small, 0.6f, 1e-6f))
        return fail("halo radius 1: all on the shrink");
    sh4der_glow_halo(0.8f, 0.3f, &big, &small);
    if (!near(big + small, 0.8f, 1e-6f))
        return fail("halo sums to the strength");
    return 0;
}

/* Checks the darken balance: a neutral scene keeps its mean, no map or a black frame gives no darken, and a bright map is capped. */
static int darken_balance(void) {
    /* neutral scene: frame mean F, map mean Mg. (1 - D) F + S Mg == F exactly when D is not capped. */
    const float F = 0.3f, Mg = 0.1f, S = 0.5f;
    const float D = sh4der_glow_darken(F, Mg, S);
    const float out = (1.0f - D) * F + S * Mg;
    if (!near(out, F, 1e-5f))
        return fail("darken keeps the mean");
    if (!near(D, 0.1666667f, 1e-5f))
        return fail("darken value");
    /* a frame with no bright texel: no darken */
    if (sh4der_glow_darken(F, 0.0f, S) != 0.0f)
        return fail("no map, no darken");
    /* a black frame: no darken (no divide) */
    if (sh4der_glow_darken(0.0f, Mg, S) != 0.0f)
        return fail("black frame");
    /* a very bright map over a dark frame: capped */
    if (sh4der_glow_darken(0.05f, 0.5f, 0.9f) != SH4DER_GLOW_DARKEN_MAX)
        return fail("darken cap");
    return 0;
}

/* Checks the mean luma of half white pixels against 0.5. */
static int mean_luma(void) {
    uint16_t px[4] = { 0xffff, 0xffff, 0, 0 };
    if (!near(sh4der_glow_mean_luma(px, 4), 0.5f, 0.01f))
        return fail("mean luma of half white");
    return 0;
}

/* Checks the ray scales and weights, and the ray mapping: the sun maps to itself, the map edge is a texel centre, and a scaled copy samples about the sun. */
static int rays(void) {
    int i;
    float prev = 1e9f;
    /* scales: copy 1 at 0.88 with step 0.12, decreasing */
    if (!near(sh4der_glow_ray_scale(1), 0.88f, 1e-6f) || !near(sh4der_glow_ray_scale(4), 0.52f, 1e-6f))
        return fail("ray scales");
    for (i = 1; i <= 6; i++) {
        const float w = sh4der_glow_ray_weight(i);
        if (!(w > 0.0f && w < prev))
            return fail("ray weights decay");
        prev = w;
    }
    if (!near(sh4der_glow_ray_weight(1), SH4DER_GLOW_RAY_WEIGHT, 1e-6f))
        return fail("first ray weight");
    /* the sun maps to itself for any scale: a corner on the sun reads the sun's texel */
    {
        float u, v, u0, v0;
        sh4der_glow_ray_uv(0.6f, 0.4f, 0.3f, 0.4f, 0.3f, &u, &v);
        sh4der_glow_ray_uv(1.0f, 0.4f, 0.3f, 0.4f, 0.3f, &u0, &v0);
        if (!near(u, u0, 1e-5f) || !near(v, v0, 1e-5f))
            return fail("the sun maps to itself");
        /* at the map's edge: the texel centre, never past the last cell */
        sh4der_glow_ray_uv(1.0f, 0.5f, 0.5f, 1.0f, 1.0f, &u, &v);
        if (!near(u, 79.5f / 128.0f, 1e-5f) || !near(v, 59.5f / 64.0f, 1e-5f))
            return fail("map edge texel centre");
        /* a scaled copy samples nearer the sun: a corner at the right edge, sun at the centre, s = 0.5 reads x = 0.75 */
        sh4der_glow_ray_uv(0.5f, 0.5f, 0.5f, 1.0f, 0.5f, &u, &v);
        if (!near(u, sh4der_glow_tex_(0.75f, SH4DER_GLOW_GRID_X, SH4DER_GLOW_TEX_W), 1e-5f))
            return fail("ray scale about the sun");
    }
    return 0;
}

/* Checks the sun and ray fades: full on screen, gone past the edge and reach, smooth just off screen, and the sun share clamped. */
static int fades(void) {
    float c;
    if (!near(sh4der_glow_sun_fade(0.5f, 0.5f), 1.0f, 1e-6f))
        return fail("sun on screen: no fade");
    if (!near(sh4der_glow_sun_fade(0.0f, 1.0f), 1.0f, 1e-6f))
        return fail("sun on the edge: no fade");
    if (sh4der_glow_sun_fade(0.5f, 1.0f + SH4DER_GLOW_SUN_EDGE + 0.01f) != 0.0f)
        return fail("sun past the edge: gone");
    c = sh4der_glow_sun_fade(0.5f, 1.0f + 0.5f * SH4DER_GLOW_SUN_EDGE);
    if (!(c > 0.0f && c < 1.0f))
        return fail("sun off screen: smooth");
    /* distance: full at the sun, gone past REACH */
    c = sh4der_glow_ray_colour(1, 0.5f, 0.5f, 0.5f, 0.5f, 1.0f, 1.0f);
    if (!near(c, SH4DER_GLOW_RAY_WEIGHT, 1e-5f))
        return fail("ray colour at the sun");
    c = sh4der_glow_ray_colour(1, 0.5f, 0.5f, 0.5f, 1.0f + SH4DER_GLOW_RAY_REACH, 1.0f, 1.0f);
    if (c != 0.0f)
        return fail("ray colour past reach");
    /* share: half lit halves the colour; over 1 clamps */
    c = sh4der_glow_ray_colour(1, 0.5f, 0.5f, 0.5f, 0.5f, 1.0f, 0.5f);
    if (!near(c, 0.5f * SH4DER_GLOW_RAY_WEIGHT, 1e-5f))
        return fail("ray colour by share");
    if (!near(sh4der_glow_ray_colour(1, 0.5f, 0.5f, 0.5f, 0.5f, 1.0f, 3.0f), SH4DER_GLOW_RAY_WEIGHT, 1e-5f))
        return fail("share clamps");
    return 0;
}

#define TEST_BIG_TEXELS   (SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H)
#define TEST_SMALL_TEXELS (SH4DER_GLOW_SMALL_TEX_W * SH4DER_GLOW_SMALL_TEX_H)
#define TEST_GRID_CELLS   (SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y)
#define TEST_SENTINEL     0xaaaau
#define TEST_LCG_MUL      1103515245u
#define TEST_LCG_ADD      12345u
#define TEST_LCG_SHIFT    16u
#define TEST_EASE_HALF_WHITE_OVER_BLACK 0x8410u   /* 16, 32, 16 per channel */

/* Fills n texels with a scrambled pattern, so neighbouring cells differ. */
static void fill_pattern(uint16_t *px, unsigned n, unsigned seed) {
    unsigned i;
    unsigned v = seed;

    for (i = 0; i < n; i++) {
        v = v * TEST_LCG_MUL + TEST_LCG_ADD;
        px[i] = (uint16_t)(v >> TEST_LCG_SHIFT);
    }
}

/* Checks the build against the cell rule: each grid cell's texel, eased toward the stage when
   keep is set, then the shrink of that map, and the mean of the cells. */
static int build_matches(unsigned keep) {
    static uint16_t grid[TEST_GRID_CELLS];
    static uint16_t stage[TEST_BIG_TEXELS];
    static uint16_t next[TEST_BIG_TEXELS];
    static uint16_t want[TEST_BIG_TEXELS];
    static uint16_t cells[TEST_GRID_CELLS];
    static uint16_t shrink_out[TEST_SMALL_TEXELS];
    static uint16_t shrink_want[TEST_SMALL_TEXELS];
    uint8_t lut[256];
    float mean;
    unsigned x, y, i;

    fill_pattern(grid, TEST_GRID_CELLS, 1u);
    fill_pattern(stage, TEST_BIG_TEXELS, 2u);
    sh4der_glow_lut(lut);
    for (y = 0; y < SH4DER_GLOW_GRID_Y; y++) {
        for (x = 0; x < SH4DER_GLOW_GRID_X; x++) {
            const unsigned c = y * SH4DER_GLOW_GRID_X + x;
            const unsigned m = y * SH4DER_GLOW_TEX_W + x;
            uint16_t t = sh4der_glow_texel(grid[c], lut);

            if (keep)
                t = sh4der_glow_ease(stage[m], t, keep);
            want[m] = t;
            cells[c] = t;
        }
    }
    sh4der_glow_shrink4(want, SH4DER_GLOW_TEX_W, shrink_want, SH4DER_GLOW_SMALL_TEX_W);
    mean = sh4der_glow_build_map(lut, grid, keep, stage, next, shrink_out);
    if (!near(mean, sh4der_glow_mean_luma(cells, TEST_GRID_CELLS), SH4DER_TEST_TOL))
        return fail("build: the mean is not the mean of the cells");
    for (y = 0; y < SH4DER_GLOW_GRID_Y; y++) {
        for (x = 0; x < SH4DER_GLOW_GRID_X; x++) {
            const unsigned m = y * SH4DER_GLOW_TEX_W + x;

            if (next[m] != want[m])
                return fail("build: a map texel differs from the cell rule");
        }
    }
    for (i = 0; i < TEST_SMALL_TEXELS; i++) {
        if (shrink_out[i] != shrink_want[i])
            return fail("build: the shrink differs from the shrink of the map");
    }
    return 0;
}

/* Checks that the build writes only the grid's corner of the map: the texels outside it keep
   their old values. */
static int build_leaves_rest(void) {
    static uint16_t grid[TEST_GRID_CELLS];
    static uint16_t next[TEST_BIG_TEXELS];
    static uint16_t shrink_out[TEST_SMALL_TEXELS];
    uint8_t lut[256];
    unsigned x, y;

    fill_pattern(grid, TEST_GRID_CELLS, 3u);
    for (y = 0; y < SH4DER_GLOW_TEX_H; y++) {
        for (x = 0; x < SH4DER_GLOW_TEX_W; x++)
            next[y * SH4DER_GLOW_TEX_W + x] = TEST_SENTINEL;
    }
    sh4der_glow_lut(lut);
    sh4der_glow_build_map(lut, grid, 0u, NULL, next, shrink_out);
    for (y = 0; y < SH4DER_GLOW_TEX_H; y++) {
        for (x = 0; x < SH4DER_GLOW_TEX_W; x++) {
            const int outside = x >= SH4DER_GLOW_GRID_X || y >= SH4DER_GLOW_GRID_Y;

            if (outside && next[y * SH4DER_GLOW_TEX_W + x] != TEST_SENTINEL)
                return fail("build wrote outside the grid");
        }
    }
    return 0;
}

/* Checks the ease by hand: half of a white texel kept over a black one gives 16, 32, 16 per
   channel, the value TEST_EASE_HALF_WHITE_OVER_BLACK, in the first and last cell. */
static int ease_half(void) {
    static uint16_t grid[TEST_GRID_CELLS];
    static uint16_t stage[TEST_BIG_TEXELS];
    static uint16_t next[TEST_BIG_TEXELS];
    static uint16_t shrink_out[TEST_SMALL_TEXELS];
    uint8_t lut[256];
    unsigned i;
    unsigned last = (SH4DER_GLOW_GRID_Y - 1) * SH4DER_GLOW_TEX_W + SH4DER_GLOW_GRID_X - 1;

    for (i = 0; i < TEST_BIG_TEXELS; i++)
        stage[i] = 0xffffu;
    sh4der_glow_lut(lut);
    sh4der_glow_build_map(lut, grid, 128u, stage, next, shrink_out);
    if (next[0] != TEST_EASE_HALF_WHITE_OVER_BLACK)
        return fail("ease: half of white over black is 0x8410");
    if (next[last] != TEST_EASE_HALF_WHITE_OVER_BLACK)
        return fail("ease: the last cell is eased the same way");
    return 0;
}

/* Checks the mean of an all-white grid (1) and of an all-black grid (0). */
static int build_extremes(void) {
    static uint16_t grid[TEST_GRID_CELLS];
    static uint16_t next[TEST_BIG_TEXELS];
    static uint16_t shrink_out[TEST_SMALL_TEXELS];
    uint8_t lut[256];
    unsigned i;

    sh4der_glow_lut(lut);
    for (i = 0; i < TEST_GRID_CELLS; i++)
        grid[i] = 0xffffu;
    if (!near(sh4der_glow_build_map(lut, grid, 0u, NULL, next, shrink_out), 1.0f,
              SH4DER_TEST_TOL))
        return fail("build: a white grid has mean 1");
    for (i = 0; i < TEST_GRID_CELLS; i++)
        grid[i] = 0u;
    if (!near(sh4der_glow_build_map(lut, grid, 0u, NULL, next, shrink_out), 0.0f,
              SH4DER_TEST_TOL))
        return fail("build: a black grid has mean 0");
    return 0;
}

/* The queued path, on a made-up channel. The fake video memory holds the two map textures and
   the two shrink textures, at the addresses below. The channel starts one piece when the queue
   allows it, copies the piece into fake_vram, and ends it, so each step moves one piece. */
#define FAKE_BASE    0xa5000000u
#define FAKE_BIG0    (FAKE_BASE + 0x00000u)
#define FAKE_BIG1    (FAKE_BASE + 0x10000u)
#define FAKE_SMALL0  (FAKE_BASE + 0x20000u)
#define FAKE_SMALL1  (FAKE_BASE + 0x30000u)
#define FAKE_SPARE   (FAKE_BASE + 0x38000u)
#define FAKE_BYTES   0x40000u
#define MAP_BYTES    (TEST_BIG_TEXELS * sizeof(uint16_t))
#define SHRINK_BYTES (TEST_SMALL_TEXELS * sizeof(uint16_t))

static uint8_t fake_vram[FAKE_BYTES] __attribute__((aligned(32)));
static uint8_t spare_ram[32] __attribute__((aligned(32)));
static uint64_t fake_clock;

/* The fake video memory at a fake address. */
static uint8_t *fake_at(uint32_t addr) {
    return fake_vram + (addr - FAKE_BASE);
}

/* The glow state as sh4der_glow_init leaves it, with the fake texture addresses. */
static void host_glow_setup(sh4der_glow_t *g) {
    memset(g, 0, sizeof *g);
    g->big[0] = (pvr_ptr_t)(uintptr_t)FAKE_BIG0;
    g->big[1] = (pvr_ptr_t)(uintptr_t)FAKE_BIG1;
    g->small[0] = (pvr_ptr_t)(uintptr_t)FAKE_SMALL0;
    g->small[1] = (pvr_ptr_t)(uintptr_t)FAKE_SMALL1;
    g->stage = g->big_ram[0];
    g->next = g->big_ram[1];
    g->stage_small = g->small_ram[0];
    g->next_small = g->small_ram[1];
    sh4der_glow_lut(g->lut);
}

/* The push the host tests give the glow code: the job goes on the test's own queue. */
static int push_on_queue(void *ctx, const sh4der_dmaq_job_t *job) {
    return sh4der_dmaq_push_job((sh4der_dmaq_t *)ctx, job);
}

/* One step of the made-up channel: starts the next piece if the queue allows it, copies the
   piece into fake_vram, and ends it. Returns 1 when a piece ran. */
static int channel_step(sh4der_dmaq_t *q) {
    sh4der_dmaq_piece_t p;

    fake_clock += 1u;
    if (!sh4der_dmaq_next(q, fake_clock, &p))
        return 0;
    memcpy(fake_at(p.vram), p.ram, p.bytes);
    sh4der_dmaq_ended(q, fake_clock + 1u);
    return 1;
}

/* Runs the channel until the queue has no piece it can start. */
static void channel_run(sh4der_dmaq_t *q) {
    while (channel_step(q))
        ;
}

/* The queue call returns with both copies waiting. Nothing is copied, and no done flag is set. */
static int queue_returns_at_once(void) {
    static sh4der_glow_t g;
    static sh4der_dmaq_t q;
    static uint16_t grid[TEST_GRID_CELLS];
    float mean;

    host_glow_setup(&g);
    sh4der_dmaq_reset(&q);
    memset(fake_vram, 0, sizeof fake_vram);
    fill_pattern(grid, TEST_GRID_CELLS, 5u);
    mean = sh4der_glow_build(&g, grid);
    if (sh4der_glow_queue_upload(&g, push_on_queue, &q, mean) != 0)
        return fail("queue: both copies were not queued");
    if (sh4der_dmaq_count(&q) != 2u)
        return fail("queue: the two jobs are not both waiting");
    if (g.big_done != 0 || g.small_done != 0)
        return fail("queue: a done flag is set before the copies ran");
    if (fake_at(FAKE_BIG1)[0] != 0 || fake_at(FAKE_SMALL1)[0] != 0)
        return fail("queue: a copy ran inside the call");
    if (sh4der_glow_queue_poll(&g, 0) != 1)
        return fail("queue: poll reports done before the copies ran");
    return 0;
}

/* The done flags are set as the channel ends each copy, as for any other queue job. Until a copy
   has ended, the draw keeps its textures, the buffers stay where they were, and the poll waits. */
static int done_like_other_jobs(void) {
    static sh4der_glow_t g;
    static sh4der_dmaq_t q;
    static uint16_t grid[TEST_GRID_CELLS];
    uint16_t *built;
    float mean;

    host_glow_setup(&g);
    sh4der_dmaq_reset(&q);
    memset(fake_vram, 0, sizeof fake_vram);
    fill_pattern(grid, TEST_GRID_CELLS, 6u);
    mean = sh4der_glow_build(&g, grid);
    built = g.next;
    if (sh4der_glow_queue_upload(&g, push_on_queue, &q, mean) != 0)
        return fail("done: both copies were not queued");
    /* The map is 16 KB, so it takes two pieces: after the first one, the map is not done. */
    if (!channel_step(&q))
        return fail("done: the first piece did not start");
    if (g.big_done != 0)
        return fail("done: the map reads done before its last piece");
    if (sh4der_glow_queue_poll(&g, q.piece != 0u) != 1)
        return fail("done: poll ends before the copies have ended");
    if (g.shown_big != 0 || g.mean != 0.0f || g.next != built)
        return fail("done: the draw or the buffers changed before the copy ended");
    while (channel_step(&q))
        ;
    if (g.big_done != 1 || g.small_done != 1)
        return fail("done: the copies did not report done");
    if (sh4der_glow_queue_poll(&g, q.piece != 0u) != 0)
        return fail("done: poll does not report both copies done");
    if (g.shown_big != 1 || g.shown_small != 1)
        return fail("done: the draw did not switch to the new textures");
    if (!near(g.mean, mean, SH4DER_TEST_TOL))
        return fail("done: the mean did not come with the map");
    if (g.stage != built)
        return fail("done: the built map is not the one the draw uses");
    if (memcmp(fake_at(FAKE_BIG1), built, MAP_BYTES) != 0)
        return fail("done: video memory does not hold the built map");
    return 0;
}

/* Jobs wait while the queue is paused, and run once it is resumed. */
static int waits_through_pause(void) {
    static sh4der_glow_t g;
    static sh4der_dmaq_t q;
    static uint16_t grid[TEST_GRID_CELLS];
    float mean;

    host_glow_setup(&g);
    sh4der_dmaq_reset(&q);
    memset(fake_vram, 0, sizeof fake_vram);
    fill_pattern(grid, TEST_GRID_CELLS, 7u);
    mean = sh4der_glow_build(&g, grid);
    sh4der_dmaq_pause_count(&q);
    if (sh4der_glow_queue_upload(&g, push_on_queue, &q, mean) != 0)
        return fail("pause: the queue refused the jobs");
    channel_run(&q);
    if (sh4der_dmaq_count(&q) != 2u || fake_at(FAKE_BIG1)[0] != 0)
        return fail("pause: a job ran while the queue was paused");
    if (sh4der_glow_queue_poll(&g, 0) != 1)
        return fail("pause: poll reports done while the queue is paused");
    if (sh4der_dmaq_resume_count(&q) != 1)
        return fail("pause: the gate did not open on resume");
    channel_run(&q);
    if (sh4der_glow_queue_poll(&g, 0) != 0)
        return fail("pause: the jobs did not finish after resume");
    return 0;
}

/* The draw keeps the texture it uses while the next copy fills the other one. */
static int draw_keeps_old_texture(void) {
    static sh4der_glow_t g;
    static sh4der_dmaq_t q;
    static uint16_t grid[TEST_GRID_CELLS];
    static uint8_t in_use[MAP_BYTES];
    float mean;

    host_glow_setup(&g);
    sh4der_dmaq_reset(&q);
    memset(fake_vram, 0, sizeof fake_vram);
    /* First map: it goes into texture 0, and the draw switches to it. */
    fill_pattern(grid, TEST_GRID_CELLS, 8u);
    mean = sh4der_glow_build(&g, grid);
    if (sh4der_glow_queue_upload(&g, push_on_queue, &q, mean) != 0)
        return fail("draw: the first upload was not queued");
    channel_run(&q);
    if (sh4der_glow_queue_poll(&g, 0) != 0 || g.shown_big != 1)
        return fail("draw: the first map did not switch in");
    /* Second map: it goes into texture 0 while the draw uses texture 1. */
    memcpy(in_use, fake_at(FAKE_BIG1), MAP_BYTES);
    fill_pattern(grid, TEST_GRID_CELLS, 9u);
    mean = sh4der_glow_build(&g, grid);
    if (sh4der_glow_queue_upload(&g, push_on_queue, &q, mean) != 0)
        return fail("draw: the second upload was not queued");
    if (!channel_step(&q))
        return fail("draw: the copy did not start");
    if (memcmp(fake_at(FAKE_BIG1), in_use, MAP_BYTES) != 0)
        return fail("draw: the texture in use changed while its copy was pending");
    if (g.shown_big != 1)
        return fail("draw: the draw switched before the copy ended");
    channel_run(&q);
    if (sh4der_glow_queue_poll(&g, 0) != 0 || g.shown_big != 0)
        return fail("draw: the second map did not switch in");
    if (memcmp(fake_at(FAKE_BIG0), g.stage, MAP_BYTES) != 0)
        return fail("draw: texture 0 does not hold the second map");
    return 0;
}

/* A copy that fails keeps the texture the draw uses, and the copy that went in is switched in.
   While the channel is busy after a failure, the poll keeps waiting. */
static int failed_copy_keeps_picture(void) {
    static sh4der_glow_t g;
    static sh4der_dmaq_t q;
    static uint16_t grid[TEST_GRID_CELLS];
    float mean;

    host_glow_setup(&g);
    sh4der_dmaq_reset(&q);
    memset(fake_vram, 0, sizeof fake_vram);
    fill_pattern(grid, TEST_GRID_CELLS, 10u);
    mean = sh4der_glow_build(&g, grid);
    if (sh4der_glow_queue_upload(&g, push_on_queue, &q, mean) != 0)
        return fail("failed: both copies were not queued");
    /* The map copy fails before it moves anything. The shrink copy then runs and ends. */
    sh4der_dmaq_finish_(&q, -1);
    channel_run(&q);
    if (g.big_done != -1 || g.small_done != 1)
        return fail("failed: the done flags are not failed and copied");
    if (sh4der_glow_queue_poll(&g, 1) != 1)
        return fail("failed: poll ends while the channel is busy");
    if (sh4der_glow_queue_poll(&g, 0) != -1)
        return fail("failed: poll does not report the failure");
    if (g.shown_big != 0)
        return fail("failed: the failed map texture was switched in");
    if (g.shown_small != 1)
        return fail("failed: the shrink that went in was not switched in");
    if (g.mean != 0.0f)
        return fail("failed: the mean changed for a map that did not go in");
    return 0;
}

/* A halted queue refuses both jobs: nothing is queued, and the poll reports nothing pending. */
static int refused_when_halted(void) {
    static sh4der_glow_t g;
    static sh4der_dmaq_t q;
    static uint16_t grid[TEST_GRID_CELLS];

    host_glow_setup(&g);
    sh4der_dmaq_reset(&q);
    q.halted = 1u;
    fill_pattern(grid, TEST_GRID_CELLS, 11u);
    sh4der_glow_build(&g, grid);
    if (sh4der_glow_queue_upload(&g, push_on_queue, &q, 0.5f) != -1)
        return fail("refused: a halted queue took the jobs");
    if (g.queued)
        return fail("refused: an upload is marked pending");
    if (sh4der_glow_queue_poll(&g, 0) != 0)
        return fail("refused: poll reports a pending upload");
    return 0;
}

/* With room for one job only, the map copy gets in and the shrink copy is refused. The poll then
   reports the failure, and only the map texture is switched in. */
static int only_map_got_in(void) {
    static sh4der_glow_t g;
    static sh4der_dmaq_t q;
    static uint16_t grid[TEST_GRID_CELLS];
    sh4der_dmaq_job_t spare;
    float mean;
    unsigned i;

    host_glow_setup(&g);
    sh4der_dmaq_reset(&q);
    memset(fake_vram, 0, sizeof fake_vram);
    memset(&spare, 0, sizeof spare);
    spare.dir = SH4DER_DMAQ_UP;
    spare.vram = FAKE_SPARE;
    spare.ram = spare_ram;
    spare.bytes = 32u;
    for (i = 0; i < SH4DER_DMAQ_SLOTS - 1u; i++)
        if (sh4der_dmaq_push_job(&q, &spare) < 0)
            return fail("refused: the ring took fewer jobs than it has slots");
    fill_pattern(grid, TEST_GRID_CELLS, 12u);
    mean = sh4der_glow_build(&g, grid);
    if (sh4der_glow_queue_upload(&g, push_on_queue, &q, mean) != -1)
        return fail("refused: both copies were queued into one slot");
    if (!g.queued)
        return fail("refused: the map copy was not queued");
    channel_run(&q);
    if (sh4der_glow_queue_poll(&g, 0) != -1)
        return fail("refused: poll does not report the failure");
    if (g.shown_big != 1)
        return fail("refused: the map copy that went in was not switched in");
    if (g.shown_small != 0)
        return fail("refused: the refused shrink was switched in");
    return 0;
}

/* The texture a map index names: 0 or 1. */
static uint32_t big_at(unsigned index) {
    return index ? FAKE_BIG1 : FAKE_BIG0;
}

static uint32_t small_at(unsigned index) {
    return index ? FAKE_SMALL1 : FAKE_SMALL0;
}

/* The console loop, frame by frame, on the made-up channel. Each copy runs in the gap after its
   frame, so the next frame's poll sees it done. Frame f draws the texture f & 1 and holds the map
   queued in frame f - 1; frame 0 draws the cleared texture 0. The copy fills the texture the draw
   is not using. */
static int frame_sequence(void) {
    static sh4der_glow_t g;
    static sh4der_dmaq_t q;
    static uint16_t grid[TEST_GRID_CELLS];
    static uint16_t expect_big[4][TEST_BIG_TEXELS];
    static uint16_t expect_small[4][TEST_SMALL_TEXELS];
    static const uint16_t zero_big[TEST_BIG_TEXELS];
    static const uint16_t zero_small[TEST_SMALL_TEXELS];
    unsigned f;

    host_glow_setup(&g);
    sh4der_dmaq_reset(&q);
    memset(fake_vram, 0, sizeof fake_vram);
    for (f = 0u; f < 4u; f++) {
        const uint16_t *want_big = f == 0u ? zero_big : expect_big[f - 1u];
        const uint16_t *want_small = f == 0u ? zero_small : expect_small[f - 1u];
        unsigned draw;
        float mean;

        if (sh4der_glow_queue_poll(&g, q.piece != 0u) != 0)
            return fail("sequence: the poll at a frame start is not 0");
        draw = g.shown_big;
        if (draw != (f & 1u) || g.shown_small != draw)
            return fail("sequence: the frame draws the wrong texture");
        if (memcmp(fake_at(big_at(draw)), want_big, MAP_BYTES) != 0 ||
            memcmp(fake_at(small_at(draw)), want_small, SHRINK_BYTES) != 0)
            return fail("sequence: the drawn texture does not hold the map of the frame before");
        fill_pattern(grid, TEST_GRID_CELLS, 20u + f);
        mean = sh4der_glow_build(&g, grid);
        memcpy(expect_big[f], g.next, MAP_BYTES);
        memcpy(expect_small[f], g.next_small, SHRINK_BYTES);
        if (sh4der_glow_queue_upload(&g, push_on_queue, &q, mean) != 0)
            return fail("sequence: the upload was not queued");
        channel_run(&q);
        if (memcmp(fake_at(big_at(draw ^ 1u)), expect_big[f], MAP_BYTES) != 0 ||
            memcmp(fake_at(small_at(draw ^ 1u)), expect_small[f], SHRINK_BYTES) != 0)
            return fail("sequence: the copy did not fill the texture the draw is not using");
    }
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    int bad = 0;
    bad |= threshold_table();
    bad |= texel_pack();
    bad |= shrink();
    bad |= halo_split();
    bad |= darken_balance();
    bad |= mean_luma();
    bad |= rays();
    bad |= fades();
    bad |= build_matches(0u);
    bad |= build_matches(128u);
    bad |= build_leaves_rest();
    bad |= ease_half();
    bad |= build_extremes();
    bad |= queue_returns_at_once();
    bad |= done_like_other_jobs();
    bad |= waits_through_pause();
    bad |= draw_keeps_old_texture();
    bad |= failed_copy_keeps_picture();
    bad |= refused_when_halted();
    bad |= only_map_got_in();
    bad |= frame_sequence();
    if (bad)
        return 1;
    printf("glow_test: ok\n");
    return 0;
}
