#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# The Thor themes' menu sounds (themes/thor-oled/sounds, the "sounds" block of thor-oled.json): quiet, clean ones made
# from sine tones only: a raised-cosine start (no click), an exponential fall, a short raised-cosine end, mono 44.1 kHz
# 16-bit, peaks 10 to 20 dB under the stock rnds sounds. Made again by running this (stdlib only):
#   python3 -I tools/make-thor-sounds.py [out dir]
import math
import os
import struct
import sys
import wave

RATE = 44100


def tone(f0, f1=None, at=0.0, attack=0.003, tau=0.03, dur=0.12, level=1.0, partials=((1, 1.0),)):
    """A note starting at `at` s: pitch f0 (gliding to f1), its partials (multiple, level), as (start, samples)."""
    f1 = f0 if f1 is None else f1
    n = int(dur * RATE)
    out = []
    ph = [0.0] * len(partials)
    for i in range(n):
        t = i / RATE
        f = f0 + (f1 - f0) * min(1.0, t / dur)
        env = math.exp(-t / tau)
        if t < attack:
            env *= 0.5 - 0.5 * math.cos(math.pi * t / attack)
        tail = 0.004
        if t > dur - tail:
            env *= 0.5 + 0.5 * math.cos(math.pi * (t - (dur - tail)) / tail)
        v = 0.0
        for k, (mul, lv) in enumerate(partials):
            ph[k] += 2 * math.pi * f * mul / RATE
            v += lv * math.sin(ph[k])
        out.append(v * env * level)
    return int(at * RATE), out


def mix(notes, peak_db):
    n = max(s + len(x) for s, x in notes)
    buf = [0.0] * n
    for s, x in notes:
        for i, v in enumerate(x):
            buf[s + i] += v
    pk = max(abs(v) for v in buf) or 1.0
    g = 10 ** (peak_db / 20) / pk
    return [v * g for v in buf]


def write(path, buf):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, round(v * 32767)))) for v in buf))


SOFT = ((1, 1.0), (2, 0.12))  # a sine with a faint octave: round, not hollow
SOUNDS = {
    # moving along a list: a tiny, high, very short tick
    "scroll": (mix([tone(2200, attack=0.0015, tau=0.006, dur=0.028)], -32), "the cursor moved"),
    # A: a soft round tap
    "select": (mix([tone(1318.5, attack=0.002, tau=0.028, dur=0.11, partials=SOFT)], -24), "A"),
    # B: the same tap a little lower, falling a semitone
    "back": (mix([tone(987.8, 932.3, attack=0.002, tau=0.024, dur=0.1, partials=SOFT)], -26), "B"),
    # a favourite: two taps a fourth apart, up
    "fav": (mix([tone(1318.5, at=0.0, tau=0.03, dur=0.12, partials=SOFT),
                 tone(1760.0, at=0.06, tau=0.035, dur=0.13, partials=SOFT)], -25), "favourite"),
    # a game starting: a soft major-triad arpeggio, bell-like
    "ready": (mix([tone(1046.5, at=0.0, tau=0.09, dur=0.36, partials=SOFT),
                   tone(1318.5, at=0.05, tau=0.09, dur=0.34, partials=SOFT),
                   tone(1568.0, at=0.10, tau=0.11, dur=0.34, partials=SOFT)], -22), "launch"),
    # the cartridge going in: a low soft thud
    "insert": (mix([tone(330, 250, attack=0.003, tau=0.035, dur=0.13, partials=((1, 1.0), (2, 0.2)))], -22), "launch"),
}


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "system/rootfs/usr/share/banana/themes/thor-oled/sounds")
    os.makedirs(out, exist_ok=True)
    for name, (buf, _) in SOUNDS.items():
        write(os.path.join(out, name + ".wav"), buf)
        print(f"{name}.wav  {len(buf) / RATE * 1000:.0f} ms  peak {20 * math.log10(max(abs(v) for v in buf)):.1f} dBFS")


if __name__ == "__main__":
    main()
