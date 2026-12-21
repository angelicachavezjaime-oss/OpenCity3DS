// gfx3d.c - see gfx3d.h
#include "render/gfx3d.h"
#include "render/mesh.h"
#include "engine/log.h"
#include "world_shbin.h"
#include <string.h>

#define DYN_MAX 20000

#define DISPLAY_TRANSFER_FLAGS \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | \
     GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | \
     GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

static DVLB_s*          s_dvlb;
static shaderProgram_s  s_prog;
static int uProj, uMV, uFull, uTintB, uFog, uFogP;
static C3D_RenderTarget* s_top[2];

static Vtx* s_pool;
static int  s_poolSize;
static Vtx* s_dyn[2];
static int  s_dynIdx, s_dynN;
static bool s_dynFlushed;
static const void* s_bound;

static Cam s_cam;
static Env s_env;
static C3D_Mtx s_view, s_proj;
static int s_draws, s_verts;

static Vtx s_unitBox[36];
// citro2d caches which texture-combiner (TEV) setup it last applied and only
// rewrites it when it thinks it changed. The 3D pass reprograms the TEV, so we
// save citro2d's stages before 3D and put them back afterwards; otherwise every
// glyph is drawn as a solid box (texture alpha ignored).
static C3D_TexEnv s_savedEnv[6];

bool gfx3d_init(int poolVerts)
{
    s_dvlb = DVLB_ParseFile((u32*)world_shbin, world_shbin_size);
    if (!s_dvlb) { LOGE("shader parse failed"); return false; }
    shaderProgramInit(&s_prog);
    shaderProgramSetVsh(&s_prog, &s_dvlb->DVLE[0]);
    uProj  = shaderInstanceGetUniformLocation(s_prog.vertexShader, "projection");
    uMV    = shaderInstanceGetUniformLocation(s_prog.vertexShader, "modelView");
    uFull  = shaderInstanceGetUniformLocation(s_prog.vertexShader, "fullC");
    uTintB = shaderInstanceGetUniformLocation(s_prog.vertexShader, "tintB");
    uFog   = shaderInstanceGetUniformLocation(s_prog.vertexShader, "fogColor");
    uFogP  = shaderInstanceGetUniformLocation(s_prog.vertexShader, "fogP");

    for (int i = 0; i < 2; i++) {
        s_top[i] = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
        if (!s_top[i]) { LOGE("render target %d failed", i); return false; }
        C3D_RenderTargetSetOutput(s_top[i], GFX_TOP, i == 0 ? GFX_LEFT : GFX_RIGHT, DISPLAY_TRANSFER_FLAGS);
    }

    s_poolSize = poolVerts;
    s_pool = (Vtx*)linearAlloc(sizeof(Vtx) * (size_t)poolVerts);
    s_dyn[0] = (Vtx*)linearAlloc(sizeof(Vtx) * DYN_MAX);
    s_dyn[1] = (Vtx*)linearAlloc(sizeof(Vtx) * DYN_MAX);
    if (!s_pool || !s_dyn[0] || !s_dyn[1]) { LOGE("linear alloc failed"); return false; }
    memset(s_pool, 0, sizeof(Vtx) * (size_t)poolVerts);

    MeshB mb;
    mb_init(&mb, s_unitBox, 36);
    mb_box(&mb, -0.5f, 0.0f, -0.5f, 0.5f, 1.0f, 0.5f, 0xFFFFFF, A_SOLID, BF_ALL);

    LOGI("gfx3d: pool %d verts (%d KB), linear free %lu KB", poolVerts,
         (int)(sizeof(Vtx) * poolVerts / 1024), (unsigned long)(linearSpaceFree() / 1024));
    return true;
}

void gfx3d_exit(void)
{
    if (s_pool) linearFree(s_pool);
    if (s_dyn[0]) linearFree(s_dyn[0]);
    if (s_dyn[1]) linearFree(s_dyn[1]);
    s_pool = s_dyn[0] = s_dyn[1] = NULL;
    for (int i = 0; i < 2; i++) if (s_top[i]) { C3D_RenderTargetDelete(s_top[i]); s_top[i] = NULL; }
    if (s_dvlb) { shaderProgramFree(&s_prog); DVLB_Free(s_dvlb); s_dvlb = NULL; }
}

C3D_RenderTarget* gfx3d_target(int eye) { return s_top[eye & 1]; }
Vtx* gfx3d_pool(void) { return s_pool; }
int gfx3d_pool_size(void) { return s_poolSize; }

void gfx3d_pool_flush(int first, int count)
{
    if (count > 0) GSPGPU_FlushDataCache(&s_pool[first], sizeof(Vtx) * (u32)count);
}

const Cam* gfx3d_cam(void) { return &s_cam; }
const Env* gfx3d_env(void) { return &s_env; }

