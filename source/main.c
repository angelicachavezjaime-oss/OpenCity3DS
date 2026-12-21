// main.c - Open City 3DS: app states, main loop, rendering, loading screen.
//
// Logic runs at a fixed 30 Hz step (up to 3 catch-up steps per frame); the
// renderer is locked to 30 FPS in game (60 FPS in menus/loading). The top
// screen renders in stereo when the 3D slider is up (with reduced detail).
#include <3ds.h>
#include <citro2d.h>
#include <citro3d.h>
#include <string.h>

#include "game.h"
#include "engine/log.h"
#include "engine/input.h"
#include "engine/config.h"
#include "engine/save.h"
#include "render/gfx3d.h"
#include "render/models.h"
#include "render/particles.h"
#include "render/camera.h"
#include "world/city.h"
#include "world/sky.h"
#include "gameplay/player.h"
#include "gameplay/vehicle.h"
#include "gameplay/combat.h"
#include "gameplay/wanted.h"
#include "gameplay/mission.h"
#include "gameplay/side.h"
#include "ai/traffic.h"
#include "ai/peds.h"
#include "audio/audio.h"
#include "ui/ui2d.h"
#include "ui/hud.h"
#include "ui/menus.h"
#include "ui/screens.h"
#include "ui/text.h"
#include "ui/intro.h"
#include "ui/strings.h"
#include "ui/maptiles.h"
#include "ui/mapscreen.h"
#include "world/places.h"
#include "gameplay/gps.h"

#define POOL_VERTS (76 * 3600)
#define STEP       (1.0f / 30.0f)
#define VBLANK     (1.0f / 59.8261f)   // 3DS display refresh period

static inline float ticks_s(u64 t) { return (float)((double)t / (double)SYSCLOCK_ARM11); }

enum { ST_BOOT, ST_LOADING, ST_TITLE, ST_CREATOR, ST_GAME, ST_CREDITS, ST_TEXTTEST, ST_FATAL };

static int   s_state = ST_BOOT;
static float s_titleAge;
static float s_appT;
static bool  s_hasSave;
static bool  s_isNew3ds;
static C3D_RenderTarget* s_bottom;
static aptHookCookie s_hook;
static volatile bool s_autoPause;
static const char* s_fatal = "";
static C3D_RenderTarget* s_fallback[2];   // used before gfx3d exists (boot) and on fatal errors

// loading
static int   s_loadStep;
static float s_loadProgress;
static bool  s_loadDone;
static float s_loadDoneT;

// performance / dynamic quality
static float s_fps = 30, s_frameMs, s_updMs, s_cpuMs, s_graph[64];
static int   s_graphI;
static float s_drawDist = 165.0f, s_dynDraw = 165.0f;
static int   s_slowFrames, s_fastFrames;

static const V3 kTitleCenter = { 17 * 64.0f + 32.0f, 22.0f, 15 * 64.0f + 32.0f };

// ------------------------------------------------------------------ APT hook (HOME, sleep, exit)
static void apt_hook(APT_HookType t, void* param)
{
    (void)param;
    switch (t) {
        case APTHOOK_ONSUSPEND:
        case APTHOOK_ONSLEEP:
            audio_pause_all(true);
            log_flush();
            break;
        case APTHOOK_ONRESTORE:
        case APTHOOK_ONWAKEUP:
            audio_pause_all(false);
            s_autoPause = true;
            break;
        case APTHOOK_ONEXIT:
            log_flush();
            break;
        default: break;
    }
}

// ------------------------------------------------------------------ quality
static float base_draw_dist(void)
{
    static const float q[3] = { 130.0f, 165.0f, 200.0f };
    float d = q[clampi(cfg.quality, 0, 2)];
    if (s_isNew3ds) d += 40.0f;
    return d;
}

static float density_mul(float slider)
{
    static const float q[3] = { 0.55f, 0.8f, 1.0f };
    float m = q[clampi(cfg.quality, 0, 2)];
    if (s_isNew3ds) m *= 1.15f;
    if (slider > 0.01f && cfg.stereoReduce) m *= 0.75f;
    return m;
}

