"""NES-style sound effects for the Paper Dancers minigame, from the recipes in wiki/research/formation-flight.md.

Standard library only. Writes 22,050 Hz, 16-bit, mono WAV files, each under 65,534 samples.
Run:  python -I sfxgen.py <output folder>
"""
import math
import struct
import sys
import wave
from pathlib import Path

SR = 22050
MAX_FRAMES = 65533

PULSE12, PULSE25, PULSE50, TRI, NOISE = 0, 1, 2, 3, 4
DUTY = {PULSE12: 0.125, PULSE25: 0.25, PULSE50: 0.5}

# Mellow voices: thin pulses become a triangle-and-square blend, everything tonal goes through a soft low-pass,
# high pitches drop an octave, and every tone fades in over a few milliseconds. Noise (the crashes) is left alone.
MELLOW = True
MELLOW_CUTOFF_HZ = 2200.0
MELLOW_ATTACK_S = 0.008
MELLOW_ABOVE_HZ = 800.0


def polyblep(t, dt):
    if t < dt:
        t /= dt
        return t + t - t * t - 1.0
    if t > 1.0 - dt:
        t = (t - 1.0) / dt
        return t * t + t + t + 1.0
    return 0.0


def render(wave_kind, f0, f1, length, arp=(), arp_rate=0.0, level=0.6, seed=0x4a3b):
    """One voice: a pitch sweep f0 -> f1 (exponential), an optional arpeggio, the envelope of the template."""
    n = int(round(length * SR))
    out = []
    soft = MELLOW and wave_kind != NOISE
    if soft and f0 > MELLOW_ABOVE_HZ:
        f0, f1 = f0 * 0.5, f1 * 0.5
    lp_a = 1.0 - math.exp(-2.0 * math.pi * MELLOW_CUTOFF_HZ / SR)
    lp1 = lp2 = 0.0
    phase = 0.0
    lfsr = seed & 0x7fff or 1
    nphase = 0.0
    nval = 1.0
    notes = (0,) + tuple(arp)
    for i in range(n):
        t = i / SR
        f = f0 * (f1 / f0) ** (t / length) if f1 != f0 else f0
        if arp_rate > 0.0:
            f *= 2.0 ** (notes[int(t * arp_rate) % len(notes)] / 12.0)
        # the template's envelope: level, then 0.6 x level at 85 % of the length, then 0 at the end
        k = t / length
        env = level + (level * 0.6 - level) * (k / 0.85) if k < 0.85 else level * 0.6 * (1.0 - (k - 0.85) / 0.15)
        if wave_kind == NOISE:
            nphase += f / SR
            while nphase >= 1.0:
                nphase -= 1.0
                bit = (lfsr ^ (lfsr >> 1)) & 1
                lfsr = (lfsr >> 1) | (bit << 14)
                nval = 1.0 if (lfsr & 1) else -1.0
            v = nval
        else:
            dt = f / SR
            phase += dt
            phase -= math.floor(phase)
            tri = 4.0 * abs(phase - 0.5) - 1.0
            if wave_kind == TRI:
                v = tri
            else:
                pw = 0.5 if soft and wave_kind != PULSE50 else DUTY[wave_kind]
                v = 1.0 if phase < pw else -1.0
                v += polyblep(phase, dt)
                v -= polyblep((phase - pw) % 1.0, dt)
                if soft and wave_kind != PULSE50:
                    v = 0.6 * tri + 0.4 * v
        if soft:
            lp1 += lp_a * (v - lp1)
            lp2 += lp_a * (lp1 - lp2)
            v = lp2 * min(1.0, t / MELLOW_ATTACK_S)
        out.append(v * env)
    return out


def mix(a, b, gain=1.0):
    n = max(len(a), len(b))
    return [(a[i] if i < len(a) else 0.0) + gain * (b[i] if i < len(b) else 0.0) for i in range(n)]


def save(path, samples):
    if len(samples) > MAX_FRAMES:
        raise ValueError("%s: %d samples is over the loader's limit" % (path.name, len(samples)))
    peak = max((abs(s) for s in samples), default=0.0)
    scale = 1.0 if peak <= 0.95 else 0.95 / peak
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(b"".join(struct.pack("<h", max(-32768, min(32767, int(round(s * scale * 32767))))) for s in samples))
    return peak


def effects():
    e = {}
    # player shots: one pitch per plane
    for i, f in enumerate((1760, 1568, 1397, 1319)):
        e["player_shot_%d" % (i + 1)] = render(PULSE12, f, f / 2.0 if i == 0 else f * 0.5, 0.08)
    e["enemy_shot"] = render(PULSE50, 440, 330, 0.12)
    e["shot_hits_enemy"] = render(NOISE, 6000, 3000, 0.05)
    e["enemy_down"] = render(NOISE, 4000, 300, 0.40)
    e["plane_hit"] = mix(render(PULSE25, 330, 110, 0.25), render(NOISE, 5000, 5000, 0.05, level=0.4))
    e["plane_down"] = render(NOISE, 2000, 100, 0.80)
    e["barrel_roll"] = render(TRI, 300, 900, 0.20)
    e["pickup"] = render(PULSE25, 1047, 1047, 0.24, (4, 7), 24)
    e["player_joins"] = render(PULSE50, 523, 523, 0.30, (7, 12), 16)
    e["plane_rejoins"] = render(TRI, 523, 523, 0.30, (4, 7), 16)
    e["guardian_appears"] = render(PULSE50, 110, 55, 1.00, (1,), 8)
    e["guardian_down"] = render(NOISE, 3000, 60, 1.50)
    e["level_start"] = render(PULSE25, 523, 523, 0.75, (4, 7, 12), 8)
    e["level_clear"] = render(PULSE25, 659, 659, 1.20, (4, 7, 12, 16), 8)
    e["game_over"] = render(TRI, 440, 110, 1.00)
    e["low_lives_warning"] = render(PULSE50, 880, 880, 0.10)
    e["menu_move"] = render(PULSE50, 880, 880, 0.03)
    e["menu_select"] = render(PULSE25, 1047, 1568, 0.08)
    e["menu_back"] = render(PULSE25, 660, 440, 0.06)
    return e


def main():
    global MELLOW
    if "--bright" in sys.argv:
        MELLOW = False
        sys.argv.remove("--bright")
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    preview = []
    gap = [0.0] * int(0.35 * SR)
    for name, samples in effects().items():
        peak = save(out / (name + ".wav"), samples)
        print("%-20s %6d samples  %.2f s  peak %.2f" % (name, len(samples), len(samples) / SR, peak))
        preview += samples + gap
    # one file with every effect in turn, to listen through (not for the disc)
    pv = out / "_preview_all.wav"
    with wave.open(str(pv), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(b"".join(struct.pack("<h", max(-32768, min(32767, int(round(s * 0.95 * 32767))))) for s in preview))
    print("preview:", pv)


main()
