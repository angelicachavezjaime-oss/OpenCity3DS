// combat.c - see combat.h
#include "gameplay/combat.h"
#include "gameplay/player.h"
#include "gameplay/vehicle.h"
#include "gameplay/wanted.h"
#include "ai/peds.h"
#include "world/city.h"
#include "render/particles.h"
#include "render/camera.h"
#include "render/gfx3d.h"
#include "engine/config.h"
#include "audio/audio.h"
#include "ui/hud.h"
#include <string.h>

static int s_combo;

void combat_clear(void) { memset(g.proj, 0, sizeof g.proj); }

static void crime_for(const Ped* p, float base)
{
    if (p->kind == PK_COP || p->kind == PK_SWAT) wanted_crime(base * 3.0f, p->pos);
    else if (p->kind == PK_CIV || p->kind == PK_CONTACT || p->kind == PK_RUNNER) wanted_crime(base, p->pos);
}

void combat_player_attack(void)
{
    Player* pl = &g.pl;
    const WeaponDef* w = weapon_def(pl->weapon);
    if (!w->ranged) {
        float dmg = w->damage * (1.0f + pl->skills[SK_STRENGTH] * 0.008f);
        int flags = HIT_BYPLAYER;
        s_combo++;
        if (pl->weapon == W_BAT) flags |= HIT_KNOCK;
        if (pl->weapon == W_BATON) flags |= HIT_STUN;
        if (pl->weapon == W_FISTS && s_combo % 3 == 0) flags |= HIT_KNOCK;
        int hits = 0;
        for (int i = 0; i < MAX_PEDS; i++) {
            Ped* p = &g.ped[i];
            if (!p->active || p->state == PS_KO) continue;
            float d = dist2d(pl->pos, p->pos);
            if (d > w->range + 0.3f * p->scale) continue;
            float a = fabsf(wrap_pi(yaw_to(pl->pos, p->pos) - pl->yaw));
            if (a > 1.2f && d > 0.8f) continue;
            if (fabsf(p->pos.y - pl->pos.y) > 1.2f) continue;
            bool wasDown = ped_is_down(i);
            ped_hit(i, dmg, pl->pos, flags | (wasDown ? 0 : 0), v3(0, 0, 0));
            crime_for(p, 0.25f);
            hits++;
        }
        if (hits) {
            audio_sfx(pl->weapon == W_BATON ? SFX_ZAP : SFX_PUNCH, 1.0f, 0);
            camera_shake(0.12f);
            pl->skills[SK_STRENGTH] = minf(100, pl->skills[SK_STRENGTH] + 0.4f);
            game_chaos(pl->pos, 12.0f);
        } else audio_sfx(SFX_WHOOSH, 0.5f, 0);
        return;
    }
    if (pl->ammo[pl->weapon] <= 0) {
        hud_msg(0xFFB060, "Out of ammo! Back to fists.");
        pl->weapon = W_FISTS;
        return;
    }
    pl->ammo[pl->weapon]--;
    V3 muzzle = v3(pl->pos.x + sinf(pl->yaw) * 0.5f, pl->pos.y + 1.3f, pl->pos.z + cosf(pl->yaw) * 0.5f);
    V3 dir;
    if (pl->aiming) {
        dir = v3(sinf(pl->aimYaw) * cosf(pl->aimPitch), sinf(pl->aimPitch), cosf(pl->aimYaw) * cosf(pl->aimPitch));
    } else {
        static const float kCone[3] = { 0.05f, 0.25f, 0.5f };
        float cone = kCone[clampi(cfg.aimAssist, 0, 2)] + pl->skills[SK_SHOOT] * 0.002f;
        int t = pl->lock >= 0 ? pl->lock : ped_find_target(pl->pos, pl->yaw, w->range, cone);
        if (t >= 0) {
            Ped* p = &g.ped[t];
            dir = v3_norm(v3_sub(v3(p->pos.x, p->pos.y + 1.0f * p->scale, p->pos.z), muzzle));
            pl->yaw = yaw_to(pl->pos, p->pos);
        } else dir = heading_fwd(pl->yaw);
    }
    combat_fire(pl->weapon, muzzle, dir, 0);
    game_chaos(pl->pos, 14.0f);
    // firing near police is a crime
    for (int i = 0; i < MAX_PEDS; i++)
        if (g.ped[i].active && g.ped[i].kind == PK_COP && dist2d(g.ped[i].pos, pl->pos) < 25.0f) { wanted_crime(0.15f, pl->pos); break; }
}

