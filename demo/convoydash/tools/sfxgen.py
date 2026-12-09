#!/usr/bin/env python3
"""Convoy Dash: makes the game's sound effects, mellow sounds in the style of an 8-bit console's sound chip.
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python -I demo/convoydash/tools/sfxgen.py [<output folder>]

Standard library only. Writes 22,050 Hz, 16-bit, mono WAV files into demo/convoydash/sfx/ (or the folder given), each
under the sound driver's limit of 65,534 samples, and _preview_all.wav with every effect in turn to listen through
(the preview is not for the disc). The same run always writes the same bytes.

A voice is a square or triangle wave, or stepped noise, with a pitch that slides from one frequency to another and an
optional arpeggio (notes a few semitones up, taken in turn). Tones go through a soft low-pass and fade in over a few
milliseconds, so nothing is shrill. The engine is different: it is a loop, a whole number of cycles of a low blend of
triangle and square with a slow wobble, so that its end meets its start with no click. The game plays it at a higher
or lower rate for each gear.
"""
import math
import struct
import sys
import wave
from pathlib import Path

RATE = 22050
LIMIT = 65533
SQUARE, TRIANGLE, NOISE = "square", "triangle", "noise"
CUTOFF_HZ = 2200.0              # the low-pass on tones
ATTACK_S = 0.008                # a tone's fade in
ENGINE_HZ = 55.0                # the engine loop's pitch as written; the game plays it faster for higher gears
ENGINE_CYCLES = 22              # whole cycles in the loop: 0.4 s


def voice(kind, f0, f1, seconds, arp=(), arp_rate=0.0, level=0.6):
    """one voice: a pitch from f0 to f1, an optional arpeggio, a level that eases off and then falls to nothing"""
    n = int(round(seconds * RATE))
    a = 1.0 - math.exp(-2.0 * math.pi * CUTOFF_HZ / RATE)
    lp1 = lp2 = phase = step = 0.0
    reg, held = 0x4a3b, 1.0
    notes = (0,) + tuple(arp)
    out = []
    for i in range(n):
        t = i / RATE
        k = t / seconds
        f = f0 * (f1 / f0) ** k
        if arp_rate > 0.0:
            f *= 2.0 ** (notes[int(t * arp_rate) % len(notes)] / 12.0)
        env = level * (1.0 - 0.4 * k / 0.85) if k < 0.85 else level * 0.6 * (1.0 - (k - 0.85) / 0.15)
        if kind == NOISE:
            step += f / RATE
            while step >= 1.0:
                step -= 1.0
                bit = (reg ^ (reg >> 1)) & 1
                reg = (reg >> 1) | (bit << 14)
                held = 1.0 if reg & 1 else -1.0
            v = held
        else:
            phase = (phase + f / RATE) % 1.0
            tri = 4.0 * abs(phase - 0.5) - 1.0
            v = tri if kind == TRIANGLE else 0.6 * tri + 0.4 * (1.0 if phase < 0.5 else -1.0)
            lp1 += a * (v - lp1)
            lp2 += a * (lp1 - lp2)
            v = lp2 * min(1.0, t / ATTACK_S)
        out.append(v * env)
    return out


def engine():
    """the engine's loop: whole cycles, so it repeats with no click"""
    n = int(round(ENGINE_CYCLES * RATE / ENGINE_HZ))
    out = []
    for i in range(n):
        p = (i * ENGINE_CYCLES / n) % 1.0                 # the place in a cycle, exact at the loop's end
        wob = math.sin(2.0 * math.pi * 2.0 * i / n)       # two slow wobbles per loop
        tri = 4.0 * abs(p - 0.5) - 1.0
        sq = 1.0 if p < 0.5 else -1.0
        hum = math.sin(2.0 * math.pi * 2.0 * p)           # an octave up, soft
        out.append(0.42 * (0.7 * tri + 0.18 * sq + 0.22 * hum) * (1.0 + 0.08 * wob))
    return out


def mix(a, b, gain=1.0):
    n = max(len(a), len(b))
    return [(a[i] if i < len(a) else 0.0) + gain * (b[i] if i < len(b) else 0.0) for i in range(n)]


def effects():
    """each effect under the name the game loads it by (cv_audio.c)"""
    return {
        "engine": engine(),
        "crash": mix(voice(NOISE, 2400, 120, 0.70), voice(TRIANGLE, 220, 55, 0.45, level=0.5)),
        "scrape": voice(NOISE, 5200, 3600, 0.14, level=0.4),
        "gate": voice(SQUARE, 523, 523, 0.60, (4, 7, 12), 12),
        "pass": voice(SQUARE, 660, 990, 0.09, level=0.45),
        "start": voice(SQUARE, 392, 392, 0.70, (5, 9, 12), 8),
        "timeup": voice(TRIANGLE, 440, 110, 1.00),
        "tick": voice(SQUARE, 880, 880, 0.03, level=0.4),
    }


def pack(samples, scale):
    return b"".join(struct.pack("<h", max(-32768, min(32767, int(round(s * scale * 32767))))) for s in samples)


def save(path, samples):
    if len(samples) > LIMIT:
        raise SystemExit("%s: %d samples is over the sound driver's limit" % (path.name, len(samples)))
    peak = max(abs(s) for s in samples)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pack(samples, 1.0 if peak <= 0.95 else 0.95 / peak))
    return peak


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / "sfx"
    out.mkdir(parents=True, exist_ok=True)
    preview, gap = [], [0.0] * int(0.35 * RATE)
    for name, samples in effects().items():
        peak = save(out / (name + ".wav"), samples)
        print("%-8s %6d samples  %.2f s  peak %.2f" % (name, len(samples), len(samples) / RATE, peak))
        preview += (samples * 3 if name == "engine" else samples) + gap
    with wave.open(str(out / "_preview_all.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pack(preview, 0.95))
    print("written to", out)


if __name__ == "__main__":
    main()
