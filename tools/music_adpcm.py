#!/usr/bin/env python3
"""SH4DER-PVR: turn WAV music into the track files include/sh4der_music.h streams.

tools/music_adpcm.py
Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

    python tools/music_adpcm.py --out <dir> [--rate 44100] <a.wav> <b.wav> ...
    python tools/music_adpcm.py --self-test

Each input becomes <dir>/MUSIC<n>.ADP (n from 1, in the order given): ffmpeg resamples it to --rate, stereo, 16 bit; the
ends are shaped (see below); KallistiOS's wav2adpcm makes headerless interleaved AICA 4-bit ADPCM of it (-n -i -t, the layout
the streamer splits); a 2048 byte header (the magic, the rate, the data bytes, the channel count) goes in front.
The inputs are read where they are and nothing is copied: the outputs go to --out only, and an output that is there is
never overwritten.

WHAT IT DOES TO A TRACK'S ENDS. A looped ADPCM clip has to end in digital silence, or the predictor carries its last
value over the wrap and the wrap clicks. Here the tracks play one after another, which is the same wrap. So:
  the start     a raised-cosine fade in over --fade-in-ms (default 20 ms), from exactly 0;
  the end       a raised-cosine fade out over --fade-out-ms (default 250 ms) to exactly 0, then --tail-ms (default 60 ms)
                of digital silence, then more silence up to the next multiple of 2048 frames (the data is whole sectors).
The tracks therefore leave a gap of a third of a second or less between them. Nothing else is done to the sound (no gain, no
filter); the rate change is ffmpeg's.

The tools it needs: ffmpeg (--ffmpeg, FFMPEG, or the PATH) and wav2adpcm (--wav2adpcm, WAV2ADPCM, KOS_BASE/utils/wav2adpcm,
or the PATH). Standard library otherwise. The selftest runs the shaping and the header on their own; with both tools found
it also makes a track from a generated tone and checks the file's size and header.
"""
import argparse
import array
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import wave

SECTOR = 2048
MAGIC = b"SH4MUS01"


def header(rate, nbytes):
    """The 2048 byte header include/sh4der_music.h reads: the magic, then the rate, the data bytes and the channels (2)."""
    return (MAGIC + struct.pack("<III", rate, nbytes, 2)).ljust(SECTOR, b"\0")


def parse_header(h):
    if len(h) < SECTOR or h[:8] != MAGIC:
        return None
    rate, nbytes, ch = struct.unpack("<III", h[8:20])
    return rate, nbytes, ch


