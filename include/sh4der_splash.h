/*
   SH4DER-PVR: splash (crowns where rain meets the ground)

   sh4der_splash.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light direction; the colour is the pin. A lightning flash raises it for that frame.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: sh4der_splash_init, sh4der_splash_setup after pvr_init, and sh4der_splash_draw at the rain's own weight,
               with the emitter whose drops it splashes
   Do:         draw it inside the translucent list the runtime opened, after the world and the rain
   Do not:     open or close a list or a scene round a draw; wait for the PVR in one
   See:        wiki/effects/splash.md (settings, human guide), README.md "The splash effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_splash.h
    \brief   Small crowns of water where falling particles meet the ground: the drops' own contacts and a few untied
             ones, drawn as textured quads facing the camera from a small atlas made at setup.

    Tied splashes. The field of an emitter (sh4der_emit.h) over sh4der_fxbase.h knows when each of its drops met the
    ground and where (sh4der_fx_contact_begin, sh4der_fx_contact_next): a drop that landed less than SH4DER_SPLASH_LIFE
    seconds ago, within SH4DER_SPLASH_REACH of the eye, gets a crown there. The same columns, slots and weight as the
    drops, so a splash belongs to a drop that was drawn.

    Untied splashes. Seen from the eye, the drops that land in view are few, so the ground also gets
    SH4DER_SPLASH_EXTRA_PER_CELL splashes on every SH4DER_SPLASH_EXTRA_CELL square of wet ground, each firing
    SH4DER_SPLASH_EXTRA_HZ times a second at a place from a hash (a new place each time). Nothing is stored for them.
    The extra pin scales them, 0 to 1.

    The look. A crown is a quad facing the camera, size metres a side, standing on the ground: the first half of its life
    the atlas's first crown, the second half its wider, fading second crown; it grows by SH4DER_SPLASH_GROW of its size
    and fades to nothing over its life. The atlas (sh4der_splash_atlas_texels) is SH4DER_SPLASH_ATLAS_SIDE texels a
    side, ARGB4444, white with the shape in alpha, four cells: two crowns, a ring and a puddle blot (the last two are
    sh4der_puddle.h's). Made from a hash and arithmetic; no picture is read.

    Only an emitter whose contacts are SH4DER_EMIT_CONTACT_SPLASH splashes (RAIN and SPARKS by their presets).

    Sending. As the emitter: one header before the first vertex, 32-byte records through the
    splash's send hook (sh4der_splash_setup points it at the store-queue senders, a host test at
    a counter), each triangle tested in screen pixels. A draw never opens or closes a list or a
    scene and never waits. No allocation, no globals; SH4ZAM maths; no call loads or reads XMTRX.

    Maturity: wiki/features.md
    The effect: little crowns of water jumping up where rain lands, thick on the ground round the player.
    Developed for: the weather (rain); sparks can use it for flashes where they land.
    Use it for: rain on a yard, a road or a roof seen from above; anything that should mark the ground where it lands.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_SPLASH_H
#define SH4DER_SPLASH_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_fxbase.h"
#include "sh4der_emit.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_SPLASH_REACH          6.0f   /**< \brief Splashes are drawn out to this distance from the eye, metres. */
#define SH4DER_SPLASH_LIFE           0.2f   /**< \brief A splash lasts this long, seconds. */
#define SH4DER_SPLASH_EXTRA_PER_CELL 3      /**< \brief Untied splashes a ground square holds at weight 1. */
#define SH4DER_SPLASH_EXTRA_CELL     1.0f   /**< \brief Side of an untied splash's ground square, metres. */
#define SH4DER_SPLASH_EXTRA_HZ       3.0f   /**< \brief Times a second each untied splash fires. */
#define SH4DER_SPLASH_GROW           0.6f   /**< \brief Share of its size a splash grows by over its life. */
#define SH4DER_SPLASH_FADE_W         1.5f   /**< \brief Width of the fade that ends at the reach, metres, for the untied splashes (a drop's own fades over the shorter of SH4DER_FX_FADE_W and half the reach). */
#define SH4DER_SPLASH_MAX_DRAW       64     /**< \brief Most splashes one draw sends (the drops' own first, nearest first). */
#define SH4DER_SPLASH_ATLAS_SIDE     64     /**< \brief The atlas's side, texels (four cells of half the side). */
/** @} */

