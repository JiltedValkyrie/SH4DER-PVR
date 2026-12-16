/* SH4DER-PVR: what every moving-object bench shares.
   demo/movebench/mb_harness.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS

   One program per spike includes this file once. It gives:
   - the PVR's start and the full shutdown that hands the console back to dcload-ip
     (mb_start, mb_end);
   - the frame clock: the wait for the PVR, the SH-4's time, the TA's list time, the render
     time and the frame period, summed over the measured frames (mb_frame_t, mb_result_t);
   - the result line each row prints through dcload (mb_result_print);
   - text cards on the television between rows (mb_card_line, mb_card_show);
   - A + B + X + Y + Start on a controller, which asks the program to stop (mb_quit).

   Each row runs MB_WARM_FRAMES frames to settle, then MB_MEAS_FRAMES measured frames, but
   never longer than MB_ROW_MAX_MS: a slow row is cut short and says so.

   The measured frames start after the warm-up, with the PVR idle and the TA's event counts
   marked; MB_ROW_MAX_MS counts from there. The PVR's own times for a frame (list, render,
   frame period, vertex buffer) are read when the next frame opens, and describe the last
   frame whose render has finished: the one before it in the serialised build, up to two
   before in the overlapped one. They are added one frame late, and the last measured frame's
   are read after the row, so each row averages as many PVR readings as it has measured
   frames, shifted by that lag.

   When the PVR does not take a frame within SH4DER_PVRX_WAIT_US, the frame is not sent, the
   row is marked stalled and mb_stop() turns true: the program skips the remaining rows, makes
   no more waits for the PVR, and takes its normal way out, so the console goes back to
   dcload-ip by itself.

   Build settings, given by build.py:
     MB_OVERLAP        1: each frame starts once the PVR takes the last scene, so the SH-4 works
                       while the last frame renders, as a game does. 0: each frame waits until
                       the last render is done, so the SH-4 and the PVR take turns.
     MB_STRIP_LEN      the strip length written into every polygon header: 2 or 6.
     MB_VERTEX_BUF_KB  each half of the PVR's vertex buffer, in KiB.
     MB_TAG            the build's tag, in the screenshot names.
     MB_SHOT_DIR       the folder the screenshots go to, as dcload sees it (mb_shot_dir.h).
     MB_CULL_CW        1: the headers drop clockwise triangles; 0: no culling. */

#ifndef MB_HARNESS_H
#define MB_HARNESS_H

#include <kos.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>

#include "sh4der_pvrx.h"
#include "sh4der_netload.h"

#ifndef MB_OVERLAP
#define MB_OVERLAP 0
#endif
#ifndef MB_STRIP_LEN
#define MB_STRIP_LEN 2
#endif
#ifndef MB_VERTEX_BUF_KB
#define MB_VERTEX_BUF_KB 2560
#endif
#ifndef MB_TAG
#define MB_TAG untagged
#endif

#if MB_STRIP_LEN == 6
#define MB_STRIP_LEN_ENUM PVR_STRIP_LEN_6
#elif MB_STRIP_LEN == 2
#define MB_STRIP_LEN_ENUM PVR_STRIP_LEN_2
#else
#error MB_STRIP_LEN must be 2 or 6
#endif

#define MB_TEXT(x)        #x
#define MB_STRING(x)      MB_TEXT(x)

#define MB_WARM_FRAMES    30u
#define MB_MEAS_FRAMES    240u
#define MB_VERTEX_BUF     (MB_VERTEX_BUF_KB * 1024u)
/* What the TA stores in its vertex buffer for each 32-byte vertex or header sent: a working
   estimate, not a measurement. The TA cuts each strip into pieces of MB_STRIP_LEN triangles
   and stores every piece with its own polygon words and all of its vertices, so the shorter
   the pieces, the more each vertex sent costs. A frame of 35,264 sent at strip length 2
   fitted in 2,560 KiB and one of 70,528 did not, so the true figure lies between 37 and 74
   bytes; each row prints the one it measured (mb_result_print). The 40 bytes for strip
   length 6 is a guess that has not been measured. */
