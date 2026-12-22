#!/usr/bin/env python3
"""Synthesises every sound effect as 8-bit PCM for the software mixer.

    synth.py OUT_DIR             write OUT_DIR/snd.c and snd.h
    synth.py OUT_DIR --wav DIR   also write each sound as a .wav to listen to

Each sound is a small function built from oscillators, FM bells, filtered
noise, envelopes and a reverb. The order of SOUNDS must match the enum in
src/sfx.h.
"""
import math
import os
import random
import struct
import sys
import wave

SR = 18157                      # samples per second: exactly 304 per video frame
TAU = 2 * math.pi


# ------------------------------------------------------------------ helpers
def n(sec):
    return int(sec * SR)


def midi(note):
    return 440.0 * 2 ** ((note - 69) / 12)


def series(v, count):
    if not isinstance(v, list):
        return [v] * count
    return v + [v[-1]] * (count - len(v))


def sweep(f0, f1, sec, curve=1.0):
    """A pitch glide from f0 to f1; curve > 1 holds the start longer."""
    count = n(sec)
    return [f0 * (f1 / f0) ** ((i / count) ** curve) for i in range(count)]


def osc(freq, sec, shape='sine', pw=0.5):
    count = n(sec)
    out, ph = [], 0.0
    for f in series(freq, count)[:count]:
        ph += f / SR
        ph -= int(ph)
        if shape == 'sine':
            v = math.sin(TAU * ph)
        elif shape == 'tri':
            v = 4 * abs(ph - 0.5) - 1
        elif shape == 'saw':
            v = 2 * ph - 1
        else:
            v = 1.0 if ph < pw else -1.0
        out.append(v)
    return out


def fm(freq, sec, ratio=2.0, index=3.0, index_decay=0.08):
    """Two-operator FM: bright at the start, mellowing as the index decays."""
    count = n(sec)
    out, pc, pm = [], 0.0, 0.0
    for i, f in enumerate(series(freq, count)[:count]):
        pc += f / SR
        pm += f * ratio / SR
        depth = index * math.exp(-i / (index_decay * SR))
        out.append(math.sin(TAU * pc + depth * math.sin(TAU * pm)))
    return out


def noise(sec, seed=1):
    r = random.Random(seed)
    return [r.uniform(-1, 1) for _ in range(n(sec))]


def lowpass(x, cutoff):
    out, y = [], 0.0
    cut = series(cutoff, len(x))
    for i, v in enumerate(x):
        y += (1 - math.exp(-TAU * cut[i] / SR)) * (v - y)
        out.append(y)
    return out


def highpass(x, cutoff):
    return [a - b for a, b in zip(x, lowpass(x, cutoff))]


def decay(x, tau, attack=0.002):
    a = max(1, n(attack))
    return [v * min(1.0, i / a) * math.exp(-i / (tau * SR)) for i, v in enumerate(x)]


def fade(x, attack=0.005, release=0.02):
    a, r, count = max(1, n(attack)), max(1, n(release)), len(x)
    return [v * min(1.0, i / a, (count - 1 - i) / r) for i, v in enumerate(x)]


def gain(x, g):
    return [v * g for v in x]


def mix(*parts):
    """Sums sounds; each part is a list or (list, start_seconds, gain)."""
    parts = [p if isinstance(p, tuple) else (p, 0.0, 1.0) for p in parts]
    out = [0.0] * max(n(t) + len(x) for x, t, _ in parts)
    for x, t, g in parts:
        o = n(t)
        for i, v in enumerate(x):
            out[o + i] += v * g
    return out


def drive(x, amount):
    k = math.tanh(amount)
    return [math.tanh(v * amount) / k for v in x]


def reverb(x, amount=0.25, tail=0.25, size=1.0, damp=3500):
    """Four damped comb filters: enough to give a dry blip some room."""
    count = len(x) + n(tail)
    dry = x + [0.0] * n(tail)
    wet = [0.0] * count
    for d, fb in ((0.0297, 0.72), (0.0371, 0.70), (0.0411, 0.68), (0.0437, 0.66)):
        delay = max(1, n(d * size))
        buf, lp = [0.0] * count, 0.0
        for i in range(count):
            back = buf[i - delay] if i >= delay else 0.0
            lp += (1 - math.exp(-TAU * damp / SR)) * (back - lp)
            buf[i] = dry[i] + lp * fb
            wet[i] += back
    out = [dry[i] + wet[i] * amount * 0.5 for i in range(count)]
    r = n(min(tail, 0.06))
    for i in range(r):
        out[count - 1 - i] *= i / r
    return out


