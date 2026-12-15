/* SH4DER-PVR: test for include/sh4der_music.h (the track header, the first track, the order of the tracks, the ring, the
   lead-in, the fades, the switch's steps and the place heard; plain C) */
#include <stdio.h>
#include <stdlib.h>
#include "sh4der_music.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void test_header(void) {
    uint8_t h[SH4DER_MUSIC_SECTOR];
    sh4der_music_info_t i;

    sh4der_music_hdr_make(h, 44100u, 6 * SH4DER_MUSIC_SECTOR);
    CHECK(sh4der_music_hdr_parse(h, &i));
    CHECK(i.rate == 44100u && i.bytes == 6 * SH4DER_MUSIC_SECTOR && i.channels == 2u);
    h[0] = 'X';
    CHECK(!sh4der_music_hdr_parse(h, &i));                       /* wrong magic */
    sh4der_music_hdr_make(h, 44100u, 5000u);
    CHECK(!sh4der_music_hdr_parse(h, &i));                       /* not whole sectors */
    sh4der_music_hdr_make(h, 100u, SH4DER_MUSIC_SECTOR);
    CHECK(!sh4der_music_hdr_parse(h, &i));                       /* a rate the AICA does not take */
    sh4der_music_hdr_make(h, 44100u, 0u);
    CHECK(!sh4der_music_hdr_parse(h, &i));                       /* no data */
}

static void test_pick(void) {
    unsigned seen[3] = { 0, 0, 0 }, k;
    uint32_t seed;

    CHECK(sh4der_music_pick(1234u, 0u) == 0u);
    CHECK(sh4der_music_pick(1234u, 1u) == 0u);
    for (seed = 0; seed < 3000u; seed++) {
        const unsigned p = sh4der_music_pick(seed, 3u);
        CHECK(p < 3u);
        seen[p < 3u ? p : 0u]++;
        CHECK(p == sh4der_music_pick(seed, 3u));                 /* the same seed, the same track */
    }
    for (k = 0; k < 3u; k++) CHECK(seen[k] > 800u && seen[k] < 1200u);   /* about a third each */
    seen[0] = seen[1] = seen[2] = 0;                              /* clock-like seeds: a microsecond count a second apart */
    for (seed = 0; seed < 300u; seed++) seen[sh4der_music_pick(seed * 1000003u + 17u, 3u)]++;
    for (k = 0; k < 3u; k++) CHECK(seen[k] > 60u);
}

/* A walk over the tracks in pieces of odd sizes: every cycle holds each track once, from the first, and the bytes add up. */
static void test_order(void) {
    static const uint32_t size[3] = { 5u * SH4DER_MUSIC_SECTOR, 3u * SH4DER_MUSIC_SECTOR, 8u * SH4DER_MUSIC_SECTOR };
    static const uint32_t want[5] = { SH4DER_MUSIC_READ, 2048u, 6144u, 4096u, 10240u };
    unsigned first, step;

    for (first = 0; first < 3u; first++) {
        sh4der_music_seq_t s;
        uint32_t got[3] = { 0, 0, 0 }, total = 0u;
        unsigned order[16], norder = 0u, last = 99u, c;

        CHECK(sh4der_music_seq_init(&s, 3u, size, first));
        for (step = 0; step < 400u; step++) {
            unsigned track;
            uint32_t at, len = sh4der_music_seq_take(&s, want[step % 5u], &track, &at);

            CHECK(len > 0u && len <= want[step % 5u]);
            CHECK(track < 3u && at + len <= size[track]);         /* never across a track's end */
            CHECK(at == got[track] % size[track]);                /* in order within a track */
            got[track] += len;
            total += len;
            if (track != last && norder < 16u) { order[norder++] = track; last = track; }
        }
        CHECK(norder >= 9u);
        CHECK(order[0] == first);
        for (c = 0; c + 3u <= norder && c < 9u; c += 3u) {         /* each cycle of three tracks holds each once */
            unsigned seen = 0u, j;
            for (j = 0; j < 3u; j++) seen |= 1u << order[c + j];
            CHECK(seen == 7u);
        }
        for (c = 0; c + 1u < norder && c < 9u; c++) CHECK(order[c + 1u] == (order[c] + 1u) % 3u);   /* file order, wrapping */
        CHECK(got[0] + got[1] + got[2] == total);
        CHECK(s.done > 3u);                                       /* it looped past one cycle */
    }
    {
        sh4der_music_seq_t s;
        static const uint32_t bad_size[2] = { 4096u, 1000u };
        static const uint32_t zero[1] = { 0u };

        CHECK(!sh4der_music_seq_init(&s, 0u, size, 0u));
        CHECK(!sh4der_music_seq_init(&s, 3u, size, 3u));          /* the first track must exist */
        CHECK(!sh4der_music_seq_init(&s, 2u, bad_size, 0u));      /* not whole sectors */
        CHECK(!sh4der_music_seq_init(&s, 1u, zero, 0u));
        CHECK(!sh4der_music_seq_init(&s, SH4DER_MUSIC_MAX + 1u, size, 0u));
    }
    {   /* a start on the second of three: 2, 3, 1, then 2, 3, 1 */
        sh4der_music_seq_t s;
        unsigned t, k, expect[6] = { 1, 2, 0, 1, 2, 0 };
        uint32_t at;

        CHECK(sh4der_music_seq_init(&s, 3u, size, 1u));
        for (k = 0; k < 6u; k++) {
            const uint32_t before = s.done;
            sh4der_music_seq_take(&s, 1u << 30, &t, &at);
            CHECK(t == expect[k] && at == 0u && s.done == before + 1u);
        }
    }
}

