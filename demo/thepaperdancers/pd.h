/* The Paper Dancers: the shared types and every module's interface

   demo/thepaperdancers/pd.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   The Paper Dancers is a four-player rail shooter. Four paper aeroplanes fly forward in a V over a scrolling planet,
   shoot what comes at them and are shot at. Each pad flies one plane; a seat with no player is flown by the autopilot,
   which also flies the attract mode. The design is wiki/research/formation-flight.md.

   The program is split into modules, one file (or two) each, so that each can be written on its own:

     pd_main.c          boot, the frame loop, loading one level's world at a time, the way back to the suite's menu
     pd_play.c          the rules: the state machine, the planes, enemies, shots, hits, score; fills pd_game (and
                        pd_view in pd_play.h, what the HUD needs beyond pd_game)
     pd_pads.c          the four pads, joining and leaving, the autopilot's stick and buttons
     pd_script.h        the level scripts: when each enemy comes, on which path, how it fires
     pd_models.c        every model on screen: baked views turned by the PVR, faces lit by the PVR's bump unit
                        (pd_models.h: the models' shapes, which the shadows share, and the enemy shots' glow)
     pd_shadow.c        the shadows on the ground (route B: the SH-4 draws a depth map, a grid over the ground reads it)
     pd_world_ice.c     the ice caps level: Voronoi floes, snow, a mist bank
     pd_world_lava.c    the lava level: metaballs, rising embers (pd_world_lava.h: its plain part)
     pd_world_ocean.c   the ocean level: waves, light rings where rain lands, very fast rain
     pd_world_fog.c     the fog shafts level: a canyon with shafts of sunlight through its rim (pd_world_fog.h: its plain part)
     pd_world_neon.c    the neon grid level: a beat-driven neon floor and a striped sunset
     pd_curve.c         the curved world: every level drawn as the top of a small planet (pd_curve.h)
     pd_fx.c            explosions, hit sparks, the three negative rings when a guardian goes down (pd_fx.h: a
                        plane's hit and its flash, the rings' depth key)
     pd_hud.c           every word on screen: score, lives, PRESS START, the title, the tables, the credit line
     pd_audio.c         the sound effects and the two songs (the title's and the level's)
     pd_vmu.c           the high-score table on the memory card, and the pictures on each pad's VMU screen

   Only pd_play.c writes pd_game; every other module reads it. Only pd_main.c opens and ends a scene or waits for the
   PVR: a module's draw call is made with the right list already open, and its pass call is made with the PVR idle.
   Only pd_main.c includes sh4der_suite.h: it holds the suite's mail, which must be in the program exactly once.

   THE WORLD. Metres, y up, right-handed. The formation flies along -z (PD_FWD); +x is to its right. The world stands
   still and everything in the air moves: the formation's middle is at z = -scroll.dist. A level starts at dist 0, so
   coordinates stay small. The ground is the plane y = world->ground_y (0 on every level; the waves of the ocean move
   about it).

   THE LIGHT. One sun, fixed at build time (PD_SUN_X, _Y, _Z: the unit direction from the ground toward the sun). The
   models' lighting and the shadows use the same direction. It never moves, so nothing that depends on it alone is made
   again during a level.

   THE CLOCK. The rules run in fixed steps of PD_DT (1/60 s). pd_main.c runs as many steps per drawn frame as the time
   that passed asks for (two at 30 frames per second), at most PD_STEPS_MAX, so the game runs at the same speed whatever
   the frame rate, and the attract mode plays the same way every time. */

#ifndef PD_H
#define PD_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_chase.h"

/* ---- sizes and the clock ----------------------------------------------------------------------------------------- */

#define PD_SCREEN_W      640u
#define PD_SCREEN_H      480u
#define PD_STEP_HZ       60u                /* rule steps per second */
#define PD_DT            (1.0f / 60.0f)     /* one rule step, seconds */
#define PD_STEPS_MAX     4u                 /* rule steps per drawn frame at most: a longer stall slows the game */

