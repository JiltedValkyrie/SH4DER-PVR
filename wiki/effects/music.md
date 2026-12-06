---
title: "Menu music [music]: tracks streamed from the disc, looping"
tags: [effect, music, audio, suite, menu, stream]
updated: 2026-12-06
sources: [include/sh4der_music.h, test/music_test.c, tools/music_adpcm.py, include/sh4der_suite.h, demo/psm/suite/suite_menu.c, demo/psm/suite/build.py]
---
# Menu music [music]: tracks streamed from the disc, looping

**What you will learn:** how to play a few long music tracks from the disc in a loop, with the disc reads kept out of the sound code and out of the frame, step by step from your WAV files to the calls in your program.
**For:** a programmer who wants background music in a menu or a demo.

> **In plain words.** The suite disc's menu plays music while you pick a demo. It starts with one of the songs, chosen by a hash of the clock when the menu starts with no music handed back from a program, then plays the others in file order, then starts round again, so each song is heard once before any repeats. When you start a demo the music stops and the sound chip is shut down, so the demo starts with the chip clean. When you come back, the menu carries on from where the music was. If the music files are missing or the sound cannot start, the menu stays quiet and its credits page says why.

## What it looks like

Nothing on the picture but one line of text, on the menu's CREDITS page: what the music is doing (playing, and at what rate and volume; or why it is off). The sound is a looping song that goes on as long as the menu is open, with a short silence between songs where each one fades out and in.

## How it works

- **Tracks.** A track file is a 2048-byte header and then AICA 4-bit ADPCM, stereo, in the layout KallistiOS's streamer splits. The header holds a magic word, the rate in Hz, the data size and the channel count. The converter fades each track in and out and ends it in digital silence. A looped ADPCM clip must end in silence, or the decoder's last value carries over the wrap and clicks.
- **Order.** `sh4der_music_pick(seed, n)` gives the first track from an integer hash of the seed. After it the tracks play in file order and wrap. A start on track 2 of 3 plays 2, 3, 1, then 2, 3, 1 again. Each cycle holds each track exactly once.
- **Disc reads.** A reader thread reads a block at a time (at most `SH4DER_MUSIC_READ` bytes) into a ring of `SH4DER_MUSIC_RING` bytes in RAM. The stream's callback only copies from the ring. It never touches the disc, and neither does a frame. The first half of the ring is read inside `sh4der_music_start`, in the load tick. If the ring runs dry, the stream gets silence and the miss is counted in `music.underruns`.
- **Hand-over.** Starting a program calls `sh4der_music_stop` first: both threads are told to stop, the stream is destroyed and the sound driver shut down.
- **Carrying on.** The stream cannot survive a program switch, so a live program starts it again at the place where it was. Before the switch, the menu writes the track and the byte in it (a little before what was last heard) into a mail in the program's image. A live program calls `suite_music_keep()` after its own init, and it plays on from that place, rising from silence over `SUITE_MUSIC_RAMP_MS`. `suite_music_end()` stops it where a live view ends. The mail is in `include/sh4der_suite.h`.
- **Failure.** A missing file, a file that is not a track, tracks at different rates, no RAM, a stream that cannot start or a disc read that fails: each gives one line in `music.why`. The player stays silent and the line says why.

## How to add it

1. **Make the track files from your WAVs.** Run the converter on your WAV files, in the order you want them played:

   ```
   python tools/music_adpcm.py --out <folder> a.wav b.wav c.wav
   ```

   It writes `<folder>/MUSIC1.ADP`, `MUSIC2.ADP`, `MUSIC3.ADP`, in the order given. It needs ffmpeg and KallistiOS's `wav2adpcm`. If they are not on the PATH, give them with `--ffmpeg` and `--wav2adpcm`, or with the `FFMPEG` and `WAV2ADPCM` environment variables. `python tools/music_adpcm.py --self-test` checks the converter.
2. **Put them on the disc.** For the suite menu: `python demo/psm/suite/build.py ... --music <folder>`. Without `--music` the menu is silent and the disc is as it was.
3. **Include the header and declare the player.** The Dreamcast part needs `<kos.h>` first, and the track files are named `/cd/MUSIC1.ADP` and so on:

   ```c
   #include <kos.h>
   #include "sh4der_music.h"

   static sh4der_music_t music;
   static const char *const paths[3] = { "/cd/MUSIC1.ADP", "/cd/MUSIC2.ADP", "/cd/MUSIC3.ADP" };
   ```

