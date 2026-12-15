/* SH4DER-PVR: packed normals against float normals, in milliseconds a frame, warm and cold.
   demo/psm/normbench/normbench_spike.c (rows and their check: normbench_rows.h; host check: test/normbench_test.c)
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS.

   What it decides: whether lighting a mesh from packed normals (one light and four lights, KOSMOS Maths's ksma_normal_*) is faster
   than the float loops the demos run now, in milliseconds a frame, warm and cold.

   One autorun, no PVR, then result pages (A / B turn the pages; A held 2 s on the last page goes to the menu; Start on
   the last page runs it again). Two meshes: 1,465 vertices (the hero) and 8,192 (the corner-shading scene's size). Each of six rows is
   timed over the whole mesh, REPS runs a mode: WARM (the run before it just ran: its data is where the cache left it) and COLD (a 64 KB
   read first, so the operand cache holds nothing of the row). The figure is the fastest run's time (the mean is kept beside it: a timer
   tick lands in some runs). After a row's runs its last output is checked against the exact answer worked in double (and, for the packed
   rows, against the plain-code version of the same routine); a row that is off by more than 1 of 255 has its time VOID and not reported.

   No assembly, no music. Nothing here is kept until its rows are in wiki/hardware/ (one console, one run). */

#include <kos.h>
#include "sh4der_reset.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_suite.h"

#include "normbench_rows.h"

KOS_INIT_FLAGS(INIT_DEFAULT);

#ifndef NB_TAG
#define NB_TAG normbench
#endif
#define NB_STR_(x) #x
#define NB_STR(x)  NB_STR_(x)

#define PG_PREFIX "normbench"
#define PG_LINES_MAX 160u
#include "sh4der_page.h"
#define say pg_say

static sh4der_fault_crumbs_t crumbs;

#define REPS      80u       /* runs a mode; the first SKIP are not counted */
#define SKIP      4u
#define N_MESH    2u
#define FLUSH_B   65536u

static const unsigned mesh_n[N_MESH] = { 1465u, 8192u };

static inline uint64_t ns_now(void) {
    const uint64_t n = timer_ns_gettime64();
    return n - n / 1000000000ull * 2502400ull;           /* the timer's drift, as the other spikes correct it */
}

static uint8_t junk[FLUSH_B] __attribute__((aligned(32)));
static volatile uint32_t junk_sink;

static __attribute__((noinline)) void flush_cache(void) {
    uint32_t s = 0u;
    unsigned i;

    for (i = 0u; i < FLUSH_B; i += 32u) s += junk[i];
    junk_sink = s;
}

typedef struct res {
    uint32_t min_ns, mean_ns;
    int worst;                          /* the worst byte difference after the runs */
    int ok;
} res_t;

static res_t res[N_MESH][2][NB_ROWS];   /* [mesh][0 warm, 1 cold][row] */

static void measure(unsigned m, unsigned mode, unsigned r) {
    const unsigned n = mesh_n[m];
    uint64_t sum = 0u, best = ~(uint64_t)0u;
    unsigned rep, counted = 0u;
    res_t *o = &res[m][mode][r];

    nb_rows[r].run(n);                  /* the first run is never timed: the code and the first line are read */
    for (rep = 0u; rep < REPS; rep++) {
        uint64_t t0, t1;

        sh4der_fault_beat(&crumbs);
        if (mode) flush_cache();
        t0 = ns_now();
        nb_rows[r].run(n);
        t1 = ns_now();
        if (rep >= SKIP) { const uint64_t d = t1 - t0; sum += d; counted++; if (d < best) best = d; }
    }
    o->min_ns = (uint32_t)best;
    o->mean_ns = (uint32_t)(sum / counted);
    o->worst = nb_check(r, n);
    o->ok = o->worst <= 1;
}

static int fault_done;

static void run_all(void) {
    unsigned m, mode, r;

    if (!fault_done) { fault_done = 1; sh4der_fault_init(&crumbs); }
    nb_build();
    for (m = 0u; m < N_MESH; m++)
        for (mode = 0u; mode < 2u; mode++)
            for (r = 0u; r < NB_ROWS; r++) measure(m, mode, r);
}

/* ---- the pages ---- */
#define T10(ns) (unsigned)((ns) / 1000u), (unsigned)(((ns) % 1000u) / 100u)           /* ns as us with one decimal */