#define PD_PLAYERS       4u                 /* planes, seats and pads */
#define PD_ENEMIES_MAX   12u
#define PD_PICKUPS_MAX   4u
#define PD_GUARD_PARTS   6u                 /* a guardian is six parts, each its own model */
#define PD_SHOTS_MAX     32u                /* player shots in the air, all planes together */
#define PD_ESHOTS_MAX    24u                /* enemy shots in the air */
#define PD_MODELS_MAX    (PD_PLAYERS + PD_ENEMIES_MAX + PD_PICKUPS_MAX + PD_GUARD_PARTS + PD_SHOTS_MAX + PD_ESHOTS_MAX)

/* ---- the light (fixed at build time) ----------------------------------------------------------------------------- */

#define PD_SUN_X         (-0.4723f)         /* toward the sun: 45 degrees up, behind the camera's left shoulder, so each */
#define PD_SUN_Y         0.7071f            /* plane's shadow falls about 3 m ahead of it and stays on screen under */
#define PD_SUN_Z         0.5263f            /* the low chase camera */

/* ---- the formation ----------------------------------------------------------------------------------------------- */

#define PD_FLY_Y         4.0f               /* the planes' height above the ground, metres */
#define PD_FLY_SPEED     7.0f               /* metres per second a plane moves at with the stick held over */

/* each seat's place in the V at the start, from the formation's middle: x right, y up, z back (inner pair ahead, outer
   pair behind). From there the stick moves the plane anywhere on the screen at its seat's depth. */
static const float pd_seat_home[PD_PLAYERS][3] __attribute__((unused)) = {
    { -1.4f, 0.0f, 0.0f }, { 1.4f, 0.0f, 0.0f }, { -3.8f, 0.3f, 1.9f }, { 3.8f, 0.3f, 1.9f },
};

/* the seats from left to right as the planes fly: left outer, left inner, right inner, right outer */
static const unsigned pd_seat_left_to_right[PD_PLAYERS] __attribute__((unused)) = { 2u, 0u, 1u, 3u };

/* each player's paint, 0xRRGGBB: loud and far apart, so a plane is known by its colour alone */
static const uint32_t pd_seat_paint[PD_PLAYERS] __attribute__((unused)) = { 0xff3b6bu, 0x2bd9ffu, 0xffd23bu, 0x7cff4fu };
#define PD_PAPER_RGB     0xf6efdcu          /* the paper the planes are folded from: ivory */

/* ---- the camera -------------------------------------------------------------------------------------------------- */

/* The camera every module draws with. pd_play.c sets eye, target, up, fovy and near each step and calls pd_cam_build;
   the rest is filled by pd_cam_build and read by every module. The screen is 640 x 480. */
typedef struct pd_cam {
    float eye[3], target[3], up[3];         /* world metres; up need not be at right angles to the view */
    float fovy;                             /* the vertical field of view, radians */
    float near;                             /* the near depth, metres: a point closer than this is not drawn */
    /* filled by pd_cam_build */
    float focal;                            /* pixels: 240 / tan(fovy / 2) */
    sh4der_chase_cam_t view;                /* the eye, its forward, right and up axes, the focal length */
    shz_mat4x4_t mtx;                       /* world to (X, Y, W) for ksma_pvr_project: sx = X / W, sy = Y / W */
} pd_cam_t;

#define PD_FOVY          0.87f              /* about 50 degrees from top to bottom */
#define PD_NEAR          0.5f

/* the camera's axes, focal length and matrix from eye, target, up, fovy and near */
static inline void pd_cam_build(pd_cam_t *c) {
    float s, co;
    unsigned i;

    for (i = 0; i < 3u; i++) { c->view.e[i] = c->eye[i]; c->view.f[i] = c->target[i] - c->eye[i]; }
    sh4der_norm3_(c->view.f);
    sh4der_cross_(c->view.f, c->up, c->view.r);
    sh4der_norm3_(c->view.r);
    sh4der_cross_(c->view.r, c->view.f, c->view.u);
    sh4der_sincos_(0.5f * c->fovy, &s, &co);
    c->focal = 240.0f * co * sh4der_recip_pos_(shz_fmaxf(s, 1.0e-3f));
    c->view.focal = c->focal;
    sh4der_chase_cam_matrix(&c->view, &c->mtx);
}

