/* SH4DER-PVR: the texture load test, Dreamcast only

   test/txr_upload_dc_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM, KallistiOS

   What it does. The depth fade, emit, lens grain, splash, trail and impact setups each put a
   texture into video memory. This program runs each setup, copies the texture back into RAM by
   PVR DMA and prints one line with its size, a checksum of its bytes and the number of bytes that
   are not zero. Build it once from each of two versions of the library and run both: the lines
   must be identical, which shows both versions put the same texels in video memory. It draws
   nothing and takes no screenshot. It frees what it made, shuts the PVR down and returns from
   main.

   Build: make build/txr_upload_dc_test.elf SH4ZAM=<checkout>
   Run: start dc-tool-ip from D:\ with -t <console address> -x build\txr_upload_dc_test.elf, and
   send its output to a log file on J:.
*/

#include <kos.h>
#include "sh4der_reset.h"
#include <stdint.h>
#include <stdio.h>
#include "sh4der_depthfade.h"
#include "sh4der_emit.h"
#include "sh4der_impact.h"
#include "sh4der_lens.h"
#include "sh4der_motes.h"
#include "sh4der_splash.h"
#include "sh4der_trail.h"
#include "sh4der_pvrx.h"

#define READBACK_MAX      (SH4DER_DEPTHFADE_TEX_W * SH4DER_DEPTHFADE_TEX_H * 2u)
#define READBACK_TIMEOUT  2000000u
#define FNV_BASIS         2166136261u
#define FNV_PRIME         16777619u
#define GRAIN_SEED        12345u
#define GRAIN_LOAD_TILE   32u
#define RAMP_BYTES        (256u * 8u * 2u)
#define STREAK_BYTES      (SH4DER_EMIT_STREAK_LEN * SH4DER_EMIT_STREAK_ACROSS * 2u)
#define DOT_BYTES         (SH4DER_EMIT_DOT_SIDE * SH4DER_EMIT_DOT_SIDE * 2u)
#define MASK_BYTES        (SH4DER_MOTES_MASK_SIDE * SH4DER_MOTES_MASK_SIDE * 2u)
#define ATLAS_BYTES       (SH4DER_SPLASH_ATLAS_SIDE * SH4DER_SPLASH_ATLAS_SIDE * 2u)
#define SHEET_BYTES       (SH4DER_IMPACT_SHEET * SH4DER_IMPACT_SHEET * 2u)
#define GRAIN_BYTES(t)    ((t) * (t) * 2u)

static uint8_t readback[READBACK_MAX] __attribute__((aligned(32)));
static uint16_t load_texels[GRAIN_LOAD_TILE * GRAIN_LOAD_TILE] __attribute__((aligned(32)));
static int failures;

/* Copy a texture back from video memory and print its size, checksum and non-zero byte count. */
static void report(const char *name, const void *vram, uint32_t bytes) {
    uint32_t hash = FNV_BASIS;
    uint32_t nonzero = 0u;
    uint32_t i;

    if (!vram) {
        printf("txr test: %s: no texture\n", name);
        failures++;
        return;
    }
    sh4der_pvrx_wait_idle();
    if (sh4der_pvrx_vram_download(readback, (pvr_ptr_t)vram, bytes, SH4DER_PVRX_AREA_64,
                                  SH4DER_PVRX_END_POLL, READBACK_TIMEOUT) != 0) {
        printf("txr test: %s: readback refused\n", name);
        failures++;
        return;
    }
    for (i = 0u; i < bytes; i++) {
        hash = (hash ^ readback[i]) * FNV_PRIME;
        nonzero += readback[i] != 0u;
    }
    printf("txr test: %s: %lu bytes, hash %08lx, nonzero %lu\n", name, (unsigned long)bytes,
           (unsigned long)hash, (unsigned long)nonzero);
}

static void test_depthfade(void) {
    sh4der_depthfade_t f;

    if (sh4der_depthfade_init(&f) == 0) {
        printf("txr test: depthfade init refused\n");
        failures++;
        return;
    }
    report("depthfade ramp", f.ramp, RAMP_BYTES);
    report("depthfade target", f.target, READBACK_MAX);
    sh4der_depthfade_free(&f);
}

static void test_emit(void) {
    sh4der_emit_t e;

    sh4der_emit_init(&e, 1);
    if (sh4der_emit_setup(&e) == 0) {
        printf("txr test: emit setup refused\n");
        failures++;
    }
    report("emit streak", e.tex_streak, STREAK_BYTES);
    report("emit dot", e.tex_dot, DOT_BYTES);
    report("emit mask", e.tex_mask, MASK_BYTES);
    sh4der_emit_free(&e);
}

static void test_splash(void) {
    sh4der_splash_t s;

    sh4der_splash_init(&s, 1);
    if (sh4der_splash_setup(&s) == 0) {
        printf("txr test: splash setup refused\n");
        failures++;
        return;
    }
    report("splash atlas", s.tex_atlas, ATLAS_BYTES);
    sh4der_splash_free(&s);
}

static void test_trail(void) {
    pvr_ptr_t mask = sh4der_trail_setup();

    report("trail mask", mask, SH4DER_TRAIL_MASK_BYTES);
    if (mask)
        pvr_mem_free(mask);
}

static void test_grain(const char *name, unsigned tile, unsigned kind) {
    sh4der_lens_grain_t g;

    if (sh4der_lens_grain_make(&g, tile, 1u, GRAIN_SEED, kind) == 0) {
        printf("txr test: %s make refused\n", name);
        failures++;
        return;
    }
    report(name, g.tex, GRAIN_BYTES(tile));
    sh4der_lens_grain_free(&g);
}

static void test_grain_load(void) {
    sh4der_lens_grain_t g;
    unsigned i;

    for (i = 0u; i < GRAIN_LOAD_TILE * GRAIN_LOAD_TILE; i++)
        load_texels[i] = (uint16_t)(0xf000u | ((i * 2654435761u) >> 20));
    if (sh4der_lens_grain_load(&g, load_texels, GRAIN_LOAD_TILE, 1u) == 0) {
        printf("txr test: grain load refused\n");
        failures++;
        return;
    }
    report("grain load", g.tex, GRAIN_BYTES(GRAIN_LOAD_TILE));
    sh4der_lens_grain_free(&g);
}

static void test_impact(void) {
    pvr_ptr_t sheet = pvr_mem_malloc(SHEET_BYTES);

    if (!sheet || sh4der_impact_init(sheet) == 0) {
        printf("txr test: impact init refused\n");
        failures++;
    }
    report("impact sheet", sheet, SHEET_BYTES);
    if (sheet)
        pvr_mem_free(sheet);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    sh4der_reset_install();
    pvr_init_defaults();
    sh4der_pvrx_wait_hook(1);
    printf("txr test: pvr up\n");
    test_depthfade();
    test_emit();
    test_splash();
    test_trail();
    test_grain("grain chroma", SH4DER_LENS_GRAIN_TILE, SH4DER_LENS_GRAIN_CHROMA);
    test_grain("grain soft", SH4DER_LENS_GRAIN_TILE, SH4DER_LENS_GRAIN_SOFT);
    test_grain_load();
    test_impact();
    printf("txr test: done, %d failures, shutting down\n", failures);
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
    return failures ? 1 : 0;
}
