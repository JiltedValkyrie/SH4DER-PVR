/* SH4DER-PVR

   test/opb_diag.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: KallistiOS

   The object-buffer overflow report for the console tests. It is built in only when the test is
   built with OPB_DIAG defined (make ... OPB_DIAG=1); without it every call below is an empty
   inline function, and the test runs as it does without the report.

   What it reports. The TA keeps, for each screen tile, a list of the objects that touch it (the
   object pointer buffer, OPB). When a tile's list outgrows its first block, the TA takes another
   block from a spare area that starts at PVR_TA_OPB_INIT and ends at PVR_TA_OPB_END. Running past
   that end raises TA event 0x0203, ASIC_EVT_PVR_OPB_OUTOFMEM in KallistiOS dc/asic.h ("OPB went
   past PVR_TA_OPB_END"); the library counts it at index 3 of its TA error counts
   (SH4DER_PVRX_TA_OPB).

   The report puts its own handler for that one event in front of the library's. The handler
   records the buffer registers at the first event of each frame, then passes the event on, so
   the library still counts every event. After a run of frames the test prints one line for each
   frame: the buffer set the frame was drawn into, the buffer registers at the start of the frame,
   the number of events, the list that was open at the first event with the registers at that
   moment, and the vertex buffer use KallistiOS measured for the frame. The records stay in RAM
   until the test prints them, so the report itself prints nothing while frames are drawn.

   Calls, in order:
   1. opb_diag_hook(1) after sh4der_pvrx_ta_errors_hook(1).
   2. opb_diag_scene_start() before a run of frames.
   3. For each frame f: straight after the wait that comes before it, opb_diag_frame_start(f);
      then draw the frame. Call opb_diag_list_open(list) after each pvr_list_begin that opened a
      list and opb_diag_list_closed() after its pvr_list_finish.
   4. Straight after the wait that follows the last frame: opb_diag_scene_end(frames), then
      opb_diag_scene_print(name, frames, the library's count of event 0x0203 for those frames).
   5. opb_diag_hook(0) before sh4der_pvrx_ta_errors_hook(0), so the library gets back the
      handler it put in.

   Which frame an event belongs to. The TA can still be taking in a frame's lists after the
   program has sent them, during the wait that follows. So a frame's record stays open from
   opb_diag_frame_start(f) until the next opb_diag_frame_start, or until opb_diag_scene_end
   after the last frame, and events in that wait are counted in frame f. Events before the
   first frame, after opb_diag_scene_end, or in a frame past OPB_DIAG_MAX_FRAMES go to one
   record for events outside the frames.

   The list named at an event is the list the program had open at that moment. The TA can lag
   behind the program, so it can name the list after the one the overflowing object was in;
   "none" means the program had no list open (between lists, in the wait, or while KallistiOS
   sends its blank lists in pvr_scene_finish).
*/

#ifndef OPB_DIAG_H
#define OPB_DIAG_H

#include <stdint.h>

#define OPB_DIAG_MAX_FRAMES 120u

#ifdef OPB_DIAG

void opb_diag_hook(int on);
void opb_diag_scene_start(void);
void opb_diag_frame_start(unsigned f);
void opb_diag_scene_end(unsigned frames);
void opb_diag_list_open(int list);
void opb_diag_list_closed(void);
void opb_diag_scene_print(const char *scene, unsigned frames, uint32_t library_count);

#else

static inline void opb_diag_hook(int on) {
    (void)on;
}

static inline void opb_diag_scene_start(void) {
}

static inline void opb_diag_frame_start(unsigned f) {
    (void)f;
}

static inline void opb_diag_scene_end(unsigned frames) {
    (void)frames;
}

static inline void opb_diag_list_open(int list) {
    (void)list;
}

static inline void opb_diag_list_closed(void) {
}

static inline void opb_diag_scene_print(const char *scene, unsigned frames,
                                        uint32_t library_count) {
    (void)scene;
    (void)frames;
    (void)library_count;
}

#endif

#endif