/* a world point on the screen: out[0], out[1] in pixels, out[2] = 1 / depth (the PVR's z). Returns the depth in metres;
   a point nearer than cam->near returns its depth and out is not usable. */
static inline float pd_cam_point(const pd_cam_t *c, const float p[3], float out[3]) {
    const float d = sh4der_chase_cam_point(&c->view, p, out);

    return d;
}

/* ---- the scroll -------------------------------------------------------------------------------------------------- */

static const float PD_FWD[3] __attribute__((unused)) = { 0.0f, 0.0f, -1.0f };   /* the way the formation flies */
static const float PD_RIGHT[3] __attribute__((unused)) = { 1.0f, 0.0f, 0.0f };  /* its right */

typedef struct pd_scroll {
    float dist;                             /* metres flown since the level started; the formation's middle is at z = -dist */
    float speed;                            /* metres per second now (0 while the camera holds over a guardian) */
    float ground_y;                         /* the ground's height, metres (the world's ground_y) */
} pd_scroll_t;

/* ---- object kinds ------------------------------------------------------------------------------------------------ */

enum {
    PD_K_PLANE,                             /* a player's paper aeroplane */
    PD_K_DART,                              /* an enemy that flies straight through the formation */
    PD_K_SPINNER,                           /* an enemy that turns as it flies */
    PD_K_TURRET,                            /* an enemy that sits on the ground */
    PD_K_GUARD_CORE,                        /* the guardian's middle part */
    PD_K_GUARD_PART,                        /* one of the guardian's five outer parts */
    PD_K_SHOT,                              /* a player's shot: a paper dart */
    PD_K_ESHOT,                             /* an enemy's shot: a round orb, the same from every side */
    PD_K_PICKUP,                            /* something to fly into */
    PD_KINDS
};

/* what a pickup gives */
enum { PD_PICK_REPAIR, PD_PICK_RAPID, PD_PICK_LIFE, PD_PICKS };

/* ---- the levels and their worlds --------------------------------------------------------------------------------- */

enum { PD_LEVEL_ICE, PD_LEVEL_LAVA, PD_LEVEL_OCEAN, PD_LEVEL_FOG, PD_LEVEL_NEON, PD_LEVELS };

/* a level's colours (0xRRGGBB), by what they are for; the HUD, the effects and the enemies' paint read them */
enum {
    PD_PAL_GROUND,                          /* the main ground colour (ice, crust, sea) */
    PD_PAL_EDGE,                            /* the ground's second colour (floe edge, rim, crest) */
    PD_PAL_DEEP,                            /* the dark between (water channels, crust, the deep) */
    PD_PAL_SKY,                             /* the sky */
    PD_PAL_ACCENT,                          /* the loud one (sun, pool glow, foam): titles and flashes */
    PD_PAL_ENEMY,                           /* the enemies' paint on this level */
    PD_PAL_N
};

/* One level's world: everything that is drawn and is not a model, an effect or a word. Each world is one const
   pd_world_t in its own file. pd_main.c calls init when the level loads and fini before the next one, so only one
   world holds video memory at a time.

   The calls, in the order of a frame:
     step       every rule step: the world's own motion (snow, blobs, waves). t is seconds since the level started.
     pre_pass   once per frame, with the PVR idle and no scene open: the world's own render-target scenes (the floes'
                cells once per level, the blobs every frame). It opens and ends its own scenes with pvr_scene_begin_rtt
                and sh4der_pvrx_scene_finish, and waits between two of its own scenes with sh4der_pvrx_wait_idle. The
                fog table and the palettes may be written here, and only here (and in init). May be NULL.
     draw_op    inside the screen's opaque list: the sky and the ground.
     draw_pt    inside the screen's punch-through list: hard-edged specks (motes). May be NULL.
     draw_tr    inside the screen's translucent list: weather, mist, glow layers.
   A world uses palette bank PD_BANK_WORLD; bank PD_BANK_MODELS is the models'. */
