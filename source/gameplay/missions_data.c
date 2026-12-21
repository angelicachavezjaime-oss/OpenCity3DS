// missions_data.c - the story campaign of Port Vesper (10 missions, original).
//
// Sam Kestrel, a Zippy Parcel courier, smashes a crate of Madame Corvina's
// antique snow globes and suddenly "owes" the Tidewater Syndicate $10,000.
// Sam works it off, outsmarts the Chrome Gulls, uncovers Lenny Two-Tone's
// double-cross and Corvina's plan to frame Sam, and ends up running the harbor
// with Auntie Pearl.
#include "gameplay/mission.h"
#include "world/city.h"

#define CX(c, l)  ((c) * 64.0f + (l))
#define NODE(i)   ((i) * 64.0f + 6.0f)
#define N(a)      (sizeof(a) / sizeof(a[0]) / 2)

// colors per contact
#define C_DOT    0xFF9A30
#define C_PEARL  0xFF6A6A
#define C_LENNY  0xB070FF
#define C_CORV   0x40D0D0

// shorthand constructors
#define TITLE(t, s)              { M_TITLE, 0, 0, 0, 0, 0, 0, 0, t, s, 0, 0 }
#define SAY(w, t)                { M_SAY, 0, 0, 0, 0, 0, 0, 0, w, t, 0, 0 }
#define SAYNB(w, t)              { M_SAYNB, 0, 0, 0, 0, 0, 0, 0, w, t, 0, 0 }
#define OBJ(t)                   { M_OBJ, 0, 0, 0, 0, 0, 0, 0, t, 0, 0, 0 }
#define GOTO(x, z, r, mode, sl)  { M_GOTO, mode, sl, 0, x, z, r, 0, 0, 0, 0, 0 }
#define SPAWNV(sl, t, x, z, yaw, fl) { M_SPAWN_VEH, sl, t, fl, x, z, 0, yaw, 0, 0, 0, 0 }
#define ENTER(sl)                { M_ENTER, sl, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
#define SPAWNP(sl, k, x, z, yaw, hp, name, fl) { M_SPAWN_PED, sl, k, fl, x, z, hp, yaw, name, 0, 0, 0 }
#define PATROL(sl, x, z)         { M_PATROL, sl, 0, 0, x, z, 0, 0, 0, 0, 0, 0 }
#define DEFEAT(first, n)         { M_DEFEAT, first, n, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
#define ROUTE(sl, p, spd, kind, fl) { M_ROUTE, sl, kind, fl, 0, 0, 0, spd, 0, 0, p, (int)N(p) }
#define PROUTE(sl, p, spd)       { M_PED_ROUTE, sl, 0, 0, 0, 0, 0, spd, 0, 0, p, (int)N(p) }
#define FOLLOW(sl, maxd, mind)   { M_FOLLOW, sl, 0, 0, 0, 0, maxd, mind, 0, 0, 0, 0 }
#define CATCH(sl, maxd)          { M_CATCH, sl, 0, 0, 0, 0, maxd, 0, 0, 0, 0, 0 }
#define TIMER(s)                 { M_TIMER, 0, 0, 0, 0, 0, 0, s, 0, 0, 0, 0 }
#define TIMER_OFF                { M_TIMER_OFF, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
#define HEAT(n)                  { M_HEAT, n, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
#define LOSE_HEAT                { M_LOSE_HEAT, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
#define WAIT(s)                  { M_WAIT, 0, 0, 0, 0, 0, 0, s, 0, 0, 0, 0 }
#define SURVIVE(s)               { M_SURVIVE, 0, 0, 0, 0, 0, 0, s, 0, 0, 0, 0 }
#define STEALTH(on)              { M_STEALTH, on, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
#define CHECKPOINT(x, z, yaw, vt) { M_CHECKPOINT, 0, vt, 0, x, z, 0, yaw, 0, 0, 0, 0 }
#define WEAPON(w, ammo)          { M_WEAPON, w, ammo, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
#define TIME(h)                  { M_TIME, 0, 0, 0, 0, 0, 0, h, 0, 0, 0, 0 }
#define DESTROY(sl, maxd)        { M_DESTROY, sl, 0, 0, 0, 0, maxd, 0, 0, 0, 0, 0 }
#define PICKUP(x, z)             { M_PICKUP, 0, 0, 0, x, z, 0, 0, 0, 0, 0, 0 }
#define HOSTILE(sl)              { M_HOSTILE, sl, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
#define DESPAWN(sl)              { M_DESPAWN, sl, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
#define CASH(n)                  { M_CASH, 0, 0, 0, 0, 0, 0, n, 0, 0, 0, 0 }
#define END                      { M_END, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }

#define HQ_X   CX(4, 16.5f)
#define HQ_Z   CX(4, 38.0f)
#define GATE_X CX(3, 13.5f)
#define GATE_Z CX(12, 36.0f)

// ---------------------------------------------------------------- 1. Special Delivery (tutorial)
static const MStep m1[] = {
    TITLE("Special Delivery", "Mission 1"),
    SAY("Dot (Zippy Dispatch)", "Sam! Rush job: one crate, extremely fragile, for Tidewater Warehouse 9."),
    SAY("Sam", "Fragile like eggs, or fragile like 'don't ask'?"),
    SAY("Dot (Zippy Dispatch)", "Don't-ask fragile. The van's out front. Circle Pad walks, A hops in."),
    SPAWNV(0, VT_VAN, CX(13, 3.0f), CX(7, 46.0f), 0.0f, MF_IMPORTANT),
    OBJ("Get in the Zippy van."),
    ENTER(0),
    CHECKPOINT(CX(13, 3.0f), CX(7, 46.0f), 0.0f, VT_VAN),
    SAYNB("Dot (Zippy Dispatch)", "A to drive, B brakes and reverses, X is the handbrake. Harbor's to the southwest."),
    OBJ("Deliver the crate to Tidewater Warehouse 9."),
    GOTO(CX(4, 13.0f), HQ_Z, 6.0f, GO_SLOTVEH, 0),
    SAY("Lenny Two-Tone", "Zippy! You're late. And... is that crate rattling?"),
    SAY("Sam", "It rattled when I got it. Mostly."),
    SAY("Lenny Two-Tone", "Those were Madame Corvina's antique snow globes. Two hundred of them. Now it's glitter soup."),
    SAY("Madame Corvina (phone)", "My globes, courier. You owe me ten thousand dollars. You will work it off."),
    SAY("Lenny Two-Tone", "Welcome to the Tidewater family, kid. Sleep with one eye open. Maybe both."),
    END,
};

// ---------------------------------------------------------------- 2. Hot Noodles (timed delivery)
static const MStep m2[] = {
    TITLE("Hot Noodles", "Mission 2"),
    SAY("Auntie Pearl", "Ten thousand?! Oh, sweetie. Well, debts don't pay themselves. Grab my scooter."),
    SAY("Auntie Pearl", "Vesper Tower wants six bowls of Dragon Broth. Cold noodles, no tip. Hustle!"),
    SPAWNV(0, VT_MOTO, CX(16, 3.0f), CX(3, 40.0f), 0.0f, MF_IMPORTANT),
    OBJ("Hop on Pearl's scooter."),
    ENTER(0),
    CHECKPOINT(CX(16, 3.0f), CX(3, 40.0f), 0.0f, VT_MOTO),
    TIMER(80),
    OBJ("Deliver the noodles to Vesper Tower before they go cold!"),
    GOTO(CX(18, 9.0f), CX(14, 38.0f), 7.0f, GO_SLOTVEH, 0),
    TIMER_OFF,
    SAY("Tower Concierge", "Piping hot! The board meeting is saved. Here, a little something extra."),
    CASH(80),
    SAY("Auntie Pearl (phone)", "That's my courier! Come by the stand anytime. The broth never stops."),
    END,
};

