/*
 * SH4DER-PVR demo: the PVR hacks disc, the Dreamcast program.
 * Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
 * Needs: SH4ZAM
 *
 * A disc of scenes, each showing one thing the PowerVR2 does that it was not designed to do. This file is the frame they
 * share; each scene is its own file and fills one ph_scene_t (ph_frame.h):
 *
 *   ph_s1.c  BONE FENCE: a hen walks behind a picket fence, and where the fence covers her, her skeleton shows through it.
 *            An order of depth tests in the opaque list (include/sh4der_xray.h): no stencil, no read-back.
 *   ph_s2.c  PAPER SQUADRON: eight paper darts weave in a V. The SH-4 turns none of their corners: the PVR's texture filter
 *            blends each corner from views stored at load (include/sh4der_bakeview.h).
 *   ph_s3.c  TOY BLOCKS: sixty-four blocks ride a conveyor under a high sun. The SH-4 works out none of their light: one
 *            quad per block through the PVR's bump unit lights its faces into a small picture they sample
 *            (include/sh4der_bumplit.h).
 *   ph_s4.c  ICE FLOES: a floor of ice floes drifts toward the camera. The floes are drawn by the PVR every frame from 32
 *            points, one cone each: the depth test keeps the nearest, the fog table darkens the water between
 *            (include/sh4der_cells.h).
 *   ph_s5.c  LAVA POOL: blobs of lava drift and join in a plain of rock. The PVR adds them up in a render target and keeps
 *            one alpha bit, "the sum is at or over the threshold" (include/sh4der_blobs.h).
 *   ph_s6.c  LIGHT RINGS: rain on a frozen pond. Every drop's ripples are one fixed texture of rings, moved by the
 *            PVR's bump unit from one number per drop (include/sh4der_ripple.h).
 *   ph_s7.c  FILM NEGATIVES: a harbour at noon, turned into a film negative by one translucent polygon's blend: fully,
 *            part way, one channel, or orange like colour-negative film (include/sh4der_negative.h).
 *   ph_s8.c  FOG SHAFT: a canyon at sunset with shafts of sun through its rim. The fog table is one curve of distance;
 *            the haze sheets and the sunbeams use fog mode 2, so a beam fades as the camera flies into it, and paper
 *            darts flash white through per-vertex fog (include/sh4der_fogcurve.h).
 *   ph_s9.c  NEON STREET: a night street driven down on rails. Every polygon goes through the chip's colour clamp, a
 *            floor and a ceiling on each pixel, which grades the whole picture; the neon glows use the screen blend, and
 *            three layers subtract a grey so only the brightest light is left (include/sh4der_clampblend.h).
 *   ph_s10.c DUSK CONVOY: hover craft race over ground that turns from grass to sand to haze by the chip's own choice of
 *            mip level, their headlights' beams shaped by a table (include/sh4der_mipmask.h).
 *   ph_s11.c SHADOW PUPPETS: card puppets fly over a street of blocks, and their shadows bend over every step and kerb.
 *            Each shadow is a set of closed prisms along the light in the opaque modifier list; the chip draws what is
 *            inside them darker (include/sh4der_modbox.h).
 *   ph_s12.c NEON GRID: a neon floor grid scrolls toward a striped sun. The SH-4 never divides to place its corners: the
 *            PVR's perspective-correct texture interpolation works out x / z and y / z across one-pixel triangles into a
 *            small render target, read back as numbers (include/sh4der_quaddiv.h).
 *   ph_s13.c BIO INVADER: white blood cells hunt germs, seen down a microscope. Six of the disc's tricks at once: the
 *            tissue's cells from the depth test and the fog table, the cells' bodies as metaballs cut at three
 *            thresholds, the alarm as light rings, a palette burn for the damage, fog mode 2 for the depth of focus,
 *            and the X-ray order, by which a white cell in the vessel's wall glows through it.
 *
 * The menu (ph_menu.h) opens on four choices under the title, TECH DEMOS, PLAY A GAME, SOUND TEST and CREDITS, with
 * a QR code beside them that links to the library's page (ph_qr.h); B goes back to them. TECH DEMOS
 * lists PLAY ALL and the scenes in two columns, with the tick box (Show Technical Breakdowns) at the foot of the left one,
 * and a box under the list says which PVR trick the picked entry shows (up and down step through the list, left and right
 * jump between the columns). PLAY A GAME lists the games, THE PAPER DANCERS, CONVOY DASH and BIO INVADERS, one line
 * each, a game not on the disc greyed. SOUND TEST lists every song on the disc
 * (ph_songs.h): A plays the picked one alone, looping, after what played fades out, and the line under the list names the
 * song playing with a bar for how far into it the music is; B goes back to the menu's songs, from where they were.
 * CREDITS shows the disc's credits (ph_credits.h, written by tools/ph_credits.py from the licences' own files), up and
 * down scroll them. Every cursor move, pick, B and tick box change plays a short sound (/cd/PHSFX, the table sfx_kind
 * below). Left alone for ten seconds on the tech demos list (on no other screen), the menu starts PLAY ALL:
 * with the Show Technical Breakdowns tick box on, each scene's script, one caption at a time (A goes on), then its
 * check, then the result pages (A and B turn them, Start on the last runs PLAY ALL again, X goes back to the menu); with
 * it off, each scene plays for AUTO_SCENE_S seconds with its script's steps spread over that time, no caption and no
 * check, goes straight on to the next, and after the last the menu comes back.
 *
 * Built with -DPH_TITLE_ART (build.py does), the menu stands on the disc's title picture (ph_title_art, written at build
 * time by tools/title_art.py from art/: the background with the logo keyed onto it) played as an old video tape
 * (include/sh4der_vhs.h): the rows sway, the bottom rows jump at the head switch, the colours smear a little, and about
 * every 13 seconds the tracking slips for half a second. The menu's words and panels are drawn over it, still. Without
 * the picture, or without the 640 KB of video memory it takes once the scenes have theirs, the menu draws its poster.
 *
 * Each game is a separate program, started through the suite (include/sh4der_suite.h): this program is also the disc's
 * /cd/MENU.BIN, so a game comes back here when MAIN MENU is taken on its title screen. A game can be started only when
 * its file (game_file below: /cd/PAPERDAN.BIN, /cd/CONVOYD.BIN, /cd/BIOINVAD.BIN) is on the disc as a plain binary
 * holding a suite mail (each file is read through once at start-up) and /cd/MENU.BIN is there as a plain binary too, so
 * the game can come back. Picked, the music fades out while the menu stays on screen, the game's binary is loaded, its
 * suite mail gets the game's row and its music mail the place in the songs, this program is torn down and the game is
 * started in its place. Back from a game, the songs carry on from that place, rising from silence, and the menu is on
 * the games screen with that game picked.
 *
 * Every pad works the menu, the scenes and the result pages: their buttons are read together.
 *
 * Music: the first PHS_MENU_SET songs of ph_songs.h as one set, played in turn and looped (include/sh4der_music.h),
 * from the first song on a cold boot. It plays through the menu, the scenes and the result pages; nothing here shuts the sound
 * driver while it plays. When it is off, the menu says why in its box, until a button is pressed.
 *
 * On screen, over the picture: with the tick box off, the scene's name at the top left, and at the bottom, in a scene on
 * its own, its keys (PLAY ALL shows nothing there). With it on, PLAY ALL's caption (with "(A Continue)") at the bottom. With the tick box on, the technical overlay as well: the
 * scene's name and the variant in use, one line saying what that variant does, the times line (SH-4, PVR and DMA
 * milliseconds per frame, and the TA's error events by kind; L turns it off and on), the scene's dials, the squares of the
 * last check, and the thumbnails. B hides all of it, for a clean picture.
 *
 * The TA's error events are counted by kind and by when they arrive: inside scene begin, while the lists are sent, inside
 * scene finish, and while the program waits. The result pages list them for each scene.
 *
 * Every wait is the library's (sh4der_pvrx_wait_idle, sh4der_pvrx_wait_ready_poll) and every scene ends through
 * sh4der_pvrx_scene_finish.
 */

#include <kos.h>
#include "sh4der_reset.h"
#include <dc/minifont.h>
#include <stdarg.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "ph_frame.h"
#include "ph_credit.h"
#include "ph_menu.h"
#include "sh4der_pvrx.h"
#include "sh4der_guard.h"
#define PG_PREFIX "pvrhacks"
#include "sh4der_page.h"
#include "sh4der_music.h"
#include "sh4der_assetopen.h"
#include "sh4der_suite.h"                   /* in this file only: its two mails (marks) must be in the binary once */
#ifdef PH_TITLE_ART
#include "sh4der_vhs.h"
#endif

