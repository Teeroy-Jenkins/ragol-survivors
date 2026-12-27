// GPU drawing batch + stamp pages (see rgpu.h). Backend-neutral; the PC backend (SDL renderer) is at the bottom,
// the Xbox one (pbkit / NV2A) is in xgpu.c.
#include "common.h"
#include "rgpu.h"

#define RG_MAXC 8192
// Every vertex is moved up-left by a quarter pixel: a quad from x to x+w then covers exactly those pixel columns
// and samples the right texel whether the GPU puts pixel centres on integers (D3D, NV2A) or at +0.5 (GL, xemu).
// (SDL renderers already treat integer coordinates as pixel edges: no shift on PC.)
#ifdef NXDK
#define BIAS 0.25f
#else
#define BIAS 0.0f
#endif

static int s_on;
static RgVert *s_v; static int s_maxv, s_nv;
static RgCmd s_cmd[RG_MAXC]; static int s_nc;
// UI reserve (2026-12-19): while the run's world draws (rg_world(1)) it may fill the budget only up to this share of it;
// the rest is kept for what draws after (HUD, level-up / red box windows, prompts). The world used to take everything
// in a big late-run crowd and the HUD + the red box window were dropped (a paused run waiting on an unseen window).
#define RG_UI_RESERVE_PCT 25
static int s_world_on, s_ui_v0, s_ui_peak;
static int s_cat, s_vc[VC_N], s_vc_last[VC_N], s_wdrop, s_wdrop_last, s_world_seen;   // vertex categories (rg_cat)
static int s_drop, s_frame, s_layer_skip;
// Stage 4 (Xbox): CPU/GPU overlap. rg_end submits the frame and returns without waiting, so the GPU draws frame N while
// the CPU builds N+1 into the other vertex buffer. Anything the in-flight frame samples (a texture, palette slot, stamp
// page or the CPU layer used in frame s_frame - 1) is written only after gpu_sync(). The PC's SDL renderer pipelines on
// its own: s_inflight stays 0 there.
static int s_inflight;
static int s_first_clear; static u32 s_clear_col;
static RgVert *s_vbuf[2];
static int s_layer_prev;               // the CPU layer was drawn by the frame in flight
static int s_nsync;                    // syncs forced this frame (perf readout)
static void gpu_sync(void)
{
    if (!s_inflight) return;
#ifdef NXDK
    xgpu_wait_idle();
#endif
    s_inflight = 0; s_nsync++;
}
#define INFLIGHT_USED(u) (s_inflight && (u) == s_frame - 1)
static float s_cx0, s_cy0, s_cx1, s_cy1;   // (set by rg_begin)
#ifdef NXDK
#define s_oy 0
#else
static int s_oy;                       // rg_origin_y
void rg_origin_y(int y) { s_oy = y; }
#endif

// ------------------------------------------------------------------ stamp pages
typedef struct { int nshelf, top, used; u32 gen; short sy[96], sh[96], sx[96]; int dirty0, dirty1; } Page;
static u32 *s_page_px[RG_MAX_PAGES];
static Page s_page[RG_MAX_PAGES];
static int s_npages;
#define ST_HASH 8192
typedef struct { uint64_t key; short page, x, y, w, h; u32 gen; } StEnt;
static StEnt s_st[ST_HASH];
static int s_st_n;
#ifndef NXDK
static unsigned s_sstat[3][3], s_presets;   // PC test (RS_VSTAT): damage numbers / other small stamps / panels: already there, new, no room; pages emptied
#endif