#if MB_STRIP_LEN == 2
#define MB_TA_BYTES_PER_UNIT 64u
#else
#define MB_TA_BYTES_PER_UNIT 40u
#endif
/* Vertices and headers one frame may send without filling the vertex buffer. */
#define MB_VERTEX_BUDGET  (MB_VERTEX_BUF / MB_TA_BYTES_PER_UNIT)
#define MB_TENTHS_PER_ONE 10u
#define MB_ROW_MAX_MS     10000u        /* a row's frames stop after this, measured or not */
#define MB_NS_PER_MS      1000000u
#define MB_MS_PER_S       1000u
/* The opaque list's tile bins: 32 words a tile, then 8 more sets of that size as spare blocks.
   Each strip of MB_STRIP_LEN triangles takes one word in every tile it touches, so a scene of
   many small strips needs far more than KallistiOS's 16 words and 3 spare sets; when the pool
   runs out, the end of the list is lost. Video memory: 20 x 15 tiles x 128 bytes x 9 sets is
   338 KiB for each of the two buffer sets. */
#define MB_OPB_OP_SIZE    PVR_BINSIZE_32
#define MB_OPB_OP_WORDS   32
#define MB_OPB_OVERFLOW   8
#include "mb_shot_dir.h"          /* MB_SHOT_DIR: written by build.py --shot-dir */
#ifndef MB_CULL_CW
#define MB_CULL_CW 0
#endif

#define MB_SCREEN_W       640.0f
#define MB_SCREEN_H       480.0f
#define MB_NS_PER_US      1000u

/* ---- quitting ---- */

/* Set by the controller callback; the program looks at it between frames and rows. */
static volatile uint32_t mb_quit;
/* Set when the PVR did not take a frame in time. */
static uint32_t mb_stalled;

/* 1 when the program should skip what is left and take its normal way out. */
static inline int mb_stop(void) {
    return mb_quit || mb_stalled;
}

static inline void mb_quit_buttons(uint8_t addr, uint32_t buttons) {
    (void)addr;
    (void)buttons;
    mb_quit = 1u;
}

/* ---- start and end ---- */

/* PVR up with the opaque list only, the wait hooks on, the quit buttons armed, and the
   screenshots going to files on the PC through dcload. `shot_name` starts each file's name. */
static inline void mb_start(const char *shot_name) {
    pvr_init_params_t params = {
        .opb_sizes = { MB_OPB_OP_SIZE, PVR_BINSIZE_0, PVR_BINSIZE_0, PVR_BINSIZE_0,
                       PVR_BINSIZE_0 },
        .vertex_buf_size = MB_VERTEX_BUF,
        .opb_overflow_count = MB_OPB_OVERFLOW
    };

    sh4der_netshot_files(shot_name);
    pvr_init(&params);
    printf("tile bins: opaque %d words, %d extra sets; video memory free %lu bytes\n",
           MB_OPB_OP_WORDS, MB_OPB_OVERFLOW, (unsigned long)pvr_mem_available());
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    (void)cont_btn_callback(0, CONT_RESET_BUTTONS, mb_quit_buttons);
    pvr_set_bg_color(0.22f, 0.26f, 0.32f);
}

/* The PVR and its hooks, stopped. The quit buttons stay armed for the results pages: call
   mb_buttons_off last. */
static inline void mb_end(void) {
    (void)sh4der_pvrx_wait_idle();   /* bounded, so also after a stall */
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
}

/* The quit buttons' callback, removed: the next program is loaded over this one's memory.
   Return from main afterwards: dcload-ip then takes the console back. */
static inline void mb_buttons_off(void) {
    (void)cont_btn_callback(0, CONT_RESET_BUTTONS, NULL);
}

/* ---- the frame clock ---- */

/* One row's sums over its measured frames, and the counts of its last frame. Kept on 8 bytes
   with a size that is a multiple of 8, so shz_memset8 can clear it. */
typedef struct mb_result {
    uint64_t cpu_ns;
    uint64_t setup_ns;
    uint64_t draw_ns;
    uint64_t wait_ns;
    uint64_t list_ns;
    uint64_t render_ns;
    uint64_t frame_ns;
    uint64_t drawn_sum;             /* objects sent, fast or clipped, summed over measured frames */
    uint32_t frames;                /* measured frames: the SH-4 and wait sums */
    uint32_t pvr_frames;            /* measured frames with the PVR's times: list, render, frame */
    uint32_t objects;
    uint32_t vertices;
    uint32_t triangles;
    uint32_t headers;
    uint32_t fast;
    uint32_t clipped;
    uint32_t culled;
    uint32_t no_room;
    uint32_t refused;
    sh4der_pvrx_ta_t ta;            /* the TA's error events over the measured frames */
    uint32_t stalled;               /* 1: stopped because the PVR did not take a frame */
    uint32_t capped;                /* 1: stopped at MB_ROW_MAX_MS */
    uint32_t vbuf_max;              /* the most bytes of vertex buffer a measured frame used */
    uint32_t drawn;                 /* objects sent, fast or clipped, in the last frame */
    uint32_t pad;
} __attribute__((aligned(8))) mb_result_t;