static const ph_scene_t *const scene[] = { &ph_scene_fence, &ph_scene_squadron, &ph_scene_blocks, &ph_scene_floes, &ph_scene_lava, &ph_scene_rain, &ph_scene_negative,
                                           &ph_scene_fog, &ph_scene_clamp, &ph_scene_mip, &ph_scene_box, &ph_scene_divide, &ph_scene_bio };
#define NSCENES (sizeof scene / sizeof scene[0])
#define GAME_PICK(g) ((int)NSCENES + 1 + (int)(g))   /* the suite mail's index for game g: the game hands it back */
typedef char menu_scenes_fit_[NSCENES == PHU_SCENES ? 1 : -1];   /* ph_menu.h names every scene */

/* ---- the game and the music ---- */
static const char *const game_file[PHU_GAMES] = { "/cd/PAPERDAN.BIN", "/cd/CONVOYD.BIN", "/cd/BIOINVAD.BIN" };   /* phu_game's order */
#define GAME_SCAN     32768u                /* bytes per read when the start-up looks for the game's suite mail */
#define HANDOVER_MS   3000u                 /* the longest the menu waits for the music to fall silent */
#define MUSIC_N       PHS_MENU_SET          /* the menu's songs: the first rows of ph_songs.h, played in turn */
#define MUSIC_RISE_MS 600                   /* the songs rise from silence over this long, at boot and back from the game */
#define MUSIC_MENU    (-1)                  /* music_song: the menu's songs play, not one song of the Sound Test */

static unsigned games;                      /* bit g: game g's binary is on the disc and can come back here */
static phu_t menu_at;                       /* the menu's screen and cursors */
static sh4der_music_t music;
/* The PC folder the files are read from when they are not on a disc: the folder build.py --stage
   fills, reached through dcload from a dc-tool-ip started on D:. */
#define PH_PC_ROOT "/pc/Workspace-Claude/dc-homebrew/sh4der-pvr/build/pvrhacks/disc"

static char music_path[MUSIC_N][SH4DER_ASSET_PATH_MAX];
static const char *music_paths[MUSIC_N];
static int music_song = MUSIC_MENU;         /* what plays: the menu's songs, or the Sound Test's row played alone */
static int menu_placed;                     /* the menu's songs' place, kept when the Sound Test plays a song alone */
static unsigned menu_track;
static uint32_t menu_pos;

/* ---- the menu's sounds: a cursor move, a pick, back, the tick box on and off. One row per sound: its file on the disc
   (build.py --stage copies demo/pvrhacks/sfx there) and its volume, 0 .. 255. ---- */
enum { SFX_TICK, SFX_SELECT, SFX_CANCEL, SFX_TICK_ON, SFX_TICK_OFF, SFX_N };
static const struct { const char *path; int volume; } sfx_kind[SFX_N] = {
    { "/cd/PHSFX/TICK.WAV",    160 },
    { "/cd/PHSFX/SELECT.WAV",  200 },
    { "/cd/PHSFX/CANCEL.WAV",  200 },
    { "/cd/PHSFX/TICK_ON.WAV", 200 },
    { "/cd/PHSFX/TICK_OFF.WAV", 200 },
};
static sfxhnd_t sfx[SFX_N];
static int sfx_driver;                      /* the effects started the sound driver themselves: there is no music */
static void music_heard(int *row, float *part);


/* ---- text: minifont (8 x 16) into ARGB1555 textures, drawn point-sampled at 1x or 2x ---- */
#define TX_W        512u
#define ATLAS_H     32u                     /* the menu's title and the line under it */
#define HUD_H       128u                    /* the overlay: 4 rows, the caption or the keys in 3, the frame time */
#define HUD_BUFS    3u                      /* rotated, so a texture is never rewritten while a render still reads it */
#define HUD_EVERY   8u                      /* frames between rewrites */
#define ROW_PX      16u
#define GLYPH_W     8u
#define PH_PVR_MAX_NS 100000000u          /* a render reading over 100 ms is not a render's length */


static uint16_t   atlas_px[TX_W * ATLAS_H] __attribute__((aligned(32)));
static uint16_t   hud_px[TX_W * HUD_H] __attribute__((aligned(32)));
static pvr_ptr_t  atlas_tex, hud_tex[HUD_BUFS];
static unsigned   hud_len[8], hud_cur;
static unsigned   hud_wait;                 /* the wait guard's line: its length in row 6 from column WAIT_COL */
#define WAIT_COL    16u                     /* row 6 holds "(A Continue)" in its first columns */
static uint16_t   names_px[PHU_NAMES_TW * PHU_NAMES_TH] __attribute__((aligned(32)));   /* the menu's words, in the bold font */
static uint16_t   desc_px[PHU_DESC_TW * PHU_DESC_TH] __attribute__((aligned(32)));     /* the box's text */
static uint16_t   cred_px[PHU_CRED_TW * PHU_CRED_TH] __attribute__((aligned(32)));     /* the credits lines on screen */
static pvr_ptr_t  names_tex, desc_tex, cred_tex;
static phu_widths_t menu_w;
#ifdef PH_TITLE_ART
extern const uint16_t ph_title_art[640u * 480u];   /* the title picture, RGB565, a row of 640 after the other */
static sh4der_ca_gpu_t title_g;             /* its frame texture */
static sh4der_vhs_t title_vhs;
static sh4der_vhs_frame_t title_f;
static sh4der_vhs_hdr_t title_hdr;
#endif
static const char *desc_shown;              /* the text the box's picture holds */
static int        desc_ok;                  /* 0: the box's picture must be made again */
static unsigned   cred_first;               /* the first credits line the credits picture holds */
static int        cred_ok;                  /* 0: the credits picture must be made again */
static const char *title_names[NSCENES];    /* the scenes' names without their menu numbers, for the titles */
static char       note[PHU_LINE_MAX + 1u]; /* the note's text, kept across the PVR's set-ups */
static int        note_on;                  /* the note is shown, until a button is pressed in the menu */

pvr_poly_hdr_t ph_hdr_blend, ph_hdr_add, ph_hdr_invert;
static pvr_poly_hdr_t hdr_atlas, hdr_hud[HUD_BUFS], hdr_names, hdr_desc, hdr_cred;
ph_ui_t ph_ui;
int ph_tech;                                /* the technical breakdowns: off on a cold boot, kept while the disc runs (not saved) */
#define TITLE_X     24.0f                   /* the scene's name at the top left, with the breakdowns off */
#define TITLE_Y     10.0f
#define SPARE_TECH  1u                      /* the suite mail's spare word, bit 0: the breakdowns, given to the game and back */

static const ph_scene_t *cur;               /* the scene on screen, or NULL in the menu */
static int scene_ok[NSCENES], scene_ran[NSCENES];
static const ph_cue_t *cap;                 /* the caption shown, or NULL for the keys */
static int autoplay;                        /* PLAY ALL with the breakdowns off: no caption and no keys at the bottom */
#define AUTO_SCENE_S 30.0f                  /* seconds per scene in that PLAY ALL */
static int hud_dirty;

/* ---- the clock and the TA's error events ---- */
enum { PH_TA_BEGIN, PH_TA_LISTS, PH_TA_FINISH, PH_TA_WAIT, PH_TA_PHASES };
static const char *const ta_phase_name[PH_TA_PHASES] = { "in begin", "in lists", "in finish", "waiting" };
static const char ta_kind[SH4DER_PVRX_TA_EVENTS] = { 'I', 'S', 'P', 'O', 'E', 'F' };

static struct {
    uint64_t frame_us, wait_us, pvr_us, dma_us;
    uint32_t frame_max_us;                  /* the longest picture-to-picture time since the overlay was last written */
    unsigned frames, dmas, pvr_n;
    sh4der_pvrx_ta_t ta_last, ta_period;
    uint32_t ta[NSCENES + 1u][PH_TA_PHASES][SH4DER_PVRX_TA_EVENTS];   /* the last row: the menu */
    uint32_t begun[NSCENES + 1u];
} clk;

