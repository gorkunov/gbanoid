#!/usr/bin/env python3
"""Music for GBANOID: five original synthwave loops, rendered at build time
with the instruments of tools/synth.py and stored as 8-bit PCM. The game
streams one of them under the sound effects (see src/sfx.c).

    music.py OUT_DIR             write OUT_DIR/music.bin, music.s, music.c, music.h
    music.py OUT_DIR --wav DIR   also write each loop to DIR as a .wav to listen to
"""
import math, os, sys, wave
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from synth import *

def svf(x, cutoff, q=0.5):
    """Resonant low-pass (state variable filter); q near 0 rings, 1 is gentle."""
    cut = series(cutoff, len(x)); low = band = 0.0; out = []
    for i, v in enumerate(x):
        f = 2 * math.sin(math.pi * min(cut[i], 2800) / SR)
        low += f * band
        band += f * (v - low - q * band)
        out.append(low)
    return out

def saw_bass(note, sec, bright=1700, q=0.45, grit=1.0):
    f = midi(note)
    raw = mix(osc(f, sec, 'saw'), (osc(f * 1.008, sec, 'saw'), 0, 0.7), (osc(f / 2, sec, 'square', 0.5), 0, 0.5))
    body = svf(raw, sweep(bright, 220, sec, 0.5), q)
    if grit > 1: body = drive(body, grit)
    return fade(decay(body, sec * 0.8, 0.003), 0.002, 0.012)

def supersaw(notes, sec, cutoff=2600, attack=0.004, release=0.04):
    voices = []
    for note in notes:
        f = midi(note)
        for d in (0.993, 1.0, 1.007):
            voices.append((osc(f * d, sec, 'saw'), 0, 0.5))
    return fade(lowpass(lowpass(mix(*voices), cutoff), cutoff), attack, release)

def lead(note, sec, cutoff=4200, vib=0.006):
    f = midi(note); count = n(sec)
    fr = [f * (1 + vib * math.sin(TAU * 5.5 * i / SR) * min(1.0, i / (0.14 * SR))) for i in range(count)]
    raw = mix(osc(fr, sec, 'saw'), (osc([v * 1.006 for v in fr], sec, 'saw'), 0, 0.8), (osc([v * 0.5 for v in fr], sec, 'square', 0.5), 0, 0.3))
    return fade(lowpass(raw, sweep(cutoff, cutoff * 0.5, sec)), 0.006, 0.04)

def kick(punch=1.0):
    return drive(mix(thump(170, 40, 0.18), (click(0.004, 1500, 2), 0, 0.6)), 1.0 + punch)
def gated_snare(length=0.16):
    body = lowpass(highpass(noise(length, 5), 900), 6000)
    gate = [1.0 if i < len(body) - n(0.02) else (len(body) - i) / n(0.02) for i in range(len(body))]
    shaped = [v * g * (0.55 + 0.45 * math.exp(-i / (0.03 * SR))) for i, (v, g) in enumerate(zip(body, gate))]
    return mix(shaped, (decay(osc(sweep(230, 160, 0.09), 0.09), 0.035), 0, 0.8))
def clap():
    burst_ = decay(highpass(noise(0.012, 6), 1300), 0.005, 0.0005)
    return mix(burst_, (burst_, 0.011, 0.9), (burst_, 0.022, 0.8), (decay(highpass(noise(0.14, 7), 1100), 0.045, 0.0005), 0.03, 0.9))
def hat(open_=False):
    return decay(highpass(noise(0.14 if open_ else 0.035, 9), 5200), 0.06 if open_ else 0.011, 0.0005)

def echo(x, delay, feedback=0.45, repeats=4):
    return mix(x, *[(x, delay * (k + 1), feedback ** (k + 1)) for k in range(repeats)])

