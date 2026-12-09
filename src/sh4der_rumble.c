/* SH4DER-PVR: buzz the rumble pack (the calls that reach the pack, Dreamcast only)

   src/sh4der_rumble.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   How to use it: include/sh4der_rumble.h and wiki/effects/rumble.md.
*/

#include "sh4der_rumble.h"

#ifdef _arch_dreamcast

#include <kos.h>
#include <dc/maple.h>
#include <dc/maple/purupuru.h>

static maple_device_t *dev;   /* the pack the last update found, or NULL */
static unsigned want;         /* the level the game asks for now */
static int sent;              /* the level the pack was last told, -1 when it is not known */
static unsigned left;         /* updates left in the buzz */

/* The first rumble pack on the bus. A different pack from last time starts still. */
static void find(void) {
    maple_device_t *d = maple_enum_type(0, MAPLE_FUNC_PURUPURU);

    if (d != dev) sent = 0;
    dev = d;
}

void sh4der_rumble_init(void) {
    dev = NULL;
    want = 0u;
    left = 0u;
    sent = 0;
    find();
}

void sh4der_rumble_buzz(float strength, unsigned frames) {
    const unsigned level = sh4der_rumble_level(strength);

    if (level == 0u || frames == 0u) return;
    if (left > 0u && level < want) return;   /* a weaker buzz while a stronger one runs */
    if (left > 0u && left > frames) frames = left;
    want = level;
    left = frames;
}

void sh4der_rumble_update(void) {
    find();
    if (dev && (int)want != sent && purupuru_rumble_raw(dev, sh4der_rumble_word(want)) == MAPLE_EOK)
        sent = (int)want;
    if (left > 0u && --left == 0u)
        want = 0u;   /* the stop goes out on the next update */
}

void sh4der_rumble_stop(void) {
    const uint64_t t0 = timer_ms_gettime64();

    want = 0u;
    left = 0u;
    find();
    while (dev && sent != 0) {   /* -1 too: a pack whose state is not known is told to stop */
        if (purupuru_rumble_raw(dev, sh4der_rumble_word(0u)) == MAPLE_EOK) {
            sent = 0;
            break;
        }
        if (timer_ms_gettime64() - t0 >= SH4DER_RUMBLE_STOP_MS) break;
        thd_sleep(1);
    }
}

int sh4der_rumble_present(void) {
    return dev != NULL;
}

#endif /* _arch_dreamcast */