/** \brief The atlas's cells (2 x 2, left to right, top to bottom). */
enum { SH4DER_SPLASH_CELL_CROWN0 = 0, SH4DER_SPLASH_CELL_CROWN1 = 1, SH4DER_SPLASH_CELL_RING = 2, SH4DER_SPLASH_CELL_BLOT = 3 };
/** \brief The compiled headers a splash record holds. */
enum { SH4DER_SPLASH_HDR_BLEND = 0, SH4DER_SPLASH_HDR_ADD = 1, SH4DER_SPLASH_HDRS = 2 };

/** \brief One splash drawer. Zero it with sh4der_splash_init. */
typedef struct sh4der_splash {
    uint32_t hdr[SH4DER_SPLASH_HDRS][8] __attribute__((aligned(32)));   /**< \brief Compiled headers (sh4der_splash_setup). */
    sh4der_emit_send_fn send;  /**< \brief Where headers and vertices go (0: nothing is sent). */
    void *user;                /**< \brief Handed to send. */
    void *tex_atlas;           /**< \brief Video memory of the atlas (Dreamcast); sh4der_puddle.h may share it. */
    float size;                /**< \brief A crown's side, metres. */
    float alpha;               /**< \brief 0..1. */
    float extra;               /**< \brief 0..1: the untied splashes' share. */
    float r, g, b, a;          /**< \brief Colour 0..1. */
    uint32_t blend;            /**< \brief SH4DER_EMIT_BLEND or SH4DER_EMIT_ADD. */
    uint32_t seed;
    uint32_t drawn, tied, verts, bytes;   /**< \brief The last draw's splashes (and how many were the drops' own), vertices, bytes. */
} sh4der_splash_t;

/* kosmos:node
   id: sh4der.splash.init
   title: Splashes
   call: sh4der_splash_init
   stage: setup
   arg: splash runtime
   arg: seed int "Seed" min=0 max=65535 default=1
   see: wiki/effects/splash.md
*/
/** \brief Empties the record and gives it the pins' defaults: size 0.12 m, alpha 0.5, extra 1, colour (0.85, 0.88,
    0.90, 1), BLEND. Nothing is sent until sh4der_splash_setup (or sh4der_splash_sink on a host). */
static inline void sh4der_splash_init(sh4der_splash_t *splash, int seed) {
    unsigned i;
    uint8_t *b = (uint8_t *)splash;

    for (i = 0; i < sizeof(*splash); i++) b[i] = 0;
    splash->size = 0.12f; splash->alpha = 0.5f; splash->extra = 1.0f;
    splash->r = 0.85f; splash->g = 0.88f; splash->b = 0.90f; splash->a = 1.0f;
    splash->blend = SH4DER_EMIT_BLEND;
    splash->seed = (uint32_t)seed;
}

/** \brief Points the sends at send(user, data, bytes). sh4der_splash_setup does this with the
    store-queue senders on the Dreamcast; a host test gives its counter. C only. */
static inline void sh4der_splash_sink(sh4der_splash_t *splash, sh4der_emit_send_fn send, void *user) {
    splash->send = send;
    splash->user = user;
}

/* kosmos:node
   id: sh4der.splash.shape
   title: Splash shape
   call: sh4der_splash_shape
   stage: frame
   arg: splash runtime
   arg: size float "Size" min=0.03 max=0.5 default=0.12 unit=m
   arg: alpha float "Alpha" min=0 max=1 default=0.5
   arg: extra float "Extra" min=0 max=1 default=1
   tune: SH4DER_SPLASH_LIFE
   tune: SH4DER_SPLASH_GROW
   tune: SH4DER_SPLASH_EXTRA_PER_CELL
   tune: SH4DER_SPLASH_EXTRA_HZ
   see: wiki/effects/splash.md
*/
/** \brief A crown's side (metres), its alpha and the untied splashes' share, each held to its pin's range; a value that
    is not finite is ignored. */
