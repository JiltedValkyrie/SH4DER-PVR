/*
   ███████╗██╗  ██╗██████╗  █████╗ ███████╗███████╗
   ██╔════╝╚██╗██╔╝██╔══██╗██╔══██╗██╔════╝██╔════╝
   █████╗   ╚███╔╝ ██████╔╝███████║███████╗█████╗
   ██╔══╝   ██╔██╗ ██╔══██╗██╔══██║╚════██║██╔══╝
   ██║     ██╔╝ ██╗██████╔╝██║  ██║███████║███████╗
   ╚═╝     ╚═╝  ╚═╝╚═════╝ ╚═╝  ╚═╝╚══════╝╚══════╝

   SH4DER-PVR: fxbase (the shared base of the effect emitters: where, round whom, in what wind)

   sh4der_fxbase.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: no light is read here. An emitter's colour is a pin; a flash raises it for a frame.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: one wet volume over the open ground, feather SH4DER_FX_FEATHER, weight 1; sh4der_fx_wind at its defaults
   Do:        sh4der_fx_camera once a frame before any draw; sh4der_fx_step once a game step with the runtime's step;
               cover a room with a dry volume, or leave it out of the wet ones
   Do not:     add overlapping volumes to make it heavier (overlaps take the larger, never the sum); move the clock by hand
   See:        wiki/effects/fxbase.md (settings, human guide), README.md "The fx base"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_fxbase.h
    \brief   The shared base every effect emitter sits on (rain, snow, ash, sparks, embers ...): one record a scene, the
             feathered volumes that say where the effect is, the camera, the wind, the clock, and a field
             of particles fixed to the world round the eye. It draws nothing: sh4der_emit.h draws from it.

    The record. sh4der_fxworld_t is the client's (or the runtime's): one a scene, no globals, no allocation. Zero it with
    sh4der_fx_init. Every call takes it first.

    Volumes. Up to SH4DER_FX_VOLUMES boxes, one call a box (sh4der_fx_volume). A box has a centre, half sizes, a feather
    (metres), a weight 0..1 and a dry flag. At a point (x, z) a box gives weight x (1 - its distance / feather), where
    the distance is the largest of |x - cx| - hx and |z - cz| - hz (0 inside): no square root, a square feather. The
    effect's weight at the point is the largest wet box's, times (1 - the largest dry box's). Overlaps take the larger,
    never the sum. A dry box with feather 0 is a hard roof; 0.5 to 1 m thins the effect near the eaves. A box's ground is
    its lowest face, its band the height above that (SH4DER_FX_HEIGHT at most, SH4DER_FX_BAND_MIN at least): one flat
    ground a box, so stairs and slopes take several boxes. The weight is taken per column, not only at the eye: a
    player in a dry room still sees the columns outside the door, and the world's depth test hides the ones behind walls.

    Camera. sh4der_fx_camera, once a frame, from the runtime's scalars (see its comment for the axes). It makes the view's
    axes, its focal length in pixels and the view's planes for the column cull (sh4der_viewcull.h).

    Wind, clock and drift. The game gives the wind once a step (sh4der_fx_wind), from its own baked gust schedule, the
    one its sound follows: this step's gust level, the level a few steps ahead (optional), a direction and the wind at
    gust 0 and gust 1. Nothing here times a gust. The motion follows this step's level exactly (the wind speed is
    base + gust x (peak - base)); the look may lead by part of the way to the lookahead (sh4der_fx_gust_lead,
    sh4der_fx_gust_density), so the rain leans and thickens as the gust's sound arrives, not after it.
    sh4der_fx_step(dt) moves the clock and adds each drift's share of the wind x dt to it: an accumulator kept as whole
    cells and a part of a cell, one for each wind share an emitter asks for (SH4DER_FX_DRIFTS), so a wind that changes
    every step moves the field smoothly and it never loses precision however long the wind blows. The clock wraps every
    SH4DER_FX_CLOCK_WRAP seconds; every rate the field uses is rounded to a whole number of cycles in that period, so
    the field does not jump when the clock wraps.

    The column field. The ground is cut into square cells of SH4DER_FX_CELL metres, fixed to the world and moved by the
    drift of the emitter's wind share. A cell is a column: up to SH4DER_FX_PER_CELL particles, each from one 32-bit integer hash of (cell, slot,
    seed), split into four bytes: the place in the cell (two), the phase of its fall, and its speed share and sway phase.
    A particle falls (or rises, for a negative speed) through its column's band and wraps. The columns are walked in
    rings round the eye's cell, nearest first, out to SH4DER_FX_REACH; a column with no weight, or wholly out of view, is
    skipped before any particle is made. The weight is a prefix: a column with weight W draws its first W x
    SH4DER_FX_PER_CELL slots and fades the last one in, so a rising weight only adds particles and never moves one.
    Near the reach a particle fades out over SH4DER_FX_FADE_W; one nearer to the eye than SH4DER_FX_NEAR, or more than
    SH4DER_FX_MARGIN outside the view's sides, is not drawn.

    Contacts. A falling particle met the ground when its fall last wrapped: sh4der_fx_particle_t.contact is the seconds
    since (its fall so far / its speed) and hit[] the place, the particle's place moved back by the wind over that time.
    Splashes and rings read these; nothing is stored.

    Node blocks. Every public call a graph may place carries a comment that starts with the line "kosmos:node", one
    "key: value" a line, a line that starts with a space continuing the line before, a blank line ending it. The keys:
      id      the node's stable name (never changed once published)
      title   the words on the node
      call    the C function, which follows the block
      stage   setup (once, at load), step (in a game step), frame (while the frame is built: the runtime makes the
              call, so a frame block has no out) or pure (usable any time, no flow pins: no list, no raises, at least
              one out)
      list    TR, PT or OP: the display list the runtime has open when it makes the call (every call that submits)
      arg     one line a C parameter, in order: "name runtime", "name tune MACRO", or "name type "Label"" followed by
              optional min=, max=, default= (a number or a tuning macro) and unit=. Types: float, int, bool, vec3,
              colour, choice, entity, array. A pin is passed by value: a vec3 is one shz_vec3_t, a colour is four
              float args, 0..1 each, an entity (the runtime's handle of a body) takes no option. A vec3 may be
              "optional runtime=NAME": left unwired, the runtime gives it the value NAME, and it takes no min=, max=
              or default=. The one NAME is sun: the unit vector from the surface toward the sun, the sense of a light
              vector in sh4der_sss_rgb, sh4der_psm's light and ksma_light's L (the soft shadows, sh4dow_prepare and
              the foot cones' away, take the way the light travels instead), length 1. An array is a table the build fills, never wired:
              "name array "Label" fields=a:int,b:float count=n", its C parameter a const pointer to a struct with
              exactly those fields in that order, and the next arg "n runtime", the entry count, an int type by
              value. A call that submits ends on its weight: a last arg NAME float "LABEL" min=0 max=1 default=1
              (the name and label are the node's own words, "Weight" or "Wetness"), and 0 submits nothing
      out     an output, "name type "Label"" with the arg's options (default= is the value the runtime starts the
              output at, for a call that may leave it unwritten). A pointer parameter (shz_vec3_t *, float *, an int
              type *) sits in C order among the arg lines; the return value is "return", after the last arg. An out
              of type choice is an int type (through its pointer, or the return) holding one of its choice: values
      choice  "name VALUE=C_NAME ...": the values of a choice arg or a choice out (name "return" for the return
              value), each tied to its C enum name
      tune    a tuning macro the node shows (its default and meaning are the #define's)
      raises  the id of an event block the node can raise
      needs   what the node's draws use that a setup call puts there. One value: texture, on a setup block: the
              call makes a texture in video memory, or compiles a header over one another setup made (the puddles
              use the splash atlas). The runtime makes the call after every pvr_init, in the order the headers say,
              and counts that video memory in its budget. The call returns 0 when the texture is not there (video
              memory was short, or the setup it uses returned 0): the textured draws then send nothing (the emitter's
              TRI mode still draws)
      static_light  One value: yes, on a call that draws. It reads no light direction: its colour is a pin, so a
              light that moves costs it nothing and nothing is made again (the library's lights are fixed at build:
              wiki/methods/static-lights.md). A runtime shows its fixed-light line only on a node that takes a light
              (a runtime=sun pin); a block with no static_light key makes no claim
      see     the node's wiki page
    An event block starts with the line "kosmos:event" and holds id, title, see, out lines (one a value the event
    carries) and "read: CALL": the call that hands out one firing a call (it returns 0 when none is left), each out a
    pointer parameter of it. An out of type choice (a material, say) takes a choice: line as a node's does, and its
    pointer parameter is to an int type. Node and event ids are one set.
    tools/check_nodes.py (in make test) checks each block against the prototype under it (the call's name, every arg's
    and out's name, order and count, each pin's C type), each macro against its #define and README row, each choice
    name against the header, each raises against the event blocks and each read call against the headers, needs on a
    setup block and static_light on a drawing one with no light pin.

    Units: metres, seconds, radians (the wind's direction and the slant are degrees, as their pins say).

    No allocation, no globals, nothing written outside the record. SH4ZAM maths through sh4der_core.h; no call here loads
    or reads XMTRX.

    Version and maturity: wiki/status/maturity.md
    The effect: nothing on screen by itself; it says where particles are, how strong, and where they met the ground.
    Developed for: the weather emitters (rain, drizzle, snow) and any other world-filling particles.
    Use it for: rain, snow, ash, falling sparks, rising embers, dust in the wind: anything that fills an area round the
      player and should start softly as they walk into it.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_FXBASE_H
#define SH4DER_FXBASE_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_ramp.h"
#include "sh4der_viewcull.h"
#include "sh4der_spark.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Default tuning
    @{ */
