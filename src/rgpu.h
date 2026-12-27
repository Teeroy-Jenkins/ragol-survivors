// GPU drawing (GPU_DRAFT.md): a per-frame batch of textured quads / triangles drawn into a render target (Xbox 854x480; PC the frame's size, common.h),
// then shown through the present pass (Xbox: 1.5x sharp upscale or 480p squeeze). gfx.c turns its primitives into
// batch entries while the GPU path is on; everything it does not route yet is still drawn on the CPU into the frame
// surface, which goes in as a full-screen "CPU layer" (first and opaque, or - while the run's world is on the GPU -
// cleared to black and added on top of the world, rg_layer_add).
//
// Textures:
// - "stamp pages": ARGB8888 atlases filled by the CPU (glyphs, icons, panel edge ramps...), each with a 4x4 white
//   block at (0,0) that untextured quads sample, so colour fills never break a batch.
// - paletted textures (stage 2: sprite atlas pages, map tiles, rooms): 8-bit indices, 2^lw x 2^lh texels, drawn
//   through a palette slot (256 ARGB, straight alpha). The Xbox keeps them swizzled in contiguous memory (NV2A
//   SZ_I8_A8R8G8B8: the GPU looks the palette up); the PC converts each texture + palette pair to an ARGB texture once
//   and caches it (as xemu does). Fill a texture before it is drawn in a frame.
#pragma once
#include <stdint.h>
typedef uint32_t u32;

// blend: src*a + dst*(1-a) / src*a + dst (colour only: the target's alpha is kept). The rest serve the stage 3 sphere
// mask, which lives in the target's alpha as T = how much of what is under the spheres still shows (1 = no sphere):
enum { RG_ALPHA = 0, RG_ADD = 1,
       RG_AMIN = 2,                        // alpha only: T = min(T, src a)           (a sphere: src a = 1 - its opacity)
       RG_ASET = 3,                        // alpha only: T = src a                    (reset)
       RG_DSTA = 4,                        // colour only: src * (1 - T) + dst * T     (the composite, src = sphere colour)
       RG_AERASE = 5,                      // alpha only: T = src a + T * (1 - src a) (a sprite in front: its pixels clear the mask)
       RG_NBLEND = 6 };
enum { RG_QUADS = 0, RG_TRIS = 1, RG_LAYER = 2 };
#define RG_PAGE_W 1024
#define RG_PAGE_H 512
#define RG_MAX_PAGES 8
#define RG_TEX0 16                        // first paletted texture id (ids below are stamp pages)
#define RG_MAX_TEX 512
#define RG_PAL_SLOTS 256
#define RG_RT_W 854                      // Xbox: the render target = the game's frame (SCREEN_W x SCREEN_H)
#define RG_RT_H 480

typedef struct { float x, y, u, v; u32 c; } RgVert;      // frame pixels, texels (Xbox paletted: 0..1), ARGB (straight alpha)
// tex: a stamp page or a paletted texture (pal = its palette slot, else -1); RG_LAYER: blend = how the CPU layer goes in
typedef struct { unsigned short tex; unsigned char blend, prim; short pal, pad; int first, count; } RgCmd;   // RG_LAYER pad 1 = opaque clear (vertex colour)
typedef struct { short page, x, y, w, h; } RgStamp;

// set up by the backend (PC: rg_init_sdl in rgpu.c, Xbox: xgpu.c through rg_init_xbox); 1 = on
int rg_active(void);
// vertex categories (2026-12-19): what each frame spends its budget on (RS_VSTAT, F3 overlay, tools/vstress.sh, the
// detail governor). game_draw marks them; rg_begin starts at VC_GROUND, rg_world(0) switches to VC_UI.
enum { VC_GROUND, VC_PICKUPS, VC_SHADOWS, VC_ENEMIES, VC_SPHERES, VC_SORTED, VC_SHOTS, VC_PARTS, VC_FX, VC_NUMS, VC_UI, VC_N };
void rg_cat(int c);                       // later vertices count in category c
void rg_cat_stats(int out[VC_N]);         // the last finished frame's vertices per category (dropped ones included)
int rg_world_used(void);                  // last finished frame: world vertices asked for (every category but VC_UI)
int rg_world_budget(void);                // the world's share of the budget (after the UI reserve)
int rg_world_dropped(void);               // last finished frame: world draws dropped
void rg_world(int on);                    // 1 = the run's world draws now: it stops short of the budget (UI reserve); 0 = after it
void rg_begin(void);                      // a new frame: empties the batch, puts the CPU layer first
void rg_layer_add(void);                  // the CPU layer goes here instead, added (the caller cleared it to black)
void rg_layer_defer(void);                // stage 3: no CPU layer first; one is drawn only if rg_layer_dirty() is called this frame
void rg_layer_dirty(void);
void rg_layer_clear(u32 c);               // stage 4: outside the world the frame starts with this opaque colour, not the layer
void rg_layer_first(void);                // ... unless the CPU draws after all: the layer goes first again
int rg_layer_cleared(u32 *c);             // 1 = a clear is pending (its colour in *c)
void rg_clip(int x0, int y0, int x1, int y1);   // frame pixels; quads are clipped on the CPU
#ifdef NXDK
#define rg_origin_y(y) ((void)0)
#else
void rg_origin_y(int y);                  // every y from here on (rg_clip's too) counts from this frame row (menus on tall PC views)
#endif
void rg_quad(int page, int blend, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, u32 ctop, u32 cbot);
void rg_quad4(int blend, float x0, float y0, float x1, float y1, u32 c00, u32 c10, u32 c11, u32 c01);   // untextured, a colour per corner (TL TR BR BL)
void rg_rect(int blend, int x, int y, int w, int h, u32 argb);
void rg_tri(int blend, float x0, float y0, float x1, float y1, float x2, float y2, u32 argb);
// stamp cache: 1 = cached (s filled), 0 = new (write w x h ARGB pixels at *px, row stride *stride, then draw), -1 = no room
int rg_stamp(uint64_t key, int w, int h, RgStamp *s, u32 **px, int *stride);
// rewrites part of a cached stamp: s = that part. The caller keeps to parts neither this frame nor the last one drew (rg_frame)
u32 *rg_stamp_edit(const RgStamp *s, int *stride);
int rg_frame(void);                       // counts the frames
void rg_stamp_draw(const RgStamp *s, int blend, int x, int y, int scale, u32 ctop, u32 cbot);
uint64_t rg_key(uint64_t h, const void *data, int n);   // FNV-1a step (start with h = 0)

