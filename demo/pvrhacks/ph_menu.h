/* SH4DER-PVR demo: the PVR hacks disc's menu, as plain C: its screens, what the buttons do, and what is drawn where

   demo/pvrhacks/ph_menu.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   The menu has seven screens. The first holds four big choices, TECH DEMOS, PLAY A GAME, SOUND TEST and CREDITS, under
   the disc's title, and beside them a QR code of the library's repository (ph_qr.h). TECH DEMOS opens the list of the scenes: PLAY ALL, the thirteen scenes in two columns, and the Show
   Technical Breakdowns tick box; a box under the list says, in up to three lines, which PVR trick the picked entry
   shows. PLAY A GAME lists the games on the disc, one line each: THE PAPER DANCERS, CONVOY DASH and BIO INVADERS; a game
   whose file is not on the disc is greyed and the cursor steps over it. A on a game opens its first page: the game's
   name, what the game asks of the player and its buttons in a few short lines (phu_game_info). A there turns to its
   second page, the PVR tricks and library features the game uses (phu_game_feat, a line too wide for the screen
   wrapped at a word); A on that page starts the game. Start starts it from either page, and B goes back a page. SOUND TEST lists every
   song on the disc (ph_songs.h); A plays the picked one, and the song playing is named under the list with a bar
   for how far into it the music is. CREDITS shows the disc's credits (ph_credits.h), PHU_CRED_ROWS lines at a time;
   up and down scroll it. B goes back to the first screen. No other screen has a line of controls.

   Each press also asks for a menu sound (phu_t.sound): a tick when the cursor moves, select when A or Start opens
   or starts something, cancel when B goes back, and the tick box's own sound when it is ticked or unticked.

   Every word of the menu is in the disc's bold pixel font (ph_credit.h), except the title and the line under it.

   phu_step turns a frame's new button presses into a move or an action. phu_layout lists what the screen draws: plain
   rectangles, the poster's slab, and text, each from one of four pictures: the names (every fixed word of the menu,
   one 8-row cell each, phu_names_raster), the box's text (phu_desc_raster, made again when the pick changes), the
   credits lines in view (phu_cred_raster, made again when they scroll; a game's page puts its lines in the same
   picture, phu_info_raster) and the title's two minifont rows. The Dreamcast draws the list with the PVR, a host test into a picture, so both show the
   same screen. Every text in the menu is in the tables below; a line is at most PHU_LINE_MAX characters. */

#ifndef PH_MENU_H
#define PH_MENU_H

#include <stdint.h>
#include <string.h>
#include "ph_credit.h"
#include "ph_songs.h"
#include "ph_credits.h"
#include "ph_qr.h"

#define PHU_SCENES     13u                  /* the scenes on the disc, in the order of pvrhacks.c's scene[] */
#define PHU_LINE_MAX   140u                 /* characters in one entry's text, at most */
#define PHU_LINE_ROWS  3u                   /* the box's lines */
#define PHU_TITLE      "PVR HACKS"          /* the title and the line under it, in the minifont */
#define PHU_SUB        "tricks the PowerVR2 was never meant to do"

/* the scenes' menu names */
static const char *const phu_name[PHU_SCENES] = {
    "1 BONE FENCE", "2 PAPER SQUADRON", "3 TOY BLOCKS", "4 ICE FLOES", "5 LAVA POOL", "6 LIGHT RINGS", "7 FILM NEGATIVES",
    "8 FOG SHAFT", "9 NEON STREET", "10 DUSK CONVOY", "11 SHADOW PUPPETS", "12 NEON GRID", "13 BIO INVADER",
};

/* the games PLAY A GAME lists, in the order of pvrhacks.c's game_file[] */
#define PHU_GAMES      3u
static const char *const phu_game[PHU_GAMES] = { "THE PAPER DANCERS", "CONVOY DASH", "BIO INVADERS" };

/* each entry's text in the box: PLAY ALL, the scenes in order, the tick box */
static const char *const phu_line[PHU_SCENES + 2u] = {
    "Every scene in turn.",
    "PVR X-RAY - A reversed depth test draws the skeleton only where a wall hides it. No stencil buffer needed.",
    "PVR TNL - Every pose of the plane is stored in a texture. The PVR's bilinear filter blends between poses; the SH-4 does no TNL here.",
    "PVR LIGHTING - The bump-mapping unit works out the light on every block face; the SH-4 does no lighting here.",
    "PVR VORONOI - Each floe is a cone pointing at the camera. The depth buffer keeps the nearest cone per pixel, which draws the pattern.",
    "PVR METABALLS - Soft blobs are added together off screen. The PVR's alpha threshold cuts the sum, so blobs melt into each other.",
    "PVR RIPPLES - One fixed bump texture holds the wave. One number per polygon makes the rings travel; no texture is redrawn.",
    "PVR NEGATIVE - One polygon blended as \"1 minus the screen colour\" inverts everything behind it.",
    "PVR LIGHT SHAFTS - The fog table is loaded with a custom curve. Light beams read their brightness from it by depth.",
    "PVR COLOUR CLAMP - Two registers limit every pixel like a film print. A screen blend stacks glows without burning to white.",
    "PVR MIP MASKS - Each mipmap level holds a different picture. The PVR picks a level by distance, so the ground changes as it recedes.",
    "PVR SHADOW VOLUMES - The PVR tests every pixel against invisible boxes and darkens what is inside, at no fill cost.",
    "PVR DIVIDE - Perspective-correct texturing divides for every pixel. Here it does the SH-4's divides, and the answers are read back.",
    "PVR COMBO - Voronoi tissue, metaball cells and germs, ripple alarms, fog focus and X-ray through the vessel wall, in one scene.",
    "Times, dials, checks and thumbnails show over each scene.",
};
#define PHU_LINE_TICK  (PHU_SCENES + 1u)

/* ---- the screens and the buttons ---- */