static unsigned scene_index(void) {
    unsigned i;

    for (i = 0; i < NSCENES; i++) if (scene[i] == cur) return i;
    return NSCENES;
}

/* the events since the last reading, put down to `phase` of the scene on screen */
static void ta_take(unsigned phase) {
    sh4der_pvrx_ta_t now, d;
    const unsigned s = scene_index();
    unsigned i;

    sh4der_pvrx_ta_errors(&now);
    sh4der_pvrx_ta_since(&now, &clk.ta_last, &d);
    clk.ta_last = now;
    for (i = 0; i < SH4DER_PVRX_TA_EVENTS; i++) {
        clk.ta[s][phase][i] += d.n[i];
        clk.ta_period.n[i] += d.n[i];
    }
}

void ph_scene_begin(void) {
    ta_take(PH_TA_WAIT);
    sh4der_pvrx_scene_begin();              /* seen by the wait guard */
    ta_take(PH_TA_BEGIN);
    clk.begun[scene_index()]++;
}

int ph_scene_begin_rtt(pvr_ptr_t target, unsigned w, unsigned h, unsigned stride) {
    int r;

    ta_take(PH_TA_WAIT);
    r = sh4der_pvrx_scene_begin_rtt(target, w, h, stride);
    ta_take(PH_TA_BEGIN);
    clk.begun[scene_index()]++;
    return r;
}

void ph_scene_finish(void) {
    ta_take(PH_TA_LISTS);
    sh4der_pvrx_scene_finish();
    ta_take(PH_TA_FINISH);
}

void ph_wait_idle(void) {
    const uint64_t a = timer_us_gettime64();

    sh4der_pvrx_wait_idle();
    clk.wait_us += timer_us_gettime64() - a;
}

/* the last render done, and nothing more: safe between a scene's lists and its finish, where the TA is not ready
   until the scene is finished and a wait for ready would only run out its 100 ms */
void ph_wait_render_done(void) {
    const uint64_t a = timer_us_gettime64();

    (void)sh4der_pvrx_wait_render_done_poll(SH4DER_PVRX_WAIT_US);
    clk.wait_us += timer_us_gettime64() - a;
}

void ph_dma_us(uint32_t us) { clk.dma_us += us; clk.dmas++; }

/* one frame's clock: the wait for the PVR, the render's time */
void ph_frame_wait(void) {
    static uint64_t last;
    const uint64_t a = timer_us_gettime64();
    pvr_stats_t st;

    (void)sh4der_pvrx_wait_ready_poll(SH4DER_PVRX_WAIT_US);
    {
        const uint64_t b = timer_us_gettime64();

        clk.wait_us += b - a;
        if (last) {
            clk.frame_us += b - last;
            if ((uint32_t)(b - last) > clk.frame_max_us) clk.frame_max_us = (uint32_t)(b - last);
        }
        last = b;
    }
    /* KallistiOS gives the render's length as now less its start stamp; a render it saw no start of (a render target
       scene) reads as the time since boot, so a reading over PH_PVR_MAX_NS is left out */
    if (pvr_get_stats(&st) >= 0 && st.rnd_last_time > 0u && st.rnd_last_time < PH_PVR_MAX_NS) {
        clk.pvr_us += st.rnd_last_time / 1000u;
        clk.pvr_n++;
    }
    clk.frames++;
}

/* ---- text ---- */

/* a string into columns col .. 63 of a row of a text texture (the columns before col are kept); its length on screen */
static unsigned text_put(uint16_t *px, unsigned row, unsigned col, const char *s) {
    char line[TX_W / GLYPH_W + 1u];
    const size_t room = TX_W / GLYPH_W - col;
    size_t n = s ? strlen(s) : 0u;
    unsigned y;

    if (n > room) n = room;
    if (n) memcpy(line, s, n);
    line[n] = '\0';
    for (y = 0; y < ROW_PX; y++) memset(px + (row * ROW_PX + y) * TX_W + col * GLYPH_W, 0, (TX_W - col * GLYPH_W) * sizeof px[0]);
    minifont_set_color(255, 255, 255);   /* RGB565 white is 0xffff: opaque white in ARGB1555 too */
    minifont_draw_str(px + row * ROW_PX * TX_W + col * GLYPH_W, TX_W, line);
    return (unsigned)n;
}

static unsigned text_row(uint16_t *px, unsigned row, const char *s) { return text_put(px, row, 0u, s); }

/* a row of a text texture from column col as a quad at (x, y), each glyph scale x its size, in colour argb (translucent list) */
static void text_draw_at(const pvr_poly_hdr_t *hdr, unsigned tex_h, unsigned row, unsigned col, unsigned chars, float x, float y, float scale, uint32_t argb) {
    pvr_vertex_t v[4];
    const float w = (float)(chars * GLYPH_W) * scale, h = (float)ROW_PX * scale;
    const float u0 = (float)(col * GLYPH_W) / (float)TX_W, u1 = (float)((col + chars) * GLYPH_W) / (float)TX_W;
    const float v0 = (float)(row * ROW_PX) / (float)tex_h, v1 = (float)((row + 1u) * ROW_PX) / (float)tex_h;
    unsigned i;

    if (!chars) return;
    pvr_prim((void *)hdr, sizeof *hdr);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = x + ((i & 1u) ? w : 0.0f);
        v[i].y = y + ((i & 2u) ? h : 0.0f);
        v[i].z = 10.0f;
        v[i].u = (i & 1u) ? u1 : u0;
        v[i].v = (i & 2u) ? v1 : v0;
        v[i].argb = argb;
        v[i].oargb = 0;
    }
    pvr_prim(v, sizeof v);
}

static void text_draw(const pvr_poly_hdr_t *hdr, unsigned tex_h, unsigned row, unsigned chars, float x, float y, float scale, uint32_t argb) {
    text_draw_at(hdr, tex_h, row, 0u, chars, x, y, scale, argb);
}

/* a flat rectangle (a panel under the text, a check square) */
void ph_rect(const pvr_poly_hdr_t *hdr, float x0, float y0, float x1, float y1, float z, uint32_t argb) {
    pvr_vertex_t v[4];
    unsigned i;

    pvr_prim((void *)hdr, sizeof *hdr);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x1 : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = z;
        v[i].u = v[i].v = 0.0f;
        v[i].argb = argb;
        v[i].oargb = 0;
    }
    pvr_prim(v, sizeof v);
}

/* a soft vertical band of added light: a strip of five columns, clear at the edges and bright in the middle */
void ph_band(float x, float half, uint32_t rgb, float peak) {
    pvr_vertex_t v[10];
    static const float cx[5] = { -1.0f, -0.25f, 0.0f, 0.25f, 1.0f }, ca[5] = { 0.0f, 0.35f, 1.0f, 0.35f, 0.0f };
    unsigned i;

    pvr_prim(&ph_hdr_add, sizeof ph_hdr_add);
    for (i = 0; i < 10u; i++) {
        const unsigned c = i >> 1;
        const uint32_t a = (uint32_t)(255.0f * sh4der_sat_(ca[c] * peak));

        v[i].flags = i == 9u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = x + cx[c] * half;
        v[i].y = (i & 1u) ? 480.0f : 0.0f;
        v[i].z = 5.0f;
        v[i].u = v[i].v = 0.0f;
        v[i].argb = (a << 24) | rgb;
        v[i].oargb = 0;
    }
    pvr_prim(v, sizeof v);
}

/* every polygon of a pass (screen records), one strip each after `hdr`; a polygon with no area on screen is never sent */
void ph_send(const pvr_poly_hdr_t *hdr, const ph_poly_t *poly, unsigned npoly, const ksma_sqsend_rec_t *v, unsigned pass) {
    uint32_t sq;
    unsigned i, k;

    for (i = 0; i < npoly && poly[i].pass != pass; i++) {}
    if (i == npoly) return;                 /* nothing in this pass: no header either */
    pvr_prim((void *)hdr, sizeof *hdr);
    sq = sh4der_sqsend_begin();
    for (; i < npoly; i++) {
        const ph_poly_t *p = &poly[i];
        const ksma_sqsend_rec_t *q = &v[p->off];
        float a = 0.0f;

        if (p->pass != pass || p->n < 3u) continue;
        for (k = 0; k < p->n; k++) {
            const ksma_sqsend_rec_t *r = &q[k], *s = &q[(k + 1u) % p->n];

            a += r->x * s->y - s->x * r->y;
        }
        if (sh4der_abs_(a) < SH4DER_GUARD_MIN_AREA2_PX) continue;
        sq = sh4der_sqsend_model(sq, q, ph_strip[p->n], p->n);
    }
    sh4der_sqsend_end(sq);
}

