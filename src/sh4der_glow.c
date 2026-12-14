/* SH4DER-PVR: the glow effect, the map copies and the draw code

   sh4der_glow.c
   Wiki page: wiki/effects/glow.md
   Maturity: wiki/features.md
   The effect: makes bright things spill light. Lamps and the sun bleed a soft
     glow over what is round them, and the sun throws streaks of light across
     the screen (god rays).
   Developed for: the sun and the lamps in a first-person shooter.
   Use it for: sun rays through a window or between trees, glowing lamps, neon
     signs, lava, head lamps at night, a white-hot explosion.

   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
*/

#include <string.h>
#include <ksma_fill.h>
#include "../include/sh4der_glow.h"
#include "../include/sh4der_pvrx.h"

/* Bytes in each texture: 16-bit texels, two bytes each. */
#define GLOW_TEXEL_BYTES 2u
#define GLOW_BIG_BYTES   (SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * GLOW_TEXEL_BYTES)
#define GLOW_SMALL_BYTES (SH4DER_GLOW_SMALL_TEX_W * SH4DER_GLOW_SMALL_TEX_H * GLOW_TEXEL_BYTES)

/* The buffer that was built becomes what the texture holds; the old one is built over next. */
static void glow_swap(uint16_t **stage, uint16_t **next) {
    uint16_t *const built = *next;

    *next = *stage;
    *stage = built;
}

/* Builds the map and its shrink into the buffers next and next_small. No texture is touched.
   Returns the map's mean luma. */
float sh4der_glow_build(sh4der_glow_t *g,
                        const uint16_t grid[SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y]) {
    return sh4der_glow_build_map(g->lut, grid, g->keep, g->stage, g->next, g->next_small);
}

/* Fills one transfer job: RAM `ram` into the texture `dst`, `bytes` long, with its done flag. */
static void glow_job(sh4der_dmaq_job_t *job, pvr_ptr_t dst, const uint16_t *ram,
                     uint32_t bytes, volatile int32_t *done) {
    job->dir = SH4DER_DMAQ_UP;
    job->vram = (uint32_t)(uintptr_t)dst;
    job->ram = (void *)(uintptr_t)ram;
    job->bytes = bytes;
    job->area = SH4DER_PVRX_AREA_64;
    job->done = done;
    job->cb = NULL;
    job->arg = NULL;
}

/* The queued path, see sh4der_glow.h. The two jobs go in order: the map, then the shrink. Each
   copy fills the texture the draw is not using. */
int sh4der_glow_queue_upload(sh4der_glow_t *g, sh4der_glow_push_t push, void *ctx, float mean) {
    sh4der_dmaq_job_t map_job;
    sh4der_dmaq_job_t shrink_job;

    if (!g || !push || g->queued)
        return -1;
    glow_job(&map_job, g->big[g->shown_big ^ 1u], g->next, GLOW_BIG_BYTES, &g->big_done);
    glow_job(&shrink_job, g->small[g->shown_small ^ 1u], g->next_small, GLOW_SMALL_BYTES,
             &g->small_done);
    if (push(ctx, &map_job) < 0)
        return -1;
    g->queued = 1;
    g->queued_mean = mean;
    if (push(ctx, &shrink_job) < 0) {
        /* The shrink copy is not queued. Count it as failed, so the poll does not wait for it. */
        g->small_done = -1;
        return -1;
    }
    return 0;
}

/* The queued path, see sh4der_glow.h. Once both copies have ended, each copy that went in
   becomes the texture the draw uses, and its buffer swaps with the stage. */
int sh4der_glow_queue_poll(sh4der_glow_t *g, int channel_busy) {
    int map_ok;
    int shrink_ok;

    if (!g || !g->queued)
        return 0;
    if (g->big_done == 0 || g->small_done == 0)
        return 1;
    map_ok = g->big_done == 1;
    shrink_ok = g->small_done == 1;
    /* A failed copy may still read its RAM buffer until the channel is idle. */
    if (!(map_ok && shrink_ok) && channel_busy)
        return 1;
    g->queued = 0;
    if (map_ok) {
        g->shown_big ^= 1u;
        glow_swap(&g->stage, &g->next);
        g->mean = g->queued_mean;
    }
    if (shrink_ok) {
        g->shown_small ^= 1u;
        glow_swap(&g->stage_small, &g->next_small);
    }
    if (map_ok && shrink_ok)
        return 0;
    return -1;
}

