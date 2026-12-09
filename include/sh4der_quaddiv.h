/*
    ██████╗ ██╗   ██╗ █████╗ ██████╗ ██████╗ ██╗██╗   ██╗
   ██╔═══██╗██║   ██║██╔══██╗██╔══██╗██╔══██╗██║██║   ██║
   ██║   ██║██║   ██║███████║██║  ██║██║  ██║██║██║   ██║
   ██║▄▄ ██║██║   ██║██╔══██║██║  ██║██║  ██║██║╚██╗ ██╔╝
   ╚██████╔╝╚██████╔╝██║  ██║██████╔╝██████╔╝██║ ╚████╔╝
    ╚══▀▀═╝  ╚═════╝ ╚═╝  ╚═╝╚═════╝ ╚═════╝ ╚═╝  ╚═══╝

   SH4DER-PVR: divide by interpolation (n / d for many numbers at once, worked out by the PVR's perspective-correct
   texture interpolation across one-pixel polygons and read back from a render target)

   sh4der_quaddiv.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: one coarse pass (wraps 1, row 0) into a small RGB565 render target, dithering off, the answers' range
               a little wider than the numbers you expect
   Do:         add the fine pass (wraps SH4DER_QUADDIV_FINE) when a step of the range over 1,024 is too coarse; keep
               every divide's triangle on its own pixel; send a number outside the range with p = q = 1 and leave its
               answer unused
   Do not:     send a negative or zero p or q (the chip turns a negative 1/w the wrong way); filter the function texture
               or let dithering touch the target (the read-back must hold the texel's own bits)
   See:        wiki/effects/quaddiv.md (settings, human guide), README.md "The quaddiv routine"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_quaddiv.h
    \brief   Divide by interpolation: the PVR's perspective-correct texture interpolation used as a divider.

    How it works. The PVR corrects every texture coordinate for perspective: across a polygon it carries U/w and 1/w and
    divides one by the other at every pixel. Draw a quad one pixel wide whose left corners have 1/w = p and U = 0 and
    whose right corners have 1/w = q and U = W. At the pixel's centre, half way across, the chip works out
    U = W q / (p + q). With p = d - b and q = d + b that is W (1 + b / d) / 2: a divide by d, for each quad.

    Any split of a square into two triangles runs its diagonal through the centre, so each divide is drawn as one
    triangle instead (sh4der_quaddiv_tri): two corners on the pixel's left edge with p, one at the middle of its right
    edge with q. Its 1/w and U are the same planes as the quad's, and the centre lies inside it.

    sh4der_quaddiv_pq turns a numerator n and a denominator d (d > 0) into p and q so that q / (p + q) is where n / d
    sits in a range [lo, hi], from 0 at lo to 1 at hi. The triangle is point sampled from a function texture
    (SH4DER_QUADDIV_TW texels across) whose texel k holds the middle of its step as a 16-bit fraction: the pixel the
    triangle writes is that number, and a read-back of the render target gives each answer to one part in 1,024. The
    texture is twiddled, the chip's own layout, on which U repeats as it does for any tiled texture.

    The fine pass. A second triangle with U running from 0 to SH4DER_QUADDIV_FINE, through the same texture with U
    repeating, picks texel (FINE x 1,024 x t) mod 1,024: the low ten bits of a finer answer. The coarse answer says which
    turn of the texture that was (sh4der_quaddiv_t2), so the two together give the answer to one part in FINE x 1,024.
    The coarse pass may use any row: the fine pass needs it only to within SH4DER_QUADDIV_TW / 2 fine steps.

    Rows. Row 0 of the texture has 1,024 steps; rows 1, 2 and 3 have 256, 64 and 16 (each texel holds the middle of its
    step). Rows 4 to 7 repeat rows 0 to 3. The vertices' V picks the row (sh4der_quaddiv_v).

    Use.
      1. At load: sh4der_quaddiv_texels into SH4DER_QUADDIV_TW x SH4DER_QUADDIV_TH 16-bit texels, already twiddled, so
         they are copied to video memory as they are (pvr_txr_load); sh4der_quaddiv_hdr for the coarse pass (wraps 1) and, if wanted, the fine pass; an RGB565
         render target; sh4der_quaddiv_range for each kind of answer (a screen x, a screen y); sh4der_quaddiv_tri for
         each divide's fixed parts, each on its own pixel of the target.
      2. Each frame: for each number, sh4der_quaddiv_pq, then sh4der_quaddiv_set on its triangle (and its fine one).
      3. Render the target with dithering off: the opaque list, the coarse header and its triangles, the fine header and
         its triangles. Wait for the render, then download the target (sh4der_pvrx_vram_download). Keep culling off in
         any header of your own: the chip's culling modes also drop polygons under a set size, and each triangle covers
         half a pixel.
      4. For each number: sh4der_quaddiv_t1 (coarse) or sh4der_quaddiv_t2 (coarse and fine) of its pixels, then
         sh4der_quaddiv_answer gives n / d.

    The expected result. sh4der_quaddiv_u is the chip's interpolation worked out in plain code; sh4der_quaddiv_code is
    the texel a point sample picks for an exact U. With these, every pixel of a read-back can be checked.

    No allocation, no globals.

    Maturity: wiki/features.md
    The effect: many divides per frame done by the PVR, read back as numbers.
    Typical use: screen places of a grid's corners (x / w and y / w), ratios for a table look-up, any divide the SH-4
                 can hand off.
    Use it for: the divide of a projection when the SH-4's time is short and a render target pass and its wait are
                acceptable.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_QUADDIV_H
#define SH4DER_QUADDIV_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_sqsend.h"

#ifdef _arch_dreamcast
#include <dc/pvr.h>
#endif

#define SH4DER_QUADDIV_TW      1024u    /**< \brief The function texture's width: the coarse pass's steps. */
#define SH4DER_QUADDIV_TH      8u       /**< \brief The function texture's height: rows of steps. */
#define SH4DER_QUADDIV_ROWS    4u       /**< \brief Rows with their own steps: 1,024, 256, 64 and 16. */
#define SH4DER_QUADDIV_FINE    8u       /**< \brief How many times the fine pass's U runs across the texture. */
#define SH4DER_QUADDIV_MARGIN  0.001f   /**< \brief p and q must each be at least this share of p + q. */