_Static_assert(sizeof(mb_result_t) % 8u == 0u, "mb_result_t is cleared 8 bytes at a time");

/* The clock of one frame: when it waited, when the SH-4 started, when its setup ended. */
typedef struct mb_frame {
    uint64_t wait_start;
    uint64_t wait_end;
    uint64_t cpu_start;
    uint64_t setup_end;
    pvr_stats_t stats;
} mb_frame_t;

static inline void mb_result_clear(mb_result_t *r) {
    shz_memset8(r, 0u, sizeof *r);
}

static inline uint64_t mb_now_ns(void) {
    return timer_ns_gettime64();
}

/* Waits for the PVR by the build's mode, reads the last frame's PVR times and opens the
   scene. The SH-4's time starts on return. Returns 0, with no scene open, when the wait timed
   out: the TA has not finished the last frame's list, and a scene begun now would wait again
   inside pvr_list_begin and then send into that TA. */
static inline int mb_frame_open(mb_frame_t *f) {
    int waited;

    if (mb_stalled) {
        return 0;
    }
    f->wait_start = mb_now_ns();
    if (MB_OVERLAP) {
        waited = sh4der_pvrx_wait_ready_poll(SH4DER_PVRX_WAIT_US);
    } else {
        waited = sh4der_pvrx_wait_idle();
    }
    f->wait_end = mb_now_ns();
    if (waited < 0) {
        mb_stalled = 1u;
        return 0;
    }
    pvr_get_stats(&f->stats);
    sh4der_pvrx_scene_begin();
    f->cpu_start = mb_now_ns();
    f->setup_end = f->cpu_start;
    return 1;
}

/* Marks the end of the frame's setup (moving the objects); the rest of the SH-4 time is the
   draw. */
static inline void mb_frame_setup_done(mb_frame_t *f) {
    f->setup_end = mb_now_ns();
}

/* Adds the PVR's times for one measured frame to `r`. */
static inline void mb_pvr_stats_add(mb_result_t *r, const pvr_stats_t *st) {
    r->list_ns += st->reg_last_time;
    r->render_ns += st->rnd_last_time;
    r->frame_ns += st->frame_last_time;
    if (st->vtx_buffer_used > r->vbuf_max) {
        r->vbuf_max = (uint32_t)st->vtx_buffer_used;
    }
    r->pvr_frames++;
}

/* Closes the scene and, when `measure`, adds the frame's SH-4 and wait times to `r`. The PVR's
   times read when this frame opened belong to the frame before; they are added when that
   frame was a measured one. */
static inline void mb_frame_close(mb_frame_t *f, mb_result_t *r, int measure) {
    const uint64_t cpu_end = mb_now_ns();

    sh4der_pvrx_scene_finish();
    if (!measure) {
        return;
    }
    if (r->frames > r->pvr_frames) {
        mb_pvr_stats_add(r, &f->stats);
    }
    r->cpu_ns += cpu_end - f->cpu_start;
    r->setup_ns += f->setup_end - f->cpu_start;
    r->draw_ns += cpu_end - f->setup_end;
    r->wait_ns += f->wait_end - f->wait_start;
    r->drawn_sum += r->drawn;
    r->frames++;
}

/* The words the row lines use for what a row draws. A spike defines them before it
   includes this header; the default is a prop. */
#ifndef MB_OBJECTS
#define MB_OBJECTS        "props"
#define MB_OBJECT_ONE     "an object"
#define MB_TRIANGLES_NOTE "in the props sent (a clipped prop counts its whole mesh)"
#endif

/* The TA's event counts before a row's measured frames, and the events since then. */
static sh4der_pvrx_ta_t mb_ta_base;

static inline void mb_ta_mark(void) {
    sh4der_pvrx_ta_errors(&mb_ta_base);
}

static inline void mb_ta_since_mark(sh4der_pvrx_ta_t *out) {
    sh4der_pvrx_ta_t now;

    sh4der_pvrx_ta_errors(&now);
    sh4der_pvrx_ta_since(&now, &mb_ta_base, out);
}

/* ---- one row's frames ---- */

/* When the row's measured frames started, so they can be cut at MB_ROW_MAX_MS. */
typedef struct mb_row_clock {
    uint64_t start;
    int measuring;
} mb_row_clock_t;

/* A row's start: the result cleared, the TA's counts marked, no measured frames yet. */
static inline void mb_row_begin(mb_row_clock_t *c, mb_result_t *r) {
    mb_result_clear(r);
    c->start = 0u;
    c->measuring = 0;
    mb_ta_mark();
}

