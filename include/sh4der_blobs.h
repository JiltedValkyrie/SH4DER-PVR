/*
   ██████╗ ██╗      ██████╗ ██████╗ ███████╗
   ██╔══██╗██║     ██╔═══██╗██╔══██╗██╔════╝
   ██████╔╝██║     ██║   ██║██████╔╝███████╗
   ██╔══██╗██║     ██║   ██║██╔══██╗╚════██║
   ██████╔╝███████╗╚██████╔╝██████╔╝███████║
   ╚═════╝ ╚══════╝ ╚═════╝ ╚═════╝ ╚══════╝

   SH4DER-PVR: metaballs (soft blobs added up by the PVR and cut at a level, so they melt into each other)

   sh4der_blobs.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light. The blobs are drawn again every frame from their places and strengths.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: a 64 x 64 8-bit palette blob texture (sh4der_blobs_texels), twiddled and filtered, palette bank 1 in
               ARGB8888 with the smooth curve (sh4der_blobs_palette); a 256 x 256 ARGB1555 render target; each blob's
               strength 160; threshold 128 for the pool and 96 for a rim round it
   Do:         clear the target's alpha to 0 first, through sh4der_pvrx_clear (sh4der_pvrx.h); set the threshold after
               the lists are sent and the last render is done, and put it back after the render (sh4der_blobs_threshold_begin,
               _end); rewrite the palette only while no render runs
   Do not:     write any pack mode but ARGB1555 (a wider one writes past the target, over whatever is next to it in video
               memory); mix another palette format into the same frame (the format is the whole chip's)
   See:        wiki/effects/blobs.md (settings, human guide), README.md "The blobs effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_blobs.h
    \brief   Metaballs: soft blobs added up in a render target's alpha by the PVR, then cut where the sum crosses a
             level, which gives blobs that melt into each other (lava, slime, ink).

    The trick. Each blob is one quad with a soft round texture: high in the middle, 0 at the edge. The quads go into a
    render target with an additive blend, so where blobs overlap their alphas add, up to 255. The target is written as
    ARGB1555, and the chip's write control register has an alpha threshold: the one alpha bit written is 1 where the
    sum is at or over it. A blob alone crosses the threshold near its middle; two blobs close together cross it in the
    gap between them too, and join. The target is then drawn on screen with its alpha: bit 0 shows nothing.

    The texture. Each texel holds 255 (1 - r^2), r its distance from the middle as a share of the half side, 0 outside.
    The palette (bank 1, ARGB8888, sh4der_blobs_palette) turns that into the level, in the colour and the alpha alike, so
    the falloff keeps 8 bits and a new curve costs one palette write. The quad's vertex colour gives the blob's colour,
    its alpha the blob's strength (sh4der_blobs_hdr_add: modulate alpha, blend one and one).

    Use. At load: sh4der_blobs_texels into RAM, loaded twiddled (pvr_txr_load_ex with PVR_TXRLOAD_8BPP);
    sh4der_blobs_palette; sh4der_blobs_hdr_add; the clear header, sh4der_pvrx_clear_hdr(&hdr, PVR_LIST_OP_POLY); a
    header to show the target, sh4der_blobs_hdr_show. Each frame:
      1. Begin a scene into the target. In the opaque list, sh4der_pvrx_clear(&hdr, 0, 0, w, h, 0): the whole target
         to colour 0 and alpha 0. KallistiOS's background plane leaves the chip's alpha off, so the chip reads it as
         255: without the clear every pixel's bit is 1. Every clear goes through sh4der_pvrx_clear, whose quad never
         writes depth: a clear that wrote depth at the blobs' depth would cut whole triangles out of them.
      2. In the translucent list, under the add header, sh4der_blobs_quad for each blob.
      3. Wait for the last render to be done (pvr_wait_render_done, or sh4der_pvrx_wait_render_done_poll), saved =
         sh4der_blobs_threshold_begin(threshold), finish the scene, wait for the render, sh4der_blobs_threshold_end(saved).
         Do not wait for the TA to be ready here (pvr_wait_ready, sh4der_pvrx_wait_idle): with the scene not finished
         it never is, and KallistiOS's wait runs out its 100 ms timeout every frame.
      4. Draw the target in the screen's translucent list (sh4der_blobs_hdr_show): what has bit 1 shows, the rest does
         not. A second target from the same blobs at a lower threshold, drawn under it in a darker colour, is a rim.

    The model. sh4der_blobs_at is one blob's alpha at a pixel (the texture filtered as the chip filters it, in floats),
    sh4der_blobs_sum the sum over the blobs held at 255, sh4der_blobs_bit the bit, with a band round the threshold where
    the chip's rounding decides: enough to check a read-back pixel by pixel.

    No allocation, no globals. SH4ZAM through sh4der_core.h.

    Maturity: wiki/features.md
    The effect: blobs that melt into each other where they meet.
    Typical use: lava, slime, ink in water, mercury, a lava lamp, puddles that join as they fill.
    Use it for: a liquid edge with no extra geometry and no work a pixel on the SH-4.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_BLOBS_H
#define SH4DER_BLOBS_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_sqsend.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#include "sh4der_pvrx.h"
#endif

#define SH4DER_BLOBS_TEX       64u      /**< \brief The blob texture's side in texels. */
#define SH4DER_BLOBS_BANK      1u       /**< \brief The palette bank the texture reads (256 entries a bank). */
#define SH4DER_BLOBS_STRENGTH  160u     /**< \brief A blob's vertex alpha: how far it reaches. */
#define SH4DER_BLOBS_THRESHOLD 128u     /**< \brief Where the sum is cut for the pool. A lone blob of 160 crosses it at about a third of its half side. */
#define SH4DER_BLOBS_RIM       96u      /**< \brief Where the sum is cut for the rim: the same shape, a little larger. */

