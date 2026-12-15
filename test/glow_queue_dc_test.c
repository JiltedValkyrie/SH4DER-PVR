/* SH4DER-PVR

   test/glow_queue_dc_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   Console check of the queued glow path. Every frame, the glow builds a new map of moving
   stripes and queues it on the game's transfer queue (sh4der_glow_queue_upload_static). The
   poll (sh4der_glow_queue_poll_static) switches the draw to the new map once both copies have
   ended. Each frame prints one line with the poll result and the texture the draw uses. The
   first frames are also saved as screenshots, so each switch can be checked by eye.

   The transfer queue runs on DMAC channel 3 (SH4DER_DMAQ_CH3), not on the PVR's channel, so the
   screenshots still work. Its budget per gap is set to SH4DER_DMAQ_CH3_BUDGET. The program does
   not use sh4der_netload_start. It shuts down what it started and returns from main, so dcload-ip
   comes back on its own. If a copy does not stop, the program says so, and it returns without
   shutting the PVR down: the console then needs its own check (see the end of main).

   Built with OPB_DIAG=1, the program also prints the object-buffer overflow report
   (test/opb_diag.h): after the last frame, one line for each frame about TA event 0x0203,
   ASIC_EVT_PVR_OPB_OUTOFMEM in KallistiOS dc/asic.h. The PVR keeps KallistiOS's default
   settings (pvr_default_params) with or without the report.

   Build: make build/glow_queue_dc_test.elf SH4ZAM=<checkout>
   With the overflow report: add OPB_DIAG=1 to that line. Make does not notice a change of
   OPB_DIAG, so when switching it on or off also add -W test/glow_queue_dc_test.c.
   Run: start dc-tool-ip from D:\ with -t <console address> -x build\glow_queue_dc_test.elf, and
   send its output to a log file on J:. The screenshots are written to
   J:\dev\kosmos-scratch\pvr-shots\glowq-f<frame>.raw
*/

#include <kos.h>
#include "sh4der_reset.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sh4der_glow.h"
#include "sh4der_pvrx.h"
#include "sh4der_dmaq.h"
#include "sh4der_netload.h"
#include "opb_diag.h"

#define FRAMES          24u
#define SHOT_FRAMES     6u
#define WAIT_LIMIT      2000u
#define NAME_LEN        16u
#define SHOT_PREFIX     "/pc/j/dev/kosmos-scratch/pvr-shots/glowq-"
#define SCREEN_W        640.0f
#define SCREEN_H        480.0f
#define DRAW_Z          10.0f
#define GLOW_STRENGTH   1.0f
#define CLEAR_ARGB      0xff202040u
#define STRIPE_SHIFT    3u
#define GRID_CELLS      (SH4DER_GLOW_GRID_X * SH4DER_GLOW_GRID_Y)
#define READBACK_TEXELS 64u
#define READBACK_BYTES  (READBACK_TEXELS * 2u)
#define READBACK_US     200000u

static sh4der_glow_t glow;
static pvr_poly_hdr_t clear_hdr;
static uint16_t grid[GRID_CELLS];
static uint16_t readback[READBACK_TEXELS] __attribute__((aligned(32)));
static sh4der_pvrx_ta_t ta_prev;
static sh4der_pvrx_ta_t ta_begin;   /* the TA error counts before the first frame */
static sh4der_pvrx_ta_t ta_run;     /* the TA error counts of all the frames */
static char shot_names[SHOT_FRAMES][NAME_LEN];

/* Fills the luma grid with vertical stripes of 8 cells. The stripes move one cell each frame, so
   each map differs from the one before. */
static void fill_grid(unsigned frame) {
    unsigned x;
    unsigned y;

    for (y = 0u; y < SH4DER_GLOW_GRID_Y; y++) {
        for (x = 0u; x < SH4DER_GLOW_GRID_X; x++) {
            const unsigned bright = ((x + frame) >> STRIPE_SHIFT) & 1u;

            grid[y * SH4DER_GLOW_GRID_X + x] = bright ? 0xffffu : 0x0000u;
        }
    }
}

/* One frame's drawing: the clear in the opaque list, then the glow in the translucent list. The
   return value of each pvr_list_begin is stored in *op and *tr, so the caller can print them after
   the scene is finished. A value other than 0 means that list did not open. */