4. **Start it from a load tick.** The call reads the disc, so do not make it from a frame:

   ```c
   sh4der_music_start(&music, paths, 3, sh4der_music_pick(seed, 3), SH4DER_MUSIC_VOLUME);
   ```

   `seed` is any number (the clock is a good one). The first track is `sh4der_music_pick(seed, 3)`. The call returns 1 when the music plays, and 0 when it does not. Either way, `music.why` says what is happening.
5. **Show the line.** Print `music.why`, or draw it where a person sees it when the music is off.
6. **Stop before anything else uses the sound chip.** `sh4der_music_stop(&music);`. It is safe to call when the music never started. The sound driver is shut down, so the chip starts clean for the next program.
7. **Optional: resume at a place.** `sh4der_music_where(&music, &track, &pos)` returns 1 with the track and the byte in it while the music plays. Give that to `sh4der_music_start_at(&music, paths, n, track, pos, SH4DER_MUSIC_VOLUME, ramp_ms);` to start again there, with the volume rising from 0 over `ramp_ms` (0 starts at once). The argument `first` is the track to start from, and `at` (the byte) must be a whole sector.
8. **Optional: carry it into a suite program.** A live program calls `suite_music_keep()` once after its own init, and `suite_music_end()` where its live view ends. A timed run or a result page calls neither, so it stays silent.

## Variants

- **One track.** Pass `n` as 1 and `first` as 0. The order is then the one track, looped.
- **A demo that keeps no music.** It does not call `suite_music_keep()`, and the menu's place passes on unchanged.
- **A different volume.** Pass any `volume` from 0 to 255 to `sh4der_music_start`. Define `SH4DER_MUSIC_VOLUME` before the include to change the default.
- **A different sample rate.** `--rate` in the converter (the default is 44100). Every track must share it.

## Settings

| Macro or option | Value | What it does |
|---|---|---|
| `SH4DER_MUSIC_VOLUME` | 180 | Volume, 0 to 255 (set before the include to change it) |
| `SH4DER_MUSIC_READ` | 16384 | The biggest disc read, bytes (a multiple of the sector) |
| `SH4DER_MUSIC_RING` | 131072 | The read-ahead ring in RAM, bytes (a power of two) |
| `SH4DER_MUSIC_BOUNCE` | 32768 | The biggest request the stream makes, bytes |
| `SH4DER_MUSIC_SECTOR` | 2048 | The track header's size and the sector size |
| `SH4DER_MUSIC_MAX` | 8 | Most tracks |
| `SH4DER_MUSIC_LAG` | 32768 | The bytes the sound's buffers hold ahead of what is heard (used for the resume place) |
| `SUITE_MUSIC_RAMP_MS` | 600 | A resumed song rises from silence over this many milliseconds |
| converter `--rate` | 44100 | Sample rate of the tracks |
| converter `--fade-in-ms` | 20 | Fade in at the start of a track |
| converter `--fade-out-ms` | 250 | Fade out at the end of a track, to exactly 0 |
| converter `--tail-ms` | 60 | Digital silence after the fade out |

A track's header must give stereo, a rate from 8000 to 48000 Hz, and a data size that is a whole number of sectors. The player refuses a file that does not.

## Pitfalls

- **Read the disc only in `sh4der_music_start`.** Never from the stream's callback or from a frame. The reader thread owns every read after the start.
- **Stop before a program starts.** Start the next program only after `sh4der_music_stop`. Do not use the sound chip for anything else while the music plays.
- **One rate for all tracks.** Tracks at different rates make the start fail, and `music.why` says so.
- **Tracks must end in silence.** The converter does this. A hand-made track that ends mid-sound clicks at the loop.
- **Silence between songs is the fade plus the tail.** The converter's `--fade-out-ms` and `--tail-ms` set it. They are there so the loop does not click; change them only after a listen.
- **Timed runs stay silent.** Do not call `suite_music_keep()` in a run that measures time, or in its result pages.
- **The player is Dreamcast code.** The track header, the order and the ring are plain C with no KallistiOS call. The stream, the threads and the sound driver exist only under `_arch_dreamcast`.
- **A slow drive can run the ring dry.** The ring is the read-ahead. If it runs dry, the stream gets silence and `music.underruns` counts it. Half-stale data is never played.

## Related

- [Test disc menu [suite]](suite.md): the menu this music plays in, and how a test returns to it.
- [Result pages [page]](page.md): the pages a test shows, which stay silent.
- [Names](names.md): the effect names and which kind of effect each one is.
- Credit: the suite disc's music is by Jilted Valkyrie.
