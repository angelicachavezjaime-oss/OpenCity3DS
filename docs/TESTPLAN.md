# Test plan

Run on real hardware (Old 3DS first) and in an emulator (Azahar / Lime3DS). For anything
that fails, note the step, take a photo of the screen, and copy `sdmc:/3ds/OpenCity3DS/log.txt`.
If Luma shows an exception screen, press **A** to save a crash dump in `sdmc:/luma/dumps/arm11`.

## Boot / loading
1. Install the CIA with FBI and launch it from HOME. The loading screen appears within 1 s.
2. The skyline rises as the progress bar fills; the car drives along the road.
3. The title music starts during loading (needs `sdmc:/3ds/dspfirm.cdc`).
4. Loading finishes in under 10 s on an Old 3DS. "Press A" appears.
5. With the 3D slider up during loading: the title, skyline and sky sit at different depths.
6. Without dspfirm.cdc: everything still loads, just silently.
7. Without an SD card: it boots; saving fails gracefully.

## Title / creator
8. The title shows the downtown flyover at sunset behind the logo.
9. Continue appears only when a save exists.
10. New Game → tapping the name opens the keyboard; the name is saved.
11. The jacket, pants, skin and hair swatches update the 3D preview immediately.
12. Difficulty buttons select; START begins the game at Zippy Depot.
13. Options from the title: changes persist after a restart (config.dat).
14. Credits scroll; B skips back to the title.

## Input
15. The Circle Pad moves relative to the camera; small nudges inside the deadzone don't move you.
16. Tap B = jump; hold B = sprint; the stamina bar drains and refills.
17. Y dodge rolls; it fails with low stamina.
18. X punches; every 3rd punch knocks the target down.
19. Hold L locks on (red brackets); tapping again cycles targets; releasing clears.
20. Tap R recenters the camera; hold R gives over-the-shoulder aim with a crosshair.
21. Gyro aim (Options) adds fine aim while holding R.
22. D-pad Left/Right orbits the camera; Up/Down cycles owned weapons.
23. Remap: rebind Attack to A, then confirm X no longer attacks; Restore defaults works.
24. Arcade and Left-handed schemes switch bindings correctly.
25. New 3DS: the C-Stick orbits the camera; ZL/ZR work while driving.
26. Touch buttons (PHONE / MAP / WEAPON / RADIO) all respond.

## Rendering
27. The city streams in without holes while sprinting and driving at top speed.
28. No geometry jitter far from the origin (e.g. at the NE corner of the island).
29. Day/night: the sky shifts colours; windows, lamps and headlights glow at night.
30. Rain shows streaks and darker light; fog reduces visibility.
31. 3D slider: depth works, the HUD stays readable, and the FPS stays playable (detail drops).
32. Profiler (Options → Show FPS): around 30 FPS in the busiest downtown spot on an Old 3DS.
33. Traffic lights change colour; both directions are shown.
34. The sea surrounds the island with gentle colour shimmer.

## Vehicles
35. Enter an empty car with A; carjack a traffic car (the driver flees, heat +1).
36. The acceleration curve, top speeds and handling differ per vehicle type.
37. The handbrake (X) drifts; grip is lower in rain.
38. Ramps launch the car; landing applies suspension bounce; a stunt bonus appears.
39. Crashes cause sparks, damage, then smoke below 35% health, then a cartoon "ka-blooey".
40. Exiting at speed = bail-out roll.
41. Motorcycle: the rider leans in turns.
42. Speedboat: drives only on water; you can only get off near the pier.
43. Radio: D-pad Up/Down cycles three stations and Off; the popup shows the name.

## AI / heat
44. Pedestrians walk sidewalks, cross at crosswalks, idle, and flee from fights and horns.
45. Traffic follows lanes, stops at red lights, brakes for people, and honks.
46. Hitting a pedestrian adds heat; the stars blink while you're seen.
47. 3★: police cars pursue along streets; a roadblock appears ahead.
48. 4★: a helicopter circles (spotlight at night). 5★: the riot van shows up.
49. Hiding unseen for about 6 s makes heat decay; switching cars unseen drops a star.
50. Spray Away clears heat for $100.
51. Standing still next to cops gets you nabbed → precinct + fine.
52. Health at 0 → knocked out → clinic + bill.

## Missions
53. Mission 1 runs end to end; wrecking the van fails it; retry from the checkpoint works.
54. Mission 2: the timer counts down; delivering in time passes.
55. Mission 3: staying too close or too far fails; arrival triggers heat → lose it → pass.
56. Mission 4: guards show ?/! icons; being spotted fails; the ledger pickup and exit pass.
57. Mission 5: Big Rust's charge attack can be dodged; KO all 3 → pass.
58. Mission 6: Pip pauses periodically; tackling him passes.
59. Mission 7: the boat run, then the return to the pier, then lose the heat.
60. Mission 8: survive 30 s, enter the getaway car, lose 3★, reach the lookout.
61. Mission 9: goons, then the chase; wrecking Lenny's car passes.
62. Mission 10: guards → Corvina → lose 4★ → Pearl → ending + credits.
63. The phone's JOBS tab shows the correct next mission and giver.

## Side content
64. Tapes: pickup toast, counter, map dot; all 20 → confetti launcher.
65. Street race: countdown, AI racers, positions, prize.
66. Courier / taxi / watch gigs start from the phone and pay out.
67. Casino Hi-Lo: bets, win, loss and tie behave correctly.
68. Vesper Mart purchases work; you can't buy without cash.

