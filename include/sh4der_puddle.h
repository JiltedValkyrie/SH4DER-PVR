/*
   SH4DER-PVR: puddle (puddles that fill and dry, and rings where drops land in them)

   sh4der_puddle.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light direction; the colours are the pins.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: sh4der_puddle_init, sh4der_puddle_setup with the splash record's atlas, sh4der_puddle_step once a game
               step with the rain's weight, sh4der_puddle_draw at weight 1 with the rain's emitter
   Do:         draw it inside the translucent list the runtime opened, after the ground and before the rain
   Do not:     open or close a list or a scene round a draw; wait for the PVR in one
   See:        wiki/effects/puddle.md (settings, human guide), README.md "The puddle effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_puddle.h
    \brief   Dark puddles on the ground that grow while it rains and shrink after, and small rings where drops land in
             them, over sh4der_fxbase.h's volumes.

    Where. Hashed spots: on a lattice of SH4DER_PUDDLE_CELL squares, a square holds a puddle when its hash says so (the
    share pin, 0..1), at a place and a size from the same hash. Placed ones: up to SH4DER_PUDDLE_PLACED puddles the
    client puts down (sh4der_puddle_place), centre and radius. A puddle lies on its wet box's ground (a placed one at its
    own height) and only where a wet box covers it: its radius is held inside the wet box it stands in and outside every
    dry box, so a puddle never reaches past a box's edge or under a roof.

    Wetness. One level 0..1 in the record, moved only by sh4der_puddle_step (never by the draw; a record never stepped
    is dry): it rises toward the rain's weight over SH4DER_PUDDLE_FILL_S
    seconds and falls toward it over SH4DER_PUDDLE_DRY_S. A puddle's radius is its size x the wetness, so a light shower
    leaves small puddles and they shrink away after the rain.

    Rings. The emitter's ground contacts (sh4der_fx_contact_begin, sh4der_fx_contact_next) under SH4DER_PUDDLE_RING_LIFE
    old that land inside a puddle each give a ring there: it grows to the ring pin's size and fades. Only an emitter whose
    contacts are RINGS or SPLASH rings a puddle (DRIZZLE and RAIN by their presets). The contacts are the emitter's field
    at the draw's weight, so give the draw the weight the rain is drawn at and the rings belong to drops that were drawn.

    The look. Flat quads on the ground lifted by SH4DER_PUDDLE_LIFT, from the splash atlas (sh4der_splash.h): the blot
    cell in the puddle colour, the ring cell in the ring colour. A quad that crosses the near plane is cut there, so the
    puddle at the player's feet stays. Out to SH4DER_PUDDLE_REACH, fading over SH4DER_PUDDLE_FADE_W.

    Sending. As the emitter: one header before the first vertex, 32-byte records through the
    record's send hook (sh4der_puddle_setup points it at the store-queue senders, a host test at a
    counter), each triangle tested in screen pixels. A draw never opens or closes a list or a
    scene and never waits. No allocation, no globals; SH4ZAM maths; no call loads or reads XMTRX.

    Maturity: wiki/features.md
    The effect: dark wet patches on the ground that spread while it rains and dry after, rippling where drops land.
    Developed for: the weather (rain, drizzle).
    Use it for: a yard, a street or a path in the rain; a floor under a leak (a placed puddle with its own height).

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_PUDDLE_H
#define SH4DER_PUDDLE_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_fxbase.h"
#include "sh4der_emit.h"
#include "sh4der_splash.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_PUDDLE_PLACED     16       /**< \brief Placed puddles a record holds (index 0 .. 15). */
#define SH4DER_PUDDLE_CELL       2.0f     /**< \brief Side of a hashed spot's square, metres. */
#define SH4DER_PUDDLE_REACH      10.0f    /**< \brief Puddles and rings are drawn out to this distance from the eye, metres. */
#define SH4DER_PUDDLE_FADE_W     2.0f     /**< \brief Width of the fade that ends at the reach, metres. */
#define SH4DER_PUDDLE_FILL_S     60.0f    /**< \brief Seconds for the wetness to rise from 0 to 1 in full rain. */
#define SH4DER_PUDDLE_DRY_S      180.0f   /**< \brief Seconds for the wetness to fall from 1 to 0 with no rain. */
#define SH4DER_PUDDLE_RING_LIFE  0.7f     /**< \brief A ring lasts this long, seconds. */
#define SH4DER_PUDDLE_MAX_DRAW   32       /**< \brief Most puddles one draw sends. */
#define SH4DER_PUDDLE_RING_MAX   32       /**< \brief Most rings one draw sends. */
#define SH4DER_PUDDLE_LIFT       0.02f    /**< \brief Height of a puddle over its ground, metres. */
#define SH4DER_PUDDLE_MIN_R      0.05f    /**< \brief A puddle smaller than this radius is not drawn, metres. */
#define SH4DER_PUDDLE_NEAR       0.1f     /**< \brief View depth a quad is cut at, metres. */
/** @} */