// ------------------------------------------------------------------ game flow
static void enter_game(void)
{
    vehicles_clear(false);
    peds_clear(false);
    combat_clear();
    particles_clear();
    mission_reset();
    side_init();
    menus_reset();
    hud_reset();
    camera_reset();
    g.heat = 0;
    if (g.garageVeh != 0xFF && g.garageVeh < VT_COUNT && !veh_def(g.garageVeh)->water && !veh_def(g.garageVeh)->air) {
        V3 d = city_poi_door(POI_SAFEHOUSE);
        int vi = vehicle_spawn(g.garageVeh, v3(d.x - 10.5f, 0, d.z - 8.0f), 0.0f, AI_PARKED);
        if (vi >= 0) { g.veh[vi].mission = true; g.veh[vi].hasDriver = false; }
    }
    places_refresh();
    // stream the neighborhood before the first frame
    city_stream(g.pl.pos, s_drawDist + 64.0f, 64);
    s_state = ST_GAME;
    C3D_FrameRate(30.0f);
    ui_fade_kick(3, 0.6f);
}

static void go_title(void)
{
    vehicles_clear(false);
    peds_clear(false);
    mission_reset();
    side_cancel();
    menus_reset();
    audio_engine(false, 0);
    audio_siren(false);
    audio_heli(false);
    camera_reset();
    camera_orbit(kTitleCenter, 170.0f, 75.0f, 0.06f);
    g.timeOfDay = 18.2f;
    g.weather = WX_CLEAR;
    g.rain = 0;
    g.weatherT = 0;
    s_hasSave = save_exists();
    s_titleAge = 0;
    s_state = ST_TITLE;
    C3D_FrameRate(60.0f);
    ui_fade_kick(3, 0.5f);
}

static void game_step(float dt, float slider)
{
    g.time += dt;
    g.playAccum += dt;
    while (g.playAccum >= 1.0f) { g.playAccum -= 1.0f; g.playSeconds++; }
    float dens = density_mul(slider);
    player_update(dt);
    vehicles_update(dt);
    traffic_update(dt, dens);
    peds_update(dt, dens);
    combat_update(dt);
    wanted_update(dt);
    mission_update(dt);
    side_update(dt);
    places_update(dt);
    gps_update(dt);
    particles_update(dt);
    sky_update(dt);
    hud_update(dt);
    camera_update(dt);
}

static void update_music(void)
{
    if (s_state != ST_GAME) { if (audio_song_ready(SONG_TITLE)) audio_play_song(SONG_TITLE); audio_music_duck(1.0f); return; }
    if (g.radio > 0) audio_play_song(g.radio);
    else audio_play_song(-1);
    audio_music_duck(g.pl.state == PL_DRIVE ? 1.0f : 0.45f);
}