static void page_reset(int p)
{
    Page *pg = &s_page[p];
    pg->gen++; pg->nshelf = 0; pg->top = 4;   // rows 0-3: the white block
    u32 *px = s_page_px[p];
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) px[y * RG_PAGE_W + x] = 0xFFFFFFFF;
    pg->dirty0 = 0; pg->dirty1 = 4;
}
static void pages_init(u32 *const *pages, int n)
{
    s_npages = n > RG_MAX_PAGES ? RG_MAX_PAGES : n;
    for (int p = 0; p < s_npages; p++) { s_page_px[p] = pages[p]; s_page[p].gen = 1; page_reset(p); }
    memset(s_st, 0, sizeof s_st); s_st_n = 0;
}
uint64_t rg_key(uint64_t h, const void *data, int n)
{
    if (!h) h = 1469598103934665603ULL;
    const unsigned char *b = (const unsigned char *)data;
    for (int i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ULL; }
    return h;
}
// keeps only entries whose page was not reset since (the table fills with stale ones otherwise)
static void st_rebuild(void)
{
    static StEnt old[ST_HASH];
    memcpy(old, s_st, sizeof old); memset(s_st, 0, sizeof s_st); s_st_n = 0;
    for (int i = 0; i < ST_HASH; i++) if (old[i].key && old[i].gen == s_page[old[i].page].gen) {
        int h = (int)(old[i].key & (ST_HASH - 1));
        while (s_st[h].key) h = (h + 1) & (ST_HASH - 1);
        s_st[h] = old[i]; s_st_n++;
    }
}
static int shelf_alloc(int p, int w, int h, int *ox, int *oy)
{
    Page *pg = &s_page[p];
    int hh = (h + 3) & ~3;   // shelf heights in steps of 4 px: similar stamps share shelves
    for (int i = 0; i < pg->nshelf; i++)
        if (pg->sh[i] >= hh && pg->sh[i] <= hh + hh / 2 + 4 && pg->sx[i] + w <= RG_PAGE_W) {
            *ox = pg->sx[i]; *oy = pg->sy[i]; pg->sx[i] += w + 1; return 1;
        }
    if (pg->nshelf >= 96 || pg->top + hh > RG_PAGE_H || w > RG_PAGE_W) return 0;
    int i = pg->nshelf++;
    pg->sy[i] = (short)pg->top; pg->sh[i] = (short)hh; pg->sx[i] = (short)(w + 1);
    *ox = 0; *oy = pg->top; pg->top += hh + 1;
    return 1;
}
int rg_frame(void) { return s_frame; }
u32 *rg_stamp_edit(const RgStamp *s, int *stride)
{
    Page *pg = &s_page[s->page];
    if (pg->dirty1 <= pg->dirty0) { pg->dirty0 = s->y; pg->dirty1 = s->y + s->h; }
    else { if (s->y < pg->dirty0) pg->dirty0 = s->y; if (s->y + s->h > pg->dirty1) pg->dirty1 = s->y + s->h; }
    *stride = RG_PAGE_W;
    return s_page_px[s->page] + s->y * RG_PAGE_W + s->x;
}
static int stamp_get(uint64_t key, int w, int h, RgStamp *s, u32 **px, int *stride)
{
    if (!s_on || w <= 0 || h <= 0 || w > RG_PAGE_W || h > RG_PAGE_H - 4) return -1;
    if (!key) key = 1;
    int i = (int)(key & (ST_HASH - 1));
    while (s_st[i].key) {
        if (s_st[i].key == key && s_st[i].gen == s_page[s_st[i].page].gen) {
            s->page = s_st[i].page; s->x = s_st[i].x; s->y = s_st[i].y; s->w = s_st[i].w; s->h = s_st[i].h;
            s_page[s->page].used = s_frame;
            return 1;
        }
        i = (i + 1) & (ST_HASH - 1);
    }
    int p, ox = 0, oy = 0;
    for (p = 0; p < s_npages; p++) if (shelf_alloc(p, w, h, &ox, &oy)) break;
    if (p == s_npages) {   // full: empty the page used longest ago (never one this frame's batch already samples)
        int best = -1;
        for (int q = 0; q < s_npages; q++) if (s_page[q].used != s_frame && (best < 0 || s_page[q].used < s_page[best].used)) best = q;
        if (best < 0) return -1;
        if (INFLIGHT_USED(s_page[best].used)) gpu_sync();
        page_reset(best);
#ifndef NXDK
        s_presets++;
#endif
        if (!shelf_alloc(best, w, h, &ox, &oy)) return -1;
        p = best;
    }
    if (s_st_n > ST_HASH / 2) st_rebuild();
    i = (int)(key & (ST_HASH - 1));
    while (s_st[i].key) i = (i + 1) & (ST_HASH - 1);
    s_st[i] = (StEnt){ key, (short)p, (short)ox, (short)oy, (short)w, (short)h, s_page[p].gen }; s_st_n++;
    s->page = (short)p; s->x = (short)ox; s->y = (short)oy; s->w = (short)w; s->h = (short)h;
    s_page[p].used = s_frame;
    *px = rg_stamp_edit(s, stride);
    return 0;
}
int rg_stamp(uint64_t key, int w, int h, RgStamp *s, u32 **px, int *stride)
{
    int r = stamp_get(key, w, h, s, px, stride);
#ifndef NXDK
    if (s_on) s_sstat[s_cat == VC_NUMS ? 0 : w * h <= 2048 ? 1 : 2][r < 0 ? 2 : !r]++;
#endif
    return r;
}

