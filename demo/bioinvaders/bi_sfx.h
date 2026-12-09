/* Bio Invaders: the one table of its sound effects

   demo/bioinvaders/bi_sfx.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   Each row: the effect's name in the code, its file name on the disc (8.3, in /cd/BISFX/), the file in this folder's
   sfx/ it is copied from, its volume (0 to 255) and the least time between two starts of it in milliseconds (250: at
   most four per second, so a crowd of germs stays soft). To swap a sound, change its source file here; to retune it,
   change its volume or its gap. build.py reads the rows to stage the files; bi_main.c plays them. */

#ifndef BI_SFX_H
#define BI_SFX_H

#define BI_SFX_DIR "/cd/BISFX/"

#define BI_SFX_LIST(X) \
    X(BI_SFX_ALARM,  "ALARM",  "alarm.wav",            220, 400) \
    X(BI_SFX_GATE,   "GATE",   "gate_placed.wav",      220, 250) \
    X(BI_SFX_EATER,  "EATER",  "big_eater_placed.wav", 230, 250) \
    X(BI_SFX_PLUG,   "PLUG",   "crack_plugged.wav",    230, 250) \
    X(BI_SFX_EAT,    "EAT",    "cell_eats_germ.wav",   170, 250) \
    X(BI_SFX_DIVIDE, "DIVIDE", "germ_divides.wav",     120, 250) \
    X(BI_SFX_DIES,   "DIES",   "cell_dies.wav",        200, 250) \
    X(BI_SFX_ENERGY, "ENERGY", "energy_gained.wav",    190, 500) \
    X(BI_SFX_FEVER,  "FEVER",  "fever_warning.wav",    240, 1000) \
    X(BI_SFX_WIN,    "WIN",    "win.wav",              255, 1000) \
    X(BI_SFX_LOSE,   "LOSE",   "lose.wav",             255, 1000) \
    X(BI_SFX_FOCUS,  "FOCUS",  "deep_focus.wav",       180, 500) \
    X(BI_SFX_TICK,   "TICK",   "menu/tick.wav",        200, 60) \
    X(BI_SFX_SELECT, "SELECT", "menu/select.wav",      220, 100) \
    X(BI_SFX_CANCEL, "CANCEL", "menu/cancel.wav",      220, 100)

#define BI_SFX_ID_(id, name, source, vol, gap) id,
enum { BI_SFX_LIST(BI_SFX_ID_) BI_SFX_N };

#endif