static void game_frame_logic(float frameDt, float slider)
{
    // fast travel: fade out, move, fade back in
    if (gps_travel_update(frameDt)) gps_travel_arrive(s_drawDist + 64.0f);
    // the helicopter tour: B or START skips it, otherwise the player just enjoys the view
    if (camera_touring()) {
        if (in.down & (KEY_B | KEY_START)) camera_tour(0.01f);
        in.sx = in.sy = in.smag = 0;
        in.down = in.held = in.up = 0;
    }
    // menus that open themselves
    if (s_autoPause && menus_current() == MENU_NONE) menus_open(MENU_PHONE);
    s_autoPause = false;
    if (menus_current() == MENU_NONE) {
        if (mission_state() == MS_PASSED) menus_open(MENU_RESULT);
        else if (mission_state() == MS_FAILED) menus_open(MENU_FAILED);
        else if ((g.pl.state == PL_KO || g.pl.state == PL_NABBED) && g.pl.koT > 1.8f && !mission_active()) menus_open(MENU_KO);
    }
    if (menus_current() == MENU_NONE) {
        if ((in.held & KEY_L) && (in.held & KEY_R) && (in.down & KEY_SELECT)) menus_open(MENU_DEBUG);
        else if (act_down(ACT_PAUSE)) menus_open(MENU_PHONE);
        else if (act_down(ACT_MAP)) menus_open(MENU_MAP);
        else {
            int poi = side_poi_request();
            int pr = places_request();
            switch (poi) {
                case POI_CASINO: menus_open(MENU_CASINO); break;
                case -1:
                    if (pr >= 0) menus_open_place(pr);
                    break;
                default: {
                    int pi = places_for_poi(poi);
                    if (pi >= 0) menus_open_place(pi);
                    else hud_msg(city_poi(poi)->sign, "%s: %s", city_poi(poi)->name, city_poi(poi)->blurb);
                } break;
            }
        }
    }
    if (menus_current() != MENU_NONE) {
        menus_update(frameDt);
        audio_engine(false, 0);
    } else if (gps_traveling()) {
        audio_engine(false, 0);       // the screen is fading out for fast travel: hold still
    } else {
        // Advance the world by exactly this frame's duration, in 1-3 equal steps. (A fixed
        // 1/30 s step against a frame clock of 33/34 ms gave 0 steps on some frames and 2 on
        // the next, which made everything stutter.)
        int steps = (int)(frameDt / STEP + 0.5f);
        if (steps < 1) steps = 1;
        if (steps > 3) steps = 3;
        float h = minf(frameDt / (float)steps, STEP * 1.6f);
        u32 keepDown = in.down, keepUp = in.up;
        bool keepTouch = in.touchDown;
        for (int k = 0; k < steps; k++) {
            game_step(h, slider);
            // input edges belong to the first step only
            in.down = 0; in.up = 0; in.touchDown = false;
        }
        // restore edges for the bottom-screen buttons drawn later this frame
        in.down = keepDown; in.up = keepUp; in.touchDown = keepTouch;
    }
    switch (menus_request()) {
        case REQ_QUIT_TITLE: go_title(); break;
        case REQ_CREDITS_END: credits_reset(true); s_state = ST_CREDITS; C3D_FrameRate(60.0f); ui_fade_kick(3, 0.6f); break;
        case REQ_TEXTTEST: text_test_reset(); s_state = ST_TEXTTEST; C3D_FrameRate(60.0f); break;
        default: break;
    }
}

// ------------------------------------------------------------------ loading
static void loading_step(void)
{
    switch (s_loadStep) {
        case 0:   // renderer
            if (!gfx3d_init(POOL_VERTS)) {
                s_fatal = "Graphics init failed (not enough linear memory?)";
                LOGE("%s", s_fatal);
                gfx3d_exit();
                // recreate the 2D fallback targets so they are linked to the screens again
                for (int i = 0; i < 2; i++) if (s_fallback[i]) { C3D_RenderTargetDelete(s_fallback[i]); s_fallback[i] = NULL; }
                s_state = ST_FATAL;
                return;
            }
            // the 3D targets now own the top-screen outputs: free the boot fallbacks (saves ~1 MB of VRAM)
            for (int i = 0; i < 2; i++) if (s_fallback[i]) { C3D_RenderTargetDelete(s_fallback[i]); s_fallback[i] = NULL; }
            s_loadStep++; s_loadProgress = 0.06f;
            break;
        case 1:   // fonts are already up; models + city tables
            city_init();
            models_init();
            side_init();
            mission_reset();
            loading_set_3d_ready(true);
            s_loadStep++; s_loadProgress = 0.10f;
            break;
        case 2: { // city layout + collision
            int left = city_build_collision(64);
            s_loadProgress = 0.10f + 0.26f * (1.0f - left / (float)(GRID * GRID));
            if (left == 0) s_loadStep++;
        } break;
        case 3: { // audio synthesis (sound effects were made before the boot sequence)
            int total = audio_build_total();
            int left = audio_build_step();
            s_loadProgress = 0.36f + 0.36f * (1.0f - (float)left / (float)(total > 0 ? total : 1));
            if (left == 0) s_loadStep++;
        } break;
        case 4: { // stream the first chunks of the city
            static int built = 0;
            camera_orbit(kTitleCenter, 170.0f, 75.0f, 0.06f);
            camera_update(0.0f);
            Cam cam;
            camera_get(&cam);
            city_stream(cam.pos, 230.0f, 3);
            built += 3;
            s_loadProgress = 0.72f + 0.24f * clampf(built / 48.0f, 0, 1);
            if (built >= 48) s_loadStep++;
        } break;
        case 5:   // actors / save check
            s_hasSave = save_exists();
            hud_reset();
            // the map: baked from the city now that the self-test knows which textures draw
            maptiles_init();
            maptiles_bake_base();
            places_init();
            s_loadStep++;
            s_loadProgress = 1.0f;
            s_loadDone = true;
            LOGI("loading done at %.2f s, linear free %lu KB", s_appT, (unsigned long)(linearSpaceFree() / 1024));
            break;
        default: break;
    }
    loading_set(s_loadProgress, clampi(s_loadStep, 0, 5), 6, s_loadDone);
}