void ph_say(const char *fmt, ...) {
    char s[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    pg_say("%s", s);
}

/* ---- the overlay ---- */

static void hud_build(void) {
    char route[PH_LINE + 1u] = "", line[PH_LINE + 1u] = "", dials[PH_LINE + 1u] = "", s[PH_LINE + 1u];
    const float n = clk.frames ? (float)clk.frames : 1.0f;
    const float sh4 = (float)(clk.frame_us > clk.wait_us ? clk.frame_us - clk.wait_us : 0u) / n * 0.001f;
    const float pvr = clk.pvr_n ? (float)clk.pvr_us / (float)clk.pvr_n * 0.001f : 0.0f;
    unsigned i;

    if (cur) cur->hud(route, line, dials);
    memset(hud_px, 0, sizeof hud_px);
    hud_len[0] = text_row(hud_px, 0, route);
    hud_len[1] = text_row(hud_px, 1, line);
    if (ph_ui.times) {
        int at;

        if (clk.dmas) at = snprintf(s, sizeof s, "SH-4 %.1f ms  PVR %.1f ms  DMA %.2f ms  TA", (double)sh4, (double)pvr, (double)clk.dma_us / (double)clk.dmas * 0.001);
        else          at = snprintf(s, sizeof s, "SH-4 %.1f ms  PVR %.1f ms  DMA --  TA", (double)sh4, (double)pvr);
        if (!sh4der_pvrx_ta_any(&clk.ta_period)) snprintf(s + at, sizeof s - (size_t)at, " ok");
        else
            for (i = 0; i < SH4DER_PVRX_TA_EVENTS && at < (int)sizeof s; i++)
                if (clk.ta_period.n[i]) at += snprintf(s + at, sizeof s - (size_t)at, " %c%u", ta_kind[i], (unsigned)clk.ta_period.n[i]);
        hud_len[2] = text_row(hud_px, 2, s);
    } else {
        hud_len[2] = 0;
    }
    hud_len[3] = text_row(hud_px, 3, dials);
    /* the real frame time, picture to picture by the clock: the mean and the longest of the last HUD_EVERY frames */
    snprintf(s, sizeof s, "FRAME %.1f ms  worst %.1f ms", (double)((float)clk.frame_us / n * 0.001f), (double)((float)clk.frame_max_us * 0.001f));
    hud_len[7] = text_row(hud_px, 7, s);
    if (cap) {
        hud_len[4] = text_row(hud_px, 4, cap->cap[0]);
        hud_len[5] = text_row(hud_px, 5, cap->cap[1]);
        hud_len[6] = text_row(hud_px, 6, "(A Continue)");
    } else {
        hud_len[4] = text_row(hud_px, 4, cur ? cur->keys : "");
        hud_len[5] = text_row(hud_px, 5, ph_tech ? "B picture only  L times  R check  START menu" : "B picture only  R check  START menu");
        hud_len[6] = 0;
    }
    {   /* the wait guard over the frames since the last rewrite: "waits ok 3.1 of 133.4 ms", or what went wrong */
        sh4der_pvrx_frame_t wf;
        char w[SH4DER_PVRX_LINE];

        (void)sh4der_pvrx_frame_check(&wf);
        (void)sh4der_pvrx_frame_line(&wf, w);
        hud_wait = text_put(hud_px, 6, WAIT_COL, w);
    }
    hud_cur = (hud_cur + 1u) % HUD_BUFS;
    pvr_txr_load(hud_px, hud_tex[hud_cur], sizeof hud_px);
    clk.frame_us = clk.wait_us = clk.pvr_us = clk.dma_us = 0u;
    clk.frame_max_us = 0u;
    clk.frames = clk.dmas = clk.pvr_n = 0u;
    memset(&clk.ta_period, 0, sizeof clk.ta_period);
    hud_dirty = 0;
}

/* the bottom box: PLAY ALL's caption with "(A Continue)", or a scene on its own: its keys (inside the open translucent list) */
static void bottom_box(void) {
    if (autoplay) return;
    if (cap) {
        ph_rect(&ph_hdr_blend, 0.0f, 364.0f, 640.0f, 444.0f, 7.0f, 0xb0140c24u);   /* the credit line goes under it */
        text_draw(&hdr_hud[hud_cur], HUD_H, 4u, hud_len[4], 32.0f, 374.0f, 1.0f, 0xffffffffu);
        text_draw(&hdr_hud[hud_cur], HUD_H, 5u, hud_len[5], 32.0f, 394.0f, 1.0f, 0xffffffffu);
        text_draw(&hdr_hud[hud_cur], HUD_H, 6u, hud_len[6], 608.0f - 8.0f * (float)hud_len[6], 420.0f, 1.0f, 0xffffd35au);
    } else {
        ph_rect(&ph_hdr_blend, 0.0f, 400.0f, 640.0f, 444.0f, 7.0f, 0xb0140c24u);
        text_draw(&hdr_hud[hud_cur], HUD_H, 4u, hud_len[4], 32.0f, 404.0f, 1.0f, 0xffffffffu);
        text_draw(&hdr_hud[hud_cur], HUD_H, 5u, hud_len[5], 32.0f, 422.0f, 1.0f, 0xffffffffu);
    }
}


/* with the breakdowns off: the scene's name at the top left and the bottom box; with them on: the panel, the four rows,
   the check's squares and the bottom box (inside the open translucent list) */
void ph_overlay(void) {
    unsigned s;

    ph_credit_draw();                       /* on every screen, the picture-only one too */
    if (ph_ui.bare) return;
    if (!ph_tech) {
        ph_title_draw(scene_index(), TITLE_X, TITLE_Y);
        bottom_box();
        return;
    }
    ph_rect(&ph_hdr_blend, 16.0f, 16.0f, 440.0f, 16.0f + 4.0f * ROW_PX + 10.0f, 7.0f, 0x99140c24u);
    for (s = 0; s < 4u; s++)
        text_draw(&hdr_hud[hud_cur], HUD_H, s, hud_len[s], 22.0f, 20.0f + (float)(s * ROW_PX), 1.0f, s == 0u ? 0xffffd35au : 0xffffffffu);
    if (ph_ui.check_done)
        for (s = 0; s < ph_ui.check_n && s < PH_CHECKS_MAX; s++)
            ph_rect(&ph_hdr_blend, 448.0f + 20.0f * (float)s, 20.0f, 464.0f + 20.0f * (float)s, 36.0f, 8.0f, ph_ui.check_pass[s] ? 0xff3ce67au : 0xffff3b4au);
    /* the wait guard's line and the frame time, lower left, over the bottom box and the credit line */
    ph_rect(&ph_hdr_blend, 16.0f, 318.0f, 24.0f + 8.0f * (float)hud_wait, 338.0f, 7.0f, 0x99140c24u);
    text_draw_at(&hdr_hud[hud_cur], HUD_H, 6u, WAIT_COL, hud_wait, 20.0f, 320.0f, 1.0f, 0xffffffffu);
    ph_rect(&ph_hdr_blend, 16.0f, 338.0f, 24.0f + 8.0f * (float)hud_len[7], 358.0f, 7.0f, 0x99140c24u);
    text_draw(&hdr_hud[hud_cur], HUD_H, 7u, hud_len[7], 20.0f, 340.0f, 1.0f, 0xffffffffu);
    bottom_box();
}

/* ---- set up ---- */

/* the text in the menu's box into its picture, and the picture to video memory; only when the text changes, and after
   the last render, which may still read the picture */
static void desc_set(const char *s) {
    if (desc_ok && s == desc_shown) return;
    (void)phu_desc_raster(desc_px, menu_w.desc, s, NULL);
    ph_wait_idle();
    pvr_txr_load(desc_px, desc_tex, sizeof desc_px);
    desc_shown = s;
    desc_ok = 1;
}

/* the credits lines from `first` on into their picture (or, for PHU_CRED_INFO + g and PHU_CRED_FEAT + g, game g's two
   pages), and the picture to video memory; only when the scroll or the page changes, and after the last render, as
   desc_set */
static void cred_set(unsigned first) {
    if (cred_ok && first == cred_first) return;
    if (first >= PHU_CRED_FEAT) (void)phu_info_raster(cred_px, menu_w.cred, first - PHU_CRED_FEAT, 1);
    else if (first >= PHU_CRED_INFO) (void)phu_info_raster(cred_px, menu_w.cred, first - PHU_CRED_INFO, 0);
    else (void)phu_cred_raster(cred_px, menu_w.cred, first);
    ph_wait_idle();
    pvr_txr_load(cred_px, cred_tex, sizeof cred_px);
    cred_first = first;
    cred_ok = 1;
}

static int setup_textures(void) {
    unsigned i;

    atlas_tex = pvr_mem_malloc(TX_W * ATLAS_H * 2u);
    for (i = 0; i < HUD_BUFS; i++) hud_tex[i] = pvr_mem_malloc(TX_W * HUD_H * 2u);
    names_tex = pvr_mem_malloc(sizeof names_px);
    desc_tex = pvr_mem_malloc(sizeof desc_px);
    cred_tex = pvr_mem_malloc(sizeof cred_px);
    if (!atlas_tex || !hud_tex[0] || !hud_tex[1] || !hud_tex[2] || !names_tex || !desc_tex || !cred_tex) return 0;

    memset(atlas_px, 0, sizeof atlas_px);
    menu_w.title = text_row(atlas_px, PHU_MINI_TITLE, PHU_TITLE);
    menu_w.sub = text_row(atlas_px, PHU_MINI_SUB, PHU_SUB);
    pvr_txr_load(atlas_px, atlas_tex, sizeof atlas_px);
    for (i = 0; i < NSCENES; i++)
        if (strcmp(phu_name[i], scene[i]->name) != 0) printf("pvrhacks: the menu calls scene %u \"%s\", the scene \"%s\"\n", i + 1u, phu_name[i], scene[i]->name);
    if (!phu_names_raster(names_px, menu_w.name)) return 0;
    pvr_txr_load(names_px, names_tex, sizeof names_px);
    desc_ok = 0;                            /* the box's text is put in by desc_set */
    cred_ok = 0;                            /* the credits by cred_set */
    memset(hud_px, 0, sizeof hud_px);
    for (i = 0; i < HUD_BUFS; i++) pvr_txr_load(hud_px, hud_tex[i], sizeof hud_px);
    return 1;
}

/* a scene's name without its menu number: "5 LAVA POOL" is "LAVA POOL" */
static const char *scene_title(const char *name) {
    while (*name >= '0' && *name <= '9') name++;
    if (*name == ' ') name++;
    return name;
}

/* a note in the menu's box, in place of the picked entry's text, until a button is pressed */
static void note_set(const char *s) {
    snprintf(note, sizeof note, "%.*s", (int)(sizeof note - 1u), s);   /* what the box cannot show is left off */
    note_on = 1;
    desc_ok = 0;                            /* the same buffer, new words */
}

static void setup_headers(void) {
    pvr_poly_cxt_t cxt;
    unsigned i;

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* added light */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_ONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&ph_hdr_add, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* panels and squares */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&ph_hdr_blend, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);   /* the negative flash: 1 - what is there */
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.blend.src = PVR_BLEND_INVDESTCOLOR;
    cxt.blend.dst = PVR_BLEND_ZERO;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&ph_hdr_invert, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED, TX_W, ATLAS_H, atlas_tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_atlas, &cxt);
    for (i = 0; i < HUD_BUFS; i++) {
        pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED, TX_W, HUD_H, hud_tex[i], PVR_FILTER_NONE);
        cxt.gen.culling = PVR_CULLING_NONE;
        cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
        cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
        cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&hdr_hud[i], &cxt);
    }
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, PHU_NAMES_TW, PHU_NAMES_TH, names_tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_names, &cxt);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, PHU_DESC_TW, PHU_DESC_TH, desc_tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_desc, &cxt);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_TR_POLY, PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_NONTWIDDLED, PHU_CRED_TW, PHU_CRED_TH, cred_tex, PVR_FILTER_NONE);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATEALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&hdr_cred, &cxt);
}

