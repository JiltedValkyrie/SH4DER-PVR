/* SH4DER-PVR: the record the u16 angle interpreter check hands to each SH-4 variant.
   demo/psm/sqbench/test/sqb12_job.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../../../../LICENSE.

   out first (16 floats, on a multiple of 32: the matrix variants store it with XMTRX), then the inputs. */

#ifndef SQB12_JOB_H
#define SQB12_JOB_H

#include <stdint.h>

typedef struct {
    float out[16];
    float a, b, x, z, sb, cb, st, ct;
    uint32_t a16, b16, pad0, pad1;
} sqb12_job_t;

#endif /* SQB12_JOB_H */
