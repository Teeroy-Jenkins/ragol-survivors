// Xbox GPU present (pbkit). Stage 1 of moving the Xbox drawing to the GPU (NV2A).
//
// The game still draws every frame on the CPU. The finished frame (already upscaled / squeezed to the video
// mode by main.c) is written into a GPU texture, and the GPU draws it as one screen-sized quad into pbkit's
// rotating framebuffers, swapped at vblank. Why: xemu only shows GPU render targets through its fast path.
// A framebuffer the CPU writes directly goes through its VGA fallback, which re-uploads the whole picture on
// every host refresh under the emulator's main lock - at 240 Hz that made the frame timing uneven (choppy
// scrolling) where retail games like PSO stay smooth. On real hardware both ways look the same.
//
// Texture coordinates are the screen pixel + 0.25 with nearest filtering, so every screen pixel takes exactly
// its own texel whether the GPU puts pixel centres on integers (D3D style) or at +0.5 (xemu's GL).
#ifdef NXDK
#include <hal/video.h>
#include <pbkit/pbkit.h>
#include <xboxkrnl/xboxkrnl.h>
#include <windows.h>
#include <string.h>
#include <strings.h>
#include "xgpu.h"
#include "config.h"

void XVideoReleaseFB(void);   // xbox_video.c
#define MASK(mask, val) (((val) << (ffs(mask) - 1)) & (mask))
#define MAXRAM 0x03FFAFFF

typedef struct { float x, y, z, w, u, v; } __attribute__((packed)) QuadVert;

static u32 *s_tex;            // the frame texture (linear X8R8G8B8, write-combined)
static QuadVert *s_quad;      // 4 vertices, triangle strip
static int s_w, s_h;

static void load_shaders(void)
{
    static const u32 vs_program[] = {
#include "present_vs.inl"
    };
    u32 *p = pb_begin();
    p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_START, 0);
    p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
                 MASK(NV097_SET_TRANSFORM_EXECUTION_MODE_MODE, NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_PROGRAM)
                 | MASK(NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE, NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV));
    p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_CXT_WRITE_EN, 0);
    p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_LOAD, 0);
    pb_end(p);
    for (unsigned i = 0; i < sizeof vs_program / 16; i++) {   // 16 bytes per instruction
        p = pb_begin();
        pb_push(p++, NV097_SET_TRANSFORM_PROGRAM, 4);
        memcpy(p, &vs_program[i * 4], 16); p += 4;
        pb_end(p);
    }
    p = pb_begin();
#include "present_ps.inl"
    pb_end(p);
}

static void set_attrib(unsigned index, unsigned size, const void *data)
{
    u32 *p = pb_begin();
    p = pb_push1(p, NV097_SET_VERTEX_DATA_ARRAY_FORMAT + index * 4,
                 MASK(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F)
                 | MASK(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_SIZE, size)
                 | MASK(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_STRIDE, sizeof(QuadVert)));
    p = pb_push1(p, NV097_SET_VERTEX_DATA_ARRAY_OFFSET + index * 4, (u32)data & 0x03FFFFFF);
    pb_end(p);
}