/* 1 when the frame is ready; a scene that cannot run is left out of the menu and PLAY ALL */
static int setup(void) {
    pvr_init_params_t pvr_params = pvr_default_params;     /* KallistiOS's defaults (dc/pvr.h) ... */
    unsigned i;
    int any = 0;

    pvr_params.opb_sizes[1] = PVR_BINSIZE_16;               /* ... plus bins for the opaque modifier list (SHADOW PUPPETS) */
    pvr_init(&pvr_params);                  /* direct lists, no vertex DMA: the store-queue sender needs that */
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);
    ph_strip_init();
    if (!setup_textures()) return 0;
    (void)ph_credit_init();                 /* no video memory for it: the screens go without the line */
    for (i = 0; i < NSCENES; i++) title_names[i] = scene_title(scene[i]->name);
    (void)ph_title_init(title_names, NSCENES);   /* no video memory for it: the scenes go without their names */
    setup_headers();
    if (!sh4der_poly_hdr_ok((const uint32_t *)&ph_hdr_blend)) return 0;
    for (i = 0; i < NSCENES; i++) any |= scene_ok[i] = scene[i]->init();
#ifdef PH_TITLE_ART
    memset(&title_g, 0, sizeof title_g);    /* after the scenes: they come first for video memory */
    menu_w.art = sh4der_ca_setup(&title_g, 0, 1);
    if (menu_w.art) {
        pvr_txr_load(ph_title_art, title_g.tex[0], sizeof ph_title_art);
        sh4der_vhs_init(&title_vhs, 640.0f, 480.0f);
        sh4der_vhs_headers(&title_hdr);
    } else {
        printf("pvrhacks: no video memory for the title picture (%u KB short): the menu draws its poster\n", title_g.short_kb);
    }
#endif
    sh4der_pvrx_ta_errors(&clk.ta_last);
    return any;
}

static void teardown(void) {
    unsigned i;

    sh4der_pvrx_wait_idle();
    for (i = 0; i < NSCENES; i++) if (scene_ok[i]) scene[i]->fini();
    ph_credit_free();
    ph_title_free();
#ifdef PH_TITLE_ART
    sh4der_ca_shutdown(&title_g);
    menu_w.art = 0;
#endif
    if (atlas_tex) pvr_mem_free(atlas_tex);
    for (i = 0; i < HUD_BUFS; i++) if (hud_tex[i]) pvr_mem_free(hud_tex[i]);
    if (names_tex) pvr_mem_free(names_tex);
    if (desc_tex) pvr_mem_free(desc_tex);
    atlas_tex = names_tex = desc_tex = NULL;
    memset(hud_tex, 0, sizeof hud_tex);
    memset(scene_ok, 0, sizeof scene_ok);
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
    pvr_shutdown();
}

/* ---- the pad ---- */

#define KEY_L (1u << 30)                    /* the triggers as two more buttons */
#define KEY_R (1u << 31)
#define PADS_MAX 4

static unsigned pad_now, pad_prev;
static int pad_seen;                        /* a pad has answered since boot */

