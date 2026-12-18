/* SH4DER-PVR probe: the cases the tile accelerator probe runs

   demo/apexprobe/apexprobe_cases.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   One table, shared by the console program and its host test. Each row is drawn in the opaque
   list for a run of frames; apexprobe.c says what it measures. The base case is 19,200
   textured triangles in strips of six, every strip inside one tile.
*/

#ifndef APEXPROBE_CASES_H
#define APEXPROBE_CASES_H

#include "apexprobe_stream.h"

#define APX_BASE_TRIS   19200u
#define APX_SMALL_TRIS  3000u
#define APX_HALF_TRIS   9600u

/* name, format, shape, triangles a strip, strips a header, join, hot, dump, strip length,
   cover, triangles. Set 1: formats, strip lengths, headers, spans, sprites, joins. */
static const apx_case_t apx_cases_set1[] = {
    { "tex-l6", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 0, 0, 1, 0, 0, APX_BASE_TRIS },
    { "texofs-l6", APX_FMT_TEXOFS, APX_SHAPE_T1, 6, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex16-l6", APX_FMT_TEX16, APX_SHAPE_T1, 6, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "col-l6", APX_FMT_COL, APX_SHAPE_T1, 6, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "int-l6", APX_FMT_INT, APX_SHAPE_T1, 6, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "texint-l6", APX_FMT_TEXINT, APX_SHAPE_T1, 6, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-l1", APX_FMT_TEX, APX_SHAPE_T1, 1, 0, 0, 0, 1, 0, 0, APX_BASE_TRIS },
    { "tex-l2", APX_FMT_TEX, APX_SHAPE_T1, 2, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-l4", APX_FMT_TEX, APX_SHAPE_T1, 4, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-l14", APX_FMT_TEX, APX_SHAPE_T1, 14, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-l30", APX_FMT_TEX, APX_SHAPE_T1, 30, 0, 0, 0, 1, 0, 0, APX_BASE_TRIS },
    { "col-l1", APX_FMT_COL, APX_SHAPE_T1, 1, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex16-l1", APX_FMT_TEX16, APX_SHAPE_T1, 1, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-l6-h1", APX_FMT_TEX, APX_SHAPE_T1, 6, 1, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-l6-h8", APX_FMT_TEX, APX_SHAPE_T1, 6, 8, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-t2", APX_FMT_TEX, APX_SHAPE_T2, 1, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-t3", APX_FMT_TEX, APX_SHAPE_T3, 1, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-t4", APX_FMT_TEX, APX_SHAPE_T4, 1, 0, 0, 0, 1, 0, 0, APX_HALF_TRIS },
    { "tex-t4x", APX_FMT_TEX, APX_SHAPE_T4X, 1, 0, 0, 0, 1, 0, 0, APX_HALF_TRIS },
    { "tex-t6", APX_FMT_TEX, APX_SHAPE_T6, 1, 0, 0, 0, 0, 0, 0, APX_HALF_TRIS },
    { "tex-h30", APX_FMT_TEX, APX_SHAPE_H30, 1, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "tex-t1-3k", APX_FMT_TEX, APX_SHAPE_T1, 1, 0, 0, 0, 0, 0, 0, APX_SMALL_TRIS },
    { "tex-f30-3k", APX_FMT_TEX, APX_SHAPE_F30, 1, 0, 0, 0, 0, 0, 0, APX_SMALL_TRIS },
    { "sprite", APX_FMT_SPRITE, APX_SHAPE_T1, 2, 0, 0, 0, 1, 0, 0, APX_BASE_TRIS },
    { "off-l6", APX_FMT_TEX, APX_SHAPE_OFF, 6, 0, 0, 0, 0, 0, 0, APX_BASE_TRIS },
    { "join-l6", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 1, 0, 0, 0, 0, APX_BASE_TRIS },
    { "hot-l6-h1", APX_FMT_TEX, APX_SHAPE_T1, 6, 1, 0, 1, 0, 0, 0, APX_BASE_TRIS },
};

#define APX_CASES_SET1 (sizeof(apx_cases_set1) / sizeof(apx_cases_set1[0]))

/* Set 2: the TA's strip length set in the header (pieces of 1, 2, 4 or 6 triangles), the TA's
   own intake rate with the records sent from the cache, and the hidden cases, where a sprite in
   front covers the screen so the pixel stages only test depth (the ISP's share). */
static const apx_case_t apx_cases_set2[] = {
    { "tex-l6-s1", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 0, 0, 1, 1, 0, APX_BASE_TRIS },
    { "tex-l6-s2", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 0, 0, 0, 2, 0, APX_BASE_TRIS },
    { "tex-l6-s4", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 0, 0, 0, 3, 0, APX_BASE_TRIS },
    { "tex-l6-s6", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 0, 0, 1, 4, 0, APX_BASE_TRIS },
    { "tex-l4-s4", APX_FMT_TEX, APX_SHAPE_T1, 4, 0, 0, 0, 0, 3, 0, APX_BASE_TRIS },
    { "tex-l14-s6", APX_FMT_TEX, APX_SHAPE_T1, 14, 0, 0, 0, 0, 4, 0, APX_BASE_TRIS },
    { "tex-l30-s6", APX_FMT_TEX, APX_SHAPE_T1, 30, 0, 0, 0, 0, 4, 0, APX_BASE_TRIS },
    { "col-l6-s6", APX_FMT_COL, APX_SHAPE_T1, 6, 0, 0, 0, 0, 4, 0, APX_BASE_TRIS },
    { "tex16-l6-s6", APX_FMT_TEX16, APX_SHAPE_T1, 6, 0, 0, 0, 0, 4, 0, APX_BASE_TRIS },
    { "join-l6-s6", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 1, 0, 0, 4, 0, APX_BASE_TRIS },
    { "hot-l1", APX_FMT_TEX, APX_SHAPE_T1, 1, 0, 0, 1, 0, 0, 0, APX_BASE_TRIS },
    { "hot-l2", APX_FMT_TEX, APX_SHAPE_T1, 2, 0, 0, 1, 0, 0, 0, APX_BASE_TRIS },
    { "hot-l6", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 0, 1, 0, 0, 0, APX_BASE_TRIS },
    { "hot-l6-s6", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 0, 1, 0, 4, 0, APX_BASE_TRIS },
    { "hot-l30-s6", APX_FMT_TEX, APX_SHAPE_T1, 30, 0, 0, 1, 0, 4, 0, APX_BASE_TRIS },
    { "hot-col-l1", APX_FMT_COL, APX_SHAPE_T1, 1, 0, 0, 1, 0, 0, 0, APX_BASE_TRIS },
    { "hot-t3", APX_FMT_TEX, APX_SHAPE_T3, 1, 0, 0, 1, 0, 0, 0, APX_BASE_TRIS },
    { "hot-t6", APX_FMT_TEX, APX_SHAPE_T6, 1, 0, 0, 1, 0, 0, 0, APX_HALF_TRIS },
    { "hot-sprite", APX_FMT_SPRITE, APX_SHAPE_T1, 2, 0, 0, 1, 0, 0, 0, APX_BASE_TRIS },
    { "hot-off-l6", APX_FMT_TEX, APX_SHAPE_OFF, 6, 0, 0, 1, 0, 0, 0, APX_BASE_TRIS },
    { "cov-off-l6", APX_FMT_TEX, APX_SHAPE_OFF, 6, 0, 0, 0, 0, 0, 1, APX_BASE_TRIS },
    { "cov-l1", APX_FMT_TEX, APX_SHAPE_T1, 1, 0, 0, 0, 0, 0, 1, APX_BASE_TRIS },
    { "cov-l6", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 0, 0, 1, 0, 1, APX_BASE_TRIS },
    { "cov-l6-s6", APX_FMT_TEX, APX_SHAPE_T1, 6, 0, 0, 0, 0, 4, 1, APX_BASE_TRIS },
    { "cov-l30-s6", APX_FMT_TEX, APX_SHAPE_T1, 30, 0, 0, 0, 0, 4, 1, APX_BASE_TRIS },
    { "cov-t3", APX_FMT_TEX, APX_SHAPE_T3, 1, 0, 0, 0, 0, 0, 1, APX_BASE_TRIS },
    { "cov-t6", APX_FMT_TEX, APX_SHAPE_T6, 1, 0, 0, 0, 0, 0, 1, APX_HALF_TRIS },
    { "cov-h30", APX_FMT_TEX, APX_SHAPE_H30, 1, 0, 0, 0, 0, 0, 1, APX_BASE_TRIS },
};

#define APX_CASES_SET2 (sizeof(apx_cases_set2) / sizeof(apx_cases_set2[0]))

/* The cases run again with smaller tile bins (the object list check). */
static const char *const apx_bin_cases[] = { "tex-l6", "tex-l1", "tex-t3", "tex-t6" };

#define APX_BIN_CASES (sizeof(apx_bin_cases) / sizeof(apx_bin_cases[0]))

#endif /* APEXPROBE_CASES_H */