/* Where the listener is: a number of bytes back from the read position, across the start of a track, wrapping round the
   first; always a whole sector; a resume at that place continues in the same order. */
static void test_back(void) {
    static const uint32_t size[3] = { 5u * SH4DER_MUSIC_SECTOR, 3u * SH4DER_MUSIC_SECTOR, 8u * SH4DER_MUSIC_SECTOR };
    sh4der_music_seq_t s;
    unsigned t;
    uint32_t p, k;

    CHECK(sh4der_music_seq_init(&s, 3u, size, 1u));
    sh4der_music_back(&s, 2048u, &t, &p);                          /* at the start of track 2: back 1 sector is the end of track 1 */
    CHECK(t == 0u && p == 4u * SH4DER_MUSIC_SECTOR);               /* (a start on the second plays 2, 3, 1: back from 2's start is 1's end) */
    CHECK(sh4der_music_seq_seek(&s, 2u, 3u * SH4DER_MUSIC_SECTOR));
    sh4der_music_back(&s, 0u, &t, &p);
    CHECK(t == 2u && p == 3u * SH4DER_MUSIC_SECTOR);
    sh4der_music_back(&s, 11u * SH4DER_MUSIC_SECTOR, &t, &p);      /* 3 sectors into track 2, all 3 of track 1, 5 of track 0: its start */
    CHECK(t == 0u && p == 0u);
    CHECK(sh4der_music_seq_seek(&s, 0u, SH4DER_MUSIC_SECTOR));
    sh4der_music_back(&s, 11u * SH4DER_MUSIC_SECTOR, &t, &p);      /* 1 sector in track 0, 8 of track 2, then 2 back from track 1's end */
    CHECK(t == 1u && p == SH4DER_MUSIC_SECTOR);
    CHECK(sh4der_music_seq_seek(&s, 1u, 2048u));
    sh4der_music_back(&s, 1000u, &t, &p);                          /* not a whole sector: rounded down */
    CHECK(t == 1u && p == 0u);
    for (k = 0; k < 40000u; k += 777u) {                           /* any distance: a place inside the tracks, a whole sector */
        sh4der_music_back(&s, k, &t, &p);
        CHECK(t < 3u && p < size[t] && p % SH4DER_MUSIC_SECTOR == 0u);
    }
    CHECK(!sh4der_music_seq_seek(&s, 3u, 0u));
    CHECK(!sh4der_music_seq_seek(&s, 0u, 5u * SH4DER_MUSIC_SECTOR));   /* past the end */
    CHECK(!sh4der_music_seq_seek(&s, 0u, 100u));                       /* not a sector */
    {   /* a resume continues in file order from the place */
        sh4der_music_seq_t r;
        unsigned track;
        uint32_t at;

        CHECK(sh4der_music_seq_init(&r, 3u, size, 0u));
        CHECK(sh4der_music_seq_seek(&r, 1u, 2048u));
        CHECK(sh4der_music_seq_take(&r, 1u << 30, &track, &at) == 2u * SH4DER_MUSIC_SECTOR && track == 1u && at == 2048u);
        CHECK(sh4der_music_seq_take(&r, 1u << 30, &track, &at) == size[2] && track == 2u && at == 0u);
        CHECK(sh4der_music_seq_take(&r, 1u << 30, &track, &at) == size[0] && track == 0u);
    }
}

