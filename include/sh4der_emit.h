/*
   ███████╗███╗   ███╗██╗████████╗
   ██╔════╝████╗ ████║██║╚══██╔══╝
   █████╗  ██╔████╔██║██║   ██║
   ██╔══╝  ██║╚██╔╝██║██║   ██║
   ███████╗██║ ╚═╝ ██║██║   ██║
   ╚══════╝╚═╝     ╚═╝╚═╝   ╚═╝

   SH4DER-PVR: emit (the particle and the draw-mode switch of the effect emitters)

   sh4der_emit.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light direction; the colour is the pin. A lightning flash raises it for that frame.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: sh4der_emit_init, a preset, mode SH4DER_EMIT_TRI, weight 1, over one volume of sh4der_fxbase.h
   Do:        sh4der_emit_setup once after pvr_init; sh4der_emit_draw inside the translucent list the runtime opened,
               sh4der_emit_draw_dots inside the punch-through list
   Do not:     open or close a list or a scene round a draw; wait for the PVR in one; cut density before the reach
               when it costs too much (SH4DER_FX_REACH first)
   See:        wiki/effects/emit.md (settings, human guide), README.md "The emit effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_emit.h
    \brief   The particle every effect emitter draws, over the field of sh4der_fxbase.h: a streak (a falling line: rain,
             falling sparks) or a speck (a small square: snow, ash, embers), blended or added, in one of two draw modes.

    Shape. STREAK: a line from the head back along the particle's way through the air (its fall and the wind, sh4der_emit_lean),
    `length` metres of fall long (longer as it leans) and `width` pixels wide. SPECK: a square facing the camera, `size` metres a side (between
    SH4DER_EMIT_MIN_PX and SH4DER_EMIT_SPECK_MAX_PX on screen; under the least it keeps its light in fewer pixels).

    Modes.
    - SH4DER_EMIT_TRI (the default): no texture. A streak is one triangle, its head two vertices at the particle's alpha
      and its tail one at 0, so the taper comes free and each particle has its own alpha. A speck is a 4-vertex square.
    - SH4DER_EMIT_QUAD: textured, through sh4der_spark_quad (a streak, its texture SH4DER_EMIT_STREAK_LEN texels along and
      SH4DER_EMIT_STREAK_ACROSS across with a soft edge, a taper and a head) and sh4der_motes_quad (a speck, a soft round
      dot SH4DER_EMIT_DOT_SIDE a side). The textures are made at setup from arithmetic.
    - sh4der_emit_draw_dots: every particle as a hard round dot on the punch-through list (the motes mask). A particle's
      alpha becomes a dither from its hash, so a fading particle is drawn or not.

    Blend. SH4DER_EMIT_BLEND (source alpha over the picture) or SH4DER_EMIT_ADD (source alpha added: a glow). The colour
    is four floats 0..1, packed here; the alpha byte is colour alpha x the shape's alpha x the particle's.

    Presets. A preset is a row of shape, motion, colour, blend and contacts (sh4der_emit_preset_t). sh4der_emit_preset
    applies one of the rows (RAIN, DRIZZLE, SNOW, ASH, SPARKS, EMBERS); a client with its own row applies it with
    sh4der_emit_preset_apply. The shape, colour and contacts calls change a row's values after it.

    Contacts. What a particle leaves where it meets the ground: nothing, a ring on a puddle (sh4der_puddle.h) or a splash
    (sh4der_splash.h, which also rings a puddle). The emitter only holds the choice; those headers draw it.

    Sending. A draw builds each vertex as the 32-byte record the tile accelerator takes
    (sh4der_emit_rec_t, the same words as KallistiOS's pvr_vertex_t) and hands the header and the
    records to the emitter's send hook: on the Dreamcast sh4der_emit_setup points it at the
    store-queue senders, and a host test points it at a counter (sh4der_emit_sink). One header,
    sent before the first vertex; nothing at all when no particle is drawn. Each triangle is tested
    in screen pixels (sh4der_tri_area_px_ok) and dropped with no area. A draw never opens or closes
    a list or a scene and never waits.

    No allocation, no globals (the compiled headers and the texture places are in the emitter's record). SH4ZAM maths;
    no call here loads or reads XMTRX.

    Maturity: wiki/features.md
    The effect: rain, snow, ash, falling sparks or rising embers round the player, drifting with the wind.
    Developed for: the weather emitters (rain, drizzle, snow) and any other world-filling particles.
    Use it for: any field of small falling or rising particles over an area, with sh4der_fxbase.h's volumes.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_EMIT_H
#define SH4DER_EMIT_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_fxbase.h"
#include "sh4der_spark.h"
#include "sh4der_motes.h"
#include "sh4der_guard.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_EMIT_MAX_DRAW       384      /**< \brief Most particles one draw sends (nearest columns first). */
#define SH4DER_EMIT_DOTS_MAX       192      /**< \brief Most dots one sh4der_emit_draw_dots sends. */
#define SH4DER_EMIT_SPEED_JIT      0.15f    /**< \brief Share of the speed each particle varies by. */
#define SH4DER_EMIT_CALM_DENSITY   0.6f     /**< \brief Share of the density drawn at gust 0 (all of it at gust 1). */
#define SH4DER_EMIT_GUST_SWAY      2.0f     /**< \brief Sway at gust 1, times the calm sway. */
#define SH4DER_EMIT_LEAN_JIT       6.0f     /**< \brief Most each streak's own lean differs at gust 1, degrees. */
#define SH4DER_EMIT_SWAY_HZ        0.8f     /**< \brief Sway cycles a second when the preset gives none. */
#define SH4DER_EMIT_MIN_PX         1.0f     /**< \brief Least streak width and speck side on screen, pixels (thinner keeps its light). */
#define SH4DER_EMIT_SPECK_MAX_PX   16.0f    /**< \brief Largest speck side on screen, pixels. */
#define SH4DER_EMIT_STREAK_LEN     64       /**< \brief Streak texture, texels along the streak (u). */
#define SH4DER_EMIT_STREAK_ACROSS  16       /**< \brief Streak texture, texels across it (v). */
#define SH4DER_EMIT_DOT_SIDE       16       /**< \brief Soft dot texture, texels a side. */
/** @} */