/** \brief A placed puddle. */
typedef struct sh4der_puddle_spot {
    float c[3];                /**< \brief Centre on the ground; c[1] is its height. */
    float r;                   /**< \brief Radius when fully wet, metres (0: no puddle). */
} sh4der_puddle_spot_t;

/** \brief One puddle drawer and its wetness. Zero it with sh4der_puddle_init. */
typedef struct sh4der_puddle {
    uint32_t hdr[8] __attribute__((aligned(32)));   /**< \brief The compiled header (sh4der_puddle_setup). */
    sh4der_emit_send_fn send;  /**< \brief Where the header and vertices go (0: nothing is sent). */
    void *user;                /**< \brief Handed to send. */
    sh4der_puddle_spot_t placed[SH4DER_PUDDLE_PLACED];
    float share;               /**< \brief 0..1: the share of lattice squares that hold a puddle. */
    float size;                /**< \brief A hashed puddle's largest radius, metres. */
    float ring;                /**< \brief A ring's largest radius, metres. */
    float alpha;               /**< \brief 0..1, the rings'. */
    float r, g, b, a;          /**< \brief The puddles' colour 0..1. */
    float ring_r, ring_g, ring_b;   /**< \brief The rings' colour 0..1. */
    float wet;                 /**< \brief 0..1, the wetness now. */
    float rain;                /**< \brief The rain's weight the last step was given (0 before the first), for the client to read. */
    uint32_t seed;
    uint32_t drawn, rings, verts, bytes;   /**< \brief The last draw's puddles, rings, vertices and bytes. */
} sh4der_puddle_t;

/* kosmos:node
   id: sh4der.puddle.init
   title: Puddles
   call: sh4der_puddle_init
   stage: setup
   arg: puddle runtime
   arg: seed int "Seed" min=0 max=65535 default=1
   see: wiki/effects/puddle.md
*/
/** \brief Empties the record and gives it the pins' defaults: share 0.25, size 0.8 m, ring 0.2 m, alpha 0.4, colour
    (0.10, 0.11, 0.13, 0.5), rings (0.85, 0.88, 0.90), no placed puddle, dry. Nothing is sent until sh4der_puddle_setup
    (or sh4der_puddle_sink on a host). */
static inline void sh4der_puddle_init(sh4der_puddle_t *puddle, int seed) {
    unsigned i;
    uint8_t *b = (uint8_t *)puddle;

    for (i = 0; i < sizeof(*puddle); i++) b[i] = 0;
    puddle->share = 0.25f; puddle->size = 0.8f; puddle->ring = 0.2f; puddle->alpha = 0.4f;
    puddle->r = 0.10f; puddle->g = 0.11f; puddle->b = 0.13f; puddle->a = 0.5f;
    puddle->ring_r = 0.85f; puddle->ring_g = 0.88f; puddle->ring_b = 0.90f;
    puddle->seed = (uint32_t)seed;
}

/** \brief Points the sends at send(user, data, bytes). sh4der_puddle_setup does this with the
    store-queue senders on the Dreamcast; a host test gives its counter. C only. */
static inline void sh4der_puddle_sink(sh4der_puddle_t *puddle, sh4der_emit_send_fn send, void *user) {
    puddle->send = send;
    puddle->user = user;
}

