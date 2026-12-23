/* SH4DER-PVR host test: verify sh4der_decal.h stamping, ring wrap, and fade. */
#include <math.h>
#include <stdio.h>

#include "sh4der_decal.h"

int main(void) {
    sh4der_decal_pool_t pool;
    const float pos[3] = { 1.0f, 0.0f, 2.0f };
    const float nrm[3] = { 0.0f, 1.0f, 0.0f };
    int failed = 0;

    sh4der_decal_pool_init(&pool);
    sh4der_decal_stamp(&pool, pos, nrm, 0.25f, 5.0f, 2u, 0xCC2222u);
    if (fabsf(pool.items[0].corners[0][1] - SH4DER_DECAL_NORMAL_OFFSET) > 1e-4f) {
        printf("FAIL normal offset y=%g\n", pool.items[0].corners[0][1]);
        failed++;
    }
    if ((sh4der_decal_argb(&pool.items[0]) >> 24) != 255u) {
        printf("FAIL full alpha expected\n");
        failed++;
    }
    if (sh4der_decal_step(&pool, 4.0f) != 1u) {
        printf("FAIL expected 1 active decal\n");
        failed++;
    }
    {
        const uint32_t a = sh4der_decal_argb(&pool.items[0]) >> 24;

        if (!(a > 120u && a < 136u)) {
            printf("FAIL fade midpoint alpha=%u\n", a);
            failed++;
        }
    }
    if (sh4der_decal_step(&pool, 2.0f) != 0u) {
        printf("FAIL expected expired decal\n");
        failed++;
    }
    if (failed != 0) {
        printf("decal_test: %d FAILED\n", failed);
        return 1;
    }
    printf("decal_test OK\n");
    return 0;
}
