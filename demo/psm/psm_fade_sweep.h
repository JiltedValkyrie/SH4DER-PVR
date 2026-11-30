/* SH4DER-PVR: the shadow fade test's tables (data only): its settings, its camera moves, its view and its page lines

   demo/psm/psm_fade_sweep.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   psm_dc.c built with PSM_FADESWEEP (demo/psm/turncost/build.py --fade) runs these through the library's cost sweep
   (include/sh4der_costsweep.h) with the camera of include/sh4der_campath.h and route A's layer faded by
   include/sh4der_distfade.h. Nothing here is code: the routines are the library's. Host test:
   demo/psm/test/psm_fade_test.c (the moves clear of the walls, the layer's vertices a setting and a move).

   The settings: OFF (route A's map pass, no layer: the reference whose screen is taken off), FULL (the layer over every
   ground cell, no fade: the program as it is), then the layer faded over SH4DER_DISTFADE_FEATHER (5 m) to a reach D. On
   the closed square with PSM_WORLD_BOUND the ground ends at the walls, so a reach past the farthest wall from the walk
   leaves no cell out: the farthest ground point the layer can cover is 31.6 m from the eye over the whole walk
   (psm_fade_test, host count), so D30 is the last reach that leaves cells out (a few) and D75 is the control, the fade's
   header and colours with every cell kept. The list is denser under 15 m, where the layer's vertices change (host count,
   DERIVED, the mean a frame over the three moves: FULL 2,669 .. 3,511; D10 1,693 .. 2,144; D20 2,463 .. 3,296).

   The moves, the owner's (2026-11-28), the same speeds in every setting: 1 forward 20 m from the boot pose and back,
   facing the way it started; 2 a full turn on the spot at the boot pose; 3 a walk round a circle of 5 m from the boot
   pose, facing the way it walks (west at the start, the centre 5 m north of the boot pose, (0, 9)). Speeds: the walk's
   3.6 m/s and the stick's 2.2 rad/s at the view cost test's 30 frames a second (SH4DER_CAMPATH_WALK, _TURN). The boot
   pose is the town's, (0, 14) facing north (psm_state_town; psm_fade_test checks it). The pitch is the view cost test's
   boot pitch (VC_PITCH_BOOT), the ground at full size (VC_G(0)), the short run's switches (VC_SHIP_OPT from build.py). */

#ifndef PSM_FADE_SWEEP_H
#define PSM_FADE_SWEEP_H

#include "../../include/sh4der_costsweep.h"
#include "../../include/sh4der_distfade.h"

#define PSM_FADE_NO_LAYER 1u           /* psm_fade_set[].flags: the map pass, no layer */
#define PSM_FADE_REF      0u           /* OFF: the reference */
#define PSM_FADE_X0       0.0f         /* the boot pose */
#define PSM_FADE_Z0       14.0f
#define PSM_FADE_YAW0     0.0f
#define PSM_FADE_TITLE    "SHADOW FADE: route A, the shadow alone, closed square, sun fixed"

static const sh4der_costsweep_set_t psm_fade_set[] = {
    { "OFF",  0.0f,  PSM_FADE_NO_LAYER, 0 },
    { "FULL", 0.0f,  0u, 0 },
    { "D8",   8.0f,  0u, 1 },
    { "D10",  10.0f, 0u, 1 },
    { "D12",  12.0f, 0u, 1 },
    { "D15",  15.0f, 0u, 1 },
    { "D20",  20.0f, 0u, 1 },
    { "D25",  25.0f, 0u, 1 },
    { "D30",  30.0f, 0u, 1 },
    { "D75",  75.0f, 0u, 0 },
};
#define PSM_FADE_SETS (sizeof psm_fade_set / sizeof psm_fade_set[0])

static const sh4der_campath_move_t psm_fade_move[] = {
    { SH4DER_CAMPATH_LINE,   PSM_FADE_X0, PSM_FADE_Z0, PSM_FADE_YAW0, 20.0f, SH4DER_CAMPATH_WALK, 1, SH4DER_CAMPATH_LEAD },
    { SH4DER_CAMPATH_SPIN,   PSM_FADE_X0, PSM_FADE_Z0, PSM_FADE_YAW0, SH4DER_CAMPATH_PI2, SH4DER_CAMPATH_TURN, 1, SH4DER_CAMPATH_LEAD },
    { SH4DER_CAMPATH_CIRCLE, PSM_FADE_X0, PSM_FADE_Z0, PSM_FADE_YAW0 - 1.5707963f, 5.0f, SH4DER_CAMPATH_WALK, 1, SH4DER_CAMPATH_LEAD },
};
#define PSM_FADE_MOVES (sizeof psm_fade_move / sizeof psm_fade_move[0])

static const char *const psm_fade_lines[] = {
    "D: the layer full to D-5 m, 0 at D, cells past D left out.",
    "OFF: map pass, no layer. FULL: no fade. Movers frozen.",
    "Walk 0.12 m, turn 0.073 rad a frame; pitch 0.122; full ground.",
};
#define PSM_FADE_LINES (sizeof psm_fade_lines / sizeof psm_fade_lines[0])

#ifdef VC_PITCH_BOOT                   /* with psm_viewcost.h: the view of every frame (route A, the boot pitch, the full ground, the build's switches) */
static const vc_view_t psm_fade_vc_view = { 0, 0, VC_PITCH_BOOT, 0.0f, 7u | VC_G(0) | VC_SHIP_OPT };
#endif

#endif /* PSM_FADE_SWEEP_H */