// ------------------------------------------------------------------ paletted textures
// Xbox: swizzled (Morton order, the u bit first: xemu generate_swizzle_masks / the NV2A's layout) in contiguous memory
// from xgpu_alloc. PC: linear in malloc'd memory, converted per palette in the backend below.
typedef struct { u8 *px; u8 lw, lh, live, b4; int used; u32 gen; } Tex;   // b4: ARGB texels (4 bytes), else 8-bit indices
static Tex s_tex[RG_MAX_TEX];
static int s_tex_bytes, s_ntex;
static int tex_new(int lw, int lh, int b4)
{
    if (!s_on || lw < 3 || lh < 3 || lw > 10 || lh > 10) return -1;
    int id;
    for (id = RG_TEX0; id < RG_MAX_TEX && s_tex[id].live; id++) { }
    if (id >= RG_MAX_TEX) return -1;
    int n = 1 << (lw + lh + (b4 ? 2 : 0));
#ifdef NXDK
    u8 *px = xgpu_alloc(n);
#else
    u8 *px = malloc(n);
#endif
    if (!px) return -1;
    memset(px, 0, n);
    Tex *t = &s_tex[id];
    t->px = px; t->lw = (u8)lw; t->lh = (u8)lh; t->live = 1; t->b4 = (u8)b4; t->used = 0; t->gen++;
    s_tex_bytes += n; s_ntex++;
    return id;
}
static inline void tex_touch(int id) { if (INFLIGHT_USED(s_tex[id].used)) gpu_sync(); }
int rg_tex_new(int lw, int lh) { return tex_new(lw, lh, 0); }
int rg_tex_new32(int lw, int lh) { return tex_new(lw, lh, 1); }
int rg_tex_is32(int id) { return id >= RG_TEX0 && id < RG_MAX_TEX && s_tex[id].live && s_tex[id].b4; }
void rg_tex_clear(int id)
{
    if (id < RG_TEX0 || id >= RG_MAX_TEX || !s_tex[id].live) return;
    Tex *t = &s_tex[id];
    tex_touch(id);
    memset(t->px, 0, (size_t)1 << (t->lw + t->lh + (t->b4 ? 2 : 0))); t->gen++;
}
void rg_tex_free(int id)
{
    if (id < RG_TEX0 || id >= RG_MAX_TEX || !s_tex[id].live) return;
    Tex *t = &s_tex[id];
    tex_touch(id);
#ifdef NXDK
    xgpu_free(t->px);
#else
    free(t->px);
#endif
    s_tex_bytes -= 1 << (t->lw + t->lh + (t->b4 ? 2 : 0)); s_ntex--;
    t->px = NULL; t->live = 0; t->gen++;
}
int rg_tex_size(int id, int *w, int *h)
{
    if (id < RG_TEX0 || id >= RG_MAX_TEX || !s_tex[id].live) return 0;
    *w = 1 << s_tex[id].lw; *h = 1 << s_tex[id].lh; return 1;
}
void rg_tex_stats(int *ntex, int *bytes) { *ntex = s_ntex; *bytes = s_tex_bytes; }
#ifdef NXDK
// swizzle tables for one texture size: offset = sw_u[x] | sw_v[y] (two sizes cached: atlas pages + map tiles)
static struct { int lw, lh; u32 u[1024], v[1024]; } s_sw[2];
static int s_sw_next;
static const u32 *sw_tab(int lw, int lh, const u32 **v)
{
    for (int k = 0; k < 2; k++) if (s_sw[k].lw == lw && s_sw[k].lh == lh) { *v = s_sw[k].v; return s_sw[k].u; }
    int k = s_sw_next; s_sw_next ^= 1;
    u32 mu = 0, mv = 0; int i = 0, W = 1 << lw, H = 1 << lh;
    for (int bit = 1; bit < W || bit < H; bit <<= 1) {
        if (bit < W) mu |= 1u << i++;
        if (bit < H) mv |= 1u << i++;
    }
    for (int x = 0; x < W; x++) { u32 o = 0, m = mu; for (int b = 0; m; b++) { u32 low = m & -m; if (x >> b & 1) o |= low; m &= m - 1; } s_sw[k].u[x] = o; }
    for (int y = 0; y < H; y++) { u32 o = 0, m = mv; for (int b = 0; m; b++) { u32 low = m & -m; if (y >> b & 1) o |= low; m &= m - 1; } s_sw[k].v[y] = o; }
    s_sw[k].lw = lw; s_sw[k].lh = lh;
    *v = s_sw[k].v; return s_sw[k].u;
}
const unsigned char *rg_tex_px(int id, int *lw, int *lh)
{
    if (id < RG_TEX0 || id >= RG_MAX_TEX || !s_tex[id].live) return NULL;
    *lw = s_tex[id].lw; *lh = s_tex[id].lh; return s_tex[id].px;
}
#endif
void rg_tex_put(int id, int x, int y, const unsigned char *idx, int n)
{
    if (id < RG_TEX0 || id >= RG_MAX_TEX || !s_tex[id].live || s_tex[id].b4) return;
    Tex *t = &s_tex[id];
    tex_touch(id);
    int W = 1 << t->lw, H = 1 << t->lh;
    if (y < 0 || y >= H) return;
    if (x < 0) { idx -= x; n += x; x = 0; }
    if (x + n > W) n = W - x;
    if (n <= 0) return;
#ifdef NXDK
    const u32 *sv, *su = sw_tab(t->lw, t->lh, &sv);
    u8 *row = t->px + sv[y];
    for (int k = 0; k < n; k++) row[su[x + k]] = idx[k];
#else
    memcpy(t->px + (y << t->lw) + x, idx, n);
#endif
    t->gen++;
}
void rg_tex_put32(int id, int x, int y, const u32 *argb, int n)
{
    if (id < RG_TEX0 || id >= RG_MAX_TEX || !s_tex[id].live || !s_tex[id].b4) return;
    Tex *t = &s_tex[id];
    tex_touch(id);
    int W = 1 << t->lw, H = 1 << t->lh;
    if (y < 0 || y >= H) return;
    if (x < 0) { argb -= x; n += x; x = 0; }
    if (x + n > W) n = W - x;
    if (n <= 0) return;
#ifdef NXDK
    const u32 *sv, *su = sw_tab(t->lw, t->lh, &sv);
    u32 *row = (u32 *)t->px + sv[y];
    for (int k = 0; k < n; k++) row[su[x + k]] = argb[k];
#else
    memcpy((u32 *)t->px + (y << t->lw) + x, argb, n * 4);
#endif
    t->gen++;
}
void rg_tex_fill(int id, int x, int y, int w, int h, unsigned char v)
{
    if (id < RG_TEX0 || id >= RG_MAX_TEX || !s_tex[id].live || w <= 0) return;
    u8 row[1024];
    if (w > 1024) w = 1024;
    memset(row, v, w);
    for (int r = 0; r < h; r++) rg_tex_put(id, x, y + r, row, w);
}

// palette slots: an LRU table keyed by the caller's 64-bit key. A slot drawn this frame is never reused in it. The
// Xbox table is GPU memory at fixed addresses (xemu caches a texture + palette pair by the palette's address).
static u32 *s_pal_px;                       // RG_PAL_SLOTS x 256
static struct { uint64_t key; int used; u32 gen; } s_pal[RG_PAL_SLOTS];
#define PAL_HASH 1024
static short s_pal_h[PAL_HASH];             // key hash -> slot + 1 (0 = empty); rebuilt when a slot changes key
static void pal_rehash(void)
{
    memset(s_pal_h, 0, sizeof s_pal_h);
    for (int s = 0; s < RG_PAL_SLOTS; s++) if (s_pal[s].key) {
        int h = (int)(s_pal[s].key * 0x9E3779B97F4A7C15ull >> 54) & (PAL_HASH - 1);
        while (s_pal_h[h]) h = (h + 1) & (PAL_HASH - 1);
        s_pal_h[h] = (short)(s + 1);
    }
}
int rg_pal(uint64_t key, const u32 *argb)
{
    if (!s_on || !s_pal_px) return -1;
    if (!key) key = 1;
    int h = (int)(key * 0x9E3779B97F4A7C15ull >> 54) & (PAL_HASH - 1);
    while (s_pal_h[h]) {
        int s = s_pal_h[h] - 1;
        if (s_pal[s].key == key) { s_pal[s].used = s_frame; return s; }
        h = (h + 1) & (PAL_HASH - 1);
    }
    if (!argb) return -1;
    int best = -1;
    for (int s = 0; s < RG_PAL_SLOTS; s++) {
        if (!s_pal[s].key) { best = s; break; }
        if (s_pal[s].used != s_frame && (best < 0 || s_pal[s].used < s_pal[best].used)) best = s;
    }
    if (best < 0) return -1;
    if (INFLIGHT_USED(s_pal[best].used)) gpu_sync();
    int had = s_pal[best].key != 0;
    s_pal[best].key = key; s_pal[best].used = s_frame; s_pal[best].gen++;
    memcpy(s_pal_px + best * 256, argb, 1024);
    if (had) pal_rehash();
    else { while (s_pal_h[h]) h = (h + 1) & (PAL_HASH - 1); s_pal_h[h] = (short)(best + 1); }
    return best;
}
#ifdef NXDK
const u32 *rg_pal_addr(int slot) { return s_pal_px + slot * 256; }
#endif

