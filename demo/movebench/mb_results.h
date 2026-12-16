/* SH4DER-PVR: the moving-object benches' results pages.
   demo/movebench/mb_results.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: KallistiOS, the page kit (sh4der_page.h)

   Shown after the PVR is shut down (mb_end), drawn by the SH-4 into the frame buffer with the
   page kit's text, boxes and lines. The pages:
     - text: one line per row and scene with the SH-4's time, the wait for the PVR, the render
       time and the whole frame time per frame in milliseconds, the frames per second, and
       marks for a row that lost part of its list, stopped or was cut short. A row with no
       measured frames (it never ran, or stopped while settling) shows "--". Every line also
       goes through dcload.
     - bars: one page per scene, with one bar per row for the SH-4's time per frame and one per
       row for the whole frame time, on one shared scale with the 60 and 30 frames per second
       lines across. A row with no measured frames gets "--" and no bar. The bar drawing is
       the submit-path bench's results page, made into functions of its own here.
   A shows the next page. The pages stay up for MB_RESULTS_HOLD_MS, or until A + B + X + Y +
   Start, also after a quit during the rows; the program then returns to dcload-ip.

   How to use it: define PG_PREFIX (the program's name, a string literal) and include this file
   after mb_harness.h. After mb_end, call mb_results_text, add any lines of the program's own
   with pg_say, then call mb_results_show. */

#ifndef MB_RESULTS_H
#define MB_RESULTS_H

#ifndef PG_PREFIX
#error "define PG_PREFIX, the name of the program, before including mb_results.h"
#endif

#include <kos.h>
#include <stdint.h>
#include <stdio.h>

#include "mb_harness.h"

/* The page kit has graph functions these pages do not call. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "sh4der_page.h"
#pragma GCC diagnostic pop

#define MB_RESULTS_HOLD_MS  60000u
#define MB_RESULTS_POLL_MS  100u
#define MB_ROWS_MAX         7u         /* the bar page's layout holds seven rows at a step of 16 */
#define MB_SETS_MAX         8u
#define MB_US_PER_MS        1000u
#define MB_US_PER_S         1000000u
#define MB_TENTHS           10u

/* What the results pages show: results[set * rows + row] for each scene and row. */
typedef struct mb_table {
    const char *title;              /* the page header, in capitals */
    const char *const *row_names;   /* at most MB_GRAPH_NAME_CHARS characters each */
    unsigned rows;
    const char *const *set_names;   /* at most 11 characters each */
    unsigned sets;
    const mb_result_t *results;
} mb_table_t;

/* ---- the bar pages (the submit-path bench's bars) ---- */

/* One row as the bars see it. */
typedef struct mb_graph_row {
    const char *name;
    uint32_t cpu_us;                /* mean SH-4 time per frame */
    uint32_t frame_us;              /* mean frame time */
    int ran;                        /* 0: no measured frames, so no bar */
} mb_graph_row_t;

#define MB_GRAPH_NAME_CHARS  20u
#define MB_US_60FPS          16667u
#define MB_US_30FPS          33333u
#define MB_TICK_US           10000u     /* the scale's step: 10 ms */
#define MB_SCALE_MIN_US      40000u     /* every scale shows the 30 fps line */
#define MB_HEADROOM_NUM      23u        /* a scale's top is 23/20 of the largest value */
#define MB_HEADROOM_DEN      20u
#define MB_TICK_LEN          4
#define MB_TICK_TEXT_DX      8
#define MB_TICK_TEXT_DY      8
#define MB_VALUE_GAP         4
#define MB_MARK_ABOVE        4

#define MB_LEFT              64
#define MB_RIGHT             568
#define MB_BAR_X0            232        /* the names take the 21 characters before it */
#define MB_TITLE_Y           48
#define MB_CPU_TITLE_Y       76
#define MB_CPU_BARS_Y        96
#define MB_FRAME_TITLE_Y     220
#define MB_FRAME_BARS_Y      240
#define MB_BAR_H             14
#ifndef MB_BAR_STEP
#define MB_BAR_STEP         18         /* a bench may set its own step */
#endif
#define MB_AXIS_Y            356
#define MB_LINE_LABEL_Y      392
#define MB_KEY_Y             412
#define MB_KEY_COL_W         256

