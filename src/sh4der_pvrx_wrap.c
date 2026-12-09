/* SH4DER-PVR: pvrx, the optional link-time wrap of pvr_scene_finish

   src/sh4der_pvrx_wrap.c
   Maturity: wiki/features.md
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Why: pvrx counts the scenes that end, for its render-done count and for the wait guard (which must see every scene
   end to know when a scene is open). Only sh4der_pvrx_scene_finish counts. With this file in the program and
   -Wl,--wrap=pvr_scene_finish on the link line, every pvr_scene_finish in the binary (a game's, another library's) is
   counted. KallistiOS is not edited: the linker renames the references. Its partner for the begins is
   src/sh4der_pvrx_wrap_begin.c.

   Use: add this file to the program's sources and -Wl,--wrap=pvr_scene_finish to its link flags, both or neither:
   one without the other fails to link (an undefined __real_ or __wrap_ symbol), it never half works. Not in the
   library archive's default objects. The count is only used while sh4der_pvrx_wait_hook(1) is on.
   Dreamcast only. */

#ifdef _arch_dreamcast

#include <kos.h>

#include "sh4der_pvrx.h"

int __real_pvr_scene_finish(void);

int __wrap_pvr_scene_finish(void) {
    const int r = __real_pvr_scene_finish();

    sh4der_pvrx_scene_noted();
    return r;
}

#endif /* _arch_dreamcast */
