# Map, places and GPS (milestone M-A)

## 1.1 Diagnosis of the old map (before M-A)

| # | Check | Result | Where (old code) | Finding |
|---|---|---|---|---|
| 1 | Map render target / 1024 px texture limit | PASS (N/A) | `ui/minimap.c:105-119` | The map was never a texture: it drew one flat-colored rectangle per city cell, so no size limit was involved. |
| 2 | World-to-map transform and scale | PASS | `ui/minimap.c:20-30, 193` | The math was right (+x is west, north up). |
| 3 | Camera bounds / clamping / zoom range | **FAIL** | `ui/menus.c:27, 53, 692-698` | The map opened centered on the player at "zoom 1", which only fits the island **vertically and only when centered**. Zoom could not go lower, nothing clamped or recentered, so from most spots half the city sat off-screen. |
| 4 | Viewport / scissor | **FAIL** | `ui/menus.c:726-730`, `menus_draw_top` | The map lived in a 268 x 232 box on the **bottom** screen; the 400 x 240 top screen showed only a dimmed game with the word "Port Vesper". |
| 5 | Culling of icons outside a radius | PASS | `ui/minimap.c:89-103` | Off-screen markers were skipped correctly. |
| 6 | Hard-coded marker limit / data | **FAIL** | `world/city.h:25-28` | The game only knew 13 points of interest. There were no clothing, food, car, bank, gas or other stores at all, and no data on what any place does beyond a one-line blurb. |
| 7 | Map texture cropped / missing chunks | **FAIL** (content) | `ui/minimap.c:105-119` | No roads, buildings, parks, water or pier were drawn: only district color blocks. |
| 8 | UI layers hiding the map | PARTIAL | `ui/menus.c:727-730` | Zoom buttons and a 6-entry legend covered the right 48 px. |
| 9 | Touch hit-testing | **FAIL** | `ui/menus.c:692-698` | Only +, - and "Me" buttons; no touch panning and no tapping places. |
| 10 | Store information on the map | **FAIL** | `ui/minimap.c:125-127, 202-216` | Places were 3-px dots with no name, category or details; the legend listed 6 of the 13. |
| 11 | Text rendering | UNKNOWN | `ui/text.c` | Letters were invisible on your console in the last report. The start-up self-test now picks a working path and logs it; until that is confirmed on hardware, names may still be unreadable. |

**Root cause:** the "full map" was the radar renderer stretched into a small box on the bottom
screen. It opened centered on you at a zoom that cannot show the whole city, had no way to
recenter on the city, and the game's data only had 13 places, drawn as unlabeled dots, with
nothing anywhere saying what they do.

## What M-A delivers

* **Two-screen map** (SELECT, the MAP button, the phone, taxi stands). The top screen is the map;
  the bottom has INFO, PLACES, FILTER, LEGEND and PINS tabs. **Swap** (or Options → Full map on)
  moves the map to the touch screen.
* **The whole city fits** at zoom step 1. Seven steps with eased zoom around the cursor, Circle Pad
  and D-pad panning, touch drag with momentum and rubber-band edges, and map bounds equal to
  the island plus a 40 m margin.
* **Baked map textures** from the real city layout: roads with center lines up close, sidewalks,
  district ground colors, building footprints, landmark buildings in their colors, parks,
  ponds, the canal, the pier and the sea. Four levels (8, 4, 2 and 1 m/px), streamed through an
  LRU cache. District names fade in and out with zoom. There is a night palette.
* **Places database** (`world/places.c`): 84 places in 31 categories (plus the next story mission
  and your 10 pins), each with an icon shape and
  letter, hours, a one-line description and a price list. Every service really works: clothes,
  haircuts, weapons, cars (delivered to the curb and to your garage), tune, paint and repair,
  car wash, food, coffee, pawn, bank and ATMs (banked cash is safe from fines), boat rental,
  helicopter tour, paying off heat, buying two apartments (extra safehouses), the Quick Draw
  arcade game, side jobs, bus rides and taxis. The radar, the phone map and the full map all
  read this one table.
* **Details panel**: name, category, open or closed with hours, flags (yours, locked, done, next
  mission, not visited), description, top services with prices, distance, and walk and drive
  time. Buttons: Waypoint, Fast travel (fare shown) and Details (the full price list).
* **GPS**: road-grid routes with turn penalties, drawn on the map, the phone and the radar; a
  HUD arrow with distance and ETA; rerouting after 1.2 s off-route; "Arrived" on arrival.
* **Fast travel** to places you have visited, on foot, not wanted, not on a mission or side job.
  The fare is $10 + $2 per 100 m, free to your own homes. Includes a fade transition.
* **10 pins** of your own, with names and six colors, saved in `places.dat`.
* **Fog of war** (off by default), **hidden tapes** (hidden until found unless switched on).
* **Debug overlay** (Options → Show FPS while the map is open): icons drawn, cached tiles, queued
  tiles, texture memory, and map draw time.

