/* The Paper Dancers: the fog shaft level's waves

   demo/thepaperdancers/pd_script_fog.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   The fog shaft canyon's rows (pd_script.h explains the fields). The darts come straight down the canyon, the spinners
   weave between the shafts, the turrets sit on the floor, and the rush at the end is a fan of shots. Included by
   pd_script.h after pd_wave_t is defined. */

#ifndef PD_SCRIPT_FOG_H
#define PD_SCRIPT_FOG_H

static const pd_wave_t pd_waves_fog[] __attribute__((unused)) = {
    {  2.5f, PD_K_DART,    4u, PD_PATH_STRAIGHT, PD_FIRE_NONE,   -0.45f, 0.45f },
    {  5.0f, PD_K_DART,    4u, PD_PATH_STRAIGHT, PD_FIRE_NONE,    0.45f, 0.45f },
    {  8.5f, PD_K_SPINNER, 3u, PD_PATH_WEAVE,    PD_FIRE_AIMED,   0.00f, 0.90f },
    { 12.0f, PD_K_TURRET,  3u, PD_PATH_GROUND,   PD_FIRE_AIMED,  -0.70f, 1.20f },
    { 14.5f, PD_K_DART,    5u, PD_PATH_SWOOP,    PD_FIRE_NONE,    1.00f, 0.40f },
    { 18.0f, PD_K_SPINNER, 4u, PD_PATH_WEAVE,    PD_FIRE_SPREAD,  0.00f, 0.80f },
    { 21.0f, PD_K_DART,    6u, PD_PATH_STRAIGHT, PD_FIRE_AIMED,    0.00f, 0.35f },
    { 24.0f, PD_K_TURRET,  2u, PD_PATH_GROUND,   PD_FIRE_SPREAD,  -0.50f, 1.40f },
    { 27.0f, PD_K_SPINNER, 3u, PD_PATH_SWOOP,    PD_FIRE_SPREAD,  -0.80f, 0.90f },
};

#endif /* PD_SCRIPT_FOG_H */
