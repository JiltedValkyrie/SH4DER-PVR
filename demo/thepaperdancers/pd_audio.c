/* The Paper Dancers: the sound effects and the two songs

   demo/thepaperdancers/pd_audio.c
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.
   Needs: SH4ZAM

   THE SONGS. Two songs stream from the disc through the library's music player (include/sh4der_music.h), whose two
   threads read the disc and feed the sound chip, so nothing is called per frame to keep them playing. Both files are
   44,100 Hz tracks at the disc's root, under the names they keep on every disc that carries them (the game's own and
   the suite's):

     PD_SONG_TITLE   /cd/TITLE.ADP    the title card, the attract mode and the high-score table between runs
     PD_SONG_LEVEL   /cd/MUSIC3.ADP   a run, through every planet; a level change never restarts it

   pd_music_start starts the title song at boot, rising from silence over PD_TITLE_RISE_MS. pd_music_play asks for a
   song: sh4der_music_switch fades the one playing out over SH4DER_MUSIC_FADE_OUT_MS (the same second the title card
   takes to go down to black), loads the other in the player's reader thread and fades it in over
   SH4DER_MUSIC_FADE_IN_MS. A switch asked for while an earlier one still fades out or loads is refused; pd_music_tick
   tries it again on the next frames while sh4der_music_switching says the earlier one is running, for at most
   PD_SWITCH_WAIT_MS, then gives it up. When the music never started (the title song missing from the disc, say), a
   switch cannot run: pd_music_play then makes one plain start of the song asked for, and does not try again. If a
   plain start fails while making its stream, the music player has shut the sound driver down, so the effects stop too
   and nothing here calls the driver again. Why the music is off is printed once and given to the title card once
   (pd_music_off). Every call on the music player is in this file.

   The game plays its own songs: it never keeps the suite menu's music (suite_music_keep), so going back to the menu
   hands the menu's place in its own music back unchanged.

   THE EFFECTS. Every effect in pd.h's PD_SFX_LIST is a 22,050 Hz mono 16-bit WAV in the disc's SFX folder, under its
   8.3 name (/cd/SFX/SHOT1.WAV ...). pd_audio_init loads them all into sound memory with snd_sfx_load; a missing or
   unusable file leaves that effect silent. The sound chip has 64 voices (channels). This module takes 16 of them for
   itself with snd_sfx_chn_alloc before the song starts, so the song's stream gets two others, and plays each effect on
   one of its own with snd_sfx_play_chn. The 16 are split into four groups:

     group              voices   effects
     players' shots     4        one per player: a new shot cuts that player's last one short
     enemy shots        4        the enemies' fire
     hits and blasts    6        a shot striking, an enemy, a plane or the guardian going down, a roll, the alarm
     pickups and jingles 2       pickups, joining, level start and clear, game over, the warning, the menu

   A new effect takes a silent voice of its group if there is one. Otherwise it takes the voice playing the least
   important effect, the one nearest its end among equals, but only when that effect is no more important than itself;
   if not, the new one is dropped. The same effect started again within 50 ms is dropped, and no more than 4 effects
   start in one frame (the starts close together in time, within PD_SFX_FRAME_MS, count as one frame). The jingles and
   the guardian's sounds are the exception: they are rare, and a burst of shots must not swallow them.

   pd_sfx takes a pan of -1 (left) to 1 (right) and a volume of 0 to 1, which scales the effect's own level from the
   table below. Each plane's sounds are panned to its side of the V by the caller.

   STOPPING. pd_music_stop fades the song out over PD_MUSIC_END_MS (or, while a switch fades out, lets that fade run),
   waits for the silence (at most PD_MUSIC_END_WAIT_MS),
   then ends the stream and keeps the sound driver (sh4der_music_release), so effects can still play; pd_audio_fini
   stops the song the same way, unloads every effect, gives the 16 voices back and shuts the sound driver down. */

#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/stream.h>
#include <string.h>
#include "pd.h"
#include "sh4der_music.h"
#include "sh4der_beat.h"
#include "sh4der_assetopen.h"

