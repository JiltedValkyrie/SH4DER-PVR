/*
   ██████╗ ██╗██████╗ ██████╗ ██╗     ███████╗
   ██╔══██╗██║██╔══██╗██╔══██╗██║     ██╔════╝
   ██████╔╝██║██████╔╝██████╔╝██║     █████╗
   ██╔══██╗██║██╔═══╝ ██╔═══╝ ██║     ██╔══╝
   ██║  ██║██║██║     ██║     ███████╗███████╗
   ╚═╝  ╚═╝╚═╝╚═╝     ╚═╝     ╚══════╝╚══════╝

   SH4DER-PVR: light rings (ripples, scan rings and spirals that travel, from one fixed texture and one number per
   polygon, drawn by the PVR's bump unit)

   sh4der_ripple.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light. The bump unit's "light" here is only the pattern's phase, one number per polygon.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: a 128 x 128 twiddled bump texture of rings, a wave every 16 texels (sh4der_ripple_texels with
               SH4DER_RIPPLE_CIRCLES), contrast 0.5, a disc of 16 sectors by 6 bands, the band's width 0.25 of the disc
   Do:         keep the bump texture twiddled; give every vertex of a disc the same word; let the vertex alpha carry the
               band that travels out (sh4der_ripple_disc) and the vertex colour the tint
   Do not:     filter a bump texture that is not twiddled (it hangs the render); draw a render target as this texture
               with the filter on; expect the wave to be an exact cosine (allow a few codes in a check)
   See:        wiki/effects/ripple.md (settings, human guide), README.md "The ripple effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_ripple.h
    \brief   Light rings: a pattern of waves stored once as the directions of a bump texture, moved by the bump
             unit's light number.

    The bump unit gives each pixel

        level = K1 + K2 sin S + K3 cos S cos(R - Q)

    in 255ths, with S and R the texel's two bytes (its elevation and its direction) and K1, K2, K3, Q the polygon's
    offset colour (sh4der_bumplit.h has the whole story). Here a texel's direction R holds a phase, a place in a wave
    (the distance from the middle for rings), and its elevation holds how strong the wave is there (0: full). With
    K2 = 0 the level is a cosine of (phase - Q): the crests sit where the phase equals Q. Step Q and the crests move: a
    ring pattern runs outward as Q grows, inward as it falls, and stands still when Q does. Q is one number per polygon,
    so every ripple can be at its own age.

    The draw. The texture goes on a disc in the translucent list; the texture's colour is white and its alpha the
    level, modulated by the vertex colour and added with source alpha (sh4der_ripple_hdr): each wave adds the vertex
    colour times the vertex alpha times the level. The disc's vertex alpha is a band that travels out from the middle
    and fades (sh4der_ripple_envelope), so the waves show only inside the band, like a ring of ripples round a drop.

    Use.
      1. At load: sh4der_ripple_texels into a side x side uint16_t array (twiddled as it is
         written), upload it with sh4der_pvrx_txr_upload (a PVR DMA copy) as it is, and
         sh4der_ripple_hdr with the filter you want.
      2. Each frame, each ripple: Q from its age (sh4der_ripple_q), the word (sh4der_ripple_word), then
         sh4der_ripple_disc for its vertices and sh4der_ripple_cell for each cell's corners; transform them and send
         each cell as one strip under the header.

    The model. sh4der_ripple_level is the level of one texel under one word, with a true cosine. The console's curve is
    close to that and not equal to it. To check it, draw one texel row 1 : 1 into a render target at many values of Q
    (sh4der_ripple_check_row) and compare the read-back with the model, a few codes apart.

    No allocation, no globals. SH4ZAM through sh4der_core.h (sines, cosines, the arc cosine, the arc tangent, exp).

    Maturity: wiki/features.md
    The effect: rings that run out across water or ice, scan rings, a spinning spiral, moving interference.
    Typical use: rain on a pond, a sonar ping, a shockwave on the ground, a hypnotic floor.
    Use it for: a pattern that moves every frame with no texture written and no work per pixel on the SH-4.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_RIPPLE_H
#define SH4DER_RIPPLE_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_bumplit.h"
#include "sh4der_normalmap.h"
#include "sh4der_sqsend.h"
#include <ksma_sqsend.h>

#define SH4DER_RIPPLE_TEX       128u    /**< \brief The pattern texture's side in texels (a power of two). */
#define SH4DER_RIPPLE_WAVE      16.0f   /**< \brief Texels from one crest to the next. */
#define SH4DER_RIPPLE_CONTRAST  0.5f    /**< \brief h: 0 flat, 0.5 a full wave from 0 to 1, 1 hard bands with black halves. */
#define SH4DER_RIPPLE_ARMS      3u      /**< \brief The spiral's arms. */
#define SH4DER_RIPPLE_SECTORS   16u     /**< \brief A disc's cells round it. */
#define SH4DER_RIPPLE_BANDS     6u      /**< \brief A disc's cells from the middle out. */
#define SH4DER_RIPPLE_WIDTH     0.25f   /**< \brief The travelling band's width, a share of the disc's radius. */

