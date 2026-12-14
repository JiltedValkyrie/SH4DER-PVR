---
title: "Menu music [music]: tracks streamed from the disc, looping"
tags: [effect, music, audio, suite, menu, stream, beat]
updated: 2026-12-08
sources: [include/sh4der_music.h, test/music_test.c, include/sh4der_beat.h, test/beat_test.c, tools/music_adpcm.py, include/sh4der_suite.h, demo/psm/suite/suite_menu.c, demo/psm/suite/build.py]
---
# Menu music [music]: tracks streamed from the disc, looping

**What you will learn:** how to play a few long music tracks from the disc in a loop, change to other tracks with a fade, play sound effects beside the music, and make an effect step and pulse with the beat. The disc reads are kept out of the sound code and out of the frame. The steps go from your WAV files (uncompressed audio files) to the calls in your program.
**For:** a programmer who wants background music in a menu, a demo or a game.

> **In plain words.** The test disc's menu (the menu of a disc that holds many tests; see [Test disc menu [suite]](suite.md)) plays music while you pick a demo. It starts with one of the songs. The song is chosen by a number worked out from the clock when the menu starts, if no program has handed a music position back. Then the menu plays the other songs in file order, and starts round again. So each song is heard once before any song repeats. When you start a demo, the music stops and the sound chip is shut down, so the demo starts with a clean chip. When you come back, the menu carries on from where the music was. If the music files are missing, or the sound cannot start, the menu stays quiet. Its credits page says why. The status of each part of this effect is kept on the [maturity page](../features.md).

## What it looks like

Nothing shows on the picture except one line of text, on the menu's CREDITS page. The line says what the music is doing: playing, and at what rate and volume, or why it is off. The sound is a looping song that goes on as long as the menu is open. Between songs there is a short silence, while each song fades out and the next one fades in.

## How it works

