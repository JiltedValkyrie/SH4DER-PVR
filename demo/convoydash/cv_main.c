/* Convoy Dash: boot, the pads, the frame loop and the way back to the menu

   demo/convoydash/cv_main.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   This file owns the PVR: it starts it, opens and ends every scene, waits for it, and shuts it down. The modules
   (cv.h) only draw into a list this file has opened.

   ONE FRAME, IN ORDER
     1. The four pads.
     2. The rule steps, as many as the time since the last frame asks for (at most CV_STEPS_MAX): cv_play_step.
     3. cv_world_build: this frame's vertices, built and projected while the PVR still draws the last frame.
        cv_play_screens: the memory cards' small screens. cv_audio_frame: the state's song, the engine's gear and
        the effects for what happened in the steps.
     4. sh4der_pvrx_wait_idle: the last frame is drawn; nothing reads video memory now.
     5. cv_world_sync: this frame's haze colour into the fog table.
     6. The scene: the opaque list (the title picture, or the sky, ground, road and craft), then the translucent list
        (shadows, headlight beams, the words and the credit line), ended through sh4der_pvrx_scene_finish.

   THE PVR'S SET-UP. Direct lists (no vertex DMA), so the store-queue senders can be used; opaque and translucent
   lists only. Each tile's list of polygons has 32-word bins and CV_OPB_SPARE spare sets: the tiles on the horizon
   hold every far ground row, and the title's tiles every row of the tape wobble. A tile whose list runs out drops
   the polygons sent after that, with no error.

   THE PADS. Any pad's Start starts a run, and that pad drives it: the stick or the D-pad steers, A or the right
   trigger is the throttle, B or the left trigger the brake, Start pauses. A stick pushed well over also counts as the
   D-pad, for the initials.

   THE RUMBLE PACK (include/sh4der_rumble.h) buzzes during a run for a crash, a scrape, a gate and the time running
   out, and is stopped on pause, on every other screen and before going back to the menu. With no pack it does
   nothing.

   A FAULT. The library's fault catcher (include/sh4der_fault.h) puts a report on the screen for an exception, or for
   two seconds with no frame. It is started after the sounds load, which takes longer than that.

   GOING BACK TO THE MENU. When the program was started from the suite's menu (include/sh4der_suite.h), Start on the
   title screen offers MAIN MENU beside START RACE (cv_play.c). On a disc of the game's own Start starts a run. */

#include <kos.h>
#include "sh4der_reset.h"
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#include "cv.h"
#include "sh4der_pvrx.h"
#include "sh4der_rumble.h"
#include "sh4der_suite.h"
#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_assetopen.h"

/* The PC folder the files are read from when they are not on a disc: the folder build.py --stage
   fills, reached through dcload from a dc-tool-ip started on D:. */
#define CV_PC_ROOT "/pc/Workspace-Claude/dc-homebrew/sh4der-pvr/build/convoydash/disc"

#define CV_VERTEX_BUF (512 * 1024)          /* bytes per vertex buffer (KallistiOS keeps two) */
#define CV_OPB_SPARE  4                     /* extra sets of tile bins: the horizon and the tape's rows crowd a tile */
#define CV_DEAD       0.2f                  /* the stick's dead zone, of its full travel */
#define CV_NAV        0.6f                  /* the stick past this counts as the D-pad */
#define CV_RUMBLE_CRASH    1.0f             /* the rumble pack's buzz, strength 0 .. 1 and frames, per event */
#define CV_RUMBLE_CRASH_N  12u
#define CV_RUMBLE_SCRAPE   0.3f
#define CV_RUMBLE_SCRAPE_N 4u
#define CV_RUMBLE_GATE     0.5f
#define CV_RUMBLE_GATE_N   10u
#define CV_RUMBLE_TIMEUP   0.6f
#define CV_RUMBLE_TIMEUP_N 20u

cv_pads_t cv_pads;
cv_stats_t cv_stats;

static int have_world, have_hud;
static sh4der_fault_crumbs_t crumbs;
static uint32_t frames;
static unsigned pad_last[CV_PORTS];
static uint64_t input_us;

