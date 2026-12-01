---
title: "Menu music [music]: tracks streamed from the disc, looping"
tags: [effect, music, audio, suite, menu, stream]
updated: 2026-11-30
sources: [include/sh4der_music.h, test/music_test.c, tools/music_adpcm.py, demo/psm/suite/suite_menu.c, demo/psm/suite/build.py, wiki/effects/suite.md]
---
# Menu music [music]: tracks streamed from the disc, looping

**What you will learn:** how a program plays a few long music tracks from the disc in a loop, with the disc read kept out of the sound code and out of the frame, and how the suite's menu uses it.
**For:** a programmer who wants background music in a menu or a demo.

> **In plain words.** The suite disc's menu plays music while you pick a demo. It starts with one of the three songs, chosen at random each time the menu opens, then plays the other two in order, then starts round again, so each song is heard once before any repeats. When you start a demo the music stops and the sound chip is shut down, so the demo starts with the chip clean; when you come back, the menu picks a first song again. If the music files are missing or the sound cannot start, the menu stays quiet and the last line of its CREDITS page says why.

## Try this first

1. Make the track files from your own WAVs: `python tools/music_adpcm.py --out <folder> a.wav b.wav c.wav` (needs ffmpeg and KallistiOS's `wav2adpcm`; the files are `MUSIC1.ADP`, `MUSIC2.ADP`, ... in the order given). Default rate 44100 Hz (`--rate 32000` makes a smaller disc).
2. Put them on the disc: `python demo/psm/suite/build.py ... --music <folder>`. Without `--music` the menu is silent and the disc is as it was.
3. In your own program: `sh4der_music_start(&music, paths, n, sh4der_music_pick(seed, n), SH4DER_MUSIC_VOLUME)` from a load tick, `sh4der_music_stop(&music)` before anything else uses the sound chip. `music.why` says "music playing ..." or why not.
4. Volume: `SH4DER_MUSIC_VOLUME` 180 of 255 (ADVISED: about 3 dB under full, to leave room; her ears decide).

Header: [include/sh4der_music.h](../../include/sh4der_music.h). Converter: [tools/music_adpcm.py](../../tools/music_adpcm.py).

## What it does

- **Tracks.** Each file is a 2048-byte header and then AICA 4-bit ADPCM, stereo, in the layout KallistiOS's streamer splits. The converter fades each track in over 20 ms and out over 250 ms to exactly zero, then adds 60 ms of digital silence and pads to whole sectors. A looped ADPCM clip must end in silence, or the decoder's last value carries over the wrap and clicks; the tracks here follow one another, which is the same wrap. The cost is a gap of about a third of a second between songs.
- **Order.** `sh4der_music_pick` is an integer hash of the clocks (not the C library's random), so the first song is any of the three. The rest follow in file order and wrap: a start on song 2 plays 2, 3, 1, then 2, 3, 1 again. Every cycle holds each song exactly once (`test/music_test.c`).
- **Disc reads.** A reader thread reads 16 KB at a time into a 128 KB ring in RAM. The stream's callback only copies from the ring; it never touches the disc, and neither does a frame. The first half of the ring is read in the load tick before the menu is drawn. If the ring runs dry, the stream gets silence and the miss is counted (`underruns`); it never plays half-stale data.
- **Hand-over.** Starting a demo calls `sh4der_music_stop` first: both threads are told to stop, the stream is destroyed and the sound driver shut down, then the demo's disc read begins.
- **Carrying on in a demo.** The stream cannot survive the program switch, so a live demo starts it again. Before the switch the menu writes where the music is (the track and the byte in it, a little before what was last heard) into a second mail in the demo's image (`suite_music_mail_t`, its own 16-byte mark, found the same way as the suite mail; the suite mail is unchanged). A live demo calls `suite_music_keep()` once after its own init: it plays on from that place, rising from silence over 0.6 s (the decoder has no history), after a short gap for the switch. `suite_music_end()` stops it where a live view ends and result pages follow. Leaving the demo hands the place back, and the menu resumes from it instead of picking at random; the random first song is for power-on only. A demo that keeps no music passes the place through unchanged. The file order and the every-song-once rule are as before.
- **Silent on purpose.** Timed autoruns and result pages stay silent: the pl4nar tech autoruns, the pd test, and the autorun stages and result pages of the ao, lamp, d1, hen and hero programs (their live views have music). Any program that does not call `suite_music_keep()` has none.
- **Failure.** Missing files, a file that is not a track, tracks at different rates, no RAM, a stream that cannot start or a disc read that fails: each gives one line in `music.why`. The menu shows it as the last line of the CREDITS pages and prints it on the serial line.

## Cost

| Item | Cost | Status |
|---|---|---|
| RAM | the 128 KB ring and a 32 KB bounce buffer | by the code |
| Sound RAM | the stream's two 32 KB channel buffers | by the code |
| Disc | 44.1 kHz stereo ADPCM is about 44 KB a second: one 16 KB read about every third of a second | computed, NOT measured on a console |
| Disc space | the three tracks are 17.7 MB at 44100 Hz (6.6, 6.6 and 5.5 MB); about 12.8 MB at 32000 Hz, about 8.9 MB at 22050 Hz | computed from the files |
| Frame | none | by the code |

## Recommended limits

- Reads of 16 KB, sector aligned: `SH4DER_MUSIC_READ`. The ring holds about 3 seconds at 44.1 kHz. ADVISED; a real drive may stall longer than an emulator, which reads at once.
- One rate for all tracks. At most 8 tracks.
- Call stop before starting a program, and do not use the sound chip for anything else while the music plays.

## Evidence

- The track header, the first-track pick, the order of the tracks over several cycles (each cycle holds each track once, from the first, wrapping) and the ring (reads and writes across its end keep the bytes in order) are host tested: `test/music_test.c`.
- The converter's shaping and its output size and header are checked by `python tools/music_adpcm.py --self-test`, which also runs the encoder when ffmpeg and `wav2adpcm` are found.
- The place a resume starts from (`sh4der_music_back`, `sh4der_music_seq_seek`, across track starts and the wrap) and the music mail's mark and find (alone, beside the suite mail, refused when doubled) are host tested: `test/music_test.c`, `test/suite_test.c`.
- The stream, the threads and the sound driver on a Dreamcast: NOT RUN on a console. What the music sounds like is for the author's ears.

Music on the suite disc: Jilted Valkyrie.
