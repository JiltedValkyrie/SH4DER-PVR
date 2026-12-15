/* Bio Invaders: the Dreamcast program

   demo/bioinvaders/bi_main.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   A game for one player. You look down a microscope at tissue under a blood vessel and run the body's defence against
   one infection (the rules: bi_sim.h; what a frame draws: bi_view.h).

   THE BUTTONS, in play
     stick or D-pad   moves the microscope; the crosshair is the middle of the view
     A                tap: an alarm that calls the white cells near the crosshair; hold: calls all of them
     X                marks a gate on the vessel's wall (the crosshair on the wall)
     Y                posts a big eater at the crosshair
     B                held on a crack: plugs it
     R trigger        focus: pressed in is deep, where the hiders show
     Start            the pause menu: RESUME, EXIT TO TITLE, and EXIT TO MENU when a disc's menu started the game

   A line at the foot of the play screen says what each button does. The screen after the title picks the difficulty,
   and under it HOW TO PLAY and, when a disc's menu started the game, MAIN MENU (back to /cd/MENU.BIN). HOW TO PLAY is
   also shown once before the first game after the console is switched on.

   THE RUMBLE PACK (include/sh4der_rumble.h). A swimmer reaching the blood and each quarter of the fever thermometer
   buzz hard, a lost game harder; a gate, a plug, a big eater and a white cell dying give a small knock; a win a light
   buzz. The buzz stops on every screen but play and the end of a game, and before the game goes back to the menu.

   THE TITLE SCREENS. The title, the difficulty screen and HOW TO PLAY show the title picture played from a worn video
   tape (include/sh4der_vhs.h), the words still over it. It stops when a game starts.

   THE FRAME. The game runs 30 rule steps per second (BI_DT) and draws as fast as the PVR lets it, which with four
   hidden pictures per frame is meant to be 30 frames per second. Each frame the PVR draws, before the screen:
     1. the tissue's cells: one cone each into a 256 x 256 RGB565 picture, with table fog for the seams between them
        (include/sh4der_cells.h)
     2. the cells' rims, bodies and nuclei: soft blobs added up in three 256 x 256 ARGB1555 pictures and cut at a
        level by the write control register's alpha threshold (include/sh4der_blobs.h)
   and then the screen through a round eyepiece:
     opaque        the tissue's picture, the vessel and its wall, the white cells glowing through the wall (the X-ray
                   order of include/sh4der_xray.h: drawn after the wall with the depth compare LESS), the eyepiece's mask
     translucent   the three blob pictures, each only over the tiles that hold a blob; the alarm's light rings
                   (include/sh4der_ripple.h); the game's marks; the focus as two haze sheets in fog mode 2, read from
                   a fog table made for this frame's focus (include/sh4der_fogcurve.h); SH4DER-PVR's credit line
   The fog registers hold the cells' seam table while the hidden pictures render and the haze table while the screen
   does: each is loaded only while no render runs. The program waits for the PVR through sh4der_pvrx_wait_idle and
   ends every scene through sh4der_pvrx_scene_finish; between a blob picture's lists and its finish it waits for the
   render only, never for the TA.

   THE DISC. /cd/BITITLE.TEX (the title picture, 640 x 480 RGB565 with mirrored sides for the tape's sway, made by
   tools/bi_art.py from art/), /cd/BITITLE.ADP and /cd/BILOOP.ADP (the two songs), /cd/BISFX/ (bi_sfx.h). A missing
   file is a missing picture or sound, not a stop. The best five scores are in the file BIOINVADERS on the first
   memory card (include/sh4der_hiscore.h).

   With the disc menu's technical breakdowns on, the top left shows the frame's time and the PVR's render time in
   milliseconds. */

#include <kos.h>
#include "sh4der_reset.h"
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/stream.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>

#include "bi_view.h"
#include "bi_sfx.h"
#include "sh4der_guard.h"
#include "sh4der_fogcurve.h"
#include "sh4der_xray.h"
#include "sh4der_pvrx.h"
#include "sh4der_music.h"
#include "sh4der_suite.h"
#include "sh4der_vhs.h"
#include "sh4der_rumble.h"
#include "ph_credit.h"
#define SH4DER_FAULT_IMPL
#include "sh4der_fault.h"
#include "sh4der_assetopen.h"

#define BI_VERTEX_BUF   (768 * 1024)        /* bytes per vertex buffer (KallistiOS keeps two) */
#define BI_TITLE_PIC    "/cd/BITITLE.TEX"
#define BI_TITLE_BYTES  (640u * 480u * 2u)
#define BI_MOVE_SPEED   90.0f               /* the microscope, micrometres per second at full stick */
#define BI_HOLD_ALL_S   0.4f                /* A held this long calls every white cell */
#define BI_END_WAIT_S   2.0f                /* the end banner stays this long before A leaves it */
#define BI_SCORE_ROWS   5u
#define BI_TITLE_SONG   "/cd/BITITLE.ADP"
#define BI_LOOP_SONG    "/cd/BILOOP.ADP"
/* The PC folder the files are read from when they are not on a disc: the folder build.py --stage
   fills, reached through dcload from a dc-tool-ip started on D:. */
#define BI_PC_ROOT "/pc/Workspace-Claude/dc-homebrew/sh4der-pvr/build/bioinvaders/disc"
#define BI_TECH_BIT     1u                  /* the suite mail's spare word, bit 0: the technical breakdowns are on */

enum { T_CELLS, T_RIM, T_BODY, T_NUC, TARGETS };
enum { ST_TITLE, ST_MENU, ST_PLAY, ST_PAUSE, ST_END, ST_INITIALS, ST_HELP };
enum { MENU_DIFF, MENU_HELP, MENU_LEAVE };                  /* the difficulty screen's rows */
enum { PAUSE_RESUME, PAUSE_TITLE, PAUSE_LEAVE };            /* the pause menu's rows */

static pvr_ptr_t target[TARGETS], tex_blob, tex_ring;
static pvr_poly_hdr_t hdr_cone, hdr_add, hdr_clear, hdr_floor, hdr_op, hdr_ghost, hdr_rim, hdr_body, hdr_nuc, hdr_ring, hdr_tr, hdr_haze;
static sh4der_ca_gpu_t tape_g;             /* the title picture as a frame texture, played through the tape */
static sh4der_vhs_t tape;
static sh4der_vhs_frame_t tape_f;
static sh4der_vhs_hdr_t tape_hdr;
static int tape_on;
static float seam_tbl[SH4DER_CELLS_TABLE];
static bi_view_t view;
static bi_sim_t sim;
static sh4der_fault_crumbs_t crumbs;
static sh4der_hiscore_t scores;
static uint8_t icon[512];

