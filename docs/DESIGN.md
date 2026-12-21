# Open City 3DS — design summary

An original open-world crime comedy for the Nintendo 3DS family. You play Sam Kestrel, a
delivery courier who "owes" a harbor syndicate $10,000 after one very fragile crate. The
setting is **Port Vesper**, a fictional 2 km × 2 km island city. Everything (city, models,
music, sound) is generated from code. There are no external assets and no copyrighted
content.

## Districts (32 × 32 blocks of 64 m)
| District | Look |
|---|---|
| Downtown Vesper | glass towers 40–110 m, casino, bank |
| Harbor Docks | containers, cranes, Warehouse 9, pier with a speedboat |
| Boardwalk Beach | sand, palms, kiosks, Auntie Pearl's noodle stand |
| Rustline Yards | warehouses, tanks, chimneys, the Chrome Gulls scrapyard |
| Maple Hollow (suburbs) | pastel houses, hedges, trees |
| Lantern Hill Park | grass, ponds, gazebos, rocks, the lookout |
| Midtown | brick mid-rises, parking lots, shops, safehouse, precinct, clinic |
| Old Canal | water channel crossed by a bridge on every street |

The city is deterministic: one seed builds the same city every time. Blocks are generated
on demand as 64 m chunks (2 detail levels) and streamed into a pool of 76 GPU slots, at most
one chunk per frame in-game (about 1–2 ms).

## Rendering
* citro3d, one vertex shader (`shaders/world.v.pica`): vertex colours, day/night tint,
  per-vertex emissive flag (vertex alpha 0 = glowing windows, lamps, headlights), linear fog.
* No textures: low-poly, flat-shaded, vertex-coloured style with lighting baked into each face.
* **Camera-relative rendering.** The CPU subtracts the camera position before the GPU sees
  any coordinates, so the PICA's 24-bit floats never jitter far from the origin.
* Static city chunks are drawn from a linear-memory pool, one draw per visible chunk
  (frustum-culled, with LOD beyond 55% of the draw distance).
* Dynamic objects (cars, people, particles, markers, sea tiles, traffic lights) are
  transformed on the CPU into one double-buffered vertex buffer: one draw call per eye.
* Stereo 3D uses `Mtx_PerspStereoTilt`. When the slider is up, draw distance and traffic
  density drop by 25% (optional).
* Dynamic quality: if frames run long, the draw distance shrinks (to a minimum of 100 m) and
  grows back later.

## Memory budget (Old 3DS, 64 MB mode)
| Item | Linear RAM | Heap |
|---|---|---|
| City chunk pool (76 × 3600 verts × 16 B) | 4.4 MB | |
| Dynamic vertex buffers (2 × 20 000 × 16 B) | 0.64 MB | |
| Music: 4 songs × ~15 s, 22 kHz mono | ~3.2 MB | |
| Sound effects + loops | ~0.3 MB | |
| citro3d command buffer (512 KB) + citro2d (8192 objects) | ~1.5 MB | |
| Collision boxes for all 1024 cells | | ~0.35 MB |
| Vehicle models, entity arrays, mission data | | ~0.3 MB |
| **Total** | **~10 MB** | **~1 MB** |

Render targets (top screen, 2 × colour + depth) live in VRAM. libctru gives a CIA about half
of free app memory as linear heap (~30 MB), so there's plenty of headroom. The debug menu
and profiler show the live free linear memory.

## Frame budget (Old 3DS, 30 FPS = 33.3 ms)
| System | Budget | Notes |
|---|---|---|
| Game logic (player, AI, physics, missions) | 6 ms | ≤ 26 vehicles, ≤ 34 people, no allocation |
| Chunk streaming | ≤ 2 ms | 1 chunk per frame |
| CPU vertex transform (dynamic buffer) | 3 ms | ~16k vertices |
| Command building + 2D UI | 4 ms | ~40 draws per eye |
| GPU | ≤ 30 ms | runs in parallel with the CPU |
| Audio | ~0 ms | mixed on the DSP; music pre-rendered at load |

The renderer locks to 30 FPS in game and 60 FPS in menus. Logic uses a fixed 1/30 s step.

## Engine rules
* Fixed entity arrays with generation counters (stale handles never match).
* No `malloc` in the game loop (only at load time).
* Deterministic city RNG; per-building RNG so visual-only randomness never desyncs collision.
* Chaos event ring buffer: pedestrians react to fights, honks, crashes and explosions.
* Save writes run on a worker thread; saves are versioned, CRC-checked, and keep a backup.

## Wanted / heat
Stars = ceil(heat). Crimes add heat (scaled by difficulty). Escalation: 1★ foot cops,
2★ more cops, 3★ patrol cars + roadblocks, 4★ helicopter, 5★ riot van + armoured officers.
Heat starts falling after 6 s unseen. Switching cars while unseen drops a star, and
Spray Away clears it. Officers arrest you if they catch you standing still or stunned.