static void draw_frame(int *op, int *tr) {
    *op = pvr_list_begin(PVR_LIST_OP_POLY);
    if (*op == 0) {
        opb_diag_list_open(PVR_LIST_OP_POLY);
        sh4der_pvrx_clear(&clear_hdr, 0.0f, 0.0f, SCREEN_W, SCREEN_H, CLEAR_ARGB);
        pvr_list_finish();
        opb_diag_list_closed();
    }
    *tr = pvr_list_begin(PVR_LIST_TR_POLY);
    if (*tr == 0) {
        opb_diag_list_open(PVR_LIST_TR_POLY);
        sh4der_glow_draw_halo(&glow, 0.0f, 0.0f, SCREEN_W, SCREEN_H, DRAW_Z, GLOW_STRENGTH,
                              SH4DER_GLOW_RADIUS, 0.0f);
        pvr_list_finish();
        opb_diag_list_closed();
    }
}

/* Prints the TA error events since the last call, for frame `f`. The six counts are for the codes
   0x0200, 0x0201, 0x0202, 0x0203, 0x0204 and 0x0205, in that order. Called between scenes, after
   sh4der_pvrx_wait_idle, so no scene is open. */
static void print_ta_events(unsigned f, sh4der_pvrx_ta_t *prev) {
    sh4der_pvrx_ta_t now;
    sh4der_pvrx_ta_t since;
    unsigned e;

    sh4der_pvrx_ta_errors(&now);
    sh4der_pvrx_ta_since(&now, prev, &since);
    printf("glow queue test: frame %u TA events", f);
    for (e = 0u; e < SH4DER_PVRX_TA_EVENTS; e++)
        printf(" %lu", (unsigned long)since.n[e]);
    printf("\n");
    *prev = now;
}

/* Names the screenshots at load time, so no name is formatted inside a frame. */
static void name_shots(void) {
    unsigned i;

    for (i = 0u; i < SHOT_FRAMES; i++)
        snprintf(shot_names[i], NAME_LEN, "f%02u", i);
}

/* Copies the first 64 texels of map texture `index` back from video memory with PVR-DMA, and
   compares them with the same texels in RAM: glow.stage, the map the last copy came from. Prints
   the two sums and whether they match. Called between scenes, after the copies have ended. */
static void readback_check(unsigned index) {
    uint32_t got = 0u;
    uint32_t want = 0u;
    unsigned i;
    int copied;
    int same;

    copied = sh4der_pvrx_vram_download(readback, glow.big[index], READBACK_BYTES,
                                       SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, READBACK_US);
    for (i = 0u; i < READBACK_TEXELS; i++) {
        got += readback[i];
        want += glow.stage[i];
    }
    same = memcmp(readback, glow.stage, READBACK_BYTES) == 0;
    printf("glow queue test: readback texture %u copied %d, sum %lu, ram sum %lu, match %d\n",
           index, copied, (unsigned long)got, (unsigned long)want, same);
}

/* Runs the frames. Each frame: wait for the last render, poll the queue, queue a new map when
   the last one is not in transit, then draw. */
static void run_frames(void) {
    unsigned f;

    for (f = 0u; f < FRAMES; f++) {
        int poll;
        int queued;
        int list_op;
        int list_tr;
        float mean;

        sh4der_pvrx_wait_idle();
        /* The overflow report counts events in frame f from here on (test/opb_diag.h). */
        opb_diag_frame_start(f);
        /* The events read here belong to the frame before this one. */
        if (f >= 1u)
            print_ta_events(f - 1u, &ta_prev);
        /* The shot taken here shows the frame before this one, which has finished rendering. */
        if (f >= 1u && f <= SHOT_FRAMES)
            (void)sh4der_netshot(shot_names[f - 1u]);
        poll = sh4der_glow_queue_poll_static(&glow);
        printf("glow queue test: frame %u poll %d shown big %u small %u\n", f, poll,
               (unsigned)glow.shown_big, (unsigned)glow.shown_small);
        /* Frame 1 starts after the frame-0 copies: poll 0 confirms they have ended, and no scene is
           open yet. Read back texture 1, the one frame 1 draws, and compare it with the map. */
        if (f == 1u && poll == 0)
            readback_check(1u);
        if (poll != 1) {
            fill_grid(f);
            mean = sh4der_glow_build(&glow, grid);
            queued = sh4der_glow_queue_upload_static(&glow, mean);
            printf("glow queue test: frame %u queued %d\n", f, queued);
        }
        sh4der_pvrx_scene_begin();
        draw_frame(&list_op, &list_tr);
        sh4der_pvrx_scene_finish();
        printf("glow queue test: frame %u list begin op %d tr %d\n", f, list_op, list_tr);
    }
}