/** \brief Shapes. */
enum { SH4DER_EMIT_STREAK = 0, SH4DER_EMIT_SPECK = 1 };
/** \brief Blends. */
enum { SH4DER_EMIT_BLEND = 0, SH4DER_EMIT_ADD = 1 };
/** \brief Draw modes. */
enum { SH4DER_EMIT_TRI = 0, SH4DER_EMIT_QUAD = 1 };
/** \brief What a particle leaves where it meets the ground. */
enum { SH4DER_EMIT_CONTACT_NONE = 0, SH4DER_EMIT_CONTACT_RINGS = 1, SH4DER_EMIT_CONTACT_SPLASH = 2 };
/** \brief The presets. */
enum {
    SH4DER_EMIT_ASH = 0, SH4DER_EMIT_SPARKS = 1, SH4DER_EMIT_EMBERS = 2,
    SH4DER_EMIT_RAIN = 3, SH4DER_EMIT_DRIZZLE = 4, SH4DER_EMIT_SNOW = 5,
    SH4DER_EMIT_PRESETS = 6
};
/** \brief The compiled headers an emitter holds. */
enum {
    SH4DER_EMIT_HDR_TRI_BLEND = 0, SH4DER_EMIT_HDR_TRI_ADD, SH4DER_EMIT_HDR_STREAK_BLEND, SH4DER_EMIT_HDR_STREAK_ADD,
    SH4DER_EMIT_HDR_DOT_BLEND, SH4DER_EMIT_HDR_DOT_ADD, SH4DER_EMIT_HDR_PT, SH4DER_EMIT_HDRS
};

