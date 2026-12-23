/* Host test for sh4der_lensdrop.h. */
#include <stdio.h>
#include <sh4zam/shz_scalar.h>

#include "sh4der_lensdrop.h"

static int checks;
static int failures;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

int main(void) {
    const sh4der_lensdrop_cfg_t cfg = {
        .cycle_s = 3.2f,
        .hold_frac = 0.35f,
        .slide_speed = 0.22f,
        .refract_scale = 0.014f,
        .min_radius_px = 4.0f,
        .max_radius_px = 14.0f,
        .screen_w = 640.0f,
        .screen_h = 480.0f,
        .count = 24u,
        .wetness = 1.0f,
    };
    sh4der_lensdrop_drop_t d;
    uint32_t i;
    int saw_streak = 0;

    for (i = 0u; i < cfg.count; i++) {
        sh4der_lensdrop_eval(&cfg, i, 5.5f, &d);
        CHECK(d.x >= cfg.min_radius_px - 1e-3f && d.x <= cfg.screen_w);
        CHECK(d.y >= 0.0f && d.y <= cfg.screen_h + cfg.max_radius_px + 1e-3f);
        CHECK(d.alpha >= 0.0f && d.alpha <= 1.0f);
        CHECK(shz_fabsf(d.du) <= cfg.refract_scale + 1e-5f);
        CHECK(d.dv >= 0.0f && d.dv <= cfg.refract_scale + 1e-5f);
        if (d.streak_len_px > 0.0f) {
            saw_streak = 1;
        }
    }
    CHECK(saw_streak == 1);

    /* Zero wetness forces alpha and refraction offsets to zero. */
    sh4der_lensdrop_cfg_t dry = cfg;

    dry.wetness = 0.0f;
    sh4der_lensdrop_eval(&dry, 0u, 1.0f, &d);
    CHECK(d.alpha == 0.0f);
    CHECK(d.du == 0.0f);
    CHECK(d.dv == 0.0f);

    printf("test_lensdrop: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
