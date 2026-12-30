// Ragol Survivors - shared declarations
#ifndef COMMON_H
#define COMMON_H

#include <SDL.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stddef.h>
#include "config.h"                 // build-time tuning knobs

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t i32;
typedef int16_t i16;

// The frame. Xbox: always 16:9 (854x480), squeezed to 640x480 anamorphic (main.c). PC (0.9.9.4, ASPECT_DRAFT.md): the
// window's shape decides it, from 854x570 (3:2) over 854x480 (16:9) to 1152x480 (21:9); main.c sets it, any frame may
// have another size, so nothing may keep it. FRAME_W_MAX / FRAME_H_MAX size the tables.
// The run's world and HUD use all of it; menus and in-run windows are laid out for a 4:3 column (UI_W x UI_H, centred
// at UI_X0 / UI_Y0) drawn through gfx_ui(1), or the 854 px wide band round it (gfx_ui(2)).
#define WIDE_W 854
#define UI_W 640
#define UI_H 480
#ifdef NXDK
#define FRAME_W 854
#define FRAME_H 480
#define FRAME_W_MAX 854
#define FRAME_H_MAX 480
#define UI_Y0 0
#else
extern int g_frame_w, g_frame_h;          // main.c
#define FRAME_W g_frame_w
#define FRAME_H g_frame_h
#define FRAME_W_MAX 1152
#define FRAME_H_MAX 570
#define UI_Y0 ((FRAME_H - UI_H) / 2)
#endif
#define SCREEN_W FRAME_W                  // menus.c (and game.c's window code) redefine these to UI_W / UI_H
#define SCREEN_H FRAME_H
#define UI_X0 ((FRAME_W - UI_W) / 2)
#define WIDE_X0 ((FRAME_W - WIDE_W) / 2)
#define VIEW_EXTRA ((FRAME_W - WIDE_W + FRAME_H - UI_H) / 2)   // how much further than on 16:9 you see (0 there)
#define PI_F 3.14159265f

#define RGB(r, g, b) ((u32)(((r) << 16) | ((g) << 8) | (b)))
#define ARRAY_LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
#define MINF(a, b) ((a) < (b) ? (a) : (b))
#define MAXF(a, b) ((a) > (b) ? (a) : (b))

// ------------------------------------------------------------------ input
typedef struct {
    float mx, my;                         // movement, -1..1 (stick or d-pad)
    int up, down, left, right;            // menu navigation (edge, with key repeat)
    int a, b, start, pb, y, x;            // edge-pressed this frame (y: demo mode on the title; x: banish on level-up)
    int lt, rt;                           // triggers, edge-pressed (PC: Q / E); menus: switch tabs / filters
    int a_held, pb_held, l_held;          // l_held: left mouse button down (PC)
    int pause;                            // PC Esc: opens the pause menu in a run (Esc is also B = cancel in menus)
    int hot, click;                       // mouse (PC): hot = UI item under the pointer when it moved / clicked (-1 none),
    int mouse_x, mouse_y;                 //   click = left click on that item; positions in frame pixels (FRAME_W x FRAME_H)
    int wheel;                            // mouse wheel notches this frame: + = scroll down (towards the user), - = up
} Input;

// clickable UI (PC mouse): draw code registers rectangles each frame, input looks them up the next frame
#define HOT_KEY 1000                      // gfx_prompts registers its "A:..." prompts as HOT_KEY + letter
void ui_hot_clear(void);
void ui_hot(int x, int y, int w, int h, int id);
int ui_hot_at(int x, int y);
#ifndef NXDK
void ui_hot_draw(void);
#endif              // id of the topmost rectangle there, -1 none
// rows one mouse wheel notch scrolls a list showing vis rows (config.h CFG_WHEEL_ROWS, at most vis - 1)
static inline int wheel_step(int vis) { int s = CFG_WHEEL_ROWS < vis - 1 ? CFG_WHEEL_ROWS : vis - 1; return s < 1 ? 1 : s; }
static inline int in_rect(int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; }

// ------------------------------------------------------------------ platform (main.c)
const char *asset_path(const char *name); // full path of a file in the assets folder
#ifndef NXDK
int pc_window_load(int *w, int *h, int *maxed);    // pcpaths.c: the window's size at the last exit (window.txt beside the save); 0 = none
void pc_window_save(int w, int h, int maxed);
#endif
// save files side by side (main.c on Xbox, pcpaths.c on PC): save.dat, .tmp (being written), .bak (the save before it),
// .bad (an unreadable save.dat, kept; SF_BAD + 1..8 = .bad2 .. .bad9)
enum { SF_DAT, SF_TMP, SF_BAK, SF_BAD, SF_PSSP = 100, SF_PSSP_TMP };   // SF_PSSP: pssp.dat / .tmp (pssp.c, Xbox only)
FILE *sf_open(int which, const char *mode);
int sf_write(int which, const void *data, int size);   // a whole file, forced onto the disk; 1 = done
int sf_move(int from, int to);             // 1 = done; fails when `to` exists (as MoveFileA does)
int sf_exists(int which);
int sf_delete(int which);
int save_write(const void *data, int size);
int save_read(void *data, int size);
const char *save_note(void);               // title message after a damaged save, or NULL
u32 rng_u32(void);
float rng_f(void);                         // 0..1
float rng_range(float lo, float hi);
int rng_int(int n);                        // 0..n-1
int plat_month(void);                      // 1..12 from the console clock
// pssp.c: started from PSO (quest "Survivors of Ragol"), going back there with reward tokens
void pssp_init(void);
int xbox_on_hdd(void);                     // Xbox: 1 = started from the hard drive, 0 = from a disc (image)
int pssp_linked(void);                     // 1 = started from PSO: Exit goes back there
void pssp_run(u32 meseta, int cleared, int area, int diff);   // a finished run
int pssp_exit(void);                       // 0 = not started from PSO

