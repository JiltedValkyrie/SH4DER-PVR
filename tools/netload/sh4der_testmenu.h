/* SH4DER-PVR: a menu of a test program's own tests, with a button chord that returns to it.
   tools/netload/sh4der_testmenu.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: KallistiOS, sh4der_page.h included first.
   Wiki: wiki/methods/network-test-kit.md

   What it is. A test program with several tests (rows, modes, cases) lists them on one page. The
   player picks one with the D-pad and runs it with Start. Holding A, B, X and Y together stops
   the running test at its next frame and returns to the menu, from any test and from a result
   page. The first entry runs every test.

   How to use it.
   1. Include sh4der_page.h, then this file.
   2. In every frame loop of a test, call tm_poll(). It returns 1 once the chord was held; the
      loop then ends its test early, cleans up what it started, and returns.
   3. After the PVR is shut down and the video mode is 640 x 480 with pg_init() called, call
      tm_menu(title, names, count, poll). names[0] is the "run everything" entry. poll, if not
      NULL, runs every 16 ms in the menu (the network loader's safe point). It returns the entry
      chosen, and clears the stop.
   4. On a result page, call tm_chord(buttons): when it is 1, go back to the menu. Start reruns
      the same entry. */

#ifndef SH4DER_TESTMENU_H
#define SH4DER_TESTMENU_H

#include <stdint.h>
#include <stdio.h>
#include <kos.h>

#define TM_CHORD  (CONT_A | CONT_B | CONT_X | CONT_Y)
#define TM_ENTRIES_MAX 32u

static int tm_stop;

static inline uint32_t tm_buttons(void) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *pad = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;

    return pad ? pad->buttons : 0u;
}

static inline int tm_chord(uint32_t buttons) {
    return (buttons & TM_CHORD) == TM_CHORD;
}

/* 1 once the chord was held; stays 1 until tm_menu clears it. */
static inline int tm_poll(void) {
    if (tm_chord(tm_buttons()))
        tm_stop = 1;
    return tm_stop;
}

static inline void tm_draw(const char *title, const char *const *names, unsigned count,
                           unsigned sel) {
    unsigned i;

    pg_nlines = 0u;
    for (i = 0u; i < count && pg_nlines < PG_LINES_MAX; i++)
        snprintf(pg_lines[pg_nlines++], PG_COLS + 1u, "%c %s", i == sel ? '>' : ' ', names[i]);
    if (pg_nlines + 2u < PG_LINES_MAX) {
        pg_nlines++;
        snprintf(pg_lines[pg_nlines++], PG_COLS + 1u,
                 "A+B+X+Y together: stop a test, back here");
    }
    pg_draw(0u, title, "Up/Down, Start: run");
}

static inline unsigned tm_menu(const char *title, const char *const *names, unsigned count,
                               void (*poll)(void)) {
    unsigned sel = 0u;
    uint32_t prev = tm_buttons();
    int redraw = 1;

    tm_stop = 0;
    for (;;) {
        const uint32_t now = tm_buttons();
        const uint32_t edge = now & ~prev;

        if (poll)
            poll();
        if ((edge & CONT_DPAD_DOWN) && sel + 1u < count) {
            sel++;
            redraw = 1;
        }
        if ((edge & CONT_DPAD_UP) && sel > 0u) {
            sel--;
            redraw = 1;
        }
        if ((edge & CONT_START) && !tm_chord(now))
            break;
        if (redraw) {
            tm_draw(title, names, count, sel);
            redraw = 0;
        }
        prev = now;
        thd_sleep(16);
    }
    tm_stop = 0;
    return sel;
}

#endif /* SH4DER_TESTMENU_H */