#ifdef _arch_dreamcast

#include <ksma_sqsend.h>

/* One quad: four vertices at (x, y), w by h, depth z, with per-corner texture coordinates u and v
   and colour argb. Sent through the store queues (ksma_sqsend.h). The caller passes the header. */
static void glow_quad(const pvr_poly_hdr_t *hdr, float x, float y, float w, float h, float z,
                      const float u[4], const float v[4], const uint32_t argb[4]) {
    uint32_t sq = ksma_sqsend_begin();
    int q;
    sq = ksma_sqsend_hdr(sq, hdr);
    for (q = 0; q < 4; q++) {
        const uint32_t flags = q == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        sq = ksma_sqsend_vtx(sq, flags, x + ((q & 1) ? w : 0.0f), y + ((q & 2) ? h : 0.0f), z,
                             u[q], v[q], argb[q]);
    }
    ksma_sqsend_end(sq);
}

/* The game's transfer queue. sh4der_dmaq_push also starts the channel when it is idle. */
static int push_static(void *ctx, const sh4der_dmaq_job_t *job) {
    (void)ctx;
    return sh4der_dmaq_push(job);
}

int sh4der_glow_queue_upload_static(sh4der_glow_t *g, float mean) {
    return sh4der_glow_queue_upload(g, push_static, NULL, mean);
}

int sh4der_glow_queue_poll_static(sh4der_glow_t *g) {
    return sh4der_glow_queue_poll(g, sh4der_dmaq_channel_busy());
}

/* Frees the four glow textures and clears the pointers. Safe after a failed init. */
void sh4der_glow_free(sh4der_glow_t *g) {
    unsigned i;

    for (i = 0; i < 2u; i++) {
        if (g->big[i])
            pvr_mem_free(g->big[i]);
        if (g->small[i])
            pvr_mem_free(g->small[i]);
        g->big[i] = NULL;
        g->small[i] = NULL;
    }
}

/* Compiles a glow texture header for the translucent list: RGB565 linear texture, bilinear
   filter, no culling, depth always passes with no write, ADD blend (ONE / ONE), texture
   coordinates clamped. */
static void glow_header_txr(pvr_poly_hdr_t *hdr, pvr_ptr_t tex, int w, int h) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, w, h,
                     tex, PVR_FILTER_BILINEAR);
    c.txr.env = PVR_TXRENV_MODULATE;   /* texel x vertex colour: the colour is the layer's weight */
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.fog_type = PVR_FOG_DISABLE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_ONE;
    c.blend.dst = PVR_BLEND_ONE;   /* ADD */
    c.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(hdr, &c);
}

/* Allocates the two big and the two small glow textures, fills the lookup table, and compiles
   a header for each texture and the darken header. Returns 0, and frees what it took, when
   allocation fails. Call once at setup. */
int sh4der_glow_init(sh4der_glow_t *g) {
    pvr_poly_cxt_t c;
    unsigned i;

    KSMA_ZERO_OBJECT(g);
    for (i = 0; i < 2u; i++) {
        g->big[i] = pvr_mem_malloc(GLOW_BIG_BYTES);
        g->small[i] = pvr_mem_malloc(GLOW_SMALL_BYTES);
    }
    if (!g->big[0] || !g->big[1] || !g->small[0] || !g->small[1]) {
        sh4der_glow_free(g);
        return 0;
    }
    for (i = 0; i < 2u; i++) {
        sh4der_pvrx_txr_clear(g->big[i], GLOW_BIG_BYTES);
        sh4der_pvrx_txr_clear(g->small[i], GLOW_SMALL_BYTES);
        glow_header_txr(&g->hdr_big[i], g->big[i], SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);
        glow_header_txr(&g->hdr_small[i], g->small[i], SH4DER_GLOW_SMALL_TEX_W,
                        SH4DER_GLOW_SMALL_TEX_H);
    }
    g->stage = g->big_ram[0];
    g->next = g->big_ram[1];
    g->stage_small = g->small_ram[0];
    g->next_small = g->small_ram[1];
    sh4der_glow_lut(g->lut);
    /* MULTIPLY: frame x colour (src ZERO, dst DESTCOLOR). */
    pvr_poly_cxt_col(&c, PVR_LIST_TR_POLY);
    c.gen.culling = PVR_CULLING_NONE;
    c.gen.fog_type = PVR_FOG_DISABLE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    c.blend.src = PVR_BLEND_ZERO;
    c.blend.dst = PVR_BLEND_DESTCOLOR;
    pvr_poly_compile(&g->hdr_darken, &c);
    return 1;
}