/* The ring against a plain byte counter: writes and reads of mixed sizes across the end keep the bytes in order. */
static void test_ring(void) {
    static uint8_t mem[4096];
    sh4der_music_ring_t r;
    uint32_t wrote = 0u, read = 0u, rnd = 12345u, k;
    uint8_t out[3000];

    CHECK(!sh4der_music_ring_init(&r, mem, 3000u));               /* not a power of two */
    CHECK(sh4der_music_ring_init(&r, mem, sizeof mem));
    CHECK(sh4der_music_ring_free(&r) == sizeof mem && sh4der_music_ring_used(&r) == 0u);
    CHECK(!sh4der_music_ring_pop(&r, out, 1u));                   /* nothing there */
    for (k = 0; k < 20000u; k++) {
        uint32_t len, n, i;
        uint8_t *w;

        rnd = rnd * 1664525u + 1013904223u;
        if (rnd >> 31) {                                          /* write as much as the first piece allows, up to n */
            w = sh4der_music_ring_wspan(&r, &len);
            n = (rnd >> 8) % 1500u + 1u;
            if (n > len) n = len;
            for (i = 0; i < n; i++) w[i] = (uint8_t)(wrote + i);
            sh4der_music_ring_commit(&r, n);
            wrote += n;
        } else {
            n = (rnd >> 8) % 2000u + 1u;
            if (sh4der_music_ring_pop(&r, out, n)) {
                for (i = 0; i < n; i++) CHECK(out[i] == (uint8_t)(read + i));
                read += n;
            } else CHECK(sh4der_music_ring_used(&r) < n);
        }
        CHECK(sh4der_music_ring_used(&r) == wrote - read);
        CHECK(sh4der_music_ring_used(&r) + sh4der_music_ring_free(&r) == sizeof mem);
    }
    CHECK(wrote > 100000u && read > 100000u);
}

/* Two tracks from the first: 1, 2, 1, 2 for ever, each whole, the count of finished tracks one more each time. */
static void test_two(void) {
    static const uint32_t size[2] = { 3u * SH4DER_MUSIC_SECTOR, 5u * SH4DER_MUSIC_SECTOR };
    sh4der_music_seq_t s;
    unsigned t, k;
    uint32_t at;

    CHECK(sh4der_music_seq_init(&s, 2u, size, 0u));
    for (k = 0; k < 10u; k++) {
        const uint32_t before = s.done, len = sh4der_music_seq_take(&s, 1u << 30, &t, &at);
        CHECK(t == k % 2u && at == 0u && len == size[k % 2u] && s.done == before + 1u);
    }
}

/* The lead-in: one sector from the current track's end, in pieces of any size, the place left as it was; then the track
   from its place, then the next. */
static void test_lead(void) {
    static const uint32_t size[2] = { 4u * SH4DER_MUSIC_SECTOR, 6u * SH4DER_MUSIC_SECTOR };
    sh4der_music_seq_t s;
    unsigned t;
    uint32_t at;

    CHECK(sh4der_music_seq_init(&s, 2u, size, 0u));
    CHECK(sh4der_music_seq_seek(&s, 1u, 2u * SH4DER_MUSIC_SECTOR));
    sh4der_music_seq_lead(&s);
    CHECK(sh4der_music_seq_take(&s, 1000u, &t, &at) == 1000u && t == 1u && at == size[1] - SH4DER_MUSIC_SECTOR);
    CHECK(sh4der_music_seq_take(&s, 1u << 30, &t, &at) == SH4DER_MUSIC_SECTOR - 1000u && t == 1u && at == size[1] - SH4DER_MUSIC_SECTOR + 1000u);
    CHECK(s.track == 1u && s.pos == 2u * SH4DER_MUSIC_SECTOR && s.done == 0u && s.lead == 0u);
    CHECK(sh4der_music_seq_take(&s, 1u << 30, &t, &at) == 4u * SH4DER_MUSIC_SECTOR && t == 1u && at == 2u * SH4DER_MUSIC_SECTOR);
    CHECK(sh4der_music_seq_take(&s, 1u << 30, &t, &at) == size[0] && t == 0u && at == 0u);
    CHECK(sh4der_music_seq_init(&s, 2u, size, 0u) && s.lead == 0u);   /* a new order has no lead-in */
}