static float axis(int raw) {
    const float a = (float)raw * (1.0f / 127.0f);

    return a > CV_DEAD ? a : (a < -CV_DEAD ? a : 0.0f);
}

static void pads_read(uint64_t now) {
    unsigned p;

    for (p = 0; p < CV_PORTS; p++) {
        maple_device_t *dev = maple_enum_dev((int)p, 0);
        cont_state_t *st = dev && (dev->info.functions & MAPLE_FUNC_CONTROLLER) ? (cont_state_t *)maple_dev_status(dev) : NULL;
        cv_pad_t *in = &cv_pads.pad[p];
        unsigned held = st ? st->buttons : 0u;

        in->present = st != NULL;
        in->sx = st ? axis(st->joyx) : 0.0f;
        in->sy = st ? -axis(st->joyy) : 0.0f;
        if (in->sx < -CV_NAV) held |= CONT_DPAD_LEFT;
        if (in->sx > CV_NAV) held |= CONT_DPAD_RIGHT;
        if (in->sy > CV_NAV) held |= CONT_DPAD_UP;
        if (in->sy < -CV_NAV) held |= CONT_DPAD_DOWN;
        if (st && (st->buttons & CONT_DPAD_LEFT)) in->sx = -1.0f;
        if (st && (st->buttons & CONT_DPAD_RIGHT)) in->sx = 1.0f;
        in->hit |= held & ~pad_last[p];
        in->held = held;
        pad_last[p] = held;
        in->lt = st ? (float)st->ltrig * (1.0f / 255.0f) : 0.0f;
        in->rt = st ? (float)st->rtrig * (1.0f / 255.0f) : 0.0f;
        if (in->hit) input_us = now;
    }
    cv_pads.idle_s = (float)(now - input_us) * 1.0e-6f;
}

static void pads_consume(void) {
    unsigned p;

    for (p = 0; p < CV_PORTS; p++) cv_pads.pad[p].hit = 0u;
}

static void colour_bg(uint32_t rgb) {
    pvr_set_bg_color((float)((rgb >> 16) & 255u) * (1.0f / 255.0f), (float)((rgb >> 8) & 255u) * (1.0f / 255.0f),
                     (float)(rgb & 255u) * (1.0f / 255.0f));
}

/* the PVR and the modules that draw; 0 when the program cannot run */
static int boot(void) {
    pvr_init_params_t params;

    memset(&params, 0, sizeof params);
    params.opb_sizes[PVR_LIST_OP_POLY] = PVR_BINSIZE_32;
    params.opb_sizes[PVR_LIST_TR_POLY] = PVR_BINSIZE_32;
    params.opb_overflow_count = CV_OPB_SPARE;
    params.vertex_buf_size = CV_VERTEX_BUF;
    params.dma_enabled = 0;                 /* direct lists: the store-queue senders need them */
    params.autosort_disabled = 0;
    if (pvr_init(&params) < 0) return 0;
    sh4der_pvrx_wait_hook(1);

    have_world = cv_world_init();
    have_hud = cv_hud_init();
    if (!have_world) printf("convoydash: no video memory for the ground\n");
    return have_world;
}

/* every module's video memory back, the PVR's hook off; the PVR itself is left running (suite_exit shuts it down) */
static void teardown(void) {
    sh4der_pvrx_wait_idle();
    if (have_hud) cv_hud_fini();
    if (have_world) cv_world_fini();
    have_hud = have_world = 0;
    sh4der_pvrx_wait_hook(0);
}

/* the rumble pack during a run only: a buzz for this frame's events, and still everywhere else */
static void rumble(unsigned ev) {
    static int on;

    if (cv_game.state != CV_ST_RUN || cv_game.paused) {
        if (on) { sh4der_rumble_stop(); on = 0; }
        return;
    }
    on = 1;
    if (ev & CV_EV_CRASH) sh4der_rumble_buzz(CV_RUMBLE_CRASH, CV_RUMBLE_CRASH_N);
    if (ev & CV_EV_SCRAPE) sh4der_rumble_buzz(CV_RUMBLE_SCRAPE, CV_RUMBLE_SCRAPE_N);
    if (ev & CV_EV_CHECKPOINT) sh4der_rumble_buzz(CV_RUMBLE_GATE, CV_RUMBLE_GATE_N);
    if (ev & CV_EV_TIMEUP) sh4der_rumble_buzz(CV_RUMBLE_TIMEUP, CV_RUMBLE_TIMEUP_N);
    sh4der_rumble_update();
}