// ------------------------------------------------------------------ batch
int rg_active(void) { return s_on; }
void rg_cat(int c) { if (c >= 0 && c < VC_N) s_cat = c; }
void rg_cat_stats(int out[VC_N]) { memcpy(out, s_vc_last, sizeof s_vc_last); }
int rg_world_used(void) { int t = 0; for (int i = 0; i < VC_N; i++) if (i != VC_UI) t += s_vc_last[i]; return t; }
int rg_world_budget(void) { return s_maxv - s_maxv * RG_UI_RESERVE_PCT / 100; }
int rg_world_dropped(void) { return s_wdrop_last; }
static void cat_finish(void)   // (rg_end: the frame is complete)
{
    if (!s_world_seen) {   // no run world this frame (menus, title): all of it is UI, the world asked for nothing
        int t = 0; for (int i = 0; i < VC_N; i++) { t += s_vc[i]; s_vc[i] = 0; }
        s_vc[VC_UI] = t; s_wdrop = 0;
    }
    memcpy(s_vc_last, s_vc, sizeof s_vc); s_wdrop_last = s_wdrop;
}
void rg_world(int on)
{
    if (on) s_world_seen = 1; else s_cat = VC_UI;
    if (s_world_on && !on) s_ui_v0 = s_nv;   // (the UI's own use: RS_VSTAT)
    s_world_on = on;
}
void rg_stats(int *verts, int *batches, int *dropped) { *verts = s_nv; *batches = s_nc; *dropped = s_drop; }
int rg_frame_syncs(void) { return s_nsync; }
void rg_clip(int x0, int y0, int x1, int y1) { s_cx0 = (float)x0; s_cy0 = (float)(y0 + s_oy); s_cx1 = (float)x1; s_cy1 = (float)(y1 + s_oy); }
void rg_begin(void)
{
    if (s_nv - s_ui_v0 > s_ui_peak) s_ui_peak = s_nv - s_ui_v0;
    s_frame++; s_nv = 0; s_nc = 0; s_drop = 0; s_world_on = 0; s_ui_v0 = 0;
    memset(s_vc, 0, sizeof s_vc); s_wdrop = 0; s_cat = VC_GROUND; s_world_seen = 0; s_layer_skip = 0; s_nsync = 0; s_first_clear = 1; s_clear_col = 0;   // (stage 4: a GPU frame starts black unless the CPU draws)
    rg_origin_y(0); rg_clip(0, 0, SCREEN_W, SCREEN_H);
    if (!s_on) return;
    if (s_vbuf[1]) s_v = s_vbuf[s_frame & 1];   // (Xbox overlap: the other buffer may still be drawing)
    // the CPU layer: one screen quad as the first 4 vertices (the Xbox draws it; the PC copies the surface)
    float b = BIAS, W = SCREEN_W, H = SCREEN_H;
    s_v[0] = (RgVert){ -b, -b, 0, 0, 0xFFFFFFFF }; s_v[1] = (RgVert){ W - b, -b, W, 0, 0xFFFFFFFF };
    s_v[2] = (RgVert){ W - b, H - b, W, H, 0xFFFFFFFF }; s_v[3] = (RgVert){ -b, H - b, 0, H, 0xFFFFFFFF };
    s_nv = 4;
    s_cmd[0] = (RgCmd){ 0, RG_ALPHA, RG_LAYER, -1, 0, 0, 4 }; s_nc = 1;
}
// the run's world drew on the GPU: the CPU layer (cleared to black by gfx.c, holding what is still CPU-drawn) is added
// here, over what the batch has so far, instead of going in first
void rg_layer_add(void)
{
    if (!s_on || s_nc >= RG_MAXC) return;
    s_cmd[0].count = 0;
    s_cmd[s_nc++] = (RgCmd){ 0, RG_ADD, RG_LAYER, -1, 0, 0, 4 };
}
// stage 3: the world draws entirely on the GPU; the CPU layer comes in (where rg_layer_add put it) only once gfx.c
// reports a CPU write this frame (it then clears the surface first)
void rg_layer_defer(void) { if (!s_on) return; s_cmd[0].count = 0; s_layer_skip = 1; }
void rg_layer_dirty(void) { s_layer_skip = 0; if (s_layer_prev) gpu_sync(); }
// stage 4: a GPU frame outside the run's world starts with an opaque clear of colour c in place of the CPU layer (no
// 1.6 MB CPU fill, no upload, no full-screen texture pass). rg_layer_first() brings the layer back when the CPU draws
// after all (gfx.c then fills the surface with that colour itself).
void rg_layer_clear(u32 c) { if (!s_on) return; s_first_clear = 1; s_clear_col = c; }
void rg_layer_first(void) { s_first_clear = 0; if (s_layer_prev) gpu_sync(); }
int rg_layer_cleared(u32 *c) { if (s_first_clear && c) *c = s_clear_col; return s_first_clear; }
static void layer_finish(void)
{
    if (s_layer_skip) for (int i = 0; i < s_nc; i++) if (s_cmd[i].prim == RG_LAYER) s_cmd[i].count = 0;
    if (s_first_clear && s_nc && s_cmd[0].prim == RG_LAYER && s_cmd[0].count) {   // the clear: page 0's white block, opaque
        s_cmd[0].pad = 1;
        for (int k = 0; k < 4; k++) { s_v[k].u = s_v[k].v = 2.0f; s_v[k].c = 0xFF000000 | s_clear_col; }
    }
    s_layer_prev = 0;
    for (int i = 0; i < s_nc; i++) if (s_cmd[i].prim == RG_LAYER && s_cmd[i].count && !s_cmd[i].pad) s_layer_prev = 1;
}
// the command these vertices go into (a new one when texture, palette, blend or primitive changes); page < 0 = any
// stamp page (white fill: keeps the current stamp page, a paletted texture can't fill)
static RgVert *emit(int page, int pal, int blend, int prim, int n, int *pg_out)
{
    int vmax = s_world_on ? s_maxv - s_maxv * RG_UI_RESERVE_PCT / 100 : s_maxv;
    int cmax = s_world_on ? RG_MAXC - RG_MAXC * RG_UI_RESERVE_PCT / 100 : RG_MAXC;
    s_vc[s_cat] += n;
    if (s_nv + n > vmax) { s_drop++; if (s_cat != VC_UI) s_wdrop++; return NULL; }
    RgCmd *c = s_nc ? &s_cmd[s_nc - 1] : NULL;
    if (page < 0) { page = c && c->prim != RG_LAYER && c->tex < RG_TEX0 ? c->tex : 0; pal = -1; }
    if (!c || c->tex != page || c->pal != pal || c->blend != blend || c->prim != prim) {
        if (s_nc >= cmax) { s_drop++; if (s_cat != VC_UI) s_wdrop++; return NULL; }
        c = &s_cmd[s_nc++];
        *c = (RgCmd){ (unsigned short)page, (unsigned char)blend, (unsigned char)prim, (short)pal, 0, s_nv, 0 };
    }
    if (page < RG_TEX0) s_page[page].used = s_frame; else s_tex[page].used = s_frame;
    c->count += n;
    RgVert *v = s_v + s_nv; s_nv += n;
    *pg_out = page;
    return v;
}
static inline void shift_y(RgVert *v, int n)   // rg_origin_y for vertices that go in as they are
{
#ifndef NXDK
    if (s_oy) for (int k = 0; k < n; k++) v[k].y += s_oy;
#else
    (void)v; (void)n;
#endif
}
static inline u32 lerpc(u32 a, u32 b, float t)
{
    if (a == b) return a;
    u32 r = 0;
    for (int s = 0; s < 32; s += 8) {
        int ca = (a >> s) & 255, cb = (b >> s) & 255;
        r |= (u32)(int)(ca + (cb - ca) * t + 0.5f) << s;
    }
    return r;
}
static void quad_full(int page, int pal, int blend, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
                      u32 c00, u32 c10, u32 c11, u32 c01)
{
    if (x1 <= x0 || y1 <= y0) return;
#ifndef NXDK
    y0 += s_oy; y1 += s_oy;
#endif
    // clip on the CPU (texture coordinates and colours follow)
    if (x0 < s_cx0 || x1 > s_cx1 || y0 < s_cy0 || y1 > s_cy1) {
        if (x1 <= s_cx0 || x0 >= s_cx1 || y1 <= s_cy0 || y0 >= s_cy1) return;
        float w = x1 - x0, h = y1 - y0, a = 0, b = 1, c = 0, d = 1;
        if (x0 < s_cx0) a = (s_cx0 - x0) / w;
        if (x1 > s_cx1) b = (s_cx1 - x0) / w;
        if (y0 < s_cy0) c = (s_cy0 - y0) / h;
        if (y1 > s_cy1) d = (s_cy1 - y0) / h;
        float nu0 = u0 + (u1 - u0) * a, nu1 = u0 + (u1 - u0) * b, nv0 = v0 + (v1 - v0) * c, nv1 = v0 + (v1 - v0) * d;
        if (c00 != c10 || c00 != c11 || c00 != c01) {
            u32 t0 = lerpc(c00, c10, a), t1 = lerpc(c00, c10, b), b0 = lerpc(c01, c11, a), b1 = lerpc(c01, c11, b);
            c00 = lerpc(t0, b0, c); c10 = lerpc(t1, b1, c); c11 = lerpc(t1, b1, d); c01 = lerpc(t0, b0, d);
        }
        x0 += w * a; x1 = x0 + w * (b - a); y0 += h * c; y1 = y0 + h * (d - c);
        u0 = nu0; u1 = nu1; v0 = nv0; v1 = nv1;
    }
    int pg;
    RgVert *v = emit(page, pal, blend, RG_QUADS, 4, &pg);
    if (!v) return;
    if (page < 0) { u0 = u1 = v0 = v1 = 2.0f; }   // the white block
    x0 -= BIAS; x1 -= BIAS; y0 -= BIAS; y1 -= BIAS;
    v[0] = (RgVert){ x0, y0, u0, v0, c00 }; v[1] = (RgVert){ x1, y0, u1, v0, c10 };
    v[2] = (RgVert){ x1, y1, u1, v1, c11 }; v[3] = (RgVert){ x0, y1, u0, v1, c01 };
}
void rg_quad(int page, int blend, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, u32 ctop, u32 cbot)
{
    quad_full(page, -1, blend, x0, y0, x1, y1, u0, v0, u1, v1, ctop, ctop, cbot, cbot);
}
void rg_quad4(int blend, float x0, float y0, float x1, float y1, u32 c00, u32 c10, u32 c11, u32 c01)
{
    quad_full(-1, -1, blend, x0, y0, x1, y1, 0, 0, 0, 0, c00, c10, c11, c01);
}
void rg_rect(int blend, int x, int y, int w, int h, u32 argb)
{
    if (w <= 0 || h <= 0) return;
    quad_full(-1, -1, blend, (float)x, (float)y, (float)(x + w), (float)(y + h), 0, 0, 0, 0, argb, argb, argb, argb);
}
void rg_tri(int blend, float x0, float y0, float x1, float y1, float x2, float y2, u32 argb)
{
    int pg;
    RgVert *v = emit(-1, -1, blend, RG_TRIS, 3, &pg);
    if (!v) return;
    v[0] = (RgVert){ x0 - BIAS, y0 - BIAS, 2, 2, argb }; v[1] = (RgVert){ x1 - BIAS, y1 - BIAS, 2, 2, argb }; v[2] = (RgVert){ x2 - BIAS, y2 - BIAS, 2, 2, argb };
    shift_y(v, 3);
}
void rg_stamp_draw(const RgStamp *s, int blend, int x, int y, int scale, u32 ctop, u32 cbot)
{
    quad_full(s->page, -1, blend, (float)x, (float)y, (float)(x + s->w * scale), (float)(y + s->h * scale),
              (float)s->x, (float)s->y, (float)(s->x + s->w), (float)(s->y + s->h), ctop, ctop, cbot, cbot);
}
void rg_pquad(int tex, int pal, int blend, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, u32 c)
{
    if (tex < RG_TEX0 || tex >= RG_MAX_TEX || !s_tex[tex].live) return;
    if (s_tex[tex].b4) pal = -1; else if (pal < 0) return;
#ifdef NXDK   // swizzled textures take normalized coordinates
    float iw = 1.0f / (1 << s_tex[tex].lw), ih = 1.0f / (1 << s_tex[tex].lh);
    u0 *= iw; u1 *= iw; v0 *= ih; v1 *= ih;
#endif
    if (pal >= 0) s_pal[pal].used = s_frame;
    quad_full(tex, pal, blend, x0, y0, x1, y1, u0, v0, u1, v1, c, c, c, c);
}