static struct {
    int state;
    float x, y, focus;                      /* the microscope */
    float a_held, state_t, clock;           /* seconds A has been down; seconds in this state; the frame's clock */
    unsigned diff;
    unsigned menu_at, pause_at;             /* the difficulty screen's and the pause menu's picked rows */
    int help_seen, help_then_play;          /* HOW TO PLAY was shown; it starts a game when left */
    unsigned held, hit;                    /* the pad's buttons, and the ones that went down this frame */
    float sx, sy, rt;
    char entry[3];
    unsigned entry_at;
    int rank;                               /* the row the finished game's score takes, or -1 */
    float frame_ms, pvr_ms;
    int tech, have_credit;
    unsigned rtt_fail;
    float fever_told;                       /* the fever the last warning sounded at */
    int energy_told, deep;
} g;

static const char *const diff_name[BI_DIFFS] = { "EASY", "NORMAL", "HARD" };
static const char *const type_name[BI_TYPES] = { "CLUMPERS", "SWIMMERS", "BURNERS", "HIDERS", "SLIME" };

/* ---- sound ---------------------------------------------------------------------------------------------------------- */

#define BI_SFX_NAME_(id, name, source, vol, gap) [id] = name,
#define BI_SFX_VOL_(id, name, source, vol, gap) [id] = vol,
#define BI_SFX_GAP_(id, name, source, vol, gap) [id] = gap,
static const char *const sfx_name[BI_SFX_N] = { BI_SFX_LIST(BI_SFX_NAME_) };
static const uint8_t sfx_vol[BI_SFX_N] = { BI_SFX_LIST(BI_SFX_VOL_) };
static const uint16_t sfx_gap[BI_SFX_N] = { BI_SFX_LIST(BI_SFX_GAP_) };
static sfxhnd_t sfx[BI_SFX_N];
static uint64_t sfx_last[BI_SFX_N];
static int sound_on;
static sh4der_music_t music;
static int song_on = -1, song_want = -1;    /* 0 the title song, 1 the game's; -1 none */

/* path through the file loader: the disc's file, or the same file in the PC folder. A file that
   is in neither keeps its disc path, so the messages name it as before. */
static const char *bi_file(const char *path, char out[SH4DER_ASSET_PATH_MAX]) {
    if (sh4der_asset_path(path, out, SH4DER_ASSET_PATH_MAX) == 0)
        return out;
    return path;
}

static void audio_init(void) {
    char path[48];
    char found[SH4DER_ASSET_PATH_MAX];
    unsigned i;

    if (snd_init() < 0) { printf("bioinvaders: the sound driver did not start; no sound\n"); return; }
    sound_on = 1;
    for (i = 0; i < BI_SFX_N; i++) {
        snprintf(path, sizeof path, BI_SFX_DIR "%s.WAV", sfx_name[i]);
        sfx[i] = snd_sfx_load(bi_file(path, found));
        if (sfx[i] == SFXHND_INVALID) printf("bioinvaders: %s did not load; silent\n", path);
    }
}

/* an effect, unless it started less than its gap ago */
static void play(unsigned id) {
    const uint64_t now = timer_ms_gettime64();

    if (!sound_on || id >= BI_SFX_N || sfx[id] == SFXHND_INVALID) return;
    if (sfx_last[id] && now - sfx_last[id] < sfx_gap[id]) return;
    sfx_last[id] = now;
    snd_sfx_play(sfx[id], sfx_vol[id], 128);
}

/* the song for the screen: started plainly the first time, faded over to after that */
static void music_tick(void) {
    static const char *const song[2] = { BI_TITLE_SONG, BI_LOOP_SONG };
    static char found[SH4DER_ASSET_PATH_MAX];
    const char *paths[1];

    if (!sound_on || song_want < 0 || song_want == song_on) return;
    paths[0] = bi_file(song[song_want], found);   /* once per song change */
    if (!music.have_stream) {
        if (!sh4der_music_start_at(&music, paths, 1u, 0u, 0u, SH4DER_MUSIC_VOLUME, 600)) {
            printf("bioinvaders: %s\n", music.why);
            if (strstr(music.why, "no stream could be made")) sound_on = 0;     /* the driver was shut down with it */
        }
        song_on = song_want;                /* tried: not asked for again until another song is wanted */
        return;
    }
    if (sh4der_music_switch(&music, paths, 1u, 0u, 0u, SH4DER_MUSIC_FADE_OUT_MS, SH4DER_MUSIC_FADE_IN_MS)) song_on = song_want;
}

static void audio_fini(void) {
    unsigned waited = 0;

    if (!sound_on) return;
    if (music.have_stream) {
        if (sh4der_music_fade_out(&music, 300) || sh4der_music_switching(&music))
            while (!sh4der_music_silent(&music) && waited < 1000u) { thd_sleep(10); waited += 10u; }
        sh4der_music_release(&music);
    }
    snd_sfx_unload_all();
    snd_stream_shutdown();
    snd_shutdown();
    sound_on = 0;
}

/* ---- the memory card ------------------------------------------------------------------------------------------------ */

static const uint16_t icon_pal[16] = {
    0xf112, 0xf234, 0xff8a, 0xffbc, 0xfdf4, 0xf8c2, 0xf4d8, 0xffff, 0xf000, 0xf000, 0xf000, 0xf000, 0xf000, 0xf000, 0xf000, 0xf000,
};
static const sh4der_hiscore_file_t score_file = {
    "BIOINVADERS", "BIO INVADERS", "Bio Invaders high scores", "BIOINVADERS", { 'B', 'I', 'H', '1' }, icon_pal, icon,
};

/* the file list's icon: a pale tissue cell with a green germ in it, on the dark of the eyepiece */
static void icon_make(void) {
    unsigned x, y;

    for (y = 0; y < 32u; y++)
        for (x = 0; x < 32u; x++) {
            const float dx = (float)x - 15.5f, dy = (float)y - 15.5f, d2 = dx * dx + dy * dy;
            const float gx = dx - 3.0f, gy = dy + 2.0f, g2 = gx * gx + gy * gy;
            const unsigned c = g2 < 20.0f ? 4u : g2 < 36.0f ? 5u : d2 < 150.0f ? 3u : d2 < 196.0f ? 2u : d2 < 230.0f ? 1u : 0u;

            if (x & 1u) icon[y * 16u + x / 2u] |= (uint8_t)c;
            else icon[y * 16u + x / 2u] = (uint8_t)(c << 4);
        }
}

/* a loaded table whose rows' own bytes make no sense is another program's or damaged: start empty */
static void scores_load(void) {
    unsigned i;

    sh4der_hiscore_init(&scores, BI_SCORE_ROWS);
    sh4der_hiscore_load(&scores, &score_file);
    for (i = 0; i < scores.count; i++)
        if (scores.row[i].extra[0] >= BI_DIFFS || scores.row[i].extra[1] >= BI_TYPES || scores.row[i].extra[2] > 1u) {
            sh4der_hiscore_init(&scores, BI_SCORE_ROWS);
            break;
        }
}

