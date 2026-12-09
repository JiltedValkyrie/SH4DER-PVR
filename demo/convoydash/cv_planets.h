/* Convoy Dash: the five planets' colours and their ground pictures, no KallistiOS in it

   demo/convoydash/cv_planets.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   Each planet's ground is one mipmapped texture: its `near` material with soft patches of its `mid` material, and
   ordinary mip levels made from that one picture, so the ground is the same ground at every distance. `far` colours
   nothing on the ground; the haze is the colour of the horizon.

   cv_planet_paint fills a planet's whole texture in RAM, in the PVR's mipmap layout (include/sh4der_mipmask.h). The
   picture tiles in both directions. */

#ifndef CV_PLANETS_H
#define CV_PLANETS_H

#include <stdint.h>
#include "sh4der_mipmask.h"
#include "cv_rules.h"

#define CV_TEX      256u                    /* the ground texture's side */
#define CV_LEVELS   9u
#define CV_WORDS    ((0xAAB0u + 2u * CV_TEX * CV_TEX) / 2u)   /* sh4der_mipmask_bytes(CV_TEX) / 2 */

enum { CV_PAT_BLADES, CV_PAT_RIPPLE, CV_PAT_CRACK, CV_PAT_CRUST, CV_PAT_GRID, CV_PAT_SPECK };

typedef struct { uint8_t pat; uint32_t a, b, c; } cv_mat_t;   /* a pattern in a base colour, a second and an accent */

typedef struct {
    const char *name;
    cv_mat_t near, mid, far;
    uint32_t haze;                          /* the horizon, and the smallest levels */
    uint32_t sky[4];                        /* the sky's bands, from just over the horizon to the top */
    uint32_t sun, mesa;
    uint32_t pole[2];                       /* the roadside posts' two stripes, and the road's edge strips */
} cv_planet_t;

static const cv_planet_t cv_planet[CV_PLANETS] = {
    { "MEADOW",
      { CV_PAT_BLADES, 0x23703au, 0x16492cu, 0x63b552u }, { CV_PAT_SPECK, 0xb98450u, 0x94603au, 0xd8a86cu },
      { CV_PAT_RIPPLE, 0x3d8a4au, 0x2c6e3cu, 0x63b552u }, 0xffa45cu,
      { 0xf0705au, 0xb83f6eu, 0x5b2770u, 0x241445u }, 0xffe08au, 0x4a2a63u, { 0xd83a4au, 0xf2ecd8u } },
    { "DUNES",
      { CV_PAT_RIPPLE, 0xd9a05bu, 0xb9783fu, 0xf2cf8au }, { CV_PAT_SPECK, 0x9c4a32u, 0x7a3524u, 0xc96a45u },
      { CV_PAT_RIPPLE, 0xe0a860u, 0xc08040u, 0xf2cf8au }, 0xf7c7a0u,
      { 0xf2a37cu, 0xd96d7cu, 0x8a3f8fu, 0x3a1d6bu }, 0xfff2c0u, 0x8a4a5au, { 0x2aa89au, 0xf2ecd8u } },
    { "GLACIER",
      { CV_PAT_CRACK, 0xd8f0f8u, 0x8cc4e0u, 0xffffffu }, { CV_PAT_SPECK, 0x4f8fc8u, 0x2f6aa8u, 0xa8dcf0u },
      { CV_PAT_RIPPLE, 0xcfeaf5u, 0x9fd0eau, 0xffffffu }, 0xbfe8f0u,
      { 0x9fd6e8u, 0x5f9fd8u, 0x3558a8u, 0x141c50u }, 0xffffffu, 0x4a6aa8u, { 0xf08a2au, 0x24306au } },
    { "CINDER",
      { CV_PAT_CRUST, 0x2a1a1au, 0x180c0cu, 0xff7a1au }, { CV_PAT_SPECK, 0xc8421au, 0x8a2410u, 0xffc23au },
      { CV_PAT_RIPPLE, 0x5a1c14u, 0xff5a1au, 0xffc23au }, 0x7a1810u,
      { 0xa02818u, 0x601420u, 0x300c20u, 0x100410u }, 0xff9a3au, 0x1c0c10u, { 0xffc23au, 0x3a3038u } },
    { "PRISM",
      { CV_PAT_GRID, 0x14506au, 0x0e3a52u, 0x5af0e0u }, { CV_PAT_SPECK, 0xa03ac8u, 0x6a2496u, 0xff8af0u },
      { CV_PAT_RIPPLE, 0x2a8a9au, 0x1a5a7au, 0x5af0e0u }, 0x8a6ae0u,
      { 0x7a5ad8u, 0x4a2aa8u, 0x24146au, 0x0a0630u }, 0xf0e0ffu, 0x2aa89au, { 0xff8af0u, 0xf2ecd8u } },
};

/* a share t of the way from colour a to colour b (0xRRGGBB) */
static inline uint32_t cv_mix(uint32_t a, uint32_t b, float t) {
    const float r = sh4der_lerp_((float)((a >> 16) & 255u), (float)((b >> 16) & 255u), t);
    const float g = sh4der_lerp_((float)((a >> 8) & 255u), (float)((b >> 8) & 255u), t);
    const float c = sh4der_lerp_((float)(a & 255u), (float)(b & 255u), t);

    return ((uint32_t)(r + 0.5f) << 16) | ((uint32_t)(g + 0.5f) << 8) | (uint32_t)(c + 0.5f);
}

/* which of a material's three colours texel (x, y) of a picture of side s takes: 0 the base, 1 the second, 2 the
   accent. `cell` is the pattern's grain in texels (a power of two, at most s / 4). */