// ------------------------------------------------------------------ gfx.c
void gfx_init(SDL_Surface *screen);
void gfx_load_sprites(void);
int gfx_sprite_id(const char *name);       // -1 when missing
int gfx_pack_open(const char *file);       // equip pack (assets/eq_<L>.dat): 0 = none
void gfx_pack_close(void);
int gfx_pack_need(const char *const *prefixes, int n);   // keep exactly these sprite blocks resident; returns missing
int gfx_sprite_size(int id, int *w, int *h);
int gfx_sprite_anchor(int id, int *ax, int *ay);
int gfx_sprite_solid(int id, int x, int y);   // 1 = that pixel (sprite's own coords, unflipped) is drawn fully opaque
int gfx_sprite_center_y(int id, int cy, int scale);   // anchor y that centres the sprite box on cy
void gfx_clear(u32 c);
void gfx_rect(int x, int y, int w, int h, u32 c);
void gfx_rect_blend(int x, int y, int w, int h, u32 c, int alpha); // alpha 0..255
void gfx_frame(int x, int y, int w, int h, u32 c);
void gfx_line(int x0, int y0, int x1, int y1, u32 c);
void gfx_tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c);   // filled
void gfx_circle(int cx, int cy, int r, u32 c);
void gfx_ring(int cx, int cy, int r, int thick, u32 c);
void gfx_chip(int cx, int cy, int r, u32 fill, u32 outline);
// detail governor (2026-12-19, PERF_GOVERNOR_DRAFT.md): 0 = full detail .. 3 = least. Up one level after 2 frames in a row
// over 70% of the world budget (or with world draws dropped, or a missed vblank while over 45%); down one after 2 s under 45%.
// Frames without a run world (used 0: menus, level-up, red box, pause) change nothing.
int gfx_detail(void);
void gfx_glow_cap(int n);   // at most n more glows (gfx_glow, gfx_glow_ex, gfx_glow_ring) until reset; -1 = no limit
void gfx_detail_update(int world_used, int world_budget, int dropped, int missed_vblank, float dt);   // the EXP photon chip diamond (GPU: one cached stamp)
void gfx_ellipse_blend(int cx, int cy, int rx, int ry, u32 c, int alpha);
void gfx_text(int x, int y, const char *s, u32 c);         // PSO font, 16-px cell, proportional
void gfx_glyph_center(int bx, int by, int bw, int bh, char ch, u32 c);   // one glyph centred in a box by its ink
void gfx_text_shadow(int x, int y, const char *s, u32 c);
void gfx_text_center(int cx, int y, const char *s, u32 c);
void gfx_text_center_fit(int cx, int y, const char *s, u32 c, int maxw);   // condensed when wider than maxw
int gfx_text_width_condensed(const char *s);
void gfx_text_big(int x, int y, const char *s, u32 c, int scale);
int gfx_text_width(const char *s);
void gfx_digits(int x, int y, int value, u32 c);            // tiny 3x5 digits (damage numbers)
int gfx_tiny(int x, int y, const char *s, u32 c, int scale);   // 3x5 capitals/digits tags, returns width
int gfx_tiny_width(const char *s, int scale);
int gfx_tiny_ex(int x, int y, const char *s, u32 c, int sx, int sy, int gap);   // dot size across/down, letter gap
void gfx_tiny_fit(int cx, int cy, int w, int h, int pad, const char *s, u32 c); // as big as fits a w x h box
#define SPR_NORMAL 0
#define SPR_FLASH 1
#define SPR_FROZEN 2
void gfx_sprite(int id, int x, int y, int mode);             // x,y = anchor (feet)
void gfx_sprite_ex(int id, int x, int y, int mode, int flip); // flip = mirror left/right
void gfx_sprite_alpha(int a);   // see-through strength of the gfx_sprite_ex calls that follow (256 = solid)
void gfx_sprite_outlined(int id, int x, int y, int mode, u32 c); // 1-px outline of color c
void gfx_sprite_outlined_ex(int id, int x, int y, int mode, u32 c, int flip); // ... mirrored too (endless elites)
// color variants (cosmetics): the following sprite draws use palette variant v of their group (if it has
// variants) and tint its hair ramp with hair (0 = the default hair); gfx_skin_reset() = plain palettes
void gfx_skin(int variant, u32 hair);
void gfx_skin_reset(void);
int gfx_sprite_variants(int id);              // palette variants of the sprite's group (1 = none)
int gfx_sprite_has_hair(int id);
const char *gfx_sprite_name(int id);
const char *gfx_sprite_variant_label(int id, int v);
void gfx_sprite_scaled(int id, int x, int y, int scale, int flip, u32 solid);   // integer zoom; solid != 0 = silhouette
#define GFX_TEASE 0xFF000000u   // as 'solid': the sprite darkened + faded (locked cosmetics), not a flat color
void gfx_ground(int cam_x, int cam_y, int area);
void gfx_sprite_blend(int id, int x, int y, int alpha);   // see-through (scenery in front of you)
void gfx_sprite_blend_ex(int id, int x, int y, int alpha, int flip);   // ... mirrored too (Sinow Beat's cloak)
// Forest field map (assets/forest_map.dat): repeating tile, path distances, scenery props (tile coordinates)
void map_load(int area);                     // the stage's map (assets/forest_map.dat / cave_map.dat), held until another stage starts
int map_tile(void);                          // tile size in px, 0 = no map loaded
int map_has_walls(void);                     // the Cave: rock walls block walkers
int map_wall_dist(float x, float y);         // px from the nearest rock (coarse, 9999 = no walls)
float map_wall_field(float x, float y, float *gx, float *gy);   // smooth distance + gradient away from rock
int map_grid_n(void);
int map_cell(void);
int map_wall_cell(int cx, int cy);           // distance to rock of a grid cell (wrapped), px
void map_open_row(int cx0, int cy, int n, int thr, unsigned char *out);   // a row of map_wall_cell(...) >= thr flags
int map_path_dist(float x, float y);         // px from the nearest path centre line (coarse, 2 px steps)
int map_prop_count(void);
void map_prop(int i, int *kind, int *x, int *y);
void gfx_arena(int cam_x, int cam_y, int cx, int cy, int r);
int gfx_arena_radii(int *rx, int *ry);   // the baked arena's pit radii (assets/arena_map.dat); 0 = none (round ARENA_R pit)          // boss arena: round floor (world centre, radius), cliff wall on the far half
#define ARENA_WALL_H 130
// De Rol Le's raft (the Cave's boss): deck centre on screen at (sx, sy), pipe centre pcx; scroll = px travelled
// Vol Opt's room (Mine boss): layer ids as tools/volbake.js writes them
enum { VO_RED0, VO_RED1, VO_RED2, VO_BROKE0, VO_BROKE1, VO_BROKE2, VO_PILLAR, VO_PILLAR_RED, VO_BODY, VO_NLAYERS };
int gfx_vo_ready(void);
void gfx_vo_room(int sx, int sy, int dark);
void gfx_vo_layer(int id, int x, int y, int mode, int clip_y);
void gfx_vo_geom(int *rx, int *cp1000, int *wh);
int gfx_vo_layer_h(int id);
// Dark Falz's arena (Ruins boss, assets/falz_arena.dat, tools/falzbake.js); arena centre on screen at (sx, sy)
typedef struct {
    int mode;            // 0 day (phase 1), 1 night (phases 2-3), 2 floating platform (phase 4)
    float night;         // day -> night crossfade of everything but the floor (mode 0 only)
    float ring, rx, ry;  // mode 0: faces cover the floor within ring ground px of (rx, ry) (ground px from the centre)
    float t;             // seconds: the faces' animation + drift
    int par;             // mode 2: backdrop parallax (px)
    float gone;          // mode 2: 0 = the platform, 1 = only the sky (Ultimate phase 5: the glyph is the floor)
} FalzView;
int gfx_falz_ready(void);
void gfx_falz_geom(int *rx, int *ry, int *wh, int *w, int *h, int *ox, int *oy);
void gfx_falz_room(int sx, int sy, const FalzView *v);
int gfx_falz_glyph_load(void);              // Ultimate phase 5 floor glyph (frees the phase 1-3 floors on the GPU)
void gfx_falz_glyph(int sx, int sy, int k);  // arena centre on screen, brightness 0..256
void gfx_falz_glyph_free(void);
void gfx_falz_rainbow(float scroll, int k);  // phase 5 sky: scrolling rainbow (px), brightness 0..256
int gfx_raft_ready(void);
void gfx_raft(int sx, int sy, int pcx, float scroll, float t);
void gfx_raft_swim_foam(int x, int y, int len, float scroll);
#define RAFT_HW 154          // the deck's half width (px)
#define RAFT_TOP 113         // deck top edge above the centre
#define RAFT_WATERLINE 127   // the hull meets the water this far below the centre
void gfx_vignette(int strength);   // darker screen edges, strength 0..255 at the corners                                                 // cliff face height above the floor's top edge
int gfx_icon_id(const char *name);          // icons.dat entry, -1 when missing
int gfx_icon_size(int id, int *w, int *h);
void gfx_icon(int id, int cx, int cy, int alpha);   // centred, alpha 0..256
void gfx_clip(int x, int y, int w, int h);  // sprites only
void gfx_clip_reset(void);
void gfx_packs_run(int area, char model, int ult);   // ult: Ultimate packs / en_u_ sprites / _u rooms + maps
void gfx_packs_falz3(int on);   // Ultimate Falz phase 5: 1 = stage pack out, form 3 pack in; 0 = back (Ruins after the fight)
void gfx_set_ult(int ult);   // Ultimate look for the next map_load / rooms (gfx_packs_run sets it too)   // Ultimate Falz phase 5: stage pack out, form 3's pack in   // sprite packs (gfx.c): a run starts / back to the menus
void gfx_packs_menu(void);
void gfx_gpu_frame(int on);                // main.c: this frame's drawing goes through the GPU batch (src/rgpu.c) where routed
void gfx_gpu_hold(int on);                 // 1 / 0 (nests): keep drawing on the CPU (the run's world, GPU stage 1)
int gfx_atlas_warm(const char *const *pre, int npre);   // GPU stage 2: decode sprites (name prefixes, in order) into the atlas; count
void gfx_atlas_stats(int *pages, int *max_pages, int *entries);
void gfx_atlas_warm_run(int area, char model);
int gfx_raft_gpu(void), gfx_vo_gpu(void), gfx_falz_gpu(void);   // 1 = that boss room draws on the GPU
int gfx_ground_gpu(void);                   // 1 = the field map / the boss arena draw on the GPU (the world can leave the CPU)
int gfx_arena_gpu(void);
void gfx_world_gpu(int on);                 // game_draw: the world on the GPU starts (1) / ends (0, CPU effects layer added)  // a run starts: its sprites into the atlas (loading screen past 0.8 s)
void main_loading_frame(float frac);       // main.c: one loading-screen frame (progress 0..1), GPU drawing only
int gfx_gpu_on(void);
void gfx_ui(int mode);                     // 1 = draw into the centred 4:3 UI column (UI_W x UI_H), 2 = the centred WIDE_W x UI_H band, 0 = whole frame
void gfx_ui_origin(int *x, int *y);        // where the viewport's (0, 0) is on the frame (for rectangles the mouse is checked against)
void gfx_view_changed(void);               // PC: the frame has another size now
int gfx_ui_on(void);
void gfx_dim(u32 c, int alpha);            // translucent fill over the whole frame, either viewport
void gfx_panel(int x, int y, int w, int h);              // PSO window
void gfx_pill(int x, int y, int w, int h, int alpha);   // capsule window (timer)
void gfx_panel_ex(int x, int y, int w, int h, int alpha);
void gfx_window(int x, int y, int w, int h, const char *title);   // window with a title tab
void gfx_cursor(int x, int y, int w, int h, float t);  // selection bar (t = time, pulses)
void gfx_select_frame(int x, int y, int w, int h, float t);
void gfx_gauge(int x, int y, int w, int h, float frac, u32 c);
// smooth anti-aliased Tahoma (tools/fontaa.js -> font_aa.h); y = top of the capitals
enum { FA_MENU, FA_SMALL, FA_BODY };      // Bold 22 px (main menu), Bold 12 px (grid captions), Regular 14 px
void gfx_ftext(int font, int x, int y, const char *s, u32 c);
void gfx_ftext_ex(int font, int x, int y, const char *s, u32 c, int alpha, int shadow);   // alpha 0..256
void gfx_ftext_center(int font, int cx, int y, const char *s, u32 c);
int gfx_ftext_width(int font, const char *s);
int gfx_ftext_cap(int font);
int gfx_ftext_ink(int font, const char *s, int *l, int *r, int *t, int *b);
int gfx_text_ink_v(const char *s, int *t, int *b);                            // PSO font: inked rows at y 0   // inked pixel bounds at 0,0
int gfx_button(int x, int y, char b);                  // 'A' 'B' 'X' 'Y' 'S' glyph, returns width
int gfx_key(int x, int y, char b);                     // gfx_button on Xbox, the keyboard key's name on PC; returns width
int gfx_key_width(char b);                 // width gfx_key draws (L / R = the triggers)
const char *key_name(char b);                          // PC keyboard name of a pad button (NULL on Xbox)
void gfx_prompts(int cx, int y, const char *spec);    // "A:choose|B:back", centred; "Y:~reroll" = grey
void gfx_text_grad(int x, int y, const char *s, u32 top, u32 bot, int scale);
// additive light (photon effects); colors add onto the screen and saturate
void gfx_light_style(int alpha, int crisp);   // additive effects: opacity 0..256 + crisp stepped light (0.8.1)
u32 gfx_col_scale(u32 c, int k);                       // k 0..256
void gfx_warn_ring(int cx, int cy, int r, int thick, int squash, u32 c);   // gfx_glow_ring as one cached picture per size (small rings that come back all the time)
void gfx_add_hgrad(int x, int y, int w, int h, u32 cl, u32 cr);   // added light, colour cl at the left to cr at the right
void gfx_add_rect(int x, int y, int w, int h, u32 c);
void gfx_glow(int cx, int cy, int r, u32 c);           // soft blob, c at the centre
// Photon Blast floor glyph (PSO magic circle, assets/pbglyph.dat): ellipse rx x ry around cx,cy, rainbow turned by hue0 (0..1), alpha 0..256
void gfx_pbglyph(int cx, int cy, int rx, int ry, int frame, float hue0, int alpha);
int gfx_pbglyph_frames(void);
void gfx_glow_ex(int cx, int cy, int r, int squash, u32 c);   // squash/256 = height/width
void gfx_beam(float x0, float y0, float x1, float y1, float w, u32 c);   // soft line, half-width w
void gfx_spike(float x, float y, float h, float w, u32 c);   // vertical needle of light, foot at (x, y), h tall
void gfx_needle(float x0, float y0, float x1, float y1, float w, u32 c);   // tapered light needle, foot (x0, y0) to tip
void gfx_beam_across(float x0, float y0, float x1, float y1, float w, u32 c, float back);   // gfx_beam with ends cut across the beam, rounded back (back * w deep)
void gfx_needle_across(float x0, float y0, float x1, float y1, float w, u32 c);           // gfx_needle, foot cut across the beam (tiles with gfx_beam_across)
void gfx_dmgtext(int x, int y, const char *s, u32 c, int crit, int scale);   // outlined damage number / "KILL" (scale 2 = 6x10 glyphs), crit = red ring
void gfx_glow_ring(int cx, int cy, int r, int thick, int squash, u32 c);
void gfx_sphere(int cx, int cy, int r, u32 c);
void gfx_sphere_frame(void);
void gfx_sphere_flush(void);                // GPU: lay in the spheres drawn so far (after the depth-sorted pass)
void gfx_sphere3d_ex(int gx, int gy, float R, float h, u32 c, int alpha, int shell);
void gfx_sphere3d(int gx, int gy, float R, float h, u32 c, int alpha);   // unlit translucent ball, centre h px above the
                                                                         // ground point (gx, gy); the part under the ground is cut off   // see-through glass ball of light (additive): dim middle, bright rim, a highlight upper left