// ------------------------------------------------------------------ rendering
static void draw_world_scene(float slider, bool withEntities, const PersonPose* preview)
{
    Cam cam;
    camera_get(&cam);
    float dd = s_drawDist;
    cam.farZ = dd + 25.0f;
    Env env;
    sky_env(&env, dd);
    gfx3d_frame_prepare(&cam, &env);
    city_draw_dynamic(g.time + s_appT);
    if (withEntities) {
        player_draw();          // first: a full dynamic buffer drops far things, never the player
        vehicles_draw();
        peds_draw();
        combat_draw();
        mission_draw();
        side_draw();
        places_draw();
        particles_draw();
        // police helicopter searchlight at night
        if (sky_is_night()) {
            for (int i = 0; i < MAX_VEH; i++)
                if (g.veh[i].active && g.veh[i].ai == AI_HELI && dist2d(g.veh[i].pos, g.pl.pos) < 60.0f) { draw_spotlight(g.pl.pos, 3.2f); break; }
        }
    }
    if (preview) draw_person(preview);
    (void)slider;
}

static void draw_profiler(void)
{
    if (!cfg.showFps) return;
    ui_rect(4, 222, 392, 16, UIC(0x000000, 150));
    ui_text(8, 223, 0.36f, UIC(0x80FF80, 255), AL_LEFT, "%.0ffps cpu%.1f upd%.1f gpu%.1f draws%d v%dk dyn%d p%d dd%.0f lin%luK",
            s_fps, s_cpuMs, s_updMs, C3D_GetDrawingTime(), gfx3d_stat_draws(), gfx3d_stat_verts() / 1000, dyn_used(),
            particles_alive(), s_drawDist, (unsigned long)(linearSpaceFree() / 1024));
    for (int i = 0; i < 64; i++) {
        float ms = s_graph[(s_graphI + i) % 64];
        float h = clampf(ms, 0, 66) * 0.4f;
        ui_rect(330 + i, 220 - h, 1, h, ms > 34 ? UIC(0xFF5050, 255) : UIC(0x50FF80, 255));
    }
}

