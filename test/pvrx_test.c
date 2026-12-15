/* SH4DER-PVR

   test/pvrx_test.c
   Copyright (c) 2026 Jilted Valkyrie

   Host check of pvrx's pure parts: the wait's count compare across a wrap; the
   download's alignment test, rounding and the two address words (the values the
   console ran with); the TA counters' difference across a wrap, the overflow
   flag and the any flag; the OPB events at a buffer switch counted apart from
   real overflows (register values read on the console); the revision table
   (our console's reads give 2.42); the clip's tiles from pixels, its eight
   words and its refusals; the dummy triangle has area by the guard and lies
   off the screen's left edge; the wait
   guard over made-up begin, wait and finish sequences with a made-up clock, and
   its overlay line. The Dreamcast side (the hooks, the registers) is not run here.
*/

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../include/sh4der_pvrx.h"

static int fail(const char *msg) {
    fprintf(stderr, "FAIL %s\n", msg);
    return 1;
}

static int wait_count(void) {
    if (sh4der_pvrx_wait_behind(0u, 0u)) return fail("nothing finished, still waiting");
    if (!sh4der_pvrx_wait_behind(0u, 1u)) return fail("one scene finished, none seen: not waiting");
    if (sh4der_pvrx_wait_behind(3u, 3u)) return fail("all seen, still waiting");
    if (sh4der_pvrx_wait_behind(4u, 3u)) return fail("one more seen than wanted (a resync), still waiting");
    if (!sh4der_pvrx_wait_behind(0xffffffffu, 0u)) return fail("the count wrapped: want is one ahead, not waiting");
    if (sh4der_pvrx_wait_behind(1u, 0xffffffffu)) return fail("the count wrapped: seen is two ahead, still waiting");
    return 0;
}

/* A made-up frame of the guard: optionally a wait inside the scene, then the finish and a wait between scenes. */
static void frame_(sh4der_pvrx_guard_t *g, int wait_inside, uint32_t wait_us, int r) {
    sh4der_pvrx_guard_begin(g);
    if (wait_inside && !sh4der_pvrx_guard_ready(g)) { /* refused: no wait */ }
    sh4der_pvrx_guard_finish(g);
    if (sh4der_pvrx_guard_ready(g)) sh4der_pvrx_guard_waited(g, wait_us, r);
}

