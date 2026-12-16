/* SH4DER-PVR: drawing baked meshes into the opaque list, counted for the result line.
   demo/movebench/mb_draw.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM, KOSMOS Maths, KallistiOS

   How to use it, once a frame:
     1. mb_draw_begin opens the opaque list and the store queues.
     2. For each object, load XMTRX with its model-to-view matrix, then call
        mb_draw_mesh (ksma_mesh_draw: sphere test, header, fast or clipping path), or
        mb_draw_header_once (the same, but the header goes only when it differs from the last
        one sent).
     3. mb_draw_end closes the queues and the list.
   Every call counts what it did in the row's result: the path each object took, the
   headers, vertices and triangles sent.

   The frame's vertex budget is MB_VERTEX_BUDGET: what the TA's vertex buffer holds, at the
   estimated bytes each vertex sent costs it (mb_harness.h). A header takes one place in it, as
   a vertex does. An object that does not fit is counted as "no room" and not sent. */

#ifndef MB_DRAW_H
#define MB_DRAW_H

#include <kos.h>
#include <stdint.h>
#include <ksma_mesh.h>

#include "mb_harness.h"
#include "mb_scene.h"
#include "sh4der_sqsend.h"

#define MB_CLIP_FLOATS 8u   /* floats a record the clipping path's buffer holds */

/* The clipping path's buffers: room for the largest baked prop. */
static float mb_clip_xf[MB_BAKED_VERTS_MAX * MB_CLIP_FLOATS] __attribute__((aligned(32)));
static uint8_t mb_clip_codes[MB_BAKED_VERTS_MAX];
static uint32_t mb_clip_argb[MB_BAKED_VERTS_MAX] __attribute__((aligned(4)));
static const ksma_mesh_scratch_t mb_clip_scratch = {
    .xf = mb_clip_xf,
    .codes = mb_clip_codes,
    .argb = mb_clip_argb,
    .cap = MB_BAKED_VERTS_MAX,
};

/* One frame's draw: the store-queue address, the budget left, the last header sent and the
   row's result. */
typedef struct mb_draw {
    uint32_t sq;
    uint32_t budget;
    const uint32_t *current_hdr;
    mb_result_t *r;
} mb_draw_t;

static inline void mb_draw_begin(mb_draw_t *d, mb_result_t *r) {
    d->budget = MB_VERTEX_BUDGET;
    d->current_hdr = NULL;
    d->r = r;
    r->objects = 0u;
    r->headers = 0u;
    r->triangles = 0u;
    r->fast = 0u;
    r->clipped = 0u;
    r->culled = 0u;
    r->no_room = 0u;
    r->refused = 0u;
    r->drawn = 0u;
    pvr_list_begin(PVR_LIST_OP_POLY);
    d->sq = sh4der_sqsend_begin();
}

static inline void mb_draw_end(mb_draw_t *d) {
    sh4der_sqsend_end(d->sq);
    pvr_list_finish();
    const uint32_t used = MB_VERTEX_BUDGET - d->budget;

    d->r->vertices = used > d->r->headers ? used - d->r->headers : 0u;
    d->r->drawn = d->r->fast + d->r->clipped;
}

/* Counts one ksma_mesh_draw result. `after` is the budget the call handed back; the call was
   given one less than the frame's budget, to keep a place for the header. A refused mesh may
   have sent part of itself: the budget it took is kept, and the next object sends its header
   again. */
static inline void mb_draw_count(mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles,
                                 int path, uint32_t after) {
    mb_result_t *r = d->r;
    const int sent = path == KSMA_MESH_FAST || path == KSMA_MESH_CLIPPED;
    const int took = after != d->budget - 1u;

    if (sent) {
        r->headers++;
        r->triangles += triangles;
        d->current_hdr = path == KSMA_MESH_CLIPPED && mesh->hdr_clip ? mesh->hdr_clip
                                                                     : mesh->hdr;
    } else if (took || path == KSMA_MESH_REFUSED) {
        d->current_hdr = NULL;
    }
    if (sent || took) {
        d->budget = after;
    }
    if (path == KSMA_MESH_FAST) {
        r->fast++;
    } else if (path == KSMA_MESH_CLIPPED) {
        r->clipped++;
    } else if (path == KSMA_MESH_CULLED) {
        r->culled++;
    } else if (path == KSMA_MESH_NO_ROOM) {
        r->no_room++;
    } else {
        r->refused++;
    }
}

/* One mesh through ksma_mesh_draw_with, with XMTRX holding its model-to-view matrix. `how`:
   KSMA_MESH_DRAW_AUTO, or KSMA_MESH_DRAW_FALLBACK for the clipping path even when it is not
   needed. Returns the path the mesh took (KSMA_MESH_FAST, _CLIPPED, _CULLED, _NO_ROOM or
   _REFUSED). */
static inline int mb_draw_mesh(mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles,
                               int how) {
    uint32_t room;
    int path;

    d->r->objects++;
    if (d->budget == 0u) {
        d->r->no_room++;
        return KSMA_MESH_NO_ROOM;
    }
    room = d->budget - 1u;
    path = ksma_mesh_draw_with(mesh, &mb_view, &mb_clip_scratch, &d->sq, &room, how);
    mb_draw_count(d, mesh, triangles, path, room);
    return path;
}

/* A fast mesh, with its header sent only when it differs from the last one sent. Returns
   KSMA_MESH_FAST, or KSMA_MESH_NO_ROOM when the budget is short. */
static inline int mb_draw_send_fast(mb_draw_t *d, const ksma_mesh_t *mesh, uint32_t triangles) {
    const int new_hdr = mesh->hdr != d->current_hdr;
    const uint32_t need = mesh->send_count + (new_hdr ? 1u : 0u);
    uintptr_t addr;

    if (d->budget < need) {
        d->r->no_room++;
        return KSMA_MESH_NO_ROOM;
    }
    if (new_hdr) {
        d->sq = sh4der_sqsend_hdr32(d->sq, mesh->hdr);
        d->current_hdr = mesh->hdr;
        d->r->headers++;
    }
    addr = d->sq;
    ksma_mesh_send(mesh, &mb_view, &addr);
    d->sq = (uint32_t)addr;
    d->budget -= need;
    d->r->triangles += triangles;
    d->r->fast++;
    return KSMA_MESH_FAST;
}

/* The sphere test, then the fast send with the header only when it changes, the full draw for
   a mesh that needs clipping, or nothing for a culled one. Returns the path taken, as
   mb_draw_mesh. */
static inline int mb_draw_header_once(mb_draw_t *d, const ksma_mesh_t *mesh,
                                      uint32_t triangles) {
    const int path = ksma_mesh_classify(mesh, &mb_view, mb_view.scale);

    if (path == KSMA_MESH_FAST) {
        d->r->objects++;
        return mb_draw_send_fast(d, mesh, triangles);
    }
    if (path == KSMA_MESH_CLIPPED) {
        return mb_draw_mesh(d, mesh, triangles, KSMA_MESH_DRAW_AUTO);
    }
    d->r->objects++;
    d->r->culled++;
    return KSMA_MESH_CULLED;
}

#endif /* MB_DRAW_H */