enum { PHU_TOP, PHU_DEMOS, PHU_GAME, PHU_SOUND, PHU_CREDITS, PHU_GAME_INFO, PHU_GAME_FEAT };   /* the screens */
enum { PHU_TOP_DEMOS, PHU_TOP_GAME, PHU_TOP_SOUND, PHU_TOP_CREDITS, PHU_TOP_CHOICES };   /* the first screen's four choices */
#define PHU_TICK      (PHU_SCENES + 1u)                    /* the demos screen's entries: 0 PLAY ALL, 1 .. 13 the scenes, the tick box */
#define PHU_ENTRIES   (PHU_SCENES + 2u)
#define PHU_ROWS      ((PHU_ENTRIES + 1u) / 2u)            /* rows in a column */
#define PHU_CRED_ROWS 16u                                  /* the credits lines in view */
#define PHU_CRED_STEP 4u                                   /* lines a press scrolls them */
#define PHU_CRED_LAST (PH_CREDITS_N > PHU_CRED_ROWS ? PH_CREDITS_N - PHU_CRED_ROWS : 0u)   /* the furthest scroll */

/* each game's page: what the game asks of the player and its buttons, one line per row, as each game words it */
#define PHU_INFO_ROWS 7u
#define PHU_CRED_INFO 0x10000u                             /* the credits picture's key for game g's first page: PHU_CRED_INFO + g */
#define PHU_CRED_FEAT 0x20000u                             /* and for its features page: PHU_CRED_FEAT + g */
#define PHU_FEAT_ROWS 8u
#define PHU_INFO_TW   250u                                 /* texels a page's line may take: 500 pixels at 2 pixels a texel */
static const char *const phu_game_info[PHU_GAMES][PHU_INFO_ROWS] = {
    { "FLY A PAPER PLANE IN A V OVER FIVE PLANETS.",
      "SHOOT DOWN EVERY WAVE AND EACH PLANET'S GUARDIAN.",
      "STICK OR D-PAD: FLY ANYWHERE ON THE SCREEN",
      "HOLD A: FIRE    B: BARREL ROLL, SHOTS PASS THROUGH",
      "UP TO FOUR PLAYERS: START ON A NEW PAD TO JOIN",
      "START: PAUSE",
      "RUMBLE PACK SUPPORTED" },
    { "Race a hover craft across five planets before the sun sets.",
      "Reach each planet's gate for more time. Overtake for points.",
      "Stick or D-pad: steer.",
      "A or right trigger: speed up. B or left trigger: brake.",
      "Stay off the posts and don't hit the convoy: a crash costs time.",
      "Start: pause.",
      "" },
    { "STOP THE INFECTION BEFORE THE FEVER BAR FILLS.",
      "X GATE: OPEN THE VESSEL WALL TO LET WHITE CELLS OUT.",
      "STICK: MOVE    A ALARM: CALL WHITE CELLS (HOLD: ALL)",
      "Y EATER: PLACE A BIG EATER    B HOLD PLUG: PLUG A CRACK",
      "R FOCUS: LOOK DEEP FOR HIDING GERMS",
      "START PAUSE",
      "" },
};

/* each game's features page: the PVR tricks and library features it uses, "NAME - what it does", as each game words
   them; "" for none */
static const char *const phu_game_feat[PHU_GAMES][PHU_FEAT_ROWS] = {
    { "BAKED VIEWS - every model turned by the PVR's texture filter and lit by its bump unit",
      "PVR CELLS AND BLOBS - ice floes from the depth test, lava blobs that melt together",
      "LIGHT RINGS - rain rings run out across the storm sea",
      "FOG CURVE - the canyon's light shafts fade as you fly into them",
      "PVR DIVIDE - the neon grid's corners placed by texture divides",
      "CURVED WORLD - the far ground falls away like a small planet's",
      "SH-4 SHADOWS - a depth map in main memory; the PVR only darkens the ground",
      "TAPE WOBBLE - the title picture plays like a worn video tape" },
    { "FOG TABLE CURVES - the road, ground and craft fade into the horizon, drawn by the chip",
      "MIP LEVELS - each planet's ground stays sharp near you and smooth in the distance",
      "2-D CURVE BEAMS - headlights shaped by a small table, one quad each",
      "TAPE WOBBLE - the title picture plays like a worn video tape",
      "CHASE CAMERA - the camera follows the craft through the bends",
      "HIGH SCORES - the five best runs saved on the memory card and shown on its screen",
      "MUSIC - the run's song streamed from the disc, looping",
      "" },
    { "PVR CELLS - the tissue: each cell a cone the depth test keeps",
      "PVR BLOBS - germs and white cells as soft blobs that melt together",
      "LIGHT RINGS - the alarm's waves run out across the tissue",
      "X-RAY - white cells glow through the vessel wall",
      "FOG CURVE - deep focus hazes the cells through the fog table",
      "TAPE WOBBLE - the title plays like a worn video tape",
      "HIGH SCORES - the best five kept on the memory card",
      "" },
};

/* buttons, as phu_step takes them */
#define PHU_K_UP     0x01u
#define PHU_K_DOWN   0x02u
#define PHU_K_LEFT   0x04u
#define PHU_K_RIGHT  0x08u
#define PHU_K_A      0x10u
#define PHU_K_B      0x20u
#define PHU_K_START  0x40u

/* what a press asks for */
enum { PHU_NONE, PHU_PLAY_ALL, PHU_SCENE, PHU_START_GAME, PHU_TOGGLE_TICK, PHU_PLAY_SONG };

/* the menu sound a press asks for; PHU_SND_TOGGLE is the tick box's, ticked or unticked as it now is */
enum { PHU_SND_NONE, PHU_SND_TICK, PHU_SND_SELECT, PHU_SND_CANCEL, PHU_SND_TOGGLE };

typedef struct {
    unsigned screen;                        /* PHU_TOP, PHU_DEMOS, PHU_GAME, PHU_SOUND, PHU_CREDITS */
    unsigned top;                           /* the first screen's cursor */
    unsigned demo;                          /* the demos screen's cursor: an entry */
    unsigned game;                          /* the games screen's cursor: a row of phu_game; on a game's page, that game */
    unsigned song;                          /* the Sound Test's cursor: a row of phs_song */
    unsigned scroll;                        /* the credits line at the top of the view */
    unsigned sound;                         /* the menu sound the last phu_step asked for */
} phu_t;

/* the demos screen's two columns: the left one holds PLAY ALL, the first scenes and, at its foot, the tick box; the
   right one the other scenes. The cursor steps through them in reading order: down the left column, then down the right. */