static int wait_guard(void) {
    sh4der_pvrx_guard_t g;
    sh4der_pvrx_frame_t f;
    char line[SH4DER_PVRX_LINE];
    uint64_t now = 5000000u;

    memset(&g, 0, sizeof g);
    if (!sh4der_pvrx_guard_ready(&g)) return fail("guard: a wait with no scene ever begun is refused");
    if (sh4der_pvrx_guard_frame(&g, now, &f) || f.frame_us != 0u) return fail("guard: the first check is clean, frame 0");

    frame_(&g, 0, 400u, 0); now += 16700u;
    if (sh4der_pvrx_guard_frame(&g, now, &f)) return fail("guard: a good frame reads bad");
    if (f.frame_us != 16700u || f.waits != 1u || f.wait_us != 400u || f.misuse || f.open)
        return fail("guard: a good frame's counts");
    if (sh4der_pvrx_frame_line(&f, line) || strcmp(line, "waits ok 0.4 of 16.7 ms") != 0)
        return fail("guard: the good frame's line");

    sh4der_pvrx_guard_begin(&g);
    if (sh4der_pvrx_guard_ready(&g)) return fail("guard: a wait for ready inside a scene is let through");
    if (sh4der_pvrx_guard_ready(&g)) return fail("guard: a second wait inside the scene is let through");
    sh4der_pvrx_guard_finish(&g);
    if (!sh4der_pvrx_guard_ready(&g)) return fail("guard: a wait after the finish is refused");
    sh4der_pvrx_guard_waited(&g, 100500u, -1);
    sh4der_pvrx_guard_waited(&g, 20000u, 0);
    now += 140000u;
    if (!sh4der_pvrx_guard_frame(&g, now, &f)) return fail("guard: a bad frame reads good");
    if (f.misuse != 2u || f.timeouts != 1u || f.slow != 2u || f.waits != 2u || f.wait_us != 120500u
        || f.misuse_total != 2u || f.timeouts_total != 1u)
        return fail("guard: the bad frame's counts");
    if (!sh4der_pvrx_frame_line(&f, line) || strcmp(line, "waits: 2 in a scene 1 timed out 2 slow") != 0)
        return fail("guard: the bad frame's line");
    if (sh4der_pvrx_guard_frame(&g, now + 16000u, &f) || f.misuse || f.misuse_total != 2u)
        return fail("guard: the counts carry over to the next frame");

    if (sh4der_pvrx_guard_ready(&g) != 1 || g.waits != 3u) return fail("guard: the frame check changed a count");
    if (g.slow != 2u || g.wait_us != 120900u) return fail("guard: the totals before a wait of exactly the slow limit");
    sh4der_pvrx_guard_waited(&g, SH4DER_PVRX_WAIT_SLOW_US, 0);
    if (g.slow != 2u) return fail("guard: a wait of exactly the slow limit is slow");

    /* a plain pvr_scene_finish the guard did not see: the next begin finds the scene open */
    sh4der_pvrx_guard_begin(&g);
    if (sh4der_pvrx_guard_begin(&g)) return fail("guard: a begin over an open scene reads right");
    if (g.unfinished != 1u || !g.untracked) return fail("guard: the unseen end is not counted");
    if (!sh4der_pvrx_guard_ready(&g)) return fail("guard: after an unseen end it still refuses");
    if (!sh4der_pvrx_guard_frame(&g, now + 32000u, &f) || f.unfinished != 1u || !f.untracked || !f.open)
        return fail("guard: the frame does not show the unseen end");
    if (!sh4der_pvrx_frame_line(&f, line) || strcmp(line, "waits: a scene ended unseen") != 0)
        return fail("guard: the unseen end's line");
    sh4der_pvrx_guard_finish(&g);
    if (sh4der_pvrx_guard_frame(&g, now + 48000u, &f) || !sh4der_pvrx_frame_line(&f, line))
        return fail("guard: once off, the line keeps saying so");

    /* many frames through a clock that wraps its 32-bit microseconds */
    memset(&g, 0, sizeof g);
    now = 0xffff0000u;
    sh4der_pvrx_guard_frame(&g, now, &f);
    {
        unsigned i;

        for (i = 0; i < 600u; i++) {
            frame_(&g, (i % 100u) == 7u, 300u, 0);
            now += 16667u;
            sh4der_pvrx_guard_frame(&g, now, &f);
            if (f.frame_us != 16667u || f.waits != 1u || f.misuse != ((i % 100u) == 7u)) return fail("guard: a run");
        }
    }
    if (g.misuse != 6u || g.begins != 600u || g.unfinished) return fail("guard: the run's totals");

    {   /* the line never passes its size, with the largest counts */
        sh4der_pvrx_frame_t big;

        memset(&big, 0, sizeof big);
        big.misuse = big.timeouts = big.slow = 0xffffffffu;
        memset(line, 'x', sizeof line);
        sh4der_pvrx_frame_line(&big, line);
        if (strlen(line) >= SH4DER_PVRX_LINE) return fail("guard: the line passes its size");
        memset(&big, 0, sizeof big);
        big.wait_us = 0xffffffffu; big.frame_us = 0xffffffffu;
        sh4der_pvrx_frame_line(&big, line);
        if (strcmp(line, "waits ok 4294967.2 of 4294967.2 ms") != 0) return fail("guard: the largest times");
        big.wait_us = 0u; big.frame_us = 99u;
        sh4der_pvrx_frame_line(&big, line);
        if (strcmp(line, "waits ok 0.0 of 0.0 ms") != 0) return fail("guard: times under a tenth of a millisecond");
    }
    return 0;
}