// ---------------------------------------------------------------- 3. Tail Light (tail + escape)
static const float p3[] = {
    NODE(8), NODE(5), NODE(8), NODE(8), NODE(5), NODE(8), NODE(5), NODE(12), NODE(3), NODE(12), NODE(3), CX(12, 36.0f),
};
static const MStep m3[] = {
    TITLE("Tail Light", "Mission 3"),
    SAY("Lenny Two-Tone", "Corvina wants to know where the Chrome Gulls stash their loot. Their courier's leaving now."),
    SAY("Lenny Two-Tone", "Tail him. Not too close - Gulls spook easy. Take the sedan by the door."),
    SPAWNV(0, VT_SEDAN, CX(4, 3.0f), CX(4, 30.0f), 0.0f, 0),
    OBJ("Get in the sedan."),
    ENTER(0),
    CHECKPOINT(CX(4, 3.0f), CX(4, 30.0f), 0.0f, VT_SEDAN),
    SPAWNV(1, VT_PICKUP, NODE(8) + 3.0f, NODE(5) - 20.0f, 0.0f, MF_LOCKED),
    ROUTE(1, p3, 14.0f, RT_ROUTE, 0),
    OBJ("Tail the Chrome Gulls courier. Stay within 75 m, but not closer than 10 m."),
    FOLLOW(1, 75.0f, 10.0f),
    SAY("Sam", "The scrapyard on Rustline. Bingo."),
    HEAT(2),
    SAY("Sam", "Uh-oh. A patrol saw me lurking around. Time to vanish."),
    LOSE_HEAT,
    SAY("Lenny Two-Tone (phone)", "Rustline scrapyard, huh? Corvina's gonna love this. Lay low, kid."),
    END,
};

// ---------------------------------------------------------------- 4. Lights Out (stealth)
static const MStep m4[] = {
    TITLE("Lights Out", "Mission 4"),
    SAY("Lenny Two-Tone", "The Gulls keep a ledger of every deal they make. Corvina wants it. Tonight."),
    SAY("Lenny Two-Tone", "Guards everywhere. If they see you, it's over. Watch the '?' over their heads."),
    TIME(22.5f),
    OBJ("Go to the Chrome Gulls scrapyard gate on foot."),
    GOTO(GATE_X, GATE_Z, 3.0f, GO_FOOT, 0),
    CHECKPOINT(GATE_X, GATE_Z, 1.5708f, -1),
    SPAWNP(0, PK_GUARD, CX(3, 19.5f), CX(12, 20.0f), 0.0f, 40, "Gull Guard", 0),
    PATROL(0, CX(3, 19.5f), CX(12, 29.0f)),
    SPAWNP(1, PK_GUARD, CX(3, 22.0f), CX(12, 58.2f), 1.57f, 40, "Gull Guard", 0),
    PATROL(1, CX(3, 55.0f), CX(12, 58.2f)),
    SPAWNP(2, PK_GUARD, CX(3, 58.0f), CX(12, 20.0f), 0.0f, 40, "Gull Guard", 0),
    PATROL(2, CX(3, 58.0f), CX(12, 38.0f)),
    STEALTH(1),
    OBJ("Sneak in and grab the ledger. Don't get spotted!"),
    PICKUP(CX(3, 40.0f), CX(12, 44.5f)),
    SAYNB("Sam", "Got it. Now tiptoe out..."),
    OBJ("Get out of the scrapyard."),
    GOTO(CX(3, 7.0f), GATE_Z, 4.0f, GO_ANY, 0),
    STEALTH(0),
    SAY("Lenny Two-Tone (phone)", "The ledger! You're a natural sneak. Bring it by tomorrow."),
    END,
};

// ---------------------------------------------------------------- 5. Yard Boss (boss fight)
static const MStep m5[] = {
    TITLE("Yard Boss", "Mission 5"),
    SAY("Lenny Two-Tone", "Bad news: Big Rust knows who swiped his ledger. Good news: he wants a fair fight."),
    SAY("Lenny Two-Tone", "Take this bat. It's foam-core, but it's what's inside you that counts."),
    WEAPON(W_BAT, 0),
    TIME(17.5f),
    OBJ("Meet Big Rust at the scrapyard."),
    GOTO(GATE_X, GATE_Z, 4.0f, GO_ANY, 0),
    CHECKPOINT(GATE_X, GATE_Z, 1.5708f, -1),
    SPAWNP(0, PK_BOSS, CX(3, 26.0f), CX(12, 35.5f), -1.57f, 220, "Big Rust", 0),
    SPAWNP(1, PK_THUG, CX(3, 21.0f), CX(12, 26.5f), -1.57f, 40, "Gull", 0),
    SPAWNP(2, PK_THUG, CX(3, 21.0f), CX(12, 45.0f), -1.57f, 40, "Gull", 0),
    SAY("Big Rust", "So YOU'RE the ledger thief. I'm gonna fold you like a lawn chair!"),
    SAYNB("Sam", "Watch for his charge - Y to dodge roll!"),
    OBJ("Knock out Big Rust and his crew."),
    DEFEAT(0, 3),
    SAY("Big Rust", "Ow... okay... respect. The Gulls won't bother you again."),
    SAY("Big Rust", "Word of advice? Corvina never pays her debts. Hers or anyone's."),
    END,
};