static inline unsigned cv_pat_at(unsigned pat, unsigned x, unsigned y, unsigned s, unsigned cell, uint32_t salt) {
    const uint32_t h = cv_hash(y * s + x + salt);
    const unsigned g = cell * 4u <= s ? cell * 4u : s;      /* the larger grid of the crack, crust and grid patterns */

    switch (pat) {
    case CV_PAT_BLADES: {                   /* a blade in each cell: dark, with a light tip */
        const uint32_t ch = cv_hash((y / cell) * 977u + x / cell + salt);
        const unsigned bx = ch % cell, len = cell / 2u + (ch >> 4) % (cell / 2u + 1u), yy = y % cell;

        if (x % cell == bx && yy < len) return yy + 1u == len ? 2u : 1u;
        return (h & 7u) ? 0u : 1u;
    }
    case CV_PAT_RIPPLE: {                   /* bands across, bent by a slow wave */
        const unsigned q = s / 4u, t = x % q, w = t < q / 2u ? t : q - t, band = cell > 1u ? cell : 2u;

        if ((h % 61u) == 0u) return 2u;
        return ((y + w / 2u) / (band / 2u ? band / 2u : 1u)) & 1u;
    }
    case CV_PAT_CRACK: {                    /* thin cracks on a jittered grid, a sparkle now and then */
        const unsigned jx = cv_hash(y / g + salt) % (g / 2u + 1u), jy = cv_hash(x / g + salt + 77u) % (g / 2u + 1u);

        if ((x + jx) % g == 0u || (y + jy) % g == 0u) return 1u;
        return (h % 97u) == 0u ? 2u : 0u;
    }
    case CV_PAT_CRUST: {                    /* dark plates with glowing seams */
        const unsigned jx = cv_hash(y / g + salt) % (g / 2u + 1u), jy = cv_hash(x / g + salt + 77u) % (g / 2u + 1u);
        const unsigned wide = cell >= 4u ? 2u : 1u;

        if ((x + jx) % g < wide || (y + jy) % g < wide) return 2u;
        return (h % 5u) == 0u ? 1u : 0u;
    }
    case CV_PAT_GRID: {                     /* facets under bright lines */
        const unsigned gx = x % g, gy = y % g;

        if (gx == 0u || gy == 0u) return 2u;
        return gx > gy ? 0u : 1u;
    }
    default:                                /* speckle */
        return (h % 7u) == 0u ? 1u : (h % 19u) == 0u ? 2u : 0u;
    }
}

static inline uint32_t cv_mat_rgb(const cv_mat_t *m, unsigned which) { return which == 2u ? m->c : which == 1u ? m->b : m->a; }

static inline void cv_put_(uint16_t *tex, unsigned level, unsigned x, unsigned y, uint32_t rgb) {
    tex[sh4der_mipmask_index(CV_TEX, level, x, y)] = sh4der_mipmask_565(rgb);
}

static inline uint32_t cv_rgb_of_(uint16_t c) {
    const uint32_t r = (c >> 11) & 31u, g = (c >> 5) & 63u, b = c & 31u;

    return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

/* a planet's whole texture: level 0 is the planet's ground, its `near` material with soft patches of its `mid`
   material, and every smaller level is the one above it averaged two by two, so the ground looks the same at every
   distance, only less detailed further off */
static inline void cv_planet_paint(uint16_t *tex, unsigned planet) {
    const cv_planet_t *p = &cv_planet[planet % CV_PLANETS];
    const uint32_t salt = 1000u * (planet + 1u);
    unsigned l, x, y, k;

    for (y = 0; y < CV_TEX; y++)
        for (x = 0; x < CV_TEX; x++) {
            const unsigned gx = x / 64u, gy = y / 64u;   /* patches from a 4 x 4 grid of values, blended across each cell */
            const float fx = (float)(x % 64u) * (1.0f / 64.0f), fy = (float)(y % 64u) * (1.0f / 64.0f);
            const float a = (float)(cv_hash(gy * 4u + gx + salt) & 255u), b = (float)(cv_hash(gy * 4u + (gx + 1u) % 4u + salt) & 255u);
            const float c = (float)(cv_hash(((gy + 1u) % 4u) * 4u + gx + salt) & 255u), d = (float)(cv_hash(((gy + 1u) % 4u) * 4u + (gx + 1u) % 4u + salt) & 255u);
            const float v = sh4der_lerp_(sh4der_lerp_(a, b, fx), sh4der_lerp_(c, d, fx), fy);
            const uint32_t rgb = v > 150.0f ? cv_mat_rgb(&p->mid, cv_pat_at(p->mid.pat, x, y, CV_TEX, 4u, salt + 2u))
                                            : cv_mat_rgb(&p->near, cv_pat_at(p->near.pat, x, y, CV_TEX, 8u, salt));

            cv_put_(tex, 0u, x, y, rgb);
        }
    for (l = 1; l < CV_LEVELS; l++) {
        const unsigned s = CV_TEX >> l;

        for (y = 0; y < s; y++)
            for (x = 0; x < s; x++) {
                unsigned r = 0u, g = 0u, b = 0u;

                for (k = 0; k < 4u; k++) {
                    const uint32_t c = cv_rgb_of_(tex[sh4der_mipmask_index(CV_TEX, l - 1u, 2u * x + (k & 1u), 2u * y + (k >> 1))]);

                    r += (c >> 16) & 255u; g += (c >> 8) & 255u; b += c & 255u;
                }
                cv_put_(tex, l, x, y, ((r + 2u) / 4u) << 16 | ((g + 2u) / 4u) << 8 | ((b + 2u) / 4u));
            }
    }
}

#endif /* CV_PLANETS_H */
