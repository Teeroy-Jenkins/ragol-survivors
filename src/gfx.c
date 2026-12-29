// Software drawing into the 32-bit XRGB screen surface. Sprites: paletted RLE from
// assets/sprites.dat (tools/sprites.js); ground tile: assets/ground_forest.bmp (tools/ground.js).
#include "common.h"

// PSO's own text font (dvd/pso_font.bmf), proportional, converted by tools/font.js
#include "font_pixel.h"

static SDL_Surface *s_screen;
static u32 *s_pxv;
static int s_pitch;    // in pixels
static u32 *s_base;    // the surface's first pixel (s_px moves with the UI viewport)
// GPU stage 3: while the run's world is on the GPU (gfx_world_gpu) nothing should be drawn on the CPU; whatever still
// is (a fallback: atlas full, no light texture...) touches s_px, which clears the CPU layer on first use this frame and
// has it added over the world (rg_layer_dirty). Without CPU writes no layer is uploaded or drawn at all.
// Stage 4: the same for every GPU frame. Outside the world gfx_clear only records the colour (the frame starts with a
// GPU clear, rg_layer_clear) and the CPU layer is used only if something writes s_px; that write fills the surface with
// the recorded colour first and puts the layer back under the batch (rg_layer_first). PC: RS_CPUTRACE=1 prints the
// function that made a GPU frame fall back to the CPU.
static int s_world, s_cpu_dirty;
static void cpu_layer_touch(const char *fn);
#define s_px (*(s_gpu_frame && !s_cpu_dirty ? (cpu_layer_touch(__func__), &s_pxv) : &s_pxv))
static int s_vw = WIDE_W, s_ui, s_hot_ox;   // drawable width, viewport (gfx_ui), its x offset on the frame
#ifdef NXDK
#define s_vh SCREEN_H
#define s_hot_oy 0
#else
static int s_vh = UI_H, s_hot_oy;           // the viewport's height and y offset. From here on SCREEN_H = that height
#undef SCREEN_H                             // (whole frame: FRAME_H; what draws the world or the backdrop runs with gfx_ui(0),
#define SCREEN_H s_vh                       // where the two are the same)
#endif

// GPU path (GPU_DRAFT.md stage 1, src/rgpu.c): while on, the primitives below that have a GPU branch add to the
// frame's GPU batch instead of writing pixels; the rest still draw on the CPU into the frame surface, which the GPU
// shows first, under the batch. s_gpu_hold > 0 keeps everything on the CPU (the run's world, stage 1: its sprites,
// effects and shadows interleave, so they must not be split between the two layers).
#include "rgpu.h"
static int s_gpu_frame, s_gpu_hold;
static inline u32 col_scale(u32 c, int k);
static int s_lt_alpha;
#define GPU_ON (s_gpu_frame && !s_gpu_hold)
#define OX s_hot_ox
static inline u32 ga(int a) { return (u32)(a >= 256 ? 255 : a <= 0 ? 0 : a) << 24; }   // alpha 0..256 -> ARGB alpha bits
static void gpu_clip_view(void) { if (GPU_ON) { rg_origin_y(s_hot_oy); rg_clip(OX, 0, OX + s_vw, SCREEN_H); } }
static void atl_frame(void);
static int s_sph_gpu, s_sph_clr, s_sbx0, s_sby0, s_sbx1, s_sby1; static u32 s_sph_col;   // GPU sphere mask (stage 3, below)
static void sph_flush(void);
static int lt_bake(void);
static void cpu_layer_touch(const char *fn)
{
    s_cpu_dirty = 1;
#ifndef NXDK
    { static int tr = -1; if (tr < 0) tr = getenv("RS_CPUTRACE") != NULL;
      static const char *last; if (tr && fn != last) { fprintf(stderr, "cpu layer: %s%s\n", fn, s_world ? " (world)" : ""); last = fn; } }
#else
    (void)fn;
#endif
    if (s_world) {   // added over the GPU world: starts black
        rg_layer_dirty();
        for (int y = 0; y < FRAME_H; y++) memset(s_base + y * s_pitch, 0, SCREEN_W * 4);
        return;
    }
    u32 c; int pend = rg_layer_cleared(&c);
    rg_layer_first();   // (waits for the GPU first if the frame in flight still reads the layer)
    if (pend) for (int y = 0; y < FRAME_H; y++) { u32 *r = s_base + y * s_pitch; for (int x = 0; x < SCREEN_W; x++) r[x] = c; }
}
void gfx_gpu_frame(int on)
{
    s_gpu_frame = on && rg_active(); s_gpu_hold = 0; s_world = 0; s_cpu_dirty = 0; s_sph_gpu = 0; s_sph_clr = 0;
    gpu_clip_view(); if (s_gpu_frame) atl_frame();
}
void gfx_gpu_hold(int on) { s_gpu_hold += on ? 1 : -1; if (s_gpu_hold < 0) s_gpu_hold = 0; gpu_clip_view(); }
int gfx_gpu_on(void) { return GPU_ON; }
// stage 2/3: the run's world on the GPU. on = it starts: no CPU layer unless something falls back to the CPU (s_px, top);
// off = it ends: the spheres are laid in (sph_flush) and the CPU layer, if any, is added here over the world
void gfx_world_gpu(int on)
{
    if (!GPU_ON) return;
    if (on) { s_world = 1; s_cpu_dirty = 0; rg_layer_defer(); rg_world(1); }
    else { sph_flush(); rg_world(0); rg_layer_add(); }   // (the spheres are world; the layer + HUD use the reserve)   // (s_world stays on to the frame's end: later CPU writes still clear first)
}

#define MAX_SPRITES 60000             // sanity cap (appearance layers 2026-12-10d took the atlas to ~25500; an equip pack adds ~17000)
#define SPR_HASH 131072               // open-addressed name -> id table, power of 2, > 2x the sprite count (core + equip pack)
#define HIT_TINT 110   // how white a foe turns when hit, of 256 (0.9.9.5: was 190: a crowd hit at once was one white blob)
static int s_spr_hash[SPR_HASH];
// Sprites come from assets/sprites.dat (tools/sprites.js): 8-bit paletted RLE spans, one
// palette per group (a class or an enemy type). Each palette is expanded three times at load
// (normal, flash = toward white, frozen = toward ice blue), so tints and mirroring cost nothing.
typedef struct { char name[32]; u16 w, h; i16 ax, ay; u16 group, pad; u32 off; } SpriteRec;
static const SpriteRec *s_spr;
static const u8 *s_spr_data;
// Equip pack (assets/eq_<L>.dat, tools/sprites.js --packs, 2026-12-10): the class's held-weapon poses. Its records,
// palettes and variants stay in memory while it is open (ids s_ncore..); sprite pixels are read from the file in blocks
// (gfx_pack_need), a sprite whose block is not resident draws nothing. Pack records have pad = 1.
static int s_ncore, s_ngcore;   // core sprites.dat counts (ids / groups below these are the core's)
static FILE *s_pk_f;
static SpriteRec *s_pk_rec; static const u8 **s_pk_ptr; static u8 *s_pk_var;
static int s_pk_n; static long s_pk_data; static u32 s_pk_ds;
// Every class's pack gets the same ids and groups (s_ncore.. / s_ngcore..). What the GPU keeps by id or group (atlas entries,
// palettes, stamps) counts for one pack only: s_pk_serial steps when another file is opened (1.0.3: a class played after another
// one wore that one's body, weapon and colours).
static u32 s_pk_serial; static char s_pk_file[24];
#define ID_SERIAL(id) ((id) < s_ncore ? 0 : s_pk_serial)
#define GRP_SERIAL(g) ((g) < s_ngcore ? 0 : s_pk_serial)
#define PK_BLOCKS 8
static struct { char pre[28]; int i0, i1; u8 *buf; } s_pk_blk[PK_BLOCKS];
#define SREC(id) ((id) < s_ncore ? &s_spr[id] : &s_pk_rec[(id) - s_ncore])
// Sprite packs (tools/spritesplit.js, the Xbox ISO's sprites.dat is split; the PC keeps the whole file): every record
// stays in the core, a packed record has pad = 2 + pack and its pixels in assets/spk_<name>.dat. A pack is read whole
// the first time one of its sprites is drawn; gfx_packs_run / gfx_packs_menu free the ones a run / the menus don't use.
// Ultimate (ULTIMATE_PLAN.md, 2026-12-20): packs 17-20 = a stage's en_u_ sprites (PSO's Ultimate models, aliases of the
// normal sprite where PSO has none), loaded INSTEAD of the normal stage pack; 21 = Dark Falz form 3 (phase 5).
#define NUM_SPK 22
#define SPK_ULT0 17
#define SPK_FALZ3 21
static const char *const s_spk_name[NUM_SPK] = { "menu", "forest", "cave", "mine", "ruins",
    "cls_A", "cls_B", "cls_C", "cls_D", "cls_E", "cls_F", "cls_G", "cls_H", "cls_I", "cls_J", "cls_K", "cls_L",
    "uforest", "ucave", "umine", "uruins", "falz3" };
static int s_gfx_ult;   // this run is on Ultimate: en_ lookups try en_u_ first, the Ultimate packs + room / map files
static u8 *s_spk[NUM_SPK]; static u32 s_spk_size[NUM_SPK]; static u8 s_spk_bad[NUM_SPK]; static Uint32 s_spk_retry[NUM_SPK];   // retry: out of memory, try again after this tick
static const u8 *spk_load(int k);
static inline const u8 *SDATA(const SpriteRec *d)
{
    if (!d->pad) return s_spr_data + d->off;
    if (d->pad == 1) return s_pk_ptr[d - s_pk_rec];
    int k = d->pad - 2; if (k >= NUM_SPK) return NULL;
    const u8 *b = s_spk[k] ? s_spk[k] : spk_load(k);
    return b && d->off < s_spk_size[k] ? b + d->off : NULL;
}
static u32 (*s_pal)[3][256];
static int s_nspr; static int s_ngroups __attribute__((unused));   // s_ngroups: palettes (logged on PC)
static u8 *s_addstart;          // per palette: first index of additive (photon light) colors, 0 = none
static u8 *s_transstart;        // per palette: first index of see-through colors (blended 50%, up to s_addstart), 0 = none
static u8 *s_spr_file;
// Color variants (cosmetics, tools/sprites.js "VAR1" block): extra palettes for a group's sprites (class body
// colors / costumes, MAG colors) and a hair ramp (hs.. hs+hn-1) tinted at draw time. gfx_skin() picks the
// variant + hair color for the following sprite draws; expanded palettes are cached.
typedef struct { u8 nv, hs, hn, def[3]; const u8 *pal, *labels; } VarRec;
static VarRec *s_var;
static int s_skin_v = -1; static u32 s_skin_hair;
#define SKIN_CACHE 64   // a character uses up to 3 groups (body, face, hair) and the class grid shows 12
static struct { int g, v; u32 hair, use; u32 pal[3][256]; } *s_skin_cache;
static u32 s_skin_tick;
static SDL_Surface *s_ground;

static inline u32 blend(u32 d, u32 c, int a);
static SDL_Surface *s_arena_floor, *s_arena_rock;   // boss arena (tools/arena.js)
static void load_icons(void);

static void load_pbglyph(void);   // Photon Blast floor glyph masks (below)
void gfx_init(SDL_Surface *screen)
{
    s_screen = screen;
    s_base = s_pxv = (u32 *)screen->pixels;
    s_pitch = screen->pitch / 4;
}

static u32 tint(int r, int g, int b, u32 to, int amount)
{
    int tr = (to >> 16) & 255, tg = (to >> 8) & 255, tb = to & 255;
    return RGB(r + (tr - r) * amount / 256, g + (tg - g) * amount / 256, b + (tb - b) * amount / 256);
}

static u32 spr_hash(const char *s)
{
    u32 h = 2166136261u;
    while (*s) h = (h ^ (u8)*s++) * 16777619u;
    return h & (SPR_HASH - 1);
}

// Xbox: timings for the xemu debug record (xgpu.c g_rg_debug [16..23]: warm ms, sprites, pack read ms, loading
// frames, room build ms, room flags, atlas pages, pages released)
#ifdef NXDK
extern volatile u32 g_rg_debug[40];
#define RGDBG(i, v) (g_rg_debug[i] = (u32)(v))
#define RGDBG_ADD(i, v) (g_rg_debug[i] += (u32)(v))
#else
#define RGDBG(i, v) ((void)(v))
#define RGDBG_ADD(i, v) ((void)(v))
#endif
static const u8 *spk_load(int k)
{
    Uint32 t_spk = SDL_GetTicks();
    if (s_spk_bad[k] || s_ncore <= 0 || (s_spk_retry[k] && (Sint32)(t_spk - s_spk_retry[k]) < 0)) return NULL;
    char nm[24]; snprintf(nm, sizeof nm, "spk_%s.dat", s_spk_name[k]);
    FILE *f = fopen(asset_path(nm), "rb");
    u8 h[16]; u32 idx = 0, ns = 0, ds = 0;
    if (f && fread(h, 1, 16, f) == 16 && !memcmp(h, "RSK1", 4)) { memcpy(&idx, h + 4, 4); memcpy(&ns, h + 8, 4); memcpy(&ds, h + 12, 4); }
    int good = f && idx == (u32)k && ns == (u32)s_ncore && ds;
    u8 *b = good ? malloc(ds) : NULL;
    if (b && fread(b, 1, ds, f) != ds) { free(b); b = NULL; good = 0; }
    if (f) fclose(f);
    if (!b) {   // missing / stale / unreadable: its sprites draw nothing (no retry every frame). Out of memory only: tried again
        if (!good) s_spk_bad[k] = 1; else s_spk_retry[k] = t_spk + 1000;   // a second later (review 2026-12-20: mid-fight pack swaps must not blank a pack until a reboot)
        return NULL;
    }
    s_spk[k] = b; s_spk_size[k] = ds; s_spk_retry[k] = 0;
    RGDBG_ADD(18, SDL_GetTicks() - t_spk);
#ifndef NXDK
    fprintf(stderr, "sprite pack %s: %.2f MB\n", nm, ds / 1048576.0);
#endif
    return b;
}
static void spk_free(int k) { free(s_spk[k]); s_spk[k] = NULL; s_spk_size[k] = 0; }
// a run starts: only that stage's enemies and that class's character sprites stay (and are read now, not mid-run)
static void rooms_ult_check(void);
static int s_run_area = -1;
void gfx_packs_run(int area, char model, int ult)
{
    s_gfx_ult = ult; s_run_area = area; rooms_ult_check();
    int stage = (ult ? SPK_ULT0 : 1) + area, cls = model >= 'A' && model <= 'L' ? 5 + model - 'A' : -1;
    for (int k = 0; k < NUM_SPK; k++) if (k != stage && k != cls) spk_free(k);
    if (area >= 0 && area < NUM_AREAS && !s_spk[stage]) spk_load(stage);
    if (cls >= 0 && !s_spk[cls]) spk_load(cls);
}
// back to the menus: the run's packs go (the menu art is read when first drawn)
void gfx_set_ult(int ult) { s_gfx_ult = ult; }   // before map_load at run start (the packs follow in gfx_packs_run)
void gfx_falz_glyph_free(void);
void gfx_packs_menu(void) { for (int k = 1; k < NUM_SPK; k++) spk_free(k); s_gfx_ult = 0; gfx_falz_glyph_free(); }
// Ultimate Dark Falz phase 5 (on = 1): the stage pack (Ruins enemies, forms 1-2) goes, form 3's pack comes (memory: one or
// the other). on = 0 (back out to the Ruins after the fight): form 3 goes, the run's stage pack comes back.
void gfx_packs_falz3(int on)
{
    if (on) {
        for (int k = 1; k <= 4; k++) spk_free(k);
        for (int k = SPK_ULT0; k < SPK_ULT0 + 4; k++) spk_free(k);
        if (!s_spk[SPK_FALZ3]) spk_load(SPK_FALZ3);
        return;
    }
    if (!s_spk[SPK_FALZ3]) return;
    spk_free(SPK_FALZ3);
    int stage = (s_gfx_ult ? SPK_ULT0 : 1) + s_run_area;
    if (s_run_area >= 0 && s_run_area < NUM_AREAS && !s_spk[stage]) spk_load(stage);
}

// Ruins looks (REFINE_0983_DRAFT.md section 8), chosen by CFG_RUINS_LOOK in config.h: 0 = as in 0.9.8.2, 1 = the Ruins' enemies
// brighter, 2 = a calmer Ruins ground (the user's pick).
#ifndef CFG_RUINS_LOOK
#define CFG_RUINS_LOOK 0
#endif
#define RUINS_FOE_MUL 1.25f          // look 1: the enemies' colours
#define RUINS_FLOOR_CONTRAST 0.8f    // look 2: the floor map's colours around their own average brightness,
#define RUINS_FLOOR_BRIGHT 0.9f      // then darker by this
static int ruins_look(void)
{
#ifndef NXDK
    const char *e = getenv("RS_RUINSLOOK"); if (e) return atoi(e);
#endif
    return CFG_RUINS_LOOK;
}
// look 1, at load: the palettes of the Ruins stage's enemies (both difficulties' models; not Dark Falz or his Darvants).
// The sprites' dark outline has its own palette entry and keeps it (no grey rim).
static void ruins_foes(const u8 *pal, u32 ng, u32 ns)
{
    static const char *const foe[] = { "dimenian", "sodimenian", "ladimenian", "claw", "bulclaw", "balclaw", "delsaber",
        "chaossorcerer", "darkbelra", "chaosbringer", "darkgunner" };
    u8 *done = calloc(ng, 1);
    if (!done) return;
    for (u32 s = 0; s < ns; s++) {
        const char *n = s_spr[s].name; u32 g = s_spr[s].group;
        if (g >= ng || done[g] || strncmp(n, "en_", 3)) continue;
        n += strncmp(n, "en_u_", 5) ? 3 : 5;
        for (unsigned k = 0; k < sizeof foe / sizeof *foe && !done[g]; k++)
            done[g] = !strncmp(n, foe[k], strlen(foe[k])) && n[strlen(foe[k])] == '_';
        if (!done[g]) continue;
        for (int i = 1; i < 256; i++) {
            const u8 *c = pal + g * 768 + i * 3;
            if (c[0] == 16 && c[1] == 20 && c[2] == 24) continue;   // the outline (tools/sprites.js)
            int r = (int)MINF(c[0] * RUINS_FOE_MUL + 0.5f, 255), gg = (int)MINF(c[1] * RUINS_FOE_MUL + 0.5f, 255), b = (int)MINF(c[2] * RUINS_FOE_MUL + 0.5f, 255);
            s_pal[g][0][i] = RGB(r, gg, b);
            s_pal[g][1][i] = tint(r, gg, b, RGB(255, 255, 255), HIT_TINT);
            s_pal[g][2][i] = tint(r, gg, b, RGB(120, 200, 255), 150);
        }
    }
    free(done);
}

static void space_bake(void);
static int s_map_T;
void gfx_load_sprites(void)
{
    // the menu backdrop first, before the big assets fill the Xbox's 64 MB (baked last, it fell back to a flat colour on xemu)
    space_bake();
    s_nspr = 0;
    FILE *f = fopen(asset_path("sprites.dat"), "rb");
    if (f) {
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        s_spr_file = (u8 *)malloc(n);
        if (s_spr_file && fread(s_spr_file, 1, n, f) == (size_t)n && n > 16 && !memcmp(s_spr_file, "RSP2", 4)) {
            u32 ng = *(u32 *)(s_spr_file + 4), ns = *(u32 *)(s_spr_file + 8), ds = *(u32 *)(s_spr_file + 12);
            u32 need = 16 + ng * 768 + ns * sizeof(SpriteRec) + ds;
            if (need <= (u32)n && ns <= MAX_SPRITES) {
                const u8 *pal = s_spr_file + 16;
                s_spr = (const SpriteRec *)(pal + ng * 768);
                s_spr_data = (const u8 *)(s_spr + ns);
                s_pal = malloc(ng * sizeof *s_pal);
                s_addstart = malloc(ng); s_transstart = malloc(ng);
                if (s_pal && s_addstart && s_transstart) {
                    for (u32 g = 0; g < ng; g++) { s_addstart[g] = pal[g * 768]; s_transstart[g] = pal[g * 768 + 2]; }   // red / blue byte of entry 0
                    for (u32 g = 0; g < ng; g++) for (int i = 0; i < 256; i++) {
                        const u8 *c = pal + g * 768 + i * 3;
                        s_pal[g][0][i] = RGB(c[0], c[1], c[2]);
                        s_pal[g][1][i] = tint(c[0], c[1], c[2], RGB(255, 255, 255), HIT_TINT);
                        s_pal[g][2][i] = tint(c[0], c[1], c[2], RGB(120, 200, 255), 150);
                    }
                    s_ngroups = s_ngcore = ng; s_nspr = s_ncore = ns;
                    if (ruins_look() == 1) ruins_foes(pal, ng, ns);
                    // variant block after the sprite data
                    s_var = calloc(ng, sizeof *s_var);
                    if (s_var && need + 8 <= (u32)n && !memcmp(s_spr_file + need, "VAR1", 4)) {
                        u32 cnt = *(u32 *)(s_spr_file + need + 4), o = need + 8;
                        for (u32 k = 0; k < cnt && o + 8 <= (u32)n; k++) {
                            const u8 *h = s_spr_file + o; u32 g = h[0] | (h[1] << 8), nv = h[2];
                            if (o + 8 + nv * 792 > (u32)n || g >= ng) break;
                            s_var[g].nv = (u8)nv; s_var[g].hs = h[3]; s_var[g].hn = h[4]; memcpy(s_var[g].def, h + 5, 3);
                            s_var[g].pal = h + 8; s_var[g].labels = h + 8 + nv * 768;
                            o += 8 + nv * 792;
                        }
                    }
                    s_skin_cache = calloc(SKIN_CACHE, sizeof *s_skin_cache);
                    if (s_skin_cache) for (int i = 0; i < SKIN_CACHE; i++) s_skin_cache[i].g = -1;
                    memset(s_spr_hash, 0xFF, sizeof s_spr_hash);
                    for (u32 i = 0; i < ns && ns < SPR_HASH / 2; i++) {
                        u32 h = spr_hash(s_spr[i].name);
                        while (s_spr_hash[h] >= 0) h = (h + 1) & (SPR_HASH - 1);
                        s_spr_hash[h] = (int)i;
                    }
                }
            }
        }
        fclose(f);
    }
#ifndef NXDK
    fprintf(stderr, "sprites: %d (%d palettes)\n", s_nspr, s_ngroups);
#endif
    load_icons();
    load_pbglyph();
    map_load(AREA_FOREST);
    // the old forest tile (4 MB once converted) is only the fallback for a missing map: not loaded when the map is there
    SDL_Surface *g = s_map_T ? NULL : SDL_LoadBMP(asset_path("ground_forest.bmp"));
    if (g) { s_ground = SDL_ConvertSurfaceFormat(g, SDL_PIXELFORMAT_RGB888, 0); SDL_FreeSurface(g); }
    if (s_ground) {
        // calm the floor so the sprites read: 30% toward grey, 25% darker (like VS's dim stages)
        SDL_LockSurface(s_ground);
        for (int y = 0; y < s_ground->h; y++) {
            u32 *row = (u32 *)((u8 *)s_ground->pixels + y * s_ground->pitch);
            for (int x = 0; x < s_ground->w; x++) {
                int r = (row[x] >> 16) & 255, gg = (row[x] >> 8) & 255, b = row[x] & 255;
                int l = (r * 3 + gg * 6 + b) / 10;
                r = (r * 7 + l * 3) / 10 * 3 / 4; gg = (gg * 7 + l * 3) / 10 * 3 / 4; b = (b * 7 + l * 3) / 10 * 3 / 4;
                row[x] = RGB(r, gg, b);
            }
        }
        SDL_UnlockSurface(s_ground);
    }
    SDL_Surface *a = SDL_LoadBMP(asset_path("arena_floor.bmp"));
    if (a) { s_arena_floor = SDL_ConvertSurfaceFormat(a, SDL_PIXELFORMAT_RGB888, 0); SDL_FreeSurface(a); }
    a = SDL_LoadBMP(asset_path("arena_rock.bmp"));
    if (a) { s_arena_rock = SDL_ConvertSurfaceFormat(a, SDL_PIXELFORMAT_RGB888, 0); SDL_FreeSurface(a); }
}

static int sprite_id_raw(const char *name);
int gfx_sprite_id(const char *name)
{
    if (s_gfx_ult && name[0] == 'e' && name[1] == 'n' && name[2] == '_' && strncmp(name, "en_u_", 5)) {   // Ultimate: en_u_<rest> first
        char u[40]; snprintf(u, sizeof u, "en_u_%s", name + 3); int id = sprite_id_raw(u); if (id >= 0) return id;
    }
    return sprite_id_raw(name);
}
static int sprite_id_raw(const char *name)
{
    if (s_nspr > 0 && s_nspr < SPR_HASH / 2) {
        for (u32 h = spr_hash(name); s_spr_hash[h] >= 0; h = (h + 1) & (SPR_HASH - 1))
            if (!strcmp(SREC(s_spr_hash[h])->name, name)) return s_spr_hash[h];
        return -1;
    }
    for (int i = 0; i < s_nspr; i++)
        if (!strcmp(SREC(i)->name, name)) return i;
    return -1;
}

// ---- equip packs
static void hash_add(int id) { u32 h = spr_hash(SREC(id)->name); while (s_spr_hash[h] >= 0) h = (h + 1) & (SPR_HASH - 1); s_spr_hash[h] = id; }
static void pack_free_blocks(int keep_mask)
{
    for (int b = 0; b < PK_BLOCKS; b++) if (s_pk_blk[b].buf && !(keep_mask >> b & 1)) {
        for (int i = s_pk_blk[b].i0; i < s_pk_blk[b].i1; i++) s_pk_ptr[i] = NULL;
        free(s_pk_blk[b].buf); s_pk_blk[b].buf = NULL; s_pk_blk[b].pre[0] = 0;
    }
}
void gfx_pack_close(void)
{
    if (!s_pk_f && !s_pk_rec) return;
    pack_free_blocks(0);
    if (s_pk_f) fclose(s_pk_f);
    s_pk_f = NULL; free(s_pk_rec); s_pk_rec = NULL; free((void *)s_pk_ptr); s_pk_ptr = NULL; free(s_pk_var); s_pk_var = NULL; s_pk_n = 0;
    s_nspr = s_ncore; s_ngroups = s_ngcore;
    if (s_skin_cache) for (int i = 0; i < SKIN_CACHE; i++) s_skin_cache[i].g = -1;
    memset(s_spr_hash, 0xFF, sizeof s_spr_hash);
    for (int i = 0; i < s_ncore; i++) hash_add(i);
}
static void atl_forget_pack(void);
// opens assets/<file> (an equip pack); 0 = missing / bad (the game then shows the starting weapon)
int gfx_pack_open(const char *file)
{
    gfx_pack_close();
    if (s_ncore <= 0) return 0;
    if (strcmp(s_pk_file, file)) { s_pk_serial++; snprintf(s_pk_file, sizeof s_pk_file, "%s", file); atl_forget_pack(); }   // the same class again: its sprites are still right
    FILE *f = fopen(asset_path(file), "rb");
    if (!f) return 0;
    u8 hdr[16]; u32 ng, ns, ds;
    if (fread(hdr, 1, 16, f) != 16 || memcmp(hdr, "RSP2", 4)) { fclose(f); return 0; }
    memcpy(&ng, hdr + 4, 4); memcpy(&ns, hdr + 8, 4); memcpy(&ds, hdr + 12, 4);
    if (!ns || s_ncore + (int)ns > MAX_SPRITES || s_ncore + (int)ns >= SPR_HASH / 2 || ng > 4096) { fclose(f); return 0; }
    u8 *pal = malloc(ng * 768); SpriteRec *rec = malloc(ns * sizeof *rec); const u8 **ptr = calloc(ns, sizeof *ptr);
    void *np = realloc(s_pal, (s_ngcore + ng) * sizeof *s_pal); if (np) s_pal = np;
    u8 *na = realloc(s_addstart, s_ngcore + ng); if (na) s_addstart = na;
    u8 *nt = realloc(s_transstart, s_ngcore + ng); if (nt) s_transstart = nt;
    VarRec *nv = s_var ? realloc(s_var, (s_ngcore + ng) * sizeof *s_var) : NULL; if (nv) s_var = nv;
    if (!pal || !rec || !ptr || !np || !na || !nt || (s_var && !nv) || fread(pal, 1, ng * 768, f) != ng * 768 || fread(rec, sizeof *rec, ns, f) != ns) {
        free(pal); free(rec); free((void *)ptr); fclose(f); return 0;
    }
    for (u32 g = 0; g < ng; g++) {
        u32 G = s_ngcore + g; s_addstart[G] = pal[g * 768]; s_transstart[G] = pal[g * 768 + 2];
        for (int i = 0; i < 256; i++) { const u8 *c = pal + g * 768 + i * 3;
            s_pal[G][0][i] = RGB(c[0], c[1], c[2]); s_pal[G][1][i] = tint(c[0], c[1], c[2], RGB(255, 255, 255), HIT_TINT); s_pal[G][2][i] = tint(c[0], c[1], c[2], RGB(120, 200, 255), 150); }
        if (s_var) memset(&s_var[G], 0, sizeof s_var[G]);
    }
    free(pal);
    for (u32 i = 0; i < ns; i++) { rec[i].group = (u16)(rec[i].group + s_ngcore); rec[i].pad = 1; }
    s_pk_data = 16 + (long)ng * 768 + (long)ns * sizeof *rec; s_pk_ds = ds;
    // variant block after the data (palettes kept in memory: s_var points into it)
    if (s_var && fseek(f, s_pk_data + ds, SEEK_SET) == 0) {
        long here = ftell(f); fseek(f, 0, SEEK_END); long n = ftell(f) - here; fseek(f, here, SEEK_SET);
        if (n > 8 && (s_pk_var = malloc(n)) && fread(s_pk_var, 1, n, f) == (size_t)n && !memcmp(s_pk_var, "VAR1", 4)) {
            u32 cnt; memcpy(&cnt, s_pk_var + 4, 4); long o = 8;
            for (u32 k = 0; k < cnt && o + 8 <= n; k++) {
                const u8 *h = s_pk_var + o; u32 g = h[0] | (h[1] << 8), vn = h[2];
                if (o + 8 + vn * 792 > n || g >= ng) break;
                VarRec *v = &s_var[s_ngcore + g]; v->nv = (u8)vn; v->hs = h[3]; v->hn = h[4]; memcpy(v->def, h + 5, 3);
                v->pal = h + 8; v->labels = h + 8 + vn * 768; o += 8 + vn * 792;
            }
        }
    }
    s_pk_f = f; s_pk_rec = rec; s_pk_ptr = ptr; s_pk_n = (int)ns;
    s_nspr = s_ncore + s_pk_n; s_ngroups = s_ngcore + (int)ng;
    if (s_skin_cache) for (int i = 0; i < SKIN_CACHE; i++) s_skin_cache[i].g = -1;
    for (int i = 0; i < s_pk_n; i++) hash_add(s_ncore + i);
#ifndef NXDK
    fprintf(stderr, "equip pack %s: %d sprites, %u palettes\n", file, s_pk_n, ng);
#endif
    return 1;
}
// keeps exactly these blocks resident (a block = the pack's sprites whose names start with the prefix, written
// together by the tool, so one read). Blocks already loaded are kept; the rest are freed. Returns blocks missing.
int gfx_pack_need(const char *const *pre, int n)
{
    if (!s_pk_f) return n;
    int keep = 0, missing = 0;
    for (int k = 0; k < n; k++) for (int b = 0; b < PK_BLOCKS; b++) if (s_pk_blk[b].buf && !strcmp(s_pk_blk[b].pre, pre[k])) keep |= 1 << b;
    pack_free_blocks(keep);
    for (int k = 0; k < n; k++) {
        int have = 0; for (int b = 0; b < PK_BLOCKS; b++) if (s_pk_blk[b].buf && !strcmp(s_pk_blk[b].pre, pre[k])) have = 1;
        if (have) continue;
        int b = 0; while (b < PK_BLOCKS && s_pk_blk[b].buf) b++;
        size_t pl = strlen(pre[k]); int i0 = -1, i1 = -1;
        for (int i = 0; i < s_pk_n; i++) { int m = !strncmp(s_pk_rec[i].name, pre[k], pl); if (m && i0 < 0) i0 = i; if (!m && i0 >= 0) { i1 = i; break; } }
        if (i0 >= 0 && i1 < 0) i1 = s_pk_n;
        if (b >= PK_BLOCKS || i0 < 0 || pl >= sizeof s_pk_blk[b].pre) { missing++; continue; }
        u32 o0 = s_pk_rec[i0].off, o1 = i1 < s_pk_n ? s_pk_rec[i1].off : s_pk_ds;
        u8 *buf = o1 > o0 ? malloc(o1 - o0) : NULL;
        if (!buf || fseek(s_pk_f, s_pk_data + o0, SEEK_SET) || fread(buf, 1, o1 - o0, s_pk_f) != o1 - o0) { free(buf); missing++; continue; }
        s_pk_blk[b].buf = buf; s_pk_blk[b].i0 = i0; s_pk_blk[b].i1 = i1; memcpy(s_pk_blk[b].pre, pre[k], pl + 1);
        for (int i = i0; i < i1; i++) s_pk_ptr[i] = buf + (s_pk_rec[i].off - o0);
    }
    return missing;
}

int gfx_sprite_size(int id, int *w, int *h)
{
    if (id < 0 || id >= s_nspr) return 0;
    *w = SREC(id)->w; *h = SREC(id)->h;
    return 1;
}

// 1 = pixel (x, y) of the sprite (its own unflipped coordinates) is drawn solid: not empty, not a light or see-through part
int gfx_sprite_solid(int id, int x, int y)
{
    if (id < 0 || id >= s_nspr) return 0;
    const SpriteRec *d = SREC(id);
    if (x < 0 || y < 0 || x >= d->w || y >= d->h) return 0;
    const u8 *base = SDATA(d); if (!base) return 0;
    const u8 *p = base + ((const u32 *)base)[y];
    int ns = p[0] | (p[1] << 8), as = s_addstart[d->group], ts = s_transstart[d->group]; p += 2;
    for (int s = 0; s < ns; s++) {
        int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8);
        if (x < sx) return 0;
        if (x < sx + len) { int ix = p[4 + x - sx]; return ix && !(as && ix >= as) && !(ts && ix >= ts); }
        p += 4 + len;
    }
    return 0;
}

int gfx_sprite_anchor(int id, int *ax, int *ay)
{
    if (id < 0 || id >= s_nspr) return 0;
    *ax = SREC(id)->ax; *ay = SREC(id)->ay;
    return 1;
}

// anchor y a sprite needs so its box is vertically centred on cy (menu previews: MAGs / characters of any height)
int gfx_sprite_center_y(int id, int cy, int scale)
{
    if (id < 0 || id >= s_nspr) return cy;
    return cy + (SREC(id)->ay - SREC(id)->h / 2) * scale;
}

// sprite clip rectangle (class-select cells clip long weapons)
static int s_cx0, s_cy0, s_cx1 = WIDE_W, s_cy1 = UI_H;
void gfx_clip(int x, int y, int w, int h)
{
    s_cx0 = MAXF(0, x); s_cy0 = MAXF(0, y); s_cx1 = MINF(s_vw, x + w); s_cy1 = MINF(SCREEN_H, y + h);
}
void gfx_clip_reset(void) { s_cx0 = 0; s_cy0 = 0; s_cx1 = s_vw; s_cy1 = SCREEN_H; }

// 4:3 menus on a wide frame: mode 1 puts (0, 0)..(UI_W-1, UI_H-1) into the centred UI column, mode 2 (0, 0)..(WIDE_W-1,
// UI_H-1) into the centred 16:9 band (drawing, clipping and ui_hot rectangles all shift); 0 = the whole frame
void gfx_ui(int mode)
{
    s_ui = mode;
    s_vw = mode == 1 ? UI_W : mode == 2 ? WIDE_W : SCREEN_W;
    s_hot_ox = mode == 1 ? UI_X0 : mode == 2 ? WIDE_X0 : 0;
    s_pxv = s_base + s_hot_ox;
#ifndef NXDK
    s_vh = mode ? UI_H : FRAME_H;
    s_hot_oy = mode ? UI_Y0 : 0;
    s_pxv += s_hot_oy * s_pitch;
#endif
    gfx_clip_reset();
    gpu_clip_view();
}
void gfx_ui_origin(int *x, int *y) { *x = s_hot_ox; *y = s_hot_oy; }
int gfx_ui_on(void) { return s_ui; }
// a translucent fill over the whole frame, whichever viewport is on (menu dimming)
void gfx_dim(u32 c, int alpha)
{
    int was = s_ui;
    gfx_ui(0);
    gfx_rect_blend(0, 0, SCREEN_W, SCREEN_H, c, alpha);
    gfx_ui(was);
}

// saturating per-channel add (low bit of each channel dropped)
static inline u32 add_sat(u32 d, u32 c)
{
    u32 t = (d & 0xFEFEFE) + (c & 0xFEFEFE), carry = t & 0x1010100;
    return (t | (carry - (carry >> 8))) & 0xFFFFFF;
}

// 50% blend (low bit of each channel dropped)
static inline u32 half_blend(u32 d, u32 c) { return ((d & 0xFEFEFE) >> 1) + ((c & 0xFEFEFE) >> 1); }
// one palette pixel onto the screen: see-through indices [ts, as) blend 50%, light indices >= as add
static inline u32 spr_px(u32 d, const u32 *pal, int i, int as, int ts)
{
    if (as && i >= as) return add_sat(d, pal[i]);
    if (ts && i >= ts) return half_blend(d, pal[i]);
    return pal[i];
}
// same as below for palettes with photon light or see-through colors
static void gfx_sprite_add_ex(const SpriteRec *d, const u32 *pal, int as, int ts, int x, int y, int flip)
{
    const u8 *base = SDATA(d); if (!base) return;
    const u32 *rows = (const u32 *)base;
    int x0 = flip ? x + d->ax : x - d->ax, y0 = y - d->ay;
    int ys = y0 < s_cy0 ? s_cy0 - y0 : 0, ye = d->h;
    if (y0 + ye > s_cy1) ye = s_cy1 - y0;
    for (int r = ys; r < ye; r++) {
        const u8 *p = base + rows[r];
        int nspans = p[0] | (p[1] << 8); p += 2;
        u32 *dst = s_px + (y0 + r) * s_pitch;
        for (int s = 0; s < nspans; s++) {
            int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8);
            const u8 *ix = p + 4; p += 4 + len;
            int dx = flip ? x0 - sx : x0 + sx, a = 0, b = len, step = flip ? -1 : 1;
            if (!flip) { if (dx < s_cx0) a = s_cx0 - dx; if (dx + b > s_cx1) b = s_cx1 - dx; }
            else { if (dx >= s_cx1) a = dx - s_cx1 + 1; if (dx - b + 1 < s_cx0) b = dx - s_cx0 + 1; }
            for (int k = a; k < b; k++) {
                u32 *q = dst + dx + k * step; int i = ix[k];
                *q = spr_px(*q, pal, i, as, ts);
            }
        }
    }
}

void gfx_skin(int variant, u32 hair) { s_skin_v = variant; s_skin_hair = hair; }
void gfx_skin_reset(void) { s_skin_v = -1; s_skin_hair = 0; }
int gfx_sprite_variants(int id) { return id >= 0 && id < s_nspr && s_var ? (s_var[SREC(id)->group].nv ? s_var[SREC(id)->group].nv : 1) : 1; }
const char *gfx_sprite_name(int id) { return id >= 0 && id < s_nspr ? SREC(id)->name : ""; }
int gfx_sprite_has_hair(int id) { return id >= 0 && id < s_nspr && s_var && s_var[SREC(id)->group].hs; }
const char *gfx_sprite_variant_label(int id, int v)
{
    static char buf[25];
    if (id < 0 || id >= s_nspr || !s_var || v < 0 || v >= s_var[SREC(id)->group].nv) return "";
    memcpy(buf, s_var[SREC(id)->group].labels + v * 24, 24); buf[24] = 0; return buf;
}
// the palette for group g in the current skin (variant + hair), cached; NULL = the plain palette
static const u32 (*skin_pal(int g))[256]
{
    if (!s_var || !s_skin_cache || (s_skin_v < 0 && !s_skin_hair)) return NULL;
    const VarRec *vr = &s_var[g];
    if (!vr->nv) return NULL;
    int v = s_skin_v >= 0 && s_skin_v < vr->nv ? s_skin_v : 0;
    u32 hair = vr->hs ? s_skin_hair : 0;
    if (!v && !hair) return NULL;
    int lru = 0;
    for (int i = 0; i < SKIN_CACHE; i++) {
        if (s_skin_cache[i].g == g && s_skin_cache[i].v == v && s_skin_cache[i].hair == hair) { s_skin_cache[i].use = ++s_skin_tick; return (const u32 (*)[256])s_skin_cache[i].pal; }
        if (s_skin_cache[i].use < s_skin_cache[lru].use) lru = i;
    }
    s_skin_cache[lru].g = g; s_skin_cache[lru].v = v; s_skin_cache[lru].hair = hair; s_skin_cache[lru].use = ++s_skin_tick;
    const u8 *p = vr->pal + v * 768;
    for (int i = 0; i < 256; i++) {
        int r = p[i * 3], gg = p[i * 3 + 1], b = p[i * 3 + 2];
        if (i && hair && i >= vr->hs && i < vr->hs + vr->hn) {   // hair shade s of hn: chosen color x s / (hn - 1)
            int s = i - vr->hs, k = vr->hn - 1;
            r = ((hair >> 16) & 255) * s / k; gg = ((hair >> 8) & 255) * s / k; b = (hair & 255) * s / k;
        }
        s_skin_cache[lru].pal[0][i] = RGB(r, gg, b);
        s_skin_cache[lru].pal[1][i] = tint(r, gg, b, RGB(255, 255, 255), 190);
        s_skin_cache[lru].pal[2][i] = tint(r, gg, b, RGB(120, 200, 255), 150);
    }
    return (const u32 (*)[256])s_skin_cache[lru].pal;
}

// ------------------------------------------------------------------ GPU sprite atlas (GPU_DRAFT.md stage 2)
// Sprites go into 512x512 paletted pages (rgpu.c): their 8-bit indices exactly as in sprites.dat, cropped to the drawn
// pixels, once per sprite whatever the palette. Normal / flash / frozen / skins / tease / outline colour are palette
// slots picked at draw time. Pages are filled per sprite group (one enemy type, one class layer...) so a page meets few
// palettes (xemu converts each page + palette pair once). Whole pages are dropped least-recently-used first when full;
// gfx_atlas_warm fills them before a run so nothing is decoded during play.
#define ATL_LOG 9
#define ATL_SZ (1 << ATL_LOG)
#define ATL_SHELVES 64
typedef struct { int tex, group, used, nshelf, top; u32 gen; short sy[ATL_SHELVES], sh[ATL_SHELVES], sx[ATL_SHELVES]; } AtlPage;
static AtlPage *s_atp; static int s_natp, s_atp_max;
#define ATL_HASH 16384
typedef struct { int id; u32 gen; short page; u16 x, y, cx, cy, cw, ch; } AtlEnt;   // cw == 0: nothing drawn (empty sprite)
static AtlEnt *s_ate; static int s_ate_n;
static int s_atl_frame, s_atl_full;   // frame counter (pages used this frame stay), "the pool is exhausted" (warm stops)
static void atl_rebuild(void)
{
    static AtlEnt *old; if (!old) old = malloc(sizeof(AtlEnt) * ATL_HASH);
    if (!old) return;
    memcpy(old, s_ate, sizeof(AtlEnt) * ATL_HASH); memset(s_ate, 0, sizeof(AtlEnt) * ATL_HASH); s_ate_n = 0;
    for (int i = 0; i < ATL_HASH; i++) if (old[i].id && old[i].gen == s_atp[old[i].page].gen) {
        int h = (old[i].id * 40503) & (ATL_HASH - 1);
        while (s_ate[h].id) h = (h + 1) & (ATL_HASH - 1);
        s_ate[h] = old[i]; s_ate_n++;
    }
}
// another equip pack: the last one's sprites are forgotten (gen 0 = no page's; their room comes back when the page is emptied)
static void atl_forget_pack(void)
{
    if (s_ate) for (int i = 0; i < ATL_HASH; i++) if (s_ate[i].id > s_ncore) s_ate[i].gen = 0;   // (id = sprite + 1)
}
static int atl_init(void)
{
    if (s_atp) return 1;
    if (!rg_active()) return 0;
#ifdef NXDK
    s_atp_max = CFG_GPU_XBOX_ATLAS_PAGES;
#else
    s_atp_max = CFG_GPU_PC_ATLAS_PAGES;
#endif
    s_atp = calloc(s_atp_max, sizeof *s_atp); s_ate = calloc(ATL_HASH, sizeof *s_ate);
    if (!s_atp || !s_ate) { free(s_atp); free(s_ate); s_atp = NULL; s_ate = NULL; return 0; }
    return 1;
}
static void atl_page_reset(int p) { AtlPage *a = &s_atp[p]; a->gen++; a->nshelf = 0; a->top = 0; a->group = -1; rg_tex_fill(a->tex, 0, 0, ATL_SZ, ATL_SZ, 0); }
static int atl_shelf(int p, int w, int h, int *ox, int *oy)
{
    AtlPage *a = &s_atp[p];
    if (a->tex < 0) return 0;   // released (its memory went to a boss room)
    int hh = (h + 3) & ~3;
    for (int i = 0; i < a->nshelf; i++)
        if (a->sh[i] >= hh && a->sh[i] <= hh + hh / 2 + 4 && a->sx[i] + w <= ATL_SZ) { *ox = a->sx[i]; *oy = a->sy[i]; a->sx[i] += w + 1; return 1; }
    if (a->nshelf >= ATL_SHELVES || a->top + hh > ATL_SZ) return 0;
    int i = a->nshelf++;
    a->sy[i] = (short)a->top; a->sh[i] = (short)hh; a->sx[i] = (short)(w + 1);
    *ox = 0; *oy = a->top; a->top += hh + 1;
    return 1;
}
// room for w x h of group g: the group's own pages, then any page's free room, then a new page while the pool allows,
// then the page used longest ago is emptied (never one drawn this frame). -1 = no room
static int atl_alloc(int g, int w, int h, int *ox, int *oy)
{
    for (int p = 0; p < s_natp; p++) if (s_atp[p].group == g && atl_shelf(p, w, h, ox, oy)) return p;
    for (int p = 0; p < s_natp; p++) if (atl_shelf(p, w, h, ox, oy)) { if (s_atp[p].group < 0) s_atp[p].group = g; return p; }   // groups share a page's free room
    if (s_natp < s_atp_max) {
        int t = rg_tex_new(ATL_LOG, ATL_LOG);
        if (t >= 0) {
            int p = s_natp++; s_atp[p].tex = t; s_atp[p].gen = 1; s_atp[p].nshelf = 0; s_atp[p].top = 0; s_atp[p].group = g;
#ifndef NXDK
            if (getenv("RS_ATLLOG")) fprintf(stderr, "atlas: page %d for group %d\n", p, g);
#endif
            if (atl_shelf(p, w, h, ox, oy)) return p;
        } else s_atp_max = s_natp;   // out of GPU memory: the pool stops here
    }
    for (int p = 0; p < s_natp; p++) if (s_atp[p].tex < 0) {   // a released page: memory again?
        int t = rg_tex_new(ATL_LOG, ATL_LOG);
        if (t < 0) break;
        s_atp[p].tex = t; s_atp[p].gen++; s_atp[p].nshelf = 0; s_atp[p].top = 0; s_atp[p].group = g;
        if (atl_shelf(p, w, h, ox, oy)) return p;
    }
    s_atl_full = 1;
    int best = -1;
    for (int p = 0; p < s_natp; p++) if (s_atp[p].tex >= 0 && s_atp[p].used != s_atl_frame && (best < 0 || s_atp[p].used < s_atp[best].used)) best = p;
    if (best < 0) return -1;
    atl_page_reset(best); s_atp[best].group = g;
    return atl_shelf(best, w, h, ox, oy) ? best : -1;
}
// GPU memory for a boss room: up to n atlas pages are freed, oldest first, never one drawn this frame (their
// sprites are decoded again if they come back); returns how many
static int atl_release(int n)
{
    int k = 0;
    for (; k < n; k++) {
        int best = -1;
        for (int pass = 0; pass < 2 && best < 0; pass++)   // drawn 2+ frames ago, else anything not drawn this frame
            for (int p = 0; p < s_natp; p++)
                if (s_atp[p].tex >= 0 && s_atp[p].used < s_atl_frame - (pass ? 0 : 1) && (best < 0 || s_atp[p].used < s_atp[best].used)) best = p;
        if (best < 0) break;
        rg_tex_free(s_atp[best].tex); s_atp[best].tex = -1; s_atp[best].gen++; s_atp[best].group = -1;
    }
    RGDBG_ADD(23, k);
    return k;
}
// builds a boss room's textures, freeing old atlas pages while it runs out of GPU memory. A build makes every texture
// first (0 = out of memory: nothing read yet, retried after freeing pages), then reads the file once (-1 = read error)
static int s_room_released, s_warm_area = -1; static char s_warm_model;
static int room_build(int (*build)(void), int flag)
{
    Uint32 t0 = SDL_GetTicks(); int ok = 0, r0 = s_room_released;
    s_atl_frame++;   // builds run between frames (game update): no page is being drawn, the last frame's may go too
    for (int tries = 0; tries < 16 && !(ok = build()); tries++) { int k = atl_release(6); if (!k) break; s_room_released += k; }
    ok = ok > 0;
    if (s_room_released == r0) s_room_released = 0;
    RGDBG(21, SDL_GetTicks() - t0); RGDBG_ADD(22, ok ? flag : flag << 4);
    return ok;
}
void gfx_atlas_warm_run(int area, char model);
// after a room build freed atlas pages and the room's file is gone: the run's sprites go back in now (one pause at the
// portal) rather than one by one while the boss fight plays
static void room_rewarm(void)
{
    if (!s_room_released || s_warm_area < 0) return;
    s_room_released = 0;
    gfx_atlas_warm_run(s_warm_area, s_warm_model);
}
// the sprite's atlas entry (decoded now if needed), NULL = no room / no data
static const AtlEnt *atl_get(int id, const SpriteRec *d)
{
    if (!atl_init()) return NULL;
    int h = ((id + 1) * 40503) & (ATL_HASH - 1);
    while (s_ate[h].id) {
        if (s_ate[h].id == id + 1 && s_ate[h].gen == s_atp[s_ate[h].page].gen) { s_atp[s_ate[h].page].used = s_atl_frame; return &s_ate[h]; }
        h = (h + 1) & (ATL_HASH - 1);
    }
    const u8 *base = SDATA(d); if (!base) return NULL;
    if (d->w > ATL_SZ || d->h > ATL_SZ) return NULL;
    const u32 *rows = (const u32 *)base;
    int x0 = d->w, x1 = 0, y0 = d->h, y1 = 0;   // the drawn pixels' box
    for (int r = 0; r < d->h; r++) {
        const u8 *p = base + rows[r]; int ns = p[0] | (p[1] << 8); p += 2;
        for (int s = 0; s < ns; s++) {
            int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8); p += 4 + len;
            if (len <= 0) continue;
            if (sx < x0) x0 = sx;
            if (sx + len > x1) x1 = sx + len;
            if (r < y0) y0 = r;
            y1 = r + 1;
        }
    }
    if (x1 > d->w) x1 = d->w;
    AtlEnt e = { id + 1, 0, 0, 0, 0, 0, 0, 0, 0 };
    if (x1 > x0 && y1 > y0) {
        int ox, oy, p = atl_alloc(d->group, x1 - x0, y1 - y0, &ox, &oy);
        if (p < 0) return NULL;
        e.page = (short)p; e.x = (u16)ox; e.y = (u16)oy; e.cx = (u16)x0; e.cy = (u16)y0; e.cw = (u16)(x1 - x0); e.ch = (u16)(y1 - y0);
        int t = s_atp[p].tex;
        for (int r = y0; r < y1; r++) {
            const u8 *q = base + rows[r]; int ns = q[0] | (q[1] << 8); q += 2;
            for (int s = 0; s < ns; s++) {
                int sx = q[0] | (q[1] << 8), len = q[2] | (q[3] << 8);
                if (sx + len > x1) len = x1 - sx;
                if (len > 0) rg_tex_put(t, ox + sx - x0, oy + r - y0, q + 4, len);
                q += 4 + (q[2] | (q[3] << 8));
            }
        }
        s_atp[p].used = s_atl_frame;
    } else e.page = 0;
    e.gen = s_natp ? s_atp[e.page].gen : 0;
    if (!s_natp) return NULL;
    if (s_ate_n > ATL_HASH / 2) atl_rebuild();
    h = ((id + 1) * 40503) & (ATL_HASH - 1);
    while (s_ate[h].id) h = (h + 1) & (ATL_HASH - 1);
    s_ate[h] = e; s_ate_n++;
    return &s_ate[h];
}
// palette kinds: 0 = normal (see-through entries half alpha, light entries left out), 1 = light entries only (the
// additive pass), 2 = silhouette without light entries, 3 = silhouette of every entry
static int atl_pal(int group, const u32 *pal, uint64_t pkey, int kind, u32 solid)
{
    struct { int g, kind; u32 solid; u32 serial; uint64_t pk; } kb = { group, kind, kind >= 2 ? solid : 0, GRP_SERIAL(group), pkey };
    uint64_t key = rg_key(0, &kb, sizeof kb);
    int s = rg_pal(key, NULL);
    if (s < 0) {
        u32 e[256]; int as = s_addstart[group], ts = s_transstart[group];
        e[0] = 0;
        for (int i = 1; i < 256; i++) {
            int light = as && i >= as; u32 rgb = pal[i] & 0xFFFFFF;
            if (kind == 3) e[i] = 0xFF000000u | (solid & 0xFFFFFF);
            else if (kind == 2) e[i] = light ? 0 : 0xFF000000u | (solid & 0xFFFFFF);
            else if (kind == 1) e[i] = light ? 0xFF000000u | rgb : 0;
            else e[i] = light ? 0 : ((ts && i >= ts) ? 0x80000000u : 0xFF000000u) | rgb;
        }
        s = rg_pal(key, e);
    }
    return s;
}
// a sprite from the atlas: integer scale, flip mirrors around the anchor (as the CPU code), alpha 0..256 = vertex
// alpha, solid != 0 = silhouette (solid_all: light entries too). 1 = drawn (or nothing to draw), 0 = not in the atlas
static int gpu_spr8(int id, const SpriteRec *d, const u32 *pal, uint64_t pkey, int x, int y, int flip, int scale, int alpha, u32 solid, int solid_all)
{
    const AtlEnt *e = atl_get(id, d);
    if (!e) return 0;
    if (!e->cw) return 1;
    int as = s_addstart[d->group];
    int kind = solid ? (solid_all ? 3 : 2) : 0;
    int pn = atl_pal(d->group, pal, pkey, kind, solid), pl = (!solid && as) ? atl_pal(d->group, pal, pkey, 1, 0) : -1;
    if (pn < 0 || (!solid && as && pl < 0)) return 0;
    float sx0 = flip ? x + (d->ax - d->w) * scale + 1 : x - d->ax * scale, sy0 = y - d->ay * scale;
    float qx0 = flip ? sx0 + (d->w - e->cx - e->cw) * scale : sx0 + e->cx * scale, qy0 = sy0 + e->cy * scale;
    float qx1 = qx0 + e->cw * scale, qy1 = qy0 + e->ch * scale;
    float u0 = e->x, u1 = e->x + e->cw;
    if (flip) { float t = u0; u0 = u1; u1 = t; }
    int a = alpha >= 256 ? 255 : alpha <= 0 ? 0 : alpha;
    if (!a) return 1;
    int t = s_atp[e->page].tex;
    rg_clip(OX + s_cx0, s_cy0, OX + s_cx1, s_cy1);
    rg_pquad(t, pn, RG_ALPHA, qx0 + OX, qy0, qx1 + OX, qy1, u0, e->y, u1, e->y + e->ch, ga(alpha) | 0xFFFFFF);
    // in front of a sphere drawn earlier this frame: the sprite's pixels clear the sphere mask (stage 3, sph_flush)
    if (s_sph_gpu && qx1 + OX > s_sbx0 && qx0 + OX < s_sbx1 && qy1 > s_sby0 && qy0 < s_sby1)
        rg_pquad(t, pn, RG_AERASE, qx0 + OX, qy0, qx1 + OX, qy1, u0, e->y, u1, e->y + e->ch, ga(alpha) | 0xFFFFFF);
    if (pl >= 0) rg_pquad(t, pl, RG_ADD, qx0 + OX, qy0, qx1 + OX, qy1, u0, e->y, u1, e->y + e->ch, 0xFF000000u | (u32)a * 0x010101u);
    gpu_clip_view();
    return 1;
}
// GPU frame start (gfx_gpu_frame): pages drawn from here on belong to this frame
static void atl_frame(void) { s_atl_frame++; }
// fills the atlas with every sprite whose name starts with one of the prefixes (in that order), until the pool is
// full; returns how many sprites were decoded. Used before a run (gfx_atlas_warm_run) and when packs change.
int gfx_atlas_warm(const char *const *pre, int npre)
{
    if (!GPU_ON && !rg_active()) return 0;
    if (!atl_init()) return 0;
    int n = 0;
    s_atl_full = 0;
    s_atl_frame++;   // warmed pages count as used now: a later warm prefers to evict older ones
    for (int k = 0; k < npre && !s_atl_full; k++) {
        size_t L = strlen(pre[k]);
        for (int id = 0; id < s_nspr && !s_atl_full; id++) {
            const SpriteRec *d = SREC(id);
            if (strncmp(d->name, pre[k], L)) continue;
            if (atl_get(id, d)) n++;
        }
    }
    return n;
}
void gfx_atlas_stats(int *pages, int *max_pages, int *entries) { *pages = s_natp; *max_pages = s_atp_max; *entries = s_ate_n; }
// a run starts (game_start, after gfx_packs_run): its sprites go into the atlas now, not during play (user decision
// 2026-12-18): the class's layers, the stage's enemies (bosses last: they are the first to wait if the pool runs out),
// MAGs, props, boxes. Past 0.8 s a loading screen shows (main_loading_frame), redrawn every ~0.1 s.
static const char *const k_warm_enemies[NUM_AREAS] = {   // = tools/spritesplit.js STAGE_ENEMIES, bosses at the end
    "booma gobooma gigobooma rappy alrappy monest mothmant wolf barbwolf hildebear hildeblue dragon",
    "evilshark palshark guilshark poisonlily narlily grassassassin nanodragon pofuilly pouilly panarms migium hidoom derolle",
    "dubchic gillchic canane canadine sinowbeat garanz sinowgold dubswitch xcanane xcanadine vomonitor vopillar volopt",
    "dimenian sodimenian ladimenian claw bulclaw balclaw delsaber chaossorcerer darkbelra chaosbringer darkgunner darvant falz1 falz2",
};
void gfx_rooms_drop(int area);
void gfx_atlas_warm_run(int area, char model)
{
    if (!rg_active()) return;
    lt_bake();   // the light texture first (stage 3): small, made once
    gfx_rooms_drop(area);
    if (!atl_init()) return;
    s_warm_area = area; s_warm_model = model;
    static char buf[40][24]; const char *pre[48]; int n = 0;
    const char *lay[5] = { "pl", "hh", "hd", "hf", NULL };
    for (int i = 0; lay[i]; i++) { snprintf(buf[n], 24, "%s_%c_", lay[i], model); pre[n] = buf[n]; n++; }
    if (area >= 0 && area < NUM_AREAS) {
        const char *s = k_warm_enemies[area];
        while (*s && n < 36) {
            int L = 0; while (s[L] && s[L] != ' ') L++;
            snprintf(buf[n], 24, s_gfx_ult ? "en_u_%.*s_" : "en_%.*s_", L, s); pre[n] = buf[n]; n++;
            s += L; while (*s == ' ') s++;
        }
    }
    static const char *const tail[] = { "mag_", "mag2_", "magc_", "prop_", "rprop_", "box_", "fbox_", "warp", "secid_" };
    for (unsigned i = 0; i < sizeof tail / sizeof *tail; i++) pre[n++] = tail[i];
    // barriers: br_<look>_<class>_ (any look)
    Uint32 t0 = SDL_GetTicks(), shown = 0;
    int total = 0, done = 0;
    for (int id = 0; id < s_nspr; id++) {   // how many to decode (for the bar)
        const char *nm = SREC(id)->name;
        for (int k = 0; k < n; k++) if (!strncmp(nm, pre[k], strlen(pre[k]))) { total++; break; }
    }
    s_atl_full = 0; s_atl_frame++;
    for (int k = 0; k < n + 1 && !s_atl_full; k++) {
        size_t L = k < n ? strlen(pre[k]) : 0;
        for (int id = 0; id < s_nspr && !s_atl_full; id++) {
            const SpriteRec *d = SREC(id);
            if (k < n ? strncmp(d->name, pre[k], L) != 0 : !(d->name[0] == 'b' && d->name[1] == 'r' && d->name[2] == '_' && strchr(d->name + 3, '_') && strchr(d->name + 3, '_')[1] == model && strchr(d->name + 3, '_')[2] == '_')) continue;
            atl_get(id, d); done++;
            if (!(done & 31)) {
                Uint32 now = SDL_GetTicks();
                if (now - t0 > 800 && now - shown > 100) { main_loading_frame(total ? (float)done / total : 0); shown = SDL_GetTicks(); s_atl_frame++; RGDBG_ADD(20, 1); }
            }
        }
    }
    RGDBG(16, SDL_GetTicks() - t0); RGDBG(17, done); RGDBG(19, s_natp);
#ifndef NXDK
    int ntex, bytes; rg_tex_stats(&ntex, &bytes);
    fprintf(stderr, "atlas warm: %d sprites in %u ms, %d pages (%d KB of textures)%s\n", done, SDL_GetTicks() - t0, s_natp, bytes / 1024, s_atl_full ? ", POOL FULL" : "");
#endif
}

// GPU: a sprite outside the held game world (HUD, menus) as up to two stamps: the normal + see-through pixels
// (alpha 255 / 128, alpha blending) and the photon-light pixels (additive). pkey = what picked the palette (mode,
// skin, tease); solid != 0 = the silhouette in that colour (light pixels left out, as on the CPU). alpha 0..256
// fades it (vertex colour). Integer scale, flip mirrors around the anchor like the CPU code. 0 = no stamp room
// (the caller draws on the CPU).
static int gpu_sprite(int id, const SpriteRec *d, const u32 *pal, uint64_t pkey, int x, int y, int flip, int scale, int alpha, u32 solid)
{
    if (gpu_spr8(id, d, pal, pkey, x, y, flip, scale, alpha, solid, 0)) return 1;   // stage 2: the paletted atlas
    const u8 *base = SDATA(d); if (!base) return 1;
    int as = s_addstart[d->group], ts = s_transstart[d->group];
    const u32 *rows = (const u32 *)base;
    float x0 = flip ? x + (d->ax - d->w) * scale + 1 : x - d->ax * scale, y0 = y - d->ay * scale;
    float x1 = x0 + d->w * scale, y1 = y0 + d->h * scale;
    rg_clip(OX + s_cx0, s_cy0, OX + s_cx1, s_cy1);
    for (int layer = 0; layer < (as && !solid ? 2 : 1); layer++) {
        uint64_t k = rg_key(rg_key(0, "spr", 3), (int[5]){ id, layer, (int)solid, (int)(pkey >> 32), (int)ID_SERIAL(id) }, 20);
        k = rg_key(k, &pkey, 8);
        RgStamp st; u32 *px; int sd;
        int got = rg_stamp(k, d->w, d->h, &st, &px, &sd);
        if (got < 0) { gpu_clip_view(); return 0; }
        if (got == 0) {
            for (int r = 0; r < d->h; r++) {
                u32 *o = px + r * sd; memset(o, 0, d->w * 4);
                const u8 *p = base + rows[r];
                int nspans = p[0] | (p[1] << 8); p += 2;
                for (int s = 0; s < nspans; s++) {
                    int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8);
                    const u8 *ix = p + 4; p += 4 + len;
                    for (int q = 0; q < len && sx + q < d->w; q++) {
                        int i = ix[q], light = as && i >= as;
                        u32 c;
                        if (solid) c = light ? 0 : 0xFF000000u | (solid & 0xFFFFFF);
                        else if (layer) c = light ? 0xFF000000u | (pal[i] & 0xFFFFFF) : 0;
                        else c = light ? 0 : ((ts && i >= ts) ? 0x80000000u : 0xFF000000u) | (pal[i] & 0xFFFFFF);
                        o[sx + q] = c;
                    }
                }
            }
        }
        int a = alpha >= 256 ? 255 : alpha <= 0 ? 0 : alpha;
        u32 col = layer ? 0xFF000000u | (u32)a * 0x010101u : ga(alpha) | 0xFFFFFF;
        float u0 = st.x, u1 = st.x + st.w;
        if (flip) { float t = u0; u0 = u1; u1 = t; }
        if (a > 0) rg_quad(st.page, layer ? RG_ADD : RG_ALPHA, x0 + OX, y0, x1 + OX, y1, u0, st.y, u1, st.y + st.h, col, col);
    }
    gpu_clip_view();
    return 1;
}
// the palette key for gpu_sprite: mode + the skin (variant, hair) when the group's palette came from it
static uint64_t pal_key(int mode, int skinned) { return (uint64_t)(mode & 255) | (skinned ? ((uint64_t)(s_skin_v & 0xFFFF) << 8 | (uint64_t)s_skin_hair << 24 | 1ull << 63) : 0); }

// x,y = anchor (feet); flip mirrors left/right around the anchor
static int s_spr_a = 256;
void gfx_sprite_alpha(int a) { s_spr_a = a; }
void gfx_sprite_ex(int id, int x, int y, int mode, int flip)
{
    if (id < 0 || id >= s_nspr) return;
    const SpriteRec *d = SREC(id);
    const u32 (*sp)[256] = skin_pal(d->group);
    const u32 *pal = sp ? sp[(mode >= 0 && mode < 3) ? mode : 0] : s_pal[d->group][(mode >= 0 && mode < 3) ? mode : 0];
    if (GPU_ON && gpu_sprite(id, d, pal, pal_key((mode >= 0 && mode < 3) ? mode : 0, sp != NULL), x, y, flip, 1, s_spr_a, 0)) return;
    const u8 *base = SDATA(d); if (!base) return;
    const u32 *rows = (const u32 *)base;
    int as = s_addstart[d->group], ts = s_transstart[d->group], al = s_spr_a;
    if (as || ts) { gfx_sprite_add_ex(d, pal, as, ts, x, y, flip); return; }
    int x0 = flip ? x + d->ax : x - d->ax, y0 = y - d->ay;
    int ys = y0 < s_cy0 ? s_cy0 - y0 : 0, ye = d->h;
    if (y0 + ye > s_cy1) ye = s_cy1 - y0;
    if (x0 + d->w < s_cx0 && !flip) return;
    for (int r = ys; r < ye; r++) {
        const u8 *p = base + rows[r];
        int nspans = p[0] | (p[1] << 8); p += 2;
        u32 *dst = s_px + (y0 + r) * s_pitch;
        for (int s = 0; s < nspans; s++) {
            int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8);
            const u8 *ix = p + 4; p += 4 + len;
            if (!flip) {
                int dx = x0 + sx, a = 0, b = len;
                if (dx < s_cx0) a = s_cx0 - dx;
                if (dx + b > s_cx1) b = s_cx1 - dx;
                if (al < 256) for (int k = a; k < b; k++) dst[dx + k] = blend(dst[dx + k], pal[ix[k]], al);
                else for (int k = a; k < b; k++) dst[dx + k] = pal[ix[k]];
            } else {
                int dx = x0 - sx;          // pixel k lands at dx - k
                int a = 0, b = len;
                if (dx >= s_cx1) a = dx - s_cx1 + 1;
                if (dx - b + 1 < s_cx0) b = dx - s_cx0 + 1;
                for (int k = a; k < b; k++) dst[dx - k] = pal[ix[k]];
            }
        }
    }
}

void gfx_sprite(int id, int x, int y, int mode) { gfx_sprite_ex(id, x, y, mode, 0); }

// the sprite blended over the screen at alpha/256 (no flip, plain palettes only): scenery you stand behind
void gfx_sprite_blend(int id, int x, int y, int alpha)
{
    if (id < 0 || id >= s_nspr) return;
    const SpriteRec *d = SREC(id);
    const u32 *pal = s_pal[d->group][0]; int as = s_addstart[d->group], ts = s_transstart[d->group];   // see-through / additive parts (Chaos Sorcerer cloak) stay so
    if (GPU_ON && gpu_sprite(id, d, pal, pal_key(0, 0), x, y, 0, 1, alpha, 0)) return;
    const u8 *base = SDATA(d); if (!base) return;
    const u32 *rows = (const u32 *)base;
    int x0 = x - d->ax, y0 = y - d->ay;
    int ys = y0 < s_cy0 ? s_cy0 - y0 : 0, ye = d->h;
    if (y0 + ye > s_cy1) ye = s_cy1 - y0;
    for (int r = ys; r < ye; r++) {
        const u8 *p = base + rows[r];
        int nspans = p[0] | (p[1] << 8); p += 2;
        u32 *dst = s_px + (y0 + r) * s_pitch;
        for (int s = 0; s < nspans; s++) {
            int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8);
            const u8 *ix = p + 4; p += 4 + len;
            int dx = x0 + sx, a = 0, b = len;
            if (dx < s_cx0) a = s_cx0 - dx;
            if (dx + b > s_cx1) b = s_cx1 - dx;
            for (int k = a; k < b; k++) dst[dx + k] = blend(dst[dx + k], as || ts ? spr_px(dst[dx + k], pal, ix[k], as, ts) : pal[ix[k]], alpha);
        }
    }
}

// gfx_sprite_blend, optionally mirrored (Sinow Beat's cloak shimmer)
void gfx_sprite_blend_ex(int id, int x, int y, int alpha, int flip)
{
    if (!flip) { gfx_sprite_blend(id, x, y, alpha); return; }
    if (id < 0 || id >= s_nspr) return;
    const SpriteRec *d = SREC(id);
    const u32 *pal = s_pal[d->group][0]; int as = s_addstart[d->group], ts = s_transstart[d->group];
    if (GPU_ON && gpu_sprite(id, d, pal, pal_key(0, 0), x, y, 1, 1, alpha, 0)) return;
    const u8 *base = SDATA(d); if (!base) return;
    const u32 *rows = (const u32 *)base;
    int x0 = x + d->ax, y0 = y - d->ay;
    int ys = y0 < s_cy0 ? s_cy0 - y0 : 0, ye = d->h;
    if (y0 + ye > s_cy1) ye = s_cy1 - y0;
    for (int r = ys; r < ye; r++) {
        const u8 *p = base + rows[r];
        int nspans = p[0] | (p[1] << 8); p += 2;
        u32 *dst = s_px + (y0 + r) * s_pitch;
        for (int s = 0; s < nspans; s++) {
            int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8);
            const u8 *ix = p + 4; p += 4 + len;
            int dx = x0 - sx, a = 0, b = len;
            if (dx >= s_cx1) a = dx - s_cx1 + 1;
            if (dx - b + 1 < s_cx0) b = dx - s_cx0 + 1;
            for (int k = a; k < b; k++) dst[dx - k] = blend(dst[dx - k], as || ts ? spr_px(dst[dx - k], pal, ix[k], as, ts) : pal[ix[k]], alpha);
        }
    }
}

// the sprite's silhouette in one flat color (no flip)
static void sprite_solid_ex(int id, int x, int y, u32 c, int flip)
{
    const SpriteRec *d = SREC(id);
    if (GPU_ON && gpu_spr8(id, d, s_pal[d->group][0], 0, x, y, flip, 1, 256, c | 0xFF000000u, 1)) return;   // (light pixels too, as the CPU)
    if (GPU_ON) {   // the CPU silhouette fills light pixels too: a solid stamp with every pixel (as = 0 key)
        uint64_t k = rg_key(rg_key(0, "sol", 3), (int[3]){ id, (int)c, (int)ID_SERIAL(id) }, 12);
        const u8 *b0 = SDATA(d); if (!b0) return;
        RgStamp st; u32 *px; int sd; int got = rg_stamp(k, d->w, d->h, &st, &px, &sd);
        if (got == 0) for (int r = 0; r < d->h; r++) {
            u32 *o = px + r * sd; memset(o, 0, d->w * 4);
            const u8 *p = b0 + ((const u32 *)b0)[r]; int ns = p[0] | (p[1] << 8); p += 2;
            for (int s = 0; s < ns; s++) { int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8); p += 4 + len;
                for (int q = 0; q < len && sx + q < d->w; q++) o[sx + q] = 0xFF000000u | (c & 0xFFFFFF); }
        }
        if (got >= 0) {
            float x0 = flip ? x + d->ax - d->w + 1 : x - d->ax, y0 = y - d->ay, u0 = st.x, u1 = st.x + st.w;
            if (flip) { float t = u0; u0 = u1; u1 = t; }
            rg_clip(OX + s_cx0, s_cy0, OX + s_cx1, s_cy1);
            rg_quad(st.page, RG_ALPHA, x0 + OX, y0, x0 + d->w + OX, y0 + d->h, u0, st.y, u1, st.y + st.h, 0xFFFFFFFF, 0xFFFFFFFF);
            gpu_clip_view();
            return;
        }
    }
    const u8 *base = SDATA(d); if (!base) return;
    const u32 *rows = (const u32 *)base;
    int x0 = flip ? x + d->ax : x - d->ax, y0 = y - d->ay;
    int ys = y0 < s_cy0 ? s_cy0 - y0 : 0, ye = d->h;
    if (y0 + ye > s_cy1) ye = s_cy1 - y0;
    for (int r = ys; r < ye; r++) {
        const u8 *p = base + rows[r];
        int nspans = p[0] | (p[1] << 8); p += 2;
        u32 *dst = s_px + (y0 + r) * s_pitch;
        for (int s = 0; s < nspans; s++) {
            int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8);
            p += 4 + len;
            int a = flip ? x0 - sx - len + 1 : x0 + sx, b = a + len;   // flip: mirrored around the anchor (as gfx_sprite_ex)
            if (a < s_cx0) a = s_cx0;
            if (b > s_cx1) b = s_cx1;
            for (int k = a; k < b; k++) dst[k] = c;
        }
    }
}

// sprite with a 1-pixel outline of color c around its silhouette (drop boxes read against the grass)
void gfx_sprite_outlined_ex(int id, int x, int y, int mode, u32 c, int flip)
{
    if (id < 0 || id >= s_nspr) return;
    sprite_solid_ex(id, x - 1, y, c, flip); sprite_solid_ex(id, x + 1, y, c, flip);
    sprite_solid_ex(id, x, y - 1, c, flip); sprite_solid_ex(id, x, y + 1, c, flip);
    gfx_sprite_ex(id, x, y, mode, flip);
}
void gfx_sprite_outlined(int id, int x, int y, int mode, u32 c) { gfx_sprite_outlined_ex(id, x, y, mode, c, 0); }

// ------------------------------------------------------------------ primitives
void gfx_clear(u32 c)
{
    if (s_gpu_frame && !s_gpu_hold && !s_world && !s_cpu_dirty) { rg_layer_clear(c & 0xFFFFFF); return; }   // stage 4: a GPU clear
    for (int y = 0; y < SCREEN_H; y++) {
        u32 *row = s_px + y * s_pitch;
        for (int x = 0; x < s_vw; x++) row[x] = c;
    }
}

void gfx_rect(int x, int y, int w, int h, u32 c)
{
    if (GPU_ON) { rg_rect(RG_ALPHA, x + OX, y, w, h, 0xFF000000 | c); return; }
    int x0 = MAXF(x, 0), y0 = MAXF(y, 0), x1 = MINF(x + w, s_vw), y1 = MINF(y + h, SCREEN_H);
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = s_px + yy * s_pitch;
        for (int xx = x0; xx < x1; xx++) row[xx] = c;
    }
}

static inline u32 blend(u32 d, u32 c, int a)
{
    u32 rb = ((((c & 0xFF00FF) - (d & 0xFF00FF)) * a) >> 8) + (d & 0xFF00FF);
    u32 g = ((((c & 0x00FF00) - (d & 0x00FF00)) * a) >> 8) + (d & 0x00FF00);
    return (rb & 0xFF00FF) | (g & 0x00FF00);
}

void gfx_rect_blend(int x, int y, int w, int h, u32 c, int alpha)
{
    if (GPU_ON) { if (alpha > 0) rg_rect(RG_ALPHA, x + OX, y, w, h, ga(alpha) | (c & 0xFFFFFF)); return; }
    int x0 = MAXF(x, 0), y0 = MAXF(y, 0), x1 = MINF(x + w, s_vw), y1 = MINF(y + h, SCREEN_H);
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = s_px + yy * s_pitch;
        for (int xx = x0; xx < x1; xx++) row[xx] = blend(row[xx], c, alpha);
    }
}

// ------------------------------------------------------------------ Forest field map (assets/forest_map.dat, tools/forestmap.js)
// One T x T tile repeated forever: 8-bit pixels + palette, a coarse grid of distances to the path centre lines,
// and the scenery props placed in it (tile coordinates). Replaces ground_forest.bmp when present.
// The Cave (cave_map.dat, tools/cavemap.js) adds "RSW1" + a grid of distances to rock after the props: walls that
// block movement. Only one stage's map is held at a time (each is ~6.5 MB): map_load swaps it at the run's start.
// ------------------------------------------------------------------ paletted images on the GPU (GPU_DRAFT.md stage 2)
// The map tile and the boss arena as 256x256 paletted textures (rgpu.c), drawn as a few quads per frame. The image's
// own palette (every entry opaque, index 0 included) is a palette slot.
#define TI_LOG 8
#define TI_SZ (1 << TI_LOG)
typedef struct { int w, h, nx, ny; short *tex; } TImg;   // tex NULL = not on the GPU
static void timg_free(TImg *im)
{
    if (im->tex) for (int i = 0; i < im->nx * im->ny; i++) rg_tex_free(im->tex[i]);
    free(im->tex); im->tex = NULL;
}
static int timg_alloc(TImg *im, int w, int h)   // 1 = every tile allocated (else none kept)
{
    timg_free(im);
    if (!rg_active() || w <= 0 || h <= 0) return 0;
    im->w = w; im->h = h; im->nx = (w + TI_SZ - 1) / TI_SZ; im->ny = (h + TI_SZ - 1) / TI_SZ;
    im->tex = malloc(sizeof(short) * im->nx * im->ny);
    if (!im->tex) return 0;
    for (int i = 0; i < im->nx * im->ny; i++) {
        int t = rg_tex_new(TI_LOG, TI_LOG);
        if (t < 0) { while (i--) rg_tex_free(im->tex[i]); free(im->tex); im->tex = NULL; return 0; }
        im->tex[i] = (short)t;
    }
    return 1;
}
static void timg_rows(TImg *im, int y, int n, const u8 *src, int pitch)   // image rows y .. y+n-1
{
    for (int r = 0; r < n; r++, src += pitch) {
        int iy = y + r; if (iy < 0 || iy >= im->h) continue;
        for (int tx = 0; tx < im->nx; tx++) {
            int x0 = tx * TI_SZ, len = im->w - x0 < TI_SZ ? im->w - x0 : TI_SZ;
            rg_tex_put(im->tex[(iy >> TI_LOG) * im->nx + tx], 0, iy & (TI_SZ - 1), src + x0, len);
        }
    }
}
// the image region [ix0, ix1) x [iy0, iy1) with image pixel (ix, iy) at screen (ix + dx, iy + dy)
static void timg_draw_c(const TImg *im, int pal, int dx, int dy, int ix0, int iy0, int ix1, int iy1, u32 c)
{
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > im->w) ix1 = im->w;
    if (iy1 > im->h) iy1 = im->h;
    for (int ty = iy0 >> TI_LOG; ty <= (iy1 - 1) >> TI_LOG && iy1 > iy0; ty++)
        for (int tx = ix0 >> TI_LOG; tx <= (ix1 - 1) >> TI_LOG && ix1 > ix0; tx++) {
            int a0 = tx * TI_SZ, b0 = ty * TI_SZ;
            int x0 = ix0 > a0 ? ix0 : a0, x1 = ix1 < a0 + TI_SZ ? ix1 : a0 + TI_SZ;
            int y0 = iy0 > b0 ? iy0 : b0, y1 = iy1 < b0 + TI_SZ ? iy1 : b0 + TI_SZ;
            rg_pquad(im->tex[ty * im->nx + tx], pal, RG_ALPHA, (float)(x0 + dx), (float)(y0 + dy), (float)(x1 + dx), (float)(y1 + dy),
                     (float)(x0 - a0), (float)(y0 - b0), (float)(x1 - a0), (float)(y1 - b0), c);
        }
}
static void timg_draw(const TImg *im, int pal, int dx, int dy, int ix0, int iy0, int ix1, int iy1) { timg_draw_c(im, pal, dx, dy, ix0, iy0, ix1, iy1, 0xFFFFFFFF); }
static int timg_pal(const char *tag, int n, const u32 *pal)   // an opaque palette slot for an image palette
{
    uint64_t key = rg_key(rg_key(0, "img", 3), tag, n);
    key = rg_key(key, pal, 1024);
    int s = rg_pal(key, NULL);
    if (s < 0) { u32 e[256]; for (int i = 0; i < 256; i++) e[i] = 0xFF000000u | (pal[i] & 0xFFFFFF); s = rg_pal(key, e); }
    return s;
}

// ------------------------------------------------------------------ boss rooms on the GPU (stage 2)
// Img32: an ARGB image (more colours than a palette holds: the raft, Vol Opt's layers, the pipe walls) as a few ARGB
// textures cut in power-of-two pieces (a piece may be up to 25% bigger than what it holds).
typedef struct { int w, h, nx, ny; short xs[8], ws[8], ys[8], hs[8], tex[64]; } Img32;
static int p2_split(int n, short *at, short *len, int max)
{
    int k = 0, o = 0;
    while (o < n) {
        if (k >= max) return -1;
        int r = n - o, p = 8;
        while (p * 2 <= r && p < 1024) p *= 2;
        if (p < r && p < 1024 && p * 8 <= r * 5) p *= 2;   // 2p <= 1.25 r
        at[k] = (short)o; len[k] = (short)p; k++; o += p;
    }
    return k;
}
// Src: a room file read in 128 KB chunks (GPU: its pixels go straight into textures, the whole file is never held) or
// whole in memory (CPU drawing, or after a GPU build failed). src_at's pointer lasts until the next src_at.
typedef struct { FILE *f; u8 *mem, *buf; long size, b0, bn; } Src;
#define SRC_CAP (128 * 1024)
static int src_whole(Src *s)
{
    if (s->mem) return 1;
    if (!s->f || !(s->mem = malloc(s->size))) return 0;
    fseek(s->f, 0, SEEK_SET);
    if (fread(s->mem, 1, s->size, s->f) != (size_t)s->size) { free(s->mem); s->mem = NULL; return 0; }
    return 1;
}
static void src_close(Src *s)
{
    if (s->f) fclose(s->f);
    free(s->mem); free(s->buf);
    memset(s, 0, sizeof *s);
}
static int src_open(Src *s, const char *name, int whole)
{
    memset(s, 0, sizeof *s);
    if (!(s->f = fopen(asset_path(name), "rb"))) return 0;
    fseek(s->f, 0, SEEK_END); s->size = ftell(s->f); fseek(s->f, 0, SEEK_SET);
    if (s->size <= 0 || (whole && !src_whole(s))) { src_close(s); return 0; }
    return 1;
}
static const u8 *src_at(Src *s, long off, long n)
{
    if (off < 0 || n < 0 || off + n > s->size) return NULL;
    if (s->mem) return s->mem + off;
    if (s->bn && off >= s->b0 && off + n <= s->b0 + s->bn) return s->buf + (off - s->b0);
    if (n > SRC_CAP || (!s->buf && !(s->buf = malloc(SRC_CAP)))) return NULL;
    long want = s->size - off < SRC_CAP ? s->size - off : SRC_CAP;
    s->bn = 0;
    if (fseek(s->f, off, SEEK_SET) || fread(s->buf, 1, want, s->f) != (size_t)want) return NULL;
    s->b0 = off; s->bn = want;
    return s->buf;
}
static u8 *src_take(Src *s) { u8 *b = s->mem; s->mem = NULL; return b; }   // the whole file, now the caller's
static Src *s_room_src;   // the file a room build reads (room_build's build functions take no arguments)
static int timg_src(TImg *im, Src *s, long off)   // the image's rows (im->w bytes each, from off) into its tiles
{
    for (int y = 0; y < im->h; y++) {
        const u8 *p = src_at(s, off + (long)y * im->w, im->w);
        if (!p) return 0;
        timg_rows(im, y, 1, p, im->w);
    }
    return 1;
}
static void img32_free(Img32 *im)
{
    for (int i = 0; i < im->nx * im->ny; i++) rg_tex_free(im->tex[i]);
    im->nx = im->ny = 0;
}
// the textures for a w x h image (1 = all made, else none kept)
static int img32_alloc(Img32 *im, int w, int h)
{
    img32_free(im);
    im->w = w; im->h = h;
    int nx = p2_split(w, im->xs, im->ws, 8), ny = p2_split(h, im->ys, im->hs, 8);
    if (nx < 0 || ny < 0 || !rg_active()) return 0;
    for (int i = 0; i < nx * ny; i++) {
        int tx = i % nx, ty = i / nx, lw = 3, lh = 3;
        while ((1 << lw) < im->ws[tx]) lw++;
        while ((1 << lh) < im->hs[ty]) lh++;
        int t = rg_tex_new32(lw, lh);
        if (t < 0) { im->nx = i; im->ny = 1; img32_free(im); return 0; }   // frees the ones made so far
        im->tex[i] = (short)t;
    }
    im->nx = nx; im->ny = ny;
    return 1;
}
// the pixels: w x h ARGB words at off in s, row by row. fmt: 0 = the pixels' own alpha, 1 = any alpha = opaque,
// 2 = all opaque, 3 = as 1, blended 150/256 toward white (hit flash)
static int img32_fill(Img32 *im, Src *s, long off, int fmt)
{
    int w = im->w, h = im->h, nx = im->nx, ny = im->ny;
    static u32 row[1024];
    for (int y = 0, ty = 0; y < h; y++) {
        const u8 *src = src_at(s, off + (long)y * w * 4, (long)w * 4);
        if (!src) return 0;
        while (ty + 1 < ny && y >= im->ys[ty + 1]) ty++;
        for (int tx = 0; tx < nx; tx++) {
            int n = 0;
            for (int i = 0; i < im->ws[tx]; i++) {
                int x = im->xs[tx] + i; if (x >= w) break;
                u32 c, a; memcpy(&c, src + (size_t)x * 4, 4); a = c >> 24;
                if (fmt == 2) c |= 0xFF000000u;
                else if (fmt) {
                    if (!a) c = 0;
                    else {
                        c &= 0xFFFFFF;
                        if (fmt == 3) c = blend(c, RGB(255, 255, 255), 150);
                        c |= 0xFF000000u;
                    }
                }
                row[n++] = c;
            }
            rg_tex_put32(im->tex[ty * nx + tx], 0, y - im->ys[ty], row, n);
        }
    }
    return 1;
}
// the region [ix0, ix1) x [iy0, iy1) with image pixel (ix, iy) at screen (ix + dx, iy + dy)
static void img32_region(const Img32 *im, int blend, int dx, int dy, int ix0, int iy0, int ix1, int iy1, u32 c)
{
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > im->w) ix1 = im->w;
    if (iy1 > im->h) iy1 = im->h;
    for (int ty = 0; ty < im->ny; ty++) {
        int b0 = im->ys[ty], y0 = iy0 > b0 ? iy0 : b0, y1 = iy1 < b0 + im->hs[ty] ? iy1 : b0 + im->hs[ty];
        if (y1 <= y0) continue;
        for (int tx = 0; tx < im->nx; tx++) {
            int a0 = im->xs[tx], x0 = ix0 > a0 ? ix0 : a0, x1 = ix1 < a0 + im->ws[tx] ? ix1 : a0 + im->ws[tx];
            if (x1 <= x0) continue;
            rg_pquad(im->tex[ty * im->nx + tx], -1, blend, (float)(x0 + dx + OX), (float)(y0 + dy), (float)(x1 + dx + OX), (float)(y1 + dy),
                     (float)(x0 - a0), (float)(y0 - b0), (float)(x1 - a0), (float)(y1 - b0), c);
        }
    }
}
static void img32_draw(const Img32 *im, int x, int y, u32 c) { img32_region(im, RG_ALPHA, x, y, 0, 0, im->w, im->h, c); }
// a palette slot for a small hand-made palette (n entries, the rest transparent)
static int small_pal(const char *tag, const u32 *argb, int n)
{
    uint64_t key = rg_key(rg_key(0, "spal", 4), tag, (int)strlen(tag));
    key = rg_key(key, argb, n * 4);
    int s = rg_pal(key, NULL);
    if (s < 0) { u32 e[256] = { 0 }; memcpy(e, argb, n * 4); s = rg_pal(key, e); }
    return s;
}
// a screen rectangle textured by a repeating texture: texel (u, v) = (x * su + ou, y * sv + ov), repeating every tw x th
// texels (tile cells, so the texture's clamp never shows); su, sv > 0
static void wrap_rect(int tex, int pal, int blend, float x0, float y0, float x1, float y1, float su, float ou, float sv, float ov, int tw, int th, u32 c)
{
    if (x1 <= x0 || y1 <= y0) return;
    int cx0 = (int)floorf((x0 * su + ou) / tw), cx1 = (int)floorf((x1 * su + ou - 0.001f) / tw);
    int cy0 = (int)floorf((y0 * sv + ov) / th), cy1 = (int)floorf((y1 * sv + ov - 0.001f) / th);
    for (int cy = cy0; cy <= cy1; cy++) {
        float ya = (cy * th - ov) / sv, yb = ((cy + 1) * th - ov) / sv;
        if (ya < y0) ya = y0;
        if (yb > y1) yb = y1;
        if (yb <= ya) continue;
        for (int cx = cx0; cx <= cx1; cx++) {
            float xa = (cx * tw - ou) / su, xb = ((cx + 1) * tw - ou) / su;
            if (xa < x0) xa = x0;
            if (xb > x1) xb = x1;
            if (xb <= xa) continue;
            rg_pquad(tex, pal, blend, xa + OX, ya, xb + OX, yb, xa * su + ou - cx * tw, ya * sv + ov - cy * th, xb * su + ou - cx * tw, yb * sv + ov - cy * th, c);
        }
    }
}
// convex polygons (Falz's oval floor: shade bands, the faces' ring, the night crossfade)
typedef struct { float x, y; } P2;
#define PMAX 80
static int pclip_half(const P2 *in, int n, P2 *out, float a, float b, float d)   // keeps a x + b y >= d
{
    int m = 0;
    for (int i = 0; i < n; i++) {
        const P2 *p = &in[i], *q = &in[i + 1 < n ? i + 1 : 0];
        float dp = a * p->x + b * p->y - d, dq = a * q->x + b * q->y - d;
        if (dp >= 0 && m < PMAX) out[m++] = *p;
        if ((dp >= 0) != (dq >= 0) && m < PMAX) { float t = dp / (dp - dq); out[m++] = (P2){ p->x + (q->x - p->x) * t, p->y + (q->y - p->y) * t }; }
    }
    return m;
}
static int pclip_rect(P2 *p, int n, float x0, float y0, float x1, float y1)
{
    P2 t[PMAX];
    n = pclip_half(p, n, t, 1, 0, x0); n = pclip_half(t, n, p, -1, 0, -x1);
    n = pclip_half(p, n, t, 0, 1, y0); n = pclip_half(t, n, p, 0, -1, -y1);
    return n;
}
static int pclip_poly(P2 *p, int n, const P2 *c, int cn)   // by a convex polygon (either winding)
{
    float area = 0;
    for (int i = 0; i < cn; i++) { const P2 *a = &c[i], *b = &c[i + 1 < cn ? i + 1 : 0]; area += a->x * b->y - b->x * a->y; }
    float s = area > 0 ? 1.0f : -1.0f;
    P2 t[PMAX];
    for (int i = 0; i < cn && n >= 3; i++) {
        const P2 *a = &c[i], *b = &c[i + 1 < cn ? i + 1 : 0];
        float A = -(b->y - a->y) * s, B = (b->x - a->x) * s;
        n = pclip_half(p, n, t, A, B, A * a->x + B * a->y);
        memcpy(p, t, sizeof(P2) * n);
    }
    return n;
}
// a fan of triangles; tex < 0 = untextured
static void pfan(int tex, int pal, int blend, const P2 *p, int n, float su, float ou, float sv, float ov, u32 c)
{
    RgVert v[(PMAX - 2) * 3]; int k = 0;
    for (int i = 1; i + 1 < n; i++) {
        const P2 *q[3] = { &p[0], &p[i], &p[i + 1] };
        for (int j = 0; j < 3; j++) v[k++] = (RgVert){ q[j]->x + OX, q[j]->y, q[j]->x * su + ou, q[j]->y * sv + ov, c };
    }
    if (tex >= 0) rg_ptris(tex, pal, blend, v, k);
    else for (int i = 0; i < k; i += 3) rg_tri(blend, v[i].x, v[i].y, v[i + 1].x, v[i + 1].y, v[i + 2].x, v[i + 2].y, c);
}
// a convex polygon textured through cells of tw x th texels: texel (x * su + ou, y * sv + ov); cell (cx, cy) is texture
// cell_tex(ctx, cx, cy) (< 0 = skip), which a tiled image or a repeating texture answers
typedef int (*CellTex)(const void *ctx, int cx, int cy);
static int cell_timg(const void *ctx, int cx, int cy)
{
    const TImg *im = (const TImg *)ctx;
    return cx >= 0 && cy >= 0 && cx < im->nx && cy < im->ny ? im->tex[cy * im->nx + cx] : -1;
}
static int cell_wrap(const void *ctx, int cx, int cy) { (void)cx; (void)cy; return *(const int *)ctx; }
static void pcells(const P2 *poly, int n, float su, float ou, float sv, float ov, int tw, int th, CellTex tf, const void *ctx, int pal, int blend, u32 c)
{
    if (n < 3) return;
    float x0 = poly[0].x, x1 = x0, y0 = poly[0].y, y1 = y0;
    for (int i = 1; i < n; i++) { x0 = MINF(x0, poly[i].x); x1 = MAXF(x1, poly[i].x); y0 = MINF(y0, poly[i].y); y1 = MAXF(y1, poly[i].y); }
    int cx0 = (int)floorf((x0 * su + ou) / tw), cx1 = (int)floorf((x1 * su + ou) / tw);
    int cy0 = (int)floorf((y0 * sv + ov) / th), cy1 = (int)floorf((y1 * sv + ov) / th);
    for (int cy = cy0; cy <= cy1; cy++) for (int cx = cx0; cx <= cx1; cx++) {
        int tex = tf(ctx, cx, cy); if (tex < 0) continue;
        P2 q[PMAX]; memcpy(q, poly, sizeof(P2) * n);
        int m = pclip_rect(q, n, (cx * tw - ou) / su, (cy * th - ov) / sv, ((cx + 1) * tw - ou) / su, ((cy + 1) * th - ov) / sv);
        if (m >= 3) pfan(tex, pal, blend, q, m, su, ou - cx * tw, sv, ov - cy * th, c);
    }
}
static int ell_poly(P2 *o, float cx, float cy, float rx, float ry, int n)
{
    for (int i = 0; i < n; i++) { float a = i * (6.2831853f / n); o[i] = (P2){ cx + rx * cosf(a), cy + ry * sinf(a) }; }
    return n;
}

static u8 *s_map_file;
static int s_map_cell, s_map_G, s_map_np, s_map_area = -1;
static const u8 *s_map_px, *s_map_grid, *s_map_props, *s_map_wall;
static u32 s_map_pal[256];
static TImg s_map_ti;   // GPU drawing on: the map's pixels live here (streamed from the file), s_map_px stays NULL
static int s_map_ult;
void map_load(int area)
{
    if (area == s_map_area && s_map_file && s_map_ult == s_gfx_ult) return;
    free(s_map_file); s_map_file = NULL; timg_free(&s_map_ti);
    s_map_T = s_map_cell = s_map_G = s_map_np = 0; s_map_px = s_map_grid = s_map_props = s_map_wall = NULL; s_map_area = area;
    const char *mn = area == AREA_RUINS ? "ruins_map" : area == AREA_MINE ? "mine_map" : area == AREA_CAVE ? "cave_map" : "forest_map";
    char nm[32]; FILE *f = NULL;
    if (s_gfx_ult) { snprintf(nm, sizeof nm, "%s_u.dat", mn); f = fopen(asset_path(nm), "rb"); }   // Ultimate look (tools/ultbg.js / ULT=1 bakes)
    if (!f) { snprintf(nm, sizeof nm, "%s.dat", mn); f = fopen(asset_path(nm), "rb"); }
    s_map_ult = s_gfx_ult;
    if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    u8 hdr[16 + 768];
    if (n > (long)sizeof hdr && fread(hdr, 1, sizeof hdr, f) == sizeof hdr && !memcmp(hdr, "RSM1", 4)) {
        u32 T = *(u32 *)(hdr + 4), cell = *(u32 *)(hdr + 8), np = *(u32 *)(hdr + 12);
        u32 G = cell ? T / cell : 0;
        long px_end = (long)sizeof hdr + (long)T * T, tail = n - px_end;
        if (T && G && T <= 4096 && tail >= (long)G * G + (long)np * 6) {
            // GPU: the pixels go straight into tiles, 256 rows at a time; only header + palette + the tail (path grid,
            // props, walls) stay in s_map_file. CPU (or no GPU memory): the whole file as before.
            u8 *band = NULL;
            if (timg_alloc(&s_map_ti, (int)T, (int)T) && (band = malloc((size_t)TI_SZ * T)) != NULL) {
                int ok = 1;
                for (u32 y = 0; y < T && ok; y += TI_SZ) {
                    int rows = T - y < TI_SZ ? (int)(T - y) : TI_SZ;
                    if (fread(band, 1, (size_t)rows * T, f) != (size_t)rows * T) ok = 0;
                    else timg_rows(&s_map_ti, (int)y, rows, band, (int)T);
                }
                free(band);
                s_map_file = ok ? malloc(sizeof hdr + tail) : NULL;
                if (s_map_file) { memcpy(s_map_file, hdr, sizeof hdr); if (fread(s_map_file + sizeof hdr, 1, tail, f) != (size_t)tail) ok = 0; }
                if (!ok || !s_map_file) { free(s_map_file); s_map_file = NULL; timg_free(&s_map_ti); }
            } else timg_free(&s_map_ti);
            if (!s_map_file) {   // CPU route
                fseek(f, 0, SEEK_SET);
                s_map_file = (u8 *)malloc(n);
                if (s_map_file && fread(s_map_file, 1, n, f) != (size_t)n) { free(s_map_file); s_map_file = NULL; }
            }
            if (s_map_file) {
                const u8 *p = s_map_file + 16;
                long base = s_map_ti.tex ? (long)sizeof hdr + (long)G * G + (long)np * 6 : px_end + (long)G * G + (long)np * 6;
                long fl = s_map_ti.tex ? (long)sizeof hdr + tail : n;
                int has_walls = base + 4 + (long)G * G <= fl && !memcmp(s_map_file + base, "RSW1", 4);   // walled maps are baked graded
                int calm = area == AREA_RUINS && ruins_look() == 2; float mean = 0;   // calm: look 2
                if (calm) for (int i = 0; i < 256; i++) mean += (p[i * 3] * 3 + p[i * 3 + 1] * 6 + p[i * 3 + 2]) / 2560.0f;
                for (int i = 0; i < 256; i++) {
                    int r = p[i * 3], gg = p[i * 3 + 1], b = p[i * 3 + 2];
                    if (calm) {
                        r = (int)((mean + (r - mean) * RUINS_FLOOR_CONTRAST) * RUINS_FLOOR_BRIGHT + 0.5f);
                        gg = (int)((mean + (gg - mean) * RUINS_FLOOR_CONTRAST) * RUINS_FLOOR_BRIGHT + 0.5f);
                        b = (int)((mean + (b - mean) * RUINS_FLOOR_CONTRAST) * RUINS_FLOOR_BRIGHT + 0.5f);
                    }
                    int l = (r * 3 + gg * 6 + b) / 10;
                    if (area == AREA_CAVE || has_walls) s_map_pal[i] = RGB(r, gg, b);   // baked at its final look (cavemap.js, forestmap2.js)
                    else s_map_pal[i] = RGB((r * 7 + l * 3) / 10 * 3 / 4, (gg * 7 + l * 3) / 10 * 3 / 4, (b * 7 + l * 3) / 10 * 3 / 4);   // calmed like the old tile: 30% toward grey, 25% darker
                }
                s_map_px = s_map_ti.tex ? NULL : p + 768;
                s_map_grid = s_map_file + (s_map_ti.tex ? (long)sizeof hdr : px_end); s_map_props = s_map_grid + G * G;
                s_map_T = (int)T; s_map_cell = (int)cell; s_map_G = (int)G; s_map_np = (int)np;
                if (has_walls) s_map_wall = s_map_file + base + 4;
            }
        }
    }
#ifndef NXDK
    if (s_map_ti.tex && s_map_T && getenv("RS_GPUCMP")) {   // dev (GPU checks): the pixels on the CPU too, for the CPU redraw
        static u8 *cmp; free(cmp); cmp = malloc(n);
        fseek(f, 0, SEEK_SET);
        if (cmp && fread(cmp, 1, n, f) == (size_t)n) s_map_px = cmp + 16 + 768;
    }
#endif
    fclose(f);
#ifndef NXDK
    fprintf(stderr, "map: area %d, %d px tile, %d props%s%s\n", area, s_map_T, s_map_np, s_map_wall ? ", walls" : "", s_map_ti.tex ? ", on the GPU" : "");
#endif
}
// 1 = the run's ground can be drawn on the GPU (game_draw then puts the whole world on the GPU, else holds it on the CPU)
int gfx_ground_gpu(void) { return rg_active() && s_map_ti.tex != NULL; }

int map_tile(void) { return s_map_T; }
static inline int map_wrap(int v) { v %= s_map_T; return v < 0 ? v + s_map_T : v; }
int map_path_dist(float x, float y)
{
    if (!s_map_T) return 9999;
    int cx = map_wrap((int)floorf(x)) / s_map_cell, cy = map_wrap((int)floorf(y)) / s_map_cell;
    return s_map_grid[cy * s_map_G + cx] * 2;
}
int map_prop_count(void) { return s_map_np; }
int map_has_walls(void) { return s_map_wall != NULL; }
int map_wall_dist(float x, float y)
{
    if (!s_map_wall) return 9999;
    int cx = map_wrap((int)floorf(x)) / s_map_cell, cy = map_wrap((int)floorf(y)) / s_map_cell;
    return s_map_wall[cy * s_map_G + cx] * 2;
}
// smooth distance to rock (bilinear over the cell centres) and its gradient (points away from rock)
float map_wall_field(float x, float y, float *gx, float *gy)
{
    if (!s_map_wall) { if (gx) *gx = *gy = 0; return 9999; }
    float c = (float)s_map_cell, fx = x / c - 0.5f, fy = y / c - 0.5f;
    int x0 = (int)fx, y0 = (int)fy; if ((float)x0 > fx) x0--; if ((float)y0 > fy) y0--;   // floorf, without the call
    float tx = fx - x0, ty = fy - y0;
    // the four cells round the point, each axis wrapped once (0.9.9.2: it was 16 divisions a call, hundreds of calls a frame)
    int G = s_map_G, xa = x0 % G, ya = y0 % G; if (xa < 0) xa += G; if (ya < 0) ya += G;
    int xb = xa + 1 < G ? xa + 1 : 0; const u8 *ra = s_map_wall + ya * G, *rb = ya + 1 < G ? ra + G : s_map_wall;
    float a = (float)ra[xa] * 2, b = (float)ra[xb] * 2, cc = (float)rb[xa] * 2, d = (float)rb[xb] * 2;
    if (gx) { *gx = ((b - a) * (1 - ty) + (d - cc) * ty) / c; *gy = ((cc - a) * (1 - tx) + (d - b) * tx) / c; }
    return (a * (1 - tx) + b * tx) * (1 - ty) + (cc * (1 - tx) + d * tx) * ty;
}
int map_grid_n(void) { return s_map_G; }
int map_cell(void) { return s_map_cell; }
int map_wall_cell(int cx, int cy)   // wrapped cell coordinates
{
    if (!s_map_wall) return 255;
    int G = s_map_G; cx %= G; if (cx < 0) cx += G; cy %= G; if (cy < 0) cy += G;
    return s_map_wall[cy * G + cx] * 2;
}
// out[i] = 1 when cell (cx0 + i, cy) is at least thr px from rock (= map_wall_cell >= thr), i < n; wraps once per row
void map_open_row(int cx0, int cy, int n, int thr, unsigned char *out)
{
    if (!s_map_wall) { memset(out, 1, n); return; }
    int G = s_map_G, cx = cx0 % G; if (cx < 0) cx += G;
    cy %= G; if (cy < 0) cy += G;
    const u8 *row = s_map_wall + cy * G;
    for (int i = 0; i < n; i++) { out[i] = row[cx] * 2 >= thr; if (++cx == G) cx = 0; }
}
void map_prop(int i, int *kind, int *x, int *y)
{
    const u8 *p = s_map_props + i * 6;
    *kind = p[0] | (p[1] << 8); *x = p[2] | (p[3] << 8); *y = p[4] | (p[5] << 8);
}

// ------------------------------------------------------------------ icons (assets/icons.dat, tools/icons.js)
// Straight ARGB8888 images: PSO palette hexes for techniques/traps, tekker pictures for weapons, pictograms for units.
typedef struct { char name[16]; u16 w, h; u32 off; } IconRec;
static u8 *s_icon_file;
static int s_nicons;
static const IconRec *s_icons;
static void load_icons(void)
{
    FILE *f = fopen(asset_path("icons.dat"), "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    s_icon_file = (u8 *)malloc(n);
    if (s_icon_file && n > 8 && fread(s_icon_file, 1, n, f) == (size_t)n && !memcmp(s_icon_file, "RSI1", 4)) {
        u32 cnt = *(u32 *)(s_icon_file + 4);
        if (8 + cnt * sizeof(IconRec) <= (u32)n) {
            s_icons = (const IconRec *)(s_icon_file + 8);
            int ok = 1;
            for (u32 i = 0; i < cnt; i++) if (s_icons[i].off + (u32)s_icons[i].w * s_icons[i].h * 4 > (u32)n) ok = 0;
            if (ok) s_nicons = (int)cnt;
        }
    }
    fclose(f);
#ifndef NXDK
    fprintf(stderr, "icons: %d\n", s_nicons);
#endif
}

int gfx_icon_id(const char *name)
{
    for (int i = 0; i < s_nicons; i++) if (!strncmp(s_icons[i].name, name, 16)) return i;
    return -1;
}

int gfx_icon_size(int id, int *w, int *h)
{
    if (id < 0 || id >= s_nicons) return 0;
    *w = s_icons[id].w; *h = s_icons[id].h;
    return 1;
}

// (cx, cy) = centre; alpha 0..256 fades the whole icon
void gfx_icon(int id, int cx, int cy, int alpha)
{
    if (id < 0 || id >= s_nicons) return;
    const IconRec *r = &s_icons[id];
    const u32 *src = (const u32 *)(s_icon_file + r->off);
    int x = cx - r->w / 2, y = cy - r->h / 2;
    if (GPU_ON) {   // the icon's ARGB pixels as a stamp, faded by vertex alpha
        RgStamp st; u32 *px; int sd;
        int got = rg_stamp(rg_key(rg_key(0, "icon", 4), &id, sizeof id), r->w, r->h, &st, &px, &sd);
        if (got == 0) for (int j = 0; j < r->h; j++) memcpy(px + j * sd, src + j * r->w, r->w * 4);
        if (got >= 0 && alpha > 0) rg_stamp_draw(&st, RG_ALPHA, x + OX, y, 1, ga(alpha) | 0xFFFFFF, ga(alpha) | 0xFFFFFF);
        return;
    }
    for (int j = 0; j < r->h; j++) {
        int yy = y + j; if (yy < 0 || yy >= SCREEN_H) continue;
        u32 *row = s_px + yy * s_pitch;
        for (int i = 0; i < r->w; i++) {
            int xx = x + i; if (xx < 0 || xx >= s_vw) continue;
            u32 c = src[j * r->w + i]; int a = (int)(c >> 24) * alpha >> 8;
            if (a <= 0) continue;
            row[xx] = a >= 255 ? (c & 0xFFFFFF) : blend(row[xx], c & 0xFFFFFF, a);
        }
    }
}

// filled triangle (pixel centres inside the edges; shared edges fill once)
void gfx_tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c)
{
    if (GPU_ON) { rg_tri(RG_ALPHA, x0 + OX, y0, x1 + OX, y1, x2 + OX, y2, 0xFF000000 | c); return; }
    if (y1 < y0) { float t = x0; x0 = x1; x1 = t; t = y0; y0 = y1; y1 = t; }
    if (y2 < y0) { float t = x0; x0 = x2; x2 = t; t = y0; y0 = y2; y2 = t; }
    if (y2 < y1) { float t = x1; x1 = x2; x2 = t; t = y1; y1 = y2; y2 = t; }
    int ya = (int)ceilf(y0 - 0.5f), yb = (int)ceilf(y2 - 0.5f);
    if (ya < 0) ya = 0;
    if (yb > SCREEN_H) yb = SCREEN_H;
    for (int y = ya; y < yb; y++) {
        float py = y + 0.5f;
        float xl = x0 + (x2 - x0) * (py - y0) / (y2 - y0 + 1e-6f);    // long edge
        float xr = py < y1 ? x0 + (x1 - x0) * (py - y0) / (y1 - y0 + 1e-6f) : x1 + (x2 - x1) * (py - y1) / (y2 - y1 + 1e-6f);
        if (xl > xr) { float t = xl; xl = xr; xr = t; }
        int xa = (int)ceilf(xl - 0.5f), xe = (int)ceilf(xr - 0.5f);
        if (xa < 0) xa = 0;
        if (xe > s_vw) xe = s_vw;
        u32 *row = s_px + y * s_pitch;
        for (int x = xa; x < xe; x++) row[x] = c;
    }
}

void gfx_frame(int x, int y, int w, int h, u32 c)
{
    gfx_rect(x, y, w, 1, c); gfx_rect(x, y + h - 1, w, 1, c);
    gfx_rect(x, y, 1, h, c); gfx_rect(x + w - 1, y, 1, h, c);
}

static inline void pset(int x, int y, u32 c)
{
    if (GPU_ON) { rg_rect(RG_ALPHA, x + OX, y, 1, 1, 0xFF000000 | c); return; }
    if ((unsigned)x < s_vw && (unsigned)y < SCREEN_H) s_px[y * s_pitch + x] = c;
}

void gfx_line(int x0, int y0, int x1, int y1, u32 c)
{
    if (x0 == x1 || y0 == y1) { gfx_rect(MINF(x0, x1), MINF(y0, y1), abs(x1 - x0) + 1, abs(y1 - y0) + 1, c); return; }   // straight: one rect, not one per pixel
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (int n = 0; n < 2000; n++) {
        pset(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

// GPU: a shape made of 1-px rows becomes one cached stamp (white where the rows are), tinted by the vertex colour:
// the same pixels for 4 vertices instead of 4 per row (2026-12-19, draw budget). -1 = no stamp: draw the rows.
static int row_stamp(const char *tag, int a, int b, int w, int h, RgStamp *st, u32 **px, int *sd)
{
    if (!GPU_ON || w > 129 || h > 129) return -1;
    return rg_stamp(rg_key(rg_key(0, tag, (int)strlen(tag)), (int[2]){ a, b }, 8), w, h, st, px, sd);
}
static void row_fill(u32 *px, int sd, int x0, int y, int w) { u32 *r = px + y * sd; for (int x = 0; x < w; x++) r[x0 + x] = 0xFFFFFFFF; }
void gfx_circle(int cx, int cy, int r, u32 c)
{
    RgStamp st; u32 *px; int sd, got = r >= 1 ? row_stamp("circ", r, 0, 2 * r + 1, 2 * r + 1, &st, &px, &sd) : -1;
    if (got >= 0) {
        if (got == 0) {
            for (int y = 0; y < 2 * r + 1; y++) memset(px + y * sd, 0, (2 * r + 1) * 4);
            for (int y = -r; y <= r; y++) { int w = (int)sqrtf((float)(r * r - y * y)); row_fill(px, sd, r - w, y + r, 2 * w + 1); }
        }
        rg_stamp_draw(&st, RG_ALPHA, cx - r + OX, cy - r, 1, 0xFF000000 | c, 0xFF000000 | c);
        return;
    }
    for (int y = -r; y <= r; y++) {
        int w = (int)sqrtf((float)(r * r - y * y));
        gfx_rect(cx - w, cy + y, 2 * w + 1, 1, c);
    }
}

// the EXP photon chip: an outline diamond (r + 1), the fill diamond (r), a white highlight down the upper half. GPU: one
// cached full-colour stamp per size and colour pair (was ~25 row rects = ~100 vertices a chip, the biggest share of a
// late run's floor)
void gfx_chip(int cx, int cy, int r, u32 fill, u32 outline)
{
    int R = r + 1, n = 2 * R + 1;
    RgStamp st; u32 *px; int sd, got = -1;
    if (GPU_ON && r >= 0 && r <= 32) got = rg_stamp(rg_key(rg_key(rg_key(rg_key(0, "chip", 4), &fill, 4), &outline, 4), &r, 4), n, n, &st, &px, &sd);
    if (got >= 0) {
        if (got == 0) {
            for (int y = 0; y < n; y++) memset(px + y * sd, 0, n * 4);
            for (int k = -R; k <= R; k++) { int w = R - abs(k); u32 *row = px + (k + R) * sd; for (int x = -w; x <= w; x++) row[R + x] = 0xFF000000 | outline; }
            for (int k = -r; k <= r; k++) { int w = r - abs(k); u32 *row = px + (k + R) * sd; for (int x = -w; x <= w; x++) row[R + x] = 0xFF000000 | fill; }
            for (int y = -r + 1; y < 0; y++) px[(y + R) * sd + R - 1] = 0xFFFFFFFF;
        }
        rg_stamp_draw(&st, RG_ALPHA, cx - R + OX, cy - R, 1, 0xFFFFFFFF, 0xFFFFFFFF);
        return;
    }
    for (int k = -R; k <= R; k++) { int w = R - abs(k); gfx_rect(cx - w, cy + k, 2 * w + 1, 1, outline); }
    for (int k = -r; k <= r; k++) { int w = r - abs(k); gfx_rect(cx - w, cy + k, 2 * w + 1, 1, fill); }
    gfx_rect(cx - 1, cy - r + 1, 1, r - 1, RGB(255, 255, 255));
}
// detail governor (see common.h). The level only moves on run frames; the thresholds sit far apart (70% / 45%) and the way
// down waits 2 s, so a fight on the edge holds one level instead of flickering between two.
#define DET_UP_PCT 70
#define DET_DOWN_PCT 45
#define DET_UP_FRAMES 2
#define DET_DOWN_SECS 2.0f
static int s_det = 0, s_det_fixed = -2, s_det_heavy;
static float s_det_calm;
static int s_det_frames[4];   // run frames spent at each level (RS_VSTAT, tools/vstress.sh)
int gfx_detail(void) { return s_det; }
void gfx_detail_update(int world_used, int world_budget, int dropped, int missed_vblank, float dt)
{
    if (s_det_fixed == -2) { const char *e = getenv("RS_DETAIL"); s_det_fixed = e ? CLAMP(atoi(e), 0, 3) : -1; if (e) s_det = s_det_fixed; }   // PC dev: a fixed level
    if (world_used <= 0 || world_budget <= 0) return;   // menus, level-up, red box, pause: hold the level and the timers
    if (s_det_fixed < 0) {
        int heavy = dropped > 0 || world_used * 100 > world_budget * DET_UP_PCT
                 || (missed_vblank && world_used * 100 >= world_budget * DET_DOWN_PCT);   // (a slow frame in a light scene isn't the drawing: xemu pacing)
        int calm = !heavy && world_used * 100 < world_budget * DET_DOWN_PCT;
        if (heavy) { s_det_calm = 0; if (++s_det_heavy >= DET_UP_FRAMES) { s_det_heavy = 0; if (s_det < 3) s_det++; } }
        else s_det_heavy = 0;
        if (calm) { s_det_calm += dt; if (s_det_calm >= DET_DOWN_SECS - 0.001f) { s_det_calm = 0; if (s_det > 0) s_det--; } }
        else if (!heavy) s_det_calm = 0;
    }
    s_det_frames[s_det]++;
    static int vs = -1; if (vs < 0) vs = getenv("RS_VSTAT") != NULL;
    if (vs && s_det_frames[0] + s_det_frames[1] + s_det_frames[2] + s_det_frames[3] >= 600) {
        fprintf(stderr, "vstat detail L0 %d L1 %d L2 %d L3 %d\n", s_det_frames[0], s_det_frames[1], s_det_frames[2], s_det_frames[3]);
        memset(s_det_frames, 0, sizeof s_det_frames);
    }
}
void gfx_ring(int cx, int cy, int r, int thick, u32 c)
{
    int ri = r - thick; if (ri < 0) ri = 0;
    RgStamp st; u32 *px; int sd, got = r >= 1 ? row_stamp("ring", r, ri, 2 * r + 1, 2 * r + 1, &st, &px, &sd) : -1;
    if (got >= 0) {
        if (got == 0) {
            for (int y = 0; y < 2 * r + 1; y++) memset(px + y * sd, 0, (2 * r + 1) * 4);
            for (int y = -r; y <= r; y++) {
                int wo = (int)sqrtf((float)(r * r - y * y));
                int wi = (y * y < ri * ri) ? (int)sqrtf((float)(ri * ri - y * y)) : -1;
                if (wi < 0) row_fill(px, sd, r - wo, y + r, 2 * wo + 1);
                else { row_fill(px, sd, r - wo, y + r, wo - wi); row_fill(px, sd, r + wi + 1, y + r, wo - wi); }
            }
        }
        rg_stamp_draw(&st, RG_ALPHA, cx - r + OX, cy - r, 1, 0xFF000000 | c, 0xFF000000 | c);
        return;
    }
    for (int y = -r; y <= r; y++) {
        int wo = (int)sqrtf((float)(r * r - y * y));
        int wi = (y * y < ri * ri) ? (int)sqrtf((float)(ri * ri - y * y)) : -1;
        if (wi < 0) gfx_rect(cx - wo, cy + y, 2 * wo + 1, 1, c);
        else { gfx_rect(cx - wo, cy + y, wo - wi, 1, c); gfx_rect(cx + wi + 1, cy + y, wo - wi, 1, c); }
    }
}

void gfx_ellipse_blend(int cx, int cy, int rx, int ry, u32 c, int alpha)
{
    if (ry <= 0) return;
    if (GPU_ON && rx >= 0 && rx <= 72 && ry <= 48) {   // shadows, smoke, a round warning's pool (up to 70 x 45): the exact row spans as a white stamp, one tinted quad
        if (alpha <= 0) return;                         // (was 2 * ry + 1 rects: ~11K of a late crowd's 16K vertices)
        int sw = 2 * rx + 1, sh = 2 * ry + 1;
        RgStamp st; u32 *px; int sd;
        int got = rg_stamp(rg_key(rg_key(0, "ellip", 5), (int[2]){ rx, ry }, 8), sw, sh, &st, &px, &sd);
        if (got >= 0) {
            if (got == 0) for (int y = -ry; y <= ry; y++) {
                float t = 1.0f - (float)(y * y) / (float)(ry * ry);
                int w = (int)(rx * sqrtf(t));
                u32 *row = px + (y + ry) * sd;
                for (int x = 0; x < sw; x++) row[x] = (x >= rx - w && x <= rx + w) ? 0xFFFFFFFF : 0;
            }
            u32 cc = ga(alpha) | (c & 0xFFFFFF);
            rg_stamp_draw(&st, RG_ALPHA, cx - rx + OX, cy - ry, 1, cc, cc);
            return;
        }
    }
    for (int y = -ry; y <= ry; y++) {
        float t = 1.0f - (float)(y * y) / (float)(ry * ry);
        int w = (int)(rx * sqrtf(t));
        gfx_rect_blend(cx - w, cy + y, 2 * w + 1, 1, c, alpha);
    }
}

// ------------------------------------------------------------------ PSO-style UI
// PSO's windows: translucent navy with a top-lit gradient, fine scanlines, cut corners and a thin
// light-blue rim; the cursor is a glowing blue bar; buttons use the Xbox pad colors.
#define CUT 5
static int cut_inset(int i, int h) { int k = i < CUT ? CUT - i : i >= h - CUT ? CUT - (h - 1 - i) : 0; return k; }

// PSO window fill (user 2026-12-09): a vertical gradient, scanlines (every other row darker) and a shadowy
// vignette that deepens toward the window's edges, blended over the screen. inset(i) = row i's left/right inset
// (cut corners, round caps). Per pixel, but only over the window.
#if CFG_UI_TEAL
#define UI_TOP RGB(20, 78, 86)
#define UI_BOT RGB(5, 28, 34)
#define UI_RIM RGB(70, 196, 214)
#define UI_HI RGB(180, 245, 250)
#define UI_SHEEN RGB(120, 230, 240)
#else
#define UI_TOP RGB(16, 50, 104)
#define UI_BOT RGB(4, 14, 38)
#define UI_RIM RGB(96, 168, 236)
#define UI_HI RGB(190, 230, 255)
#define UI_SHEEN RGB(120, 190, 255)
#endif
static void panel_fill(int x, int y, int w, int h, int alpha, int (*inset)(int, int))
{
    if (w <= 2 || h <= 2) return;
    int tr = (UI_TOP >> 16) & 255, tg = (UI_TOP >> 8) & 255, tb = UI_TOP & 255;
    int br = (UI_BOT >> 16) & 255, bg = (UI_BOT >> 8) & 255, bb = UI_BOT & 255;
    int ev = h < 40 ? h / 3 : w < 40 ? w / 3 : 16;        // vignette depth in px
    if (ev < 2) ev = 2;
    if (GPU_ON && w * h <= 40000) {   // GPU, HUD-sized panels: the whole panel (the CPU's own colours + alpha) as one stamp
        RgStamp st; u32 *px; int sd;
        int got = rg_stamp(rg_key(rg_key(0, "panelw", 6), (int[3]){ w, h, alpha }, 12) ^ (uint64_t)(uintptr_t)inset, w, h, &st, &px, &sd);
        if (got >= 0) {
            if (got == 0) for (int i = 0; i < h; i++) {
                int t = i * 256 / (h - 1), k = inset(i, h);
                int r = tr + (br - tr) * t / 256, gg = tg + (bg - tg) * t / 256, b = tb + (bb - tb) * t / 256;
                int sl = (i & 1) ? 256 - CFG_UI_SCANLINE : 256;
                int dy = i < h - 1 - i ? i : h - 1 - i, vy = dy >= ev ? 0 : (ev - dy) * 256 / ev;
                u32 *row = px + i * sd;
                for (int xx = 0; xx < w; xx++) {
                    if (xx < k || xx >= w - k) { row[xx] = 0; continue; }
                    int dx = xx - k < w - k - 1 - xx ? xx - k : w - k - 1 - xx;
                    int vx = dx >= ev ? 0 : (ev - dx) * 256 / ev;
                    int v = vx > vy ? vx : vy; v = v * v >> 8;
                    int sh = sl * (256 - (CFG_UI_VIGNETTE * v >> 8)) >> 8, a = alpha + ((255 - alpha) * v >> 9);
                    row[xx] = (u32)MINF(255, a) << 24 | RGB(r * sh >> 8, gg * sh >> 8, b * sh >> 8);
                }
            }
            rg_stamp_draw(&st, RG_ALPHA, x + OX, y, 1, 0xFFFFFFFF, 0xFFFFFFFF);
            return;
        }
    }
    if (GPU_ON) {
        // GPU: per row, a plain fill in the middle and the edge shading at both ends from a small stamp: texel
        // (dx, r) = the shade factor (grey) and alpha for edge distance dx in top/bottom row r (r = ev: mid rows)
        RgStamp st; u32 *px; int sd;
        int got = rg_stamp(rg_key(rg_key(0, "panel", 5), (int[2]){ ev, alpha }, 8), ev, ev + 1, &st, &px, &sd);
        if (got < 0) return;
        if (got == 0) for (int r = 0; r <= ev; r++) for (int dx = 0; dx < ev; dx++) {
            int vy = r >= ev ? 0 : (ev - r) * 256 / ev, vx = (ev - dx) * 256 / ev;
            int v = vx > vy ? vx : vy; v = v * v >> 8;
            int g = (256 - (CFG_UI_VIGNETTE * v >> 8)) * 255 >> 8, a = alpha + ((255 - alpha) * v >> 9);
            px[r * sd + dx] = (u32)MINF(255, a) << 24 | (u32)g << 16 | (u32)g << 8 | (u32)g;
        }
        for (int i = 0; i < h; i++) {
            int t = i * 256 / (h - 1), k = inset(i, h);
            int r = tr + (br - tr) * t / 256, gg = tg + (bg - tg) * t / 256, b = tb + (bb - tb) * t / 256;
            int sl = (i & 1) ? 256 - CFG_UI_SCANLINE : 256;
            int dy = i < h - 1 - i ? i : h - 1 - i, vy = dy >= ev ? 0 : (ev - dy) * 256 / ev, srow = dy >= ev ? ev : dy;
            int x0 = x + k + OX, x1 = x + w - k + OX, W = x1 - x0;
            if (W <= 0) continue;
            int L = MINF(ev, (W + 1) / 2), R = MINF(ev, W / 2);
            u32 rowc = 0xFF000000 | RGB(r * sl >> 8, gg * sl >> 8, b * sl >> 8);
            float v0 = (float)(st.y + srow), v1 = v0 + 1;
            rg_quad(st.page, RG_ALPHA, (float)x0, (float)(y + i), (float)(x0 + L), (float)(y + i + 1), (float)st.x, v0, (float)(st.x + L), v1, rowc, rowc);
            rg_quad(st.page, RG_ALPHA, (float)(x1 - R), (float)(y + i), (float)x1, (float)(y + i + 1), (float)(st.x + R), v0, (float)st.x, v1, rowc, rowc);
            if (W > L + R) {
                int v = vy * vy >> 8, sh = sl * (256 - (CFG_UI_VIGNETTE * v >> 8)) >> 8, a = alpha + ((255 - alpha) * v >> 9);
                rg_rect(RG_ALPHA, x0 + L, y + i, W - L - R, 1, ga(a) | RGB(r * sh >> 8, gg * sh >> 8, b * sh >> 8));
            }
        }
        return;
    }
    for (int i = 0; i < h; i++) {
        int yy = y + i; if (yy < 0 || yy >= SCREEN_H) continue;
        int t = i * 256 / (h - 1), k = inset(i, h);
        int r = tr + (br - tr) * t / 256, gg = tg + (bg - tg) * t / 256, b = tb + (bb - tb) * t / 256;
        int sl = (i & 1) ? 256 - CFG_UI_SCANLINE : 256;   // scanline
        int dy = i < h - 1 - i ? i : h - 1 - i;            // vignette from the top / bottom
        int vy = dy >= ev ? 0 : (ev - dy) * 256 / ev;
        u32 *row = s_px + yy * s_pitch;
        int x0 = x + k, x1 = x + w - k;
        int c0 = x0 < 0 ? 0 : x0, c1 = x1 > s_vw ? s_vw : x1;
        for (int xx = c0; xx < c1; xx++) {
            int dx = xx - x0 < x1 - 1 - xx ? xx - x0 : x1 - 1 - xx;
            int vx = dx >= ev ? 0 : (ev - dx) * 256 / ev;
            int v = vx > vy ? vx : vy; v = v * v >> 8;     // ease in: the shade hugs the rim
            int sh = sl * (256 - (CFG_UI_VIGNETTE * v >> 8)) >> 8;
            int a = alpha + ((255 - alpha) * v >> 9);       // the edges are less see-through too
            row[xx] = blend(row[xx], RGB(r * sh >> 8, gg * sh >> 8, b * sh >> 8), a);
        }
    }
}
void gfx_panel_ex(int x, int y, int w, int h, int alpha)
{
    panel_fill(x, y, w, h, alpha, cut_inset);
    // rim: cut corners joined by straight edges
    u32 rim = UI_RIM, hi = UI_HI;
    gfx_rect(x + CUT, y, w - 2 * CUT, 1, hi);
    gfx_rect(x + CUT, y + h - 1, w - 2 * CUT, 1, rim);
    gfx_rect(x, y + CUT, 1, h - 2 * CUT, rim);
    gfx_rect(x + w - 1, y + CUT, 1, h - 2 * CUT, rim);
    for (int i = 0; i < CUT; i++) {
        pset(x + CUT - i, y + i, hi); pset(x + w - 1 - CUT + i, y + i, hi);
        pset(x + CUT - i, y + h - 1 - i, rim); pset(x + w - 1 - CUT + i, y + h - 1 - i, rim);
    }
    gfx_rect_blend(x + CUT, y + 1, w - 2 * CUT, 1, UI_SHEEN, 90);   // inner top sheen
}
// capsule window (PSO's timer / name plates): round caps, the same scanline + vignette fill, a thin light rim
// with a dark outline around it
static int s_pill_h;
static int pill_inset(int i, int h)
{
    float r = h * 0.5f, dy = i + 0.5f - r, d = r * r - dy * dy;
    return (int)(r - (d > 0 ? sqrtf(d) : 0) + 0.5f);
}
void gfx_pill(int x, int y, int w, int h, int alpha)
{
    (void)s_pill_h;
    // dark outline, then the light rim, then the fill inside
    for (int i = 0; i < h + 2; i++) { int k = pill_inset(i, h + 2); gfx_rect(x - 1 + k, y - 1 + i, w + 2 - 2 * k, 1, RGB(2, 8, 12)); }
    for (int i = 0; i < h; i++) { int k = pill_inset(i, h); gfx_rect(x + k, y + i, w - 2 * k, 1, i < h / 2 ? UI_HI : UI_RIM); }
    panel_fill(x + 1, y + 1, w - 2, h - 2, alpha, pill_inset);
    gfx_rect_blend(x + h / 2, y + 2, w - h, 1, UI_SHEEN, 80);
}
void gfx_panel(int x, int y, int w, int h) { gfx_panel_ex(x, y, w, h, 205); }

// window with a title tab along its top edge
void gfx_window(int x, int y, int w, int h, const char *title)
{
    gfx_panel(x, y, w, h);
    if (!title) return;
    int tw = gfx_text_width(title) + 28;
    if (tw > w - 12) tw = w - 12;
    for (int i = 0; i < 18; i++) {
        int k = i < 4 ? 4 - i : 0;
        gfx_rect_blend(x + 6 + k, y + 3 + i, tw - 2 * k, 1, RGB(40 + i * 2, 100 + i * 2, 190), 150 - i * 4);
    }
    gfx_rect(x + 6, y + 21, tw, 1, RGB(140, 210, 255));
    gfx_add_rect(x + 6 + tw, y + 21, w - tw - 18, 1, RGB(30, 60, 100));
    gfx_rect(x + 12, y + 9, 4, 4, RGB(150, 220, 255));
    gfx_text_shadow(x + 22, y + 4, title, RGB(255, 255, 255));
}

// the selection bar: a pulsing blue glow fading out to the right with a bright left edge and marker
// (0.7.92: glow + top/bottom lines run the whole row and fade out softly at its end; the lines used to stop dead at 2/3)
void gfx_cursor(int x, int y, int w, int h, float t)
{
    int pul = (int)(36 * (0.5f + 0.5f * sinf(t * 5)));
    if (GPU_ON) {   // GPU: the same glow as 8-px pieces with the shade blended across each (was one column at a time)
        int la = s_lt_alpha;
        #define CUR_G(i) ({ float f_ = 1 - (float)(i) / (w > 0 ? w : 1), e_ = f_ * f_ * (3 - 2 * f_); (0.3f + 0.7f * e_) * MINF(1, f_ * 8); })
        #define CUR_C(col, k) (0xFF000000 | col_scale(col_scale(col, CLAMP(k, 0, 256)), la))
        for (int i0 = 0; i0 < w; i0 += 8) {
            int i1 = MINF(w, i0 + 8);
            float g0 = CUR_G(i0), g1 = CUR_G(i1 - 1);
            int k0 = (int)((150 + pul) * g0 + 0.5f), k1 = (int)((150 + pul) * g1 + 0.5f);
            if (k0 <= 0) break;
            float xa = (float)(x + i0 + OX), xb = (float)(x + i1 + OX);
            u32 b0 = CUR_C(RGB(50, 120, 255), k0), b1 = CUR_C(RGB(50, 120, 255), k1);
            rg_quad4(RG_ADD, xa, (float)(y + 1), xb, (float)(y + h - 1), b0, b1, b1, b0);
            u32 t0 = CUR_C(RGB(60, 120, 200), (int)(256 * g0)), t1 = CUR_C(RGB(60, 120, 200), (int)(256 * g1));
            rg_quad4(RG_ADD, xa, (float)y, xb, (float)(y + 1), t0, t1, t1, t0);
            u32 d0 = CUR_C(RGB(40, 90, 170), (int)(256 * g0)), d1 = CUR_C(RGB(40, 90, 170), (int)(256 * g1));
            rg_quad4(RG_ADD, xa, (float)(y + h - 1), xb, (float)(y + h), d0, d1, d1, d0);
        }
        #undef CUR_G
        #undef CUR_C
    } else
    for (int i = 0; i < w; i++) {
        float f = 1 - (float)i / (w > 0 ? w : 1), e = f * f * (3 - 2 * f);   // smoothstep: full on the left, 0 at the right end
        float tail = MINF(1, f * 8), g = (0.3f + 0.7f * e) * tail;   // keeps 30% across the row, soft end in the last 1/8
        int k = (int)((150 + pul) * g + 0.5f);
        if (k <= 0) break;
        gfx_add_rect(x + i, y + 1, 1, h - 2, gfx_col_scale(RGB(50, 120, 255), k));
        gfx_add_rect(x + i, y, 1, 1, gfx_col_scale(RGB(60, 120, 200), (int)(256 * g)));
        gfx_add_rect(x + i, y + h - 1, 1, 1, gfx_col_scale(RGB(40, 90, 170), (int)(256 * g)));
    }
    gfx_rect(x, y + 1, 2, h - 2, RGB(170, 230, 255));
    int my = y + h / 2;
    for (int i = 0; i < 5; i++) gfx_rect(x - 9 + i, my - 4 + i, 1, 9 - 2 * i, RGB(150, 225, 255));
}

// highlight frame for grid cells (class / Section ID select)
void gfx_select_frame(int x, int y, int w, int h, float t)
{
    u32 c = gfx_col_scale(RGB(90, 180, 255), (int)(170 + 80 * sinf(t * 5)));
    for (int k = 0; k < 3; k++) {
        u32 cc = gfx_col_scale(c, 256 - k * 80);
        gfx_add_rect(x - k, y - k, w + 2 * k, 1, cc); gfx_add_rect(x - k, y + h - 1 + k, w + 2 * k, 1, cc);
        gfx_add_rect(x - k, y - k + 1, 1, h + 2 * k - 2, cc); gfx_add_rect(x + w - 1 + k, y - k + 1, 1, h + 2 * k - 2, cc);
    }
}

// PSO gauge: dark trough, rim, fill lit from the top
void gfx_gauge(int x, int y, int w, int h, float frac, u32 c)
{
    frac = CLAMP(frac, 0, 1);
    gfx_rect(x - 1, y - 1, w + 2, h + 2, RGB(4, 10, 24));
    gfx_rect(x, y, w, h, RGB(16, 26, 46));
    int f = (int)(w * frac + 0.5f);
    if (f > 0) {
        int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        u32 top = RGB((r + 255) / 2, (g + 255) / 2, (b + 255) / 2), bot = RGB(r * 2 / 3, g * 2 / 3, b * 2 / 3);
        int h1 = h / 3 > 0 ? h / 3 : 1;
        gfx_rect(x, y, f, h1, top);
        gfx_rect(x, y + h1, f, h - h1, c);
        if (h > 3) gfx_rect(x, y + h - 1, f, 1, bot);
        gfx_rect(x + f - 1, y, 1, h, RGB(255, 255, 255));
    }
    gfx_frame(x - 1, y - 1, w + 2, h + 2, RGB(60, 100, 150));
}

// filled disc measured to pixel centres (r + 0.5): round, without gfx_circle's 1-px nubs at the 4 tips
static void disc(int cx, int cy, int r, u32 c)
{
    for (int y = -r; y <= r; y++) {
        int w = (int)(sqrtf((r + 0.5f) * (r + 0.5f) - y * y) - 0.5f);
        gfx_rect(cx - w, cy + y, 2 * w + 1, 1, c);
    }
}

// Xbox face button glyph (A green, B red, X blue, Y yellow, S = Start); returns its width
int gfx_button(int x, int y, char b)
{
    if (b == 'L' || b == 'R') {   // a trigger: a dark key with LT / RT
        const char *t = b == 'L' ? "LT" : "RT";
        gfx_rect(x, y + 1, 22, 14, RGB(10, 14, 24));
        gfx_rect(x + 1, y + 2, 20, 12, RGB(70, 76, 92));
        gfx_rect(x + 1, y + 2, 20, 2, RGB(140, 148, 165));
        gfx_tiny(x + 11 - gfx_tiny_width(t, 1) / 2, y + 6, t, RGB(255, 255, 255), 1);
        return 22;
    }
    u32 c = b == 'A' ? RGB(70, 190, 60) : b == 'B' ? RGB(220, 50, 40) : b == 'X' ? RGB(50, 110, 230) : b == 'Y' ? RGB(240, 200, 30) : RGB(200, 200, 210);
    int cx = x + 7, cy = y + 7;   // centred on the text's cap height (rows 0-12 of the 16-px cell)
    disc(cx, cy, 8, RGB(10, 14, 24));
    disc(cx, cy, 7, c);
    disc(cx - 2, cy - 3, 3, RGB(((c >> 16) & 255) / 2 + 128, ((c >> 8) & 255) / 2 + 128, (c & 255) / 2 + 128));   // highlight
    disc(cx, cy, 5, c);
    // own 5x7 glyphs centred on the disc: the PSO text font is 13 px tall and proportional, it never sat
    // in the middle (A/B/Start were visibly off). Start = a play triangle, its optical centre on cx.
    static const unsigned char G[5][7] = {
        { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 },   // A
        { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E },   // B
        { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 },   // X
        { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 },   // Y
        { 0x10, 0x18, 0x1C, 0x1E, 0x1C, 0x18, 0x10 },   // Start (4 wide, drawn 1 px right)
    };
    int gi = b == 'A' ? 0 : b == 'B' ? 1 : b == 'X' ? 2 : b == 'Y' ? 3 : 4;
    u32 ink = b == 'Y' ? RGB(40, 30, 0) : b == 'S' ? RGB(30, 34, 46) : RGB(255, 255, 255);
    for (int r = 0; r < 7; r++)
        for (int k = 0; k < 5; k++)
            if (G[gi][r] & (0x10 >> k)) gfx_rect(cx - 2 + k + (gi == 4), cy - 3 + r, 1, 1, ink);
    return 16;
}

// the keyboard key a pad button stands for in the PC build (A = Space, B = Esc, X = C, Y = Y, Start = Esc)
const char *key_name(char b)
{
#ifdef NXDK
    (void)b; return NULL;
#else
    // Options > Button prompts: Keys / Xbox fixed, Auto (default) = the last device used (RS_PAD: PC screenshots)
    int pm = g_save.opts & (OPT_PROMPT_KEYS | OPT_PROMPT_PAD);
    if (getenv("RS_PAD") || pm == OPT_PROMPT_PAD || (pm != OPT_PROMPT_KEYS && g_pad_glyphs)) return NULL;
    switch (b) { case 'A': return "Space"; case 'B': return "Esc"; case 'X': return "C"; case 'Y': return "F"; case 'S': return "Esc"; case 'L': return "Q"; case 'R': return "E"; }
    return NULL;
#endif
}

// a pad button glyph on Xbox; on PC the key's name in a small keycap
int gfx_key(int x, int y, char b)
{
    const char *k = key_name(b);
    if (!k) return gfx_button(x, y, b);
    int w = gfx_text_width(k) + 8;
    gfx_rect(x, y, w, 16, RGB(10, 14, 24));
    gfx_rect(x + 1, y + 1, w - 2, 14, RGB(46, 58, 82));
    gfx_rect(x + 1, y + 1, w - 2, 1, RGB(120, 140, 170));
    gfx_text(x + 4, y, k, RGB(255, 255, 255));
    return w;
}

int gfx_key_width(char b)
{
    const char *k = key_name(b);
    return k ? gfx_text_width(k) + 8 : b == 'L' || b == 'R' ? 22 : 16;
}

// ------------------------------------------------------------------ clickable UI (PC mouse)
#define MAX_HOT 64
static struct { short x, y, w, h; int id; } s_hot[MAX_HOT];
static int s_nhot;
void ui_hot_clear(void) { s_nhot = 0; }
void ui_hot(int x, int y, int w, int h, int id)
{
    if (s_nhot >= MAX_HOT) return;
    s_hot[s_nhot].x = (short)(x + s_hot_ox); s_hot[s_nhot].y = (short)(y + s_hot_oy); s_hot[s_nhot].w = (short)w; s_hot[s_nhot].h = (short)h; s_hot[s_nhot].id = id;
    s_nhot++;
}
#ifndef NXDK
void ui_hot_draw(void)   // PC test (RS_HOTS=1): the clickable rectangles outlined on the frame
{
    gfx_ui(0);
    for (int i = 0; i < s_nhot; i++) gfx_frame(s_hot[i].x, s_hot[i].y, s_hot[i].w, s_hot[i].h, RGB(255, 255, 0));
}
#endif
int ui_hot_at(int x, int y)
{
    for (int i = s_nhot - 1; i >= 0; i--)
        if (x >= s_hot[i].x && y >= s_hot[i].y && x < s_hot[i].x + s_hot[i].w && y < s_hot[i].y + s_hot[i].h) return s_hot[i].id;
    return -1;
}

// button prompts centred on cx: "A:choose|B:back" (a key name longer than one letter is drawn as text).
// One-letter prompts are clickable on PC (HOT_KEY + letter). "Y:~label" is drawn grey: the button does nothing right now.
static int prompt_w(const char *key, const char *label)
{
    label += *label == '~';
    int kw = strlen(key) == 1 ? gfx_key_width(key[0]) : gfx_text_width(key);
    return kw + 4 + gfx_text_width(label);
}
void gfx_prompts(int cx, int y, const char *spec)
{
    char buf[160]; snprintf(buf, sizeof buf, "%s", spec);
    int total = 0;
    for (char *p = buf; *p;) {
        char *e = strchr(p, '|'); if (e) *e = 0;
        char *colon = strchr(p, ':');
        if (colon) { *colon = 0; total += prompt_w(p, colon + 1) + 18; *colon = ':'; }
        if (!e) break;
        *e = '|'; p = e + 1;
    }
    total -= 18;
    int x = cx - total / 2;
    for (char *p = buf; *p;) {
        char *e = strchr(p, '|'); if (e) *e = 0;
        char *colon = strchr(p, ':');
        if (colon) {
            *colon = 0;
            int x0 = x;
            if (strlen(p) == 1) x += gfx_key(x, y, p[0]) + 4;
            else { gfx_text_shadow(x, y, p, RGB(150, 220, 255)); x += gfx_text_width(p) + 4; }
            int off = colon[1] == '~'; const char *label = colon + 1 + off;
            gfx_text_shadow(x, y, label, off ? RGB(105, 112, 128) : RGB(210, 220, 235)); x += gfx_text_width(label);
            if (strlen(p) == 1) ui_hot(x0 - 3, y - 3, x - x0 + 6, 22, HOT_KEY + p[0]);
            x += 18;
        }
        if (!e) break;
        p = e + 1;
    }
}

// big text with a vertical gradient (logo)
void gfx_text_grad(int x, int y, const char *s, u32 top, u32 bot, int scale);

// ------------------------------------------------------------------ text
// PSO's text font (proportional): pen at x, y = top of the 16-px text cell (baseline on row 13)
static int fidx(unsigned char ch) { return (ch < 32 || ch > 126) ? 31 : ch - 32; }   // unknown -> '?'
// px from letter *p to the next one (s_fkern: more where the two would touch)
static int fstep(const char *p)
{
    int a = fidx((unsigned char)*p);
    return s_fglyph[a].adv + (p[1] ? s_fkern[a][fidx((unsigned char)p[1])] - '0' : 0);
}

// PSO font: inked rows of s drawn at y 0 (t..b inclusive); 0 = nothing inked
int gfx_text_ink_v(const char *s, int *t, int *b)
{
    int any = 0; *t = 1 << 20; *b = -(1 << 20);
    for (; *s; s++) {
        if (*s == ' ') continue;
        int gi = fidx((unsigned char)*s); const unsigned int *g = s_fbits + s_fglyph[gi].bits;
        for (int row = 0; row < s_fglyph[gi].h; row++) if (g[row]) {
            int y = s_fglyph[gi].y + row; if (y < *t) *t = y; if (y > *b) *b = y; any = 1;
        }
    }
    return any;
}
int gfx_text_width(const char *s)
{
    int w = 0;
    for (; *s; s++) w += fstep(s);
    return w;
}

// one glyph; rowc = color per cell row (gradient) or NULL; grow = extra pixels around each dot (outline)
static void glyph_ex(int x, int y, unsigned char ch, u32 c, const u32 *rowc, int scale, int grow)
{
    int gi = fidx(ch);
    const unsigned int *g = s_fbits + s_fglyph[gi].bits;
    int gx = x + s_fglyph[gi].xoff * scale, gy = y + s_fglyph[gi].y * scale;
    if (GPU_ON) {   // the glyph as a white stamp (at this scale / outline growth), tinted by the vertex colour
        int gw = s_fglyph[gi].w, gh = s_fglyph[gi].h, sc = rowc ? 1 : scale, gr = rowc ? 0 : grow;
        int sw = gw * sc + 2 * gr, sh = gh * sc + 2 * gr;
        RgStamp st; u32 *px; int sd;
        int got = rg_stamp(rg_key(rg_key(0, "glyph", 5), (int[3]){ gi, sc, gr }, 12), sw, sh, &st, &px, &sd);
        if (got < 0) return;
        if (got == 0) {
            for (int j = 0; j < sh; j++) memset(px + j * sd, 0, sw * 4);
            for (int row = 0; row < gh; row++) for (int col = 0; col < gw; col++) if (g[row] & (0x80000000u >> col))
                for (int yy = row * sc; yy < row * sc + sc + 2 * gr; yy++) for (int xx = col * sc; xx < col * sc + sc + 2 * gr; xx++) px[yy * sd + xx] = 0xFFFFFFFF;
        }
        if (!rowc) { rg_stamp_draw(&st, RG_ALPHA, gx - gr + OX, gy - gr, 1, 0xFF000000 | c, 0xFF000000 | c); return; }
        for (int row = 0; row < gh; row++) {   // gradient: one strip per font row, as the CPU path colours them
            int r = s_fglyph[gi].y + row; u32 cc = 0xFF000000 | rowc[r < 0 ? 0 : r > 19 ? 19 : r];
            rg_quad(st.page, RG_ALPHA, (float)(gx + OX), (float)(gy + row * scale), (float)(gx + OX + gw * scale), (float)(gy + row * scale + scale),
                    (float)st.x, (float)(st.y + row), (float)(st.x + gw), (float)(st.y + row + 1), cc, cc);
        }
        return;
    }
    for (int row = 0; row < s_fglyph[gi].h; row++) {
        unsigned int bits = g[row];
        if (!bits) continue;
        u32 cc = c;
        if (rowc) { int r = s_fglyph[gi].y + row; cc = rowc[r < 0 ? 0 : r > 19 ? 19 : r]; }
        for (int col = 0; col < s_fglyph[gi].w; col++)
            if (bits & (0x80000000u >> col)) {
                if (scale == 1 && !grow) pset(gx + col, gy + row, cc);
                else gfx_rect(gx + col * scale - grow, gy + row * scale - grow, scale + 2 * grow, scale + 2 * grow, cc);
            }
    }
}
static void glyph(int x, int y, unsigned char ch, u32 c, int scale) { glyph_ex(x, y, ch, c, 0, scale, 0); }

void gfx_text(int x, int y, const char *s, u32 c)
{
    for (; *s; x += fstep(s), s++) if (*s != ' ') glyph(x, y, (unsigned char)*s, c, 1);
}

// one glyph centred in a box by its inked pixels (badges: the cell's advance/baseline would sit it off-centre)
void gfx_glyph_center(int bx, int by, int bw, int bh, char ch, u32 c)
{
    int gi = fidx((unsigned char)ch);
    const unsigned int *g = s_fbits + s_fglyph[gi].bits;
    int l = 32, r = -1, t = -1, b = -1;
    for (int row = 0; row < s_fglyph[gi].h; row++) {
        unsigned int bits = g[row];
        if (!bits) continue;
        if (t < 0) t = row;
        b = row;
        for (int col = 0; col < s_fglyph[gi].w; col++)
            if (bits & (0x80000000u >> col)) { if (col < l) l = col; if (col > r) r = col; }
    }
    if (r < 0) return;
    int px = bx + (bw - (r - l + 1)) / 2 - s_fglyph[gi].xoff - l;
    int py = by + (bh - (b - t + 1)) / 2 - s_fglyph[gi].y - t;
    glyph(px, py, (unsigned char)ch, c, 1);
}

// condensed variant for tight spots: a glyph column equal to the one before it is dropped, so the font's
// 2-px stems become 1 px and the advance shrinks by the dropped columns
static u32 s_fdup[95];   // per glyph: bit col set = column col repeats column col-1 (filled once)
static int s_fdup_ok;
static void fdup_init(void)
{
    for (int gi = 0; gi < 95; gi++) {
        const unsigned int *g = s_fbits + s_fglyph[gi].bits;
        for (int col = 1; col < s_fglyph[gi].w && col < 32; col++) {
            int same = 1;
            for (int row = 0; row < s_fglyph[gi].h && same; row++)
                if (!!(g[row] & (0x80000000u >> col)) != !!(g[row] & (0x80000000u >> (col - 1)))) same = 0;
            if (same) s_fdup[gi] |= 1u << col;
        }
    }
    s_fdup_ok = 1;
}
static int popc(u32 v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
int gfx_text_width_condensed(const char *s)
{
    if (!s_fdup_ok) fdup_init();
    int w = 0;
    for (; *s; s++) w += fstep(s) - popc(s_fdup[fidx((unsigned char)*s)]);
    return w;
}
static void text_condensed(int x, int y, const char *s, u32 c)
{
    if (!s_fdup_ok) fdup_init();
    for (; *s; s++) {
        int gi = fidx((unsigned char)*s);
        const unsigned int *g = s_fbits + s_fglyph[gi].bits;
        int ox = 0;
        if (GPU_ON) {   // the condensed glyph as a white stamp
            int gw = s_fglyph[gi].w - popc(s_fdup[gi] & ((s_fglyph[gi].w >= 32) ? 0xFFFFFFFFu : ((1u << s_fglyph[gi].w) - 1))), gh = s_fglyph[gi].h;
            RgStamp st; u32 *px; int sd;
            int got = gw > 0 && gh > 0 ? rg_stamp(rg_key(rg_key(0, "cglyph", 6), &gi, sizeof gi), gw, gh, &st, &px, &sd) : -1;
            if (got == 0) {
                for (int j = 0; j < gh; j++) memset(px + j * sd, 0, gw * 4);
                for (int col = 0, o = 0; col < s_fglyph[gi].w; col++) {
                    if (s_fdup[gi] >> col & 1) continue;
                    for (int row = 0; row < gh; row++) if (g[row] & (0x80000000u >> col)) px[row * sd + o] = 0xFFFFFFFF;
                    o++;
                }
            }
            if (got >= 0) rg_stamp_draw(&st, RG_ALPHA, x + s_fglyph[gi].xoff + OX, y + s_fglyph[gi].y, 1, 0xFF000000 | c, 0xFF000000 | c);
            x += fstep(s) - popc(s_fdup[gi]);
            continue;
        }
        for (int col = 0; col < s_fglyph[gi].w; col++) {
            if (s_fdup[gi] >> col & 1) continue;
            for (int row = 0; row < s_fglyph[gi].h; row++)
                if (g[row] & (0x80000000u >> col)) pset(x + s_fglyph[gi].xoff + ox, y + s_fglyph[gi].y + row, c);
            ox++;
        }
        x += fstep(s) - popc(s_fdup[gi]);
    }
}
// centred, with shadow; condensed when wider than maxw
void gfx_text_center_fit(int cx, int y, const char *s, u32 c, int maxw)
{
    int w = gfx_text_width(s);
    if (w <= maxw) { gfx_text_center(cx, y, s, c); return; }
    w = gfx_text_width_condensed(s);
    text_condensed(cx - w / 2 + 1, y + 1, s, RGB(0, 0, 0));
    text_condensed(cx - w / 2, y, s, c);
}

// left-aligned, with shadow; condensed when wider than maxw (still too wide: cut with "..")
void gfx_text_fit(int x, int y, const char *s, u32 c, int maxw)
{
    if (gfx_text_width(s) <= maxw) { gfx_text_shadow(x, y, s, c); return; }
    char b[96]; snprintf(b, sizeof b, "%s", s);
    int n = (int)strlen(b);
    while (n > 3 && gfx_text_width_condensed(b) > maxw) { b[--n] = 0; b[n - 1] = '.'; b[n - 2] = '.'; }
    text_condensed(x + 1, y + 1, b, RGB(0, 0, 0));
    text_condensed(x, y, b, c);
}

void gfx_text_shadow(int x, int y, const char *s, u32 c)
{
    gfx_text(x + 1, y + 1, s, RGB(0, 0, 0));
    gfx_text(x, y, s, c);
}

void gfx_text_center(int cx, int y, const char *s, u32 c)
{
    gfx_text_shadow(cx - gfx_text_width(s) / 2, y, s, c);
}

void gfx_text_big(int x, int y, const char *s, u32 c, int scale)
{
    for (; *s; x += fstep(s) * scale, s++) if (*s != ' ') {
        glyph(x + scale, y + scale, (unsigned char)*s, RGB(0, 0, 0), scale);
        glyph(x, y, (unsigned char)*s, c, scale);
    }
}

// big text: dark outline under the whole string first, then a vertical gradient over the cap height
void gfx_text_grad(int x, int y, const char *s, u32 top, u32 bot, int scale)
{
    u32 rowc[20];
    for (int r = 0; r < 20; r++) {
        int t = r * 256 / 13; if (t > 256) t = 256;
        rowc[r] = RGB(((top >> 16) & 255) + ((((int)(bot >> 16) & 255) - (int)((top >> 16) & 255)) * t >> 8),
                      ((top >> 8) & 255) + ((((int)(bot >> 8) & 255) - (int)((top >> 8) & 255)) * t >> 8),
                      (top & 255) + ((((int)bot & 255) - (int)(top & 255)) * t >> 8));
    }
    int px = x;
    for (const char *p = s; *p; px += fstep(p) * scale, p++)
        if (*p != ' ') glyph_ex(px, y, (unsigned char)*p, RGB(6, 12, 30), 0, scale, scale / 3 + 1);
    px = x;
    for (const char *p = s; *p; px += fstep(p) * scale, p++)
        if (*p != ' ') glyph_ex(px, y, (unsigned char)*p, 0, rowc, scale, 0);
}

// ------------------------------------------------------------------ smooth text (Tahoma, tools/fontaa.js)
// Anti-aliased, for big menu entries and tight captions. y = top of the capitals (not the 16-px cell).
#include "font_aa.h"
static void faa_glyph(int font, int x, int y, unsigned char ch, u32 c, int alpha)
{
    const FaaGlyph *g = &s_faa_glyph[font][fidx(ch)];
    const unsigned char *a = s_faa_alpha + g->off;
    int gx = x + g->xoff, gy = y + g->y;
    if (GPU_ON) {   // coverage as a white stamp's alpha, times the vertex alpha
        RgStamp st; u32 *px; int sd;
        int got = g->w > 0 && g->h > 0 ? rg_stamp(rg_key(rg_key(0, "faa", 3), (int[2]){ font, fidx(ch) }, 8), g->w, g->h, &st, &px, &sd) : -1;
        if (got == 0) for (int row = 0; row < g->h; row++) for (int col = 0; col < g->w; col++) px[row * sd + col] = (u32)a[row * g->w + col] << 24 | 0xFFFFFF;
        if (got >= 0 && alpha > 0) rg_stamp_draw(&st, RG_ALPHA, gx + OX, gy, 1, ga(alpha) | c, ga(alpha) | c);
        return;
    }
    for (int row = 0; row < g->h; row++) {
        int yy = gy + row;
        if ((unsigned)yy >= SCREEN_H) continue;
        u32 *line = s_px + yy * s_pitch;
        for (int col = 0; col < g->w; col++) {
            int k = a[row * g->w + col], xx = gx + col;
            if (!k || (unsigned)xx >= s_vw) continue;
            line[xx] = blend(line[xx], c, k * alpha >> 8);
        }
    }
}
// px from letter *p to the next one (s_faa_kern evens out the gap of each pair)
static int faa_step(int font, const char *p)
{
    int a = fidx((unsigned char)*p);
    return s_faa_glyph[font][a].adv + (p[1] ? s_faa_kern[font][a][fidx((unsigned char)p[1])] - '0' : 0);
}
int gfx_ftext_width(int font, const char *s)
{
    int w = 0;
    for (; *s; s++) w += faa_step(font, s);
    return w;
}
int gfx_ftext_cap(int font) { return s_faa_cap[font]; }
// the inked pixels of s drawn at 0,0 (y = top of the capitals): l..r, t..b inclusive (no shadow); 0 = nothing inked
int gfx_ftext_ink(int font, const char *s, int *l, int *r, int *t, int *b)
{
    int pen = 0, any = 0;
    *l = *t = 1 << 20; *r = *b = -(1 << 20);
    for (const char *p = s; *p; pen += faa_step(font, p), p++) {
        const FaaGlyph *g = &s_faa_glyph[font][fidx((unsigned char)*p)];
        const unsigned char *a = s_faa_alpha + g->off;
        if (*p == ' ') continue;
        for (int row = 0; row < g->h; row++) for (int col = 0; col < g->w; col++) {
            if (a[row * g->w + col] < 64) continue;   // faint anti-aliasing fringe doesn't count
            int x = pen + g->xoff + col, y = g->y + row;
            if (x < *l) *l = x;
            if (x > *r) *r = x;
            if (y < *t) *t = y;
            if (y > *b) *b = y;
            any = 1;
        }
    }
    return any;
}
// alpha 0..256; shadow = 1-px dark drop shadow (2 px for FA_MENU)
void gfx_ftext_ex(int font, int x, int y, const char *s, u32 c, int alpha, int shadow)
{
    if (shadow) {
        int d = font == FA_MENU ? 2 : 1, pen = x + d;
        for (const char *p = s; *p; pen += faa_step(font, p), p++)
            if (*p != ' ') faa_glyph(font, pen, y + d, (unsigned char)*p, RGB(0, 0, 0), alpha * 3 / 4);
    }
    for (const char *p = s; *p; x += faa_step(font, p), p++)
        if (*p != ' ') faa_glyph(font, x, y, (unsigned char)*p, c, alpha);
}
void gfx_ftext(int font, int x, int y, const char *s, u32 c) { gfx_ftext_ex(font, x, y, s, c, 256, 1); }
void gfx_ftext_center(int font, int cx, int y, const char *s, u32 c) { gfx_ftext_ex(font, cx - gfx_ftext_width(font, s) / 2, y, s, c, 256, 1); }

// 3x5 digits for damage numbers
static const u16 s_dig[10] = { 0x7B6F, 0x2492, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF };
void gfx_digits(int x, int y, int v, u32 c)
{
    char buf[12]; int n = snprintf(buf, sizeof buf, "%d", v);
    x -= n * 4 / 2 * 2;
    for (int i = 0; i < n; i++) {
        u16 m = s_dig[buf[i] - '0'];
        for (int r = 0; r < 5; r++) for (int k = 0; k < 3; k++)
            if (m & (1 << (14 - (r * 3 + k)))) {
                gfx_rect(x + i * 8 + k * 2 + 1, y + r * 2 + 1, 2, 2, RGB(0, 0, 0));
                gfx_rect(x + i * 8 + k * 2, y + r * 2, 2, 2, c);
            }
    }
}

// damage numbers (2026-12-10b): 3x5 digits / capitals at scale sc, centred on x, with a 1-px dark outline; a crit
// traces the number's OUTER edge in red (holes inside 0/6/8/9 stay dark, so they don't fill up red) plus a dark
// ring outside that, so a red fire number still shows its crit mark
static const u16 s_tiny_az[26];
enum { DN_W = 160, DN_H = 26, DN_O = 3 };   // DN_O: the rings' room around the glyphs
static u8 s_dn[DN_H][DN_W];                 // the text's pixels: 0 empty, 1 glyph, 2 dark, 3 red, 4 outside (flood), 5 dark (outer)
static inline u32 dn_col(int v, u32 c) { return v == 1 ? 0xFF000000 | c : v == 2 || v == 5 ? 0xFF000000 | RGB(12, 10, 16) : v == 3 ? 0xFF000000 | RGB(255, 45, 40) : 0; }
static void dn_shape(const char *s, int n, int crit, int sc)
{
    enum { BW = DN_W, BH = DN_H, O = DN_O };
    u8 (*m)[DN_W] = s_dn;
    int adv = 4 * sc + 1, w = n * adv - sc - 1, h = 5 * sc;   // +1 px spacing: a crit's red ring doesn't merge digits
    memset(s_dn, 0, sizeof s_dn);
    for (int i = 0; i < n; i++) {
        char ch = s[i]; u16 g;
        if (ch >= '0' && ch <= '9') g = s_dig[ch - '0'];
        else if (ch >= 'A' && ch <= 'Z') g = s_tiny_az[ch - 'A'];
        else continue;
        for (int r = 0; r < 5; r++) for (int k = 0; k < 3; k++) if (g & (1 << (14 - (r * 3 + k))))
            for (int yy = 0; yy < sc; yy++) for (int xx = 0; xx < sc; xx++) m[O + r * sc + yy][O + i * adv + k * sc + xx] = 1;
    }
    int W = w + 2 * O, H = h + 2 * O;
    // 1-px ring around the glyphs (8-neighbour)
    for (int yy = 1; yy < H - 1; yy++) for (int xx = 1; xx < W - 1; xx++) if (!m[yy][xx]) {
        int hit = 0; for (int dy = -1; dy <= 1 && !hit; dy++) for (int dx = -1; dx <= 1; dx++) if (m[yy + dy][xx + dx] == 1) { hit = 1; break; }
        if (hit) m[yy][xx] = 2;
    }
    if (crit) {
        // flood the outside from the border through empty cells; ring cells touching the outside turn red
        static short st[BW * BH]; int sp = 0;
        for (int xx = 0; xx < W; xx++) { m[0][xx] = 4; m[H - 1][xx] = 4; st[sp++] = xx; st[sp++] = (H - 1) * BW + xx; }
        for (int yy = 1; yy < H - 1; yy++) { m[yy][0] = 4; m[yy][W - 1] = 4; st[sp++] = yy * BW; st[sp++] = yy * BW + W - 1; }
        while (sp) {
            int p = st[--sp], py = p / BW, px = p % BW;
            static const int d4[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (int k = 0; k < 4; k++) {
                int qx = px + d4[k][0], qy = py + d4[k][1];
                if (qx < 0 || qy < 0 || qx >= W || qy >= H) continue;
                if (m[qy][qx] == 0) { m[qy][qx] = 4; st[sp++] = qy * BW + qx; }
                else if (m[qy][qx] == 2) m[qy][qx] = 3;
            }
        }
        // the dark ring outside the red one
        for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < W; xx++) if (m[yy][xx] == 4) {
            int hit = 0; for (int dy = -1; dy <= 1 && !hit; dy++) for (int dx = -1; dx <= 1; dx++) {
                int qx = xx + dx, qy = yy + dy; if (qx >= 0 && qy >= 0 && qx < W && qy < H && m[qy][qx] == 3) { hit = 1; break; } }
            if (hit) m[yy][xx] = 5;
        }
    }
}
// n characters as one stamp of their own (x0, y0 = the first glyph); rows of rects on the CPU or with no stamp room, never nothing
static void dn_draw(int x0, int y0, const char *s, int n, u32 c, int crit, int sc)
{
    int W = n * (4 * sc + 1) - sc - 1 + 2 * DN_O, H = 5 * sc + 2 * DN_O;
    RgStamp st; u32 *px; int sd, got = -1;
    if (GPU_ON) got = rg_stamp(rg_key(rg_key(rg_key(0, "dmg", 3), (u32[3]){ c, (u32)crit, (u32)sc }, 12), s, n), W, H, &st, &px, &sd);
    if (got <= 0) dn_shape(s, n, crit, sc);
    if (got == 0) for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < W; xx++) px[yy * sd + xx] = dn_col(s_dn[yy][xx], c);
    if (got >= 0) { rg_stamp_draw(&st, RG_ALPHA, x0 - DN_O + OX, y0 - DN_O, 1, 0xFFFFFFFF, 0xFFFFFFFF); return; }
    for (int yy = 0; yy < H; yy++) for (int xx = 0, e; xx < W; xx = e) {
        u32 v = dn_col(s_dn[yy][xx], c);
        for (e = xx + 1; e < W && dn_col(s_dn[yy][e], c) == v; e++) { }
        if (v) gfx_rect(x0 - DN_O + xx, y0 - DN_O + yy, e - xx, 1, v & 0xFFFFFF);
    }
}
// GPU: up to 4 digits (scale 2) = one quad from a block of cells used over and over. Sums that grow with every hit are new
// pictures all the time: as stamps of their own they filled the Xbox's 2 pages and then weren't drawn (0.9.8.3). A cell is
// rewritten only when neither this frame nor the last one drew it (the GPU may still be reading). 0 = none free: digit by digit
#define DC_COLS 25
#define DC_ROWS 8
#define DC_N (DC_COLS * DC_ROWS)
#define DC_W 39
#define DC_H 16
static int dn_cell(int x0, int y0, const char *s, int n, u32 c, int crit)
{
    static struct { u32 text, col; int used; } cell[DC_N];
    static u8 dig[2][10][DC_H][12], have;   // the digits' pixels: next to each other they look the same as alone (rings never touch)
    RgStamp st; u32 *px; int sd;
    int got = rg_stamp(rg_key(0, "dmgcells", 8), DC_COLS * (DC_W + 1), DC_ROWS * (DC_H + 1), &st, &px, &sd);
    if (got < 0) return 0;
    if (got == 0) memset(cell, 0, sizeof cell);   // a new block (its page was emptied since)
    u32 text = 0, col = (c & 0xFFFFFF) | (crit ? 1u << 24 : 0);
    for (int i = 0; i < n; i++) text = text << 8 | (u8)s[i];
    int f = rg_frame(), k, best = -1;
    for (k = 0; k < DC_N; k++) {
        if (cell[k].text == text && cell[k].col == col) break;
        if ((!cell[k].text || cell[k].used < f - 1) && (best < 0 || cell[k].used < cell[best].used)) best = k;
    }
    int hit = k < DC_N;
    if (!hit && (k = best) < 0) return 0;
    st.x += (short)(k % DC_COLS * (DC_W + 1)); st.y += (short)(k / DC_COLS * (DC_H + 1)); st.w = DC_W; st.h = DC_H;
    if (!hit) {
        if (!have) { have = 1; for (int q = 0; q < 20; q++) { char d = (char)('0' + q % 10); dn_shape(&d, 1, q / 10, 2); for (int yy = 0; yy < DC_H; yy++) memcpy(dig[q / 10][q % 10][yy], s_dn[yy], 12); } }
        cell[k].text = text; cell[k].col = col;
        px = rg_stamp_edit(&st, &sd);
        for (int yy = 0; yy < DC_H; yy++) {
            u32 *r = px + yy * sd; memset(r, 0, DC_W * 4);
            for (int i = 0; i < n; i++) for (int xx = 0; xx < 12; xx++) { u32 v = dn_col(dig[crit != 0][s[i] - '0'][yy][xx], c); if (v) r[i * 9 + xx] = v; }
        }
    }
    cell[k].used = f;
    st.w = (short)(n * 9 + 3);
    rg_stamp_draw(&st, RG_ALPHA, x0 - DN_O + OX, y0 - DN_O, 1, 0xFFFFFFFF, 0xFFFFFFFF);
    return 1;
}
void gfx_dmgtext(int x, int y, const char *s, u32 c, int crit, int sc)
{
    int n = (int)strlen(s), adv = 4 * sc + 1, w = n * adv - sc - 1, h = 5 * sc, x0 = x - w / 2;
    if (n <= 0 || w + 2 * DN_O > DN_W || h + 2 * DN_O > DN_H) return;
    if (x0 - DN_O >= s_vw || x0 + w + DN_O <= 0 || y - DN_O >= SCREEN_H || y + h + DN_O <= 0) return;   // off the screen: no stamp either
    if (!GPU_ON || s[0] < '0' || s[0] > '9') { dn_draw(x0, y, s, n, c, crit, sc); return; }
    for (int i = 0, k; i < n; i += k) {   // cells hold the last 4 digits and what is before them; curses (scale 3) go digit by digit
        k = sc == 2 ? (n - i - 1) % 4 + 1 : 1;
        if (sc == 2 && dn_cell(x0 + i * adv, y, s + i, k, c, crit)) continue;
        for (int j = i; j < i + k; j++) dn_draw(x0 + j * adv, y, s + j, 1, c, crit, sc);
    }
}

// 3x5 capitals + digits for tags too small for the PSO font (empty gear cells, 2-letter fallbacks);
// draws with a 1-px shadow, returns the width
static const u16 s_tiny_az[26] = { 0x2BED, 0x6BAE, 0x3923, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5BED, 0x7497, 0x126A, 0x5BAD, 0x4927, 0x5FED,
                                   0x6B6D, 0x2B6A, 0x6BA4, 0x2B73, 0x6BAD, 0x388E, 0x7492, 0x5B6F, 0x5B6A, 0x5BFD, 0x5AAD, 0x5A92, 0x72A7 };
int gfx_tiny_width(const char *s, int scale) { int n = (int)strlen(s); return n ? (n * 4 - 1) * scale : 0; }
int gfx_tiny(int x, int y, const char *s, u32 c, int scale) { return gfx_tiny_ex(x, y, s, c, scale, scale, scale); }
// sx / sy = pixels per font dot across / down, gap = pixels between letters
int gfx_tiny_ex(int x, int y, const char *s, u32 c, int sx, int sy, int gap)
{
    int x0 = x;
    for (; *s; s++, x += 3 * sx + gap) {
        char ch = *s; u16 m;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch >= 'A' && ch <= 'Z') m = s_tiny_az[ch - 'A'];
        else if (ch >= '0' && ch <= '9') m = s_dig[ch - '0'];
        else continue;
        for (int r = 0; r < 5; r++) for (int k = 0; k < 3; k++)
            if (m & (1 << (14 - (r * 3 + k)))) {
                gfx_rect(x + k * sx + 1, y + r * sy + 1, sx, sy, RGB(0, 0, 0));
                gfx_rect(x + k * sx, y + r * sy, sx, sy, c);
            }
    }
    return x - x0 - gap;
}
// a tag as big as fits a w x h box (pad px kept free on each side), centred on cx, cy:
// the largest dot size whose letters fit (normal spacing, else 1-px spacing); longer tags in small boxes
// fall back to tall narrow letters (1 px across, 2 down)
void gfx_tiny_fit(int cx, int cy, int w, int h, int pad, const char *s, u32 c)
{
    int n = (int)strlen(s), aw = w - 2 * pad, ah = h - 2 * pad;
    if (!n) return;
    for (int sc = 4; sc >= 2; sc--) {
        if (5 * sc > ah) continue;
        int tw = n * 4 * sc - sc, tw1 = n * (3 * sc + 1) - 1;
        if (tw <= aw) { gfx_tiny_ex(cx - tw / 2, cy - 5 * sc / 2, s, c, sc, sc, sc); return; }
        if (tw1 <= aw) { gfx_tiny_ex(cx - tw1 / 2, cy - 5 * sc / 2, s, c, sc, sc, 1); return; }
    }
    int sy = ah >= 10 ? 2 : 1, tw = n * 4 - 1;
    gfx_tiny_ex(cx - tw / 2, cy - 5 * sy / 2, s, c, 1, sy, 1);
}

// ------------------------------------------------------------------ ground
static u32 hash2(int x, int y)
{
    u32 h = (u32)x * 374761393u + (u32)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// ------------------------------------------------------------------ boss arena
// PSO's Dragon room as a walled pit: the dirt floor (x0,y0)-(x1,y1) in world pixels, a cliff face of rock
// rising above its top edge (seen from the south, like the game's camera), and the rock plateau all around
// with a lit lip along the floor's sides and bottom. Drawn per pixel (whole screen, once a frame).
static inline u32 mulc(u32 c, int k)   // k 0..256 (up to 320 brightens, saturating)
{
    int r = ((c >> 16) & 255) * k >> 8, g = ((c >> 8) & 255) * k >> 8, b = (c & 255) * k >> 8;
    return RGB(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
}
// Round pit (PSO's Dragon crater) seen from the 3/4 view: floor = disc of radius R; the far half's cliff face
// rises ARENA_WALL_H px above the floor's top edge (a cylinder wall, so its band is that edge shifted up);
// rock plateau around it. Distances to the rim use (r^2 - R^2) / 2R: no sqrt per pixel, exact near the edge.
// ------------------------------------------------------------------ De Rol Le's raft (assets/cave_raft.dat, tools/raftbake.js)
// PSO's raft rushes down the sewer pipe: the raft stays put on screen while the water (PSO's animated sewer
// texture, 2 x 2 px per texel) and the pipe walls scroll past. Loaded the first time the Cave's boss is reached.
static u8 *s_raft_file; static int s_raft_tried;
static int s_raft_w, s_raft_h, s_raft_ax, s_raft_ay, s_wat_w, s_wat_h, s_wat_n, s_wall_w, s_wall_h;
static const u32 *s_raft_px, *s_wall_l, *s_wall_r; static const u8 *s_wat_px; static long s_raft_off, s_wat_off, s_wall_off[2]; static u32 s_wat_pal[16], s_wat_pal_dim[16][4]; static int s_wat_nl = 6, s_wat_streak = 4;
static int s_wall_hcol[2][128];
// GPU (stage 2): water frames, the streak pattern, the walls and the raft as textures (the file is freed then); the foam
// is worked out on the CPU each frame into two 8-bit textures (the wakes, the swimmer's collar)
static int s_raft_gpu, s_wat_tex[64], s_wat_lw, s_wat_lh, s_streak_tex = -1;
static Img32 s_raft_im, s_wall_im[2];
// two textures per foam layer, used on alternate frames (GPU stage 4): the frame the GPU may still be drawing samples
// the other one, so writing this frame's foam never waits for it (one texture = a GPU sync every frame)
typedef struct { int tex, tx[2], tprev[2], cur, w, h, x0, y0, rows, prev; u8 *buf; } FoamTex;
static FoamTex s_foam[2];   // 0 = wakes, 1 = collar
static struct { u8 *buf; int x0, y0, w, h, on; } s_ft;   // where raft_foam_block writes (on = a foam texture)
static void raft_gpu_free(void)
{
    for (int i = 0; i < 64; i++) if (s_wat_tex[i] > 0) { rg_tex_free(s_wat_tex[i]); s_wat_tex[i] = 0; }
    rg_tex_free(s_streak_tex); s_streak_tex = -1;
    img32_free(&s_raft_im); img32_free(&s_wall_im[0]); img32_free(&s_wall_im[1]);
    for (int k = 0; k < 2; k++) {
        if (s_foam[k].tx[1] != s_foam[k].tx[0]) rg_tex_free(s_foam[k].tx[1]);
        rg_tex_free(s_foam[k].tx[0]); free(s_foam[k].buf); memset(&s_foam[k], 0, sizeof s_foam[k]); s_foam[k].tex = s_foam[k].tx[0] = s_foam[k].tx[1] = -1;
    }
    s_raft_gpu = 0;
}
static int raft_dens(void);
static int raft_gpu_build(void)
{
    s_wat_lw = 3; s_wat_lh = 3;
    while ((1 << s_wat_lw) < s_wat_w) s_wat_lw++;
    while ((1 << s_wat_lh) < s_wat_h) s_wat_lh++;
    if ((1 << s_wat_lw) != s_wat_w || (1 << s_wat_lh) != s_wat_h || s_wat_lw > 10 || s_wat_lh > 10 || s_wat_n > 64) return -1;
    static const int flw[2] = { 9, 8 }, flh[2] = { 8, 9 };
    for (int k = 0; k < 2; k++) s_foam[k].tex = s_foam[k].tx[0] = s_foam[k].tx[1] = -1;
    // 1: every texture
    for (int f = 0; f < s_wat_n; f++) if ((s_wat_tex[f] = rg_tex_new(s_wat_lw, s_wat_lh)) < 0) { s_wat_tex[f] = 0; goto nomem; }
    if ((s_streak_tex = rg_tex_new(10, 8)) < 0) goto nomem;
    if (!img32_alloc(&s_raft_im, s_raft_w, s_raft_h) || !img32_alloc(&s_wall_im[0], s_wall_w, s_wall_h) || !img32_alloc(&s_wall_im[1], s_wall_w, s_wall_h)) goto nomem;
    for (int k = 0; k < 2; k++) {
        FoamTex *ft = &s_foam[k];
        ft->w = 1 << flw[k]; ft->h = 1 << flh[k];
        if ((ft->tex = ft->tx[0] = rg_tex_new(flw[k], flh[k])) < 0 || !(ft->buf = calloc((size_t)ft->w * ft->h, 1))) goto nomem;
        if ((ft->tx[1] = rg_tex_new(flw[k], flh[k])) < 0) ft->tx[1] = ft->tx[0];   // no room: one texture (syncs, still right)
        ft->tprev[0] = ft->tprev[1] = 0; ft->cur = 0;
    }
    // 2: the pixels (the file in order: raft, water, walls)
    if (!img32_fill(&s_raft_im, s_room_src, s_raft_off, 0)) goto bad;
    for (int f = 0; f < s_wat_n; f++)
        for (int y = 0; y < s_wat_h; y++) {
            const u8 *src = src_at(s_room_src, s_wat_off + ((long)f * s_wat_h + y) * s_wat_w, s_wat_w);
            if (!src) goto bad;
            rg_tex_put(s_wat_tex[f], 0, y, src, s_wat_w);
        }
    if (!img32_fill(&s_wall_im[0], s_room_src, s_wall_off[0], 2) || !img32_fill(&s_wall_im[1], s_room_src, s_wall_off[1], 2)) goto bad;
    {   // the short bright streaks: screen column x, water row (y - scroll) mod 140 (gfx_raft's CPU test)
        int dn = raft_dens(); u8 row[1024];
        for (int r = 0; r < 140; r++) {
            for (int x = 0; x < 1024; x++) {
                int qx = dn ? x : x & ~1; float st = sinf(qx * 0.29f) * sinf(qx * 0.071f + 1.3f);
                row[x] = st > 0.9f && (((dn ? r : r & ~1) + qx * 13) % 140) < 14;
            }
            rg_tex_put(s_streak_tex, 0, r, row, 1024);
        }
    }
    s_raft_gpu = 1;
    return 1;
nomem:
    raft_gpu_free();
    return 0;
bad:
    raft_gpu_free();
    return -1;
}
#define RAFT_WH 350   // water half width (screen px from the pipe's centre)
#define RAFT_RP 470   // pipe radius
static int raft_load(void)
{
    if (s_raft_file || s_raft_gpu || s_raft_tried) return s_raft_file != NULL || s_raft_gpu;
    s_raft_tried = 1;
    Src sr; if (!src_open(&sr, "cave_raft.dat", !rg_active())) return 0;
    const u8 *b = src_at(&sr, 0, 12);
    if (!b || (memcmp(b, "RSR1", 4) && memcmp(b, "RSR2", 4))) { src_close(&sr); return 0; }
    int v2 = b[3] == '2';
    s_raft_w = b[4] | b[5] << 8; s_raft_h = b[6] | b[7] << 8; s_raft_ax = (short)(b[8] | b[9] << 8); s_raft_ay = (short)(b[10] | b[11] << 8);
    long o = 12;
    s_raft_off = o; o += (long)s_raft_w * s_raft_h * 4;
    if (!(b = src_at(&sr, o, 6))) { src_close(&sr); return 0; }
    s_wat_w = b[0] | b[1] << 8; s_wat_h = b[2] | b[3] << 8; s_wat_n = b[4] | b[5] << 8; o += 6;
    s_wat_nl = v2 ? 16 : 6; s_wat_streak = s_wat_nl == 16 ? 12 : 4;   // RSR2 (density pass): 16 greens, 1 px per texel
    if (!(b = src_at(&sr, o, s_wat_nl * 3))) { src_close(&sr); return 0; }
    for (int i = 0; i < s_wat_nl; i++) {
        int r = b[i * 3], g = b[i * 3 + 1], bl = b[i * 3 + 2];
        s_wat_pal[i] = RGB(r, g, bl);
        for (int k = 0; k < 4; k++) { int s = 140 + k * 29; s_wat_pal_dim[i][k] = RGB(r * s / 256, g * s / 256, bl * s / 256); }   // shade under the pipe walls
    }
    o += s_wat_nl * 3;
    s_wat_off = o; o += (long)s_wat_w * s_wat_h * s_wat_n;
    if (!(b = src_at(&sr, o, 4))) { src_close(&sr); return 0; }
    s_wall_w = b[0] | b[1] << 8; s_wall_h = b[2] | b[3] << 8; o += 4;
    s_wall_off[0] = o; o += (long)s_wall_w * s_wall_h * 4;
    s_wall_off[1] = o; o += (long)s_wall_w * s_wall_h * 4;
    if (o > sr.size || s_wall_w > 128) { src_close(&sr); return 0; }
    float hc = sqrtf((float)(RAFT_RP * RAFT_RP - RAFT_WH * RAFT_WH));
    for (int x = 0; x < s_wall_w; x++) {   // the wall's height above the water per strip column (left, right)
        int dl = RAFT_WH + s_wall_w - x, dr = RAFT_WH + 1 + x;
        if (dl > RAFT_RP - 1) dl = RAFT_RP - 1;
        if (dr > RAFT_RP - 1) dr = RAFT_RP - 1;
        s_wall_hcol[0][x] = (int)(hc - sqrtf((float)(RAFT_RP * RAFT_RP - dl * dl)));
        s_wall_hcol[1][x] = (int)(hc - sqrtf((float)(RAFT_RP * RAFT_RP - dr * dr)));
    }
    if (rg_active()) {   // GPU: streamed into textures, the file is never held whole
        s_room_src = &sr; int ok = room_build(raft_gpu_build, 1); s_room_src = NULL;
        if (ok) { src_close(&sr); room_rewarm(); return 1; }
    }
    u8 *whole = src_whole(&sr) ? src_take(&sr) : NULL;   // CPU drawing: the whole file
    src_close(&sr);
    if (!whole) return 0;
    s_raft_file = whole;
    s_raft_px = (const u32 *)(whole + s_raft_off); s_wat_px = whole + s_wat_off;
    s_wall_l = (const u32 *)(whole + s_wall_off[0]); s_wall_r = (const u32 *)(whole + s_wall_off[1]);
    return 1;
}
int gfx_raft_ready(void) { return raft_load(); }
int gfx_raft_gpu(void) { return rg_active() && s_raft_gpu; }
static inline u32 raft_hash(int x, int y)
{
    u32 h = ((u32)x * 374761393u + (u32)y * 668265263u) ^ 0x5bd1e995u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float raft_h01(int x, int y) { return raft_hash(x, y) * (1.0f / 4294967296.0f); }
// density pass 2026-12-15: water and foam 1 px per texel like the characters (PC preview: RS_DENS; on by default once approved)
static int raft_dens(void)
{
    static int d = -1;
#ifdef NXDK
    if (d < 0) d = 0;
#else
    if (d < 0) d = getenv("RS_DENS") != NULL;
#endif
    return d || s_wat_nl == 16;   // an RSR2 raft file is baked for 1 px per texel
}
// one 2 x 2 foam block with probability dens (the mockup's wakes: the water's own lighter greens, see-through)
static inline void foam_px(int x, int y, u32 c, int idx)
{
    if (s_ft.on) {
        int fx = x - s_ft.x0, fy = y - s_ft.y0;
        if ((unsigned)fx < (unsigned)s_ft.w && (unsigned)fy < (unsigned)s_ft.h) s_ft.buf[fy * s_ft.w + fx] = (u8)idx;
        return;
    }
    u32 *p = s_px + y * s_pitch + x; *p = blend(*p, c, 190);
}
static inline void raft_foam_block(int bx, int by, int seed_y, float dens)
{
    if (dens <= 0) return;
    if (raft_dens()) {   // the same cover, but each pixel its own speck
        int x = bx * 2, y = by * 2;
        if (x < 0 || y < 0 || x + 1 >= SCREEN_W || y + 1 >= SCREEN_H) return;
        for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
            float q = raft_h01(x + i, y + j + seed_y * 2); if (q >= dens) continue;
            int lt = q < dens * 0.3f; foam_px(x + i, y + j, lt ? RGB(104, 138, 50) : RGB(78, 112, 32), lt ? 1 : 2);
        }
        return;
    }
    float r = raft_h01(bx, by + seed_y);
    if (r >= dens) return;
    int lt = r < dens * 0.3f; u32 c = lt ? RGB(104, 138, 50) : RGB(78, 112, 32);
    int x = bx * 2, y = by * 2;
    if (x < 0 || y < 0 || x + 1 >= SCREEN_W || y + 1 >= SCREEN_H) return;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) foam_px(x + i, y + j, c, lt ? 1 : 2);
}
// GPU: foam goes into foam texture k with screen (x0, y0) at its texel (0, 0); foam_end uploads it and draws it
static void foam_begin(int k, int x0, int y0)
{
    FoamTex *ft = &s_foam[k];
    memset(ft->buf, 0, (size_t)ft->w * (ft->prev > ft->rows ? ft->prev : ft->rows));
    ft->x0 = x0; ft->y0 = y0;
    s_ft.buf = ft->buf; s_ft.x0 = x0; s_ft.y0 = y0; s_ft.w = ft->w; s_ft.h = ft->h; s_ft.on = 1;
}
static void foam_end(int k, int rows)
{
    FoamTex *ft = &s_foam[k];
    s_ft.on = 0;
    if (rows > ft->h) rows = ft->h;
    if (rows < 0) rows = 0;
    ft->cur ^= 1; ft->tex = ft->tx[ft->cur];
    int up = rows > ft->tprev[ft->cur] ? rows : ft->tprev[ft->cur];   // the rows this texture showed last time are cleared too
    if (ft->tx[0] == ft->tx[1] && ft->tprev[ft->cur ^ 1] > up) up = ft->tprev[ft->cur ^ 1];   // (one shared texture: last frame's rows)
    for (int r = 0; r < up; r++) rg_tex_put(ft->tex, 0, r, ft->buf + (size_t)r * ft->w, ft->w);
    ft->tprev[ft->cur] = rows;
    ft->prev = ft->rows = rows;
    static const u32 fp[3] = { 0, 0xBE000000u | RGB(104, 138, 50), 0xBE000000u | RGB(78, 112, 32) };   // alpha 190
    int pal = small_pal("foam", fp, 3);
    if (pal >= 0 && rows > 0) rg_pquad(ft->tex, pal, RG_ALPHA, (float)(ft->x0 + OX), (float)ft->y0, (float)(ft->x0 + ft->w + OX), (float)(ft->y0 + rows), 0, 0, (float)ft->w, (float)rows, 0xFFFFFFFF);
}
// the wakes' density per 2 x 2 block depends only on where the raft is on screen (it holds still but for shakes): kept
// in a byte table (density x 255), worked out again when the raft moves; the scrolling noise stays per frame
#define WAKE_TW 256
#define WAKE_TH 256
static u8 s_wake_tab[WAKE_TH][WAKE_TW]; static int s_wake_key[2] = { -99999, 0 };
static void raft_wakes(int sx, int sy, int sc)
{
    int rx0 = sx - s_raft_ax, rx1 = rx0 + s_raft_w, wb = sy + RAFT_WATERLINE;
    int by0 = wb >> 1, bx0 = (rx0 - 80) >> 1, nby = (SCREEN_H >> 1) - by0, nbx = ((rx1 + 80) >> 1) - bx0;
    if (nby > WAKE_TH) { by0 += nby - WAKE_TH; nby = WAKE_TH; }
    if (nbx > WAKE_TW) nbx = WAKE_TW;
    if (s_wake_key[0] != wb || s_wake_key[1] != rx0) {
        s_wake_key[0] = wb; s_wake_key[1] = rx0;
        int pxs[2] = { rx0 + 58, rx1 - 58 };
        for (int j = 0; j < nby; j++) for (int i = 0; i < nbx; i++) {
            int by = by0 + j, south = by * 2 - wb, x = (bx0 + i) * 2;
            float dens = 0;
            if (south >= 0) for (int q = 0; q < 2; q++) {
                float w = 18 + south * 0.3f + (raft_h01(by >> 1, pxs[q]) - 0.5f) * 8, d = fabsf(x - pxs[q] + sinf(by * 0.35f + pxs[q]) * 4);
                float v = expf(-MAXF(0, d - w) / 5) * expf(-south / 34.0f) * MINF(1, (south + 4) / 10.0f);
                if (v > dens) dens = v;
            }
            s_wake_tab[j][i] = (u8)(dens * 255 + 0.5f);
        }
    }
    for (int j = 0; j < nby; j++) {
        int by = by0 + j; const u8 *t = s_wake_tab[j];
        for (int i = 0; i < nbx; i++) if (t[i]) {
            int bx = bx0 + i;
            raft_foam_block(bx, by, -(sc >> 1), t[i] * (0.3f / 255) * (0.4f + 0.6f * raft_h01(bx >> 2, (by - (sc >> 2)) >> 2)));
        }
    }
}
// a frame wider than the pipe (PC, ultrawide): its walls' outer RAFT_FADE px go over into the dark round it
#define RAFT_FADE 62
static inline int raft_fade(int d) { return d >= RAFT_FADE ? 0 : 256 - d * d * (3 * RAFT_FADE - 2 * d) / (RAFT_FADE * RAFT_FADE) * 256 / RAFT_FADE; }   // d px from the wall's end: how dark (0..256)
static void raft_gpu(int sx, int sy, int pcx, int sc, float t)
{
    int frame = (int)(t * 20) % s_wat_n, dn = raft_dens();
    int wl = pcx - RAFT_WH, wr = pcx + RAFT_WH;
    rg_rect(RG_ALPHA, OX, 0, SCREEN_W, SCREEN_H, 0xFF000000u | RGB(10, 14, 10));
    // water: texel = (x - wl, y - scroll) (2 x 2 px per texel before the density pass), repeating
    u32 wp[16]; for (int i = 0; i < 16; i++) wp[i] = 0xFF000000u | (s_wat_pal[i < s_wat_nl ? i : 0] & 0xFFFFFF);
    int pal = small_pal("water", wp, 16);
    float xa = (float)(wl > 0 ? wl : 0), xb = (float)(wr < SCREEN_W ? wr : SCREEN_W), k = dn ? 1.0f : 0.5f;
    if (pal >= 0) wrap_rect(s_wat_tex[frame], pal, RG_ALPHA, xa, 0, xb, SCREEN_H, k, -wl * k, k, -sc * k, s_wat_w, s_wat_h, 0xFFFFFFFF);
    u32 sp[2] = { 0, 0xFF000000u | (s_wat_pal[s_wat_streak] & 0xFFFFFF) };
    int spal = small_pal("streak", sp, 2);
    if (spal >= 0) wrap_rect(s_streak_tex, spal, RG_ALPHA, xa, 0, xb, SCREEN_H, 1, 0, 1, (float)-sc, 1024, 140, 0xFFFFFFFF);
    for (int q = 0; q < 4; q++) {   // shade under the pipe walls: s_wat_pal_dim as black over the water
        u32 c = ga(256 - (140 + q * 29));
        rg_rect(RG_ALPHA, wl + q * 10 + OX, 0, 10, SCREEN_H, c);
        rg_rect(RG_ALPHA, wr - 10 - q * 10 + OX, 0, 10, SCREEN_H, c);
    }
    // pipe walls: each column's strip row = screen y + that column's height - scroll (runs of equal height in one go)
    for (int side = 0; side < 2; side++) {
        const Img32 *im = &s_wall_im[side]; int x0 = side ? wr : wl - s_wall_w, H = s_wall_h;
        for (int c0 = 0; c0 < s_wall_w; ) {
            int hc = s_wall_hcol[side][c0], c1 = c0 + 1;
            while (c1 < s_wall_w && s_wall_hcol[side][c1] == hc) c1++;
            int r0 = ((hc - sc) % H + H) % H;   // strip row at screen y = 0
            for (int y = 0; y < SCREEN_H; ) {
                int r = (r0 + y) % H, n = H - r; if (n > SCREEN_H - y) n = SCREEN_H - y;
                img32_region(im, RG_ALPHA, x0, y - r, c0, r, c1, r + n, 0xFFFFFFFF);
                y += n;
            }
            c0 = c1;
        }
        if (SCREEN_W > WIDE_W) for (int d = 0; d < RAFT_FADE; d++)
            rg_rect(RG_ALPHA, side ? x0 + s_wall_w - 1 - d : x0 + d, 0, 1, SCREEN_H, ga(raft_fade(d)) | RGB(10, 14, 10));
    }
    // wakes (CPU-worked foam into a texture)
    int rx0 = sx - s_raft_ax, wb = sy + RAFT_WATERLINE, fx = ((rx0 - 80) >> 1) * 2, fy = (wb >> 1) * 2;
    foam_begin(0, fx, fy);
    raft_wakes(sx, sy, sc);
    foam_end(0, SCREEN_H - fy);
    img32_draw(&s_raft_im, sx - s_raft_ax, sy - s_raft_ay, 0xFFFFFFFF);
}
// sx, sy = the deck centre on screen; pcx = the pipe's centre on screen; scroll = px the raft has travelled
// (the raft heads up the pipe, so water, walls and foam slide DOWN the screen: sample at y - scroll; fixed 0.9.2)
void gfx_raft(int sx, int sy, int pcx, float scroll, float t)
{
    if (!raft_load()) { gfx_clear(RGB(20, 34, 14)); return; }
    if (s_raft_gpu) { if (GPU_ON) raft_gpu(sx, sy, pcx, (int)scroll, t); else gfx_clear(RGB(10, 14, 10)); return; }
    int sc = (int)scroll, frame = (int)(t * 20) % s_wat_n;
    const u8 *wf = s_wat_px + (size_t)frame * s_wat_w * s_wat_h;
    int wl = pcx - RAFT_WH, wr = pcx + RAFT_WH;   // water spans [wl, wr)
    static u8 streak[FRAME_W_MAX + 1]; static int streak_ok;   // columns with streaks (this was two sines a pixel: 13x the time of the other rooms)
    if (!streak_ok) { streak_ok = 1; for (int x = 0; x <= FRAME_W_MAX; x++) streak[x] = sinf(x * 0.29f) * sinf(x * 0.071f + 1.3f) > 0.9f; }
    for (int y = 0; y < SCREEN_H; y++) {
        u32 *row = s_px + y * s_pitch;
        int dn = raft_dens(), wy = y - sc, by = dn ? wy : wy >> 1;
        const u8 *trow = wf + (size_t)(by & (s_wat_h - 1)) * s_wat_w;
        for (int x = (wl > 0 ? wl : 0); x < (wr < SCREEN_W ? wr : SCREEN_W); x++) {
            int bx = dn ? x - wl : (x - wl) >> 1, ci = trow[bx & (s_wat_w - 1)], edge = x - wl < wr - 1 - x ? x - wl : wr - 1 - x;
            // the mockup's short bright streaks drifting down
            int qx = dn ? x : x & ~1;
            if (streak[qx] && ((((dn ? wy : wy & ~1) + qx * 13) % 140) + 140) % 140 < 14) ci = s_wat_streak;
            row[x] = edge < 40 ? s_wat_pal_dim[ci][edge / 10] : s_wat_pal[ci];
        }
        // pipe walls: strip row = world y + the wall's height in that column
        for (int k = 0; k < s_wall_w; k++) {
            int xl = wl - s_wall_w + k, xr = wr + k;
            if (xl >= 0 && xl < SCREEN_W) { int r = (y + s_wall_hcol[0][k] - sc) % s_wall_h; if (r < 0) r += s_wall_h; row[xl] = s_wall_l[r * s_wall_w + k]; }
            if (xr >= 0 && xr < SCREEN_W) { int r = (y + s_wall_hcol[1][k] - sc) % s_wall_h; if (r < 0) r += s_wall_h; row[xr] = s_wall_r[r * s_wall_w + k]; }
            if (SCREEN_W > WIDE_W) {
                if (k < RAFT_FADE && xl >= 0) row[xl] = blend(row[xl], RGB(10, 14, 10), raft_fade(k));
                if (s_wall_w - 1 - k < RAFT_FADE && xr < SCREEN_W) row[xr] = blend(row[xr], RGB(10, 14, 10), raft_fade(s_wall_w - 1 - k));
            }
        }
        for (int x = 0; x < wl - s_wall_w && x < SCREEN_W; x++) row[x] = RGB(10, 14, 10);
        for (int x = wr + s_wall_w; x < SCREEN_W; x++) if (x >= 0) row[x] = RGB(10, 14, 10);
    }
    // wakes: two churned trails behind the pontoons, from the waterline down
    raft_wakes(sx, sy, sc);
    // the raft
    for (int j = 0; j < s_raft_h; j++) {
        int y = sy - s_raft_ay + j; if (y < 0 || y >= SCREEN_H) continue;
        u32 *row = s_px + y * s_pitch; const u32 *src = s_raft_px + (size_t)j * s_raft_w;
        for (int i = 0; i < s_raft_w; i++) {
            u32 p = src[i], a = p >> 24; if (!a) continue;
            int x = sx - s_raft_ax + i; if (x < 0 || x >= SCREEN_W) continue;
            row[x] = a == 255 ? (p & 0xFFFFFF) : blend(row[x], p & 0xFFFFFF, (int)a);
        }
    }
}
// foam around something swimming at screen (x, y) = its waterline middle; len = how far the collar trails behind
void gfx_raft_swim_foam(int x, int y, int len, float scroll)
{
    int sc = (int)scroll, gpu = s_raft_gpu && GPU_ON, fy = ((y - 70) >> 1) * 2;
    if (s_raft_gpu && !gpu) return;
    if (gpu) foam_begin(1, ((x - 120) >> 1) * 2, fy);
    // the collar's density relative to the swimmer: a byte table per x / y parity (+ len), worked out once
    static struct { int key; u8 *t; } cache[4]; int by0 = (y - 70) >> 1, bx0 = (x - 120) >> 1, nby = ((y + len) >> 1) - by0, nbx = ((x + 120) >> 1) - bx0;
    int ck = ((y & 1) << 1) | (x & 1), key = len * 4 + ck + 1;
    if (nby > 0 && nbx > 0 && nbx <= 128 && nby <= 512) {
        if (cache[ck].key != key) {
            if (!cache[ck].t) cache[ck].t = malloc(128 * 512);
            if (cache[ck].t) {
                for (int j = 0; j < nby; j++) for (int i = 0; i < nbx; i++) {
                    int by = by0 + j, bx = bx0 + i;
                    float t = (by * 2 - (y - 60)) / (float)len, w = 14 + MAXF(0, t) * 70, dx = fabsf((float)(bx * 2 - x));
                    float d = t < -0.05f ? 0 : 0.18f * expf(-fabsf(dx - w) / 7) * (1 - CLAMP(t, 0, 1));   // never over 0.18 (a byte below)
                    cache[ck].t[j * 128 + i] = (u8)(d * (255 / 0.18f) + 0.5f);
                }
                cache[ck].key = key;
            }
        }
        if (cache[ck].t && cache[ck].key == key)
            for (int j = 0; j < nby; j++) for (int i = 0; i < nbx; i++) {
                int v = cache[ck].t[j * 128 + i]; if (!v) continue;
                int by = by0 + j, bx = bx0 + i;
                raft_foam_block(bx, by, -(sc >> 1), v * (0.18f / 255) * (0.5f + 0.5f * raft_h01(bx >> 2, (by - (sc >> 2)) >> 2)));
            }
    }
    if (gpu) foam_end(1, ((y + len) >> 1) * 2 - fy);
}
// subtle darkening toward the screen edges (the Cave; Options can turn it off)
void gfx_vignette(int strength)
{
    static u8 lut[FRAME_H_MAX][FRAME_W_MAX / 4 + 1];   // multiplier per 4-px column (256 = none)
    static int built = -1, bw, bh;
    if (built != strength || bw != SCREEN_W || bh != SCREEN_H) {
        for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x <= SCREEN_W / 4; x++) {
            float u = (x * 4 - SCREEN_W / 2) / (SCREEN_W * 0.5f), v = (y - SCREEN_H / 2) / (SCREEN_H * 0.5f), r = sqrtf(u * u * 0.8f + v * v);
            float k = r < 0.62f ? 0 : MINF(1, (r - 0.62f) / 0.75f);
            int m = 255 - (int)(k * k * strength); lut[y][x] = (u8)(m < 0 ? 0 : m);
        }
        built = strength; bw = SCREEN_W; bh = SCREEN_H;
    }
    if (GPU_ON) {   // one black stamp, alpha = 255 - the multiplier, each texel 4 px wide (the table's columns). Its quarters lie
        // side by side: at full height it took a page of its own, and on the Xbox it was gone once numbers and text needed that
        // (views over 1020 px wide: thirds, or it wouldn't fit a stamp page)
        RgStamp st; u32 *px; int sd, W4 = SCREEN_W / 4 + 1, nq = W4 * 4 <= RG_PAGE_W ? 4 : 3, H4 = (SCREEN_H + nq - 1) / nq, sz[3] = { strength, SCREEN_W, SCREEN_H };
        int got = rg_stamp(rg_key(rg_key(0, "vig", 3), sz, sizeof sz), W4 * nq, H4, &st, &px, &sd);
        if (got == 0) for (int y = 0; y < SCREEN_H; y++) for (int x = 0; x < W4; x++) px[y % H4 * sd + y / H4 * W4 + x] = (u32)(255 - lut[y][x]) << 24;
        if (got >= 0) {
            rg_clip(0, 0, SCREEN_W, SCREEN_H);
            for (int q = 0; q < nq; q++)   // (the last piece can be a few rows short: it ends with the frame)
                rg_quad(st.page, RG_ALPHA, 0, (float)(q * H4), (float)(W4 * 4), (float)((q + 1) * H4), (float)(st.x + q * W4), st.y, (float)(st.x + (q + 1) * W4), (float)(st.y + H4), 0xFFFFFFFF, 0xFFFFFFFF);
            gpu_clip_view();
            return;
        }
    }
    for (int y = 0; y < SCREEN_H; y++) {
        u32 *row = s_px + y * s_pitch; const u8 *l = lut[y];
        for (int x = 0; x < SCREEN_W; x++) {
            int m = l[x >> 2]; if (m >= 255) { x = (x | 3); continue; }
            u32 p = row[x];
            row[x] = ((((p >> 16) & 255) * m >> 8) << 16) | ((((p >> 8) & 255) * m >> 8) << 8) | ((p & 255) * m >> 8);
        }
    }
}

// Baked Forest arena (assets/arena_map.dat, tools/arenabake.js, 2026-12-12): one 8-bit image of the whole pit as the
// arena camera can see it (the pit centre at -ox, -oy), drawn like the field map. Loaded the first time it is needed;
// without it the procedural round pit below is drawn. The file also carries the pit's radii (collision, game.c).
static u8 *s_abk_file; static int s_abk_tried, s_abk_w, s_abk_h, s_abk_ox, s_abk_oy, s_abk_rx, s_abk_ry;
static const u8 *s_abk_px; static u32 s_abk_pal[256], s_abk_edge;
static TImg s_abk_ti;   // GPU: the arena image as tiles (the file's pixels are freed then)
static int s_abk_ult;   // which file the loaded arena came from (Ultimate = Sil Dragon's snowfield)
static int arena_baked(void)
{
    if (s_abk_tried) return s_abk_px != NULL || s_abk_ti.tex != NULL;
    s_abk_tried = 1;
    s_abk_ult = s_gfx_ult;
    Src sr; if (!src_open(&sr, s_gfx_ult ? "arena_map_u.dat" : "arena_map.dat", !rg_active()) && (!s_gfx_ult || !src_open(&sr, "arena_map.dat", !rg_active()))) return 0;
    const u8 *h = src_at(&sr, 0, 20 + 768);
    if (!h || memcmp(h, "RSA1", 4)) { src_close(&sr); return 0; }
    s_abk_w = h[4] | h[5] << 8; s_abk_h = h[6] | h[7] << 8;
    s_abk_ox = (short)(h[8] | h[9] << 8); s_abk_oy = (short)(h[10] | h[11] << 8);
    s_abk_rx = h[12] | h[13] << 8; s_abk_ry = h[14] | h[15] << 8;
    if (20 + 768 + (long)s_abk_w * s_abk_h > sr.size || s_abk_rx <= 100 || s_abk_ry <= 100) { src_close(&sr); return 0; }
    for (int i = 0; i < 256; i++) s_abk_pal[i] = RGB(h[20 + i * 3], h[21 + i * 3], h[22 + i * 3]);
    const u8 *p0 = src_at(&sr, 20 + 768, 1); s_abk_edge = p0 ? s_abk_pal[p0[0]] : 0;
    if (timg_alloc(&s_abk_ti, s_abk_w, s_abk_h)) {   // GPU: streamed into tiles
        if (timg_src(&s_abk_ti, &sr, 20 + 768)) { src_close(&sr); return 1; }
        timg_free(&s_abk_ti);
    }
    if (src_whole(&sr)) { s_abk_file = src_take(&sr); s_abk_px = s_abk_file + 20 + 768; }
    src_close(&sr);
    return s_abk_px != NULL;
}
int gfx_arena_gpu(void) { return rg_active() && arena_baked() && s_abk_ti.tex != NULL; }
int gfx_arena_radii(int *rx, int *ry)
{
    if (!arena_baked()) return 0;
    *rx = s_abk_rx; *ry = s_abk_ry; return 1;
}
// ------------------------------------------------------------------ Vol Opt's room (assets/volopt_arena.dat, tools/volbake.js)
// The Mine's boss room: a hexagon one screen wide. Two 8-bit rooms (phase 1 lit with blue screens, phase 2 dark and
// broken) and ARGB layers: each back wall's screen set red (the face) or broken, the pillar, the red pillar, the body.
static u8 *s_vo_file; static int s_vo_tried, s_vo_w, s_vo_h, s_vo_ox, s_vo_oy, s_vo_rx, s_vo_cp, s_vo_wh;
static const u8 *s_vo_bg[2]; static long s_vo_bgoff[2]; static u32 s_vo_pal[2][256];
typedef struct { int w, h, ox, oy; const u32 *px; long off; } VoLayer;   // off: in the file (0 = no layer)
static VoLayer s_vo_ly[VO_NLAYERS];
// GPU: the two rooms as tiles, the layers as ARGB images (+ the hit-flash look of the ones that flash); file freed
static int s_vo_gpu; static TImg s_vo_ti[2]; static Img32 s_vo_im[VO_NLAYERS], s_vo_fl[VO_NLAYERS]; static u32 s_vo_edge[2];
static void vo_gpu_free(void)
{
    timg_free(&s_vo_ti[0]); timg_free(&s_vo_ti[1]);
    for (int i = 0; i < VO_NLAYERS; i++) { img32_free(&s_vo_im[i]); img32_free(&s_vo_fl[i]); }
    s_vo_gpu = 0;
}
static int vo_gpu_build(void)
{
    // 1: every texture
    for (int k = 0; k < 2; k++) if (!timg_alloc(&s_vo_ti[k], s_vo_w, s_vo_h)) goto nomem;
    for (int i = 0; i < VO_NLAYERS; i++) {
        const VoLayer *L = &s_vo_ly[i];
        if (!L->off) continue;
        int flashes = i <= VO_RED2 || i == VO_PILLAR_RED || i == VO_BODY;
        if (!img32_alloc(&s_vo_im[i], L->w, L->h) || (flashes && !img32_alloc(&s_vo_fl[i], L->w, L->h))) goto nomem;
    }
    // 2: the pixels
    for (int k = 0; k < 2; k++) {
        const u8 *p0 = src_at(s_room_src, s_vo_bgoff[k], 1); if (!p0) goto bad;
        s_vo_edge[k] = s_vo_pal[k][p0[0]];
        if (!timg_src(&s_vo_ti[k], s_room_src, s_vo_bgoff[k])) goto bad;
    }
    for (int i = 0; i < VO_NLAYERS; i++) {
        const VoLayer *L = &s_vo_ly[i];
        if (!L->off) continue;
        if (!img32_fill(&s_vo_im[i], s_room_src, L->off, 1)) goto bad;
        if (s_vo_fl[i].nx && !img32_fill(&s_vo_fl[i], s_room_src, L->off, 3)) goto bad;
    }
    s_vo_gpu = 1;
    return 1;
nomem:
    vo_gpu_free();
    return 0;
bad:
    vo_gpu_free();
    return -1;
}
static int s_vo_ult;   // which file the loaded room came from (Ultimate = red light)
static int vo_load(void)
{
    if (s_vo_tried) return s_vo_file != NULL || s_vo_gpu;
    s_vo_tried = 1;
    s_vo_ult = s_gfx_ult;
    Src sr; if (!src_open(&sr, s_gfx_ult ? "volopt_arena_u.dat" : "volopt_arena.dat", !rg_active()) && (!s_gfx_ult || !src_open(&sr, "volopt_arena.dat", !rg_active()))) return 0;
    const u8 *b = src_at(&sr, 0, 20);
    if (!b || memcmp(b, "RSV1", 4)) { src_close(&sr); return 0; }
    s_vo_w = b[4] | b[5] << 8; s_vo_h = b[6] | b[7] << 8; s_vo_ox = (short)(b[8] | b[9] << 8); s_vo_oy = (short)(b[10] | b[11] << 8);
    s_vo_rx = b[12] | b[13] << 8; s_vo_cp = b[14] | b[15] << 8; s_vo_wh = b[16] | b[17] << 8;
    long o = 20;
    for (int k = 0; k < 2; k++) {
        if (o + 768 + (long)s_vo_w * s_vo_h > sr.size || !(b = src_at(&sr, o, 768))) { src_close(&sr); return 0; }
        for (int i = 0; i < 256; i++) s_vo_pal[k][i] = RGB(b[i * 3], b[i * 3 + 1], b[i * 3 + 2]);
        s_vo_bgoff[k] = o + 768; o += 768 + (long)s_vo_w * s_vo_h;
    }
    memset(s_vo_ly, 0, sizeof s_vo_ly);
    if (!(b = src_at(&sr, o, 2))) { src_close(&sr); return 0; }
    int nl = b[0] | b[1] << 8; o += 2;
    for (int k = 0; k < nl && (b = src_at(&sr, o, 10)); k++) {
        int id = b[0], w = b[2] | b[3] << 8, h = b[4] | b[5] << 8;
        VoLayer L = { w, h, (short)(b[6] | b[7] << 8), (short)(b[8] | b[9] << 8), NULL, o + 10 };
        o += 10 + (long)w * h * 4;
        if (o > sr.size) break;
        if (id < VO_NLAYERS) s_vo_ly[id] = L;
    }
    if (rg_active()) {   // GPU: streamed into textures (sizes kept), the file is never held whole
        s_room_src = &sr; int ok = room_build(vo_gpu_build, 2); s_room_src = NULL;
        if (ok) { src_close(&sr); room_rewarm(); return 1; }
    }
    u8 *whole = src_whole(&sr) ? src_take(&sr) : NULL;   // CPU drawing: the whole file
    src_close(&sr);
    if (!whole) return 0;
    s_vo_file = whole;
    for (int k = 0; k < 2; k++) s_vo_bg[k] = whole + s_vo_bgoff[k];
    for (int i = 0; i < VO_NLAYERS; i++) s_vo_ly[i].px = s_vo_ly[i].off ? (const u32 *)(whole + s_vo_ly[i].off) : NULL;
    return 1;
}
int gfx_vo_ready(void) { return vo_load(); }
int gfx_vo_gpu(void) { return rg_active() && s_vo_gpu; }
// the room, hex centre at (sx, sy) on screen; dark = phase 2's room
void gfx_vo_room(int sx, int sy, int dark)
{
    if (!vo_load()) { gfx_clear(RGB(10, 14, 16)); return; }
    if (s_vo_gpu) {
        int k = dark ? 1 : 0, pal = timg_pal(k ? "vo1" : "vo0", 3, s_vo_pal[k]);
        if (!GPU_ON || pal < 0) { gfx_clear(s_vo_edge[k]); return; }
        rg_rect(RG_ALPHA, OX, 0, SCREEN_W, SCREEN_H, 0xFF000000u | s_vo_edge[k]);
        int dx = sx + s_vo_ox, dy = sy + s_vo_oy;   // image pixel (ix, iy) at screen (ix + dx, iy + dy)
        timg_draw(&s_vo_ti[k], pal, dx + OX, dy, -dx, -dy, SCREEN_W - dx, SCREEN_H - dy);
        return;
    }
    const u8 *img = s_vo_bg[dark ? 1 : 0]; const u32 *pal = s_vo_pal[dark ? 1 : 0]; u32 edge = pal[img[0]];
    for (int y = 0; y < SCREEN_H; y++) {
        u32 *row = s_px + y * s_pitch;
        int iy = y - sy - s_vo_oy;
        if (iy < 0 || iy >= s_vo_h) { for (int x = 0; x < SCREEN_W; x++) row[x] = edge; continue; }
        const u8 *src = img + (size_t)iy * s_vo_w; int ix0 = -sx - s_vo_ox;
        for (int x = 0; x < SCREEN_W; x++) { int ix = ix0 + x; row[x] = (unsigned)ix < (unsigned)s_vo_w ? pal[src[ix]] : edge; }
    }
}
// one layer: (x, y) = the hex centre (wall overlays) or the sprite's bottom centre; mode 1 = hit flash, 2 = dimmed;
// rows at or below clip_y are not drawn (a pillar sinking into the floor)
void gfx_vo_layer(int id, int x, int y, int mode, int clip_y)
{
    if (!vo_load() || id < 0 || id >= VO_NLAYERS) return;
    if (s_vo_gpu) {
        const Img32 *im = mode == 1 && s_vo_fl[id].nx ? &s_vo_fl[id] : &s_vo_im[id];
        if (!GPU_ON || !im->nx) return;
        u32 c = mode == 2 ? 0xFF808080u : mode >= 0x100 ? ga(mode & 255) | 0xFFFFFF : 0xFFFFFFFFu;
        const VoLayer *L = &s_vo_ly[id];
        int ye = clip_y < SCREEN_H ? clip_y : SCREEN_H;
        if (ye <= 0) return;
        rg_clip(OX, 0, OX + SCREEN_W, ye);
        img32_draw(im, x + L->ox, y + L->oy, c);
        gpu_clip_view();
        return;
    }
    if (!s_vo_ly[id].px) return;
    const VoLayer *L = &s_vo_ly[id];
    int x0 = x + L->ox, y0 = y + L->oy, ye = clip_y < SCREEN_H ? clip_y : SCREEN_H;
    for (int j = 0; j < L->h; j++) {
        int Y = y0 + j; if (Y < 0) continue; if (Y >= ye) break;
        u32 *row = s_px + Y * s_pitch; const u32 *src = L->px + (size_t)j * L->w;
        for (int i = 0; i < L->w; i++) {
            u32 c = src[i]; if (!(c >> 24)) continue;
            int X = x0 + i; if ((unsigned)X >= SCREEN_W) continue;
            c &= 0xFFFFFF;
            if (mode == 1) c = blend(c, RGB(255, 255, 255), 150);
            else if (mode == 2) c = (c >> 1) & 0x7F7F7F;
            else if (mode >= 0x100) c = blend(row[X], c, mode & 255);   // 0x100 + alpha: see-through (Vol Opt fading out, 0.9.3)
            row[X] = c;
        }
    }
}
void gfx_vo_geom(int *rx, int *cp1000, int *wh) { if (vo_load()) { *rx = s_vo_rx; *cp1000 = s_vo_cp; *wh = s_vo_wh; } }
int gfx_vo_layer_h(int id) { return vo_load() && id >= 0 && id < VO_NLAYERS ? s_vo_ly[id].h : 0; }

// ------------------------------------------------------------------ Dark Falz's arena (assets/falz_arena.dat, tools/falzbake.js)
// Day / night images of the round arena (8-bit, own palettes), the phase 4 platform rim (index 0 = see-through) over
// a screen-fixed sky, and the face-floor frames: the night floor is drawn here, moving, shaded toward the rim.
typedef struct { int w, h; const u8 *px; long off; u32 pal[256]; } FzImg;   // off: the pixels in the file
static u8 *s_fz_file; static int s_fz_tried, s_fz_ox, s_fz_oy, s_fz_rx, s_fz_ry, s_fz_cp, s_fz_wh, s_fz_p4x, s_fz_p4y, s_fz_nf;
static FzImg s_fz_day, s_fz_night, s_fz_p4, s_fz_back, s_fz_faces;
static u32 s_fz_fpal[8][256];   // the faces' palette, 8 shades (rim darkening)
// GPU: day / night / platform rim / sky as tiles, the face frames as repeating textures; the floor is drawn as an oval
// of polygons (one per shade band, cut by the faces' ring), textured in tile cells. File freed then.
static int s_fz_gpu, s_fz_ftex[16]; static TImg s_fz_ti[4]; static u32 s_fz_edge[2];
static void fz_gpu_free(void)
{
    for (int i = 0; i < 4; i++) timg_free(&s_fz_ti[i]);
    for (int i = 0; i < 16; i++) if (s_fz_ftex[i] > 0) { rg_tex_free(s_fz_ftex[i]); s_fz_ftex[i] = 0; }
    s_fz_gpu = 0;
}
static int fz_gpu_build(void)
{
    const FzImg *im[4] = { &s_fz_day, &s_fz_night, &s_fz_p4, &s_fz_back };
    if (s_fz_nf > 16) return -1;
    // 1: every texture
    for (int i = 0; i < 4; i++) if (!timg_alloc(&s_fz_ti[i], im[i]->w, im[i]->h)) goto nomem;
    for (int f = 0; f < s_fz_nf; f++) if ((s_fz_ftex[f] = rg_tex_new(8, 8)) < 0) { s_fz_ftex[f] = 0; goto nomem; }
    // 2: the pixels (the file in order: day, night, phase 4 rim, backdrop, faces)
    const u8 *e0 = src_at(s_room_src, s_fz_day.off, 1); if (!e0) goto bad;
    s_fz_edge[0] = s_fz_day.pal[e0[0]];
    if (!(e0 = src_at(s_room_src, s_fz_night.off, 1))) goto bad;
    s_fz_edge[1] = s_fz_night.pal[e0[0]];
    for (int i = 0; i < 4; i++) if (!timg_src(&s_fz_ti[i], s_room_src, im[i]->off)) goto bad;
    for (int f = 0; f < s_fz_nf; f++)
        for (int y = 0; y < 256; y++) {
            const u8 *p = src_at(s_room_src, s_fz_faces.off + (long)f * 65536 + y * 256, 256);
            if (!p) goto bad;
            rg_tex_put(s_fz_ftex[f], 0, y, p, 256);
        }
    s_fz_gpu = 1;
    return 1;
nomem:
    fz_gpu_free();
    return 0;
bad:
    fz_gpu_free();
    return -1;
}
static int fz_img(Src *sr, long *o, FzImg *im, int w, int h)
{
    const u8 *b = src_at(sr, *o, 768);
    if (!b || *o + 768 + (long)w * h > sr->size) return 0;
    im->w = w; im->h = h;
    for (int i = 0; i < 256; i++) im->pal[i] = RGB(b[i * 3], b[i * 3 + 1], b[i * 3 + 2]);
    im->px = NULL; im->off = *o + 768; *o += 768 + (long)w * h; return 1;
}
static int fz_s16(const u8 *b, long o) { return (short)(b[o] | b[o + 1] << 8); }
static int falz_load(void)
{
    if (s_fz_tried) return s_fz_file != NULL || s_fz_gpu;
    s_fz_tried = 1;
    Src sr; if (!src_open(&sr, "falz_arena.dat", !rg_active())) return 0;
    const u8 *b = src_at(&sr, 0, 20);
    if (!b || memcmp(b, "RSF1", 4)) { src_close(&sr); return 0; }
    int W = fz_s16(b, 4), H = fz_s16(b, 6); s_fz_ox = fz_s16(b, 8); s_fz_oy = fz_s16(b, 10);
    s_fz_rx = fz_s16(b, 12); s_fz_ry = fz_s16(b, 14); s_fz_cp = fz_s16(b, 16); s_fz_wh = fz_s16(b, 18);
    long o = 20; int ok = fz_img(&sr, &o, &s_fz_day, W, H) && fz_img(&sr, &o, &s_fz_night, W, H);
    if (ok && (b = src_at(&sr, o, 8))) { int w = fz_s16(b, 0), h = fz_s16(b, 2); s_fz_p4x = fz_s16(b, 4); s_fz_p4y = fz_s16(b, 6); o += 8; ok = fz_img(&sr, &o, &s_fz_p4, w, h); } else ok = 0;
    if (ok && (b = src_at(&sr, o, 4))) { int w = fz_s16(b, 0), h = fz_s16(b, 2); o += 4; ok = fz_img(&sr, &o, &s_fz_back, w, h); } else ok = 0;
    if (ok && (b = src_at(&sr, o, 6))) { s_fz_nf = fz_s16(b, 0); int w = fz_s16(b, 2), h = fz_s16(b, 4); o += 6; ok = s_fz_nf > 0 && w == 256 && h == 256 && fz_img(&sr, &o, &s_fz_faces, w, h * s_fz_nf); } else ok = 0;
    if (!ok) { src_close(&sr); return 0; }
    for (int s = 0; s < 8; s++) for (int i = 0; i < 256; i++) { u32 c = s_fz_faces.pal[i]; int k = 179 + s * 11;   // 0.70 .. 1.0
        s_fz_fpal[s][i] = RGB(((c >> 16) & 255) * k >> 8, ((c >> 8) & 255) * k >> 8, (c & 255) * k >> 8); }
    {   // the night picture's floor area is filler (index 0, magenta): where the faces floor, a 64-sided oval, ends a pixel early it showed
        // as a magenta line round the arena. The filler gets the floor's own rim tone instead
        u32 r = 0, g = 0, bl = 0; for (int i = 0; i < 256; i++) { u32 c = s_fz_fpal[0][i]; r += (c >> 16) & 255; g += (c >> 8) & 255; bl += c & 255; }
        s_fz_night.pal[0] = RGB(r / 256, g / 256, bl / 256); }
    if (rg_active()) {   // GPU: streamed into textures (sizes + palettes kept), the file is never held whole
        s_room_src = &sr; ok = room_build(fz_gpu_build, 4); s_room_src = NULL;
        if (ok) { src_close(&sr); room_rewarm(); return 1; }
    }
    u8 *whole = src_whole(&sr) ? src_take(&sr) : NULL;   // CPU drawing: the whole file
    src_close(&sr);
    if (!whole) return 0;
    s_fz_file = whole;
    FzImg *all[5] = { &s_fz_day, &s_fz_night, &s_fz_p4, &s_fz_back, &s_fz_faces };
    for (int i = 0; i < 5; i++) all[i]->px = whole + all[i]->off;
    return 1;
}
int gfx_falz_ready(void) { return falz_load(); }
int gfx_falz_gpu(void) { return rg_active() && s_fz_gpu; }
// the floor: an oval of bands (shade 0 at the rim .. 7 inside, as the CPU's (1 - r^2) * 30 steps), each band cut in
// FZ_SEG pieces; clip = a convex polygon the faces stay inside (the spreading ring), NULL = the whole floor
#define FZ_SEG 64

static u32 s_fz_face_a = 0xFF000000u;   // the faces floor's alpha (phase 5 fades the platform out)
static void fz_faces_gpu(int sx, int sy, const FalzView *v, const P2 *clip, int cn, float ccx, float ccy, float crx, float cry)
{
    const float rx = (float)s_fz_rx, ry = (float)s_fz_ry, cp = s_fz_cp / 1000.0f;
    static const float r2b[8] = { 1.0f, 29 / 30.0f, 28 / 30.0f, 27 / 30.0f, 26 / 30.0f, 25 / 30.0f, 24 / 30.0f, 0.77f };
    static P2 E[8][FZ_SEG];
    for (int b = 0; b < 8; b++) { float r = sqrtf(r2b[b]); ell_poly(E[b], (float)sx, (float)sy, rx * r, ry * r, FZ_SEG); }
    int fr = ((int)(v->t * 6)) % s_fz_nf, tex = s_fz_ftex[fr];
    int pal = timg_pal("fzf", 3, s_fz_faces.pal);
    if (pal < 0) return;
    // texel = (1.5 (x - sx) + 9 t, 1.5 (y - sy) / cp), as the CPU's tu / tv, less where in its pixel the GPU samples
    // (PC renderers: the pixel centre, x + 0.5; the Xbox: x + 0.25 after the vertex bias on the NV2A - xemu samples at
    // x + 0.75, a sub-texel shift there); rows above the
    // centre round toward zero on the CPU ((int) of a negative), so they take one texel more
#ifdef NXDK
    const float smx = 0.25f, smy = 0.25f;
#else
    const float smx = 0.5f, smy = 0.5f;
#endif
    float su = 1.5f, ou = -1.5f * sx + v->t * 9 - smx * su + 0.001f, sv = 1.5f / cp, ov = -sy * sv - smy * sv + 0.001f;
    for (int b = 0; b < 8; b++) {
        int k = b < 7 ? 179 + b * 11 : 255;
        u32 c = s_fz_face_a | (u32)k << 16 | (u32)k << 8 | (u32)k;
        int pieces = b < 7 ? FZ_SEG : 1;
        for (int i = 0; i < pieces; i++) {
            P2 q[PMAX]; int n;
            if (b < 7) { int j = (i + 1) % FZ_SEG; q[0] = E[b][i]; q[1] = E[b][j]; q[2] = E[b + 1][j]; q[3] = E[b + 1][i]; n = 4; }
            else { memcpy(q, E[7], sizeof(P2) * FZ_SEG); n = FZ_SEG; }
            float x0 = q[0].x, x1 = x0, y0 = q[0].y, y1 = y0;
            for (int m = 1; m < n; m++) { x0 = MINF(x0, q[m].x); x1 = MAXF(x1, q[m].x); y0 = MINF(y0, q[m].y); y1 = MAXF(y1, q[m].y); }
            if (x1 <= 0 || x0 >= SCREEN_W || y1 <= 0 || y0 >= SCREEN_H) continue;
            if (clip) {
                if (x1 <= ccx - crx || x0 >= ccx + crx || y1 <= ccy - cry || y0 >= ccy + cry) continue;
                int all_in = 1;
                for (int m = 0; m < n && all_in; m++) { float a = (q[m].x - ccx) / crx, d = (q[m].y - ccy) / cry; all_in = a * a + d * d < 0.995f; }
                if (!all_in && (n = pclip_poly(q, n, clip, cn)) < 3) continue;
            }
            for (int half = 0; half < 2; half++) {   // above the centre row, then from it down
                P2 h[PMAX]; memcpy(h, q, sizeof(P2) * n);
                int m = half ? pclip_rect(h, n, 0, (float)(sy > 0 ? sy : 0), SCREEN_W, SCREEN_H) : pclip_rect(h, n, 0, 0, SCREEN_W, (float)(sy < SCREEN_H ? sy : SCREEN_H));
                if (m >= 3) pcells(h, m, su, ou, sv, ov + (half ? 0 : 1), 256, 256, cell_wrap, &tex, pal, RG_ALPHA, c);
            }
        }
    }
}
static void fz_room_gpu(int sx, int sy, const FalzView *v)
{
    const float rx = (float)s_fz_rx, ry = (float)s_fz_ry, cp = s_fz_cp / 1000.0f;
    int dx = sx + s_fz_ox, dy = sy + s_fz_oy;   // day / night pixel (ix, iy) at screen (ix + dx, iy + dy)
    if (v->mode == 2) {   // the sky (screen-fixed, scrolled by par), the platform rim over it
        const TImg *bk = &s_fz_ti[3]; int pb = timg_pal("fzb", 3, s_fz_back.pal), pp;
        if (pb < 0) return;
        rg_rect(RG_ALPHA, OX, 0, SCREEN_W, SCREEN_H, 0xFF000000u | s_fz_back.pal[0]);
        int st = ((v->par % bk->w) + bk->w) % bk->w;
        for (int x = 0; x < SCREEN_W; ) {   // screen x shows column (x + par) mod w
            int ix = (st + x) % bk->w, n = bk->w - ix; if (n > SCREEN_W - x) n = SCREEN_W - x;
            timg_draw(bk, pb, x - ix + OX, 0, ix, 0, ix + n, SCREEN_H);
            x += n;
        }
        { u32 e[256]; for (int i = 0; i < 256; i++) e[i] = i ? 0xFF000000u | (s_fz_p4.pal[i] & 0xFFFFFF) : 0;
          uint64_t key = rg_key(rg_key(0, "fzp4", 4), e, 1024); pp = rg_pal(key, NULL); if (pp < 0) pp = rg_pal(key, e); }
        int px = sx + s_fz_p4x, py = sy + s_fz_p4y, fa = (int)((1 - CLAMP(v->gone, 0.0f, 1.0f)) * 255);   // fa: the platform (rim + faces)
        if (fa <= 0) return;
        if (pp >= 0) timg_draw_c(&s_fz_ti[2], pp, px + OX, py, -px, -py, SCREEN_W - px, SCREEN_H - py, ga(fa) | 0xFFFFFF);
        s_fz_face_a = ga(fa); fz_faces_gpu(sx, sy, v, NULL, 0, 0, 0, 0, 0); s_fz_face_a = 0xFF000000u;
        return;
    }
    int k = v->mode == 1 ? 1 : 0, pal = timg_pal(k ? "fzn" : "fzd", 3, k ? s_fz_night.pal : s_fz_day.pal);
    if (pal < 0) return;
    rg_rect(RG_ALPHA, OX, 0, SCREEN_W, SCREEN_H, 0xFF000000u | s_fz_edge[k]);
    timg_draw(&s_fz_ti[k], pal, dx + OX, dy, -dx, -dy, SCREEN_W - dx, SCREEN_H - dy);
    if (v->mode == 1) { fz_faces_gpu(sx, sy, v, NULL, 0, 0, 0, 0, 0); return; }
    int night_a = (int)(CLAMP(v->night, 0.0f, 1.0f) * 256);
    if (night_a) {   // night over everything, then the floor again: day darkened (blend toward c / 4 by 3/4 of night_a)
        int pn = timg_pal("fzn", 3, s_fz_night.pal);
        if (pn >= 0) {
            timg_draw_c(&s_fz_ti[1], pn, dx + OX, dy, -dx, -dy, SCREEN_W - dx, SCREEN_H - dy, ga(night_a) | 0xFFFFFF);
        }
        P2 fl[PMAX]; int n = ell_poly(fl, (float)sx, (float)sy, rx, ry, FZ_SEG);
        n = pclip_rect(fl, n, 0, 0, SCREEN_W, SCREEN_H);
        int g = 256 - night_a * 9 / 16; if (g > 255) g = 255;
        pcells(fl, n, 1, (float)-dx, 1, (float)-dy, TI_SZ, TI_SZ, cell_timg, &s_fz_ti[0], pal, RG_ALPHA, 0xFF000000u | (u32)g << 16 | (u32)g << 8 | (u32)g);
    }
    if (v->ring > 0) {   // phase 1's spreading faces: a purple edge, the faces inside it
        float ccx = sx + v->rx, ccy = sy + v->ry * cp, inner = fabsf(v->ring - 12);
        P2 ro[FZ_SEG], fl[FZ_SEG], pu[PMAX];
        ell_poly(ro, ccx, ccy, v->ring, v->ring * cp, FZ_SEG);
        ell_poly(fl, (float)sx, (float)sy, rx - 1.5f, ry - 1.5f, FZ_SEG);   // a pixel inside the floor's edge: the faces
        if (inner < v->ring) {                                              // cover it there, no purple slivers
            memcpy(pu, ro, sizeof ro);
            int n = pclip_poly(pu, FZ_SEG, fl, FZ_SEG);
            n = pclip_rect(pu, n, 0, 0, SCREEN_W, SCREEN_H);
            if (n >= 3) pfan(-1, -1, RG_ALPHA, pu, n, 0, 0, 0, 0, 0xFF000000u | RGB(150, 110, 230));
            P2 ri[FZ_SEG]; ell_poly(ri, ccx, ccy, inner, inner * cp, FZ_SEG);
            fz_faces_gpu(sx, sy, v, ri, FZ_SEG, ccx, ccy, inner, inner * cp);
        } else fz_faces_gpu(sx, sy, v, ro, FZ_SEG, ccx, ccy, v->ring, v->ring * cp);
    }
}
void gfx_falz_geom(int *rx, int *ry, int *wh, int *w, int *h, int *ox, int *oy)
{
    if (!falz_load()) return;
    *rx = s_fz_rx; *ry = s_fz_ry; *wh = s_fz_wh; *w = s_fz_day.w; *h = s_fz_day.h; *ox = s_fz_ox; *oy = s_fz_oy;
}
void gfx_falz_room(int sx, int sy, const FalzView *v)
{
    if (!falz_load()) { gfx_clear(RGB(8, 6, 14)); return; }
    if (s_fz_gpu) { if (GPU_ON) fz_room_gpu(sx, sy, v); else gfx_clear(RGB(8, 6, 14)); return; }
    const float cp = s_fz_cp / 1000.0f, rx = (float)s_fz_rx, ry = (float)s_fz_ry;
    const int fr = ((int)(v->t * 6)) % s_fz_nf;   // PSO's face floor animation, 6 frames a second
    const u8 *ftex = s_fz_faces.px + (size_t)fr * 65536;
    const int drift = (int)(v->t * 9 * 65536), night_a = (int)(CLAMP(v->night, 0.0f, 1.0f) * 256);
    const float ring2 = v->ring * v->ring, ringe2 = (v->ring - 12) * (v->ring - 12);
    const int gone = v->mode == 2 ? (int)(CLAMP(v->gone, 0.0f, 1.0f) * 256) : 0;   // phase 5: the platform fades into the sky
    for (int y = 0; y < SCREEN_H; y++) {
        u32 *row = s_px + y * s_pitch;
        int iy = y - sy - s_fz_oy; if (iy < 0) iy = 0; else if (iy >= s_fz_day.h) iy = s_fz_day.h - 1;
        const u8 *dsrc = s_fz_day.px + (size_t)iy * s_fz_day.w, *nsrc = s_fz_night.px + (size_t)iy * s_fz_day.w;
        const int dy = y - sy; const float gy = dy / ry, gy2 = gy * gy;
        int fx0 = 1, fx1 = 0;   // the floor's screen columns on this row
        if (gy2 < 1) { int half = (int)(rx * sqrtf(1 - gy2)); fx0 = sx - half; fx1 = sx + half; }
        const int tv = ((int)(dy / cp * 1.5f)) & 255;
        const u8 *frow = ftex + tv * 256;
        const float dyr = dy / cp - v->ry;   // ground px from the ring centre (mode 0)
        // phase 4: platform rim rows + backdrop rows
        const int p4y = y - sy - s_fz_p4y, by = y < s_fz_back.h ? y : s_fz_back.h - 1;
        const u8 *p4src = (unsigned)p4y < (unsigned)s_fz_p4.h ? s_fz_p4.px + (size_t)p4y * s_fz_p4.w : NULL, *bsrc = s_fz_back.px + (size_t)by * s_fz_back.w;
        for (int x = 0; x < SCREEN_W; x++) {
            int ix = x - sx - s_fz_ox; if (ix < 0) ix = 0; else if (ix >= s_fz_day.w) ix = s_fz_day.w - 1;
            u32 c;
            int floor = x >= fx0 && x <= fx1, face = floor && v->mode != 0;
            if (floor && v->mode == 0 && v->ring > 0) { float ddx = (float)(x - sx) - v->rx, d2 = ddx * ddx + dyr * dyr; face = d2 < ring2; if (face && d2 > ringe2) { row[x] = RGB(150, 110, 230); continue; } }
            if (face) {
                float gx = (x - sx) / rx, r2 = gx * gx + gy2; int sh = r2 < 0.77f ? 7 : (int)((1 - r2) * 30); if (sh < 0) sh = 0; else if (sh > 7) sh = 7;
                int tu = (((x - sx) * 98304 + drift) >> 16) & 255;   // 1.5 texels a px, drifting
                c = s_fz_fpal[sh][frow[tu]];
            } else if (v->mode == 2) {
                int px4 = x - sx - s_fz_p4x; u8 k = p4src && (unsigned)px4 < (unsigned)s_fz_p4.w ? p4src[px4] : 0;
                c = k ? s_fz_p4.pal[k] : s_fz_back.pal[bsrc[(unsigned)(x + v->par) % (unsigned)s_fz_back.w]];
            } else if (v->mode == 1) c = s_fz_night.pal[nsrc[ix]];
            else {
                c = s_fz_day.pal[dsrc[ix]];
                if (night_a) c = floor ? blend(c, (c >> 2) & 0x3F3F3F, night_a * 3 / 4) : blend(c, s_fz_night.pal[nsrc[ix]], night_a);
            }
            if (gone && (face || (v->mode == 2 && c != s_fz_back.pal[bsrc[(unsigned)(x + v->par) % (unsigned)s_fz_back.w]])))
                c = blend(c, s_fz_back.pal[bsrc[(unsigned)(x + v->par) % (unsigned)s_fz_back.w]], gone);
            row[x] = c;
        }
    }
}

// Ultimate phase 5: PSO's form 3 floor glyph (assets/falz_glyph.dat, tools/fz5glyph.js): the DARK FALZ rings + emblem
// tiles of map_darkfalz00 section 2, projected + baked 1:1, drawn additively over the sky. Loaded in phase 4's white
// flash; on the GPU the phase 1-3 floors (day + night, ~3.3 MB, never drawn again this fight) are let go to make room,
// and the whole room is read again the next time it is needed. 'RSGL' u16 w, h, s16 cx, cy, 768 pal, w*h px.
static TImg s_fg_ti, s_rb_ti; static u8 *s_fg_px; static u32 s_rb_pal[256]; static long s_rb_off;   // + the sky rainbow (256x256, after the glyph)
 static int s_fg_w, s_fg_h, s_fg_cx, s_fg_cy, s_fg_tried, s_fz_partial; static u32 s_fg_pal[256];
static long s_fg_off;
static int fg_build(void)
{
    if (!timg_alloc(&s_fg_ti, s_fg_w, s_fg_h) || !timg_alloc(&s_rb_ti, 256, 256)) { timg_free(&s_fg_ti); return 0; }
    return timg_src(&s_fg_ti, s_room_src, s_fg_off) && timg_src(&s_rb_ti, s_room_src, s_rb_off) ? 1 : -1;
}
void gfx_falz_glyph_free(void)
{
    timg_free(&s_fg_ti); timg_free(&s_rb_ti); free(s_fg_px); s_fg_px = NULL; s_fg_tried = 0;
    if (s_fz_partial) { fz_gpu_free(); s_fz_tried = 0; s_fz_partial = 0; }   // day / night went: the room is read whole next time
}
int gfx_falz_glyph_load(void)
{
    if (s_fg_tried) return s_fg_ti.tex != NULL || s_fg_px != NULL;
    s_fg_tried = 1;
    Src sr; if (!src_open(&sr, "falz_glyph.dat", !rg_active())) return 0;
    const u8 *b = src_at(&sr, 0, 12 + 768);
    if (!b || memcmp(b, "RSGL", 4)) { src_close(&sr); return 0; }
    s_fg_w = fz_s16(b, 4); s_fg_h = fz_s16(b, 6); s_fg_cx = fz_s16(b, 8); s_fg_cy = fz_s16(b, 10);
    for (int i = 0; i < 256; i++) s_fg_pal[i] = RGB(b[12 + i * 3], b[12 + i * 3 + 1], b[12 + i * 3 + 2]);
    s_fg_off = 12 + 768;
    s_rb_off = 0;
    { const u8 *r = src_at(&sr, s_fg_off + (long)s_fg_w * s_fg_h, 8 + 768);
      if (r && !memcmp(r, "RSRB", 4) && fz_s16(r, 4) == 256 && fz_s16(r, 6) == 256) { for (int i = 0; i < 256; i++) s_rb_pal[i] = RGB(r[8 + i * 3], r[8 + i * 3 + 1], r[8 + i * 3 + 2]); s_rb_off = s_fg_off + (long)s_fg_w * s_fg_h + 8 + 768; }
      if (!s_rb_off) { src_close(&sr); return 0; } }
    if (rg_active()) {
        if (s_fz_gpu) { timg_free(&s_fz_ti[0]); timg_free(&s_fz_ti[1]); s_fz_partial = 1; }   // phases 1-3 floors: not drawn again
        s_room_src = &sr; int ok = room_build(fg_build, 8); s_room_src = NULL;
        src_close(&sr); room_rewarm();
        return ok;
    }
    u8 *whole = src_whole(&sr) ? src_take(&sr) : NULL;
    src_close(&sr);
    if (!whole) return 0;
    s_fg_px = whole;
    return 1;
}
// phase 5's sky: PSO's sky-dome rainbow (texture 51) scrolling over the backdrop, additive, strongest at the top and gone by
// the skyline (screen y 250); one texture repeat = 520 x 300 px; scroll in px, brightness k 0..256
#define RB_H 250
void gfx_falz_rainbow(float scroll, int k)
{
    if (k <= 0 || !gfx_falz_glyph_load()) return;
    if (k > 256) k = 256;
    const float su = 256.0f / 520, sv = 256.0f / 300;
    float off = fmodf(scroll, 520.0f); if (off < 0) off += 520;
    if (s_rb_ti.tex) {
        if (!GPU_ON) return;
        u32 e[256]; for (int i = 0; i < 256; i++) e[i] = 0xFF000000u | (s_rb_pal[i] & 0xFFFFFF);
        uint64_t key = rg_key(rg_key(0, "fzrainbow", 9), e, 1024); int pl = rg_pal(key, NULL); if (pl < 0) pl = rg_pal(key, e);
        if (pl < 0) return;
        for (int y = 0; y < RB_H; y += 10) {   // strips: the fade toward the skyline
            int g = (int)(powf(1 - (y + 5) / (float)RB_H, 1.2f) * 0.55f * k); if (g <= 0) continue; if (g > 255) g = 255;
            u32 c = 0xFF000000u | (u32)g * 0x010101u;
            for (float x = 0; x < SCREEN_W; ) {   // pieces between the texture's wrap points
                float u0 = fmodf((x + off) * su, 256.0f), w = (256.0f - u0) / su; if (x + w > SCREEN_W) w = SCREEN_W - x;
                rg_pquad(s_rb_ti.tex[0], pl, RG_ADD, x + OX, (float)y, x + w + OX, (float)(y + 10), u0, y * sv, u0 + w * su, (y + 10) * sv, c);
                x += w;
            }
        }
        return;
    }
    const u8 *rb = s_fg_px + s_rb_off;
    for (int y = 0; y < RB_H; y++) {
        int g = (int)(powf(1 - y / (float)RB_H, 1.2f) * 0.55f * k); if (g <= 0) continue;
        u32 *row = s_px + y * s_pitch; const u8 *src = rb + ((int)(y * sv) & 255) * 256;
        for (int x = 0; x < SCREEN_W; x++) row[x] = add_sat(row[x], col_scale(s_rb_pal[src[(int)((x + off) * su) & 255]], g));
    }
}
// the glyph with the arena centre at screen (sx, sy), brightness k 0..256
void gfx_falz_glyph(int sx, int sy, int k)
{
    if (k <= 0 || !gfx_falz_glyph_load()) return;
    if (k > 256) k = 256;
    int dx = sx - s_fg_cx, dy = sy - s_fg_cy;   // image pixel (ix, iy) at screen (ix + dx, iy + dy)
    if (s_fg_ti.tex) {
        if (!GPU_ON) return;
        u32 e[256]; for (int i = 0; i < 256; i++) e[i] = 0xFF000000u | (s_fg_pal[i] & 0xFFFFFF);
        uint64_t key = rg_key(rg_key(0, "fzglyph", 7), e, 1024); int pl = rg_pal(key, NULL); if (pl < 0) pl = rg_pal(key, e);
        if (pl < 0) return;
        const TImg *im = &s_fg_ti; u32 c = 0xFF000000u | (u32)(k >= 256 ? 255 : k) * 0x010101u;
        int ix0 = -dx, iy0 = -dy, ix1 = SCREEN_W - dx, iy1 = SCREEN_H - dy;
        if (ix0 < 0) ix0 = 0; if (iy0 < 0) iy0 = 0; if (ix1 > im->w) ix1 = im->w; if (iy1 > im->h) iy1 = im->h;
        for (int ty = iy0 >> TI_LOG; ty <= (iy1 - 1) >> TI_LOG && iy1 > iy0; ty++)
            for (int tx = ix0 >> TI_LOG; tx <= (ix1 - 1) >> TI_LOG && ix1 > ix0; tx++) {
                int a0 = tx * TI_SZ, b0 = ty * TI_SZ;
                int x0 = ix0 > a0 ? ix0 : a0, x1 = ix1 < a0 + TI_SZ ? ix1 : a0 + TI_SZ, y0 = iy0 > b0 ? iy0 : b0, y1 = iy1 < b0 + TI_SZ ? iy1 : b0 + TI_SZ;
                rg_pquad(im->tex[ty * im->nx + tx], pl, RG_ADD, (float)(x0 + dx + OX), (float)(y0 + dy), (float)(x1 + dx + OX), (float)(y1 + dy),
                         (float)(x0 - a0), (float)(y0 - b0), (float)(x1 - a0), (float)(y1 - b0), c);
            }
        return;
    }
    const u8 *px = s_fg_px + s_fg_off;
    for (int y = 0; y < SCREEN_H; y++) {
        int iy = y - dy; if ((unsigned)iy >= (unsigned)s_fg_h) continue;
        u32 *row = s_px + y * s_pitch; const u8 *src = px + (size_t)iy * s_fg_w;
        for (int x = 0; x < SCREEN_W; x++) { int ix = x - dx; if ((unsigned)ix >= (unsigned)s_fg_w) continue; u8 v = src[ix]; if (v) row[x] = add_sat(row[x], k >= 256 ? s_fg_pal[v] : col_scale(s_fg_pal[v], k)); }
    }
}

// GPU runs: a new run lets go of the other stages' boss rooms (their textures are 2-6 MB each; loaded again when reached)
// a run on the other difficulty kind: the Dragon arena / Vol Opt room loaded for the last run is the wrong look
static void rooms_ult_check(void)
{
    if (s_abk_tried && s_abk_ult != s_gfx_ult) { timg_free(&s_abk_ti); free(s_abk_file); s_abk_file = NULL; s_abk_px = NULL; s_abk_tried = 0; }
    if (s_vo_tried && s_vo_ult != s_gfx_ult) { vo_gpu_free(); free(s_vo_file); s_vo_file = NULL; s_vo_tried = 0; }
}
void gfx_rooms_drop(int area)
{
    gfx_falz_glyph_free();
    if (area != AREA_CAVE && (s_raft_file || s_raft_gpu)) { raft_gpu_free(); free(s_raft_file); s_raft_file = NULL; s_raft_tried = 0; }
    if (area != AREA_MINE && (s_vo_file || s_vo_gpu)) { vo_gpu_free(); free(s_vo_file); s_vo_file = NULL; s_vo_tried = 0; }
    if (area != AREA_RUINS && (s_fz_file || s_fz_gpu)) { fz_gpu_free(); free(s_fz_file); s_fz_file = NULL; s_fz_tried = 0; }
}
void gfx_arena(int cam_x, int cam_y, int cx, int cy, int R)
{
    if (arena_baked() && s_abk_ti.tex) {   // GPU: the edge colour, then the image's visible part
        int pal = timg_pal("arena", 5, s_abk_pal);
        if (!GPU_ON || pal < 0) { gfx_clear(s_abk_edge); return; }
        rg_rect(RG_ALPHA, OX, 0, SCREEN_W, SCREEN_H, 0xFF000000u | s_abk_edge);
        int dx = cx + s_abk_ox - cam_x, dy = cy + s_abk_oy - cam_y;   // image pixel (ix, iy) is at screen (ix + dx, iy + dy)
        timg_draw(&s_abk_ti, pal, dx + OX, dy, -dx, -dy, SCREEN_W - dx, SCREEN_H - dy);
        return;
    }
    if (arena_baked()) {
        u32 edge = s_abk_edge;
        for (int sy = 0; sy < SCREEN_H; sy++) {
            u32 *row = s_px + sy * s_pitch;
            int iy = sy + cam_y - cy - s_abk_oy;
            if (iy < 0) iy = 0; else if (iy >= s_abk_h) iy = s_abk_h - 1;   // past the image (never, by the camera clamp): its edge rows
            const u8 *src = s_abk_px + (size_t)iy * s_abk_w;
            int ix0 = cam_x - cx - s_abk_ox;
            for (int sx = 0; sx < SCREEN_W; sx++) { int ix = ix0 + sx; row[sx] = (unsigned)ix < (unsigned)s_abk_w ? s_abk_pal[src[ix]] : edge; }
        }
        return;
    }
    if (!s_arena_floor || !s_arena_rock) { gfx_clear(RGB(40, 34, 30)); return; }
    const u32 *fl = (const u32 *)s_arena_floor->pixels, *rk = (const u32 *)s_arena_rock->pixels;
    int fp = s_arena_floor->pitch / 4, fw = s_arena_floor->w, fh = s_arena_floor->h;
    int rp = s_arena_rock->pitch / 4, rw = s_arena_rock->w, rh = s_arena_rock->h;
    const int H = ARENA_WALL_H, R2 = R * R;
    const float inv2R = 1.0f / (2 * R);
    static int yb[FRAME_W_MAX];   // per column: world y of the floor's far (top) edge
    for (int sx = 0; sx < SCREEN_W; sx++) {
        int dx = sx + cam_x - cx;
        yb[sx] = dx > -R && dx < R ? cy - (int)sqrtf((float)(R2 - dx * dx)) : 0x7FFFFFFF;
    }
    for (int sy = 0; sy < SCREEN_H; sy++) {
        int wy = sy + cam_y, dy = wy - cy, dy2 = dy * dy;
        int dc = wy < cy - H ? wy - (cy - H) : wy > cy ? dy : 0, dc2 = dc * dc;   // to the wall's capsule (disc swept up by H)
        u32 *row = s_px + sy * s_pitch;
        const u32 *frow = fl + (((wy % fh) + fh) % fh) * fp, *rrow = rk + (((wy % rh) + rh) % rh) * rp;
        for (int sx = 0; sx < SCREEN_W; sx++) {
            int wx = sx + cam_x, dx = wx - cx, dx2 = dx * dx;
            int f = R2 - dx2 - dy2;
            if (f > 0) {   // floor
                int k = 256, dt = wy - yb[sx], ds = (int)(f * inv2R);
                if (dt < 70) k = 120 + dt * 136 / 70;               // the cliff's shadow over the far edge of the floor
                if (ds < 26) k = k * (170 + ds * 86 / 26) >> 8;     // the rim sinks into shade
                row[sx] = mulc(frow[((wx % fw) + fw) % fw], k);
                continue;
            }
            u32 c = rrow[((wx % rw) + rw) % rw];
            int g = dx2 + dc2 - R2;
            if (g < 0 && dy < 0) {   // cliff face above the floor's far edge
                int t = wy - (yb[sx] - H), k = 300 - t * 170 / H;   // lit at the top, dark at the foot
                if (t < 3) k = 360;                                    // the rim catches the light
                row[sx] = mulc(c, k);
                continue;
            }
            // plateau: rock seen from above, darker; a bright lip right at the pit's edge, then a dark seam
            int d = g < 0 ? 0 : (int)(g * inv2R), k = 150;
            if (d <= 3) k = 330; else if (d <= 6) k = 90; else if (d < 60) k = 150 - (60 - d);
            row[sx] = mulc(c, k);
        }
    }
}

void gfx_ground(int cam_x, int cam_y, int area)
{
    (void)area;
    if (s_map_T && s_map_ti.tex && (GPU_ON || !s_map_px)) {   // GPU: the tiles, split where the map wraps
        int pal = timg_pal("map", 3, s_map_pal);
        if (!GPU_ON || pal < 0) { gfx_clear(s_map_pal[0]); return; }   // (not expected: the world is held only without GPU tiles)
        int T = s_map_T;
        for (int sy = 0; sy < SCREEN_H; ) {
            int my = map_wrap(cam_y + sy), hh = T - my < SCREEN_H - sy ? T - my : SCREEN_H - sy;
            for (int sx = 0; sx < SCREEN_W; ) {
                int mx = map_wrap(cam_x + sx), ww = T - mx < SCREEN_W - sx ? T - mx : SCREEN_W - sx;
                timg_draw(&s_map_ti, pal, sx - mx + OX, sy - my, mx, my, mx + ww, my + hh);
                sx += ww;
            }
            sy += hh;
        }
        return;
    }
    if (s_map_T) {   // the Forest field tile (palette lookups, wrapping in both directions)
        int T = s_map_T, x0 = map_wrap(cam_x);
        for (int y = 0; y < SCREEN_H; y++) {
            const u8 *src = s_map_px + (size_t)map_wrap(cam_y + y) * T;
            u32 *dst = s_px + y * s_pitch;
            int x = 0, tx = x0;
            while (x < SCREEN_W) {
                int run = T - tx; if (run > SCREEN_W - x) run = SCREEN_W - x;
                for (int k = 0; k < run; k++) dst[x + k] = s_map_pal[src[tx + k]];
                x += run; tx = 0;
            }
        }
        return;
    }
    if (s_ground) {
        int tw = s_ground->w, th = s_ground->h;
        int ox = ((cam_x % tw) + tw) % tw, oy = ((cam_y % th) + th) % th;
        for (int y = -oy; y < SCREEN_H; y += th)
            for (int x = -ox; x < SCREEN_W; x += tw) {
                SDL_Rect d = { x, y, tw, th };
                SDL_BlitSurface(s_ground, NULL, s_screen, &d);
            }
        return;            // the baked tile already has its plants and litter
    } else {
        // procedural forest floor: 32px cells with slight color noise
        int ox = ((cam_x % 32) + 32) % 32, oy = ((cam_y % 32) + 32) % 32;
        int cx0 = (cam_x - ox) / 32, cy0 = (cam_y - oy) / 32;
        if (cam_x - ox < 0) cx0 = (cam_x - ox - 31) / 32;
        if (cam_y - oy < 0) cy0 = (cam_y - oy - 31) / 32;
        for (int j = 0; j * 32 - oy < SCREEN_H; j++)
            for (int i = 0; i * 32 - ox < SCREEN_W; i++) {
                u32 h = hash2(cx0 + i, cy0 + j);
                int g = 70 + (h & 15), r = 38 + ((h >> 4) & 7), b = 30 + ((h >> 8) & 7);
                gfx_rect(i * 32 - ox, j * 32 - oy, 32, 32, RGB(r, g, b));
            }
    }
    // scattered grass tufts / flowers (world-anchored)
    int c0x = (int)floorf(cam_x / 64.0f), c0y = (int)floorf(cam_y / 64.0f);
    for (int j = 0; j <= SCREEN_H / 64 + 1; j++)
        for (int i = 0; i <= SCREEN_W / 64 + 1; i++) {
            u32 h = hash2(c0x + i + 1000, c0y + j - 777);
            if ((h & 7) > 2) continue;
            int wx = (c0x + i) * 64 + (int)((h >> 8) & 63), wy = (c0y + j) * 64 + (int)((h >> 14) & 63);
            int sx = wx - cam_x, sy = wy - cam_y;
            if (h & 0x100000) {
                gfx_rect(sx, sy, 2, 6, RGB(40, 110, 40)); gfx_rect(sx + 3, sy + 1, 2, 5, RGB(50, 125, 45));
                gfx_rect(sx - 3, sy + 2, 2, 4, RGB(45, 100, 40));
            } else {
                u32 fc = (h & 0x200000) ? RGB(230, 210, 90) : RGB(220, 120, 160);
                gfx_rect(sx, sy, 3, 3, fc);
            }
        }
}

// ------------------------------------------------------------------ additive light (photon effects)
static inline u32 col_scale(u32 c, int k)          // k 0..256
{
    return ((((c & 0xFF00FF) * k) >> 8) & 0xFF00FF) | ((((c & 0x00FF00) * k) >> 8) & 0x00FF00);
}
static inline void padd(int x, int y, u32 c)
{
    if ((unsigned)x < s_vw && (unsigned)y < SCREEN_H) { u32 *q = s_px + y * s_pitch + x; *q = add_sat(*q, c); }
}
// Light style (effects pass 2026-12-14). alpha: the Effects opacity option (player attacks + Photon Blasts), 0..256.
// crisp (user: effects in the same pixels as the characters, no smoothing): a light's falloff snaps to a few hard
// shade steps, and a 4x4 ordered dither picks between neighbouring steps, so edges and fades read as stippled
// pixel-art light instead of a soft blur. Applied per pixel in every additive primitive (no extra buffer / pass).
static int s_lt_alpha = 256, s_lt_crisp = 0;
static const signed char s_bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
void gfx_light_style(int alpha, int crisp) { s_lt_alpha = CLAMP(alpha, 0, 256); s_lt_crisp = crisp; }
static inline int lt_k(int k, int x, int y)          // falloff k 0..256 at pixel x,y -> what is drawn
{
    if (s_lt_crisp) {
        static const short lv[6] = { 0, 40, 96, 156, 214, 256 };
        int t = k + (s_bayer[y & 3][x & 3] - 7) * 4, i = 5;   // dither +-30 around each step
        while (i > 0 && t < lv[i]) i--;
        k = lv[i];
    }
    return s_lt_alpha == 256 ? k : (k * s_lt_alpha) >> 8;
}
static inline void lpadd(int x, int y, u32 c, int k)  // additive light pixel with falloff k
{
    if ((unsigned)x < s_vw && (unsigned)y < SCREEN_H && k > 0) { int kk = lt_k(k, x, y); if (kk > 0) { u32 *q = s_px + y * s_pitch + x; *q = add_sat(*q, col_scale(c, kk)); } }
}
static u8 s_falloff[257];                          // (1 - t)^2 for t = d^2 / r^2 in 1/256 steps
static void falloff_init(void)
{
    if (s_falloff[0]) return;
    for (int i = 0; i <= 256; i++) { int u = 256 - i; s_falloff[i] = (u8)MINF(255, u * u / 256); }
}

u32 gfx_col_scale(u32 c, int k) { return col_scale(c, CLAMP(k, 0, 256)); }

// ------------------------------------------------------------------ GPU light (stage 3, GPU_DRAFT.md)
// The additive light primitives drawn by the GPU. Their falloff shapes are baked once into one 8-bit texture (index =
// light 0..255; palette = white with that alpha) and drawn with the light's colour as the vertex colour, added. The
// crisp style (stepped shades + 4x4 ordered dither, lt_k) is baked in too: the stipple follows the texture instead of
// the screen (same pattern, another phase). Contents:
// - glow discs: every radius 1..40 at its exact size (full discs up to 24, mirrored quarter discs above), then ~10%
//   steps to 124 (scaled to the size asked, beyond as well); crisp + smooth sets
// - profiles across a beam / ring, k = (1 - |o| / h)^2 for half widths h 1..33, LT_PROWS rows of dither: strips are
//   cut into pieces <= LT_PROWS px along (textures are clamped)
// - the swing's light over (sweep, radius): t^2 * prof(u), 512 x 128 (about a texel a pixel, so the dither stays fine), so its bands step like the CPU's; a (1 - d)^2
//   disc (the rounded back of gfx_beam_across)
// Shapes become quads (discs) or strips of quads (beams, needles, rings, swings); the Gibarta cone's crisp light is
// worked out per frame into a small polar texture (its streaks move); the Photon Blast glyph a fan over its mask frame. Falls back to the CPU when the texture failed.
#define LTX_LW 10
#define LTX_LH 9
#define LT_NEXACT 40
#define LT_FULL_MAX 24
static const short s_lt_big[] = { 44, 48, 53, 58, 64, 70, 77, 85, 94, 103, 113, 124 };
#define LT_NBIG ((int)(sizeof s_lt_big / sizeof s_lt_big[0]))
#define LT_ND (LT_NEXACT + LT_NBIG)
#define LT_PH 33
#define LT_PROWS 64
#define LT_CDR 32
#define LT_SWH 512
#define LT_SWR 128
typedef struct { short x, y; } LtPos;
static LtPos s_ltd[2][LT_ND], s_ltp[LT_PH + 1], s_lt_sw, s_lt_cd;
static int s_lt_tex = -1;          // -1 not made yet, -2 failed (CPU light)
static u32 s_lt_palv[256];
static uint64_t s_lt_palkey;
static int lt_rad(int i) { return i < LT_NEXACT ? i + 1 : s_lt_big[i - LT_NEXACT]; }
static int lt_crisp_k(int k, int x, int y)   // lt_k's stepping + dither, without the opacity
{
    static const short lv[6] = { 0, 40, 96, 156, 214, 256 };
    int t = k + (s_bayer[y & 3][x & 3] - 7) * 4, i = 5;
    while (i > 0 && t < lv[i]) i--;
    return lv[i];
}
static int lt_disc_k(int r, int dx, int dy)  // gfx_glow_ex's falloff at (dx, dy) from the centre, squash 256
{
    if (r == 1) return dx || dy ? 0 : 256;
    int inv = (256 << 12) / (r * r), ty = (dy * dy * inv) >> 12;
    if (ty >= 256) return 0;
    int w = (int)(r * sqrtf((256 - ty) / 256.0f));
    if (dx > w || dx < -w) return 0;
    int t = ty + ((dx * dx * inv) >> 12);
    return t >= 256 ? 0 : s_falloff[t];
}
static float lt_swing_prof(float u) { return u > 0.88f ? (1 - u) * 8.33f : u < 0.25f ? u * 4 : 1; }
typedef struct { short w, h; LtPos *out; char kind, crisp; short a; } LtItem;
static int lt_item_cmp(const void *a, const void *b) { return ((const LtItem *)b)->h - ((const LtItem *)a)->h; }
static int lt_bake(void)
{
    if (s_lt_tex != -1) return s_lt_tex >= 0;
    s_lt_tex = -2;
    if (!rg_active()) { s_lt_tex = -1; return 0; }
    falloff_init();
    static LtItem it[2 * LT_ND + LT_PH + 2]; int n = 0;
    for (int c = 0; c < 2; c++) for (int i = 0; i < LT_ND; i++) {
        int r = lt_rad(i), sz = r <= LT_FULL_MAX ? 2 * r + 1 : r + 1;
        it[n++] = (LtItem){ (short)sz, (short)sz, &s_ltd[c][i], 0, (char)c, (short)i };
    }
    for (int h = 1; h <= LT_PH; h++) it[n++] = (LtItem){ (short)(2 * h + 3), LT_PROWS, &s_ltp[h], 1, 1, (short)h };
    it[n++] = (LtItem){ LT_SWH, LT_SWR, &s_lt_sw, 2, 1, 0 };
    it[n++] = (LtItem){ 2 * LT_CDR + 1, 2 * LT_CDR + 1, &s_lt_cd, 3, 1, 0 };
    qsort(it, n, sizeof it[0], lt_item_cmp);
    int W = 1 << LTX_LW, H = 1 << LTX_LH, sx = 0, sy = 0, sh = 0;   // shelves, 1 texel apart
    for (int k = 0; k < n; k++) {
        if (sx + it[k].w > W) { sx = 0; sy += sh + 1; sh = 0; }
        if (sy + it[k].h > H) {
#ifndef NXDK
            fprintf(stderr, "gpu light: texture packing failed (CPU light)\n");
#endif
            return 0;
        }
        it[k].out->x = (short)sx; it[k].out->y = (short)sy;
        sx += it[k].w + 1; if (it[k].h > sh) sh = it[k].h;
    }
    int tex = rg_tex_new(LTX_LW, LTX_LH);
    if (tex < 0) return 0;
    u8 row[1024];
    for (int k = 0; k < n; k++) {
        const LtItem *e = &it[k];
        for (int y = 0; y < e->h; y++) {
            for (int x = 0; x < e->w; x++) {
                int v = 0;
                if (e->kind == 0) {
                    int r = lt_rad(e->a);
                    v = r <= LT_FULL_MAX ? lt_disc_k(r, x - r, y - r) : lt_disc_k(r, x, y);
                } else if (e->kind == 1) {
                    int o = abs(x - (e->a + 1));
                    if (o < e->a) { float d = 1 - (float)o / e->a; v = (int)(d * d * 256); }
                } else if (e->kind == 2) { float t = (x + 0.5f) / LT_SWH; v = (int)(lt_swing_prof((y + 0.5f) / LT_SWR) * t * t * 256); }
                else {
                    float dx = (float)(x - LT_CDR), dy = (float)(y - LT_CDR), d = 1 - sqrtf(dx * dx + dy * dy) / (LT_CDR + 0.5f);
                    if (d > 0) v = (int)(d * d * 256);
                }
                if (e->crisp && v > 0) v = lt_crisp_k(v, x, y);
                row[x] = (u8)(v > 255 ? 255 : v);
            }
            rg_tex_put(tex, e->out->x, e->out->y + y, row, e->w);
        }
    }
    for (int i = 0; i < 256; i++) s_lt_palv[i] = (u32)i << 24 | 0xFFFFFF;
    s_lt_palkey = rg_key(0, "RSLIGHT1", 8);
    s_lt_tex = tex;
    return 1;
}
// the light texture's palette slot, -1 = draw on the CPU
static int lt_ready(void)
{
    if (s_lt_tex < 0 && !lt_bake()) return -1;
    return rg_pal(s_lt_palkey, s_lt_palv);
}
static inline u32 lt_col(u32 c, int k256) { return ga(k256 * s_lt_alpha >> 8) | (c & 0xFFFFFF); }
// strip vertices: gathered per primitive, sent as one list of quads
#define LV_MAX 1024
static RgVert s_lv[LV_MAX]; static int s_lvn;
static void lv_flush(int pal) { if (s_lvn) rg_pquads(s_lt_tex, pal, RG_ADD, s_lv, s_lvn); s_lvn = 0; }
static inline RgVert *lv_get(int pal) { if (s_lvn + 4 > LV_MAX) lv_flush(pal); RgVert *v = s_lv + s_lvn; s_lvn += 4; return v; }
// a piece of a straight strip from centre A to centre B (perpendicular n), half spans ga / gb, texels u0 (on -n) .. u1
static void lt_piece(int pal, float ax, float ay, float bx, float by, float nx, float ny, float gA, float gB,
                     float u0, float u1, float va, float vb, u32 ca, u32 cb)
{
    RgVert *v = lv_get(pal);
    v[0] = (RgVert){ ax - nx * gA, ay - ny * gA, u0, va, ca }; v[1] = (RgVert){ ax + nx * gA, ay + ny * gA, u1, va, ca };
    v[2] = (RgVert){ bx + nx * gB, by + ny * gB, u1, vb, cb }; v[3] = (RgVert){ bx - nx * gB, by - ny * gB, u0, vb, cb };
}
// soft disc (gfx_glow_ex): the baked radius nearest rx, drawn rx x ry
static int lt_disc(int cx, int cy, int rx, int ry, u32 c)
{
    int pal = lt_ready(); if (pal < 0) return 0;
    int i = rx <= LT_NEXACT ? rx - 1 : LT_ND - 1;
    if (rx > LT_NEXACT) for (int j = LT_NEXACT - 1; j < LT_ND - 1; j++) if (rx * rx <= lt_rad(j) * lt_rad(j + 1)) { i = j; break; }
    int R = lt_rad(i); const LtPos *p = &s_ltd[s_lt_crisp ? 1 : 0][i];
    float X = (float)(cx + OX), Y = (float)cy, ux = p->x, vy = p->y; u32 col = lt_col(c, 256);
    if (R <= LT_FULL_MAX) { rg_pquad(s_lt_tex, pal, RG_ADD, X - rx, Y - ry, X + rx + 1, Y + ry + 1, ux, vy, ux + 2 * R + 1, vy + 2 * R + 1, col); return 1; }
    // quarter disc (texel 0 = the centre row / column), mirrored; the left / top quarters skip the centre texel
    rg_pquad(s_lt_tex, pal, RG_ADD, X, Y, X + rx + 1, Y + ry + 1, ux, vy, ux + R + 1, vy + R + 1, col);
    rg_pquad(s_lt_tex, pal, RG_ADD, X - rx, Y, X, Y + ry + 1, ux + R + 1, vy, ux + 1, vy + R + 1, col);
    rg_pquad(s_lt_tex, pal, RG_ADD, X, Y - ry, X + rx + 1, Y, ux, vy + R + 1, ux + R + 1, vy + 1, col);
    rg_pquad(s_lt_tex, pal, RG_ADD, X - rx, Y - ry, X, Y, ux + R + 1, vy + R + 1, ux + 1, vy + 1, col);
    return 1;
}
static int lt_prof_h(float h) { int H = (int)(h + 0.5f); return H < 1 ? 1 : H > LT_PH ? LT_PH : H; }
// straight beam: profile half width h (px, k = (1 - d / h)^2 across), from (x0,y0) - e0 to (x1,y1) + e1 along it
static int lt_beam(float x0, float y0, float x1, float y1, float h, float e0, float e1, u32 c)
{
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-3f) return 0;
    int pal = lt_ready(); if (pal < 0) return 0;
    float ux = dx / len, uy = dy / len, nx = -uy, ny = ux;
    int H = lt_prof_h(h), S = H + 1;
    float g = (S + 0.5f) * h / H, u0 = s_ltp[H].x, u1 = u0 + 2 * S + 1, v0 = s_ltp[H].y;
    float ax = x0 - ux * e0 + OX, ay = y0 - uy * e0, L = len + e0 + e1;
    u32 col = lt_col(c, 256);
    for (float s = 0; s < L; s += LT_PROWS) {
        float seg = MINF(L - s, (float)LT_PROWS);
        lt_piece(pal, ax + ux * s, ay + uy * s, ax + ux * (s + seg), ay + uy * (s + seg), nx, ny, g, g, u0, u1, v0, v0 + seg, col, col);
    }
    lv_flush(pal);
    return 1;
}
// tapered needle (gfx_needle / gfx_spike / gfx_needle_across): half width w * sqrt(u) + 0.85 (u = 1 at the foot .. 0
// at the tip), brightness u * (0.35 + 0.65 u); pieces denser toward the tip
static int lt_needle(float x0, float y0, float x1, float y1, float w, u32 c)
{
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 1) return 1;
    int pal = lt_ready(); if (pal < 0) return 0;
    float ux = dx / len, uy = dy / len, nx = -uy, ny = ux;
    const int H = 16, S = H + 1;
    float u0 = s_ltp[H].x, u1 = u0 + 2 * S + 1, v0 = s_ltp[H].y;
    int N = (int)(len / 8) + 4; if (N > 24) N = 24;
    float ps = 0, pg = 0; u32 pc = 0;
    for (int i = 0; i <= N; i++) {
        float t = 1 - (float)i / N, u = t * t, s = (1 - u) * len;
        float g = (S + 0.5f) * (w * sqrtf(u) + 0.85f) / H;
        u32 cc = lt_col(c, (int)(u * (0.35f + 0.65f * u) * 256));
        if (i) {
            float va = v0 + fmodf(ps, 32.0f);
            lt_piece(pal, x0 + OX + ux * ps, y0 + uy * ps, x0 + OX + ux * s, y0 + uy * s, nx, ny, pg, g, u0, u1, va, va + (s - ps), pc, cc);
        }
        ps = s; pg = g; pc = cc;
    }
    lv_flush(pal);
    return 1;
}
// gfx_beam_across: the body cut square at both ends (half width w + 0.5), a rounded back (an ellipse back * (w + 0.5) deep)
static int lt_beam_across(float x0, float y0, float x1, float y1, float w, u32 c, float back)
{
    float wb = w + 0.5f;
    if (!lt_beam(x0, y0, x1, y1, wb, 0, 0, c)) return 0;
    if (back > 0) {
        int pal = lt_ready(); if (pal < 0) return 1;
        float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy), ux = dx / len, uy = dy / len, nx = -uy, ny = ux, bk = back * wb;
        float X = x0 + OX, cu = s_lt_cd.x, cv = s_lt_cd.y, D = 2 * LT_CDR + 1;
        u32 col = lt_col(c, 256);
        RgVert *v = lv_get(pal);
        v[0] = (RgVert){ X - ux * bk - nx * wb, y0 - uy * bk - ny * wb, cu, cv, col };
        v[1] = (RgVert){ X - ux * bk + nx * wb, y0 - uy * bk + ny * wb, cu, cv + D, col };
        v[2] = (RgVert){ X + nx * wb, y0 + ny * wb, cu + LT_CDR + 0.5f, cv + D, col };
        v[3] = (RgVert){ X - nx * wb, y0 - ny * wb, cu + LT_CDR + 0.5f, cv, col };
        lv_flush(pal);
    }
    return 1;
}
// soft ring (gfx_glow_ring): the profile of half width thick bent round the circle, squashed in y
static int lt_ring(int cx, int cy, int r, int thick, int squash, u32 c)
{
    int pal = lt_ready(); if (pal < 0) return 0;
    int H = thick < 1 ? 1 : thick > LT_PH ? LT_PH : thick, S = H + 1;
    float G = (S + 0.5f) * thick / H, ri = r - G, ro = r + G, uin = s_ltp[H].x, uout = uin + 2 * S + 1, v0 = s_ltp[H].y;
    if (ri < 0) { uin += -ri * (2 * S + 1) / (2 * G); ri = 0; }
    float sq = squash / 256.0f, X = (float)(cx + OX), Y = (float)cy;
    int N = (int)(2 * PI_F * ro / 8) + 1; if (N < 12) N = 12; if (N > 128) N = 128;
    float arc = 2 * PI_F * MAXF((float)r, 1) / N, va = 0, pcs = 1, psn = 0;
    u32 col = lt_col(c, 256);
    for (int i = 1; i <= N; i++) {
        float a = 2 * PI_F * i / N, cs = cosf(a), sn = sinf(a);
        if (va + arc > LT_PROWS) va = fmodf(va, 4.0f);
        RgVert *v = lv_get(pal);
        v[0] = (RgVert){ X + pcs * ri, Y + psn * ri * sq, uin, v0 + va, col };
        v[1] = (RgVert){ X + pcs * ro, Y + psn * ro * sq, uout, v0 + va, col };
        v[2] = (RgVert){ X + cs * ro, Y + sn * ro * sq, uout, v0 + va + arc, col };
        v[3] = (RgVert){ X + cs * ri, Y + sn * ri * sq, uin, v0 + va + arc, col };
        va += arc; pcs = cs; psn = sn;
    }
    lv_flush(pal);
    return 1;
}
// swept band (gfx_swing): angle pieces, brightness t^2 from a0 to a1 in the vertex colours, the radial profile textured
static int lt_swing(int cx, int cy, float a0, float a1, float r0, float r1, int squash, u32 c)
{
    int pal = lt_ready(); if (pal < 0) return 0;
    float span = a1 - a0, sq = squash / 256.0f, X = (float)(cx + OX), Y = (float)cy;
    int N = (int)(span * r1 / 8) + 2; if (N < 4) N = 4; if (N > 96) N = 96;
    float u0 = s_lt_sw.x, v0 = s_lt_sw.y, v1 = v0 + LT_SWR, pt = 0;
    float pcs = cosf(a0), psn = sinf(a0); u32 col = lt_col(c, 256);
    for (int i = 1; i <= N; i++) {
        float t = (float)i / N, a = a0 + span * t, cs = cosf(a), sn = sinf(a);
        RgVert *v = lv_get(pal);
        v[0] = (RgVert){ X + pcs * r0, Y + psn * r0 * sq, u0 + pt * LT_SWH, v0, col };
        v[1] = (RgVert){ X + pcs * r1, Y + psn * r1 * sq, u0 + pt * LT_SWH, v1, col };
        v[2] = (RgVert){ X + cs * r1, Y + sn * r1 * sq, u0 + t * LT_SWH, v1, col };
        v[3] = (RgVert){ X + cs * r0, Y + sn * r0 * sq, u0 + t * LT_SWH, v0, col };
        pcs = cs; psn = sn; pt = t;
    }
    lv_flush(pal);
    return 1;
}
// the Gibarta cone: a grid shaded per vertex (gfx_cone's maths at the grid points), 18 angle bands = its streak bands
static float cone_k(float da, float d, float half, float r0, float dr, u32 h, float flow)
{
    float ea = fabsf(da) / half; if (ea >= 1) return 0;
    float u = (d - r0) / dr, side = 1 - ea * ea, rad = (1 - u) * (1 - u) * 0.75f + 0.25f;
    if (u > 0.8f) rad *= (1 - u) * 5;
    float k = side * rad;
    if (flow > 0) { float ph = d * 0.045f - flow * 3.0f + (h >> 24) * 0.0245f, s = 0.5f + 0.5f * sinf(ph * 6.2832f); k *= 0.55f + 0.45f * s * s; }
    return k;
}
// The cone's light (gfx_cone's maths, crisp: stepped + dithered per texel) over (angle, radius) into a 256 x 128 8-bit
// texture written this frame: 128 angle columns, a radius row a pixel (up to 128), so the dither stays ~1 px; drawn as a
// wedge of 64 angle x 3 radius quads. Up to CONE_TX cones a frame, each its own texture, in two sets used on alternate
// frames (GPU stage 4): the frame the GPU may still be drawing samples the other set, so writing never waits for it.
#define CONE_TX 4
static int s_cone_tx[2][CONE_TX] = { { -1, -1, -1, -1 }, { -1, -1, -1, -1 } }, s_cone_fr = -1, s_cone_n, s_cone_set;
static int lt_cone(int cx, int cy, float ang, float half, float r0, float r1, int squash, u32 c, float flow)
{
    int pal = lt_ready(); if (pal < 0) return 0;
    if (s_cone_fr != s_atl_frame) { s_cone_fr = s_atl_frame; s_cone_n = 0; s_cone_set ^= 1; }   // (s_atl_frame can step more than once a frame: own toggle)
    if (s_cone_n >= CONE_TX) return 0;
    int k = s_cone_n, set = s_cone_set;
    if (s_cone_tx[set][k] < 0 && (s_cone_tx[set][k] = rg_tex_new(8, 7)) < 0) {
        if (s_cone_tx[set ^ 1][k] < 0) return 0;
        set ^= 1;   // no room for the second set: share the other one (a GPU sync, still right)
    }
    int tx = s_cone_tx[set][k];
    s_cone_n++;
    const int A = 128; float dr = r1 - r0;
    int R = (int)dr; if (R < 8) R = 8; if (R > 128) R = 128;
    u8 row[256];
    for (int j = 0; j < R; j++) {
        float d = r0 + dr * (j + 0.5f) / R;
        for (int i = 0; i < A; i++) {
            float da = half * (-1 + (i + 0.5f) / 64.0f);
            int v = (int)(cone_k(da, d, half, r0, dr, (u32)(i * 18 / A) * 2654435761u, flow) * 256);
            if (v > 0 && s_lt_crisp) v = lt_crisp_k(v, i, j);
            row[i] = (u8)(v > 255 ? 255 : v < 0 ? 0 : v);
        }
        rg_tex_put(tx, 0, j, row, A);
    }
    float sq = squash / 256.0f, X = (float)(cx + OX), Y = (float)cy;
    u32 col = lt_col(c, 256);
    static RgVert v[64 * 3 * 4]; int n = 0;
    for (int s = 0; s < 64; s++) {
        float ta = ang + half * (-1 + s / 32.0f), tb = ang + half * (-1 + (s + 1) / 32.0f);
        float ca = cosf(ta), sa = sinf(ta), cb = cosf(tb), sb = sinf(tb), ua = s * 2.0f, ub = ua + 2;
        for (int q = 0; q < 3; q++) {
            float pa = r0 + dr * q / 3, pb = r0 + dr * (q + 1) / 3, va = R * q / 3.0f, vb = R * (q + 1) / 3.0f;
            v[n++] = (RgVert){ X + ca * pa, Y + sa * pa * sq, ua, va, col };
            v[n++] = (RgVert){ X + cb * pa, Y + sb * pa * sq, ub, va, col };
            v[n++] = (RgVert){ X + cb * pb, Y + sb * pb * sq, ub, vb, col };
            v[n++] = (RgVert){ X + ca * pb, Y + sa * pb * sq, ua, vb, col };
        }
    }
    rg_pquads(tx, pal, RG_ADD, v, n);
    return 1;
}

void gfx_add_hgrad(int x, int y, int w, int h, u32 cl, u32 cr)
{
    if (GPU_ON) { cl |= 0xFF000000; cr |= 0xFF000000; rg_quad4(RG_ADD, x + OX, y, x + w + OX, y + h, cl, cr, cr, cl); return; }
    for (int i = 0; i < w; i++) {
        int k = (2 * i + 1) * 128 / w, q = 256 - k;
        gfx_add_rect(x + i, y, 1, h, RGB((((cl >> 16) & 255) * q + ((cr >> 16) & 255) * k) >> 8, (((cl >> 8) & 255) * q + ((cr >> 8) & 255) * k) >> 8, ((cl & 255) * q + (cr & 255) * k) >> 8));
    }
}
void gfx_add_rect(int x, int y, int w, int h, u32 c)
{
    if (GPU_ON) { rg_rect(RG_ADD, x + OX, y, w, h, 0xFF000000 | (s_lt_alpha == 256 ? c : col_scale(c, s_lt_alpha))); return; }
    int x0 = MAXF(x, 0), y0 = MAXF(y, 0), x1 = MINF(x + w, s_vw), y1 = MINF(y + h, SCREEN_H);
    for (int yy = y0; yy < y1; yy++) {
        u32 *row = s_px + yy * s_pitch;
        for (int xx = x0; xx < x1; xx++) row[xx] = add_sat(row[xx], s_lt_alpha == 256 ? c : col_scale(c, s_lt_alpha));
    }
}

// soft additive blob: c at the centre falling to 0 at radius r (ry = r * squash / 256)
static int s_glow_cap = -1;   // gfx_glow_cap: glows still allowed (-1 = no limit)
void gfx_glow_cap(int n) { s_glow_cap = n; }
void gfx_glow_ex(int cx, int cy, int r, int squash, u32 c)
{
    if (r <= 0 || s_glow_cap == 0) return;
    if (s_glow_cap > 0) s_glow_cap--;
    if (GPU_ON) {
        if (r == 1) { rg_rect(RG_ADD, cx + OX, cy, 1, 1, lt_col(c, 256)); return; }
        int ry = r * squash / 256; if (ry < 1) ry = 1;
        if (lt_disc(cx, cy, r, ry, c)) return;
    }
    if (r == 1) { lpadd(cx, cy, c, 256); return; }
    falloff_init();
    int ry = r * squash / 256; if (ry < 1) ry = 1;
    int y0 = MAXF(cy - ry, 0), y1 = MINF(cy + ry, SCREEN_H - 1);
    int inv = (256 << 12) / (r * r), invy = (256 << 12) / (ry * ry);
    for (int y = y0; y <= y1; y++) {
        int dy = y - cy, ty = (dy * dy * invy) >> 12;
        if (ty >= 256) continue;
        int w = (int)(r * sqrtf((256 - ty) / 256.0f));
        int x0 = MAXF(cx - w, 0), x1 = MINF(cx + w, s_vw - 1);
        u32 *row = s_px + y * s_pitch;
        for (int x = x0; x <= x1; x++) {
            int dx = x - cx, t = ty + ((dx * dx * inv) >> 12);
            if (t >= 256) continue;
            int k = lt_k(s_falloff[t], x, y); if (k > 0) row[x] = add_sat(row[x], col_scale(c, k));
        }
    }
}
void gfx_glow(int cx, int cy, int r, u32 c) { gfx_glow_ex(cx, cy, r, 256, c); }
// Rafoie (user idea 2026-12-14): an unlit translucent sphere seen by the game camera (40 deg pitch, orthographic), its
// centre h px above the ground, clipped where it goes into the terrain. Each pixel's view ray is traced through the ball:
// the front surface and the back surface each blend once while they are above the ground, so where the back is under
// the ground the ball reads thinner - you can see the cut through it. Flat colour, no shading, no dither.
// no stacking (user 0.8.2, screen readability): overlapping balls merge into one - each pixel ends with the layers of
// the thickest ball over it (1 or 2), never the sum, so a pile of blasts is no darker than a single one.
// Stamp per pixel = the frame it was last counted in (no clearing pass).
static u16 *s_sph_st; static u8 *s_sph_n;
static int s_sph_sz; static u16 s_sph_fr;

void gfx_sphere_frame(void) { if (++s_sph_fr == 0) { s_sph_fr = 1; if (s_sph_st) memset(s_sph_st, 0, s_sph_sz * sizeof *s_sph_st); } }
// s_sph_n = the opacity (0-255) already laid on the pixel by balls this frame; a ball only tops it up to its own, so
// the strongest ball over a pixel decides (a fading ball that landed first no longer blocks a fresh one, user 0.8.2)
static inline void sph_px(u32 *row, int i, int x, u32 c, int layers, int a1, int a2)
{
    if (s_sph_st[i] != s_sph_fr) { s_sph_st[i] = s_sph_fr; s_sph_n[i] = 0; }
    int want = layers == 2 ? a2 : a1, have = s_sph_n[i];
    if (want <= have) return;
    int extra = (want - have) * 256 / (256 - have);   // 1-(1-have)(1-extra) = want
    if (extra > 255) extra = 255;
    s_sph_n[i] = (u8)want;
    row[x] = blend(row[x], c, extra);
}
void gfx_sphere3d(int gx, int gy, float R, float h, u32 c, int alpha) { gfx_sphere3d_ex(gx, gy, R, h, c, alpha, 0); }
// shell = 1 (Rafoie + Bazooka family, user 0.8.2): the ball stacks once on itself - thin skin in the middle, front + back skin round
// the rim (two layers), so its shape reads; other balls still merge with it and never darken it further.
// GPU (stage 3): the merge lives in the render target's alpha, T = 1 - the opacity laid so far: each ball takes T down
// to 1 - its own opacity per region (RG_AMIN: the strongest ball decides, as sph_px), sprites drawn later in front of it
// take their pixels out of the mask again (RG_AERASE, gpu_spr8), and at the world's end one rectangle lays the colour
// in by the mask (RG_DSTA, sph_flush) - every ball uses the one colour (user 0.8.2). Regions are row spans turned into
// trapezoids (edges within half a pixel).
// l / r = the exact left / right edge at each row's middle (l >= r: nothing there)
static void sph_spans(const float *l, const float *r, int y0, int n, int want, int faint)
{
    const float tol = s_det >= 3 || faint ? 2.0f : 0.5f;   // detail level 3 + balls almost gone: rows merge into longer trapezoids (fewer quads, edges within 2 px)
    static RgVert v[LV_MAX]; int nv = 0;
    u32 c = (u32)(255 - (want > 255 ? 255 : want)) << 24;
    for (int k = 0; k < n; ) {
        if (l[k] >= r[k]) { k++; continue; }
        int e = k;
        while (e + 1 < n && l[e + 1] < r[e + 1]) {
            int f = e + 1, ok = 1;
            for (int m = k + 1; m < f && ok; m++) {
                float t = (float)(m - k) / (f - k);
                if (fabsf(l[k] + (l[f] - l[k]) * t - l[m]) > tol || fabsf(r[k] + (r[f] - r[k]) * t - r[m]) > tol) ok = 0;
            }
            if (!ok) break;
            e = f;
        }
        if (nv + 4 > LV_MAX) { rg_cquads(RG_AMIN, v, nv); nv = 0; }
        float ya = (float)(y0 + k), yb = (float)(y0 + e + 1), hl = e > k ? (l[e] - l[k]) / (e - k) * 0.5f : 0, hr = e > k ? (r[e] - r[k]) / (e - k) * 0.5f : 0;   // from the rows' middles out to their edges
        v[nv++] = (RgVert){ l[k] - hl + OX, ya, 0, 0, c }; v[nv++] = (RgVert){ r[k] - hr + OX, ya, 0, 0, c };
        v[nv++] = (RgVert){ r[e] + hr + OX, yb, 0, 0, c }; v[nv++] = (RgVert){ l[e] + hl + OX, yb, 0, 0, c };
        k = e + 1;
    }
    if (nv) rg_cquads(RG_AMIN, v, nv);
}
void gfx_sphere_flush(void) { sph_flush(); }
static void sph_flush(void)
{
    if (!s_sph_gpu) return;
    int w = s_sbx1 - s_sbx0, h = s_sby1 - s_sby0;
    rg_rect(RG_DSTA, s_sbx0, s_sby0, w, h, 0xFF000000 | s_sph_col);
    rg_rect(RG_ASET, s_sbx0, s_sby0, w, h, 0xFF000000);   // mask back to "no sphere" for anything later this frame
    s_sph_gpu = 0;
}
void gfx_sphere3d_ex(int gx, int gy, float R, float h, u32 c, int alpha, int shell)
{
    int gpu = GPU_ON && s_world;
    if (!gpu && s_sph_sz < s_pitch * SCREEN_H) {   // per-pixel overlap counter, made on first use
        free(s_sph_st); free(s_sph_n); s_sph_sz = s_pitch * SCREEN_H;
        s_sph_st = (u16 *)calloc(s_sph_sz, sizeof *s_sph_st); s_sph_n = (u8 *)calloc(s_sph_sz, 1);
        if (!s_sph_st || !s_sph_n) { s_sph_sz = 0; return; }
    }
    // Per row, with zc = the ray's height where it crosses the ball's middle plane and s = half the chord along the ray
    // (times SP): front above ground <=> zc + s >= 0, back above ground <=> zc - s >= 0. Both reduce to comparing
    // dx^2 with k2 = w2 - zc^2 / SP^2, so each row is at most three spans (single / double layer): one sqrt per row,
    // no per-pixel maths - as cheap as a rect blend (Xbox: fine for several at once).
    const float CP = 0.766f, SP = 0.643f, ISP2 = 1.0f / (SP * SP);   // up -> screen, depth -> screen
    alpha = alpha * s_lt_alpha >> 8;
    if (R < 1 || alpha <= 0) return;
    if (alpha > 255) alpha = 255;
    // One even tint over the whole ball (user 0.8.2: the thin "front skin only" parts read as holes once balls merge),
    // and the cut - where the ball meets the ground - as a 1 px line a little stronger, which keeps it looking 3D.
    // The cut is the edge of the "inner" set |dx| <= in(y) (rows: ins[]), seen through the ball at the back and as
    // the bottom of the ball at the front.
    int ab = alpha * 9 / 8, al = alpha * 7 / 4; if (ab > 255) ab = 255; if (al > 255) al = 255;
    if (shell) { ab = alpha; al = alpha * 2 - (alpha * alpha >> 8); }
    int ri = (int)R + 1, cy = gy - (int)(h * CP);
    if (gx + ri < 0 || gx - ri >= s_vw) return;   // off to the side
    int y0 = MAXF(cy - ri, 0), y1 = MINF(cy + ri, SCREEN_H - 1);
    static int ins[FRAME_H_MAX + 2], ws[FRAME_H_MAX + 2]; static float fin[FRAME_H_MAX + 2], fw[FRAME_H_MAX + 2];   // (fin / fw: the same before rounding, for the GPU)
    for (int y = y0 - 1; y <= y1 + 1; y++) {   // per row: half chord w, inner half width in (-1 = none)
        int k = y - y0 + 1; float dy = (float)(y - cy), w2 = R * R - dy * dy;
        if (y < 0 || y >= SCREEN_H || w2 <= 0) { ins[k] = -1; ws[k] = -1; continue; }
        float zc = h - dy * CP, k2 = w2 - zc * zc * ISP2;
        fin[k] = k2 > 0 ? sqrtf(k2) : -1; fw[k] = zc < 0 ? fin[k] : sqrtf(w2);
        ins[k] = (int)fin[k];
        ws[k] = (int)fw[k];   // what is drawn: zc < 0 rows only the inner part
    }
    if (gpu) {
        static float il[FRAME_H_MAX + 2], ir[FRAME_H_MAX + 2], ll[FRAME_H_MAX + 2], lr[FRAME_H_MAX + 2], rl[FRAME_H_MAX + 2], rr[FRAME_H_MAX + 2];
        const float mx = gx + 0.5f;
        int n = y1 - y0 + 1;
        if (n <= 0) return;
        for (int y = y0; y <= y1; y++) {
            int k = y - y0 + 1, j = y - y0, w = ws[k], in = ins[k];
            il[j] = ll[j] = rl[j] = 1; ir[j] = lr[j] = rr[j] = 0;   // empty
            if (w < 0) continue;
            if (shell && in >= 0) {   // the middle reaches 1 px under the (stronger) rim: no gap where the two are cut into different pieces
                float mi = MINF(fin[k] + 1, fw[k]);
                il[j] = mx - mi; ir[j] = mx + mi;
                if (w > in) { ll[j] = mx - fw[k]; lr[j] = mx - fin[k]; rl[j] = mx + fin[k]; rr[j] = mx + fw[k]; }
            } else { ll[j] = mx - fw[k]; lr[j] = mx + fw[k]; }   // one piece right across
        }
        if (!s_sph_clr) { rg_rect(RG_ASET, OX, 0, s_vw, SCREEN_H, 0xFF000000); s_sph_clr = 1; }   // the mask: no sphere yet
        int edge = shell ? al : ab;   // (non-shell balls: one even tint, the cut line left out)
        int faint = ab < 8;   // under 3%
        sph_spans(il, ir, y0, n, ab, faint);
        sph_spans(ll, lr, y0, n, edge, faint);
        sph_spans(rl, rr, y0, n, edge, faint);
        int bx0 = gx - ri + OX, bx1 = gx + ri + 1 + OX;
        if (!s_sph_gpu) { s_sbx0 = bx0; s_sbx1 = bx1; s_sby0 = y0; s_sby1 = y1 + 1; s_sph_col = c & 0xFFFFFF; s_sph_gpu = 1; }
        else { if (bx0 < s_sbx0) s_sbx0 = bx0; if (bx1 > s_sbx1) s_sbx1 = bx1; if (y0 < s_sby0) s_sby0 = y0; if (y1 + 1 > s_sby1) s_sby1 = y1 + 1; }
        return;
    }
    for (int y = y0; y <= y1; y++) {
        int k = y - y0 + 1, w = ws[k], in = ins[k], pu = ins[k - 1], pd = ins[k + 1];
        if (w < 0) continue;
        u32 *row = s_px + y * s_pitch;
        int x0 = MAXF(gx - w, 0), x1 = MINF(gx + w, s_vw - 1);
        for (int x = x0; x <= x1; x++) {
            int ad = x < gx ? gx - x : x - gx;
            int edge = shell ? !(in >= 0 && ad <= in) : in >= 0 && ad <= in && (ad >= in || ad > pu || ad > pd);
            sph_px(row, y * s_pitch + x, x, c, edge ? 2 : 1, ab, al);
        }
    }
}
// a see-through sphere: thin in the middle, thick at the rim (you see more of its shell edge-on), a soft highlight
// upper left - hard outline, light-stepped inside (effects pass 2026-12-14, Rafoie)
void gfx_sphere(int cx, int cy, int r, u32 c)
{
    if (r <= 1) return;
    int y0 = MAXF(cy - r, 0), y1 = MINF(cy + r, SCREEN_H - 1), hx = cx - r * 2 / 5, hy = cy - r * 2 / 5, hr = r / 3 + 1;
    float ir2 = 1.0f / (r * r), ih2 = 1.0f / (hr * hr);
    for (int y = y0; y <= y1; y++) {
        int dy = y - cy, w = (int)sqrtf((float)(r * r - dy * dy));
        int x0 = MAXF(cx - w, 0), x1 = MINF(cx + w, s_vw - 1);
        u32 *row = s_px + y * s_pitch;
        for (int x = x0; x <= x1; x++) {
            int dx = x - cx; float t = (dx * dx + dy * dy) * ir2;   // 0 middle .. 1 rim
            if (t >= 1) continue;
            float k = 0.32f + 0.68f * t * t * t;                     // shell: brighter toward the rim
            float hd = ((x - hx) * (x - hx) + (y - hy) * (y - hy)) * ih2;
            if (hd < 1) k += (1 - hd) * 0.55f;                       // highlight
            int kk = lt_k(MINF(256, (int)(k * 256)), x, y);
            if (kk > 0) row[x] = add_sat(row[x], col_scale(c, kk));
        }
    }
}

// ------------------------------------------------------------------ Photon Blast floor glyph (assets/pbglyph.dat, tools/pbglyph.js)
// PSO's magic circle (pm_mdl.bml mahoujin_base + its 20-frame motion), baked top-down as intensity masks;
// drawn additively on a ground ellipse, coloured as a rainbow around the circle (user picked it 2026-12-10).
static u8 *s_pbg; static int s_pbg_size, s_pbg_frames;
static void load_pbglyph(void)
{
    FILE *f = fopen(asset_path("pbglyph.dat"), "rb");
    if (!f) return;
    u8 h[8];
    if (fread(h, 1, 8, f) == 8 && !memcmp(h, "RSPG", 4)) {
        int size = h[4] | h[5] << 8, frames = h[6] | h[7] << 8;
        long n = (long)size * size * frames;
        if (size > 0 && size <= 256 && frames > 0 && frames <= 64 && (s_pbg = (u8 *)malloc(n)) && fread(s_pbg, 1, n, f) == (size_t)n) { s_pbg_size = size; s_pbg_frames = frames; }
        else { free(s_pbg); s_pbg = NULL; }
    }
    fclose(f);
}
int gfx_pbglyph_frames(void) { return s_pbg_frames; }
// GPU (stage 3): the mask frame in an 8-bit texture (2 kept: written when a new frame is needed), palette = the crisp
// light steps (no dither); a fan of 64 triangles round the glyph's box carries the rainbow by angle
static int s_pbg_tx[2] = { -1, -1 }, s_pbg_tf[2] = { -1, -1 }, s_pbg_tu[2]; static int s_pbg_tick;
static int lt_pbglyph(int cx, int cy, int rx, int ry, int fi, const u32 *hue, int h0, int alpha)
{
    int S = s_pbg_size, lw = 0;
    while ((1 << lw) < S) lw++;
    if ((1 << lw) != S || lw < 3 || !rg_active()) return 0;
    static u32 pal[256]; static uint64_t key;
    if (!key) {
        static const short lv[6] = { 0, 40, 96, 156, 214, 256 };
        for (int i = 0; i < 256; i++) { int j = 5; while (j > 0 && i < lv[j]) j--; pal[i] = (u32)(lv[j] > 255 ? 255 : lv[j]) << 24 | 0xFFFFFF; }
        key = rg_key(0, "RSPBGLY1", 8);
    }
    int ps = rg_pal(key, pal); if (ps < 0) return 0;
    int k = s_pbg_tf[0] == fi ? 0 : s_pbg_tf[1] == fi ? 1 : -1;
    if (k < 0) {
        k = s_pbg_tu[0] <= s_pbg_tu[1] ? 0 : 1;
        if (s_pbg_tx[k] < 0 && (s_pbg_tx[k] = rg_tex_new(lw, lw)) < 0) return 0;
        const u8 *m = s_pbg + (size_t)fi * S * S;
        for (int y = 0; y < S; y++) rg_tex_put(s_pbg_tx[k], 0, y, m + y * S, S);
        s_pbg_tf[k] = fi;
    }
    s_pbg_tu[k] = ++s_pbg_tick;
    float X = cx + OX + 0.5f, Y = cy + 0.5f, hx = rx + 0.5f, hy = ry + 0.5f, x0 = (float)(cx + OX - rx), y0 = (float)(cy - ry);
    float su = S / (2.0f * rx + 1), sv = S / (2.0f * ry + 1);
    int a = alpha * s_lt_alpha >> 8;
    static RgVert v[64 * 3]; int n = 0;
    float px = 0, py = 0;
    for (int i = 0; i <= 64; i++) {
        float t = 2 * PI_F * i / 64, cs = cosf(t), sn = sinf(t), m = MAXF(fabsf(cs), fabsf(sn));
        float qx = X + cs / m * hx, qy = Y + sn / m * hy;
        if (i) {
            u32 c0 = ga(a) | (hue[(h0 + i - 1) & 63] & 0xFFFFFF), c1 = ga(a) | (hue[(h0 + i) & 63] & 0xFFFFFF);
            v[n++] = (RgVert){ X, Y, (X - x0) * su, (Y - y0) * sv, c0 };
            v[n++] = (RgVert){ px, py, (px - x0) * su, (py - y0) * sv, c0 };
            v[n++] = (RgVert){ qx, qy, (qx - x0) * su, (qy - y0) * sv, c1 };
        }
        px = qx; py = qy;
    }
    rg_ptris(s_pbg_tx[k], ps, RG_ADD, v, n);
    return 1;
}
void gfx_pbglyph(int cx, int cy, int rx, int ry, int frame, float hue0, int alpha)
{
    static u32 hue[64]; static int ready;
    if (!s_pbg || rx < 2 || ry < 1 || alpha <= 0) return;
    if (!ready) {   // saturated rainbow, 64 steps
        for (int i = 0; i < 64; i++) {
            float h6 = i * 6.0f / 64; int k = (int)h6; float f = h6 - k, q = 1 - f, r, g, b;
            switch (k) { case 0: r = 1; g = f; b = 0; break; case 1: r = q; g = 1; b = 0; break; case 2: r = 0; g = 1; b = f; break;
                         case 3: r = 0; g = q; b = 1; break; case 4: r = f; g = 0; b = 1; break; default: r = 1; g = 0; b = q; break; }
            hue[i] = RGB((int)(r * 255), (int)(g * 255), (int)(b * 255));
        }
        ready = 1;
    }
    int fi = ((frame % s_pbg_frames) + s_pbg_frames) % s_pbg_frames;
    if (GPU_ON && lt_pbglyph(cx, cy, rx, ry, fi, hue, (int)(hue0 * 64) & 63, alpha)) return;
    const u8 *m = s_pbg + (size_t)fi * s_pbg_size * s_pbg_size;
    int S = s_pbg_size, h0 = (int)(hue0 * 64) & 63;
    int x0 = MAXF(cx - rx, s_cx0), x1 = MINF(cx + rx, s_cx1 - 1), y0 = MAXF(cy - ry, s_cy0), y1 = MINF(cy + ry, s_cy1 - 1);
    for (int y = y0; y <= y1; y++) {
        int my = (y - (cy - ry)) * S / (2 * ry + 1);
        const u8 *row = m + my * S;
        for (int x = x0; x <= x1; x++) {
            int v = row[(x - (cx - rx)) * S / (2 * rx + 1)];
            if (!v) continue;
            // hue by angle on the ground (the ellipse unsquashed); a cheap octant atan
            float dx = (float)(x - cx), dy = (float)(y - cy) * rx / ry, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
            float a = ax > ay ? ay / (ax + 1e-3f) * 0.125f : 0.25f - ax / (ay + 1e-3f) * 0.125f;   // 0..0.25 per quadrant
            if (dx < 0) a = 0.5f - a;
            if (dy < 0) a = 1 - a;
            lpadd(x, y, hue[(h0 + (int)(a * 64)) & 63], v * alpha / 256);
        }
    }
}

// soft additive line: full color on the centre line, fading out at half-width w
void gfx_beam(float x0, float y0, float x1, float y1, float w, u32 c)
{
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 0.5f) { gfx_glow((int)x0, (int)y0, (int)(w + 1), c); return; }
    if (w < 0.5f) w = 0.5f;
    if (GPU_ON && lt_beam(x0, y0, x1, y1, w + 0.5f, 0.5f, 0.5f, c)) return;
    int major_x = fabsf(dx) >= fabsf(dy);
    float steps = major_x ? fabsf(dx) : fabsf(dy);
    float sx = dx / steps, sy = dy / steps;
    float cs = (major_x ? fabsf(dx) : fabsf(dy)) / len;     // cross-section is measured along the minor axis
    float half = w / cs;
    int ws = (int)(half + 1);
    float inv = 1.0f / (half + 0.5f);
    for (int i = 0; i <= (int)steps; i++) {
        float px = x0 + sx * i, py = y0 + sy * i;
        if (major_x) {
            int x = (int)(px + 0.5f); if ((unsigned)x >= s_vw) continue;
            int yc = (int)floorf(py);
            for (int k = -ws; k <= ws + 1; k++) {
                float d = fabsf(yc + k - py) * inv; if (d >= 1) continue;
                int a = (int)((1 - d) * (1 - d) * 256); lpadd(x, yc + k, c, a);
            }
        } else {
            int y = (int)(py + 0.5f); if ((unsigned)y >= SCREEN_H) continue;
            int xc = (int)floorf(px);
            for (int k = -ws; k <= ws + 1; k++) {
                float d = fabsf(xc + k - px) * inv; if (d >= 1) continue;
                int a = (int)((1 - d) * (1 - d) * 256); lpadd(xc + k, y, c, a);
            }
        }
    }
}

// needle of light from (x0, y0) to (x1, y1) in any direction: half-width w at the foot narrowing to a point, color c
// at the foot fading out toward the tip (gfx_spike laid down; the Launcher beam is a bundle of these)
void gfx_needle(float x0, float y0, float x1, float y1, float w, u32 c)
{
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 1 || w < 0.3f) return;
    if (GPU_ON && lt_needle(x0, y0, x1, y1, w, c)) return;
    int major_x = fabsf(dx) >= fabsf(dy);
    float steps = major_x ? fabsf(dx) : fabsf(dy);
    float sx = dx / steps, sy = dy / steps, cs = steps / len;
    for (int i = 0; i <= (int)steps; i++) {
        float u = 1 - i / steps;                                       // 1 foot .. 0 tip
        int k = (int)(u * (0.35f + 0.65f * u) * 256); if (k <= 0) continue;
        float hw = (w * sqrtf(u) + 0.35f) / cs, inv = 1.0f / (hw + 0.5f);
        float px = x0 + sx * i, py = y0 + sy * i;
        int ws = (int)(hw + 1);
        if (major_x) {
            int x = (int)(px + 0.5f); if ((unsigned)x >= s_vw) continue;
            int yc = (int)floorf(py);
            for (int q = -ws; q <= ws + 1; q++) { float d = fabsf(yc + q - py) * inv; if (d < 1) lpadd(x, yc + q, c, (int)((1 - d) * (1 - d) * k)); }
        } else {
            int y = (int)(py + 0.5f); if ((unsigned)y >= SCREEN_H) continue;
            int xc = (int)floorf(px);
            for (int q = -ws; q <= ws + 1; q++) { float d = fabsf(xc + q - px) * inv; if (d < 1) lpadd(xc + q, y, c, (int)((1 - d) * (1 - d) * k)); }
        }
    }
}

// Wide beams (the Launcher, user 2026-12-13): gfx_beam / gfx_needle step along the screen's major axis, so their
// ends are cut along x or y - on a wide slanted beam that showed as a flat vertical / horizontal edge at the muzzle.
// These measure every pixel against the beam itself: the ends are cut ACROSS the beam, and pieces that share an end
// point tile exactly (a pixel belongs to the piece whose [0, len) holds it), so body + tip have no seam.
// taper 0: gfx_beam's soft profile, half-width w, rounded back reaching back * w behind (x0, y0) (0 = cut square);
// taper 1: gfx_needle's shape, half-width w at (x0, y0) narrowing to a point at (x1, y1), colour fading toward it.
static void beam_shape(float x0, float y0, float x1, float y1, float w, u32 c, float back, int taper)
{
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 0.5f || w < 0.3f) return;
    if (GPU_ON && (taper ? lt_needle(x0, y0, x1, y1, w, c) : lt_beam_across(x0, y0, x1, y1, w, c, back))) return;
    float ux = dx / len, uy = dy / len;
    int major_x = fabsf(dx) >= fabsf(dy);
    float steps = major_x ? fabsf(dx) : fabsf(dy), sx = dx / steps, sy = dy / steps, cs = steps / len;
    float wb = w + 0.5f, iwb = 1.0f / wb, iback = back > 0 ? 1.0f / (back * wb) : 0;
    int ws = (int)(wb / cs + 1), ext = (int)(wb + 2);   // minor half-span; steps past the ends (cuts across the beam lean)
    for (int i = -ext; i <= (int)steps + ext; i++) {
        float px = x0 + sx * i, py = y0 + sy * i;
        int a = major_x ? (int)(px + 0.5f) : (int)(py + 0.5f);
        if (major_x ? (unsigned)a >= s_vw : (unsigned)a >= SCREEN_H) continue;
        int mc = (int)floorf(major_x ? py : px);
        for (int k = -ws; k <= ws + 1; k++) {
            int X = major_x ? a : mc + k, Y = major_x ? mc + k : a;
            float rx = X - x0, ry = Y - y0, al = rx * ux + ry * uy, pe = fabsf(rx * uy - ry * ux);
            if (al >= len) continue;                 // the far end: cut square (a tip / the next piece starts there)
            float d; int kk = 256;
            if (taper) {
                if (al < 0) continue;
                float u = 1 - al / len;              // 1 foot .. 0 tip
                kk = (int)(u * (0.35f + 0.65f * u) * 256); if (kk <= 0) continue;
                d = pe / (w * sqrtf(u) + 0.85f);
            } else if (al < 0) {
                if (back <= 0) continue;
                float ea = al * iback, ep = pe * iwb; d = sqrtf(ea * ea + ep * ep);   // the rounded back: an ellipse
            } else d = pe * iwb;
            if (d < 1) lpadd(X, Y, c, (int)((1 - d) * (1 - d) * kk));
        }
    }
}
void gfx_beam_across(float x0, float y0, float x1, float y1, float w, u32 c, float back) { beam_shape(x0, y0, x1, y1, w, c, back, 0); }
void gfx_needle_across(float x0, float y0, float x1, float y1, float w, u32 c) { beam_shape(x0, y0, x1, y1, w, c, 0, 1); }

// vertical needle of light from (x, y) up to (x, y - h): half-width w at the foot narrowing to a point, color c at
// the foot fading out towards the tip (PSO's telepipe column is a bundle of these)
void gfx_spike(float x, float y, float h, float w, u32 c)
{
    if (h < 1 || w < 0.3f) return;
    if (GPU_ON && lt_needle(x, y, x, y - h, w, c)) return;
    int y0 = (int)(y - h), y1 = (int)y;
    if (y0 < 0) y0 = 0;
    if (y1 > SCREEN_H - 1) y1 = SCREEN_H - 1;
    for (int yy = y0; yy <= y1; yy++) {
        float t = (y - yy) / h;                          // 0 foot .. 1 tip
        if (t < 0) t = 0;
        if (t > 1) continue;                             // a row above a short spike's tip
        float u = 1 - t, hw = w * sqrtf(u) + 0.35f, inv = 1.0f / (hw + 0.5f);
        int k = (int)(u * (0.35f + 0.65f * u) * 256);  // brightness falls off faster near the tip
        if (k <= 0) continue;
        u32 *row = s_px + yy * s_pitch;
        int xa = (int)floorf(x - hw - 1), xb = (int)ceilf(x + hw + 1);
        if (xa < 0) xa = 0;
        if (xb > s_vw - 1) xb = s_vw - 1;
        for (int xx = xa; xx <= xb; xx++) {
            float d = fabsf(xx + 0.5f - x) * inv; if (d >= 1) continue;
            int kk = lt_k((int)((1 - d) * (1 - d) * k), xx, yy); if (kk > 0) row[xx] = add_sat(row[xx], col_scale(c, kk));
        }
    }
}

// soft additive ring (squashed vertically by squash/256 for the ground plane)
static void ring_span(u32 *row, int yy, int cx, int x0, int x1, float fy2, int r, int thick, u32 c)
{
    for (int x = x0; x <= x1; x++) {
        int xx = cx + x; if ((unsigned)xx >= s_vw) continue;
        float d = fabsf(sqrtf(x * x + fy2) - r) / thick; if (d >= 1) continue;
        int k = lt_k((int)((1 - d) * (1 - d) * 256), xx, yy); if (k > 0) row[xx] = add_sat(row[xx], col_scale(c, k));
    }
}
void gfx_glow_ring(int cx, int cy, int r, int thick, int squash, u32 c)
{
    if (r <= 0 || thick <= 0 || squash <= 0 || s_glow_cap == 0) return;
    if (s_glow_cap > 0) s_glow_cap--;
    if (GPU_ON && lt_ring(cx, cy, r, thick, squash, c)) return;
    int ro = r + thick, ri = r - thick, ry = ro * squash / 256; if (ry < 1) ry = 1;
    float k = 256.0f / squash;
    for (int y = -ry; y <= ry; y++) {
        int yy = cy + y; if ((unsigned)yy >= SCREEN_H) continue;
        float fy = y * k, fy2 = fy * fy;
        if (fy2 >= ro * ro) continue;
        int wo = (int)sqrtf(ro * ro - fy2);
        u32 *row = s_px + yy * s_pitch;
        if (ri > 0 && fy2 < ri * ri) {
            int wi = (int)sqrtf(ri * ri - fy2);
            ring_span(row, yy, cx, -wo, -wi, fy2, r, thick, c);
            ring_span(row, yy, cx, wi, wo, fy2, r, thick, c);
        } else ring_span(row, yy, cx, -wo, wo, fy2, r, thick, c);
    }
}

// a small gfx_glow_ring that comes back all the time at the same few sizes (the warning rings of your waiting blasts):
// one cached white picture of the ring per size, tinted: 4 vertices instead of ~120 (Baranz Launcher can have 44 blasts
// waiting at once). Bigger ones, and the CPU: gfx_glow_ring
void gfx_warn_ring(int cx, int cy, int r, int thick, int squash, u32 c)
{
    int ro = r + thick, ry = ro * squash / 256;
    if (GPU_ON && r > 0 && thick > 0 && ry > 0 && ro <= 64 && s_glow_cap < 0) {
        if (cx + ro < 0 || cx - ro >= s_vw || cy + ry < 0 || cy - ry >= SCREEN_H) return;
        RgStamp st; u32 *px; int sd, w = 2 * ro + 1, h = 2 * ry + 1;
        int got = rg_stamp(rg_key(rg_key(0, "warnr", 5), (int[4]){ r, thick, squash, s_lt_crisp }, 16), w, h, &st, &px, &sd);
        if (got >= 0) {
            if (got == 0) for (int y = 0; y < h; y++) {
                float fy = (y - ry) * 256.0f / squash;
                for (int x = 0; x < w; x++) {
                    float d = fabsf(sqrtf((float)((x - ro) * (x - ro)) + fy * fy) - r) / thick;
                    int k = d < 1 ? (int)((1 - d) * (1 - d) * 256) : 0;
                    if (k > 0 && s_lt_crisp) k = lt_crisp_k(k, x, y);
                    px[y * sd + x] = (u32)MINF(k, 255) << 24 | 0xFFFFFF;
                }
            }
            u32 cc = lt_col(c, 256);
            rg_stamp_draw(&st, RG_ADD, cx - ro + OX, cy - ry, 1, cc, cc);
            return;
        }
    }
    gfx_glow_ring(cx, cy, r, thick, squash, c);
}

// fast atan2 (max error ~0.005 rad)
static float fatan2(float y, float x)
{
    float ax = fabsf(x), ay = fabsf(y), mn = MINF(ax, ay), mx = MAXF(ax, ay) + 1e-9f, t = mn / mx, t2 = t * t;
    float r = ((-0.0464964749f * t2 + 0.15931422f) * t2 - 0.327622764f) * t2 * t + t;
    if (ay > ax) r = 1.57079637f - r;
    if (x < 0) r = 3.14159274f - r;
    return y < 0 ? -r : r;
}

// additive swept band (photon weapon swing): angles a0..a1 (radians, a0 < a1) between radii r0 and r1,
// brightness ramps from 0 at a0 to full at a1 (the blade's leading edge); squash flattens y
void gfx_swing(int cx, int cy, float a0, float a1, float r0, float r1, int squash, u32 c)
{
    if (a1 <= a0 || r1 <= r0 || squash <= 0) return;
    if (a1 - a0 > 2 * PI_F) a0 = a1 - 2 * PI_F;
    if (GPU_ON && lt_swing(cx, cy, a0, a1, r0, r1, squash, c)) return;
    float sq = squash / 256.0f, span = a1 - a0, r02 = r0 * r0, r12 = r1 * r1, dr = r1 - r0;
    int ry = (int)(r1 * sq) + 1;
    for (int y = -ry; y <= ry; y++) {
        int yy = cy + y; if ((unsigned)yy >= SCREEN_H) continue;
        float fy = y / sq, fy2 = fy * fy;
        if (fy2 >= r12) continue;
        int wo = (int)sqrtf(r12 - fy2);
        u32 *row = s_px + yy * s_pitch;
        for (int x = -wo; x <= wo; x++) {
            int xx = cx + x; if ((unsigned)xx >= s_vw) continue;
            float d2 = x * x + fy2; if (d2 < r02 || d2 > r12) continue;
            float t = fatan2(fy, (float)x) - a0;
            while (t < 0) t += 2 * PI_F;
            while (t > 2 * PI_F) t -= 2 * PI_F;
            if (t > span) continue;
            t /= span;
            float u = (sqrtf(d2) - r0) / dr, prof = u > 0.88f ? (1 - u) * 8.33f : u < 0.25f ? u * 4 : 1;   // full almost to the rim (2026-12-14: the swing's edge line ends with it)
            int k = (int)(t * t * prof * 256);
            if (k > 0 && (k = lt_k(k, xx, yy)) > 0) row[xx] = add_sat(row[xx], col_scale(c, k));
        }
    }
}

// a cone of breath / cold (Gibarta, user 2026-12-18): additive wedge from (cx,cy) toward ang, +-half wide, out to r1.
// Brightest near the mouth, fading outward and to soft angular edges; flow > 0 adds drifting radial streaks
// (frost blowing outward: the streak pattern slides out with flow), the outer edge is feathered.
void gfx_cone(int cx, int cy, float ang, float half, float r0, float r1, int squash, u32 c, float flow)
{
    if (r1 <= r0 || squash <= 0 || half <= 0) return;
    if (GPU_ON && lt_cone(cx, cy, ang, half, r0, r1, squash, c, flow)) return;
    float sq = squash / 256.0f, r12 = r1 * r1, r02 = r0 * r0, dr = r1 - r0;
    int ry = (int)(r1 * sq) + 1;
    for (int y = -ry; y <= ry; y++) {
        int yy = cy + y; if ((unsigned)yy >= SCREEN_H) continue;
        float fy = y / sq, fy2 = fy * fy;
        if (fy2 >= r12) continue;
        int wo = (int)sqrtf(r12 - fy2);
        u32 *row = s_px + yy * s_pitch;
        for (int x = -wo; x <= wo; x++) {
            int xx = cx + x; if ((unsigned)xx >= s_vw) continue;
            float d2 = x * x + fy2; if (d2 < r02 || d2 > r12) continue;
            float da = fatan2(fy, (float)x) - ang;
            while (da > PI_F) da -= 2 * PI_F;
            while (da < -PI_F) da += 2 * PI_F;
            float ea = fabsf(da) / half; if (ea >= 1) continue;
            float d = sqrtf(d2), u = (d - r0) / dr;
            float side = 1 - ea * ea;                                   // soft sides
            float rad = (1 - u) * (1 - u) * 0.75f + 0.25f;              // bright at the mouth
            if (u > 0.8f) rad *= (1 - u) * 5;                           // feathered front
            float k = side * rad;
            if (flow > 0) {   // streaks: angle bands, each with its own puffs sliding outward
                int band = (int)((da / half + 1) * 9);
                u32 h = (u32)band * 2654435761u;
                float ph = d * 0.045f - flow * 3.0f + (h >> 24) * 0.0245f;
                float s = 0.5f + 0.5f * sinf(ph * 6.2832f);
                k *= 0.55f + 0.45f * s * s;
            }
            int kk = (int)(k * 256);
            if (kk > 0 && (kk = lt_k(kk, xx, yy)) > 0) row[xx] = add_sat(row[xx], col_scale(c, kk));
        }
    }
}

// ------------------------------------------------------------------ menu space backdrop
// Deep space behind the menus: the static layer (gradient, nebulae, galaxies, ~900 stars) is baked once
// into s_space and copied each frame; a few brighter stars drift and twinkle on top.
static u32 *s_space;

static float sp_hash(int x, int y, int seed)          // 0..1
{
    u32 h = (u32)x * 374761393u + (u32)y * 668265263u + (u32)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
static float sp_noise(float x, float y, int seed)     // smooth value noise 0..1
{
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = sp_hash(ix, iy, seed), b = sp_hash(ix + 1, iy, seed), c = sp_hash(ix, iy + 1, seed), d = sp_hash(ix + 1, iy + 1, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
static float sp_fbm(float x, float y, int seed)
{
    float v = 0, amp = 0.5f;
    for (int o = 0; o < 5; o++) { v += sp_noise(x, y, seed + o * 17) * amp; x *= 2.03f; y *= 2.03f; amp *= 0.5f; }
    return v;   // ~0..1
}
static void sp_add(float *px, float r, float g, float b, float k) { px[0] += r * k; px[1] += g * k; px[2] += b * k; }

static int s_space_w, s_space_h;   // the frame size it was baked for
static void space_bake(void)
{
    const int sox = WIDE_X0, soy = (SCREEN_H - UI_H) / 2;   // where the 16:9 picture sits on this frame
    s_space_w = SCREEN_W; s_space_h = SCREEN_H;
    float *acc = malloc((SCREEN_W / 2) * (SCREEN_H / 2) * 3 * sizeof(float));   // computed per 2x2 block (pixel art + 4x cheaper)
    s_space = malloc(SCREEN_W * SCREEN_H * sizeof(u32));
    if (!acc || !s_space) { free(acc); free(s_space); s_space = NULL; return; }
    // nebulae: colored fbm clouds inside soft elliptical masks (kept away from the logo and Ragol)
    static const struct { float x, y, rx, ry, r, g, b, k; int seed; } neb[] = {
        { 120, 150, 230, 150, 120,  50, 160, 0.85f, 3 },   // violet, upper left
        {  80, 120, 120,  90, 230,  70, 120, 0.55f, 9 },   // magenta core inside it
        { 560, 110, 210, 120,  40, 130, 170, 0.70f, 21 },  // teal, upper right
        { 150, 420, 220, 110, 170,  60,  50, 0.45f, 33 },  // dusky red, lower left
        { 330, 250, 330, 200,  50,  70, 140, 0.30f, 47 },  // faint blue haze over everything
    };
    // galaxies: spiral (arms > 0) or elliptical (arms 0), tilt = minor/major axis
    static const struct { float x, y, size, tilt, ang, r, g, b, k; int arms; } gal[] = {
        {  64, 268, 30, 0.45f,  0.5f, 210, 200, 255, 1.0f, 2 },
        { 604, 236, 16, 0.70f, -0.4f, 255, 225, 190, 0.9f, 0 },
        { 372, 448, 22, 0.18f,  0.15f, 200, 215, 255, 0.8f, 2 },
        { 250,  58, 12, 0.55f,  1.1f, 255, 215, 230, 0.7f, 2 },
        { 470, 300,  9, 0.80f,  0.0f, 255, 235, 200, 0.6f, 0 },
    };
    for (int yy = 0; yy < SCREEN_H / 2; yy++)
        for (int xx = 0; xx < SCREEN_W / 2; xx++) {
            int x = xx * 2 + 1 - sox, y = yy * 2 + 1 - soy;
            float *p = acc + (yy * (SCREEN_W / 2) + xx) * 3;
            { float gy = CLAMP(y, 1, UI_H - 1); p[0] = 3; p[1] = 6 + gy / 26.0f; p[2] = 18 + gy / 11.0f; }             // deep-space gradient
            for (unsigned n = 0; n < sizeof neb / sizeof neb[0]; n++) {
                float dx = (x - neb[n].x) / neb[n].rx, dy = (y - neb[n].y) / neb[n].ry, d = dx * dx + dy * dy;
                if (d >= 1.6f) continue;
                float m = 1 - d / 1.6f; m *= m;
                float f = sp_fbm(x * 0.012f, y * 0.012f, neb[n].seed);
                f = f * 1.7f - 0.55f; if (f <= 0) continue;
                sp_add(p, neb[n].r, neb[n].g, neb[n].b, f * f * m * neb[n].k);
                // dark dust lanes cut into the brightest parts
                float dust = sp_fbm(x * 0.03f, y * 0.03f, neb[n].seed + 5);
                if (dust > 0.62f) { float k = 1 - (dust - 0.62f) * 3; if (k < 0.3f) k = 0.3f; p[0] *= k; p[1] *= k; p[2] *= k; }
            }
            for (unsigned gi = 0; gi < sizeof gal / sizeof gal[0]; gi++) {
                float dx = x - gal[gi].x, dy = y - gal[gi].y;
                if (fabsf(dx) > gal[gi].size * 3.2f || fabsf(dy) > gal[gi].size * 3.2f) continue;
                float c = cosf(gal[gi].ang), s = sinf(gal[gi].ang);
                float u = dx * c + dy * s, v = (-dx * s + dy * c) / gal[gi].tilt;
                float r = sqrtf(u * u + v * v) / gal[gi].size;
                if (r > 3) continue;
                float core = expf(-r * r * 18), disc = expf(-r * 2.2f), k;
                if (gal[gi].arms) {
                    float th = atan2f(v, u), arm = 0.5f + 0.5f * cosf(2 * (th - 2.6f * logf(r + 0.05f)));
                    k = core * 1.4f + disc * (0.15f + 0.85f * arm * arm * arm) * 0.75f;
                } else k = core * 1.2f + expf(-r * 3.0f) * 0.6f;
                sp_add(p, gal[gi].r, gal[gi].g, gal[gi].b, k * gal[gi].k);
            }
        }
    // pixel-art pass: 2x2 blocks, each channel posterized to steps of SP_STEP with a 4x4 ordered dither,
    // so nebulae and galaxies read as chunky banded pixels instead of smooth gradients
    #define SP_STEP 14
    static const u8 bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    for (int by = 0; by < SCREEN_H; by += 2)
        for (int bx = 0; bx < SCREEN_W; bx += 2) {
            const float *p = acc + ((by >> 1) * (SCREEN_W / 2) + (bx >> 1)) * 3;
            float s[3] = { p[0] * 4, p[1] * 4, p[2] * 4 };   // (the posterize below divides by 4)
            float th = (bayer[((by >> 1) & 3) * 4 + ((bx >> 1) & 3)] + 0.5f) / 16.0f;
            int ch[3];
            for (int k = 0; k < 3; k++) {
                float v = s[k] * 0.25f / SP_STEP;
                int lv = (int)v + ((v - (int)v) > th);
                ch[k] = lv * SP_STEP > 255 ? 255 : lv * SP_STEP;
            }
            u32 c = RGB(ch[0], ch[1], ch[2]);
            for (int q = 0; q < 4; q++) s_space[(by + (q >> 1)) * SCREEN_W + bx + (q & 1)] = c;
        }
    free(acc);
    // stars on the same 2-px grid: dim specks, brighter ones with a block halo, the brightest with a cross glint;
    // color from blue-white to amber
    for (int i = 0; i < 520 * SCREEN_W / WIDE_W * SCREEN_H / UI_H; i++) {
        int x = (int)(sp_hash(i, 1, 77) * SCREEN_W) & ~1, y = (int)(sp_hash(i, 2, 77) * SCREEN_H) & ~1;
        float b = sp_hash(i, 3, 77); b = b * b * b;                 // most stars dim
        float tint = sp_hash(i, 4, 77);
        u32 c = tint < 0.15f ? RGB(255, 215, 170) : tint < 0.75f ? RGB(225, 230, 255) : RGB(190, 230, 255);
        int k = (int)(256 * (0.18f + b * 0.82f));
        if (b < 0.08f) {                                            // faint dust: a single pixel
            if (x < SCREEN_W && y < SCREEN_H) s_space[y * SCREEN_W + x] = add_sat(s_space[y * SCREEN_W + x], col_scale(c, k));
            continue;
        }
        for (int d = -3; d <= 3; d++)
            for (int e = -3; e <= 3; e++) {
                int ad = d < 0 ? -d : d, ae = e < 0 ? -e : e, kk;
                if (!d && !e) kk = k;                                   // the star
                else if (ad + ae == 1 && b > 0.3f) kk = k * 3 / 10;      // block halo
                else if ((!d || !e) && b > 0.7f) kk = k * 2 / (5 * (ad + ae));   // glint arms
                else continue;
                int px = x + d * 2, py = y + e * 2;
                if (px < 0 || py < 0 || px >= SCREEN_W - 1 || py >= SCREEN_H - 1) continue;
                u32 cc = col_scale(c, kk);
                for (int q = 0; q < 4; q++) { u32 *o = s_space + (py + (q >> 1)) * SCREEN_W + px + (q & 1); *o = add_sat(*o, cc); }
            }
    }
}

// GPU (stage 4): the backdrop is drawn in 2x2 blocks except the faint dust pixels, so it goes up as a half-size ARGB
// texture (427x240 in 512x256, 512 KB) drawn at 2x, plus the pixels that differ from their block as 1-px rects: the same
// picture. The Xbox then frees the 1.6 MB baked copy (re-baked only if the CPU has to draw it after all).
static Img32 s_space_im; static int s_space_nd, s_space_bad; static short (*s_space_dxy)[2]; static u32 *s_space_dc;
static int space_gpu_build(void)
{
    if (!s_space) space_bake();
    if (!s_space) return 0;
    const int W = SCREEN_W / 2, H = SCREEN_H / 2;
    if (!img32_alloc(&s_space_im, W, H)) return 0;
    static u32 row[FRAME_W_MAX / 2];
    int nd = 0, cap = 0;
    for (int pass = 0; pass < 2; pass++) {   // pass 0 counts the odd pixels, pass 1 stores them (+ uploads the blocks)
        if (pass) {
            s_space_dxy = malloc(sizeof *s_space_dxy * (cap ? cap : 1)); s_space_dc = malloc(sizeof *s_space_dc * (cap ? cap : 1));
            if (!s_space_dxy || !s_space_dc) { free(s_space_dxy); free(s_space_dc); s_space_dxy = NULL; s_space_dc = NULL; img32_free(&s_space_im); return 0; }
        }
        for (int by = 0; by < H; by++) {
            for (int bx = 0; bx < W; bx++) {
                const u32 *p = s_space + (by * 2) * SCREEN_W + bx * 2;
                u32 base = p[SCREEN_W + 1] & 0xFFFFFF;   // the block's colour = its bottom-right pixel (dust lands top-left)
                if (pass) row[bx] = 0xFF000000u | base;
                for (int q = 0; q < 3; q++) {
                    u32 c = p[(q >> 1) * SCREEN_W + (q & 1)] & 0xFFFFFF;
                    if (c == base) continue;
                    if (!pass) cap++;
                    else { s_space_dxy[nd][0] = (short)(bx * 2 + (q & 1)); s_space_dxy[nd][1] = (short)(by * 2 + (q >> 1)); s_space_dc[nd] = c; nd++; }
                }
            }
            if (pass) {   // (854 x 480: one texture; bigger PC views: a few)
                const Img32 *im = &s_space_im; int ty = 0;
                while (ty + 1 < im->ny && by >= im->ys[ty + 1]) ty++;
                for (int tx = 0; tx < im->nx; tx++) rg_tex_put32(im->tex[ty * im->nx + tx], 0, by - im->ys[ty], row + im->xs[tx], MINF(im->ws[tx], W - im->xs[tx]));
            }
        }
    }
    s_space_nd = nd;
#ifdef NXDK
    free(s_space); s_space = NULL;
#endif
    return 1;
}
// PC: the frame has another size (main.c): the viewport follows, what was made for the old size goes
void gfx_view_changed(void)
{
#ifndef NXDK
    gfx_ui(0);
    if (s_space_w == FRAME_W && s_space_h == FRAME_H) return;   // (not baked yet, or back at that size)
    free(s_space); s_space = NULL;
    img32_free(&s_space_im); free(s_space_dxy); free(s_space_dc); s_space_dxy = NULL; s_space_dc = NULL; s_space_nd = 0; s_space_bad = 0;
#endif
}
// a picture of 2 x 2 px blocks (w <= 256, h <= 128, ARGB) at frame pixel x, y: the menus' planet. New pixels each time
// `fresh` is set; two textures in turn, so the one the GPU may still read is never written.
void gfx_blocks(const u32 *px, int w, int h, int x, int y, int fresh)
{
    static int tex[2] = { -1, -1 }, cur, bad;
    if (GPU_ON && !bad) {
        for (int k = 0; k < 2; k++) if (tex[k] < 0) { tex[k] = rg_tex_new32(8, 7); fresh = 1; }
        if (tex[0] < 0 || tex[1] < 0) bad = 1;
        else {
            if (fresh) { cur ^= 1; for (int r = 0; r < h; r++) rg_tex_put32(tex[cur], 0, r, px + r * w, w); }
            rg_pquad(tex[cur], -1, RG_ALPHA, (float)(OX + x), (float)y, (float)(OX + x + w * 2), (float)(y + h * 2), 0, 0, (float)w, (float)h, 0xFFFFFFFF);
            return;
        }
    }
    for (int r = 0; r < h; r++) for (int c = 0; c < w; c++) { u32 p = px[r * w + c]; if (p >> 24) gfx_rect_blend(x + c * 2, y + r * 2, 2, 2, p & 0xFFFFFF, p >> 24); }
}
void gfx_space(float t)
{
    if (GPU_ON && !s_space_bad && (s_space_im.nx || space_gpu_build())) {
        rg_layer_clear(0);   // (covers the whole frame: no CPU layer under it)
        const Img32 *im = &s_space_im;   // (each texel 2 x 2 px)
        for (int k = 0; k < im->nx * im->ny; k++) {
            int tx = k % im->nx, ty = k / im->nx, x0 = im->xs[tx], y0 = im->ys[ty], w = MINF(im->ws[tx], im->w - x0), h = MINF(im->hs[ty], im->h - y0);
            rg_pquad(im->tex[k], -1, RG_ALPHA, (float)(OX + x0 * 2), (float)(y0 * 2), (float)(OX + (x0 + w) * 2), (float)((y0 + h) * 2), 0, 0, (float)w, (float)h, 0xFFFFFFFF);
        }
        for (int i = 0; i < s_space_nd; i++) rg_rect(RG_ALPHA, s_space_dxy[i][0] + OX, s_space_dxy[i][1], 1, 1, 0xFF000000u | s_space_dc[i]);
    } else {
        if (GPU_ON) s_space_bad = 1;   // (no texture memory: the CPU copy from now on)
        if (!s_space) space_bake();
        if (!s_space) { gfx_clear(RGB(4, 10, 30)); return; }
        for (int y = 0; y < SCREEN_H; y++) memcpy(s_px + y * s_pitch, s_space + y * SCREEN_W, SCREEN_W * sizeof(u32));
    }
    // the brighter foreground stars drift slowly (Pioneer 2 in orbit) and twinkle
    for (int i = 0; i < 70; i++) {
        u32 h = (u32)i * 2654435761u;
        // on the backdrop's 2-px grid, brightness in 3 steps (pixel-art twinkle)
        int x = ((int)((h % SCREEN_W) + t * (3 + (h >> 28) * 0.8f)) % SCREEN_W) & ~1, y = (int)((h >> 10) % SCREEN_H) & ~1;
        int tw = 110 + 70 * (int)(1.5f + 1.49f * sinf(t * (1.3f + (h >> 24 & 7) * 0.35f) + (h & 255)));
        u32 c = (h >> 20 & 3) == 0 ? RGB(255, 225, 190) : RGB(205, 225, 255);
        if ((h >> 30) == 3) {   // the biggest ones: a 2x2 block with a plus of blocks
            u32 d = col_scale(c, tw / 3);
            gfx_add_rect(x, y, 2, 2, col_scale(c, tw));
            gfx_add_rect(x + 2, y, 2, 2, d); gfx_add_rect(x - 2, y, 2, 2, d); gfx_add_rect(x, y + 2, 2, 2, d); gfx_add_rect(x, y - 2, 2, 2, d);
        } else if (GPU_ON) rg_rect(RG_ADD, x + OX, y, 1, 1, 0xFF000000 | col_scale(c, tw));
        else padd(x, y, col_scale(c, tw));
    }
}

// x,y = anchor, integer scale (nearest neighbour), honours gfx_skin; solid != 0: the silhouette in that color,
// solid == GFX_TEASE: the sprite darkened and faded (locked cosmetics: a look at what you'd unlock)
void gfx_sprite_scaled(int id, int x, int y, int scale, int flip, u32 solid)
{
    if (id < 0 || id >= s_nspr || scale < 1) return;
    const SpriteRec *d = SREC(id);
    const u32 (*sp)[256] = skin_pal(d->group);
    const u32 *pal = sp ? sp[0] : s_pal[d->group][0];
    static u32 tease[256];
    uint64_t pk = pal_key(0, sp != NULL);
    if (solid == GFX_TEASE) {
        pk |= 1ull << 62;   // grey = luma; color = grey + (c - grey) * SAT, then * BRIGHT (glow and see-through entries too)
        for (int k = 0; k < 256; k++) {
            u32 c = pal[k]; int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255, l = (r * 77 + g * 150 + b * 29) >> 8;
            r = (l + (r - l) * CFG_TEASE_SAT / 256) * CFG_TEASE_BRIGHT >> 8;
            g = (l + (g - l) * CFG_TEASE_SAT / 256) * CFG_TEASE_BRIGHT >> 8;
            b = (l + (b - l) * CFG_TEASE_SAT / 256) * CFG_TEASE_BRIGHT >> 8;
            tease[k] = (c & 0xFF000000u) | RGB(r, g, b);
        }
        pal = tease; solid = 0;
    }
    if (GPU_ON && gpu_sprite(id, d, pal, pk, x, y, flip, scale, 256, solid)) return;
    int as = s_addstart[d->group], ts = s_transstart[d->group];
    const u8 *base = SDATA(d); if (!base) return;
    const u32 *rows = (const u32 *)base;
    for (int r = 0; r < d->h; r++) {
        const u8 *p = base + rows[r];
        int nspans = p[0] | (p[1] << 8); p += 2;
        for (int s = 0; s < nspans; s++) {
            int sx = p[0] | (p[1] << 8), len = p[2] | (p[3] << 8);
            const u8 *ix = p + 4; p += 4 + len;
            for (int k = 0; k < len; k++) {
                int px = flip ? d->ax - (sx + k) : (sx + k) - d->ax, i = ix[k];
                int X = x + px * scale - (flip ? scale - 1 : 0), Y = y + (r - d->ay) * scale;
                for (int yy = 0; yy < scale; yy++) {
                    int ry = Y + yy; if (ry < s_cy0 || ry >= s_cy1) continue;
                    u32 *dst = s_px + ry * s_pitch;
                    for (int xx = 0; xx < scale; xx++) {
                        int rx = X + xx; if (rx < s_cx0 || rx >= s_cx1) continue;
                        if (solid) { if (!as || i < as) dst[rx] = solid; }
                        else dst[rx] = spr_px(dst[rx], pal, i, as, ts);
                    }
                }
            }
        }
    }
}
