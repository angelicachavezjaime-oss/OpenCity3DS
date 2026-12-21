// side.c - see side.h
#include "gameplay/side.h"
#include "gameplay/player.h"
#include "gameplay/vehicle.h"
#include "gameplay/wanted.h"
#include "gameplay/mission.h"
#include "ai/peds.h"
#include "world/city.h"
#include "render/models.h"
#include "render/particles.h"
#include "audio/audio.h"
#include "ui/hud.h"
#include <stdio.h>
#include <string.h>

#define NODE(i) ((i) * 64.0f + 6.0f)

enum { ACT_NONE, ACT_RACE, ACT_GIG };

static const s8 kTapeCells[NUM_TAPES][2] = {
    { 14, 8 }, { 18, 12 }, { 20, 16 }, { 16, 18 }, { 12, 15 }, { 6, 9 }, { 2, 14 }, { 8, 16 }, { 3, 5 }, { 9, 4 },
    { 20, 3 }, { 27, 4 }, { 25, 14 }, { 29, 20 }, { 24, 28 }, { 15, 27 }, { 2, 24 }, { 7, 29 }, { 4, 21 }, { 30, 9 },
};
static V3 s_tapes[NUM_TAPES];

static const float kRaceCp[] = {
    NODE(21), NODE(16), NODE(25), NODE(16), NODE(25), NODE(9), NODE(17), NODE(9), NODE(17), NODE(13), NODE(21), NODE(13),
};
#define RACE_CPS ((int)(sizeof kRaceCp / sizeof kRaceCp[0] / 2))

static int   s_act = ACT_NONE;
static int   s_gig, s_gigStep, s_gigCount;
static V3    s_target;
static float s_timer = -1;
static char  s_obj[96];
static u32   s_slots[4];
static int   s_raceCp, s_raceCountdown;
static float s_raceT;
static int   s_jumpRamp = -1;
static V3    s_jumpFrom;
static int   s_poiReq = -1;
static float s_poiCool, s_stopT;

const char* side_gig_name(int k)
{
    static const char* n[GIG_COUNT] = { "Courier Run", "Taxi Fares", "Neighborhood Watch" };
    return (k >= 0 && k < GIG_COUNT) ? n[k] : "?";
}

void side_init(void)
{
    for (int i = 0; i < NUM_TAPES; i++) {
        int cx = kTapeCells[i][0], cz = kTapeCells[i][1];
        int c = (int)(hash3(cx, cz, 77) % 4);
        V3 a = city_sidewalk_corner(cx, cz, c), b = city_sidewalk_corner(cx, cz, c + 1);
        s_tapes[i] = v3_lerp(a, b, 0.3f);
    }
    s_act = ACT_NONE;
    s_timer = -1;
    for (int i = 0; i < 4; i++) s_slots[i] = 0xFFFFFFFFu;
}

V3   side_tape_pos(int i) { return s_tapes[clampi(i, 0, NUM_TAPES - 1)]; }
bool side_tape_taken(int i) { return (g.tapes >> i) & 1u; }
int  side_tapes_found(void) { int n = 0; for (int i = 0; i < NUM_TAPES; i++) n += side_tape_taken(i); return n; }
bool side_active(void) { return s_act != ACT_NONE; }
bool side_racing(void) { return s_act == ACT_RACE; }
const char* side_objective(void) { return s_act != ACT_NONE ? s_obj : ""; }
float side_timer(void) { return s_act != ACT_NONE ? s_timer : -1; }
int  side_race_player_cp(void) { return s_raceCp; }
int  side_poi_request(void) { int r = s_poiReq; s_poiReq = -1; return r; }

bool side_marker(V3* pos, u32* color)
{
    if (s_act == ACT_NONE) return false;
    *pos = s_target;
    *color = s_act == ACT_RACE ? 0x60FF60 : 0x60C0FF;
    return true;
}

static void free_slots(void)
{
    for (int i = 0; i < 4; i++) {
        int v = veh_from_handle(s_slots[i]);
        if (v >= 0 && !g.veh[v].playerIn) g.veh[v].active = false;
        int p = ped_from_handle(s_slots[i]);
        (void)p;
        s_slots[i] = 0xFFFFFFFFu;
    }
}

