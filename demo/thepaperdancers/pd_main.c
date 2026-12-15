/* The Paper Dancers: boot, the frame loop, the levels and the way back to the menu

   demo/thepaperdancers/pd_main.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   This file owns the PVR: it starts it, opens and ends every scene of the screen, waits for it, and shuts it down. The
   modules (pd.h) only draw into a list this file has opened, or run their own render-target scene when this file says
   the PVR is idle.

   ONE FRAME, IN ORDER
     1. pd_pads_read: the four pads.
     2. The rule steps, as many as the time since the last frame asks for (at most PD_STEPS_MAX): pd_play_step, the
        world's step, pd_fx_step. After the first, pd_pads_consume. Then sh4der_rumble_update during a run, or
        sh4der_rumble_stop on every other screen (the title, the plane choice, the scores, the pause, the autopilot).
     3. A level change asked for by pd_play (pd_game.level): the old world's fini, the new world's init. pd_music_tick:
        a change of song that had to wait is tried again.
     4. pd_play_submit: every model and every shadow caster for this frame. pd_vmu_screens.
     5. sh4der_pvrx_wait_idle: the last frame's screen is drawn; nothing reads video memory now.
     6. The render-target passes: the world's pre_pass and pd_models_target_pass, each followed by
        sh4der_pvrx_wait_idle: the lava's threshold register and the models' tile cut must be put back after their
        render and before the next one. Then pd_shadow_pass, the shadows' depth map and compares on the SH-4 alone.
        Then dithering on.
     7. The screen's scene: the opaque list (the world's sky and ground, the models), the punch-through list (the world's
        specks), the translucent list (the shadows, the glow round the enemies' shots, the world's weather and glow,
        the effects, the words and the credit line), and the finish through sh4der_pvrx_scene_finish. Nothing waits
        for it here: the SH-4 goes on to the next frame's steps (1 to 4) while the PVR draws the screen, and step 5
        waits for it.

   WHY THE SCREEN IS SENT LAST, WITH NOTHING ELSE RENDERING. KallistiOS starts a scene's render from its interrupt as
   soon as every list of the scene has reached the PVR and the render before it is done, without waiting for
   pvr_scene_finish. So the screen's render can begin the moment its last list is sent. Every register and tile table
   a hidden picture changed is put back, and dithering is on, before the screen's first list.

   THE PVR'S SET-UP. Direct lists (no vertex DMA), so the store-queue senders can be used; a 1 MB vertex buffer, because
   four players firing send many vertices; opaque, translucent and punch-through lists. Dithering is off while the hidden
   pictures are drawn (step 6), because the models' hidden picture and the ice floes' picture are read back and must
   hold the filter's own bytes, and on for the screen (step 7), so its colour gradients do not band. Both switches are
   made with the PVR idle. The palette format is ARGB8888 for the whole program, which baked views need.

   THE TITLE PICTURE. Built with -DPD_TITLE_ART (build.py does), the title card and the plane choice stand on the
   game's title picture (pd_title_art, written at build time from art/ by demo/pvrhacks/tools/title_art.py) played as
   an old video tape plays it (include/sh4der_vhs.h); the words stay still over it. Its 600 KB of video memory is taken
   when the title comes up and given back when a run starts (title_art_sync, with the PVR idle); meanwhile the world,
   the models and the shadows are not drawn. With no room for it, the title card is drawn as before.

   A FAULT. The library's fault catcher (include/sh4der_fault.h) is on from the first frame after the sounds load: an
   exception, or two seconds with no frame, puts a report on the screen with the stage of the frame it stopped in.

   GOING BACK TO THE MENU. When the program was started from the disc's menu (include/sh4der_suite.h), the plane
   choice after Start on the title offers MAIN MENU under the cards. Taken, the PVR waits idle, every module lets go of
   its video memory, the song fades out quickly and stops, the sound driver is shut down, and suite_exit starts the
   menu. The game never keeps the menu's music (suite_music_keep), so suite_exit hands the menu's place in it back
   unchanged. On a disc of the game's own there is no menu and the plane choice has no MAIN MENU. */

#include <kos.h>
#include "sh4der_reset.h"
#include <sh4zam/shz_sh4zam.h>

#include "pd.h"
#include "pd_models.h"
#include "pd_play.h"
#include "sh4der_pvrx.h"
#include "sh4der_rumble.h"
#include "sh4der_suite.h"
#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_assetopen.h"

/* The PC folder the files are read from when they are not on a disc: the folder build.py --stage
   fills, reached through dcload from a dc-tool-ip started on D:. */
#define PD_PC_ROOT "/pc/Workspace-Claude/dc-homebrew/sh4der-pvr/build/thepaperdancers/disc"

