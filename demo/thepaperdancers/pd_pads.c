/* The Paper Dancers: the four pads and the autopilot

   demo/thepaperdancers/pd_pads.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   What this module does (pd.h, "pd_pads.c"): reads the controller in each of the four ports (by port, so a pad keeps its
   plane), the stick and the D-pad as one direction, the triggers, the buttons held and the presses since the last rule
   step. It counts how long Start is held on each port (two seconds gives the seat back to the autopilot), how long no
   button has been pressed anywhere (30 seconds starts the attract mode). The autopilot gives a seat its stick and buttons from the time, its plane and the nearest
   threat only, so the attract mode plays the same way every time.

   THE AUTOPILOT. A seat with no pad (every seat in the attract mode) weaves gently in its box on its own slow curve, so
   the four planes never move as one. Given a threat closer than 7 metres (a shot or an enemy about to strike), it moves
   away from it, and rolls when it is closer than 3. Given one further off (something to shoot, or a pickup), it lines
   up on it across and up, and fires while it is in line. Ground targets are lined up across only. */

#include <kos.h>
#include <string.h>
#include "pd.h"

#define PD_DEAD 0.2f                        /* the stick's dead zone, of its full travel */

pd_pads_t pd_pads;
static unsigned last[PD_PLAYERS];
static uint64_t last_us, input_us;

void pd_pads_init(void) {
    memset(&pd_pads, 0, sizeof pd_pads);
    memset(last, 0, sizeof last);
    last_us = input_us = timer_us_gettime64();
}

static float axis(int raw) {
    const float a = (float)raw * (1.0f / 127.0f);

    return a > PD_DEAD ? a : (a < -PD_DEAD ? a : 0.0f);
}

void pd_pads_read(void) {
    const uint64_t now = timer_us_gettime64();
    const float dt = (float)(now - last_us) * 1.0e-6f;
    unsigned p;

    last_us = now;
    for (p = 0; p < PD_PLAYERS; p++) {
        maple_device_t *dev = maple_enum_dev((int)p, 0);
        cont_state_t *st = dev && (dev->info.functions & MAPLE_FUNC_CONTROLLER) ? (cont_state_t *)maple_dev_status(dev) : NULL;
        pd_input_t *in = &pd_pads.pad[p];
        const unsigned held = st ? st->buttons : 0u;

        pd_pads.present[p] = st != NULL;
        in->hit |= held & ~last[p];
        in->held = held;
        last[p] = held;
        in->sx = st ? axis(st->joyx) : 0.0f;
        in->sy = st ? -axis(st->joyy) : 0.0f;
        if (held & CONT_DPAD_LEFT) in->sx = -1.0f;
        if (held & CONT_DPAD_RIGHT) in->sx = 1.0f;
        if (held & CONT_DPAD_UP) in->sy = 1.0f;
        if (held & CONT_DPAD_DOWN) in->sy = -1.0f;
        in->lt = st ? (float)st->ltrig * (1.0f / 255.0f) : 0.0f;
        in->rt = st ? (float)st->rtrig * (1.0f / 255.0f) : 0.0f;
        pd_pads.start_held[p] = (held & CONT_START) ? pd_pads.start_held[p] + dt : 0.0f;
        if (in->hit) input_us = now;
    }
    pd_pads.idle_s = (float)(now - input_us) * 1.0e-6f;
}

void pd_pads_consume(void) {
    unsigned p;

    for (p = 0; p < PD_PLAYERS; p++) pd_pads.pad[p].hit = 0u;
}

#define PD_DODGE_M2 49.0f                   /* a threat nearer than 7 m is dodged */
#define PD_ROLL_M2  9.0f                    /* nearer than 3 m: a barrel roll as well */

void pd_autopilot(unsigned seat, float t, const pd_plane_t *plane, const float threat[3], pd_input_t *out) {
    const float k = (float)seat;
    float s1, c1, s2, c2, s3, c3;

    memset(out, 0, sizeof *out);
    sh4der_sincos_(0.9f * t + 1.7f * k, &s1, &c1);
    sh4der_sincos_(2.3f * t + 0.6f * k, &s2, &c2);
    sh4der_sincos_(0.7f * t + 2.1f * k, &s3, &c3);
    out->sx = 0.5f * s1 + 0.15f * s2 - 0.5f * (plane ? plane->box[0] : 0.0f);   /* the weave: a slow curve of its own */
    out->sy = 0.4f * s3 + 0.1f * c2 - 0.5f * (plane ? plane->box[1] : 0.0f);    /* per seat, drawn back to its place */
    (void)c1;
    (void)c3;
    if (!threat || !plane) return;

    {
        const float dx = threat[0] - plane->pos[0], dy = threat[1] - plane->pos[1], dz = threat[2] - plane->pos[2];
        const float d2 = sh4der_len3_(dx, dy, dz);

        if (d2 < PD_DODGE_M2) {             /* dodge: away from it across, and up or down away from it */
            const float side = shz_fabsf(dx) > 0.15f ? (dx > 0.0f ? -1.0f : 1.0f) : (seat & 1u ? 1.0f : -1.0f);

            out->sx = side;
            out->sy = dy > 0.0f ? -0.8f : 0.8f;
            if (d2 < PD_ROLL_M2) { out->hit |= CONT_B; out->held |= CONT_B; }
            return;
        }
        /* line up on it and fire while in line; a target on the ground is lined up across only */
        out->sx = sh4der_clamp_(dx, -1.0f, 1.0f) + 0.1f * s2;   /* toward it, slowing as it lines up */
        if (dy > -2.0f) out->sy = sh4der_clamp_(dy, -1.0f, 1.0f);
        if (dz < -2.0f && shz_fabsf(dx) < 1.3f && (dy < -2.0f || shz_fabsf(dy) < 1.1f)) out->held |= CONT_A;
    }
}