void gfx3d_frame_prepare(const Cam* cam, const Env* env)
{
    s_cam = *cam;
    s_env = *env;
    Mtx_LookAt(&s_view, FVec3_New(0, 0, 0), FVec3_New(cam->fwd.x, cam->fwd.y, cam->fwd.z),
               FVec3_New(0, 1, 0), false);
    s_dynIdx ^= 1;
    s_dynN = 0;
    s_dynFlushed = false;
    s_draws = 0;
    s_verts = 0;
}

static void bind_state(void)
{
    C3D_BindProgram(&s_prog);
    C3D_AttrInfo* ai = C3D_GetAttrInfo();
    AttrInfo_Init(ai);
    AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(ai, 1, GPU_UNSIGNED_BYTE, 4);

    C3D_TexEnv* te = C3D_GetTexEnv(0);
    C3D_TexEnvInit(te);
    C3D_TexEnvSrc(te, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(te, C3D_Both, GPU_REPLACE);
    for (int i = 1; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));

    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    s_bound = NULL;
}

static void bind_buffer(const void* buf)
{
    if (s_bound == buf) return;
    C3D_BufInfo* bi = C3D_GetBufInfo();
    BufInfo_Init(bi);
    BufInfo_Add(bi, buf, sizeof(Vtx), 2, 0x10);
    s_bound = buf;
}

static void eye_setup(int eye, float iod, float focus, bool clear);

void gfx3d_eye_begin(int eye, float iod, float focus) { eye_setup(eye, iod, focus, true); }
void gfx3d_eye_begin_noclear(int eye, float iod, float focus) { eye_setup(eye, iod, focus, false); }

static void eye_setup(int eye, float iod, float focus, bool clear)
{
    C3D_RenderTarget* t = s_top[eye & 1];
    if (clear) {
        u32 c = (s_env.sky << 8) | 0xFF;   // 0xRRGGBBAA
        C3D_RenderTargetClear(t, C3D_CLEAR_ALL, c, 0);
    }
    C3D_FrameDrawOn(t);
    for (int i = 0; i < 6; i++) s_savedEnv[i] = *C3D_GetTexEnv(i);
    bind_state();

    if (iod == 0.0f)
        Mtx_PerspTilt(&s_proj, s_cam.fovY, C3D_AspectRatioTop, s_cam.nearZ, s_cam.farZ, false);
    else
        Mtx_PerspStereoTilt(&s_proj, s_cam.fovY, C3D_AspectRatioTop, s_cam.nearZ, s_cam.farZ, iod, focus, false);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uProj, &s_proj);

    const float k = 1.0f / 255.0f;
    C3D_FVUnifSet(GPU_VERTEX_SHADER, uFull, k, k, k, 0.0f);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, uTintB, (1.0f - s_env.tint[0]) * k, (1.0f - s_env.tint[1]) * k,
                  (1.0f - s_env.tint[2]) * k, 0.0f);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, uFog, rgb_r(s_env.sky) * k, rgb_g(s_env.sky) * k, rgb_b(s_env.sky) * k, 1.0f);
    float range = s_env.fogEnd - s_env.fogStart;
    if (range < 1.0f) range = 1.0f;
    C3D_FVUnifSet(GPU_VERTEX_SHADER, uFogP, -1.0f / range, -s_env.fogStart / range, 0.0f, 0.0f);
}

void gfx3d_draw_pool(int first, int count, V3 origin)
{
    if (count <= 0) return;
    bind_buffer(s_pool);
    C3D_Mtx t, mv;
    Mtx_Identity(&t);
    Mtx_Translate(&t, origin.x - s_cam.pos.x, origin.y - s_cam.pos.y, origin.z - s_cam.pos.z, true);
    Mtx_Multiply(&mv, &s_view, &t);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uMV, &mv);
    C3D_DrawArrays(GPU_TRIANGLES, first, count);
    s_draws++;
    s_verts += count;
}

void gfx3d_draw_dynamic(void)
{
    if (s_dynN <= 0) return;
    Vtx* buf = s_dyn[s_dynIdx];
    if (!s_dynFlushed) {
        GSPGPU_FlushDataCache(buf, sizeof(Vtx) * (u32)s_dynN);
        s_dynFlushed = true;
    }
    bind_buffer(buf);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uMV, &s_view);
    C3D_DrawArrays(GPU_TRIANGLES, 0, s_dynN);
    s_draws++;
    s_verts += s_dynN;
}

void gfx3d_eye_end(void)
{
    for (int i = 0; i < 6; i++) C3D_SetTexEnv(i, &s_savedEnv[i]);
    // hand back the default blend state the 2D layer depends on
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
                   GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}

int gfx3d_stat_draws(void) { return s_draws; }
int gfx3d_stat_verts(void) { return s_verts; }

bool gfx3d_project(V3 w, float* sx, float* sy, float* depth)
{
    V3 v = v3_sub(w, s_cam.pos);
    float z = v3_dot(v, s_cam.fwd);
    if (depth) *depth = z;
    if (z < s_cam.nearZ) return false;
    float f = 120.0f / tanf(s_cam.fovY * 0.5f);
    *sx = 200.0f + v3_dot(v, s_cam.right) / z * f;
    *sy = 120.0f - v3_dot(v, s_cam.up) / z * f;
    return *sx > -40 && *sx < 440 && *sy > -40 && *sy < 280;
}