/* The end of the warm-up: waits until the PVR is idle, so no warm-up list is still in the TA,
   marks the TA's counts and starts the row's clock. A wait that times out is a stall. */
static inline void mb_measure_begin(mb_row_clock_t *c) {
    if (sh4der_pvrx_wait_idle() < 0) {
        mb_stalled = 1u;
    }
    mb_ta_mark();
    c->start = mb_now_ns();
    c->measuring = 1;
}

/* 1 when frame `f` of the row should not run: a quit, a stall, every frame done, or the
   measured frames' time is up (then the row is marked capped). */
static inline int mb_row_done(const mb_row_clock_t *c, mb_result_t *r, uint32_t f) {
    const uint64_t max_ns = (uint64_t)MB_ROW_MAX_MS * MB_NS_PER_MS;

    if (mb_stop() || f >= MB_WARM_FRAMES + MB_MEAS_FRAMES) {
        return 1;
    }
    if (c->measuring && mb_now_ns() - c->start > max_ns) {
        r->capped = 1u;
        return 1;
    }
    return 0;
}

/* A row's end: unless the PVR stalled, waits until it is idle and adds the last measured
   frame's PVR times; then the TA's events since the mark. */
static inline void mb_row_end(mb_result_t *r) {
    pvr_stats_t st;

    if (!mb_stalled) {
        if (sh4der_pvrx_wait_idle() < 0) {
            mb_stalled = 1u;
            r->stalled = 1u;
        } else if (r->frames > r->pvr_frames) {
            pvr_get_stats(&st);
            mb_pvr_stats_add(r, &st);
        }
    }
    mb_ta_since_mark(&r->ta);
}

/* A sum of nanoseconds over the row's measured frames (SH-4 and wait sums), as whole
   microseconds a frame. */
static inline unsigned long mb_us(const mb_result_t *r, uint64_t ns) {
    return r->frames ? (unsigned long)(ns / r->frames / MB_NS_PER_US) : 0ul;
}

/* The same for the PVR's own times (list, render, frame period). */
static inline unsigned long mb_pvr_us(const mb_result_t *r, uint64_t ns) {
    return r->pvr_frames ? (unsigned long)(ns / r->pvr_frames / MB_NS_PER_US) : 0ul;
}

/* Hundredths of a microsecond for each object drawn (sent fast or clipped): the SH-4's draw
   time over all measured frames, spread over the objects drawn in all of them. */
static inline unsigned long mb_draw_cus_per_object(const mb_result_t *r) {
    const uint64_t div = r->drawn_sum ? r->drawn_sum : 1u;

    return r->frames ? (unsigned long)(r->draw_ns * 100u / MB_NS_PER_US / div) : 0ul;
}

/* The vertex buffer's use: the largest measured frame's bytes (KallistiOS's count, taken
   after the TA finished the frame before), and those bytes for each vertex or header sent. */
static inline void mb_vbuf_print(const mb_result_t *r) {
    const uint32_t sent = r->vertices + r->headers;
    const uint32_t tenths = sent
        ? (uint32_t)((uint64_t)r->vbuf_max * MB_TENTHS_PER_ONE / sent) : 0u;

    printf("  vertex buffer: %lu of %lu bytes at most, %lu.%lu bytes for each vertex or header "
           "sent (budget %lu, at %lu bytes each)\n", (unsigned long)r->vbuf_max,
           (unsigned long)MB_VERTEX_BUF, (unsigned long)(tenths / MB_TENTHS_PER_ONE),
           (unsigned long)(tenths % MB_TENTHS_PER_ONE), (unsigned long)MB_VERTEX_BUDGET,
           (unsigned long)MB_TA_BYTES_PER_UNIT);
}