#define PD_TITLE_FILE     "/cd/TITLE.ADP"   /* the title song, under the same name on the game's own disc and the suite's */
#define PD_SONG_FILE      "/cd/MUSIC3.ADP"  /* the level song, the same */
#define PD_TITLE_RISE_MS  600               /* the title song at boot rises from silence over this long */
#define PD_SWITCH_WAIT_MS 3000u             /* a refused switch is tried again for at most this long */
#define PD_MUSIC_END_MS   300               /* leaving the program: the song fades out over this long */
#define PD_MUSIC_END_WAIT_MS 1000u          /* and the wait for its silence is at most this long */
#define PD_SFX_DIR        "/cd/SFX/"

#define PD_SFX_VOICES     16u               /* voices this module holds */
#define PD_SFX_REPEAT_MS  50u               /* the same effect again within this long is dropped */
#define PD_SFX_PER_FRAME  4u                /* effects started per frame, at most */
#define PD_SFX_FRAME_MS   8u                /* starts this close together are one frame's (a frame is 16.7 ms or more) */
#define PD_SFX_TAIL_MS    20u               /* a voice counts as busy this long after its effect's last sample */

/* the voice groups, and where each starts among the 16 */
enum { G_SHOTS, G_ENEMY, G_BLAST, G_EVENTS, G_N };
static const uint8_t group_first[G_N] = { 0u, 4u, 8u, 14u };
static const uint8_t group_size[G_N]  = { 4u, 4u, 6u, 2u };

/* importance: a voice is taken from a less (or equally) important effect only; JINGLE and up ignore the frame's cap */
enum { P_LOW = 1, P_MID = 2, P_HIGH = 3, P_JINGLE = 4, P_BIG = 5 };

/* each effect's own level (0 .. 255, before pd_sfx's volume), its group and its importance, in PD_SFX_LIST's order */
typedef struct sfx_kind {
    uint8_t level, group, prio;
} sfx_kind_t;

static const sfx_kind_t sfx_kind[PD_SFX_N] = {
    [PD_SFX_SHOT1]   = { 120, G_SHOTS,  P_LOW },    /* four players firing all the time: kept under everything else */
    [PD_SFX_SHOT2]   = { 120, G_SHOTS,  P_LOW },
    [PD_SFX_SHOT3]   = { 120, G_SHOTS,  P_LOW },
    [PD_SFX_SHOT4]   = { 120, G_SHOTS,  P_LOW },
    [PD_SFX_ESHOT]   = { 130, G_ENEMY,  P_LOW },
    [PD_SFX_EHIT]    = { 150, G_BLAST,  P_LOW },
    [PD_SFX_EDOWN]   = { 200, G_BLAST,  P_MID },
    [PD_SFX_PHIT]    = { 215, G_BLAST,  P_HIGH },
    [PD_SFX_PDOWN]   = { 235, G_BLAST,  P_HIGH },
    [PD_SFX_ROLL]    = { 150, G_BLAST,  P_LOW },
    [PD_SFX_PICKUP]  = { 215, G_EVENTS, P_MID },
    [PD_SFX_JOIN]    = { 215, G_EVENTS, P_JINGLE },
    [PD_SFX_REJOIN]  = { 195, G_EVENTS, P_HIGH },
    [PD_SFX_GAPPEAR] = { 235, G_BLAST,  P_BIG },
    [PD_SFX_GDOWN]   = { 255, G_BLAST,  P_BIG },
    [PD_SFX_LSTART]  = { 225, G_EVENTS, P_JINGLE },
    [PD_SFX_LCLEAR]  = { 235, G_EVENTS, P_JINGLE },
    [PD_SFX_GOVER]   = { 235, G_EVENTS, P_JINGLE },
    [PD_SFX_LOWLIFE] = { 205, G_EVENTS, P_HIGH },
    [PD_SFX_MMOVE]   = { 150, G_EVENTS, P_LOW },
    [PD_SFX_MSELECT] = { 190, G_EVENTS, P_MID },
    [PD_SFX_MBACK]   = { 170, G_EVENTS, P_MID },
};