#define SH4DER_RIPPLE_PI_       3.14159265358979f
#define SH4DER_RIPPLE_VERTS     ((SH4DER_RIPPLE_BANDS + 1u) * (SH4DER_RIPPLE_SECTORS + 1u))   /**< \brief A disc's records. */
#define SH4DER_RIPPLE_CELLS     (SH4DER_RIPPLE_BANDS * SH4DER_RIPPLE_SECTORS)                 /**< \brief A disc's cells. */

/** \brief The patterns sh4der_ripple_texels makes. */
enum {
    SH4DER_RIPPLE_CIRCLES,              /**< \brief Rings round the middle. */
    SH4DER_RIPPLE_SPIRAL,               /**< \brief Rings with the angle added: a spiral that turns. */
    SH4DER_RIPPLE_STRIPES,              /**< \brief Straight bars across, that tile. */
    SH4DER_RIPPLE_TWO,                  /**< \brief Two sets of rings added: interference, still lines between. */
    SH4DER_RIPPLE_PATTERNS
};

/** \brief One texel: a phase in turns (any value: only the part after the point counts) and how strong the wave is
    there, 0 .. 1 (1: elevation 0; 0: elevation 255, no wave). */
static inline uint16_t sh4der_ripple_texel(float phase, float amp) {
    const float s = shz_acosf(sh4der_clamp_(amp, 0.0f, 1.0f)) * (2.0f / SH4DER_RIPPLE_PI_);
    const unsigned e = (unsigned)(sh4der_clamp_(s, 0.0f, 1.0f) * 255.0f + 0.5f);
    const unsigned r = (unsigned)(sh4der_frac_(phase) * 256.0f + 0.5f) & 255u;

    return (uint16_t)((e << 8) | r);
}

/** \brief The phase in turns at texel (x, y) of a side x side texture, a wave every `wave` texels, and the wave's
    strength there in *amp (1 but for SH4DER_RIPPLE_TWO). */
static inline float sh4der_ripple_phase(unsigned pattern, unsigned x, unsigned y, unsigned side, float wave, float *amp) {
    const float inv = sh4der_div_(1.0f, wave), h = 0.5f * (float)side;
    const float px = (float)x + 0.5f, py = (float)y + 0.5f;
    float dx = px - h, dy = py - h;

    *amp = 1.0f;
    if (pattern == SH4DER_RIPPLE_STRIPES) return px * inv;
    if (pattern == SH4DER_RIPPLE_TWO) {         /* cos a + cos b = 2 cos((a - b) / 2) cos((a + b) / 2) */
        const float o = (float)side * (1.0f / 6.0f);
        const float a = sh4der_sqrt_(sh4der_len2_(dx + o, dy)) * inv, b = sh4der_sqrt_(sh4der_len2_(dx - o, dy)) * inv;
        float s, c, m = 0.5f * (a + b);

        sh4der_sincos_((a - b) * SH4DER_RIPPLE_PI_, &s, &c);
        if (c < 0.0f) { c = -c; m += 0.5f; }
        *amp = c;
        return m;
    }
    if (pattern == SH4DER_RIPPLE_SPIRAL) {
        const float ang = (dx == 0.0f && dy == 0.0f) ? 0.0f : shz_atan2f(dy, dx);

        return sh4der_sqrt_(sh4der_len2_(dx, dy)) * inv + (float)SH4DER_RIPPLE_ARMS * ang * (0.5f / SH4DER_RIPPLE_PI_);
    }
    return sh4der_sqrt_(sh4der_len2_(dx, dy)) * inv;
}

/** \brief The pattern as a side x side bump texture, twiddled as it is written (upload it with
    sh4der_pvrx_txr_upload, a PVR DMA copy, as it is). */
static inline void sh4der_ripple_texels(uint16_t *out, unsigned side, unsigned pattern, float wave) {
    unsigned x, y;

    for (y = 0; y < side; y++)
        for (x = 0; x < side; x++) {
            float amp;
            const float ph = sh4der_ripple_phase(pattern, x, y, side, wave, &amp);

            out[sh4der_normalmap_twiddle(x, y)] = sh4der_ripple_texel(ph, amp);
        }
}

/** \brief The offset colour word for contrast h (0 .. 1) at Q (0 .. 255): K1 = 255 (1 - h), K2 = 0, K3 = 255 - K1, so
    the level runs from 1 - 2h (held at 0) in a trough to 1 on a crest. */
static inline uint32_t sh4der_ripple_word(float h, unsigned q) {
    const unsigned k1 = (unsigned)(sh4der_clamp_(1.0f - h, 0.0f, 1.0f) * 255.0f + 0.5f);

    return (k1 << 24) | ((255u - k1) << 8) | (q & 255u);
}

/** \brief Q for a ripple `age` seconds old whose waves run `speed` waves per second (below 0: inward). */
static inline unsigned sh4der_ripple_q(float age, float speed) {
    return (unsigned)(sh4der_frac_(age * speed) * 256.0f) & 255u;
}

/** \brief The level, 0 .. 1, of one texel under one word, with a true cosine (sh4der_bumplit_level). */
static inline float sh4der_ripple_level(uint16_t texel, uint32_t word) {
    return sh4der_bumplit_level(texel, word);
}