static inline unsigned phu_order(unsigned k) {          /* the entry at place k of the reading order */
    if (k < PHU_ROWS - 1u) return k;
    return k == PHU_ROWS - 1u ? PHU_TICK : k - 1u;
}

static inline unsigned phu_order_of(unsigned e) {       /* the place of entry e in the reading order */
    if (e == PHU_TICK) return PHU_ROWS - 1u;
    return e < PHU_ROWS - 1u ? e : e + 1u;
}

/* the column and row of entry e */
static inline void phu_place(unsigned e, unsigned *col, unsigned *row) {
    const unsigned k = phu_order_of(e);

    *col = k / PHU_ROWS;
    *row = k % PHU_ROWS;
}

/* the first screen's choice after `top` going `down` (or up), stepping over PLAY A GAME when the disc has no game.
   `games`: bit g set when game g of phu_game is on the disc. */
static inline unsigned phu_top_next(unsigned top, int down, unsigned games) {
    do top = (top + (down ? 1u : PHU_TOP_CHOICES - 1u)) % PHU_TOP_CHOICES; while (top == PHU_TOP_GAME && !games);
    return top;
}

/* the games screen's row after `g` going `down` (or up), stepping over the games not on the disc */
static inline unsigned phu_game_next(unsigned g, int down, unsigned games) {
    unsigned k;

    for (k = 0; k < PHU_GAMES; k++) {
        g = (g + (down ? 1u : PHU_GAMES - 1u)) % PHU_GAMES;
        if ((games >> g) & 1u) break;
    }
    return g;
}

/* one frame's new presses. `scene_ok[i]`: scene i can run; `games`: bit g set when game g is on the disc. Returns what
   the press asks for (PHU_NONE for a move or nothing); for PHU_SCENE, *scene is the scene's index, for PHU_PLAY_SONG the
   song's row, for PHU_START_GAME the game's row. m->sound is the menu sound the press asks for. */
static inline int phu_step(phu_t *m, unsigned keys, const int *scene_ok, unsigned games, unsigned *scene) {
    const int go = (keys & (PHU_K_A | PHU_K_START)) != 0u;
    const unsigned was = m->screen == PHU_TOP ? m->top : m->screen == PHU_SOUND ? m->song :
                         m->screen == PHU_CREDITS ? m->scroll : m->screen == PHU_GAME || m->screen >= PHU_GAME_INFO ? m->game : m->demo;
    unsigned k, col, row;

    m->sound = PHU_SND_NONE;
    if (m->screen == PHU_TOP) {
        if (m->top >= PHU_TOP_CHOICES || (m->top == PHU_TOP_GAME && !games)) m->top = PHU_TOP_DEMOS;
        if (keys & PHU_K_DOWN) m->top = phu_top_next(m->top, 1, games);
        else if (keys & PHU_K_UP) m->top = phu_top_next(m->top, 0, games);
        if (m->top != was) m->sound = PHU_SND_TICK;
        if (go) {
            m->screen = m->top == PHU_TOP_GAME ? PHU_GAME : m->top == PHU_TOP_SOUND ? PHU_SOUND :
                        m->top == PHU_TOP_CREDITS ? PHU_CREDITS : PHU_DEMOS;
            m->sound = PHU_SND_SELECT;
            if (m->screen == PHU_CREDITS) m->scroll = 0u;
        }
        return PHU_NONE;
    }
    if (m->screen == PHU_GAME) {
        if (keys & PHU_K_B) { m->screen = PHU_TOP; m->top = PHU_TOP_GAME; m->sound = PHU_SND_CANCEL; return PHU_NONE; }
        if (m->game >= PHU_GAMES || !((games >> m->game) & 1u)) m->game = phu_game_next(PHU_GAMES - 1u, 1, games);
        if (keys & PHU_K_DOWN) m->game = phu_game_next(m->game, 1, games);
        else if (keys & PHU_K_UP) m->game = phu_game_next(m->game, 0, games);
        if (m->game != was) m->sound = PHU_SND_TICK;
        if (!go || !((games >> m->game) & 1u)) return PHU_NONE;
        m->screen = PHU_GAME_INFO;          /* its page first */
        m->sound = PHU_SND_SELECT;
        return PHU_NONE;
    }
    if (m->screen == PHU_GAME_INFO || m->screen == PHU_GAME_FEAT) {
        if (m->game >= PHU_GAMES || !((games >> m->game) & 1u)) { m->screen = PHU_GAME; return PHU_NONE; }
        if (keys & PHU_K_B) {               /* back a page */
            m->screen = m->screen == PHU_GAME_FEAT ? PHU_GAME_INFO : PHU_GAME;
            m->sound = PHU_SND_CANCEL;
            return PHU_NONE;
        }
        if (m->screen == PHU_GAME_INFO && (keys & PHU_K_A) && !(keys & PHU_K_START)) {   /* on to the features */
            m->screen = PHU_GAME_FEAT;
            m->sound = PHU_SND_TICK;
            return PHU_NONE;
        }
        if (!go) return PHU_NONE;
        m->sound = PHU_SND_SELECT;
        *scene = m->game;
        return PHU_START_GAME;
    }
    if (m->screen == PHU_SOUND) {
        if (keys & PHU_K_B) { m->screen = PHU_TOP; m->top = PHU_TOP_SOUND; m->sound = PHU_SND_CANCEL; return PHU_NONE; }
        if (m->song >= PHS_SONGS) m->song = 0u;
        if (keys & PHU_K_DOWN) m->song = (m->song + 1u) % PHS_SONGS;
        else if (keys & PHU_K_UP) m->song = (m->song + PHS_SONGS - 1u) % PHS_SONGS;
        if (m->song != was) m->sound = PHU_SND_TICK;
        if (!go) return PHU_NONE;
        m->sound = PHU_SND_SELECT;
        *scene = m->song;
        return PHU_PLAY_SONG;
    }
    if (m->screen == PHU_CREDITS) {
        if (keys & PHU_K_B) { m->screen = PHU_TOP; m->top = PHU_TOP_CREDITS; m->sound = PHU_SND_CANCEL; return PHU_NONE; }
        if (keys & PHU_K_DOWN) m->scroll = m->scroll + PHU_CRED_STEP < PHU_CRED_LAST ? m->scroll + PHU_CRED_STEP : PHU_CRED_LAST;
        else if (keys & PHU_K_UP) m->scroll = m->scroll > PHU_CRED_STEP ? m->scroll - PHU_CRED_STEP : 0u;
        if (m->scroll != was) m->sound = PHU_SND_TICK;
        return PHU_NONE;
    }
    if (keys & PHU_K_B) { m->screen = PHU_TOP; m->top = PHU_TOP_DEMOS; m->sound = PHU_SND_CANCEL; return PHU_NONE; }
    if (m->demo >= PHU_ENTRIES) m->demo = 0u;
    k = phu_order_of(m->demo);
    if (keys & PHU_K_DOWN) k = (k + 1u) % PHU_ENTRIES;
    if (keys & PHU_K_UP) k = (k + PHU_ENTRIES - 1u) % PHU_ENTRIES;
    col = k / PHU_ROWS;
    row = k % PHU_ROWS;
    if ((keys & PHU_K_RIGHT) && col == 0u) k = PHU_ROWS + (row < PHU_ENTRIES - PHU_ROWS ? row : PHU_ENTRIES - PHU_ROWS - 1u);
    if ((keys & PHU_K_LEFT) && col == 1u) k = row;
    m->demo = phu_order(k);
    if (m->demo != was) m->sound = PHU_SND_TICK;
    if (!go) return PHU_NONE;
    if (m->demo == PHU_TICK) {
        if (!(keys & PHU_K_A)) return PHU_NONE;
        m->sound = PHU_SND_TOGGLE;
        return PHU_TOGGLE_TICK;
    }
    if (m->demo > 0u && !scene_ok[m->demo - 1u]) return PHU_NONE;
    m->sound = PHU_SND_SELECT;
    if (m->demo == 0u) return PHU_PLAY_ALL;
    *scene = m->demo - 1u;
    return PHU_SCENE;
}