typedef struct pd_world {
    const char *name;                       /* on screen at the level's start: "ICE CAPS" */
    uint32_t pal[PD_PAL_N];
    uint32_t bg_rgb;                        /* what the PVR clears the screen to */
    uint32_t fog_rgb;                       /* the colour far things fade to (the HUD's panels use it too) */
    float ground_y;                         /* the plane the shadows fall on, metres */
    int  (*init)(void);                     /* 0: no video memory, the level is skipped */
    void (*fini)(void);                     /* the PVR is idle */
    void (*step)(float t, float dt, const pd_scroll_t *s);
    void (*pre_pass)(const pd_cam_t *cam);
    void (*draw_op)(const pd_cam_t *cam);
    void (*draw_pt)(const pd_cam_t *cam);
    void (*draw_tr)(const pd_cam_t *cam);
} pd_world_t;

extern const pd_world_t pd_world_ice, pd_world_lava, pd_world_ocean, pd_world_fog, pd_world_neon;
extern const pd_world_t *const pd_worlds[PD_LEVELS];   /* each level's world, in PD_LEVEL_* order (pd_main.c) */

/* the palette banks (the palette format is ARGB8888 for the whole program: baked views need it) */
#define PD_BANK_MODELS   0u                 /* the baked views' plain ramp */
#define PD_BANK_WORLD    1u                 /* the level's own (the blobs' falloff curve) */
#define PD_BANK_HUD      2u

/* ---- sound effects ----------------------------------------------------------------------------------------------- */

/* Every effect: its id, its file on the disc (/cd/SFX/<name>.WAV, an 8.3 name) and the file it is made from
   (J:/dev/kosmos-scratch/paperdancers/sfx/<source>.wav). build.py reads these lines to stage the disc's files. */
#define PD_SFX_LIST(X) \
    X(PD_SFX_SHOT1,      "SHOT1",    "player_shot_1") \
    X(PD_SFX_SHOT2,      "SHOT2",    "player_shot_2") \
    X(PD_SFX_SHOT3,      "SHOT3",    "player_shot_3") \
    X(PD_SFX_SHOT4,      "SHOT4",    "player_shot_4") \
    X(PD_SFX_ESHOT,      "ESHOT",    "enemy_shot") \
    X(PD_SFX_EHIT,       "EHIT",     "shot_hits_enemy") \
    X(PD_SFX_EDOWN,      "EDOWN",    "enemy_down") \
    X(PD_SFX_PHIT,       "PHIT",     "plane_hit") \
    X(PD_SFX_PDOWN,      "PDOWN",    "plane_down") \
    X(PD_SFX_ROLL,       "ROLL",     "barrel_roll") \
    X(PD_SFX_PICKUP,     "PICKUP",   "pickup") \
    X(PD_SFX_JOIN,       "JOIN",     "player_joins") \
    X(PD_SFX_REJOIN,     "REJOIN",   "plane_rejoins") \
    X(PD_SFX_GAPPEAR,    "GAPPEAR",  "guardian_appears") \
    X(PD_SFX_GDOWN,      "GDOWN",    "guardian_down") \
    X(PD_SFX_LSTART,     "LSTART",   "level_start") \
    X(PD_SFX_LCLEAR,     "LCLEAR",   "level_clear") \
    X(PD_SFX_GOVER,      "GOVER",    "game_over") \
    X(PD_SFX_LOWLIFE,    "LOWLIFE",  "low_lives_warning") \
    X(PD_SFX_MMOVE,      "MMOVE",    "menu_move") \
    X(PD_SFX_MSELECT,    "MSELECT",  "menu_select") \
    X(PD_SFX_MBACK,      "MBACK",    "menu_back")

#define PD_SFX_ENUM_(id, name, source) id,
enum { PD_SFX_LIST(PD_SFX_ENUM_) PD_SFX_N };

/* ---- the high-score table ---------------------------------------------------------------------------------------- */

#define PD_SCORES_ROWS   5u                 /* five rows of "AAA 12345" fill the VMU's 48 x 32 screen */