static int dma_words(void) {
    static uint8_t buf[256];
    const uintptr_t base = ((uintptr_t)buf + 31u) & ~(uintptr_t)31u;
    uint32_t n;

    if (!sh4der_pvrx_dma_ok((const void *)base, 32u)) return fail("an aligned 32-byte copy refused");
    if (!sh4der_pvrx_dma_ok((const void *)base, 131072u)) return fail("an aligned 128 KB copy refused");
    if (sh4der_pvrx_dma_ok((const void *)(base + 4u), 32u)) return fail("a destination 4 bytes off taken");
    if (sh4der_pvrx_dma_ok((const void *)(base + 16u), 32u)) return fail("a destination 16 bytes off taken");
    if (sh4der_pvrx_dma_ok((const void *)base, 0u)) return fail("a copy of nothing taken");
    if (sh4der_pvrx_dma_ok((const void *)base, 48u)) return fail("a length that is not whole units taken");
    if (sh4der_pvrx_dma_ok(NULL, 32u)) return fail("no destination taken");
    for (n = 0u; n < 200u; n++) {
        const uint32_t r = sh4der_pvrx_dma_round(n);

        if (r < n || r - n > 31u || (r & 31u)) return fail("round is not the next whole unit");
    }
    if (sh4der_pvrx_dma_round(32768u) != 32768u) return fail("a whole length changed by round");
    /* a KallistiOS texture pointer (0xa5xxxxxx) in the two forms the console ran with */
    if (sh4der_pvrx_dma_src(0xa5123460u, SH4DER_PVRX_AREA_64) != 0x04123460u) return fail("64-bit area word");
    if (sh4der_pvrx_dma_src(0xa5123460u, SH4DER_PVRX_AREA_32) != 0x05123460u) return fail("32-bit area word");
    if (sh4der_pvrx_dma_src(0x00fffffeu, 7) != 0x04fffffeu) return fail("an unknown area is not the 64-bit one");
    /* a RAM pointer (0x8cxxxxxx): segment bits and the low five bits off */
    if (sh4der_pvrx_dma_dst(0x8c0456e0u) != 0x0c0456e0u) return fail("RAM word");
    if (sh4der_pvrx_dma_dst(0x8c0456ffu) != 0x0c0456e0u) return fail("RAM word keeps low bits");
    return 0;
}

static int ta_counts(void) {
    sh4der_pvrx_ta_t base, now, d;
    unsigned i;

    memset(&base, 0, sizeof base); memset(&now, 0, sizeof now);
    sh4der_pvrx_ta_since(&now, &base, &d);
    if (sh4der_pvrx_ta_overflow(&d) || sh4der_pvrx_ta_any(&d)) return fail("no events, a flag set");
    for (i = 0; i < SH4DER_PVRX_TA_EVENTS; i++) {
        /* out of room: the vertex buffer, the bin pool, the input queue. The ISP's sort cache filling loses nothing. */
        const int want = i == SH4DER_PVRX_TA_PARAM || i == SH4DER_PVRX_TA_OPB || i == SH4DER_PVRX_TA_INPUT_OVERFLOW;

        memset(&base, 0, sizeof base); memset(&now, 0, sizeof now);
        base.n[i] = 0xfffffffeu; now.n[i] = 3u;                  /* five events across the wrap */
        sh4der_pvrx_ta_since(&now, &base, &d);
        if (d.n[i] != 5u) return fail("difference across a wrap");
        if (!sh4der_pvrx_ta_any(&d)) return fail("an event, the any flag clear");
        if (sh4der_pvrx_ta_overflow(&d) != want) return fail("overflow flag for the wrong events");
        base = now;                                              /* the next frame: quiet again */
        sh4der_pvrx_ta_since(&now, &base, &d);
        if (sh4der_pvrx_ta_any(&d)) return fail("a quiet frame after a base, a flag set");
    }
    if (SH4DER_PVRX_TA_EVENTS != 6) return fail("six events, 0x0200 to 0x0205");
    return 0;
}

/* The OPB events at a buffer switch, with register values read on the console, against real
   overflows: only the real ones are counted, the switch events go to their own count. */