static inline void sh4der_splash_shape(sh4der_splash_t *splash, float size, float alpha, float extra) {
    if (sh4der_finite_(size)) splash->size = sh4der_clamp_(size, 0.03f, 0.5f);
    if (sh4der_finite_(alpha)) splash->alpha = sh4der_sat_(alpha);
    if (sh4der_finite_(extra)) splash->extra = sh4der_sat_(extra);
}

/* kosmos:node
   id: sh4der.splash.colour
   title: Splash colour
   call: sh4der_splash_colour
   stage: frame
   arg: splash runtime
   arg: r float "Red" min=0 max=1 default=0.85
   arg: g float "Green" min=0 max=1 default=0.88
   arg: b float "Blue" min=0 max=1 default=0.90
   arg: a float "Alpha" min=0 max=1 default=1
   arg: blend choice "Blend" default=SH4DER_EMIT_BLEND
   choice: blend BLEND=SH4DER_EMIT_BLEND ADD=SH4DER_EMIT_ADD
   see: wiki/effects/splash.md
*/
/** \brief The colour, four floats 0..1 (held to the range; a value that is not finite is ignored), and the blend (ADD
    for a flash where a spark lands). */
static inline void sh4der_splash_colour(sh4der_splash_t *splash, float r, float g, float b, float a, int blend) {
    if (sh4der_finite_(r)) splash->r = sh4der_sat_(r);
    if (sh4der_finite_(g)) splash->g = sh4der_sat_(g);
    if (sh4der_finite_(b)) splash->b = sh4der_sat_(b);
    if (sh4der_finite_(a)) splash->a = sh4der_sat_(a);
    if (blend == SH4DER_EMIT_BLEND || blend == SH4DER_EMIT_ADD) splash->blend = (uint32_t)blend;
}

/** \brief The packed vertex colour for a splash of alpha k (0..1): the colour, alpha = a x the pin's alpha x k. */
static inline uint32_t sh4der_splash_argb(const sh4der_splash_t *splash, float k) {
    const uint32_t ia = (uint32_t)(sh4der_sat_(splash->a * splash->alpha * k) * 255.0f + 0.5f);
    const uint32_t ir = (uint32_t)(sh4der_sat_(splash->r) * 255.0f + 0.5f), ig = (uint32_t)(sh4der_sat_(splash->g) * 255.0f + 0.5f);
    const uint32_t ib = (uint32_t)(sh4der_sat_(splash->b) * 255.0f + 0.5f);

    return (ia << 24) | (ir << 16) | (ig << 8) | ib;
}

/** \brief An untied splash: the k-th (0 .. SH4DER_SPLASH_EXTRA_PER_CELL - 1) of the ground square (ix, iz) at clock
    seconds. Returns 1 while it is alive and gives its age in seconds and its place (x, z) in the square, or 0 between
    firings. Each firing takes a new place; the count of firings is taken modulo the clock's period, so the clock's
    wrap moves no splash. */
static inline int sh4der_splash_extra_at(int32_t ix, int32_t iz, unsigned k, uint32_t seed, float clock, float *age, float *x, float *z) {
    const uint32_t h = sh4der_fx_hash(ix, iz, k, seed ^ 0x5A1A5A1Au);
    const float rate = sh4der_fx_rate_(SH4DER_SPLASH_EXTRA_HZ);
    const float ph = sh4der_fma_(rate, clock, sh4der_fx_byte01(h, 2));
    const float cyc = shz_floorf(ph);
    const uint32_t n = (uint32_t)shz_roundf(rate * SH4DER_FX_CLOCK_WRAP);
    uint32_t g, c;

    if (!(rate > 0.0f)) return 0;
    *age = (ph - cyc) * sh4der_div_(1.0f, rate);
    if (!(*age < SH4DER_SPLASH_LIFE)) return 0;
    c = (uint32_t)cyc;
    if (n) c %= n;
    g = sh4der_fx_mix_(h ^ (c * 0x9E3779B1u + 0x7F4A7C15u));
    *x = ((float)ix + sh4der_fx_byte01(g, 0) + (0.5f / 256.0f)) * SH4DER_SPLASH_EXTRA_CELL;
    *z = ((float)iz + sh4der_fx_byte01(g, 1) + (0.5f / 256.0f)) * SH4DER_SPLASH_EXTRA_CELL;
    return 1;
}