#ifdef PD_TITLE_ART
#include "sh4der_ca.h"
#include "sh4der_vhs.h"

extern const uint16_t pd_title_art[640u * 480u];   /* the title picture, RGB565, a row of 640 after the other */
static sh4der_ca_gpu_t title_g;             /* its frame texture */
static sh4der_vhs_t title_vhs;
static sh4der_vhs_frame_t title_f;
static sh4der_vhs_hdr_t title_hdr;
static int title_tried;                     /* one try per stay on the title: no room leaves the card as it was */
#endif

#define PD_VERTEX_BUF   (1024 * 1024)       /* bytes per vertex buffer (KallistiOS keeps two) */
#define PD_OPB_SPARE    2                   /* extra sets of tile bins for a crowded frame */

pd_stats_t pd_stats;
_Static_assert(sizeof pd_stats.waits >= SH4DER_PVRX_LINE, "pd_stats.waits holds the wait guard's line");

const pd_world_t *const pd_worlds[PD_LEVELS] = { &pd_world_ice, &pd_world_lava, &pd_world_ocean, &pd_world_fog, &pd_world_neon };
static const pd_world_t *world;             /* the world loaded now, or NULL */
static int world_level = -1;                /* the level whose world is loaded, -1 for none */
static int have_shadow, have_fx, have_hud;  /* modules that found their video memory */
static sh4der_fault_crumbs_t crumbs;        /* what the frame was doing, for the fault catcher's report */
static uint32_t frames;

const pd_world_t *pd_world_now(void) { return world; }

static void colour_bg(uint32_t rgb) {
    pvr_set_bg_color((float)((rgb >> 16) & 255u) * (1.0f / 255.0f), (float)((rgb >> 8) & 255u) * (1.0f / 255.0f),
                     (float)(rgb & 255u) * (1.0f / 255.0f));
}

/* one level's world in, the last one out; the PVR is idle on return */
static void level_load(unsigned level) {
    sh4der_rumble_stop();                   /* no update while the world loads */
    sh4der_fault_stage(&crumbs, "lvl wait");
    sh4der_pvrx_wait_idle();
    sh4der_fault_stage(&crumbs, "lvl fini");
    if (world) world->fini();
    world = NULL;
    world_level = (int)level;
    if (level >= PD_LEVELS) return;
    sh4der_fault_stage(&crumbs, "lvl init");
    if (pd_worlds[level]->init()) world = pd_worlds[level];
    else printf("paperdancers: the %s world found no video memory; flying over the bare sky\n", pd_worlds[level]->name);
    colour_bg(pd_worlds[level]->bg_rgb);
    if (have_fx) pd_fx_reset();
}

/* the PVR and every module that draws; 0 when the program cannot run */
static int boot(void) {
    pvr_init_params_t params;

    memset(&params, 0, sizeof params);
    params.opb_sizes[PVR_LIST_OP_POLY] = PVR_BINSIZE_16;
    params.opb_sizes[PVR_LIST_TR_POLY] = PVR_BINSIZE_16;
    params.opb_sizes[PVR_LIST_PT_POLY] = PVR_BINSIZE_16;
    params.vertex_buf_size = PD_VERTEX_BUF;
    params.dma_enabled = 0;                 /* direct lists: the store-queue senders need them */
    params.autosort_disabled = 0;
    params.opb_overflow_count = PD_OPB_SPARE;
    if (pvr_init(&params) < 0) return 0;
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    vid_set_dithering(false);
    pvr_set_pal_format(PVR_PAL_ARGB8888);

    if (!pd_models_init()) { printf("paperdancers: no video memory for the models\n"); return 0; }
    have_shadow = pd_shadow_init();
    have_fx = pd_fx_init();
    have_hud = pd_hud_init();
    if (!have_shadow) printf("paperdancers: no shadows (no video memory for the map)\n");
    return 1;
}

/* the title picture in video memory while the title or the plane choice is up, given back when a run starts; called
   with the PVR idle */
static void title_art_sync(void) {
#ifdef PD_TITLE_ART
    const int want = pd_game.state == PD_ST_BOOT || pd_game.state == PD_ST_TITLE || pd_game.state == PD_ST_SELECT;

    if (want && !pd_view.art && !title_tried) {
        title_tried = 1;
        memset(&title_g, 0, sizeof title_g);
        if (sh4der_ca_setup(&title_g, 0, 1)) {
            pvr_txr_load(pd_title_art, title_g.tex[0], sizeof pd_title_art);
            sh4der_vhs_init(&title_vhs, 640.0f, 480.0f);
            sh4der_vhs_headers(&title_hdr);
            pd_view.art = 1;
        } else {
            printf("paperdancers: no video memory for the title picture (%u KB short): the title card is drawn\n", title_g.short_kb);
        }
    } else if (!want && pd_view.art) {
        sh4der_ca_shutdown(&title_g);
        pd_view.art = 0;
    }
    if (!want) title_tried = 0;
#endif
}