/* The smooth step: its ends, never outside them, and always moving one way. */
static void test_ease(void) {
    uint32_t t;
    int last;

    CHECK(sh4der_music_ease(180, 0, 0u, 1000u) == 180 && sh4der_music_ease(180, 0, 1000u, 1000u) == 0);
    CHECK(sh4der_music_ease(0, 255, 0u, 600u) == 0 && sh4der_music_ease(0, 255, 600u, 600u) == 255);
    CHECK(sh4der_music_ease(0, 255, 5000u, 600u) == 255 && sh4der_music_ease(7, 99, 3u, 0u) == 99);
    CHECK(sh4der_music_ease(0, 200, 500u, 1000u) == 100);           /* half way at half the time */
    for (last = 180, t = 0; t <= 1000u; t++) { const int v = sh4der_music_ease(180, 0, t, 1000u); CHECK(v <= last && v >= 0); last = v; }
    for (last = 0, t = 0; t <= 600u; t++) { const int v = sh4der_music_ease(0, 255, t, 600u); CHECK(v >= last && v <= 255); last = v; }
}

/* The switch's steps at the player's 10 ms tick, against a load that takes `load_ms`: the level never rises while it falls,
   the stop comes once at level 0 after the whole fade out, nothing starts before the load, the start comes once at level 0,
   the rise never jumps (the smooth step's steepest slope is 1.5 times the straight line's) and ends at the volume. */
static void run_switch(uint32_t t_begin, int volume, uint32_t out_ms, uint32_t in_ms, uint32_t load_ms) {
    sh4der_music_fader_t f;
    uint32_t now = t_begin, stopped = 0u, started = 0u, t_stop = 0u;
    int stops = 0, starts = 0, last, go;
    const int down = (int)((uint32_t)volume * 15u / (out_ms ? out_ms : 1u)) + 2, up = (int)((uint32_t)volume * 15u / (in_ms ? in_ms : 1u)) + 2;

    sh4der_music_fader_init(&f, volume, 0u, now - 500u);
    CHECK(sh4der_music_fader_step(&f, now, 0) == SH4DER_MUSIC_GO_NONE && f.level == volume && f.phase == SH4DER_MUSIC_STEADY);
    CHECK(sh4der_music_fader_begin(&f, now, out_ms, in_ms));
    CHECK(!sh4der_music_fader_begin(&f, now + 5u, out_ms, in_ms));  /* one switch at a time */
    last = volume;
    while (f.phase != SH4DER_MUSIC_STEADY && now - t_begin < 60000u) {
        now += 10u;
        go = sh4der_music_fader_step(&f, now, stopped && now - t_stop >= load_ms);
        if (go == SH4DER_MUSIC_GO_STOP) { stops++; stopped = 1u; t_stop = now; CHECK(f.level == 0 && now - t_begin >= out_ms); }
        if (go == SH4DER_MUSIC_GO_START) { starts++; started = 1u; CHECK(f.level == (in_ms ? 0 : volume) && now - t_stop >= load_ms); }
        if (!stopped) { CHECK(f.level <= last && last - f.level <= down); }
        else if (!started) { CHECK(f.level == 0 && f.phase == SH4DER_MUSIC_LOADING); CHECK(!sh4der_music_fader_begin(&f, now, out_ms, in_ms)); }
        else if (go != SH4DER_MUSIC_GO_START && in_ms) { CHECK(f.level >= last && f.level - last <= up); }
        last = f.level;
    }
    CHECK(stops == 1 && starts == 1);
    CHECK(f.phase == SH4DER_MUSIC_STEADY && f.level == volume && now - t_stop - load_ms <= in_ms + 20u);
}

static void test_switch(void) {
    sh4der_music_fader_t f;
    uint32_t now;
    int last, mid;

    run_switch(1000u, 180, 1000u, 600u, 300u);                     /* the defaults, a load of 300 ms */
    run_switch(1000u, 255, 1000u, 600u, 0u);                       /* a load ready at once */
    run_switch(0xffffff00u, 180, 1000u, 600u, 250u);               /* the millisecond clock wraps during the switch */
    run_switch(5000u, 180, 0u, 0u, 100u);                          /* no fades: stop at once, full volume at the start */
    /* a resume's rise, as sh4der_music_start_at with a ramp */
    sh4der_music_fader_init(&f, 180, 600u, 2000u);
    CHECK(f.phase == SH4DER_MUSIC_FADING_IN && f.level == 0);
    for (now = 2000u, last = 0; now <= 2700u; now += 10u) { CHECK(sh4der_music_fader_step(&f, now, 0) == SH4DER_MUSIC_GO_NONE && f.level >= last); last = f.level; }
    CHECK(f.phase == SH4DER_MUSIC_STEADY && f.level == 180);
    /* a switch begun during a rise falls from the level reached, with no jump */
    sh4der_music_fader_init(&f, 180, 600u, 0u);
    for (now = 0u; now <= 300u; now += 10u) sh4der_music_fader_step(&f, now, 0);
    mid = f.level;
    CHECK(mid > 0 && mid < 180);
    CHECK(sh4der_music_fader_begin(&f, now, 1000u, 600u));
    sh4der_music_fader_step(&f, now + 10u, 0);
    CHECK(f.level <= mid && f.level >= mid - 3);
}