static int ta_switch(void) {
    /* Switch back to set 0 with a spare area (KallistiOS's defaults): POS << 2 is set 0's INIT,
       and the vertex position is at set 0's start. */
    const sh4der_pvrx_ta_regs_t to_set0 = { 0x00022580u, 0x00089600u, 0x00000000u, 0x00000000u };
    /* Switch to set 1 with no spare area (overflow count 0): POS << 2 is INIT, which is END. */
    const sh4der_pvrx_ta_regs_t to_set1 = { 0x001241a0u, 0x00490680u, 0x00400000u, 0x00400000u };
    /* A real overflow: blocks taken up to set 0's END (0x0a5800), vertices taken. */
    const sh4der_pvrx_ta_regs_t full = { 0x00029600u, 0x00089600u, 0x00001234u, 0x00000000u };
    /* A real overflow with no spare area: no block could be taken, but vertices were. */
    const sh4der_pvrx_ta_regs_t full_no_spare = { 0x001241a0u, 0x00490680u, 0x00400040u,
                                                  0x00400000u };
    /* Blocks taken but no vertex yet cannot be a switch either. */
    const sh4der_pvrx_ta_regs_t blocks_only = { 0x00022590u, 0x00089600u, 0x00000000u,
                                                0x00000000u };
    const sh4der_pvrx_ta_regs_t zero = { 0u, 0u, 0u, 0u };
    sh4der_pvrx_ta_t t = { { 0u } };
    uint32_t switches = 0u;

    if (!sh4der_pvrx_ta_opb_at_switch(&to_set0)) return fail("switch to set 0 not seen");
    if (!sh4der_pvrx_ta_opb_at_switch(&to_set1)) return fail("switch with no spare area not seen");
    if (sh4der_pvrx_ta_opb_at_switch(&full)) return fail("a full spare area taken for a switch");
    if (sh4der_pvrx_ta_opb_at_switch(&full_no_spare))
        return fail("an overflow with vertices taken, read as a switch");
    if (sh4der_pvrx_ta_opb_at_switch(&blocks_only)) return fail("blocks taken, read as a switch");

    if (sh4der_pvrx_ta_count(&t, &switches, SH4DER_PVRX_TA_OPB, &to_set0) != 0)
        return fail("a switch event counted");
    if (sh4der_pvrx_ta_count(&t, &switches, SH4DER_PVRX_TA_OPB, &to_set1) != 0)
        return fail("a switch event with no spare area counted");
    if (sh4der_pvrx_ta_count(&t, &switches, SH4DER_PVRX_TA_OPB, &full) != 1)
        return fail("a real overflow left out");
    if (sh4der_pvrx_ta_count(&t, &switches, SH4DER_PVRX_TA_OPB, &full_no_spare) != 1)
        return fail("a real overflow with no spare area left out");
    if (t.n[SH4DER_PVRX_TA_OPB] != 2u) return fail("OPB count is not the two real overflows");
    if (switches != 2u) return fail("switch count is not the two switch events");

    /* The other events are counted whatever the registers say: the handler reads none for them. */
    if (sh4der_pvrx_ta_count(&t, &switches, SH4DER_PVRX_TA_PARAM, &zero) != 1)
        return fail("a vertex buffer overflow left out");
    if (t.n[SH4DER_PVRX_TA_PARAM] != 1u || switches != 2u)
        return fail("PARAM counted in the wrong place");
    if (sh4der_pvrx_ta_count(&t, &switches, SH4DER_PVRX_TA_EVENTS, &full) != 0)
        return fail("an event past the six counted");
    if (!sh4der_pvrx_ta_overflow(&t)) return fail("real overflows, the overflow flag clear");
    return 0;
}

static int revision(void) {
    if (strcmp(sh4der_pvrx_revision_name(0x0011u, 0x0bu), "2.42")) return fail("our console's reads are not 2.42");
    if (strcmp(sh4der_pvrx_revision_name(0x17fd0011u, 0xffffff0bu), "2.42")) return fail("the high bits count");
    if (strcmp(sh4der_pvrx_revision_name(0x0001u, 0x02u), "1.5")) return fail("1.5");
    if (strcmp(sh4der_pvrx_revision_name(0x0011u, 0x08u), "2.2")) return fail("2.2");
    if (strcmp(sh4der_pvrx_revision_name(0x0011u, 0x09u), "2.3")) return fail("2.3");
    if (strcmp(sh4der_pvrx_revision_name(0x0011u, 0x0au), "2.4 or 2.41")) return fail("2.4");
    if (strcmp(sh4der_pvrx_revision_name(0x0011u, 0x0cu), "unknown")) return fail("an unlisted bus revision named");
    if (strcmp(sh4der_pvrx_revision_name(0x0001u, 0x0bu), "unknown")) return fail("a 1.5 core with a 2.42 bus named");
    if (strcmp(sh4der_pvrx_revision_name(0x0012u, 0x0bu), "unknown")) return fail("an unlisted core named");
    return 0;
}

