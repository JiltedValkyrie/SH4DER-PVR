/* SH4DER-PVR host test: verify sh4der_lensflare_build() axis, fade, and rejection. */
#include <math.h>
#include <stdio.h>

#include "sh4der_lensflare.h"

int main(void) {
    static const sh4der_lensflare_elem_t elems[3] = {
        { 0.0f, 64.0f, 0.9f, 0xFFD8A0u },
        { 1.0f, 32.0f, 0.5f, 0xA0D0FFu },
        { 2.0f, 48.0f, 0.4f, 0x90FFA0u },
    };
    sh4der_lensflare_sprite_t out[4];
    size_t n;
    int failed = 0;

    /* Behind camera must emit nothing. */
    if (sh4der_lensflare_build(out, 4u, 100.0f, 100.0f, -1.0f, 640.0f, 480.0f, 1.0f, elems, 3u) != 0u) {
        printf("FAIL behind camera emitted sprites\n");
        failed++;
    }
    /* Full visibility on screen. */
    n = sh4der_lensflare_build(out, 4u, 160.0f, 120.0f, 1.0f, 640.0f, 480.0f, 1.0f, elems, 3u);
    if (n != 3u) {
        printf("FAIL expected 3 sprites, got %zu\n", n);
        failed++;
    } else {
        if (fabsf(out[0].cx - 160.0f) > 1e-3f || fabsf(out[1].cx - 320.0f) > 1e-3f
            || fabsf(out[2].cx - 480.0f) > 1e-3f) {
            printf("FAIL axis positions %g %g %g\n", out[0].cx, out[1].cx, out[2].cx);
            failed++;
        }
    }
    /* Far off-screen must fade to zero. */
    if (sh4der_lensflare_build(out, 4u, 1200.0f, 100.0f, 1.0f, 640.0f, 480.0f, 1.0f, elems, 3u) != 0u) {
        printf("FAIL off-screen emitted sprites\n");
        failed++;
    }
    if (failed != 0) {
        printf("lensflare_test: %d FAILED\n", failed);
        return 1;
    }
    printf("lensflare_test OK\n");
    return 0;
}