/* The whole swap in plain C, as the player's reader does it: the disc's two tracks, the place kept, the game's one track
   looping (with its lead-in), then the disc's tracks again from the kept place (with that track's lead-in), in their order. */
static void test_swap_order(void) {
    static const uint32_t disc[2] = { 6u * SH4DER_MUSIC_SECTOR, 9u * SH4DER_MUSIC_SECTOR }, game[1] = { 5u * SH4DER_MUSIC_SECTOR };
    sh4der_music_seq_t s;
    unsigned t, k, kept_t;
    uint32_t at, kept_p;

    CHECK(sh4der_music_seq_init(&s, 2u, disc, 0u));
    for (k = 0; k < 4u; k++) sh4der_music_seq_take(&s, 4u * SH4DER_MUSIC_SECTOR, &t, &at);   /* read up to 8 sectors into the second track */
    sh4der_music_back(&s, 2u * SH4DER_MUSIC_SECTOR, &kept_t, &kept_p);
    CHECK(kept_t == 1u && kept_p == 6u * SH4DER_MUSIC_SECTOR);

    CHECK(sh4der_music_seq_init(&s, 1u, game, 0u));                 /* the game: one track, looping */
    sh4der_music_seq_lead(&s);
    CHECK(sh4der_music_seq_take(&s, SH4DER_MUSIC_READ, &t, &at) == SH4DER_MUSIC_SECTOR && t == 0u && at == game[0] - SH4DER_MUSIC_SECTOR);
    for (k = 0; k < 4u; k++) {
        const uint32_t before = s.done;
        CHECK(sh4der_music_seq_take(&s, 1u << 30, &t, &at) == game[0] && t == 0u && at == 0u && s.done == before + 1u);
    }

    CHECK(sh4der_music_seq_init(&s, 2u, disc, kept_t) && sh4der_music_seq_seek(&s, kept_t, kept_p));   /* back to the disc's */
    sh4der_music_seq_lead(&s);
    CHECK(sh4der_music_seq_take(&s, SH4DER_MUSIC_READ, &t, &at) == SH4DER_MUSIC_SECTOR && t == 1u && at == disc[1] - SH4DER_MUSIC_SECTOR);
    CHECK(sh4der_music_seq_take(&s, 1u << 30, &t, &at) == disc[1] - kept_p && t == 1u && at == kept_p);
    for (k = 0; k < 4u; k++) CHECK(sh4der_music_seq_take(&s, 1u << 30, &t, &at) == disc[k % 2u] && t == k % 2u && at == 0u);
}

/* A place in the tracks as a byte of one whole pass through them, counted from the start of track `first`. */
static uint32_t cycle_byte(const uint32_t *size, unsigned n, unsigned first, unsigned track, uint32_t pos) {
    uint32_t b = 0u;
    unsigned t;

    for (t = first; t != track; t = (t + 1u) % n) b += size[t];
    return b + pos;
}

/* A stream played on a host clock: the chip plays `rate` bytes a second from the moment it starts; the callback hands it
   SH4DER_MUSIC_GIVE bytes each time the play position crosses a half of its buffer, a few ms late (the poller's sleep).
   The place heard is never ahead of what plays, and behind it by no more than the lateness and a millisecond. */