/* back to the suite's menu; does not come back */
static void leave(void) {
    sh4der_rumble_stop();
    teardown();
    cv_audio_fini();                        /* the song faded out, the effects unloaded, the sound driver shut down */
    suite_exit(SUITE_KEYS);                 /* the player picked MAIN MENU: shuts the PVR down and starts the menu */
    pvr_shutdown();                         /* only on a disc with no menu, which never calls leave() */
    exit(0);
}

static void frame(void) {
    static uint64_t last_us;
    static float owed;                      /* seconds of rule steps the clock asks for and not yet run */
    const uint64_t now = timer_us_gettime64();
    const int world = cv_game.state != CV_ST_TITLE;
    pvr_stats_t st;
    unsigned steps = 0u, ev, ui;

    owed += last_us ? (float)(now - last_us) * 1.0e-6f : CV_DT;
    cv_stats.frame_ms = last_us ? (float)(now - last_us) * 1.0e-3f : 0.0f;
    last_us = now;

    sh4der_fault_beat(&crumbs);
    sh4der_fault_frame(&crumbs, frames++, cv_pads.pad[0].held, cv_game.run.zones, (unsigned)cv_game.state);
    sh4der_fault_stage(&crumbs, "steps");
    pads_read(now);
    while (owed >= CV_DT && steps < CV_STEPS_MAX) {
        cv_play_step(CV_DT);
        if (steps == 0u) pads_consume();
        owed -= CV_DT;
        steps++;
    }
    if (owed > CV_DT) owed = CV_DT;         /* a long stall slows the game instead of jumping it */
    cv_stats.steps = steps;

    sh4der_fault_stage(&crumbs, "build");
    if (world) cv_world_build(&cv_game);
    if (have_hud) cv_hud_frame(&cv_game, (float)now * 1.0e-6f);
    cv_play_screens((float)now * 1.0e-6f);
    cv_play_events(&ev, &ui);
    cv_audio_frame(&cv_game, ev, ui);
    rumble(ev);

    sh4der_fault_stage(&crumbs, "wait");
    sh4der_pvrx_wait_idle();                /* the last frame is drawn */
    if (pvr_get_stats(&st) >= 0 && st.rnd_last_time > 0u && st.rnd_last_time < 100000000u)
        cv_stats.pvr_ms = (float)st.rnd_last_time * 1.0e-6f;
    sh4der_fault_stage(&crumbs, "sync");
    if (world) { cv_world_sync(); colour_bg(cv_world_bg()); }

    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    sh4der_fault_stage(&crumbs, "world op");
    if (world) cv_world_draw_op();
    if (have_hud) cv_hud_draw_op(&cv_game);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    sh4der_fault_stage(&crumbs, "world tr");
    if (world) cv_world_draw_tr();
    sh4der_fault_stage(&crumbs, "hud tr");
    if (have_hud) cv_hud_draw_tr(&cv_game);
    pvr_list_finish();
    sh4der_fault_stage(&crumbs, "finish");
    sh4der_pvrx_scene_finish();
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

#ifndef SH4DER_ASSET_DISC_ONLY
    sh4der_asset_pc_root(CV_PC_ROOT);   /* a file not on the disc: from the PC */
#endif
    suite_init();                           /* on the suite disc: the menu's binary into RAM, before anything else */
    sh4der_reset_install();
    if (!boot()) {
        teardown();
        if (suite_present()) suite_exit(SUITE_OK);
        pvr_shutdown();
        return 1;
    }
    sh4der_rumble_init();
    input_us = timer_us_gettime64();
    cv_play_init();
    cv_game.from_menu = suite_present();
    frame();                                /* the title screen, up while the sounds load */
    cv_audio_init();
    if (sh4der_fault_init(&crumbs) < 0) printf("convoydash: the fault catcher's hook was refused\n");
    for (;;) {
        frame();
        if (cv_game.to_menu && suite_present()) leave();
    }
    return 0;
}