typedef struct pd_score_row {
    char initials[3];                       /* upper-case letters, no final 0 */
    uint8_t players;                        /* 1 .. 4: how many pads flew the run */
    uint32_t score;                         /* the squadron's score */
    uint8_t levels;                         /* levels cleared */
} pd_score_row_t;

/* where the table is kept, for the title's line */
enum { PD_SAVE_OK, PD_SAVE_NO_VMU, PD_SAVE_FULL, PD_SAVE_FAILED };

typedef struct pd_scores {
    pd_score_row_t row[PD_SCORES_ROWS];     /* best first; rows past count are zero */
    uint8_t count;
    int status;                             /* PD_SAVE_*: the last load's or save's outcome */
} pd_scores_t;

/* ---- the game state (written by pd_play.c only) ------------------------------------------------------------------ */

enum {
    PD_ST_BOOT,                             /* the first frames, black, before the title card */
    PD_ST_TITLE,                            /* the title card over the live formation: The Paper Dancers, PRESS START */
    PD_ST_ATTRACT,                          /* the autopilot flies all four through every level, PRESS START on screen */
    PD_ST_PLAY,                             /* a level is flown */
    PD_ST_PAUSE,                            /* Start pressed during play: everything stops */
    PD_ST_GUARD_DOWN,                       /* the guardian flies to the middle, explodes, the three rings grow */
    PD_ST_CLEAR,                            /* level clear: the score line */
    PD_ST_OVER,                             /* every plane down and no lives left: Start continues the level */
    PD_ST_RESULTS,                          /* the run is won: each player's hits and the squadron's time */
    PD_ST_INITIALS,                         /* a new high score: three letters from the best player's pad */
    PD_ST_SCORES,                           /* the high-score table, then the title */
    PD_ST_SELECT,                           /* after Start on the title: each pad picks its plane by its paint */
    PD_STATES
};

typedef struct pd_plane {
    float pos[3];                           /* world metres */
    float yaw, pitch, roll;                 /* radians; roll goes past 2 pi in a barrel roll */
    float box[2];                           /* how far the plane has moved from its seat's place, metres across and up */
    int hp;                                 /* hits left before it goes down (3 when whole) */
    int up;                                 /* 1 while it flies */
    float down_s;                           /* seconds until it rejoins, while it is down */
    float roll_s;                           /* seconds left of a barrel roll (shots pass through) */
    float flash;                            /* 0 .. 1: the white flash of a hit, fading */
    int pad;                                /* the pad that flies it, 0 .. 3, or -1: the autopilot */
    int empty;                              /* 1 while no pad flies this seat in a run: the plane is not in the air */
    uint32_t points;                        /* this player's own points: enemies it shot down */
    uint32_t hits;                          /* enemies it shot down */
} pd_plane_t;

typedef struct pd_game {
    int state;                              /* PD_ST_* */
    float state_t;                          /* seconds since the state began */
    float t;                                /* seconds since the level started */
    float run_t;                            /* seconds since the run started (the results page's time) */
    unsigned level;                         /* PD_LEVEL_*: pd_main.c loads this level's world when it changes */
    int attract;                            /* 1 while the autopilot flies every seat for show */
    unsigned players;                       /* seats a pad flies */
    uint32_t score;                         /* the squadron's score */
    int lives;                              /* the squadron's lives left, shared */
    float guard_hp;                         /* the guardian's health 0 .. 1, or -1 when there is none */
    float guard_screen[2];                  /* where the guardian is on screen, pixels (the rings start there) */
    pd_scroll_t scroll;
    pd_cam_t cam;
    pd_plane_t plane[PD_PLAYERS];
    pd_scores_t scores;                     /* loaded at boot, saved after the initials */
    char entry[3];                          /* the initials being entered */
    unsigned entry_at;                      /* the letter being changed, 0 .. 2 */
    int entry_row;                          /* the table row the new score takes, or -1 */
    int quit;                               /* 1: MAIN MENU on the plane choice or EXIT TO MENU on the pause menu was
                                               taken: pd_main.c goes back to the disc's menu after the frame. Never
                                               cleared: a frame runs several rule steps, and a later one must not lose it */
    int menu_ok;                            /* 1: started from the disc's menu, so the plane choice offers MAIN MENU */
} pd_game_t;