/* the text the box shows on this screen, or NULL for no box */
static inline const char *phu_box_text(const phu_t *m) {
    if (m->screen == PHU_DEMOS) return phu_line[m->demo == PHU_TICK ? PHU_LINE_TICK : m->demo];
    return NULL;
}

/* ---- the pictures of the words ---- */

#define PHU_NAMES_TW   256u                 /* the names' picture: 64 cells of 8 texel rows */
#define PHU_NAMES_TH   512u
#define PHU_CELL       8u
#define PHU_TEXT_H     7u                   /* texel rows a line of the font takes, its outline included */
enum { PHU_C_TECH, PHU_C_GAME_CHOICE, PHU_C_SOUND_CHOICE, PHU_C_CREDITS_CHOICE, PHU_C_PLAY_ALL, PHU_C_TICK, PHU_C_INFO_KEYS, PHU_C_INFO_KEYS1, PHU_C_GAME0,
       PHU_C_SCENE0 = PHU_C_GAME0 + PHU_GAMES,
       PHU_C_SONG0 = PHU_C_SCENE0 + PHU_SCENES, PHU_CELLS = PHU_C_SONG0 + PHS_SONGS };
#define PHU_INK        0xffffu              /* ARGB4444 white: the vertex colour tints it */
#define PHU_EDGE       0xf102u              /* the outline, as the credit line's */

#define PHU_DESC_TW    512u                 /* the box's text: three lines of 8 texel rows */
#define PHU_DESC_TH    32u
#define PHU_DESC_W     284u                 /* texels a line may take: 568 pixels at 2 pixels a texel */
#define PHU_CRED_TW    256u                 /* the credits lines in view: PHU_CRED_ROWS lines of 8 texel rows; every line of
                                               ph_credits.h fits (demo/pvrhacks/tools/ph_credits.py wraps to it) */
#define PHU_CRED_TH    (PHU_CRED_ROWS * PHU_CELL)

/* every fixed word of the menu, one cell each, and each one's width in texels; 0 when one does not fit or has a letter
   the font has not */
_Static_assert(PHU_CELLS * PHU_CELL <= PHU_NAMES_TH, "the names picture has a cell for every word and song");
static inline int phu_names_raster(uint16_t *px, unsigned *w) {
    static const char *const fixed[PHU_C_GAME0] = { "TECH DEMOS", "PLAY A GAME", "SOUND TEST", "CREDITS", "PLAY ALL",
                                                    "SHOW TECHNICAL BREAKDOWNS", "A: START    B: BACK",
                                                    "A: FEATURES    START: PLAY    B: BACK" };
    unsigned c;

    memset(px, 0, PHU_NAMES_TW * PHU_NAMES_TH * sizeof px[0]);
    for (c = 0; c < PHU_CELLS; c++) {
        w[c] = ph_font_text(px + c * PHU_CELL * PHU_NAMES_TW, PHU_NAMES_TW, PHU_CELL,
                            c < PHU_C_GAME0 ? fixed[c] : c < PHU_C_SCENE0 ? phu_game[c - PHU_C_GAME0] : c < PHU_C_SONG0 ? phu_name[c - PHU_C_SCENE0] : phs_song[c - PHU_C_SONG0].name,
                            PHU_INK, PHU_EDGE);
        if (!w[c]) return 0;
    }
    return 1;
}

/* game g's first page (feat 0: phu_game_info) or its features page (feat 1: phu_game_feat) into the credits picture,
   one row per 8 texel rows, each row's width into w[]. A line wider than PHU_INFO_TW texels goes on over the next rows,
   cut at a space, indented. 0 when a row does not fit or has a letter the font has not. */