/** \brief The travelling band at r (0 middle, 1 rim): exp(-((r - front) / width)^2). */
static inline float sh4der_ripple_envelope(float r, float front, float width) {
    const float k = sh4der_div_(r - front, width);

    return sh4der_exp_(-k * k);
}

/** \brief One disc's SH4DER_RIPPLE_VERTS records, in world units: band ring j (0 the middle, SH4DER_RIPPLE_BANDS the
    rim) and sector k (0 .. SH4DER_RIPPLE_SECTORS, the last on the first's place) at out[j * (SECTORS + 1) + k].
    The disc lies at `centre` across the axes au and av (each the radius long). The texture spans the disc, its middle
    at the disc's middle. Each record's alpha is the band (front and width as shares of the radius; band 0: alpha 1
    everywhere) times `fade`, 0 at the rim; its colour `rgb`; its offset colour `word`; its flags PVR_CMD_VERTEX. */
static inline void sh4der_ripple_disc(sh4der_sqsend_rec_t *out, const float centre[3], const float au[3], const float av[3],
                                      float front, float width, float fade, uint32_t rgb, uint32_t word) {
    unsigned j, k, c;

    for (j = 0; j <= SH4DER_RIPPLE_BANDS; j++) {
        const float r = (float)j * (1.0f / (float)SH4DER_RIPPLE_BANDS);
        const float band = j == SH4DER_RIPPLE_BANDS ? 0.0f : width > 0.0f ? sh4der_ripple_envelope(r, front, width) : 1.0f;
        const unsigned a = (unsigned)(sh4der_clamp_(band * fade, 0.0f, 1.0f) * 255.0f + 0.5f);

        for (k = 0; k <= SH4DER_RIPPLE_SECTORS; k++) {
            sh4der_sqsend_rec_t *v = &out[j * (SH4DER_RIPPLE_SECTORS + 1u) + k];
            float s, co, p[3];

            sh4der_sincos_((float)(k % SH4DER_RIPPLE_SECTORS) * (2.0f * SH4DER_RIPPLE_PI_ / (float)SH4DER_RIPPLE_SECTORS), &s, &co);
            for (c = 0; c < 3u; c++) p[c] = centre[c] + r * (co * au[c] + s * av[c]);
            v->flags = 0xe0000000u;
            v->x = p[0]; v->y = p[1]; v->z = p[2];
            v->u = 0.5f + 0.5f * r * co;
            v->v = 0.5f + 0.5f * r * s;
            v->argb = (a << 24) | (rgb & 0xffffffu);
            v->oargb = word;
        }
    }
}

/** \brief Cell (band j, sector k)'s corners in loop order, as indices into sh4der_ripple_disc's records; returns 3 for
    the middle band's triangles and 4 for the rest. */
static inline unsigned sh4der_ripple_cell(unsigned j, unsigned k, unsigned idx[4]) {
    const unsigned n = SH4DER_RIPPLE_SECTORS + 1u;

    if (j == 0u) { idx[0] = 0u; idx[1] = n + k; idx[2] = n + k + 1u; return 3u; }
    idx[0] = j * n + k; idx[1] = (j + 1u) * n + k; idx[2] = (j + 1u) * n + k + 1u; idx[3] = j * n + k + 1u;
    return 4u;
}

#ifdef _arch_dreamcast
/** \brief The disc's header: the translucent list, a side x side twiddled bump texture, `filter` PVR_FILTER_BILINEAR
    or PVR_FILTER_NONE, the word from the offset colour, the level as the alpha modulated by the vertex colour, added
    with source alpha (source alpha, one), depth GEQUAL with no write, no culling. */
static inline void sh4der_ripple_hdr(pvr_poly_hdr_t *hd, pvr_ptr_t tex, unsigned side, int filter) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_BUMP | PVR_TXRFMT_TWIDDLED, (int)side, (int)side, tex, filter);
    cxt.gen.specular = 1;
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(hd, &cxt);
}

/** \brief The check's quad (after a point-sampled sh4der_ripple_hdr, inside a render target's translucent list): target
    row y, pixels 0 .. side, over texel row `row` one pixel per texel, white, alpha 255, the word
    in every corner.
    `inv_side` is 1 / side: compute it at load, with shz_invf, and pass it for every row. */
static inline void sh4der_ripple_check_row(float y, unsigned row, unsigned side, float inv_side,
                                           uint32_t word) {
    uint32_t sq = ksma_sqsend_begin();
    const float v_row = ((float)row + 0.5f) * inv_side;
    unsigned k;

    for (k = 0; k < 4u; k++) {
        const uint32_t flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        const float x = (k & 1u) ? (float)side : 0.0f;
        const float y_k = (k & 2u) ? y + 1.0f : y;
        const float u = (k & 1u) ? 1.0f : 0.0f;

        sq = ksma_sqsend_vtx_oargb(sq, flags, x, y_k, 1.0f, u, v_row, 0xffffffffu, word);
    }
    ksma_sqsend_end(sq);
}
#endif

#endif /* SH4DER_RIPPLE_H */