void gfx_space(float t);
void gfx_blocks(const u32 *px, int w, int h, int x, int y, int fresh);                               // menu backdrop: baked nebulae/galaxies/stars + twinkle
void gfx_swing(int cx, int cy, float a0, float a1, float r0, float r1, int squash, u32 c);
void gfx_cone(int cx, int cy, float ang, float half, float r0, float r1, int squash, u32 c, float flow);   // Gibarta cone of cold

// ------------------------------------------------------------------ audio.c
enum { SFX_HIT, SFX_KILL, SFX_GEM, SFX_MESETA, SFX_LEVELUP, SFX_MOVE, SFX_CONFIRM, SFX_BACK, SFX_HURT,
       SFX_BLAST, SFX_SHOT, SFX_SLASH, SFX_ZAP, SFX_FIRE, SFX_ICE, SFX_HEAL, SFX_RARE, SFX_PB, SFX_DEATH,
       SFX_WARNING, SFX_BOX, SFX_RAREDROP, NUM_SFX };   // SFX_RAREDROP = the Ephinea chime (red box drops)
void audio_init(void);
void audio_update(void);                    // main thread, once per frame
void audio_sfx(int id);
void audio_sfx_ex(int id, int vol, float pitch, int pan);   // vol 256 = normal, pan -200..200
void audio_music(const char *name);         // asset file name; NULL stops; same name keeps playing
void audio_music_volume(int vol);           // 0..256, fades
void audio_set_levels(int music, int sfx);  // player settings 0..10 each
int audio_music_level(void);
int audio_sfx_level(void);
int audio_follows_system_volume(void);   // 1 = playing through the APU (xemu's Volume slider applies)
void audio_dump_wav(const char *adx, const char *wav, int secs);   // PC test helper

// ------------------------------------------------------------------ data.c
enum { C_HUMAR, C_HUNEWEARL, C_HUCAST, C_HUCASEAL, C_RAMAR, C_RAMARL, C_RACAST, C_RACASEAL,
       C_FOMAR, C_FOMARL, C_FONEWM, C_FONEWEARL, NUM_CLASSES };

enum { I_SABER, I_SWORD, I_DAGGER, I_PARTISAN, I_SLICER, I_HANDGUN, I_RIFLE, I_MECHGUN, I_SHOT,
       I_FOIE, I_GIFOIE, I_RAFOIE, I_BARTA, I_RABARTA, I_ZONDE, I_GIZONDE, I_GRANTS, I_MEGID, I_RESTA,
       I_DTRAP, I_FTRAP, I_CTRAP,
       // equipment: one armor and one barrier per run, levelled like weapons; the only source of armor (DFP)
       I_SHOCKF, I_PSYARM, I_CROSSARM, I_BRAVEARM,          // armors
       I_BARRIER, I_FLAMEB, I_FREEZEB, I_REGENE,             // barriers
       // combo rares (VS unions): two evolved items + a red box fuse into one of these (never offered on level-up)
       I_LAVIS, I_BLADEDANCE, I_VJAYA, I_JUSTICE, I_BARANZ, I_AGNI, I_DAGON, I_INDRA, I_SOULBANISH, I_FROSTCHAOS,
       // ---- item overhaul 2026-12-10: appended (save bits are keyed by id); combos = evo_unit < 0, not an id range
       I_KATANA, I_TWINSWORD, I_BAZOOKA, I_GIBARTA,                          // weapons / technique
       I_INFANTRY, I_SAMURAI, I_SACRED, I_CRIMSON,                            // armors
       I_PLASMAB, I_HARDSH,                                                   // barriers
       I_SANGE, I_FIMPACT, I_MOTAV, I_SNOWQUEEN, I_METEORMINE,                // combos
       I_GUARDWAVE, I_DFFIELD, I_LUMINOUS, I_UNIONF, I_REGENESET, I_SAMURAISET, I_SACREDSET, I_CRIMSONSET,   // gear sets
       I_LAUNCHER,                                                            // 2026-12-10b: wide piercing beam (the old Launcher slot is now Bazooka)
       NUM_ITEMS };
#define item_is_combo(i) (g_items[i].evo_unit < 0)
#define item_is_set(i) (item_is_combo(i) && g_items[i].kind == K_ARMOR)   // armor + barrier fused (sits in the armor slot)

// U_ABILITY was Body (+1 armor): armor now only comes from armors and barriers. Units from NUM_BASE_UNITS on are
// fused units (two Heavenly units + a red box), never offered. Appended only (save bits keyed by id).
enum { U_POWER, U_MIND, U_ARMS, U_LEGS, U_HP, U_ABILITY, U_LUCK, U_MAG, U_BATTLE, U_TECHNIQUE, U_TP, NUM_BASE_UNITS,
       U_V101 = NUM_BASE_UNITS, U_SWORDSAINT, U_GUNNER, U_SMARTLINK, U_V502, U_ADEPT, U_DIVINE, U_MAGRES, NUM_UNITS };
