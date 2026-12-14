/*
   ███████╗████████╗ ██████╗ ██████╗ ███████╗     ██████╗ ██╗   ██╗███████╗██╗   ██╗███████╗
   ██╔════╝╚══██╔══╝██╔═══██╗██╔══██╗██╔════╝    ██╔═══██╗██║   ██║██╔════╝██║   ██║██╔════╝
   ███████╗   ██║   ██║   ██║██████╔╝█████╗      ██║   ██║██║   ██║█████╗  ██║   ██║█████╗
   ╚════██║   ██║   ██║   ██║██╔══██╗██╔══╝      ██║▄▄ ██║██║   ██║██╔══╝  ██║   ██║██╔══╝
   ███████║   ██║   ╚██████╔╝██║  ██║███████╗    ╚██████╔╝╚██████╔╝███████╗╚██████╔╝███████╗
   ╚══════╝   ╚═╝    ╚═════╝ ╚═╝  ╚═╝╚══════╝     ╚══▀▀═╝  ╚═════╝ ╚══════╝ ╚═════╝ ╚══════╝
   ███████╗███████╗███╗   ██╗██████╗
   ██╔════╝██╔════╝████╗  ██║██╔══██╗
   ███████╗█████╗  ██╔██╗ ██║██║  ██║
   ╚════██║██╔══╝  ██║╚██╗██║██║  ██║
   ███████║███████╗██║ ╚████║██████╔╝
   ╚══════╝╚══════╝╚═╝  ╚═══╝╚═════╝

   SH4DER-PVR: direct store-queue vertex submission (thin forward to KOSMOS Maths ksma_sqsend.h)

   include/sh4der_sqsend.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM
   Runs on KallistiOS (see its LICENSE); nothing of KallistiOS is copied or changed.

   This is the library's standard way to send vertices. A client that still sends meshes, strips or
   particle quads with pvr_prim or pvr_dr_commit should move them here; tools/check_sends.py lists
   the places that do.

   Measurements and recommended settings: wiki/methods/sq-vertex-submit.md
   Start with: pack textured vertices into 32-byte ksma_sqsend_gvtx_t (1 SH-4 OC line) and
               untextured vertices into 16-byte ksma_sqsend_mvtx_t (2 per OC line), then submit
               strips inside pvr_list_begin()..pvr_list_end() with ksma_sqsend_begin /
               _ground_aos / _model_aos / _end, or the sh4der_sqsend_* aliases below. For 32-byte
               records (ksma_sqsend_rec_t, flags word set): _ground, _model_batch (many strips
               of one length), _model, and _rec_put_c (one record under a given command word, the
               queue flushed by KallistiOS's sq_flush; the record on a multiple of 4 is enough).
               Every sender alias is Dreamcast only.
   See:        wiki/methods/sq-vertex-submit.md (the guide); maturity: wiki/features.md
   Do:         send the compiled header with sq = sh4der_sqsend_hdr(sq, &hdr) after
               sh4der_sqsend_begin() (or with pvr_prim before it); a strip that needs another
               header gets it the same way, after the last strip's final (EOL) vertex, never inside
               a strip. sh4der_sqsend_hdr32 takes any 32-byte header on a multiple of 4. Keep the hot
               strip loop inline (fits well inside the 8 KB SH-4 I-cache), and call
               sh4der_sqsend_end() before any KallistiOS pvr_prim / pvr_dr_* call or pvr_list_end().
               With the record senders, every record but a strip's last holds PVR_CMD_VERTEX (a 0
               word ends the whole list), unless KSMA_SQSEND_STAMP is 1.
   Do not:     call outside pvr_list_begin()..pvr_list_end(), or in a vertex-DMA list: KallistiOS
               points the store queues at the TA (QACR0 = QACR1 = 0x10, sq_lock in pvr_scene.c) for
               a direct list only, and in a DMA list they still name the last store-queue user's
               target (a texture upload: video memory). A debug build checks it in
               ksma_sqsend_begin. Do not mix with vertex records batched in a RAM array:
               send that array with pvr_prim first.
   Needs:      KOSMOS Maths (<ksma_sqsend.h>) and SH4ZAM (<sh4zam/shz_sh4zam.h>: uses
               SHZ_PREFETCH and shz_dcache_alloc_line directly). On Dreamcast: <dc/pvr.h> and
               <dc/sq.h>. On a host, SH4ZAM's software back end: the types, the packers and the
               plain-code versions of the senders (sh4der_sqsend_*_ref) build there; the
               real senders do not.
*/

