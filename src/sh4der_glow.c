/* SH4DER-PVR: the glow effect, Dreamcast draw code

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

#ifdef _arch_dreamcast

#include <ksma_sqsend.h>
#include "../include/sh4der_pvrx.h"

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

/* Frees both glow textures and clears the pointers. Safe after a failed init. */
void sh4der_glow_free(sh4der_glow_t *g) {
    if (g->big) pvr_mem_free(g->big);
    if (g->small) pvr_mem_free(g->small);
    g->big = g->small = NULL;
}

/* Compiles a glow texture header for the translucent list: RGB565 linear texture, bilinear filter, no culling, depth always passes with
   no write, ADD blend (ONE / ONE), texture coordinates clamped. */
static void glow_header_txr(pvr_poly_hdr_t *hdr, pvr_ptr_t tex, int w, int h) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, w, h, tex, PVR_FILTER_BILINEAR);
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

/* Allocates the big and small glow textures, fills the lookup table, and compiles the two texture headers and the darken header.
   Returns 0, and frees what it took, when allocation fails. Call once at setup. */
int sh4der_glow_init(sh4der_glow_t *g) {
    pvr_poly_cxt_t c;
    KSMA_ZERO_OBJECT(g);
    g->big = pvr_mem_malloc(SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * 2);
    g->small = pvr_mem_malloc(SH4DER_GLOW_SMALL_TEX_W * SH4DER_GLOW_SMALL_TEX_H * 2);
    if (!g->big || !g->small) {
        sh4der_glow_free(g);
        return 0;
    }
    sh4der_pvrx_txr_clear(g->big, SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * 2);
    sh4der_pvrx_txr_clear(g->small, SH4DER_GLOW_SMALL_TEX_W * SH4DER_GLOW_SMALL_TEX_H * 2);
    g->stage = g->big_ram[0];
    g->next = g->big_ram[1];
    g->stage_small = g->small_ram[0];
    g->next_small = g->small_ram[1];
    sh4der_glow_lut(g->lut);
    glow_header_txr(&g->hdr_big, g->big, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H);
    glow_header_txr(&g->hdr_small, g->small, SH4DER_GLOW_SMALL_TEX_W, SH4DER_GLOW_SMALL_TEX_H);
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

#define GLOW_GRID_CELLS (SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y)

/* The buffer that was built becomes what the texture holds; the old one is built over next. */
static void glow_swap(uint16_t **stage, uint16_t **next) {
    uint16_t *const built = *next;

    *next = *stage;
    *stage = built;
}

/* The new map for one cell, eased toward the old texel per channel when keep is set. */
static uint16_t glow_eased(uint16_t old, uint16_t t, unsigned keep) {
    const unsigned o = old;
    const unsigned n = 256u - keep;
    const unsigned r = ((((o >> 11) & 31u) * keep + ((t >> 11) & 31u) * n + 128u) >> 8);
    const unsigned gr = ((((o >> 5) & 63u) * keep + ((t >> 5) & 63u) * n + 128u) >> 8);
    const unsigned b = (((o & 31u) * keep + (t & 31u) * n + 128u) >> 8);

    return (uint16_t)(r << 11 | gr << 5 | b);
}

/* Per frame. grid holds GRID_X x GRID_Y RGB565 luma samples, converted through the
   lookup table. When keep is set, each channel keeps keep / 256 of the old texel and
   takes the rest from the new one. Builds the next big map and its shrink in RAM, then
   copies each into video memory by PVR-DMA (sh4der_pvrx_txr_upload). Only a copy that
   ended moves its stage on, by swapping buffer pointers, so the stage always matches
   the texture. *map_mean gets the mean luma of the big map in video memory. Returns 0
   when both copies ended, -1 when one was refused or an argument is NULL. Call once per
   frame, between scenes (see sh4der_glow.h). */
int sh4der_glow_upload(sh4der_glow_t *g,
                       const uint16_t grid[SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y],
                       float *map_mean) {
    const uint32_t big_bytes = SH4DER_GLOW_TEX_W * SH4DER_GLOW_TEX_H * 2;
    const uint32_t small_bytes = SH4DER_GLOW_SMALL_TEX_W * SH4DER_GLOW_SMALL_TEX_H * 2;
    unsigned long sum = 0;
    int rc = 0;
    unsigned x, y;

    if (!g || !grid || !g->big || !g->small)
        return -1;
    for (y = 0; y < SH4DER_GLOW_GRID_Y; y++)
        for (x = 0; x < SH4DER_GLOW_GRID_X; x++) {
            const unsigned i = y * SH4DER_GLOW_TEX_W + x;
            uint16_t t = sh4der_glow_texel(grid[y * SH4DER_GLOW_GRID_X + x], g->lut);

            if (g->keep)
                t = glow_eased(g->stage[i], t, g->keep);
            g->next[i] = t;
            sum += sh4der_glow_luma8_(t);
        }
    sh4der_glow_shrink4(g->next, SH4DER_GLOW_TEX_W, g->next_small, SH4DER_GLOW_SMALL_TEX_W);
    if (sh4der_pvrx_txr_upload(g->big, g->next, big_bytes) == 0) {
        glow_swap(&g->stage, &g->next);
        g->mean = sh4der_div_((float)sum, 255.0f * (float)GLOW_GRID_CELLS);
    } else {
        rc = -1;
    }
    if (sh4der_pvrx_txr_upload(g->small, g->next_small, small_bytes) == 0)
        glow_swap(&g->stage_small, &g->next_small);
    else
        rc = -1;
    if (map_mean)
        *map_mean = g->mean;
    return rc;
}

/* Draws the wide halo over the rectangle, in the translucent list. First, if darken > 0, a multiply layer of 1 - darken at depth z.
   Then the big map at weight big, at z + 0.25, and the small shrink at weight small, at z + 0.5. Both ADD. radius splits strength
   between the two (sh4der_glow_halo). A layer with weight 0 is skipped. */
void sh4der_glow_draw_halo(const sh4der_glow_t *g, float x, float y, float w, float h, float z, float strength, float radius, float darken) {
    static const float cu[4] = { 0.0f, 1.0f, 0.0f, 1.0f }, cv[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
    float u[4], v[4], big, small;
    uint32_t col[4];
    int q;
    if (darken > 0.0f) {
        const uint32_t m = sh4der_glow_argb(1.0f - darken);
        for (q = 0; q < 4; q++) col[q] = m;
        glow_quad(&g->hdr_darken, x, y, w, h, z, cu, cv, col);
    }
    sh4der_glow_halo(strength, radius, &big, &small);
    if (big > 0.0f) {
        for (q = 0; q < 4; q++) {
            sh4der_glow_ray_uv(1.0f, 0.5f, 0.5f, cu[q], cv[q], &u[q], &v[q]);   /* s = 1: the plain map */
            col[q] = sh4der_glow_argb(big);
        }
        glow_quad(&g->hdr_big, x, y, w, h, z + 0.25f, u, v, col);   /* Use the map's own texture coordinates (80 x 60 cells of 128 x 64), not 0..1: with 0..1 the glow shrinks toward the top left. */
    }
    if (small > 0.0f) {
        /* The shrink covers the same frame: its own texel mapping (20 x 15 cells in 32 x 16). */
        for (q = 0; q < 4; q++) {
            u[q] = sh4der_glow_tex_(cu[q], SH4DER_GLOW_SMALL_X, SH4DER_GLOW_SMALL_TEX_W);
            v[q] = sh4der_glow_tex_(cv[q], SH4DER_GLOW_SMALL_Y, SH4DER_GLOW_SMALL_TEX_H);
            col[q] = sh4der_glow_argb(small);
        }
        glow_quad(&g->hdr_small, x, y, w, h, z + 0.5f, u, v, col);
    }
}

/* One copy of the map over the rectangle (x, y, w, h in pixels, depth z), scaled by s about the point (su, sv) in 0..1 screen
   space, drawn as a SH4DER_GLOW_MESH_X x _Y grid of strips in the translucent list with the big map's header, which is ADD.
   The fade is computed per vertex from its own distance from the sun, so a sun in the middle of the screen keeps its rays
   (four corners alone gave only the corners' fade, which is about none there).
   i is the ray copy's number (1..6), which sets its weight through sh4der_glow_ray_colour with sun_fade (0..1, sun on screen)
   and share (0..1, how much of the sun is visible); i = 0 means a shaft copy, whose every vertex gets the flat colour `flat` (0..1). */
static void glow_copy(const sh4der_glow_t *g, float x, float y, float w, float h, float z, float s, float su, float sv, int i, float sun_fade, float share, float flat) {
    int gx, gy, k;
    uint32_t sq = ksma_sqsend_begin();
    for (gy = 0; gy < SH4DER_GLOW_MESH_Y; gy++) {
        sq = ksma_sqsend_hdr(sq, &g->hdr_big);
        for (gx = 0; gx <= SH4DER_GLOW_MESH_X; gx++)
            for (k = 0; k < 2; k++) {
                const float cu = (float)gx * (1.0f / (float)SH4DER_GLOW_MESH_X), cv = (float)(gy + k) * (1.0f / (float)SH4DER_GLOW_MESH_Y);
                const uint32_t flags = gx == SH4DER_GLOW_MESH_X && k == 1 ? PVR_CMD_VERTEX_EOL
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

/* Adds rays from the sun at (su, sv), its position in the map. rays is clamped to 1 .. 6. Ray copy i is at depth z + 0.05 i and scaled by
   sh4der_glow_ray_scale(i). Each copy's weight comes from the sun's fade and share. Draws nothing when sun_fade x share is 0 or below
   (sun off screen or unlit). Translucent list. */
void sh4der_glow_draw_rays(const sh4der_glow_t *g, float x, float y, float w, float h, float z, float su, float sv, float share, int rays) {
    const float sun_fade = sh4der_glow_sun_fade(su, sv);
    int i;
    if (rays < 1) rays = 1;
    if (rays > 6) rays = 6;
    if (!(sun_fade * share > 0.0f)) return;   /* sun off screen or unlit: nothing to add */
    for (i = 1; i <= rays; i++)
        glow_copy(g, x, y, w, h, z + 0.05f * (float)i, sh4der_glow_ray_scale(i), su, sv, i, sun_fade, share, 0.0f);
}

/* Adds one shaft copy at scale about (au, av). Its flat colour is set by weight, clamped to 0..1. Draws nothing when weight is 0 or
   below. Translucent list, ADD. */
void sh4der_glow_draw_shaft(const sh4der_glow_t *g, float x, float y, float w, float h, float z, float au, float av, float scale, float weight) {
    if (!(weight > 0.0f)) return;
    glow_copy(g, x, y, w, h, z, scale, au, av, 0, 0.0f, 0.0f, sh4der_sat_(weight));
}

#endif /* _arch_dreamcast */