# -------------------------------------------------------------- instruments
def bell(note, sec=0.35, bright=3.0, ratio=3.5, tau=None):
    return decay(fm(midi(note), sec, ratio, bright, sec * 0.3), tau or sec * 0.28)


def pluck(note, sec=0.3):
    f = midi(note)
    raw = mix(osc(f, sec, 'saw'), (osc(f * 1.006, sec, 'square', 0.3), 0, 0.5))
    cut = sweep(min(8000, f * 8), f * 1.5, sec)
    return decay(lowpass(raw, cut), sec * 0.3)


def pad(notes, sec, cutoff=2200):
    """A soft chord: detuned saws, filtered, eased in and out."""
    voices = []
    for note in notes:
        f = midi(note)
        voices.append((osc(f * 1.004, sec, 'saw'), 0, 0.5))
        voices.append((osc(f * 0.996, sec, 'saw'), 0, 0.5))
        voices.append((osc(f, sec, 'tri'), 0, 0.6))
    return fade(lowpass(lowpass(mix(*voices), cutoff), cutoff), 0.03, min(0.25, sec * 0.4))


def click(sec=0.006, cutoff=3000, seed=3):
    return decay(highpass(noise(sec, seed), cutoff), sec * 0.4, 0.0005)


def thump(f0=170, f1=70, sec=0.12):
    return decay(osc(sweep(f0, f1, sec), sec), sec * 0.35)


C3, F3, G3, A3, B3 = 48, 53, 55, 57, 59
C4, D4, E4, F4, G4, A4, B4 = 60, 62, 64, 65, 67, 69, 71
C5, D5, E5, F5, G5, A5, B5 = 72, 74, 76, 77, 79, 81, 83
C6, D6, E6, F6, G6, A6, B6, C7 = 84, 86, 88, 89, 91, 93, 95, 96


# ------------------------------------------------------------------- sounds
def s_brick():
    body = mix(bell(C6, 0.2, 2.6, 3.5), (bell(C5, 0.2, 1.2, 2.0), 0, 0.5), (click(), 0, 0.6))
    return reverb(body, 0.22, 0.10)


def s_paddle():
    return mix(thump(190, 80, 0.13), (pluck(G3, 0.14), 0, 0.45), (click(0.004, 1500), 0, 0.4))


def s_wall():
    tone = decay(osc(sweep(980, 760, 0.05), 0.05), 0.016)
    return mix(tone, (click(0.004, 2000, 5), 0, 0.35))


def s_hard():
    clank = mix(decay(fm(1180, 0.2, 1.41, 4.0, 0.05), 0.05),
                (decay(fm(1760, 0.2, 2.76, 3.0, 0.04), 0.035), 0, 0.6),
                (decay(highpass(noise(0.03, 8), 2500), 0.01), 0, 0.5))
    return reverb(clank, 0.2, 0.10)


def s_gold():
    tink = mix(decay(osc(2090, 0.12), 0.022), (decay(osc(3170, 0.12), 0.016), 0, 0.6),
               (thump(240, 150, 0.05), 0, 0.5))
    return reverb(tink, 0.2, 0.08)