void side_cancel(void)
{
    if (s_act == ACT_GIG && s_gig == GIG_WATCH) {
        for (int i = 0; i < 4; i++) { int p = ped_from_handle(s_slots[i]); if (p >= 0) g.ped[p].active = false; s_slots[i] = 0xFFFFFFFFu; }
    } else if (s_act == ACT_RACE) free_slots();
    s_act = ACT_NONE;
    s_timer = -1;
}

// ------------------------------------------------------------------ stunt jumps
void side_jump_takeoff(int ramp, V3 pos)
{
    if (s_jumpRamp >= 0) return;
    s_jumpRamp = ramp;
    s_jumpFrom = pos;
}

void side_jump_land(V3 pos, float air)
{
    if (s_jumpRamp < 0) return;
    int r = s_jumpRamp;
    s_jumpRamp = -1;
    if (air < 0.9f) return;
    float d = dist2d(pos, s_jumpFrom);
    int bonus = 40 + (int)(d * 4.0f);
    g.stats[STAT_JUMPS]++;
    if (!((g.jumps >> r) & 1u)) {
        g.jumps |= 1u << r;
        bonus += 300;
        char sub[64];
        snprintf(sub, sizeof sub, "%.0f m, %.1f s air - unique jump %d/%d!", d, air, __builtin_popcount(g.jumps), city_ramp_count());
        hud_big("UNIQUE STUNT!", sub, 3.0f, 0xFFC040);
    } else {
        char sub[48];
        snprintf(sub, sizeof sub, "%.0f m, %.1f s of air", d, air);
        hud_big("STUNT JUMP!", sub, 2.5f, 0xFFC040);
    }
    game_add_cash(bonus, true);
    audio_sfx(SFX_PASS, 0.7f, 0);
}

// ------------------------------------------------------------------ race
void side_start_race(void)
{
    if (s_act != ACT_NONE || mission_active()) return;
    if (g.pl.state != PL_DRIVE) { hud_msg(0xFFB060, "You need a ride to race!"); return; }
    if (g.pl.cash < 100) { hud_msg(0xFFB060, "The entry fee is $100."); return; }
    game_add_cash(-100, true);
    s_act = ACT_RACE;
    s_raceCp = 0;
    s_raceCountdown = 3;
    s_raceT = 0;
    static const int types[3] = { VT_SPORTS, VT_SPORTS, VT_MOTO };
    V3 start = city_poi_door(POI_RACE);
    for (int i = 0; i < 3; i++) {
        V3 p = v3(start.x - 3.0f + (i % 2) * 6.0f, 0, start.z - 8.0f - i * 6.0f);
        if (i == 2) p.x = start.x + 3.0f;
        int vi = vehicle_spawn(types[i], p, 0.0f, AI_PARKED);
        if (vi < 0) continue;
        Vehicle* v = &g.veh[vi];
        v->hasDriver = true;
        v->locked = true;
        v->checkpoint = 0;
        v->paint = i == 0 ? 0x30C0F0 : i == 1 ? 0xF04080 : 0x80F040;
        vehicle_set_route(vi, kRaceCp, RACE_CPS, 0.0f, AI_RACER, false);
        s_slots[i] = veh_handle(vi);
    }
    snprintf(s_obj, sizeof s_obj, "Street race! Hit every checkpoint first.");
    s_target = v3(kRaceCp[0], 0, kRaceCp[1]);
    hud_big("STREET RACE", "3 rivals, 6 checkpoints", 2.0f, 0x60FF60);
}

int side_race_rank(void)
{
    int rank = 1;
    V3 next = v3(kRaceCp[clampi(s_raceCp, 0, RACE_CPS - 1) * 2], 0, kRaceCp[clampi(s_raceCp, 0, RACE_CPS - 1) * 2 + 1]);
    for (int i = 0; i < 3; i++) {
        int vi = veh_from_handle(s_slots[i]);
        if (vi < 0) continue;
        Vehicle* v = &g.veh[vi];
        if (v->checkpoint > s_raceCp || (v->checkpoint == s_raceCp && dist2d(v->pos, next) < dist2d(g.pl.pos, next))) rank++;
    }
    return rank;
}