#ifndef SH4DER_SQSEND_H
#define SH4DER_SQSEND_H

#include <assert.h>
#include <stddef.h>
#include <ksma_sqsend.h>

#define SH4DER_SQSEND_CMD_VTX KSMA_SQSEND_CMD_VTX
#define SH4DER_SQSEND_CMD_EOL KSMA_SQSEND_CMD_EOL

typedef ksma_sqsend_gvtx_t sh4der_sqsend_gvtx_t;
typedef ksma_sqsend_mvtx_t sh4der_sqsend_mvtx_t;
typedef ksma_sqsend_rec_t  sh4der_sqsend_rec_t;
typedef ksma_sqsend_ref_t  sh4der_sqsend_ref_t;

#define sh4der_sqsend_pack_ground       ksma_sqsend_pack_ground
#define sh4der_sqsend_pack_model        ksma_sqsend_pack_model
#define sh4der_sqsend_pack_ground_rec   ksma_sqsend_pack_ground_rec
#define sh4der_sqsend_pack_model_rec    ksma_sqsend_pack_model_rec
#define sh4der_sqsend_ref_init          ksma_sqsend_ref_init
#define sh4der_sqsend_ref_emit          ksma_sqsend_ref_emit
#define sh4der_sqsend_ref_emit_hdr      ksma_sqsend_ref_emit_hdr
#define sh4der_sqsend_ground_ref        ksma_sqsend_ground_ref
#define sh4der_sqsend_model_ref         ksma_sqsend_model_ref
#define sh4der_sqsend_ground_aos_ref    ksma_sqsend_ground_aos_c
#define sh4der_sqsend_model_aos_ref     ksma_sqsend_model_aos_c

#ifdef _arch_dreamcast
#define sh4der_sqsend_begin             ksma_sqsend_begin
#define sh4der_sqsend_end               ksma_sqsend_end
#define sh4der_sqsend_hdr               ksma_sqsend_hdr
#define sh4der_sqsend_hdr32             ksma_sqsend_hdr32
#define sh4der_sqsend_vtx               ksma_sqsend_vtx
#define sh4der_sqsend_vtx_col           ksma_sqsend_vtx_col
#define sh4der_sqsend_ground            ksma_sqsend_ground
#define sh4der_sqsend_model             ksma_sqsend_model
#define sh4der_sqsend_ground_aos        ksma_sqsend_ground_aos
#define sh4der_sqsend_model_aos         ksma_sqsend_model_aos
#define sh4der_sqsend_model_batch       ksma_sqsend_model_batch
#define sh4der_sqsend_rec_put_c         ksma_sqsend_rec_put_c

/* Sends a run of 32-byte records through the store queues, one after another. Each record
   goes out word for word, and its first word is the command word, so a header and vertices
   go the same way. bytes must be a multiple of 32. The records may sit on any multiple of
   4 bytes: the library's own check sends an off-8 record through its plain C path. */
static inline void sh4der_sqsend_bytes_run(const void *data, size_t bytes) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t sq = sh4der_sqsend_begin();
    size_t off;

    assert((bytes & 31u) == 0u);
    for (off = 0u; off + 32u <= bytes; off += 32u) {
        const ksma_sqsend_rec_t *rec = (const ksma_sqsend_rec_t *)(const void *)(p + off);

        sq = sh4der_sqsend_rec_put_c(sq, rec, rec->flags);
    }
    sh4der_sqsend_end(sq);
}
#endif

#endif /* SH4DER_SQSEND_H */
