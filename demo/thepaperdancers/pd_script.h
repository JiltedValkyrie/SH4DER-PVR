/* The Paper Dancers: the level scripts

   demo/thepaperdancers/pd_script.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   Each level is a table of waves. A wave is a row: when it comes (seconds since the level started), what kind of enemy,
   how many, on which path, where across the formation's way it enters, and how it fires. pd_play.c reads the rows in
   order as the level's clock passes them; when the last row has passed and no enemy is left in the air, the guardian
   comes (at guard_t at the earliest) and the camera holds over the ground under it until it goes down.

   Every enemy fires at most one shot per second. An aimed enemy shoots at the nearest plane; a fan enemy shoots one shot
   per second too, but sweeps its aim left, middle, right across the nearest plane, so its shots fan out over three
   seconds.

   Included by pd_play.c only. The tables are data: change a level by changing its rows. */

#ifndef PD_SCRIPT_H
#define PD_SCRIPT_H

#include <stdint.h>
#include "pd.h"

/* how an enemy moves */
enum {
    PD_PATH_STRAIGHT,                       /* straight at the formation, along its way */
    PD_PATH_WEAVE,                          /* side to side as it comes */
    PD_PATH_SWOOP,                          /* comes in from the side, curls across */
    PD_PATH_GROUND,                         /* sits on the ground and scrolls under (turrets) */
    PD_PATHS
};

/* how an enemy fires */
enum {
    PD_FIRE_NONE,
    PD_FIRE_AIMED,                          /* one shot per second at most, at the nearest plane */
    PD_FIRE_SPREAD,                         /* one shot per second at most, its aim swept across a fan of three */
    PD_FIRES
};

typedef struct pd_wave {
    float t;                                /* seconds since the level started */
    uint8_t kind;                           /* PD_K_DART, PD_K_SPINNER or PD_K_TURRET */
    uint8_t count;                          /* enemies in the wave, one after another */
    uint8_t path;                           /* PD_PATH_* */
    uint8_t fire;                           /* PD_FIRE_* */
    float x;                                /* where across the way it enters, -1 (left) .. 1 (right) */
    float gap_s;                            /* seconds between two enemies of the wave */
} pd_wave_t;

typedef struct pd_script {
    const pd_wave_t *wave;
    unsigned n;
    float guard_t;                          /* the guardian comes no sooner than this */
    float speed;                            /* the scroll's speed, metres per second */
} pd_script_t;

/* the ice caps: darts to learn on, spinners that weave, a first turret, a closing rush */
static const pd_wave_t pd_waves_ice[] = {
    {  2.5f, PD_K_DART,    4u, PD_PATH_STRAIGHT, PD_FIRE_NONE,   -0.45f, 0.45f },
    {  5.5f, PD_K_DART,    4u, PD_PATH_STRAIGHT, PD_FIRE_NONE,    0.45f, 0.45f },
    {  9.0f, PD_K_SPINNER, 3u, PD_PATH_WEAVE,    PD_FIRE_AIMED,   0.00f, 0.90f },
    { 13.0f, PD_K_DART,    5u, PD_PATH_SWOOP,    PD_FIRE_NONE,   -1.00f, 0.40f },
    { 15.5f, PD_K_TURRET,  2u, PD_PATH_GROUND,   PD_FIRE_AIMED,  -0.60f, 1.40f },
    { 17.0f, PD_K_DART,    5u, PD_PATH_SWOOP,    PD_FIRE_NONE,    1.00f, 0.40f },
    { 20.5f, PD_K_SPINNER, 4u, PD_PATH_WEAVE,    PD_FIRE_AIMED,   0.55f, 0.80f },
    { 24.0f, PD_K_DART,    6u, PD_PATH_STRAIGHT, PD_FIRE_AIMED,   0.00f, 0.35f },
    { 27.0f, PD_K_SPINNER, 3u, PD_PATH_SWOOP,    PD_FIRE_SPREAD, -0.80f, 0.90f },
};

