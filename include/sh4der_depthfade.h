/*
   SH4DER-PVR: depthfade (a halo that fades out where it meets the scene, by a camera depth map and the bump unit)

   sh4der_depthfade.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   RECOMMENDED (wiki/limits/header-recommended.md)
   Measurements and recommended settings: wiki/effects/depthfade.md
   Start with: SH4DER_DEPTHFADE_FADE = 0.3 (metres); the map at half the screen (SH4DER_DEPTHFADE_MAP_W = 320,
               SH4DER_DEPTHFADE_MAP_H = 240); the far quad on
   Do:         draw the map with the cheapest copy of the scene that still has its walls and floor; send the four
               layers of each halo in order, with the translucent list's autosort off
   Do not:     leave dithering on (the map's codes must reach the target exactly); draw the far quad off for a halo
               with scene more than a fade behind it (the level comes round again)
   See:        wiki/effects/depthfade.md (human guide), README.md "The depthfade effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_depthfade.h
    \brief   A camera-facing glow (a halo) that thins out where it passes into a wall or the floor, instead of being cut
             along a hard line by the depth test.

    The idea. A glow quad that meets a wall is cut by the depth test along a hard line. If the scene's depth behind each
    of the glow's pixels were known, the glow could fade out over the last few centimetres in front of the wall. The PVR
    has no depth texture, so the depth is drawn: the scene once more from the camera into a small render target (the
    depth map), through a ramp texture looked up by depth. The target is then read as a BUMP texture. The bump unit
    subtracts one number a polygon (Q, the halo's own depth) from each texel and gives a level; the level goes into the
    frame's destination alpha, and the halo is added through it.

    THE DEPTH CODE. Each pixel of the map holds an 8-bit code of the scene's depth along the view:
        code = floor(256 x frac(depth / SH4DER_DEPTHFADE_TURN))
    It is cyclic: it comes round every SH4DER_DEPTHFADE_TURN metres. The map pass gets it from a 256-texel ramp that
    repeats: each map vertex has the PVR's depth z = 1 / depth and u = depth / SH4DER_DEPTHFADE_TURN. The PVR's
    perspective-correct interpolation gives each pixel the u of its own depth, so the lookup is linear in depth and the
    repeat makes the turn (sh4der_depthfade_code, sh4der_depthfade_map_u).

    THE LEVEL. The bump unit read as a compare: level = K1 + K3 cos(2 pi d / 256), d = (M - Q) & 255, M the map's code
    and Q one value a polygon (sh4der_depthfade_level). With K1 0, K3 255 and Q = the halo's own code + a quarter turn,
    that is 255 sin(2 pi (M - halo) / 256): 0 where the scene is at the halo's depth, full a quarter turn
    (SH4DER_DEPTHFADE_FADE) behind it. Past a quarter turn the level falls again and comes round every turn, so a
    second quad (the far quad) SH4DER_DEPTHFADE_FADE behind the halo, through the depth test, makes everything further
    than that full (sh4der_depthfade_alpha is what a pixel gets).

    THE FOUR LAYERS of a halo, in the translucent list, in this order (sh4der_depthfade_halo):
      CLEAR  destination alpha to 0, the colour kept: (1, 1, 1, 0) with ZERO x DESTCOLOR.
      FADE   the map as a bump texture, K1 0, K3 255 and Q in the offset colour (sh4der_depthfade_kq): (0, 0, 0, level)
             added, depth test GEQUAL at the halo's depth, so nothing is written where the scene is in front of it.
      FAR    (0, 0, 0, 255) added at the depth SH4DER_DEPTHFADE_FADE behind the halo, depth test GEQUAL.
      HALO   the client's glow texture x the vertex colour, added through destination alpha (DESTALPHA x ONE).

    Call order.
      1. Before pvr_init: autosort off for the translucent list (pvr_init_params_t.autosort_disabled = 1); the layers
         work only in the order sent. Dithering off (vid_set_dithering(false)): a code must reach the target exactly.
      2. At load: sh4der_depthfade_init (the target, the ramp and the headers). A 0 means no video memory: draw the halo
         plainly. Compile the halo's own header from the glow texture's context through sh4der_depthfade_halo_cxt.
      3. Each frame, before the screen's scene: sh4der_depthfade_map_begin, then the scene's walls and floor with the
         map's header already sent: each vertex filled by sh4der_depthfade_map_vertex (screen x, y and 1 / w as for the
         screen) and sent in batches, then sh4der_depthfade_map_end. The map pass ends its own scene through sh4der_pvrx_scene_finish.
      4. For each halo: sh4der_depthfade_halo_prepare with its depth along the view (a camera-facing quad: every corner
         at the centre's depth).
      5. In the screen's translucent list, after the opaque scene: sh4der_depthfade_halo with the halo's screen
         rectangle. The client opens and ends its own screen scene (end it through sh4der_pvrx_scene_finish).
      6. At exit or before pvr_shutdown: sh4der_depthfade_free (it waits for the PVR first).

    The maths is plain C on SH4ZAM, host tested (test/depthfade_test.c). The Dreamcast part (the target, the map pass,
    the four layers and the headers) is src/sh4der_depthfade.c, under _arch_dreamcast. No allocation, no globals in this
    header; XMTRX is not touched.

    Maturity: wiki/features.md
    The effect: a lamp's glow, a spell's light or a fire's halo that softens to nothing at the wall it touches.
    Developed for: a glow in the corner of a room, beside a lamp.
    Use it for: any camera-facing glow that sits close to walls, a floor or furniture.

    \author Jilted Valkyrie
*/

