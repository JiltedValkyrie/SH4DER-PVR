/* Host test for sh4der_rain.h. */
#include <stdio.h>
#include <sh4zam/shz_scalar.h>

#include "sh4der_rain.h"

static int checks;
static int failures;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failures++; \
    } \
} while (0)

int main(void)
{
    const sh4der_rain_cfg_t rain = {
        .half_xz = 1.25f,
        .height_y = 5.0f,
        .vel_x = 0.2f,
        .vel_y = -6.0f,
        .vel_z = -0.1f,
        .streak_len = 0.18f,
        .streak_width = 0.008f,
        .sway_amp = 0.0f,
        .sway_freq = 0.0f,
        .count = 128u,
        .argb = 0x80DDEEFFu,
    };
    const shz_vec3_t cam = shz_vec3_init(123.5f, 12.0f, -456.25f);
    sh4der_rain_particle_t p;

    for (uint32_t i = 0u; i < rain.count; i++) {
        sh4der_rain_eval_particle(&rain, i, cam, 37.5f, &p);
        CHECK(shz_fabsf(p.head.x - cam.x) <= rain.half_xz + 1e-4f);
        CHECK(shz_fabsf(p.head.y - cam.y) <= rain.height_y * 0.5f + 1e-4f);
        CHECK(shz_fabsf(p.head.z - cam.z) <= rain.half_xz + 1e-4f);
        CHECK(p.tail.y > p.head.y);
        CHECK(shz_vec3_magnitude_sqr(p.right) > 0.0f);
    }

    const sh4der_rain_cfg_t petals = {
        .half_xz = 3.5f,
        .height_y = 4.0f,
        .vel_x = 0.4f,
        .vel_y = -0.8f,
        .vel_z = 0.2f,
        .streak_len = 0.06f,
        .streak_width = 0.04f,
        .sway_amp = 0.35f,
        .sway_freq = 1.5f,
        .count = 64u,
        .argb = 0xE0FFFFFFu,
    };

    for (uint32_t i = 0u; i < petals.count; i++) {
        sh4der_rain_eval_particle(&petals, i, cam, 9.25f, &p);
        CHECK(shz_fabsf(p.head.x - cam.x) <= petals.half_xz + 1e-4f);
        CHECK(shz_fabsf(p.head.y - cam.y) <= petals.height_y * 0.5f + 1e-4f);
        CHECK(shz_fabsf(p.head.z - cam.z) <= petals.half_xz + 1e-4f);
    }

    printf("test_rain: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