void combat_fire(int weapon, V3 from, V3 dir, int owner)
{
    for (int i = 0; i < MAX_PROJ; i++) {
        Projectile* p = &g.proj[i];
        if (p->active) continue;
        const WeaponDef* w = weapon_def(weapon);
        p->active = true;
        p->type = (u8)weapon;
        p->owner = (u8)owner;
        p->pos = from;
        p->vel = v3_scale(dir, w->projSpeed);
        if (weapon == W_CONFETTI) p->vel.y += 5.0f;
        p->life = weapon == W_CONFETTI ? 3.0f : 1.6f;
        audio_sfx(weapon == W_NETGUN ? SFX_NET : weapon == W_CONFETTI ? SFX_WHOOSH : SFX_SPLASH, owner ? 0.5f : 0.8f, 0);
        return;
    }
}

static void explode(V3 pos, int owner)
{
    particles_spawn(P_CONFETTI, pos, 34);
    particles_spawn(P_STAR, pos, 8);
    particles_spawn(P_SMOKE, pos, 4);
    audio_sfx(SFX_CONFETTI, 1.0f, 0);
    if (dist2d(pos, g.pl.pos) < 30.0f) camera_shake(0.45f);
    game_chaos(pos, 26.0f);
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (!p->active || p->state == PS_KO) continue;
        float d = v3_len(v3_sub(p->pos, pos));
        if (d > 4.5f) continue;
        V3 away = v3_norm(v3_sub(p->pos, pos));
        ped_hit(i, 30.0f * (1.0f - d / 6.0f), pos, HIT_KNOCK | HIT_BIG | (owner == 0 ? HIT_BYPLAYER : 0),
                v3(away.x * 7.0f, 5.0f, away.z * 7.0f));
        if (owner == 0) crime_for(p, 0.4f);
    }
    if (g.pl.state == PL_FOOT && v3_len(v3_sub(g.pl.pos, pos)) < 4.0f)
        player_hurt(owner == 0 ? 6.0f : 16.0f * diff_enemy_damage(), pos, HIT_KNOCK);
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active) continue;
        if (dist2d(v->pos, pos) < 5.0f && fabsf(v->pos.y - pos.y) < 4.0f) {
            vehicle_damage(i, 160.0f, owner == 0);
            v->vy = 3.0f;
            v->bounceVel += 1.5f;
        }
    }
}