/* kosmos:node
   id: sh4der.puddle.place
   title: Place a puddle
   call: sh4der_puddle_place
   stage: frame
   arg: puddle runtime
   arg: index int "Index" min=0 max=15 default=0
   arg: cx float "Centre x" unit=m default=0
   arg: cy float "Height" unit=m default=0
   arg: cz float "Centre z" unit=m default=0
   arg: radius float "Radius" min=0 max=5 default=0.6 unit=m
   tune: SH4DER_PUDDLE_PLACED
   see: wiki/effects/puddle.md
*/
/** \brief Puts placed puddle `index` (0 .. SH4DER_PUDDLE_PLACED - 1) at (cx, cz) on a ground at height cy, its radius
    when fully wet (metres, held to 0..5; 0 takes it away). Returns 1, or 0 for a bad index or a value that is not finite
    (the puddle is then taken away). */
static inline int sh4der_puddle_place(sh4der_puddle_t *puddle, int index, float cx, float cy, float cz, float radius) {
    sh4der_puddle_spot_t *s;

    if (index < 0 || index >= SH4DER_PUDDLE_PLACED) return 0;
    s = &puddle->placed[index];
    s->r = 0.0f;
    if (!sh4der_finite_(cx) || !sh4der_finite_(cy) || !sh4der_finite_(cz) || !sh4der_finite_(radius)) return 0;
    s->c[0] = cx; s->c[1] = cy; s->c[2] = cz;
    s->r = sh4der_clamp_(radius, 0.0f, 5.0f);
    return 1;
}

/* kosmos:node
   id: sh4der.puddle.shape
   title: Puddle shape
   call: sh4der_puddle_shape
   stage: frame
   arg: puddle runtime
   arg: share float "Share" min=0 max=1 default=0.25
   arg: size float "Size" min=0.2 max=3 default=0.8 unit=m
   arg: ring float "Ring" min=0.05 max=0.5 default=0.2 unit=m
   arg: alpha float "Ring alpha" min=0 max=1 default=0.4
   tune: SH4DER_PUDDLE_CELL
   tune: SH4DER_PUDDLE_RING_LIFE
   see: wiki/effects/puddle.md
*/
/** \brief The share of lattice squares that hold a puddle, a hashed puddle's largest radius (metres), a ring's largest
    radius (metres) and the rings' alpha, each held to its pin's range; a value that is not finite is ignored. */
static inline void sh4der_puddle_shape(sh4der_puddle_t *puddle, float share, float size, float ring, float alpha) {
    if (sh4der_finite_(share)) puddle->share = sh4der_sat_(share);
    if (sh4der_finite_(size)) puddle->size = sh4der_clamp_(size, 0.2f, 3.0f);
    if (sh4der_finite_(ring)) puddle->ring = sh4der_clamp_(ring, 0.05f, 0.5f);
    if (sh4der_finite_(alpha)) puddle->alpha = sh4der_sat_(alpha);
}

/* kosmos:node
   id: sh4der.puddle.colour
   title: Puddle colour
   call: sh4der_puddle_colour
   stage: frame
   arg: puddle runtime
   arg: r float "Red" min=0 max=1 default=0.10
   arg: g float "Green" min=0 max=1 default=0.11
   arg: b float "Blue" min=0 max=1 default=0.13
   arg: a float "Alpha" min=0 max=1 default=0.5
   see: wiki/effects/puddle.md
*/
/** \brief The puddles' colour, four floats 0..1 (held to the range; a value that is not finite is ignored). */
static inline void sh4der_puddle_colour(sh4der_puddle_t *puddle, float r, float g, float b, float a) {
    if (sh4der_finite_(r)) puddle->r = sh4der_sat_(r);
    if (sh4der_finite_(g)) puddle->g = sh4der_sat_(g);
    if (sh4der_finite_(b)) puddle->b = sh4der_sat_(b);
    if (sh4der_finite_(a)) puddle->a = sh4der_sat_(a);
}

/* kosmos:node
   id: sh4der.puddle.ring_colour
   title: Puddle ring colour
   call: sh4der_puddle_ring_colour
   stage: frame
   arg: puddle runtime
   arg: r float "Red" min=0 max=1 default=0.85
   arg: g float "Green" min=0 max=1 default=0.88
   arg: b float "Blue" min=0 max=1 default=0.90
   see: wiki/effects/puddle.md
*/
/** \brief The rings' colour, three floats 0..1 (their alpha is the shape's ring alpha). A value that is not finite is
    ignored. */
static inline void sh4der_puddle_ring_colour(sh4der_puddle_t *puddle, float r, float g, float b) {
    if (sh4der_finite_(r)) puddle->ring_r = sh4der_sat_(r);
    if (sh4der_finite_(g)) puddle->ring_g = sh4der_sat_(g);
    if (sh4der_finite_(b)) puddle->ring_b = sh4der_sat_(b);
}

