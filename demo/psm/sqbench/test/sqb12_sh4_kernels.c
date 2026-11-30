/* SH4DER-PVR: the SH-4 side of the u16 angle interpreter check: every variant of sqb12_kernels.h behind a plain call.
   demo/psm/sqbench/test/sqb12_sh4_kernels.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../../../../LICENSE.
   Needs: SH4ZAM

   Built by sh-elf-gcc (-ml -m4-single, -O3, the -ffast-math -mfsrra -mfsca flags the spike uses) by sqb12_interp.py and run
   by sqb12_sh4_check.c through the SH-4 interpreter of third_party/sh4zam-dce/tests/sh4run (bit-exact FSCA, FTRV, FIPR,
   FSRRA models when its model folder is there). KallistiOS is not linked. */

#include <stdint.h>
#include "../sqb12_kernels.h"
#include "sqb12_job.h"

#define K(NAME, BODY) void NAME(sqb12_job_t *j) { BODY }

K(k_sc_f,   sq_sc_f(j->a, &j->out[0], &j->out[1]);)
K(k_sc_wt,  sq_sc_f_town_wrap(j->a, &j->out[0], &j->out[1]);)
K(k_sc_ws,  sq_sc_f_shz_wrap(j->a, &j->out[0], &j->out[1]);)
K(k_sc_u,   sq_sc_u16((uint16_t)j->a16, &j->out[0], &j->out[1]);)

K(k_m_town, sq_mat_town(j->out, j->a, j->b, j->x, j->z);)
K(k_m_wrap, sq_mat_town_wrap(j->out, j->a, j->b, j->x, j->z);)
K(k_m_tu,   sq_mat_town_u16(j->out, (uint16_t)j->a16, (uint16_t)j->b16, j->x, j->z);)
K(k_m_yxz,  sq_mat_yxz(j->out, j->a, j->b, j->x, j->z);)
K(k_m_yu,   sq_mat_yxz_u16(j->out, (uint16_t)j->a16, (uint16_t)j->b16, j->x, j->z);)
K(k_m_yx,   sq_mat_yx(j->out, j->a, j->b, j->x, j->z);)
K(k_m_yxu,  sq_mat_yx_u16(j->out, (uint16_t)j->a16, (uint16_t)j->b16, j->x, j->z);)
K(k_m_held, sq_mat_held(j->out, j->sb, j->cb, j->st, j->ct, j->x, j->z);)

K(k_v_town, sq_view_town(j->out, j->a, j->b);)
K(k_v_tu,   sq_view_town_u16(j->out, (uint16_t)j->a16, (uint16_t)j->b16);)
K(k_v_vec,  sq_view_vec3(j->out, j->a, j->b);)
K(k_v_vu,   sq_view_vec3_u16(j->out, (uint16_t)j->a16, (uint16_t)j->b16);)