static inline int phu_info_raster(uint16_t *px, unsigned *w, unsigned g, int feat) {
    const unsigned lines = feat ? PHU_FEAT_ROWS : PHU_INFO_ROWS;
    unsigned l, row = 0u;

    memset(px, 0, PHU_CRED_TW * PHU_CRED_TH * sizeof px[0]);
    for (l = 0; l < PHU_CRED_ROWS; l++) w[l] = 0u;
    for (l = 0; l < lines && g < PHU_GAMES; l++) {
        const char *t = feat ? phu_game_feat[g][l] : phu_game_info[g][l];
        unsigned pre = 0u;

        while (t[0] && row < PHU_CRED_ROWS) {
            char buf[PHU_LINE_MAX + 8u];
            size_t n = strlen(t), best = 0u, k;

            memset(buf, ' ', pre);
            for (k = 1u; k <= n && pre + k < sizeof buf; k++) {   /* the most words that fit */
                unsigned tw;

                if (k < n && t[k] != ' ') continue;
                memcpy(buf + pre, t, k);
                buf[pre + k] = '\0';
                tw = ph_font_width(buf, 0);
                if (!tw || tw > PHU_INFO_TW) break;
                best = k;
            }
            if (!best) return 0;            /* one word wider than the row */
            memcpy(buf + pre, t, best);
            buf[pre + best] = '\0';
            if ((w[row] = ph_font_text(px + row * PHU_CELL * PHU_CRED_TW, PHU_CRED_TW, PHU_CELL, buf, PHU_INK, PHU_EDGE)) == 0u) return 0;
            row++;
            for (t += best; *t == ' '; t++) {}
            pre = 4u;
        }
    }
    return 1;
}

/* the credits lines first .. first + PHU_CRED_ROWS - 1 into their picture, line l in texel rows 8 l on, its width into
   w[l] (0 for a blank line or one past the end); 0 when a line does not fit or has a letter the font has not */
static inline int phu_cred_raster(uint16_t *px, unsigned *w, unsigned first) {
    unsigned l;

    memset(px, 0, PHU_CRED_TW * PHU_CRED_TH * sizeof px[0]);
    for (l = 0; l < PHU_CRED_ROWS; l++) {
        const char *t = first + l < PH_CREDITS_N ? ph_credits_text[first + l] : "";

        w[l] = 0u;
        if (t[0] && (w[l] = ph_font_text(px + l * PHU_CELL * PHU_CRED_TW, PHU_CRED_TW, PHU_CELL, t, PHU_INK, PHU_EDGE)) == 0u) return 0;
    }
    return 1;
}

/* text in capitals, word-wrapped to PHU_DESC_W texels, into the box's picture: line l in texel rows 8 l on, its width
   into w[l]. Returns the lines made; what does not fit in PHU_LINE_ROWS lines is left off, and *left (when given) says
   how many characters that was. */
static inline unsigned phu_desc_raster(uint16_t *px, unsigned *w, const char *text, unsigned *left) {
    char up[PHU_LINE_MAX + 1u], line[PHU_LINE_MAX + 1u];
    size_t n = 0, at = 0, len;
    unsigned l = 0;

    memset(px, 0, PHU_DESC_TW * PHU_DESC_TH * sizeof px[0]);
    for (l = 0; l < PHU_LINE_ROWS; l++) w[l] = 0u;
    if (!text) return 0u;
    for (n = 0; text[n] && n < PHU_LINE_MAX; n++) {     /* a sign the font does not have shows as a question mark */
        const char c = (char)(text[n] >= 'a' && text[n] <= 'z' ? text[n] - 32 : text[n]);

        up[n] = ph_font_find(c) < 0 ? '?' : c;
    }
    up[n] = '\0';
    for (l = 0; l < PHU_LINE_ROWS && at < n; l++) {
        size_t end = at, best = at;

        while (at < n && up[at] == ' ') at++;
        end = at;
        while (end < n) {                   /* the line grows a word at a time while it fits */
            size_t next = end;

            while (next < n && up[next] == ' ') next++;
            while (next < n && up[next] != ' ') next++;
            if (ph_font_width(up + at, next - at) > PHU_DESC_W) break;
            best = end = next;
        }
        if (best == at) {                   /* one word longer than a line: cut it */
            for (best = at; best < n && ph_font_width(up + at, best + 1u - at) <= PHU_DESC_W; best++) {}
        }
        len = best - at;
        memcpy(line, up + at, len);
        line[len] = '\0';
        w[l] = ph_font_text(px + l * PHU_CELL * PHU_DESC_TW, PHU_DESC_TW, PHU_CELL, line, PHU_INK, PHU_EDGE);
        if (!w[l]) return 0u;
        at = best;
    }
    while (at < n && up[at] == ' ') at++;
    if (left) *left = (unsigned)(n - at);
    return l;
}

/* ---- what is drawn where ---- */

enum { PHU_RECT, PHU_SLAB, PHU_TEXT };                     /* an item's kind */
enum { PHU_SRC_NAMES, PHU_SRC_DESC, PHU_SRC_MINI, PHU_SRC_CRED };   /* a text's picture */
enum { PHU_MINI_TITLE, PHU_MINI_SUB };                      /* the minifont rows */

typedef struct {
    uint8_t kind, src;                      /* PHU_TEXT: the picture it is cut from */
    uint16_t ty, tw, th;                    /* PHU_TEXT: its texels in that picture: rows ty .. ty + th - 1, columns 0 .. tw - 1 */
    float x[4], y[4];                       /* PHU_RECT: corners 0 and 1; PHU_SLAB: four corners in strip order; PHU_TEXT: x[0], y[0] the top left */
    float z, scale;                         /* PHU_TEXT: screen pixels per texel (per minifont pixel) */
    uint32_t argb;
} phu_item_t;

/* the widths the layout needs to place the words */
typedef struct {
    unsigned name[PHU_CELLS];               /* texels, from phu_names_raster */
    unsigned desc[PHU_LINE_ROWS];           /* texels, from phu_desc_raster */
    unsigned cred[PHU_CRED_ROWS];           /* texels, from phu_cred_raster */
    unsigned title, sub;                    /* minifont characters */
    int note;                               /* the box shows a note instead of an entry's text */
    int art;                                /* the title picture is drawn under the menu (the logo is in it): no poster, no
                                               minifont title, and see-through panels under the words */
    int playing;                            /* the Sound Test: the row of the song playing, -1 for none */
    float heard;                            /* and how far into it the music is, 0 .. 1, below 0 when not known */
} phu_widths_t;