/* kosmos:node
   id: sh4der.puddle.step
   title: Puddle wetness
   call: sh4der_puddle_step
   stage: step
   arg: puddle runtime
   arg: world runtime
   arg: rain float "Rain" min=0 max=1 default=1
   arg: dt runtime
   tune: SH4DER_PUDDLE_FILL_S
   tune: SH4DER_PUDDLE_DRY_S
   see: wiki/effects/puddle.md
*/
/** \brief One game step of dt seconds (0 .. SH4DER_FX_DT_MAX; a negative or not finite one is 0), once a step beside
    sh4der_fx_step on the same world: the wetness moves toward rain (the rain's weight now, 0..1; give the weight the
    rain's emitter draws at), up by dt / SH4DER_PUDDLE_FILL_S and down by dt / SH4DER_PUDDLE_DRY_S, and keeps rain. Only this call moves
    the wetness; a draw reads it and never changes it, so a record that is never stepped stays dry and draws no puddle.
    A world of 0 is a step with no rain. */
static inline void sh4der_puddle_step(sh4der_puddle_t *puddle, const sh4der_fxworld_t *world, float rain, float dt) {
    if (!world || !sh4der_finite_(rain)) rain = 0.0f;
    rain = sh4der_sat_(rain);
    if (!sh4der_finite_(dt) || !(dt > 0.0f)) dt = 0.0f;
    if (dt > SH4DER_FX_DT_MAX) dt = SH4DER_FX_DT_MAX;
    puddle->rain = rain;
    if (puddle->wet < rain) puddle->wet = shz_fminf(rain, puddle->wet + dt * (1.0f / SH4DER_PUDDLE_FILL_S));
    else puddle->wet = shz_fmaxf(rain, puddle->wet - dt * (1.0f / SH4DER_PUDDLE_DRY_S));
}

/** \brief The largest radius a puddle centred at (x, z) may have: inside the wet box it stands in (the one with the
    largest weight there) and outside every dry box; at most r. *ground gets that wet box's ground. Returns 0 or less
    when no wet box covers the point or a dry box does. C only. */
static inline float sh4der_puddle_room(const sh4der_fxworld_t *world, float x, float z, float r, float *ground) {
    float best = 0.0f, edge = -1.0f;
    int i;

    for (i = 0; i < SH4DER_FX_VOLUMES; i++) {
        const sh4der_fx_volume_t *v = &world->vol[i];
        const float ax = sh4der_abs_(x - v->c[0]), az = sh4der_abs_(z - v->c[2]);

        if (!(v->weight > 0.0f)) continue;
        if (v->dry) r = shz_fminf(r, shz_fmaxf(ax - v->h[0], az - v->h[2]));
        else if (ax <= v->h[0] && az <= v->h[2] && v->weight > best) {
            best = v->weight;
            edge = shz_fminf(v->h[0] - ax, v->h[2] - az);
            *ground = v->c[1] - v->h[1];
        }
    }
    return shz_fminf(r, edge);
}

/** \brief The hashed puddle of lattice square (ix, iz): 1 when it holds one now, with its centre (x, z), ground height
    and radius (its size from the hash x the size pin x the wetness, held by sh4der_puddle_room). C only. */
static inline int sh4der_puddle_cell(const sh4der_puddle_t *puddle, const sh4der_fxworld_t *world, int32_t ix, int32_t iz,
                                     float *x, float *z, float *ground, float *r) {
    const uint32_t h = sh4der_fx_hash(ix, iz, 0u, puddle->seed ^ 0x9D2C5680u);

    if (!(sh4der_fx_byte01(h, 3) < puddle->share)) return 0;
    *x = ((float)ix + 0.25f + 0.5f * sh4der_fx_byte01(h, 0)) * SH4DER_PUDDLE_CELL;
    *z = ((float)iz + 0.25f + 0.5f * sh4der_fx_byte01(h, 1)) * SH4DER_PUDDLE_CELL;
    *r = puddle->size * (0.6f + 0.4f * sh4der_fx_byte01(h, 2)) * puddle->wet;
    *r = sh4der_puddle_room(world, *x, *z, *r, ground);
    return *r >= SH4DER_PUDDLE_MIN_R;
}

