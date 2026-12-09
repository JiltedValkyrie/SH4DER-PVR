#!/usr/bin/env python3
"""Soft synth pad sounds for the PVR Hacks menu and for the Bio Invaders game.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python -I tools/sfx/sfx_gen.py menu <output folder>
    python -I tools/sfx/sfx_gen.py bio <output folder>

Standard library only. Each set writes 22,050 Hz, 16-bit, mono WAV files into the folder given, one file an effect,
named in plain lower case words (tick.wav, cell_dies.wav). Every effect is scaled so its loudest sample is the peak
listed for it in its set: the level the game should mix it at. Every note starts and ends at zero with a smooth fade,
so nothing clicks. The same run always writes the same bytes. The folder also gets _preview_all.wav, every effect in
turn with a gap between, to listen through; it is not for the disc.

A note is a pad: two sines a little apart in pitch (the slight detune is what makes a pad sound warm), a quiet second
harmonic, a smooth fade in and out, and a gentle fall-away over the note.
"""
import math
import struct
import sys
import wave
from pathlib import Path

RATE = 22050                    # samples a second
LIMIT = 65533                   # the most samples one file may hold (the sound driver's limit)
TAU = 2.0 * math.pi


def count(seconds):
    return int(round(seconds * RATE))


def ramps(i, n, attack, release):
    """the fade in over attack seconds and the fade out over the last release seconds: a raised cosine, so the level
    starts and ends at zero with no corner"""
    up = min(1.0, i / (attack * RATE))
    down = min(1.0, (n - 1 - i) / (release * RATE))
    return (0.5 - 0.5 * math.cos(math.pi * up)) * (0.5 - 0.5 * math.cos(math.pi * down))


def pad(f0, f1, seconds, level=0.5, decay=None, attack=0.008, release=0.02, detune=0.003, vibrato=0.0, tremolo=0.0):
    """One pad note. Its pitch goes from f0 to f1 over its length (equal for a steady note). vibrato is the depth of a
    6 Hz pitch wobble and tremolo the depth of a 5 Hz level wobble, both as fractions (0 for none). decay is the time
    constant in seconds of the fall-away over the note; by default it is 60 % of the note."""
    n = count(seconds)
    decay = decay if decay else 0.6 * seconds
    pa = pb = 0.0
    out = []
    for i in range(n):
        t = i / RATE
        f = f0 * (f1 / f0) ** (i / n) if f1 != f0 else f0
        f *= 1.0 + vibrato * math.sin(TAU * 6.0 * t)
        pa = (pa + f / RATE) % 1.0
        pb = (pb + f * (1.0 + detune) / RATE) % 1.0
        v = 0.5 * math.sin(TAU * pa) + 0.4 * math.sin(TAU * pb) + 0.1 * math.sin(2.0 * TAU * pa)
        wob = 1.0 - tremolo * 0.5 * (1.0 - math.cos(TAU * 5.0 * t))
        out.append(level * v * wob * math.exp(-t / decay) * ramps(i, n, attack, release))
    return out


def build(seconds, *parts):
    """One effect: silence of the given length with each (start second, samples) part added into it. A part that runs
    past the end is an error, so a wrong length shows up here and not in the game."""
    buf = [0.0] * count(seconds)
    for at, part in parts:
        start = count(at)
        if start + len(part) > len(buf):
            raise SystemExit("a part ends at %.3f s, past the end of its %.2f s effect"
                             % ((start + len(part)) / RATE, seconds))
        for i, v in enumerate(part):
            buf[start + i] += v
    return buf


def scaled(buf, peak):
    """the effect scaled so its loudest sample is peak (0 to 1)"""
    top = max(abs(v) for v in buf)
    if top == 0.0:
        raise SystemExit("an effect came out silent")
    return [v * peak / top for v in buf]


def report(name, samples):
    """one line a file, and a stop if the file does not start and end at zero"""
    n = len(samples)
    peak = max(abs(v) for v in samples)
    rms = math.sqrt(sum(v * v for v in samples) / n)
    print("%-17s %6d samples %5.2f s %6.1f KB  peak %.2f  rms %.3f  first %+.4f  last %+.4f"
          % (name, n, n / RATE, (2 * n + 44) / 1024.0, peak, rms, samples[0], samples[-1]))
    if max(abs(samples[0]), abs(samples[-1])) > 0.01 * peak:
        raise SystemExit("%s does not start and end at zero: it would click" % name)


def pack(samples):
    return b"".join(struct.pack("<h", int(round(v * 32767))) for v in samples)


def save(path, samples):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pack(samples))


