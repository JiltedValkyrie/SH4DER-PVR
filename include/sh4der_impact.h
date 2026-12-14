/*
   ██╗███╗   ███╗██████╗  █████╗  ██████╗████████╗
   ██║████╗ ████║██╔══██╗██╔══██╗██╔════╝╚══██╔══╝
   ██║██╔████╔██║██████╔╝███████║██║        ██║
   ██║██║╚██╔╝██║██╔═══╝ ██╔══██║██║        ██║
   ██║██║ ╚═╝ ██║██║     ██║  ██║╚██████╗   ██║
   ╚═╝╚═╝     ╚═╝╚═╝     ╚═╝  ╚═╝ ╚═════╝   ╚═╝

   SH4DER-PVR: impact (bullet and rocket hits: dust, sparks, a hole; a flash, a fireball, smoke, a ground ring, debris, a scorch)

   sh4der_impact.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   Settings: wiki/effects/impact.md
   Start with: the layer tables as they are; SH4DER_IMPACT_BULLETS 48, SH4DER_IMPACT_ROCKETS 2;
               one 64 x 64 ARGB4444 sheet (8 KB, sh4der_impact_sheet); the camera shake through sh4der_shake.h with
               reach 80 m (the other fields sh4der_shake_init's); the view's focal length taken live every frame
   Do:        draw the translucent part inside the translucent list after the world, and the punch-through part
               inside the punch-through list; spread a stream of hits (sh4der_impact_near)
   Do not:     send your own quads without the area test (sh4der_tri_area_ok); draw before sh4der_impact_init
*/

/** \file    sh4der_impact.h
    \brief   Bullet and rocket impacts on flat ground: dust, sparks and a hole for a bullet; a flash, a fireball, smoke,
             a shock ring on the ground, tumbling debris, a scorch and its embers for a rocket; their camera shake.

    STATE. The only state is a list of impact events: where, which kind, how old, a seed. Bullets keep the last
    SH4DER_IMPACT_BULLETS, rockets the last SH4DER_IMPACT_ROCKETS, and a new one takes the oldest slot of its kind, so a
    hole never takes a rocket's scorch. Every particle of an impact is a pure function of (the event, its layer, its
    index, the event's age), as sh4der_motes.h's specks are: its start, its velocity and its spin come from
    sh4der_motes_hash01 of the event's seed, its place is the closed form under gravity (p + v t - g t^2 / 2), its size
    and colour follow its life. Nothing is stored a particle: there is no particle pool, and the cost of full auto is
    the event list alone.

    LAYERS. An impact is a short table of layers (sh4der_impact_layer_t): n particles of one sheet cell and one blend
    (added, blended or punch-through), a life, a half size from start to end (eased out or in a line), a colour from
    start to end (its RGB in a line, over the life or a set time; its alpha held for a share of the life first), a lift
    and a sideways scatter at birth, a speed up and sideways, a spin rate, gravity, an end on the ground, and its pixel
    rules: a least half size, a size under which it is not drawn at all. A flat layer is a square lying on the ground at
    its lift; the others face the camera. sh4der_impact_bullet_layers here and sh4der_impact_rocket_layers
    (sh4der_impact_rocket.h) are the defaults.

    THE FRAME BUDGET. A draw sends at most SH4DER_IMPACT_PARTICLES camera-facing quads, SH4DER_IMPACT_MARKS blended flat
    ones and SH4DER_IMPACT_GLOWS added flat ones (sh4der_impact_budget_t, one a frame). The walk takes the rockets first,
    then the bullets from the newest, so what is cut is the oldest bullets' dust and sparks and the oldest holes. The
    punch-through and the translucent draws share one budget; sh4der_impact_budget_init holds room for the debris alive
    now, so the lists can be drawn in either order.

    DRAW. sh4der_impact_next walks the quads of one blend and one form, in view space, with the sheet's UV and the colour
    now: the camera-facing ones through sh4der_spark_quad (sh4der_spark.h, called as it is), the flat ones as a square on
    the ground turned by its spin. The view (sh4der_spark_view_t) carries the focal length: give it the camera's live one,
    every frame. The KallistiOS side (src/sh4der_impact.c) sends the blended marks, the blended particles, then the added
    ones, each kind under its own header, and the debris on the punch-through list; both guards of sh4der_guard.h hold.
    The sheet is made here (sh4der_impact_sheet: 2 x 2 cells of 32 x 32, white, its alpha the shape: a soft puff, a
    four-point spark, a ragged blot, a thin ring), tinted by the vertex colour. No mipmaps: a far particle is held at its
    least size instead.

    REUSED, called as they are: sh4der_spark_quad and sh4der_spark_view_t, sh4der_spark_screen_t and sh4der_spark_depth
    (sh4der_spark.h), sh4der_motes_hash01 (sh4der_motes.h), sh4der_tri_area_ok and sh4der_poly_hdr_ok (sh4der_guard.h),
    sh4der_shake_at and sh4der_shake_add (sh4der_shake.h). sh4der_spark's pool is not used: it has no growth, no colour
    lerp, no blended or punch-through header and no flat quad.

    THE GROUND. A flat layer lies at its `lift` over y 0 (the hole 2.5 cm, its core 3 cm, the scorch 2 cm, the embers
    3 cm, the ring 4 cm), with a depth test of "equal or nearer" (GEQUAL on the 1 / z key). One rule, a lift in world
    metres. A far, slanted view may put the lift under one depth step, so a mark fights the ground
    or another mark. Then lift the marks to 0.05 m, or scale a mark's 1 / z key by 1.0005 (sh4der_spark_screen_t
    z_scale).

    ONE TILE. Translucent triangles stacked in one 32 x 32 pixel tile are what the PVR pays most for. A stream of hits on
    one spot stacks every live hole and puff there. The budget holds the frame to SH4DER_IMPACT_QUADS_MAX quads, but not
    out of one tile: spread the hits (a weapon's own scatter does), lower SH4DER_IMPACT_BULLETS, or drop a hit that
    sh4der_impact_near finds within a hole's size of a live one.

    SHAKE. sh4der_impact_shake sums sh4der_shake.h's shake over the live impacts for an eye: an offset in camera axes,
    metres, and a roll, for the caller's own camera.

    Units: metres, y up, ground at y 0, seconds. Memory: sh4der_impact_t is (BULLETS + ROCKETS) x 24 B + 16 B (1,216 B at
    the defaults); the draw holds three polygon headers (96 B) and the sheet's RAM copy (8,192 B). VRAM: the sheet, 8,192 B. No allocation, no globals in
    the header. SH4ZAM through sh4der_core.h.

    Maturity: wiki/features.md
    The effect: a shot kicks up dust and sparks and leaves a hole; a rocket flashes, burns, smokes, throws debris, sends
      a ring along the ground, scorches it and shakes the camera.
    Typical use: a shooting range, a war game's impacts, a mortar, a grenade.
    Use it for: any hit on flat ground that wants a few dozen particles and a mark, with no lighting.
    \author Jilted Valkyrie
*/