#define PHU_C_BACK     0xff2a1a5eu
#define PHU_C_SLAB     0xffd44a7au
#define PHU_C_SUN      0xffffd35au
#define PHU_C_BAR      0xff140c24u
#define PHU_C_CREAM    0xfff6e7c8u
#define PHU_C_PICK     0xffffd35au
#define PHU_C_DIM      0xff8a7a9au
#define PHU_C_CYAN     0xff3cf0ffu
#define PHU_C_LINE     0xffd8c8e8u
#define PHU_C_PANEL    0xa0140c24u          /* a see-through panel under words over the title picture */

#define PHU_LIST_X0    40.0f                /* the demos screen's columns */
#define PHU_LIST_X1    340.0f
#define PHU_LIST_TOP   218.0f
#define PHU_LIST_STEP  21.0f
#define PHU_BOX_Y0     384.0f               /* the box; the credit line sits under it */
#define PHU_BOX_Y1     444.0f
#define PHU_BOX_TEXT_Y 391.0f
#define PHU_BOX_STEP   16.0f
#define PHU_GAME_TOP   196.0f               /* the games screen's lines, 4 pixels a texel */
#define PHU_GAME_STEP  56.0f
#define PHU_INFO_X     70.0f                /* a game's pages: their rows, 2 pixels a texel, from here down */
#define PHU_INFO_TOP   112.0f
#define PHU_INFO_STEP  22.0f                /* the first page's rows */
#define PHU_FEAT_STEP  16.0f                /* the features page's rows */
#define PHU_SONG_TOP   166.0f               /* the Sound Test's list */
#define PHU_SONG_STEP  18.0f
#define PHU_PLAY_Y     396.0f               /* the song playing: its name, then the bar */
#define PHU_BAR_Y      420.0f
#define PHU_BAR_H      6.0f
#define PHU_CRED_X     40.0f                /* the credits lines: 2 pixels a texel, 16 pixels a line */
#define PHU_CRED_Y     162.0f
#define PHU_QR_PX      3.0f                 /* the QR code: pixels a module, its light border of 4 modules included */
#define PHU_QR_QUIET   4u
#define PHU_QR_X       512.0f               /* its top left, beside the first screen's choices */
#define PHU_QR_Y       216.0f

#define PHU_ITEMS      512u                 /* items a screen may list, at most: the QR code's runs are most of them */

static inline phu_item_t *phu_put_(phu_item_t *it, unsigned *n, unsigned max) { return *n < max ? &it[(*n)++] : NULL; }

static inline void phu_rect_(phu_item_t *it, unsigned *n, unsigned max, float x0, float y0, float x1, float y1, float z, uint32_t argb) {
    phu_item_t *q = phu_put_(it, n, max);

    if (!q) return;
    memset(q, 0, sizeof *q);
    q->kind = PHU_RECT;
    q->x[0] = x0; q->y[0] = y0; q->x[1] = x1; q->y[1] = y1;
    q->z = z; q->argb = argb;
}

/* text: cell `row` of the names, line `row` of the box, or row `row` of the minifont's picture */
static inline void phu_text_(phu_item_t *it, unsigned *n, unsigned max, const phu_widths_t *w, unsigned src, unsigned row,
                             float x, float y, float scale, uint32_t argb) {
    phu_item_t *q;
    unsigned tw;

    tw = src == PHU_SRC_NAMES ? w->name[row] : src == PHU_SRC_DESC ? w->desc[row] : src == PHU_SRC_CRED ? w->cred[row] :
         8u * (row == PHU_MINI_TITLE ? w->title : w->sub);
    if (!tw || (q = phu_put_(it, n, max)) == NULL) return;
    memset(q, 0, sizeof *q);
    q->kind = PHU_TEXT;
    q->src = (uint8_t)src;
    q->ty = (uint16_t)(row * (src == PHU_SRC_MINI ? 16u : PHU_CELL));
    q->tw = (uint16_t)tw;
    q->th = (uint16_t)(src == PHU_SRC_MINI ? 16u : PHU_TEXT_H);
    q->x[0] = x; q->y[0] = y;
    q->z = 6.0f; q->scale = scale; q->argb = argb;
}

/* the tick box: a solid yellow square with a dark tick while ticked, an outline while not */
static inline void phu_tickbox_(phu_item_t *it, unsigned *n, unsigned max, float x, float y, int ticked) {
    static const uint8_t tick[5][2] = { { 3, 7 }, { 5, 9 }, { 7, 8 }, { 9, 6 }, { 11, 4 } };
    const float s = 16.0f;
    unsigned k;

    if (ticked) {
        phu_rect_(it, n, max, x, y, x + s, y + s, 5.0f, PHU_C_SUN);
        for (k = 0; k < 5u; k++)
            phu_rect_(it, n, max, x + tick[k][0], y + tick[k][1], x + tick[k][0] + 2.5f, y + tick[k][1] + 2.5f, 5.5f, PHU_C_BAR);
    } else {
        phu_rect_(it, n, max, x, y, x + s, y + 2.0f, 5.0f, PHU_C_SUN);
        phu_rect_(it, n, max, x, y + s - 2.0f, x + s, y + s, 5.0f, PHU_C_SUN);
        phu_rect_(it, n, max, x, y, x + 2.0f, y + s, 5.0f, PHU_C_SUN);
        phu_rect_(it, n, max, x + s - 2.0f, y, x + s, y + s, 5.0f, PHU_C_SUN);
    }
}

/* the QR code at (x, y): a light square with the code's border, then each row's runs of dark modules as one rectangle */
static inline void phu_qr_(phu_item_t *it, unsigned *n, unsigned max, float x, float y) {
    const float side = PHU_QR_PX * (float)(PH_QR_SIZE + 2u * PHU_QR_QUIET);
    const float x0 = x + PHU_QR_PX * (float)PHU_QR_QUIET, y0 = y + PHU_QR_PX * (float)PHU_QR_QUIET;
    unsigned r, c, a;

    phu_rect_(it, n, max, x, y, x + side, y + side, 4.0f, PHU_C_CREAM);
    for (r = 0; r < PH_QR_SIZE; r++)
        for (c = 0; c < PH_QR_SIZE; c = a) {
            for (a = c; a < PH_QR_SIZE && ((ph_qr_rows[r] >> a) & 1u) == ((ph_qr_rows[r] >> c) & 1u); a++) {}
            if ((ph_qr_rows[r] >> c) & 1u)
                phu_rect_(it, n, max, x0 + PHU_QR_PX * (float)c, y0 + PHU_QR_PX * (float)r, x0 + PHU_QR_PX * (float)a,
                          y0 + PHU_QR_PX * (float)(r + 1u), 4.5f, PHU_C_BAR);
        }
}