#define MB_CPU_COLOUR        PG_RGB(0, 200, 255)
#define MB_FRAME_COLOUR      PG_RGB(255, 200, 0)
#define MB_60FPS_COLOUR      PG_RGB(0, 230, 0)
#define MB_30FPS_COLOUR      PG_RGB(255, 80, 80)

/* A time in microseconds as "12.3" (milliseconds, one decimal). */
static void mb_ms_text(char *out, size_t size, uint32_t us) {
    snprintf(out, size, "%lu.%lu", (unsigned long)(us / MB_US_PER_MS),
             (unsigned long)((us % MB_US_PER_MS) / (MB_US_PER_MS / MB_TENTHS)));
}

/* The top of a scale that holds `most`: rounded up to whole steps, never below the minimum. */
static uint32_t mb_scale_top(uint32_t most) {
    const uint32_t room = most / MB_HEADROOM_DEN * MB_HEADROOM_NUM;
    const uint32_t top = (room + MB_TICK_US - 1u) / MB_TICK_US * MB_TICK_US;

    return top > MB_SCALE_MIN_US ? top : MB_SCALE_MIN_US;
}

/* x of `us` on a scale from x0 (0) to x1 (top). */
static int mb_scale_x(uint32_t us, uint32_t top, int x0, int x1) {
    const uint32_t v = us < top ? us : top;

    return x0 + (int)((uint64_t)v * (uint32_t)(x1 - x0) / top);
}

/* One chart of plain bars, one per row, with its value after the bar. */
static void mb_bar_chart(const mb_graph_row_t *rows, unsigned n, int cpu, int y, uint32_t top) {
    char num[16];
    unsigned i;

    for (i = 0u; i < n; i++) {
        const uint32_t us = cpu ? rows[i].cpu_us : rows[i].frame_us;
        const int by = y + (int)i * MB_BAR_STEP;
        const int bx = mb_scale_x(us, top, MB_BAR_X0, MB_RIGHT);
        const uint16_t colour = cpu ? MB_CPU_COLOUR : MB_FRAME_COLOUR;

        pg_text((unsigned)MB_LEFT, (unsigned)(by - 1), PG_WHITE, rows[i].name);
        if (!rows[i].ran) {
            pg_text((unsigned)MB_BAR_X0, (unsigned)(by - 1), PG_GREY, "--");
            continue;
        }
        pg_rect(MB_BAR_X0, by, bx, by + MB_BAR_H - 1, colour);
        mb_ms_text(num, sizeof num, us);
        pg_text((unsigned)(bx + MB_VALUE_GAP), (unsigned)(by - 1), PG_GREY, num);
    }
}

/* A vertical line at `us` from y0 to y1, for the 60 and 30 frames per second marks. */
static void mb_vertical_mark(uint32_t us, uint32_t top, int y0, int y1, uint16_t colour) {
    const int x = mb_scale_x(us, top, MB_BAR_X0, MB_RIGHT);

    pg_rect(x, y0, x, y1, colour);
}

/* The millisecond scale at height y, under the bars. */
static void mb_bar_axis(uint32_t top, int y) {
    char num[16];
    uint32_t us;

    pg_rect(MB_BAR_X0, y, MB_RIGHT, y, PG_GREY);
    for (us = 0u; us <= top; us += MB_TICK_US) {
        const int x = mb_scale_x(us, top, MB_BAR_X0, MB_RIGHT);

        pg_rect(x, y, x, y + MB_TICK_LEN, PG_GREY);
        snprintf(num, sizeof num, "%lu", (unsigned long)(us / MB_US_PER_MS));
        pg_text((unsigned)(x - MB_TICK_TEXT_DX), (unsigned)(y + MB_TICK_TEXT_DY), PG_GREY, num);
    }
}

/* The largest SH-4 or frame time of the rows. */
static uint32_t mb_graph_most(const mb_graph_row_t *rows, unsigned n) {
    uint32_t most = 0u;
    unsigned i;

    for (i = 0u; i < n; i++) {
        if (rows[i].cpu_us > most) {
            most = rows[i].cpu_us;
        }
        if (rows[i].frame_us > most) {
            most = rows[i].frame_us;
        }
    }
    return most;
}

