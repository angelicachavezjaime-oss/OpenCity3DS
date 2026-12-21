#!/usr/bin/env python3
"""Open City 3DS - bitmap font generator.

Renders SIL OFL fonts (tools/fonts/*) into anti-aliased 8-bit alpha glyph
atlases, measures metrics and GPOS kerning, RLE-compresses everything and
writes source/ui/font_data.c + font_data.h. The generated files are committed,
so a normal build needs neither the TTFs nor Pillow; run `make fonts` (or this
script) after changing a font.

Requirements: Python 3, Pillow, fontTools  (pip install pillow fonttools)

Fonts (all SIL Open Font License 1.1, license texts next to the TTFs):
  display  Bebas Neue (Dharma Type)            titles, loading, banners
  ui       Lato Bold (Lukasz Dziedzic)          menus and body text
  small    Lato Bold at a smaller size          dense UI, hints
  hud      Barlow Condensed SemiBold (J. Tran)  HUD numbers, timers, speed
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageChops
from fontTools.ttLib import TTFont

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
OUT_C = os.path.join(ROOT, "source", "ui", "font_data.c")
OUT_H = os.path.join(ROOT, "source", "ui", "font_data.h")

ASCII = list(range(32, 127))
LATIN1 = list(range(160, 256))
EXTRA = [0x2026, 0x2022, 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x20AC, 0x2190, 0x2191, 0x2192, 0x2193]

FONTS = [
    # id        family                       ttf (relative to tools/fonts)                      px  charset                 pad glow
    ("display", "Bebas Neue",                "bebasneue/BebasNeue-Regular.ttf",                  48, ASCII,                  6,  True),
    ("ui",      "Lato Bold",                 "lato/Lato-Bold.ttf",                               14, ASCII + LATIN1 + EXTRA, 1,  False),
    ("small",   "Lato Bold",                 "lato/Lato-Bold.ttf",                               11, ASCII + LATIN1 + EXTRA, 1,  False),
    ("hud",     "Barlow Condensed SemiBold", "barlowcondensed/BarlowCondensed-SemiBold.ttf",     24, ASCII,                  1,  False),
]
LICENSE = "SIL Open Font License 1.1"


def render_glyph(font, ch, pad):
    """Tight anti-aliased bitmap of one character, plus its bbox offsets."""
    l, t, r, b = font.getbbox(ch)
    w, h = max(1, r - l), max(1, b - t)
    img = Image.new("L", (w + pad * 2, h + pad * 2), 0)
    ImageDraw.Draw(img).text((pad - l, pad - t), ch, font=font, fill=255)
    return img, l, t


def is_missing(font, ch, notdef):
    img, _, _ = render_glyph(font, ch, 0)
    return ch != " " and img.tobytes() == notdef.tobytes() and img.size == notdef.size


def pack(sizes, aw, ah):
    """Shelf packer. sizes: list of (w, h). Returns positions or None."""
    order = sorted(range(len(sizes)), key=lambda i: -sizes[i][1])
    pos = [None] * len(sizes)
    x = y = shelf = 0
    for i in order:
        w, h = sizes[i]
        if x + w > aw:
            x = 0
            y += shelf
            shelf = 0
        if y + h > ah or w > aw:
            return None
        pos[i] = (x, y)
        x += w
        shelf = max(shelf, h)
    return pos


def rle(data):
    """PackBits-like: c < 128 -> c+1 literal bytes follow; c >= 128 -> next byte repeated c-125 times (3..130)."""
    out = bytearray()
    i, n = 0, len(data)
    lit = bytearray()
    def flush():
        nonlocal lit
        while lit:
            chunk = lit[:128]
            out.append(len(chunk) - 1)
            out.extend(chunk)
            lit = lit[128:]
    while i < n:
        j = i
        while j < n and data[j] == data[i] and j - i < 130:
            j += 1
        run = j - i
        if run >= 3:
            flush()
            out.append(run + 125)
            out.append(data[i])
            i = j
        else:
            lit.extend(data[i:i + run])
            i += run
    flush()
    return bytes(out)


def unrle(blob, size):
    out = bytearray()
    i = 0
    while i < len(blob):
        c = blob[i]; i += 1
        if c < 128:
            out.extend(blob[i:i + c + 1]); i += c + 1
        else:
            out.extend(bytes([blob[i]]) * (c - 125)); i += 1
    assert len(out) == size, (len(out), size)
    return bytes(out)


def gpos_kerning(path, codes, px):
    """Pair kerning (in pixels) from GPOS PairPos lookups and the legacy kern table."""
    tt = TTFont(path)
    upem = tt["head"].unitsPerEm
    cmap = tt.getBestCmap()
    names = {cmap[c]: c for c in codes if c in cmap}
    pairs = {}
    if "GPOS" in tt:
        for lookup in tt["GPOS"].table.LookupList.Lookup:
            for st in lookup.SubTable:
                if lookup.LookupType == 9:
                    st = st.ExtSubTable
                    if st.LookupType != 2:
                        continue
                elif lookup.LookupType != 2:
                    continue
                cov = st.Coverage.glyphs
                if st.Format == 1:
                    for gi, first in enumerate(cov):
                        if first not in names:
                            continue
                        for rec in st.PairSet[gi].PairValueRecord:
                            if rec.SecondGlyph in names and rec.Value1 is not None:
                                adv = getattr(rec.Value1, "XAdvance", 0) or 0
                                pairs.setdefault((names[first], names[rec.SecondGlyph]), adv)
                elif st.Format == 2:
                    cd1 = st.ClassDef1.classDefs if st.ClassDef1 else {}
                    cd2 = st.ClassDef2.classDefs if st.ClassDef2 else {}
                    for first in cov:
                        if first not in names:
                            continue
                        c1 = cd1.get(first, 0)
                        for second, code2 in names.items():
                            c2 = cd2.get(second, 0)
                            rec = st.Class1Record[c1].Class2Record[c2]
                            adv = getattr(rec.Value1, "XAdvance", 0) if rec.Value1 is not None else 0
                            if adv:
                                pairs.setdefault((names[first], code2), adv)
    if "kern" in tt:
        for sub in tt["kern"].kernTables:
            for (a, b), v in sub.kernTable.items():
                if a in names and b in names:
                    pairs.setdefault((names[a], names[b]), v)
    out = []
    for (a, b), v in pairs.items():
        k = round(v * px / upem)
        if k != 0 and a < 128 and b < 128:
            out.append((a, b, max(-127, min(127, k))))
    return sorted(out)


def c_bytes(name, blob):
    lines = []
    for i in range(0, len(blob), 24):
        lines.append("    " + ",".join(str(b) for b in blob[i:i + 24]) + ",")
    return "static const u8 %s[%d] = {\n%s\n};\n" % (name, len(blob), "\n".join(lines))


def main():
    fontdir = os.path.join(ROOT, "tools", "fonts")
    parts = []
    tables = []
    report = []
    for fid, family, rel, px, charset, pad, glow in FONTS:
        path = os.path.join(fontdir, rel)
        font = ImageFont.truetype(path, px)
        ascent, descent = font.getmetrics()
        notdef, _, _ = render_glyph(font, "", 0)
        glyphs = []
        for code in charset:
            ch = chr(code)
            if code != 32 and is_missing(font, ch, notdef):
                continue
            img, l, t = render_glyph(font, ch, pad)
            if code == 32:
                img = Image.new("L", (1, 1), 0)
            glyphs.append({"code": code, "img": img, "xoff": l - pad, "yoff": t - pad,
                           "adv8": int(round(font.getlength(ch) * 8))})
        sizes = [(g["img"].size[0] + 1, g["img"].size[1] + 1) for g in glyphs]
        for aw, ah in [(128, 128), (256, 128), (256, 256), (512, 256), (512, 512), (1024, 512)]:
            pos = pack(sizes, aw, ah)
            if pos:
                break
        else:
            sys.exit("font %s does not fit in 1024x512" % fid)
        atlas = Image.new("L", (aw, ah), 0)
        for g, p in zip(glyphs, pos):
            g["x"], g["y"] = p
            atlas.paste(g["img"], p)
        raw = atlas.tobytes()
        blob = rle(raw)
        assert unrle(blob, aw * ah) == raw
        glowBlob = None
        if glow:
            gl = atlas.filter(ImageFilter.GaussianBlur(3.0))
            gl = gl.point(lambda v: min(255, int(v * 2.2)))
            glowBlob = rle(gl.tobytes())
            assert unrle(glowBlob, aw * ah) == gl.tobytes()
            atlas_preview = Image.merge("RGB", (gl, atlas, ImageChops.lighter(gl, atlas)))
        else:
            atlas_preview = atlas
        os.makedirs(os.path.join(ROOT, "tools", "fonts", "preview"), exist_ok=True)
        atlas_preview.save(os.path.join(ROOT, "tools", "fonts", "preview", fid + ".png"))
        kern = gpos_kerning(path, [g["code"] for g in glyphs], px)

        # ---- C tables
        rows = []
        for g in sorted(glyphs, key=lambda g: g["code"]):
            w, h = g["img"].size
            rows.append("    { %d, %d, %d, %d, %d, %d, %d, %d }," % (g["code"], g["x"], g["y"], w, h, g["xoff"], g["yoff"], g["adv8"]))
        parts.append("static const FontGlyph font_%s_glyphs[%d] = {\n%s\n};\n" % (fid, len(rows), "\n".join(rows)))
        if kern:
            krows = ["    { %d, %d, %d }," % k for k in kern]
            parts.append("static const FontKern font_%s_kern[%d] = {\n%s\n};\n" % (fid, len(krows), "\n".join(krows)))
        parts.append(c_bytes("font_%s_rle" % fid, blob))
        if glowBlob:
            parts.append(c_bytes("font_%s_glow_rle" % fid, glowBlob))
        tables.append('    { "%s", "%s", "%s", %d, %d, %d, %d, %d, %d, %d, %d, font_%s_glyphs, %d, %s, font_%s_rle, %d, %s, %d },'
                      % (fid, family, LICENSE, px, ascent, descent, ascent + descent, pad, aw, ah, len(glyphs), fid,
                         len(kern), ("font_%s_kern" % fid) if kern else "NULL", fid, len(blob),
                         ("font_%s_glow_rle" % fid) if glowBlob else "NULL", len(glowBlob) if glowBlob else 0))
        report.append("%-8s %-26s %2dpx  %3d glyphs  atlas %4dx%-4d  rle %6d B (raw %6d)  kern pairs %4d%s"
                      % (fid, family, px, len(glyphs), aw, ah, len(blob), aw * ah, len(kern), "  +glow" if glow else ""))

    with open(OUT_H, "w") as f:
        f.write("""// font_data.h - GENERATED by tools/gen_fonts.py. Do not edit by hand.