#define SH4DER_BLOBS_CFG2_MASK_ 0x00ff0007u   /* the write control register's alpha threshold (23-16) and pack mode (2-0) */
#define SH4DER_BLOBS_PACK_1555_ 3u

/** \brief The curves the palette can put on the stored 1 - r^2. */
enum {
    SH4DER_BLOBS_SMOOTH,                /**< (1 - r^2)^2: round blobs that join smoothly */
    SH4DER_BLOBS_LINEAR,                /**< 1 - r^2: wider, softer blobs that join early */
    SH4DER_BLOBS_SHARP,                 /**< (1 - r^2)^4: tight blobs that join only when close */
    SH4DER_BLOBS_STEPS,                 /**< (1 - r^2)^2 in six steps: edges that jump from ring to ring */
    SH4DER_BLOBS_CURVES
};

/** \brief One blob: its middle and half side in the target's pixels; its colour, and its strength in the alpha. */
typedef struct { float x, y, r; uint32_t argb; } sh4der_blobs_t;

/** \brief The texture's index for a texel at r^2 (r a share of the half side): 255 (1 - r^2), 0 outside. */
static inline uint8_t sh4der_blobs_index(float r2) {
    return (uint8_t)(255.0f * sh4der_sat_(1.0f - r2) + 0.5f);
}

/** \brief The blob texture, side x side indices row by row (not twiddled: load it with pvr_txr_load_ex and
    PVR_TXRLOAD_8BPP, which twiddles it). */
static inline void sh4der_blobs_texels(uint8_t *out, unsigned side) {
    const float h = 0.5f * (float)side, inv = sh4der_div_(1.0f, h);
    unsigned i, j;

    for (j = 0; j < side; j++)
        for (i = 0; i < side; i++) {
            const float dx = ((float)i + 0.5f - h) * inv, dy = ((float)j + 0.5f - h) * inv;

            out[j * side + i] = sh4der_blobs_index(dx * dx + dy * dy);
        }
}

/** \brief The level a curve gives index k: the palette entry's grey and alpha, 0 .. 255. */
static inline uint8_t sh4der_blobs_curve(unsigned k, unsigned curve) {
    const float x = (float)(k & 255u) * (1.0f / 255.0f);
    float y;

    if (curve == SH4DER_BLOBS_LINEAR)     y = x;
    else if (curve == SH4DER_BLOBS_SHARP) y = (x * x) * (x * x);
    else if (curve == SH4DER_BLOBS_STEPS) y = sh4der_floor_(x * x * 6.0f) * (1.0f / 6.0f);
    else                                  y = x * x;
    return (uint8_t)(255.0f * sh4der_sat_(y) + 0.5f);
}