#ifndef SH4DER_DEPTHFADE_H
#define SH4DER_DEPTHFADE_H

#include <stdint.h>
#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_DEPTHFADE_FADE 0.3f                                  /**< \brief Metres behind the halo over which it fades in: a quarter turn of the code. */
#define SH4DER_DEPTHFADE_TURN (4.0f * SH4DER_DEPTHFADE_FADE)        /**< \brief Metres a turn of 256 codes: the code comes round every turn. */
#define SH4DER_DEPTHFADE_Q_SHIFT 64u                                /**< \brief Codes added to the halo's code for Q: a quarter turn, the cosine read as a sine. */
#define SH4DER_DEPTHFADE_MAP_W 320u                                 /**< \brief Pixels of the depth map drawn across: half a 640-pixel screen. */
#define SH4DER_DEPTHFADE_MAP_H 240u                                 /**< \brief Pixels of the depth map drawn down: half a 480-pixel screen. */
#define SH4DER_DEPTHFADE_TEX_W 512u                                 /**< \brief The target's width as a texture (a power of two at or above the map's). */
#define SH4DER_DEPTHFADE_TEX_H 256u                                 /**< \brief The target's height as a texture. */
#define SH4DER_DEPTHFADE_SCALE 0.5f                                 /**< \brief Map pixels a screen pixel: SH4DER_DEPTHFADE_MAP_W over the screen's width. */
/** @} */

/** \brief u of the depth ramp at a depth in metres: depth / SH4DER_DEPTHFADE_TURN. */
static inline float sh4der_depthfade_u(float depth) { return depth * (1.0f / SH4DER_DEPTHFADE_TURN); }

/** \brief u of the depth ramp for a map vertex from its 1 / w (the PVR's z): 1 / (inv_w x SH4DER_DEPTHFADE_TURN).
    inv_w must be above 0 (a vertex in front of the eye). */
static inline float sh4der_depthfade_map_u(float inv_w) { return sh4der_recip_pos_(inv_w * SH4DER_DEPTHFADE_TURN); }

/** \brief The 8-bit depth code at `depth` metres (depth >= 0): floor(256 x frac(depth / SH4DER_DEPTHFADE_TURN)). */
static inline unsigned sh4der_depthfade_code(float depth) {
    const float t = sh4der_depthfade_u(depth);                     /* depth >= 0: the cast is the floor */

    return (unsigned)((t - (float)(unsigned)t) * 256.0f) & 255u;
}