#ifndef SH4DER_IMPACT_H
#define SH4DER_IMPACT_H

#include "sh4der_motes.h"
#include "sh4der_guard.h"
#include "sh4der_shake.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_IMPACT_BULLETS      48u     /**< \brief Bullet impacts kept (each with its hole); the oldest is replaced. */
#define SH4DER_IMPACT_ROCKETS      2u      /**< \brief Rocket impacts kept (each with its scorch); the oldest is replaced. */
#define SH4DER_IMPACT_PARTICLES    64u     /**< \brief Camera-facing quads a frame at most (both lists). */
#define SH4DER_IMPACT_MARKS        48u     /**< \brief Blended flat quads a frame at most (holes, their cores, scorches). */
#define SH4DER_IMPACT_GLOWS        3u      /**< \brief Added flat quads a frame at most (rings, embers). */
#define SH4DER_IMPACT_GRAVITY      9.8f    /**< \brief Metres a second squared, down. */
#define SH4DER_IMPACT_MAX_PX       160.0f  /**< \brief Largest half size of a camera-facing quad on screen, pixels. */
#define SH4DER_IMPACT_SHAKE_ROCKET 1.0f    /**< \brief A rocket's shake strength (sh4der_shake_at, 0 .. 1). */
#define SH4DER_IMPACT_SHAKE_BULLET 0.02f   /**< \brief A bullet's (under sh4der_shake_init's cutoff 0.05: none by default). */
#define SH4DER_IMPACT_SHEET        64u     /**< \brief The sheet's side, texels (2 x 2 cells). */
/** @} */

/** \brief The most quads a frame (4 vertices each): 115 at the defaults. */
#define SH4DER_IMPACT_QUADS_MAX (SH4DER_IMPACT_PARTICLES + SH4DER_IMPACT_MARKS + SH4DER_IMPACT_GLOWS)

#define SH4DER_IMPACT_BULLET 0u            /**< \brief A bullet's impact. */
#define SH4DER_IMPACT_ROCKET 1u            /**< \brief A rocket's impact. */

#define SH4DER_IMPACT_PUFF  0u             /**< \brief Sheet cell: a soft round puff (top left). */
#define SH4DER_IMPACT_SPARK 1u             /**< \brief Sheet cell: a four-point spark (top right). */
#define SH4DER_IMPACT_BLOT  2u             /**< \brief Sheet cell: a blot with a ragged edge (bottom left). */
#define SH4DER_IMPACT_RING  3u             /**< \brief Sheet cell: a thin ring at 13.5 / 16 of the half size (bottom right). */

#define SH4DER_IMPACT_ADD   0u             /**< \brief Blend: added (source alpha, one), translucent list. */
#define SH4DER_IMPACT_BLEND 1u             /**< \brief Blend: over (source alpha, one minus source alpha), translucent list. */
#define SH4DER_IMPACT_PUNCH 2u             /**< \brief Punch-through list: opaque where the sheet's alpha is. */

