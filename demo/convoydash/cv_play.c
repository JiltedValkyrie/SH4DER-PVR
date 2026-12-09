/* Convoy Dash: the game's states, the high-score table and the memory card

   demo/convoydash/cv_play.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   THE STATES
     TITLE   the title picture and the table. Start on any pad starts a run with that pad. When the game was started
             from the suite's menu, Start shows two choices instead, START RACE and MAIN MENU: up and down pick, A or
             Start confirms with that pad, B hides them again. Left alone for CV_TITLE_S seconds it goes to DEMO.
     DEMO    a run the game drives by itself (cv_auto), with the clock standing still. Start acts as on the title
             screen; after CV_DEMO_S seconds it goes back to TITLE.
     RUN     the player's run (cv_rules.h). Start pauses and shows RESUME, EXIT TO TITLE and, when the game was
             started from the suite's menu, EXIT TO MENU: up and down pick, A or Start confirms, B resumes. EXIT TO
             TITLE drops the run without a score. When the clock runs out: OVER.
     OVER    the craft coasts to a stop. Then ENTRY when the score enters the table, TITLE when it does not.
     ENTRY   three initials: up and down change the letter, left and right move, A or Start confirms. After
             CV_ENTRY_S seconds the letters shown are taken.
     SAVING  one still screen, then the table is written to the memory card (the frame stalls while it is), then
             TITLE.

   THE TABLE is the library's (include/sh4der_hiscore.h): five rows on the first memory card found, in a file of the
   game's own. A row's first extra byte is the zones cleared (held at 255), its second the lap reached. With no card
   or a full one the table lives until the power goes off, and the title screen says so.

   THE CARDS' SCREENS show the time left and the speed during a run, and the table otherwise. */

#include <kos.h>
#include <stdio.h>
#include <string.h>
#include "cv.h"

#define CV_TITLE_S  14.0f
#define CV_DEMO_S   40.0f
#define CV_OVER_S   4.0f
#define CV_ENTRY_S  30.0f
#define CV_SAVE_S   0.2f

cv_game_t cv_game;
static unsigned ev_seen, ui_seen;           /* for the sound, until cv_play_events takes them */

static uint8_t icon[512];
static const uint16_t icon_pal[16] = { 0xf000u, 0xf64bu, 0xffd6u, 0xf2a9u, 0xf213u, 0xffe4u, 0xfb37u, 0xffffu,
                                       0xf000u, 0xf000u, 0xf000u, 0xf000u, 0xf000u, 0xf000u, 0xf000u, 0xf000u };
static const sh4der_hiscore_file_t file = {
    "CONVOYDASH", CV_NAME, "Convoy Dash high scores", "CONVOYDASH", { 'C', 'V', 'D', '1' }, icon_pal, icon,
};

/* the file's icon: a road running to a sun on the horizon */
static void icon_make(void) {
    static char text[32][33];
    const char *rows[32];
    int x, y;

    for (y = 0; y < 32; y++) {
        for (x = 0; x < 32; x++) {
            char c = y < 16 ? '1' : '3';

            if (y < 16 && (x - 16) * (x - 16) + (y - 12) * (y - 12) < 40) c = '2';
            if (y < 16 && y >= 14 && (x < 9 || x > 24)) c = '6';
            if (y >= 16) {
                const int half = 1 + (y - 16) * 11 / 15;

                if (x >= 16 - half && x < 16 + half) c = ((y / 3) & 1) ? '4' : '0';
                if ((x == 15 || x == 16) && ((y / 2) & 1)) c = '5';
            }
            text[y][x] = c;
        }
        text[y][32] = 0;
        rows[y] = text[y];
    }
    sh4der_hiscore_icon_pack(rows, icon);
}

static void state_to(int s) { cv_game.state = s; cv_game.state_t = 0.0f; cv_game.paused = 0; cv_game.choice = -1; }

static void run_new(void) {
    cv_run_init(&cv_game.run, (uint32_t)timer_us_gettime64() | 1u);
    cv_game.run_serial++;
    cv_game.banner_t = 100.0f;
}

static void begin(unsigned port) {
    run_new();
    cv_game.driver = port;
    ui_seen |= CV_UI_START;
    state_to(CV_ST_RUN);
}

/* Start on any pad: that pad's port, or -1 */
static int start_hit(void) {
    unsigned p;

    for (p = 0; p < CV_PORTS; p++) if (cv_pads.pad[p].hit & CONT_START) return (int)p;
    return -1;
}

