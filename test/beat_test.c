/* SH4DER-PVR: beat helper test

   test/beat_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_beat.h against the same sums in double precision: the time of a byte of a track; the beat,
   phase, bar and beat in the bar at times across a whole song, before the first beat too; the pulse's ends and its fall;
   the step that moves once per beat without going back or jumping; the refused settings.
*/

#include <math.h>
#include <stdio.h>
#include "../include/sh4der_beat.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void refused(void) {
    sh4der_beat_t b = { 1.0f, 2.0f, 3.0f, 4.0f, 5u };

    CHECK(!sh4der_beat_init(&b, 0.0f, 0.0f, 4u));
    CHECK(!sh4der_beat_init(&b, -120.0f, 0.0f, 4u));
    CHECK(!sh4der_beat_init(&b, NAN, 0.0f, 4u));
    CHECK(!sh4der_beat_init(&b, 120.0f, NAN, 4u));
    CHECK(!sh4der_beat_init(&b, 120.0f, 0.0f, 0u));
    CHECK(b.first_ms == 1.0f && b.per_bar == 5u);              /* left as it was */
    CHECK(sh4der_beat_init(&b, 120.0f, 0.0f, 4u));
    CHECK(fabsf(b.beat_ms - 500.0f) < 0.01f && fabsf(b.inv_bar - 0.25f) < 1e-5f);
}

static void times(void) {
    uint32_t pos;

    CHECK(sh4der_beat_ms(0u, 44100u) == 0.0f);
    CHECK(sh4der_beat_ms(44100u, 44100u) == 1000.0f);
    CHECK(sh4der_beat_ms(123u, 0u) == 0.0f);
    for (pos = 0u; pos < 12000000u; pos += 9973u) {             /* the length of a long song at 44.1 kHz */
        const double want = (double)pos * 1000.0 / 44100.0;
        CHECK(fabs(sh4der_beat_ms(pos, 44100u) - want) < 0.05);
        CHECK(fabs(sh4der_beat_ms(pos, 32000u) - (double)pos * 1000.0 / 32000.0) < 0.05);
    }
}

/* One song: every few milliseconds across it (and a second before it), against the double-precision sums. */
static void song(float bpm, float first_ms, uint32_t per_bar) {
    sh4der_beat_t b;
    sh4der_beat_at_t at;
    double ms;
    unsigned checked = 0u;

    if (!sh4der_beat_init(&b, bpm, first_ms, per_bar)) { CHECK(!"init refused a usable song"); return; }
    for (ms = -1000.0; ms < 300000.0; ms += 3.7) {
        const double x = (ms - first_ms) * bpm / 60000.0, whole = floor(x), phase = x - whole;
        const double bar = floor(whole / per_bar);

        sh4der_beat_at(&b, (float)ms, &at);
        CHECK(at.phase >= 0.0f && at.phase < 1.0f && at.in_bar < per_bar);
        CHECK(at.bar_phase >= 0.0f && at.bar_phase <= 1.0f);
        CHECK((int64_t)at.bar * per_bar + at.in_bar == at.beat);
        if (phase < 1e-3 || phase > 1.0 - 1e-3) continue;      /* on a beat, float and double may round to either side */
        checked++;
        CHECK(at.beat == (int32_t)whole);
        CHECK(fabs(at.phase - phase) < 1e-3);
        CHECK(at.bar == (int32_t)bar && at.in_bar == (uint32_t)(whole - bar * per_bar));
        CHECK(fabs(at.bar_phase - (at.in_bar + phase) / per_bar) < 1e-3);
    }
    CHECK(checked > 70000u);
    sh4der_beat_at(&b, first_ms, &at);                          /* the first beat itself */
    CHECK(at.beat == 0 && at.phase < 1e-3f && at.bar == 0 && at.in_bar == 0u);
}

static void pulse(void) {
    float p, last = 2.0f;

    CHECK(sh4der_beat_pulse(0.0f, 0.5f) == 1.0f);
    CHECK(sh4der_beat_pulse(0.5f, 0.5f) < 1e-6f && sh4der_beat_pulse(0.9f, 0.5f) == 0.0f);
    CHECK(fabsf(sh4der_beat_pulse(0.25f, 0.5f) - 0.25f) < 1e-4f);
    CHECK(sh4der_beat_pulse(0.0f, 0.0f) == 0.0f && sh4der_beat_pulse(0.1f, -1.0f) == 0.0f);
    for (p = 0.0f; p < 1.0f; p += 0.01f) {
        const float v = sh4der_beat_pulse(p, 1.0f);
        CHECK(v >= 0.0f && v <= 1.0f && v <= last);
        last = v;
    }
}

static void step(void) {
    sh4der_beat_t b;
    sh4der_beat_at_t at;
    float ms, last = -1e9f;

    if (!sh4der_beat_init(&b, 114.91f, 218.5f, 4u)) { CHECK(!"init refused a usable song"); return; }
    for (ms = 0.0f; ms < 20000.0f; ms += 1.0f) {
        float v;

        sh4der_beat_at(&b, ms, &at);
        v = sh4der_beat_step(&at, 0.25f);
        CHECK(v >= last - 1e-4f);                               /* never back */
        if (last > -1e8f) CHECK(v - last < 0.05f);              /* never a jump: a quarter beat is about 130 ms */
        CHECK(v >= (float)at.beat && v <= (float)at.beat + 1.0f);
        if (at.phase >= 0.25f) CHECK(v == (float)at.beat + 1.0f);   /* held after the move */
        last = v;
    }
    at.beat = 7; at.phase = 0.0f;
    CHECK(sh4der_beat_step(&at, 0.25f) == 7.0f);
    CHECK(sh4der_beat_step(&at, 0.0f) == 8.0f);                 /* no move: a jump on the beat */
    at.phase = 0.125f;
    CHECK(fabsf(sh4der_beat_step(&at, 0.25f) - 7.5f) < 1e-4f);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    refused();
    times();
    song(114.91f, 218.5f, 4u);                                   /* a steady song with its first beat after its start */
    song(102.0f, 494.0f, 3u);
    song(66.0f, 0.0f, 1u);
    pulse();
    step();
    if (fails) { printf("beat_test: %d FAILED\n", fails); return 1; }
    printf("beat_test: all passed\n");
    return 0;
}