// textured triangles (n vertices, 3 per triangle: frame pixels + texels, not clipped: the caller keeps them inside)
void rg_ptris(int tex, int pal, int blend, const RgVert *src, int n)
{
    if (tex < RG_TEX0 || tex >= RG_MAX_TEX || !s_tex[tex].live || n < 3) return;
    if (s_tex[tex].b4) pal = -1; else if (pal < 0) return;
    float iw = 1, ih = 1;
#ifdef NXDK
    iw = 1.0f / (1 << s_tex[tex].lw); ih = 1.0f / (1 << s_tex[tex].lh);
#endif
    if (pal >= 0) s_pal[pal].used = s_frame;
    int pg;
    RgVert *v = emit(tex, pal, blend, RG_TRIS, n - n % 3, &pg);
    if (!v) return;
    for (int k = 0; k < n - n % 3; k++) v[k] = (RgVert){ src[k].x - BIAS, src[k].y - BIAS, src[k].u * iw, src[k].v * ih, src[k].c };
    shift_y(v, n - n % 3);
}
// any convex quads from a texture (texels): light strips (stage 3)
void rg_pquads(int tex, int pal, int blend, const RgVert *src, int n)
{
    n -= n % 4;
    if (tex < RG_TEX0 || tex >= RG_MAX_TEX || !s_tex[tex].live || n < 4) return;
    if (s_tex[tex].b4) pal = -1; else if (pal < 0) return;
    float iw = 1, ih = 1;
#ifdef NXDK
    iw = 1.0f / (1 << s_tex[tex].lw); ih = 1.0f / (1 << s_tex[tex].lh);
#endif
    if (pal >= 0) s_pal[pal].used = s_frame;
    int pg;
    RgVert *v = emit(tex, pal, blend, RG_QUADS, n, &pg);
    if (!v) return;
    for (int k = 0; k < n; k++) v[k] = (RgVert){ src[k].x - BIAS, src[k].y - BIAS, src[k].u * iw, src[k].v * ih, src[k].c };
    shift_y(v, n);
}
void rg_cquads(int blend, const RgVert *src, int n)
{
    n -= n % 4;
    if (n < 4) return;
    int pg;
    RgVert *v = emit(-1, -1, blend, RG_QUADS, n, &pg);
    if (!v) return;
    for (int k = 0; k < n; k++) v[k] = (RgVert){ src[k].x - BIAS, src[k].y - BIAS, 2, 2, src[k].c };
    shift_y(v, n);
}
#ifdef NXDK
int rg_tex_b4(int id) { return id >= RG_TEX0 && id < RG_MAX_TEX && s_tex[id].b4; }
void rg_init_xbox(u32 *const *pages, int npages, RgVert *vbuf, RgVert *vbuf2, int max_verts, u32 *pal)
{
    pages_init(pages, npages);
    s_pal_px = pal; memset(s_pal, 0, sizeof s_pal); pal_rehash();
    s_vbuf[0] = vbuf; s_vbuf[1] = vbuf2;   // vbuf2 NULL = no overlap (one buffer: every frame waits for the GPU)
    s_v = vbuf; s_maxv = max_verts; s_on = 1;
}
void rg_end(void)
{
    if (!s_on) return;
    cat_finish();
    for (int p = 0; p < s_npages; p++) s_page[p].dirty0 = s_page[p].dirty1 = 0;
    layer_finish();
    s_inflight = 0;   // (xgpu_rt_draw waits for the previous frame before it submits this one)
    s_inflight = xgpu_rt_draw(s_cmd, s_nc, s_v, s_vbuf[1] != NULL, s_nsync);
}
#else
// ------------------------------------------------------------------ PC backend (SDL renderer)
static SDL_Renderer *s_ren;
static SDL_Texture *s_rt, *s_layer, *s_ptex[RG_MAX_PAGES];
static const u32 *s_layer_px; static int s_layer_pitch;
static SDL_Vertex *s_sv; static int *s_idx;
static int s_bm_ok;   // the renderer takes custom blend modes (D3D / GL; not the software one)
static SDL_BlendMode s_bm[RG_NBLEND];
static void pc_blend_init(void);
// paletted textures: each texture + palette pair drawn is converted to an ARGB texture once (as xemu does), kept while
// neither changes (texture / palette generation), least recently used dropped first
#define PCC_N 192
static struct { int tex, pal; u32 tgen, pgen, use; int w, h; SDL_Texture *t; } s_pcc[PCC_N];
static u32 s_pcc_tick, *s_pcc_buf;
static SDL_Texture *pc_ptex(int tex, int pal)
{
    const Tex *t = &s_tex[tex]; int w = 1 << t->lw, h = 1 << t->lh, lru = 0;
    for (int i = 0; i < PCC_N; i++) {
        if (s_pcc[i].t && s_pcc[i].tex == tex && s_pcc[i].pal == pal) {
            if (s_pcc[i].tgen == t->gen && s_pcc[i].pgen == (pal >= 0 ? s_pal[pal].gen : 0)) { s_pcc[i].use = ++s_pcc_tick; return s_pcc[i].t; }
            lru = i; goto convert;
        }
        if (!s_pcc[i].t || s_pcc[i].use < s_pcc[lru].use) lru = i;
        if (!s_pcc[lru].t) break;
    }
convert:
    if (s_pcc[lru].t && (s_pcc[lru].w != w || s_pcc[lru].h != h)) { SDL_DestroyTexture(s_pcc[lru].t); s_pcc[lru].t = NULL; }
    if (!s_pcc[lru].t) {
        s_pcc[lru].t = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!s_pcc[lru].t) return NULL;
        SDL_SetTextureScaleMode(s_pcc[lru].t, SDL_ScaleModeNearest);
        s_pcc[lru].w = w; s_pcc[lru].h = h;
    }
    if (t->b4) SDL_UpdateTexture(s_pcc[lru].t, NULL, t->px, w * 4);
    else {
        const u32 *pp = s_pal_px + pal * 256; const u8 *ix = t->px;
        for (int k = 0; k < w * h; k++) s_pcc_buf[k] = pp[ix[k]];
        SDL_UpdateTexture(s_pcc[lru].t, NULL, s_pcc_buf, w * 4);
    }
    s_pcc[lru].tex = tex; s_pcc[lru].pal = pal; s_pcc[lru].tgen = t->gen; s_pcc[lru].pgen = pal >= 0 ? s_pal[pal].gen : 0; s_pcc[lru].use = ++s_pcc_tick;
    return s_pcc[lru].t;
}

