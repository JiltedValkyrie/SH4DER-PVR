/* SH4DER-PVR: the default senders built with SHZ_DCE_SQSEND_STAMP 1, the second file of the store-queue byte check.
   demo/psm/sqbench/sqb11_stamp1.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.
   Needs: SH4ZAM and SH4ZAM-DCE (shz_dce_sqsend.h).

   The stamp is a build switch, so one file cannot hold both forms of shz_dce_sqsend_ground and _model_batch. This
   file is the STAMP 1 form; sqb11_spike.c holds the STAMP 0 form in the same shape (sqb11_def0_*), so the A/B compares
   two loops with one call a frame each. */

#define SHZ_DCE_SQSEND_STAMP 1

#include <kos.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include <sh4zam_dce/shz_dce_sqsend.h>

uint32_t sqb11_def1_ground(uint32_t sq, const shz_dce_sqsend_rec_t *g, unsigned cols, unsigned strips,
                           unsigned reps);
uint32_t sqb11_def1_batch(uint32_t sq, const shz_dce_sqsend_rec_t *m, const uint16_t *idx, unsigned nstrips,
                          unsigned slen, unsigned reps);

__attribute__((noipa)) uint32_t sqb11_def1_ground(uint32_t sq, const shz_dce_sqsend_rec_t *g, unsigned cols,
                                                  unsigned strips, unsigned reps) {
    unsigned rep, r;

    for (rep = 0u; rep < reps; rep++)
        for (r = 0u; r < strips; r++)
            sq = shz_dce_sqsend_ground(sq, &g[r * cols], &g[(r + 1u) * cols], cols);
    return sq;
}

__attribute__((noipa)) uint32_t sqb11_def1_batch(uint32_t sq, const shz_dce_sqsend_rec_t *m, const uint16_t *idx,
                                                 unsigned nstrips, unsigned slen, unsigned reps) {
    unsigned rep;

    for (rep = 0u; rep < reps; rep++)
        sq = shz_dce_sqsend_model_batch(sq, m, idx, nstrips, slen);
    return sq;
}
