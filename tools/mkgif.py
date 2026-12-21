#!/usr/bin/env python3
"""Turns raw frames recorded by the harness ("rec FILE N") into an animated GIF.

    mkgif.py frames.rgb out.gif [scale] [delay_cs]
"""
import struct
import sys

W, H = 240, 160


def lzw(indices):
    """GIF LZW with 8-bit symbols; returns the packed code stream."""
    CLEAR, END = 256, 257
    out = bytearray()
    acc = bits = 0
    table = {}
    nxt, size = 258, 9
    acc |= CLEAR << bits; bits += size
    prefix = indices[0]
    for k in indices[1:]:
        key = (prefix << 8) | k
        code = table.get(key)
        if code is not None:
            prefix = code
            continue
        acc |= prefix << bits; bits += size
        while bits >= 8:
            out.append(acc & 255); acc >>= 8; bits -= 8
        if nxt < 4096:
            table[key] = nxt
            if nxt == 1 << size:
                size += 1
            nxt += 1
        else:
            acc |= CLEAR << bits; bits += size
            table = {}
            nxt, size = 258, 9
        prefix = k
    acc |= prefix << bits; bits += size
    acc |= END << bits; bits += size
    while bits > 0:
        out.append(acc & 255); acc >>= 8; bits -= 8
    return bytes(out)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    scale = int(sys.argv[3]) if len(sys.argv) > 3 else 2
    delay = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    raw = open(src, 'rb').read()
    n = len(raw) // (W * H * 3)
    out = bytearray(b'GIF89a' + struct.pack('<HHBBB', W * scale, H * scale, 0x70, 0, 0))
    out += b'\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00'          # loop forever
    for f in range(n):
        fr = raw[f * W * H * 3:(f + 1) * W * H * 3]
        pal, idx = {}, bytearray(W * H)
        for i in range(W * H):
            c = fr[i * 3:i * 3 + 3]
            v = pal.get(c)
            if v is None:
                if len(pal) == 256:                     # too many colours: nearest so far
                    v = min(pal.items(), key=lambda kv: sum((a - b) ** 2 for a, b in zip(kv[0], c)))[1]
                else:
                    v = pal[c] = len(pal)
            idx[i] = v
        big = bytearray()
        for y in range(H):
            row = idx[y * W:(y + 1) * W]
            wide = bytes(b for p in row for b in (p,) * scale)
            big += wide * scale
        table = bytearray(768)
        for c, v in pal.items():
            table[v * 3:v * 3 + 3] = c
        out += b'\x21\xF9\x04\x04' + struct.pack('<H', delay) + b'\x00\x00'
        out += b'\x2C' + struct.pack('<HHHHB', 0, 0, W * scale, H * scale, 0x87) + table
        data = lzw(big)
        out += b'\x08'
        for i in range(0, len(data), 255):
            chunk = data[i:i + 255]
            out += bytes([len(chunk)]) + chunk
        out += b'\x00'
    out += b'\x3B'
    open(dst, 'wb').write(out)
    print('mkgif: %d frames, %.1f MB -> %s' % (n, len(out) / 1e6, dst))


if __name__ == '__main__':
    main()