/** \brief The range the answers are wanted in: lo at t = 0, hi at t = 1. */
typedef struct {
    float lo, span;                     /**< \brief lo, and hi - lo */
    float mid2, inv;                    /**< \brief lo + hi, and 1 / (hi - lo) */
} sh4der_quaddiv_range_t;

/** \brief Sets a range; 0 (and nothing set) when hi is not above lo or either is not finite. One divide. */
static inline int sh4der_quaddiv_range(sh4der_quaddiv_range_t *r, float lo, float hi) {
    if (!sh4der_finite_(lo) || !sh4der_finite_(hi) || !(hi > lo)) return 0;
    r->lo = lo;
    r->span = hi - lo;
    r->mid2 = lo + hi;
    r->inv = sh4der_div_(1.0f, hi - lo);
    return 1;
}

/** \brief p and q for the answer n / d (d > 0): q / (p + q) is where n / d sits in the range. Returns 1 when n / d is
    inside the range with SH4DER_QUADDIV_MARGIN to spare; otherwise 0, and p = q = 1 (harmless to send; its answer is
    not used). No divide. */
static inline int sh4der_quaddiv_pq(const sh4der_quaddiv_range_t *r, float n, float d, float *p, float *q) {
    const float b = (2.0f * n - r->mid2 * d) * r->inv;
    const float pp = d - b, qq = d + b, m = SH4DER_QUADDIV_MARGIN * 2.0f * d;

    if (!(d > 0.0f) || !sh4der_finite_(b) || !(pp >= m) || !(qq >= m)) { *p = *q = 1.0f; return 0; }
    *p = pp;
    *q = qq;
    return 1;
}

/** \brief Texel k of a row: the middle of its step as a 16-bit fraction of 1 (row 0: 64 k + 32). */
static inline uint16_t sh4der_quaddiv_texel(unsigned k, unsigned row) {
    const unsigned m = 1u << (2u * (row % SH4DER_QUADDIV_ROWS));   /* texels per step: 1, 4, 16, 64 */

    k %= SH4DER_QUADDIV_TW;
    return (uint16_t)((k / m) * m * 64u + 32u * m);
}

/** \brief Where texel k of row `row` sits in the twiddled texture. The chip keeps a texture wider than it is tall as
    twiddled squares side by side: here 128 squares of 8 x 8, each with the row's bits in the even places and the low
    three bits of k in the odd. */
static inline unsigned sh4der_quaddiv_index(unsigned k, unsigned row) {
    const unsigned x = k & 7u, y = row & 7u;

    return ((k % SH4DER_QUADDIV_TW) >> 3) * 64u +
           ((y & 1u) | ((x & 1u) << 1) | ((y & 2u) << 1) | ((x & 2u) << 2) | ((y & 4u) << 2) | ((x & 4u) << 3));
}

/** \brief The whole function texture, SH4DER_QUADDIV_TW x SH4DER_QUADDIV_TH 16-bit texels, twiddled: texel k of row y
    at sh4der_quaddiv_index(k, y). */
static inline void sh4der_quaddiv_texels(uint16_t *px) {
    unsigned y, k;

    for (y = 0; y < SH4DER_QUADDIV_TH; y++)
        for (k = 0; k < SH4DER_QUADDIV_TW; k++) px[sh4der_quaddiv_index(k, y)] = sh4der_quaddiv_texel(k, y);
}

/** \brief The V that reads a row: the middle of texture row `row`. */
static inline float sh4der_quaddiv_v(unsigned row) {
    return ((float)(row % SH4DER_QUADDIV_ROWS) + 0.5f) * (1.0f / (float)SH4DER_QUADDIV_TH);
}

