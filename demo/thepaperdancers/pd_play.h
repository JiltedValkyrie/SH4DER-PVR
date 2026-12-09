/* The Paper Dancers: what the rules tell the HUD beyond pd_game

   demo/thepaperdancers/pd_play.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   pd_game (pd.h) holds the state every module reads. The HUD needs a few more things that only the rules know: how
   far a fade to black has gone, how long a banner has been up, the continue countdown, the initials' clock, whether the
   save is about to run. pd_play.c fills pd_view once per rule step; pd_hud.c reads it and writes nothing.

   Included by pd_play.c and pd_hud.c only. */

#ifndef PD_PLAY_H
#define PD_PLAY_H

#include <stdint.h>
#include "pd.h"

/* the banner across the middle of the screen, one at a time */
enum {
    PD_BAN_NONE,
    PD_BAN_LEVEL,                           /* the level's name as it starts */
    PD_BAN_GUARDIAN,                        /* the guardian comes */
    PD_BAN_JOIN,                            /* a player took a plane (seat in banner_seat) */
    PD_BAN_LEAVE,                           /* a player gave a plane back to the autopilot */
    PD_BANS
};

typedef struct pd_view {
    float fade;                             /* 0 .. 1: black over the world (a level change, the boot), under the words */
    float card;                             /* 0 .. 1: how much of the title card shows (its words fade with it) */
    unsigned title_n;                       /* how many times the card has come up since boot */
    int banner;                             /* PD_BAN_* */
    float banner_s;                         /* seconds the banner has been up */
    int banner_seat;                        /* the seat a JOIN or LEAVE banner is about */
    int pause_seat;                         /* the seat whose pad paused the game, or -1 */
    int pause_at;                           /* the pause menu's cursor: 0 RESUME, 1 EXIT TO TITLE, 2 EXIT TO MENU */
    int art;                                /* 1: the title picture is drawn under the title and the plane choice (pd_main.c) */
    float over_left_s;                      /* seconds left to continue on the game over screen */
    float entry_left_s;                     /* seconds left to enter the initials */
    int entry_seat;                         /* the seat whose pad enters the initials */
    int saving;                             /* 1: "SAVING" is on screen and the save runs next */
    int saved;                              /* 1: the save has run (pd_game.scores.status says how it went) */
    int won;                                /* 1: the run reached the results by clearing the last level */
    unsigned levels_cleared;                /* in this run */
    uint32_t clear_bonus;                   /* the level clear's bonus: 500 per life left */
    int clear_lives;                        /* the lives the bonus was counted from */
    float rapid_s[PD_PLAYERS];              /* seconds of rapid fire left per seat */
    float roll_wait_s[PD_PLAYERS];          /* seconds before that seat can roll again */
    float guard_in;                         /* 0 .. 1: the guardian's entry (its health bar slides in with it) */
    int sel_on[PD_PLAYERS];                 /* the plane choice, by pad port: 1 when that pad has joined it */
    int sel_at[PD_PLAYERS];                 /* the plane its cursor is on, 0 .. 3 from left to right (pd_seat_left_to_right) */
    int sel_locked[PD_PLAYERS];             /* 1 when it has taken that plane */
    int sel_menu[PD_PLAYERS];               /* 1 when its cursor is on MAIN MENU, under the cards (pd_game.menu_ok only) */
    float sel_go_s;                         /* seconds since every pad that joined took its plane, or below 0 */
} pd_view_t;

extern pd_view_t pd_view;

#endif /* PD_PLAY_H */
