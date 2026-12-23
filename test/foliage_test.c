/* SH4DER-PVR host test: sh4der_foliage_batch vs sh4der_foliage_batch_c. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "sh4der_foliage.h"

#define NV 37u

int main(void) {
    sh4der_foliage_vtx_t vtx[NV];
    float out[NV][3];
    float ref[NV][3];
    float alpha[NV];
    float alpha_c[NV];
    sh4der_foliage_params_t p;
    unsigned seed = 12345u;
    size_t i;
    int ch;
    int failed = 0;

    p.wind_phase = 1.25f;
    p.wind_amp = 0.08f;
    p.wind_dir[0] = 0.8f;
    p.wind_dir[1] = 0.6f;
    p.wind_freq[0] = 0.75f;
    p.wind_freq[1] = 0.55f;
    p.cam_pos[0] = 0.0f;
    p.cam_pos[1] = 1.5f;
    p.cam_pos[2] = 0.0f;
    p.far_start = 16.0f;
    p.far_inv_span = 0.1f;
    p.near_clear = 0.35f;
    p.near_inv_span = 1.0f / 0.75f;
    p.sphere_count = 1u;
    p.spheres[0].pos[0] = 0.2f;
    p.spheres[0].pos[1] = 0.0f;
    p.spheres[0].pos[2] = 2.0f;
    p.spheres[0].inv_r2 = 1.0f / 0.81f;
    p.spheres[0].push = 0.35f;

    for (i = 0u; i < NV; i++) {
        seed = seed * 1664525u + 1013904223u;
        vtx[i].pos[0] = ((float)(seed & 0xFFFFu) / 65535.0f) * 6.0f - 3.0f;
        seed = seed * 1664525u + 1013904223u;
        vtx[i].pos[1] = ((float)(seed & 0xFFFFu) / 65535.0f) * 0.8f;
        seed = seed * 1664525u + 1013904223u;
        vtx[i].pos[2] = ((float)(seed & 0xFFFFu) / 65535.0f) * 24.0f;
        vtx[i].flex = (i & 1u) ? 1.0f : 0.0f;
    }

    sh4der_foliage_batch(out, alpha, vtx, NV, &p);
    sh4der_foliage_batch_c(ref, alpha_c, vtx, NV, &p);

    for (i = 0u; i < NV; i++) {
        for (ch = 0; ch < 3; ch++) {
            if (fabs((double)out[i][ch] - (double)ref[i][ch]) >= 5e-3) {
                printf("FAIL pos v=%zu ch=%d got=%g ref=%g\n",
                       i, ch, out[i][ch], ref[i][ch]);
                failed++;
            }
        }
        if (fabs((double)alpha[i] - (double)alpha_c[i]) >= 5e-3) {
            printf("FAIL alpha v=%zu got=%g ref=%g\n", i, alpha[i], alpha_c[i]);
            failed++;
        }
        if (vtx[i].flex == 0.0f &&
            (out[i][0] != vtx[i].pos[0] ||
             out[i][1] != vtx[i].pos[1] ||
             out[i][2] != vtx[i].pos[2])) {
            printf("FAIL rooted vertex moved v=%zu\n", i);
            failed++;
        }
    }
    if (failed != 0) {
        printf("sh4der_foliage: %d FAILED\n", failed);
        return 1;
    }
    printf("sh4der_foliage: %u verts OK\n", (unsigned)NV);
    return 0;
}