- **Tracks.** A track file is a 2048-byte header, followed by the sound itself. The sound is AICA 4-bit ADPCM, a compressed sound format that AICA, the Dreamcast's sound chip, plays directly. It is in stereo. It is laid out the way KallistiOS's streamer (the part of KallistiOS that feeds sound to the chip in pieces) expects. The header holds a magic word (a fixed number that marks the file as a track), the rate in Hz (samples per second), the data size and the number of channels. The converter fades each track in and out, and ends it in digital silence (true zeros). A looped clip must end in silence. If it does not, the decoder's last value carries over the wrap, and the loop clicks.
- **Order.** `sh4der_music_pick(seed, n)` gives the first track. It uses an integer hash of the seed (a scramble of its bits, not the C library's `rand`). After that, the tracks play in file order and wrap back to the first. A start on track 2 of 3 plays 2, 3, 1, then 2, 3, 1 again. Each cycle plays each track exactly once.
- **Disc reads.** A reader thread (a second line of work that runs alongside your program) reads the disc a block at a time. Each block is at most `SH4DER_MUSIC_READ` bytes. The blocks go into a ring of `SH4DER_MUSIC_RING` bytes in RAM. A ring is a fixed block of memory that fills and empties in turn, and wraps back to its start. The stream's callback (the function the sound system calls when it needs more sound) only copies from the ring. It never touches the disc, and neither does a frame. The first half of the ring is read inside `sh4der_music_start`, when the program loads. If the ring runs dry, the stream gets silence and the miss is counted in `music.underruns`.
- **Changing songs.** `sh4der_music_switch` changes to another set of tracks while the music plays. The music falls to silence over the fade out, the stream stops, the reader thread opens the new files and reads ahead, and the stream starts again with the volume rising over the fade in. Your frame only makes the call; the disc reads stay in the reader thread. The sound driver and the stream's two channels stay, so sound effects carry on through the switch. The fades follow an S-shaped curve (smoothstep), so they start and end gently.
- **Why a restarted stream does not pop.** KallistiOS starts a stream's channels at full volume, and the command that turns them down arrives just after. So the player starts the new stream on one sector of the track's own silence, taken from the track's end. Whatever plays at full volume in that moment is silence.
- **What is being heard.** The stream takes the track from the ring in large pieces: `SH4DER_MUSIC_GIVE` bytes at a time, about three quarters of a second at 44,100 Hz. So the ring alone cannot say what is playing. The stream's callback keeps its own copy of the track order, moved on by exactly the bytes it hands to the stream, and notes the time of each hand-over. Just after a hand-over the sound chip holds `SH4DER_MUSIC_CHIP` bytes it has not played yet. From then on it plays `rate` bytes a second (a track file has one byte per stereo sample). `sh4der_music_heard` puts those together into the byte being heard now. It is behind the sound by at most the time the player's poller thread sleeps between checks of the stream.
- **Handing over to a program.** Starting a program first calls `sh4der_music_stop`. That tells both threads to stop, destroys the stream and shuts the sound driver down. A program that ends its music but keeps its sound effects calls `sh4der_music_release` instead: the stream and its two channels are freed, and the driver and the loaded effects stay.
- **Carrying on.** The stream cannot survive a switch to another program. So a live program starts the stream again, at the place where the music was. Before the switch, the menu writes the track and the byte position in it (the place being heard, rounded down to a whole sector) into a mail. The mail is a 32-byte block of memory that the menu writes into the program's image, and `include/sh4der_suite.h` describes it. A live program (one you play or watch) calls `suite_music_keep()` after its own setup. It then plays on from that place, and the volume rises from silence over `SUITE_MUSIC_RAMP_MS`. `suite_music_end()` stops the music where a live view ends.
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
6. **Stop before another program starts.** Call `sh4der_music_stop(&music);`. It is safe to call even when the music never started. The sound driver is shut down, so the chip starts clean for the next program. If your own program goes on using sound effects, call `sh4der_music_release(&music);` instead, and call `snd_shutdown()` yourself when you are done with sound.
7. **Optional: resume at a place.** `sh4der_music_where(&music, &track, &pos)` returns 1, with the track number and the byte position in it, while the music plays. The position is the place being heard, rounded down to a whole sector. Pass those to `sh4der_music_start_at(&music, paths, n, track, pos, SH4DER_MUSIC_VOLUME, ramp_ms);` to start again from that place. The volume rises from 0 over `ramp_ms` milliseconds. Pass 0 to start at full volume at once. In that call, `first` is the track to start from, and `at` is the byte position. `at` must be a whole sector.
8. **Optional: change to other tracks.** From a frame, call:

   ```c
   static const char *const level[1] = { "/cd/LEVEL.ADP" };
   sh4der_music_switch(&music, level, 1, 0, 0, SH4DER_MUSIC_FADE_OUT_MS, SH4DER_MUSIC_FADE_IN_MS);
   ```

   The arguments after the paths are the number of tracks, the track to start on, the byte position in it, and the two fades in milliseconds. The paths are copied, so they need not outlive the call. Each path must be shorter than `SH4DER_MUSIC_PATH` bytes. The call returns 1 when the switch begins. It returns 0 when the music never started, when an earlier switch is still fading out or loading, or when the arguments cannot be used; try again on a later frame if it was the earlier switch. `sh4der_music_switching(&music)` is 1 until the new tracks play.
9. **Optional: come back to where the first songs were.** Before the switch, keep the place with `sh4der_music_where(&music, &track, &pos)`. To come back, switch to the first set with that `track` and `pos`. The songs carry on from there, with the same fades.
10. **Optional: fade out before handing over to another program.** `sh4der_music_fade_out(&music, SH4DER_MUSIC_FADE_OUT_MS)` fades the music to silence and stops the stream. Wait until `sh4der_music_silent(&music)` is 1, then call `sh4der_music_stop`. A stop before that cuts the fade short.
11. **Optional: carry the music into a test disc program.** A live program calls `suite_music_keep()` once after its own setup, and `suite_music_end()` where its live view ends. A timed run or a result page calls neither, so it stays silent.
12. **Optional: make an effect follow the beat.** Include `sh4der_beat.h`. Set the song's beat once, from its tempo in beats per minute, the time of its first beat in milliseconds and the beats in a bar (the table below has the disc's songs). Then, once per frame, take the place being heard and work out the beat from it:

    ```c
    #include "sh4der_beat.h"

    static sh4der_beat_t beat;
    sh4der_beat_init(&beat, 114.91f, 218.5f, 4u);           /* once: The Paper Dancers */

    unsigned track;
    uint32_t pos;
    sh4der_beat_at_t at;
    if (sh4der_music_heard(&music, &track, &pos)) {          /* every frame */
        sh4der_beat_at(&beat, sh4der_beat_ms(pos, music.rate), &at);
        float glow = sh4der_beat_pulse(at.phase, 0.5f);      /* 1 on each beat, 0 half a beat later */
        float rows = sh4der_beat_step(&at, 0.25f);           /* up by 1 per beat, moving over the first quarter */
        float bar  = at.in_bar == 0u ? glow : 0.0f;          /* the first beat of each bar only */
    }
    ```

    `at.beat` counts beats from the first beat of the track (negative before it), and `at.phase` is 0 on a beat and rises toward 1 at the next. `at.bar` and `at.in_bar` give the bar and the beat in it. Multiply the step by a cell's size to move a grid one cell per beat. Nothing is kept from one frame to the next, so a resume, the loop back to the track's start and a dropped frame all land on the right beat. When `sh4der_music_heard` gives 0 (no music, a switch loading, the moment after a switch), hold the effect still or let it rest.

    | Song | Track file | Tempo (beats per minute) | First beat (ms) | Beats in a bar |
    |---|---|---|---|---|
    | The Paper Dancers (level song) | `MUSIC3.ADP` | 114.91 | 218.5 | 4 |
    | Tropical SN | `MUSIC1.ADP` | 102.00 | 494 | 4 |

    The times are from the start of the track's data. The converter adds nothing at the start of a track, so a time in the WAV file is the same time in the track. The title song of The Paper Dancers and New Horizon have no tempo steady enough for a beat grid.