/** \brief One vertex as the tile accelerator takes it (32 B; KallistiOS's pvr_vertex_t). */
typedef struct sh4der_emit_rec {
    uint32_t flags;
    float x, y, z, u, v;
    uint32_t argb, oargb;
} sh4der_emit_rec_t;

/** \brief The send hook: data is a 32-byte header or vertex record, bytes its size. */
typedef void (*sh4der_emit_send_fn)(void *user, const void *data, uint32_t bytes);

/** \brief A preset row. */
typedef struct sh4der_emit_preset {
    uint32_t shape, blend, contacts;
    float speed, length, width, size, sway, sway_hz, wind, alpha;
    float r, g, b, a;
} sh4der_emit_preset_t;

/** \brief One emitter. Zero it with sh4der_emit_init. The headers are first so the record keeps them on 32 bytes. */
typedef struct sh4der_emit {
    uint32_t hdr[SH4DER_EMIT_HDRS][8] __attribute__((aligned(32)));   /**< \brief Compiled polygon headers (sh4der_emit_setup). */
    sh4der_emit_send_fn send;  /**< \brief Where headers and vertices go (0: nothing is sent). */
    void *user;                /**< \brief Handed to send. */
    void *tex_streak, *tex_dot, *tex_mask;   /**< \brief Video memory of the three textures (Dreamcast). */
    uint32_t shape, blend, preset;
    uint32_t contacts;         /**< \brief SH4DER_EMIT_CONTACT_*: what a particle leaves on the ground. */
    float length;              /**< \brief Streak length, metres. */
    float width;               /**< \brief Streak width, pixels. */
    float size;                /**< \brief Speck side, metres. */
    float speed;               /**< \brief Metres a second downward; negative rises. */
    float slant;               /**< \brief Degrees the fall leans along the wind (toward +x with no wind). */
    float sway;                /**< \brief Metres. */
    float sway_hz;
    float wind;                /**< \brief Share of the wind the particles follow, 0..1. */
    float density;             /**< \brief 0..1: the density at gust 1. */
    float alpha;               /**< \brief 0..1. */
    float r, g, b, a;          /**< \brief Colour 0..1. */
    uint32_t seed;
    uint32_t drawn, verts, bytes;   /**< \brief The last draw's particles, vertices and bytes sent. */
} sh4der_emit_t;

/** \brief The preset rows (invented starting values, to tune by eye). RAIN is the shape and colour pins' defaults. */
static inline const sh4der_emit_preset_t *sh4der_emit_preset_row(int kind) {
    static const sh4der_emit_preset_t rows[SH4DER_EMIT_PRESETS] = {
        /* shape                blend              contacts                     speed  length width size   sway  hz    wind  alpha  colour */
        { SH4DER_EMIT_SPECK,  SH4DER_EMIT_BLEND, SH4DER_EMIT_CONTACT_NONE,    0.5f,  0.02f, 1.2f, 0.02f, 0.4f, 0.4f, 1.0f, 0.6f,  0.55f, 0.55f, 0.55f, 1.0f },   /* ASH */
        { SH4DER_EMIT_STREAK, SH4DER_EMIT_ADD,   SH4DER_EMIT_CONTACT_SPLASH,  4.0f,  0.15f, 1.2f, 0.02f, 0.0f, 0.0f, 0.2f, 1.0f,  1.0f,  0.70f, 0.30f, 1.0f },   /* SPARKS */
        { SH4DER_EMIT_SPECK,  SH4DER_EMIT_ADD,   SH4DER_EMIT_CONTACT_NONE,   -0.8f,  0.02f, 1.2f, 0.02f, 0.2f, 1.0f, 0.6f, 1.0f,  1.0f,  0.45f, 0.15f, 1.0f },   /* EMBERS */
        { SH4DER_EMIT_STREAK, SH4DER_EMIT_BLEND, SH4DER_EMIT_CONTACT_SPLASH,  9.0f,  0.36f, 1.2f, 0.03f, 0.0f, 0.0f, 1.0f, 0.35f, 0.75f, 0.80f, 0.85f, 1.0f },   /* RAIN */
        { SH4DER_EMIT_STREAK, SH4DER_EMIT_BLEND, SH4DER_EMIT_CONTACT_RINGS,   3.0f,  0.06f, 1.0f, 0.02f, 0.0f, 0.0f, 1.0f, 0.18f, 0.78f, 0.80f, 0.82f, 1.0f },   /* DRIZZLE */
        { SH4DER_EMIT_SPECK,  SH4DER_EMIT_BLEND, SH4DER_EMIT_CONTACT_NONE,    1.0f,  0.03f, 1.2f, 0.03f, 0.3f, 0.8f, 1.0f, 0.9f,  0.95f, 0.96f, 1.0f,  1.0f },   /* SNOW */
    };

    return kind >= 0 && kind < SH4DER_EMIT_PRESETS ? &rows[kind] : 0;
}