#define SH4DER_IMPACT_GRAV  1u             /**< \brief Layer flag: falls under gravity. */
#define SH4DER_IMPACT_LAND  2u             /**< \brief Layer flag: a particle ends when it reaches the ground (y <= 0). */
#define SH4DER_IMPACT_FLAT  4u             /**< \brief Layer flag: a square lying on the ground at `lift`, not facing the camera. */
#define SH4DER_IMPACT_EASE  8u             /**< \brief Layer flag: the size eases out, a + (b - a)(1 - (1 - t)^2); else a line. */

/** \brief One layer of an impact: n particles alike but for the hash. */
typedef struct sh4der_impact_layer {
    uint8_t n, cell, blend, flags;
    float life, life_step;     /**< \brief Seconds: particle i lives life + i x life_step. */
    float half0, half1;        /**< \brief Half size at birth and at the end, metres. */
    uint32_t argb0, argb1;     /**< \brief Colour at birth and at the end (alpha in the top byte). */
    float hold;                /**< \brief Share of the life the alpha stays at its start before it goes in a line to its end. */
    float col_time;            /**< \brief Seconds over which the RGB goes from start to end, then stays (0: over the whole life). */
    float lift;                /**< \brief Start height over the impact (a flat layer: its height over the ground). */
    float scatter;             /**< \brief Start moved sideways up to this, metres. */
    float up0, up1;            /**< \brief Speed up, metres a second, from up0 to up1 by the hash. */
    float side;                /**< \brief Speed sideways, up to this, metres a second. */
    float spin_rate;           /**< \brief Turns at up to this, radians a second, either way (0: a fixed random turn). */
    float min_px;              /**< \brief Least half size on screen, pixels (0: none). */
    float show_px;             /**< \brief Not drawn while its half size on screen is under this, pixels (0: always). */
} sh4der_impact_layer_t;

/* Ticks of 1/60 s written as seconds. */
#define SH4DER_IMPACT_T_(ticks) ((float)(ticks) * (1.0f / 60.0f))

/** \brief A bullet: a dust puff, sparks, a hole (a pale chipped rim; a dark core only where it shows). Tune on screen. */
static const sh4der_impact_layer_t sh4der_impact_bullet_layers[] = {
    /*  n  cell                 blend                flags                                     life                  step                 half0  half1  argb0        argb1        hold   col   lift    scat  up0   up1   side  spin  min   show */
    {   2, SH4DER_IMPACT_PUFF,  SH4DER_IMPACT_BLEND, SH4DER_IMPACT_EASE,                       SH4DER_IMPACT_T_(24), SH4DER_IMPACT_T_(6), 0.15f, 0.75f, 0x90A09480u, 0x00A09480u, 0.0f,  0.0f, 0.15f,  0.0f, 0.6f, 1.2f, 0.4f, 0.0f, 2.0f, 0.0f },
    {   4, SH4DER_IMPACT_SPARK, SH4DER_IMPACT_ADD,   SH4DER_IMPACT_GRAV | SH4DER_IMPACT_LAND,  SH4DER_IMPACT_T_(14), SH4DER_IMPACT_T_(2), 0.12f, 0.04f, 0xFFFFE0A0u, 0x00FF6A2Bu, 0.0f,  0.0f, 0.02f,  0.0f, 2.0f, 6.0f, 3.0f, 0.0f, 1.0f, 0.0f },
    {   1, SH4DER_IMPACT_BLOT,  SH4DER_IMPACT_BLEND, SH4DER_IMPACT_FLAT,                       4.0f,                 0.0f,                0.30f, 0.30f, 0xB0807868u, 0x00807868u, 0.62f, 0.0f, 0.025f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.5f, 0.0f },
    {   1, SH4DER_IMPACT_PUFF,  SH4DER_IMPACT_BLEND, SH4DER_IMPACT_FLAT,                       4.0f,                 0.0f,                0.16f, 0.16f, 0xFF050506u, 0x00050506u, 0.62f, 0.0f, 0.03f,  0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f },
};
#define SH4DER_IMPACT_BULLET_LAYERS (sizeof sh4der_impact_bullet_layers / sizeof sh4der_impact_bullet_layers[0])

/* The rocket's layers live in their own file. */
#include "sh4der_impact_rocket.h"

/** \brief One impact. */
typedef struct sh4der_impact_event {
    float p[3];                /**< \brief Where, world metres (y raised to 0 when it was under). */
    float age;                 /**< \brief Seconds since it hit; negative: an empty slot. */
    uint32_t seed;             /**< \brief Its own hash input. */
    uint32_t kind;             /**< \brief SH4DER_IMPACT_BULLET or _ROCKET. */
} sh4der_impact_event_t;