## Variants

- **One track.** Pass `n` as 1 and `first` as 0. The order is then that one track, looped.
- **A demo that keeps no music.** It does not call `suite_music_keep()`, so the menu's music mail (the saved track and byte position of the menu's music) passes on to the next program as it came.
- **A different volume.** Pass any `volume` from 0 to 255 to `sh4der_music_start`. To change the default, define `SH4DER_MUSIC_VOLUME` before the include.
- **A different sample rate.** Use `--rate` in the converter. The default is 44100. Every track in one set must share the same rate. The converter resamples a WAV file at another rate (48,000 Hz, for example) to the rate you give.
- **Sound effects beside the music.** Load effects with KallistiOS's `snd_sfx_load` and play them with `snd_sfx_play`. The stream takes its two channels in a way that `snd_sfx_play` and `snd_sfx_stop_all` skip, so effects never land on the music's channels. If you load effects before the music starts, call `snd_init()` first.

## Settings

| Macro or option | Value | What it does |
|---|---|---|
| `SH4DER_MUSIC_VOLUME` | 180 | Volume, 0 to 255 (define it before the include to change it) |
| `SH4DER_MUSIC_READ` | 16384 | The biggest disc read, in bytes (a multiple of the sector size) |
| `SH4DER_MUSIC_RING` | 131072 | The read-ahead ring in RAM, in bytes (a power of two) |
| `SH4DER_MUSIC_BOUNCE` | 32768 | The biggest request the stream makes, in bytes |
| `SH4DER_MUSIC_SECTOR` | 2048 | The size of a track header, and the size of a disc sector |
| `SH4DER_MUSIC_MAX` | 8 | Most tracks |
| `SH4DER_MUSIC_GIVE` | 32704 | The bytes of track the stream asks for at a time: half of KallistiOS's ADPCM stream buffer, both channels |
| `SH4DER_MUSIC_CHIP` | 65408 | The bytes of track the sound chip holds and has not played, just after the stream takes more |
| `SH4DER_MUSIC_FADE_OUT_MS` | 1000 | A switch: the old tracks fall to silence over this many milliseconds |
| `SH4DER_MUSIC_FADE_IN_MS` | 600 | A switch: the new tracks rise from silence over this many milliseconds |
| `SH4DER_MUSIC_PATH` | 128 | The longest track path a switch keeps, in bytes, its final 0 included. Long enough for a file read from the PC through dcload (`/pc/...`) |
| `SUITE_MUSIC_RAMP_MS` | 600 | A resumed song rises from silence over this many milliseconds |
| converter `--rate` | 44100 | Sample rate of the tracks |
| converter `--fade-in-ms` | 20 | Fade in at the start of a track |
| converter `--fade-out-ms` | 250 | Fade out at the end of a track, to exactly 0 |
| converter `--tail-ms` | 60 | Digital silence after the fade out |