#define SH4DER_FX_VOLUMES      8        /**< \brief Volumes a world holds (index 0 .. 7). */
#define SH4DER_FX_FEATHER      4.0f     /**< \brief A volume's feather, metres: the weight falls from full at the box's edge to 0 this far out. */
#define SH4DER_FX_CELL         2.0f     /**< \brief Side of a column's square cell, metres. */
#define SH4DER_FX_REACH        12.0f    /**< \brief Columns are walked out to this horizontal distance from the eye, metres. */
#define SH4DER_FX_PER_CELL     12       /**< \brief Particles a column holds at weight 1. */
#define SH4DER_FX_HEIGHT       12.0f    /**< \brief Highest band a particle falls through above its ground, metres. */
#define SH4DER_FX_BAND_MIN     1.0f     /**< \brief Lowest band, metres (a flat box still gets this much). */
#define SH4DER_FX_NEAR         0.8f     /**< \brief A particle nearer than this view depth is not drawn, metres. */
#define SH4DER_FX_FADE_W       4.0f     /**< \brief Width of the fade out that ends at the reach, metres. */
#define SH4DER_FX_MARGIN       1.0f     /**< \brief A particle further than this outside the view's sides is not drawn, metres. */
#define SH4DER_FX_CLOCK_WRAP   1280.0f  /**< \brief The clock's period, seconds: every rate is a whole number of cycles in it. */
#define SH4DER_FX_DT_MAX       0.25f    /**< \brief Longest step the clock takes, seconds (a longer dt is cut to this). */
#define SH4DER_FX_DRIFTS       4        /**< \brief Drifts a world keeps: one for each distinct wind share an emitter asks for. */
#define SH4DER_FX_AHEAD_FRAMES 6        /**< \brief Steps ahead the game samples its gust schedule for the lookahead (the agreement with the game). */
#define SH4DER_FX_LEAD         0.5f     /**< \brief Share of the way from this step's gust to the lookahead that the look leads by. */
#define SH4DER_FX_WIND_TAU     0.0f     /**< \brief Smoothing of the wind inputs, seconds (0: off, the inputs as they come). */
#define SH4DER_FX_SLANT_MAX    60.0f    /**< \brief Largest lean of a streak from upright, degrees. */
/** @} */

/** \brief One feathered box (40 B). */
typedef struct sh4der_fx_volume {
    float c[3], h[3];          /**< \brief Centre and half sizes, world metres. */
    float feather;             /**< \brief Metres beyond the box over which the weight falls to 0. */
    float inv_feather;         /**< \brief 1 / feather, 0 for a hard edge. */
    float weight;              /**< \brief 0..1; 0: the box is off. */
    uint32_t dry;              /**< \brief 1: the box takes the effect away (a roof, a room). */
} sh4der_fx_volume_t;

