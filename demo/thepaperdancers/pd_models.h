/* The Paper Dancers: the models' shapes, shared by the models and their shadows

   demo/thepaperdancers/pd_models.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   Every model kind (PD_K_*) is built in code, at load, as a small mesh: its corners about its centre (scaled so the
   farthest is 1 from it), its faces wound so the right-hand rule points out of the model, a material per face, and a
   handful of triangles that stand in for the model when it casts a shadow. pd_models.c turns and lights the meshes
   through the PVR; pd_shadow.c turns the stand-ins on the SH-4 for the shadows' depth map. pd_play.c may read a kind's size
   for its hit spheres (pd_model_radius).

   A model's own axes: x to its right, y up, z toward its tail (the nose points along -z). Its turn in the world is
   Ry(yaw) Rx(pitch) Rz(roll), the roll applied first (pd_model_turn):
     yaw    about the world's y: 0 flies along PD_FWD; a positive yaw turns the nose to the left, seen from above
     pitch  a positive pitch lifts the nose
     roll   a positive roll lifts the right wing (a bank to the left); it may run past a full turn (a barrel roll)
   A world point is pos + radius x (m . corner).

   Players' shots are bolts of light (pd_models_bolt), not models: a head, a glow and a streak in the plane's paint.
   PD_K_SHOT keeps its mesh for the shadow under the shot.

   Enemy shots (PD_K_ESHOT) have no faces: they are round orbs that face the camera. Their mesh holds only the stand-in
   square for the shadow. */

#ifndef PD_MODELS_H
#define PD_MODELS_H

#include <stdint.h>
#include "pd.h"

#define PD_MESH_V_MAX   20u                 /* corners per kind */
#define PD_MESH_F_MAX   32u                 /* faces per kind */
#define PD_MESH_S_MAX   10u                 /* shadow stand-in triangles per kind */

/* what a face is painted with */
enum {
    PD_MAT_IVORY,                           /* the paper: PD_PAPER_RGB */
    PD_MAT_PAINT,                           /* the paint given to pd_models_add */
    PD_MAT_SHADE,                           /* the paint at half its brightness: the second tone */
    PD_MAT_INK,                             /* near-black violet: the hard accent */
    PD_MAT_HOT,                             /* a glowing part (an exhaust, a muzzle, the guardian's crown): never darkened */
    PD_MATS
};

typedef struct pd_mesh {
    unsigned nv, nf, ns;                    /* corners, faces, shadow stand-in triangles */
    float v[PD_MESH_V_MAX][3];              /* the corners, farthest at 1 */
    uint8_t f[PD_MESH_F_MAX][3];            /* the faces: corner numbers, cross(b - a, c - a) points out */
    float n[PD_MESH_F_MAX][3];              /* each face's unit normal */
    uint8_t mat[PD_MESH_F_MAX];             /* PD_MAT_* */
    uint8_t s[PD_MESH_S_MAX][3];            /* the shadow stand-in's triangles: corner numbers */
    float radius;                           /* metres from the centre to the farthest corner */
} pd_mesh_t;

/* the mesh of a kind (built the first time it is asked for; any thread-free time is fine, nothing touches the PVR) */
const pd_mesh_t *pd_model_mesh(unsigned kind);

/* a kind's size in the world, metres from its centre to its farthest corner (0 for a kind out of range) */
float pd_model_radius(unsigned kind);

/* the turn from a model's axes to the world, rows first (world = m . p), from yaw, pitch and roll as above */
void pd_model_turn(float yaw, float pitch, float roll, float m[9]);

/* Inside the screen's translucent list, after the shadow layer: the soft glow round each enemy shot and each player's
   bolt, and the bolts' streaks, added to what is under them. Optional: without it the orbs and the bolts' heads are
   still drawn, solid, by pd_models_draw_op. */
void pd_models_draw_tr(void);

#endif /* PD_MODELS_H */