/* each effect's 8.3 name on the disc, from pd.h's list (build.py stages the files under the same names) */
#define PD_SFX_NAME_(id, name, source) [id] = name,
static const char *const sfx_name[PD_SFX_N] = { PD_SFX_LIST(PD_SFX_NAME_) };

typedef struct voice {
    int chn;                                /* the sound chip's channel, or -1 when none could be taken */
    int id;                                 /* the effect it plays (PD_SFX_*), or -1 */
    uint64_t end_ms;                        /* when it falls silent */
} voice_t;

static int ready;                           /* 1 once the sound driver runs */
static sfxhnd_t sfx[PD_SFX_N];
static uint32_t sfx_ms[PD_SFX_N];           /* each effect's length */
static uint64_t last_ms[PD_SFX_N];          /* when each effect last started */
static int started[PD_SFX_N];               /* 1 once it has started at all */
static voice_t voice[PD_SFX_VOICES];
static uint64_t burst_ms;                   /* when this frame's first start was */
static unsigned burst_n;                    /* starts in this frame */

static const char *const song_path[PD_SONGS] = { PD_TITLE_FILE, PD_SONG_FILE };

/* path through the file loader: the disc's file, or the same file in the PC folder. A file that
   is in neither keeps its disc path, so the messages name it as before. */
static const char *pd_file(const char *path, char out[SH4DER_ASSET_PATH_MAX]) {
    if (sh4der_asset_path(path, out, SH4DER_ASSET_PATH_MAX) == 0)
        return out;
    return path;
}

/* song i's path through the file loader, found once */
static const char *pd_song(int i) {
    static char found[PD_SONGS][SH4DER_ASSET_PATH_MAX];
    static const char *path[PD_SONGS];

    if (path[i] == NULL)
        path[i] = pd_file(song_path[i], found[i]);
    return path[i];
}

static sh4der_music_t music;
static int song_on = -1;                    /* the song playing, or being switched to; -1 for none */
static int song_want = -1;                  /* a song asked for whose switch has not begun yet; -1 for none */
static uint64_t want_ms;                    /* when it was asked for */
static int why_told;                        /* 1 once music.why has been printed for music that is off */

/* An effect's length in milliseconds from its WAV header (the "fmt " and "data" chunks), and 1 when it is a mono
   16-bit file snd_sfx_load takes as it is; 0 for anything else. */
static int wav_probe(const char *path, uint32_t *ms) {
    uint8_t h[8];
    uint32_t rate = 0u, chans = 0u, bits = 0u, data = 0u, at = 12u;
    const file_t f = sh4der_asset_open(path, O_RDONLY);
    int ok = 0;

    if (f < 0) return 0;
    if (fs_read(f, h, 4) == 4 && !memcmp(h, "RIFF", 4u) && fs_seek(f, 8, SEEK_SET) == 8 && fs_read(f, h, 4) == 4 &&
        !memcmp(h, "WAVE", 4u)) {
        for (;;) {
            uint32_t size;

            if (fs_seek(f, (off_t)at, SEEK_SET) != (off_t)at || fs_read(f, h, 8) != 8) break;
            size = (uint32_t)h[4] | (uint32_t)h[5] << 8 | (uint32_t)h[6] << 16 | (uint32_t)h[7] << 24;
            if (!memcmp(h, "fmt ", 4u)) {
                uint8_t fmt[16];

                if (size < 16u || fs_read(f, fmt, 16) != 16) break;
                chans = (uint32_t)fmt[2] | (uint32_t)fmt[3] << 8;
                rate = (uint32_t)fmt[4] | (uint32_t)fmt[5] << 8 | (uint32_t)fmt[6] << 16 | (uint32_t)fmt[7] << 24;
                bits = (uint32_t)fmt[14] | (uint32_t)fmt[15] << 8;
            } else if (!memcmp(h, "data", 4u)) {
                data = size;
                break;
            }
            at += 8u + size + (size & 1u);
        }
        if (chans == 1u && bits == 16u && rate >= 8000u && rate <= 48000u && data >= 2u && data / 2u <= 65534u) {
            *ms = (uint32_t)((uint64_t)data * 500u / rate);   /* data / 2 samples, x 1000 / rate */
            ok = 1;
        }
    }
    fs_close(f);
    return ok;
}

