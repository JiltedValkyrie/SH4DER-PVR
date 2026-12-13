/* SH4DER-PVR: leave a network test the way a boot would.
   tools/netload/sh4der_netrun.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: KallistiOS.
   Wiki: wiki/methods/network-test-kit.md

   What it is. A test built with NETRUN=1 runs from a PC through dcload-ip. When it finishes,
   whatever it left switched on (DMA channels, interrupts, video, exception handlers) can stop
   dcload-ip from taking the next program. sh4der_netrun_exit() puts everything off, copies a
   fresh dcload-ip over the old one, and starts it, as a boot does.

   How to use it. Build with tools/netrun_dcload.py <dcload.bin> <out.c> and link the output
   file (the demo build scripts do this for --netrun, from the dcload-ip build that is
   running on the console). Where main would return, call sh4der_netrun_exit(). The program
   must already have shut down the PVR and any DMA queue.

   Licence. dcload-ip has its own licence. It goes into network test ELFs only, never into a
   disc or into this library. */

#ifndef SH4DER_NETRUN_H
#define SH4DER_NETRUN_H

#include <stdint.h>
#include <stdio.h>
#include <kos.h>
#include <dc/asic.h>
#include <arch/cache.h>
#include <sh4zam/shz_sh4zam.h>

#define SH4DER_NETRUN_LOAD        0x8c004000u  /* where dcload-ip lives and starts */
#define SH4DER_NETRUN_DMAC_CH0    0xffa0000cu  /* the four DMA channels' control registers */
#define SH4DER_NETRUN_DMAC_STEP   0x10u
#define SH4DER_NETRUN_DMAC_CHANS  4u
#define SH4DER_NETRUN_DMAOR       0xffa00040u
#define SH4DER_NETRUN_ASIC_FIRST  ASIC_IRQD_A  /* the nine interrupt mask words */
#define SH4DER_NETRUN_ASIC_WORDS  9u

extern const uint32_t sh4der_netrun_dcload_size;
extern const uint32_t sh4der_netrun_dcload[];

static inline void sh4der_netrun_quiet(void) {
    volatile uint32_t *chcr = (volatile uint32_t *)(uintptr_t)SH4DER_NETRUN_DMAC_CH0;
    volatile uint32_t *asic = (volatile uint32_t *)(uintptr_t)SH4DER_NETRUN_ASIC_FIRST;
    uint32_t i;

    irq_disable();
    for (i = 0u; i < SH4DER_NETRUN_DMAC_CHANS; i++)
        chcr[i * (SH4DER_NETRUN_DMAC_STEP / 4u)] = 0u;
    *(volatile uint32_t *)(uintptr_t)SH4DER_NETRUN_DMAOR = 0u;
    for (i = 0u; i < SH4DER_NETRUN_ASIC_WORDS; i++)
        asic[i] = 0u;
}

/* Does not return. */
static inline void sh4der_netrun_exit(void) __attribute__((noreturn));
static inline void sh4der_netrun_exit(void) {
    void (*start)(void) = (void (*)(void))(uintptr_t)SH4DER_NETRUN_LOAD;

    fflush(stdout);
    fflush(stderr);
    sh4der_netrun_quiet();
    arch_dcache_purge_all();
    shz_memcpy((void *)(uintptr_t)SH4DER_NETRUN_LOAD, sh4der_netrun_dcload,
               sh4der_netrun_dcload_size);
    arch_dcache_purge_all();
    arch_icache_sync_range(SH4DER_NETRUN_LOAD, sh4der_netrun_dcload_size);
    start();
    for (;;) {
    }
}

#endif /* SH4DER_NETRUN_H */
