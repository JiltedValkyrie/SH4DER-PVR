/* Convoy Dash: the song, the engine and the sound effects

   demo/convoydash/cv_audio.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   THE SONG. The game has one song, for the title screen and a run. It streams from the disc through the library's music player
   (include/sh4der_music.h), whose two threads read the disc and feed the sound chip, so nothing is called per frame
   to keep it playing, and it starts again from its beginning when it ends. It is a 44,100 Hz file made by
   tools/music_adpcm.py, at the disc's root as CV_SONG_FILE. Without the file the game has no music and is otherwise
   the same.

   The song starts on the title screen, rising from silence over CV_RISE_MS, and plays on through the run the game
   drives by itself and into a run. When the time runs out it fades to silence over CV_OVER_FADE_MS; the initials and
   the save are silent, and the title screen starts it again from its beginning.
   The first start is a plain start; a later one is sh4der_music_switch to the same file, which loads it again from
   its beginning and fades it in. A start the player refuses (the last fade still running) is asked for again on the
   next frames, for at most CV_RETRY_MS. If a plain start fails while making its stream, the music player has shut
   the sound driver down, so the effects stop too and nothing here calls the driver again.

   THE ENGINE is one looped effect (CVSFX/ENGINE.WAV, a whole number of cycles) on a voice of its own. It has
   CV_GEARS gears by the craft's speed; each gear plays the loop a quarter of an octave higher than the one below,
   and a change of gear starts the loop again at the new rate. It sounds during a run only.

   THE EFFECTS are 22,050 Hz mono 16-bit WAVs in the disc's CVSFX folder (demo/convoydash/sfx/, made by
   tools/sfxgen.py), loaded into sound memory at boot; a missing file leaves that effect silent. They share
   CV_FX_VOICES voices, taken in turn: a crash, a scrape (at most one per CV_SCRAPE_MS), a gate, an overtake, the
   start of a run, the time running out, and a tick for each change of an initial.

   LEAVING. cv_audio_fini fades the song out, ends the stream, unloads the effects and shuts the sound driver down. */

#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/stream.h>
#include <stdio.h>
#include <string.h>
#include "cv.h"
#include "sh4der_music.h"
#include "sh4der_assetopen.h"

#define CV_SONG_FILE    "/cd/CVDASH.ADP"    /* the run's song */
#define CV_SFX_DIR      "/cd/CVSFX/"
#define CV_RISE_MS      600                 /* the song rises from silence over this long */
#define CV_OVER_FADE_MS 1500                /* the time ran out: the song fades to silence over this long */
#define CV_RETRY_MS     3000u               /* a refused start is asked for again for at most this long */
#define CV_END_MS       300                 /* leaving the program: the song fades out over this long */
#define CV_END_WAIT_MS  1000u               /* and the wait for its silence is at most this long */
#define CV_FX_VOICES    4u
#define CV_GEARS        8u
#define CV_ENGINE_RATE  22050               /* the engine loop's own rate: gear 0 */
#define CV_ENGINE_VOL   105
#define CV_SCRAPE_MS    250u

enum { SFX_ENGINE, SFX_CRASH, SFX_SCRAPE, SFX_GATE, SFX_PASS, SFX_START, SFX_TIMEUP, SFX_TICK, SFX_N };
static const struct { const char *name; int level; } sfx_kind[SFX_N] = {
    { "ENGINE", CV_ENGINE_VOL }, { "CRASH", 235 }, { "SCRAPE", 150 }, { "GATE", 225 },
    { "PASS", 170 }, { "START", 215 }, { "TIMEUP", 225 }, { "TICK", 150 },
};
/* each gear's rate: the loop's own times 2^(gear / 4), a quarter of an octave per gear */
static const int gear_rate[CV_GEARS] = { 22050, 26222, 31183, 37083, 44100, 52444, 62366, 74166 };

static int ready;                           /* 1 once the sound driver runs */
static sfxhnd_t sfx[SFX_N];
static int engine_chn = -1, fx_chn[CV_FX_VOICES], fx_next;
static int gear_on = -1;                    /* the gear sounding, -1 for silence */
static uint64_t scrape_ms;
static sh4der_music_t music;
static int song_on;                         /* 1 while the song plays or its start has been asked for and taken */
static int song_tried;                      /* 1 while this run's start has been given up or has failed */
static uint64_t want_ms;                    /* when this run's start was first asked for */
static int why_told;

/* path through the file loader: the disc's file, or the same file in the PC folder. A file that
   is in neither keeps its disc path, so the messages name it as before. */
static const char *cv_file(const char *path, char out[SH4DER_ASSET_PATH_MAX]) {
    if (sh4der_asset_path(path, out, SH4DER_ASSET_PATH_MAX) == 0)
        return out;
    return path;
}

void cv_audio_init(void) {
    char path[40];
    char found[SH4DER_ASSET_PATH_MAX];
    unsigned i, loaded = 0u;

    for (i = 0; i < SFX_N; i++) sfx[i] = SFXHND_INVALID;
    for (i = 0; i < CV_FX_VOICES; i++) fx_chn[i] = -1;
    if (snd_init() < 0) { printf("convoydash: the sound driver did not start; no sound\n"); return; }
    ready = 1;
    engine_chn = snd_sfx_chn_alloc();       /* before the song takes its two */
    for (i = 0; i < CV_FX_VOICES; i++) fx_chn[i] = snd_sfx_chn_alloc();
    for (i = 0; i < SFX_N; i++) {
        snprintf(path, sizeof path, CV_SFX_DIR "%s.WAV", sfx_kind[i].name);
        sfx[i] = snd_sfx_load(cv_file(path, found));
        if (sfx[i] == SFXHND_INVALID) printf("convoydash: %s is missing or did not load; silent\n", path);
        else loaded++;
    }
    printf("convoydash: %u of %u sound effects loaded\n", loaded, (unsigned)SFX_N);
}