/* the box and its lines */
static inline void phu_box_(phu_item_t *it, unsigned *n, unsigned max, const phu_widths_t *w) {
    unsigned l;

    phu_rect_(it, n, max, 0.0f, PHU_BOX_Y0, 640.0f, PHU_BOX_Y1, 4.0f, PHU_C_BAR);
    for (l = 0; l < PHU_LINE_ROWS; l++)
        if (w->desc[l]) phu_text_(it, n, max, w, PHU_SRC_DESC, l, PHU_LIST_X0, PHU_BOX_TEXT_Y + PHU_BOX_STEP * (float)l, 2.0f, PHU_C_LINE);
}

/* everything the screen draws, back to front, into it[max]; returns how many. `wobble` is the slab's sideways drift in
   pixels (the Dreamcast gives 6 sin(0.7 t)); `ticked`: the breakdowns are on. The credit line is drawn by ph_credit, the
   title picture (w->art) by the caller, under all of this. */
static inline unsigned phu_layout(const phu_t *m, const phu_widths_t *w, const int *scene_ok, unsigned games, int ticked,
                                  float wobble, phu_item_t *it, unsigned max) {
    static const float sx[4] = { -20.0f, 380.0f, -20.0f, 260.0f }, sy[4] = { 300.0f, 120.0f, 520.0f, 520.0f };
    unsigned n = 0, i, k;
    phu_item_t *q;

    /* without the title picture, the poster: hand-cut slabs in two inks, set a little off each other like a riso print */
    if (!w->art) phu_rect_(it, &n, max, 0.0f, 0.0f, 640.0f, 480.0f, 1.0f, PHU_C_BACK);
    if (!w->art && (q = phu_put_(it, &n, max)) != NULL) {
        memset(q, 0, sizeof *q);
        q->kind = PHU_SLAB;
        for (k = 0; k < 4u; k++) { q->x[k] = sx[k] + wobble; q->y[k] = sy[k]; }
        q->z = 2.0f; q->argb = PHU_C_SLAB;
    }
    for (i = 0; !w->art && i < 7u; i++) {  /* the striped sun */
        const float y0 = 70.0f + (float)i * 22.0f, h = 22.0f * (i < 4u ? 1.0f : 0.55f);

        phu_rect_(it, &n, max, 430.0f - (float)i * 4.0f, y0, 600.0f + (float)i * 4.0f, y0 + h - 4.0f, 3.0f, PHU_C_SUN);
    }
    if (!w->art) {
        phu_text_(it, &n, max, w, PHU_SRC_MINI, PHU_MINI_TITLE, 44.0f, 44.0f, 6.0f, PHU_C_CYAN);   /* the misprinted second ink */
        phu_text_(it, &n, max, w, PHU_SRC_MINI, PHU_MINI_TITLE, 38.0f, 38.0f, 6.0f, PHU_C_CREAM);
        phu_text_(it, &n, max, w, PHU_SRC_MINI, PHU_MINI_SUB, 40.0f, 140.0f, 1.0f, PHU_C_SUN);
    }

    if (m->screen == PHU_TOP) {
        static const float y[PHU_TOP_CHOICES] = { 172.0f, 227.0f, 282.0f, 337.0f };
        const unsigned cell[PHU_TOP_CHOICES] = { PHU_C_TECH, PHU_C_GAME_CHOICE, PHU_C_SOUND_CHOICE, PHU_C_CREDITS_CHOICE };

        for (i = 0; i < PHU_TOP_CHOICES; i++) {
            const int on = m->top == i, dim = i == PHU_TOP_GAME && !games;
            const float tw = 5.0f * (float)w->name[cell[i]];

            if (on || w->art)
                phu_rect_(it, &n, max, 140.0f, y[i] - 8.0f, 500.0f, y[i] + 5.0f * PHU_TEXT_H + 8.0f, 4.0f, on ? PHU_C_BAR : PHU_C_PANEL);
            phu_text_(it, &n, max, w, PHU_SRC_NAMES, cell[i], 320.0f - 0.5f * tw, y[i], 5.0f, dim ? PHU_C_DIM : on ? PHU_C_PICK : PHU_C_CREAM);
        }
        phu_qr_(it, &n, max, PHU_QR_X, PHU_QR_Y);
        if (w->note) phu_box_(it, &n, max, w);
        return n;
    }
    if (m->screen == PHU_CREDITS) {
        const float bar_y0 = PHU_CRED_Y - 2.0f, bar_h = 16.0f * (float)PHU_CRED_ROWS;

        phu_rect_(it, &n, max, PHU_CRED_X - 16.0f, PHU_CRED_Y - 10.0f, 624.0f, PHU_CRED_Y + bar_h + 6.0f, 3.5f,
                  w->art ? PHU_C_PANEL : PHU_C_BAR);
        for (i = 0; i < PHU_CRED_ROWS; i++)
            phu_text_(it, &n, max, w, PHU_SRC_CRED, i, PHU_CRED_X, PHU_CRED_Y + 16.0f * (float)i, 2.0f, PHU_C_CREAM);
        if (PHU_CRED_LAST > 0u) {           /* where the view is in the whole text */
            const float h = bar_h * (float)PHU_CRED_ROWS / (float)PH_CREDITS_N;
            const float t = bar_y0 + (bar_h - h) * (float)(m->scroll < PHU_CRED_LAST ? m->scroll : PHU_CRED_LAST) / (float)PHU_CRED_LAST;

            phu_rect_(it, &n, max, 608.0f, bar_y0, 612.0f, bar_y0 + bar_h, 5.0f, PHU_C_DIM);
            phu_rect_(it, &n, max, 606.0f, t, 614.0f, t + h, 5.5f, PHU_C_CYAN);
        }
        return n;
    }
    if (m->screen == PHU_GAME) {
        for (i = 0; i < PHU_GAMES; i++) {
            const float tw = 4.0f * (float)w->name[PHU_C_GAME0 + i], y = PHU_GAME_TOP + PHU_GAME_STEP * (float)i;
            const int on = m->game == i, here = (int)((games >> i) & 1u);

            if (on || w->art)
                phu_rect_(it, &n, max, 100.0f, y - 12.0f, 540.0f, y + 4.0f * PHU_TEXT_H + 12.0f, 4.0f, on ? PHU_C_BAR : PHU_C_PANEL);
            phu_text_(it, &n, max, w, PHU_SRC_NAMES, PHU_C_GAME0 + i, 320.0f - 0.5f * tw, y, 4.0f,
                      !here ? PHU_C_DIM : on ? PHU_C_PICK : PHU_C_CREAM);
        }
        if (w->note) phu_box_(it, &n, max, w);
        return n;
    }
    if ((m->screen == PHU_GAME_INFO || m->screen == PHU_GAME_FEAT) && m->game < PHU_GAMES) {
        const int feat = m->screen == PHU_GAME_FEAT;
        const unsigned keys = feat ? PHU_C_INFO_KEYS : PHU_C_INFO_KEYS1;
        const float tw = 4.0f * (float)w->name[PHU_C_GAME0 + m->game], kw = 2.0f * (float)w->name[keys];

        phu_rect_(it, &n, max, 40.0f, 40.0f, 600.0f, 384.0f, 3.5f, w->art ? PHU_C_PANEL : PHU_C_BAR);
        phu_text_(it, &n, max, w, PHU_SRC_NAMES, PHU_C_GAME0 + m->game, 320.0f - 0.5f * tw, 60.0f, 4.0f, PHU_C_PICK);
        for (i = 0; i < PHU_CRED_ROWS; i++)
            phu_text_(it, &n, max, w, PHU_SRC_CRED, i, PHU_INFO_X, PHU_INFO_TOP + (feat ? PHU_FEAT_STEP : PHU_INFO_STEP) * (float)i, 2.0f,
                      feat ? PHU_C_LINE : PHU_C_CREAM);
        phu_text_(it, &n, max, w, PHU_SRC_NAMES, keys, 320.0f - 0.5f * kw, 360.0f, 2.0f, PHU_C_SUN);
        if (w->note) phu_box_(it, &n, max, w);
        return n;
    }
    if (m->screen == PHU_SOUND) {
        if (w->art)
            phu_rect_(it, &n, max, PHU_LIST_X0 - 16.0f, PHU_SONG_TOP - 10.0f, 624.0f, PHU_SONG_TOP + PHU_SONG_STEP * (float)PHS_SONGS,
                      3.5f, PHU_C_PANEL);
        for (i = 0; i < PHS_SONGS; i++) {
            const float y = PHU_SONG_TOP + PHU_SONG_STEP * (float)i;
            const int on = m->song == i;

            if (on) phu_rect_(it, &n, max, PHU_LIST_X0 - 10.0f, y - 3.0f, 614.0f, y + 2.0f * PHU_TEXT_H + 3.0f, 4.0f, PHU_C_BAR);
            phu_text_(it, &n, max, w, PHU_SRC_NAMES, PHU_C_SONG0 + i, PHU_LIST_X0, y, 2.0f,
                      on ? PHU_C_PICK : (int)i == w->playing ? PHU_C_CYAN : PHU_C_CREAM);
        }
        phu_rect_(it, &n, max, 0.0f, PHU_BOX_Y0, 640.0f, PHU_BOX_Y1, 4.0f, PHU_C_BAR);
        if (w->playing >= 0 && (unsigned)w->playing < PHS_SONGS) {
            phu_text_(it, &n, max, w, PHU_SRC_NAMES, PHU_C_SONG0 + (unsigned)w->playing, PHU_LIST_X0, PHU_PLAY_Y, 2.0f, PHU_C_CYAN);
            phu_rect_(it, &n, max, PHU_LIST_X0, PHU_BAR_Y, 600.0f, PHU_BAR_Y + PHU_BAR_H, 5.0f, PHU_C_DIM);
            if (w->heard > 0.0f)
                phu_rect_(it, &n, max, PHU_LIST_X0, PHU_BAR_Y, PHU_LIST_X0 + (600.0f - PHU_LIST_X0) * (w->heard < 1.0f ? w->heard : 1.0f),
                          PHU_BAR_Y + PHU_BAR_H, 5.5f, PHU_C_CYAN);
        }
        return n;
    }
    if (w->art)                             /* one panel under both columns */
        phu_rect_(it, &n, max, PHU_LIST_X0 - 16.0f, PHU_LIST_TOP - 10.0f, PHU_LIST_X1 + 284.0f,
                  PHU_LIST_TOP + PHU_LIST_STEP * (float)PHU_ROWS, 3.5f, PHU_C_PANEL);
    for (i = 0; i < PHU_ENTRIES; i++) {
        unsigned col, row;
        float x, y;
        const int on = m->demo == i;

        phu_place(i, &col, &row);
        x = col ? PHU_LIST_X1 : PHU_LIST_X0;
        y = PHU_LIST_TOP + PHU_LIST_STEP * (float)row;
        if (on) phu_rect_(it, &n, max, x - 10.0f, y - 4.0f, x + 288.0f, y + 2.0f * PHU_TEXT_H + 4.0f, 4.0f, PHU_C_BAR);
        if (i == PHU_TICK) {
            phu_tickbox_(it, &n, max, x, y - 1.0f, ticked);
            phu_text_(it, &n, max, w, PHU_SRC_NAMES, PHU_C_TICK, x + 22.0f, y, 2.0f, on ? PHU_C_PICK : PHU_C_SUN);
        } else {
            const int dim = i > 0u && !scene_ok[i - 1u];

            phu_text_(it, &n, max, w, PHU_SRC_NAMES, i == 0u ? PHU_C_PLAY_ALL : PHU_C_SCENE0 + i - 1u, x, y, 2.0f,
                      dim ? PHU_C_DIM : on ? PHU_C_PICK : PHU_C_CREAM);
        }
    }
    phu_box_(it, &n, max, w);
    return n;
}

#endif