static void race_update(float dt)
{
    s_raceT += dt;
    if (s_raceCountdown > 0) {
        int c = 3 - (int)s_raceT;
        if (c < s_raceCountdown && c >= 0) {
            s_raceCountdown = c;
            char t[8];
            snprintf(t, sizeof t, c > 0 ? "%d" : "GO!", c);
            hud_big(t, "", 0.9f, 0x60FF60);
            audio_sfx(c > 0 ? SFX_BLIP : SFX_CHECK, 1.0f, 0);
            if (c == 0) {
                for (int i = 0; i < 3; i++) {
                    int vi = veh_from_handle(s_slots[i]);
                    if (vi >= 0) g.veh[vi].routeSpeed = i == 2 ? 30.0f : 34.0f;
                }
            }
        }
        return;
    }
    if (g.pl.state != PL_DRIVE) { hud_msg(0xFFB060, "You left your ride - race over."); side_cancel(); return; }
    s_target = v3(kRaceCp[s_raceCp * 2], 0, kRaceCp[s_raceCp * 2 + 1]);
    if (dist2d(g.pl.pos, s_target) < 11.0f) {
        s_raceCp++;
        audio_sfx(SFX_CHECK, 1.0f, 0);
        if (s_raceCp >= RACE_CPS) {
            int rank = side_race_rank();
            if (rank == 1) {
                g.racesWon++;
                hud_big("YOU WIN!", "+$600 and bragging rights", 3.0f, 0x60FF60);
                game_add_cash(600, false);
                audio_sfx(SFX_PASS, 1.0f, 0);
            } else {
                char sub[40];
                snprintf(sub, sizeof sub, "You finished #%d. Try again!", rank);
                hud_big("RACE OVER", sub, 3.0f, 0xFFB060);
            }
            side_cancel();
            return;
        }
    }
    snprintf(s_obj, sizeof s_obj, "Race: checkpoint %d/%d - position %d/4", s_raceCp + 1, RACE_CPS, side_race_rank());
}

// ------------------------------------------------------------------ gigs
static V3 random_spot(float minD, float maxD)
{
    int bx, bz, c;
    V3 p = city_random_sidewalk(&g.rng, g.pl.pos, minD, maxD, &bx, &bz, &c);
    if (bx < 0) {
        // fall back to a lane point
        float yaw; int ni, nj, dx, dz;
        if (!city_random_lane(&g.rng, g.pl.pos, minD, maxD, &p, &yaw, &ni, &nj, &dx, &dz)) p = g.pl.pos;
    }
    return p;
}

static void gig_next(void)
{
    s_gigStep = 0;
    switch (s_gig) {
        case GIG_COURIER:
            s_target = random_spot(150.0f, 380.0f);
            s_timer = dist2d(s_target, g.pl.pos) / 11.0f + 18.0f;
            snprintf(s_obj, sizeof s_obj, "Courier: pick up the parcel (%d/3).", s_gigCount + 1);
            break;
        case GIG_TAXI: {
            s_target = random_spot(80.0f, 260.0f);
            int p = ped_spawn(PK_CONTACT, s_target, 0);
            if (p >= 0) { g.ped[p].mission = true; s_slots[0] = ped_handle(p); }
            s_timer = -1;
            snprintf(s_obj, sizeof s_obj, "Taxi: pick up your fare.");
        } break;
        case GIG_WATCH: {
            V3 p = random_spot(60.0f, 140.0f);
            int pi = ped_spawn(PK_THUG, p, 0);
            if (pi >= 0) { g.ped[pi].hostile = false; g.ped[pi].mission = true; g.ped[pi].name = "Troublemaker"; s_slots[0] = ped_handle(pi); }
            s_target = p;
            s_timer = -1;
            snprintf(s_obj, sizeof s_obj, "Neighborhood Watch: stop troublemaker %d/3.", s_gigCount + 1);
        } break;
    }
}