#define MAX_UNITS 4
#define unit_is_fused(u) ((u) >= NUM_BASE_UNITS)

enum { K_WEAPON, K_GUN, K_TECH, K_TRAP, K_ARMOR, K_BARRIER, NUM_KINDS };   // K_WEAPON = melee
// per-kind stats (Player.dmg_k / cd_k / area_k): units, gear, passives and materials can target one kind
#define is_gear_kind(k) ((k) == K_ARMOR || (k) == K_BARRIER)

enum { PB_FARLLA, PB_ESTLLA, PB_GOLLA, PB_PILLA, PB_LEILLA, PB_MYLLA, NUM_PB };

// class signatures (rework 2026-12-10c, CLASS_SECID_DRAFT.md): one per class, in class order
enum { PASS_COMBO, PASS_SPELLBLADE, PASS_HEAVY, PASS_ASSASSIN, PASS_GUN_COUNT, PASS_MEDIC,
       PASS_SNIPER, PASS_GAMBLER, PASS_OVERLOAD, PASS_SHIFTA, PASS_FLOW, PASS_GLASS };

typedef struct {
    const char *name, *race;
    char model;                 // PSO model letter (plA..plL)
    int hp, atp, mst, speed;
    int start_item, android, passive;     // (the Photon Blast comes from the equipped MAG)
    const char *passive_text;
    u32 color;
    const char *sig, *passive_text2;      // signature name (class select heading) + the description's second line
} ClassDef;

typedef struct {
    const char *name, *desc, *evo_name;
    int kind;
    float dmg, cooldown, area, speed, duration;
    int count, pierce;
    int evo_unit;               // unit needed for the rare evolution (-1 none)
    u32 color;
    const char *evo_desc;       // what the rare evolution adds (on top of x1.5 damage, +20% area, -15% cooldown)
    float dfp;                  // armors / barriers: armor at Lv0 (each level adds ARMOR_DFP_LV / BARRIER_DFP_LV)
} ItemDef;
#define ARMOR_DFP_LV CFG_ARMOR_DFP_LV
#define BARRIER_DFP_LV CFG_BARRIER_DFP_LV
typedef struct { int a, b, result; const char *keeps; } ComboDef;   // keeps: both parts' perks, toned down (NULL: gear sets keep both parts whole); a + b, both at their highest evolution, + a red box -> result (frees a slot; armor + barrier = set)
#define NUM_COMBOS 23
extern const ComboDef g_combos[NUM_COMBOS];

// base units: req = item kinds (bit K_*), one held evolved -> Heavenly (Lv5 + red box); heav = the Heavenly extra.
// fused units: lead part (+10%) and other part (full), both at Heavenly strength, both Heavenly perks (0.9.32).
typedef struct { const char *name, *desc; int max; const char *tier[5]; int req; const char *heav; int lead, other; } UnitDef;
#define REQ_ANY 0x3F
void scale_text(const char *s, float k, char *out, int n);   // every +N / -N times k (unit levels; gear "per level" texts)
void unit_heav_stats(int u, char *out, int n);   // Heavenly (Lv6) totals; fused: lead x1.10 + other part
const char *unit_name_lv(int u, int lv, int heav);   // "Knight/Power" by level, "Heavenly/Power"; fused: its own name
// second evolution: evolved item + its Heavenly unit + a red box
typedef struct { int item, unit; const char *name, *desc; } Evo2Def;
#define NUM_EVO2 6
int evo2_of(int item);
const char *item_slot_name(int item, int evo);   // what a held item is called (second evolve / evolve / base)                     // g_evo2 index or -1
// class locks: -1 = anyone, else ROLE_*; other roles unlock it with that character's material at Lv10
int item_role_lock(int item);
int role_unlocked(int cls, int role);     // the role's items can show up in this character's runs (own role, or reached + switched on)
int role_reached(int cls, int role);      // material at Lv10 (the toggle can be switched on)
int role_on(int cls, int role);           // the toggle (SaveData.role_on)
int mat_role(int mat, int cls);           // the other role a material opens for the character, -1 none
int mat_role_text(int mat, int cls, char *buf, int n);   // materials page line (0 = nothing to show)
typedef struct { const char *name, *desc; u32 color; float charge; } PBDef;   // charge: this PB's gauge fill speed (1 = full in CFG_PB_FILL_SECS)
typedef struct { const char *name, *perk; int lean[4]; u32 color; } SecIdDef;   // lean -1 = none
enum { SID_VIRIDIA, SID_GREENILL, SID_SKYLY, SID_BLUEFULL, SID_PURPLENUM, SID_PINKAL, SID_REDRIA, SID_ORAN, SID_YELLOWBOZE, SID_WHITILL };
int secid_effective(int cls, int secid);   // androids on a Force ID (Bluefull / Pinkal / Whitill) play as Yellowboze

enum { B_CHASE, B_WOLF, B_FLYER, B_SPAWNER, B_RAPPY, B_RAPPY_RARE, B_HILDE, B_DRAGON,
       B_SHARK, B_LILY, B_GRASS, B_NANO, B_SLIME, B_PANARMS, B_DEROLLE,   // Cave (2026-12-11)
       B_SWITCH, B_GARANZ, B_SINOW, B_GILLCHIC, B_VOPART, B_VOLOPT,      // Mine (0.8.0)
       B_DELSABER, B_BELRA, B_SORCERER, B_BRINGER, B_FALZ };   // B_FALZ: Dark Falz, moved by the fight script (game.c fz_update)                     // Ruins (0.9.0)

typedef struct {
    const char *name, *ult_name, *sprite;
    float hp, dmg, speed, radius, exp;
    int behavior;
    u32 color;
    int boss;
} EnemyDef;

enum { E_BOOMA, E_GOBOOMA, E_GIGOBOOMA, E_RAPPY, E_AL_RAPPY, E_MONEST, E_MOTHMANT, E_SAVAGE_WOLF,
       E_BARBAROUS_WOLF, E_HILDEBEAR, E_HILDEBLUE, E_DRAGON,
       E_EVIL_SHARK, E_PAL_SHARK, E_GUIL_SHARK, E_POISON_LILY, E_NAR_LILY, E_GRASS_ASSASSIN, E_NANO_DRAGON,
       E_POFUILLY, E_POUILLY, E_PAN_ARMS, E_MIGIUM, E_HIDOOM, E_DEROLLE,
       E_DUBCHIC, E_GILLCHIC, E_CANANE, E_CANADINE, E_SINOW_BEAT, E_GARANZ, E_VOLOPT,   // Mine (0.8.0)
       E_SINOW_GOLD, E_DUBSWITCH,   // harmless (0 damage): past ClassRec.deaths_by's 32 slots on purpose
       E_VO_SCREEN, E_VO_PILLAR,    // Vol Opt's parts (0 damage; his attacks count as Vol Opt)
       E_DIMENIAN, E_SO_DIMENIAN, E_CLAW, E_DELSABER, E_CHAOS_SORCERER, E_DARK_BELRA, E_CHAOS_BRINGER, E_DARK_GUNNER,   // Ruins (0.9.0)
       E_DARVANT, E_DARK_FALZ, E_LA_DIMENIAN, E_BULCLAW,
       E_FALZ2,                     // Dark Falz form 2 (phase 4)
       E_FALZ3,                     // Dark Falz form 3 (Ultimate phase 5, 2026-12-20)
       NUM_ENEMIES };
#define NUM_KILLERS 64   // E_* below this can land a killing blow (ClassRec.deaths_by = 0..31, SaveData.deaths_by2 = 32..63)

typedef struct { int t0, t1; int types[4]; float rate; int cap; } WaveDef;
enum { EV_RING, EV_PACK, EV_SINGLE, EV_BOSS, EV_LINE,   // EV_LINE: a swarm sweeping straight across the screen
       EV_WALL, EV_GARDEN, EV_CROSS };                  // endless: a closing wall with one gap / foes appearing around you / two crossing swarms
typedef struct { int t; int type; int count; int pattern; } EventDef;

typedef struct {
    const char *name;
    const WaveDef *waves; int nwaves;
    const EventDef *events; int nevents;
    // Ultimate (ULTIMATE_DRAFT.md): rows / events from 15:00 to the later boss portal (18:00, Ruins 20:00); on Ultimate
    // the run uses waves ending by 900 + ult_waves, events before 900 + ult_events (which hold the EV_BOSS)
    const WaveDef *ult_waves; int nult_waves;
    const EventDef *ult_events; int nult_events;
    int boss;
    const char *music, *boss_music;   // assets/*.adx
} AreaDef;
enum { AREA_FOREST, AREA_CAVE, AREA_MINE, AREA_RUINS };