/* the lava: turrets on the crust, darts that swoop over the pools */
static const pd_wave_t pd_waves_lava[] = {
    {  2.5f, PD_K_TURRET,  3u, PD_PATH_GROUND,   PD_FIRE_AIMED,   0.00f, 1.20f },
    {  6.0f, PD_K_DART,    5u, PD_PATH_SWOOP,    PD_FIRE_NONE,   -0.80f, 0.45f },
    {  9.5f, PD_K_SPINNER, 3u, PD_PATH_WEAVE,    PD_FIRE_AIMED,  -0.40f, 0.90f },
    { 11.0f, PD_K_TURRET,  2u, PD_PATH_GROUND,   PD_FIRE_SPREAD,  0.70f, 1.60f },
    { 14.0f, PD_K_DART,    5u, PD_PATH_SWOOP,    PD_FIRE_NONE,    0.80f, 0.45f },
    { 17.5f, PD_K_SPINNER, 4u, PD_PATH_SWOOP,    PD_FIRE_AIMED,  -1.00f, 0.75f },
    { 20.0f, PD_K_TURRET,  3u, PD_PATH_GROUND,   PD_FIRE_AIMED,  -0.50f, 1.00f },
    { 23.0f, PD_K_DART,    6u, PD_PATH_WEAVE,    PD_FIRE_AIMED,   0.30f, 0.40f },
    { 27.0f, PD_K_SPINNER, 4u, PD_PATH_WEAVE,    PD_FIRE_SPREAD,  0.00f, 0.70f },
};

/* the ocean: fast spinners in the rain, fans of shots, a last rush of darts */
static const pd_wave_t pd_waves_ocean[] = {
    {  2.5f, PD_K_SPINNER, 4u, PD_PATH_SWOOP,    PD_FIRE_SPREAD,  0.80f, 0.70f },
    {  6.0f, PD_K_DART,    6u, PD_PATH_WEAVE,    PD_FIRE_AIMED,   0.00f, 0.40f },
    { 10.0f, PD_K_SPINNER, 4u, PD_PATH_SWOOP,    PD_FIRE_SPREAD, -0.80f, 0.70f },
    { 13.0f, PD_K_TURRET,  3u, PD_PATH_GROUND,   PD_FIRE_AIMED,   0.50f, 1.10f },
    { 16.0f, PD_K_DART,    5u, PD_PATH_STRAIGHT, PD_FIRE_AIMED,  -0.50f, 0.35f },
    { 18.0f, PD_K_DART,    5u, PD_PATH_STRAIGHT, PD_FIRE_AIMED,   0.50f, 0.35f },
    { 21.5f, PD_K_SPINNER, 5u, PD_PATH_WEAVE,    PD_FIRE_AIMED,   0.00f, 0.70f },
    { 25.0f, PD_K_DART,    6u, PD_PATH_SWOOP,    PD_FIRE_NONE,    1.00f, 0.30f },
    { 27.5f, PD_K_SPINNER, 3u, PD_PATH_SWOOP,    PD_FIRE_SPREAD,  1.00f, 0.80f },
};

#include "pd_script_fog.h"                  /* the levels whose waves are in a file of their own */
#include "pd_script_neon.h"

static const pd_script_t pd_scripts[PD_LEVELS] __attribute__((unused)) = {
    { pd_waves_ice,   sizeof pd_waves_ice / sizeof pd_waves_ice[0],     31.0f, 6.5f },
    { pd_waves_lava,  sizeof pd_waves_lava / sizeof pd_waves_lava[0],   31.0f, 6.0f },
    { pd_waves_ocean, sizeof pd_waves_ocean / sizeof pd_waves_ocean[0], 32.0f, 7.5f },
    { pd_waves_fog,   sizeof pd_waves_fog / sizeof pd_waves_fog[0],     31.0f, 7.0f },
    { pd_waves_neon,  sizeof pd_waves_neon / sizeof pd_waves_neon[0],   31.0f, 7.0f },   /* 7 m/s: one grid line per beat */
};

#endif /* PD_SCRIPT_H */