/* The blocking path, see sh4der_glow.h. Each copy goes by PVR-DMA into the texture the draw is
   not using. Only a copy that ended switches the draw to its texture and moves its buffer on,
   so the stage always matches what the draw uses. */
int sh4der_glow_upload(sh4der_glow_t *g,
                       const uint16_t grid[SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y],
                       float *map_mean) {
    float mean;
    int rc = 0;

    if (!g || !grid || !g->big[0] || !g->small[0] || g->queued)
        return -1;
    mean = sh4der_glow_build(g, grid);
    if (sh4der_pvrx_txr_upload(g->big[g->shown_big ^ 1u], g->next, GLOW_BIG_BYTES) == 0) {
        g->shown_big ^= 1u;
        glow_swap(&g->stage, &g->next);
        g->mean = mean;
    } else {
        rc = -1;
    }
    if (sh4der_pvrx_txr_upload(g->small[g->shown_small ^ 1u], g->next_small,
                               GLOW_SMALL_BYTES) == 0) {
        g->shown_small ^= 1u;
        glow_swap(&g->stage_small, &g->next_small);
    } else {
        rc = -1;
    }
    if (map_mean)
        *map_mean = g->mean;
    return rc;
}

/* Draws the wide halo over the rectangle, in the translucent list. First, if darken > 0, a
   multiply layer of 1 - darken at depth z. Then the big map at weight big, at z + 0.25, and the
   small shrink at weight small, at z + 0.5. Both ADD. radius splits strength between the two
   (sh4der_glow_halo). A layer with weight 0 is skipped. */
void sh4der_glow_draw_halo(const sh4der_glow_t *g, float x, float y, float w, float h, float z,
                           float strength, float radius, float darken) {
    static const float cu[4] = { 0.0f, 1.0f, 0.0f, 1.0f };
    static const float cv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    float u[4], v[4], big, small;
    uint32_t col[4];
    int q;
    if (darken > 0.0f) {
        const uint32_t m = sh4der_glow_argb(1.0f - darken);
        for (q = 0; q < 4; q++)
            col[q] = m;
        glow_quad(&g->hdr_darken, x, y, w, h, z, cu, cv, col);
    }
    sh4der_glow_halo(strength, radius, &big, &small);
    if (big > 0.0f) {
        for (q = 0; q < 4; q++) {
            /* s = 1: the plain map. */
            sh4der_glow_ray_uv(1.0f, 0.5f, 0.5f, cu[q], cv[q], &u[q], &v[q]);
            col[q] = sh4der_glow_argb(big);
        }
        /* Use the map's own texture coordinates (80 x 60 cells of 128 x 64), not 0..1: with
           0..1 the glow shrinks toward the top left. */
        glow_quad(&g->hdr_big[g->shown_big], x, y, w, h, z + 0.25f, u, v, col);
    }
    if (small > 0.0f) {
        /* The shrink covers the same frame: its own texel mapping (20 x 15 cells in 32 x 16). */
        for (q = 0; q < 4; q++) {
            u[q] = sh4der_glow_tex_(cu[q], SH4DER_GLOW_SMALL_X, SH4DER_GLOW_SMALL_TEX_W);
            v[q] = sh4der_glow_tex_(cv[q], SH4DER_GLOW_SMALL_Y, SH4DER_GLOW_SMALL_TEX_H);
            col[q] = sh4der_glow_argb(small);
        }
        glow_quad(&g->hdr_small[g->shown_small], x, y, w, h, z + 0.5f, u, v, col);
    }
}