/** \brief Applies a preset row (this header's or another's). C only. */
static inline void sh4der_emit_preset_apply(sh4der_emit_t *emit, const sh4der_emit_preset_t *row) {
    if (!emit || !row) return;
    emit->shape = row->shape; emit->blend = row->blend; emit->contacts = row->contacts;
    emit->speed = row->speed; emit->length = row->length; emit->width = row->width; emit->size = row->size;
    emit->sway = row->sway; emit->sway_hz = row->sway_hz > 0.0f ? row->sway_hz : SH4DER_EMIT_SWAY_HZ; emit->alpha = row->alpha;
    emit->wind = row->wind;
    emit->r = row->r; emit->g = row->g; emit->b = row->b; emit->a = row->a;
}

/* kosmos:node
   id: sh4der.emit.init
   title: Emitter
   call: sh4der_emit_init
   stage: setup
   arg: emit runtime
   arg: seed int "Seed" min=0 max=65535 default=1
   see: wiki/effects/emit.md
*/
/** \brief Empties the emitter and gives it the shape pins' defaults, the RAIN row's look: a STREAK 0.36 m long and 1.2 px wide, speck 0.03 m,
    9 m/s down, no slant or sway, wind share 1, density 1, alpha 0.35, colour (0.75, 0.80, 0.85, 1), BLEND, contacts SPLASH. No header is compiled and
    nothing is sent until sh4der_emit_setup (or sh4der_emit_sink on a host). seed: give each emitter its own. */
static inline void sh4der_emit_init(sh4der_emit_t *emit, int seed) {
    unsigned i;
    uint8_t *b = (uint8_t *)emit;

    for (i = 0; i < sizeof(*emit); i++) b[i] = 0;
    emit->shape = SH4DER_EMIT_STREAK; emit->blend = SH4DER_EMIT_BLEND; emit->preset = SH4DER_EMIT_PRESETS;
    emit->contacts = SH4DER_EMIT_CONTACT_SPLASH;
    emit->length = 0.36f; emit->width = 1.2f; emit->size = 0.03f; emit->speed = 9.0f;
    emit->sway_hz = SH4DER_EMIT_SWAY_HZ; emit->wind = 1.0f; emit->density = 1.0f; emit->alpha = 0.35f;
    emit->r = 0.75f; emit->g = 0.80f; emit->b = 0.85f; emit->a = 1.0f;
    emit->seed = (uint32_t)seed;
}

/** \brief Points the emitter's sends at send(user, data, bytes). sh4der_emit_setup does this with
    the store-queue senders on the Dreamcast; a host test gives its counter. C only. */
static inline void sh4der_emit_sink(sh4der_emit_t *emit, sh4der_emit_send_fn send, void *user) {
    emit->send = send;
    emit->user = user;
}

