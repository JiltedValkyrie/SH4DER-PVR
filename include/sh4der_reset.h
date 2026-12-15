/* SH4DER-PVR: leave a program with the controller's reset buttons

   include/sh4der_reset.h
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Holding A, B, X, Y and START together on any controller ends the program and goes back to
   the loader that started it (dcload-ip on a development console). These are the buttons
   KallistiOS names CONT_RESET_BUTTONS.

   One call at the start of main installs it. KallistiOS's controller driver watches for the
   buttons and runs the callback on its own thread, so the program's loop needs no change. The
   callback turns off the fault catcher (sh4der_fault.h) when the program links it, because the
   catcher treats an exit as an error and would stop on its exit screen, then calls arch_exit.

   How to use it: wiki/effects/reset.md
   Start with: sh4der_reset_install() at the top of main, after suite_init when there is one
   Do:         call it once, after KallistiOS has started (any point in main)
   Do not:     use the five buttons together for anything else in the program
   Maturity:   wiki/features.md
*/

#ifndef SH4DER_RESET_H
#define SH4DER_RESET_H

#ifdef _arch_dreamcast

#include <kos.h>

/* Defined by sh4der_fault.h in the file that sets SH4DER_FAULT_IMPL; NULL when not linked. */
void sh4der_fault_disarm(void) __attribute__((weak));

/* The controller driver's callback: runs on its worker thread when the buttons are down. */
static inline void sh4der_reset_now_(uint8_t addr, uint32_t buttons) {
    (void)addr;
    (void)buttons;
    if (sh4der_fault_disarm)
        sh4der_fault_disarm();
    arch_exit();
}

/* Install the reset. 0, or -1 when KallistiOS could not add the callback. */
static inline int sh4der_reset_install(void) {
    return cont_btn_callback(0, CONT_RESET_BUTTONS, sh4der_reset_now_);
}

#else

/* On a host there is no controller: nothing to install. */
static inline int sh4der_reset_install(void) {
    return 0;
}

#endif /* _arch_dreamcast */

#endif /* SH4DER_RESET_H */