/** \brief One divide's fixed parts, as one triangle of three records in strip order, on the pixel at (x, y): two corners
    on the pixel's left edge, (x, y) and (x, y + 1), with U 0; one at the middle of its right edge, (x + 1, y + 0.5),
    with U `wraps` (1 for the coarse pass, SH4DER_QUADDIV_FINE for the fine). The pixel's centre lies inside it, half
    way across, and no other pixel's centre does. V reads `row`, white, 1/w of 1 until sh4der_quaddiv_set; the last
    record ends the strip. */
static inline void sh4der_quaddiv_tri(sh4der_sqsend_rec_t out[3], float x, float y, unsigned wraps, unsigned row) {
    const float v = sh4der_quaddiv_v(row);
    unsigned i;

    for (i = 0; i < 3u; i++) {
        out[i].flags = i == 2u ? 0xf0000000u : 0xe0000000u;
        out[i].x = i == 2u ? x + 1.0f : x;
        out[i].y = i == 2u ? y + 0.5f : y + (float)i;
        out[i].z = 1.0f;
        out[i].u = i == 2u ? (float)wraps : 0.0f;
        out[i].v = v;
        out[i].argb = 0xffffffffu;
        out[i].oargb = 0u;
    }
}

/** \brief A divide's p (its left corners' 1/w) and q (its right corner's). */
static inline void sh4der_quaddiv_set(sh4der_sqsend_rec_t t3[3], float p, float q) {
    t3[0].z = t3[1].z = p;
    t3[2].z = q;
}

/** \brief The coarse answer from the coarse pass's pixel: t, 0 .. 1 across the range. */
static inline float sh4der_quaddiv_t1(uint16_t hc) {
    return (float)hc * (1.0f / 65536.0f);
}

/** \brief The fine answer from the coarse pass's pixel and the fine pass's: the fine pixel gives the low ten bits of
    FINE x 1,024 x t, the coarse one which turn of the texture it was. Exact while the coarse answer is within half a
    turn (SH4DER_QUADDIV_TW / 2 fine steps). */
static inline float sh4der_quaddiv_t2(uint16_t hc, uint16_t hf) {
    const int tw = (int)SH4DER_QUADDIV_TW, steps = (int)(SH4DER_QUADDIV_FINE * SH4DER_QUADDIV_TW);
    const int ne = (int)(((uint32_t)hc * SH4DER_QUADDIV_FINE) >> 6);  /* the coarse answer in fine steps */
    const int j = (int)(hf >> 6);                                     /* the fine texel */
    const int w = (ne - j + tw / 2 + steps) / tw - (int)SH4DER_QUADDIV_FINE;
    int n = j + w * tw;

    if (n < 0) n = 0;
    if (n >= steps) n = steps - 1;
    return ((float)n + 0.5f) * (1.0f / (float)(SH4DER_QUADDIV_FINE * SH4DER_QUADDIV_TW));
}

/** \brief The answer n / d from t: lo + (hi - lo) t. */
static inline float sh4der_quaddiv_answer(const sh4der_quaddiv_range_t *r, float t) {
    return r->lo + r->span * t;
}

/** \brief The expected result of the chip's interpolation: U at a share s of the way from the left corners (1/w = p,
    U = 0) to the right (1/w = q, U = u1). A true divide; for checks, not for every frame. */
static inline float sh4der_quaddiv_u(float p, float q, float u1, float s) {
    return sh4der_div_(s * q * u1, (1.0f - s) * p + s * q);
}

/** \brief The pixel a point sample writes for an exact U = wraps x t: texel floor(U x SH4DER_QUADDIV_TW) of `row`, held
    at the last texel when wraps is 1 (the coarse pass clamps), wrapped round otherwise. */
static inline uint16_t sh4der_quaddiv_code(float t, unsigned wraps, unsigned row) {
    const float u = t * (float)(wraps * SH4DER_QUADDIV_TW);
    unsigned k = u > 0.0f ? (unsigned)u : 0u;

    if (wraps <= 1u && k >= SH4DER_QUADDIV_TW) k = SH4DER_QUADDIV_TW - 1u;
    return sh4der_quaddiv_texel(k, row);
}

#ifdef _arch_dreamcast
/** \brief A pass's header: the opaque list, the function texture `tex` (RGB565, twiddled, SH4DER_QUADDIV_TW x
    SH4DER_QUADDIV_TH), point sampled, the texel's colour as it is, U clamped when `wraps` is 1 and repeating otherwise,
    V clamped, depth compare always, no depth write, no culling. */
static inline void sh4der_quaddiv_hdr(pvr_poly_hdr_t *hd, pvr_ptr_t tex, unsigned wraps) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, (int)SH4DER_QUADDIV_TW,
                     (int)SH4DER_QUADDIV_TH, tex, PVR_FILTER_NONE);
    cxt.txr.env = PVR_TXRENV_REPLACE;
    cxt.txr.uv_clamp = wraps <= 1u ? PVR_UVCLAMP_UV : PVR_UVCLAMP_V;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(hd, &cxt);
}
#endif

#endif /* SH4DER_QUADDIV_H */