/* kosmos:node
   id: sh4der.emit.preset
   title: Emitter preset
   call: sh4der_emit_preset
   stage: setup
   arg: emit runtime
   arg: kind choice "Preset" default=SH4DER_EMIT_RAIN
   choice: kind RAIN=SH4DER_EMIT_RAIN DRIZZLE=SH4DER_EMIT_DRIZZLE SNOW=SH4DER_EMIT_SNOW ASH=SH4DER_EMIT_ASH SPARKS=SH4DER_EMIT_SPARKS EMBERS=SH4DER_EMIT_EMBERS
   tune: SH4DER_EMIT_SWAY_HZ
   see: wiki/effects/emit.md
*/
/** \brief Applies one of the rows (SH4DER_EMIT_RAIN, _DRIZZLE, _SNOW, _ASH, _SPARKS, _EMBERS). Returns 1, or 0 for
    another kind (nothing changes). */
static inline int sh4der_emit_preset(sh4der_emit_t *emit, int kind) {
    const sh4der_emit_preset_t *row = sh4der_emit_preset_row(kind);

    if (!row) return 0;
    sh4der_emit_preset_apply(emit, row);
    emit->preset = (uint32_t)kind;
    return 1;
}

/* kosmos:node
   id: sh4der.emit.shape
   title: Emitter shape
   call: sh4der_emit_shape
   stage: frame
   arg: emit runtime
   arg: shape choice "Shape" default=SH4DER_EMIT_STREAK
   arg: length float "Length" min=0.01 max=2 default=0.36 unit=m
   arg: width float "Width" min=0.5 max=4 default=1.2 unit=px
   arg: size float "Size" min=0.005 max=0.3 default=0.03 unit=m
   arg: speed float "Speed" min=-20 max=20 default=9 unit=m/s
   arg: slant float "Slant" min=-45 max=45 default=0 unit=deg
   arg: sway float "Sway" min=0 max=1 default=0 unit=m
   arg: wind float "Wind share" min=0 max=1 default=1
   arg: density float "Density" min=0 max=1 default=1
   arg: alpha float "Alpha" min=0 max=1 default=0.35
   choice: shape STREAK=SH4DER_EMIT_STREAK SPECK=SH4DER_EMIT_SPECK
   tune: SH4DER_EMIT_SPEED_JIT
   tune: SH4DER_EMIT_MIN_PX
   tune: SH4DER_EMIT_SPECK_MAX_PX
   tune: SH4DER_EMIT_CALM_DENSITY
   tune: SH4DER_EMIT_GUST_SWAY
   tune: SH4DER_EMIT_LEAN_JIT
   tune: SH4DER_FX_SLANT_MAX
   see: wiki/effects/emit.md
*/
/** \brief The shape and motion: STREAK or SPECK, a streak's length (metres) and width (pixels), a speck's size
    (metres), the speed (metres a second down, negative up), the slant (degrees along the wind), the calm sway (metres),
    the wind share (0..1: how much the particles follow the wind), the density at gust 1 and the alpha (0..1). Each value
    is held to its pin's range; a value that is not finite is ignored. */
static inline void sh4der_emit_shape(sh4der_emit_t *emit, int shape, float length, float width, float size, float speed,
                                     float slant, float sway, float wind, float density, float alpha) {
    if (shape == SH4DER_EMIT_STREAK || shape == SH4DER_EMIT_SPECK) emit->shape = (uint32_t)shape;
    if (sh4der_finite_(length)) emit->length = sh4der_clamp_(length, 0.01f, 2.0f);
    if (sh4der_finite_(width)) emit->width = sh4der_clamp_(width, 0.5f, 4.0f);
    if (sh4der_finite_(size)) emit->size = sh4der_clamp_(size, 0.005f, 0.3f);
    if (sh4der_finite_(speed)) emit->speed = sh4der_clamp_(speed, -20.0f, 20.0f);
    if (sh4der_finite_(slant)) emit->slant = sh4der_clamp_(slant, -45.0f, 45.0f);
    if (sh4der_finite_(sway)) emit->sway = sh4der_clamp_(sway, 0.0f, 1.0f);
    if (sh4der_finite_(wind)) emit->wind = sh4der_sat_(wind);
    if (sh4der_finite_(density)) emit->density = sh4der_sat_(density);
    if (sh4der_finite_(alpha)) emit->alpha = sh4der_sat_(alpha);
}