u32 *xgpu_init(void)
{
    VIDEO_MODE vm = XVideoGetMode();
    s_w = vm.width; s_h = vm.height;
    if (s_w <= 0 || s_h <= 0 || vm.bpp != 32) return NULL;
    s_tex = MmAllocateContiguousMemoryEx(s_w * s_h * 4, 0, MAXRAM, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE);
    s_quad = MmAllocateContiguousMemoryEx(4 * sizeof(QuadVert), 0, MAXRAM, 0, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (!s_tex || !s_quad) goto fail;
#if CFG_XBOX_GPU
    { extern int pb_ragol_depth_as_color;   // pbkit_local.c: GPU drawing needs no depth buffer (it becomes a colour surface)
      pb_ragol_depth_as_color = 1; }        // (pb_ragol_back_buffers = 1 hung in xemu 2026-12-18: keep pbkit's triple buffering)
#endif
    if (pb_init()) goto fail;
    pb_show_front_screen();
    memset(s_tex, 0, s_w * s_h * 4);
    float W = (float)s_w, H = (float)s_h;
    QuadVert q[4] = {
        { 0, 0, 1, 1, 0.25f, 0.25f },     { W, 0, 1, 1, W + 0.25f, 0.25f },
        { 0, H, 1, 1, 0.25f, H + 0.25f }, { W, H, 1, 1, W + 0.25f, H + 0.25f },
    };
    memcpy(s_quad, q, sizeof q);
    __asm__ __volatile__("sfence");
    load_shaders();
    XVideoReleaseFB();   // pbkit shows its own buffers from here on (xbox_video.c)
    return s_tex;
fail:
    if (s_tex) MmFreeContiguousMemory(s_tex);
    if (s_quad) MmFreeContiguousMemory(s_quad);
    s_tex = NULL; s_quad = NULL;
    return NULL;
}

volatile u32 g_rg_debug[40] = { 0x55504752, 0x47554244 };   // [32] Falz phase x16 + transition, [33] live enemies (game.c, dev)
static inline unsigned long long rdtsc64(void) { unsigned int lo, hi; __asm__ __volatile__("rdtsc" : "=a"(lo), "=d"(hi)); return ((unsigned long long)hi << 32) | lo; }
static unsigned long long s_t_end;   // dev timing (both paths)
// Screen size (Options > System, 2026-12-19: real TVs crop the 480p picture's edges = overscan): the last pass onto
// the back buffer is shrunk around the screen centre to pct % and the border cleared black. Only the final quads
// move (480p squeeze / CPU-path quad / 720p pass B), so 100 % stays pixel-exact.
static int s_scr_pct = 100, s_scr_dirty;
static float s_pvb_base[240 * 4][2], s_sd_base[4][2];   // unscaled positions: 720p pass B strips, 480p quad
void xgpu_screen_size(int pct)
{
    pct = pct < 80 ? 80 : pct > 100 ? 100 : pct;
    if (pct != s_scr_pct) { s_scr_pct = pct; s_scr_dirty = 1; }
}
static void scr_place(float *x, float *y, float bx, float by)
{
    float k = s_scr_pct / 100.0f, cx = s_w * 0.5f, cy = s_h * 0.5f;
    *x = cx + (bx - cx) * k; *y = cy + (by - cy) * k;
}
static void scr_clear_back(void)   // the whole back buffer black (colour only; hardware rectangle fill)
{
    u32 *p = pb_begin();
    pb_push(p++, NV20_TCL_PRIMITIVE_3D_CLEAR_VALUE_HORIZ, 2);
    *(p++) = ((u32)(s_w - 1) << 16); *(p++) = ((u32)(s_h - 1) << 16);
    pb_push(p++, NV20_TCL_PRIMITIVE_3D_CLEAR_VALUE_DEPTH, 3);
    *(p++) = 0xFFFFFF00; *(p++) = 0xFF000000; *(p++) = 0xF0;
    pb_end(p);
}
void xgpu_present(void)
{
    unsigned long long t0 = rdtsc64();   // CPU path: [10] update + software draw, [11] GPU wait, [12] vblank, [6] frames
    if (s_t_end) g_rg_debug[10] = (u32)(t0 - s_t_end);
    if (!(g_rg_debug[6]++ & 15)) {   // free memory in 4 KB pages (perf overlay)
        MM_STATISTICS ms; ms.Length = sizeof ms;
        if (MmQueryStatistics(&ms) >= 0) { g_rg_debug[7] = ms.AvailablePages; if (!g_rg_debug[15] || ms.AvailablePages < g_rg_debug[15]) g_rg_debug[15] = ms.AvailablePages; }   // [15] lowest seen
    }
    __asm__ __volatile__("sfence");                   // the CPU's write-combined texture writes
    if (s_scr_dirty) {   // CPU path quad (strip order: TL, TR, BL, BR)
        while (pb_busy()) { }
        const float bx[4] = { 0, (float)s_w, 0, (float)s_w }, by[4] = { 0, 0, (float)s_h, (float)s_h };
        for (int i = 0; i < 4; i++) scr_place(&s_quad[i].x, &s_quad[i].y, bx[i], by[i]);
        __asm__ __volatile__("sfence");
        s_scr_dirty = 0;
    }
    pb_reset();
    pb_target_back_buffer();
    if (s_scr_pct < 100) scr_clear_back();

    u32 *p = pb_begin();
    p = pb_push1(p, NV097_SET_DEPTH_TEST_ENABLE, 0);
    p = pb_push1(p, NV097_SET_STENCIL_TEST_ENABLE, 0);
    p = pb_push1(p, NV097_SET_ALPHA_TEST_ENABLE, 0);
    p = pb_push1(p, NV097_SET_BLEND_ENABLE, 0);
    p = pb_push1(p, NV097_SET_CULL_FACE_ENABLE, 0);
    // stage 0: the frame (linear X8R8G8B8, 2D, 1 level, clamped, nearest)
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_TX_OFFSET(0), (u32)s_tex & 0x03FFFFFF,
                 0x0001002A | (NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_X8R8G8B8 << 8));
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_NPOT_PITCH(0), (s_w * 4) << 16);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_NPOT_SIZE(0), (s_w << 16) | s_h);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_WRAP(0), 0x00030303);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_ENABLE(0), 0x4003FFC0);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_FILTER(0), 0x01012000);
    for (int i = 1; i < 4; i++) p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_ENABLE(i), 0x0003FFC0);
    pb_end(p);

    p = pb_begin();
    pb_push(p++, NV097_SET_VERTEX_DATA_ARRAY_FORMAT, 16);   // clear all attributes
    for (int i = 0; i < 16; i++) *(p++) = NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F;
    pb_end(p);
    set_attrib(0, 4, &s_quad[0].x);    // POSITION
    set_attrib(9, 2, &s_quad[0].u);    // TEXCOORD0

    p = pb_begin();
    p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_TRIANGLE_STRIP);
    p = pb_push1(p, 0x40000000 | NV097_DRAW_ARRAYS,
                 MASK(NV097_DRAW_ARRAYS_COUNT, 4 - 1) | MASK(NV097_DRAW_ARRAYS_START_INDEX, 0));
    p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
    pb_end(p);

    while (pb_busy()) { }       // the GPU is done with the texture before the CPU writes the next frame
    while (pb_finished()) { }   // queue the swap for the next vblank
    unsigned long long t1 = rdtsc64(); g_rg_debug[11] = (u32)(t1 - t0);
    pb_wait_for_vbl();          // and wait for it: 60 fps (30 when a frame runs long), as the old page flip
    s_t_end = rdtsc64(); g_rg_debug[12] = (u32)(s_t_end - t1);
}