/* every module's video memory back, the PVR's hooks off; the PVR itself is left running (suite_exit shuts it down) */
static void teardown(void) {
    sh4der_pvrx_wait_idle();
    if (world) world->fini();
    world = NULL;
    world_level = -1;
#ifdef PD_TITLE_ART
    if (pd_view.art) sh4der_ca_shutdown(&title_g);
    pd_view.art = 0;
#endif
    if (have_hud) pd_hud_fini();
    if (have_fx) pd_fx_fini();
    if (have_shadow) pd_shadow_fini();
    pd_models_fini();
    have_hud = have_fx = have_shadow = 0;
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
}

/* back to the suite's menu; does not come back */
static void leave(void) {
    sh4der_rumble_stop();
    teardown();
    pd_music_stop();                        /* a short fade to silence, then the stream ends */
    pd_audio_fini();                        /* the effects unloaded and the sound driver shut down */
    suite_exit(SUITE_KEYS);                 /* the player chose to leave: shuts the PVR down and starts the menu */
    pvr_shutdown();                         /* only on a disc with no menu, which never calls leave() */
    exit(0);
}

/* the screen's scene: every list, in order */
static void draw_screen(const pd_cam_t *cam) {
    const int scene = !pd_view.art;         /* the title picture stands in for the world, the models and the shadows */
    const pd_world_t *w = scene ? world : NULL;

    sh4der_pvrx_scene_begin();              /* seen by the wait guard */
    pvr_list_begin(PVR_LIST_OP_POLY);
#ifdef PD_TITLE_ART
    if (pd_view.art) (void)sh4der_vhs_draw_op(&title_g, 0u, &title_vhs, &title_f);   /* the picture's green */
#endif
    sh4der_fault_stage(&crumbs, "world op");
    if (w) w->draw_op(cam);
    sh4der_fault_stage(&crumbs, "models op");
    if (scene) pd_models_draw_op();
    pvr_list_finish();

    pvr_list_begin(PVR_LIST_PT_POLY);
    sh4der_fault_stage(&crumbs, "world pt");
    if (w && w->draw_pt) w->draw_pt(cam);
    pvr_list_finish();

    pvr_list_begin(PVR_LIST_TR_POLY);
#ifdef PD_TITLE_ART
    if (pd_view.art) (void)sh4der_vhs_draw_tr(&title_g, 0u, &title_vhs, &title_f, &title_hdr);   /* its red, blue, wear */
#endif
    sh4der_fault_stage(&crumbs, "shadow tr");
    if (scene && have_shadow) pd_shadow_layer(cam, pd_game.scroll.ground_y);
    sh4der_fault_stage(&crumbs, "models tr");
    if (scene) pd_models_draw_tr();
    sh4der_fault_stage(&crumbs, "world tr");
    if (w) w->draw_tr(cam);
    sh4der_fault_stage(&crumbs, "fx tr");
    if (scene && have_fx) pd_fx_draw_tr(cam);
    sh4der_fault_stage(&crumbs, "hud tr");
    if (have_hud) pd_hud_draw_tr();
    pvr_list_finish();
    sh4der_fault_stage(&crumbs, "finish");
    sh4der_pvrx_scene_finish();             /* not waited for: the next frame's step 5 does */
}

