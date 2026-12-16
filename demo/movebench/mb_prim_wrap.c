/* SH4DER-PVR: the moving-object benches' pvr_prim wrapper.
   demo/movebench/mb_prim_wrap.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   The benches link with -Wl,--wrap=pvr_prim, as a game that counts its own list calls does. KallistiOS itself
   still calls pvr_prim (pvr_blank_polyhdr, for a list that was opened but sent nothing), so
   this passes every call through. The benches' own code never calls it: build.py reads each
   of their objects' undefined symbols and stops the build on a pvr_prim, memcpy, memset,
   memmove or bzero. This file is the one object allowed to name the real pvr_prim. */
#include <stddef.h>

int __real_pvr_prim(const void *data, size_t size);
int __wrap_pvr_prim(const void *data, size_t size);

int __wrap_pvr_prim(const void *data, size_t size) {
    return __real_pvr_prim(data, size);
}