// ------------------------------------------------------------------ GPU drawing (GPU_DRAFT.md stage 1, rgpu.c)
// The frame's batch is drawn into an 854x480 render target (RT): first the CPU layer (the frame surface = a
// texture, for what gfx.c still draws on the CPU), then the batch's quads / triangles with alpha or additive
// blending, sampling the stamp pages. (Drawing straight into the CPU's frame memory saves 1.6 MB but xemu then
// syncs that memory between CPU and GPU every frame: 2.4 fps, measured 2026-12-18. Keep RT and frame apart.) The present pass then puts the RT on screen:
// - 720p: the same 1.5x "sharp bilinear" as the old CPU upscale (2 frame pixels -> 3 output pixels a, a/b, b), in
//   two passes with bilinear filtering, each half of the frame at a time: 427 columns of 3 output pixels into a
//   1280x240 buffer (240 frame rows), then 120 rows of 3 into the back buffer. At 720p the RT and that buffer
//   both live in pbkit's depth buffer (3.6 MB, unused: the game draws no depth), so 720p costs no extra memory.
//   Inside one 3-pixel strip the texture coordinate climbs 0.5 texel per pixel from the first texel's centre, so
//   the pixels land on centre, edge (= the half/half mix), centre.
// - 480p: one quad squeezing 854 -> 720 (or 640) columns, bilinear (CFG_XBOX_SQUEEZE_LINEAR) or nearest.
// Pages, the CPU layer and the vertices live in ordinary cached memory: one wbinvd before the GPU starts writes
// the CPU's cache back, so the CPU keeps fast reads (the CPU layer is blended into) and the GPU sees everything.
// Present-pass texture coordinates: PIXC = where the NV2A samples inside a pixel (0.5 measured in xemu
// 2026-12-18: a strip from x to x+3 is sampled at x+0.5, x+1.5, x+2.5).
#include "rgpu.h"
#define PIXC 0.5f
DWORD pb_depth_buffer_addr(void); DWORD pb_depth_buffer_pitch(void);
void pb_target_surface(DWORD addr, DWORD width, DWORD height, DWORD pitch);   // pbkit_local.c
#define RT_PITCH 3456                 // 854 * 4 rounded up to 64 bytes (surface pitch rule)
#define MID_W 1280
static u32 *s_rt, *s_mid;             // render target, 720p horizontal-pass buffer (half height)
static int s_mid_pitch;
static const u32 *s_layer;
static u32 *s_pages[RG_MAX_PAGES]; static int s_npages;
static RgVert *s_vb, *s_vb2, *s_pv;   // frame vertices (two with the stage 4 overlap), present-pass vertices (static)
static int s_hd, s_pv_a, s_pv_b, s_pv_sd;
// dev record, found in an xemu RAM dump by its two magic words: [2]/[3] = 0xF0000000 | free 4 KB pages before /
// after xgpu_rt_init, [4] = last back buffer, [5] = CPU layer (physical), [6] = GPU frames, [7] = free pages
// (every 64 frames), [8] = init step reached (4 | pages << 8 = on), [9] = "HOLD" written by a debugger parks the
// game on the next finished frame (RT + back buffer stay consistent for a dump) until it writes 0
// [10] CPU cycles from the last frame's end to this draw (update + building the batch), [11] submitting + waiting for the
// GPU, [12] waiting for the vblank, [13] commands, [14] paletted commands (dev timing, rdtsc at 733 MHz)
   // present vertex ranges: 720p pass A / pass B, 480p quad