static void row_line(unsigned m, unsigned mode, unsigned r) {
    const res_t *o = &res[m][mode][r];

    if (!o->ok) say("%-18s VOID: a byte is off by %d", nb_rows[r].name, o->worst);
    else say("%-18s %5u.%u us %4u ns/v (mean %u.%u)", nb_rows[r].name, T10(o->min_ns), o->min_ns / mesh_n[m], T10(o->mean_ns));
}

/* The rows of one mesh and mode. */
static void table(unsigned m, unsigned mode) {
    unsigned r;

    say("%u VERTICES, %s (fastest run of the mesh)", mesh_n[m], mode ? "COLD" : "WARM");
    for (r = 0u; r < NB_ROWS; r++) row_line(m, mode, r);
}

/* One cell of the gain table: how much faster row b is than row a, in ms a frame, signed (+ faster). */
static void gain_cell(char *out, size_t size, unsigned m, unsigned mode, unsigned a, unsigned b, unsigned *big, unsigned *slower) {
    const res_t *ra = &res[m][mode][a], *rb = &res[m][mode][b];
    int64_t d;

    if (!ra->ok || !rb->ok) { snprintf(out, size, " VOID  "); return; }
    d = (int64_t)ra->min_ns - (int64_t)rb->min_ns;
    if (d >= 200000) (*big)++;
    if (d < 0) (*slower)++;
    snprintf(out, size, "%c%u.%03u ", d < 0 ? '-' : '+', (unsigned)((d < 0 ? -d : d) / 1000000), (unsigned)(((d < 0 ? -d : d) % 1000000) / 1000));
}

static void gain_row(const char *name, unsigned a, unsigned b, unsigned *big, unsigned *slower) {
    char c[4][12];
    unsigned m, mode;

    for (m = 0u; m < N_MESH; m++)
        for (mode = 0u; mode < 2u; mode++) gain_cell(c[m * 2u + mode], sizeof c[0], m, mode, a, b, big, slower);
    say("%-10s %s %s %s %s", name, c[0], c[1], c[2], c[3]);
}

static void report(void) {
    unsigned m, mode, r, bad = 0u, big = 0u, slower = 0u;

    pg_nlines = 0; pg_nplots = 0;
    for (m = 0u; m < N_MESH; m++)
        for (mode = 0u; mode < 2u; mode++)
            for (r = 0u; r < NB_ROWS; r++) bad += !res[m][mode][r].ok;
    say("NORMBENCH: PACKED NORMALS AGAINST FLOAT NORMALS");
    say("Decides: is lighting a mesh from packed normals (one light,");
    say("four lights) faster than our float loops, in ms a frame,");
    say("warm and cold? One console, one run. Build %s.", NB_STR(NB_TAG));
    say("Check: bytes against the exact answer; off by over 1 = VOID.");
    say("F1 truncates as the hero does. COLD: a 64 KB read first.");
    table(0u, 0u);
    table(0u, 1u);
    say("rows that failed their check: %u of %u", bad, (unsigned)(N_MESH * 2u * NB_ROWS));
    pg_break();

    table(1u, 0u);
    table(1u, 1u);
    {
        say("IN MS A FRAME (+ faster, - slower; under 0.2 is not worth it)");
        say("               1465 warm 1465 cold 8192 warm 8192 cold");
        gain_row("P1 v F1", 0u, 1u, &big, &slower);
        gain_row("O1 v F1", 0u, 2u, &big, &slower);
        gain_row("P4 v F4", 3u, 5u, &big, &slower);
        gain_row("P4 v F4F", 4u, 5u, &big, &slower);
        say("gains of 0.2 ms or more: %u of 16 cells; slower: %u", big, slower);
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    unsigned page = 0u, pages, prev = 0u;
    int redraw = 1;

    (void)pg_plot; (void)pg_series; (void)pg_point; (void)pg_text; (void)suite_tick;
    suite_init();
    sh4der_reset_install();
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
    run_all();
    report();
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
        const unsigned now = st ? st->buttons : 0u;

        sh4der_fault_beat(&crumbs);
        pages = pg_pages();
        if ((now & CONT_START) && !(prev & CONT_START) && page % pages == pages - 1u) {
            run_all();
            report();
            page = 0u; redraw = 1;
        } else if (suite_page(now, &page, pages)) {
            redraw = 1;
        }
        if (redraw) {
            pg_draw(page % pages, "NORMBENCH", suite_keys_text("A/B pages, Start on last: rerun"));
            redraw = 0;
        }
        prev = now;
        thd_sleep(16);
    }
    return 0;
}