/** \brief Placed puddle i now: 1 with its radius (its own x the wetness, held by sh4der_puddle_room; on its own
    height) when it is there. C only. */
static inline int sh4der_puddle_placed_now(const sh4der_puddle_t *puddle, const sh4der_fxworld_t *world, unsigned i, float *r) {
    const sh4der_puddle_spot_t *s = &puddle->placed[i];
    float ground = 0.0f;

    if (!(s->r > 0.0f)) return 0;
    *r = sh4der_puddle_room(world, s->c[0], s->c[2], s->r * puddle->wet, &ground);
    return *r >= SH4DER_PUDDLE_MIN_R;
}

/** \brief Whether (x, z) is inside a puddle now: 1 with that puddle's ground height, or 0. Placed puddles first, then
    the hashed ones of the nine lattice squares round the point. C only. */
static inline int sh4der_puddle_inside(const sh4der_puddle_t *puddle, const sh4der_fxworld_t *world, float x, float z, float *ground) {
    const int32_t cx = (int32_t)shz_floorf(x * (1.0f / SH4DER_PUDDLE_CELL)), cz = (int32_t)shz_floorf(z * (1.0f / SH4DER_PUDDLE_CELL));
    unsigned i;
    int32_t dx, dz;

    for (i = 0; i < (unsigned)SH4DER_PUDDLE_PLACED; i++) {
        const sh4der_puddle_spot_t *s = &puddle->placed[i];
        float r;

        if (sh4der_puddle_placed_now(puddle, world, i, &r) && sh4der_len2_(x - s->c[0], z - s->c[2]) < r * r) { *ground = s->c[1]; return 1; }
    }
    for (dz = -1; dz <= 1; dz++) for (dx = -1; dx <= 1; dx++) {
        float px, pz, g = 0.0f, r;

        if (sh4der_puddle_cell(puddle, world, cx + dx, cz + dz, &px, &pz, &g, &r) && sh4der_len2_(x - px, z - pz) < r * r) { *ground = g; return 1; }
    }
    return 0;
}

/* kosmos:node
   id: sh4der.puddle.setup
   title: Puddle header
   call: sh4der_puddle_setup
   stage: setup
   arg: puddle runtime
   arg: splash runtime
   needs: texture
   see: wiki/effects/puddle.md
*/
/** \brief Dreamcast: compiles the header over the splash record's atlas (sh4der_splash_setup
    first; the atlas stays the splash record's) and points the sends at the store-queue senders
    (sh4der_sqsend.h). Call after pvr_init (again after a later one). Returns 1, or 0 when
    the splash record has no atlas (nothing is then drawn). */
int sh4der_puddle_setup(sh4der_puddle_t *puddle, const sh4der_splash_t *splash);

/** \brief Dreamcast: clears the header (the atlas is the splash record's). C only. */
void sh4der_puddle_free(sh4der_puddle_t *puddle);

/* kosmos:node
   id: sh4der.puddle.draw
   title: Draw puddles
   call: sh4der_puddle_draw
   stage: frame
   list: TR
   arg: puddle runtime
   arg: emit runtime
   arg: world runtime
   arg: weight float "Weight" min=0 max=1 default=1
   tune: SH4DER_PUDDLE_REACH
   tune: SH4DER_PUDDLE_FADE_W
   tune: SH4DER_PUDDLE_MAX_DRAW
   tune: SH4DER_PUDDLE_RING_MAX
   tune: SH4DER_PUDDLE_LIFT
   tune: SH4DER_PUDDLE_MIN_R
   tune: SH4DER_PUDDLE_NEAR
   static_light: yes
   see: wiki/effects/puddle.md
*/
/** \brief Draws the puddles (placed first, then the hashed ones nearest first, at most SH4DER_PUDDLE_MAX_DRAW) and the
    rings of the emitter's drops that land in them (at most SH4DER_PUDDLE_RING_MAX) into the open translucent list. The
    weight scales them all (1 shows them as the wetness says; 0 sends nothing). The emitter may be 0: no rings. Returns
    the puddles and rings drawn. */
unsigned sh4der_puddle_draw(sh4der_puddle_t *puddle, const sh4der_emit_t *emit, sh4der_fxworld_t *world, float weight);

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_PUDDLE_H */
