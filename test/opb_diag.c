/* SH4DER-PVR

   test/opb_diag.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: KallistiOS

   The object-buffer overflow report for the console tests: what it records, the calls and their
   order are in test/opb_diag.h. This file is empty unless OPB_DIAG is defined.
*/

#ifdef OPB_DIAG

#include <kos.h>
#include <stdint.h>
#include <stdio.h>
#include "opb_diag.h"

/* The list value recorded when the test has no list open: between lists, in the wait, or while
   KallistiOS sends its blank lists for the lists the frame left out, in pvr_scene_finish. */
#define DIAG_NO_LIST        (-1)
/* The record that takes events outside the frames. */
#define DIAG_OUTSIDE        OPB_DIAG_MAX_FRAMES
#define DIAG_RECORDS        (OPB_DIAG_MAX_FRAMES + 1u)
/* KallistiOS puts the second buffer set at this address in video memory (pvr_buffers.c), so a
   vertex buffer that starts here or above belongs to set 1. */
#define DIAG_SET1_START     0x00400000u
/* KallistiOS prints PVR_TA_OPB_POS shifted left by this many bits (pvr_irq.c), so the report
   prints the register both as read and shifted. */
#define DIAG_POS_SHIFT      2u

/* What the report keeps for one frame. */
typedef struct diag_frame {
    uint32_t events;        /* overflow events while the frame was drawn */
    int32_t list;           /* the list open at the first event, or DIAG_NO_LIST */
    uint32_t opb_start;     /* the buffer registers at the start of the frame */
    uint32_t opb_init;
    uint32_t opb_end;
    uint32_t vtx_start;
    uint32_t vtx_end;
    uint32_t ev_opb_pos;    /* the buffer registers at the first event */
    uint32_t ev_opb_end;
    uint32_t ev_vtx_pos;
    uint32_t vtx_used;      /* KallistiOS's vertex buffer use for the frame, in bytes */
} diag_frame_t;

static diag_frame_t diag_frames[DIAG_RECORDS];
static volatile unsigned diag_slot = DIAG_OUTSIDE;
static volatile int diag_list = DIAG_NO_LIST;
static asic_evt_handler_entry_t diag_prev;
static int diag_hooked;

/* The list names, in KallistiOS's order (PVR_LIST_OP_POLY is 0). */
static const char *const diag_list_names[] = {
    "op",
    "op-mod",
    "tr",
    "tr-mod",
    "pt",
};

#define DIAG_LIST_NAMES     ((unsigned)(sizeof diag_list_names / sizeof diag_list_names[0]))

/* The handler for event 0x0203. Runs in the interrupt. At the frame's first event it records
   the open list and the registers; every event is counted, then passed to the handler that was
   there before (the library's counter). */
static void diag_opb_event(uint32_t code, void *data) {
    diag_frame_t *d = &diag_frames[diag_slot];

    (void)data;
    if (d->events == 0u) {
        d->list = diag_list;
        d->ev_opb_pos = PVR_GET(PVR_TA_OPB_POS);
        d->ev_opb_end = PVR_GET(PVR_TA_OPB_END);
        d->ev_vtx_pos = PVR_GET(PVR_TA_VERTBUF_POS);
    }
    d->events++;
    if (diag_prev.hdl)
        diag_prev.hdl(code, diag_prev.data);
}

void opb_diag_hook(int on) {
    if ((on != 0) == diag_hooked)
        return;
    if (on)
        diag_prev = asic_evt_set_handler(ASIC_EVT_PVR_OPB_OUTOFMEM, diag_opb_event, NULL);
    else
        (void)asic_evt_set_handler(ASIC_EVT_PVR_OPB_OUTOFMEM, diag_prev.hdl, diag_prev.data);
    diag_hooked = on != 0;
}

void opb_diag_scene_start(void) {
    unsigned i;

    diag_slot = DIAG_OUTSIDE;
    for (i = 0u; i < DIAG_RECORDS; i++) {
        diag_frame_t *d = &diag_frames[i];

        d->events = 0u;
        d->list = DIAG_NO_LIST;
        d->opb_start = 0u;
        d->opb_init = 0u;
        d->opb_end = 0u;
        d->vtx_start = 0u;
        d->vtx_end = 0u;
        d->ev_opb_pos = 0u;
        d->ev_opb_end = 0u;
        d->ev_vtx_pos = 0u;
        d->vtx_used = 0u;
    }
}