void combat_update(float dt)
{
    for (int i = 0; i < MAX_PROJ; i++) {
        Projectile* p = &g.proj[i];
        if (!p->active) continue;
        p->life -= dt;
        float grav = p->type == W_CONFETTI ? 9.8f : p->type == W_NETGUN ? 2.5f : 0.6f;
        V3 prev = p->pos;
        p->vel.y -= grav * dt;
        p->pos = v3_madd(p->pos, p->vel, dt);
        bool die = false;
        const WeaponDef* w = weapon_def(p->type);
        if (p->owner == 0) {
            for (int k = 0; k < MAX_PEDS && !die; k++) {
                Ped* e = &g.ped[k];
                if (!e->active || e->state == PS_KO) continue;
                V3 c = v3(e->pos.x, e->pos.y + 0.9f * e->scale, e->pos.z);
                if (v3_len(v3_sub(c, p->pos)) > 0.75f * e->scale) continue;
                if (p->type == W_CONFETTI) { explode(p->pos, 0); }
                else {
                    int fl = HIT_BYPLAYER | (p->type == W_NETGUN ? HIT_NET : HIT_SPLASH);
                    ped_hit(k, w->damage * (1.0f + g.pl.skills[SK_SHOOT] * 0.005f), prev, fl, v3(0, 0, 0));
                    crime_for(e, 0.2f);
                    g.pl.skills[SK_SHOOT] = minf(100, g.pl.skills[SK_SHOOT] + 0.3f);
                    particles_spawn(p->type == W_NETGUN ? P_NET : P_SPLASH, p->pos, 6);
                }
                die = true;
            }
        } else if (g.pl.state != PL_KO) {
            if (g.pl.state == PL_FOOT) {
                V3 c = v3(g.pl.pos.x, g.pl.pos.y + 1.0f, g.pl.pos.z);
                if (v3_len(v3_sub(c, p->pos)) < 0.75f) {
                    player_hurt(w->damage * 0.8f * diff_enemy_damage(), prev, 0);
                    particles_spawn(P_SPLASH, p->pos, 6);
                    die = true;
                }
            } else if (g.pl.veh >= 0 && dist2d(g.veh[g.pl.veh].pos, p->pos) < 2.0f) {
                vehicle_damage(g.pl.veh, w->damage * 2.0f * diff_enemy_damage(), 0);
                particles_spawn(P_SPLASH, p->pos, 4);
                die = true;
            }
        }
        if (!die) {
            for (int k = 0; k < MAX_VEH; k++) {
                Vehicle* v = &g.veh[k];
                if (!v->active || veh_def(v->type)->air) continue;
                if (p->owner == 1 && v->playerIn) continue;
                if (p->owner == 0 && v->playerIn) continue;
                if (dist2d(v->pos, p->pos) < veh_def(v->type)->width * 0.6f + 0.3f &&
                    p->pos.y < v->pos.y + veh_def(v->type)->height + 0.3f) {
                    if (p->type == W_CONFETTI) explode(p->pos, p->owner);
                    else { vehicle_damage(k, w->damage * 1.5f, p->owner == 0); particles_spawn(P_SPLASH, p->pos, 4); }
                    die = true;
                    break;
                }
            }
        }
        if (!die && (p->pos.y <= city_ground_y(p->pos.x, p->pos.z) + 0.05f || city_ray_frac(prev, p->pos) < 1.0f)) {
            if (p->type == W_CONFETTI) explode(p->pos, p->owner);
            else particles_spawn(p->type == W_NETGUN ? P_NET : P_SPLASH, p->pos, 5);
            die = true;
        }
        if (!die && p->life <= 0) {
            if (p->type == W_CONFETTI) explode(p->pos, p->owner);
            die = true;
        }
        if (die) p->active = false;
    }
}

void combat_draw(void)
{
    for (int i = 0; i < MAX_PROJ; i++) {
        Projectile* p = &g.proj[i];
        if (!p->active) continue;
        Mat34 m;
        float yaw = atan2f(p->vel.x, p->vel.z);
        switch (p->type) {
            case W_NETGUN:
                mat34_trs(&m, p->pos, g.time * 8.0f, 0, 0, v3(0.6f, 0.05f, 0.6f));
                dyn_box(&m, 0xF0F0F0, A_SOLID);
                break;
            case W_CONFETTI:
                mat34_trs(&m, v3(p->pos.x, p->pos.y - 0.15f, p->pos.z), g.time * 6.0f, g.time * 4.0f, 0, v3(0.3f, 0.3f, 0.3f));
                dyn_box(&m, 0xFF60C0, A_GLOW);
                break;
            default:
                mat34_trs(&m, v3(p->pos.x, p->pos.y - 0.06f, p->pos.z), yaw, 0, 0, v3(0.1f, 0.12f, 0.5f));
                dyn_box(&m, 0x60C0FF, A_GLOW);
                break;
        }
    }
}