/* kosmos:node
   id: sh4der.emit.colour
   title: Emitter colour
   call: sh4der_emit_colour
   stage: frame
   arg: emit runtime
   arg: r float "Red" min=0 max=1 default=0.75
   arg: g float "Green" min=0 max=1 default=0.80
   arg: b float "Blue" min=0 max=1 default=0.85
   arg: a float "Alpha" min=0 max=1 default=1
   arg: blend choice "Blend" default=SH4DER_EMIT_BLEND
   choice: blend BLEND=SH4DER_EMIT_BLEND ADD=SH4DER_EMIT_ADD
   see: wiki/effects/emit.md
*/
/** \brief The colour, four floats 0..1 (held to the range; a value that is not finite is ignored), and the blend. */
static inline void sh4der_emit_colour(sh4der_emit_t *emit, float r, float g, float b, float a, int blend) {
    if (sh4der_finite_(r)) emit->r = sh4der_sat_(r);
    if (sh4der_finite_(g)) emit->g = sh4der_sat_(g);
    if (sh4der_finite_(b)) emit->b = sh4der_sat_(b);
    if (sh4der_finite_(a)) emit->a = sh4der_sat_(a);
    if (blend == SH4DER_EMIT_BLEND || blend == SH4DER_EMIT_ADD) emit->blend = (uint32_t)blend;
}

/* kosmos:node
   id: sh4der.emit.contacts
   title: Emitter contacts
   call: sh4der_emit_contacts
   stage: frame
   arg: emit runtime
   arg: contacts choice "Contacts" default=SH4DER_EMIT_CONTACT_SPLASH
   choice: contacts NONE=SH4DER_EMIT_CONTACT_NONE RINGS=SH4DER_EMIT_CONTACT_RINGS SPLASH=SH4DER_EMIT_CONTACT_SPLASH
   see: wiki/effects/emit.md
*/
/** \brief What a particle leaves where it meets the ground: NONE, RINGS (a ring where it lands in a puddle) or SPLASH
    (a splash, and a ring in a puddle). Another value is ignored. */
static inline void sh4der_emit_contacts(sh4der_emit_t *emit, int contacts) {
    if (contacts == SH4DER_EMIT_CONTACT_NONE || contacts == SH4DER_EMIT_CONTACT_RINGS || contacts == SH4DER_EMIT_CONTACT_SPLASH)
        emit->contacts = (uint32_t)contacts;
}

/** \brief The packed vertex colour for a particle of alpha k (0..1): the colour, alpha = a x the shape's alpha x k. */
static inline uint32_t sh4der_emit_argb(const sh4der_emit_t *emit, float k) {
    const uint32_t ia = (uint32_t)(sh4der_sat_(emit->a * emit->alpha * k) * 255.0f + 0.5f);
    const uint32_t ir = (uint32_t)(sh4der_sat_(emit->r) * 255.0f + 0.5f), ig = (uint32_t)(sh4der_sat_(emit->g) * 255.0f + 0.5f);
    const uint32_t ib = (uint32_t)(sh4der_sat_(emit->b) * 255.0f + 0.5f);

    return (ia << 24) | (ir << 16) | (ig << 8) | ib;
}

/** \brief The field an emitter asks of sh4der_fxbase.h at a draw's weight and the world's gust: the density from
    SH4DER_EMIT_CALM_DENSITY of it at gust 0 to all of it at gust 1 (sh4der_fx_gust_density), the sway from the calm
    sway to SH4DER_EMIT_GUST_SWAY times it (sh4der_fx_gust_lead). */