/* the card's small screen: the fever in play, the entry while initials are picked, else the table or the name */
static void card_picture(unsigned port, uint8_t *pix, void *user) {
    char s[12];
    int x;

    (void)port;
    (void)user;
    if (g.state == ST_PLAY || g.state == ST_PAUSE || g.state == ST_END) {
        const int w = (int)(40.0f * sh4der_sat_(sim.fever));

        sh4der_hiscore_lcd_text_mid(pix, 2, sim.state == BI_WON ? "BEATEN" : sim.state == BI_LOST ? "LOST" : "FEVER", 1);
        for (x = 3; x < 45; x++) { sh4der_hiscore_lcd_dot(pix, x, 10); sh4der_hiscore_lcd_dot(pix, x, 17); }
        for (x = 4; x < 4 + w; x++) { int y; for (y = 11; y < 17; y++) sh4der_hiscore_lcd_dot(pix, x, y); }
        sh4der_hiscore_number(s, bi_score(&sim));
        sh4der_hiscore_lcd_text_mid(pix, 22, s, 1);
    } else if (g.state == ST_INITIALS) {
        sh4der_hiscore_lcd_text_mid(pix, 1, "NEW HIGH", 1);
        s[0] = g.entry[0]; s[1] = g.entry[1]; s[2] = g.entry[2]; s[3] = 0;
        sh4der_hiscore_lcd_text_mid(pix, 10, s, 2);
    } else if (scores.count) sh4der_hiscore_lcd_table(pix, &scores);
    else { sh4der_hiscore_lcd_text_mid(pix, 6, "BIO", 2); sh4der_hiscore_lcd_text_mid(pix, 20, "INVADERS", 1); }
}

/* ---- the PVR -------------------------------------------------------------------------------------------------------- */

static void bg(uint32_t rgb) {
    pvr_set_bg_color((float)((rgb >> 16) & 255u) * (1.0f / 255.0f), (float)((rgb >> 8) & 255u) * (1.0f / 255.0f), (float)(rgb & 255u) * (1.0f / 255.0f));
}

/* the title picture into a frame texture for the tape (640 x 480 RGB565, rows of 640); 0 when the file or the video
   memory is not there, and the title screens then draw a plain poster */
static int tape_load(void) {
    const file_t f = sh4der_asset_open(BI_TITLE_PIC, O_RDONLY);
    void *buf;
    int ok = 0;

    if (f < 0) { printf("bioinvaders: %s is not on the disc\n", BI_TITLE_PIC); return 0; }
    memset(&tape_g, 0, sizeof tape_g);
    buf = aligned_alloc(32, BI_TITLE_BYTES);
    if (!sh4der_ca_setup(&tape_g, 0, 1)) printf("bioinvaders: no video memory for the title picture (%u KB short)\n", tape_g.short_kb);
    else if (buf && fs_read(f, buf, BI_TITLE_BYTES) == (ssize_t)BI_TITLE_BYTES) { pvr_txr_load(buf, tape_g.tex[0], BI_TITLE_BYTES); ok = 1; }
    else { printf("bioinvaders: %s could not be loaded\n", BI_TITLE_PIC); sh4der_ca_shutdown(&tape_g); }
    free(buf);
    fs_close(f);
    if (ok) {
        sh4der_vhs_init(&tape, 640.0f, 480.0f);
        sh4der_vhs_headers(&tape_hdr);
    }
    return ok;
}

static void gfx_fini(void) {
    unsigned i;

    for (i = 0; i < TARGETS; i++) { if (target[i]) pvr_mem_free(target[i]); target[i] = NULL; }
    if (tape_on) sh4der_ca_shutdown(&tape_g);
    tape_on = 0;
    if (tex_blob) pvr_mem_free(tex_blob);
    if (tex_ring) pvr_mem_free(tex_ring);
    tex_blob = tex_ring = NULL;
    if (g.have_credit) ph_credit_free();
    g.have_credit = 0;
}

/* video memory and headers; 0 when the game cannot draw */
static int gfx_init(void) {
    static uint8_t blob[SH4DER_BLOBS_TEX * SH4DER_BLOBS_TEX];
    static uint16_t ring[SH4DER_RIPPLE_TEX * SH4DER_RIPPLE_TEX] __attribute__((aligned(32)));
    pvr_poly_cxt_t cxt;
    unsigned i;

    for (i = 0; i < TARGETS; i++) if (!(target[i] = pvr_mem_malloc(BI_TW * BI_TW * 2u))) return 0;
    if (!(tex_blob = pvr_mem_malloc(sizeof blob)) || !(tex_ring = pvr_mem_malloc(sizeof ring))) return 0;
    sh4der_blobs_texels(blob, SH4DER_BLOBS_TEX);
    pvr_txr_load_ex(blob, tex_blob, SH4DER_BLOBS_TEX, SH4DER_BLOBS_TEX, PVR_TXRLOAD_8BPP);     /* twiddled as it loads */
    sh4der_ripple_texels(ring, SH4DER_RIPPLE_TEX, SH4DER_RIPPLE_CIRCLES, SH4DER_RIPPLE_WAVE);
    pvr_txr_load(ring, tex_ring, sizeof ring);                                                /* twiddled as written */
    sh4der_blobs_palette(SH4DER_BLOBS_BANK, SH4DER_BLOBS_SMOOTH);                              /* the palette format: ARGB8888 */
    sh4der_cells_fog_table(seam_tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, BI_SEAM_D0, BI_SEAM_D1, 0u);

    sh4der_cells_hdr(&hdr_cone, 1);
    sh4der_blobs_hdr_add(&hdr_add, tex_blob, SH4DER_BLOBS_TEX, SH4DER_BLOBS_BANK);
    sh4der_pvrx_clear_hdr(&hdr_clear, PVR_LIST_OP_POLY);
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_NONTWIDDLED, BI_TW, BI_TW, target[T_CELLS], PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.env = PVR_TXRENV_MODULATE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    pvr_poly_compile(&hdr_floor, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    pvr_poly_compile(&hdr_op, &cxt);
    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);   /* a white cell under the wall: shown only where the wall covers it */
    cxt.gen.culling = PVR_CULLING_NONE;
    if (!sh4der_xray_cxt(&cxt, SH4DER_XRAY_HIDDEN)) return 0;
    pvr_poly_compile(&hdr_ghost, &cxt);
    sh4der_ripple_hdr(&hdr_ring, tex_ring, SH4DER_RIPPLE_TEX, PVR_FILTER_BILINEAR);
    sh4der_fogcurve_sheet_hdr(&hdr_haze, 0, PVR_DEPTHCMP_GEQUAL);
    sh4der_blobs_hdr_show(&hdr_rim, target[T_RIM], BI_TW, BI_TW, PVR_FILTER_BILINEAR, 1);
    sh4der_blobs_hdr_show(&hdr_body, target[T_BODY], BI_TW, BI_TW, PVR_FILTER_BILINEAR, 0);
    sh4der_blobs_hdr_show(&hdr_nuc, target[T_NUC], BI_TW, BI_TW, PVR_FILTER_BILINEAR, 1);
    pvr_poly_cxt_col(&cxt, PVR_LIST_TR_POLY);
    cxt.blend.src = PVR_BLEND_SRCALPHA;
    cxt.blend.dst = PVR_BLEND_INVSRCALPHA;
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_DISABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    pvr_poly_compile(&hdr_tr, &cxt);

    g.have_credit = ph_credit_init();
    tape_on = tape_load();                  /* last: the game's own textures come first for video memory */
    {
        const pvr_poly_hdr_t *const all[] = { &hdr_cone, &hdr_add, &hdr_clear, &hdr_floor, &hdr_op, &hdr_ghost, &hdr_rim, &hdr_body, &hdr_nuc,
                                              &hdr_ring, &hdr_tr, &hdr_haze };

        for (i = 0; i < sizeof all / sizeof all[0]; i++) if (!sh4der_poly_hdr_ok((const uint32_t *)all[i])) return 0;
    }
    return 1;
}

