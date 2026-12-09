/* Convoy Dash: what the game's files share

   demo/convoydash/cv.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   THE FILES
     cv_rules.h    the rules of a run in plain C: road, speed, convoy, crashes, clock, score (host tested)
     cv_planets.h  the planets' colours and ground pictures in plain C
     cv_main.c     boot, the pads, the frame loop, the way back to the suite's menu. The only file that opens or ends
                   a scene or waits for the PVR.
     cv_play.c     the game's states (title, the self-playing run, a run, time up, initials, saving), the high-score
                   table and the memory card. The only file that writes cv_game.
     cv_world.c    everything in the 3D picture: the ground and its texture's hand-over from planet to planet, the
                   road, posts, gate, craft, beams, sky and sun
     cv_hud.c      the title picture and logo, every word and number, the credit line
     cv_audio.c    the songs, the engine and the sound effects

   A module draws only into a list cv_main.c has opened. cv_world_sync writes video memory and is called with the PVR
   idle. */

#ifndef CV_H
#define CV_H

#include <stdint.h>
#include "cv_rules.h"
#include "cv_planets.h"
#include "sh4der_hiscore.h"

#define CV_NAME       "CONVOY DASH"         /* the game's name, wherever it is written */
#define CV_DT         (1.0f / 60.0f)        /* one rule step */
#define CV_STEPS_MAX  4u                    /* rule steps per frame at most */
#define CV_PORTS      4u
#define CV_ROWS       5u                    /* the high-score table's rows */
#define CV_SUN_FULL_S 60.0f                 /* seconds on the clock at which the sun stands at its highest */

enum { CV_ST_TITLE, CV_ST_DEMO, CV_ST_RUN, CV_ST_OVER, CV_ST_ENTRY, CV_ST_SAVING, CV_ST_N };
enum { CV_PICK_RACE, CV_PICK_MENU };                /* the title's choices, shown only when started from the menu */
enum { CV_PAUSE_RESUME, CV_PAUSE_TITLE, CV_PAUSE_MENU };   /* the pause menu's lines; the last only when started from the menu */
enum { CV_UI_START = 1u, CV_UI_TICK = 2u };          /* what the player did outside the rules: started a run, changed an initial */

typedef struct { unsigned held, hit; float sx, sy, lt, rt; int present; } cv_pad_t;
typedef struct { cv_pad_t pad[CV_PORTS]; float idle_s; } cv_pads_t;

typedef struct {
    int state;
    float state_t;                          /* seconds in this state */
    cv_run_t run;
    unsigned driver;                        /* the port whose pad drives */
    int paused;
    int pause_pick;                         /* the pause menu's line picked, CV_PAUSE_* */
    unsigned run_serial;                    /* one more each time a run is started afresh: the ground texture is then loaded whole */
    float banner_t;                         /* seconds since the last checkpoint, large before the first */
    char initials[3];
    unsigned cursor;
    int rank;                               /* the row the finished run takes, -1 for none */
    uint32_t final_score;
    sh4der_hiscore_t table;
    int from_menu;                          /* 1 when the game was started from the suite's menu (set by cv_main.c) */
    int choice;                             /* the title's choice after Start: -1 none shown, CV_PICK_RACE or CV_PICK_MENU */
    int to_menu;                            /* 1 once MAIN MENU was picked: cv_main.c goes back to the menu */
} cv_game_t;

typedef struct { float frame_ms, pvr_ms; unsigned steps, polys, verts, full; } cv_stats_t;

extern cv_pads_t cv_pads;
extern cv_game_t cv_game;
extern cv_stats_t cv_stats;

void cv_play_init(void);
void cv_play_step(float dt);
void cv_play_screens(float now_s);          /* the memory cards' small screens, once per drawn frame */
void cv_play_events(unsigned *ev, unsigned *ui);   /* the player's run's CV_EV_* and the CV_UI_* since the last call */

void cv_audio_init(void);                   /* loads the effects from the disc: slow */
void cv_audio_fini(void);
void cv_audio_frame(const cv_game_t *g, unsigned ev, unsigned ui);   /* once per drawn frame */

int  cv_world_init(void);                   /* 0: no video memory */
void cv_world_fini(void);
void cv_world_build(const cv_game_t *g);    /* this frame's vertices */
void cv_world_sync(void);                   /* this frame's haze colour into the fog table; the PVR is idle */
void cv_world_draw_op(void);
void cv_world_draw_tr(void);
uint32_t cv_world_bg(void);                 /* the colour behind everything this frame, 0xRRGGBB */

int  cv_hud_init(void);
void cv_hud_fini(void);
void cv_hud_frame(const cv_game_t *g, float t);   /* the title's tape wobble for this frame, before the scene */
void cv_hud_draw_op(const cv_game_t *g);
void cv_hud_draw_tr(const cv_game_t *g);

#endif /* CV_H */