void side_start_gig(int kind)
{
    if (s_act != ACT_NONE || mission_active()) { hud_msg(0xFFB060, "Finish what you're doing first."); return; }
    if (kind == GIG_TAXI && !player_driving_type(VT_TAXI)) { hud_msg(0xFFB060, "Taxi fares need a taxi. Borrow one!"); return; }
    if (kind == GIG_COURIER && g.pl.state != PL_DRIVE) { hud_msg(0xFFB060, "Courier runs need a vehicle."); return; }
    s_act = ACT_GIG;
    s_gig = kind;
    s_gigCount = 0;
    for (int i = 0; i < 4; i++) s_slots[i] = 0xFFFFFFFFu;
    hud_big(side_gig_name(kind), "Gig started", 2.0f, 0x60C0FF);
    gig_next();
}

static void gig_done(int pay)
{
    game_add_cash(pay, true);
    audio_sfx(SFX_COIN, 1.0f, 0);
    s_gigCount++;
    g.gigsDone++;
    if (s_gigCount >= (s_gig == GIG_TAXI ? 5 : 3)) {
        hud_big("GIG COMPLETE", "Nice hustle!", 2.5f, 0x60C0FF);
        game_add_cash(150, true);
        side_cancel();
        return;
    }
    gig_next();
}

static void gig_update(float dt)
{
    if (s_timer >= 0) {
        s_timer -= dt;
        if (s_timer <= 0) { hud_big("GIG FAILED", "Out of time.", 2.5f, 0xFF6060); audio_sfx(SFX_FAIL, 1, 0); side_cancel(); return; }
    }
    switch (s_gig) {
        case GIG_COURIER:
            if (g.pl.state != PL_DRIVE) { snprintf(s_obj, sizeof s_obj, "Get back in a vehicle!"); break; }
            if (dist2d(g.pl.pos, s_target) < 6.0f) {
                if (s_gigStep == 0) {
                    audio_sfx(SFX_PICKUP, 1, 0);
                    s_gigStep = 1;
                    s_target = random_spot(200.0f, 450.0f);
                    s_timer = dist2d(s_target, g.pl.pos) / 11.0f + 20.0f;
                    snprintf(s_obj, sizeof s_obj, "Courier: deliver the parcel!");
                } else gig_done(60 + (int)(s_timer * 2.0f));
            }
            break;
        case GIG_TAXI: {
            if (!player_driving_type(VT_TAXI)) { hud_msg(0xFFB060, "You left the taxi - fares over."); side_cancel(); return; }
            Vehicle* v = &g.veh[g.pl.veh];
            if (s_gigStep == 0) {
                int p = ped_from_handle(s_slots[0]);
                if (p < 0) { gig_next(); break; }
                s_target = g.ped[p].pos;
                if (dist2d(v->pos, s_target) < 7.0f && fabsf(v->speed) < 2.0f) {
                    g.ped[p].active = false;
                    s_gigStep = 1;
                    s_target = random_spot(200.0f, 550.0f);
                    s_timer = dist2d(s_target, g.pl.pos) / 10.0f + 25.0f;
                    audio_sfx(SFX_DOOR, 1, 0);
                    snprintf(s_obj, sizeof s_obj, "Taxi: drive your fare to the marker.");
                }
            } else if (dist2d(v->pos, s_target) < 7.0f && fabsf(v->speed) < 3.0f) {
                gig_done(40 + (int)(dist2d(s_target, g.pl.pos) * 0.1f) + (int)(s_timer * 1.5f));
            }
        } break;
        case GIG_WATCH: {
            int p = ped_from_handle(s_slots[0]);
            if (p < 0) { gig_next(); break; }
            Ped* e = &g.ped[p];
            s_target = e->pos;
            if (!e->hostile && dist2d(g.pl.pos, e->pos) < 15.0f) { e->hostile = true; e->state = PS_CHASE; hud_msg(0xFF8060, "\"You lookin' at me?\""); }
            if (ped_is_ko(p)) { e->mission = false; gig_done(120); }
        } break;
    }
}