/** \brief Every impact. sh4der_impact_reset before the first spawn. */
typedef struct sh4der_impact {
    sh4der_impact_event_t bullet[SH4DER_IMPACT_BULLETS];
    sh4der_impact_event_t rocket[SH4DER_IMPACT_ROCKETS];
    uint32_t next_bullet, next_rocket;     /**< \brief Slot the next one takes (the oldest: every impact of a kind lasts as long). */
    uint32_t seed;                         /**< \brief Counts spawns; each event's seed is drawn from it. */
    uint32_t refused;                      /**< \brief Spawns refused (a bad kind or a point that is not finite). */
} sh4der_impact_t;

/** \brief What a frame may still send (sh4der_impact_budget_init once a frame, before the first draw). */
typedef struct sh4der_impact_budget {
    uint32_t particles, marks, glows;
    uint32_t punch;            /**< \brief Of `particles`, held for the punch-through ones still to come (the rockets' debris). */
} sh4der_impact_budget_t;

/** \brief The layers of a kind, and how many. */
static inline const sh4der_impact_layer_t *sh4der_impact_layers(uint32_t kind, unsigned *count) {
    if (kind == SH4DER_IMPACT_ROCKET) { *count = (unsigned)SH4DER_IMPACT_ROCKET_LAYERS; return sh4der_impact_rocket_layers; }
    *count = (unsigned)SH4DER_IMPACT_BULLET_LAYERS;
    return sh4der_impact_bullet_layers;
}

/** \brief How long an impact of a kind lasts: its longest particle, seconds (a rocket's scorch, 10 s, outlasts its shake). */
static inline float sh4der_impact_life(uint32_t kind) {
    unsigned n, i;
    const sh4der_impact_layer_t *l = sh4der_impact_layers(kind, &n);
    float m = 0.0f;

    for (i = 0; i < n; i++) {
        const float e = sh4der_fma_((float)(l[i].n ? l[i].n - 1u : 0u), l[i].life_step, l[i].life);
        if (e > m) m = e;
    }
    return m;
}

/** \brief Empties every slot. */
static inline void sh4der_impact_reset(sh4der_impact_t *im) {
    unsigned i;

    for (i = 0; i < SH4DER_IMPACT_BULLETS; i++) { im->bullet[i].age = -1.0f; im->bullet[i].kind = SH4DER_IMPACT_BULLET; }
    for (i = 0; i < SH4DER_IMPACT_ROCKETS; i++) { im->rocket[i].age = -1.0f; im->rocket[i].kind = SH4DER_IMPACT_ROCKET; }
    im->next_bullet = im->next_rocket = 0u;
    im->seed = 0u;
    im->refused = 0u;
}

/** \brief A hit of a kind at (x, y, z) world metres; a y under the ground is raised to it. It takes the oldest slot of
    its kind. Returns 1, or 0 (counted in `refused`) for a bad kind or a point that is not finite. */
static inline int sh4der_impact_spawn(sh4der_impact_t *im, uint32_t kind, float x, float y, float z) {
    sh4der_impact_event_t *e;

    if ((kind != SH4DER_IMPACT_BULLET && kind != SH4DER_IMPACT_ROCKET) || !sh4der_finite_(x) || !sh4der_finite_(y) || !sh4der_finite_(z)) {
        im->refused++;
        return 0;
    }
    if (kind == SH4DER_IMPACT_ROCKET) { e = &im->rocket[im->next_rocket]; im->next_rocket = (im->next_rocket + 1u) % SH4DER_IMPACT_ROCKETS; }
    else { e = &im->bullet[im->next_bullet]; im->next_bullet = (im->next_bullet + 1u) % SH4DER_IMPACT_BULLETS; }
    e->p[0] = x; e->p[1] = y < 0.0f ? 0.0f : y; e->p[2] = z;
    e->age = 0.0f;
    e->kind = kind;
    e->seed = (++im->seed) * 7919u;
    return 1;
}

/** \brief 1 when a live impact of the kind lies within `dist` metres of (x, z) on the ground: a caller can drop a hit
    there, so a stream on one spot does not stack its holes in one tile. */
static inline int sh4der_impact_near(const sh4der_impact_t *im, uint32_t kind, float x, float z, float dist) {
    const sh4der_impact_event_t *e = kind == SH4DER_IMPACT_ROCKET ? im->rocket : im->bullet;
    const unsigned n = kind == SH4DER_IMPACT_ROCKET ? SH4DER_IMPACT_ROCKETS : SH4DER_IMPACT_BULLETS;
    unsigned i;

    for (i = 0; i < n; i++) {
        if (e[i].age >= 0.0f && shz_vec2_distance_sqr(shz_vec2_init(e[i].p[0], e[i].p[2]), shz_vec2_init(x, z)) < dist * dist) return 1;
    }
    return 0;
}

/** \brief Once a tick: every impact ages by dt seconds; one past its kind's life is emptied. A dt that is not finite or
    not positive changes nothing. */