/* One scene's bars page: SH-4 time per frame above, whole frame time below, one scale. */
static void mb_graph_bars(const mb_graph_row_t *rows, unsigned n, const char *set_name) {
    const uint32_t top = mb_scale_top(mb_graph_most(rows, n));
    char title[PG_COLS + 1u];

    snprintf(title, sizeof title, "Time per frame, %s (ms)    A: next page", set_name);
    vid_clear(0, 0, 0);
    pg_text((unsigned)MB_LEFT, (unsigned)MB_TITLE_Y, PG_WHITE, title);
    pg_text((unsigned)MB_LEFT, (unsigned)MB_CPU_TITLE_Y, MB_CPU_COLOUR, "SH-4 time per frame");
    pg_text((unsigned)MB_LEFT, (unsigned)MB_FRAME_TITLE_Y, MB_FRAME_COLOUR, "Whole frame time");
    mb_bar_chart(rows, n, 1, MB_CPU_BARS_Y, top);
    mb_bar_chart(rows, n, 0, MB_FRAME_BARS_Y, top);
    mb_vertical_mark(MB_US_60FPS, top, MB_CPU_BARS_Y - MB_MARK_ABOVE, MB_AXIS_Y, MB_60FPS_COLOUR);
    mb_vertical_mark(MB_US_30FPS, top, MB_CPU_BARS_Y - MB_MARK_ABOVE, MB_AXIS_Y, MB_30FPS_COLOUR);
    mb_bar_axis(top, MB_AXIS_Y);
    pg_text((unsigned)MB_LEFT, (unsigned)MB_LINE_LABEL_Y, MB_60FPS_COLOUR, "| 16.7 ms: 60 fps");
    pg_text((unsigned)(MB_LEFT + MB_KEY_COL_W), (unsigned)MB_LINE_LABEL_Y, MB_30FPS_COLOUR,
            "| 33.3 ms: 30 fps");
    pg_text((unsigned)MB_LEFT, (unsigned)MB_KEY_Y, PG_GREY,
            "Quit: hold A+B+X+Y+Start, or wait for the end.");
}

/* ---- the text page ---- */

/* A sum of nanoseconds over the row's frames as microseconds per frame. */
static uint32_t mb_mean_us(const mb_result_t *r, uint64_t ns) {
    return r->frames ? (uint32_t)(ns / r->frames / MB_NS_PER_US) : 0u;
}

/* The same for the PVR's own times, over the frames that have them. */
static uint32_t mb_mean_pvr_us(const mb_result_t *r, uint64_t ns) {
    return r->pvr_frames ? (uint32_t)(ns / r->pvr_frames / MB_NS_PER_US) : 0u;
}

/* 1 when the TA reported a bad input (a record cut short, a strip of one or two vertices) or
   halted on a strip buffer switch. */
static int mb_ta_input_trouble(const sh4der_pvrx_ta_t *t) {
    return (t->n[SH4DER_PVRX_TA_INPUT_ERR] | t->n[SH4DER_PVRX_TA_STRIP]) != 0u;
}

/* The marks after a row's line, space-separated: ST stopped, TA lost part of its list, ER
   bad TA input or a strip halt, 10s cut at the time limit. A stopped row is never also cut. */
static void mb_row_marks(const mb_result_t *r, char *out, size_t size) {
    snprintf(out, size, "%s%s%s%s", r->stalled ? "ST " : "",
             sh4der_pvrx_ta_overflow(&r->ta) ? "TA " : "",
             mb_ta_input_trouble(&r->ta) ? "ER " : "", r->capped ? "10s" : "");
}

static void mb_results_line(const char *row, const char *set, const mb_result_t *r) {
    const uint32_t frame_us = mb_mean_pvr_us(r, r->frame_ns);
    const uint32_t fps10 = frame_us ? MB_US_PER_S * MB_TENTHS / frame_us : 0u;
    char cpu[16];
    char wait[16];
    char render[16];
    char frame[16];
    char fps[16];
    char marks[24];

    mb_row_marks(r, marks, sizeof marks);
    if (r->frames == 0u) {
        pg_say("%-14s %-11s %5s %5s %5s %5s %4s %s", row, set, "--", "--", "--", "--", "--",
               marks);
        return;
    }
    mb_ms_text(cpu, sizeof cpu, mb_mean_us(r, r->cpu_ns));
    mb_ms_text(wait, sizeof wait, mb_mean_us(r, r->wait_ns));
    mb_ms_text(render, sizeof render, mb_mean_pvr_us(r, r->render_ns));
    mb_ms_text(frame, sizeof frame, frame_us);
    snprintf(fps, sizeof fps, "%lu.%lu", (unsigned long)(fps10 / MB_TENTHS),
             (unsigned long)(fps10 % MB_TENTHS));
    pg_say("%-14s %-11s %5s %5s %5s %5s %4s %s", row, set, cpu, wait, render, frame, fps,
           marks);
}

