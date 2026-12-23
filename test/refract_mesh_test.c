/* SH4DER-PVR host test: verify sh4der_refract_rim_oargb(). */
#include <stdio.h>

#include "sh4der_refract_mesh.h"

int main(void) {
    const sh4der_refract_params_t p = {
        .refract_k = 0.035f,
        .rim_strength = 1.0f,
        .rim_power = 3,
        .rim_rgb = 0x60A0FFu,
    };
    int failed = 0;

    /* Facing camera directly (nv_z == 1): zero rim. */
    if (sh4der_refract_rim_oargb(&p, 1.0f) != 0u) {
        printf("FAIL center rim=0x%06x\n", sh4der_refract_rim_oargb(&p, 1.0f));
        failed++;
    }
    /* Grazing silhouette (nv_z == 0): full rim colour. */
    if (sh4der_refract_rim_oargb(&p, 0.0f) != 0x0060A0FFu) {
        printf("FAIL edge rim=0x%06x\n", sh4der_refract_rim_oargb(&p, 0.0f));
        failed++;
    }
    /* Mid-angle produces intermediate value. */
    {
        const uint32_t m = sh4der_refract_rim_oargb(&p, 0.5f) & 0xFFu;

        if (!(m > 20u && m < 40u)) {
            printf("FAIL mid rim blue=%u\n", m);
            failed++;
        }
    }
    if (failed != 0) {
        printf("refract_mesh_test: %d FAILED\n", failed);
        return 1;
    }
    printf("refract_mesh_test OK\n");
    return 0;
}