/** \brief Palette entry k in ARGB8888: the level in the alpha and in every colour channel. */
static inline uint32_t sh4der_blobs_pal_entry(unsigned k, unsigned curve) {
    const uint32_t l = sh4der_blobs_curve(k, curve);

    return (l << 24) | (l << 16) | (l << 8) | l;
}

/** \brief A blob's quad as one strip of four records (the last ended), u and v 0 .. 1 across it, at 1/w `z`: at
    SH4DER_PVRX_OVER_Z or nearer, as every shape over a clear (checked in a Dreamcast build without NDEBUG). */
static inline void sh4der_blobs_quad(sh4der_sqsend_rec_t rec[4], const sh4der_blobs_t *b, float z) {
    unsigned i;

#ifdef _arch_dreamcast
    SH4DER_PVRX_OVER(z, "sh4der_blobs_quad");
#endif
    for (i = 0; i < 4u; i++) {
        rec[i].flags = i == 3u ? 0xf0000000u : 0xe0000000u;
        rec[i].x = (i & 1u) ? b->x + b->r : b->x - b->r;
        rec[i].y = (i & 2u) ? b->y + b->r : b->y - b->r;
        rec[i].z = z;
        rec[i].u = (i & 1u) ? 1.0f : 0.0f;
        rec[i].v = (i & 2u) ? 1.0f : 0.0f;
        rec[i].argb = b->argb;
        rec[i].oargb = 0u;
    }
}

/* the texture's level at texel (i, j), held to the edge (the header clamps u and v) */
static inline float sh4der_blobs_texel_(const uint8_t *idx, unsigned side, const uint8_t lv[256], int i, int j) {
    const int m = (int)side - 1;

    i = i < 0 ? 0 : i > m ? m : i;
    j = j < 0 ? 0 : j > m ? m : j;
    return (float)lv[idx[(unsigned)j * side + (unsigned)i]];
}

/** \brief One blob's alpha at the pixel sample (px, py), 0 .. 255: the texture's level filtered between its four
    nearest texels (in floats), times the blob's strength. `lv` is the curve's level for each index. */
static inline float sh4der_blobs_at(const uint8_t *idx, unsigned side, const uint8_t lv[256], const sh4der_blobs_t *b,
                                    float px, float py) {
    const float inv = sh4der_div_((float)side, 2.0f * b->r);
    const float s = (px - (b->x - b->r)) * inv - 0.5f, t = (py - (b->y - b->r)) * inv - 0.5f;
    const float fs = sh4der_floor_(s), ft = sh4der_floor_(t), a = s - fs, c = t - ft;
    const int i = (int)fs, j = (int)ft;
    float l;

    if (px < b->x - b->r || px >= b->x + b->r || py < b->y - b->r || py >= b->y + b->r) return 0.0f;
    l = sh4der_lerp_(sh4der_lerp_(sh4der_blobs_texel_(idx, side, lv, i, j), sh4der_blobs_texel_(idx, side, lv, i + 1, j), a),
                     sh4der_lerp_(sh4der_blobs_texel_(idx, side, lv, i, j + 1), sh4der_blobs_texel_(idx, side, lv, i + 1, j + 1), a), c);
    return l * (float)(b->argb >> 24) * (1.0f / 255.0f);
}

/** \brief The sum of n blobs' alphas at (px, py), held at 255 as the chip's add is; *count the blobs that add more than
    half a level. rgb, when not NULL, gets the colours' sum the same way, 0 .. 255 a channel. */
static inline float sh4der_blobs_sum(const uint8_t *idx, unsigned side, const uint8_t lv[256], const sh4der_blobs_t *b,
                                     unsigned n, float px, float py, unsigned *count, float rgb[3]) {
    float sum = 0.0f;
    unsigned i, c;

    *count = 0u;
    if (rgb) rgb[0] = rgb[1] = rgb[2] = 0.0f;
    for (i = 0; i < n; i++) {
        const float a = sh4der_blobs_at(idx, side, lv, &b[i], px, py);

        if (a <= 0.0f) continue;
        if (a > 0.5f) (*count)++;
        sum += a;
        if (rgb) {
            const float k = sh4der_div_(a, (float)(b[i].argb >> 24));   /* the level, 0 .. 1 (a > 0, so the strength is too) */

            for (c = 0; c < 3u; c++) rgb[c] += k * (float)((b[i].argb >> (16u - 8u * c)) & 255u);
        }
    }
    if (rgb) for (c = 0; c < 3u; c++) rgb[c] = shz_fminf(rgb[c], 255.0f);
    return shz_fminf(sum, 255.0f);
}

