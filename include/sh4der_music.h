/*
   SH4DER-PVR: a looping music player that streams AICA ADPCM tracks from the disc

   include/sh4der_music.h
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Wiki page:  wiki/effects/music.md (how to use it, settings, pitfalls)
   Maturity:   wiki/features.md
   Memory:     the read-ahead ring (SH4DER_MUSIC_RING) and a SH4DER_MUSIC_BOUNCE buffer in RAM; the stream's two channel
               buffers in sound RAM; two threads that mostly sleep. Nothing runs in a frame.
   Start with: SH4DER_MUSIC_VOLUME 180 (0 .. 255), SH4DER_MUSIC_READ 16384, tracks made by tools/music_adpcm.py; a switch
               between sets of tracks: SH4DER_MUSIC_FADE_OUT_MS 1000, SH4DER_MUSIC_FADE_IN_MS 600.
   Host test:  test/music_test.c (the file header, the random first track, the track order, the ring, the place heard).
   Do:       call sh4der_music_start from a load tick (the disc is read there), sh4der_music_stop before a
               program is started, sh4der_music_release instead when the program keeps the sound driver for its own
               effects, and show music.why somewhere a person sees it when the music is off. sh4der_music_switch changes
               to other tracks from a frame: its disc reads are the reader thread's.
   Do not:     read the disc from the stream's callback or from a frame (the player's reader thread owns every read), or
               mix tracks of different rates in one set. While the music plays, do not call snd_shutdown or
               snd_stream_shutdown, and do not aim snd_sfx_play_chn at the stream's two channels (that call does not
               check them).
   Effects:    sound effects through KallistiOS's snd_sfx_load / snd_sfx_play may play beside the music. The stream takes
               its two channels with snd_sfx_chn_alloc, and snd_sfx_play and snd_sfx_stop_all skip channels taken that
               way. The stream holds 2 x 32,704 bytes of sound RAM; the rest of the 2 MB, less the driver, is free for
               effects. One effect holds at most 65,534 samples (2.97 s at 22,050 Hz).
   Needs:      <kos.h> for the Dreamcast part (under _arch_dreamcast); tracks written by tools/music_adpcm.py.

   Why: a menu that loops its own music, with nothing in a frame to pay for it and no silent failure.

   THE TRACK FILE. 2048 bytes of header (the magic "SH4MUS01", then the rate in Hz, the data bytes and the channel count,
   each a little-endian 32-bit word), then the data: AICA 4-bit ADPCM, stereo, interleaved as KallistiOS's
   wav2adpcm -i writes it, a multiple of 2048 bytes. The converter fades the track in and out and ends it in digital
   silence, so a track that follows another does not click where the ADPCM predictor carries over.

   THE ORDER. sh4der_music_pick(seed, n) gives the first track (an integer hash of the seed, not the C library's rand).
   From there the tracks play in file order and wrap: with three tracks, a start on the second plays 2, 3, 1 and then
   2, 3, 1 again. Every cycle holds each track exactly once.

     static sh4der_music_t music;
     ...
     sh4der_music_start(&music, paths, 3, sh4der_music_pick(seed, 3), SH4DER_MUSIC_VOLUME);   (a 0 return: music.why says why)
     ...
     sh4der_music_stop(&music);                                      (before a program is started)

   THE SWITCH. sh4der_music_switch fades the music out, stops the stream, has the reader thread open the new tracks and
   read ahead, starts the stream again and fades it in. The sound driver and the stream's channels stay. The stream starts
   again on one sector of the track's own final silence, because KallistiOS starts a stream's channels at full volume and
   the volume-0 command follows. To come back to the first set where it was, keep sh4der_music_where before the switch:

     sh4der_music_where(&music, &track, &pos);                       (the place in the first set)
     sh4der_music_switch(&music, game, 1, 0, 0, SH4DER_MUSIC_FADE_OUT_MS, SH4DER_MUSIC_FADE_IN_MS);
     ...
     sh4der_music_switch(&music, paths, 3, track, pos, SH4DER_MUSIC_FADE_OUT_MS, SH4DER_MUSIC_FADE_IN_MS);

   THE PLACE HEARD. The stream takes the track from the ring in large pieces, so the ring alone says little about what is
   playing. The stream's callback keeps a copy of the track order moved on by exactly the bytes it hands over, with the
   time of the hand-over; sh4der_music_heard works out from that the byte being heard now. Use it for anything that
   follows the music in a frame:

     if (sh4der_music_heard(&music, &track, &pos))
         sh4der_beat_at(&beat, sh4der_beat_ms(pos, music.rate), &at);   (sh4der_beat.h)
*/

#ifndef SH4DER_MUSIC_H
#define SH4DER_MUSIC_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_mem.h>
#include <ksma_fill.h>