def s_explode():
    sec = 0.75
    rumble = decay(lowpass(noise(sec, 11), sweep(5000, 180, sec, 0.5)), 0.22, 0.001)
    crack = decay(highpass(noise(0.08, 12), 1800), 0.02, 0.0005)
    boom = decay(osc(sweep(120, 34, sec, 0.6), sec), 0.2)
    debris = [v * (1 if random.Random(i // 90).random() < 0.25 else 0)
              for i, v in enumerate(decay(highpass(noise(sec, 13), 2500), 0.25))]
    return reverb(drive(mix((rumble, 0, 1.3), (crack, 0, 0.8), (boom, 0, 1.2), (debris, 0.05, 0.35)), 1.8), 0.25, 0.2)


def s_finale():
    """The last brick: a deep double blast, then a rain of sparks."""
    sec = 1.7
    sub = decay(osc(sweep(150, 26, 1.1, 0.5), 1.1), 0.34)
    rumble = decay(lowpass(noise(sec, 21), sweep(6500, 140, sec, 0.45)), 0.42, 0.001)
    crack = decay(highpass(noise(0.1, 22), 1500), 0.028, 0.0005)
    second = decay(lowpass(noise(0.8, 23), sweep(3000, 200, 0.8, 0.5)), 0.2, 0.002)
    rng = random.Random(77)
    sparks = [(bell(rng.choice([84, 88, 91, 93, 96, 100]), 0.18, 3.5), 0.18 + i * 0.075 + rng.random() * 0.03, 0.5 * (1 - i / 22.0))
              for i in range(18)]
    crackle = [v * (1 if random.Random(i // 70).random() < 0.3 else 0)
               for i, v in enumerate(decay(highpass(noise(sec, 24), 3000), 0.55))]
    return reverb(mix((drive(mix((sub, 0, 1.4), (rumble, 0, 1.2), (crack, 0, 0.9), (second, 0.17, 0.8)), 2.2), 0, 1.0),
                      (crackle, 0.1, 0.3), *sparks), 0.3, 0.35)


def s_shot():
    sec = 0.13
    f = sweep(2100, 320, sec, 0.7)
    zap = mix(osc(f, sec, 'saw'), (osc([v * 1.02 for v in f], sec, 'square', 0.25), 0, 0.6))
    return mix(decay(lowpass(zap, 5000), 0.05), (click(0.005, 3000, 4), 0, 0.5))


def s_launch():
    sec = 0.2
    whoosh = fade(lowpass(highpass(noise(sec, 21), 500), sweep(600, 4500, sec)), 0.01, 0.1)
    rise = decay(osc(sweep(190, 760, sec, 0.8), sec, 'tri'), 0.12, 0.01)
    return mix(rise, (whoosh, 0, 0.5))


def s_catch():
    return mix(pluck(E4, 0.12), (pluck(A3, 0.2), 0.05, 0.9), (click(0.004, 1500), 0, 0.3))


def s_shield():
    zap = decay(lowpass(osc(sweep(140, 1400, 0.25, 0.5), 0.25, 'saw'), 3500), 0.12)
    chord = mix(bell(C5, 0.4, 2.0), (bell(G5, 0.4, 2.0), 0.03, 0.8), (bell(C6, 0.4, 2.5), 0.06, 0.8))
    return reverb(mix((zap, 0, 0.7), chord, (thump(200, 60, 0.15), 0, 0.8)), 0.3, 0.25)


def s_lost():
    sec = 0.75
    f = sweep(640, 55, sec, 0.8)
    fall = mix(osc(f, sec, 'tri'), (osc([v * 1.5 for v in f], sec), 0, 0.4),
               (osc([v * 0.503 for v in f], sec, 'saw'), 0, 0.3))
    wobble = [v * (0.75 + 0.25 * math.sin(TAU * 11 * i / SR)) for i, v in enumerate(fall)]
    hiss = decay(lowpass(noise(sec, 31), sweep(3000, 200, sec)), 0.3)
    return reverb(mix(fade(lowpass(wobble, 3000), 0.005, 0.25), (hiss, 0, 0.5), (thump(120, 40, 0.3), 0.55, 1.0)), 0.3, 0.3)


def arpeggio(notes, step, sec=0.3, bright=2.6, harmony=None):
    parts = []
    for i, note in enumerate(notes):
        parts.append((bell(note, sec, bright), i * step, 1.0))
        if harmony is not None:
            parts.append((bell(note + harmony, sec, bright * 0.6, 2.0), i * step, 0.45))
    return mix(*parts)


def s_good():
    return reverb(mix(arpeggio([C5, E5, G5, C6], 0.055, 0.3, 2.6, -8), (pad([C4, G4], 0.4), 0, 0.12)), 0.3, 0.25)


def s_bad():
    parts = []
    for i, note in enumerate([B4, F4, B3]):
        f = midi(note)
        tone = mix(osc(f, 0.22, 'square', 0.35), (osc(f * 1.03, 0.22, 'square', 0.5), 0, 0.7),
                   (osc(f * 0.5, 0.22, 'saw'), 0, 0.5))
        parts.append((decay(lowpass(tone, 1800), 0.09), i * 0.1, 1.0))
    return reverb(mix(*parts), 0.25, 0.2)


def s_expand():
    sec = 0.24
    rise = fade(lowpass(mix(osc(sweep(260, 1040, sec), sec, 'tri'),
                            (osc(sweep(261, 1050, sec), sec, 'saw'), 0, 0.35)), 4000), 0.005, 0.03)
    return reverb(mix((rise, 0, 0.8), (bell(C6, 0.3, 2.5), sec - 0.02, 1.0), (bell(G6, 0.3, 2.0), sec, 0.5)), 0.3, 0.2)


def s_shrink():
    sec = 0.24
    drop = fade(lowpass(mix(osc(sweep(1040, 250, sec), sec, 'tri'),
                            (osc(sweep(1050, 252, sec), sec, 'square', 0.3), 0, 0.3)), 3000), 0.005, 0.03)
    return reverb(mix((drop, 0, 0.8), (thump(200, 90, 0.12), sec - 0.02, 1.0)), 0.25, 0.15)


def s_multi():
    return reverb(mix(arpeggio([E5, G5, C6, E6], 0.045, 0.22, 3.0),
                      (arpeggio([E6, G6, C7], 0.045, 0.2, 2.0), 0.2, 0.4)), 0.3, 0.2)


def s_life():
    return reverb(mix(arpeggio([G5, C6, E6, G6, E6, G6], 0.075, 0.4, 2.8, -5),
                      (pad([C4, E4, G4, C5], 0.8), 0, 0.16), (bell(C7, 0.5, 2.0), 0.45, 0.6)), 0.35, 0.3)


def s_power():
    sec = 0.45
    parts = []
    for note in [C3, G3, C4]:
        f0 = midi(note)
        parts.append((osc(sweep(f0, f0 * 2, sec, 1.5), sec, 'saw'), 0, 0.6))
    body = fade(lowpass(mix(*parts), sweep(300, 5000, sec)), 0.01, 0.08)
    return reverb(mix(body, (bell(C6, 0.3, 3.5), sec - 0.05, 0.9), (bell(G6, 0.3, 3.0), sec - 0.03, 0.6),
                      (thump(150, 50, 0.2), 0, 0.8)), 0.3, 0.25)


def s_tick():
    return mix(decay(osc(midi(C6), 0.05, 'tri'), 0.014), (bell(C6, 0.06, 1.5), 0, 0.5), (click(0.003, 2500, 7), 0, 0.3))


def s_start():
    return reverb(mix(arpeggio([C5, E5, G5, C6], 0.09, 0.4, 2.8, -12), (pad([C4, E4, G4], 0.7), 0, 0.2),
                      (pluck(C3, 0.5), 0, 0.7), (bell(E6, 0.5, 2.0), 0.36, 0.5)), 0.35, 0.35)


def s_clear():
    melody = [(G5, 0.0), (C6, 0.12), (E6, 0.24), (G6, 0.36), (E6, 0.60), (G6, 0.72)]
    parts = [(bell(note, 0.4, 2.8), t, 1.0) for note, t in melody]
    parts += [(bell(note - 12, 0.4, 1.4, 2.0), t, 0.4) for note, t in melody]
    parts += [(bell(C7, 0.8, 3.0), 0.84, 1.0), (bell(E6, 0.8, 2.0), 0.84, 0.6), (bell(G6, 0.8, 2.0), 0.86, 0.6)]
    parts += [(pad([C4, E4, G4], 0.5), 0.0, 0.2), (pad([F4, A4, C5], 0.38), 0.48, 0.2),
              (pad([C4, G4, C5, E5], 0.8), 0.84, 0.24)]
    parts += [(pluck(C3, 0.4), 0.0, 0.7), (pluck(F3, 0.3), 0.48, 0.7), (pluck(C3, 0.6), 0.84, 0.8)]
    return reverb(mix(*parts), 0.35, 0.4)


def s_gameover():
    melody = [(E5, 0.0), (D5, 0.3), (C5, 0.6), (A4, 0.9)]
    parts = [(bell(note, 0.7 if t < 0.9 else 1.1, 2.0, 2.0), t, 1.0) for note, t in melody]
    parts += [(bell(note - 12, 0.6, 1.0, 1.0), t + 0.01, 0.4) for note, t in melody]
    parts += [(pad([A3, C4, E4], 0.62, 1500), 0.0, 0.26), (pad([F3, A3, C4], 0.32, 1500), 0.6, 0.26),
              (pad([45, 52, A3, C4], 1.1, 1200), 0.9, 0.3)]
    parts += [(pluck(45, 0.5), 0.0, 0.6), (pluck(41, 0.4), 0.6, 0.6), (pluck(33, 0.9), 0.9, 0.8)]
    return reverb(mix(*parts), 0.4, 0.4, 1.3, 2500)


def s_win():
    parts = [(bell(note, 0.35, 2.8), i * 0.08, 1.0) for i, note in enumerate([C5, E5, G5, C6, E6, G6, C7])]
    parts += [(pad([C4, E4, G4], 0.72), 0.0, 0.2), (pluck(C3, 0.5), 0.0, 0.7)]
    parts += [(bell(note, 0.4, 2.6), 0.7 + i * 0.1, 1.0) for i, note in enumerate([A5, C6, F6])]
    parts += [(pad([F4, A4, C5], 0.52), 0.7, 0.2), (pluck(F3, 0.4), 0.7, 0.7)]
    parts += [(bell(note, 0.4, 2.6), 1.2 + i * 0.1, 1.0) for i, note in enumerate([B5, D6, G6])]
    parts += [(pad([G4, B4, D5], 0.52), 1.2, 0.2), (pluck(G3, 0.4), 1.2, 0.7)]
    parts += [(bell(note, 1.3, 3.0), 1.7 + i * 0.012, 0.8) for i, note in enumerate([C6, E6, G6, C7])]
    parts += [(pad([C3, G3, C4, E4, G4, C5], 1.5), 1.7, 0.26), (pluck(36, 1.0), 1.7, 0.9)]
    parts += [(bell(note, 0.4, 2.2), 2.05 + i * 0.07, 0.5) for i, note in enumerate([C7, G6, E6, C6, E6, G6, C7])]
    return reverb(mix(*parts), 0.35, 0.45)


def s_move():
    return mix(decay(osc(880, 0.04), 0.012), (click(0.003, 2500, 9), 0, 0.4))


def s_select():
    return reverb(mix(bell(E5, 0.12, 2.2), (bell(B5, 0.25, 2.6), 0.06, 1.0)), 0.25, 0.15)


def s_pause():
    return reverb(mix(bell(G5, 0.12, 1.5, 2.0), (bell(D5, 0.2, 1.5, 2.0), 0.08, 1.0)), 0.2, 0.12)


def s_portal():
    sec = 0.3
    f = sweep(300, 1500, sec * 0.5, 0.7) + sweep(1500, 500, sec * 0.5, 1.2)
    warble = [v * (1 + 0.04 * math.sin(TAU * 38 * i / SR)) for i, v in enumerate(f)]
    tone = fade(mix(osc(warble, sec), (osc([v * 1.5 for v in warble], sec, 'tri'), 0, 0.4)), 0.01, 0.08)
    whoosh = fade(lowpass(highpass(noise(sec, 41), 800), [v * 2.5 for v in f]), 0.02, 0.1)
    return reverb(mix(tone, (whoosh, 0, 0.6)), 0.4, 0.25)


def s_mirror():
    ping = mix(decay(fm(2350, 0.3, 2.41, 2.5, 0.05), 0.07), (decay(osc(3520, 0.3), 0.05), 0, 0.4),
               (click(0.003, 3500, 6), 0, 0.5))
    return reverb(ping, 0.4, 0.25, 0.8, 5000)


def s_regen():
    parts = []
    for i, f0 in enumerate([420, 560, 760]):
        parts.append((decay(osc(sweep(f0, f0 * 1.6, 0.07), 0.07), 0.03, 0.004), i * 0.055, 1.0))
    return reverb(mix(*parts), 0.3, 0.15)


def s_shielded():
    sec = 0.11
    buzz = [a * b for a, b in zip(osc(150, sec, 'square', 0.4), osc(1130, sec))]
    return mix(decay(lowpass(buzz, 2500), 0.035), (decay(osc(1900, 0.06), 0.012), 0, 0.5), (thump(160, 90, 0.06), 0, 0.6))


def s_split():
    sec = 0.16
    up = decay(lowpass(osc(sweep(700, 1300, sec, 0.6), sec, 'saw'), 4000), 0.05)
    down = decay(lowpass(osc(sweep(700, 420, sec, 0.6), sec, 'saw'), 3000), 0.05)
    return reverb(mix(up, down, (click(0.004, 2500, 14), 0, 0.5)), 0.25, 0.12)


def s_card():
    flick = decay(highpass(noise(0.03, 51), 2000), 0.008, 0.0005)
    return reverb(mix((flick, 0, 0.8), (bell(E5, 0.25, 2.4), 0.012, 1.0), (bell(B5, 0.2, 1.5), 0.02, 0.35)), 0.3, 0.2)


def s_synergy():
    run = arpeggio([C6, E6, G6, B6, C7, B6, C7], 0.05, 0.3, 3.0)
    return reverb(mix(run, (pad([C4, E4, G4, B4], 0.8), 0, 0.2), (pluck(C3, 0.5), 0, 0.6),
                      (bell(E6 + 12, 0.5, 2.0), 0.36, 0.5)), 0.4, 0.35)


def s_combo():
    stab = mix(pluck(C4, 0.25), (pluck(G4, 0.25), 0, 0.8), (pluck(C5, 0.25), 0, 0.8), (pluck(E5, 0.25), 0, 0.6))
    return reverb(mix(stab, (bell(C6, 0.25, 3.0), 0, 0.6)), 0.3, 0.2)


def s_gen_down():
    sec = 0.6
    f = sweep(420, 45, sec, 0.8)
    whine = fade(lowpass(mix(osc(f, sec, 'saw'), (osc([v * 1.01 for v in f], sec, 'saw'), 0, 0.7)),
                         sweep(4000, 300, sec)), 0.003, 0.1)
    sparks = [v * (1 if random.Random(i // 60).random() < 0.3 else 0)
              for i, v in enumerate(decay(highpass(noise(sec, 61), 3000), 0.3))]
    return reverb(drive(mix(whine, (sparks, 0, 0.5), (thump(140, 35, 0.3), sec - 0.1, 1.2)), 1.5), 0.3, 0.25)


def s_slowmo():
    sec = 0.45
    f = sweep(900, 180, sec, 0.6)
    tone = mix(osc(f, sec, 'tri'), (osc([v * 2.01 for v in f], sec), 0, 0.3))
    swirl = [v * (0.7 + 0.3 * math.sin(TAU * (26 - 40 * i / SR) * i / SR)) for i, v in enumerate(tone)]
    air = fade(lowpass(noise(sec, 71), sweep(3500, 400, sec)), 0.02, 0.2)
    return reverb(mix(fade(swirl, 0.01, 0.2), (air, 0, 0.35)), 0.45, 0.35, 1.4)


def s_snipe():
    """A sniper's shot: a dry crack, a falling whine, a long tail."""
    sec = 0.5
    crack = decay(highpass(noise(0.05, 81), 2200), 0.012, 0.0003)
    body = decay(lowpass(noise(0.2, 82), sweep(4200, 500, 0.2)), 0.05, 0.0005)
    whine = decay(osc(sweep(2600, 500, sec, 0.45), sec, 'tri'), 0.12, 0.002)
    thud = decay(osc(sweep(190, 60, 0.12), 0.12), 0.05)
    return reverb(drive(mix((crack, 0, 1.0), (body, 0, 0.9), (whine, 0.005, 0.4), (thud, 0, 0.8)), 1.6), 0.4, 0.4, 1.3)


# (name, priority, loudness, function); the order matches the enum in src/sfx.h
SOUNDS = [
    ('BRICK', 1, 0.55, s_brick), ('PADDLE', 1, 0.60, s_paddle), ('WALL', 0, 0.30, s_wall),
    ('HARD', 1, 0.50, s_hard), ('GOLD', 0, 0.40, s_gold), ('EXPLODE', 2, 0.85, s_explode),
    ('SHOT', 1, 0.45, s_shot), ('LAUNCH', 1, 0.50, s_launch), ('CATCH', 1, 0.55, s_catch),
    ('SHIELD', 2, 0.65, s_shield), ('LOST', 3, 0.80, s_lost), ('GOOD', 2, 0.60, s_good),
    ('BAD', 2, 0.60, s_bad), ('EXPAND', 2, 0.60, s_expand), ('SHRINK', 2, 0.60, s_shrink),
    ('MULTI', 2, 0.60, s_multi), ('LIFE', 2, 0.65, s_life), ('POWER', 2, 0.65, s_power),
    ('TICK', 0, 0.40, s_tick), ('START', 3, 0.70, s_start), ('CLEAR', 3, 0.75, s_clear),
    ('GAMEOVER', 3, 0.75, s_gameover), ('WIN', 3, 0.75, s_win), ('MOVE', 0, 0.40, s_move),
    ('SELECT', 2, 0.60, s_select), ('PAUSE', 2, 0.50, s_pause), ('PORTAL', 1, 0.50, s_portal),
    ('MIRROR', 1, 0.45, s_mirror), ('REGEN', 1, 0.45, s_regen), ('SHIELDED', 1, 0.45, s_shielded),
    ('SPLIT', 1, 0.45, s_split), ('CARD', 2, 0.60, s_card), ('SYNERGY', 3, 0.70, s_synergy),
    ('COMBO', 2, 0.65, s_combo), ('GEN_DOWN', 2, 0.80, s_gen_down), ('SLOWMO', 2, 0.60, s_slowmo),
    ('FINALE', 3, 0.90, s_finale), ('SNIPE', 2, 0.70, s_snipe),
]


def render(level, fn):
    random.seed(1)
    x = fn()
    peak = max(abs(v) for v in x) or 1.0
    out = [max(-127, min(127, int(round(v / peak * level * 127)))) for v in x]
    while len(out) > 1 and out[-1] == 0:          # drop trailing silence
        out.pop()
    return out


def main():
    out_dir = sys.argv[1]
    wav_dir = sys.argv[3] if len(sys.argv) > 3 and sys.argv[2] == '--wav' else None
    data, table = [], []
    for name, prio, level, fn in SOUNDS:
        pcm = render(level, fn)
        table.append((len(data), len(pcm), prio, name))
        data += pcm
        while len(data) % 4:
            data.append(0)
        if wav_dir:
            os.makedirs(wav_dir, exist_ok=True)
            with wave.open(os.path.join(wav_dir, name.lower() + '.wav'), 'wb') as w:
                w.setnchannels(1)
                w.setsampwidth(1)
                w.setframerate(SR)
                w.writeframes(bytes(v + 128 for v in pcm))

    c = ['/* generated by tools/synth.py - do not edit */', '#include "snd.h"', '',
         'const s8 snd_data[%d] = {' % len(data)]
    for i in range(0, len(data), 24):
        c.append('    ' + ','.join(str(v) for v in data[i:i + 24]) + ',')
    c += ['};', '', 'const Sound snd_table[SND_COUNT] = {']
    for off, length, prio, name in table:
        c.append('    { %d, %d, %d },   /* %s */' % (off, length, prio, name))
    c += ['};', '', '/* playback step for a transposition of 0..24 semitones, 4.12 fixed point */',
          'const u16 snd_pitch[25] = { %s };' % ', '.join(str(int(round(4096 * 2 ** (k / 12)))) for k in range(25)), '']
    with open(os.path.join(out_dir, 'snd.c'), 'w') as f:
        f.write('\n'.join(c))
    with open(os.path.join(out_dir, 'snd.h'), 'w') as f:
        f.write('''/* generated by tools/synth.py - do not edit */
#ifndef SND_H
#define SND_H
#include "gba.h"
#define SND_RATE %d
#define SND_COUNT %d
typedef struct { u32 offset, length; u8 priority; } Sound;
extern const s8 snd_data[%d];
extern const Sound snd_table[SND_COUNT];
extern const u16 snd_pitch[25];
#endif
''' % (SR, len(SOUNDS), len(data)))
    print('synth: %d sounds, %.1f s, %d KB' % (len(SOUNDS), len(data) / SR, len(data) // 1024))


if __name__ == '__main__':
    main()