/* Stores KallistiOS's vertex buffer use in the record of frame `f`. Call it after the wait that
   follows that frame: KallistiOS measures the use when the last list of a frame has been taken
   in, and the wait ends after that. */
static void diag_vertex_use(unsigned f) {
    pvr_stats_t stats;

    if (f < OPB_DIAG_MAX_FRAMES && pvr_get_stats(&stats) == 0)
        diag_frames[f].vtx_used = (uint32_t)stats.vtx_buffer_used;
}

/* After the wait, the TA registers point at the buffer set this frame fills: they are
   recorded, and events from here on, through the wait after this frame, go to frame f. */
void opb_diag_frame_start(unsigned f) {
    diag_frame_t *d;

    if (f > 0u)
        diag_vertex_use(f - 1u);
    if (f >= OPB_DIAG_MAX_FRAMES) {
        diag_slot = DIAG_OUTSIDE;
        return;
    }
    d = &diag_frames[f];
    d->opb_start = PVR_GET(PVR_TA_OPB_START);
    d->opb_init = PVR_GET(PVR_TA_OPB_INIT);
    d->opb_end = PVR_GET(PVR_TA_OPB_END);
    d->vtx_start = PVR_GET(PVR_TA_VERTBUF_START);
    d->vtx_end = PVR_GET(PVR_TA_VERTBUF_END);
    diag_slot = f;
}

void opb_diag_scene_end(unsigned frames) {
    diag_slot = DIAG_OUTSIDE;
    if (frames > 0u)
        diag_vertex_use(frames - 1u);
}

void opb_diag_list_open(int list) {
    diag_list = list;
}

void opb_diag_list_closed(void) {
    diag_list = DIAG_NO_LIST;
}

static const char *diag_list_name(int32_t list) {
    if (list < 0 || (unsigned)list >= DIAG_LIST_NAMES)
        return "none";
    return diag_list_names[list];
}

/* Prints the line for frame `f` of scene `scene`. */
static void diag_print_frame(const char *scene, unsigned f, const diag_frame_t *d) {
    const unsigned set = d->vtx_start >= DIAG_SET1_START ? 1u : 0u;

    printf("opb diag: %s f %u %s set %u start %08lx init %08lx end %08lx vtx %08lx-%08lx "
           "used %lu events %lu", scene, f, (f & 1u) ? "odd" : "even", set,
           (unsigned long)d->opb_start, (unsigned long)d->opb_init, (unsigned long)d->opb_end,
           (unsigned long)d->vtx_start, (unsigned long)d->vtx_end, (unsigned long)d->vtx_used,
           (unsigned long)d->events);
    if (d->events == 0u) {
        printf("\n");
        return;
    }
    printf(" list %s pos %08lx (shifted %08lx) end %08lx vpos %08lx\n",
           diag_list_name(d->list), (unsigned long)d->ev_opb_pos,
           (unsigned long)(d->ev_opb_pos << DIAG_POS_SHIFT), (unsigned long)d->ev_opb_end,
           (unsigned long)d->ev_vtx_pos);
}

void opb_diag_scene_print(const char *scene, unsigned frames, uint32_t library_count) {
    const diag_frame_t *outside = &diag_frames[DIAG_OUTSIDE];
    uint32_t total = outside->events;
    unsigned f;

    if (frames > OPB_DIAG_MAX_FRAMES)
        frames = OPB_DIAG_MAX_FRAMES;
    for (f = 0u; f < frames; f++) {
        diag_print_frame(scene, f, &diag_frames[f]);
        total += diag_frames[f].events;
    }
    if (outside->events != 0u)
        printf("opb diag: %s outside frames events %lu list %s pos %08lx end %08lx\n", scene,
               (unsigned long)outside->events, diag_list_name(outside->list),
               (unsigned long)outside->ev_opb_pos, (unsigned long)outside->ev_opb_end);
    printf("opb diag: %s events counted here %lu, by the library %lu\n", scene,
           (unsigned long)total, (unsigned long)library_count);
}

#endif