#define NUM_DIFF 4
#define NUM_SECID 10
#define NUM_AREAS 4     // playable stages (g_areas)
#define NUM_LEVELS 4    // shown on the level select: Forest, Cave, Mine, Ruins
#define NUM_MATS 7

extern const ClassDef g_classes[NUM_CLASSES];
extern const ItemDef g_items[NUM_ITEMS];
extern const UnitDef g_units[NUM_UNITS];
extern const Evo2Def g_evo2[NUM_EVO2];
extern const PBDef g_pbs[NUM_PB];
extern const char *g_pb_detail[NUM_PB];   // the Photon Blast menu's full description ('\n' = new line)
extern const SecIdDef g_secids[NUM_SECID];
extern const u16 g_secid_units[NUM_SECID];   // bit per unit: offered more often on that ID (0.9.32)
extern const EnemyDef g_enemies[NUM_ENEMIES];
extern const AreaDef g_areas[NUM_AREAS];
extern const char *g_diff_names[NUM_DIFF];
extern const float g_diff_hp[NUM_DIFF], g_diff_dmg[NUM_DIFF], g_diff_reward[NUM_DIFF];
extern const float g_diff_boss_hp[NUM_DIFF], g_diff_boss_dmg[NUM_DIFF];
typedef struct { const char *name, *desc; int cost, max; } MatDef;
extern const MatDef g_mats[NUM_MATS];
// save order of the materials (g_save.mats[cls][MAT_*]); the menus list them in g_mat_order
enum { MAT_POWER, MAT_MIND, MAT_HP, MAT_DEF, MAT_EVADE, MAT_LUCK, MAT_TP };
extern const uint8_t g_mat_order[NUM_MATS];   // HP, TP, Power, Mind, Defense, Evade, Luck
int exp_to_next(int level);
// class role (PSO's three classes): Hunters hit harder with melee weapons, Rangers with guns, Forces with techniques
enum { ROLE_HUNTER, ROLE_RANGER, ROLE_FORCE };
#define class_role(c) ((c) / 4)
float role_bonus(int cls, int kind);      // damage multiplier for an item kind in this class's hands (Forces: techniques)
int role_kind(int cls);                   // the item kind the class's role bonus is for (melee area / gun fire rate / tech damage)
const char *role_text(int cls);
const char *mat_desc(int mat, int android);   // the material's effect text (Mind: trap damage for androids)
const char *dec_text(float v, int places, int trim);   // "12.50" (trim: "12.5"). Use this, never %f / %g: the Xbox's printf prints nothing for them
void mat_total_text(int mat, int android, int lv, char *buf, int n);   // "+12% damage" after lv uses
u32 mat_cost(int mat, int have);          // meseta for the next use of a material (have = uses so far)
// PSO name colors by power: white -> green -> yellow (max level) -> red (rare / evolved)
#define COL_TIER_WHITE RGB(235, 235, 240)
#define COL_TIER_GREEN RGB(110, 235, 120)
#define COL_TIER_YELLOW RGB(255, 225, 80)
#define COL_TIER_RED RGB(255, 90, 80)
u32 rarity_color(int lv, int max, int evo);
int rarity_tier(int lv, int max, int evo);
u32 tier_color(int tier);

// ------------------------------------------------------------------ MAGs (data.c)
// Six MAGs shared by every character, one per Photon Blast; one is equipped. A MAG earns EXP from the
// EXP you pick up in a run (kept between runs), levels to 200 and grows DEF / POW / DEX / MIND by its
// ratio (stat points add up to its level, like PSO; derived from the level, never stored). It evolves at
// CFG_MAG_EVO_LV. Photon Blasts: its own at the first CFG_MAG_PB_LV milestone (Lv10), then one more per
// milestone in its own order (g_mag_pb_order); the player picks which one is equipped (g_save.mag_pb_sel).
#define NUM_MAGS 6
#define MAG_MAX_LV 200
#define MAG_STAGES 4
#define MAG_EXP_GAIN CFG_MAG_EXP_GAIN   // a clear ~26k x2.9 = ~75k, Lv200 in ~40 clears (user 2026-12-05)
#define MAG_EXP_STEP CFG_MAG_EXP_STEP   // EXP from level L to L+1 = 150 * L (Lv200 = 2,985,000; see MAG_EXP_GAIN)
#define MAG_PT CFG_MAG_PT              // each stat point = +0.12% ("light", user 2026-12-05)
enum { MS_DEF, MS_POW, MS_DEX, MS_MIND, NUM_MAG_STATS };
typedef struct {
    const char *name, *key;       // sprites mag_<key>_<dir> / magbig_<key>_<dir>; the plain Mag uses key "base<mag>"
} MagForm;
// where a MAG look floats (src/mag_place.h, generated by tools/sprites.js from PSO's placement data): one piece,
// or two for a pair (one over each shoulder); per piece px to your right (negative = left), behind you, above the ground
typedef struct { const char *key; int n; struct { signed char side, back; u8 height; } p[2]; } MagPlace;
typedef struct { int pb; u8 ratio[NUM_MAG_STATS]; int forms[MAG_STAGES]; } MagDef;
extern const int g_mag_evo_lv[MAG_STAGES];
extern const MagForm g_mag_forms[];
extern const MagDef g_mags[NUM_MAGS];
extern const char *g_mag_stat_names[NUM_MAG_STATS];
int mag_level(u32 exp);
u32 mag_exp_at(int level);        // total EXP that reaches this level
int mag_stage(int level);         // 0 plain Mag .. 3 final form
int mag_form(int mag, int level); // g_mag_forms index
extern const int g_mag_pb_lv[NUM_PB];             // level each Photon Blast slot unlocks (CFG_MAG_PB_LV)
extern const u8 g_mag_pb_order[NUM_MAGS][NUM_PB];  // the order each MAG learns the Photon Blasts in (its own first)
int mag_pb_count(int level);      // Photon Blasts learned at this level (0 below Lv10)
int mag_pb_known(int mag, int level, int pb);   // 1 if this MAG at this level knows PB pb
int mag_pb_unlock_lv(int mag, int pb);          // level this MAG learns PB pb
int mag_pb(int mag, int level);   // the equipped PB_* (the chosen one, else its own), or -1 below Lv10
// run options the equipped MAG's level unlocks (CFG_MAG_UNLOCKS): level-up rerolls, red box rerolls, banishes, Skip
enum { UNL_REROLL, UNL_RAREROLL, UNL_BANISH, UNL_SKIP, NUM_UNL };
#define UNL_MAX 4
extern const char *const g_unl_names[NUM_UNL];   // "Reroll", "Rare reroll", "Banish", "Skip"
int mag_unlock_lv(int mag, int unl, int k);      // level of the k-th use (0-based; Skip has one), 0 = there is none
int mag_unlock(int mag, int level, int unl);     // uses a run gets at that level (Skip: 0 / 1)
int mag_unlock_next(int mag, int level, int *unl);   // level of the next unlock and which one, 0 = has them all
u32 mag_name_color(int level);    // white / green / yellow / red by CFG_MAG_TIER_LV
void mag_fav_stats(int mag, int out[2]);   // the MAG's two biggest stat ratios (MS_*), biggest first
int pb_icon(int pb, int large);   // PSO's Photon Blast hex (icons.dat p_<name>_l / _s), -1 if missing
void mag_stats(int mag, int level, int out[NUM_MAG_STATS]);
const char *mag_sprite_key(int mag, int level, char *buf, int n);   // the evolution form (ignores cosmetics)