/* One copy of the map over the rectangle (x, y, w, h in pixels, depth z), scaled by s about the
   point (su, sv) in 0..1 screen space. It is drawn as a SH4DER_GLOW_MESH_X x _Y grid of strips in
   the translucent list, with the big map's header, which is ADD. The fade is computed per vertex
   from its own distance from the sun, so a sun in the middle of the screen keeps its rays (four
   corners alone gave only the corners' fade, which is about none there). i is the ray copy's
   number (1..6), which sets its weight through sh4der_glow_ray_colour with sun_fade (0..1, sun on
   screen) and share (0..1, how much of the sun is visible). i = 0 means a shaft copy, whose every
   vertex gets the flat colour `flat` (0..1). */
static void glow_copy(const sh4der_glow_t *g, float x, float y, float w, float h, float z,
                      float s, float su, float sv, int i, float sun_fade, float share,
                      float flat) {
    int gx, gy, k;
    uint32_t sq = ksma_sqsend_begin();
    for (gy = 0; gy < SH4DER_GLOW_MESH_Y; gy++) {
        sq = ksma_sqsend_hdr(sq, &g->hdr_big[g->shown_big]);
        for (gx = 0; gx <= SH4DER_GLOW_MESH_X; gx++)
            for (k = 0; k < 2; k++) {
                const float cu = (float)gx * (1.0f / (float)SH4DER_GLOW_MESH_X);
                const float cv = (float)(gy + k) * (1.0f / (float)SH4DER_GLOW_MESH_Y);
                const uint32_t flags = gx == SH4DER_GLOW_MESH_X && k == 1
                                           ? PVR_CMD_VERTEX_EOL
                                           : PVR_CMD_VERTEX;
                const float level =
                    i ? sh4der_glow_ray_colour(i, su, sv, cu, cv, sun_fade, share) : flat;
                float tu, tv;
                sh4der_glow_ray_uv(s, su, sv, cu, cv, &tu, &tv);
                sq = ksma_sqsend_vtx(sq, flags, x + cu * w, y + cv * h, z, tu, tv,
                                     sh4der_glow_argb(level));
            }
    }
    ksma_sqsend_end(sq);
}

/* Adds rays from the sun at (su, sv), its position in the map. rays is clamped to 1 .. 6. Ray
   copy i is at depth z + 0.05 i and scaled by sh4der_glow_ray_scale(i). Each copy's weight comes
   from the sun's fade and share. Draws nothing when sun_fade x share is 0 or below (sun off
   screen or unlit). Translucent list. */
void sh4der_glow_draw_rays(const sh4der_glow_t *g, float x, float y, float w, float h, float z,
                           float su, float sv, float share, int rays) {
    const float sun_fade = sh4der_glow_sun_fade(su, sv);
    int i;
    if (rays < 1)
        rays = 1;
    if (rays > 6)
        rays = 6;
    /* Sun off screen or unlit: nothing to add. */
    if (!(sun_fade * share > 0.0f))
        return;
    for (i = 1; i <= rays; i++)
        glow_copy(g, x, y, w, h, z + 0.05f * (float)i, sh4der_glow_ray_scale(i), su, sv, i,
                  sun_fade, share, 0.0f);
}

/* Adds one shaft copy at scale about (au, av). Its flat colour is set by weight, clamped to
   0..1. Draws nothing when weight is 0 or below. Translucent list, ADD. */
void sh4der_glow_draw_shaft(const sh4der_glow_t *g, float x, float y, float w, float h, float z,
                            float au, float av, float scale, float weight) {
    if (!(weight > 0.0f))
        return;
    glow_copy(g, x, y, w, h, z, scale, au, av, 0, 0.0f, 0.0f, sh4der_sat_(weight));
}

#endif /* _arch_dreamcast */