static void render_frame(void)
{
    float slider = osGet3DSliderState();
    bool stereo = slider > 0.01f;
    int eyes = stereo ? 2 : 1;
    bool world = s_state == ST_TITLE || s_state == ST_GAME || s_state == ST_CREATOR;
    // the full map covers the whole top screen: skip the 3D city underneath it
    bool mapTop = s_state == ST_GAME && menus_current() == MENU_MAP && mapscreen_covers_top();
    if (mapTop) world = false;

    PersonPose preview;
    const PersonPose* pv = NULL;
    if (s_state == ST_CREATOR) {
        const CreatorResult* cr = creator_result();
        memset(&preview, 0, sizeof preview);
        V3 d = city_poi_door(POI_DEPOT);
        preview.pos = v3(d.x - 9.0f, 0.0f, d.z);
        preview.yaw = PI_F * 0.5f + sinf(s_appT) * 0.4f;
        preview.scale = 1.0f;
        preview.jacket = cr->jacket; preview.pants = cr->pants; preview.skin = cr->skin; preview.hair = cr->hair;
        preview.walk = s_appT * 4.0f;
        preview.walkAmt = 0.15f;
        preview.shadow = true;
        preview.held = W_FISTS;
        pv = &preview;
    }
    if (world) draw_world_scene(slider, s_state == ST_GAME, pv);
    bool showcase = false;
    if (s_state == ST_LOADING) {
        Cam cam;
        Env env;
        if (loading_showcase_camera(&cam, &env)) {
            gfx3d_frame_prepare(&cam, &env);
            loading_draw_showcase();
            showcase = true;
        }
    }

    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    ui_frame_begin();
    for (int eye = 0; eye < eyes; eye++) {
        float iod = stereo ? (eye == 0 ? -slider / 3.0f : slider / 3.0f) : 0.0f;
        C3D_RenderTarget* top = gfx3d_target(eye);
        if (s_state == ST_FATAL || !top) {
            if (!s_fallback[eye]) s_fallback[eye] = C2D_CreateScreenTarget(GFX_TOP, eye ? GFX_RIGHT : GFX_LEFT);
            top = s_fallback[eye];
            world = false;
            showcase = false;
            if (!top) break;
        }
        if (world) {
            gfx3d_eye_begin(eye, iod, 5.0f);
            city_draw(s_drawDist, s_drawDist * 0.55f);
            gfx3d_draw_dynamic();
            gfx3d_eye_end();
            ui_prepare();
            if (eye == 0 && text_probe_wanted()) text_probe_draw();
            C2D_SceneBegin(top);
        } else if (showcase) {
            // 2D backdrop first (no depth writes), then the 3D model on top, then the overlay
            C3D_RenderTargetClear(top, C3D_CLEAR_ALL, 0x000000FF, 0);
            ui_prepare();
            C2D_SceneBegin(top);
            loading_draw_background(eye, slider);
            C2D_Flush();
            gfx3d_eye_begin_noclear(eye, iod, 6.0f);
            gfx3d_draw_dynamic();
            gfx3d_eye_end();
            ui_prepare();
            if (eye == 0 && text_probe_wanted()) text_probe_draw();
            C2D_SceneBegin(top);
        } else {
            ui_prepare();
            C2D_TargetClear(top, UIC(0x000000, 255));
            C2D_SceneBegin(top);
        }
        switch (s_state) {
            case ST_BOOT:    boot_draw_top(eye, slider); break;
            case ST_LOADING: loading_draw_top(eye, slider); break;
            case ST_TITLE:   title_logo_draw(s_titleAge, s_appT, eye, slider); break;
            case ST_TEXTTEST: text_test_draw_top(eye, slider, s_appT); break;
            case ST_CREATOR: creator_draw_top(); break;
            case ST_GAME:    if (!mapTop) hud_draw_top(); menus_draw_top(); break;
            case ST_CREDITS: credits_draw_top(s_appT); break;
            case ST_FATAL:   ui_text(200, 100, 0.6f, UIC(0xFF6060, 255), AL_CENTER, "Something went wrong"); break;
        }
        draw_profiler();
        ui_fade_draw(0, 400, 240);
        if (gps_travel_veil() > 0.002f) ui_rect(0, 0, 400, 240, UIC(0x000000, (u8)(255.0f * gps_travel_veil())));
        C2D_Flush();
    }
    ui_prepare();
    C2D_TargetClear(s_bottom, UIC(0x000000, 255));
    C2D_SceneBegin(s_bottom);
    switch (s_state) {
        case ST_BOOT:    boot_draw_bottom(); break;
        case ST_LOADING: loading_draw_bottom(); break;
        case ST_TEXTTEST: text_test_draw_bottom(s_appT); break;
        case ST_TITLE:
            if (menus_current() != MENU_NONE) menus_draw_bottom();
            else title_draw_bottom(s_hasSave, s_appT);
            break;
        case ST_CREATOR: creator_draw_bottom(); break;
        case ST_GAME:
            if (menus_current() != MENU_NONE) menus_draw_bottom();
            else menus_gameplay_bottom();
            break;
        case ST_CREDITS: credits_draw_bottom(s_appT); break;
        case ST_FATAL:
            ui_text_wrap(10, 60, 300, 0.5f, UIC(0xFFFFFF, 255), s_fatal);
            ui_text(160, 200, 0.45f, UIC(0xFFD040, 255), AL_CENTER, "Press START to exit");
            break;
    }
    ui_fade_draw(1, 320, 240);
    if (gps_travel_veil() > 0.002f) ui_rect(0, 0, 320, 240, UIC(0x000000, (u8)(255.0f * gps_travel_veil())));
    text_diag_draw();
    C2D_Flush();
    C3D_FrameEnd(0);
    text_probe_collect();
}

