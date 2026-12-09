/* SH4DER-PVR: pvrx, the optional link-time wrap of the scene begins

   src/sh4der_pvrx_wrap_begin.c
   Maturity: wiki/features.md
   Wiki page: wiki/effects/pvrx.md
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Why: pvrx's wait guard refuses a wait for ready inside an open scene, and it knows a scene is open only when it sees
   the scene begin. sh4der_pvrx_scene_begin is seen; a plain pvr_scene_begin is not. With this file in the program and
   the wrap flags on the link line, every scene begin in the binary (a game's, another library's) is seen. KallistiOS is
   not edited: the linker renames the references.

   Use: add this file to the program's sources and to its link flags
     -Wl,--wrap=pvr_scene_begin,--wrap=pvr_scene_begin_txr
   and, on a KallistiOS that has pvr_scene_begin_rtt, compile this file with -DSH4DER_PVRX_HAVE_RTT and add
   --wrap=pvr_scene_begin_rtt. Both or neither: one without the other fails to link (an undefined __real_ or __wrap_
   symbol), it never half works. Link src/sh4der_pvrx_wrap.c with it (-Wl,--wrap=pvr_scene_finish), or end every scene
   through sh4der_pvrx_scene_finish: a scene the guard sees begin but never sees end turns the guard off and is
   reported. Not in the library archive's default objects. Dreamcast only. */

#ifdef _arch_dreamcast

#include <kos.h>

#include "sh4der_pvrx.h"

void __real_pvr_scene_begin(void);
void __real_pvr_scene_begin_txr(pvr_ptr_t txr, uint32_t *rx, uint32_t *ry);

void __wrap_pvr_scene_begin(void) {
    __real_pvr_scene_begin();
    sh4der_pvrx_scene_begin_noted();
}

void __wrap_pvr_scene_begin_txr(pvr_ptr_t txr, uint32_t *rx, uint32_t *ry) {
    __real_pvr_scene_begin_txr(txr, rx, ry);
    sh4der_pvrx_scene_begin_noted();
}

#ifdef SH4DER_PVRX_HAVE_RTT
int __real_pvr_scene_begin_rtt(pvr_ptr_t txr, uint32_t render_w, uint32_t render_h, uint32_t stride_px);

int __wrap_pvr_scene_begin_rtt(pvr_ptr_t txr, uint32_t render_w, uint32_t render_h, uint32_t stride_px) {
    const int r = __real_pvr_scene_begin_rtt(txr, render_w, render_h, stride_px);

    if (r == 0) sh4der_pvrx_scene_begin_noted();   /* a refused begin opens no scene */
    return r;
}
#endif

#endif /* _arch_dreamcast */