def pump(x, kicks, depth, release):
    """Sidechain: everything ducks on each kick and swells back."""
    out = list(x); r = n(release)
    for t in kicks:
        o = n(t)
        for i in range(r):
            if o + i < len(out):
                out[o + i] *= 1 - depth * (1 - i / r) ** 2
    return out

def finish(drums, music, kicks, bars, bar, depth=0.6, release=0.22, room=0.16, heat=1.4):
    """Mix down to one seamless loop of signed 8-bit samples."""
    length = n(bars * bar)
    music = pump(mix(*music), kicks, depth, release)
    song = reverb(drive(mix((music, 0, 1.0), (mix(*drums), 0, 1.0)), heat), room, 0.3)
    tail = song[length:]                          # fold the reverb tail into the start
    song = song[:length]
    for i, v in enumerate(tail): song[i] += v
    peak = max(abs(v) for v in song)
    return bytes(max(-127, min(127, int(round(v / peak * 127)))) & 0xFF for v in song)

def drums_4x4(bars, step, snare, fill_bars=()):
    K, S_, H, HO = kick(), snare, hat(), hat(True)
    drums, kicks = [], []
    for b in range(bars):
        for s in range(16):
            t = (b * 16 + s) * step
            if s % 4 == 0: drums.append((K, t, 0.95)); kicks.append(t)
            if s % 8 == 4: drums.append((S_, t, 0.7))
            if s % 4 == 2: drums.append((HO if s == 14 else H, t, 0.32))
            elif b >= 4 and s % 2 == 1: drums.append((H, t, 0.13))
            if b in fill_bars and s >= 12: drums.append((S_, t, 0.3 + 0.1 * (s - 12)))
    return drums, kicks

# ---------------------------------------------------------- A: night drive
def night_drive():
    step = 60.0 / 118 / 4; bar = step * 16
    prog = [(40, [52, 55, 59, 64])] * 2 + [(36, [52, 55, 60, 64])] * 2 + [(45, [52, 57, 60, 64])] * 2 + [(47, [51, 54, 59, 63])] * 2
    melody = [
        [(0, 71, 3), (3, 76, 3), (6, 79, 2), (8, 78, 3), (11, 76, 3), (14, 74, 2)], [(0, 76, 6), (6, 79, 2), (8, 83, 8)],
        [(0, 72, 3), (3, 76, 3), (6, 79, 2), (8, 78, 3), (11, 76, 3), (14, 72, 2)], [(0, 76, 6), (6, 79, 2), (8, 84, 8)],
        [(0, 69, 3), (3, 72, 3), (6, 76, 2), (8, 74, 3), (11, 72, 3), (14, 69, 2)], [(0, 72, 6), (6, 76, 2), (8, 81, 8)],
        [(0, 71, 3), (3, 75, 3), (6, 78, 2), (8, 81, 3), (11, 78, 3), (14, 75, 2)], [(0, 78, 4), (4, 75, 4), (8, 71, 4), (12, 75, 2), (14, 78, 2)],
    ]
    drums, kicks = drums_4x4(16, step, gated_snare(), (7, 15))
    music = []
    for b in range(16):
        root, chord = prog[b % 8]; t0 = b * bar
        for s in range(16):
            music.append((saw_bass(root + (12 if s % 4 == 2 else 0), step * 0.95), t0 + s * step, 0.6))
            if b >= 4:
                tone = chord[s % 4] + (24 if s % 8 >= 4 else 12)
                music.append((echo(bell(tone, 0.14, 2.4), step * 3, 0.4, 2), t0 + s * step, 0.14))
        for s in (0, 6, 12):
            music.append((supersaw(chord, step * 2.6), t0 + s * step, 0.26))
        if b >= 8:
            for pos, note, length in melody[b % 8]:
                music.append((lead(note, length * step * 0.94), t0 + pos * step, 0.4))
    return finish(drums, music, kicks, 16, bar, 0.65, 0.2)