/** \brief The alpha bit the threshold gives a sum: 1 at or over it. *unsure when the sum is within 2 levels plus one a
    blob of it (each add may round a level either way). */
static inline int sh4der_blobs_bit(float sum, unsigned count, unsigned threshold, int *unsure) {
    *unsure = sh4der_abs_(sum - (float)threshold) <= 2.0f + (float)count;
    return sum >= (float)threshold;
}

/** \brief How far from its middle a lone blob of `strength` crosses `threshold`, as a share of its half side (0 when it
    never does), along a row through the texel centres. */
static inline float sh4der_blobs_reach(const uint8_t lv[256], unsigned strength, unsigned threshold) {
    unsigned k;

    for (k = 0; k < 256u; k++) {                 /* from the middle out: r^2 = 1 - k' / 255 with k' = 255 - k */
        if ((float)lv[255u - k] * (float)strength * (1.0f / 255.0f) < (float)threshold)
            return k ? sh4der_sqrt_((float)(k - 1u) * (1.0f / 255.0f)) : 0.0f;
    }
    return 1.0f;
}

#ifdef _arch_dreamcast

/** \brief Set the palette format to ARGB8888 and fill bank `bank` with a curve (SH4DER_BLOBS_SMOOTH ..). The format is
    the whole chip's; write the bank only while no render that reads it runs. */
static inline void sh4der_blobs_palette(unsigned bank, unsigned curve) {
    unsigned k;

    pvr_set_pal_format(PVR_PAL_ARGB8888);
    for (k = 0; k < 256u; k++) pvr_set_pal_entry(bank * 256u + k, sh4der_blobs_pal_entry(k, curve));
}

/** \brief The blobs' header for a render target's translucent list: the side x side palette texture in bank `bank`,
    twiddled, filtered, clamped; colour and alpha modulated by the vertex; blended one and one (an add, held at 255). */
static inline void sh4der_blobs_hdr_add(pvr_poly_hdr_t *hd, pvr_ptr_t tex, unsigned side, unsigned bank) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(bank) | PVR_TXRFMT_TWIDDLED,
                     (int)side, (int)side, tex, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.blend.src = PVR_BLEND_ONE;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(hd, &cxt);
}

/** \brief A header that shows a w x h ARGB1555 target on screen in the translucent list, blended by its alpha bit:
    filter PVR_FILTER_BILINEAR (a smooth edge) or PVR_FILTER_NONE (the pixels' steps); offset 1 turns the offset colour
    on (a flat colour where the bit is 1: vertex colour black, the colour in the offset). */
static inline void sh4der_blobs_hdr_show(pvr_poly_hdr_t *hd, pvr_ptr_t target, unsigned w, unsigned h, int filter, int offset) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED, (int)w, (int)h, target, filter);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.specular = offset ? PVR_SPECULAR_ENABLE : PVR_SPECULAR_DISABLE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(hd, &cxt);
}

/** \brief The next render's target written as ARGB1555 with its alpha bit 1 where the alpha is at or over `threshold`
    (1 .. 254). Call it with no render running (pvr_wait_render_done), after the scene's lists and before its finish; give the return to
    sh4der_blobs_threshold_end after that render is done. */
static inline uint32_t sh4der_blobs_threshold_begin(unsigned threshold) {
    const uint32_t saved = PVR_GET(PVR_FB_CFG_2);
    const uint32_t thr = threshold < 1u ? 1u : threshold > 254u ? 254u : threshold;

    PVR_SET(PVR_FB_CFG_2, (saved & ~SH4DER_BLOBS_CFG2_MASK_) | (thr << 16) | SH4DER_BLOBS_PACK_1555_);
    return saved;
}

/** \brief The write control register as it was before sh4der_blobs_threshold_begin. */
static inline void sh4der_blobs_threshold_end(uint32_t saved) {
    PVR_SET(PVR_FB_CFG_2, saved);
}

#endif /* _arch_dreamcast */

#endif /* SH4DER_BLOBS_H */