static inline void sh4der_impact_step(sh4der_impact_t *im, float dt) {
    const float lb = sh4der_impact_life(SH4DER_IMPACT_BULLET), lr = sh4der_impact_life(SH4DER_IMPACT_ROCKET);
    unsigned i;

    if (!sh4der_finite_(dt) || !(dt > 0.0f)) return;
    for (i = 0; i < SH4DER_IMPACT_BULLETS; i++)
        if (im->bullet[i].age >= 0.0f && (im->bullet[i].age += dt) >= lb) im->bullet[i].age = -1.0f;
    for (i = 0; i < SH4DER_IMPACT_ROCKETS; i++)
        if (im->rocket[i].age >= 0.0f && (im->rocket[i].age += dt) >= lr) im->rocket[i].age = -1.0f;
}

/** \brief One byte lane a to b by t (0 .. 1). */
static inline uint32_t sh4der_impact_lerp8_(uint32_t a, uint32_t b, float t) {
    return (uint32_t)(sh4der_lerp_((float)a, (float)b, sh4der_sat_(t)) + 0.5f);
}

/** \brief One particle at an impact's age. */
typedef struct sh4der_impact_part {
    float p[3];                /**< \brief Centre, world metres. */
    float half;                /**< \brief Half size, metres (before the pixel rules). */
    float spin;                /**< \brief Turn, radians (about the view axis, or about y for a flat one). */
    uint32_t argb;             /**< \brief Colour now. */
} sh4der_impact_part_t;

/** \brief Particle i of layer `layer` (its table entry `l`) of event `e` now. Returns 1 when it is alive (born, not past
    its life, not landed); the pixel rules are the walk's. */
static inline int sh4der_impact_part(const sh4der_impact_layer_t *l, unsigned layer, const sh4der_impact_event_t *e, unsigned i,
                                     sh4der_impact_part_t *out) {
    const uint32_t id = e->seed + layer * 64u + i;
    const float life = sh4der_fma_((float)i, l->life_step, l->life), t = e->age;
    float f, g, sn, cs, up, sd, sc, ta, tc;
    uint32_t a, r, gg, b;

    if (t < 0.0f || !(life > 0.0f) || t >= life) return 0;
    f = sh4der_div_(t, life);
    sh4der_sincos_(SHZ_F_TAU * sh4der_motes_hash01(id, 1u), &sn, &cs);
    up = sh4der_lerp_(l->up0, l->up1, sh4der_motes_hash01(id, 2u));
    sd = l->side * sh4der_motes_hash01(id, 3u);
    sc = l->scatter * sh4der_motes_hash01(id, 4u);
    out->p[0] = sh4der_fma_(cs, sh4der_fma_(sd, t, sc), e->p[0]);
    out->p[2] = sh4der_fma_(sn, sh4der_fma_(sd, t, sc), e->p[2]);
    out->p[1] = sh4der_fma_(up, t, e->p[1] + l->lift);
    if (l->flags & SH4DER_IMPACT_GRAV) out->p[1] = sh4der_fma_(-0.5f * SH4DER_IMPACT_GRAVITY * t, t, out->p[1]);
    if ((l->flags & SH4DER_IMPACT_LAND) && t > 0.0f && out->p[1] <= 0.0f) return 0;
    g = (l->flags & SH4DER_IMPACT_EASE) ? f * (2.0f - f) : f;          /* 1 - (1 - f)^2 */
    out->half = sh4der_lerp_(l->half0, l->half1, g);
    out->spin = sh4der_fma_(l->spin_rate * sh4der_fma_(2.0f, sh4der_motes_hash01(id, 6u), -1.0f), t,
                            SHZ_F_TAU * sh4der_motes_hash01(id, 5u));
    ta = l->hold < 1.0f ? sh4der_div_(f - l->hold, 1.0f - l->hold) : 0.0f;
    tc = l->col_time > 0.0f ? sh4der_div_(t, l->col_time) : f;
    a = sh4der_impact_lerp8_(l->argb0 >> 24, l->argb1 >> 24, ta);
    r = sh4der_impact_lerp8_((l->argb0 >> 16) & 0xFFu, (l->argb1 >> 16) & 0xFFu, tc);
    gg = sh4der_impact_lerp8_((l->argb0 >> 8) & 0xFFu, (l->argb1 >> 8) & 0xFFu, tc);
    b = sh4der_impact_lerp8_(l->argb0 & 0xFFu, l->argb1 & 0xFFu, tc);
    out->argb = (a << 24) | (r << 16) | (gg << 8) | b;
    return 1;
}

/** \brief A full budget for a new frame, with room held for the punch-through particles alive now (counted whether on
    screen or not), so the debris keeps its place behind the rockets whichever list is drawn first. */