void pd_audio_init(void) {
    char path[32];
    char found[SH4DER_ASSET_PATH_MAX];
    unsigned i, loaded = 0u;

    for (i = 0; i < PD_SFX_N; i++) sfx[i] = SFXHND_INVALID;
    for (i = 0; i < PD_SFX_VOICES; i++) { voice[i].chn = -1; voice[i].id = -1; voice[i].end_ms = 0u; }
    if (snd_init() < 0) { printf("paperdancers: the sound driver did not start; no sound\n"); return; }
    ready = 1;
    for (i = 0; i < PD_SFX_VOICES; i++) voice[i].chn = snd_sfx_chn_alloc();   /* before the song takes its two */
    for (i = 0; i < PD_SFX_N; i++) {
        snprintf(path, sizeof path, PD_SFX_DIR "%s.WAV", sfx_name[i]);
        if (!wav_probe(path, &sfx_ms[i])) { printf("paperdancers: %s is missing or not 16-bit mono; silent\n", path); continue; }
        sfx[i] = snd_sfx_load(pd_file(path, found));
        if (sfx[i] == SFXHND_INVALID) printf("paperdancers: %s did not load; silent\n", path);
        else loaded++;
    }
    printf("paperdancers: %u of %u sound effects loaded\n", loaded, (unsigned)PD_SFX_N);
}

void pd_audio_fini(void) {
    unsigned i;

    pd_music_stop();
    if (!ready) return;
    for (i = 0; i < PD_SFX_VOICES; i++)
        if (voice[i].chn >= 0) { snd_sfx_stop(voice[i].chn); snd_sfx_chn_free(voice[i].chn); voice[i].chn = -1; }
    snd_sfx_unload_all();
    for (i = 0; i < PD_SFX_N; i++) sfx[i] = SFXHND_INVALID;
    snd_stream_shutdown();
    snd_shutdown();
    ready = 0;
}

/* the voice of `group` a new effect of importance `prio` may take at `now`, or -1 */
static int voice_pick(unsigned group, unsigned prio, uint64_t now) {
    const unsigned first = group_first[group], n = group_size[group];
    int best = -1;
    unsigned i, best_prio = 0u;
    uint64_t best_end = 0u;

    for (i = first; i < first + n; i++) {
        unsigned p;

        if (voice[i].chn < 0) continue;
        if (voice[i].id < 0 || voice[i].end_ms <= now) return (int)i;      /* silent */
        p = sfx_kind[voice[i].id].prio;
        if (best < 0 || p < best_prio || (p == best_prio && voice[i].end_ms < best_end)) {
            best = (int)i;
            best_prio = p;
            best_end = voice[i].end_ms;
        }
    }
    return best >= 0 && best_prio <= prio ? best : -1;
}

void pd_sfx(unsigned id, float pan, float volume) {
    const uint64_t now = timer_ms_gettime64();
    const sfx_kind_t *k;
    int v, vol, pn;

    if (!ready || id >= PD_SFX_N || sfx[id] == SFXHND_INVALID) return;
    k = &sfx_kind[id];
    vol = (int)((float)k->level * shz_fminf(shz_fmaxf(volume, 0.0f), 1.0f) + 0.5f);
    if (vol <= 0) return;
    if (started[id] && now - last_ms[id] < PD_SFX_REPEAT_MS) return;
    if (now - burst_ms >= PD_SFX_FRAME_MS) { burst_ms = now; burst_n = 0u; }
    if (burst_n >= PD_SFX_PER_FRAME && k->prio < P_JINGLE) return;

    if (k->group == G_SHOTS) {                  /* each player's own voice: the next shot cuts the last one short */
        v = (int)(group_first[G_SHOTS] + (id - PD_SFX_SHOT1));
        if (voice[v].chn < 0) return;
    } else {
        v = voice_pick(k->group, k->prio, now);
        if (v < 0) return;
    }
    pn = 128 + (int)(127.0f * shz_fminf(shz_fmaxf(pan, -1.0f), 1.0f));
    if (snd_sfx_play_chn(voice[v].chn, sfx[id], vol, pn) < 0) return;
    voice[v].id = (int)id;
    voice[v].end_ms = now + sfx_ms[id] + PD_SFX_TAIL_MS;
    last_ms[id] = now;
    started[id] = 1;
    burst_n++;
}