/** \brief The Q a halo at `depth` metres gives the bump unit: its code plus SH4DER_DEPTHFADE_Q_SHIFT. */
static inline unsigned sh4der_depthfade_q(float depth) { return (sh4der_depthfade_code(depth) + SH4DER_DEPTHFADE_Q_SHIFT) & 255u; }

/** \brief The bump unit's level for a difference d = (M - Q) & 255: K1 + K3 cos(2 pi d / 256), held to 0 .. 255. */
static inline unsigned sh4der_depthfade_level(unsigned k1, unsigned k3, unsigned d) {
    float sn, cs, v;

    sh4der_sincos_((float)(d & 255u) * (6.28318530718f / 256.0f), &sn, &cs);
    v = (float)k1 + (float)k3 * cs;

    return v <= 0.0f ? 0u : v >= 255.0f ? 255u : (unsigned)(v + 0.5f);
}

/** \brief The alpha the fade gives a pixel whose scene is `behind` metres behind a halo at `halo_depth` (negative: in
    front of it, so the depth test writes nothing). with_far: the far quad is drawn. */
static inline unsigned sh4der_depthfade_alpha(float halo_depth, float behind, int with_far) {
    if (behind < 0.0f) return 0u;
    if (with_far && behind > SH4DER_DEPTHFADE_FADE) return 255u;
    return sh4der_depthfade_level(0u, 255u, (sh4der_depthfade_code(halo_depth + behind) - sh4der_depthfade_q(halo_depth)) & 255u);
}

/** \brief The difference of two codes, a - b, as -128 .. 127. */
static inline int sh4der_depthfade_diff(unsigned a, unsigned b) { return (int)(((a - b + 128u) & 255u)) - 128; }

/** \brief The depth at screen x across a span whose end x0 is at depth d0 and end x1 at depth d1 (the PVR interpolates
    1 / depth evenly across the screen). For checking a map read back against the depth the SH-4 works out. */
static inline float sh4der_depthfade_span_depth(float x0, float x1, float d0, float d1, float x) {
    const float t = sh4der_div_(x - x0, x1 - x0), i0 = sh4der_recip_pos_(d0), iw = i0 + (sh4der_recip_pos_(d1) - i0) * t;

    return sh4der_recip_pos_(iw);
}

/** \brief The offset colour that carries the bump unit's K1, K2 (0), K3 and Q. */
static inline uint32_t sh4der_depthfade_kq(unsigned k1, unsigned k3, unsigned q) {
    return ((uint32_t)(k1 & 255u) << 24) | ((uint32_t)(k3 & 255u) << 8) | ((uint32_t)q & 255u);
}

/** \brief One halo's values for a frame: made by sh4der_depthfade_halo_prepare. */
typedef struct sh4der_depthfade_halo {
    float depth;            /**< \brief The halo's depth along the view, metres. */
    float z;                /**< \brief The PVR's z of the halo's layers: 1 / depth. */
    float z_far;            /**< \brief The far quad's z: 1 / (depth + SH4DER_DEPTHFADE_FADE). */
    uint32_t kq;            /**< \brief The FADE layer's offset colour: K1 0, K3 255, Q of the halo's depth. */
} sh4der_depthfade_halo_t;

/** \brief Prepare a halo at `depth` metres along the view (the dot of eye-to-centre with the view direction). Returns 1;
    0 (and h zeroed) for a NULL h or a depth that is not a number above 0 (the halo is behind the eye: draw nothing). */
static inline int sh4der_depthfade_halo_prepare(sh4der_depthfade_halo_t *h, float depth) {
    if (!h) return 0;
    h->depth = h->z = h->z_far = 0.0f; h->kq = 0u;
    if (!sh4der_finite_(depth) || !(depth > 0.0f)) return 0;
    h->depth = depth;
    h->z = sh4der_recip_pos_(depth);
    h->z_far = sh4der_recip_pos_(depth + SH4DER_DEPTHFADE_FADE);
    h->kq = sh4der_depthfade_kq(0u, 255u, sh4der_depthfade_q(depth));
    return 1;
}