// ---------------------------------------------------------------- 6. Sparrow Sprint (foot chase)
static const float p6[] = {
    NODE(12), CX(6, 32.0f), NODE(12), NODE(8), NODE(13), NODE(8), NODE(13), NODE(10), NODE(15), NODE(10),
    NODE(15), NODE(12), NODE(17), NODE(12), NODE(17), NODE(8), NODE(14), NODE(8), NODE(14), NODE(6),
};
static const MStep m6[] = {
    TITLE("Sparrow Sprint", "Mission 6"),
    SAY("Auntie Pearl", "Pip Sparrow's been selling your name to anyone with a coin. He's loitering by the Old Canal."),
    SAY("Auntie Pearl", "Catch him and ask nicely. Hold B to sprint, but mind your stamina."),
    OBJ("Find Pip Sparrow by the Old Canal."),
    GOTO(NODE(12), CX(6, 32.0f), 22.0f, GO_ANY, 0),
    CHECKPOINT(NODE(12), CX(6, 14.0f), 0.0f, -1),
    SPAWNP(0, PK_RUNNER, NODE(12), CX(6, 32.0f), 3.14f, 25, "Pip Sparrow", 0),
    SAY("Pip Sparrow", "Uh-oh. Sam Kestrel?! Gotta fly!"),
    PROUTE(0, p6, 1.0f),
    OBJ("Catch Pip! Tackle him with X before he gets away."),
    CATCH(0, 70.0f),
    SAY("Pip Sparrow", "Okay! OKAY! Lenny paid me! He's been playing everybody - the Gulls, Corvina, you!"),
    SAY("Sam", "Lenny. Of course it's Lenny."),
    END,
};

// ---------------------------------------------------------------- 7. Tide Runner (boat)
static const MStep m7[] = {
    TITLE("Tide Runner", "Mission 7"),
    SAY("Madame Corvina", "So you're the courier who broke my globes and then solved my Gull problem. Curious."),
    SAY("Madame Corvina", "A package bobs by the outer buoy. Fetch it before the coast patrol does. My boat is at the pier."),
    OBJ("Go to the harbor pier."),
    GOTO(408.0f, 176.0f, 3.0f, GO_FOOT, 0),
    CHECKPOINT(408.0f, 178.0f, 3.1416f, -1),
    SPAWNV(0, VT_BOAT, 408.0f, 163.0f, 3.1416f, MF_IMPORTANT),
    OBJ("Take the speedboat."),
    ENTER(0),
    TIMER(75),
    OBJ("Grab the package at the buoy before the coast patrol!"),
    PICKUP(560.0f, 70.0f),
    HEAT(2),
    SAYNB("Madame Corvina (phone)", "Lovely. Now bring it home - the patrol saw you."),
    OBJ("Bring the package back to the pier."),
    GOTO(408.0f, 158.0f, 9.0f, GO_SLOTVEH, 0),
    TIMER_OFF,
    SAY("Madame Corvina (phone)", "Imported seaweed snacks. Don't look at me like that. Now lose those cops."),
    LOSE_HEAT,
    END,
};

// ---------------------------------------------------------------- 8. Sweet Vault (heist + getaway)
static const MStep m8[] = {
    TITLE("Sweet Vault", "Mission 8"),
    SAY("Madame Corvina", "Vesper Savings holds the deed to this harbor. With it, the docks are mine. Legally. Ha!"),
    SAY("Madame Corvina", "Walk in, crack the vault, hold off the guards, drive out. Simple."),
    OBJ("Go to Vesper Savings & Loan."),
    GOTO(CX(15, 16.5f), CX(17, 38.0f), 3.0f, GO_FOOT, 0),
    CHECKPOINT(CX(15, 14.0f), CX(17, 38.0f), 1.5708f, -1),
    SPAWNV(0, VT_SEDAN, CX(15, 3.0f), CX(17, 30.0f), 0.0f, 0),
    SAY("Sam", "Okay. Drill's running. Very... quietly."),
    HEAT(2),
    SPAWNP(0, PK_THUG, CX(15, 14.0f), CX(17, 20.0f), 0.0f, 45, "Vault Guard", 0),
    SPAWNP(1, PK_THUG, CX(15, 14.0f), CX(17, 57.0f), 3.14f, 45, "Vault Guard", 0),
    SPAWNP(2, PK_THUG, CX(15, 46.0f), CX(17, 14.0f), 0.0f, 45, "Vault Guard", 0),
    SPAWNP(3, PK_THUG, CX(15, 46.0f), CX(17, 59.0f), 3.14f, 45, "Vault Guard", 0),
    OBJ("Hold out while the drill works!"),
    SURVIVE(30),
    SAY("Sam", "Deed acquired! Time to scram."),
    HEAT(3),
    OBJ("Get to the getaway car."),
    ENTER(0),
    OBJ("Lose the heat, then hide out at the Lantern Hill lookout."),
    LOSE_HEAT,
    OBJ("Hide out at the Lantern Hill lookout."),
    GOTO(CX(5, 38.0f), CX(27, 38.0f), 7.0f, GO_ANY, 0),
    SAY("Madame Corvina (phone)", "The deed! Bring it to the warehouse later. You've earned a bonus. Probably."),
    END,
};

