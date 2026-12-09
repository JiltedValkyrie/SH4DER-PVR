/* The Paper Dancers: the curved world shared by every module

   demo/thepaperdancers/pd_curve.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   Each planet is drawn as the top of a small ball: the ground near the formation is flat, the ground farther off falls
   away by its squared distance, and the horizon is an arc. The bend itself is the library's (include/sh4der_curve.h);
   this file holds the one bend of the frame that every module reads, and the pieces that need the game's camera: the
   bent horizon on the screen, the sky's things standing on it, and a screen point followed down to the bent ground.

   Only the drawn places move. The world's data, the rules, collisions and the shadow pass stay flat.

   Use:
     1. In the world's init: pd_curve_planet(radius, start, side) with the level's own shape, or pd_curve_off() for a
        flat world. The shape is kept until the next level's init.
     2. Once per frame, after the camera is built and before anything is placed or drawn (the top of pd_play_submit):
        pd_curve_frame(cam, ground_y). The worlds never call it; their pre-pass, the models, the effects and every
        draw read the same bend.
     3. Lower every drawn thing past the start by pd_curve_drop(x, z) at its own place before it is projected: a
        ground vertex, a wall's vertex, a model, a bolt, a shot, a particle. The drop depends on x and z alone, so
        two things at the same place are lowered alike: a turret and its shots stay together, and what the hit tests
        say touches still looks touching. The hit tests stay flat. A point with pd_curve_beyond(drop) is past the
        horizon: do not draw it, or pull it onto the horizon first with pd_curve_hold.
     4. The sky: carry the lowest band down to the screen's bottom edge, then draw the floor from the bent horizon down
        with pd_curve_band(0, 0, 1, z, colour, colour) at a depth in front of the sky's things, so it cuts them along
        the arc. Stand the sun, a moon and the skyline on it with pd_curve_sky and pd_curve_dir. A haze strip along the
        horizon is pd_curve_band with a height over it and one under it.
     5. A screen point followed down to the ground (a world map looked up under each pixel): pd_curve_ray, or
        pd_curve_ray_at with a copy of an earlier frame's pd_curve (pd_curve_t is a plain struct: copy it by
        assignment).

   The start must stay past the shadow square, so the shadows fall on ground that is still flat.

   pd_world_neon.c is the worked example. */

#ifndef PD_CURVE_H
#define PD_CURVE_H

#include <stdint.h>
#include "pd.h"
#include "sh4der_curve.h"

#define PD_CURVE_ARC_N  25u                 /* points along the bent horizon across the view */
#define PD_CURVE_ARC_AZ 0.85f               /* radians to each side of the view's middle: past the screen's edges */

/* the level's planet, the frame's bend and its horizon on the screen */
typedef struct pd_curve {
    float radius, start, side;              /* the planet: pd_curve_planet; a radius of 0 is the flat world */
    sh4der_curve_t c;                       /* the bend; c.k is 0 when there is none */
    float ground_y;                         /* the ground's height, metres */
    float height;                           /* the eye over the ground, metres */
    float reach;                            /* how far the bent ground can be seen, metres */
    float drop_max;                         /* the drop at the reach: a point lowered more is past the horizon */
    float yaw;                              /* the bend's forward direction, radians right of -z */
    float arc_x[PD_CURVE_ARC_N], arc_y[PD_CURVE_ARC_N];   /* the bent horizon on the screen, left to right */
    uint8_t arc_ok[PD_CURVE_ARC_N];         /* that point is in front of the camera */
    float arc_top;                          /* the arc's highest point on the screen; 480 when there is no arc */
} pd_curve_t;

extern pd_curve_t pd_curve;                 /* this frame's bend, set by pd_curve_frame */

/* the flat world: no bend, and no arc until pd_curve_frame gives the flat horizon */
void pd_curve_off(void);

/* the level's planet: its radius in metres, where the bend starts (metres from the point under the eye) and how much
   the distance to the side counts (1 for a round planet); used from the next pd_curve_frame on */
void pd_curve_planet(float radius, float start, float side);

/* this frame's bend and horizon from the camera and the ground's height */
void pd_curve_frame(const pd_cam_t *cam, float ground_y);

/* how far to lower a drawn point on the ground at x, z, metres */
static inline float pd_curve_drop(float x, float z) { return sh4der_curve_drop(&pd_curve.c, x, z); }

/* a point lowered by `drop` lies past the horizon: the planet's far side */
static inline int pd_curve_beyond(float drop) { return drop > pd_curve.drop_max; }

/* pulls a ground point past the horizon back onto it, along its own direction from the eye */
static inline void pd_curve_hold(float *x, float *z) { (void)sh4der_curve_hold(&pd_curve.c, pd_curve.reach, x, z); }

/* the direction of a thing in the sky: `az` radians right of -z in the world, `el` radians over the bent horizon
   under it */
void pd_curve_sky(float az, float el, float d[3]);

/* a direction's place on the screen; 0 when it is behind the camera or too far to the side */
int pd_curve_dir(const pd_cam_t *cam, const float d[3], float *x, float *y);

/* the bent horizon's height on the screen at pixel column x; 480 when there is no arc */
float pd_curve_arc_y(float x);

/* a band along the bent horizon, from `up` pixels over it to `down` pixels under it, or to the screen's bottom edge
   when `fill` is 1; colour `top` along its top edge and `bottom` along its bottom; at depth z. Untextured quads of
   four pvr_vertex_t each through pvr_prim: send the polygon header first, and end any store-queue run
   (sh4der_sqsend_end) before the call. */
void pd_curve_band(float up, float down, int fill, float z, uint32_t top, uint32_t bottom);

/* the screen pixel sx, sy followed down to the bent ground: out[0] and out[2] the flat world's x and z there (where to
   look up the world's maps), out[1] the drawn height of that ground. Returns 0 when the pixel shows the sky, or when
   pd_curve_frame has not run since pd_curve_off. pd_curve_ray_at does the same with a kept curve and the camera it
   was made with. */
int pd_curve_ray_at(const pd_curve_t *pc, const pd_cam_t *cam, float sx, float sy, float out[3]);
static inline int pd_curve_ray(const pd_cam_t *cam, float sx, float sy, float out[3]) { return pd_curve_ray_at(&pd_curve, cam, sx, sy, out); }

#endif /* PD_CURVE_H */