// ------------------------------------------------------------------ cosmetics (data.c / menus.c)
// Character colors: PSO's body colors (androids) or costumes + hair colors (humans, newmans) unlock one
// per kind on its own clock (cos_period) played with that character. MAG colors (PSO's 18) unlock one per MAG_COLOR_SECS per
// MAG while it is equipped. MAG looks come from MAG cells found in grey crates (one per run at most).
#define MAG_COLOR_SECS CFG_MAG_COLOR_SECS
#define NUM_HAIR 11
#define NUM_MAG_COLORS 18
typedef struct { const char *name; u32 rgb; } HairDef;
extern const HairDef g_hair[NUM_HAIR];             // 0 = the class's own color (rgb 0)
typedef struct { const char *name, *key; } MagLook;
enum { NUM_MAG_LOOKS = 33 };
extern const MagLook g_mag_looks[NUM_MAG_LOOKS];
typedef struct { const char *name; int look, look2; } MagCell;   // look2 -1 = none (502 / 213 give two looks)
enum { NUM_MAG_CELLS = 30 };
extern const MagCell g_mag_cells[NUM_MAG_CELLS];
extern const char *g_mag_color_names[NUM_MAG_COLORS];
extern const u8 g_mag_default_color[NUM_MAGS];     // PSO color per MAG (green, yellow, orange, red, cyan, purple)
int look_unlocked(int look);                       // from g_save.cells
int cells_left(void);                              // MAG cells not found yet
int mag_color(int mag);                            // the PSO color in use
// the MAG's current look: sprite key (mag_<key>_<dir>), placement and name
const char *mag_cur_key(int mag, int level, char *buf, int n);
const char *mag_cur_name(int mag, int level);
const MagPlace *mag_cur_place(int mag, int level);
// character appearances: each kind has its own unlock clock (cos_period, config.h CFG_COS_*_SECS)
// type 0 = body variant idx, 1 = hair idx. nvar = palette variants of the class (from the sprites).
enum { COS_BODY, COS_HAIR, COS_STYLE, COS_FACE, COS_TONE, NUM_COS };   // costume / body color, hair color, hairstyle / head, face, skin
#define NUM_HAIRSTYLES 10
#define NUM_HEADS 5
#define NUM_FACES 5
#define NUM_TONES 4
typedef struct { int v[NUM_COS]; } Appear;
int cos_queue_len(int cls);
u32 cos_period(int type);                         // play time per option of this kind
int cos_next_of(int cls, int type);                // next locked option of a kind, -1 = none
u32 cos_unlock_secs(int cls, int type, int idx);
int cos_count(int cls, int type);                  // options of a kind, the default included
int cos_default(int type);
int cos_unlocked(int cls, int type, int idx);
int cos_unlocked_at(int cls, int type, int idx, u32 secs);
int cos_unlocked_count(int cls);                   // non-default options unlocked (= cos_owned)
int cos_owned(int cls);
u32 cos_next_secs(int cls);                        // play time to the next new option, 0 = all unlocked
u32 cos_unlock_wait(int cls, int type, int idx);   // play time left until this option unlocks by itself (0 = unlocked)
int cos_kind_unlocked(int cls, int type);          // options of a kind unlocked, the default included
u32 cos_buy_cost(int cls, int type);               // meseta to buy one more option of this kind
int cos_buy(int cls, int type, int idx);           // buys it (1 = done; 0 = unlocked already / not enough meseta)
const char *cos_kind(int cls, int type);           // "Costume" / "Body color", "Hairstyle" / "Head", ...
const char *cos_name(int cls, int type, int idx, char *buf, int n);
int cls_nvar(int cls);                             // body palette variants (1 = none)
int cls_has_hair(int cls);
void appear_saved(int cls, Appear *a);
void appear_store(int cls, const Appear *a);
void player_layer_ids(int cls, const Appear *a, int body_id, int out[2]);
void player_draw_ids(int cls, const Appear *a, int body_id, const int lay[2], int x, int y, int scale, int flip, int mode, u32 solid);
void player_draw(int cls, const Appear *a, int body_id, int x, int y, int scale, int flip, int mode, u32 solid);   // a NULL = saved                      // gfx_skin(...) for this character's chosen colors
void mag_skin_apply(int mag);                      // gfx_skin(...) for this MAG's color
int mag_colors_unlocked(int mag);                  // PSO colors available (1 = only its own; play time + bought)
int mag_color_unlocked(int mag, int k);            // the k-th color (mag_color_at order) is unlocked
u32 mag_colors_mask(int mag);                      // bit k = mag_color_unlocked(mag, k)
u32 mag_color_wait(int mag, int k);                // seconds equipped until the k-th color unlocks by itself (0 = unlocked)
int mag_color_next(int mag);                       // the color the clock unlocks next, -1 = none left
u32 mag_color_cost(int mag);                       // meseta to buy one more color for this MAG
int mag_color_buy(int mag, int k);                 // buys it (1 = done; 0 = unlocked already / not enough meseta)
// Meseta unlocks (user 2026-12-10): cost = X*x + Y2*y^2 + XY*x*y, x = options of the kind, y = unlocked now (config.h)
u32 unlock_cost(int x, int y);
void legacy_unlocks_freeze(void);                  // once per save, after loading (main.c)
int mag_color_at(int mag, int k);                  // k-th unlocked color (0 = its own)
int mag_look_varies(const char *key);              // the look takes PSO colors