/** \brief The record the runtime or client owns: one a scene. Zero it with sh4der_fx_init. */
typedef struct sh4der_fxworld {
    sh4der_fx_volume_t vol[SH4DER_FX_VOLUMES];
    /* camera (sh4der_fx_camera) */
    float eye[3], right[3], up[3], fwd[3];
    float tan_x, tan_y;        /**< \brief Tangents of half the fields of view. */
    float focal_px;            /**< \brief Pixels of screen for x / z (or y / z) = 1. */
    float cx, cy;              /**< \brief Screen centre, pixels. */
    float z_base, z_scale;     /**< \brief Depth key = z_base + z_scale / z (sh4der_fx_depth). */
    sh4der_viewcull_t cull;
    uint32_t cam_ok;           /**< \brief 1 once a valid camera was given this frame. */
    /* wind, as the game gave it (sh4der_fx_wind) */
    float in_gust;             /**< \brief This step's gust level, 0..1. */
    float in_ahead;            /**< \brief The level SH4DER_FX_AHEAD_FRAMES steps ahead, 0..1 (the gust when not given). */
    float in_dir;              /**< \brief Degrees: 0 blows toward +z, 90 toward +x. */
    float in_ux, in_uz;        /**< \brief The direction's unit, made when it changes. */
    float base, peak;          /**< \brief Wind at gust 0 and at gust 1, metres a second. */
    uint32_t seed;             /**< \brief The world's own seed (sh4der_fx_init). */
    /* wind as the step uses it (smoothed when SH4DER_FX_WIND_TAU is over 0) */
    float g, a;                /**< \brief Gust and lookahead. */
    float ux, uz;              /**< \brief The wind's unit direction. */
    float wind[3];             /**< \brief The wind now from g, metres a second (y is 0). */
    /* clock and drifts (sh4der_fx_step) */
    float clock;               /**< \brief Seconds, 0 .. SH4DER_FX_CLOCK_WRAP. */
    uint32_t steps;            /**< \brief Steps taken. */
    struct {
        float f;               /**< \brief The wind share this drift follows, 0..1. */
        uint32_t on;
        int32_t nx, nz;        /**< \brief Whole cells the field has moved. */
        float rx, rz;          /**< \brief And the part of a cell, 0 .. SH4DER_FX_CELL. */
    } drift[SH4DER_FX_DRIFTS];
} sh4der_fxworld_t;

/** \brief What an emitter asks of the field: its own motion and how much of it. */
typedef struct sh4der_fx_field {
    float speed;               /**< \brief Metres a second downward; negative rises. */
    float jitter;              /**< \brief Share of the speed each particle varies by, 0..1. */
    float sway;                /**< \brief Sideways sway, metres (0 none). */
    float sway_hz;             /**< \brief Sway cycles a second. */
    float wind;                /**< \brief Share of the wind's drift the field follows, 0..1. */
    float density;             /**< \brief 0..1, multiplies the weight. */
    float weight;              /**< \brief 0..1, the draw's weight. */
    uint32_t seed;             /**< \brief Each emitter its own. */
} sh4der_fx_field_t;

/** \brief One particle now. */
typedef struct sh4der_fx_particle {
    float p[3];                /**< \brief World place. */
    float vel[3];              /**< \brief World velocity: the wind plus the fall. */
    float alpha;               /**< \brief 0..1: the prefix fade-in and the far fade (the column's weight sets how many, not how bright). */
    float depth;               /**< \brief View depth, metres (at least SH4DER_FX_NEAR). */
    float contact;             /**< \brief Seconds since it met the ground; -1 when it rises or stands. */
    float hit[2];              /**< \brief World x, z where it met the ground. */
    float ground;              /**< \brief Its column's ground height. */
    uint32_t hash;             /**< \brief Its 32-bit hash: bytes 0, 1 place, 2 phase, 3 speed share and sway phase. */
} sh4der_fx_particle_t;

/** \brief The walk over the columns (sh4der_fx_field_begin, sh4der_fx_field_next). Its insides are the walk's own. */
typedef struct sh4der_fx_iter {
    const sh4der_fxworld_t *w;
    sh4der_fx_field_t f;
    sh4der_ramp_t far;
    int32_t hx0, hz0;          /* hash index of the eye's cell */
    float x0, z0;              /* world low corner of the eye's cell */
    int32_t r, rmax;
    uint32_t j, nj;            /* cell j of the nj on ring r */
    int32_t hx, hz;            /* the column now */
    uint32_t hcol;             /* and its hash */
    float cx0, cz0, ground, band, colw, need;
    uint32_t slot, nslot;
    float sway_s;              /* 2 pi x the sway's cycles in a clock period / the period */
    float vx, vz;              /* the field's wind: share x the wind now */
} sh4der_fx_iter_t;

/* ---- helpers ---- */