static void load_rg_shaders(void)
{
    static const u32 vs_program[] = {
#include "rg_vs.inl"
    };
    u32 *p = pb_begin();
    p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_START, 0);
    p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
                 MASK(NV097_SET_TRANSFORM_EXECUTION_MODE_MODE, NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_PROGRAM)
                 | MASK(NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE, NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV));
    p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_CXT_WRITE_EN, 0);
    p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_LOAD, 0);
    pb_end(p);
    for (unsigned i = 0; i < sizeof vs_program / 16; i++) {
        p = pb_begin();
        pb_push(p++, NV097_SET_TRANSFORM_PROGRAM, 4);
        memcpy(p, &vs_program[i * 4], 16); p += 4;
        pb_end(p);
    }
    p = pb_begin();
#include "rg_ps.inl"
    pb_end(p);
}
static void attribs(const RgVert *base)
{
    u32 *p = pb_begin();
    pb_push(p++, NV097_SET_VERTEX_DATA_ARRAY_FORMAT, 16);   // clear all attributes
    for (int i = 0; i < 16; i++) *(p++) = NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F;
    pb_end(p);
    struct { int idx, type, size; const void *ptr; } a[3] = {
        { 0, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 2, &base->x },        // POSITION
        { 3, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_UB_D3D, 4, &base->c },   // DIFFUSE (ARGB = D3DCOLOR)
        { 9, NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F, 2, &base->u },        // TEXCOORD0
    };
    p = pb_begin();
    for (int i = 0; i < 3; i++) {
        p = pb_push1(p, NV097_SET_VERTEX_DATA_ARRAY_FORMAT + a[i].idx * 4,
                     MASK(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE, a[i].type)
                     | MASK(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_SIZE, a[i].size)
                     | MASK(NV097_SET_VERTEX_DATA_ARRAY_FORMAT_STRIDE, sizeof(RgVert)));
        p = pb_push1(p, NV097_SET_VERTEX_DATA_ARRAY_OFFSET + a[i].idx * 4, (u32)a[i].ptr & 0x03FFFFFF);
    }
    pb_end(p);
}
// stage 0 = a linear (pitch) texture; fmt = NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_*
static void set_tex(const void *addr, int fmt, int pitch, int w, int h, int linear)
{
    u32 *p = pb_begin();
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_TX_OFFSET(0), (u32)addr & 0x03FFFFFF, 0x0001002A | (fmt << 8));
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_NPOT_PITCH(0), pitch << 16);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_NPOT_SIZE(0), (w << 16) | h);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_WRAP(0), 0x00030303);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_ENABLE(0), 0x4003FFC0);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_FILTER(0), linear ? 0x02022000 : 0x01012000);
    pb_end(p);
}
// stage 0 = a swizzled texture: 8-bit through palette slot pal, or ARGB (rgpu.c)
static void set_tex_p8(int id, int pal)
{
    int lw, lh; const unsigned char *px = rg_tex_px(id, &lw, &lh);
    if (!px) return;
    u32 *p = pb_begin();
    int b4 = rg_tex_b4(id);
    p = pb_push2(p, NV20_TCL_PRIMITIVE_3D_TX_OFFSET(0), (u32)px & 0x03FFFFFF,
                 0x0001002A | ((b4 ? NV097_SET_TEXTURE_FORMAT_COLOR_SZ_A8R8G8B8 : NV097_SET_TEXTURE_FORMAT_COLOR_SZ_I8_A8R8G8B8) << 8) | (lw << 20) | (lh << 24));
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_WRAP(0), 0x00030303);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_ENABLE(0), 0x4003FFC0);
    p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_FILTER(0), 0x01012000);
    // 256 entries, DMA B (the same context the texture format's 2 selects)
    if (!b4) p = pb_push1(p, NV097_SET_TEXTURE_PALETTE, ((u32)rg_pal_addr(pal) & 0x03FFFFC0) | NV097_SET_TEXTURE_PALETTE_CONTEXT_DMA);
    pb_end(p);
}
// refuses when it would leave less than CFG_XBOX_GPU_RESERVE_KB free (sound, packs and the heap need room: an OOM crash
// is worse than a smaller atlas)
void *xgpu_alloc(int bytes)
{
    MM_STATISTICS ms; ms.Length = sizeof ms;
    if (MmQueryStatistics(&ms) >= 0 && (long long)ms.AvailablePages * 4096 - bytes < (long long)CFG_XBOX_GPU_RESERVE_KB * 1024) return NULL;
    return MmAllocateContiguousMemoryEx(bytes, 0, MAXRAM, 0x1000, PAGE_READWRITE);
}
void xgpu_free(void *p) { if (p) MmFreeContiguousMemory(p); }
// -1 = off (opaque copy), else an RG_ blend. Colour draws keep the target's alpha (it holds the sphere mask, stage 3);
// the mask passes write alpha only (MAX / set). The present samples the targets as X8R8G8B8.
#define CM_RGB (NV097_SET_COLOR_MASK_RED_WRITE_ENABLE | NV097_SET_COLOR_MASK_GREEN_WRITE_ENABLE | NV097_SET_COLOR_MASK_BLUE_WRITE_ENABLE)
static void set_blend(int mode)
{
    u32 *p = pb_begin();
    int on = mode >= 0 && mode != RG_ASET, sf = NV097_SET_BLEND_FUNC_SFACTOR_V_SRC_ALPHA, df = NV097_SET_BLEND_FUNC_DFACTOR_V_ONE_MINUS_SRC_ALPHA;
    int amask = mode == RG_AMIN || mode == RG_ASET || mode == RG_AERASE;   // (the same factors serve colour and alpha: masked)
    if (mode == RG_ADD) df = NV097_SET_BLEND_FUNC_DFACTOR_V_ONE;
    if (mode == RG_AMIN) { sf = NV097_SET_BLEND_FUNC_SFACTOR_V_ONE; df = NV097_SET_BLEND_FUNC_DFACTOR_V_ONE; }
    if (mode == RG_AERASE) sf = NV097_SET_BLEND_FUNC_SFACTOR_V_ONE;
    if (mode == RG_DSTA) { sf = NV097_SET_BLEND_FUNC_SFACTOR_V_ONE_MINUS_DST_ALPHA; df = NV097_SET_BLEND_FUNC_DFACTOR_V_DST_ALPHA; }
    p = pb_push1(p, NV097_SET_COLOR_MASK, amask ? NV097_SET_COLOR_MASK_ALPHA_WRITE_ENABLE : mode < 0 ? CM_RGB | NV097_SET_COLOR_MASK_ALPHA_WRITE_ENABLE : CM_RGB);
    p = pb_push1(p, NV097_SET_BLEND_ENABLE, on);
    if (on) {
        p = pb_push1(p, NV097_SET_BLEND_EQUATION, mode == RG_AMIN ? NV097_SET_BLEND_EQUATION_V_MIN : NV097_SET_BLEND_EQUATION_V_FUNC_ADD);
        p = pb_push1(p, NV097_SET_BLEND_FUNC_SFACTOR, sf);
        p = pb_push1(p, NV097_SET_BLEND_FUNC_DFACTOR, df);
    }
    pb_end(p);
}
// draws vertices [first, first + count) of the current arrays as one primitive type, 256 vertices per word
static void draw(int op, int first, int count)
{
    while (count > 0) {
        u32 *p = pb_begin();
        p = pb_push1(p, NV097_SET_BEGIN_END, op);
        int words = 0, n0 = count;
        u32 *hdr = p++;
        while (count > 0 && words < 64) {
            int n = count > 256 ? 256 : count;
            *(p++) = MASK(NV097_DRAW_ARRAYS_COUNT, n - 1) | MASK(NV097_DRAW_ARRAYS_START_INDEX, first);
            first += n; count -= n; words++;
        }
        (void)n0;
        *hdr = 0x40000000 | (words << 18) | NV097_DRAW_ARRAYS;   // non-incrementing method, "words" data words
        p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END);
        pb_end(p);
    }
}
static void base_state(void)
{
    u32 *p = pb_begin();
    p = pb_push1(p, NV097_SET_DEPTH_TEST_ENABLE, 0);
    p = pb_push1(p, NV097_SET_DEPTH_MASK, 0);
    p = pb_push1(p, NV097_SET_STENCIL_TEST_ENABLE, 0);
    p = pb_push1(p, NV097_SET_ALPHA_TEST_ENABLE, 0);
    p = pb_push1(p, NV097_SET_CULL_FACE_ENABLE, 0);
    for (int i = 1; i < 4; i++) p = pb_push1(p, NV20_TCL_PRIMITIVE_3D_TX_ENABLE(i), 0x0003FFC0);
    pb_end(p);
}
static void pv_quad(RgVert *v, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1)
{
    v[0] = (RgVert){ x0, y0, u0, v0, 0xFFFFFFFF }; v[1] = (RgVert){ x1, y0, u1, v0, 0xFFFFFFFF };
    v[2] = (RgVert){ x1, y1, u1, v1, 0xFFFFFFFF }; v[3] = (RgVert){ x0, y1, u0, v1, 0xFFFFFFFF };
}
int xgpu_rt_init(const u32 *frame, int frame_pitch_bytes, int npages, int max_verts)
{
    g_rg_debug[8] = 1;
    { MM_STATISTICS ms; ms.Length = sizeof ms; if (MmQueryStatistics(&ms) >= 0) g_rg_debug[2] = 0xF0000000 | ms.AvailablePages; }
    if (!s_tex) return 0;   // pbkit not running
    g_rg_debug[8] = 2; g_rg_debug[9] = pb_depth_buffer_pitch();
    s_hd = s_w == 1280;
    if (frame_pitch_bytes != RT_PITCH) return 0;
    s_layer = frame;
    if (s_hd) {   // 720p: RT + half-height middle buffer inside the depth buffer (pitch 5120 x 720 rows = 3.6 MB)
        DWORD ds = pb_depth_buffer_addr() | 0x80000000, mid_at = (RT_PITCH * RG_RT_H + 0xFFF) & ~0xFFF;
        s_mid_pitch = pb_depth_buffer_pitch();
        if (s_mid_pitch < MID_W * 4 || mid_at + s_mid_pitch * (RG_RT_H / 2) > s_mid_pitch * 720u) return 0;
        s_rt = (u32 *)ds; s_mid = (u32 *)(ds + mid_at);
    } else s_rt = MmAllocateContiguousMemoryEx(RT_PITCH * RG_RT_H, 0, MAXRAM, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE);
    s_vb = MmAllocateContiguousMemoryEx(max_verts * sizeof(RgVert), 0, MAXRAM, 0x1000, PAGE_READWRITE);
    s_pv = MmAllocateContiguousMemoryEx(1100 * 4 * sizeof(RgVert), 0, MAXRAM, 0x1000, PAGE_READWRITE);
#if CFG_XBOX_GPU_OVERLAP   // stage 4: a second vertex buffer, so the CPU builds frame N+1 while the GPU draws N
    s_vb2 = MmAllocateContiguousMemoryEx(max_verts * sizeof(RgVert), 0, MAXRAM, 0x1000, PAGE_READWRITE);
#endif
    g_rg_debug[8] = 3 | (!s_rt) << 4 | (s_hd && !s_mid) << 5 | (!s_vb) << 6 | (!s_pv) << 7;
    if (!s_rt || (s_hd && !s_mid) || !s_vb || !s_pv) return 0;
    if (npages > RG_MAX_PAGES) npages = RG_MAX_PAGES;
    for (s_npages = 0; s_npages < npages; s_npages++) {
        s_pages[s_npages] = MmAllocateContiguousMemoryEx(RG_PAGE_W * RG_PAGE_H * 4, 0, MAXRAM, 0x1000, PAGE_READWRITE);
        if (!s_pages[s_npages]) break;
    }
    g_rg_debug[8] = 4 | s_npages << 8;
    if (!s_npages) return 0;
    u32 *pal = xgpu_alloc(RG_PAL_SLOTS * 1024);   // palette slots (64-byte aligned: 4 KB)
    if (!pal) return 0;
    // present vertices: 720p pass A (427 column strips per frame half) + pass B (240 row strips), 480p squeeze quad
    RgVert *v = s_pv; int n = 0;
    s_pv_a = n;
    // a 3-pixel strip from 3k samples at 3k + PIXC (+1, +2) and must read 2k + 0.5, 2k + 1, 2k + 1.5 (texel centres
    // at +0.5): texture coordinate 2k + 0.5 - PIXC / 2 at the strip's start, + 0.5 per pixel; identity axes: x + 0.5 - PIXC
    const float s0 = 0.5f - PIXC * 0.5f, s1 = 2.0f - PIXC * 0.5f, id = 0.5f - PIXC;
    const int HH = RG_RT_H / 2;
    for (int h = 0; h < 2; h++)
        for (int k = 0; k < 427; k++, n += 4) pv_quad(v + n, 3 * k, 0, 3 * k + 3, HH, 2 * k + s0, HH * h + id, 2 * k + s1, HH * (h + 1) + id);
    s_pv_b = n;
    for (int k = 0; k < 240; k++, n += 4) { int kl = k % (HH / 2); pv_quad(v + n, 0, 3 * k, MID_W, 3 * k + 3, id, 2 * kl + s0, MID_W + id, 2 * kl + s1); }
    s_pv_sd = n;
    {   // pixel centre X maps to (X + 0.5) * 854 / w in texels (both filters; nearest picks the closest texel)
        float sx = (float)RG_RT_W / s_w;
        pv_quad(v + n, 0, 0, s_w, RG_RT_H, (0.5f - PIXC) * sx, id, (s_w + 0.5f - PIXC) * sx, RG_RT_H + id); n += 4;
    }
    for (int i = 0; i < 240 * 4; i++) { s_pvb_base[i][0] = v[s_pv_b + i].x; s_pvb_base[i][1] = v[s_pv_b + i].y; }
    for (int i = 0; i < 4; i++) { s_sd_base[i][0] = v[s_pv_sd + i].x; s_sd_base[i][1] = v[s_pv_sd + i].y; }
    if (s_scr_pct != 100) s_scr_dirty = 1;
    load_rg_shaders();   // replaces the present shaders: the same pass-through + texture x colour serves both
    rg_init_xbox(s_pages, s_npages, s_vb, s_vb2, max_verts, pal);
    MmFreeContiguousMemory(s_tex); s_tex = NULL;   // the CPU-frame texture of the old present path
    { MM_STATISTICS ms; ms.Length = sizeof ms; if (MmQueryStatistics(&ms) >= 0) g_rg_debug[3] = 0xF0000000 | ms.AvailablePages; }
    return 1;
}
// Stage 4 pacing: with overlap the GPU may still be drawing the previous frame when this one is ready. Wait for it here
// (pb_reset needs the push buffer consumed, the RT / present targets are reused), then submit, queue the swap and wait
// for the vblank without waiting for the GPU: it draws this frame while the CPU builds the next one. A frame then costs
// max(CPU, GPU) instead of CPU + GPU, at one frame of extra latency (the swap was already one vblank later).
// Dev timing in g_rg_debug (rdtsc, 733 MHz): [10] CPU (update + building the batch), [11] waiting for the previous
// frame's GPU work, [12] waiting for the vblank, [28] submitting, [29] GPU time of a probe frame (s_probe: every n-th
// frame waits for its own GPU work and times it), [30] missed vblanks (cumulative), [31] forced syncs this frame | overlap << 16
static int s_probe_every, s_probe_n;
static volatile int s_gpu_pending;
void xgpu_wait_idle(void) { while (pb_busy()) { } s_gpu_pending = 0; }
void xgpu_probe(int every) { s_probe_every = every; }
static DWORD s_vbl_last;
int xgpu_rt_draw(const RgCmd *cmds, int ncmds, const RgVert *vb, int overlap, int syncs)
{
    unsigned long long t0 = rdtsc64();
    if (s_t_end) g_rg_debug[10] = (u32)(t0 - s_t_end);
    while (pb_busy()) { }   // the previous frame (overlap)
    unsigned long long tw = rdtsc64(); g_rg_debug[11] = (u32)(tw - t0);
    g_rg_debug[31] = (u32)syncs | (u32)overlap << 16;
    { int np = 0; for (int i = 0; i < ncmds; i++) np += cmds[i].tex >= RG_TEX0; g_rg_debug[13] = ncmds; g_rg_debug[14] = np; }
    {   // [24] vertices this frame, [25] dropped (batch full), [26] peak vertices, [27] CPU layer quads (0 = no CPU fallback)
        int nv, nb, nd, lq = 0; rg_stats(&nv, &nb, &nd);
        for (int i = 0; i < ncmds; i++) if (cmds[i].prim == RG_LAYER) lq += cmds[i].count;
        g_rg_debug[24] = nv; g_rg_debug[25] += nd; if ((u32)nv > g_rg_debug[26]) g_rg_debug[26] = nv; g_rg_debug[27] = lq;
    }
    if (s_scr_dirty) {   // Screen size changed: move the final present quads (rare; the GPU must be done with them)
        while (pb_busy()) { }
        for (int i = 0; i < 240 * 4; i++) scr_place(&s_pv[s_pv_b + i].x, &s_pv[s_pv_b + i].y, s_pvb_base[i][0], s_pvb_base[i][1]);
        for (int i = 0; i < 4; i++) scr_place(&s_pv[s_pv_sd + i].x, &s_pv[s_pv_sd + i].y, s_sd_base[i][0], s_sd_base[i][1]);
        s_scr_dirty = 0;
    }
    __asm__ __volatile__("wbinvd");   // pages, CPU layer and vertices out of the CPU cache into memory
    pb_reset();
    pb_target_surface((DWORD)s_rt, RG_RT_W, RG_RT_H, RT_PITCH);
    base_state();
    attribs(vb);
    int tex = -2, pal = -2, blend = -2;
    for (int i = 0; i < ncmds; i++) {
        const RgCmd *c = &cmds[i];
        if (c->count <= 0) continue;
        if (c->prim == RG_LAYER && c->pad) {   // stage 4: an opaque clear (page 0's white block x vertex colour)
            set_tex(s_pages[0], NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_A8R8G8B8, RG_PAGE_W * 4, RG_PAGE_W, RG_PAGE_H, 0); tex = 0;
            if (blend != -1) { set_blend(-1); blend = -1; }
            draw(NV097_SET_BEGIN_END_OP_QUADS, c->first, c->count);
            continue;
        }
        if (c->prim == RG_LAYER) {   // first + opaque, or added over the GPU-drawn world (rg_layer_add)
            set_tex(s_layer, NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_X8R8G8B8, RT_PITCH, RG_RT_W, RG_RT_H, 0); tex = -1;
            int b = c->blend == RG_ADD ? RG_ADD : -1;
            if (blend != b) { set_blend(b); blend = b; }
            draw(NV097_SET_BEGIN_END_OP_QUADS, c->first, c->count);
            continue;
        }
        if (c->tex >= RG_TEX0) {
            if (c->pal < 0 && !rg_tex_b4(c->tex)) continue;
            if (tex != c->tex || pal != c->pal) { set_tex_p8(c->tex, c->pal); tex = c->tex; pal = c->pal; }
        } else if (tex != c->tex) { set_tex(s_pages[c->tex], NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_A8R8G8B8, RG_PAGE_W * 4, RG_PAGE_W, RG_PAGE_H, 0); tex = c->tex; }
        if (blend != c->blend) { set_blend(c->blend); blend = c->blend; }
        draw(c->prim == RG_TRIS ? NV097_SET_BEGIN_END_OP_TRIANGLES : NV097_SET_BEGIN_END_OP_QUADS, c->first, c->count);
    }
    // present
    set_blend(-1);
    attribs(s_pv);
    if (s_hd) {
        for (int h = 0; h < 2; h++) {
            pb_target_surface((DWORD)s_mid, MID_W, RG_RT_H / 2, s_mid_pitch);
            base_state();
            set_tex(s_rt, NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_X8R8G8B8, RT_PITCH, RG_RT_W, RG_RT_H, 1);
            draw(NV097_SET_BEGIN_END_OP_QUADS, s_pv_a + h * 427 * 4, 427 * 4);
            pb_target_back_buffer();
            if (h == 0 && s_scr_pct < 100) scr_clear_back();
            base_state();
            set_tex(s_mid, NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_X8R8G8B8, s_mid_pitch, MID_W, RG_RT_H / 2, 1);
            draw(NV097_SET_BEGIN_END_OP_QUADS, s_pv_b + h * 120 * 4, 120 * 4);
        }
    } else {
        pb_target_back_buffer();
        if (s_scr_pct < 100) scr_clear_back();
        base_state();
        set_tex(s_rt, NV097_SET_TEXTURE_FORMAT_COLOR_LU_IMAGE_X8R8G8B8, RT_PITCH, RG_RT_W, RG_RT_H, CFG_XBOX_SQUEEZE_LINEAR);
        draw(NV097_SET_BEGIN_END_OP_QUADS, s_pv_sd, 4);
    }
    g_rg_debug[4] = (u32)pb_back_buffer() & 0x03FFFFFF; g_rg_debug[5] = (u32)s_layer & 0x03FFFFFF;
    if (!(g_rg_debug[6]++ & 15)) {   // free memory in 4 KB pages (dev readout)
        MM_STATISTICS ms; ms.Length = sizeof ms;
        if (MmQueryStatistics(&ms) >= 0) { g_rg_debug[7] = ms.AvailablePages; if (!g_rg_debug[15] || ms.AvailablePages < g_rg_debug[15]) g_rg_debug[15] = ms.AvailablePages; }   // [15] lowest seen
    }
    unsigned long long ts = rdtsc64(); g_rg_debug[28] = (u32)(ts - tw);
    int probe = s_probe_every > 0 && ++s_probe_n >= s_probe_every;
    if (!overlap || probe) {     // done with pages / frame / vertices before the CPU writes the next frame
        while (pb_busy()) { }
        if (probe) { s_probe_n = 0; g_rg_debug[29] = (u32)(rdtsc64() - tw); }
    }
    unsigned long long t1 = rdtsc64();
    if (g_rg_debug[9] == 0x484F4C44) {   // dev: a debugger wrote "HOLD": park on this finished frame until it writes 0
        while (pb_busy()) { }
        g_rg_debug[8] = 0x48454C44;      // "HELD"
        while (g_rg_debug[9] == 0x484F4C44) { }
        g_rg_debug[8] = 0x204;
    }
    while (pb_finished()) { }   // swap at the next vblank
    DWORD vc = pb_wait_for_vbl();
    if (s_vbl_last && vc - s_vbl_last > 1) g_rg_debug[30] += vc - s_vbl_last - 1;
    s_vbl_last = vc;
    s_t_end = rdtsc64(); g_rg_debug[12] = (u32)(s_t_end - t1);
    return overlap && !probe;
}
// the stage 4 perf overlay's numbers (ms at 733 MHz)
void xgpu_perf(RgPerf *p)
{
    const float k = 1.0f / 733000.0f;
    p->cpu_ms = g_rg_debug[10] * k; p->wait_ms = g_rg_debug[11] * k; p->submit_ms = g_rg_debug[28] * k;
    p->gpu_ms = g_rg_debug[29] * k; p->vbl_ms = g_rg_debug[12] * k; p->missed = (int)g_rg_debug[30];
    p->overlap = (int)(g_rg_debug[31] >> 16); p->free_kb = (int)g_rg_debug[7] * 4;
}
#endif