// Bitmap fonts rendered from SIL OFL 1.1 fonts (see tools/fonts/*/OFL.txt).
#pragma once
#include <3ds/types.h>

typedef struct { u16 code, x, y; u8 w, h; s8 xoff, yoff; u16 adv8; } FontGlyph;   // adv8 = advance * 8
typedef struct { u16 a, b; s8 k; } FontKern;
typedef struct {
    const char* id;
    const char* family;
    const char* license;
    u8  size, ascent, descent, lineH, pad;
    u16 atlasW, atlasH;
    u16 nGlyphs;
    const FontGlyph* glyphs;   // sorted by code
    u16 nKern;
    const FontKern* kern;      // sorted by (a, b)
    const u8* rle;             // atlas, 8-bit alpha, top-down rows, RLE compressed
    u32 rleLen;
    const u8* glowRle;         // blurred copy (same layout) or NULL
    u32 glowRleLen;
} FontData;

enum { FONTDATA_DISPLAY, FONTDATA_UI, FONTDATA_SMALL, FONTDATA_HUD, FONTDATA_COUNT };
extern const FontData g_fontData[FONTDATA_COUNT];
""")
    with open(OUT_C, "w") as f:
        f.write("// font_data.c - GENERATED by tools/gen_fonts.py. Do not edit by hand.\n")
        f.write("// Fonts: Bebas Neue, Lato, Barlow Condensed - all SIL Open Font License 1.1.\n")
        f.write('#include "ui/font_data.h"\n#include <stddef.h>\n\n')
        f.write("\n".join(parts))
        f.write("\nconst FontData g_fontData[FONTDATA_COUNT] = {\n%s\n};\n" % "\n".join(tables))
    print("\n".join(report))
    print("wrote", os.path.relpath(OUT_C, ROOT), os.path.getsize(OUT_C) // 1024, "KB")


if __name__ == "__main__":
    main()