static void play(unsigned id) {
    int chn;

    if (!ready || id >= SFX_N || sfx[id] == SFXHND_INVALID) return;
    chn = fx_chn[fx_next];
    fx_next = (fx_next + 1) % (int)CV_FX_VOICES;
    if (chn >= 0) (void)snd_sfx_play_chn(chn, sfx[id], sfx_kind[id].level, 128);
}

static void engine(int gear) {
    sfx_play_data_t d;

    if (gear == gear_on || engine_chn < 0) return;
    gear_on = gear;
    if (gear < 0 || sfx[SFX_ENGINE] == SFXHND_INVALID) { snd_sfx_stop(engine_chn); return; }
    memset(&d, 0, sizeof d);
    d.chn = engine_chn;
    d.idx = sfx[SFX_ENGINE];
    d.vol = CV_ENGINE_VOL;
    d.pan = 128;
    d.loop = 1;
    d.freq = gear_rate[gear];
    (void)snd_sfx_play_ex(&d);
}

/* the song's path through the file loader, found once */
static const char *cv_song(void) {
    static char found[SH4DER_ASSET_PATH_MAX];
    static const char *path;

    if (path == NULL)
        path = cv_file(CV_SONG_FILE, found);
    return path;
}

/* the song on for a run, off for everything else */
static void music_want(int on, uint64_t now) {
    const char *paths[1] = { cv_song() };

    if (!on) {
        if (song_on) (void)sh4der_music_fade_out(&music, CV_OVER_FADE_MS);
        song_on = song_tried = 0;
        return;
    }
    if (song_on || song_tried) return;
    if (!want_ms || now - want_ms > 60000u) want_ms = now;
    if (!music.have_stream) {               /* the first run: a plain start, tried once per run */
        (void)sh4der_music_start_at(&music, paths, 1u, 0u, 0u, SH4DER_MUSIC_VOLUME, CV_RISE_MS);
        song_on = music.on;
        song_tried = !music.on;
        want_ms = 0u;
        if (!music.on && !why_told) { printf("convoydash: %s\n", music.why); why_told = 1; }
        if (!music.on && strstr(music.why, "no stream could be made")) {
            printf("convoydash: the sound driver was shut down; no sound from now on\n");
            ready = 0;
        }
        return;
    }
    if (sh4der_music_switch(&music, paths, 1u, 0u, 0u, 0, CV_RISE_MS)) { song_on = 1; want_ms = 0u; why_told = 0; }
    else if (now - want_ms > CV_RETRY_MS) { song_tried = 1; want_ms = 0u; }   /* this run stays without music */
}

void cv_audio_frame(const cv_game_t *g, unsigned ev, unsigned ui) {
    const uint64_t now = timer_ms_gettime64();
    int gear = -1;

    if (!ready) return;
    music_want(g->state == CV_ST_TITLE || g->state == CV_ST_DEMO || g->state == CV_ST_RUN, now);
    if (!ready) return;
    if (!music.on && !why_told && !sh4der_music_switching(&music)) { printf("convoydash: %s\n", music.why); why_told = 1; }

    if ((g->state == CV_ST_RUN && !g->paused) || g->state == CV_ST_OVER) {
        if (g->run.v > 1.0f) {
            gear = (int)(g->run.v * ((float)CV_GEARS / CV_SPEED_TOP));
            if (gear >= (int)CV_GEARS) gear = (int)CV_GEARS - 1;
        }
    }
    engine(gear);

    if (ui & CV_UI_START) play(SFX_START);
    if (ui & CV_UI_TICK) play(SFX_TICK);
    if (ev & CV_EV_CRASH) play(SFX_CRASH);
    else if ((ev & CV_EV_SCRAPE) && now - scrape_ms >= CV_SCRAPE_MS) { play(SFX_SCRAPE); scrape_ms = now; }
    if (ev & CV_EV_CHECKPOINT) play(SFX_GATE);
    else if (ev & CV_EV_PASS) play(SFX_PASS);
    if (ev & CV_EV_TIMEUP) play(SFX_TIMEUP);
}

void cv_audio_fini(void) {
    unsigned i, waited = 0u;

    if (sh4der_music_fade_out(&music, CV_END_MS) || sh4der_music_switching(&music))
        while (!sh4der_music_silent(&music) && waited < CV_END_WAIT_MS) { thd_sleep(10); waited += 10u; }
    sh4der_music_release(&music);           /* the stream ended; the sound driver stays for the lines below */
    song_on = 0;
    if (!ready) return;
    if (engine_chn >= 0) { snd_sfx_stop(engine_chn); snd_sfx_chn_free(engine_chn); engine_chn = -1; }
    for (i = 0; i < CV_FX_VOICES; i++)
        if (fx_chn[i] >= 0) { snd_sfx_stop(fx_chn[i]); snd_sfx_chn_free(fx_chn[i]); fx_chn[i] = -1; }
    snd_sfx_unload_all();
    snd_stream_shutdown();
    snd_shutdown();
    ready = 0;
}