// paletted textures (see the top)
int rg_tex_new(int lw, int lh);          // lw, lh 3..10; cleared to index 0; id or -1 (no memory / no id)
void rg_tex_free(int id);
void rg_tex_put(int id, int x, int y, const unsigned char *idx, int n);   // n indices along row y from x
void rg_tex_fill(int id, int x, int y, int w, int h, unsigned char v);
void rg_tex_clear(int id);                // every texel 0 (index 0 / transparent black)
// ARGB textures (straight alpha, no palette: pal -1 when drawn): rooms with more colours than a palette holds
int rg_tex_new32(int lw, int lh);
int rg_tex_is32(int id);
void rg_tex_put32(int id, int x, int y, const u32 *argb, int n);
int rg_tex_size(int id, int *w, int *h);
// the palette slot for key (copies argb when the key is new; argb NULL = lookup only), -1 = none (all used this frame)
int rg_pal(uint64_t key, const u32 *argb);
// a quad from a paletted texture (texel coordinates, flipped when u1 < u0), one colour
void rg_pquad(int tex, int pal, int blend, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, u32 c);
void rg_tex_stats(int *ntex, int *bytes);
// textured triangles from a paletted or ARGB texture: n vertices (3 per triangle), frame pixels + texels, unclipped
void rg_ptris(int tex, int pal, int blend, const RgVert *v, int n);
// any convex quads (4 vertices each, in order round the quad) from a paletted / ARGB texture, texels, unclipped
void rg_pquads(int tex, int pal, int blend, const RgVert *v, int n);
// untextured quads (u, v ignored), a colour per vertex, unclipped
void rg_cquads(int blend, const RgVert *v, int n);

// submits the frame to the GPU (the backend draws the render target; main.c then presents it)
void rg_end(void);
// frame stats for the perf readout (stage 4): quads + triangles this frame, batches, dropped (batch full)
void rg_stats(int *verts, int *batches, int *dropped);
int rg_frame_syncs(void);                 // Xbox overlap: times this frame had to wait for the GPU before a CPU write
// stage 4 perf overlay numbers (ms); batches etc. come from rg_stats
typedef struct { float cpu_ms, wait_ms, submit_ms, gpu_ms, vbl_ms; int missed, overlap, free_kb; } RgPerf;

#ifndef NXDK
#include <SDL.h>
// PC: needs a renderer with render-target support; layer = the CPU frame surface (XRGB8888, FRAME_W_MAX x FRAME_H_MAX; the frame is its top left)
int rg_init_sdl(SDL_Renderer *ren, const u32 *layer, int layer_pitch_bytes);
SDL_Texture *rg_target(void);             // FRAME_W_MAX x FRAME_H_MAX; the frame is its top left FRAME_W x FRAME_H
int rg_read_pixels(u32 *dst, int pitch_bytes);   // the render target as XRGB8888 (screenshots)
#else
// Xbox: called by xgpu.c once pbkit runs. pages = CPU-written page memory (GPU-visible), vbuf = vertex memory,
// pal = the palette table (RG_PAL_SLOTS x 256 words, contiguous, 64-byte aligned)
void rg_init_xbox(u32 *const *pages, int npages, RgVert *vbuf, RgVert *vbuf2, int max_verts, u32 *pal);
// xgpu.c draws the batch (vertices at vb) into the render target and shows it. overlap = return without waiting for the
// GPU (returns 1 while it may still be drawing); syncs = forced waits this frame (dev readout)
int xgpu_rt_draw(const RgCmd *cmds, int ncmds, const RgVert *vb, int overlap, int syncs);
void xgpu_wait_idle(void);                // waits until the GPU has finished everything submitted
void xgpu_screen_size(int pct);           // Options > System > Screen size: the picture shrunk to pct % (80..100), border black
void xgpu_probe(int every);               // every n-th frame waits for its own GPU work and times it (0 = never)
void xgpu_perf(RgPerf *p);                // the overlay numbers (Xbox)
// xgpu.c: contiguous GPU-visible memory (cached, aligned 4 KB) for paletted textures, and its release
void *xgpu_alloc(int bytes);
void xgpu_free(void *p);
// for xgpu.c: a paletted texture's swizzled pixels + size, a palette slot's address
const unsigned char *rg_tex_px(int id, int *lw, int *lh);
const u32 *rg_pal_addr(int slot);
int rg_tex_b4(int id);                    // 1 = ARGB (SZ_A8R8G8B8), else 8-bit paletted
#endif