/* a soft edge: 1 inside (v > 0 by more than w), 0 outside */
static inline float sh4der_splash_soft_(float v, float w) { return sh4der_fx_smooth_(sh4der_fma_(v, sh4der_div_(1.0f, w), 0.5f)); }

/* a crown in a cell: u across 0..1, h up from its foot 0..1; second: the wider, later frame */
static inline float sh4der_splash_crown_(float u, float h, int second, uint32_t seed) {
    const float x = 2.0f * u - 1.0f;
    const float r = second ? 0.80f : 0.55f, hh = second ? 0.16f : 0.30f;
    const float dome = sh4der_splash_soft_(1.0f - sh4der_len2_(x * sh4der_div_(1.0f, r), (h - 0.04f) * sh4der_div_(1.0f, hh)), 0.25f);
    const float hollow = sh4der_splash_soft_(1.0f - sh4der_len2_(x * sh4der_div_(1.0f, 0.65f * r), (h - 0.04f) * sh4der_div_(1.0f, 0.6f * hh)), 0.25f);
    float a = sh4der_sat_(dome - 0.55f * hollow) * (h > 0.02f ? 1.0f : 0.0f);
    unsigned k;

    for (k = 0; k < 7u; k++) {
        const uint32_t s = sh4der_fx_mix_(seed + k * 0x9E3779B1u);
        const float sx = sh4der_fma_(((float)k + 0.5f) * (1.0f / 7.0f) * 2.0f - 1.0f, r, (sh4der_fx_byte01(s, 0) - 0.5f) * 0.08f);
        const float top = (second ? 0.55f : 0.35f) + (second ? 0.35f : 0.30f) * sh4der_fx_byte01(s, 1);
        const float lean = sx * (second ? 0.45f : 0.25f);
        const float t = sh4der_div_(h, top);
        const float cx = sh4der_fma_(lean, t, sx);
        const float w = (second ? 0.030f : 0.045f) * (1.0f - 0.7f * t);
        const float dy = h - (top + 0.07f), dx = x - (sx + lean * (top + 0.07f) * sh4der_div_(1.0f, top));
        float line = 0.0f, drop;

        if (h < top && !second) line = sh4der_splash_soft_(w - sh4der_abs_(x - cx), 0.03f);
        if (h < top * 0.6f && second) line = 0.6f * sh4der_splash_soft_(w - sh4der_abs_(x - cx), 0.03f);
        drop = sh4der_splash_soft_(0.0025f - sh4der_len2_(dx, dy), 0.003f);
        a = shz_fmaxf(a, shz_fmaxf(line, drop));
    }
    return sh4der_sat_(a * (second ? 0.75f : 1.0f));
}

/* value noise on a 4-cell lattice that wraps, 0..1 */
static inline float sh4der_splash_noise_(float x, float y, uint32_t seed) {
    const float fx = shz_floorf(x), fy = shz_floorf(y);
    const float tx = sh4der_fx_smooth_(x - fx), ty = sh4der_fx_smooth_(y - fy);
    const int32_t ix = (int32_t)fx, iy = (int32_t)fy;
    const float a = sh4der_fx_byte01(sh4der_fx_hash(ix & 3, iy & 3, 0u, seed), 0);
    const float b = sh4der_fx_byte01(sh4der_fx_hash((ix + 1) & 3, iy & 3, 0u, seed), 0);
    const float c = sh4der_fx_byte01(sh4der_fx_hash(ix & 3, (iy + 1) & 3, 0u, seed), 0);
    const float d = sh4der_fx_byte01(sh4der_fx_hash((ix + 1) & 3, (iy + 1) & 3, 0u, seed), 0);

    return sh4der_lerp_(sh4der_lerp_(a, b, tx), sh4der_lerp_(c, d, tx), ty);
}

