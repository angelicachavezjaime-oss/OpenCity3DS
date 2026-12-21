# Story missions

All scripts are in `source/gameplay/missions_data.c` (table-driven steps). To start the
next mission, walk into the yellow marker. The phone's JOBS tab shows who to meet and where.

| # | Mission | Giver / start | Type | Fail if… | Reward |
|---|---|---|---|---|---|
| 1 | Special Delivery | Dot · Zippy Parcel Depot | Tutorial: walk, enter, drive | van wrecked, knocked out | $100 |
| 2 | Hot Noodles | Auntie Pearl · Pearl's Noodles | Timed delivery on a scooter | timer (80 s, scaled by difficulty), scooter wrecked | $250 |
| 3 | Tail Light | Lenny · Warehouse 9 | Tail a car (10–75 m), then lose the heat | too close for 3 s, too far for 6 s | $400 |
| 4 | Lights Out | Lenny · Warehouse 9 | Night stealth: grab the ledger past 3 guards | any guard reaches full alert | $500 |
| 5 | Yard Boss | Lenny · Warehouse 9 | Boss fight: Big Rust (220 HP, charge attack) + 2 thugs | knocked out | $700 |
| 6 | Sparrow Sprint | Auntie Pearl | On-foot chase: tackle Pip Sparrow | he gets > 70 m away for 5 s | $400 |
| 7 | Tide Runner | Madame Corvina | Speedboat run to the buoy and back, then lose the heat | timer (75 s), boat wrecked | $800 |
| 8 | Sweet Vault | Madame Corvina | Heist: survive 30 s of guards, getaway, lose 3★, hide out | knocked out, nabbed | $1500 |
| 9 | Two-Tone Truth | Auntie Pearl | Ambush: beat 4 goons, then chase and wreck Lenny's car | he gets > 260 m away for 8 s | $1000 |
| 10 | Harbor Lights | Auntie Pearl | Finale: break through guards, defeat Corvina (260 HP), lose 4★, return to Pearl | knocked out, nabbed | $5000 |

Checkpoints: missions retry from the last checkpoint, not from the start. After mission 10,
the ending and credits play, and the city stays open.

Note: the brief suggested a rooftop chase. Rooftops aren't walkable in this engine, so
mission 6 is a street-level foot chase instead.

## Side content
* 20 hidden mixtapes (pink cassettes on sidewalks): $100 each. Collecting all 20 unlocks the confetti launcher permanently.
* 6 stunt-jump ramps (orange wedges on roads): bonus cash, plus $300 the first time on each.
* Street race at Grand Loop Start ($100 entry, 3 rubber-banding rivals, 6 checkpoints, $600 for first place).
* Gigs (phone → JOBS): Courier Run (3 deliveries, any vehicle), Taxi Fares (5 fares, needs a taxi), Neighborhood Watch (3 troublemakers).
* The Lucky Lobster casino: Hi-Lo card game.
* Shops: Vesper Mart (weapons, ammo, snacks), Spray Away (clears heat, repairs, repaints), Sunny Side Clinic (heal).
* Safehouse: save, sleep until morning, and a garage (stop a car in the marker to store it).
