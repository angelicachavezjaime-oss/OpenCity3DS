# Text system

`source/ui/text.c` draws text with four anti-aliased bitmap fonts, plus the 3DS system
font as a guaranteed fallback.

| Font id | Family (SIL OFL 1.1) | Native size | Use |
|---|---|---|---|
| `FONT_DISPLAY` | Bebas Neue | 48 px, with glow atlas | titles, banners, loading |
| `FONT_UI` | Lato Bold | 14 px | menus, body text, subtitles |
| `FONT_SMALL` | Lato Bold | 11 px | hints, dense lists |
| `FONT_HUD` | Barlow Condensed SemiBold | 24 px | cash, timers, speed |
| `FONT_SYSTEM` | 3DS shared font | – | fallback |

## How it works
* `tools/gen_fonts.py` renders the TTFs (in `tools/fonts/`, with their OFL licences) into
  8-bit alpha atlases. It also adds a blurred glow copy for the display font, reads the
  GPOS kerning pairs, RLE-compresses everything and writes `source/ui/font_data.c`. The
  generated file is committed, so builds need neither Pillow nor the TTFs.
  Run `make fonts` after changing a font.
* At start-up, `text_init()` decodes each atlas, swizzles it into the PICA tiled layout
  (8×8 tiles, Morton order, rows bottom-up) and uploads it as an RGBA8 texture with every
  channel set to the glyph coverage.
* **Self-test.** Right after that, and once more after the first 3D frame, the engine draws
  a test glyph four ways (RGBA8 + solid tint, RGBA8 + multiply tint, A8 + solid tint, system
  font) into small off-screen textures, copies the pixels back and counts them. It keeps the
  first way that really produced pixels and logs every count (`text probe (...)` lines in
  `log.txt`). If none works, a diagnostic strip appears on the bottom screen (it can also be
  shown any time by holding L + R + Y).
* The 2D layer restores standard alpha blending before every pass (`ui_prepare()`); the 3D
  pass draws opaque, and citro2d never sets blending itself.
* Each glyph is a citro2d image with its own 4-corner tint. That's what makes gradients,
  per-letter alpha, wave, shake and typewriter effects cheap.
* If a font texture can't be created, the font is marked failed. Its text falls back to
  `FONT_UI`, then to the system font. The log notes it, and the Text Lab shows it in red.
* Stats (glyphs per frame, peak, system-buffer peak, fallbacks) are written to
  `sdmc:/3ds/OpenCity3DS/log.txt` on exit.

## Examples
```c
// 1. plain label
TextStyle s = text_style(FONT_UI, 15, UIC(0xFFFFFF, 255));
text_draw(10, 10, &s, "Hello, Port Vesper");

// 2. centered title with a shadow
TextStyle t = text_style(FONT_DISPLAY, 40, UIC(0xFFD060, 255));
t.flags = TX_SHADOW; t.align = TA_CENTER;
text_draw(200, 20, &t, "MISSION PASSED");

// 3. gradient + outline + glow
t.flags = TX_GRADIENT | TX_OUTLINE | TX_GLOW;
t.color2 = UIC(0xFF6020, 255); t.outline = UIC(0x200A30, 255); t.glow = UIC(0xFF50A0, 150);
text_draw(200, 60, &t, "OPEN CITY");

// 4. word-wrapped paragraph
TextStyle p = text_style(FONT_UI, 15, UIC(0xE0E4FF, 255));
p.flags = TX_WRAP; p.maxW = 300;
text_draw(10, 100, &p, long_text);

// 5. typewriter reveal (characters shown = time * speed)
p.reveal = age * 45.0f;
text_draw(10, 140, &p, "Lenny: Kid, you're late.");

// 6. rich text: colour tags, wavy/shaky words, button icons
TextStyle r = text_style(FONT_UI, 15, UIC(0xFFFFFF, 255));
r.flags = TX_RICH; r.t = clock;
text_draw(10, 170, &r, "Press [A] to enter. [color=#FFCC00]$500[/color] [wave]bonus[/wave]!");

// 7. fast numbers (cash, speed) with thousands separators
TextStyle h = text_style(FONT_HUD, 26, UIC(0x70FF90, 255));
h.align = TA_RIGHT;
text_number(394, 0, &h, "$", g.pl.cash, true);

// 8. single line cut with "..." to fit a box
p.flags = TX_ELLIPSIS; p.maxW = 120;
text_draw(10, 200, &p, "A very long vehicle name that will not fit");

// 9. scrolling marquee for long titles
text_marquee(10, 220, 180, &p, "MISSION 10: Harbor Lights - take back the harbor", clock);

// 10. kinetic title: letters rise in one by one with overshoot
kinetic_text(200, 90, &t, "PORT VESPER", age, 0.06f, 0.45f, KT_RISE, -10000);
```

## Options
* **Text size** (Options → Text size: Small / Normal / Large) scales every style except
  those flagged `TX_NOSCALE`, which are fixed-layout titles.
* **Localization:** all boot, loading and title strings are in `ui/strings.h`
  (`STRING_LIST`). `strings_load("es")` reads `romfs:/lang/es.txt` or
  `sdmc:/3ds/OpenCity3DS/lang/es.txt`, one `KEY=Text` per line in UTF-8. Missing keys
  stay in English. Fonts cover ASCII + Latin-1, plus ‘ ’ “ ” – — … • € and arrows.

## Text Lab
Open it from the debug menu (L + R + SELECT → "Text lab"). Its pages are: glyph set, fonts
at three sizes, effects, paragraphs on dark and bright backgrounds, and a 3D-depth test
with a 500-glyph stress test (shows CPU ms). It also lists any font fallbacks.
L/R switch pages, Y switches font, B goes back.