/** \brief The atlas's texels, row by row (not twiddled), ARGB4444: white, the shape in alpha. Cells of half the side:
    crown 0 (top left), crown 1 (top right), a ring (bottom left: a soft circle line at three quarters of the half
    side), a puddle blot (bottom right: a disc with a ragged edge). A crown stands on its cell's bottom edge. */
static inline void sh4der_splash_atlas_texels(uint16_t out[SH4DER_SPLASH_ATLAS_SIDE * SH4DER_SPLASH_ATLAS_SIDE]) {
    const unsigned n = (unsigned)SH4DER_SPLASH_ATLAS_SIDE, half = n / 2u;
    unsigned tx, ty;

    for (ty = 0; ty < n; ty++) for (tx = 0; tx < n; tx++) {
        const unsigned cell = (tx >= half ? 1u : 0u) + (ty >= half ? 2u : 0u);
        const float u = ((float)(tx % half) + 0.5f) * sh4der_div_(1.0f, (float)half);
        const float v = ((float)(ty % half) + 0.5f) * sh4der_div_(1.0f, (float)half);
        const float x = 2.0f * u - 1.0f, y = 2.0f * v - 1.0f;
        float a;

        if (cell < 2u) a = sh4der_splash_crown_(u, 1.0f - v, (int)cell, 0x51A5u);
        else if (cell == 2u) a = sh4der_splash_soft_(0.10f - sh4der_abs_(sh4der_sqrt_(sh4der_len2_(x, y)) - 0.75f), 0.10f);
        else {
            const float rr = 0.62f + 0.26f * sh4der_splash_noise_((x + 1.0f) * 2.0f, (y + 1.0f) * 2.0f, 0xB10Bu);

            a = sh4der_splash_soft_(rr - sh4der_sqrt_(sh4der_len2_(x, y)), 0.18f);
        }
        out[ty * n + tx] = (uint16_t)(((uint32_t)(sh4der_sat_(a) * 15.0f + 0.5f) << 12) | 0x0FFFu);
    }
}

/* kosmos:node
   id: sh4der.splash.setup
   title: Splash atlas
   call: sh4der_splash_setup
   stage: setup
   arg: splash runtime
   tune: SH4DER_SPLASH_ATLAS_SIDE
   needs: texture
   see: wiki/effects/splash.md
*/
/** \brief Dreamcast: makes the atlas in video memory, compiles the two headers (blended, added)
    and points the sends at the store-queue senders (sh4der_sqsend.h). Call after pvr_init (again
    after a later one). Returns 1, or 0 when video memory was short (nothing is then drawn). The
    texture goes in by PVR DMA, which the transfer queue (sh4der_dmaq) holds from its init: call
    this before sh4der_dmaq_init. */
int sh4der_splash_setup(sh4der_splash_t *splash);

/** \brief Dreamcast: frees the atlas and clears the headers. C only. */
void sh4der_splash_free(sh4der_splash_t *splash);

/* kosmos:node
   id: sh4der.splash.draw
   title: Draw splashes
   call: sh4der_splash_draw
   stage: frame
   list: TR
   arg: splash runtime
   arg: emit runtime
   arg: world runtime
   arg: weight float "Weight" min=0 max=1 default=1
   tune: SH4DER_SPLASH_REACH
   tune: SH4DER_SPLASH_FADE_W
   tune: SH4DER_SPLASH_EXTRA_CELL
   tune: SH4DER_SPLASH_MAX_DRAW
   static_light: yes
   see: wiki/effects/splash.md
*/
/** \brief Draws the splashes of an emitter's drops at a weight (give the drops' own), then the untied ones, at most
    SH4DER_SPLASH_MAX_DRAW, nearest first, into the open translucent list. Nothing when the emitter's contacts are not
    SPLASH, the weight is 0, or there is no compiled header. Returns the splashes drawn. */
unsigned sh4der_splash_draw(sh4der_splash_t *splash, const sh4der_emit_t *emit, sh4der_fxworld_t *world, float weight);

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_SPLASH_H */