/* One plain start of a song (the music is not running). A start that fails while making its stream shuts the sound
   driver down (sh4der_music_start_at), so the effects go with it: sound is off from then on and nothing calls the
   driver again. Why the music is off is printed only when it has not been told already. */
static void music_start_plain(int song, int rise_ms) {
    const char *paths[1] = { pd_song(song) };

    (void)sh4der_music_start_at(&music, paths, 1u, 0u, 0u, SH4DER_MUSIC_VOLUME, rise_ms);
    song_on = song;                         /* tried: asking for it again gives no second try */
    if (music.on) {
        printf("paperdancers: %s\n", music.why);
        why_told = 0;
        return;
    }
    if (!why_told) printf("paperdancers: %s\n", music.why);
    why_told = 1;
    if (strstr(music.why, "no stream could be made")) {
        printf("paperdancers: the sound driver was shut down; no sound from now on\n");
        ready = 0;
    }
}

void pd_music_start(void) {
    if (!ready) return;
    music_start_plain(PD_SONG_TITLE, PD_TITLE_RISE_MS);
}

float pd_music_level_ms(void) {
    unsigned track;
    uint32_t pos;

    if (!ready || song_on != PD_SONG_LEVEL || sh4der_music_switching(&music) || !sh4der_music_heard(&music, &track, &pos))
        return -1.0f;
    return sh4der_beat_ms(pos, music.rate);
}

void pd_music_play(unsigned song) {
    if (!ready || song >= PD_SONGS) return;
    if ((int)song == song_on) { song_want = -1; return; }   /* it plays already, or its switch has begun */
    if ((int)song == song_want) return;
    song_want = (int)song;
    want_ms = timer_ms_gettime64();
    pd_music_tick();
}

void pd_music_tick(void) {
    const char *paths[1];

    if (!ready) return;
    if (!music.on && !why_told && !sh4der_music_switching(&music)) {   /* a switch whose files failed, told once */
        printf("paperdancers: %s\n", music.why);
        why_told = 1;
    }
    if (song_want < 0) return;
    paths[0] = pd_song(song_want);
    if (!music.have_stream) {               /* the music never started: one plain start, never tried again */
        const int song = song_want;

        song_want = -1;
        music_start_plain(song, SH4DER_MUSIC_FADE_IN_MS);
        return;
    }
    if (sh4der_music_switch(&music, paths, 1u, 0u, 0u, SH4DER_MUSIC_FADE_OUT_MS, SH4DER_MUSIC_FADE_IN_MS)) {
        song_on = song_want;
        song_want = -1;
        why_told = 0;                       /* a failure of this switch is told again */
        return;
    }
    if (!sh4der_music_switching(&music) || timer_ms_gettime64() - want_ms > PD_SWITCH_WAIT_MS) {
        printf("paperdancers: the switch to %s did not begin; the music stays as it is\n", paths[0]);
        song_want = -1;
    }
}

const char *pd_music_off(void) {
    if (!ready) return music.why[0] ? music.why : "sound off: the sound driver did not start";
    if (music.on || sh4der_music_switching(&music)) return NULL;
    return music.why[0] ? music.why : NULL;
}

void pd_music_stop(void) {
    unsigned waited = 0u;

    song_want = -1;
    /* a fade of its own, or, while a switch fades out, that switch's fade: either way the stream ends in silence */
    if (sh4der_music_fade_out(&music, PD_MUSIC_END_MS) || sh4der_music_switching(&music))
        while (!sh4der_music_silent(&music) && waited < PD_MUSIC_END_WAIT_MS) { thd_sleep(10); waited += 10u; }
    sh4der_music_release(&music);           /* the stream ended; the sound driver and the loaded effects stay */
    song_on = -1;
}