static inline void sh4der_impact_budget_init(sh4der_impact_budget_t *b, const sh4der_impact_t *im) {
    unsigned r, l, i, nl;

    b->particles = SH4DER_IMPACT_PARTICLES; b->marks = SH4DER_IMPACT_MARKS; b->glows = SH4DER_IMPACT_GLOWS;
    b->punch = 0u;
    if (!im) return;
    for (r = 0; r < SH4DER_IMPACT_ROCKETS; r++) {
        const sh4der_impact_layer_t *ls = sh4der_impact_layers(SH4DER_IMPACT_ROCKET, &nl);

        if (im->rocket[r].age < 0.0f) continue;
        for (l = 0; l < nl; l++) {
            sh4der_impact_part_t pt;

            if (ls[l].blend != SH4DER_IMPACT_PUNCH || (ls[l].flags & SH4DER_IMPACT_FLAT)) continue;
            for (i = 0; i < ls[l].n; i++) b->punch += (uint32_t)sh4der_impact_part(&ls[l], l, &im->rocket[r], i, &pt);
        }
    }
    if (b->punch > b->particles) b->punch = b->particles;
}

/** \brief A walk over the quads of one blend and one form (sh4der_impact_next). Zero it, set `blend` and `flat`, then call
    next until it gives 0. The draw walks the blended flat ones (the marks), the blended camera-facing ones (dust, smoke),
    then the added ones, so dust lies over a mark and the added light over both; the punch-through ones on their list. */
typedef struct sh4der_impact_iter {
    uint32_t blend;            /**< \brief SH4DER_IMPACT_ADD, _BLEND or _PUNCH. */
    uint32_t flat;             /**< \brief 1: only the flat layers; 0: only the camera-facing ones; 2: both. */
    uint32_t slot, layer, i;   /**< \brief Where the walk is: rockets first, then bullets, each from the newest. */
} sh4der_impact_iter_t;

/* The event at walk position s: rockets newest first, then bullets newest first. */
static inline const sh4der_impact_event_t *sh4der_impact_at_(const sh4der_impact_t *im, uint32_t s) {
    if (s < SH4DER_IMPACT_ROCKETS) return &im->rocket[(im->next_rocket + 2u * SH4DER_IMPACT_ROCKETS - 1u - s) % SH4DER_IMPACT_ROCKETS];
    s -= SH4DER_IMPACT_ROCKETS;
    return &im->bullet[(im->next_bullet + 2u * SH4DER_IMPACT_BULLETS - 1u - s) % SH4DER_IMPACT_BULLETS];
}

/* The sheet cell's UV corners (2 x 2 cells), inset half a texel. */
static inline void sh4der_impact_cell_uv_(unsigned cell, float *u0, float *v0, float *u1, float *v1) {
    const float in = 0.5f / (float)SH4DER_IMPACT_SHEET;

    *u0 = (float)(cell & 1u) * 0.5f + in; *u1 = *u0 + 0.5f - 2.0f * in;
    *v0 = (float)((cell >> 1) & 1u) * 0.5f + in; *v1 = *v0 + 0.5f - 2.0f * in;
}

/** \brief The next quad of the walk, in view space (x right, y up, z depth), strip order 0 1 2 3, with its UV and colour,
    and one taken from the budget. Returns 1, or 0 when the walk is over or its part of the budget is spent. Skipped: a
    camera-facing quad nearer than the near plane, a flat one with a corner nearer, one under its show size. Pixel rules on
    the view's focal length: the least half size (both forms), the SH4DER_IMPACT_MAX_PX cap (camera-facing). The two
    triangles are (0 1 2) and (1 2 3). */