extern pd_game_t pd_game;

/* ---- pd_play.c: the rules ---------------------------------------------------------------------------------------- */

/* pd_play_init: once at boot, after pd_pads_init: loads the table (pd_scores_load) and starts in PD_ST_BOOT.
   pd_play_step: one rule step: reads pd_pads, moves every plane, enemy and shot, tests hits, scores, changes state,
     plays the sound effects (pd_sfx) and starts the effects (pd_fx_*), moves the camera and calls pd_cam_build.
     It never touches the PVR.
   pd_play_submit: once per drawn frame, after the steps: pd_curve_frame (this frame's bend, from the camera; every
     drawing call after it reads it), pd_models_begin, then pd_models_add for everything alive, and pd_shadow_begin,
     then pd_shadow_cast for everything that casts. */
void pd_play_init(void);
void pd_play_step(float dt);
void pd_play_submit(void);

/* ---- pd_pads.c: the four pads ------------------------------------------------------------------------------------ */

/* what one seat does this step: the stick or D-pad as -1 .. 1 (x right, y up), the buttons held, and the buttons
   pressed since the last step (KallistiOS's CONT_* masks) */
typedef struct pd_input {
    float sx, sy;
    float lt, rt;                           /* the triggers, 0 .. 1 */
    unsigned held, hit;
} pd_input_t;

typedef struct pd_pads {
    pd_input_t pad[PD_PLAYERS];             /* each port's pad, by port; zero when nothing is plugged in */
    int present[PD_PLAYERS];                /* 1 when a controller is in that port */
    float start_held[PD_PLAYERS];           /* seconds Start has been held on that port (2 s gives the seat back) */
    float idle_s;                           /* seconds since any button on any pad was pressed (30 s: attract mode) */
} pd_pads_t;

extern pd_pads_t pd_pads;

/* pd_pads_init: once at boot.
   pd_pads_read: once per drawn frame, before the rule steps: reads every port and fills pd_pads.
   pd_pads_consume: after the first rule step of a frame: clears every `hit`, so a press counts once. Presses gather in
     `hit` until then, so a frame that runs no rule step loses none.
   pd_autopilot: the input the autopilot gives a seat this step, from the time, the plane and the nearest threat (an
     enemy or a shot it should dodge or aim at; NULL for none). The same arguments always give the same input, so the
     attract mode plays the same way every time. */
void pd_pads_init(void);
void pd_pads_read(void);
void pd_pads_consume(void);
void pd_autopilot(unsigned seat, float t, const pd_plane_t *plane, const float threat[3], pd_input_t *out);

/* ---- pd_models.c: every model through baked views and PVR lighting ----------------------------------------------- */

/* Every model on screen is turned by the PVR's texture filter (baked views, sh4der_bakeview.h) and its faces are lit by
   the PVR's bump unit (sh4der_bumplit.h), in one small hidden render target shared by all models.

   pd_models_init: after pvr_init: bakes every kind's stored views and face normals into video memory; 0 when there is
     no room (the program stops).
   pd_models_fini: the PVR idle, before pvr_shutdown.
   pd_models_begin: once per drawn frame, before any pd_models_add: the camera this frame is drawn with.
   pd_models_add: one model this frame: its kind (PD_K_*), its place, its yaw (about y, 0 facing PD_FWD), pitch and roll
     (radians), its paint (0xRRGGBB, on the painted faces; the rest is paper) and a hit flash 0 .. 1 (white over it).
     Returns a handle 0 .. PD_MODELS_MAX - 1, or -1 when the frame is full or the model is off screen. The place is the
     rules' flat one: the model is drawn lowered by the curved world's drop there (pd_curve.h).
   pd_models_bolt: one player's shot this frame, drawn as a bolt of light: a white-hot head at `head` with a rim of the
     plane's paint, a glow round it, and a streak that fades out toward `tail` (the way it came from). Not a model: it
     has no faces and no handle; 0 when the frame's bolts are full or the head is off screen. Each end is drawn lowered
     by the drop at its own place.
   pd_models_target_pass: once per drawn frame, with the PVR idle and no scene open: the hidden render-target scene (and
     the read-back of the last one, by DMA). Opens and ends its own scene.
   pd_models_draw_op: inside the screen's opaque list: every model's faces. */