static int clip(void) {
    uint32_t cmd[8];
    unsigned t[4];
    float v[3][3];
    unsigned i;

    /* the two halves of a 640 x 480 screen, as the spike cut them: tiles 0..9 and 10..19, rows 0..14 */
    if (!sh4der_pvrx_clip_tiles(0u, 0u, 320u, 480u, t) || t[0] != 0u || t[1] != 0u || t[2] != 9u || t[3] != 14u) return fail("left half tiles");
    if (!sh4der_pvrx_clip_tiles(320u, 0u, 640u, 480u, t) || t[0] != 10u || t[1] != 0u || t[2] != 19u || t[3] != 14u) return fail("right half tiles");
    if (!sh4der_pvrx_clip_tiles(33u, 31u, 34u, 33u, t) || t[0] != 1u || t[1] != 0u || t[2] != 1u || t[3] != 1u) return fail("a small rectangle's tiles");
    if (sh4der_pvrx_clip_tiles(10u, 0u, 10u, 5u, t) || sh4der_pvrx_clip_tiles(0u, 9u, 5u, 3u, t)) return fail("an empty rectangle has tiles");

    memset(cmd, 0xee, sizeof cmd);
    if (!sh4der_pvrx_clip_cmd(cmd, 10u, 0u, 19u, 14u, 20u, 15u)) return fail("the right half refused");
    if (cmd[0] != 0x20000000u || cmd[1] || cmd[2] || cmd[3] || cmd[4] != 10u || cmd[5] != 0u || cmd[6] != 19u || cmd[7] != 14u) return fail("clip words");
    memset(cmd, 0xee, sizeof cmd);
    if (sh4der_pvrx_clip_cmd(cmd, 0u, 0u, 20u, 14u, 20u, 15u)) return fail("a clip past the last column taken");
    if (sh4der_pvrx_clip_cmd(cmd, 0u, 0u, 19u, 15u, 20u, 15u)) return fail("a clip past the last row taken");
    if (sh4der_pvrx_clip_cmd(cmd, 5u, 0u, 4u, 14u, 20u, 15u)) return fail("a clip turned round in x taken");
    if (sh4der_pvrx_clip_cmd(cmd, 0u, 7u, 19u, 6u, 20u, 15u)) return fail("a clip turned round in y taken");
    for (i = 0; i < 8u; i++) if (cmd[i] != 0xeeeeeeeeu) return fail("a refused clip wrote its words");
    if (!sh4der_pvrx_clip_cmd(cmd, 3u, 4u, 3u, 4u, 20u, 15u)) return fail("a one-tile clip refused");

    if (!sh4der_pvrx_clip_dummy(v)) return fail("the dummy triangle has no area");
    for (i = 0; i < 3u; i++) {
        if (!(v[i][0] < 0.0f)) return fail("the dummy triangle reaches the screen");
        if (!(v[i][2] > 0.0f)) return fail("the dummy triangle's 1 / w is not positive");
    }
    {   /* twice its area: 32 x 32 pixels */
        const float a2 = fabsf((v[1][0] - v[0][0]) * (v[2][1] - v[0][1]) - (v[1][1] - v[0][1]) * (v[2][0] - v[0][0]));

        if (fabsf(a2 - 1024.0f) > 0.01f) return fail("the dummy triangle is not the spike's");
    }
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    int bad = 0;

    bad += wait_count();
    bad += wait_guard();
    bad += dma_words();
    bad += ta_counts();
    bad += ta_switch();
    bad += revision();
    bad += clip();
    if (bad) return 1;
    printf("pvrx_test OK\n");
    return 0;
}