/* a set of the view's records under one header: each strip through the store queues, a strip whose first triangle has
   no area left out */
static void send_set(const pvr_poly_hdr_t *hdr, const bi_rec_t *rec, unsigned n) {
    static const uint16_t order[4] = { 0u, 1u, 2u, 3u };
    uint32_t sq;
    unsigned i = 0;

    if (!n) return;
    pvr_prim((void *)hdr, sizeof *hdr);
    sq = sh4der_sqsend_begin();
    while (i < n) {
        const unsigned len = bi_strip_len(rec, i, n);
        const bi_rec_t *q = rec + i;

        if (!len) break;
        if (sh4der_abs_((q[1].x - q[0].x) * (q[2].y - q[0].y) - (q[2].x - q[0].x) * (q[1].y - q[0].y)) >= SH4DER_GUARD_MIN_AREA2_PX)
            sq = sh4der_sqsend_model(sq, q, order, len);
        i += len;
    }
    sh4der_sqsend_end(sq);
}

/* a textured quad; offset: the vertex colour black and `argb` in the offset colour (a flat colour where the texture's
   alpha bit is set) */
static void quad_tex(const pvr_poly_hdr_t *hdr, float x0, float y0, float x1, float y1, float z, float u1, float v1, uint32_t argb, int offset) {
    pvr_vertex_t v[4];
    unsigned i;

    pvr_prim((void *)hdr, sizeof *hdr);
    for (i = 0; i < 4u; i++) {
        v[i].flags = i == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v[i].x = (i & 1u) ? x1 : x0;
        v[i].y = (i & 2u) ? y1 : y0;
        v[i].z = z;
        v[i].u = (i & 1u) ? u1 : 0.0f;
        v[i].v = (i & 2u) ? v1 : 0.0f;
        v[i].argb = offset ? 0xff000000u : argb;
        v[i].oargb = offset ? argb : 0u;
    }
    pvr_prim(v, sizeof v);
}

