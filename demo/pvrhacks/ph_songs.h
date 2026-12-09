/* SH4DER-PVR demo: the PVR hacks disc's songs: every song on the disc, its name in the Sound Test, its file on the disc
   and the file it is copied from

   demo/pvrhacks/ph_songs.h
   Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

   One row per song. The Sound Test lists the rows in this order. The first PHS_MENU_SET rows are the songs the menu
   plays in turn and loops (pvrhacks.c). build.py --stage reads this table too and copies each song's file (a path from
   the repository's top) onto the disc under its disc name, so adding a song is one row here. A disc name is an 8.3 name
   at the disc's root. The Paper Dancers opens its two songs under their own names (MUSIC3.ADP and TITLE.ADP,
   demo/thepaperdancers/pd_audio.c), so those two rows keep them. A name is in capitals: the menu's font has no others. */

#ifndef PH_SONGS_H
#define PH_SONGS_H

typedef struct {
    const char *name;                       /* in the Sound Test */
    const char *disc;                       /* the file on the disc, at its root */
    const char *from;                       /* the file it is copied from, from the repository's top */
} phs_song_t;

static const phs_song_t phs_song[] = {
    { "TROPICAL SN",                           "MUSIC1.ADP",   "demo/pvrhacks/music/MUSIC1.ADP" },
    { "NEW HORIZON",                           "MUSIC2.ADP",   "demo/pvrhacks/music/MUSIC2.ADP" },
    { "6212 FOR YOU",                          "FORYOU.ADP",   "demo/pvrhacks/music/MUSIC3.ADP" },
    { "PVR HACKS MAIN MENU",                   "MAINMENU.ADP", "demo/pvrhacks/music/MAINMENU.ADP" },
    { "THE PAPER DANCERS",                     "MUSIC3.ADP",   "demo/thepaperdancers/music/MUSIC3.ADP" },
    { "THE PAPER DANCERS TITLE",               "TITLE.ADP",    "demo/thepaperdancers/music/TITLE.ADP" },
    { "CONVOY DASH",                           "CVDASH.ADP",   "demo/convoydash/music/CVDASH.ADP" },
    { "BIO INVADERS LOOP",                     "BILOOP.ADP",   "demo/bioinvaders/music/BILOOP.ADP" },
    { "BIO INVADERS TITLE",                    "BITITLE.ADP",  "demo/bioinvaders/music/BITITLE.ADP" },
    { "SHOWCASE WAVE A",                       "WAVEA.ADP",    "demo/psm/suite/music/MUSIC1.ADP" },
    { "SHOWCASE WAVE B",                       "WAVEB.ADP",    "demo/psm/suite/music/MUSIC2.ADP" },
    { "SHOWCASE WAVE C - COME AROUND TONIGHT", "WAVEC.ADP",    "demo/psm/suite/music/MUSIC3.ADP" },
};
#define PHS_SONGS    (sizeof phs_song / sizeof phs_song[0])
#define PHS_MENU_SET 3u                     /* the first rows: the menu's songs, played in turn */
#define PHS_PATH_MAX 20u                    /* "/cd/" and a disc name, its final 0 included */

/* the song's path on the disc, "/cd/<disc name>", into out[PHS_PATH_MAX]; 0 when it does not fit */
static inline int phs_path(unsigned song, char *out) {
    const char *d;
    unsigned i;

    if (song >= PHS_SONGS) return 0;
    d = phs_song[song].disc;
    out[0] = '/'; out[1] = 'c'; out[2] = 'd'; out[3] = '/';
    for (i = 0; d[i]; i++) {
        if (4u + i + 1u >= PHS_PATH_MAX) return 0;
        out[4u + i] = d[i];
    }
    out[4u + i] = '\0';
    return 1;
}

#endif
