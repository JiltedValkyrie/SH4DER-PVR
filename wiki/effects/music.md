---
title: "Menu music [music]: tracks streamed from the disc, looping"
tags: [effect, music, audio, suite, menu, stream]
updated: 2026-12-06
sources: [include/sh4der_music.h, test/music_test.c, tools/music_adpcm.py, include/sh4der_suite.h, demo/psm/suite/suite_menu.c, demo/psm/suite/build.py]
---
# Menu music [music]: tracks streamed from the disc, looping

**What you will learn:** how to play a few long music tracks from the disc in a loop. The disc reads are kept out of the sound code and out of the frame. The steps go from your WAV files (uncompressed audio files) to the calls in your program.
**For:** a programmer who wants background music in a menu or a demo.

> **In plain words.** The test disc's menu (the menu of a disc that holds many tests; see [Test disc menu [suite]](suite.md)) plays music while you pick a demo. It starts with one of the songs. The song is chosen by a number worked out from the clock when the menu starts, if no program has handed a music position back. Then the menu plays the other songs in file order, and starts round again. So each song is heard once before any song repeats. When you start a demo, the music stops and the sound chip is shut down, so the demo starts with a clean chip. When you come back, the menu carries on from where the music was. If the music files are missing, or the sound cannot start, the menu stays quiet. Its credits page says why. The status of each part of this effect is kept on the [maturity page](../status/maturity.md).

## What it looks like

Nothing shows on the picture except one line of text, on the menu's CREDITS page. The line says what the music is doing: playing, and at what rate and volume, or why it is off. The sound is a looping song that goes on as long as the menu is open. Between songs there is a short silence, while each song fades out and the next one fades in.

## How it works

- **Tracks.** A track file is a 2048-byte header, followed by the sound itself. The sound is AICA 4-bit ADPCM, a compressed sound format that AICA, the Dreamcast's sound chip, plays directly. It is in stereo. It is laid out the way KallistiOS's streamer (the part of KallistiOS that feeds sound to the chip in pieces) expects. The header holds a magic word (a fixed number that marks the file as a track), the rate in Hz (samples per second), the data size and the number of channels. The converter fades each track in and out, and ends it in digital silence (true zeros). A looped clip must end in silence. If it does not, the decoder's last value carries over the wrap, and the loop clicks.
- **Order.** `sh4der_music_pick(seed, n)` gives the first track. It uses an integer hash of the seed (a scramble of its bits, not the C library's `rand`). After that, the tracks play in file order and wrap back to the first. A start on track 2 of 3 plays 2, 3, 1, then 2, 3, 1 again. Each cycle plays each track exactly once.
- **Disc reads.** A reader thread (a second line of work that runs alongside your program) reads the disc a block at a time. Each block is at most `SH4DER_MUSIC_READ` bytes. The blocks go into a ring of `SH4DER_MUSIC_RING` bytes in RAM. A ring is a fixed block of memory that fills and empties in turn, and wraps back to its start. The stream's callback (the function the sound system calls when it needs more sound) only copies from the ring. It never touches the disc, and neither does a frame. The first half of the ring is read inside `sh4der_music_start`, when the program loads. If the ring runs dry, the stream gets silence and the miss is counted in `music.underruns`.
- **Handing over to a program.** Starting a program first calls `sh4der_music_stop`. That tells both threads to stop, destroys the stream and shuts the sound driver down.
- **Carrying on.** The stream cannot survive a switch to another program. So a live program starts the stream again, at the place where the music was. Before the switch, the menu writes the track and the byte position in it (a little earlier than what was last heard) into a mail. The mail is a 32-byte block of memory that the menu writes into the program's image, and `include/sh4der_suite.h` describes it. A live program (one you play or watch) calls `suite_music_keep()` after its own setup. It then plays on from that place, and the volume rises from silence over `SUITE_MUSIC_RAMP_MS`. `suite_music_end()` stops the music where a live view ends.
- **Failure.** A missing file, a file that is not a track, tracks at different rates, no RAM, a stream that cannot start, or a disc read that fails: each one gives a single line in `music.why`. The player stays silent, and the line says why.

## How to add it

1. **Make the track files from your WAV files.** Run the converter on your WAV files, in the order you want them played:

   ```
   python tools/music_adpcm.py --out <folder> a.wav b.wav c.wav
   ```

   It writes `<folder>/MUSIC1.ADP`, `MUSIC2.ADP` and `MUSIC3.ADP`, in the order you gave. It needs ffmpeg (a tool that converts audio) and KallistiOS's `wav2adpcm` (a tool that makes the ADPCM format). If they are not on the PATH (the list of folders your shell searches), give them with `--ffmpeg` and `--wav2adpcm`. You can also set the `FFMPEG` and `WAV2ADPCM` environment variables. To check the converter, run `python tools/music_adpcm.py --self-test`.
2. **Put the tracks on the disc.** For the test disc's menu, run `python demo/psm/suite/build.py ... --music <folder>`. Without `--music`, the menu is silent and the disc is as it was.
3. **Include the header and declare the player.** On the Dreamcast, include `<kos.h>` first. The track files are at `/cd/MUSIC1.ADP` and so on, under the names the disc holds them:

   ```c
   #include <kos.h>
   #include "sh4der_music.h"

   static sh4der_music_t music;
   static const char *const paths[3] = { "/cd/MUSIC1.ADP", "/cd/MUSIC2.ADP", "/cd/MUSIC3.ADP" };
   ```

4. **Start it from the load step, not from a frame.** The call reads the disc, so never make it from a frame:

   ```c
   sh4der_music_start(&music, paths, 3, sh4der_music_pick(seed, 3), SH4DER_MUSIC_VOLUME);
   ```

   `seed` is any number. The clock is a good one. The first track is `sh4der_music_pick(seed, 3)`. The call returns 1 when the music plays, and 0 when it does not. Either way, `music.why` says what is happening.
5. **Show the line.** Print `music.why`, or draw it where a person can see it when the music is off.
6. **Stop before anything else uses the sound chip.** Call `sh4der_music_stop(&music);`. It is safe to call even when the music never started. The sound driver is shut down, so the chip starts clean for the next program.
7. **Optional: resume at a place.** `sh4der_music_where(&music, &track, &pos)` returns 1, with the track number and the byte position in it, while the music plays. Pass those to `sh4der_music_start_at(&music, paths, n, track, pos, SH4DER_MUSIC_VOLUME, ramp_ms);` to start again from that place. The volume rises from 0 over `ramp_ms` milliseconds. Pass 0 to start at full volume at once. In that call, `first` is the track to start from, and `at` is the byte position. `at` must be a whole sector.
8. **Optional: carry the music into a test disc program.** A live program calls `suite_music_keep()` once after its own setup, and `suite_music_end()` where its live view ends. A timed run or a result page calls neither, so it stays silent.

## Variants

- **One track.** Pass `n` as 1 and `first` as 0. The order is then that one track, looped.
- **A demo that keeps no music.** It does not call `suite_music_keep()`, so the menu's music mail (the saved track and byte position of the menu's music) passes on to the next program as it came.
- **A different volume.** Pass any `volume` from 0 to 255 to `sh4der_music_start`. To change the default, define `SH4DER_MUSIC_VOLUME` before the include.
- **A different sample rate.** Use `--rate` in the converter. The default is 44100. Every track must share the same rate.