// ------------------------------------------------------------------ POIs
static void poi_update(float dt)
{
    if (s_poiCool > 0) s_poiCool -= dt;
    if (g.pl.state == PL_FOOT && g.pl.interact) {
        int poi = city_poi_at(g.pl.pos, 2.6f);
        if (poi >= 0) s_poiReq = poi;
    }
    if (g.pl.state == PL_DRIVE && g.pl.veh >= 0 && s_poiCool <= 0) {
        Vehicle* v = &g.veh[g.pl.veh];
        int poi = city_poi_at(v->pos, 5.0f);
        if (poi >= 0 && fabsf(v->speed) < 1.5f) s_stopT += dt; else s_stopT = 0;
        if (s_stopT > 0.6f) {
            s_stopT = 0;
            s_poiCool = 6.0f;
            if (poi == POI_SPRAY) {
                if (g.pl.cash < 100) hud_msg(0xFFB060, "Spray Away: $100, please.");
                else {
                    game_add_cash(-100, true);
                    static const u32 pal[] = { 0xE05050, 0x4A78C8, 0xF0C020, 0x50B070, 0xA050C0, 0xF08030, 0x60C0D0 };
                    v->paint = pal[rng_int(&g.rng, 7)];
                    v->health = veh_def(v->type)->health;
                    wanted_clear();
                    particles_spawn(P_SMOKE, v->pos, 12);
                    hud_big("FRESH PAINT", "Heat cleared, dents fixed.", 2.5f, 0x80FF60);
                    audio_sfx(SFX_PASS, 0.8f, 0);
                }
            } else if (poi == POI_SAFEHOUSE) {
                g.garageVeh = v->type;
                hud_big("PARKED", "Your ride is stored in the safehouse garage.", 2.5f, 0x50E0FF);
                game_save();
            } else if (poi == POI_RACE) {
                side_start_race();
            }
        }
    }
}

void side_update(float dt)
{
    // tapes
    for (int i = 0; i < NUM_TAPES; i++) {
        if (side_tape_taken(i)) continue;
        if (dist2d_sq(g.pl.pos, s_tapes[i]) < 1.6f * 1.6f && g.pl.state == PL_FOOT) {
            g.tapes |= 1u << i;
            int n = side_tapes_found();
            char sub[48];
            snprintf(sub, sizeof sub, "Lost mixtape %d/%d found! +$100", n, NUM_TAPES);
            hud_big("HIDDEN TAPE", sub, 2.5f, 0xFF70C0);
            game_add_cash(100, false);
            audio_sfx(SFX_PICKUP, 1.0f, 0);
            if (n == NUM_TAPES) {
                hud_big("ALL TAPES!", "The Confetti Launcher is yours. Forever.", 3.5f, 0xFF70C0);
                player_give_weapon(W_CONFETTI, 20);
            }
        }
    }
    if (s_act == ACT_RACE) race_update(dt);
    else if (s_act == ACT_GIG) gig_update(dt);
    poi_update(dt);
}

void side_draw(void)
{
    float t = g.time;
    for (int i = 0; i < NUM_TAPES; i++) {
        if (side_tape_taken(i)) continue;
        if (dist2d_sq(g.pl.pos, s_tapes[i]) > 70.0f * 70.0f) continue;
        draw_tape(s_tapes[i], t + i);
    }
    // POI door markers (small, only nearby)
    for (int i = 0; i < POI_COUNT; i++) {
        V3 d = city_poi_door(i);
        if (dist2d_sq(g.pl.pos, d) > 60.0f * 60.0f) continue;
        if (i == POI_DOCK) continue;
        int shape = i == POI_SAFEHOUSE ? 2 : (i == POI_RACE ? 3 : 1);
        draw_marker(d, city_poi(i)->sign, t, shape);
    }
    if (s_act != ACT_NONE) draw_marker(s_target, s_act == ACT_RACE ? 0x60FF60 : 0x60C0FF, t, s_act == ACT_RACE ? 3 : 0);
}