## Saves / stability
69. Save at the safehouse, quit, Continue → same cash, story, tapes, skills and garage car.
70. Power off during a save (pull the battery right after "GAME SAVED"): on reboot, Continue still loads (backup or previous save).
71. Corrupt save.dat on purpose (edit a byte) → the game falls back to save.bak.
72. HOME button mid-game → resume → the phone opens paused; audio resumes.
73. Close the lid mid-drive → open → resumes paused, no audio glitch.
74. 30-minute soak with heavy chaos: no crash; the debug menu's free linear memory stays stable.

## R1: text, boot and loading
75. Cold boot: a black screen, then the lantern and "NOODLE LANTERN" letters rise in one by one, with a low swell and a click.
76. The legal card fades in line by line; the bottom screen shows the health note.
77. Any button after 1.5 s skips straight to the finished title. Before 1.5 s, buttons do nothing.
78. Title reveal: OPEN CITY letters rise with overshoot, the 3DS badge bounces in, PORT VESPER tracks in, and a light streak sweeps across. Skyline layers scroll at different speeds.
79. The bottom shows a breathing "PRESS START" glow, a touch icon, the version and the studio name. START, A or touch → loading.
80. Loading: the bar eases forward with a moving shine, the little car bounces on the bar, the percentage uses the HUD font, and the stage label and the funny line change with each real stage.
81. Loading top screen: a rotating car drops in with a bounce on a glowing turntable; the brand and model names slide in; it switches every 5 s.
82. Tips crossfade every 4.5 s and show button icons inline.
83. Loading finishes on its own and moves to the title menu with the city flyover and the logo.
84. Options → Skip intro = On: the next boot starts at the title reveal.
85. Options → Text size Small / Large changes menu and HUD body text size; nothing overlaps badly.
86. Starting a story mission shows the mission card ("MISSION 03", the name sliding in, the giver line) with a stinger sound.
87. Objective text types itself in whenever it changes; toasts slide in from the left and out.
88. Subtitles fade in, type in, and fade out, with the speaker name in colour.
89. Text Lab (debug menu): all 5 pages render; the glyph page shows accented letters for the UI fonts; the 500-glyph stress figure is shown.
90. Text Lab page 5 with the 3D slider up: the four DEPTH lines sit at visibly different depths.
91. Stereo on, title and boot: text is crisp in both eyes, with no garbage in the right eye during boot.
92. Log file: font load lines (4 fonts, glyph counts) at boot; text stats (peak glyphs) at exit.

## Feel and polish
93. Walk, then sprint, in circles: motion is even every frame (no stutter); the body leans into
    turns, knees bend and elbows pump when sprinting; starting and stopping ease in and out.
94. Jump off a ledge: the legs tuck in the air, the landing squashes, the camera dips, dust puffs.
95. Dodge roll (Y): the character tumbles forward once. Punch repeatedly: the arms alternate.
96. Get knocked down: the fall takes a moment (no snap); getting up blends back.
97. Drive and brake hard: the nose dives, the body rolls out of turns and settles with a small
    sway; on the scooter the rider leans into turns with the bike. Gears can be heard shifting.
98. Run past a wall with the camera behind you: the camera slides in at once and eases back out.
    Lock on (L): the camera frames you and the target. Hold R: it glides to the shoulder and back.
99. Open and close the phone: the top screen dims and the title rises; the bottom screen fades.
    Lists: the highlight slides between rows. Title menu: a pointer glides between buttons.
100. Take damage: a light chip on the health bar shows the loss, then drains. Below 30% health
     the screen edges pulse red. A new wanted star pops in. Switching weapons slides the name in.
101. Log file: two `text probe` lines (start-up and after 3D) with pixel counts per path.

## Map, places and GPS (M-A)
102. SELECT opens the map with the whole island visible; the top screen is the map, the bottom has five tabs.
103. Zoom steps 1-7 with L/R ease smoothly around the cursor; the map never shows past the island + margin.
104. Pan with the Circle Pad, the D-pad and by dragging the INFO panel; a fling keeps gliding; dragging past the edge rubber-bands back.
105. Open the map at spawn and at each of the four corners of the island: everything is reachable, nothing clipped.
106. Every icon has a shape + letter; the selected one pulses; names appear at zoom 6-7.
107. Move the cursor onto Threadline Outfitters: the panel shows open/closed + hours, prices, distance, walk/drive time.
108. Waypoint draws a route on the map, phone map and radar; the HUD arrow turns correctly at the next corner; ETA counts down; going off-route reroutes after about a second; arriving clears it.
109. Fast travel: locked until visited; blocked in a car, on a mission, while wanted; charges the fare; fades out and in.
110. PLACES: search (keyboard), sort Nearest / A-Z / Type, the map follows the highlighted row; A selects.
111. FILTER: hiding a category removes it from the map, radar and PLACES; fog of war darkens unvisited cells; settings persist after a restart.
112. PINS: add 10 pins (the 11th is refused), rename, recolor, route to, delete; they survive a restart.
113. 100+ markers: fill all pins and show tapes; the map overlay stays under 10 ms and the game at 30 FPS.
114. Night, rain, 3D slider on, sleep/wake (lid) with the map open: no flicker, no crash, the map resumes.
115. Swap: the map moves to the touch screen (tap icons, drag with momentum), details to the top; Options → Full map on persists.
116. Walk up to a shop sign: "[A] name" appears; A opens its menu; every service does what its hint says; closed shops refuse politely.
117. Drive into Patch & Go Auto and stop: the repair menu opens; repairing fixes the car.
118. Bank: deposit, get knocked out (cash fine), withdraw: the banked money is still there. Save, reload: balance kept. Quit without saving: the deposit is undone.
119. Buy the Maple Hollow Bungalow, save there, reload: you wake up at the bungalow.
120. Debug overlay on the map (Show FPS): icons, tiles, queued tiles, texture KB, map ms.
121. If the log says map565 and mapRGBA are 0, the map uses the vector fallback (blocks + roads) and still works.