static inline int sh4der_impact_next(const sh4der_impact_t *im, const sh4der_spark_view_t *vw, sh4der_impact_budget_t *bud,
                                     sh4der_impact_iter_t *it, sh4der_spark_vtx_t out[4]) {
    const uint32_t slots = SH4DER_IMPACT_BULLETS + SH4DER_IMPACT_ROCKETS;

    if (!im || !vw || !bud || !it || !(vw->near_z > 0.0f) || !(vw->focal_px > 0.0f)) return 0;
    for (; it->slot < slots; it->slot++, it->layer = 0u, it->i = 0u) {
        const sh4der_impact_event_t *e = sh4der_impact_at_(im, it->slot);
        unsigned nl;
        const sh4der_impact_layer_t *ls;

        if (e->age < 0.0f) continue;
        ls = sh4der_impact_layers(e->kind, &nl);
        for (; it->layer < nl; it->layer++, it->i = 0u) {
            const sh4der_impact_layer_t *l = &ls[it->layer];
            const uint32_t flat = (l->flags & SH4DER_IMPACT_FLAT) ? 1u : 0u, punch = !flat && l->blend == SH4DER_IMPACT_PUNCH;
            uint32_t *left;

            if (l->blend != it->blend || (it->flat < 2u && flat != it->flat)) continue;
            left = !flat ? &bud->particles : l->blend == SH4DER_IMPACT_ADD ? &bud->glows : &bud->marks;
            while (it->i < l->n) {
                sh4der_impact_part_t pt;
                float u0, v0, u1, v1, c[3], half, px;
                const unsigned i = it->i++;
                int k;

                if (!*left || (!flat && !punch && bud->particles <= bud->punch)) return 0;
                if (!sh4der_impact_part(l, it->layer, e, i, &pt)) continue;
                sh4der_spark_to_view_(vw, pt.p, c);
                if (c[2] < vw->near_z) continue;
                half = pt.half;
                px = sh4der_div_(half * vw->focal_px, c[2]);                 /* half size on screen, pixels */
                if (l->show_px > 0.0f && px < l->show_px) continue;
                if (l->min_px > 0.0f && px < l->min_px) half = sh4der_div_(l->min_px * c[2], vw->focal_px);
                if (!flat && px > SH4DER_IMPACT_MAX_PX) half = sh4der_div_(SH4DER_IMPACT_MAX_PX * c[2], vw->focal_px);
                if (!(half > 0.0f)) continue;
                sh4der_impact_cell_uv_(l->cell, &u0, &v0, &u1, &v1);
                if (flat) {
                    float w[3];
                    static const float cx[4] = { -1.0f, -1.0f, 1.0f, 1.0f }, cz[4] = { -1.0f, 1.0f, -1.0f, 1.0f };

                    const shz_sincos_t sc = shz_sincosf(pt.spin);

                    for (k = 0; k < 4; k++) {
                        const shz_vec2_t o = shz_vec2_rotate_(shz_vec2_init(cx[k] * half, cz[k] * half), sc);

                        w[0] = pt.p[0] + o.x; w[1] = pt.p[1]; w[2] = pt.p[2] + o.y;
                        sh4der_spark_to_view_(vw, w, c);
                        if (c[2] < vw->near_z) break;
                        out[k].x = c[0]; out[k].y = c[1]; out[k].z = c[2];
                        out[k].u = k < 2 ? u0 : u1; out[k].v = (k & 1) ? v1 : v0;
                        out[k].argb = pt.argb;
                    }
                    if (k < 4) continue;
                } else {
                    sh4der_spark_t s = { 0 };
                    sh4der_spark_view_t one = *vw;

                    s.p[0] = pt.p[0]; s.p[1] = pt.p[1]; s.p[2] = pt.p[2];
                    s.q[0] = half; s.q[1] = pt.spin;
                    s.argb = pt.argb; s.life_ms = 1u; s.cell = (uint8_t)l->cell;
                    s.shape = SH4DER_SPARK_BILLBOARD;
                    one.cols = 2u; one.rows = 2u; one.inset = 0.5f / (float)SH4DER_IMPACT_SHEET;
                    if (!sh4der_spark_quad(&s, &one, out)) continue;
                    for (k = 0; k < 4; k++) out[k].argb = pt.argb;   /* the colour with its alpha (the quad gives alpha 0xFF) */
                }
                (*left)--;
                if (punch && bud->punch) bud->punch--;
                return 1;
            }
        }
    }
    return 0;
}

/** \brief The camera shake of every live impact for an eye (world metres), summed: sh4der_shake_at (sh4der_shake.h) with
    the kind's strength (SH4DER_IMPACT_SHAKE_ROCKET, _BULLET), the event's age and seed, and the eye's distance to it.
    `out` is in camera axes, metres, and a roll: the caller moves its own camera by it. */
static inline void sh4der_impact_shake(const sh4der_impact_t *im, const sh4der_shake_params_t *p, const float eye[3], sh4der_shake_t *out) {
    unsigned i;
    shz_vec3_t e3;

    sh4der_shake_zero(out);
    if (!im || !p || !eye || !out) return;
    e3 = shz_vec3_init(eye[0], eye[1], eye[2]);
    for (i = 0; i < SH4DER_IMPACT_BULLETS + SH4DER_IMPACT_ROCKETS; i++) {
        const sh4der_impact_event_t *e = i < SH4DER_IMPACT_BULLETS ? &im->bullet[i] : &im->rocket[i - SH4DER_IMPACT_BULLETS];
        const float s = e->kind == SH4DER_IMPACT_ROCKET ? SH4DER_IMPACT_SHAKE_ROCKET : SH4DER_IMPACT_SHAKE_BULLET;

        if (e->age < 0.0f || !(s > 0.0f)) continue;
        (void)sh4der_shake_add_at(p, s, e->age, shz_vec3_distance(e3, shz_vec3_init(e->p[0], e->p[1], e->p[2])), e->seed, out);
    }
}

/** \brief One texel's alpha of the sheet, 0 .. 1; x and y 0 .. SH4DER_IMPACT_SHEET - 1, not twiddled. In a cell, r and
    theta are measured from its centre (15.5, 15.5) in texels. Puff: (1 - (r / 15)^2)^2 inside 15. Spark: the largest of a
    core 1 - r / 4 and two arms (1 - |along| / 15)^1.5 x exp(-across^2). Blot: 1 inside R(theta) = 11 (1 + 0.18 sin(5 theta
    + 0.7) + 0.10 sin(11 theta + 2.1) + 0.06 sin(17 theta + 4.0)), down to 0 over one texel. Ring: exp(-((r - 13.5) / 1.2)^2)
    inside 15.5. The cell's outer texel row is left empty. */
