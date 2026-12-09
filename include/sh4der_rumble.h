/* SH4DER-PVR: buzz the rumble pack

   include/sh4der_rumble.h
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   A game asks for a buzz of a given strength that lasts a given number of frames, and calls one update per frame.
   The buzz goes to the first rumble pack KallistiOS finds (port A first), through its rumble pack driver (purupuru).
   With no pack plugged in, every call does nothing. A pack plugged in or pulled out while the game runs is picked up
   on the next update.

   While a buzz runs, a second one replaces it when it is at least as strong, and then lasts as long as the longer of
   the two; a weaker one is dropped. The pack is told to start or change only when the wanted strength changes, so
   the update sends nothing on most frames. A send that finds the controller bus busy is tried again on the next
   update.

   The plain part (the strength levels and the 32-bit word the pack is sent) is below and builds on a host. The calls
   that reach the pack are in src/sh4der_rumble.c, Dreamcast only.

   How to use it and its settings: wiki/effects/rumble.md
   Start with: sh4der_rumble_buzz(1.0f, 12) for a hit, sh4der_rumble_buzz(0.4f, 6) for a small knock
   Do:         call sh4der_rumble_init once after KallistiOS starts, sh4der_rumble_update once per frame, and
               sh4der_rumble_stop before the game returns to the menu, exits, or stops calling the update (a pause
               screen, a loading screen): a buzz keeps going until the pack is told to stop
   Do not:     call it from an interrupt or a second thread; the state is the program's one copy
   Maturity:   wiki/features.md
*/

#ifndef SH4DER_RUMBLE_H
#define SH4DER_RUMBLE_H

#include <stdint.h>
#include "sh4der_core.h"

#define SH4DER_RUMBLE_LEVELS   7u      /* strength levels the pack has, 1 the weakest; 0 is still */
#define SH4DER_RUMBLE_FREQ     26u     /* the motor's vibration frequency setting, 4 to 59 on most packs */
#define SH4DER_RUMBLE_STOP_MS  50u     /* the longest sh4der_rumble_stop waits for the controller bus, ms */

/* The pack's level for a strength 0 .. 1: 0 for 0 or less, else 1 .. SH4DER_RUMBLE_LEVELS. */
static inline unsigned sh4der_rumble_level(float strength) {
    if (!(strength > 0.0f)) return 0u;
    return 1u + (unsigned)(sh4der_sat_(strength) * (float)(SH4DER_RUMBLE_LEVELS - 1u) + 0.5f);
}

/* The 32-bit word the pack is sent for a level: continuous vibration of motor 1 at that forward strength, at
   SH4DER_RUMBLE_FREQ, until the next word. Level 0 is the stop word (motor 1, everything else 0). */
static inline uint32_t sh4der_rumble_word(unsigned level) {
    if (level == 0u) return 1u << 4;
    if (level > SH4DER_RUMBLE_LEVELS) level = SH4DER_RUMBLE_LEVELS;
    return 1u | (1u << 4) | ((uint32_t)level << 12) | ((uint32_t)SH4DER_RUMBLE_FREQ << 16);
}

#ifdef _arch_dreamcast

/* Forget any buzz and look for a pack. Call once after KallistiOS starts. */
void sh4der_rumble_init(void);

/* Ask for a buzz: strength 0 .. 1, lasting `frames` updates. A strength of 0 or less, or 0 frames, does nothing. */
void sh4der_rumble_buzz(float strength, unsigned frames);

/* Once per frame: finds the pack, starts, changes or stops the buzz, and counts its frames down. */
void sh4der_rumble_update(void);

/* Stop now, and forget any buzz. Waits up to SH4DER_RUMBLE_STOP_MS for the controller bus. Safe with no pack. */
void sh4der_rumble_stop(void);

/* 1 when a rumble pack was plugged in at the last update or init, else 0. */
int sh4der_rumble_present(void);

#endif /* _arch_dreamcast */

#endif /* SH4DER_RUMBLE_H */