/* the buttons held on every pad, together: any pad works the menu, the scenes and the pages */
static unsigned pad_buttons(void) {
    unsigned b = 0u;
    int i;

    for (i = 0; i < PADS_MAX; i++) {
        maple_device_t *dev = maple_enum_type(i, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;

        if (!st) continue;
        pad_seen = 1;
        b |= st->buttons;
        if (st->ltrig > 128) b |= KEY_L;
        if (st->rtrig > 128) b |= KEY_R;
    }
    return b;
}

static unsigned pad_read(void) {
    const unsigned b = pad_buttons();

    pad_prev = pad_now;
    pad_now = b;
    return b & ~pad_prev;                          /* pressed this frame */
}

/* ---- the result pages ---- */

/* 1: run PLAY ALL again; 0: back to the menu */
static int pages(void) {
    static const char *const keys = "A B pages  START again  X menu";
    unsigned page = 0u, s, p, e, prev = ~0u;

    teardown();
    vid_set_mode(DM_640x480, PM_RGB565);
    pg_init();
    pg_nlines = 0u; pg_nplots = 0u;
    for (s = 0; s < NSCENES; s++) {
        if (!scene_ran[s]) continue;
        scene[s]->report();
        pg_say("TA error events (I ISP cache, S strip, P parameters, O object");
        pg_say("lists, E input error, F input queue); %u scenes begun:", (unsigned)clk.begun[s]);
        for (p = 0; p < PH_TA_PHASES; p++) {
            char row[PH_LINE + 1u];
            int at = snprintf(row, sizeof row, "  %-10s", ta_phase_name[p]);

            for (e = 0; e < SH4DER_PVRX_TA_EVENTS && at < (int)sizeof row; e++)
                at += snprintf(row + at, sizeof row - (size_t)at, " %c %u", ta_kind[e], (unsigned)clk.ta[s][p][e]);
            pg_say("%s", row);
        }
        pg_break();
    }
    pg_draw(page, "PVR HACKS", keys);
    ph_credit_blit(vram_s, 640u);
    for (;;) {
        const unsigned now = pad_buttons(), n = pg_pages(), hit = now & ~prev;

        prev = now;
        if ((hit & CONT_START) && page == n - 1u) return 1;
        if (hit & CONT_X) return 0;
        if ((hit & CONT_A) && page + 1u < n) { page++; pg_draw(page, "PVR HACKS", keys); ph_credit_blit(vram_s, 640u); }
        if ((hit & CONT_B) && page > 0u) { page--; pg_draw(page, "PVR HACKS", keys); ph_credit_blit(vram_s, 640u); }
        thd_sleep(20);
    }
}

/* ---- the menu ---- */

#define MENU_IDLE_S 10.0f

/* a word of the menu as a quad cut from its picture, the picture's texels modulated by the item's colour */
static void menu_text(const phu_item_t *q) {
    const pvr_poly_hdr_t *hdr = q->src == PHU_SRC_NAMES ? &hdr_names : q->src == PHU_SRC_DESC ? &hdr_desc :
                                q->src == PHU_SRC_CRED ? &hdr_cred : &hdr_atlas;
    const float tw = q->src == PHU_SRC_NAMES ? (float)PHU_NAMES_TW : q->src == PHU_SRC_DESC ? (float)PHU_DESC_TW :
                     q->src == PHU_SRC_CRED ? (float)PHU_CRED_TW : (float)TX_W;
    const float th = q->src == PHU_SRC_NAMES ? (float)PHU_NAMES_TH : q->src == PHU_SRC_DESC ? (float)PHU_DESC_TH :
                     q->src == PHU_SRC_CRED ? (float)PHU_CRED_TH : (float)ATLAS_H;
    pvr_vertex_t v[4];
    unsigned i;

    pvr_prim((void *)hdr, sizeof *hdr);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = q->x[0] + ((i & 1u) ? (float)q->tw * q->scale : 0.0f);
        v[i].y = q->y[0] + ((i & 2u) ? (float)q->th * q->scale : 0.0f);
        v[i].z = q->z;
        v[i].u = (i & 1u) ? (float)q->tw / tw : 0.0f;
        v[i].v = (float)(q->ty + ((i & 2u) ? q->th : 0u)) / th;
        v[i].argb = q->argb;
        v[i].oargb = 0;
    }
    pvr_prim(v, sizeof v);
}

static void menu_frame(float t) {
    static phu_item_t it[PHU_ITEMS];
    float s, c;
    unsigned i, n;

    sh4der_sincos_(t * 0.7f, &s, &c);
    (void)c;
    desc_set(note_on ? note : phu_box_text(&menu_at));   /* before the scene opens: it may wait for the last render */
    if (menu_at.screen == PHU_CREDITS) cred_set(menu_at.scroll);   /* the same */
    if (menu_at.screen == PHU_GAME_INFO) cred_set(PHU_CRED_INFO + menu_at.game);
    if (menu_at.screen == PHU_GAME_FEAT) cred_set(PHU_CRED_FEAT + menu_at.game);
    menu_w.note = note_on;
    music_heard(&menu_w.playing, &menu_w.heard);
    n = phu_layout(&menu_at, &menu_w, scene_ok, games, ph_tech, 6.0f * s, it, sizeof it / sizeof it[0]);
#ifdef PH_TITLE_ART
    if (menu_w.art) (void)sh4der_vhs_frame(&title_vhs, t, &title_f);   /* the tape's rows and wear, before the scene */
#endif
    ph_scene_begin();
#ifdef PH_TITLE_ART
    if (menu_w.art) {                       /* the picture's green under everything ... */
        pvr_list_begin(PVR_LIST_OP_POLY);
        (void)sh4der_vhs_draw_op(&title_g, 0u, &title_vhs, &title_f);
        pvr_list_finish();
    }
#endif
    pvr_list_begin(PVR_LIST_TR_POLY);
#ifdef PH_TITLE_ART
    if (menu_w.art) (void)sh4der_vhs_draw_tr(&title_g, 0u, &title_vhs, &title_f, &title_hdr);   /* ... its red and blue, the wear */
#endif
    for (i = 0; i < n; i++) {
        const phu_item_t *q = &it[i];

        if (q->kind == PHU_RECT) {
            ph_rect(&ph_hdr_blend, q->x[0], q->y[0], q->x[1], q->y[1], q->z, q->argb);
        } else if (q->kind == PHU_SLAB) {
            pvr_vertex_t v[4];
            unsigned k;

            pvr_prim(&ph_hdr_blend, sizeof ph_hdr_blend);
            for (k = 0; k < 4u; k++) {
                v[k].flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
                v[k].x = q->x[k]; v[k].y = q->y[k]; v[k].z = q->z; v[k].u = v[k].v = 0.0f;
                v[k].argb = q->argb; v[k].oargb = 0;
            }
            pvr_prim(v, sizeof v);
        } else {
            menu_text(q);
        }
    }
    ph_credit_draw();
    pvr_list_finish();
    ph_scene_finish();
}

/* path through the file loader: the disc's file, or the same file in the PC folder. A file that
   is in neither keeps its disc path, so the messages name it as before. */
static const char *ph_file(const char *path, char out[SH4DER_ASSET_PATH_MAX]) {
    if (sh4der_asset_path(path, out, SH4DER_ASSET_PATH_MAX) == 0)
        return out;
    return path;
}

/* song i's path through the file loader into out; 0 when the song has no disc name */
static int ph_song_path(unsigned i, char out[SH4DER_ASSET_PATH_MAX]) {
    char disc[PHS_PATH_MAX];

    if (!phs_path(i, disc)) {
        out[0] = '\0';
        return 0;
    }
    if (sh4der_asset_path(disc, out, SH4DER_ASSET_PATH_MAX) != 0)
        snprintf(out, SH4DER_ASSET_PATH_MAX, "%s", disc);
    return 1;
}

/* the menu's songs as one set, from byte `pos` of `track`, rising from silence; a place the files do not have starts
   from the top. 0 when there is no music (music.why says why). */
static int music_begin(unsigned track, uint32_t pos) {
    unsigned i;

    for (i = 0; i < MUSIC_N; i++) {
        (void)ph_song_path(i, music_path[i]);
        music_paths[i] = music_path[i];
    }
    music_song = MUSIC_MENU;
    if (sh4der_music_start_at(&music, music_paths, MUSIC_N, track, pos, SH4DER_MUSIC_VOLUME, MUSIC_RISE_MS)) return 1;
    if ((track || pos) && sh4der_music_start_at(&music, music_paths, MUSIC_N, 0u, 0u, SH4DER_MUSIC_VOLUME, MUSIC_RISE_MS)) return 1;
    printf("pvrhacks: %s\n", music.why);
    return 0;
}

/* the Sound Test's song `song` played alone, looping: what plays fades out first. The menu's songs' place is kept the
   first time, so leaving the Sound Test carries them on from there. */
static void music_play_song(unsigned song) {
    static char path[SH4DER_ASSET_PATH_MAX];
    const char *one = path;

    if (!ph_song_path(song, path)) return;
    if (music_song == MUSIC_MENU) menu_placed = sh4der_music_where(&music, &menu_track, &menu_pos);
    if (music.have_stream) {
        if (sh4der_music_switch(&music, &one, 1u, 0u, 0u, SH4DER_MUSIC_FADE_OUT_MS, SH4DER_MUSIC_FADE_IN_MS)) music_song = (int)song;
    } else if (sh4der_music_start_at(&music, &one, 1u, 0u, 0u, SH4DER_MUSIC_VOLUME, MUSIC_RISE_MS)) {
        music_song = (int)song;
    }
    if (music_song != (int)song) printf("pvrhacks: %s\n", music.why);
}