/* The row's line through dcload. `prog` names the spike, `row` the row, `set` the scene. */
static inline void mb_result_print(const char *prog, const char *row, const char *set,
                                   const mb_result_t *r) {
    const unsigned long per = mb_draw_cus_per_object(r);
    const uint32_t *ta = r->ta.n;

    /* The TA counts come from SH4DER-PVR's own handlers (sh4der_pvrx_ta_errors_hook), which
       arm the six error events themselves, so a lost list shows here even when KallistiOS
       was built without PVR_RENDER_DBG. A row that lost the end of a list is marked first. */
    printf("%s row %s, %s%s: cpu %lu us (setup %lu, draw %lu), draw %lu.%02lu us " MB_OBJECT_ONE "; "
           "pvr wait %lu us, list %lu us, render %lu us, frame %lu us\n",
           prog, row, set, sh4der_pvrx_ta_any(&r->ta) ? " [TA EVENT]" : "", mb_us(r, r->cpu_ns), mb_us(r, r->setup_ns), mb_us(r, r->draw_ns),
           per / 100ul, per % 100ul, mb_us(r, r->wait_ns), mb_pvr_us(r, r->list_ns),
           mb_pvr_us(r, r->render_ns), mb_pvr_us(r, r->frame_ns));
    printf("  last frame: %lu " MB_OBJECTS " (%lu fast, %lu clipped, %lu culled, %lu no room, "
           "%lu refused), %lu vertices and %lu headers sent, %lu triangles " MB_TRIANGLES_NOTE
           "\n",
           (unsigned long)r->objects, (unsigned long)r->fast, (unsigned long)r->clipped,
           (unsigned long)r->culled, (unsigned long)r->no_room, (unsigned long)r->refused,
           (unsigned long)r->vertices, (unsigned long)r->headers,
           (unsigned long)r->triangles);
    printf("  %lu measured frames (%lu with PVR times)%s%s; TA events: ISP %lu, strip %lu, "
           "vertex buffer %lu, tile bins %lu, input error %lu, input overflow %lu%s\n",
           (unsigned long)r->frames, (unsigned long)r->pvr_frames,
           r->capped ? ", cut at the time limit" : "",
           r->stalled ? ", STOPPED: the PVR did not take a frame" : "",
           (unsigned long)ta[SH4DER_PVRX_TA_ISP], (unsigned long)ta[SH4DER_PVRX_TA_STRIP],
           (unsigned long)ta[SH4DER_PVRX_TA_PARAM], (unsigned long)ta[SH4DER_PVRX_TA_OPB],
           (unsigned long)ta[SH4DER_PVRX_TA_INPUT_ERR],
           (unsigned long)ta[SH4DER_PVRX_TA_INPUT_OVERFLOW],
           sh4der_pvrx_ta_overflow(&r->ta) ? " (the end of the list was lost)" : "");
    mb_vbuf_print(r);
}

/* ---- the cards: text on the television between rows, with the PVR idle ---- */

#define MB_CARD_LINES     18u
#define MB_CARD_LINE_LEN  49u            /* 48 characters of the 12-pixel BIOS font */
#define MB_CARD_LEFT_PX   24
#define MB_CARD_TOP_PX    32
#define MB_CARD_ROW_PX    24
#define MB_CARD_WIDTH_PX  640
#define MB_CARD_POLL_MS   100u
#define MB_CARD_WHITE     0xffffu
#define MB_CARD_BLACK     0x0000u

static char mb_card_text[MB_CARD_LINES][MB_CARD_LINE_LEN];
static uint32_t mb_card_count;

/* Adds one line to the next card. Load and card time only: it formats text. */
static inline void mb_card_line(const char *fmt, ...) {
    va_list ap;

    if (mb_card_count >= MB_CARD_LINES) {
        return;
    }
    va_start(ap, fmt);
    vsnprintf(mb_card_text[mb_card_count], MB_CARD_LINE_LEN, fmt, ap);
    va_end(ap);
    mb_card_count++;
}

/* Draws the card's lines on the screen and holds them for `hold_ms`, or until a quit, then
   empties the card. The PVR is idle and no scene is open, so nothing draws over them. */
static inline void mb_card_show(uint32_t hold_ms) {
    uint32_t i;

    if (!mb_stalled) {
        (void)sh4der_pvrx_wait_idle();
    }
    vid_clear(0, 0, 0);
    bfont_set_encoding(BFONT_CODE_ISO8859_1);
    bfont_set_foreground_color(MB_CARD_WHITE);
    bfont_set_background_color(MB_CARD_BLACK);
    for (i = 0u; i < mb_card_count; i++) {
        const int y = MB_CARD_TOP_PX + (int)i * MB_CARD_ROW_PX;

        bfont_draw_str(vram_s + MB_CARD_WIDTH_PX * y + MB_CARD_LEFT_PX, MB_CARD_WIDTH_PX, 1,
                       mb_card_text[i]);
    }
    for (i = 0u; i < hold_ms / MB_CARD_POLL_MS && !mb_stop(); i++) {
        thd_sleep(MB_CARD_POLL_MS);
    }
    mb_card_count = 0u;
}

static inline const char *mb_mode_name(void) {
    return MB_OVERLAP ? "overlapped" : "serialised";
}

#endif /* MB_HARNESS_H */