static void run_ear(uint32_t rate, uint32_t t0, unsigned first, uint32_t at, int lead) {
    static const uint32_t size[3] = { 40u * SH4DER_MUSIC_SECTOR, 23u * SH4DER_MUSIC_SECTOR, 57u * SH4DER_MUSIC_SECTOR };
    const uint32_t cycle = size[0] + size[1] + size[2], lead_bytes = lead ? SH4DER_MUSIC_SECTOR : 0u;
    const uint32_t start = cycle_byte(size, 3u, 0u, first, at);
    sh4der_music_seq_t s;
    sh4der_music_ear_t e;
    uint32_t ms, k = 1u, late = 0u, rnd = 99u, pos, worst = 0u;
    unsigned t;
    int heard_any = 0;

    CHECK(sh4der_music_seq_init(&s, 3u, size, first) && (at == 0u || sh4der_music_seq_seek(&s, first, at)));
    if (lead) sh4der_music_seq_lead(&s);
    sh4der_music_ear_start(&e, &s, t0 - 5u);
    CHECK(!sh4der_music_ear_place(&e, t0 - 5u, rate, &t, &pos));    /* nothing handed over: nothing heard */
    sh4der_music_ear_give(&e, SH4DER_MUSIC_GIVE, t0);               /* the stream's start fills both halves */
    sh4der_music_ear_give(&e, SH4DER_MUSIC_GIVE, t0);
    for (ms = 0u; ms < 20000u; ms++) {
        const uint32_t now = t0 + ms, played = (uint32_t)((uint64_t)ms * rate / 1000u);

        if (late == 0u && played >= k * SH4DER_MUSIC_GIVE) { rnd = rnd * 1664525u + 1013904223u; late = 1u + (rnd >> 29); }
        if (late && --late == 0u) { sh4der_music_ear_give(&e, SH4DER_MUSIC_GIVE, now); k++; }
        if (!sh4der_music_ear_place(&e, now, rate, &t, &pos)) {
            CHECK(played <= lead_bytes);                            /* only the lead-in goes unheard */
            continue;
        }
        heard_any = 1;
        CHECK(played >= lead_bytes && t < 3u && pos < size[t]);
        {
            const uint32_t truth = (start + played - lead_bytes) % cycle, got = cycle_byte(size, 3u, 0u, t, pos);
            const uint32_t behind = (truth + cycle - got) % cycle;

            if (behind > worst) worst = behind;
            CHECK(behind <= 9u * rate / 1000u + rate / 1000u + 1u);  /* the lateness (up to 8 ms) and a millisecond */
        }
    }
    CHECK(heard_any && worst > 0u);
}

static void test_ear(void) {
    static const uint32_t size[2] = { 7u * SH4DER_MUSIC_SECTOR, 3u * SH4DER_MUSIC_SECTOR };
    sh4der_music_seq_t s;
    sh4der_music_ear_t e;
    unsigned t, te;
    uint32_t p, pe, k;

    run_ear(44100u, 1000u, 0u, 0u, 0);                              /* a start at a track's beginning, three track ends crossed */
    run_ear(44100u, 0xFFFFF000u, 2u, 11u * SH4DER_MUSIC_SECTOR, 0);  /* a clock that wraps; a start inside a track */
    run_ear(32000u, 77u, 1u, 5u * SH4DER_MUSIC_SECTOR, 1);           /* after a switch: the lead-in first */

    sh4der_music_seq_init(&s, 2u, size, 0u);                        /* the walk back, exact and rounded */
    sh4der_music_seq_seek(&s, 1u, SH4DER_MUSIC_SECTOR);
    for (k = 0; k < 30000u; k += 313u) {
        sh4der_music_back_exact(&s, k, &te, &pe);
        sh4der_music_back(&s, k, &t, &p);
        CHECK(te == t && (pe & ~(SH4DER_MUSIC_SECTOR - 1u)) == p && pe < size[te]);
        CHECK(cycle_byte(size, 2u, 0u, te, pe) == (8u * SH4DER_MUSIC_SECTOR + 40u * SH4DER_MUSIC_SECTOR - k) % (10u * SH4DER_MUSIC_SECTOR));
    }

    sh4der_music_ear_start(&e, &s, 0u);                             /* a clock long past the last hand-over: all the chip held is played */
    sh4der_music_ear_give(&e, SH4DER_MUSIC_GIVE, 0u);
    sh4der_music_ear_give(&e, SH4DER_MUSIC_GIVE, 0u);
    CHECK(sh4der_music_ear_place(&e, 60000u, 44100u, &t, &p));
    CHECK(cycle_byte(size, 2u, 0u, t, p) == (8u * SH4DER_MUSIC_SECTOR + SH4DER_MUSIC_CHIP) % (10u * SH4DER_MUSIC_SECTOR));
    CHECK(SH4DER_MUSIC_CHIP == 2u * SH4DER_MUSIC_GIVE);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    test_header();
    test_pick();
    test_order();
    test_back();
    test_ring();
    test_two();
    test_lead();
    test_ease();
    test_switch();
    test_swap_order();
    test_ear();
    if (fails) { printf("music_test: %d FAILED\n", fails); return 1; }
    printf("music_test: all passed\n");
    return 0;
}