#define SH4DER_MUSIC_MAX     8u               /* tracks */
#define SH4DER_MUSIC_SECTOR  2048u
#define SH4DER_MUSIC_RING    131072u          /* bytes of read-ahead, a power of two */
#define SH4DER_MUSIC_BOUNCE  32768u           /* the biggest request the stream makes, in bytes */
#define SH4DER_MUSIC_READ    16384u           /* the biggest disc read, a multiple of the sector */
#ifndef SH4DER_MUSIC_VOLUME
#define SH4DER_MUSIC_VOLUME  180
#endif
#ifndef SH4DER_MUSIC_FADE_OUT_MS
#define SH4DER_MUSIC_FADE_OUT_MS 1000         /* a switch: the old tracks fall to silence over this many milliseconds */
#endif
#ifndef SH4DER_MUSIC_FADE_IN_MS
#define SH4DER_MUSIC_FADE_IN_MS  600          /* a switch: the new tracks rise from silence over this many milliseconds */
#endif
#define SH4DER_MUSIC_PATH    128u             /* the longest track path a switch keeps, its final 0 included */

/* ---- the track file's header ---------------------------------------------------------------- */

typedef struct sh4der_music_info {
    uint32_t rate, bytes, channels;
} sh4der_music_info_t;

static inline void sh4der_music_put32_(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline uint32_t sh4der_music_get32_(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/** \brief Write a track header into h (SH4DER_MUSIC_SECTOR bytes). */
static inline void sh4der_music_hdr_make(uint8_t *h, uint32_t rate, uint32_t bytes) {
    ksma_zero_bytes(h, SH4DER_MUSIC_SECTOR);
    shz_memcpy(h, "SH4MUS01", 8);
    sh4der_music_put32_(h + 8, rate);
    sh4der_music_put32_(h + 12, bytes);
    sh4der_music_put32_(h + 16, 2u);
}

/** \brief 1 when h is a track header this player can play (stereo, a rate the AICA takes, whole sectors of data). */
static inline int sh4der_music_hdr_parse(const uint8_t *h, sh4der_music_info_t *o) {
    if (memcmp(h, "SH4MUS01", 8) != 0) return 0;
    o->rate = sh4der_music_get32_(h + 8);
    o->bytes = sh4der_music_get32_(h + 12);
    o->channels = sh4der_music_get32_(h + 16);
    return o->channels == 2u && o->rate >= 8000u && o->rate <= 48000u && o->bytes >= SH4DER_MUSIC_SECTOR &&
           o->bytes % SH4DER_MUSIC_SECTOR == 0u;
}

/* ---- the first track ------------------------------------------------------------------------ */

/** \brief An integer hash (a 32-bit mixer): the same seed gives the same value on a host and on the console. */
static inline uint32_t sh4der_music_hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

/** \brief The first track, 0 .. n - 1, from a seed (the clock). 0 when n is 0. */
static inline unsigned sh4der_music_pick(uint32_t seed, unsigned n) {
    return n ? (unsigned)(sh4der_music_hash(seed) % n) : 0u;
}

/* ---- the order of the tracks ---------------------------------------------------------------- */

typedef struct sh4der_music_seq {
    unsigned n;                               /* tracks */
    unsigned track;                           /* the track the next byte comes from */
    uint32_t pos;                             /* the next byte of that track's data */
    uint32_t done;                            /* tracks finished since the start (a cycle is n of them) */
    uint32_t lead;                            /* bytes of the lead-in still to give (sh4der_music_seq_lead) */
    uint32_t size[SH4DER_MUSIC_MAX];          /* each track's data bytes */
} __attribute__((aligned(8))) sh4der_music_seq_t;

/** \brief 1 when the order starts: 1 .. SH4DER_MUSIC_MAX tracks, each a whole number of sectors, first < n. */
static inline int sh4der_music_seq_init(sh4der_music_seq_t *s, unsigned n, const uint32_t *size, unsigned first) {
    unsigned i;

    KSMA_ZERO_OBJECT(s);
    if (n == 0u || n > SH4DER_MUSIC_MAX || first >= n) return 0;
    for (i = 0; i < n; i++) {
        if (size[i] == 0u || size[i] % SH4DER_MUSIC_SECTOR) return 0;
        s->size[i] = size[i];
    }
    s->n = n;
    s->track = first;
    return 1;
}

/** \brief Move the order to the byte `pos` of track `track` (a resume). 0 when it is not a place in the tracks. */
static inline int sh4der_music_seq_seek(sh4der_music_seq_t *s, unsigned track, uint32_t pos) {
    if (track >= s->n || pos >= s->size[track] || pos % SH4DER_MUSIC_SECTOR) return 0;
    s->track = track;
    s->pos = pos;
    return 1;
}

/** \brief The next piece to read: up to `want` bytes of the current track, never across its end. Gives the track and the
    byte in its data; returns the length. Moves on to the next track (wrapping to the first) when this one is used up. */
static inline uint32_t sh4der_music_seq_take(sh4der_music_seq_t *s, uint32_t want, unsigned *track, uint32_t *at) {
    const uint32_t left = s->size[s->track] - s->pos;
    const uint32_t len = want < left ? want : left;

    if (s->lead) {                            /* the lead-in: the current track's last sector, its place left as it is */
        const uint32_t n = want < s->lead ? want : s->lead;

        *track = s->track;
        *at = s->size[s->track] - s->lead;
        s->lead -= n;
        return n;
    }
    *track = s->track;
    *at = s->pos;
    s->pos += len;
    if (s->pos == s->size[s->track]) {
        s->pos = 0u;
        s->track = (s->track + 1u) % s->n;
        s->done++;
    }
    return len;
}

/** \brief Give one sector of the current track's own end before its next byte. A track file ends in digital silence (the
    converter's tail), so a stream started on the order opens on silence: a switch uses it, because KallistiOS starts a
    stream's channels at full volume and the volume-0 command follows. */
static inline void sh4der_music_seq_lead(sh4der_music_seq_t *s) {
    s->lead = SH4DER_MUSIC_SECTOR;
}

/* ---- fades and the switch's steps --------------------------------------------------------------- */

/** \brief The level at `t` ms of a fade from `from` to `to` that lasts `len` ms: a smooth step (3x^2 - 2x^3), so the level
    starts and ends without a jump in its rate. `to` once t reaches len, and at once when len is 0. Integers only. */
static inline int sh4der_music_ease(int from, int to, uint32_t t, uint32_t len) {
    uint64_t x, s;

    if (len == 0u || t >= len) return to;
    x = ((uint64_t)t << 16) / len;                       /* 0 .. 65535 */
    s = (x * x * (3u * 65536u - 2u * x)) >> 32;         /* 0 .. 65536 */
    return from + (int)((int64_t)(to - from) * (int64_t)s / 65536);
}

/* What the switch is doing. */
enum {
    SH4DER_MUSIC_STEADY = 0,                  /* playing at the volume */
    SH4DER_MUSIC_FADING_OUT,                  /* the old tracks falling to silence */
    SH4DER_MUSIC_LOADING,                     /* the stream stopped while the reader opens the new tracks and reads ahead */
    SH4DER_MUSIC_FADING_IN                    /* the new tracks rising from silence */
};
/* What the player does after a step. */
enum {
    SH4DER_MUSIC_GO_NONE = 0,
    SH4DER_MUSIC_GO_STOP,                     /* stop the stream (the level is 0) and have the reader load the new tracks */
    SH4DER_MUSIC_GO_START                     /* start the stream again on the new tracks, at level 0 */
};

/* The volume over time and the switch's order of steps, apart from the sound driver so a host test can run it. Times are
   milliseconds of a clock that only grows; the differences are unsigned, so the clock may wrap. */
typedef struct sh4der_music_fader {
    int phase;                                /* SH4DER_MUSIC_STEADY .. _FADING_IN */
    int volume;                               /* the level to reach and keep, 0 .. 255 */
    int level;                                /* the level the last step gave */
    int from;                                 /* the level the fade out started from */
    uint32_t t0, out_ms, in_ms;
} sh4der_music_fader_t;

/** \brief Playing at `volume`, or rising to it from 0 over ramp_ms when ramp_ms is above 0 (a resume). */
static inline void sh4der_music_fader_init(sh4der_music_fader_t *f, int volume, uint32_t ramp_ms, uint32_t now) {
    f->phase = ramp_ms ? SH4DER_MUSIC_FADING_IN : SH4DER_MUSIC_STEADY;
    f->volume = volume;
    f->level = ramp_ms ? 0 : volume;
    f->from = 0;
    f->t0 = now;
    f->out_ms = 0u;
    f->in_ms = ramp_ms;
}

/** \brief Start a switch at `now`: fade out over out_ms from the present level, then (after the load) fade in over in_ms.
    0 when a switch is already fading out or loading. A switch during a fade in starts from the level reached: no jump. */
static inline int sh4der_music_fader_begin(sh4der_music_fader_t *f, uint32_t now, uint32_t out_ms, uint32_t in_ms) {
    if (f->phase == SH4DER_MUSIC_FADING_OUT || f->phase == SH4DER_MUSIC_LOADING) return 0;
    f->from = f->level;
    f->t0 = now;
    f->out_ms = out_ms;
    f->in_ms = in_ms;
    f->phase = SH4DER_MUSIC_FADING_OUT;
    return 1;
}

/** \brief One step at `now`: sets f->level and says what the player does (SH4DER_MUSIC_GO_*). `loaded` is 1 once the reader
    has the new tracks read ahead. The stop comes once, at level 0, when the fade out has run its time; the start comes once,
    at level 0, after the load. */
static inline int sh4der_music_fader_step(sh4der_music_fader_t *f, uint32_t now, int loaded) {
    const uint32_t t = now - f->t0;

    switch (f->phase) {
    case SH4DER_MUSIC_FADING_OUT:
        f->level = sh4der_music_ease(f->from, 0, t, f->out_ms);
        if (t < f->out_ms) return SH4DER_MUSIC_GO_NONE;
        f->level = 0;
        f->phase = SH4DER_MUSIC_LOADING;
        return SH4DER_MUSIC_GO_STOP;
    case SH4DER_MUSIC_LOADING:
        f->level = 0;
        if (!loaded) return SH4DER_MUSIC_GO_NONE;
        f->t0 = now;
        f->phase = f->in_ms ? SH4DER_MUSIC_FADING_IN : SH4DER_MUSIC_STEADY;
        f->level = f->in_ms ? 0 : f->volume;
        return SH4DER_MUSIC_GO_START;
    case SH4DER_MUSIC_FADING_IN:
        f->level = sh4der_music_ease(0, f->volume, t, f->in_ms);
        if (t >= f->in_ms) f->phase = SH4DER_MUSIC_STEADY;
        return SH4DER_MUSIC_GO_NONE;
    default:
        f->level = f->volume;
        return SH4DER_MUSIC_GO_NONE;
    }
}

/* ---- where the listener is -------------------------------------------------------------------- */

/* KallistiOS's ADPCM stream buffer is 32,704 bytes a channel, in two halves. Each time the sound chip's play position
   crosses into the other half, the stream asks for one half of both channels: SH4DER_MUSIC_GIVE bytes of track. Just
   after it gets them, the chip holds SH4DER_MUSIC_CHIP bytes of track it has not played yet (both halves, both channels);
   just before the next request it holds SH4DER_MUSIC_GIVE. A track file has one byte per stereo sample. */
#define SH4DER_MUSIC_GIVE    32704u
#define SH4DER_MUSIC_CHIP    65408u

/** \brief The place `back` bytes before the order's read position: the track and the byte in it, to the byte. */
static inline void sh4der_music_back_exact(const sh4der_music_seq_t *s, uint32_t back, unsigned *track, uint32_t *pos) {
    unsigned t = s->track;
    uint32_t p = s->pos;

    while (back > p) {
        back -= p;
        t = (t + s->n - 1u) % s->n;
        p = s->size[t];
    }
    *track = t;
    *pos = p - back;
}

/** \brief The same place rounded down to a whole sector, as sh4der_music_start_at and sh4der_music_switch take it. */
static inline void sh4der_music_back(const sh4der_music_seq_t *s, uint32_t back, unsigned *track, uint32_t *pos) {
    sh4der_music_back_exact(s, back, track, pos);
    *pos &= ~(SH4DER_MUSIC_SECTOR - 1u);
}

/* What the listener hears: a copy of the track order moved on by exactly the bytes handed to the stream, how many bytes
   that is, and the clock at the last hand-over. The stream's callback moves it on; the place heard is worked out from it
   at any time: the order's place, less what the chip still holds (SH4DER_MUSIC_CHIP at the hand-over, then less by
   `rate` bytes a second). */
typedef struct sh4der_music_ear {
    sh4der_music_seq_t seq;                   /* the order as the stream received it */
    uint32_t given;                           /* bytes handed to the stream since it started, the lead-in included */
    uint32_t lead;                            /* bytes of lead-in the stream started with (one sector after a switch, else 0) */
    uint32_t at_ms;                           /* the clock at the last hand-over, ms */
} sh4der_music_ear_t;

/** \brief Start listening from the order as it stands, before its first byte is read (its lead-in included). */
static inline void sh4der_music_ear_start(sh4der_music_ear_t *e, const sh4der_music_seq_t *s, uint32_t now_ms) {
    e->seq = *s;
    e->given = 0u;
    e->lead = s->lead;
    e->at_ms = now_ms;
}

/** \brief n bytes handed to the stream at now_ms: the copy of the order moves on by exactly n. */
static inline void sh4der_music_ear_give(sh4der_music_ear_t *e, uint32_t n, uint32_t now_ms) {
    uint32_t left = n, at;
    unsigned t;

    while (left) left -= sh4der_music_seq_take(&e->seq, left, &t, &at);
    e->given = e->given + n < e->given ? UINT32_MAX : e->given + n;
    e->at_ms = now_ms;
}

/** \brief The place heard at now_ms, for a stream that plays `rate` bytes of track a second: the track and the byte in it,
    to the byte. 0 before the stream has started, and while it plays its lead-in. */
static inline int sh4der_music_ear_place(const sh4der_music_ear_t *e, uint32_t now_ms, uint32_t rate, unsigned *track,
                                         uint32_t *pos) {
    uint64_t played = (uint64_t)(now_ms - e->at_ms) * rate / 1000u;
    const uint32_t held = played >= SH4DER_MUSIC_CHIP ? 0u : SH4DER_MUSIC_CHIP - (uint32_t)played;

    if (e->given < e->lead || e->given - e->lead < held) return 0;
    sh4der_music_back_exact(&e->seq, held, track, pos);
    return 1;
}

/* ---- the read-ahead ring --------------------------------------------------------------------- */

/* One thread writes (the reader), one reads (the stream's callback). head and tail only ever grow; the bytes in the ring
   are head - tail. */
typedef struct sh4der_music_ring {
    uint8_t *buf;
    uint32_t size, mask;                      /* size is a power of two */
    volatile uint32_t head, tail;
} sh4der_music_ring_t;

static inline int sh4der_music_ring_init(sh4der_music_ring_t *r, uint8_t *buf, uint32_t size) {
    if (!buf || size < 2u || (size & (size - 1u))) return 0;
    r->buf = buf; r->size = size; r->mask = size - 1u; r->head = r->tail = 0u;
    return 1;
}
static inline uint32_t sh4der_music_ring_used(const sh4der_music_ring_t *r) { return r->head - r->tail; }
static inline uint32_t sh4der_music_ring_free(const sh4der_music_ring_t *r) { return r->size - (r->head - r->tail); }

/** \brief Where the writer may write and how many bytes in one piece (up to the ring's end). */
static inline uint8_t *sh4der_music_ring_wspan(const sh4der_music_ring_t *r, uint32_t *len) {
    const uint32_t off = r->head & r->mask, room = sh4der_music_ring_free(r), to_end = r->size - off;

    *len = room < to_end ? room : to_end;
    return r->buf + off;
}
static inline void sh4der_music_ring_commit(sh4der_music_ring_t *r, uint32_t n) { r->head += n; }

/** \brief Copy n bytes out (across the ring's end) and free them. 0 and nothing taken when fewer than n are there. */
static inline int sh4der_music_ring_pop(sh4der_music_ring_t *r, uint8_t *dst, uint32_t n) {
    const uint32_t off = r->tail & r->mask, first = r->size - off < n ? r->size - off : n;

    if (sh4der_music_ring_used(r) < n) return 0;
    shz_memcpy(dst, r->buf + off, first);
    if (first < n) shz_memcpy(dst + first, r->buf, n - first);
    r->tail += n;
    return 1;
}

/* ---- the player (Dreamcast) ------------------------------------------------------------------ */

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/stream.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct sh4der_music {
    sh4der_music_ring_t ring;
    sh4der_music_seq_t seq;
    sh4der_music_ear_t ear;                   /* the order as the stream received it: the place heard */
    sh4der_music_fader_t fade;                /* the volume over time and the switch's steps */
    uint8_t *mem;                             /* the ring's bytes */
    uint8_t *bounce;                          /* what the stream's callback hands back: 32 KB, 32-byte aligned */
    int volume;                               /* the level to reach */
    int level_set;                            /* the level last sent to the stream */
    int fd[SH4DER_MUSIC_MAX];
    unsigned n;
    uint32_t rate;                            /* the open tracks' rate, Hz */
    snd_stream_hnd_t hnd;
    volatile int run, poll_live, read_live, on;
    volatile int streaming;                   /* the stream is started (it is stopped while a switch loads) */
    volatile int want_load, loaded, load_failed, stuck;
    volatile int halt;                        /* a fade out with no new tracks (sh4der_music_fade_out) */
    int have_stream;                          /* snd_stream_alloc succeeded (a handle may be 0) */
    char next[SH4DER_MUSIC_MAX][SH4DER_MUSIC_PATH];   /* a switch's tracks, kept until the reader opens them */
    unsigned next_n, next_first;
    uint32_t next_at;
    volatile uint32_t underruns, reads, read_fail;
    char why[160];                            /* "playing", or why there is no music */
} __attribute__((aligned(8))) sh4der_music_t;

static sh4der_music_t *sh4der_music_cur_;     /* the stream's callback has no user pointer */

/* The stream asks for bytes (both channels, interleaved) and gets them from the ring, copied: nothing is read from the
   disc here. Fewer than asked for are never handed back (the rest of the half buffer would be stale): the stream gets
   silence and the miss is counted. */
static inline void *sh4der_music_cb_(snd_stream_hnd_t hnd, int req, int *recv) {
    sh4der_music_t *m = sh4der_music_cur_;

    (void)hnd;
    *recv = 0;
    if (!m || !m->bounce || req <= 0 || (unsigned)req > SH4DER_MUSIC_BOUNCE || (req & 7)) return NULL;
    if (!sh4der_music_ring_pop(&m->ring, m->bounce, (uint32_t)req)) { m->underruns++; return NULL; }
    {
        const int old = irq_disable();        /* sh4der_music_heard copies the ear from the frame's thread */
        sh4der_music_ear_give(&m->ear, (uint32_t)req, (uint32_t)timer_ms_gettime64());
        irq_restore(old);
    }
    *recv = req;
    return m->bounce;
}

/* One disc read into the ring: up to SH4DER_MUSIC_READ bytes of the track that is next. 1 when it read, 0 when the
   ring has no room for a read, -1 when the read failed. */
static inline int sh4der_music_read_(sh4der_music_t *m) {
    uint32_t room, len, at;
    unsigned track;
    uint8_t *dst;
    ssize_t got;

    dst = sh4der_music_ring_wspan(&m->ring, &room);
    if (room < SH4DER_MUSIC_SECTOR) return 0;
    if (sh4der_music_ring_free(&m->ring) < SH4DER_MUSIC_READ) return 0;
    len = room < SH4DER_MUSIC_READ ? room : SH4DER_MUSIC_READ;
    len = sh4der_music_seq_take(&m->seq, len, &track, &at);
    if (fs_seek(m->fd[track], (off_t)(SH4DER_MUSIC_SECTOR + at), SEEK_SET) < 0) return -1;
    got = fs_read(m->fd[track], dst, len);
    if (got != (ssize_t)len) return -1;
    sh4der_music_ring_commit(&m->ring, len);
    m->reads++;
    return 1;
}

static inline void sh4der_music_close_(sh4der_music_t *m) {
    unsigned i;

    for (i = 0; i < SH4DER_MUSIC_MAX; i++) if (m->fd[i] >= 0) { fs_close(m->fd[i]); m->fd[i] = -1; }
    m->n = 0;
}

/* Open the n track files (any open ones are closed first), check them, and set the order at byte `at` of track `first`.
   1 when they can play; 0 with m->why saying why, and nothing left open. Reads the disc. */
static inline int sh4der_music_open_(sh4der_music_t *m, const char *const *paths, unsigned n, unsigned first, uint32_t at) {
    static uint8_t head[SH4DER_MUSIC_SECTOR] __attribute__((aligned(32)));
    uint32_t size[SH4DER_MUSIC_MAX];
    sh4der_music_info_t info, ref = { 0, 0, 0 };
    unsigned i;

    sh4der_music_close_(m);
    if (n == 0u || n > SH4DER_MUSIC_MAX) { snprintf(m->why, sizeof m->why, "music off: no tracks"); return 0; }
    m->n = n;
    for (i = 0; i < n; i++) {
        m->fd[i] = fs_open(paths[i], O_RDONLY);
        if (m->fd[i] < 0) { snprintf(m->why, sizeof m->why, "music off: %.60s is not on the disc", paths[i]); goto fail; }
        if (fs_read(m->fd[i], head, SH4DER_MUSIC_SECTOR) != (ssize_t)SH4DER_MUSIC_SECTOR || !sh4der_music_hdr_parse(head, &info)) {
            snprintf(m->why, sizeof m->why, "music off: %.60s is not a track file", paths[i]); goto fail;
        }
        if (fs_total(m->fd[i]) < (ssize_t)(SH4DER_MUSIC_SECTOR + info.bytes)) {
            snprintf(m->why, sizeof m->why, "music off: %.60s is shorter than its header says", paths[i]); goto fail;
        }
        if (i == 0u) ref = info;
        else if (info.rate != ref.rate) { snprintf(m->why, sizeof m->why, "music off: the tracks' rates differ"); goto fail; }
        size[i] = info.bytes;
    }
    if (!sh4der_music_seq_init(&m->seq, n, size, first) || (at && !sh4der_music_seq_seek(&m->seq, first, at))) {
        snprintf(m->why, sizeof m->why, "music off: the track sizes or the place are not usable"); goto fail;
    }
    m->rate = ref.rate;
    return 1;
fail:
    sh4der_music_close_(m);
    return 0;
}

/* A switch's load, in the reader thread while the stream is stopped (nothing reads the ring): the new tracks opened, the
   ring emptied, one sector of silence first, then half the ring read ahead. */
static inline void sh4der_music_load_(sh4der_music_t *m) {
    const char *paths[SH4DER_MUSIC_MAX];
    unsigned i;

    for (i = 0; i < m->next_n; i++) paths[i] = m->next[i];
    m->want_load = 0;
    m->stuck = 0;
    m->ring.head = m->ring.tail = 0u;
    if (!sh4der_music_open_(m, paths, m->next_n, m->next_first, m->next_at)) { m->on = 0; m->load_failed = 1; return; }
    sh4der_music_seq_lead(&m->seq);
    sh4der_music_ear_start(&m->ear, &m->seq, (uint32_t)timer_ms_gettime64());   /* the stream is stopped: no callback runs */
    while (sh4der_music_ring_used(&m->ring) < SH4DER_MUSIC_RING / 2u) {
        if (sh4der_music_read_(m) != 1) {
            snprintf(m->why, sizeof m->why, "music off: the first disc reads of the new tracks failed");
            m->on = 0; m->load_failed = 1; return;
        }
    }
    snprintf(m->why, sizeof m->why, "music playing, %u Hz, volume %d", (unsigned)m->rate, m->volume);
    m->loaded = 1;
}

static inline void *sh4der_music_reader_(void *arg) {
    sh4der_music_t *m = arg;

    while (m->run) {
        int r;

        if (m->want_load) { sh4der_music_load_(m); continue; }
        if (m->stuck || m->load_failed) { thd_sleep(20); continue; }
        r = sh4der_music_read_(m);
        if (r < 0) { m->read_fail++; snprintf(m->why, sizeof m->why, "music stopped: a disc read failed"); m->on = 0; m->stuck = 1; }
        else if (r == 0) thd_sleep(20);
    }
    m->read_live = 0;
    return NULL;
}

/* Every call on the stream is made here (or before the threads start, or after they end). */
static inline void *sh4der_music_poller_(void *arg) {
    sh4der_music_t *m = arg;

    while (m->run) {
        const uint32_t now = (uint32_t)timer_ms_gettime64();
        int go, old;

        if (m->streaming) snd_stream_poll(m->hnd);
        old = irq_disable();                  /* sh4der_music_switch may begin a fade from another thread */
        go = sh4der_music_fader_step(&m->fade, now, m->loaded);
        irq_restore(old);
        if (go == SH4DER_MUSIC_GO_STOP) {
            snd_stream_volume(m->hnd, 0);
            snd_stream_stop(m->hnd);          /* the stream's handle, its two channels and the driver stay */
            m->streaming = 0;
            m->level_set = 0;
            m->loaded = 0;
            if (!m->halt) m->want_load = 1;
        } else if (go == SH4DER_MUSIC_GO_START) {
            m->loaded = 0;
            snd_stream_start_adpcm(m->hnd, m->rate, 1);
            snd_stream_volume(m->hnd, m->fade.level);
            m->level_set = m->fade.level;
            m->streaming = 1;
            m->on = 1;
        } else if (m->streaming && m->fade.level != m->level_set) {
            snd_stream_volume(m->hnd, m->fade.level);
            m->level_set = m->fade.level;
        }
        thd_sleep(10);
    }
    m->poll_live = 0;
    return NULL;
}

/* The threads told to end and waited for, the stream destroyed, the files closed; the sound driver shut down too when
   `driver` is 1. */
static inline void sh4der_music_end_(sh4der_music_t *m, int driver) {
    unsigned waited = 0;

    if (!m->have_stream && !m->run && !m->mem && !m->bounce) return;
    m->run = 0;
    while ((m->poll_live || m->read_live) && waited < 300u) { thd_sleep(10); waited++; }   /* a read on a real drive may take a while */
    if (m->have_stream) {
        snd_stream_destroy(m->hnd);
        if (driver) { snd_stream_shutdown(); snd_shutdown(); }
    }
    sh4der_music_close_(m);
    if (!m->read_live && !m->poll_live) { free(m->mem); free(m->bounce); }    /* a thread still in a read keeps its buffers: leaked, not freed under it */
    m->mem = NULL;
    m->bounce = NULL;
    m->have_stream = 0;
    m->streaming = 0;
    m->on = 0;
    sh4der_music_cur_ = NULL;
}

/** \brief Stop the music and give the sound driver back (the AICA is shut down, sound effects included). Use it before a
    program is started. Safe to call when it never started. */
static inline void sh4der_music_stop(sh4der_music_t *m) {
    sh4der_music_end_(m, 1);
}

/** \brief Stop the music and keep the sound driver: the stream and its two channels are freed, and effects loaded with
    snd_sfx_load stay loaded and playable. The program shuts the driver down itself (snd_shutdown) when it is done with
    sound. Safe to call when it never started. */
static inline void sh4der_music_release(sh4der_music_t *m) {
    sh4der_music_end_(m, 0);
}

/** \brief The place being heard now: the track and the byte in its data, to the byte (one byte per stereo sample, so
    pos / music.rate is the time in the track in seconds). For something that follows the music in a frame, such as a
    beat (sh4der_beat.h). 0 when it is not playing, once a fade has stopped the stream, while a switch loads, and while
    the stream plays its lead-in after a switch. Call it from a frame, not from the stream's callback. */
static inline int sh4der_music_heard(const sh4der_music_t *m, unsigned *track, uint32_t *pos) {
    sh4der_music_ear_t e;
    int old;

    if (!m->on || m->n == 0u || !m->streaming || m->fade.phase == SH4DER_MUSIC_LOADING) return 0;
    old = irq_disable();                      /* the callback moves the ear on from the poller's thread */
    e = m->ear;
    irq_restore(old);
    return sh4der_music_ear_place(&e, (uint32_t)timer_ms_gettime64(), m->rate, track, pos);
}

/** \brief Where the music is: the place heard (sh4der_music_heard) rounded down to a whole sector, for
    sh4der_music_start_at or sh4der_music_switch. 0 when sh4der_music_heard gives 0. */
static inline int sh4der_music_where(const sh4der_music_t *m, unsigned *track, uint32_t *pos) {
    if (!sh4der_music_heard(m, track, pos)) return 0;
    *pos &= ~(SH4DER_MUSIC_SECTOR - 1u);
    return 1;
}

/** \brief Open the n track files, read ahead, start the stream and the two threads. Returns 1 when it plays; 0 when not,
    with m->why saying why (the menu then stays silent). Reads the disc: call it from a load tick. */
static inline int sh4der_music_start_at(sh4der_music_t *m, const char *const *paths, unsigned n, unsigned first, uint32_t at,
                                        int volume, int ramp_ms) {
    unsigned i;

    KSMA_ZERO_OBJECT(m);
    for (i = 0; i < SH4DER_MUSIC_MAX; i++) m->fd[i] = -1;
    if (!sh4der_music_open_(m, paths, n, first, at)) return 0;
    sh4der_music_ear_start(&m->ear, &m->seq, (uint32_t)timer_ms_gettime64());
    m->volume = volume;
    sh4der_music_fader_init(&m->fade, volume, ramp_ms > 0 ? (uint32_t)ramp_ms : 0u, (uint32_t)timer_ms_gettime64());
    m->bounce = aligned_alloc(32, SH4DER_MUSIC_BOUNCE);
    m->mem = aligned_alloc(32, SH4DER_MUSIC_RING);
    if (!m->bounce || !m->mem || !sh4der_music_ring_init(&m->ring, m->mem, SH4DER_MUSIC_RING)) { snprintf(m->why, sizeof m->why, "music off: no RAM for the ring"); goto fail; }
    while (sh4der_music_ring_used(&m->ring) < SH4DER_MUSIC_RING / 2u) {      /* the first half second or more: read here, in the load tick */
        if (sh4der_music_read_(m) != 1) { snprintf(m->why, sizeof m->why, "music off: the first disc reads failed"); goto fail; }
    }
    sh4der_music_cur_ = m;
    if (snd_stream_init() < 0) { snprintf(m->why, sizeof m->why, "music off: the sound driver did not start"); goto fail; }
    m->hnd = snd_stream_alloc(sh4der_music_cb_, SND_STREAM_BUFFER_MAX_ADPCM);
    if (m->hnd == SND_STREAM_INVALID) {
        snd_stream_shutdown(); snd_shutdown();
        snprintf(m->why, sizeof m->why, "music off: no stream could be made"); goto fail;
    }
    m->have_stream = 1;
    m->run = m->poll_live = m->read_live = 1;
    m->on = 1;
    m->streaming = 1;
    snd_stream_start_adpcm(m->hnd, m->rate, 1);
    snd_stream_volume(m->hnd, m->fade.level);
    m->level_set = m->fade.level;
    thd_create(1, sh4der_music_poller_, m);
    thd_create(1, sh4der_music_reader_, m);
    snprintf(m->why, sizeof m->why, "music playing, %u Hz, volume %d", (unsigned)m->rate, volume);
    return 1;
fail:
    sh4der_music_close_(m);
    free(m->mem);
    free(m->bounce);
    m->mem = NULL;
    m->bounce = NULL;
    sh4der_music_cur_ = NULL;
    return 0;
}

/** \brief Start at the beginning of track `first`, at the full volume. */
static inline int sh4der_music_start(sh4der_music_t *m, const char *const *paths, unsigned n, unsigned first, int volume) {
    return sh4der_music_start_at(m, paths, n, first, 0u, volume, 0);
}

/** \brief Change to other tracks while the music plays. It fades out over fade_out_ms, stops the stream, opens the n new
    files and reads ahead (in the player's reader thread: no disc read in the caller), starts the stream at byte `at` of
    track `first`, and fades in over fade_in_ms. The new tracks then loop in their own order. The sound driver, the stream's
    handle and its two channels stay, so loaded effects keep playing. The new tracks may have another rate than the old ones.
    Returns 1 when the switch begins; 0 when the music was never started, a switch is already fading out or loading, or the
    arguments are not usable (n 0 or over SH4DER_MUSIC_MAX, first not under n, a path of SH4DER_MUSIC_PATH bytes or more).
    `paths` is copied: it need not outlive the call. A switch whose files fail leaves the music silent with m->why saying
    why; a later switch may try again. */
static inline int sh4der_music_switch(sh4der_music_t *m, const char *const *paths, unsigned n, unsigned first, uint32_t at,
                                      int fade_out_ms, int fade_in_ms) {
    const uint32_t out = fade_out_ms > 0 ? (uint32_t)fade_out_ms : 0u, in = fade_in_ms > 0 ? (uint32_t)fade_in_ms : 0u;
    unsigned i;
    int ok, old;

    if (!m->have_stream || !m->run || n == 0u || n > SH4DER_MUSIC_MAX || first >= n) return 0;
    for (i = 0; i < n; i++) if (!paths[i] || strlen(paths[i]) >= SH4DER_MUSIC_PATH) return 0;
    if (m->want_load || m->fade.phase == SH4DER_MUSIC_FADING_OUT ||
        (m->fade.phase == SH4DER_MUSIC_LOADING && !m->load_failed && !m->halt)) return 0;
    for (i = 0; i < n; i++) strcpy(m->next[i], paths[i]);
    m->next_n = n;
    m->next_first = first;
    m->next_at = at;
    old = irq_disable();
    if (m->fade.phase == SH4DER_MUSIC_LOADING) {   /* stopped after a fade out, or the last switch's files failed: load these */
        m->fade.in_ms = in;
        m->load_failed = 0;
        m->halt = 0;
        m->want_load = 1;
        ok = 1;
    } else {
        ok = sh4der_music_fader_begin(&m->fade, (uint32_t)timer_ms_gettime64(), out, in);
    }
    irq_restore(old);
    return ok;
}

/** \brief 1 while a switch is fading out or loading (sh4der_music_where gives 0 then); 0 once the new tracks play, or when a
    switch's files failed (m->why says why). */
static inline int sh4der_music_switching(const sh4der_music_t *m) {
    return m->have_stream && (m->fade.phase == SH4DER_MUSIC_FADING_OUT ||
                              (m->fade.phase == SH4DER_MUSIC_LOADING && !m->load_failed && !m->halt));
}

/** \brief Fade the music out over fade_out_ms and stop the stream, with nothing after it: for a menu that hands over to
    another program. Keep sh4der_music_where first if the music is to carry on later. Call sh4der_music_stop once
    sh4der_music_silent gives 1 (a stop before that cuts the fade short). A later sh4der_music_switch starts other tracks
    with a fade in. 0 when the music was never started, or a switch is already fading out or loading. */
static inline int sh4der_music_fade_out(sh4der_music_t *m, int fade_out_ms) {
    int ok, old;

    if (!m->have_stream || !m->run || m->want_load) return 0;
    old = irq_disable();
    ok = sh4der_music_fader_begin(&m->fade, (uint32_t)timer_ms_gettime64(), fade_out_ms > 0 ? (uint32_t)fade_out_ms : 0u, 0u);
    if (ok) m->halt = 1;
    irq_restore(old);
    return ok;
}

/** \brief 1 when nothing plays: the stream is stopped after a fade out or during a switch's load, or the music never
    started. */
static inline int sh4der_music_silent(const sh4der_music_t *m) {
    return !m->have_stream || !m->streaming;
}
#endif /* _arch_dreamcast */

#endif /* SH4DER_MUSIC_H */