### Deviations (stated plainly)
* The brief asked for R to recenter and for L/R to zoom. One button can't do both, so **L/R zoom
  and X recenters**.
* Port Vesper has no highways, rail or tram lines yet, so the map does not invent any. Roads, the
  canal bridges and the pier are drawn as they exist. (M-B adds new geometry; the map follows
  automatically because it is baked from the same layout.)
* There is no robbery system, so there is no "robbed recently" flag. There is no tattoo
  rendering, so the barber offers haircuts and says the tattoo artist is booked.
* New shops are on the sidewalks of existing buildings with neon sign posts. Storefront
  facades are part of M-B's detail pass.
* `places.dat` holds the bank balance, owned homes, discoveries, pins and filters. The main save
  format is unchanged. The progress part is a snapshot taken at each save and is only restored
  for the same save (name + play time), so it can't be duplicated by quitting without saving.

## Costs (M-A)
| Item | Cost |
|---|---|
| Map textures (RGB565) | L0 128 KB + L1 512 KB + 28-tile cache 896 KB = **1.5 MB linear** (RGBA8 if RGB565 fails the self-test: 3 MB) |
| Bake time | L0 + L1 at loading: about 50 ms (estimated). L2/L3 tiles: about 1.5-3 ms each, budget 4 ms per frame |
| Map draw | 1 + up to 16 + up to 20 textured quads, about 100 icons, about 150 glyphs: about 3-5 ms (estimated; the overlay shows the real value) |
| 3D while the map is open | skipped entirely (the map covers the top screen), so the map runs well under 33 ms |
| GPS route | Dijkstra over 3,712 states: under 2 ms (estimated), only on set or reroute |
| RAM | places 13 KB, GPS 150 KB (static), map canvas 256 KB (heap) |

## Plan and budgets for the rest
| Milestone | Content | Frame budget (Old 3DS, 33.3 ms) | Memory |
|---|---|---|---|
| **M-A** (this) | Map fix, places database, directory, GPS, fast travel, pins | Map screen under 10 ms (3D skipped). Gameplay: radar +0.3 ms, signs +0.2 ms | +1.8 MB |
| **M-B** | Smoother geometry (bevels, cylinders, gabled roofs, curved road corners, lofted car bodies with 12-16-segment wheels, foliage cards, smoothed normals), baked AO and bounce in vertex colors, TEV lookup-texture rim/spec, sphere-map paint and glass, height + distance fog, sky dome, display-transfer supersampling ("Smooth edges"), dithered LOD fades, impostor skyline, decals, quality presets and a Render Showcase scene | World 18 ms, dynamic 6 ms; triangle budget about 12k visible on Old 3DS (Balanced), about 20k on New 3DS (Ultra) | Textures 3 MB max, geometry pool +1.5 MB |
| **M-C** | VoiceManager (ndsp channel group, priority, ducking, panning, band-pass phone filter, subtitle sync), DSP-ADPCM (hardware-decoded, 4 bits/sample) or Opus (smaller, CPU-decoded) with a comparison, streaming from romfs/SD, `tools/voice_pipeline.py` (CSV/JSON → resample, loudness-normalize, trim, encode, index, visemes), an offline TTS hook, dialogue for 12+ characters, profile sheets, a Voice Test screen | Voice decode under 1.5 ms (Opus) or 0 ms CPU (ADPCM on the DSP) | 2-3 MB resident, the rest streamed |
| **M-D** | Polish, optimization, full test pass, final CIA | Holds 30 FPS in the busiest scene | Under 24 MB linear in total |

Hardware notes for M-B and M-C: the PICA200 has no pixel shaders (lighting effects are done with
fragment-lighting lookup tables and TEV stages, not per-pixel code). The 3DS cannot run neural
TTS in real time, so voices are pre-generated or recorded and played back.

## Files (M-A)
New: `world/places.c/.h`, `gameplay/gps.c/.h`, `ui/maptiles.c/.h`, `ui/mapview.c/.h`,
`ui/mapscreen.c/.h`, `ui/placemenu.c/.h`, `docs/MAP.md`.
Changed: `main.c` (loading bake, update and render hooks, travel fade, skips 3D under the map),
`game.c/.h` (save hooks, wake up at owned homes, `tuned` cars), `ui/menus.c/.h` (map, place menu,
phone map app, options), `ui/minimap.c/.h` (radar uses the database and the route), `ui/hud.c`
(turn arrow, place prompt), `ui/text.c/.h` (self-test also checks the map's texture formats),
`world/city.c/.h` (footprints for the map, pier box), `render/camera.c/.h` (helicopter tour),
`gameplay/vehicle.c` (tune), `engine/config.h` (3 map options in the spare bytes, same file size).
