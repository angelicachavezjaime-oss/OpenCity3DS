# Upgrade plan (revision brief) and text diagnosis

## B2: text system diagnosis (v1.0 code, before the R1 rewrite)

| # | Check | Result | Where / notes |
|---|---|---|---|
| 1 | gfxInitDefault → C3D_Init → C2D_Init → C2D_Prepare, once, in order | PASS | `main.c` (gfxInitDefault, C3D_Init ×2 cmdbuf, C2D_Init(8192), C2D_Prepare) |
| 2 | Render targets | PASS | bottom: `C2D_CreateScreenTarget(GFX_BOTTOM)`; top: own 240×400 RGBA8 + D24S8 targets for **both eyes** (`gfx3d.c`), linked to GFX_TOP left/right |
| 3 | Frame structure and state reset after 3D | PASS | `C3D_FrameBegin(SYNCDRAW)` → per eye: 3D → `ui_prepare()` (C2D_Prepare + depth test off) → `C2D_SceneBegin` → draws → `C2D_Flush`; `C3D_FrameEnd(0)` |
| 4 | Text buffer size / clearing / TextOptimize | PASS (risk) | one 8192-glyph buffer cleared per frame; strings parsed every draw and again for the right eye; **no overflow detection** → text could silently vanish in busy stereo menus |
| 5 | Font loading / romfs mapping | PASS | system font only; the game uses **no romfs**, so the classic ".3dsx works, .cia doesn't" romfs mapping bug can't occur |
| 6 | Custom bcfnt | N/A | none used |
| 7 | Custom bitmap font | N/A | none used |
| 8 | Draw flags, scale, depth, colour packing | PASS | `C2D_WithColor` + align flags; WordWrap width passed after the colour; `UIC()` packs ABGR like `C2D_Color32` |
| 9 | Alpha blend on, depth test off for UI | PASS | `C2D_Prepare` (blend) + `C3D_DepthTest(false…)` in `ui_prepare()` |
| 10 | Overflow-safe formatting, UTF-8 | PASS | `vsnprintf` into fixed buffers; swkbd names are UTF-8 |
| 11 | Memory, NULL checks | FAIL (minor) | `C2D_TextBufNew` result was not NULL-checked |
| 12 | Text/GPU on worker threads | PASS | the only worker thread writes saves |
| 13 | Stereo | PASS | HUD drawn identically in both eyes (flat at screen depth); loading screen uses per-eye parallax |
| 14 | Visible fallback / error text | FAIL | no fallback if fonts or buffers fail |

**Root cause.** I couldn't find a definite text bug in the v1.0 code. Text rendered
correctly on your Old 3DS in the Milestone 1 photo, and the full game uses the same
path. If you saw broken text, send a photo of it so I can pin it down. In the meantime,
these are the most likely causes, ranked, and R1 defends against all of them:
1. Glyph-buffer exhaustion (busy menus + stereo parse the same text twice) → R1: bitmap fonts need **no** glyph buffer; the system path has overflow counting and logging.
2. GPU state leaking from the 3D pass into the 2D pass → R1: `ui_prepare()` re-runs `C2D_Prepare`, forces the solid tint mode and disables the depth test before every 2D pass.
3. System font unavailable or mis-mapped on some firmware or region → R1: four embedded bitmap fonts, system font only as a fallback.
4. Allocation failure (linear memory) → R1: every texture/buffer allocation is checked, logged, and falls back.
5. Text drawn before `C2D_SceneBegin`, or onto an unlinked target → R1: boot draws to its own linked left/right targets; the error screen relinks them.

## Upgrade plan

### Milestones
| Milestone | Content | Status |
|---|---|---|
| **R1** | Text engine (4 OFL bitmap fonts + system fallback, effects, rich text, icons, localization table, Text Lab), boot / title / loading sequence, eased HUD text motion, mission intro cards | **this delivery** |
| R2 | uikit (retained widgets, tween engine, screen stack, focus system), HUD v2 (arcs, damage chips, rolling digits), phone app grid with momentum, radar from baked chunk textures, weapon wheel, menus | next |
| R3 | Skeleton (≈40 bones), GPU skinning shader with 3×4 matrix palette split into partitions of ≤ 26 bones, clip format, locomotion blend space, foot IK, Animation Lab, Character Viewer | |
| R4 | Character models (anatomical proportions, faces, clothing layers, hair cards), LODs, texture pipeline, import tools | |
| R5 | Combat / vehicle / traffic / pedestrian animation, hit reactions, ragdoll-lite | |
| R6 | World lighting, weather, audio realism, optimization pass, final test plan, packaging | |

### Hardware limits (stated plainly, each with the alternative delivered)
* **No pixel shaders on PICA200.** Rim/fresnel/specular looks will come from fragment-lighting LUTs and baked lookup textures (R3/R6), not per-pixel code.
* **96 vec4 vertex uniforms.** A 3×4 bone palette costs 3 vec4 per bone; after projection, view and lighting uniforms about 26 bones fit per draw. Characters are drawn in 2–3 skinning partitions (R3).
* **"Mocap-quality" motion requires mocap data.** The converter will accept CC0 / owned BVH or glTF files; built-in clips are hand-keyed and procedural.
* **1,500–2,200-triangle hero + crowds** exceed the ~10k visible-triangle budget unless strict LODs apply; only the player and nearby actors get full detail (R4).
* **Real ragdolls** are limited to a 10-segment verlet "ragdoll-lite" for at most 4 characters near the player (R5).

### Budgets (Old 3DS, 30 FPS = 33.3 ms)
| System | Target | R1 measured / estimated |
|---|---|---|
| Render CPU (world + dynamic) | 9 ms | unchanged from v1.0 |
| Game logic + AI | 6 ms | unchanged |
| Animation (R3+) | 4 ms | – |
| UI + text | 1.5 ms | typical HUD ≈ 300–400 glyph quads ≈ 1–1.5 ms (estimated); the Text Lab page 5 measures 500 glyphs on hardware |
| Streaming | ≤ 2 ms | 1 chunk/frame |

| Memory (linear) | Size |
|---|---|
| City chunk pool | 4.4 MB |
| Dynamic vertex buffers | 0.64 MB |
| Music + SFX | 3.5 MB |
| **Fonts (R1): display 512² A8 + glow 512² A8, UI 256², small 256×128, HUD 256×128** | **0.63 MB** |
| citro3d/citro2d buffers | 1.5 MB |
| Animation clips (R3, planned) | ≤ 3 MB (heap) |
| Character textures (R4, planned) | ≤ 1.5 MB |