/* back to the menu's songs, at the place they had when the Sound Test played its first song */
static void music_menu_again(void) {
    unsigned i;

    if (music_song == MUSIC_MENU) return;
    for (i = 0; i < MUSIC_N; i++) {
        (void)ph_song_path(i, music_path[i]);
        music_paths[i] = music_path[i];
    }
    if (sh4der_music_switch(&music, music_paths, MUSIC_N, menu_placed ? menu_track : 0u, menu_placed ? menu_pos : 0u,
                            SH4DER_MUSIC_FADE_OUT_MS, SH4DER_MUSIC_FADE_IN_MS))
        music_song = MUSIC_MENU;
}

/* the Sound Test's line under its list: the row of the song playing and how far into it the music is */
static void music_heard(int *row, float *part) {
    unsigned track;
    uint32_t pos;

    *row = music_song;
    *part = -1.0f;
    if (!sh4der_music_heard(&music, &track, &pos) || track >= music.seq.n || music.seq.size[track] == 0u) return;
    if (music_song == MUSIC_MENU) *row = (int)track;
    *part = (float)pos / (float)music.seq.size[track];
}

/* the menu's sounds, after the music has started (it starts the sound driver); a file not on the disc is left silent */
static void sfx_begin(void) {
    unsigned i;

    sfx_driver = 0;
    if (!music.have_stream) {
        if (snd_init() < 0) { printf("pvrhacks: the sound driver did not start: no menu sounds\n"); return; }
        sfx_driver = 1;
    }
    for (i = 0; i < SFX_N; i++) {
        char path[SH4DER_ASSET_PATH_MAX];

        sfx[i] = snd_sfx_load(ph_file(sfx_kind[i].path, path));
        if (sfx[i] == SFXHND_INVALID) printf("pvrhacks: %s is not on the disc: that menu sound is silent\n", sfx_kind[i].path);
    }
}

/* the effects unloaded, before the music stops (it shuts the sound driver down) */
static void sfx_end(void) {
    unsigned i;

    snd_sfx_unload_all();
    for (i = 0; i < SFX_N; i++) sfx[i] = SFXHND_INVALID;
    if (sfx_driver && !music.have_stream) snd_shutdown();   /* else the music's stop shuts it down, after its stream */
    sfx_driver = 0;
}

static void sfx_play(unsigned k) {
    if (k < SFX_N && sfx[k] != SFXHND_INVALID) (void)snd_sfx_play(sfx[k], sfx_kind[k].volume, 128);
}

/* the sound phu_step asked for */
static void menu_sound(unsigned snd) {
    if (snd == PHU_SND_TICK) sfx_play(SFX_TICK);
    else if (snd == PHU_SND_SELECT) sfx_play(SFX_SELECT);
    else if (snd == PHU_SND_CANCEL) sfx_play(SFX_CANCEL);
    else if (snd == PHU_SND_TOGGLE) sfx_play(ph_tech ? SFX_TICK_ON : SFX_TICK_OFF);
}

/* 1 when the first bytes of a file are an ELF header: arch_exec needs a plain binary (objcopy -O binary) */
static int is_elf(const uint8_t *p) { return p[0] == 0x7fu && p[1] == 'E' && p[2] == 'L' && p[3] == 'F'; }

/* 1 when /cd/MENU.BIN is on the disc and is not an ELF, so the game can come back to this program. Without it the game
   could not come back, and an ELF there would be started as code. */
static int menu_file_ok(void) {
    const file_t f = sh4der_asset_open(SUITE_MENU_FILE, O_RDONLY);
    uint8_t head[4];
    int ok;

    if (f < 0) { printf("pvrhacks: %s is not on the disc: no game in the menu\n", SUITE_MENU_FILE); return 0; }
    ok = fs_read(f, head, sizeof head) == (ssize_t)sizeof head && !is_elf(head);
    fs_close(f);
    if (!ok) printf("pvrhacks: %s is not a plain binary: no game in the menu\n", SUITE_MENU_FILE);
    return ok;
}

/* 1 when game g's binary is on the disc, is not an ELF and holds one suite mail, so it can be started and can come back: the file
   read through once in pieces, nothing kept. The marks are copied from this program's own mails, so the binary holds
   each mark once (the game finds this program's mail by it). */
static int game_probe(unsigned g) {
    const char *const file = game_file[g];
    const file_t f = sh4der_asset_open(file, O_RDONLY);
    uint8_t *buf;
    char mark[16], mmark[16];
    ssize_t total, done = 0, got;
    size_t keep = 0, i;
    unsigned mails = 0, music_mails = 0;
    int elf = 0;

    if (f < 0) { printf("pvrhacks: %s is not on the disc: not in the menu\n", file); return 0; }
    total = fs_total(f);
    buf = total >= 1024 && (size_t)total <= SUITE_IMAGE_MAX ? memalign(32, GAME_SCAN + 32u) : NULL;
    if (!buf) { fs_close(f); printf("pvrhacks: %s is not a program this menu can start\n", file); return 0; }
    for (i = 0; i < 16u; i++) { mark[i] = suite_mail.mark[i]; mmark[i] = suite_music_mail.mark[i]; }
    while (done < total && (got = fs_read(f, buf + keep, GAME_SCAN)) > 0) {
        const size_t have = keep + (size_t)got;

        if (done == 0 && got >= 4) elf = is_elf(buf);
        done += got;
        for (i = 0; i + sizeof(suite_mail_t) <= have; i += 4u) {    /* buf[0] is always at a multiple of 4 in the file */
            if (!memcmp(buf + i, mark, 16u)) mails++;
            if (!memcmp(buf + i, mmark, 16u)) music_mails++;
        }
        keep = have - i;                    /* the tail a mark could start in, carried to the next read */
        memmove(buf, buf + i, keep);
    }
    fs_close(f);
    free(buf);
    if (elf) { printf("pvrhacks: %s is an ELF, not a plain binary: not in the menu\n", file); return 0; }
    if (done != total || mails != 1u || music_mails > 1u) {
        printf("pvrhacks: %s holds %u suite mails, %u music mails: not in the menu\n", file, mails, music_mails);
        return 0;
    }
    return 1;
}

/* game g: the music faded out while the menu stays on screen, then stopped; the game's binary loaded, its suite mail
   given the game's row and its music mail the place in the songs; this program torn down and the game started in its
   place. Comes back only when the game cannot be started: a note says why and the songs play on. */
static void game_start(uint64_t t0, unsigned g) {
    unsigned track = 0u;
    uint32_t pos = 0u;
    const int placed = music_song == MUSIC_MENU && sh4der_music_where(&music, &track, &pos);   /* before the fade: after it there is no place */
    const uint64_t a = timer_ms_gettime64();
    suite_mail_t *mail;
    suite_music_mail_t *mm;
    size_t size = 0;
    void *image;
    char say[64];
    char game_path[SH4DER_ASSET_PATH_MAX];

    snprintf(say, sizeof say, "loading %s ...", phu_game[g]);
    note_set(say);
    if (sh4der_music_fade_out(&music, SH4DER_MUSIC_FADE_OUT_MS))
        while (!sh4der_music_silent(&music) && timer_ms_gettime64() - a < HANDOVER_MS) {
            (void)pad_read();
            ph_frame_wait();
            menu_frame((float)(timer_ms_gettime64() - t0) * 0.001f);
        }
    ph_wait_idle();
    sfx_end();
    sh4der_music_stop(&music);              /* the game starts its own sound driver */
    image = suite_load(ph_file(game_file[g], game_path), &size);
    mail = image && !is_elf(image) ? suite_mail_find(image, size) : NULL;
    if (!mail) {
        snprintf(say, sizeof say, image ? "%s: its binary cannot be started" : "%s: could not be read from the disc", phu_game[g]);
        note_set(say);
        free(image);
        (void)music_begin(placed ? track : 0u, placed ? pos : 0u);
        sfx_begin();
        return;
    }
    mm = suite_music_mail_find(image, size);
    if (mm) { mm->valid = placed ? 1u : 0u; mm->count = MUSIC_N; mm->track = track; mm->pos = pos; }   /* handed back as it is */
    mail->chain = 0u;
    mail->index = (uint32_t)GAME_PICK(g);
    mail->status = SUITE_OK;
    mail->spare = ph_tech ? SPARE_TECH : 0u;   /* the game hands it back as it came */
    teardown();
    suite_exec(image, size);
}

