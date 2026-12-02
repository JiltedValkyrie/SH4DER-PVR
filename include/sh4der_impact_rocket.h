/*
   ██████╗  ██████╗  ██████╗██╗  ██╗███████╗████████╗
   ██╔══██╗██╔═══██╗██╔════╝██║ ██╔╝██╔════╝╚══██╔══╝
   ██████╔╝██║   ██║██║     █████╔╝ █████╗     ██║
   ██╔══██╗██║   ██║██║     ██╔═██╗ ██╔══╝     ██║
   ██║  ██║╚██████╔╝╚██████╗██║  ██╗███████╗   ██║
   ╚═╝  ╚═╝ ╚═════╝  ╚═════╝╚═╝  ╚═╝╚══════╝   ╚═╝

   SH4DER-PVR: impact, the rocket (a flash, a fireball, smoke, a shock ring, debris, a scorch)

   sh4der_impact_rocket.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   Settings: wiki/effects/impact.md
   Start with: the rocket table below as it is
   Do:        include sh4der_impact.h: this file is part of it
   Do not:     include it on its own
*/

/** \file    sh4der_impact_rocket.h
    \brief   The rocket's layers of sh4der_impact.h, which includes it after the layer type. The camera shake is
             sh4der_shake.h (sh4der_impact_shake sums it over the live impacts).

    Version and maturity: wiki/status/maturity.md
    \author Jilted Valkyrie
*/

#ifndef SH4DER_IMPACT_ROCKET_H
#define SH4DER_IMPACT_ROCKET_H

/** \brief A rocket: a flash, a fireball, smoke, a shock ring on the ground, tumbling debris (punch-through), a scorch and
    its embers. Tune on screen. */
static const sh4der_impact_layer_t sh4der_impact_rocket_layers[] = {
    /*  n  cell                blend                flags                                     life                  step                  half0  half1  argb0        argb1        hold   col   lift   scat  up0   up1    side  spin  min   show */
    {   1, SH4DER_IMPACT_PUFF, SH4DER_IMPACT_ADD,   SH4DER_IMPACT_EASE,                       SH4DER_IMPACT_T_(14), 0.0f,                 1.5f,  5.0f,  0xFFFFF4D0u, 0x00FF6A2Bu, 0.0f,  0.0f, 1.0f,  0.0f, 0.0f, 0.0f,  0.0f, 0.0f, 3.0f, 0.0f },
    {   3, SH4DER_IMPACT_PUFF, SH4DER_IMPACT_ADD,   SH4DER_IMPACT_EASE,                       SH4DER_IMPACT_T_(26), SH4DER_IMPACT_T_(4),  1.0f,  3.0f,  0xFFFFB040u, 0x00C02000u, 0.0f,  0.0f, 1.0f,  0.8f, 1.5f, 3.0f,  1.0f, 0.0f, 2.0f, 0.0f },
    {   4, SH4DER_IMPACT_PUFF, SH4DER_IMPACT_BLEND, SH4DER_IMPACT_EASE,                       SH4DER_IMPACT_T_(80), SH4DER_IMPACT_T_(10), 1.2f,  3.5f,  0xB0504C48u, 0x00706C68u, 0.25f, 0.0f, 1.0f,  0.0f, 1.0f, 2.0f,  0.6f, 0.0f, 2.0f, 0.0f },
    {   1, SH4DER_IMPACT_RING, SH4DER_IMPACT_ADD,   SH4DER_IMPACT_FLAT | SH4DER_IMPACT_EASE,  SH4DER_IMPACT_T_(20), 0.0f,                 0.6f,  13.0f, 0xC0FFE0B0u, 0x00FF6A2Bu, 0.0f,  0.0f, 0.04f, 0.0f, 0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f },
    {  12, SH4DER_IMPACT_BLOT, SH4DER_IMPACT_PUNCH, SH4DER_IMPACT_GRAV | SH4DER_IMPACT_LAND,  5.0f,                 0.0f,                 0.18f, 0.18f, 0xFFFF9040u, 0xFF3A3028u, 0.0f,  0.6f, 0.1f,  0.0f, 5.0f, 13.0f, 8.0f, 8.0f, 1.0f, 0.0f },
    {   1, SH4DER_IMPACT_BLOT, SH4DER_IMPACT_BLEND, SH4DER_IMPACT_FLAT,                       10.0f,                0.0f,                 2.5f,  2.5f,  0xD8060608u, 0x00060608u, 0.5f,  0.0f, 0.02f, 0.0f, 0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f },
    {   1, SH4DER_IMPACT_PUFF, SH4DER_IMPACT_ADD,   SH4DER_IMPACT_FLAT,                       2.0f,                 0.0f,                 2.0f,  1.5f,  0x90FF5A10u, 0x00FF5A10u, 0.0f,  0.0f, 0.03f, 0.0f, 0.0f, 0.0f,  0.0f, 0.0f, 0.0f, 0.0f },
};

#define SH4DER_IMPACT_ROCKET_LAYERS (sizeof sh4der_impact_rocket_layers / sizeof sh4der_impact_rocket_layers[0])
#define SH4DER_IMPACT_ROCKET_QUADS  23u    /**< \brief Quads one rocket's layers can draw at once: 1 + 3 + 4 + 1 + 12 + 1 + 1. */

#endif /* SH4DER_IMPACT_ROCKET_H */
