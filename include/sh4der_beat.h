/*
   SH4DER-PVR: the beat of a song from the place being heard, for effects that step and pulse with the music

   include/sh4der_beat.h
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Wiki page:  wiki/effects/music.md (step 12, and each song's tempo and first beat)
   Maturity:   wiki/features.md
   Start with: the song's tempo in beats per minute and the time of its first beat in milliseconds, both measured from the
               track's own data (the converter adds nothing at its start, so the times in the WAV are the times in the
               track); 4 beats to a bar.
   Do:         take the place from sh4der_music_heard once per frame and work out everything from it: the beat, the bar,
               a pulse, a step. Nothing is kept from one frame to the next, so a resume, a loop back to the track's start
               and a dropped frame all land on the right beat.
   Do not:     take the place from sh4der_music_where (it is rounded down to a whole sector), or use one song's tempo for
               another track of the same set: check the track number first.
   Needs:      SH4ZAM (through sh4der_core.h).

   A beat is a whole number and a phase. The beat counts from the first beat of the track: 0 on it, negative before it.
   The phase is 0 on a beat and rises to 1 at the next. A bar is per_bar beats, its first beat on beat 0.

     static sh4der_beat_t beat;
     sh4der_beat_init(&beat, bpm, first_ms, 4);                            (once; 0 when the numbers are not usable)
     ...
     sh4der_beat_at_t at;
     if (sh4der_music_heard(&music, &track, &pos)) {                       (once per frame)
         sh4der_beat_at(&beat, sh4der_beat_ms(pos, music.rate), &at);
         glow   = sh4der_beat_pulse(at.phase, 0.5f);                       (1 on the beat, gone half a beat later)
         offset = sh4der_beat_step(&at, 0.25f) * cell;                     (one cell per beat, moved over a quarter beat)
         accent = at.in_bar == 0u ? glow : 0.0f;                           (the first beat of each bar only)
     }

   All of it is plain arithmetic on the time: a host runs the same numbers as the console (test/beat_test.c).
*/

#ifndef SH4DER_BEAT_H
#define SH4DER_BEAT_H

#include <stdint.h>
#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \brief A song's beat: its tempo, its first beat and its bar. Made by sh4der_beat_init. */
typedef struct sh4der_beat {
    float first_ms;                           /**< \brief the first beat's time in the track, ms */
    float per_ms;                             /**< \brief beats per millisecond: bpm / 60000 */
    float beat_ms;                            /**< \brief one beat, ms */
    float inv_bar;                            /**< \brief 1 / per_bar */
    uint32_t per_bar;                         /**< \brief beats in a bar */
} sh4der_beat_t;

/** \brief Where a time falls in the beat. Filled by sh4der_beat_at. */
typedef struct sh4der_beat_at {
    int32_t beat;                             /**< \brief beats since the first: 0 on it, negative before it */
    float phase;                              /**< \brief 0 on the beat, rising toward 1 at the next */
    int32_t bar;                              /**< \brief bars since the first beat: 0 from it, negative before it */
    uint32_t in_bar;                          /**< \brief the beat in its bar, 0 .. per_bar - 1 */
    float bar_phase;                          /**< \brief 0 on the bar's first beat, rising toward 1 at the next bar */
} sh4der_beat_at_t;

/** \brief Set a song's beat: `bpm` beats per minute, the first beat `first_ms` into the track, `per_bar` beats to a bar.
    Returns 1; 0 when bpm is not above 0 (or not a number) or per_bar is 0, and the beat is left as it was. */
static inline int sh4der_beat_init(sh4der_beat_t *b, float bpm, float first_ms, uint32_t per_bar) {
    if (!(bpm > 0.0f) || !(bpm < 1.0e6f) || per_bar == 0u || !(first_ms == first_ms)) return 0;
    b->first_ms = first_ms;
    b->per_ms = bpm * (1.0f / 60000.0f);
    b->beat_ms = 60000.0f * sh4der_recip_pos_(bpm);
    b->inv_bar = sh4der_recip_pos_((float)per_bar);
    b->per_bar = per_bar;
    return 1;
}

/** \brief The time in milliseconds of byte `pos` of a track's data played at `rate` (one byte per stereo sample, as
    sh4der_music_heard gives it). 0 when rate is 0. */
static inline float sh4der_beat_ms(uint32_t pos, uint32_t rate) {
    if (rate == 0u) return 0.0f;
    return (float)(pos / rate) * 1000.0f + (float)(pos % rate) * 1000.0f * sh4der_recip_pos_((float)rate);
}

/** \brief Where `ms` (a time in the track) falls in the beat. */
static inline void sh4der_beat_at(const sh4der_beat_t *b, float ms, sh4der_beat_at_t *o) {
    const float x = (ms - b->first_ms) * b->per_ms;
    float whole = sh4der_floor_(x), phase = x - whole;
    int32_t beat, bar;

    if (phase >= 1.0f) { whole += 1.0f; phase = 0.0f; }     /* rounding at a beat: it belongs to the beat it starts */
    if (phase < 0.0f) phase = 0.0f;
    beat = (int32_t)whole;
    bar = beat >= 0 ? (int32_t)((uint32_t)beat / b->per_bar)
                    : -(int32_t)(((uint32_t)(-(beat + 1)) / b->per_bar) + 1u);
    o->beat = beat;
    o->phase = phase;
    o->bar = bar;
    o->in_bar = (uint32_t)(beat - bar * (int32_t)b->per_bar);
    o->bar_phase = sh4der_sat_(((float)o->in_bar + phase) * b->inv_bar);
}

/** \brief A pulse on each beat: 1 on the beat, falling to 0 at `width` of a beat (0 .. 1) and staying 0 to the next.
    It falls fast at first and slowly at the end (the square of a straight fall). A width not above 0 gives 0. */
static inline float sh4der_beat_pulse(float phase, float width) {
    float k;

    if (!(width > 0.0f)) return 0.0f;
    k = 1.0f - phase * sh4der_recip_pos_(width);
    return k > 0.0f ? k * k : 0.0f;
}

/** \brief A count that steps once per beat: the beat number, plus a move from 0 to 1 over the first `move` of each beat
    (0 .. 1), eased at both ends (3s^2 - 2s^3), then held to the next beat. It never goes back and never jumps, except
    where move is not above 0: then it jumps by 1 on each beat. Multiply it by a cell's size to move a grid one cell per
    beat. */
static inline float sh4der_beat_step(const sh4der_beat_at_t *at, float move) {
    float s;

    if (!(move > 0.0f)) return (float)at->beat + 1.0f;
    s = sh4der_sat_(at->phase * sh4der_recip_pos_(move));
    return (float)at->beat + s * s * (3.0f - 2.0f * s);
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_BEAT_H */