// ------------------------------------------------------------------ main
int main(int argc, char** argv)
{
    (void)argc; (void)argv;
    gfxInitDefault();
    gfxSet3D(true);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);
    C2D_Init(8192);
    C2D_Prepare();
    s_bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);

    log_init();
    APT_CheckNew3DS(&s_isNew3ds);
    if (s_isNew3ds) osSetSpeedupEnable(true);
    LOGI("start: new3ds=%d linear free %lu KB", s_isNew3ds, (unsigned long)(linearSpaceFree() / 1024));
    aptHook(&s_hook, apt_hook, NULL);

    ui_init();
    // text self-test: draw test glyphs off-screen and keep the path that shows pixels
    text_probe_prepare();
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    ui_prepare();
    text_probe_draw();
    C3D_FrameEnd(0);
    text_probe_collect();
    input_init();
    config_defaults();
    config_load();
    audio_init();
    config_apply();
    places_load();
    save_init();
    memset(&g, 0, sizeof g);
    g.rng = rng_seeded(0xC17E5u);
    g.timeOfDay = 18.2f;
    g.radio = 1;
    s_drawDist = s_dynDraw = base_draw_dist();
    strings_load("en");
    if (audio_ok()) audio_build_step();     // sound effects for the boot sequence (~0.1 s)
    boot_reset(cfg.skipIntro != 0);
    loading_reset();
    s_state = ST_BOOT;
    C3D_FrameRate(60.0f);

    u64 lastTick = svcGetSystemTick();
    while (aptMainLoop()) {
        u64 tFrame = svcGetSystemTick();
        float frameDt = ticks_s(tFrame - lastTick);
        lastTick = tFrame;
        // snap to whole display refreshes so timer noise never shows up as uneven motion
        float nv = roundf(frameDt / VBLANK);
        if (nv >= 1.0f && fabsf(frameDt - nv * VBLANK) < 0.0025f) frameDt = nv * VBLANK;
        if (frameDt > 0.25f) frameDt = 0.25f;
        if (frameDt < 0.001f) frameDt = 0.001f;
        s_appT += frameDt;
        s_frameMs = frameDt * 1000.0f;
        s_fps = lerpf(s_fps, 1.0f / frameDt, 0.1f);
        s_graph[s_graphI] = s_frameMs;
        s_graphI = (s_graphI + 1) % 64;

        input_poll();
        float slider = osGet3DSliderState();
        u64 tUpd = svcGetSystemTick();

        switch (s_state) {
            case ST_BOOT:
                if (boot_update(frameDt)) { s_state = ST_LOADING; loading_reset(); }
                break;
            case ST_LOADING:
                if (!s_loadDone) {
                    u64 t0 = svcGetSystemTick();
                    do loading_step();
                    while (!s_loadDone && s_state == ST_LOADING && ticks_s(svcGetSystemTick() - t0) < 0.010f);
                }
                else { s_loadDoneT += frameDt; if (s_loadDoneT > 0.9f) go_title(); }
                loading_update(frameDt);
                break;
            case ST_TEXTTEST:
                if (!text_test_update()) { s_state = ST_GAME; C3D_FrameRate(30.0f); }
                break;
            case ST_TITLE:
                s_titleAge += frameDt;
                camera_update(frameDt);
                {
                    Cam c; camera_get(&c);
                    city_stream(c.pos, s_drawDist + 40.0f, 2);
                }
                g.timeOfDay += frameDt / 30.0f;
                if (g.timeOfDay >= 24.0f) g.timeOfDay -= 24.0f;
                if (menus_current() != MENU_NONE) menus_update(frameDt);
                else {
                    switch (title_update(s_hasSave)) {
                        case TITLE_CONTINUE:
                            if (game_load()) { enter_game(); hud_big("WELCOME BACK", g.pl.name, 2.5f, 0xFFD060); }
                            else hud_msg(0xFF6060, "Couldn't read the save.");
                            break;
                        case TITLE_NEW:
                            creator_reset();
                            camera_orbit(v3(city_poi_door(POI_DEPOT).x - 9.0f, 1.0f, city_poi_door(POI_DEPOT).z), 3.6f, 1.7f, 0.5f);
                            g.timeOfDay = 9.0f;
                            s_state = ST_CREATOR;
                            ui_fade_kick(3, 0.4f);
                            break;
                        case TITLE_OPTIONS: menus_open(MENU_SETTINGS_STANDALONE); break;
                        case TITLE_CREDITS: credits_reset(false); s_state = ST_CREDITS; ui_fade_kick(3, 0.4f); break;
                        default: break;
                    }
                }
                break;
            case ST_CREATOR: {
                camera_update(frameDt);
                V3 d = city_poi_door(POI_DEPOT);
                city_stream(d, 120.0f, 4);
                int r = creator_update();
                if (r < 0) go_title();
                else if (r > 0) {
                    const CreatorResult* cr = creator_result();
                    cfg.difficulty = (u8)cr->difficulty;
                    config_save();
                    game_new(cr->name, cr->jacket, cr->pants, cr->skin, cr->hair);
                    g.difficulty = (u8)cr->difficulty;
                    enter_game();
                    hud_big("PORT VESPER", "Walk into the yellow marker to start your shift.", 3.5f, 0xFFD060);
                }
            } break;
            case ST_GAME: {
                game_frame_logic(frameDt, slider);
                if (s_state != ST_GAME) break;
                // dynamic quality: shrink the draw distance when frames run long
                float want = base_draw_dist() * ((slider > 0.01f && cfg.stereoReduce) ? 0.75f : 1.0f);
                if (s_frameMs > 36.0f) { if (++s_slowFrames > 20) { s_dynDraw = maxf(100.0f, s_dynDraw - 10.0f); s_slowFrames = 0; } }
                else s_slowFrames = 0;
                if (s_frameMs < 30.0f) { if (++s_fastFrames > 90) { s_dynDraw = minf(want, s_dynDraw + 5.0f); s_fastFrames = 0; } }
                else s_fastFrames = 0;
                if (s_dynDraw > want) s_dynDraw = want;
                s_drawDist = s_dynDraw;
                V3 c = g.pl.pos;
                city_stream(c, s_drawDist + 50.0f, 1);
            } break;
            case ST_CREDITS:
                if (credits_update(frameDt)) go_title();
                break;
            case ST_FATAL:
                if (in.down & KEY_START) goto done;
                break;
        }
        update_music();
        if (s_state == ST_GAME && g.pl.state != PL_DRIVE) audio_engine(false, 0);
        s_updMs = (svcGetSystemTick() - tUpd) / (float)SYSCLOCK_ARM11 * 1000.0f;
        render_frame();
        s_cpuMs = (svcGetSystemTick() - tFrame) / (float)SYSCLOCK_ARM11 * 1000.0f;
    }
done:
    LOGI("shutting down");
    save_exit();
    maptiles_exit();
    config_save();
    aptUnhook(&s_hook);
    audio_exit();
    input_exit();
    gfx3d_exit();
    ui_exit();
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    log_shutdown();
    return 0;
}