/* Start on the title screen or in DEMO: a run at once, or the two choices when the game came from the menu */
static void start_pressed(unsigned port) {
    if (!cv_game.from_menu) { begin(port); return; }
    if (cv_game.state != CV_ST_TITLE) state_to(CV_ST_TITLE);
    cv_game.choice = CV_PICK_RACE;
    cv_game.state_t = 0.0f;
    ui_seen |= CV_UI_TICK;
}

/* the two choices: up and down pick, A or Start confirms, B hides them */
static void choice_step(void) {
    unsigned p;

    for (p = 0; p < CV_PORTS; p++) {
        const unsigned hit = cv_pads.pad[p].hit;

        if (!hit) continue;
        cv_game.state_t = 0.0f;
        if (hit & (CONT_DPAD_UP | CONT_DPAD_DOWN)) {
            cv_game.choice = cv_game.choice == CV_PICK_RACE ? CV_PICK_MENU : CV_PICK_RACE;
            ui_seen |= CV_UI_TICK;
        }
        if (hit & (CONT_A | CONT_START)) {
            if (cv_game.choice == CV_PICK_MENU) cv_game.to_menu = 1;
            else begin(p);
            return;
        }
        if (hit & CONT_B) { cv_game.choice = -1; return; }
    }
}

/* the pad the player holds: the one that started the run, or the first one plugged in when that one is gone */
static const cv_pad_t *driver_pad(void) {
    unsigned p;

    if (cv_pads.pad[cv_game.driver].present) return &cv_pads.pad[cv_game.driver];
    for (p = 0; p < CV_PORTS; p++) if (cv_pads.pad[p].present) return &cv_pads.pad[p];
    return &cv_pads.pad[cv_game.driver];
}

static void run_step(float dt) {
    const cv_pad_t *pad = driver_pad();
    cv_in_t in;
    unsigned ev;

    if (cv_game.paused) {                   /* the pause menu: up and down pick, A or Start confirms, B resumes */
        const int lines = cv_game.from_menu ? 3 : 2;

        if (pad->hit & CONT_DPAD_UP) { cv_game.pause_pick = (cv_game.pause_pick + lines - 1) % lines; ui_seen |= CV_UI_TICK; }
        if (pad->hit & CONT_DPAD_DOWN) { cv_game.pause_pick = (cv_game.pause_pick + 1) % lines; ui_seen |= CV_UI_TICK; }
        if (pad->hit & CONT_B) cv_game.paused = 0;
        else if (pad->hit & (CONT_A | CONT_START)) {
            if (cv_game.pause_pick == CV_PAUSE_TITLE) state_to(CV_ST_TITLE);
            else if (cv_game.pause_pick == CV_PAUSE_MENU) cv_game.to_menu = 1;
            else cv_game.paused = 0;
        }
        return;
    }
    if (pad->hit & CONT_START) { cv_game.paused = 1; cv_game.pause_pick = CV_PAUSE_RESUME; return; }
    in.steer = pad->sx;
    in.gas = (pad->held & CONT_A) ? 1.0f : pad->rt;
    in.brake = (pad->held & CONT_B) ? 1.0f : pad->lt;
    ev = cv_run_step(&cv_game.run, &in, dt, 1);
    ev_seen |= ev;
    if (ev & CV_EV_CHECKPOINT) cv_game.banner_t = 0.0f;
    if (ev & CV_EV_TIMEUP) state_to(CV_ST_OVER);
}

static void entry_step(void) {
    const cv_pad_t *pad = driver_pad();
    char *c = &cv_game.initials[cv_game.cursor];

    if (pad->hit & CONT_DPAD_UP) *c = *c == 'Z' ? 'A' : (char)(*c + 1);
    if (pad->hit & CONT_DPAD_DOWN) *c = *c == 'A' ? 'Z' : (char)(*c - 1);
    if ((pad->hit & CONT_DPAD_RIGHT) && cv_game.cursor < 2u) cv_game.cursor++;
    if ((pad->hit & CONT_DPAD_LEFT) && cv_game.cursor > 0u) cv_game.cursor--;
    if (pad->hit & (CONT_DPAD_UP | CONT_DPAD_DOWN | CONT_DPAD_LEFT | CONT_DPAD_RIGHT)) ui_seen |= CV_UI_TICK;
    if ((pad->hit & (CONT_A | CONT_START)) || cv_game.state_t > CV_ENTRY_S) {
        const uint8_t extra[SH4DER_HISCORE_EXTRA] = { (uint8_t)(cv_game.run.zones > 255u ? 255u : cv_game.run.zones),
                                                      (uint8_t)(cv_game.run.lap > 255u ? 255u : cv_game.run.lap), 0u, 0u, 0u };

        cv_game.rank = sh4der_hiscore_insert(&cv_game.table, cv_game.initials, cv_game.final_score, extra);
        state_to(CV_ST_SAVING);
    }
}