// ------------------------------------------------------------------ save
#define SAVE_MAGIC 0x52534746u  // "RSGF" (v15) = RSGE + records per MAG (RSGE .. RSG1 are loaded and migrated in main.c)
#define SAVE_VE_SIZE 57920
#define SAVE_VD_SIZE 24468
#define SAVE_VC_SIZE 23700
#define SAVE_VB_SIZE 23316
#define SAVE_VA_SIZE 3968
// One finished run, as the results screen and Records > Run History show it (2026-12-13). u32 / u16 / u8 only, so
// the struct is the same size on PC and Xbox (a u64 aligns differently there).
#define RS_SLOTS 8                        // weapons + barrier / armor
#define RS_GRAPH 32                       // damage-over-time graph points
enum { RUN_DIED, RUN_CLEARED, RUN_QUIT };
typedef struct {
    u8 cls, area, diff, result;           // result: RUN_*
    u8 level, mag, pb, nslots;            // pb = PB_* + 1 (0 none)
    u8 death_enemy, death_kind, best_hit_item, died;   // death_enemy = E_* + 1 (0 = none); died = the run ended in death (also after a boss clear)
    u16 time, boss_time;                  // run length, boss defeated at (0 = no boss)
    u32 run_no, kills, meseta, dmg_total, dmg_taken, healed, best_hit, distance;   // distance in metres (32 px)
    u8 slot_item[RS_SLOTS], slot_lv[RS_SLOTS], slot_evo[RS_SLOTS];
    u16 slot_got[RS_SLOTS];               // second the item (or the first part of a combo) was picked up
    u32 slot_dmg[RS_SLOTS], slot_kills[RS_SLOTS];
    u32 pb_dmg; u16 pb_kills, pb_casts;
    u16 redboxes, bosses; u32 crits;
    u8 graph[RS_GRAPH];                   // damage per time step, 0..255 of graph_peak
    u32 graph_peak;                       // the busiest step's damage per second
} RunSummary;
#define NUM_HISTORY 40                    // runs kept (user 2026-12-13: 40, 204 bytes each = ~8 KB, Xbox RAM)
// 0.9.31 (user 2026-12-18, after BALLxPIT's end screen): the damage breakdown tree + item pick-up times of a run.
// Rows in display order. A root with a lineage is a TOTAL row (RN_TOTAL: the whole tree), its children are the
// stages: every item at every evolution stage it reached, with what that stage dealt itself. The ingredient of an
// evolution is the stage before it; the ingredients of a combo / set are its two parts (each at its top stage).
#define RS_NODES 40
#define RS_PICKS 48
#define RN_TOTAL 1                        // flags: the root of a lineage (dmg / kills = the whole tree)
#define RN_PB 2                           //        the Photon Blast row (item = PB_* or 255)
#define RN_LAST 4                         //        the last child of its parent (tree lines)
typedef struct {
    u8 item, evo, depth, flags;
    u16 got, held;                        // second this stage began / seconds it was held (DPS)
    u32 dmg;
    u16 kills, pad;
} RunNode;
typedef struct { u8 item, evo; u16 t; } RunPick;   // a new item (evo 0), an evolution (1, 2) or a combo / set made
// 0.9.7: units too (item = the unit): evo RP_UNIT = a new unit, RP_UNIT_HEAVEN = made Heavenly, RP_UNIT_FUSED = a fused unit made
enum { RP_UNIT = 3, RP_UNIT_HEAVEN, RP_UNIT_FUSED };
typedef struct {
    u8 nnode, npick, ok, pad;             // ok = 1: recorded (runs before 0.9.31 have none)
    RunNode node[RS_NODES];
    RunPick pick[RS_PICKS];
} RunDetail;
// lifetime stats of one character (Records menu); every counter starts at the first 0.7.8 run
typedef struct {
    u32 clears, deaths, quits, kills, dmg_k, meseta;   // dmg_k = damage / 1000
    u32 bosses, redboxes, pbs, levels, best_level, taken, healed, distance, best_dps, best_hit;
    u8 best_hit_item, pad[3];
    u16 fastest[NUM_LEVELS][NUM_DIFF];    // fastest boss kill per stage / difficulty, seconds (0 = none)
    u16 deaths_by[32];                    // E_* that landed the killing blow
    u16 item_picks[64], item_evos[64];    // runs the item was held (combos: made) / times evolved
    u32 item_best[64], item_kills[64];    // best damage in one run / lifetime kills
} ClassRec;
// lifetime stats of one MAG (MAG menu > Details, 0.9.8.4); older saves start them from the run history. u32 only
#define MAG_LOOK_SLOTS 48
typedef struct {
    u32 runs, clears, kills, pbs;         // pbs = Photon Blasts cast
    u32 cls_time[12];                     // seconds with each character
    u32 look_time[MAG_LOOK_SLOTS];        // seconds with each appearance: 0 = its evolution form, 1.. = g_mag_looks index + 1
} MagRec;
#define SAVE_V9_SIZE 656
#define SAVE_V8_SIZE 616
#define SAVE_V7_SIZE 352
#define SAVE_V6_SIZE 316
#define SAVE_V5_SIZE 308
#define SAVE_V4_SIZE 268
#define SAVE_V3_SIZE 156
#define SAVE_V2_SIZE 128
typedef struct {
    u32 magic, size;
    u32 meseta;
    u8 mats[NUM_CLASSES][NUM_MATS];       // materials are per character
    u8 cleared[1][NUM_CLASSES];           // Forest: bit d = difficulty d cleared (later stages: cleared_more; use save_cleared)
    u8 vol_ver;                           // was padding (0 in old saves): 1 = volume uses the "10 = PSO loudness" scale
    u8 opts;                              // was padding (0 in old saves): OPT_* bits
    u32 runs, total_kills, best_time;
    u8 last_class, last_secid, last_diff;
    u8 volume;                            // low nibble music level+1, high nibble SFX level+1 (0 = default: 10 on Xbox, 3 on PC)
    // ---- RSG3 (the first 128 bytes are the RSG2 save)
    u32 mag_exp[NUM_MAGS];                // total EXP of each MAG
    u8 mag_eq, mag_pad[3];                // equipped MAG
    // ---- RSG4 (the first 156 bytes are the RSG3 save): cosmetics
    u32 cls_time[NUM_CLASSES];            // seconds played with each character (color unlocks)
    u32 mag_time[NUM_MAGS];               // seconds each MAG was equipped in a run (MAG color unlocks)
    u32 cells;                            // MAG cells found (bit c = g_mag_cells[c])
    u8 cls_skin[NUM_CLASSES];             // body color / costume (palette variant, 0 = PSO default)
    u8 cls_hair[NUM_CLASSES];             // g_hair index (0 = the class's own hair color)
    u8 mag_col[NUM_MAGS];                 // PSO mag color + 1 (0 = the MAG's own color)
    u8 mag_look[NUM_MAGS];                // g_mag_looks index + 1 (0 = its evolution form)
    // ---- RSG5 (the first 268 bytes are the RSG4 save): recipe book, shared by every character.
    // Keyed by item / unit id (new items go at the end of their enum, so old bits keep their meaning)
    u8 seen_items[16];                    // bit i = item i picked up in some run
    u8 seen_units[4];                     // bit u = unit u picked up in some run
    u8 made[16];                          // bit = recipe made: evolution -> its base item id, combo -> the combo item id
    u8 book_new;                          // 1 = a run revealed a recipe the book hasn't shown yet (main menu NEW mark)
    u8 shake_set, fps_set, screen_set;                 // shake_set (was padding, 0.8.2): Screen shake = (shake_set - 1) x 10%; 0 = never set
                                          // = 50% (0% if the old Screen shake toggle was off); fps_set (was padding, 0.8.3): PC FPS limit index (0 = 60)
    // ---- RSG6 (the first 308 bytes are the RSG5 save)
    u8 mag_pb_sel[NUM_MAGS];              // chosen Photon Blast per MAG: PB_* + 1 (0 = the MAG's own, its first)
    u8 legacy_frozen;                     // was padding: 1 = the old 3-minute unlock clock's unlocks were made owned (2026-12-10e)
    u8 fx_fade;                           // was padding (0 in old saves): Effects opacity = 100% - 10% x fx_fade (0.8.1)
    // ---- RSG7 (the first 316 bytes are the RSG6 save): appearances (2026-12-10d), 0 = PSO default everywhere
    u8 cls_style[NUM_CLASSES];            // hairstyle (humans / newmans, 0-9) or head (androids, 0-4)
    u8 cls_face[NUM_CLASSES];             // face 0-4 (humans / newmans)
    u8 cls_tone[NUM_CLASSES];             // skin tone + 1 (0 = the PSO default, tone 1 = letter b)
    // ---- RSG8 (the first 352 bytes are the RSG7 save): appearances bought with meseta (2026-12-10e)
    u32 cos_buy[NUM_CLASSES][NUM_COS];    // bit i = option i of that kind bought
    u32 mag_col_buy[NUM_MAGS];            // bit k = the k-th MAG color (mag_color_at order) bought
    // ---- RSG9 (the first 616 bytes are the RSG8 save): stages after the Forest (2026-12-11)
    u8 cleared_more[NUM_LEVELS - 1][NUM_CLASSES];   // Cave, Mine, Ruins: bit d = difficulty d cleared
    u8 last_area;                         // stage picked last (level select cursor)
    u8 cave_seen;                         // 1 = the Cave's unlock was announced
    u8 rsg9_pad[2];
    // ---- RSGA / v10 (the first 656 bytes are the RSG9 save): records per character (2026-12-12, class select Details)
    u32 rec_runs[NUM_CLASSES];            // runs played (finished, died or quit)
    u32 rec_kills[NUM_CLASSES];           // most kills in one run
    u32 rec_time[NUM_CLASSES];            // longest run, seconds
    u32 rec_meseta[NUM_CLASSES];          // most meseta picked up in one run
    u32 rec_dmg[NUM_CLASSES];             // most damage dealt in one run (items + Photon Blasts)
    u32 item_dmg[NUM_CLASSES][64];        // lifetime damage per item (raw, not moved into combos), saturating
    // ---- RSGB / v11 (the first 3968 bytes are the RSGA save): Records menu (2026-12-13)
    ClassRec crec[NUM_CLASSES];
    RunSummary history[NUM_HISTORY];      // newest first
    u32 nhistory;
    // ---- RSGC / v12 (the first 23316 bytes are the RSGB save): Records Overview grid (user 2026-12-13)
    u16 rec_longest[NUM_CLASSES][NUM_LEVELS][NUM_DIFF];   // longest run per character / stage / difficulty, seconds (0 = none)
    // ---- RSGD / v13 (the first 23700 bytes are the RSGC save): the Ruins (0.9.0) brought enemies past E_* 31
    u16 deaths_by2[NUM_CLASSES][32];      // E_* 32..63 that landed the killing blow (ClassRec.deaths_by holds 0..31)
    // ---- RSGE / v14 (the first 24468 bytes are the RSGD save): 0.9.31 (2026-12-18)
    u8 role_on[NUM_CLASSES];              // bit ROLE_* = another role's class items join this character's runs (needs the material at Lv10; off by default)
    RunDetail hist_det[NUM_HISTORY];      // history[i]'s damage breakdown + pick-ups
    // ---- RSGF / v15 (the first 57920 bytes are the RSGE save): 0.9.8.4 (2026-12-23)
    MagRec mag_rec[NUM_MAGS];
} SaveData;
void mag_rec_add(const RunSummary *u, int look);   // counts a finished run for its MAG; look = appearance slot worn, -1 = not known
int mag_look_slot(int mag);                        // the appearance it wears now (MagRec.look_time slot)
_Static_assert(NUM_ENEMIES <= NUM_KILLERS, "deaths_by + deaths_by2: 64 enemy slots");
_Static_assert(NUM_ITEMS <= 64, "item_dmg: 64 items per character");
u8 *save_cleared(int area, int cls);      // clear bits of a stage for a class
extern SaveData g_save;
#define OPT_AUTOPB 1                      // Photon Blast casts itself when ready
#define OPT_NONUMS 2                      // hide damage numbers
#define OPT_NOSHAKE 4                     // no screen shake
#define OPT_FULLSCREEN 8                  // PC: borderless fullscreen (main.c applies it every frame)
#define OPT_PROMPT_KEYS 16                // PC: button prompts always keyboard keys  (neither bit = Auto: follow the last device used)
#define OPT_PROMPT_PAD 32                 // PC: button prompts always Xbox pad buttons
#define OPT_NOVIGNETTE 64                 // no darkened screen edges in the Cave
#define OPT_NOGPU 128                     // PC: Options > System > GPU off = the CPU renderer (read at start-up, main.c)
#define opt_on(bit) ((g_save.opts & (bit)) != 0)
#define SHAKE_PCT() (g_save.shake_set ? 10 * ((g_save.shake_set > 11 ? 11 : g_save.shake_set) - 1) : opt_on(OPT_NOSHAKE) ? 0 : 50)   // 0..100
#define FX_OPACITY_PCT() (100 - 10 * (g_save.fx_fade > 10 ? 10 : g_save.fx_fade))   // your attacks + Photon Blasts, 0..100
void save_store(void);
void save_apply_volume(void);             // g_save.volume -> audio
void save_keep_volume(void);              // audio -> g_save.volume