/* The table, one line per row and scene, and the key to its marks. */
static void mb_results_text(const mb_table_t *t) {
    unsigned s;
    unsigned row;

    pg_say("%s %s, frames %s, strip length %d", PG_PREFIX, MB_STRING(MB_TAG), mb_mode_name(),
           MB_STRIP_LEN);
    pg_say("Tile lists: opaque %d words, %d extra sets.", MB_OPB_OP_WORDS, MB_OPB_OVERFLOW);
    pg_say("Times are ms per frame, averaged over the measured frames.");
    pg_say("");
    pg_say("%-14s %-11s %5s %5s %5s %5s %4s", "Row", "Scene", "SH-4", "Wait", "Rendr",
           "Frame", "FPS");
    for (s = 0u; s < t->sets; s++) {
        for (row = 0u; row < t->rows; row++) {
            mb_results_line(t->row_names[row], t->set_names[s], &t->results[s * t->rows + row]);
        }
    }
    pg_say("");
    pg_say("Rendr: the PVR's render time. --: no measured frames.");
    pg_say("TA: the TA ran out of room; the end of that row's list was lost.");
    pg_say("ER: the TA reported a bad input or a strip halt.");
    pg_say("ST: stopped; the PVR did not take a frame within %lu ms.",
           (unsigned long)(SH4DER_PVRX_WAIT_US / MB_US_PER_MS));
    pg_say("10s: cut short at %u s.", (unsigned)(MB_ROW_MAX_MS / MB_MS_PER_S));
    pg_say("Waits for the PVR that timed out: %lu.", sh4der_pvrx_wait_timeouts());
}

/* ---- showing the pages ---- */

static uint32_t mb_pad_buttons(void) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;

    return st ? st->buttons : 0u;
}

/* One scene's rows as the bars see them. */
static void mb_graph_rows(const mb_table_t *t, unsigned set, mb_graph_row_t *g) {
    unsigned row;

    for (row = 0u; row < t->rows; row++) {
        const mb_result_t *r = &t->results[set * t->rows + row];

        g[row].name = t->row_names[row];
        g[row].cpu_us = mb_mean_us(r, r->cpu_ns);
        g[row].frame_us = mb_mean_pvr_us(r, r->frame_ns);
        g[row].ran = r->frames != 0u;
    }
}

static void mb_results_page(const mb_table_t *t, unsigned page) {
    const unsigned text_pages = pg_pages();
    mb_graph_row_t g[MB_ROWS_MAX];
    unsigned set;

    if (page < text_pages) {
        pg_draw(page, t->title, "next");
        return;
    }
    set = page - text_pages;
    mb_graph_rows(t, set, g);
    mb_graph_bars(g, t->rows, t->set_names[set]);
}

/* The pages until A + B + X + Y + Start or MB_RESULTS_HOLD_MS; A shows the next page. Call it
   after mb_end, with the PVR shut down. A quit during the rows is cleared first, so the pages
   still show and the buttons dismiss them. */
static void mb_results_show(const mb_table_t *t) {
    unsigned page = 0u;
    unsigned pages;
    uint32_t held = mb_pad_buttons();
    uint32_t step;

    mb_quit = 0u;

    if (t->rows > MB_ROWS_MAX || t->sets > MB_SETS_MAX) {
        printf("%s: the results do not fit the pages\n", PG_PREFIX);
        return;
    }
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
    pg_extra_pages = t->sets;
    pages = pg_pages() + t->sets;
    mb_results_page(t, page);
    for (step = 0u; step < MB_RESULTS_HOLD_MS / MB_RESULTS_POLL_MS && !mb_quit; step++) {
        const uint32_t now = mb_pad_buttons();

        thd_sleep(MB_RESULTS_POLL_MS);
        if ((now & ~held) & CONT_A) {
            page = (page + 1u) % pages;
            mb_results_page(t, page);
        }
        held = now;
    }
}

#endif /* MB_RESULTS_H */