# ------------------------------------------------------------ B: neon haze
def neon_haze():
    step = 60.0 / 96 / 4; bar = step * 16
    prog = [(41, [53, 57, 60, 64])] * 2 + [(43, [55, 59, 62, 64])] * 2 + [(40, [52, 55, 59, 62])] * 2 + [(45, [57, 60, 64, 67])] * 2
    melody = [
        [(0, 81, 8), (8, 79, 4), (12, 76, 4)], [(0, 72, 12), (12, 76, 4)],
        [(0, 74, 8), (8, 76, 4), (12, 79, 4)], [(0, 83, 16)],
        [(0, 79, 8), (8, 76, 4), (12, 74, 4)], [(0, 71, 12), (12, 74, 4)],
        [(0, 76, 8), (8, 72, 4), (12, 76, 4)], [(0, 81, 16)],
    ]
    K, S_, H = kick(0.3), gated_snare(0.22), hat()
    drums, kicks, music = [], [], []
    for b in range(16):
        root, chord = prog[b % 8]; t0 = b * bar
        for s in range(16):
            t = t0 + s * step
            if s in (0, 8, 10): drums.append((K, t, 0.9 if s != 10 else 0.6)); kicks.append(t)
            if s % 8 == 4: drums.append((S_, t, 0.5))
            if s % 2 == 0 and b >= 2: drums.append((H, t, 0.16 if s % 4 else 0.08))
            if b >= 2 and s % 2 == 0:
                tone = chord[(0, 2, 1, 3, 2, 1, 3, 2)[s // 2]] + 12
                music.append((echo(bell(tone, 0.3, 1.8, 2.0), step * 3, 0.5, 3), t, 0.2))
        for s, length in ((0, 9), (10, 5)):
            music.append((saw_bass(root, step * length, 700, 0.8), t0 + s * step, 0.6))
        if b % 2 == 0:
            music.append((supersaw(chord, bar * 2, sweep(700, 2400, bar * 2), 0.25, 0.4), t0, 0.3))
        if b >= 8:
            for pos, note, length in melody[b % 8]:
                music.append((echo(lead(note, length * step * 0.96, 3000, 0.009), step * 3, 0.35, 2), t0 + pos * step, 0.34))
    return finish(drums, music, kicks, 16, bar, 0.75, 0.32, 0.3, 1.1)

# ------------------------------------------------------------------ C: rush
def rush():
    step = 60.0 / 140 / 4; bar = step * 16
    riff = [0, 0, 12, 0, 0, 10, 0, 12, 0, 0, 12, 0, 7, 0, 10, 12]
    prog = [(38, [62, 65, 69])] * 2 + [(34, [58, 62, 65])] * 2 + [(36, [60, 64, 67])] * 2 + [(33, [57, 61, 64])] * 2
    lines = {38: (74, [0, 3, 7, 12, 10, 7, 3]), 34: (70, [0, 4, 7, 12, 11, 7, 4]), 36: (72, [0, 4, 7, 12, 10, 7, 4]), 33: (69, [0, 4, 7, 12, 10, 7, 4])}
    drums, kicks = drums_4x4(16, step, clap(), (7, 15))
    H = hat()
    music = []
    for b in range(16):
        root, chord = prog[b % 8]; t0 = b * bar
        base, deg = lines[root]
        for s in range(16):
            t = t0 + s * step
            music.append((saw_bass(root + riff[s], step * 0.9, 2400, 0.3, 2.5), t, 0.55))
            if s % 2 == 1: drums.append((H, t, 0.1))
            if b >= 4:                                         # an acid line: the filter opens and closes over four bars
                phase = ((b % 4) * 16 + s) / 64.0
                cut = 500 + 2100 * math.sin(math.pi * phase) ** 2
                tone = chord[(0, 2, 1, 2)[s % 4]] + 12
                music.append((decay(svf(osc(midi(tone), step * 0.9, 'saw'), cut, 0.18), 0.05), t, 0.3))
        for s in (2, 6, 10, 14):
            music.append((supersaw(chord, step * 1.4, 3000), t0 + s * step, 0.24))
        if b >= 8:
            if b % 2 == 0:
                pattern = [(0, 0, 2), (2, 1, 2), (4, 2, 2), (6, 3, 2), (8, 4, 3), (11, 5, 3), (14, 6, 2)]
            else:
                pattern = [(0, 5, 4), (4, 6, 4), (8, 0, 6), (14, 6, 2)]
            for pos, d, length in pattern:
                music.append((lead(base + deg[d], length * step * 0.85, 5000, 0.004), t0 + pos * step, 0.36))
    return finish(drums, music, kicks, 16, bar, 0.5, 0.14, 0.12, 2.0)

def riser(sec):
    x = lowpass(highpass(noise(sec, 33), 1500), sweep(900, 7000, sec, 2.0))
    return [v * (i / len(x)) ** 2 for i, v in enumerate(x)]

def tom(f):
    return decay(osc(sweep(f * 1.5, f, 0.16), 0.16), 0.07)

# ------------------------------------------------------------------ D: pulse
def pulse():
    step = 60.0 / 126 / 4; bar = step * 16
    riff = [0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 10, 7]
    roots = [41, 41, 41, 41, 41, 41, 37, 39]
    drums, kicks = drums_4x4(16, step, clap(), ())
    H = hat()
    music = []
    for b in range(16):
        root = roots[b % 8]; t0 = b * bar
        bright = 420 + 2300 * ((b % 8) / 7.0) ** 1.5             # the filter creeps open over eight bars
        for s in range(16):
            t = t0 + s * step
            music.append((saw_bass(root + riff[s], step * 0.92, bright, 0.3, 3.0), t, 0.6 if s % 4 else 0.45))
            drums.append((H, t, 0.2 if s % 4 == 2 else 0.07))
        if b >= 4:
            chord = [root + 12, root + 15, root + 19]
            for s in (3, 11):
                music.append((echo(supersaw(chord, step * 1.2, 2600), step * 3, 0.45, 3), t0 + s * step, 0.2))
        if b >= 8:
            top = root + 43
            for pos, note in ((0, top), (6, top - 4), (8, top), (14, top + 3)):
                music.append((echo(bell(note, 0.22, 3.0), step * 3, 0.5, 3), t0 + pos * step, 0.2))
        if b % 8 == 7:
            music.append((riser(bar), t0, 0.5))
    return finish(drums, music, kicks, 16, bar, 0.72, 0.2, 0.14, 2.2)

# ----------------------------------------------------------------- E: outrun
def outrun():
    step = 60.0 / 112 / 4; bar = step * 16
    prog = [(38, [62, 65, 69])] * 2 + [(34, [58, 62, 65])] * 2 + [(41, [57, 60, 65])] * 2 + [(36, [55, 60, 64])] * 2
    melody = [
        [(0, 69, 4), (4, 74, 4), (8, 77, 6), (14, 76, 2)], [(0, 74, 8), (8, 72, 4), (12, 69, 4)],
        [(0, 70, 4), (4, 74, 4), (8, 77, 6), (14, 79, 2)], [(0, 77, 10), (10, 74, 2), (12, 72, 4)],
        [(0, 72, 4), (4, 77, 4), (8, 81, 6), (14, 79, 2)], [(0, 77, 8), (8, 76, 4), (12, 72, 4)],
        [(0, 76, 4), (4, 79, 4), (8, 84, 6), (14, 83, 2)], [(0, 79, 6), (6, 76, 2), (8, 72, 4), (12, 76, 2), (14, 79, 2)],
    ]
    drums, kicks = drums_4x4(16, step, gated_snare(0.2), ())
    music = []
    for b in range(16):
        root, chord = prog[b % 8]; t0 = b * bar
        for s in range(16):
            t = t0 + s * step
            if s % 2 == 0:
                music.append((saw_bass(root + (12 if s % 4 == 2 else 0), step * 1.8, 1500, 0.5), t, 0.6))
            elif s == 15:
                music.append((saw_bass(root + 12, step * 0.9, 1500, 0.5), t, 0.5))
            if b >= 2:
                k = (0, 1, 2, 3, 4, 5, 4, 3)[s % 8]
                tone = chord[k % 3] + 12 * (1 + k // 3)
                music.append((echo(bell(tone, 0.15, 2.6), step * 3, 0.4, 2), t, 0.15))
        if b % 2 == 0:
            music.append((supersaw(chord + [chord[0] + 12], bar * 2, 2200, 0.02, 0.3), t0, 0.2))
        if b >= 8:
            for pos, note, length in melody[b % 8]:
                music.append((echo(lead(note, length * step * 0.95, 4500, 0.008), step * 3, 0.3, 2), t0 + pos * step, 0.4))
        if b % 8 == 7:                                           # tom fill
            for s, f in ((12, 220), (13, 180), (14, 150), (15, 120)):
                drums.append((tom(f), t0 + s * step, 0.7))
    return finish(drums, music, kicks, 16, bar, 0.55, 0.22, 0.2, 1.3)


# the order here is the order of the MUS_ constants
TRACKS = [('NEON', neon_haze), ('DRIVE', night_drive), ('PULSE', pulse), ('OUTRUN', outrun), ('RUSH', rush)]

def render_track(i):
    return TRACKS[i][1]()

def main():
    out_dir = sys.argv[1]
    wav_dir = sys.argv[3] if len(sys.argv) > 3 and sys.argv[2] == '--wav' else None
    with Pool() as pool:
        loops = pool.map(render_track, range(len(TRACKS)))
    blob, table = b'', []
    for (name, _), pcm in zip(TRACKS, loops):
        table.append((name, len(blob), len(pcm)))
        blob += pcm + b'\0' * (-len(pcm) % 4)
        if wav_dir:
            os.makedirs(wav_dir, exist_ok=True)
            with wave.open(os.path.join(wav_dir, 'music_%s.wav' % name.lower()), 'wb') as w:
                w.setnchannels(1); w.setsampwidth(1); w.setframerate(SR)
                w.writeframes(bytes((b + 128) & 0xFF for b in pcm))
    with open(os.path.join(out_dir, 'music.bin'), 'wb') as f:
        f.write(blob)
    with open(os.path.join(out_dir, 'music.s'), 'w') as f:
        f.write('@ generated by tools/music.py - do not edit\n    .section .rodata.music, "a"\n    .balign 4\n'
                '    .global mus_data\nmus_data:\n    .incbin "%s"\n' % os.path.join(out_dir, 'music.bin'))
    with open(os.path.join(out_dir, 'music.c'), 'w') as f:
        f.write('/* generated by tools/music.py - do not edit */\n#include "music.h"\n\n'
                'const Track mus_table[MUS_COUNT] = {\n' +
                ''.join('    { %d, %d },    /* %s: %.1f s */\n' % (o, l, nm, l / SR) for nm, o, l in table) + '};\n')
    with open(os.path.join(out_dir, 'music.h'), 'w') as f:
        f.write('/* generated by tools/music.py - do not edit */\n#ifndef MUSIC_H\n#define MUSIC_H\n#include "gba.h"\n\n'
                'enum { ' + ', '.join('MUS_' + nm for nm, _, _ in table) + ', MUS_COUNT };\n\n'
                'typedef struct { u32 offset, length; } Track;     /* in samples */\n'
                'extern const Track mus_table[MUS_COUNT];\nextern const s8 mus_data[];\n\n#endif\n')
    print('music: %d loops, %.1f s, %d KB' % (len(table), len(blob) / SR, len(blob) // 1024))

if __name__ == '__main__':
    main()