A track's header must give stereo, a rate from 8000 to 48000 Hz, and a data size that is a whole number of sectors. The player refuses a file that does not meet these.

## Pitfalls

- **Read the disc only from the load step (`sh4der_music_start`) and from the player's reader thread.** Never read from the stream's callback or from a frame. The reader thread does the reads during playback.
- **Stop before a program starts.** Start the next program only after `sh4der_music_stop`.
- **Leave the driver and the stream's channels alone while the music plays.** Do not call `snd_shutdown`, `snd_stream_shutdown` or `sh4der_music_stop` in the middle of your effects, and do not aim `snd_sfx_play_chn` at the stream's two channels: unlike `snd_sfx_play`, that call does not check whether a channel is taken.
- **Sound memory is shared.** The stream holds 2 x 32,704 bytes of the 2 MB of sound memory. The rest, less the driver, is free for effects. One effect holds at most 65,534 samples, which is 2.97 s at 22,050 Hz. Load effects in a load step, not in a frame.
- **Use one rate for all tracks.** Tracks at different rates make the start fail, and `music.why` says so.
- **Tracks must end in silence.** The converter does this for you. A track you make by hand that ends in the middle of a sound will click at the loop.
- **The gap between songs is the fade out plus the tail.** The fade is sound that falls to nothing. The silence is the `--tail-ms` part, plus the padding to a whole sector. The converter's `--fade-out-ms` and `--tail-ms` set these. They are there so the loop does not click. Change them only after you have listened to the result.
- **Timed runs stay silent.** A run that measures frame times, and its result pages, must not call `suite_music_keep()`.
- **Follow the beat with `sh4der_music_heard`, not `sh4der_music_where`.** The place from `where` is rounded down to a whole sector, which is enough for a resume but makes a pulse late and uneven.
- **A beat grid needs a steady song.** The beat helper takes one tempo for the whole track. A song whose tempo drifts, or that changes tempo, goes out of step. In a set of several tracks, check `track` before you use one song's tempo.
- **The player is Dreamcast code.** The track header, the order, the ring and the place heard are plain C, with no KallistiOS call. The stream, the threads and the sound driver exist only in the Dreamcast build (under `_arch_dreamcast`).
- **A slow drive can run the ring dry.** The ring holds the reads kept ahead of the sound. If it runs dry, the stream gets silence, and `music.underruns` counts each time it happens. If the ring holds fewer bytes than the stream asks for, the stream gets silence. It never gets a short block whose missing part would be old data.

## Related

- [Test disc menu [suite]](suite.md): the menu this music plays in, and how a test returns to it.
- [Result pages [page]](page.md): the pages a test shows. They stay silent.
- [Names](names.md): the effect names, and which kind of effect each one is.