def menu_set():
    """the five menu sounds, in the key of C: a rising or falling interval for select and cancel and tick_on and
    tick_off, one note for the cursor tick. Short, soft and quiet, so they sit under the music."""
    return [
        ("tick", build(0.10, (0.0, pad(523, 523, 0.09, decay=0.04))), 0.22),
        ("select", build(0.20, (0.0, pad(523, 523, 0.10, decay=0.06)), (0.06, pad(784, 784, 0.14, decay=0.08))), 0.26),
        ("cancel", build(0.20, (0.0, pad(784, 784, 0.10, decay=0.06)), (0.06, pad(523, 523, 0.14, decay=0.08))), 0.24),
        ("tick_on", build(0.16, (0.0, pad(523, 523, 0.08, decay=0.05)), (0.05, pad(659, 659, 0.11, decay=0.07))), 0.24),
        ("tick_off", build(0.16, (0.0, pad(659, 659, 0.08, decay=0.05)), (0.05, pad(523, 523, 0.11, decay=0.07))), 0.24),
    ]


def bio_set():
    """the Bio Invaders sounds, in the order the game lists them. The same warm pads; the squelch and the alarm are
    round and soft, with no hiss anywhere."""
    return [
        ("alarm", build(1.0, (0.0, pad(659, 659, 0.45, decay=0.3, tremolo=0.6)),
                        (0.5, pad(784, 784, 0.45, decay=0.3, tremolo=0.6))), 0.60),
        ("gate_placed", build(0.22, (0.0, pad(988, 988, 0.22, decay=0.08))), 0.50),
        ("big_eater_placed", build(0.35, (0.0, pad(110, 82, 0.35, decay=0.12, attack=0.006))), 0.70),
        ("crack_plugged", build(0.22, (0.0, pad(440, 440, 0.08, decay=0.04)),
                                (0.06, pad(660, 880, 0.14, decay=0.07))), 0.50),
        ("cell_eats_germ", build(0.30, (0.0, pad(392, 165, 0.26, decay=0.1, vibrato=0.03))), 0.55),
        ("germ_divides", build(0.30, (0.0, pad(523, 523, 0.08, decay=0.04)),
                               (0.13, pad(784, 784, 0.08, decay=0.04))), 0.50),
        ("cell_dies", build(0.50, (0.0, pad(392, 98, 0.5, decay=0.25, attack=0.01))), 0.50),
        ("energy_gained", build(0.36, (0.0, pad(523, 523, 0.2, decay=0.1)), (0.07, pad(659, 659, 0.2, decay=0.1)),
                                (0.14, pad(784, 784, 0.22, decay=0.1))), 0.50),
        ("fever_warning", build(0.70, (0.0, pad(415, 415, 0.16, decay=0.1, tremolo=0.5)),
                                (0.25, pad(370, 370, 0.16, decay=0.1, tremolo=0.5)),
                                (0.50, pad(330, 330, 0.18, decay=0.12, tremolo=0.5))), 0.60),
        ("win", build(1.2, (0.0, pad(523, 523, 0.22, decay=0.12)), (0.12, pad(659, 659, 0.22, decay=0.12)),
                      (0.24, pad(784, 784, 0.22, decay=0.12)), (0.36, pad(1047, 1047, 0.84, decay=0.3))), 0.65),
        ("lose", build(1.0, (0.0, pad(392, 392, 0.2, decay=0.15)), (0.2, pad(311, 311, 0.2, decay=0.15)),
                       (0.4, pad(262, 196, 0.6, decay=0.25))), 0.55),
        ("deep_focus", build(0.5, (0.0, pad(220, 440, 0.5, level=0.5, decay=0.35, attack=0.12)),
                             (0.0, pad(330, 660, 0.5, level=0.35, decay=0.35, attack=0.12))), 0.55),
    ]


SETS = {"menu": menu_set, "bio": bio_set}


def main(argv):
    if len(argv) != 3 or argv[1] not in SETS:
        raise SystemExit(__doc__)
    out = Path(argv[2])
    out.mkdir(parents=True, exist_ok=True)
    preview, gap, total = [], [0.0] * count(0.35), 0
    for name, buf, peak in SETS[argv[1]]():
        samples = scaled(buf, peak)
        if len(samples) > LIMIT:
            raise SystemExit("%s: %d samples is over the sound driver's limit" % (name, len(samples)))
        report(name, samples)
        save(out / (name + ".wav"), samples)
        preview += samples + gap
        total += 2 * len(samples) + 44
    save(out / "_preview_all.wav", preview)
    print("%s set: %.1f KB in all, written to %s" % (argv[1], total / 1024.0, out))


if __name__ == "__main__":
    main(sys.argv)