bool gfx3d_sphere_visible(V3 c, float r)
{
    V3 v = v3_sub(c, s_cam.pos);
    float z = v3_dot(v, s_cam.fwd);
    if (z < -r || z > s_cam.farZ + r) return false;
    float ty = tanf(s_cam.fovY * 0.5f);
    float tx = ty * (400.0f / 240.0f);
    float x = fabsf(v3_dot(v, s_cam.right));
    float y = fabsf(v3_dot(v, s_cam.up));
    if ((x - z * tx) / sqrtf(1.0f + tx * tx) > r) return false;
    if ((y - z * ty) / sqrtf(1.0f + ty * ty) > r) return false;
    return true;
}

// ------------------------------------------------------------------ dynamic writers
Vtx* dyn_alloc(int n)
{
    if (s_dynN + n > DYN_MAX) return NULL;
    Vtx* p = &s_dyn[s_dynIdx][s_dynN];
    s_dynN += n;
    return p;
}

int dyn_used(void) { return s_dynN; }
int dyn_capacity(void) { return DYN_MAX; }

static inline void wv(Vtx* d, V3 p, u32 rgb, u8 a)
{
    d->x = p.x - s_cam.pos.x;
    d->y = p.y - s_cam.pos.y;
    d->z = p.z - s_cam.pos.z;
    d->r = (u8)rgb_r(rgb);
    d->g = (u8)rgb_g(rgb);
    d->b = (u8)rgb_b(rgb);
    d->a = a;
}

void dyn_quad(V3 a, V3 b, V3 c, V3 d, u32 rgb, u8 alpha)
{
    Vtx* o = dyn_alloc(6);
    if (!o) return;
    wv(&o[0], a, rgb, alpha); wv(&o[1], b, rgb, alpha); wv(&o[2], c, rgb, alpha);
    wv(&o[3], a, rgb, alpha); wv(&o[4], c, rgb, alpha); wv(&o[5], d, rgb, alpha);
}

void dyn_mesh(const Vtx* src, int n, const Mat34* m, u32 paint, int paintStart, int paintCount,
              float shade, int alphaOverride)
{
    Vtx* d = dyn_alloc(n);
    if (!d) return;
    const float m00 = m->m[0][0], m01 = m->m[0][1], m02 = m->m[0][2];
    const float m10 = m->m[1][0], m11 = m->m[1][1], m12 = m->m[1][2];
    const float m20 = m->m[2][0], m21 = m->m[2][1], m22 = m->m[2][2];
    const float tx = m->m[0][3] - s_cam.pos.x, ty = m->m[1][3] - s_cam.pos.y, tz = m->m[2][3] - s_cam.pos.z;
    const int pr = rgb_r(paint), pg = rgb_g(paint), pb = rgb_b(paint);
    const int sh = (int)(shade * 256.0f);
    const int pe = paintStart + paintCount;
    for (int i = 0; i < n; i++) {
        const Vtx* s = &src[i];
        Vtx* o = &d[i];
        o->x = m00 * s->x + m01 * s->y + m02 * s->z + tx;
        o->y = m10 * s->x + m11 * s->y + m12 * s->z + ty;
        o->z = m20 * s->x + m21 * s->y + m22 * s->z + tz;
        int r = s->r, g = s->g, b = s->b;
        if (i >= paintStart && i < pe) { r = r * pr / 255; g = g * pg / 255; b = b * pb / 255; }
        if (sh != 256) { r = (r * sh) >> 8; g = (g * sh) >> 8; b = (b * sh) >> 8; }
        o->r = (u8)(r > 255 ? 255 : r);
        o->g = (u8)(g > 255 ? 255 : g);
        o->b = (u8)(b > 255 ? 255 : b);
        o->a = alphaOverride >= 0 ? (u8)alphaOverride : s->a;
    }
}

void dyn_box(const Mat34* m, u32 rgb, u8 alpha)
{
    dyn_mesh(s_unitBox, 36, m, rgb, 0, 36, 1.0f, alpha == A_SOLID ? -1 : alpha);
}

void dyn_flat_disc(V3 c, float r, u32 rgb, u8 alpha)
{
    const int sides = 8;
    Vtx* o = dyn_alloc(sides * 3);
    if (!o) return;
    for (int i = 0; i < sides; i++) {
        float a0 = TAU_F * i / sides, a1 = TAU_F * (i + 1) / sides;
        wv(&o[i * 3 + 0], c, rgb, alpha);
        wv(&o[i * 3 + 1], v3(c.x + cosf(a0) * r, c.y, c.z + sinf(a0) * r), rgb, alpha);
        wv(&o[i * 3 + 2], v3(c.x + cosf(a1) * r, c.y, c.z + sinf(a1) * r), rgb, alpha);
    }
}