/* one 32-bit mix: every input bit reaches every output bit */
static inline uint32_t sh4der_fx_mix_(uint32_t x) {
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

/** \brief A column's hash from its cell and a seed (made once a column). */
static inline uint32_t sh4der_fx_hash_col(int32_t ix, int32_t iz, uint32_t seed) {
    return sh4der_fx_mix_(sh4der_fx_mix_(sh4der_fx_mix_(seed * 0x9E3779B1u + 0x632BE5ABu) ^ (uint32_t)ix) + (uint32_t)iz * 0x85EBCA77u);
}

/** \brief A particle's hash from its column's hash and its slot (one mix a particle). */
static inline uint32_t sh4der_fx_hash_slot(uint32_t col, uint32_t slot) {
    return sh4der_fx_mix_(col ^ (slot * 0xCB1AB31Fu + 0x165667B1u));
}

/** \brief The field's integer hash of a cell, a slot and a seed: the same numbers on every machine. */
static inline uint32_t sh4der_fx_hash(int32_t ix, int32_t iz, uint32_t slot, uint32_t seed) {
    return sh4der_fx_hash_slot(sh4der_fx_hash_col(ix, iz, seed), slot);
}

/** \brief Byte k (0..3) of a hash as 0 .. 255 / 256. */
static inline float sh4der_fx_byte01(uint32_t h, unsigned k) { return (float)((h >> (8u * k)) & 0xFFu) * (1.0f / 256.0f); }

/* a rate rounded to whole cycles in the clock's period */
static inline float sh4der_fx_rate_(float cycles_per_s) {
    return shz_roundf(cycles_per_s * SH4DER_FX_CLOCK_WRAP) * (1.0f / SH4DER_FX_CLOCK_WRAP);
}

/* smoothstep on 0..1 */
static inline float sh4der_fx_smooth_(float x) {
    x = sh4der_sat_(x);
    return x * x * (3.0f - 2.0f * x);
}

/* ---- setup ---- */

/* kosmos:node
   id: sh4der.fx.init
   title: Effect world
   call: sh4der_fx_init
   stage: setup
   arg: world runtime
   arg: seed int "Seed" min=0 max=65535 default=1
   see: wiki/effects/fxbase.md
*/
/** \brief Empties the record: no volumes, no camera, the wind toward +z with no gust (base 1.5 m/s, peak 8 m/s, as
    sh4der_fx_wind sets them), the clock and drift at 0, the depth key 1 / z. seed is the world's own (kept for hashes by world; each emitter has its own). */
static inline void sh4der_fx_init(sh4der_fxworld_t *world, int seed) {
    unsigned i;
    uint8_t *b = (uint8_t *)world;

    for (i = 0; i < sizeof(*world); i++) b[i] = 0;
    world->z_scale = 1.0f;
    world->base = 1.5f;
    world->peak = 8.0f;
    world->in_ahead = -1.0f;
    world->in_uz = world->uz = 1.0f;
    world->drift[0].f = 1.0f;
    world->drift[0].on = 1u;
    world->seed = (uint32_t)seed;
}

/* kosmos:node
   id: sh4der.fx.volume
   title: Effect volume
   call: sh4der_fx_volume
   stage: frame
   arg: world runtime
   arg: index int "Index" min=0 max=7 default=0
   arg: cx float "Centre x" unit=m default=0
   arg: cy float "Centre y" unit=m default=0
   arg: cz float "Centre z" unit=m default=0
   arg: hx float "Half x" min=0.1 max=1000 default=10 unit=m
   arg: hy float "Half y" min=0.1 max=1000 default=6 unit=m
   arg: hz float "Half z" min=0.1 max=1000 default=10 unit=m
   arg: feather float "Feather" min=0 max=50 default=SH4DER_FX_FEATHER unit=m
   arg: weight float "Weight" min=0 max=1 default=1
   arg: dry bool "Dry" default=0
   tune: SH4DER_FX_VOLUMES
   tune: SH4DER_FX_FEATHER
   see: wiki/effects/fxbase.md
*/
/** \brief Sets box `index` (0 .. SH4DER_FX_VOLUMES - 1): centre, half sizes (metres, at least 0.1 each when on), the
    feather (metres, 0 for a hard edge), its weight 0..1 (0 turns the box off) and dry (1: it takes the effect away).
    Returns 1, or 0 for a bad index or a value that is not finite (the box is then off). */
static inline int sh4der_fx_volume(sh4der_fxworld_t *world, int index, float cx, float cy, float cz, float hx, float hy, float hz,
                                   float feather, float weight, int dry) {
    sh4der_fx_volume_t *v;

    if (index < 0 || index >= SH4DER_FX_VOLUMES) return 0;
    v = &world->vol[index];
    v->weight = 0.0f;
    if (!sh4der_finite_(cx) || !sh4der_finite_(cy) || !sh4der_finite_(cz) || !sh4der_finite_(hx) || !sh4der_finite_(hy) ||
        !sh4der_finite_(hz) || !sh4der_finite_(feather) || !sh4der_finite_(weight)) return 0;
    v->c[0] = cx; v->c[1] = cy; v->c[2] = cz;
    v->h[0] = shz_fmaxf(hx, 0.1f); v->h[1] = shz_fmaxf(hy, 0.1f); v->h[2] = shz_fmaxf(hz, 0.1f);
    v->feather = shz_fmaxf(feather, 0.0f);
    v->inv_feather = v->feather > 0.0f ? sh4der_recip_pos_(v->feather) : 0.0f;
    v->weight = sh4der_sat_(weight);
    v->dry = dry ? 1u : 0u;
    return 1;
}

/** \brief One box's weight at (x, z): weight x (1 - distance / feather), the distance the largest axis distance
    outside the box (0 inside). A hard edge (feather 0) gives the full weight inside, 0 outside. */
static inline float sh4der_fx_volume_weight(const sh4der_fx_volume_t *v, float x, float z) {
    const float d = shz_fmaxf(shz_fmaxf(sh4der_abs_(x - v->c[0]) - v->h[0], sh4der_abs_(z - v->c[2]) - v->h[2]), 0.0f);

    if (!(v->weight > 0.0f)) return 0.0f;
    if (!(v->inv_feather > 0.0f)) return d > 0.0f ? 0.0f : v->weight;
    return v->weight * sh4der_sat_(1.0f - d * v->inv_feather);
}

/** \brief The effect's weight at (x, z): the largest wet box's times (1 - the largest dry box's). When ground and band
    are given, they get the lowest face and the band height of the wet box that gave the weight (unchanged when 0). */
static inline float sh4der_fx_weight_at(const sh4der_fxworld_t *world, float x, float z, float *ground, float *band) {
    float wet = 0.0f, dry = 0.0f;
    int i, best = -1;

    for (i = 0; i < SH4DER_FX_VOLUMES; i++) {
        const float w = sh4der_fx_volume_weight(&world->vol[i], x, z);

        if (world->vol[i].dry) { if (w > dry) dry = w; }
        else if (w > wet) { wet = w; best = i; }
    }
    if (best < 0) return 0.0f;
    if (ground) *ground = world->vol[best].c[1] - world->vol[best].h[1];
    if (band) *band = sh4der_clamp_(2.0f * world->vol[best].h[1], SH4DER_FX_BAND_MIN, SH4DER_FX_HEIGHT);
    return wet * (1.0f - dry);
}

/* kosmos:node
   id: sh4der.fx.eye_weight
   title: Weight at the eye
   call: sh4der_fx_eye_weight
   stage: pure
   arg: world runtime
   out: return float "Weight" min=0 max=1
   see: wiki/effects/fxbase.md
*/
/** \brief The weight at the eye (the camera's x, z): for sound, and to know whether the player stands in the effect.
    0 before the first camera. Reads the world only. */
static inline float sh4der_fx_eye_weight(const sh4der_fxworld_t *world) {
    return world->cam_ok ? sh4der_fx_weight_at(world, world->eye[0], world->eye[2], 0, 0) : 0.0f;
}

/* kosmos:node
   id: sh4der.fx.camera
   title: Effect camera
   call: sh4der_fx_camera
   stage: frame
   arg: world runtime
   arg: ex runtime
   arg: ey runtime
   arg: ez runtime
   arg: yaw runtime
   arg: pitch runtime
   arg: fov_y runtime
   arg: w runtime
   arg: h runtime
   see: wiki/effects/fxbase.md
*/
/** \brief The frame's camera, from the runtime's scalars. Call once a frame before any draw.

    The axes: world +y is up. The eye is (ex, ey, ez), metres. Yaw and pitch are radians. Yaw 0 looks along +z; a positive
    yaw turns the view toward +x (seen from above, +x to the right of +z: clockwise when +z points up the page and +x to
    the right). Pitch 0 looks level; a positive pitch looks up. On the screen, the camera's right is world +x at yaw 0
    and pitch 0, its up world +y. fov_y is the whole vertical field of view, top edge to bottom edge, radians (0.05 .. 3; halved inside); w and h the screen's
    size, pixels (square pixels). This is the same as sh4der_cloudvolume.h's view.

    Returns 1, or 0 for a value that is not finite or out of range: the frame then draws nothing. */
static inline int sh4der_fx_camera(sh4der_fxworld_t *world, float ex, float ey, float ez, float yaw, float pitch, float fov_y,
                                   int w, int h) {
    float sy, cy, sp, cp, st, ct, m[16];
    unsigned k;

    world->cam_ok = 0u;
    if (!sh4der_finite_(ex) || !sh4der_finite_(ey) || !sh4der_finite_(ez) || !sh4der_finite_(yaw) || !sh4der_finite_(pitch) ||
        !sh4der_finite_(fov_y) || !(fov_y >= 0.05f) || !(fov_y <= 3.0f) || w <= 0 || h <= 0 || !(sh4der_abs_(pitch) <= 1.55f) ||
        !(sh4der_abs_(yaw) <= 1.0e4f)) return 0;
    sh4der_sincos_(yaw, &sy, &cy);
    sh4der_sincos_(pitch, &sp, &cp);
    sh4der_sincos_(0.5f * fov_y, &st, &ct);
    world->eye[0] = ex; world->eye[1] = ey; world->eye[2] = ez;
    world->fwd[0] = sy * cp;  world->fwd[1] = sp;   world->fwd[2] = cy * cp;
    world->right[0] = cy;     world->right[1] = 0.0f; world->right[2] = -sy;
    world->up[0] = -sy * sp;  world->up[1] = cp;    world->up[2] = -cy * sp;
    world->tan_y = sh4der_div_(st, ct);
    world->tan_x = world->tan_y * sh4der_div_((float)w, (float)h);
    world->focal_px = sh4der_div_(0.5f * (float)h, world->tan_y);
    world->cx = 0.5f * (float)w;
    world->cy = 0.5f * (float)h;
    /* world-to-clip rows in column order (sh4der_viewcull.h): X = right / tan_x, Y = up / tan_y, W = fwd; Z not read */
    for (k = 0; k < 3u; k++) {
        m[4u * k + 0u] = sh4der_div_(world->right[k], world->tan_x);
        m[4u * k + 1u] = sh4der_div_(world->up[k], world->tan_y);
        m[4u * k + 2u] = 0.0f;
        m[4u * k + 3u] = world->fwd[k];
    }
    m[12] = -sh4der_dot3_(world->right, world->eye) * sh4der_div_(1.0f, world->tan_x);
    m[13] = -sh4der_dot3_(world->up, world->eye) * sh4der_div_(1.0f, world->tan_y);
    m[14] = 0.0f;
    m[15] = -sh4der_dot3_(world->fwd, world->eye);
    if (!sh4der_viewcull_prepare(&world->cull, m, SH4DER_FX_NEAR, 0.0f)) return 0;
    world->cam_ok = 1u;
    return 1;
}

/* kosmos:node
   id: sh4der.fx.depth
   title: Effect depth key
   call: sh4der_fx_depth
   stage: setup
   arg: world runtime
   arg: z_base float "Depth base" default=0
   arg: z_scale float "Depth scale" min=0 default=1
   see: wiki/effects/fxbase.md
*/
/** \brief The depth key the draws send: z_base + z_scale / z (z the view depth; a z_scale of 0 or less reads as 1).
    Give the same pair the world's own geometry sends, or the particles sort behind it. */
static inline void sh4der_fx_depth(sh4der_fxworld_t *world, float z_base, float z_scale) {
    world->z_base = sh4der_finite_(z_base) ? z_base : 0.0f;
    world->z_scale = sh4der_finite_(z_scale) && z_scale > 0.0f ? z_scale : 1.0f;
}

/* ---- wind, clock, drift ---- */

/* kosmos:node
   id: sh4der.fx.wind
   title: Wind
   call: sh4der_fx_wind
   stage: step
   arg: world runtime
   arg: gust float "Gust" min=0 max=1 default=0
   arg: ahead float "Gust ahead" min=-1 max=1 default=-1
   arg: dir float "Direction" default=0 unit=deg
   arg: base float "Calm wind" min=0 max=30 default=1.5 unit=m/s
   arg: peak float "Gust wind" min=0 max=40 default=8 unit=m/s
   tune: SH4DER_FX_AHEAD_FRAMES
   tune: SH4DER_FX_LEAD
   tune: SH4DER_FX_WIND_TAU
   see: wiki/effects/fxbase.md
*/
/** \brief The wind from the game, once a step before sh4der_fx_step. gust: this step's level from the game's gust
    schedule, 0..1 (the value its sound plays now). ahead: a gust LEVEL 0..1 (a value, not a time), read from the same
    schedule a lead later than gust: the caller reads its schedule twice, gust at the picture's own lookahead and ahead
    at that lookahead plus the lead (SH4DER_FX_AHEAD_FRAMES steps, 100 ms at 60 Hz: gust at 33 ms, ahead at 133 ms).
    The lead is added on top of the lookahead. Only the difference ahead - gust shapes the look. Any value under 0
    means not given, and it is then taken as gust. dir: degrees, any value (0 blows toward +z, 90
    toward +x, the same turn as the camera's yaw). base and peak: the wind at gust 0 and at gust 1, metres a second
    (peak is taken as at least base). Nothing here times a gust. A value that is not finite is ignored. */
static inline void sh4der_fx_wind(sh4der_fxworld_t *world, float gust, float ahead, float dir, float base, float peak) {
    if (sh4der_finite_(gust)) world->in_gust = sh4der_sat_(gust);
    if (sh4der_finite_(ahead)) world->in_ahead = ahead < 0.0f ? -1.0f : sh4der_sat_(ahead);
    if (sh4der_finite_(dir) && dir != world->in_dir) {
        const shz_sincos_t sc = shz_sincosf_deg(dir);

        world->in_dir = dir;
        world->in_ux = sc.sin; world->in_uz = sc.cos;
    }
    if (sh4der_finite_(base)) world->base = sh4der_clamp_(base, 0.0f, 30.0f);
    if (sh4der_finite_(peak)) world->peak = sh4der_clamp_(peak, 0.0f, 40.0f);
    if (world->peak < world->base) world->peak = world->base;
}

/** \brief The wind now, metres a second (out[1] is 0): base + g x (peak - base) along the direction. For a client's mist,
    uvwarp or flags. C only. */
static inline void sh4der_fx_wind_now(const sh4der_fxworld_t *world, float out[3]) {
    out[0] = world->wind[0]; out[1] = 0.0f; out[2] = world->wind[2];
}

/** \brief The gust level the look leads by: g + SH4DER_FX_LEAD x (lookahead - g). Lean, streak length and sway use it. */
static inline float sh4der_fx_gust_lead(const sh4der_fxworld_t *world) {
    return sh4der_fma_(SH4DER_FX_LEAD, world->a - world->g, world->g);
}

/** \brief The gust level density follows: the lookahead on a rise (drops fade in before the gust's sound peaks), the
    lead level on a fall. */
static inline float sh4der_fx_gust_density(const sh4der_fxworld_t *world) {
    return world->a > world->g ? world->a : sh4der_fx_gust_lead(world);
}

/** \brief The drift that follows wind share f (0..1): the one kept for f, or a new one from 0 when there is room, or the
    nearest share when all SH4DER_FX_DRIFTS are taken. Drift 0 is share 1. Returns its index. */
static inline unsigned sh4der_fx_drift_for(sh4der_fxworld_t *world, float f) {
    unsigned i, best = 0u;
    float bd = 2.0f;

    f = sh4der_finite_(f) ? sh4der_sat_(f) : 1.0f;
    for (i = 0; i < (unsigned)SH4DER_FX_DRIFTS; i++) {
        if (!world->drift[i].on) continue;
        if (world->drift[i].f == f) return i;
        if (sh4der_abs_(world->drift[i].f - f) < bd) { bd = sh4der_abs_(world->drift[i].f - f); best = i; }
    }
    for (i = 0; i < (unsigned)SH4DER_FX_DRIFTS; i++) {
        if (world->drift[i].on) continue;
        world->drift[i].f = f;
        world->drift[i].on = 1u;
        world->drift[i].nx = world->drift[i].nz = 0;
        world->drift[i].rx = world->drift[i].rz = 0.0f;
        return i;
    }
    return best;
}

/* one axis of a drift: r += v dt, whole cells moved into n */
static inline void sh4der_fx_drift_axis_(float *r, int32_t *n, float v, float dt) {
    float k;

    *r = sh4der_fma_(v, dt, *r);
    k = shz_floorf(*r * (1.0f / SH4DER_FX_CELL));
    *r = sh4der_fma_(-k, SH4DER_FX_CELL, *r);
    if (*r >= SH4DER_FX_CELL) { *r -= SH4DER_FX_CELL; k += 1.0f; }
    if (*r < 0.0f) { *r = 0.0f; }
    *n += (int32_t)k;
}

/* kosmos:node
   id: sh4der.fx.step
   title: Effect step
   call: sh4der_fx_step
   stage: step
   arg: world runtime
   arg: dt runtime
   tune: SH4DER_FX_CLOCK_WRAP
   tune: SH4DER_FX_DT_MAX
   tune: SH4DER_FX_DRIFTS
   see: wiki/effects/fxbase.md
*/
/** \brief One game step of dt seconds (0 .. SH4DER_FX_DT_MAX; a longer one is cut, a negative or not finite one is 0),
    after sh4der_fx_wind: the wind inputs are taken (smoothed over SH4DER_FX_WIND_TAU when it is over 0), the wind is
    made from this step's gust, the clock moves and wraps, and each drift gains its share of the wind x dt. A drift is
    an accumulator (whole cells and a part of a cell), so a wind that changes every step moves the field smoothly. */
static inline void sh4der_fx_step(sh4der_fxworld_t *world, float dt) {
    const float a_in = world->in_ahead < 0.0f ? world->in_gust : world->in_ahead;
    float t, w;
    unsigned i;

    if (!sh4der_finite_(dt) || !(dt > 0.0f)) dt = 0.0f;
    if (dt > SH4DER_FX_DT_MAX) dt = SH4DER_FX_DT_MAX;
    if (SH4DER_FX_WIND_TAU > 0.0f && world->steps) {
        const float k = 1.0f - shz_expf(-dt * (1.0f / (SH4DER_FX_WIND_TAU > 0.0f ? SH4DER_FX_WIND_TAU : 1.0f)));
        float l2;

        world->g = sh4der_fma_(k, world->in_gust - world->g, world->g);
        world->a = sh4der_fma_(k, a_in - world->a, world->a);
        world->ux = sh4der_fma_(k, world->in_ux - world->ux, world->ux);
        world->uz = sh4der_fma_(k, world->in_uz - world->uz, world->uz);
        l2 = sh4der_len2_(world->ux, world->uz);
        if (l2 > 1.0e-12f) {
            const float il = shz_inv_sqrtf(l2);

            world->ux *= il; world->uz *= il;
        } else { world->ux = world->in_ux; world->uz = world->in_uz; }
    } else {
        world->g = world->in_gust;
        world->a = a_in;
        world->ux = world->in_ux; world->uz = world->in_uz;
    }
    w = sh4der_fma_(world->g, world->peak - world->base, world->base);
    world->wind[0] = w * world->ux; world->wind[1] = 0.0f; world->wind[2] = w * world->uz;
    t = world->clock + dt;
    if (t >= SH4DER_FX_CLOCK_WRAP) t -= SH4DER_FX_CLOCK_WRAP;
    world->clock = t;
    for (i = 0; i < (unsigned)SH4DER_FX_DRIFTS; i++) {
        if (!world->drift[i].on) continue;
        sh4der_fx_drift_axis_(&world->drift[i].rx, &world->drift[i].nx, world->drift[i].f * world->wind[0], dt);
        sh4der_fx_drift_axis_(&world->drift[i].rz, &world->drift[i].nz, world->drift[i].f * world->wind[2], dt);
    }
    world->steps++;
}

/* ---- the column field ---- */

/** \brief A world point in the camera's view space: x right, y up, z the depth. */
static inline void sh4der_fx_to_view(const sh4der_fxworld_t *world, const float p[3], float out[3]) {
    const float d[3] = { p[0] - world->eye[0], p[1] - world->eye[1], p[2] - world->eye[2] };

    out[0] = sh4der_dot3_(d, world->right); out[1] = sh4der_dot3_(d, world->up); out[2] = sh4der_dot3_(d, world->fwd);
}

/** \brief Fills a sh4der_spark_view_t from the frame's camera (one image, no atlas cells), for sh4der_spark_quad and
    sh4der_motes_quad; min_px is the least streak width in pixels. */
static inline void sh4der_fx_spark_view(const sh4der_fxworld_t *world, float min_px, sh4der_spark_view_t *v) {
    unsigned k;

    for (k = 0; k < 3u; k++) { v->right[k] = world->right[k]; v->up[k] = world->up[k]; v->fwd[k] = world->fwd[k]; v->eye[k] = world->eye[k]; }
    v->near_z = SH4DER_FX_NEAR;
    v->focal_px = world->focal_px;
    v->min_px = min_px;
    v->inset = 0.0f;
    v->cols = 1u; v->rows = 1u;
}

/** \brief Starts the walk over the columns round the eye for one emitter's field. The field moves with the drift of its
    wind share (sh4der_fx_drift_for, which may take a free drift: the one write to the world). Returns 1 when a particle
    may follow, 0 when none can (no camera, a weight or density of 0, no wet box within reach of the eye): then nothing
    is sent. */
static inline int sh4der_fx_field_begin(sh4der_fx_iter_t *it, sh4der_fxworld_t *world, const sh4der_fx_field_t *f) {
    float fx, fz;
    unsigned d;
    int i, near = 0;

    it->w = world;
    it->f = *f;
    it->nslot = 0u; it->slot = 0u;
    it->hx = it->hz = 0; it->hcol = 0u;
    it->cx0 = it->cz0 = it->ground = it->band = it->colw = it->need = 0.0f;
    it->vx = it->vz = 0.0f;
    it->r = 0; it->j = 0u; it->nj = 1u;
    it->rmax = -1;
    if (!world->cam_ok || !sh4der_finite_(f->speed) || !sh4der_finite_(f->weight) || !sh4der_finite_(f->density) ||
        !(f->weight > 0.0f) || !(f->density > 0.0f)) return 0;
    it->f.weight = sh4der_sat_(f->weight);
    it->f.density = sh4der_sat_(f->density);
    it->f.speed = sh4der_clamp_(f->speed, -20.0f, 20.0f);
    it->f.jitter = sh4der_finite_(f->jitter) ? sh4der_sat_(f->jitter) : 0.0f;
    it->f.sway = sh4der_finite_(f->sway) ? sh4der_clamp_(f->sway, 0.0f, 2.0f) : 0.0f;
    it->sway_s = 2.0f * SHZ_F_PI * sh4der_fx_rate_(sh4der_finite_(f->sway_hz) ? sh4der_clamp_(f->sway_hz, 0.0f, 10.0f) : 0.0f);
    for (i = 0; i < SH4DER_FX_VOLUMES && !near; i++) {
        const sh4der_fx_volume_t *v = &world->vol[i];
        const float d = shz_fmaxf(sh4der_abs_(world->eye[0] - v->c[0]) - v->h[0], sh4der_abs_(world->eye[2] - v->c[2]) - v->h[2]);

        if (!v->dry && v->weight > 0.0f && d <= SH4DER_FX_REACH + v->feather) near = 1;
    }
    if (!near) return 0;
    sh4der_ramp_make(&it->far, SH4DER_FX_REACH - SH4DER_FX_FADE_W, SH4DER_FX_REACH);
    d = sh4der_fx_drift_for(world, it->f.wind);
    fx = shz_floorf((world->eye[0] - world->drift[d].rx) * (1.0f / SH4DER_FX_CELL));
    fz = shz_floorf((world->eye[2] - world->drift[d].rz) * (1.0f / SH4DER_FX_CELL));
    it->x0 = sh4der_fma_(fx, SH4DER_FX_CELL, world->drift[d].rx);
    it->z0 = sh4der_fma_(fz, SH4DER_FX_CELL, world->drift[d].rz);
    it->hx0 = (int32_t)fx - world->drift[d].nx;
    it->hz0 = (int32_t)fz - world->drift[d].nz;
    it->vx = world->drift[d].f * world->wind[0];
    it->vz = world->drift[d].f * world->wind[2];
    it->rmax = (int32_t)shz_ceilf(SH4DER_FX_REACH * (1.0f / SH4DER_FX_CELL)) + 1;
    return 1;
}

/* takes the column (dx, dz) from the eye's cell; 1 when it has particles to walk */
static inline int sh4der_fx_column_(sh4der_fx_iter_t *it, int32_t dx, int32_t dz) {
    const sh4der_fxworld_t *w = it->w;
    const float cx0 = sh4der_fma_((float)dx, SH4DER_FX_CELL, it->x0), cz0 = sh4der_fma_((float)dz, SH4DER_FX_CELL, it->z0);
    const float mx = cx0 + 0.5f * SH4DER_FX_CELL - w->eye[0], mz = cz0 + 0.5f * SH4DER_FX_CELL - w->eye[2];
    const float edge = SH4DER_FX_REACH + 0.7072f * SH4DER_FX_CELL + it->f.sway;
    float ground = 0.0f, band = SH4DER_FX_BAND_MIN, colw, lo[3], hi[3];

    if (sh4der_len2_(mx, mz) > edge * edge) return 0;
    colw = sh4der_fx_weight_at(w, cx0 + 0.5f * SH4DER_FX_CELL, cz0 + 0.5f * SH4DER_FX_CELL, &ground, &band);
    if (!(colw > 0.0f)) return 0;
    lo[0] = cx0 - it->f.sway; lo[1] = ground; lo[2] = cz0 - it->f.sway;
    hi[0] = cx0 + SH4DER_FX_CELL + it->f.sway; hi[1] = ground + band; hi[2] = cz0 + SH4DER_FX_CELL + it->f.sway;
    if (!sh4der_viewcull_box(&w->cull, lo, hi)) return 0;
    it->hx = it->hx0 + dx; it->hz = it->hz0 + dz;
    it->hcol = sh4der_fx_hash_col(it->hx, it->hz, it->f.seed);
    it->cx0 = cx0; it->cz0 = cz0;
    it->ground = ground; it->band = band; it->colw = colw;
    it->need = colw * it->f.density * it->f.weight * (float)SH4DER_FX_PER_CELL;
    it->nslot = (uint32_t)shz_ceilf(it->need);
    if (it->nslot > (uint32_t)SH4DER_FX_PER_CELL) it->nslot = (uint32_t)SH4DER_FX_PER_CELL;
    it->slot = 0u;
    return it->nslot > 0u;
}

/* the next column on the rings; 0 when the walk is over */
static inline int sh4der_fx_next_column_(sh4der_fx_iter_t *it) {
    while (it->r <= it->rmax) {
        while (it->j < it->nj) {
            const int32_t r = it->r, j = (int32_t)it->j++;
            int32_t dx, dz;

            if (r == 0) { dx = 0; dz = 0; }
            else {
                const int32_t side = j / (2 * r), o = j % (2 * r);

                if (side == 0)      { dx = -r + o; dz = -r; }
                else if (side == 1) { dx = r;      dz = -r + o; }
                else if (side == 2) { dx = r - o;  dz = r; }
                else                { dx = -r;     dz = r - o; }
            }
            if (sh4der_fx_column_(it, dx, dz)) return 1;
        }
        it->r++;
        it->j = 0u;
        it->nj = 8u * (uint32_t)it->r;
    }
    return 0;
}

/* the walk's next slot: its hash, prefix fade, speed, fall share u (0 at the band's top, 1 at the ground) and place
   (x, z with the sway); 0 when the walk is over */
static inline int sh4der_fx_slot_(sh4der_fx_iter_t *it, uint32_t *h, float *fade, float *spd, float *u, float *x, float *z) {
    const sh4der_fxworld_t *w = it->w;
    float jit, rate;

    while (it->slot >= it->nslot) if (!sh4der_fx_next_column_(it)) { it->rmax = -1; return 0; }
    *h = sh4der_fx_hash_slot(it->hcol, it->slot);
    *fade = sh4der_sat_(it->need - (float)it->slot);
    it->slot++;
    jit = sh4der_fma_(it->f.jitter, 2.0f * sh4der_fx_byte01(*h, 3) - 1.0f, 1.0f);
    *spd = it->f.speed * jit;
    rate = sh4der_fx_rate_(*spd * sh4der_div_(1.0f, it->band));
    *u = sh4der_frac_(sh4der_fma_(rate, w->clock, sh4der_fx_byte01(*h, 2)));
    *x = it->cx0 + (sh4der_fx_byte01(*h, 0) + (0.5f / 256.0f)) * SH4DER_FX_CELL;
    *z = it->cz0 + (sh4der_fx_byte01(*h, 1) + (0.5f / 256.0f)) * SH4DER_FX_CELL;
    if (it->f.sway > 0.0f) {
        float s, c;

        sh4der_sincos_(it->sway_s * w->clock + 2.0f * SHZ_F_PI * sh4der_fx_byte01(*h, 3), &s, &c);
        *x = sh4der_fma_(it->f.sway, s, *x);
        *z = sh4der_fma_(0.5f * it->f.sway, c, *z);
    }
    return 1;
}

/* 1 when a world point is in the view: not nearer than SH4DER_FX_NEAR, not more than SH4DER_FX_MARGIN off the sides */
static inline int sh4der_fx_seen_(const sh4der_fxworld_t *w, const float p[3], float view[3]) {
    sh4der_fx_to_view(w, p, view);
    if (view[2] < SH4DER_FX_NEAR) return 0;
    return !(sh4der_abs_(view[0]) > sh4der_fma_(view[2], w->tan_x, SH4DER_FX_MARGIN) ||
             sh4der_abs_(view[1]) > sh4der_fma_(view[2], w->tan_y, SH4DER_FX_MARGIN));
}

/** \brief The next particle of the walk, nearest columns first. Returns 1 and fills out, or 0 when the walk is over.
    A particle with no alpha (far fade 0), nearer than SH4DER_FX_NEAR or more than SH4DER_FX_MARGIN outside the view's
    sides is skipped, not returned. */
static inline int sh4der_fx_field_next(sh4der_fx_iter_t *it, sh4der_fx_particle_t *out) {
    const sh4der_fxworld_t *w = it->w;

    if (it->rmax < 0) return 0;
    for (;;) {
        uint32_t h;
        float spd, u, x, z, far, fade, view[3];

        if (!sh4der_fx_slot_(it, &h, &fade, &spd, &u, &x, &z)) return 0;
        far = sh4der_ramp_down(&it->far, sh4der_sqrt_(sh4der_len2_(x - w->eye[0], z - w->eye[2])));
        if (!(far > 0.0f)) continue;
        out->p[0] = x; out->p[1] = it->ground + it->band * (1.0f - u); out->p[2] = z;
        if (!sh4der_fx_seen_(w, out->p, view)) continue;
        out->depth = view[2];
        out->alpha = fade * far;
        out->vel[0] = it->vx; out->vel[1] = -spd; out->vel[2] = it->vz;
        out->ground = it->ground;
        out->hash = h;
        if (spd > 0.0f) {
            out->contact = u * it->band * sh4der_div_(1.0f, spd);
            out->hit[0] = sh4der_fma_(-it->vx, out->contact, x);
            out->hit[1] = sh4der_fma_(-it->vz, out->contact, z);
        } else {
            out->contact = -1.0f;
            out->hit[0] = x; out->hit[1] = z;
        }
        return 1;
    }
}

/** \brief Starts a walk over the same field's ground contacts, out to reach metres from the eye (at most SH4DER_FX_REACH):
    the same columns, slots and weight prefix as sh4der_fx_field_begin, so a contact belongs to a particle that the
    field draws at the same weight. Returns 1 when a contact may follow, 0 when none can. */
static inline int sh4der_fx_contact_begin(sh4der_fx_iter_t *it, sh4der_fxworld_t *world, const sh4der_fx_field_t *f, float reach) {
    if (!sh4der_fx_field_begin(it, world, f)) return 0;
    if (!(reach > 0.0f)) { it->rmax = -1; return 0; }
    reach = shz_fminf(reach, SH4DER_FX_REACH);
    it->rmax = (int32_t)shz_ceilf(reach * (1.0f / SH4DER_FX_CELL)) + 1;
    sh4der_ramp_make(&it->far, reach - shz_fminf(SH4DER_FX_FADE_W, 0.5f * reach), reach);
    return 1;
}

/** \brief The next ground contact of the walk, nearest columns first: a falling particle that met the ground less than
    life seconds ago. out->p is the place it met the ground (out->hit[0], out->ground, out->hit[1]), out->contact its age
    in seconds, out->depth the view depth of that place, out->alpha its prefix fade times the fade to the reach. A
    contact out of view (as sh4der_fx_field_next judges a particle) or past the reach is skipped. Returns 0 when the
    walk is over. */
static inline int sh4der_fx_contact_next(sh4der_fx_iter_t *it, float life, sh4der_fx_particle_t *out) {
    const sh4der_fxworld_t *w = it->w;

    if (it->rmax < 0) return 0;
    for (;;) {
        uint32_t h;
        float spd, u, x, z, t, far, fade, view[3];

        if (!sh4der_fx_slot_(it, &h, &fade, &spd, &u, &x, &z)) return 0;
        if (!(spd > 0.0f)) continue;
        t = u * it->band * sh4der_div_(1.0f, spd);
        if (!(t < life)) continue;
        out->hit[0] = sh4der_fma_(-it->vx, t, x);
        out->hit[1] = sh4der_fma_(-it->vz, t, z);
        far = sh4der_ramp_down(&it->far, sh4der_sqrt_(sh4der_len2_(out->hit[0] - w->eye[0], out->hit[1] - w->eye[2])));
        if (!(far > 0.0f)) continue;
        out->p[0] = out->hit[0]; out->p[1] = it->ground; out->p[2] = out->hit[1];
        if (!sh4der_fx_seen_(w, out->p, view)) continue;
        out->depth = view[2];
        out->alpha = fade * far;
        out->vel[0] = it->vx; out->vel[1] = -spd; out->vel[2] = it->vz;
        out->ground = it->ground;
        out->contact = t;
        out->hash = h;
        return 1;
    }
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_FXBASE_H */