def shape(samples, rate, fade_in_ms, fade_out_ms, tail_ms):
    """samples: array('h') of interleaved stereo. Returns a new array: faded in and out, then silence, in whole sectors
    of frames (SECTOR frames: one ADPCM byte a frame for stereo)."""
    frames = len(samples) // 2
    fi = min(frames, rate * fade_in_ms // 1000)
    fo = min(frames, rate * fade_out_ms // 1000)
    out = array.array("h", samples[:frames * 2])
    for i in range(fi):                                  # 0 at the first frame, rising
        g = 0.5 - 0.5 * math.cos(math.pi * i / fi)
        out[2 * i] = int(out[2 * i] * g)
        out[2 * i + 1] = int(out[2 * i + 1] * g)
    for i in range(fo):                                  # 1 at the first faded frame, exactly 0 at the last
        g = 0.5 + 0.5 * math.cos(math.pi * (i + 1) / fo)
        j = frames - fo + i
        out[2 * j] = int(out[2 * j] * g)
        out[2 * j + 1] = int(out[2 * j + 1] * g)
    total = frames + rate * tail_ms // 1000
    total = (total + SECTOR - 1) // SECTOR * SECTOR
    out.extend([0] * ((total - frames) * 2))
    return out


def find_tool(name, arg, env, extra=()):
    for c in [arg, os.environ.get(env)] + list(extra):
        if c and os.path.isfile(c):
            return c
    return shutil.which(name)


def find_wav2adpcm(arg):
    extra = []
    kos = os.environ.get("KOS_BASE")
    if kos:
        for n in ("wav2adpcm.exe", "wav2adpcm"):
            extra.append(os.path.join(kos, "utils", "wav2adpcm", n))
    return find_tool("wav2adpcm", arg, "WAV2ADPCM", extra)


def run(argv):
    r = subprocess.run(argv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        raise SystemExit("failed (%d): %s\n%s" % (r.returncode, " ".join(argv), r.stdout))


def convert(src, dst, rate, tools, fade_in_ms, fade_out_ms, tail_ms, tmp):
    """One WAV to one track file. Returns (frames, data bytes)."""
    ffmpeg, w2a = tools
    raw = os.path.join(tmp, "in.raw")
    run([ffmpeg, "-v", "error", "-y", "-i", src, "-ar", str(rate), "-ac", "2", "-f", "s16le", "-acodec", "pcm_s16le", raw])
    pcm = array.array("h")
    with open(raw, "rb") as f:
        pcm.frombytes(f.read())
    if sys.byteorder == "big":
        pcm.byteswap()
    if len(pcm) < 2 * rate:
        raise SystemExit("%s: under a second of sound" % src)
    pcm = shape(pcm, rate, fade_in_ms, fade_out_ms, tail_ms)
    wav = os.path.join(tmp, "shaped.wav")
    with wave.open(wav, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm.tobytes() if sys.byteorder == "little" else bytes(array.array("h", pcm)))
    adp = os.path.join(tmp, "out.adp")
    run([w2a, "-n", "-i", "-t", wav, adp])
    with open(adp, "rb") as f:
        data = f.read()
    frames = len(pcm) // 2
    if len(data) != frames or len(data) % SECTOR:
        raise SystemExit("%s: wav2adpcm gave %d bytes for %d frames (expected one byte a frame, whole sectors)" % (src, len(data), frames))
    with open(dst, "xb") as f:                           # "x": never overwrites
        f.write(header(rate, len(data)))
        f.write(data)
    return frames, len(data)


def self_test():
    fails = []

    def check(c, what):
        if not c:
            fails.append(what)

    rate = 8000
    tone = array.array("h")
    for i in range(rate * 3):                            # three seconds of a loud tone, ending mid-wave
        v = int(30000 * math.sin(2 * math.pi * 440 * i / rate))
        tone.extend([v, -v])
    s = shape(tone, rate, 20, 250, 60)
    n = len(s) // 2
    check(n % SECTOR == 0 and n >= rate * 3 + rate * 60 // 1000, "whole sectors, tail added")
    check(s[0] == 0 and s[1] == 0, "starts at exactly 0")
    check(all(v == 0 for v in s[-2 * (rate * 60 // 1000):]), "ends in digital silence")
    check(all(v == 0 for v in s[2 * (rate * 3 - 1):]), "the last faded frame is exactly 0")
    mid = 2 * (rate * 3 // 2)
    check(list(s[mid:mid + 8]) == list(tone[mid:mid + 8]), "the middle is untouched")
    check(max(abs(v) for v in s[2 * (rate * 3 - rate // 8):2 * (rate * 3 - rate // 8) + 64]) < 30000, "the fade out has begun")
    h = header(44100, 6 * SECTOR)
    check(len(h) == SECTOR and parse_header(h) == (44100, 6 * SECTOR, 2), "header round trip")
    check(parse_header(b"\0" * SECTOR) is None, "bad magic refused")
    short = shape(array.array("h", [1000, 1000] * 10), rate, 20, 250, 60)    # shorter than its fades
    check(len(short) // 2 % SECTOR == 0 and short[-1] == 0, "a very short input is shaped, not broken")

    ff, w2a = find_tool("ffmpeg", None, "FFMPEG"), find_wav2adpcm(None)
    if ff and w2a:
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "tone.wav")
            with wave.open(src, "wb") as w:
                w.setnchannels(2)
                w.setsampwidth(2)
                w.setframerate(rate)
                w.writeframes(tone.tobytes())
            dst = os.path.join(d, "MUSIC1.ADP")
            frames, nbytes = convert(src, dst, rate, (ff, w2a), 20, 250, 60, d)
            with open(dst, "rb") as f:
                blob = f.read()
            check(len(blob) == SECTOR + nbytes and nbytes == frames, "file = header + one byte a frame")
            check(parse_header(blob[:SECTOR]) == (rate, nbytes, 2), "file header")
            tail = blob[-64:]
            check(len(set(tail)) <= 2, "the end of the ADPCM data is silence (at most two byte values in its last 64 bytes): %r" % (set(tail),))
            try:
                convert(src, dst, rate, (ff, w2a), 20, 250, 60, d)
                check(False, "an existing output is refused")
            except FileExistsError:
                pass
        print("music_adpcm self-test: encoder run: ffmpeg and wav2adpcm found")
    else:
        print("music_adpcm self-test: encoder run NOT RUN (ffmpeg %s, wav2adpcm %s)" % ("found" if ff else "missing", "found" if w2a else "missing"))
    if fails:
        print("music_adpcm self-test: FAILED: " + "; ".join(fails))
        return 1
    print("music_adpcm self-test: ok")
    return 0


def main():
    ap = argparse.ArgumentParser(description="WAV music to include/sh4der_music.h's track files.")
    ap.add_argument("inputs", nargs="*")
    ap.add_argument("--out")
    ap.add_argument("--rate", type=int, default=44100)
    ap.add_argument("--fade-in-ms", type=int, default=20)
    ap.add_argument("--fade-out-ms", type=int, default=250)
    ap.add_argument("--tail-ms", type=int, default=60)
    ap.add_argument("--ffmpeg")
    ap.add_argument("--wav2adpcm")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()
    if a.self_test:
        return self_test()
    if not a.inputs or not a.out:
        ap.error("inputs and --out are needed")
    if len(a.inputs) > 8:
        ap.error("at most 8 tracks")
    if not 8000 <= a.rate <= 48000:
        ap.error("--rate: 8000 .. 48000")
    ff, w2a = find_tool("ffmpeg", a.ffmpeg, "FFMPEG"), find_wav2adpcm(a.wav2adpcm)
    if not ff or not w2a:
        raise SystemExit("needs ffmpeg (%s) and wav2adpcm (%s)" % ("found" if ff else "NOT FOUND", "found" if w2a else "NOT FOUND"))
    os.makedirs(a.out, exist_ok=True)
    total = 0
    for n, src in enumerate(a.inputs, 1):
        dst = os.path.join(a.out, "MUSIC%d.ADP" % n)
        if os.path.exists(dst):
            raise SystemExit("refuse existing %s" % dst)
        with tempfile.TemporaryDirectory() as tmp:
            frames, nbytes = convert(src, dst, a.rate, (ff, w2a), a.fade_in_ms, a.fade_out_ms, a.tail_ms, tmp)
        total += SECTOR + nbytes
        print("%s  %s  %.1f s  %u bytes" % (os.path.basename(dst), os.path.basename(src), frames / a.rate, SECTOR + nbytes))
    print("total %u bytes (%.1f MB) at %d Hz" % (total, total / 1048576.0, a.rate))
    return 0


if __name__ == "__main__":
    sys.exit(main())