// ---------------------------------------------------------------- 9. Two-Tone Truth (betrayal)
static const float p9[] = {
    NODE(10), NODE(4), NODE(10), NODE(7), NODE(6), NODE(7), NODE(6), NODE(4), NODE(8), NODE(4),
};
static const MStep m9[] = {
    TITLE("Two-Tone Truth", "Mission 9"),
    SAY("Auntie Pearl", "I read that ledger. Lenny skimmed from the Gulls AND Corvina - and pinned the globes on you!"),
    SAY("Auntie Pearl", "He just asked you to 'meet at Dock 8'. That's an ambush, sweetie. Go anyway. With style."),
    OBJ("Go to Dock 8."),
    GOTO(CX(8, 30.0f), CX(4, 8.0f), 8.0f, GO_ANY, 0),
    CHECKPOINT(CX(8, 18.0f), CX(4, 8.0f), 1.5708f, -1),
    SPAWNV(1, VT_SPORTS, CX(8, 42.0f), CX(4, 9.0f), 1.5708f, MF_LOCKED),
    SPAWNV(2, VT_COMPACT, CX(8, 14.0f), CX(4, 3.0f), 1.5708f, 0),
    SPAWNP(0, PK_CONTACT, CX(8, 36.0f), CX(4, 4.0f), -1.57f, 60, "Lenny Two-Tone", 0),
    SAY("Lenny Two-Tone", "Kid! You came! Funny story: Corvina wants you gone, and I want her money. So..."),
    SAY("Lenny Two-Tone", "Boys? Make it quick. I've got a boat to catch."),
    DESPAWN(0),
    SPAWNP(1, PK_THUG, CX(8, 24.0f), CX(4, 16.0f), 0.0f, 40, "Tidewater Goon", 0),
    SPAWNP(2, PK_THUG, CX(8, 44.0f), CX(4, 16.0f), 0.0f, 40, "Tidewater Goon", 0),
    SPAWNP(3, PK_THUG, CX(9, 4.0f), CX(4, 4.0f), 0.0f, 40, "Tidewater Goon", 0),
    SPAWNP(4, PK_THUG, CX(7, 60.0f), CX(4, 4.0f), 0.0f, 40, "Tidewater Goon", 0),
    ROUTE(1, p9, 18.0f, RT_FLEE, MF_LOOP),
    OBJ("Deal with Lenny's goons!"),
    DEFEAT(1, 4),
    OBJ("Lenny's getting away! Grab a car and wreck his ride."),
    DESTROY(1, 260.0f),
    SAY("Lenny Two-Tone", "Ow! FINE! Corvina planned it all - she takes the deed, and you take the blame!"),
    SAY("Sam", "Thanks for the heads-up, Lenny. Now scram before I change my mind."),
    END,
};