static inline sh4der_fx_field_t sh4der_emit_field(const sh4der_emit_t *emit, const sh4der_fxworld_t *world, float weight) {
    sh4der_fx_field_t f;
    const float gl = sh4der_fx_gust_lead(world), gd = sh4der_fx_gust_density(world);

    f.speed = emit->speed; f.jitter = SH4DER_EMIT_SPEED_JIT;
    f.sway = emit->sway * sh4der_lerp_(1.0f, SH4DER_EMIT_GUST_SWAY, gl); f.sway_hz = emit->sway_hz;
    f.wind = emit->wind;
    f.density = emit->density * sh4der_lerp_(SH4DER_EMIT_CALM_DENSITY, 1.0f, gd);
    f.weight = weight;
    f.seed = emit->seed;
    return f;
}

/** \brief A streak's lean for this frame: its horizontal travel for each metre of fall, from the wind share x the wind at
    the lead gust level (base + gl x (peak - base)) over the fall speed, plus the slant pin, along the wind's direction.
    The scatter per streak is added at the draw; the whole lean is held under SH4DER_FX_SLANT_MAX. out[1] is 0. */
static inline void sh4der_emit_lean(const sh4der_emit_t *emit, const sh4der_fxworld_t *world, float out[3]) {
    const float gl = sh4der_fx_gust_lead(world);
    const float wl = emit->wind * sh4der_fma_(gl, world->peak - world->base, world->base);
    const float v = shz_fmaxf(sh4der_abs_(emit->speed), 0.1f);
    const shz_sincos_t sc = shz_sincosf_deg(emit->slant);
    const float k = wl * shz_invf(v) + sh4der_div_(sc.sin, sc.cos);

    out[0] = k * world->ux; out[1] = 0.0f; out[2] = k * world->uz;
}

/** \brief The streak texture, ARGB4444, row by row (not twiddled): SH4DER_EMIT_STREAK_LEN across (u, tail 0 to head 1)
    by SH4DER_EMIT_STREAK_ACROSS down (v). White; alpha a soft edge across, rising from the tail and rounded at the head. */
static inline void sh4der_emit_streak_texels(uint16_t out[SH4DER_EMIT_STREAK_LEN * SH4DER_EMIT_STREAK_ACROSS]) {
    unsigned x, y;

    for (y = 0; y < (unsigned)SH4DER_EMIT_STREAK_ACROSS; y++) {
        const float v = ((float)y + 0.5f) * (2.0f / (float)SH4DER_EMIT_STREAK_ACROSS) - 1.0f;   /* -1 .. 1 across */
        for (x = 0; x < (unsigned)SH4DER_EMIT_STREAK_LEN; x++) {
            const float u = ((float)x + 0.5f) * (1.0f / (float)SH4DER_EMIT_STREAK_LEN);         /* 0 tail .. 1 head */
            const float head = u > 0.85f ? (u - 0.85f) * (1.0f / 0.15f) : 0.0f;              /* 0 .. 1 into the head's round */
            const float r2 = v * v + head * head;
            const float across = sh4der_sat_(1.0f - r2);
            const float along = sh4der_sat_(u * (1.0f / 0.85f));
            const uint32_t a = (uint32_t)(across * along * 15.0f + 0.5f);

            out[y * (unsigned)SH4DER_EMIT_STREAK_LEN + x] = (uint16_t)((a << 12) | 0x0FFFu);
        }
    }
}