int  pd_models_init(void);
void pd_models_fini(void);
void pd_models_begin(const pd_cam_t *cam);
int  pd_models_add(unsigned kind, const float pos[3], float yaw, float pitch, float roll, uint32_t paint_rgb, float flash);
int  pd_models_bolt(const float head[3], const float tail[3], uint32_t paint_rgb);
void pd_models_target_pass(void);
void pd_models_draw_op(void);

/* ---- pd_shadow.c: the shadows on the ground (route B) ------------------------------------------------------------ */

/* The SH-4 draws the casters, seen from the sun, into a 128 x 128 depth map in RAM over a square of ground about 11 m
   across that follows the formation's shadows (sh4der_psm_raster.h, the uniform map). A grid over the square is
   compared with it, and only the grid's cells with some shadow are sent, multiplied over the screen (on the ocean, on
   a plane just over the highest crest). Each object casts a small stand-in outline the module turns on the SH-4.

   The caster slots (pickups cast nothing): */
enum { PD_SLOT_PLANES, PD_SLOT_ENEMIES, PD_SLOT_PICKUPS, PD_SLOT_SHOTS, PD_SLOTS };

/* pd_shadow_init: after pvr_init: the cells' header; 0 when it does not compile (the game goes without shadows).
   pd_shadow_fini: before pvr_shutdown.
   pd_shadow_begin: once per drawn frame, before any pd_shadow_cast: empties the slots.
   pd_shadow_cast: one object's stand-in into a slot (PD_SLOT_*), at its place and turn. 0 when the slot is full.
   pd_shadow_pass: once per drawn frame, after the casts and before the screen's scene: the depth map over the square
     centred on `centre` (the formation's middle, on the ground) and the grid's compares, on the SH-4 alone.
   pd_shadow_layer: inside the screen's translucent list, first: the grid's shadowed cells, multiplied in. */
int  pd_shadow_init(void);
void pd_shadow_fini(void);
void pd_shadow_begin(void);
int  pd_shadow_cast(unsigned slot, unsigned kind, const float pos[3], float yaw, float pitch, float roll);
void pd_shadow_pass(const pd_cam_t *cam, const float centre[3], float ground_y);
void pd_shadow_layer(const pd_cam_t *cam, float ground_y);

/* ---- pd_fx.c: explosions, hit sparks and the rings ----------------------------------------------------------------- */

/* pd_fx_init: after pvr_init: textures and headers; 0 when there is no room (the game goes without effects).
   pd_fx_fini: the PVR idle.
   pd_fx_reset: at a level's start: nothing left burning.
   pd_fx_step: every rule step.
   pd_fx_explosion: a burst at a world place, `size` metres across, in a colour (0xRRGGBB).
   pd_fx_hit: a small spark where a shot struck.
   pd_fx_guardian_down: the three negative rings, growing from a screen place one after another (the picture under each
     ring turns into its film negative).
   pd_fx_draw_tr: inside the screen's translucent list, after the world's layers. */
int  pd_fx_init(void);
void pd_fx_fini(void);
void pd_fx_reset(void);
void pd_fx_step(float dt);
void pd_fx_explosion(const float pos[3], float size, uint32_t rgb);
void pd_fx_hit(const float pos[3]);
void pd_fx_guardian_down(float sx, float sy);
void pd_fx_draw_tr(const pd_cam_t *cam);

/* ---- pd_hud.c: every word on screen ------------------------------------------------------------------------------- */

/* pd_hud_init: after pvr_init: the letters' textures, and the credit line (ph_credit.h); 0 when there is no room.
   pd_hud_fini: the PVR idle.
   pd_hud_draw_tr: inside the screen's translucent list, last: what pd_game's state asks for (the score, lives and each
     player's points during play; PRESS START; the title; the level's name; the results; the initials; the table; the
     save's line), then the credit line "SH4DER-PVR by Jilted Valkyrie (2026)" at the bottom centre, on every screen. */