static inline float sh4der_impact_sheet_alpha(unsigned x, unsigned y) {
    const unsigned cell = (x / 32u) + 2u * (y / 32u), cx = x % 32u, cy = y % 32u;
    const float dx = (float)cx - 15.5f, dy = (float)cy - 15.5f, r = shz_vec2_distance(shz_vec2_init(dx, dy), shz_vec2_init(0.0f, 0.0f));
    float a = 0.0f;

    if (cx == 0u || cy == 0u || cx == 31u || cy == 31u) return 0.0f;
    if (cell == SH4DER_IMPACT_PUFF) {
        if (r < 15.0f) { const float q = 1.0f - (r / 15.0f) * (r / 15.0f); a = q * q; }
    } else if (cell == SH4DER_IMPACT_SPARK) {
        const float core = 1.0f - r * 0.25f, ax = sh4der_abs_(dx), ay = sh4der_abs_(dy);
        float arm_x = sh4der_sat_(1.0f - ax * (1.0f / 15.0f)), arm_y = sh4der_sat_(1.0f - ay * (1.0f / 15.0f));

        arm_x = arm_x * sh4der_sqrt_(arm_x) * sh4der_exp_(-dy * dy);
        arm_y = arm_y * sh4der_sqrt_(arm_y) * sh4der_exp_(-dx * dx);
        a = shz_fmaxf(core, shz_fmaxf(arm_x, arm_y));
    } else if (cell == SH4DER_IMPACT_BLOT) {
        const float th = shz_atan2f(dy, dx);
        float s1, s2, s3, c;

        sh4der_sincos_(5.0f * th + 0.7f, &s1, &c);
        sh4der_sincos_(11.0f * th + 2.1f, &s2, &c);
        sh4der_sincos_(17.0f * th + 4.0f, &s3, &c);
        a = 11.0f * (1.0f + 0.18f * s1 + 0.10f * s2 + 0.06f * s3) + 0.5f - r;     /* 1 inside, 0 one texel out */
    } else {
        if (r < 15.5f) { const float k = (r - 13.5f) * (1.0f / 1.2f); a = sh4der_exp_(-k * k); }
    }
    return sh4der_sat_(a);
}

/** \brief One texel of the sheet, ARGB4444: white, its alpha the shape (sh4der_impact_sheet_alpha). */
static inline uint16_t sh4der_impact_sheet_texel(unsigned x, unsigned y) {
    const uint32_t q = (uint32_t)(sh4der_impact_sheet_alpha(x, y) * 15.0f + 0.5f);

    return (uint16_t)((q << 12) | 0x0FFFu);
}

/** \brief The whole sheet into a caller's array of SH4DER_IMPACT_SHEET^2 texels (8 KB), not twiddled. */
static inline void sh4der_impact_sheet(uint16_t *out) {
    unsigned x, y;

    for (y = 0; y < SH4DER_IMPACT_SHEET; y++)
        for (x = 0; x < SH4DER_IMPACT_SHEET; x++) out[y * SH4DER_IMPACT_SHEET + x] = sh4der_impact_sheet_texel(x, y);
}

/* ---- the KallistiOS draw (src/sh4der_impact.c; nothing off the Dreamcast) ---- */

/** \brief Loads the sheet into the caller's video memory (SH4DER_IMPACT_SHEET^2 x 2 B, twiddled on the way) and compiles
    the three headers (texture alpha x vertex colour, bilinear, depth tested "equal or nearer", no culling: added and
    blended on the translucent list, never writing depth; the third on the punch-through list). Call after pvr_init, and
    again after the memory moved. The sheet goes in by PVR DMA, which the transfer queue
    (sh4der_dmaq) holds from its init: call this before sh4der_dmaq_init, between scenes.
    Returns 1, or 0 for NULL or a refused copy (the draws then draw nothing). */
int sh4der_impact_init(void *vram);

/** \brief Inside the caller's translucent list, after the world: the blended marks, the blended particles, then the added
    ones, each kind under its header, out of the frame's budget. `screen` (sh4der_spark.h): cx, cy the viewport's centre;
    the depth key its z_base + z_scale / z. Returns the quads sent. */
unsigned sh4der_impact_draw_tr(const sh4der_impact_t *im, const sh4der_spark_view_t *view, const sh4der_spark_screen_t *screen,
                               sh4der_impact_budget_t *budget);

/** \brief Inside the caller's punch-through list: the punch-through particles (the debris), out of the same budget; then
    the room held for them that was not used goes back to the particles. */
unsigned sh4der_impact_draw_pt(const sh4der_impact_t *im, const sh4der_spark_view_t *view, const sh4der_spark_screen_t *screen,
                               sh4der_impact_budget_t *budget);

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_IMPACT_H */