/** \brief The soft dot texture, ARGB4444, row by row: SH4DER_EMIT_DOT_SIDE a side, white, alpha (1 - r^2)^2 to the edge. */
static inline void sh4der_emit_dot_texels(uint16_t out[SH4DER_EMIT_DOT_SIDE * SH4DER_EMIT_DOT_SIDE]) {
    unsigned x, y;

    for (y = 0; y < (unsigned)SH4DER_EMIT_DOT_SIDE; y++) {
        for (x = 0; x < (unsigned)SH4DER_EMIT_DOT_SIDE; x++) {
            const float dx = ((float)x + 0.5f) * (2.0f / (float)SH4DER_EMIT_DOT_SIDE) - 1.0f;
            const float dy = ((float)y + 0.5f) * (2.0f / (float)SH4DER_EMIT_DOT_SIDE) - 1.0f;
            const float k = sh4der_sat_(1.0f - (dx * dx + dy * dy));
            const uint32_t a = (uint32_t)(k * k * 15.0f + 0.5f);

            out[y * (unsigned)SH4DER_EMIT_DOT_SIDE + x] = (uint16_t)((a << 12) | 0x0FFFu);
        }
    }
}

/* kosmos:node
   id: sh4der.emit.setup
   title: Emitter textures
   call: sh4der_emit_setup
   stage: setup
   arg: emit runtime
   tune: SH4DER_EMIT_STREAK_LEN
   tune: SH4DER_EMIT_STREAK_ACROSS
   tune: SH4DER_EMIT_DOT_SIDE
   needs: texture
   see: wiki/effects/emit.md
*/
/** \brief Dreamcast: makes the streak, dot and mask textures in video memory, compiles the seven
    headers and points the sends at the store-queue senders (sh4der_sqsend.h). Call after pvr_init
    (again after a later one). Returns 1, or 0 when video memory was short (the textured modes then
    send nothing; TRI still draws).
    The texture goes in by PVR DMA, which the transfer queue (sh4der_dmaq)
    holds from its init: call this before sh4der_dmaq_init. */
int sh4der_emit_setup(sh4der_emit_t *emit);

/** \brief Dreamcast: gives back the textures' video memory and clears the headers. C only. */
void sh4der_emit_free(sh4der_emit_t *emit);

/* kosmos:node
   id: sh4der.emit.draw
   title: Emitter draw
   call: sh4der_emit_draw
   stage: frame
   list: TR
   arg: emit runtime
   arg: world runtime
   arg: mode choice "Mode" default=SH4DER_EMIT_TRI
   arg: weight float "Weight" min=0 max=1 default=1
   choice: mode TRI=SH4DER_EMIT_TRI QUAD=SH4DER_EMIT_QUAD
   tune: SH4DER_EMIT_MAX_DRAW
   tune: SH4DER_FX_CELL
   tune: SH4DER_FX_REACH
   tune: SH4DER_FX_PER_CELL
   tune: SH4DER_FX_HEIGHT
   tune: SH4DER_FX_NEAR
   tune: SH4DER_FX_FADE_W
   static_light: yes
   see: wiki/effects/emit.md
*/
/** \brief Inside the translucent list the runtime opened: the field's particles round the eye, nearest first, at most
    SH4DER_EMIT_MAX_DRAW, as streaks or specks in mode TRI or QUAD. weight 0..1 (0 sends nothing). Returns the particles
    sent; emit->verts and emit->bytes count what went to the send hook. */
unsigned sh4der_emit_draw(sh4der_emit_t *emit, sh4der_fxworld_t *world, int mode, float weight);

/* kosmos:node
   id: sh4der.emit.dots
   title: Emitter dots
   call: sh4der_emit_draw_dots
   stage: frame
   list: PT
   arg: emit runtime
   arg: world runtime
   arg: weight float "Weight" min=0 max=1 default=1
   tune: SH4DER_EMIT_DOTS_MAX
   static_light: yes
   see: wiki/effects/emit.md
*/
/** \brief Inside the punch-through list the runtime opened: every particle as a hard round dot of the speck size, at most
    SH4DER_EMIT_DOTS_MAX. weight 0..1 (0 sends nothing). Returns the dots sent. */
unsigned sh4der_emit_draw_dots(sh4der_emit_t *emit, sh4der_fxworld_t *world, float weight);

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_EMIT_H */