## Settings

| Macro or option | Value | What it does |
|---|---|---|
| `SH4DER_MUSIC_VOLUME` | 180 | Volume, 0 to 255 (define it before the include to change it) |
| `SH4DER_MUSIC_READ` | 16384 | The biggest disc read, in bytes (a multiple of the sector size) |
| `SH4DER_MUSIC_RING` | 131072 | The read-ahead ring in RAM, in bytes (a power of two) |
| `SH4DER_MUSIC_BOUNCE` | 32768 | The biggest request the stream makes, in bytes |
| `SH4DER_MUSIC_SECTOR` | 2048 | The size of a track header, and the size of a disc sector |
| `SH4DER_MUSIC_MAX` | 8 | Most tracks |
| `SH4DER_MUSIC_LAG` | 32768 | The bytes the sound's buffers hold ahead of what is heard (used for the resume place) |
| `SUITE_MUSIC_RAMP_MS` | 600 | A resumed song rises from silence over this many milliseconds |
| converter `--rate` | 44100 | Sample rate of the tracks |
| converter `--fade-in-ms` | 20 | Fade in at the start of a track |
| converter `--fade-out-ms` | 250 | Fade out at the end of a track, to exactly 0 |
| converter `--tail-ms` | 60 | Digital silence after the fade out |

A track's header must give stereo, a rate from 8000 to 48000 Hz, and a data size that is a whole number of sectors. The player refuses a file that does not meet these.

## Pitfalls

- **Read the disc only from the load step (`sh4der_music_start`) and from the player's reader thread.** Never read from the stream's callback or from a frame. The reader thread does the reads during playback.
- **Stop before a program starts.** Start the next program only after `sh4der_music_stop`. Do not use the sound chip for anything else while the music plays.
- **Use one rate for all tracks.** Tracks at different rates make the start fail, and `music.why` says so.
- **Tracks must end in silence.** The converter does this for you. A track you make by hand that ends in the middle of a sound will click at the loop.
- **The gap between songs is the fade out plus the tail.** The fade is sound that falls to nothing. The silence is the `--tail-ms` part, plus the padding to a whole sector. The converter's `--fade-out-ms` and `--tail-ms` set these. They are there so the loop does not click. Change them only after you have listened to the result.
- **Timed runs stay silent.** A run that measures frame times, and its result pages, must not call `suite_music_keep()`.
- **The player is Dreamcast code.** The track header, the order and the ring are plain C, with no KallistiOS call. The stream, the threads and the sound driver exist only in the Dreamcast build (under `_arch_dreamcast`).
- **A slow drive can run the ring dry.** The ring holds the reads kept ahead of the sound. If it runs dry, the stream gets silence, and `music.underruns` counts each time it happens. If the ring holds fewer bytes than the stream asks for, the stream gets silence. It never gets a short block whose missing part would be old data.

## Related

- [Test disc menu [suite]](suite.md): the menu this music plays in, and how a test returns to it.
- [Result pages [page]](page.md): the pages a test shows. They stay silent.
- [Names](names.md): the effect names, and which kind of effect each one is.
- Credit: the test disc's music is by Jilted Valkyrie.