/* Waits until the queued copies have ended, so nothing is freed while a copy may still run.
   Returns 1 when both copies ended or none was queued, 0 when the wait ran out. */
static int drain_queue(void) {
    unsigned tries;

    for (tries = 0u; tries < WAIT_LIMIT; tries++) {
        if (sh4der_glow_queue_poll_static(&glow) != 1)
            return 1;
        sh4der_pvrx_wait_idle();
    }
    return 0;
}

/* Gives the transfer channel back. Returns 1 when it is back. */
static int release_channel(void) {
    unsigned tries;

    for (tries = 0u; tries < WAIT_LIMIT; tries++) {
        if (sh4der_dmaq_shutdown() == 1)
            return 1;
        sh4der_pvrx_wait_idle();
    }
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    sh4der_reset_install();
    pvr_init_params_t params = pvr_default_params;
    int ok = 1;
    int drained;
    int released;

    if (pvr_init(&params) != 0) {
        printf("glow queue test: pvr_init FAILED\n");
        return 1;
    }
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    opb_diag_hook(1);
    printf("glow queue test: pvr up\n");
    if (sh4der_glow_init(&glow) == 0) {
        printf("glow queue test: glow init FAILED\n");
        ok = 0;
    }
    if (ok && sh4der_dmaq_init_on(SH4DER_DMAQ_CH3) != 1) {
        printf("glow queue test: transfer queue init FAILED\n");
        ok = 0;
    }
    if (ok)
        sh4der_dmaq_budget(SH4DER_DMAQ_CH3_BUDGET);
    if (!ok) {
        sh4der_glow_free(&glow);
        opb_diag_hook(0);
        sh4der_pvrx_ta_errors_hook(0);
        sh4der_pvrx_wait_hook(0);
        pvr_shutdown();
        return 1;
    }
    sh4der_pvrx_clear_hdr(&clear_hdr, PVR_LIST_OP_POLY);
    sh4der_pvrx_ta_errors(&ta_prev);
    ta_begin = ta_prev;
    glow.keep = 0u;
    name_shots();
    sh4der_netshot_files(SHOT_PREFIX);
    printf("glow queue test: %u frames\n", FRAMES);

    opb_diag_scene_start();
    run_frames();

    sh4der_pvrx_wait_idle();
    opb_diag_scene_end(FRAMES);
    print_ta_events(FRAMES - 1u, &ta_prev);
    sh4der_pvrx_ta_since(&ta_prev, &ta_begin, &ta_run);
    opb_diag_scene_print("glow queue", FRAMES, ta_run.n[SH4DER_PVRX_TA_OPB]);
    drained = drain_queue();
    printf("glow queue test: queue drained %d, copies ended %lu, failed %lu\n", drained,
           (unsigned long)sh4der_dmaq_state()->copied,
           (unsigned long)sh4der_dmaq_state()->failed);
    released = release_channel();
    if (!drained || !released) {
        /* The copy did not stop within WAIT_LIMIT waits. Nothing is freed here, and pvr_shutdown
           is not called: a copy may still read the glow textures, and the channel stays held
           (the rule sh4der_dmaq_shutdown gives). So this run leaves the PVR up and the channel
           held, and the console needs its own check before the next program is sent. The
           printed line gives the two results. */
        printf("glow queue test: FAILED, copy not stopped (drained %d, channel released %d), "
               "console needs its own check\n", drained, released);
        opb_diag_hook(0);
        return 1;
    }
    sh4der_glow_free(&glow);
    opb_diag_hook(0);
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    printf("glow queue test: done, shutting down\n");
    return 0;
}