int rg_init_sdl(SDL_Renderer *ren, const u32 *layer, int layer_pitch_bytes)
{
    SDL_RendererInfo ri;
    if (!ren || SDL_GetRendererInfo(ren, &ri) || !(ri.flags & SDL_RENDERER_TARGETTEXTURE)) return 0;
    s_ren = ren;
    s_rt = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, FRAME_W_MAX, FRAME_H_MAX);
    s_layer = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, FRAME_W_MAX, FRAME_H_MAX);
    if (!s_rt || !s_layer) return 0;
    SDL_SetTextureScaleMode(s_rt, SDL_ScaleModeNearest);
    SDL_SetTextureBlendMode(s_rt, SDL_BLENDMODE_NONE);   // its alpha holds sphere masks: the present copies colour only
    SDL_SetTextureScaleMode(s_layer, SDL_ScaleModeNearest);
    pc_blend_init();
    s_bm_ok = SDL_SetTextureBlendMode(s_layer, s_bm[RG_AMIN]) == 0;
    SDL_SetTextureBlendMode(s_layer, SDL_BLENDMODE_NONE);
    int np = CFG_GPU_PC_PAGES;
    if (getenv("RS_PAGES")) np = CLAMP(atoi(getenv("RS_PAGES")), 1, RG_MAX_PAGES);   // dev: RS_PAGES=2 = the Xbox's stamp room (CFG_GPU_XBOX_PAGES)
    static u32 *pg[RG_MAX_PAGES];
    for (int p = 0; p < np; p++) {
        pg[p] = calloc((size_t)RG_PAGE_W * RG_PAGE_H, 4);
        s_ptex[p] = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, RG_PAGE_W, RG_PAGE_H);
        if (!pg[p] || !s_ptex[p]) return 0;
        SDL_SetTextureScaleMode(s_ptex[p], SDL_ScaleModeNearest);
    }
    s_maxv = CFG_GPU_PC_MAX_VERTS;
    if (getenv("RS_MAXV")) s_maxv = atoi(getenv("RS_MAXV")) & ~3;   // dev: a small budget (UI reserve test: the world overflows, the HUD must stay)
    s_v = malloc(sizeof(RgVert) * s_maxv);
    s_sv = malloc(sizeof(SDL_Vertex) * s_maxv);
    s_idx = malloc(sizeof(int) * (s_maxv / 4) * 6);
    if (!s_v || !s_sv || !s_idx) return 0;
    for (int q = 0; q < s_maxv / 4; q++) {
        int *ix = s_idx + q * 6, b = q * 4;
        ix[0] = b; ix[1] = b + 1; ix[2] = b + 2; ix[3] = b; ix[4] = b + 2; ix[5] = b + 3;
    }
    pages_init(pg, np);
    s_pal_px = calloc(RG_PAL_SLOTS * 256, 4); s_pcc_buf = malloc(1024 * 1024 * 4);
    if (!s_pal_px || !s_pcc_buf) return 0;
    memset(s_pal, 0, sizeof s_pal); pal_rehash();
    s_layer_px = layer; s_layer_pitch = layer_pitch_bytes;
    s_on = 1;
    return 1;
}
SDL_Texture *rg_target(void) { return s_rt; }
// SDL blend modes per RG_ blend (custom ones keep the target's alpha: only the sphere passes write it)
static void pc_blend_init(void)
{
    s_bm[RG_ALPHA] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_SRC_ALPHA, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
                                                SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
    s_bm[RG_ADD] = SDL_BLENDMODE_ADD;   // (alpha: zero / one = kept)
    s_bm[RG_AMIN] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                               SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_MINIMUM);
    s_bm[RG_AERASE] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                                 SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
    s_bm[RG_ASET] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
                                               SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ZERO, SDL_BLENDOPERATION_ADD);
    s_bm[RG_DSTA] = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE_MINUS_DST_ALPHA, SDL_BLENDFACTOR_DST_ALPHA, SDL_BLENDOPERATION_ADD,
                                               SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD);
}
static void pc_set_blend(SDL_Texture *t, int b)
{
    if (b < 0 || b >= RG_NBLEND) b = RG_ALPHA;
    if (SDL_SetTextureBlendMode(t, s_bm[b]) && b != RG_ADD)   // a renderer without custom modes (software): nearest plain mode
        SDL_SetTextureBlendMode(t, b == RG_ALPHA ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
}
void rg_end(void)
{
    if (!s_on) return;
    cat_finish();
    layer_finish();
    for (int p = 0; p < s_npages; p++) {   // upload what the CPU wrote into the pages this frame
        Page *pg = &s_page[p];
        if (pg->dirty1 > pg->dirty0) {
            SDL_Rect r = { 0, pg->dirty0, RG_PAGE_W, pg->dirty1 - pg->dirty0 };
            SDL_UpdateTexture(s_ptex[p], &r, s_page_px[p] + pg->dirty0 * RG_PAGE_W, RG_PAGE_W * 4);
        }
        pg->dirty0 = pg->dirty1 = 0;
    }
    {   // RS_VSTAT=1: every 300 frames, mean / peak vertices + batches on stderr (the Xbox budget is CFG_GPU_XBOX_MAX_VERTS)
        static int on = -1; static long sv, sb; static int mv, mb, n, md, pk[VC_N];
        if (on < 0) on = getenv("RS_VSTAT") != NULL;
        if (on) {
            { int t = 0; for (int i = 0; i < VC_N; i++) if (i != VC_UI) t += s_vc[i];   // the frame with the most world vertices asked for
              int tp = 0; for (int i = 0; i < VC_N; i++) if (i != VC_UI) tp += pk[i];
              if (t > tp) memcpy(pk, s_vc, sizeof pk); }
            sv += s_nv; sb += s_nc; if (s_nv > mv) mv = s_nv; if (s_nc > mb) mb = s_nc; if (s_drop > md) md = s_drop;
            if (++n == 300) { fprintf(stderr, "vstat verts mean %ld peak %d  batches mean %ld peak %d  dropped peak %d  ui peak %d | peak frame: ground %d pickups %d shadows %d enemies %d spheres %d sorted %d shots %d parts %d fx %d nums %d ui %d\n",
                        sv / n, mv, sb / n, mb, md, s_ui_peak, pk[VC_GROUND], pk[VC_PICKUPS], pk[VC_SHADOWS], pk[VC_ENEMIES], pk[VC_SPHERES], pk[VC_SORTED], pk[VC_SHOTS], pk[VC_PARTS], pk[VC_FX], pk[VC_NUMS], pk[VC_UI]);
                fprintf(stderr, "vstat stamps so far: numbers cached %u new %u failed %u  small cached %u new %u failed %u  panels cached %u new %u failed %u  pages %d emptied %u\n",
                        s_sstat[0][0], s_sstat[0][1], s_sstat[0][2], s_sstat[1][0], s_sstat[1][1], s_sstat[1][2], s_sstat[2][0], s_sstat[2][1], s_sstat[2][2], s_npages, s_presets);
                sv = sb = 0; mv = mb = n = md = 0; s_ui_peak = 0; memset(pk, 0, sizeof pk); }
        }
    }
    {   // RS_CMDLOG=<frame>: that frame's commands on stderr (batch audit)
        static int logf = -2; if (logf == -2) { const char *e = getenv("RS_CMDLOG"); logf = e ? atoi(e) : -1; }
        if (logf >= 0 && (int)s_frame == logf) for (int i = 0; i < s_nc; i++)
            fprintf(stderr, "cmd %3d tex %4d pal %4d blend %d prim %d count %d\n", i, s_cmd[i].tex, s_cmd[i].pal, s_cmd[i].blend, s_cmd[i].prim, s_cmd[i].count);
    }
    SDL_SetRenderTarget(s_ren, s_rt);
    for (int i = 0; i < s_nc; i++) {
        const RgCmd *c = &s_cmd[i];
        if (c->prim == RG_LAYER) {
            if (!c->count) continue;
            if (c->pad) {   // stage 4: an opaque clear in place of the layer
                u32 cc = s_v[c->first].c;
                SDL_SetRenderDrawBlendMode(s_ren, SDL_BLENDMODE_NONE);
                SDL_SetRenderDrawColor(s_ren, (Uint8)(cc >> 16), (Uint8)(cc >> 8), (Uint8)cc, 255);
                SDL_RenderClear(s_ren);
                continue;
            }
            const SDL_Rect fr = { 0, 0, FRAME_W, FRAME_H };
            SDL_UpdateTexture(s_layer, &fr, s_layer_px, s_layer_pitch);
            SDL_SetTextureBlendMode(s_layer, c->blend == RG_ADD ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_NONE);
            SDL_RenderCopy(s_ren, s_layer, &fr, &fr);
            continue;
        }
        SDL_Texture *t; float iw = 1.0f / RG_PAGE_W, ih = 1.0f / RG_PAGE_H;
        if (c->tex >= RG_TEX0) {
            if ((c->pal < 0 && !s_tex[c->tex].b4) || !s_tex[c->tex].live || !(t = pc_ptex(c->tex, c->pal))) continue;
            iw = 1.0f / (1 << s_tex[c->tex].lw); ih = 1.0f / (1 << s_tex[c->tex].lh);
        } else t = s_ptex[c->tex];
        if (c->blend >= RG_AMIN && !s_bm_ok) continue;   // no custom blend modes (software renderer): no sphere mask passes
        pc_set_blend(t, c->blend);
        const RgVert *v = s_v + c->first; SDL_Vertex *o = s_sv + c->first;
        for (int k = 0; k < c->count; k++) {
            o[k].position.x = v[k].x; o[k].position.y = v[k].y;
            o[k].tex_coord.x = v[k].u * iw; o[k].tex_coord.y = v[k].v * ih;
            u32 cc = v[k].c;
            o[k].color.r = (Uint8)(cc >> 16); o[k].color.g = (Uint8)(cc >> 8); o[k].color.b = (Uint8)cc; o[k].color.a = (Uint8)(cc >> 24);
        }
        if (c->prim == RG_QUADS) SDL_RenderGeometry(s_ren, t, o, c->count, s_idx, c->count / 4 * 6);
        else SDL_RenderGeometry(s_ren, t, o, c->count, NULL, 0);
    }
    SDL_SetRenderTarget(s_ren, NULL);
}
int rg_read_pixels(u32 *dst, int pitch_bytes)
{
    if (!s_on) return 0;
    SDL_SetRenderTarget(s_ren, s_rt);
    const SDL_Rect fr = { 0, 0, FRAME_W, FRAME_H };
    int r = SDL_RenderReadPixels(s_ren, &fr, SDL_PIXELFORMAT_RGB888, dst, pitch_bytes);
    SDL_SetRenderTarget(s_ren, NULL);
    return r == 0;
}
#endif