int  pd_hud_init(void);
void pd_hud_fini(void);
void pd_hud_draw_tr(void);

/* ---- pd_audio.c: sound effects and the songs ----------------------------------------------------------------------- */

/* the two songs: the title song under the card, the attract mode and the high-score table between runs; the level song
   while a run is flown */
enum { PD_SONG_TITLE, PD_SONG_LEVEL, PD_SONGS };

/* pd_audio_init: once at boot, before the first frame: loads every effect from /cd/SFX; an effect that is missing is
     left silent.
   pd_audio_fini: the songs stopped and every effect unloaded; before the program leaves.
   pd_sfx: play one effect (PD_SFX_*), pan -1 (left) .. 1 (right), volume 0 .. 1. The module keeps to its budget of
     voices and drops a repeat of the same effect within 50 ms.
   pd_music_start: once at boot, after pd_audio_init: the title song (/cd/TITLE.ADP), looping, rising from silence.
   pd_music_play: the song wanted now (PD_SONG_*): the one playing fades out and the other fades in. Asking for the song
     that already plays does nothing, so it may be asked for at every return to the title.
   pd_music_tick: once per drawn frame: a switch that had to wait for an earlier one is tried again.
   pd_music_off: NULL while a song plays or a switch runs; otherwise one line saying why there is no music.
   pd_music_stop: the song fades out quickly and stops; call it before the program leaves.
   pd_music_level_ms: where the level song is heard now, in milliseconds from its start (it starts again from 0 when it
     loops), for a world that moves with the beat (sh4der_beat_at); -1 while another song plays, a switch runs or no
     music plays. */
void pd_audio_init(void);
void pd_audio_fini(void);
void pd_sfx(unsigned id, float pan, float volume);
void pd_music_start(void);
void pd_music_play(unsigned song);
void pd_music_tick(void);
const char *pd_music_off(void);
void pd_music_stop(void);
float pd_music_level_ms(void);

/* ---- pd_vmu.c: the saved table and the VMU screens ----------------------------------------------------------------- */

/* pd_scores_load: at boot: the table from the first memory card (file PAPERDANCERS), or an empty table when there is
     none or it is damaged; sets table->status.
   pd_scores_save: after the initials: writes the table (the frame may stall while the card is written); sets and
     returns table->status.
   pd_scores_rank: the row a score would take, 0 .. 4, or -1 when it does not enter the table.
   pd_scores_insert: the score into its row (the rows under it move down); the row, or -1.
   pd_vmu_screens: once per drawn frame: each pad's VMU screen shows that player's points and the lives during play, the
     table on the title; a picture is sent only when it changes, and at most once per second per VMU. */
void pd_scores_load(pd_scores_t *table);
int  pd_scores_save(pd_scores_t *table);
int  pd_scores_rank(const pd_scores_t *table, uint32_t score);
int  pd_scores_insert(pd_scores_t *table, const char initials[3], uint32_t score, unsigned players, unsigned levels);
void pd_vmu_screens(const pd_game_t *g, float now_s);

/* ---- pd_main.c --------------------------------------------------------------------------------------------------- */

/* what the last drawn frame cost, written by pd_main.c once per frame; the HUD may show it as one small line (for
   example while the L trigger is held) */
typedef struct pd_stats {
    float frame_ms;                         /* from one frame's start to the next */
    float pvr_ms;                           /* the screen's render on the PVR */
    unsigned steps;                         /* rule steps run in that frame */
    unsigned ta_events;                     /* the tile accelerator's error events in that frame (0 when all is well) */
    char waits[48];                         /* the wait guard's line for that frame (sh4der_pvrx_frame_line) */
} pd_stats_t;

extern pd_stats_t pd_stats;

/* the world loaded now (NULL when its init failed: the level is flown over the bare background) */
const pd_world_t *pd_world_now(void);

#endif /* PD_H */
