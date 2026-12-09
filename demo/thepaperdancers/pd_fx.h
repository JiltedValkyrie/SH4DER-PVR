/* The Paper Dancers: the effects' extra calls beside pd.h's

   demo/thepaperdancers/pd_fx.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   pd.h declares the effects every module knows (pd_fx_explosion, pd_fx_hit, pd_fx_guardian_down and the frame calls).
   This header adds what only the rules (pd_play.c) and the HUD need:

     pd_fx_plane_hit     a plane is hit: sparks and torn paper in its own paint fly off it, a ring of its paint pops
                         round it, and its hit flash starts.
     pd_fx_plane_flash   the plane's hit flash now, 0 .. 1: pass it to pd_models_add as the flash. It jumps to 1 and fades
                         smoothly over PD_FX_FLASH_S; a second hit within PD_FX_FLASH_GAP of the last flash's start does not
                         start another, so a plane under fire never strobes.
     pd_fx_flash_paint   the paint to draw a flashing plane with: its own colour pushed toward white by the flash, so the
                         paint itself lights up and the ivory paper around it stays paper.

   PD_FX_RING_Z is the depth key of the guardian's negative rings. The translucent list is sorted by depth per pixel, so
   the rings turn everything with a smaller key into its negative and leave everything with a larger key as it is: the
   world's layers, the shadows and the sparks must stay under it, and the HUD's words above it (the credit line is at
   20), so the words stay readable inside a ring. */

#ifndef PD_FX_H
#define PD_FX_H

#include <stdint.h>
#include "pd.h"

#define PD_FX_RING_Z     12.0f              /* the negative rings' depth key: over the world, under the HUD */
#define PD_FX_FLASH_S    0.45f              /* seconds a plane's hit flash takes to fade out */
#define PD_FX_FLASH_GAP  0.7f               /* seconds from one flash's start before another may start */

void pd_fx_plane_hit(unsigned seat, const float pos[3]);
float pd_fx_plane_flash(unsigned seat);
uint32_t pd_fx_flash_paint(uint32_t paint_rgb, float flash);

#endif /* PD_FX_H */