/* one frame: rule steps, the passes, the screen */
static void frame(void) {
    static uint64_t last_us;
    static float owed;                      /* seconds of rule steps the clock asks for and not yet run */
    static sh4der_pvrx_ta_t ta_last;
    const uint64_t now = timer_us_gettime64();
    sh4der_pvrx_ta_t ta_now, ta_d;
    sh4der_pvrx_frame_t wf;
    pvr_stats_t st;
    unsigned steps = 0u, i;
    float centre[3];

    owed += last_us ? (float)(now - last_us) * 1.0e-6f : PD_DT;
    pd_stats.frame_ms = last_us ? (float)(now - last_us) * 1.0e-3f : 0.0f;
    last_us = now;

    sh4der_fault_beat(&crumbs);
    sh4der_fault_frame(&crumbs, frames++, pd_pads.pad[0].held, pd_game.level, pd_game.state);
    sh4der_fault_stage(&crumbs, "steps");
    pd_pads_read();
    while (owed >= PD_DT && steps < PD_STEPS_MAX) {
        pd_play_step(PD_DT);
        if (world) world->step(pd_game.t, PD_DT, &pd_game.scroll);
        if (have_fx) pd_fx_step(PD_DT);
        if (steps == 0u) pd_pads_consume();
        owed -= PD_DT;
        steps++;
    }
    if (owed > PD_DT) owed = PD_DT;         /* a long stall slows the game instead of jumping it */
    pd_stats.steps = steps;
    if (!pd_game.attract && (pd_game.state == PD_ST_PLAY || pd_game.state == PD_ST_GUARD_DOWN ||
                             pd_game.state == PD_ST_CLEAR || pd_game.state == PD_ST_OVER))
        sh4der_rumble_update();
    else
        sh4der_rumble_stop();               /* the title, the plane choice, the scores, the pause: still (sends nothing once it is) */

    if ((int)pd_game.level != world_level) level_load(pd_game.level);
    sh4der_fault_stage(&crumbs, "music");
    pd_music_tick();
    sh4der_fault_stage(&crumbs, "submit");
    pd_play_submit();
    pd_vmu_screens(&pd_game, (float)now * 1.0e-6f);

    sh4der_fault_stage(&crumbs, "wait");
    sh4der_pvrx_wait_idle();                /* the last frame's screen is drawn */
    if (pvr_get_stats(&st) >= 0 && st.rnd_last_time > 0u && st.rnd_last_time < 100000000u)
        pd_stats.pvr_ms = (float)st.rnd_last_time * 1.0e-6f;
    sh4der_pvrx_ta_errors(&ta_now);
    sh4der_pvrx_ta_since(&ta_now, &ta_last, &ta_d);
    ta_last = ta_now;
    for (pd_stats.ta_events = 0u, i = 0; i < SH4DER_PVRX_TA_EVENTS; i++) pd_stats.ta_events += ta_d.n[i];
    (void)sh4der_pvrx_frame_check(&wf);     /* the wait guard, once per frame, between scenes */
    (void)sh4der_pvrx_frame_line(&wf, pd_stats.waits);
    sh4der_fault_stage(&crumbs, "title art");
    title_art_sync();                       /* the PVR is idle here */
#ifdef PD_TITLE_ART
    if (pd_view.art) (void)sh4der_vhs_frame(&title_vhs, (float)now * 1.0e-6f, &title_f);
#endif

    vid_set_dithering(false);               /* the hidden pictures hold exact bytes */
    sh4der_fault_stage(&crumbs, "world pass");
    if (!pd_view.art && world && world->pre_pass) { world->pre_pass(&pd_game.cam); sh4der_pvrx_wait_idle(); }
    sh4der_fault_stage(&crumbs, "model pass");
    if (!pd_view.art) pd_models_target_pass();
    sh4der_pvrx_wait_idle();
    sh4der_fault_stage(&crumbs, "shadow pass");
    if (have_shadow && !pd_view.art) {
        centre[0] = 0.0f;
        centre[1] = pd_game.scroll.ground_y;
        centre[2] = -pd_game.scroll.dist;
        pd_shadow_pass(&pd_game.cam, centre, pd_game.scroll.ground_y);   /* the SH-4 alone: nothing to wait for */
    }
    vid_set_dithering(true);                /* the screen dithers; the hidden pictures held exact bytes */
    draw_screen(&pd_game.cam);
}

/* before any way back to the menu, the fault page's included: the PVR's hooks off, so the menu starts with
   KallistiOS's own render-done handler */
static void hooks_off(void) {
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

#ifndef SH4DER_ASSET_DISC_ONLY
    sh4der_asset_pc_root(PD_PC_ROOT);   /* a file not on the disc: from the PC */
#endif
    suite_init();                           /* on the suite disc: the menu's binary into RAM, before anything else */
    sh4der_reset_install();
    suite_leave_hook(hooks_off);
    if (!boot()) {
        teardown();
        if (suite_present()) suite_exit(SUITE_OK);
        pvr_shutdown();
        return 1;
    }
    pd_pads_init();
    sh4der_rumble_init();
    pd_play_init();
    pd_game.menu_ok = suite_present();      /* the plane choice offers MAIN MENU */
    frame();                                /* one black frame with the credit line, on screen while the sounds load */
    pd_audio_init();
    pd_music_start();                       /* the title song, rising as the title card comes up */
    /* after the sounds load, which take longer than the watchdog's 2 s with no frame drawn */
    if (sh4der_fault_init(&crumbs) < 0) printf("paperdancers: the fault catcher's hook was refused\n");
    for (;;) {
        frame();
        if (pd_game.quit && suite_present()) leave();
    }
    return 0;
}