void cv_play_init(void) {
    memset(&cv_game, 0, sizeof cv_game);
    memcpy(cv_game.initials, "AAA", 3u);
    cv_game.rank = -1;
    icon_make();
    sh4der_hiscore_init(&cv_game.table, CV_ROWS);
    (void)sh4der_hiscore_load(&cv_game.table, &file);
    run_new();
    state_to(CV_ST_TITLE);
}

void cv_play_step(float dt) {
    cv_game_t *g = &cv_game;
    cv_in_t in;
    int port;

    g->state_t += dt;
    g->banner_t += dt;
    switch (g->state) {
    case CV_ST_TITLE:
        if (g->choice >= 0) choice_step();
        else if ((port = start_hit()) >= 0) start_pressed((unsigned)port);
        else if (g->state_t > CV_TITLE_S) { run_new(); state_to(CV_ST_DEMO); }
        break;
    case CV_ST_DEMO:
        if ((port = start_hit()) >= 0) { start_pressed((unsigned)port); break; }
        cv_auto(&g->run, &in);
        (void)cv_run_step(&g->run, &in, dt, 0);
        if (g->state_t > CV_DEMO_S) state_to(CV_ST_TITLE);
        break;
    case CV_ST_RUN:
        run_step(dt);
        break;
    case CV_ST_OVER:
        memset(&in, 0, sizeof in);
        (void)cv_run_step(&g->run, &in, dt, 1);
        if (g->state_t > CV_OVER_S) {
            g->final_score = cv_score(&g->run);
            g->rank = sh4der_hiscore_rank(&g->table, g->final_score);
            g->cursor = 0u;
            state_to(g->rank >= 0 ? CV_ST_ENTRY : CV_ST_TITLE);
        }
        break;
    case CV_ST_ENTRY:
        entry_step();
        break;
    case CV_ST_SAVING:
        if (g->state_t > CV_SAVE_S) {       /* "SAVING" has been on the screen for some frames: the card is written now */
            (void)sh4der_hiscore_save(&g->table, &file);
            state_to(CV_ST_TITLE);
        }
        break;
    default:
        state_to(CV_ST_TITLE);
    }
}

/* one card's picture */
static void lcd(unsigned port, uint8_t *pix, void *user) {
    const cv_game_t *g = &cv_game;
    char s[16], num[8];

    (void)port;
    (void)user;
    if (g->state == CV_ST_RUN || g->state == CV_ST_OVER) {
        sh4der_hiscore_number(num, (uint32_t)(g->run.time_left + 0.99f));
        sh4der_hiscore_lcd_text_mid(pix, 1, g->paused ? "PAUSED" : g->state == CV_ST_OVER ? "TIME UP" : "TIME", 1);
        sh4der_hiscore_lcd_text_mid(pix, 8, num, 2);
        sh4der_hiscore_number(num, (uint32_t)(g->run.v * 3.6f));
        snprintf(s, sizeof s, "%s KMH", num);
        sh4der_hiscore_lcd_text_mid(pix, 22, s, 1);
    } else if (g->state == CV_ST_ENTRY || g->state == CV_ST_SAVING) {
        sh4der_hiscore_lcd_text_mid(pix, 1, "NEW HIGH", 1);
        memcpy(s, g->initials, 3u);
        s[3] = 0;
        sh4der_hiscore_lcd_text_mid(pix, 9, s, 2);
        sh4der_hiscore_number(num, g->final_score);
        sh4der_hiscore_lcd_text_mid(pix, 24, num, 1);
    } else if (g->table.count) {
        sh4der_hiscore_lcd_table(pix, &g->table);
    } else {
        sh4der_hiscore_lcd_text_mid(pix, 8, "CONVOY", 1);
        sh4der_hiscore_lcd_text_mid(pix, 16, "DASH", 2);
    }
}

void cv_play_screens(float now_s) { sh4der_hiscore_screens(lcd, NULL, now_s); }

void cv_play_events(unsigned *ev, unsigned *ui) {
    *ev = ev_seen;
    *ui = ui_seen;
    ev_seen = ui_seen = 0u;
}