#ifdef _arch_dreamcast
#include <dc/pvr.h>

/** \brief The effect's video memory and compiled headers. Filled by sh4der_depthfade_init, emptied by _free. */
typedef struct sh4der_depthfade {
    pvr_ptr_t target;       /**< \brief The depth map: SH4DER_DEPTHFADE_TEX_W x SH4DER_DEPTHFADE_TEX_H RGB565, read as a bump texture. */
    pvr_ptr_t ramp;         /**< \brief The 256 x 8 code ramp: texel x is code x. */
    pvr_poly_hdr_t h_map;   /**< \brief The map pass: opaque, the ramp, u repeats. */
    pvr_poly_hdr_t h_clear; /**< \brief CLEAR: destination alpha to 0. */
    pvr_poly_hdr_t h_fade;  /**< \brief FADE: the map as a bump texture, the level added to alpha, depth GEQUAL. */
    pvr_poly_hdr_t h_far;   /**< \brief FAR: 255 added to alpha, depth GEQUAL. */
} __attribute__((aligned(8))) sh4der_depthfade_t;

/** \brief At load, after pvr_init: the target (cleared), the ramp and the four headers. Returns 1; 0 when f is NULL or
    video memory is short (f is then empty: draw the halo plainly).
    The texture goes in by PVR DMA, which the transfer queue (sh4der_dmaq)
    holds from its init: call this before sh4der_dmaq_init. */
int sh4der_depthfade_init(sh4der_depthfade_t *f);

/** \brief Frees the video memory, after waiting for the PVR (sh4der_pvrx_wait_idle). A NULL or empty f does nothing. */
void sh4der_depthfade_free(sh4der_depthfade_t *f);

/** \brief Turn the glow texture's translucent context into the HALO layer's: texture x colour, added through destination
    alpha (DESTALPHA x ONE), no depth test or write, no culling. Compile the halo's header from it. */
void sh4der_depthfade_halo_cxt(pvr_poly_cxt_t *c);

/** \brief Open the map pass: waits for the PVR (sh4der_pvrx_wait_idle), opens a render-to-texture scene on the target,
    opens the opaque list and sends the map's header. Returns 1; 0 when f has no target or the scene does not open
    (then send nothing and do not call _map_end). */
int sh4der_depthfade_map_begin(const sh4der_depthfade_t *f);

/** \brief Fill one vertex of the map pass from the screen's x, y and 1 / w (inv_w above 0): x and y scaled to the map,
    z = inv_w, u from the depth, white. eol ends a strip. Send the vertices in batches with pvr_prim (or the store-queue
    sender) after sh4der_depthfade_map_begin. */
static inline void sh4der_depthfade_map_vertex(pvr_vertex_t *v, int eol, float sx, float sy, float inv_w) {
    v->flags = eol ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
    v->x = sx * SH4DER_DEPTHFADE_SCALE; v->y = sy * SH4DER_DEPTHFADE_SCALE; v->z = inv_w;
    v->u = sh4der_depthfade_map_u(inv_w); v->v = 0.5f;
    v->argb = 0xffffffffu; v->oargb = 0u;
}

/** \brief Close the map pass: the opaque list, then the scene through sh4der_pvrx_scene_finish. */
void sh4der_depthfade_map_end(void);

/** \brief Send one halo's four layers (CLEAR, FADE, FAR when far_on, HALO) over the screen rectangle x0, y0 .. x1, y1,
    inside the open translucent list with autosort off. halo_hdr is the header compiled through
    sh4der_depthfade_halo_cxt; u0, v0 .. u1, v1 its texture's corners; argb its colour. Returns 1; 0 (nothing sent)
    when f is empty, a header was never compiled, h was not prepared or the rectangle has no area. */
int sh4der_depthfade_halo(const sh4der_depthfade_t *f, const pvr_poly_hdr_t *halo_hdr, const sh4der_depthfade_halo_t *h,
                          float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t argb, int far_on);
#endif

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_DEPTHFADE_H */
