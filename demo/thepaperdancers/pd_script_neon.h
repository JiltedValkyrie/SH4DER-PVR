/* The Paper Dancers: the neon grid level's script

   demo/thepaperdancers/pd_script_neon.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   The waves of the neon grid level, in the form of pd_script.h, which includes this file after its own types. The
   enemies of a wave come one beat apart (0.522 s at the level song's 114.91 beats per minute), so they arrive in time
   with the music; the waves start on whole bars of the level's clock. Fast darts in lines and swoops, spinners that
   fan their shots, two turrets on the grid, and a closing rush of aimed darts. */

#ifndef PD_SCRIPT_NEON_H
#define PD_SCRIPT_NEON_H

#include "pd_script.h"

#define PD_NEON_BEAT_S  0.522f              /* one beat of the level song */

static const pd_wave_t pd_waves_neon[] = {
    {  2.1f, PD_K_DART,    4u, PD_PATH_STRAIGHT, PD_FIRE_NONE,    0.00f, PD_NEON_BEAT_S },
    {  4.2f, PD_K_DART,    4u, PD_PATH_SWOOP,    PD_FIRE_NONE,   -1.00f, PD_NEON_BEAT_S },
    {  6.3f, PD_K_DART,    4u, PD_PATH_SWOOP,    PD_FIRE_NONE,    1.00f, PD_NEON_BEAT_S },
    {  8.4f, PD_K_SPINNER, 3u, PD_PATH_WEAVE,    PD_FIRE_SPREAD,  0.00f, 2.0f * PD_NEON_BEAT_S },
    { 12.5f, PD_K_TURRET,  2u, PD_PATH_GROUND,   PD_FIRE_AIMED,  -0.55f, 4.0f * PD_NEON_BEAT_S },
    { 14.6f, PD_K_DART,    6u, PD_PATH_WEAVE,    PD_FIRE_NONE,    0.50f, PD_NEON_BEAT_S },
    { 18.8f, PD_K_SPINNER, 4u, PD_PATH_SWOOP,    PD_FIRE_AIMED,  -0.80f, 2.0f * PD_NEON_BEAT_S },
    { 22.9f, PD_K_DART,    8u, PD_PATH_STRAIGHT, PD_FIRE_AIMED,   0.00f, PD_NEON_BEAT_S },
    { 27.1f, PD_K_SPINNER, 4u, PD_PATH_WEAVE,    PD_FIRE_SPREAD,  0.40f, 2.0f * PD_NEON_BEAT_S },
};

#endif /* PD_SCRIPT_NEON_H */