/* the tissue's picture */
static int cells_pass(void) {
    if (pvr_scene_begin_rtt(target[T_CELLS], BI_TW, BI_TW, BI_TW) < 0) { g.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    send_set(&hdr_cone, view.cone, view.ncone);
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    return 1;
}

/* one blob picture: its alpha cleared, the blobs added up, the threshold set for its render only. The register also
   sets how the picture is packed, so it changes only while no render runs and goes back before the next */
static int blob_pass(pvr_ptr_t t, const bi_rec_t *rec, unsigned n, unsigned threshold) {
    uint32_t saved;

    if (pvr_scene_begin_rtt(t, BI_TW, BI_TW, BI_TW) < 0) { g.rtt_fail++; return 0; }
    pvr_list_begin(PVR_LIST_OP_POLY);
    (void)sh4der_pvrx_clear(&hdr_clear, 0.0f, 0.0f, (float)BI_TW, (float)BI_TW, 0u);
    pvr_list_finish();
    if (n) {
        pvr_list_begin(PVR_LIST_TR_POLY);
        send_set(&hdr_add, rec, n);
        pvr_list_finish();
    }
    (void)sh4der_pvrx_wait_render_done_poll(SH4DER_PVRX_WAIT_US);    /* no render runs while the register changes */
    saved = sh4der_blobs_threshold_begin(threshold);
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    sh4der_blobs_threshold_end(saved);
    return 1;
}

/* ---- the screens over the field ------------------------------------------------------------------------------------- */

#define BI_C_KEY_A      0xffff5050u         /* the pad's own button colours */
#define BI_C_KEY_B      0xff5090ffu
#define BI_C_KEY_X      0xffffe050u
#define BI_C_KEY_Y      0xff50e070u
#define BI_C_KEY        0xffffffffu         /* the stick, the trigger, Start */
#define BI_C_SAYS       0xffd8dde4u
#define BI_C_DIM        0xff707880u
#define BI_C_PICK       0xff60f0a0u

typedef struct { const char *key; uint32_t c; const char *says; } bi_key_t;

/* buttons and what they do on one line, centred, each button in its colour */
static void key_line(const bi_out_t *o, float y, float px, const bi_key_t *k, unsigned n) {
    const float gap = 2.0f * 5.0f * px, sp = 5.0f * px;
    float w = 0.0f, x;
    unsigned i;

    for (i = 0; i < n; i++) w += bi_text_w(k[i].key, px) + sp + bi_text_w(k[i].says, px) + (i + 1u < n ? gap : 0.0f);
    x = 320.0f - 0.5f * w;
    bi_quad(o, x - 8.0f, y - 4.0f, x + w + 8.0f, y + 5.0f * px + 4.0f, BI_Z_HUD - 0.5f, 0xb0000000u);
    for (i = 0; i < n; i++) {
        x += bi_text(o, x, y, px, k[i].key, BI_Z_HUD, k[i].c) + sp;
        x += bi_text(o, x, y, px, k[i].says, BI_Z_HUD, BI_C_SAYS) + gap;
    }
}

/* a row of a menu, centred, white with a bar under it when picked */
static void menu_row(const bi_out_t *o, float y, float px, const char *s, int picked) {
    const float w = bi_text_w(s, px);

    bi_text_mid(o, 320.0f, y, px, s, BI_Z_HUD, picked ? 0xffffffffu : BI_C_DIM);
    if (picked) bi_quad(o, 320.0f - 0.5f * w, y + 6.0f * px, 320.0f + 0.5f * w, y + 6.0f * px + 4.0f, BI_Z_HUD, BI_C_PICK);
}

/* HOW TO PLAY: what the game is for first, then the first thing to do, then every button */
static void help_page(const bi_out_t *o, int blink) {
    static const char *const goal[] = {
        "GERMS GET IN THROUGH CRACKS.",
        "BEAT EVERY GERM BEFORE THE FEVER",
        "BAR ON THE LEFT FILLS UP.",
        "WHITE CELLS RIDE THE BLOOD UP TOP.",
        "PRESS X ON THE VESSEL WALL TO OPEN",
        "A GATE SO THEY CAN CLIMB OUT.",
    };
    static const bi_key_t keys[] = {
        { "STICK", BI_C_KEY, "MOVE THE MICROSCOPE" },
        { "A", BI_C_KEY_A, "CALL WHITE CELLS TO THE CROSS" },
        { "HOLD A", BI_C_KEY_A, "CALL EVERY WHITE CELL" },
        { "X", BI_C_KEY_X, "OPEN A GATE IN THE VESSEL WALL" },
        { "Y", BI_C_KEY_Y, "PLACE A BIG EATER AT THE CROSS" },
        { "HOLD B", BI_C_KEY_B, "PLUG THE CRACK AT THE CROSS" },
        { "R", BI_C_KEY, "LOOK DEEP: FINDS HIDING GERMS" },
        { "START", BI_C_KEY, "PAUSE" },
    };
    char s[48];
    unsigned i;

    bi_text_mid(o, 320.0f, 16.0f, 5.0f, "HOW TO PLAY", BI_Z_HUD, BI_C_PICK);
    for (i = 0; i < sizeof goal / sizeof goal[0]; i++) bi_text(o, 20.0f, 56.0f + 22.0f * (float)i, 3.0f, goal[i], BI_Z_HUD, 0xffffffffu);
    for (i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        bi_text(o, 20.0f, 196.0f + 22.0f * (float)i, 3.0f, keys[i].key, BI_Z_HUD, keys[i].c);
        bi_text(o, 130.0f, 196.0f + 22.0f * (float)i, 3.0f, keys[i].says, BI_Z_HUD, BI_C_SAYS);
    }
    bi_text(o, 20.0f, 378.0f, 3.0f, "EATEN GERMS FILL THE BARS ON THE RIGHT.", BI_Z_HUD, 0xffffffffu);
    snprintf(s, sizeof s, "A GATE COSTS %d  A PLUG %d  AN EATER %d.", BI_COST_GATE, BI_COST_PLUG, BI_COST_EATER);
    bi_text(o, 20.0f, 400.0f, 3.0f, s, BI_Z_HUD, 0xffffffffu);
    if (blink) bi_text_mid(o, 320.0f, 426.0f, 3.0f, g.help_then_play ? "PRESS A TO PLAY" : "PRESS A TO GO BACK", BI_Z_HUD, BI_C_PICK);
}

static void words(void) {
    static const bi_key_t play_keys[] = {
        { "A", BI_C_KEY_A, "ALARM" }, { "X", BI_C_KEY_X, "GATE" }, { "Y", BI_C_KEY_Y, "EATER" },
        { "B", BI_C_KEY_B, "HOLD PLUG" }, { "R", BI_C_KEY, "FOCUS" }, { "START", BI_C_KEY, "PAUSE" },
    };
    static const bi_key_t menu_keys[] = {
        { "A", BI_C_KEY_A, "CHOOSE" }, { "B", BI_C_KEY_B, "BACK" },
    };
    const bi_out_t tr = { view.tr, &view.ntr, BI_TR_MAX, &view.dropped };
    const int blink = ((int)(g.clock * 2.0f) & 1) == 0;
    char s[40], num[12];
    unsigned i;

    switch (g.state) {
    case ST_TITLE:
        if (!tape_on) bi_text_mid(&tr, 320.0f, 150.0f, 9.0f, "BIO INVADERS", BI_Z_HUD, BI_C_PICK);
        if (blink) bi_text_mid(&tr, 320.0f, 392.0f, 3.0f, "PRESS START", BI_Z_HUD, 0xffffffffu);
        break;
    case ST_MENU:
        bi_quad(&tr, 0.0f, 0.0f, 640.0f, 480.0f, BI_Z_HUD - 1.0f, 0xa0000000u);     /* the tape dimmed under the words */
        for (i = 0; i < BI_DIFFS; i++)
            bi_text_mid(&tr, 170.0f + 150.0f * (float)i, 96.0f, 4.0f, diff_name[i], BI_Z_HUD, i == g.diff ? (g.menu_at == MENU_DIFF ? 0xffffffffu : 0xffb0b8c0u) : BI_C_DIM);
        if (g.menu_at == MENU_DIFF) bi_quad(&tr, 170.0f + 150.0f * (float)g.diff - 60.0f, 124.0f, 170.0f + 150.0f * (float)g.diff + 60.0f, 128.0f, BI_Z_HUD, BI_C_PICK);
        if (scores.status == SH4DER_HISCORE_NO_CARD) bi_text_mid(&tr, 320.0f, 150.0f, 2.0f, "NO MEMORY CARD: SCORES ARE NOT KEPT", BI_Z_HUD, 0xffc0a060u);
        else if (scores.status == SH4DER_HISCORE_FULL) bi_text_mid(&tr, 320.0f, 150.0f, 2.0f, "MEMORY CARD FULL: SCORES ARE NOT KEPT", BI_Z_HUD, 0xffc0a060u);
        else if (scores.status == SH4DER_HISCORE_FAILED) bi_text_mid(&tr, 320.0f, 150.0f, 2.0f, "THE MEMORY CARD DID NOT SAVE", BI_Z_HUD, 0xffc0a060u);
        for (i = 0; i < scores.count; i++) {
            const sh4der_hiscore_row_t *r = &scores.row[i];

            sh4der_hiscore_number(num, r->score);
            snprintf(s, sizeof s, "%c%c%c %7s  %s", r->initials[0], r->initials[1], r->initials[2], num, diff_name[r->extra[0] % BI_DIFFS]);
            bi_text(&tr, 150.0f, 180.0f + 34.0f * (float)i, 3.0f, s, BI_Z_HUD, r->extra[2] ? 0xffffffffu : 0xffa0a8b0u);
        }
        menu_row(&tr, 352.0f, 3.0f, "HOW TO PLAY", g.menu_at == MENU_HELP);
        if (suite_present()) menu_row(&tr, 384.0f, 3.0f, "MAIN MENU", g.menu_at == MENU_LEAVE);
        key_line(&tr, 426.0f, 2.0f, menu_keys, sizeof menu_keys / sizeof menu_keys[0]);
        break;
    case ST_HELP:
        bi_quad(&tr, 0.0f, 0.0f, 640.0f, 480.0f, BI_Z_HUD - 1.0f, 0xc8000000u);
        help_page(&tr, blink);
        break;
    case ST_PLAY:
        if (g.state_t < 3.0f) bi_text_mid(&tr, 320.0f, 60.0f, 3.0f, type_name[sim.type], BI_Z_HUD, 0xff000000u | bi_germ_rgb(sim.type));
        key_line(&tr, 432.0f, 2.0f, play_keys, sizeof play_keys / sizeof play_keys[0]);
        break;
    case ST_PAUSE:
        bi_quad(&tr, 0.0f, 0.0f, 640.0f, 480.0f, BI_Z_HUD - 1.0f, 0x90000000u);
        bi_text_mid(&tr, 320.0f, 170.0f, 6.0f, "PAUSED", BI_Z_HUD, 0xffffffffu);
        menu_row(&tr, 250.0f, 3.0f, "RESUME", g.pause_at == PAUSE_RESUME);
        menu_row(&tr, 290.0f, 3.0f, "EXIT TO TITLE", g.pause_at == PAUSE_TITLE);
        if (suite_present()) menu_row(&tr, 330.0f, 3.0f, "EXIT TO MENU", g.pause_at == PAUSE_LEAVE);
        break;
    case ST_END:
        bi_quad(&tr, 0.0f, 170.0f, 640.0f, 310.0f, BI_Z_HUD - 0.5f, 0xa0000000u);
        bi_text_mid(&tr, 320.0f, 190.0f, 5.0f, sim.state == BI_WON ? "INFECTION BEATEN" : "THE FEVER WON", BI_Z_HUD, sim.state == BI_WON ? 0xff60f0a0u : 0xffff6040u);
        sh4der_hiscore_number(num, bi_score(&sim));
        bi_text_mid(&tr, 320.0f, 250.0f, 5.0f, num, BI_Z_HUD, 0xffffffffu);
        break;
    case ST_INITIALS:
        bi_quad(&tr, 0.0f, 150.0f, 640.0f, 330.0f, BI_Z_HUD - 0.5f, 0xb0000000u);
        bi_text_mid(&tr, 320.0f, 170.0f, 4.0f, "NEW HIGH SCORE", BI_Z_HUD, 0xff60f0a0u);
        for (i = 0; i < 3u; i++) {
            s[0] = g.entry[i]; s[1] = 0;
            bi_text(&tr, 260.0f + 50.0f * (float)i, 220.0f, 8.0f, s, BI_Z_HUD, 0xffffffffu);
            if (i == g.entry_at) bi_quad(&tr, 258.0f + 50.0f * (float)i, 266.0f, 294.0f + 50.0f * (float)i, 272.0f, BI_Z_HUD, 0xff60f0a0u);
        }
        break;
    default: break;
    }
    if (g.tech) {                           /* the frame's and the PVR's milliseconds, top left */
        snprintf(s, sizeof s, "F %u.%u  P %u.%u", (unsigned)g.frame_ms, (unsigned)(g.frame_ms * 10.0f) % 10u, (unsigned)g.pvr_ms, (unsigned)(g.pvr_ms * 10.0f) % 10u);
        bi_text(&tr, 12.0f, 12.0f, 2.0f, s, BI_Z_HUD + 1.0f, 0xffc0c8d0u);
    }
}

/* ---- the game's flow ------------------------------------------------------------------------------------------------ */

static void to_state(int st) {
    g.state = st;
    g.state_t = 0.0f;
    if (st == ST_TITLE || st == ST_MENU || st == ST_HELP) song_want = 0;
    if (st == ST_PLAY) song_want = 1;
    if (st != ST_PLAY && st != ST_END) sh4der_rumble_stop();   /* a buzz runs until it is told to stop */
}

static void new_game(void) {
    bi_init(&sim, (uint32_t)timer_us_gettime64() ^ 0x5bd1e995u, g.diff, BI_TYPE_ANY);
    g.x = sim.crack[0].x; g.y = 10.0f;
    g.focus = 0.0f;
    g.fever_told = 0.0f;
    g.energy_told = sim.energy;
    g.deep = 0;
    to_state(ST_PLAY);
}

static void pad_read(void) {
    static unsigned last;
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? (cont_state_t *)maple_dev_status(dev) : NULL;
    const unsigned held = st ? st->buttons : 0u;

    g.hit = held & ~last;
    g.held = held;
    last = held;
    g.sx = st ? (float)st->joyx * (1.0f / 127.0f) : 0.0f;
    g.sy = st ? -(float)st->joyy * (1.0f / 127.0f) : 0.0f;
    if (sh4der_abs_(g.sx) < 0.2f) g.sx = 0.0f;
    if (sh4der_abs_(g.sy) < 0.2f) g.sy = 0.0f;
    if (held & CONT_DPAD_LEFT) g.sx = -1.0f;
    if (held & CONT_DPAD_RIGHT) g.sx = 1.0f;
    if (held & CONT_DPAD_UP) g.sy = 1.0f;
    if (held & CONT_DPAD_DOWN) g.sy = -1.0f;
    g.sx = sh4der_clamp_(g.sx, -1.0f, 1.0f);
    g.sy = sh4der_clamp_(g.sy, -1.0f, 1.0f);
    g.rt = st ? (float)st->rtrig * (1.0f / 255.0f) : 0.0f;
}

/* the sounds of what the last steps did */
static void play_events(unsigned ev) {
    if (ev & BI_EV_ALARM) play(BI_SFX_ALARM);
    if (ev & BI_EV_GATE) play(BI_SFX_GATE);
    if (ev & BI_EV_EATER) play(BI_SFX_EATER);
    if (ev & BI_EV_PLUG) play(BI_SFX_PLUG);
    if (ev & BI_EV_EAT) play(BI_SFX_EAT);
    if (ev & BI_EV_DIVIDE) play(BI_SFX_DIVIDE);
    if (ev & BI_EV_DIED) play(BI_SFX_DIES);
    if (ev & BI_EV_LEAK) play(BI_SFX_FEVER);
    if (ev & BI_EV_REFUSED) play(BI_SFX_CANCEL);
    if (ev & (BI_EV_GATE | BI_EV_EATER | BI_EV_PLUG | BI_EV_DIED)) sh4der_rumble_buzz(0.4f, 6u);
    if (ev & BI_EV_LEAK) sh4der_rumble_buzz(1.0f, 12u);
    if (sim.fever >= g.fever_told + 0.25f) {
        g.fever_told = sh4der_floor_(sim.fever * 4.0f) * 0.25f;
        play(BI_SFX_FEVER);
        sh4der_rumble_buzz(1.0f, 12u);
    }
    if (sim.fever < g.fever_told - 0.25f) g.fever_told = sim.fever;
    {                                       /* enough energy for the next thing it could not buy before */
        static const int cost[3] = { BI_COST_GATE, BI_COST_PLUG, BI_COST_EATER };
        unsigned i;

        for (i = 0; i < 3u; i++) if (g.energy_told < cost[i] && sim.energy >= cost[i]) play(BI_SFX_ENERGY);
        g.energy_told = sim.energy;
    }
}

/* the rule steps the clock asks for, with this frame's buttons in the first */
static void play_steps(unsigned steps, float dt) {
    bi_input_t in;
    unsigned ev = 0, i;

    g.x += g.sx * BI_MOVE_SPEED * dt;
    g.y += g.sy * BI_MOVE_SPEED * dt;
    bi_view_clamp(&g.x, &g.y);
    g.focus += (g.rt - g.focus) * sh4der_sat_(8.0f * dt);
    if ((g.focus >= BI_LOOK_FOCUS) != g.deep) { g.deep = !g.deep; if (g.deep) play(BI_SFX_FOCUS); }
    g.a_held = (g.held & CONT_A) ? g.a_held + dt : 0.0f;

    memset(&in, 0, sizeof in);
    in.x = g.x; in.y = g.y; in.focus = g.focus;
    in.alarm = (g.hit & CONT_A) != 0u;
    in.gate = (g.hit & CONT_X) != 0u;
    in.eater = (g.hit & CONT_Y) != 0u;
    for (i = 0; i < steps && sim.state == BI_PLAY; i++) {
        in.alarm_all = g.a_held >= BI_HOLD_ALL_S && g.a_held < BI_HOLD_ALL_S + 0.6f;
        in.plug = (g.held & CONT_B) != 0u;
        bi_step(&sim, &in);
        ev |= sim.ev;
        in.alarm = in.gate = in.eater = 0u;
    }
    play_events(ev);
    if (sim.state != BI_PLAY) {
        play(sim.state == BI_WON ? BI_SFX_WIN : BI_SFX_LOSE);
        if (sim.state == BI_WON) sh4der_rumble_buzz(0.6f, 18u);
        else sh4der_rumble_buzz(1.0f, 24u);
        g.rank = sh4der_hiscore_rank(&scores, bi_score(&sim));
        to_state(ST_END);
    }
}

static void leave(void);

static void flow(unsigned steps, float dt) {
    const unsigned go = g.hit & (CONT_A | CONT_START);

    g.state_t += dt;
    switch (g.state) {
    case ST_TITLE:
        if (go) { play(BI_SFX_SELECT); g.menu_at = MENU_DIFF; to_state(ST_MENU); }
        break;
    case ST_MENU: {
        const unsigned last = suite_present() ? MENU_LEAVE : MENU_HELP;

        if ((g.hit & CONT_DPAD_DOWN) && g.menu_at < last) { g.menu_at++; play(BI_SFX_TICK); }
        if ((g.hit & CONT_DPAD_UP) && g.menu_at > MENU_DIFF) { g.menu_at--; play(BI_SFX_TICK); }
        if ((g.hit & CONT_DPAD_LEFT) && g.menu_at == MENU_DIFF && g.diff > 0u) { g.diff--; play(BI_SFX_TICK); }
        if ((g.hit & CONT_DPAD_RIGHT) && g.menu_at == MENU_DIFF && g.diff + 1u < BI_DIFFS) { g.diff++; play(BI_SFX_TICK); }
        if (g.hit & CONT_B) { play(BI_SFX_CANCEL); to_state(ST_TITLE); break; }
        if (!go) break;
        if (g.menu_at == MENU_LEAVE) leave();
        play(BI_SFX_SELECT);
        g.help_then_play = g.menu_at == MENU_DIFF;
        if (g.menu_at == MENU_HELP || !g.help_seen) { g.help_seen = 1; to_state(ST_HELP); }   /* shown once before the first game */
        else new_game();
        break;
    }
    case ST_HELP:
        if (g.hit & CONT_B) { play(BI_SFX_CANCEL); to_state(ST_MENU); }
        else if (go && g.state_t > 0.3f) { play(BI_SFX_SELECT); if (g.help_then_play) new_game(); else to_state(ST_MENU); }
        break;
    case ST_PLAY:
        if (g.hit & CONT_START) { play(BI_SFX_TICK); g.pause_at = PAUSE_RESUME; to_state(ST_PAUSE); break; }
        play_steps(steps, dt);
        break;
    case ST_PAUSE: {
        const unsigned last = suite_present() ? PAUSE_LEAVE : PAUSE_TITLE;

        if ((g.hit & CONT_DPAD_DOWN) && g.pause_at < last) { g.pause_at++; play(BI_SFX_TICK); }
        if ((g.hit & CONT_DPAD_UP) && g.pause_at > PAUSE_RESUME) { g.pause_at--; play(BI_SFX_TICK); }
        if ((g.hit & CONT_B) || (go && g.pause_at == PAUSE_RESUME)) { play(BI_SFX_TICK); g.state = ST_PLAY; }
        else if (go && g.pause_at == PAUSE_TITLE) { play(BI_SFX_CANCEL); to_state(ST_TITLE); }   /* the game is given up, unscored */
        else if (go) leave();
        break;
    }
    case ST_END:
        if (g.state_t < BI_END_WAIT_S || !go) break;
        play(BI_SFX_SELECT);
        if (g.rank >= 0) { memcpy(g.entry, "AAA", 3u); g.entry_at = 0; to_state(ST_INITIALS); }
        else to_state(ST_MENU);
        break;
    case ST_INITIALS: {
        char *c = &g.entry[g.entry_at];

        if (g.hit & CONT_DPAD_UP) { *c = *c == 'Z' ? ' ' : *c == ' ' ? 'A' : (char)(*c + 1); play(BI_SFX_TICK); }
        if (g.hit & CONT_DPAD_DOWN) { *c = *c == 'A' ? ' ' : *c == ' ' ? 'Z' : (char)(*c - 1); play(BI_SFX_TICK); }
        if ((g.hit & (CONT_DPAD_LEFT | CONT_B)) && g.entry_at > 0u) { g.entry_at--; play(BI_SFX_TICK); }
        if (g.hit & (CONT_DPAD_RIGHT | CONT_A)) {
            play(BI_SFX_SELECT);
            if (g.entry_at < 2u) { g.entry_at++; break; }
            {
                const uint8_t extra[SH4DER_HISCORE_EXTRA] = { sim.diff, sim.type, sim.state == BI_WON, 0u, 0u };

                sh4der_hiscore_insert(&scores, g.entry, bi_score(&sim), extra);
                sh4der_hiscore_save(&scores, &score_file);          /* a still screen: the card is written now */
            }
            to_state(ST_MENU);
        }
        break;
    }
    default: break;
    }
}

/* ---- the frame ------------------------------------------------------------------------------------------------------ */

static void frame(void) {
    static uint64_t last_us;
    static float owed;
    static uint32_t frames;
    const uint64_t now = timer_us_gettime64();
    const float dt = last_us ? sh4der_clamp_((float)(now - last_us) * 1.0e-6f, 0.0f, 0.1f) : BI_DT;
    const int field = g.state == ST_PLAY || g.state == ST_PAUSE || g.state == ST_END || g.state == ST_INITIALS;
    const float win0 = BI_SCR_CX - 0.5f * BI_WIN, win1 = BI_SCR_CX + 0.5f * BI_WIN;
    unsigned steps = 0;
    pvr_stats_t st;
    int drawn = 1;

    g.frame_ms = last_us ? (float)(now - last_us) * 1.0e-3f : 0.0f;
    last_us = now;
    g.clock += dt;
    owed += dt;
    while (owed >= BI_DT && steps < 3u) { owed -= BI_DT; steps++; }
    if (owed > BI_DT) owed = BI_DT;         /* a long stall slows the game instead of jumping it */

    sh4der_fault_beat(&crumbs);
    sh4der_fault_frame(&crumbs, frames++, g.held, (unsigned)g.state, sim.type);
    sh4der_fault_stage(&crumbs, "flow");
    pad_read();
    flow(steps, dt);
    sh4der_rumble_update();
    music_tick();
    sh4der_hiscore_screens(card_picture, NULL, g.clock);

    sh4der_fault_stage(&crumbs, "view");
    if (field) bi_view_build(&view, &sim, g.x, g.y, g.focus, g.clock);     /* while the last frame's render still runs */
    else view.nop = view.ntr = view.dropped = 0;    /* the other sets are drawn only over the field */
    if (!field && tape_on) (void)sh4der_vhs_frame(&tape, g.clock, &tape_f);   /* the tape's rows and wear, before the scene */
    words();

    sh4der_fault_stage(&crumbs, "wait");
    sh4der_pvrx_wait_idle();                /* the last frame's screen is drawn; the fog table and the background may change */
    if (pvr_get_stats(&st) >= 0 && st.rnd_last_time > 0u && st.rnd_last_time < 100000000u) g.pvr_ms = (float)st.rnd_last_time * 1.0e-6f;
    if (field) {
        vid_set_dithering(false);           /* the hidden pictures hold exact bits */
        sh4der_fogcurve_load(seam_tbl, SH4DER_CELLS_FAR, BI_C_SEAM);
        bg(BI_C_SEAM);
        sh4der_fault_stage(&crumbs, "cells");
        drawn = cells_pass();
        sh4der_fault_stage(&crumbs, "blobs");
        drawn = blob_pass(target[T_RIM], view.body, view.nbody, BI_THR_RIM) && drawn;
        drawn = blob_pass(target[T_BODY], view.body, view.nbody, BI_THR_BODY) && drawn;
        drawn = blob_pass(target[T_NUC], view.nuc, view.nnuc, BI_THR_NUC) && drawn;
        if (!drawn) sh4der_pvrx_wait_idle();   /* a refused pass skipped its waits: the ones before it may still render */
        sh4der_fogcurve_load(view.haze_tbl, BI_HAZE_FAR, BI_C_HAZE);   /* the screen's focus; no render runs */
        bg(0x000000u);
        vid_set_dithering(true);
    }

    sh4der_fault_stage(&crumbs, "screen");
    (void)sh4der_pvrx_wait_ready_poll(SH4DER_PVRX_WAIT_US);
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    if (field) {
        quad_tex(&hdr_floor, win0, 0.0f, win1, 480.0f, BI_Z_FLOOR, 1.0f, 1.0f, 0xffffffffu, 0);
        send_set(&hdr_op, view.op, view.nop);
        send_set(&hdr_ghost, view.ghost, view.nghost);     /* after the wall, before the mask that covers its edge */
        send_set(&hdr_op, view.eye, view.neye);
    } else if (tape_on) {
        (void)sh4der_vhs_draw_op(&tape_g, 0u, &tape, &tape_f);     /* the title picture's green ... */
    } else {
        quad_tex(&hdr_op, 0.0f, 0.0f, 640.0f, 480.0f, BI_Z_FLOOR, 0.0f, 0.0f, 0xff0c1018u, 0);
    }
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (!field && tape_on) (void)sh4der_vhs_draw_tr(&tape_g, 0u, &tape, &tape_f, &tape_hdr);   /* ... its red and blue, the wear */
    if (field && drawn) {
        send_set(&hdr_rim, view.show_rim, view.nshow_rim);
        send_set(&hdr_body, view.show_body, view.nshow_body);
        send_set(&hdr_nuc, view.show_nuc, view.nshow_nuc);
    }
    if (field) send_set(&hdr_ring, view.ring, view.nring);
    send_set(&hdr_tr, view.tr, view.ntr);
    if (field) send_set(&hdr_haze, view.haze, view.nhaze);
    if (g.have_credit) ph_credit_draw();
    pvr_list_finish();
    sh4der_fault_stage(&crumbs, "finish");
    sh4der_pvrx_scene_finish();
}

static void teardown(void) {
    sh4der_rumble_stop();
    sh4der_pvrx_wait_idle();
    gfx_fini();
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
}

/* MAIN MENU: back to the disc's menu, which started the game */
static void leave(void) {
    play(BI_SFX_SELECT);
    teardown();
    audio_fini();
    suite_exit(SUITE_KEYS);                 /* shuts the PVR down and starts /cd/MENU.BIN */
}

/* before every way back to the menu, the fault page's included: the menu starts with KallistiOS's own handlers */
static void unhook(void) {
    sh4der_pvrx_ta_errors_hook(0);
    sh4der_pvrx_wait_hook(0);
}

int main(int argc, char **argv) {
    pvr_init_params_t params;

    (void)argc;
    (void)argv;
#ifndef SH4DER_ASSET_DISC_ONLY
    sh4der_asset_pc_root(BI_PC_ROOT);   /* a file not on the disc: from the PC */
#endif
    suite_init();                           /* on a disc with a menu: the menu's binary into RAM, before anything else */
    sh4der_reset_install();
    suite_leave_hook(unhook);
    sh4der_rumble_init();
    memset(&params, 0, sizeof params);
    params.opb_sizes[PVR_LIST_OP_POLY] = PVR_BINSIZE_16;
    params.opb_sizes[PVR_LIST_TR_POLY] = PVR_BINSIZE_16;
    params.vertex_buf_size = BI_VERTEX_BUF;
    params.dma_enabled = 0;                 /* direct lists: the store-queue sender needs them */
    params.autosort_disabled = 0;
    params.opb_overflow_count = 2;
    if (pvr_init(&params) < 0) return 1;
    sh4der_pvrx_wait_hook(1);
    sh4der_pvrx_ta_errors_hook(1);

    memset(&g, 0, sizeof g);
    g.diff = BI_NORMAL;
    g.tech = suite_present() && (suite_mail.spare & BI_TECH_BIT) != 0u;
    if (!gfx_init()) {
        printf("bioinvaders: no video memory for the game's pictures\n");
        teardown();
        if (suite_present()) suite_exit(SUITE_OK);
        pvr_shutdown();
        return 1;
    }
    bi_init(&sim, 1u, BI_NORMAL, BI_CLUMP);
    icon_make();
    scores_load();
    to_state(ST_TITLE);
    frame();                                /* the title on screen while the sounds load */
    audio_init();
    /* after the sounds load, which take longer than the fault catcher's watchdog allows with no frame drawn */
    if (sh4der_fault_init(&crumbs) < 0) printf("bioinvaders: the fault catcher's hook was refused\n");
    for (;;) frame();
    return 0;
}