// ------------------------------------------------------------------ game.c
typedef struct { int cls, secid, area, diff; } RunConfig;
void game_start(const RunConfig *cfg);
typedef struct { float maxhp, dmg[3], area[3], cd[3]; } ClassStats;   // [0] melee, [1] guns, [2] techniques (androids: traps); 1 = plain
void class_stats(int cls, ClassStats *out);   // a class at the start of a run: with its materials and the equipped MAG, before the Section ID
// returns 0 while running, 1 when the run is over (results ready)
int game_update(const Input *in, float dt);
int game_world_live(void);   // 1 = a run is playing (not level-up / red box / pause / dead / clear): the detail governor counts it
void game_draw(void);
typedef struct {
    int cleared, level, kills; u32 meseta; float time; int cls, diff, quit;
    int nslots, slot_item[8], slot_lv[8], slot_evo[8]; u32 slot_dmg[8], pb_dmg;
    int cell;                             // MAG cell found this run (g_mag_cells index), -1 none
    int new_recipes;                      // recipes the run revealed in the book
    u32 item_raw[NUM_ITEMS], dmg_total;    // damage each item dealt itself (not moved into combos) + run total (character records)
    int mag; u32 mag_exp;                 // equipped MAG and the EXP it earned this run (menus.c adds it to the save)   // weapons, then barrier / armor   // loadout + damage dealt (VS-style report)
    RunSummary sum;                       // results screen + Run History (run_no is filled in by menus.c)
    u32 item_kills[NUM_ITEMS];            // kills each item scored itself (character records)
    u8 item_evo[NUM_ITEMS];               // evolutions made this run, per item
    u8 item_held[NUM_ITEMS];              // 1 = held this run (picked up or made)
    u16 lv_time[100]; int nlv;            // second of each level-up (run stats graph)
    RunDetail det;                        // damage breakdown + pick-ups (menus.c keeps it with the run history)
} RunResult;
void death_text_for(int enemy, int kind, int diff, char *out, int n);   // "Struck down by the Dragon's dive." (enemy -1 = none)
const RunResult *game_result(void);
float pb_scale(int mag_lv, int level);   // Photon Blast damage multiplier (damaging blasts), on top of the best weapon multiplier
void game_debug_loadout(void);   // PC test (RS_LOADOUT): print the current loadout and damage per item
int item_icon(int item, int evo, int large);   // icons.dat id (-1 none); large = menus, small = HUD palette
int unit_icon(int unit, int large);
int item_icon_tier(int item, int tier, int large);
int item_icon_lv(int item, int lv, int evo, int large);   // rim in the level tier colour (rarity_tier)
int unit_icon_tier(int unit, int tier, int large);
int unit_icon_lv(int unit, int lv, int large);

// ------------------------------------------------------------------ recipes.c (evolutions + combos, recipe book)
// A recipe's parts are items (id) or units (PART_UNIT + id). Evolutions come from ItemDef.evo_unit, combos from
// g_combos; recipes_init() builds the list, so a new item / combo only needs its table entry.
#define PART_UNIT 1000
#define PART_REQ 2000                      // "any evolved <kinds>" (Heavenly units): PART_REQ + kind bit mask
#define MAX_RECIPES 128
// RC_EVO: item Lv8 + unit -> its rare form (result = item). RC_EVO2: evolved item + Heavenly unit (result = item).
// RC_COMBO: two evolved items (or armor + barrier) -> result item. RC_UEVO: unit Lv5 + an evolved item of its kinds
// -> Heavenly (result = PART_UNIT + u). RC_UCOMBO: two Heavenly units -> fused unit (result = PART_UNIT + fused).
enum { RC_EVO, RC_COMBO, RC_EVO2, RC_UEVO, RC_UCOMBO };
typedef struct { int type, a, b, result, key; } Recipe;   // key: SaveData.made bit
extern Recipe g_recipes[MAX_RECIPES];
extern int g_nrecipes;
void recipes_init(void);
const char *part_name(int part);                 // "Saber", "Power unit"
int part_icon(int part, int large);
int part_seen(int part);
int part_mark_seen(int part);                    // 1 = first time
const char *recipe_result_name(const Recipe *r);
const char *recipe_desc(const Recipe *r);        // what the result does / adds
int recipe_has(const Recipe *r, int part);
int recipe_known(const Recipe *r, int extra);    // any part seen (extra = a part that counts as seen, -1 none)
int recipe_revealed(const Recipe *r, int extra); // every part seen: names and result shown
int recipe_levelup_shown(const Recipe *r);       // level-up preview lists it (discovered parts only, offer not counted)
int recipe_made(const Recipe *r);
void recipe_mark_made(const Recipe *r);
int book_revealed_count(void);
// what the current run holds (pause book filter, level-up equations); NULL = main menu
typedef struct { u8 lv[NUM_ITEMS], evo[NUM_ITEMS], unit_lv[NUM_UNITS], unit_evo[NUM_UNITS], allowed[NUM_ITEMS], unit_allowed[NUM_UNITS], unit_infused[NUM_UNITS]; int maxlv; } BookRun;   // evo: 1 rare, 2 second evolution; unit_evo: Heavenly
int recipe_done_in_run(const Recipe *r, const BookRun *run);
int recipe_ready_in_run(const Recipe *r, const BookRun *run);   // next red box can make it
int part_held(const Recipe *r, int part, const BookRun *run, int *ok);   // level held (0 none); ok = meets this recipe's need
int part_need_evo(const Recipe *r, int part);   // evolution an item part must be at (2 = a combo part with a second evolution), 0 = none
const char *recipe_note(const Recipe *r);        // second line: what else it does (NULL none)
const char *req_short(int mask);
const char *recipe_tag(const Recipe *r);         // EVOLVE / EVOLVE II / COMBO / SET / HEAVENLY / FUSION
u32 recipe_tag_color(const Recipe *r);
int recipe_result_icon(const Recipe *r, int large);
int recipe_ready_list(const BookRun *run, int *out, int max);   // g_recipes indices ready for the next red box
// [A] + [B] = [R] with PSO icons; ??? boxes for parts not seen. large: 42x36 icons. Returns the width.
int draw_equation(int x, int cy, const Recipe *r, int extra, const BookRun *run, int large);
int equation_width(int large);
int wrap_text_f(int font, int x, int y, int maxw, int pitch, const char *s, u32 c, int maxrows);   // word wrap (font -1 = pixel font); rows drawn
void gfx_text_fit(int x, int y, const char *s, u32 c, int maxw);   // left, shadowed, condensed when wider than maxw
int pc_fps_limit(void);
// perf overlay profile (main.c, 2026-12-19 real-HW CPU breakdown): prof_add(slot, t0) adds the time since t0 = prof_t()
// to the slot for this frame. PF_MIX is added from the audio thread (it steals the frame's CPU on the Xbox's one core).
enum { PF_INPUT, PF_UPDATE, PF_DRAW, PF_AUDIO, PF_MIX, PF_ENEMY, PF_WEAPON, PF_SHOT, PF_PICK, PF_GDRAW, PF_GAME, PF_PRE, PF_N };   // PF_GAME = game_update, PF_PRE = its part before PF_ENEMY
unsigned long long prof_t(void);
void prof_add(int slot, unsigned long long t0);
#define SCREEN_SIZE_MIN 85                // Options > System > Screen size (Xbox): save screen_set = 100 - % (0 = 100 %, never set; was padding)
#define SCREEN_SIZE_PCT() (100 - (g_save.screen_set <= 100 - SCREEN_SIZE_MIN ? g_save.screen_set : 0))   // Options > System > FPS limit (PC)
int draw_recipe_needs(int x, int y, const Recipe *r, int extra, const BookRun *run, int progress);   // progress: "Saber 6/8" (book), else "Saber Lv8" (level-up)
void book_open(const BookRun *run);              // run NULL = main menu (all recipes found)
int book_update(const Input *in);                // 1 = closed
int book_sel_recipe(void);                       // highlighted recipe, -1 none
void book_draw(int x, int y, int w, int h, float t);

// ------------------------------------------------------------------ menus.c
void menus_init(void);
void menus_update(const Input *in, float dt);   // owns the whole state machine
void menus_draw(void);
int menus_in_demo(void);   // 1 = attract mode is playing
// Options screen (hub and pause menu share it): Music, Sound effects, Auto cast Photon Blast, Damage numbers, Screen shake
int options_update(const Input *in, int *sel, float t, int hub);   // 1 = closed (B / Back), settings saved; 2 = save cleared (hub only: back to the title)
void options_draw(int y, int sel, float t, int hub);      // hub: main menu (System tab gets Clear save data)
void save_wipe(void);                      // Options > Clear save data
extern int g_autoplay;   // PC test mode: fake input
extern float g_fps;      // smoothed real frame rate (main.c)
extern int g_pad_ok;
extern int g_pad_lost;   // the pad in use was just removed (main.c); game_update pauses a run on it, everything else drops it
extern int g_pad_glyphs;   // PC: prompts show Xbox buttons (last input from a pad) instead of keyboard keys
int audio_state(void);   // bit 0 device open, bit 1 music streaming, bit 2.. ring fill
#endif