/* the pick: 0 PLAY ALL, 1 + n scene n (a game is started from here and does not come back to the caller) */
static int menu(void) {
    static int armed;                       /* A and Start start nothing until seen up once: someone back from the game may still hold A */
    const uint64_t t0 = timer_ms_gettime64();
    uint64_t idle = t0;

    cur = NULL;
    for (;;) {
        unsigned hit = pad_read(), keys, pick = 0u;
        const uint64_t now = timer_ms_gettime64();
        int act;

        if (hit) { idle = now; note_on = 0; }
        if (menu_at.screen != PHU_DEMOS) idle = now;   /* the idle time counts only on the tech demos list, from zero */
        if (pad_seen && !(pad_now & (CONT_A | CONT_START))) armed = 1;
        if (!armed) hit &= ~(unsigned)(CONT_A | CONT_START);
        keys = ((hit & CONT_DPAD_UP) ? PHU_K_UP : 0u) | ((hit & CONT_DPAD_DOWN) ? PHU_K_DOWN : 0u) |
               ((hit & CONT_DPAD_LEFT) ? PHU_K_LEFT : 0u) | ((hit & CONT_DPAD_RIGHT) ? PHU_K_RIGHT : 0u) |
               ((hit & CONT_A) ? PHU_K_A : 0u) | ((hit & CONT_B) ? PHU_K_B : 0u) | ((hit & CONT_START) ? PHU_K_START : 0u);
        act = phu_step(&menu_at, keys, scene_ok, games, &pick);
        if (act == PHU_TOGGLE_TICK) ph_tech = !ph_tech;
        menu_sound(menu_at.sound);
        if (act == PHU_PLAY_SONG) music_play_song(pick);
        if (menu_at.screen != PHU_SOUND) music_menu_again();   /* out of the Sound Test: the menu's songs again */
        if (act == PHU_START_GAME) {
            game_start(t0, pick);           /* back here only when the game could not be started */
            idle = timer_ms_gettime64();
            continue;
        }
        if (act == PHU_PLAY_ALL) return 0;
        if (act == PHU_SCENE) return 1 + (int)pick;
        if ((float)(now - idle) * 0.001f > MENU_IDLE_S) {
            menu_at.demo = 0u;
            return 0;
        }
        ph_frame_wait();
        menu_frame((float)(now - t0) * 0.001f);
    }
}

/* ---- a scene, played or free ---- */

static void enter(unsigned s, int mode) {
    cur = scene[s];
    scene_ran[s] = 1;
    ph_ui.times = 1;
    ph_ui.bare = 0;
    ph_ui.check_done = 0u;
    cap = NULL;
    cur->enter(mode);
    hud_dirty = 1;
}

/* one scene's script with captions, then its check; 0 when Start stopped it. The scene runs on behind the box; A moves to the
   next caption, and A on the last one goes on to the check. With the breakdowns off: no caption, the script's steps
   every AUTO_SCENE_S / ncue seconds, and after AUTO_SCENE_S seconds on to the next scene with no check. */
static int play_scene(unsigned s) {
    const uint64_t t0 = timer_ms_gettime64();
    uint64_t last = t0;
    unsigned c = 0u;

    autoplay = !ph_tech;
    enter(s, PH_MODE_PLAY);
    cur->cue_to(&cur->cue[0], NULL);
    cap = autoplay ? NULL : &cur->cue[0];
    hud_dirty = 1;
    for (;;) {
        const unsigned hit = pad_read();
        const uint64_t now = timer_ms_gettime64();
        const float t = (float)(now - t0) * 0.001f, dt = (float)(now - last) * 0.001f;
        const int step = autoplay ? t >= AUTO_SCENE_S * (float)(c + 1u) / (float)(cur->ncue ? cur->ncue : 1u)
                                  : (hit & CONT_A) != 0u;   /* the script's next step is due */

        last = now;
        if (hit & CONT_START) { cur->leave(); autoplay = 0; return 0; }
        if (autoplay ? t >= AUTO_SCENE_S : step && c + 1u >= cur->ncue) break;
        if (step && c + 1u < cur->ncue) {
            c++;
            cur->cue_to(&cur->cue[c], &cur->cue[c - 1u]);
            if (!autoplay) cap = &cur->cue[c];
            hud_dirty = 1;
        }
        ph_frame_wait();
        if (hud_dirty || clk.frames >= HUD_EVERY) hud_build();
        cur->frame(t, dt, PH_MODE_PLAY);
    }
    if (!autoplay) cur->check();
    cur->leave();
    autoplay = 0;
    return 1;
}

/* PLAY ALL: every scene that can run, in turn; 1 when it ran to the end and checked (the result pages follow), 0 when
   Start stopped it or the breakdowns were off (back to the menu) */
static int play_all(void) {
    const int checks = ph_tech;
    unsigned s;

    for (s = 0; s < NSCENES; s++)
        if (scene_ok[s] && !play_scene(s)) return 0;
    return checks;
}

/* a scene to play with; 1 when R asked for the check (its pages follow) */
static int free_play(unsigned s) {
    const uint64_t t0 = timer_ms_gettime64();
    uint64_t last = t0;

    enter(s, PH_MODE_FREE);
    for (;;) {
        const unsigned hit = pad_read();
        const uint64_t now = timer_ms_gettime64();
        const float t = (float)(now - t0) * 0.001f, dt = (float)(now - last) * 0.001f;

        last = now;
        if (hit & CONT_START) { cur->leave(); return 0; }
        if (hit & KEY_R) { cur->check(); cur->leave(); return 1; }
        if (hit & KEY_L) ph_ui.times = !ph_ui.times;
        if (hit & CONT_B) ph_ui.bare = !ph_ui.bare;
        cur->key(hit & ~(unsigned)(CONT_B | KEY_L | KEY_R | CONT_START));
        if (hit) hud_dirty = 1;
        ph_frame_wait();
        if (hud_dirty || clk.frames >= HUD_EVERY) hud_build();
        cur->frame(t, dt, PH_MODE_FREE);
    }
}

int main(int argc, char **argv) {
    const int back = suite_mail.index >= (uint32_t)GAME_PICK(0) && suite_mail.index < (uint32_t)GAME_PICK(PHU_GAMES);   /* a game this program started came back to it */
    const unsigned came = back ? suite_mail.index - (uint32_t)GAME_PICK(0) : 0u;
    int again = 0;
    unsigned g;

    (void)argc;
    (void)argv;
    sh4der_reset_install();
#ifndef SH4DER_ASSET_DISC_ONLY
    sh4der_asset_pc_root(PH_PC_ROOT);   /* a file not on the disc: from the PC */
#endif
    (void)pad_read();                       /* buttons still held from the game are not presses */
    if (menu_file_ok())                     /* before the music: the drive reads the files alone */
        for (g = 0; g < PHU_GAMES; g++) games |= game_probe(g) ? 1u << g : 0u;
    if (back) games |= 1u << came;
    if (back && suite_music_mail.valid && suite_music_mail.count == MUSIC_N && suite_music_mail.track < MUSIC_N)
        (void)music_begin(suite_music_mail.track, suite_music_mail.pos);
    else
        (void)music_begin(0u, 0u);
    sfx_begin();
    if (!music.on) note_set(music.why);
    else if (back && suite_mail.status == SUITE_FAULT) {
        char say[64];

        snprintf(say, sizeof say, "%s ended on its fault page", phu_game[came]);
        note_set(say);
    }
    if (back) {
        menu_at.screen = PHU_GAME;
        menu_at.game = came;
        menu_at.top = PHU_TOP_GAME;
        ph_tech = (suite_mail.spare & SPARE_TECH) != 0u;   /* the tick box as it was when the game started */
    }
    for (;;) {
        int pick, checked;

        memset(scene_ran, 0, sizeof scene_ran);
        memset(clk.ta, 0, sizeof clk.ta);
        memset(clk.begun, 0, sizeof clk.begun);
        if (!setup()) {
            printf("pvrhacks: no video memory for the text, a header did not compile, or no scene can run\n");
            teardown();
            sfx_end();
            sh4der_music_stop(&music);
            return 1;
        }
        pick = again ? 0 : menu();
        checked = pick == 0 ? play_all() : free_play((unsigned)(pick - 1));
        cur = NULL;
        if (checked) {
            again = pages();
            continue;                       /* pages() shut the PVR down: set up again */
        }
        again = 0;
        teardown();
    }
    return 0;
}
