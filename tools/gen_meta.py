#!/usr/bin/env python3
"""Procedurally generates the OpenCity3DS icon (48x48), banner (256x128) and
banner jingle (WAV). Pure Python 3 standard library - no Pillow/numpy needed.
All output is original and generated from code (no external assets)."""
import math, os, struct, wave, zlib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "meta")


def write_png(path, w, h, px):
    raw = b"".join(b"\x00" + bytes(c for p in px[y * w:(y + 1) * w] for c in p) for y in range(h))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


class Rng:  # deterministic LCG so output is identical every run
    def __init__(self, s):
        self.s = s

    def next(self, n):
        self.s = (self.s * 1103515245 + 12345) & 0x7FFFFFFF
        return self.s % n


def city_scene(w, h, seed):
    px = [(0, 0, 0, 255)] * (w * h)
    top, bot = (255, 120, 60), (90, 40, 140)  # sunset sky
    for y in range(h):
        c = lerp(top, bot, y / (h - 1))
        for x in range(w):
            px[y * w + x] = c + (255,)
    # sun
    cx, cy, r = w * 0.70, h * 0.45, h * 0.22
    for y in range(h):
        for x in range(w):
            if (x - cx) ** 2 + (y - cy) ** 2 < r * r:
                px[y * w + x] = (255, 220, 90, 255)
    # skyline
    rng = Rng(seed)
    x = 0
    while x < w:
        bw = 3 + rng.next(max(3, w // 8))
        bh = int(h * (0.25 + rng.next(50) / 100.0))
        col = (30 + rng.next(30), 20 + rng.next(20), 60 + rng.next(40))
        for yy in range(h - bh, h):
            for xx in range(x, min(w, x + bw)):
                lit = (xx - x) % 3 == 1 and (yy - (h - bh)) % 4 == 2 and rng.next(3) == 0
                px[yy * w + xx] = ((255, 230, 120) if lit else col) + (255,)
        x += bw + rng.next(2)
    # sea strip
    for y in range(int(h * 0.9), h):
        for x in range(w):
            px[y * w + x] = (20, 90 + (x * 7 + y * 3) % 30, 150, 255)
    return px


FONT = {  # 5x7 original pixel font, only the glyphs we need
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "N": ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    "C": ["01111", "10000", "10000", "10000", "10000", "10000", "01111"],
    "I": ["11111", "00100", "00100", "00100", "00100", "00100", "11111"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "Y": ["10001", "10001", "01010", "00100", "00100", "00100", "00100"],
    "3": ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
    "D": ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    " ": ["00000"] * 7,
}


def draw_text(px, w, text, x0, y0, s, col, shadow=(0, 0, 0, 255)):
    for off, c in ((2, shadow), (0, col)):
        x = x0
        for ch in text:
            g = FONT[ch]
            for gy, row in enumerate(g):
                for gx, bit in enumerate(row):
                    if bit == "1":
                        for dy in range(s):
                            for dx in range(s):
                                X, Y = x + gx * s + dx + off, y0 + gy * s + dy + off
                                if 0 <= X < w and 0 <= Y * w < len(px):
                                    px[Y * w + X] = c
            x += 6 * s


def write_jingle(path, rate=22050):
    notes = [(69, 0.18), (72, 0.18), (76, 0.18), (81, 0.40), (79, 0.18), (81, 0.80)]  # original motif
    out = []
    for midi, dur in notes:
        f = 440.0 * 2 ** ((midi - 69) / 12)
        n = int(dur * rate)
        for i in range(n):
            t = i / rate
            sq = 1.0 if (t * f) % 1.0 < 0.25 else -1.0      # 25% pulse lead
            bass = 1.0 if (t * f / 4) % 1.0 < 0.5 else -1.0  # square bass 2 octaves down
            env = min(1.0, i / 200.0) * (1.0 - i / n) ** 0.5
            out.append(int(9000 * env * (0.7 * sq + 0.3 * bass)))
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(rate)
        wf.writeframes(b"".join(struct.pack("<h", s) for s in out))


def main():
    os.makedirs(ROOT, exist_ok=True)
    icon = city_scene(48, 48, 7)
    write_png(os.path.join(ROOT, "icon.png"), 48, 48, icon)
    ban = city_scene(256, 128, 42)
    draw_text(ban, 256, "OPEN CITY", 26, 18, 4, (255, 255, 255, 255))
    draw_text(ban, 256, "3DS", 92, 56, 4, (255, 230, 90, 255))
    write_png(os.path.join(ROOT, "banner.png"), 256, 128, ban)
    write_jingle(os.path.join(ROOT, "banner.wav"))
    print("wrote meta/icon.png, meta/banner.png, meta/banner.wav")


if __name__ == "__main__":
    main()