// ---------------------------------------------------------------- 10. Harbor Lights (finale)
static const MStep m10[] = {
    TITLE("Harbor Lights", "Final Mission"),
    SAY("Auntie Pearl", "Corvina's at Warehouse 9 with the deed and every goon she owns. You don't owe her a thing."),
    SAY("Auntie Pearl", "Take my old confetti launcher. I was saving it for my birthday. This is better."),
    WEAPON(W_CONFETTI, 6),
    TIME(21.0f),
    OBJ("Head to Tidewater Warehouse 9."),
    GOTO(CX(4, 6.0f), HQ_Z, 10.0f, GO_ANY, 0),
    CHECKPOINT(CX(4, 6.0f), CX(4, 28.0f), 1.5708f, -1),
    SPAWNP(0, PK_THUG, CX(4, 46.0f), CX(4, 25.0f), 3.14f, 45, "Tidewater Goon", 0),
    SPAWNP(1, PK_THUG, CX(4, 46.0f), CX(4, 57.0f), 3.14f, 45, "Tidewater Goon", 0),
    SPAWNP(2, PK_THUG, CX(4, 14.0f), CX(4, 56.0f), 1.57f, 45, "Tidewater Goon", 0),
    SPAWNP(3, PK_THUG, CX(4, 14.0f), CX(4, 18.0f), 1.57f, 45, "Tidewater Goon", 0),
    OBJ("Break through Corvina's guards."),
    DEFEAT(0, 4),
    CHECKPOINT(CX(4, 6.0f), HQ_Z, 1.5708f, -1),
    SPAWNP(4, PK_BOSS, CX(4, 16.0f), HQ_Z, -1.57f, 260, "Madame Corvina", MF_CAPTAIN),
    SPAWNP(5, PK_THUG, CX(4, 16.0f), CX(4, 30.0f), -1.57f, 45, "Tidewater Goon", 0),
    SPAWNP(6, PK_THUG, CX(4, 16.0f), CX(4, 46.0f), -1.57f, 45, "Tidewater Goon", 0),
    SAY("Madame Corvina", "My broken-globe courier. You should have stayed broke."),
    SAY("Sam", "And you should've checked your own crate."),
    OBJ("Defeat Madame Corvina!"),
    DEFEAT(4, 3),
    SAY("Madame Corvina", "Impossible... my harbor... my GLOBES..."),
    HEAT(4),
    SAY("Sam", "The deed's mine. And so is every cop in Port Vesper, apparently."),
    LOSE_HEAT,
    OBJ("Head back to Auntie Pearl's."),
    GOTO(CX(16, 15.0f), CX(3, 38.0f), 5.0f, GO_ANY, 0),
    SAY("Auntie Pearl", "You did it! Debt gone, Corvina gone, and the harbor deed... in my noodle drawer. Partners?"),
    SAY("Sam", "Pearl & Kestrel Shipping. It has a ring to it."),
    SAY("Auntie Pearl", "Now help me carry these bowls. Free noodles for life, partner!"),
    END,
};

#define MDEF(n, giver, blurb, poi, col, rew, steps) { n, giver, blurb, poi, col, rew, steps, (int)(sizeof(steps) / sizeof(steps[0])) }

const MissionDef g_missions[] = {
    MDEF("Special Delivery", "Dot", "A fragile crate for the harbor. What could go wrong?", POI_DEPOT, C_DOT, 100, m1),
    MDEF("Hot Noodles", "Auntie Pearl", "Deliver Dragon Broth across town before it cools.", POI_PEARL, C_PEARL, 250, m2),
    MDEF("Tail Light", "Lenny Two-Tone", "Follow the Chrome Gulls courier to their stash.", POI_HQ, C_LENNY, 400, m3),
    MDEF("Lights Out", "Lenny Two-Tone", "Sneak into the scrapyard and steal the ledger.", POI_HQ, C_LENNY, 500, m4),
    MDEF("Yard Boss", "Lenny Two-Tone", "Big Rust wants a fair fight. Bring a bat.", POI_HQ, C_LENNY, 700, m5),
    MDEF("Sparrow Sprint", "Auntie Pearl", "Chase down the gossip selling your name.", POI_PEARL, C_PEARL, 400, m6),
    MDEF("Tide Runner", "Madame Corvina", "Speedboat run to the outer buoy.", POI_HQ, C_CORV, 800, m7),
    MDEF("Sweet Vault", "Madame Corvina", "Crack the vault at Vesper Savings, then vanish.", POI_HQ, C_CORV, 1500, m8),
    MDEF("Two-Tone Truth", "Auntie Pearl", "Walk into Lenny's ambush on purpose.", POI_PEARL, C_PEARL, 1000, m9),
    MDEF("Harbor Lights", "Auntie Pearl", "Take down Corvina and take back the harbor.", POI_PEARL, C_PEARL, 5000, m10),
};
const int g_missionCount = (int)(sizeof(g_missions) / sizeof(g_missions[0]));
