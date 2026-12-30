// Front end: title, Pioneer 2 hub, class / Section ID / area select, results, materials (character select + shop),
// records, options.
#include "common.h"
#include "version.h"   // RS_VERSION, made by tools/version.sh
#include <ctype.h>
// menus are laid out for a 640 x 480 column: SCREEN_W / SCREEN_H here are UI_W / UI_H (menus_draw turns the UI viewport on);
// FRAME_W / FRAME_H are the real frame (backdrop, title bar)
#undef SCREEN_W
#define SCREEN_W UI_W
#undef SCREEN_H
#define SCREEN_H UI_H

enum { M_TITLE, M_HUB, M_CLASS, M_SECID, M_AREA, M_RUN, M_RESULTS, M_SHOP, M_RECORDS, M_OPTIONS, M_MATCLASS, M_MAG,
       M_COLOR, M_MAGLOOK, M_MAGCOL, M_RECIPES, M_PBMENU, M_LEVEL };   // M_LEVEL = stage select (last: the order matters to < M_COLOR tests)   // M_PBMENU = a MAG's Photon Blast list; cosmetics: character colors (Y on the class select), MAG look / color  M_RECIPES = Recipe Book
// cosmetics state
static int s_col_row;                              // appearances window: highlighted row
static int s_cls_details;                          // class select: 0 = class info, 1 = Details (X toggles; user 2026-12-12)
static int s_mag_details;                          // MAG menu: the same (user 2026-12-23)
static Appear s_capp;                              // appearances window: the previewed look
static int s_bp_cls = -1; static const Appear *s_bp_app;   // big_preview of a character: whose, which look (NULL = saved)
static int s_mag_sub, s_mag_sub_sel;               // MAG screen: A opens a small menu (appearance / color / equip)
static int s_pick;                                 // look / color pickers: previewed entry
#define RES_MSGS 6
static char s_res_msg[RES_MSGS][80]; static int s_res_nmsg; // results: unlock lines (cycled)
static void mag_sub_draw(void);
static void draw_color(void);
static void draw_pick(void);
static void draw_pbmenu(void);
static void big_preview(int id_base_fmt_is_player, const char *fmt_a, const char *fmt_b, int cx, int fy, int shy, int locked, int scale);
static void arrows(int x, int y, int w, int h);
#define HUB_ITEMS 7
static int s_mode, s_sel, s_hub_sel, s_shop_sel, s_shop_cls, s_opt_sel, s_mag_sel;
static int s_mag_lv0, s_mag_lv1;   // results: the equipped MAG's level before / after the run
#define HOT_PREV 100   // shop: the < > arrows that switch character
#define HOT_NEXT 101
static float s_t;
// after a run the menus play one of these: PSO's shop, its Valentine, Easter and Halloween lobbies
static const char *const s_after_songs[] = { "chaoticbar.adx", "valentine.adx", "easter.adx", "weirdnight.adx" };
static int s_after_run = -1;   // which one, until the title screen or the next run; -1 = the usual menu music
static double s_ragol_t;   // the planet's own clock: never starts over, so it keeps turning between screens and through a run
static RunConfig s_cfg;
static int s_new_unlock;
static int s_preview_dir;
// MAG previews turn the other way round (user 2026-12-11): the same counter, stepped backwards,
// from that look's own start facing (mag_view_dir)
#define MAG_TURN_DIR_V(v) (((v) + MAG_VIEW_DIR - s_preview_dir + 16) % 8)
#define MAG_VIEW_DIR 1          // MAG windows' resting / starting facing (a 3/4 view); the console looks start at 5 (mag_view_dir)
static int s_pick_view = MAG_VIEW_DIR;   // big_preview: the start facing of the MAG look it shows
static float s_preview_t;
static int s_new_cls = -1;   // results: the character this clear opened (-1 = none)
void plat_exit(void);
static int cls_unlocked(int cls);
static int cls_next_open(int cls, int dir);
static void records_snapshot(int c);
static void records_apply(const RunResult *r);
static void records_update(const Input *in, int ok);
static int s_res_tab, s_hist = -1;     // results / an old run: the tab; Records > Run History: the open run (-1 = the list)
static int s_dmg_top;                  // Damage tab: first breakdown row shown (Up / Down scroll, 0.9.31)
static int s_dmg_rows, s_dmg_vis;      // rows in the breakdown / rows that fit (drawing fills them in)
// Breakdown rows (0.9.31, user 2026-12-18): every lineage starts closed; A on its TOTAL row opens / closes it
#define HOT_DROW 420                   // breakdown rows: + visible row
static u8 s_dmg_open[RS_NODES];        // by the TOTAL row's node index
static int s_dmg_sel;                  // highlighted row (index into the visible rows)
// results (user 2026-12-20): the highlight starts on the tab bar, so mashing A walks Damage > Run stats > Records > out;
// Down enters the breakdown, Up on its first row comes back. 0 on an old run (Records > Run History)
static int s_res_ontabs;
static void dmg_reset(void) { s_dmg_top = s_dmg_sel = 0; memset(s_dmg_open, 0, sizeof s_dmg_open); }
static int dmg_vis_rows(const RunDetail *d, int *out)   // node indices shown: roots, + the stages of open lineages
{
    int n = 0, root = 0;
    for (int i = 0; i < d->nnode; i++) {
        if (d->node[i].depth == 0) { root = i; out[n++] = i; }
        else if (s_dmg_open[root]) out[n++] = i;
    }
    return n;
}
// Damage tab input with a breakdown: Up / Down move the highlight (the list follows), A / a click on a TOTAL row
// opens or closes it. Returns 1 when A or a row click was used here (it doesn't continue / leave)
static int dmg_tree_input(const Input *in, const RunDetail *d)
{
    int vl[RS_NODES], n = dmg_vis_rows(d, vl), used = 0, os = s_dmg_sel;
    if (!n) return 0;
    if (in->up) s_dmg_sel = (s_dmg_sel + n - 1) % n;
    if (in->down) s_dmg_sel = (s_dmg_sel + 1) % n;
    if (in->wheel) s_dmg_sel = CLAMP(s_dmg_sel + in->wheel, 0, n - 1);
    if (in->hot >= HOT_DROW && in->hot < HOT_DROW + RS_NODES) s_dmg_sel = CLAMP(s_dmg_top + in->hot - HOT_DROW, 0, n - 1);   // hover
    s_dmg_sel = CLAMP(s_dmg_sel, 0, n - 1);
    if (s_dmg_sel != os && (in->up || in->down)) audio_sfx(SFX_MOVE);
    int click = in->click && in->hot >= HOT_DROW && in->hot < HOT_DROW + RS_NODES;
    if (in->a || click) {
        int ni = vl[s_dmg_sel];
        if (d->node[ni].flags & RN_TOTAL) { s_dmg_open[ni] ^= 1; audio_sfx(s_dmg_open[ni] ? SFX_CONFIRM : SFX_BACK); }
        used = 1;
    }
    n = dmg_vis_rows(d, vl);   // keep the highlight in view
    if (s_dmg_sel >= n) s_dmg_sel = n - 1;
    if (s_dmg_vis > 0) { if (s_dmg_sel < s_dmg_top) s_dmg_top = s_dmg_sel; if (s_dmg_sel >= s_dmg_top + s_dmg_vis) s_dmg_top = s_dmg_sel - s_dmg_vis + 1; }
    return used;
}
static void dmg_scroll(const Input *in)   // Up / Down / mouse wheel on the Damage tab (runs before 0.9.31: flat list)
{
    int d = in->down - in->up + in->wheel, mx = MAXF(0, s_dmg_rows - s_dmg_vis);
    if (!d) return;
    int o = s_dmg_top; s_dmg_top = CLAMP(s_dmg_top + d, 0, mx);
    if (s_dmg_top != o && !in->wheel) audio_sfx(SFX_MOVE);
}
#define RW_X 20
#define RW_W (SCREEN_W - 40)
#define HIST_ROWS 12                    // Run History rows on screen (the rest of NUM_HISTORY scrolls)
static int s_rec_tab, s_rec_cls = -1, s_rec_sort = 3, s_rec_kind, s_rec_isort, s_rec_sel, s_rec_top;
#define HOT_RTAB 300                    // tab bar: HOT_RTAB + tab
#define HOT_RCHIP 320                   // filter chips: + 0 class, + 1 kind, + 2 sort
#define HOT_RROW 340                    // list rows: + visible row

static int s_note_seen;   // the save message stays until the player leaves the title (a demo doesn't count)

void menus_init(void)
{
    s_mode = M_TITLE;
    recipes_init();
#ifndef NXDK
    // PC tests: RS_SEEN=all marks every recipe part as picked up; RS_SEEN=half every other one; RS_MADE=1 marks all made
    if (getenv("RS_SEEN")) {
        int half = !strcmp(getenv("RS_SEEN"), "half");
        for (int i = 0; i < NUM_ITEMS; i++) if (!half || !(i & 1)) part_mark_seen(i);
        for (int u = 0; u < NUM_UNITS; u++) if (!half || !(u & 1)) part_mark_seen(PART_UNIT + u);
    }
    if (getenv("RS_MADE")) for (int i = 0; i < g_nrecipes; i += 2) recipe_mark_made(&g_recipes[i]);
    if (getenv("RS_BOOKNEW")) g_save.book_new = 1;
#endif
#ifndef NXDK
    // PC tests: RS_CLEARS=mask (hex ok) -> only characters with bit c set have a clear (Normal Forest), e.g. 0x1 = HUmar
    if (getenv("RS_CLEARS")) {
        u32 m = (u32)strtoul(getenv("RS_CLEARS"), NULL, 0);
        memset(g_save.cleared, 0, sizeof g_save.cleared); memset(g_save.cleared_more, 0, sizeof g_save.cleared_more);
        for (int c = 0; c < NUM_CLASSES; c++) if (m & (1u << c)) g_save.cleared[0][c] = 1;
    }
#endif
    s_cfg.cls = g_save.last_class % NUM_CLASSES;
    if (!cls_unlocked(s_cfg.cls)) s_cfg.cls = s_cfg.cls / 4 * 4;   // locked (old save): the first of its row
    s_cfg.secid = g_save.last_secid % NUM_SECID;
    s_cfg.diff = g_save.last_diff < NUM_DIFF ? g_save.last_diff : 0; s_cfg.area = 0;   // the last difficulty played (the select clamps it to what is open)
#ifndef NXDK
    if (getenv("RS_MENU")) { s_mode = atoi(getenv("RS_MENU")); s_sel = getenv("RS_CLSSEL") ? atoi(getenv("RS_CLSSEL")) % NUM_CLASSES : s_cfg.cls; s_t = 0; }
    if (getenv("RS_MENU") && s_mode == M_RECIPES) book_open(NULL);
    if (getenv("RS_CLS")) s_cfg.cls = atoi(getenv("RS_CLS")) % NUM_CLASSES;   // PC screenshot: the run's class (Section ID screen)
    if (getenv("RS_CLSDET")) {   // PC screenshot: class select on its Details page, with sample records for every class
        s_cls_details = 1;
        for (int c = 0; c < NUM_CLASSES; c++) {
            g_save.rec_runs[c] = 37; g_save.cls_time[c] = 4 * 3600 + 1234; g_save.rec_time[c] = 1021; g_save.rec_kills[c] = 4812;
            g_save.rec_meseta[c] = 2310; g_save.rec_dmg[c] = 1873402; g_save.item_dmg[c][g_classes[c].start_item] = 5123456; g_save.item_dmg[c][I_LAVIS] = 7800321;
        }
    }
    if (getenv("RS_RECSAMPLE")) {   // PC screenshot: Records menu with sample stats + history (RS_RECTAB tab, RS_RECCLS filter, RS_HIST open run, RS_RECKIND / RS_RECSORT)
        u32 h = 12345; 
#define SRND(n) ((h = h * 1103515245u + 12345u) >> 8) % (n)
        g_save.runs = 214; g_save.total_kills = 1204551; g_save.best_time = 1302;
        for (int c = 0; c < NUM_CLASSES; c++) {
            ClassRec *k = &g_save.crec[c]; u32 r = 4 + SRND(40);
            g_save.rec_runs[c] = r; g_save.cls_time[c] = r * (400 + SRND(500)); g_save.rec_time[c] = 600 + SRND(700);
            k->clears = r / 4; k->deaths = r - r / 4 - 1; k->quits = 1; k->kills = r * (3000 + SRND(4000)); k->dmg_k = r * (600 + SRND(2400));
            k->meseta = r * 1800; k->bosses = r / 4; k->redboxes = r * 3; k->pbs = r * 9; k->levels = r * 38; k->best_level = 40 + SRND(30);
            k->taken = r * 2100; k->healed = r * 1700; k->distance = r * 900; k->best_dps = 1200 + SRND(4000); k->best_hit = 9000 + SRND(20000); k->best_hit_item = g_classes[c].start_item;
            k->fastest[0][0] = 900 + SRND(200); k->fastest[0][1] = 1000 + SRND(200); if (c & 1) k->fastest[1][0] = 1100 + SRND(300);
            g_save.rec_longest[c][0][0] = 600 + SRND(700); g_save.rec_longest[c][0][1] = 400 + SRND(600); if (c & 1) g_save.rec_longest[c][1][0] = 300 + SRND(900);
            for (int e = 0; e < 32; e++) if (SRND(3) == 0) k->deaths_by[e] = (u16)SRND(9);
            k->deaths_by[E_SAVAGE_WOLF] += 5; k->deaths_by[E_DRAGON] += 2;
            for (int i = 0; i < NUM_ITEMS; i++) if (SRND(3)) { g_save.item_dmg[c][i] = SRND(3000000); k->item_picks[i] = (u16)(1 + SRND(r)); k->item_evos[i] = (u16)SRND(k->item_picks[i] + 1); k->item_kills[i] = SRND(40000); k->item_best[i] = SRND(400000); part_mark_seen(i); }
        }
        for (int n = 0; n < NUM_HISTORY; n++) {
            RunSummary *u = &g_save.history[n]; memset(u, 0, sizeof *u);
            u->run_no = 214 - n; u->cls = (u8)(n * 5 % NUM_CLASSES); u->area = (u8)(n % 3 == 0); u->diff = (u8)(n % 4); u->result = n % 3 == 0 ? RUN_CLEARED : n == 4 ? RUN_QUIT : RUN_DIED;
            u->died = u->result == RUN_DIED; u->death_enemy = u->died ? (u8)(1 + (n * 7) % NUM_ENEMIES) : 0; u->death_kind = 0;
            u->time = (u16)(300 + SRND(1000)); u->boss_time = u->result == RUN_CLEARED ? (u16)(u->time - 30) : 0; u->level = (u8)(20 + SRND(40));
            u->kills = 2000 + SRND(10000); u->meseta = 1000 + SRND(4000); u->dmg_taken = 4000 + SRND(5000); u->healed = 3000 + SRND(4000); u->distance = 3000 + SRND(4000);
            u->nslots = 6; u->pb = 1 + SRND(6); u->pb_casts = (u16)(3 + SRND(9)); u->pb_dmg = 50000 + SRND(150000); u->pb_kills = (u16)SRND(400);
            int it0 = g_classes[u->cls].start_item; u32 tot = u->pb_dmg;
            for (int s = 0; s < 6; s++) { int it = s == 0 ? it0 : (int)SRND(NUM_ITEMS); u->slot_item[s] = (u8)it; u->slot_lv[s] = (u8)(1 + SRND(8)); u->slot_evo[s] = (u8)(SRND(3) == 0); u->slot_got[s] = (u16)(s ? SRND(u->time) : 0); u->slot_dmg[s] = SRND(1500000); u->slot_kills[s] = SRND(5000); tot += u->slot_dmg[s]; }
            u->dmg_total = tot; u->best_hit = 8000 + SRND(20000); u->best_hit_item = (u8)it0; u->crits = SRND(9000); u->redboxes = (u16)SRND(6); u->bosses = u->result == RUN_CLEARED;
            u->graph_peak = 2000 + SRND(6000); for (int g = 0; g < RS_GRAPH; g++) u->graph[g] = (u8)MINF(255, g * 7 + SRND(60));
        }
        g_save.nhistory = NUM_HISTORY;
#undef SRND
        s_mode = M_RECORDS; s_t = 0;
        if (getenv("RS_RECTAB")) s_rec_tab = atoi(getenv("RS_RECTAB")) % 4;
        if (getenv("RS_RECCLS")) s_rec_cls = atoi(getenv("RS_RECCLS"));
        if (getenv("RS_RECKIND")) s_rec_kind = atoi(getenv("RS_RECKIND"));
        if (getenv("RS_RECSORT")) s_rec_isort = atoi(getenv("RS_RECSORT"));
        if (getenv("RS_RECSEL")) { s_rec_sel = atoi(getenv("RS_RECSEL")); s_rec_top = s_rec_sel >= HIST_ROWS ? s_rec_sel - HIST_ROWS + 1 : 0; }
        if (getenv("RS_HIST")) { s_hist = atoi(getenv("RS_HIST")); s_res_tab = getenv("RS_RESTAB") ? atoi(getenv("RS_RESTAB")) : 0; }
    }
    if (getenv("RS_RESTAB") && !getenv("RS_RECSAMPLE")) s_res_tab = atoi(getenv("RS_RESTAB"));
    if (getenv("RS_OPTSEL")) s_opt_sel = atoi(getenv("RS_OPTSEL"));
    if (getenv("RS_HUBSEL")) s_hub_sel = atoi(getenv("RS_HUBSEL"));   // PC screenshot: highlighted main menu entry   // PC screenshot: open a menu screen (M_* number)
    // cosmetics (PC tests): RS_COSTIME=secs played (every character and MAG), RS_CELLS=mask of found MAG cells,
    // RS_PICK=previewed color / look, RS_HAIR=previewed hair (hair row), RS_MAGSUB=1 MAG screen with its menu open
    if (getenv("RS_COSTIME")) { u32 t = (u32)atoi(getenv("RS_COSTIME")); for (int c = 0; c < NUM_CLASSES; c++) g_save.cls_time[c] = t; for (int m = 0; m < NUM_MAGS; m++) g_save.mag_time[m] = t; }
    if (getenv("RS_CELLS")) g_save.cells = (u32)strtoul(getenv("RS_CELLS"), NULL, 0);
    if (getenv("RS_PICK")) s_pick = s_capp.v[COS_BODY] = atoi(getenv("RS_PICK"));
    if (getenv("RS_HAIR")) s_capp.v[COS_HAIR] = atoi(getenv("RS_HAIR")) % NUM_HAIR;
    if (getenv("RS_APP")) {   // RS_APP="body,hair,style,face,tone,row": the appearances window previews this look
        int *v = s_capp.v; sscanf(getenv("RS_APP"), "%d,%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4], &s_col_row);
    }
    if (getenv("RS_MAGSUB")) { s_mode = M_MAG; s_mag_sub = 1; s_t = 0; }
    if (getenv("RS_LOOK")) {   // RS_LOOK="style,face,tone": every character wears these (if unlocked)
        int v[3] = { 0, 0, 1 }; sscanf(getenv("RS_LOOK"), "%d,%d,%d", &v[0], &v[1], &v[2]);
        for (int c = 0; c < NUM_CLASSES; c++) { g_save.cls_style[c] = (u8)v[0]; g_save.cls_face[c] = (u8)v[1]; g_save.cls_tone[c] = (u8)(v[2] + 1); }
    }
    if (getenv("RS_SKIN")) {   // RS_SKIN="skin,hair,maglook,magcol": every character / MAG wears these
        int v[4] = { 0 }; sscanf(getenv("RS_SKIN"), "%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3]);
        for (int c = 0; c < NUM_CLASSES; c++) { g_save.cls_skin[c] = (u8)v[0]; g_save.cls_hair[c] = (u8)v[1]; }
        for (int m = 0; m < NUM_MAGS; m++) { g_save.mag_look[m] = (u8)v[2]; g_save.mag_col[m] = (u8)v[3]; }
    }
    if (getenv("RS_MAGLOOKS")) {   // PC screenshot: RS_MAGLOOKS="look,look,..." per MAG (g_mag_looks index + 1, 0 = evolution form)
        const char *p = getenv("RS_MAGLOOKS");
        for (int m = 0; m < NUM_MAGS && *p; m++) { g_save.mag_look[m] = (u8)atoi(p); p = strchr(p, ','); if (!p) break; p++; }
    }
    if (getenv("RS_MAGMENU")) {     // PC screenshot: MAG screen, RS_MAGMENU="lv,lv,lv,lv,lv,lv" sets the levels
        const char *p = getenv("RS_MAGMENU");
        for (int m = 0; m < NUM_MAGS && *p; m++) { g_save.mag_exp[m] = mag_exp_at(CLAMP(atoi(p), 1, MAG_MAX_LV)) + 40; p = strchr(p, ','); if (!p) break; p++; }
        s_mag_sel = 0; if (!getenv("RS_MENU")) s_mode = M_MAG; s_t = 0;   // RS_MENU (a MAG picker) wins
        if (getenv("RS_MAGSEL")) s_mag_sel = atoi(getenv("RS_MAGSEL")) % NUM_MAGS;
        if (getenv("RS_MAGDET")) {   // on its Details page: 0 = no records, 1 = sample records, 2 = the biggest numbers
            int k = atoi(getenv("RS_MAGDET")); s_mag_details = 1;
            for (int m = 0; m < NUM_MAGS && k; m++) {
                MagRec *r = &g_save.mag_rec[m]; int l = k == 2 ? 14 : g_save.mag_look[m];
                g_save.mag_time[m] = k == 2 ? 4000000 : 3 * 3600 + 1121; r->runs = k == 2 ? 99999 : 27; r->clears = k == 2 ? 88888 : 1; r->kills = k == 2 ? 0xFFFFFFFFu : 82015; r->pbs = k == 2 ? 9999999 : 214;
                r->cls_time[k == 2 ? 11 : 6] = 900; r->cls_time[2] = 100; r->look_time[l] = 500; r->look_time[l ? 0 : 3] = 100;
            }
        }
    }
    if (getenv("RS_SHOP")) { s_shop_cls = atoi(getenv("RS_SHOP")) % NUM_CLASSES; g_save.meseta = 1000; g_save.mats[s_shop_cls][0] = 3; s_mode = M_SHOP; s_t = 0;
        if (getenv("RS_SHOPSEL")) s_shop_sel = atoi(getenv("RS_SHOPSEL")) % NUM_MATS;   // PC screenshot: materials shop
        if (getenv("RS_ROLEON")) for (int c = 0; c < NUM_CLASSES; c++) g_save.role_on[c] = (u8)atoi(getenv("RS_ROLEON")); }   // PC screenshot: class item toggles (bit = ROLE_*)
#endif
}

// Test ISOs only (XDEFS="... -DCFG_TEST_UNLOCK_ALL", user 2026-12-19): every stage, difficulty and character open
#ifdef CFG_TEST_UNLOCK_ALL
#define TEST_OPEN 1
#else
#define TEST_OPEN 0
#endif
// a difficulty opens per class and per stage: clearing the one below it on this stage with this class
// (beating the Forest on Normal as HUmar opens Hard Forest for HUmar only)
static int diff_unlocked(int d)
{
    if (d == 0) return 1;
    if (d >= NUM_DIFF) return 0;
    if (TEST_OPEN) return 1;
    return (*save_cleared(s_cfg.area, s_cfg.cls) & (1 << (d - 1))) != 0;
}
// the Cave opens once any character has cleared the Forest on any difficulty (user 2026-12-11)
static int cave_unlocked(void)
{
    if (TEST_OPEN) return 1;
    for (int c = 0; c < NUM_CLASSES; c++) if (*save_cleared(AREA_FOREST, c)) return 1;
    return 0;
}
// the Mine opens the same way, from a Cave clear (0.8.0)
static int mine_unlocked(void)
{
    if (TEST_OPEN) return 1;
    for (int c = 0; c < NUM_CLASSES; c++) if (*save_cleared(AREA_CAVE, c)) return 1;
    return 0;
}
// the Ruins open from a Mine clear (0.9.0, user 2026-12-14)
static int ruins_unlocked(void)
{
    if (TEST_OPEN) return 1;
    for (int c = 0; c < NUM_CLASSES; c++) if (*save_cleared(AREA_MINE, c)) return 1;
    return 0;
}
static int level_open(int a) { return a == AREA_FOREST || (a == AREA_CAVE && cave_unlocked()) || (a == AREA_MINE && mine_unlocked()) || (a == AREA_RUINS && ruins_unlocked()); }
static int top_unlocked(void) { int d = 0; while (d + 1 < NUM_DIFF && diff_unlocked(d + 1)) d++; return d; }

// characters open left to right along their class row (Hunter / Ranger / Force): the first of each row is open
// from the start, the next one opens with any boss kill (a clear, any stage / difficulty) as the one before it.
// A character with a clear of its own stays open (saves from before this rule).
static int cls_has_clear(int cls)
{
    for (int a = 0; a < NUM_AREAS; a++) if (*save_cleared(a, cls)) return 1;
    return 0;
}
static int cls_unlocked(int cls)
{
    return TEST_OPEN || g_autoplay || cls % 4 == 0 || cls_has_clear(cls - 1) || cls_has_clear(cls);   // bot tests: every class
}
// the next open character from cls going dir (+1 / -1) through all 12 (the materials shop's Left / Right)
static int cls_next_open(int cls, int dir)
{
    for (int k = 0; k < NUM_CLASSES; k++) { cls = (cls + dir + NUM_CLASSES) % NUM_CLASSES; if (cls_unlocked(cls)) return cls; }
    return cls;
}

static void go(int mode) { if (s_mode == M_RUN && mode != M_RUN) gfx_packs_menu(); s_mode = mode; s_t = 0; }   // a run's sprite packs go with it
// the save was cleared (Options > System): menu cursors back to a fresh save's
static void menus_after_wipe(void)
{
    s_cfg.cls = 0; s_cfg.secid = 0; s_cfg.diff = 0; s_cfg.area = 0;
    s_sel = 0; s_hub_sel = 0; s_mag_sel = 0; s_shop_cls = 0; s_shop_sel = 0; s_cls_details = 0; s_mag_details = 0;
}
// MAG look picker order: the evolution form first, then the looks you have found, then the locked ones
// (each group in table order). Picker position p -> look value (0 = evolution form, l + 1 = g_mag_looks[l]).
static int look_at(int p)
{
    if (p <= 0) return 0;
    for (int pass = 0; pass < 2; pass++)
        for (int l = 0; l < NUM_MAG_LOOKS; l++)
            if (look_unlocked(l) == !pass && --p == 0) return l + 1;
    return 0;
}
static int look_pos(int v) { for (int p = 0; p <= NUM_MAG_LOOKS; p++) if (look_at(p) == v) return p; return 0; }
static int s_demo;              // attract mode: idle 40 s on the title (or press Y)
static RunConfig s_demo_saved;
int menus_in_demo(void) { return s_demo; }

// mouse hover moves the selection to the item under the pointer (ids 0..n-1)
static void hover(const Input *in, int *sel, int n)
{
    if (in->hot >= 0 && in->hot < n && in->hot != *sel) { *sel = in->hot; audio_sfx(SFX_MOVE); }
}

// ------------------------------------------------------------------ options (hub + pause menu)
// Two tabs (user 2026-12-12): Game (run settings) and System (volume, PC window / prompts, clear save data).
// The tab bar is a row of its own above the list: Up from the first row reaches it, Left / Right there switch
// tabs; LT / RT switch from anywhere (like the Recipe Book). Clear save data = main menu only (never mid-run).
enum { R_MUSIC, R_SFX, R_FXOP, R_AUTOPB, R_NUMS, R_SHAKE, R_VIGN, R_FULL, R_FPS, R_PROMPTS, R_GPU, R_SCREEN, R_WIPE, NUM_OPT_ROWS };
static const char *const s_opt_lbl[NUM_OPT_ROWS] = { "Music", "Sound effects", "Effects opacity", "Auto cast Photon Blast", "Damage numbers", "Screen shake",
    "Cave vignette", "Fullscreen", "FPS limit", "Button prompts", "GPU", "Screen size", "Clear save data" };
static const char *const s_opt_help[NUM_OPT_ROWS] = { "Music volume.", "Sound effect volume.", "How see-through your attacks and Photon Blasts are.",
    "Fires your Photon Blast as soon as it is ready (X in a run).", "Numbers over enemies you hit.", "How hard the screen jolts on big hits.",
    "Darker screen edges in the Cave.",
    "Borderless, at your desktop resolution (Alt+Enter).",
    "Highest frame rate the game runs at.",
    "Auto: keys or Xbox buttons, whichever you used last.",
    "Draw with your graphics card. Applies the next time you start the game.",
    "Shrink the picture until its edges fit on your TV.",
    "Erase all progress and start over. Your settings stay." };
#define OPT_X 100
#define OPT_W 440
#define OPT_GX (OPT_X + 250)
#define OPT_GW 130
#define OPT_PW 104                        // % gauges (Effects opacity, Screen shake): shorter so ">" clears "100%"
#define OPT_ROW_H 44                      // panel 36 + 8 gap
#define OPT_TAB_H 30
#define OPT_HOT_TAB 300                   // ui_hot ids of the two tabs
#define WIPE_HOLD_SECS 8.0f
static int s_opt_tab;                     // 0 Game, 1 System
static int s_wipe;                        // clear save: 0 off, 1 first "are you sure", 2 hold A, 3 "deleted" message
static float s_wipe_t0;                   // hold start (options time), < 0 = not holding
int wrap_text_f(int font, int x, int y, int maxw, int pitch, const char *s, u32 c, int maxrows);
static int opt_rows(int tab, int hub, int *out)
{
    int n = 0;
    if (tab == 0) { out[n++] = R_FXOP; out[n++] = R_AUTOPB; out[n++] = R_NUMS; out[n++] = R_SHAKE; return n; }
    out[n++] = R_MUSIC; out[n++] = R_SFX; out[n++] = R_VIGN;   // Cave vignette: System since 0.8.2 (user)
#ifndef NXDK
    out[n++] = R_FULL; out[n++] = R_FPS; out[n++] = R_PROMPTS; out[n++] = R_GPU;
#else
    out[n++] = R_SCREEN;   // TVs crop the picture's edges (overscan); PC windows don't
#endif
    if (hub) out[n++] = R_WIPE;
    return n;
}
// Button prompts: 0 Auto, 1 Keys, 2 Xbox (save bits OPT_PROMPT_KEYS / OPT_PROMPT_PAD)
static const char *const s_prompt_lbl[3] = { "Auto", "Keys", "Xbox" };
static int prompt_mode(void) { return opt_on(OPT_PROMPT_PAD) ? 2 : opt_on(OPT_PROMPT_KEYS) ? 1 : 0; }
static void prompt_mode_set(int m)
{
    g_save.opts &= (u8)~(OPT_PROMPT_KEYS | OPT_PROMPT_PAD);
    g_save.opts |= (u8)(m == 1 ? OPT_PROMPT_KEYS : m == 2 ? OPT_PROMPT_PAD : 0);
}
static int s_opt_dirty;
// FPS limit (PC): save fps_set = index (0 = 60, the default)
static const int s_fps_lim[5] = { 60, 90, 120, 200, 300 };
#define FPS_BX (OPT_X + 170)              // its 5 choices start left of OPT_GX (5 x 50 px)
#define FPS_PITCH 50
int pc_gpu_running(void);
int pc_fps_limit(void) { return s_fps_lim[g_save.fps_set < 5 ? g_save.fps_set : 0]; }
static int opt_bit(int row) { return row == R_AUTOPB ? OPT_AUTOPB : row == R_NUMS ? OPT_NONUMS : row == R_VIGN ? OPT_NOVIGNETTE : row == R_FULL ? OPT_FULLSCREEN : row == R_GPU ? OPT_NOGPU : OPT_NOSHAKE; }
static int opt_value(int row) { return row == R_AUTOPB || row == R_FULL ? opt_on(opt_bit(row)) : !opt_on(opt_bit(row)); }   // NONUMS / NOSHAKE / NOVIGNETTE are "off" bits
static void menus_after_wipe(void);

// clear save: keep the settings (volume, options), erase everything else
void save_wipe(void)
{
    u8 opts = g_save.opts, vol = g_save.volume, vv = g_save.vol_ver, scr = g_save.screen_set, fps = g_save.fps_set, shk = g_save.shake_set, fade = g_save.fx_fade;
    memset(&g_save, 0, sizeof g_save);
    g_save.opts = opts; g_save.volume = vol; g_save.vol_ver = vv; g_save.screen_set = scr;
    g_save.fps_set = fps; g_save.shake_set = shk; g_save.fx_fade = fade;   // (these three were lost before 0.9.9.3)
    g_save.legacy_frozen = 1;   // nothing to carry over from the old unlock clock
    save_store();
    save_store();   // twice: the backup is the cleared save too, so it can't bring the old one back
    menus_after_wipe();
}

int options_update(const Input *in, int *sel, float t, int hub)
{
    if (s_wipe) {   // the clear-save windows own the pad
        if (s_wipe == 1) {
            if (in->b || (in->click && in->hot == HOT_KEY + 'B')) { s_wipe = 0; audio_sfx(SFX_BACK); }
            else if (in->a || (in->click && in->hot == HOT_KEY + 'A')) { s_wipe = 2; s_wipe_t0 = -1; audio_sfx(SFX_MOVE); }
        } else if (s_wipe == 2) {
            static int mh;   // held with the mouse: from a click on the prompt until the button is let go
            if (in->click && in->hot == HOT_KEY + 'A') mh = 1;
            if (!in->l_held) mh = 0;
            int held = in->a_held || mh;
            if (in->b) { s_wipe = 0; audio_sfx(SFX_BACK); }
            else if (!held) s_wipe_t0 = -1;
            else if (s_wipe_t0 < 0) s_wipe_t0 = t;
            else if (t - s_wipe_t0 >= WIPE_HOLD_SECS) { save_wipe(); s_wipe = 3; s_wipe_t0 = t; audio_sfx(SFX_CONFIRM); }
        } else if (s_wipe == 3 && t - s_wipe_t0 > 0.5f && (in->a || in->b || in->start || in->click)) {
            s_wipe = 0; *sel = 0; s_opt_tab = 0; audio_sfx(SFX_CONFIRM);
            return 2;   // back to the title: the old progress is gone
        }
        return 0;
    }
    int rows[NUM_OPT_ROWS], nr = opt_rows(s_opt_tab, hub, rows), old = *sel, oldtab = s_opt_tab;
    if (*sel >= nr) *sel = nr - 1;
    // tabs: LT / RT anywhere, Left / Right on the tab bar, a click on a tab
    if (in->lt || (*sel < 0 && in->left)) s_opt_tab = 0;
    if (in->rt || (*sel < 0 && in->right)) s_opt_tab = 1;
    if (in->click && (in->hot == OPT_HOT_TAB || in->hot == OPT_HOT_TAB + 1)) { s_opt_tab = in->hot - OPT_HOT_TAB; }
    if (s_opt_tab != oldtab) { audio_sfx(SFX_MOVE); nr = opt_rows(s_opt_tab, hub, rows); if (*sel >= nr) *sel = nr - 1; return 0; }
    if (in->hot >= 0 && in->hot < nr && in->hot != *sel) { *sel = in->hot; audio_sfx(SFX_MOVE); }
    if (in->up) *sel = *sel < 0 ? nr - 1 : *sel - 1;          // row 0 -> tab bar -> last row
    if (in->down) *sel = *sel >= nr - 1 ? -1 : *sel + 1;
    if (*sel != old && (in->up || in->down)) audio_sfx(SFX_MOVE);
    if (*sel >= 0 && !in->up && !in->down) {
        int d = in->right - in->left, row = rows[*sel];
        if (row == R_MUSIC || row == R_SFX) {
            int m = audio_music_level(), f = audio_sfx_level(), v = row == R_MUSIC ? m : f, nv = v + d;
            // click on the gauge: set the level where you clicked
            int mx = in->mouse_x - UI_X0;   // frame -> UI column
            if (in->click && mx >= OPT_GX - 8 && mx <= OPT_GX + OPT_GW + 8)
                nv = (int)((mx - OPT_GX) * 10.0f / OPT_GW + 0.5f);
            nv = CLAMP(nv, 0, 10);
            if (nv != v) {
                if (row == R_MUSIC) m = nv; else f = nv;
                audio_set_levels(m, f); s_opt_dirty = 1;
                audio_sfx(row == R_SFX ? SFX_GEM : SFX_MOVE);
            }
        } else if (row == R_SCREEN) {   // 85..100 % in 1 % steps, applied at once (the picture shrinks while you adjust)
            int v = SCREEN_SIZE_PCT(), nv = CLAMP(v + d, SCREEN_SIZE_MIN, 100);
            if (nv != v) { g_save.screen_set = (u8)(100 - nv); s_opt_dirty = 1; audio_sfx(SFX_MOVE); }
        } else if (row == R_FXOP || row == R_SHAKE) {   // 0..100% in 10% steps (Left / Right, or click on the gauge)
            int v = row == R_FXOP ? FX_OPACITY_PCT() / 10 : SHAKE_PCT() / 10, nv = v + d;
            int mx = in->mouse_x - UI_X0;
            if (in->click && mx >= OPT_GX - 8 && mx <= OPT_GX + OPT_PW + 8) nv = (int)((mx - OPT_GX) * 10.0f / OPT_PW + 0.5f);
            nv = CLAMP(nv, 0, 10);
            if (nv != v) {
                if (row == R_FXOP) g_save.fx_fade = (u8)(10 - nv); else g_save.shake_set = (u8)(nv + 1);   // Screen shake: slider since 0.8.2
                s_opt_dirty = 1; audio_sfx(SFX_MOVE);
            }
        } else if (row == R_PROMPTS) {   // 3-way: Left/Right step, A / click cycles (a click on a choice picks it)
            int m = prompt_mode(), nm = m;
            int mx = in->mouse_x - UI_X0, pick = (mx - OPT_GX) / 56;
            if (in->click && mx >= OPT_GX && pick >= 0 && pick < 3) nm = pick;
            else if (d) nm = CLAMP(m + d, 0, 2);
            else if (in->a || in->click) nm = (m + 1) % 3;
            if (nm != m) { prompt_mode_set(nm); s_opt_dirty = 1; audio_sfx(SFX_CONFIRM); }
        } else if (row == R_FPS) {   // 5-way like Button prompts
            int m = g_save.fps_set < 5 ? g_save.fps_set : 0, nm = m;
            int mx = in->mouse_x - UI_X0, pick = (mx - FPS_BX) / FPS_PITCH;
            if (in->click && mx >= FPS_BX && pick >= 0 && pick < 5) nm = pick;
            else if (d) nm = CLAMP(m + d, 0, 4);
            else if (in->a || in->click) nm = (m + 1) % 5;
            if (nm != m) { g_save.fps_set = (u8)nm; s_opt_dirty = 1; audio_sfx(SFX_CONFIRM); }
        } else if (row == R_WIPE) {
            if (in->a || (in->click && in->hot == *sel)) { s_wipe = 1; audio_sfx(SFX_CONFIRM); }
        } else if (d || in->a || in->click) {
            int want = d > 0 ? 0 : d < 0 ? 1 : -1;   // Left = ON, Right = OFF (the switch's halves); A / click toggles
            if (want < 0 || opt_value(row) != want) { g_save.opts ^= (u8)opt_bit(row); s_opt_dirty = 1; audio_sfx(SFX_CONFIRM); }
        }
    }
    if (in->b || in->start) {
        if (s_opt_dirty) { save_keep_volume(); save_store(); s_opt_dirty = 0; }
        audio_sfx(SFX_BACK);
        return 1;
    }
    return 0;
}

// a small window in the middle of the options (clear save steps)
static void wipe_draw(float t)
{
    int x = 120, w = 400, h = s_wipe == 3 ? 110 : 168, y = 150;
    gfx_dim(RGB(0, 4, 14), 150);
    gfx_window(x, y, w, h, s_wipe == 3 ? "Save data" : "Clear save data");
    if (s_wipe == 1) {
        gfx_text_shadow(x + 20, y + 34, "Delete ALL save data?", RGB(255, 150, 130));
        wrap_text_f(FA_BODY, x + 20, y + 58, w - 40, 18, "Every character's clears, materials, Meseta, MAGs, appearances, "
                    "recipes and records will be erased. Your settings stay. This cannot be undone.", RGB(215, 222, 238), 4);
        gfx_prompts(x + w / 2, y + h - 26, "A:Continue|B:Cancel");
    } else if (s_wipe == 2) {
        float f = s_wipe_t0 < 0 ? 0 : CLAMP((t - s_wipe_t0) / WIPE_HOLD_SECS, 0, 1);
        gfx_text_shadow(x + 20, y + 34, "Are you really sure?", RGB(255, 120, 100));
        wrap_text_f(FA_BODY, x + 20, y + 58, w - 40, 18, "Hold the confirm button for 8 seconds to delete everything. Let go to stop.", RGB(215, 222, 238), 3);
        int gx = x + 20, gy = y + 104, gw = w - 40;
        gfx_rect(gx - 1, gy - 1, gw + 2, 14, RGB(60, 20, 20));
        gfx_gauge(gx, gy, gw, 12, f, f > 0 ? RGB(230, 70, 50) : RGB(90, 40, 40));
        char b[24]; snprintf(b, sizeof b, "%d", (int)ceilf(WIPE_HOLD_SECS * (1 - f)));
        if (f > 0) gfx_text_center(x + w / 2, gy + 16, b, RGB(255, 200, 190));
        gfx_prompts(x + w / 2, y + h - 26, "A:Hold to delete|B:Cancel");
    } else {
        gfx_text_center(x + w / 2, y + 40, "All save data was deleted.", RGB(230, 236, 248));
        gfx_prompts(x + w / 2, y + h - 30, "A:OK");
    }
}

void options_draw(int y0, int sel, float t, int hub)
{
    char buf[16];
#ifndef NXDK
    {   static int once; if (!once) { once = 1;   // PC screenshots: RS_OPTTAB=0/1 tab, RS_WIPE=1..3 clear-save window (RS_OPTSEL in menus_init)
        if (getenv("RS_OPTTAB")) s_opt_tab = atoi(getenv("RS_OPTTAB")) & 1;
        if (getenv("RS_WIPE")) { s_wipe = atoi(getenv("RS_WIPE")); s_wipe_t0 = s_wipe == 2 ? t - 5.2f : t; } } }
#endif
    int rows[NUM_OPT_ROWS], nr = opt_rows(s_opt_tab, hub, rows);
    {   // tab bar: two tabs centred over the list, the active one lit; the focus frame when the bar has the cursor
        static const char *const tn[2] = { "Game", "System" };
        int tw = 150, tx0 = OPT_X + OPT_W / 2 - tw - 4;
        for (int k = 0; k < 2; k++) {
            int tx = tx0 + k * (tw + 8), on = k == s_opt_tab;
            gfx_rect(tx, y0, tw, OPT_TAB_H, RGB(6, 12, 28));
            gfx_rect(tx + 1, y0 + 1, tw - 2, OPT_TAB_H - 2, on ? RGB(34, 92, 160) : RGB(18, 30, 54));
            if (on) gfx_add_rect(tx + 1, y0 + 1, tw - 2, 10, gfx_col_scale(RGB(255, 255, 255), 30));
            if (on && sel < 0) gfx_select_frame(tx, y0, tw, OPT_TAB_H, t);
            ui_hot(tx, y0, tw, OPT_TAB_H, OPT_HOT_TAB + k);
            gfx_text_center(tx + tw / 2, y0 + 8, tn[k], on ? RGB(255, 255, 255) : RGB(110, 125, 150));
        }
        gfx_key(tx0 - 8 - gfx_key_width('L'), y0 + 7, 'L');
        gfx_key(tx0 + 2 * tw + 16, y0 + 7, 'R');
    }
    int ly0 = y0 + OPT_TAB_H + 10, pitch = nr > 7 ? OPT_ROW_H - 4 : OPT_ROW_H;   // 8 rows (PC System in the hub): smaller gaps, the prompts stay on screen
    for (int i = 0; i < nr; i++) {
        int row = rows[i], x = OPT_X, y = ly0 + i * pitch, w = OPT_W, h = OPT_ROW_H - 8, on = i == sel, ty = y + (h - 13) / 2;
        gfx_panel(x, y, w, h);
        if (on) gfx_cursor(x + 8, y + 4, w - 16, h - 8, t);
        ui_hot(x, y, w, h, i);
        u32 lc = row == R_WIPE ? (on ? RGB(255, 170, 150) : RGB(200, 120, 110)) : on ? RGB(255, 255, 255) : RGB(175, 185, 205);
        gfx_text_shadow(x + 20, ty, s_opt_lbl[row], lc);
        int by = y + (h - 24) / 2;   // control boxes: 24 tall, centred on the row
        if (row == R_MUSIC || row == R_SFX) {
            int lv = row == R_MUSIC ? audio_music_level() : audio_sfx_level();
            gfx_gauge(OPT_GX, y + h / 2 - 4, OPT_GW, 8, lv / 10.0f, on ? RGB(90, 180, 255) : RGB(60, 120, 190));
            snprintf(buf, sizeof buf, "%d", lv);
            gfx_text_shadow(x + w - 20 - gfx_text_width(buf), ty, buf, RGB(230, 240, 255));
            if (on) { gfx_text(OPT_GX - 14, ty, "<", RGB(255, 230, 120)); gfx_text(OPT_GX + OPT_GW + 4, ty, ">", RGB(255, 230, 120)); }
        } else if (row == R_SCREEN) {   // gauge over 85..100 %, the value in %
            int pct = SCREEN_SIZE_PCT();
            gfx_gauge(OPT_GX, y + h / 2 - 4, OPT_PW, 8, (pct - SCREEN_SIZE_MIN) / (float)(100 - SCREEN_SIZE_MIN), on ? RGB(90, 180, 255) : RGB(60, 120, 190));
            snprintf(buf, sizeof buf, "%d%%", pct);
            gfx_text_shadow(x + w - 20 - gfx_text_width(buf), ty, buf, RGB(230, 240, 255));
            if (on) { gfx_text(OPT_GX - 14, ty, "<", RGB(255, 230, 120)); gfx_text(OPT_GX + OPT_PW + 4, ty, ">", RGB(255, 230, 120)); }
        } else if (row == R_FXOP || row == R_SHAKE) {   // a gauge like the volumes, the value in %
            int pct = row == R_FXOP ? FX_OPACITY_PCT() : SHAKE_PCT();
            gfx_gauge(OPT_GX, y + h / 2 - 4, OPT_PW, 8, pct / 100.0f, on ? RGB(90, 180, 255) : RGB(60, 120, 190));
            snprintf(buf, sizeof buf, "%d%%", pct);
            gfx_text_shadow(x + w - 20 - gfx_text_width(buf), ty, buf, RGB(230, 240, 255));
            if (on) { gfx_text(OPT_GX - 14, ty, "<", RGB(255, 230, 120)); gfx_text(OPT_GX + OPT_PW + 4, ty, ">", RGB(255, 230, 120)); }
        } else if (row == R_PROMPTS) {   // Auto / Keys / Xbox, the active one lit
            int m = prompt_mode();
            for (int k = 0; k < 3; k++) {
                int bx = OPT_GX + k * 56, lit = k == m;
                gfx_rect(bx, by, 52, 24, RGB(8, 14, 28));
                gfx_rect(bx + 1, by + 1, 50, 22, lit ? RGB(40, 110, 170) : RGB(26, 36, 58));
                gfx_text_center(bx + 26, ty, s_prompt_lbl[k], lit ? RGB(255, 255, 255) : RGB(100, 110, 130));
            }
        } else if (row == R_FPS) {   // 60 / 90 / 120 / 200 / 300, the active one lit
            int m = g_save.fps_set < 5 ? g_save.fps_set : 0;
            for (int k = 0; k < 5; k++) {
                int bx = FPS_BX + k * FPS_PITCH, lit = k == m;
                snprintf(buf, sizeof buf, "%d", s_fps_lim[k]);
                gfx_rect(bx, by, FPS_PITCH - 4, 24, RGB(8, 14, 28));
                gfx_rect(bx + 1, by + 1, FPS_PITCH - 6, 22, lit ? RGB(40, 110, 170) : RGB(26, 36, 58));
                gfx_text_center(bx + (FPS_PITCH - 4) / 2, ty, buf, lit ? RGB(255, 255, 255) : RGB(100, 110, 130));
            }
        } else if (row == R_WIPE) {
            const char *dl = "Delete...";
            int bw = gfx_text_width(dl) + 24, bx = x + w - 20 - bw;
            gfx_rect(bx, by, bw, 24, RGB(30, 8, 8));
            gfx_rect(bx + 1, by + 1, bw - 2, 22, on ? RGB(140, 40, 34) : RGB(70, 24, 24));
            gfx_text_center(bx + bw / 2, ty, dl, RGB(255, 225, 215));
        } else {   // ON / OFF switch, the active half lit
            int v = opt_value(row);
            for (int k = 0; k < 2; k++) {
                int bx = OPT_GX + k * 66, lit = (k == 0) == (v != 0);
                gfx_rect(bx, by, 62, 24, RGB(8, 14, 28));
                gfx_rect(bx + 1, by + 1, 60, 22, lit ? (k == 0 ? RGB(40, 140, 80) : RGB(130, 50, 50)) : RGB(26, 36, 58));
                gfx_text_center(bx + 31, ty, k == 0 ? "ON" : "OFF", lit ? RGB(255, 255, 255) : RGB(100, 110, 130));
            }
#ifndef NXDK
            if (row == R_GPU && v != pc_gpu_running())   // changed: the running game still draws the old way
                gfx_text_shadow(x + 30 + gfx_text_width("GPU"), ty, "(restart to apply)", RGB(255, 210, 80));
#endif
        }
    }
    int hy = ly0 + nr * pitch + 4;
    const char *help = sel < 0 ? "Left/Right switches between the Game and System settings." : s_opt_help[rows[sel]];
    gfx_ftext_center(FA_BODY, SCREEN_W / 2, hy, help, RGB(210, 225, 245));
    int row = sel < 0 ? -1 : rows[sel];
    gfx_prompts(SCREEN_W / 2, hy + 26, row < 0 ? "Left/Right:Tab|B:Back" : row <= R_SFX ? "Left/Right:Volume|B:Back" : row == R_FXOP || row == R_SHAKE || row == R_SCREEN ? "Left/Right:Adjust|B:Back"
                : row == R_PROMPTS || row == R_FPS ? "Left/Right:Choose|B:Back" : row == R_WIPE ? "A:Delete...|B:Back" : "A:Toggle|B:Back");
    if (s_wipe) wipe_draw(t);
    if (row == R_SCREEN) {   // Screen size: a guide on the picture's very edges (+ corner marks), to fit it to the TV
        int keep = gfx_ui_on();
        gfx_ui(0);
        const u32 c = RGB(255, 255, 255), k = RGB(255, 210, 80);
        gfx_rect(0, 0, SCREEN_W, 2, c); gfx_rect(0, SCREEN_H - 2, SCREEN_W, 2, c);
        gfx_rect(0, 0, 2, SCREEN_H, c); gfx_rect(SCREEN_W - 2, 0, 2, SCREEN_H, c);
        for (int q = 0; q < 4; q++) {
            int x = q & 1 ? SCREEN_W - 24 : 0, y = q & 2 ? SCREEN_H - 24 : 0;
            gfx_rect(x, q & 2 ? SCREEN_H - 6 : y, 24, 6, k); gfx_rect(q & 1 ? SCREEN_W - 6 : x, y, 6, 24, k);
        }
        gfx_ui(keep);
    }
}

// ------------------------------------------------------------------ cosmetics (input)
// MAG menu entries for MAG m: 3 = Photon Blast (first, once it knows a 2nd one), 0 = Change appearance (a look is
// unlocked), 1 = Change color (its current look takes colors; locked colors can be bought there), 2 = Equip
static int mag_sub_items(int m, int out[4])
{
    int n = 0, any = 0; char key[16];
    if (mag_pb_count(mag_level(g_save.mag_exp[m])) >= 2) out[n++] = 3;
    for (int l = 0; l < NUM_MAG_LOOKS && !any; l++) any = look_unlocked(l);
    if (any) out[n++] = 0;
    if (mag_look_varies(mag_cur_key(m, mag_level(g_save.mag_exp[m]), key, sizeof key))) out[n++] = 1;
    out[n++] = 2;
    return n;
}
static int mag_sub_count(int m) { int it[4]; return mag_sub_items(m, it); }
static void mag_sub_update(const Input *in, int ok)
{
    int it[4], n = mag_sub_items(s_mag_sel, it);
    if (s_mag_sub_sel >= n) s_mag_sub_sel = n - 1;
    if (in->up) { s_mag_sub_sel = (s_mag_sub_sel + n - 1) % n; audio_sfx(SFX_MOVE); }
    if (in->down) { s_mag_sub_sel = (s_mag_sub_sel + 1) % n; audio_sfx(SFX_MOVE); }
    if (in->hot >= 200 && in->hot < 200 + n && in->hot - 200 != s_mag_sub_sel) { s_mag_sub_sel = in->hot - 200; if (!in->click) audio_sfx(SFX_MOVE); }   // mouse hover highlights, as in the other menus
    if (in->b) { s_mag_sub = 0; return; }
    if (!ok || s_t < 0.15f) return;
    int m = s_mag_sel;
    switch (it[s_mag_sub_sel]) {
    case 0: s_pick = look_pos(g_save.mag_look[m] <= NUM_MAG_LOOKS ? g_save.mag_look[m] : 0); s_mag_sub = 0; audio_sfx(SFX_CONFIRM); go(M_MAGLOOK); break;
    case 1: {   // start on the color in use
        int c = mag_color(m); s_pick = 0;
        for (int k = 0; k < NUM_MAG_COLORS; k++) if (mag_color_at(m, k) == c) s_pick = k;
        s_mag_sub = 0; audio_sfx(SFX_CONFIRM); go(M_MAGCOL); break; }
    case 3: {   // start on the equipped Photon Blast
        int pb = mag_pb(m, mag_level(g_save.mag_exp[m])); s_pick = 0;
        for (int k = 0; k < NUM_PB; k++) if (g_mag_pb_order[m][k] == pb) s_pick = k;
        s_mag_sub = 0; audio_sfx(SFX_CONFIRM); go(M_PBMENU); break; }
    default:
        if (g_save.mag_eq != m) { g_save.mag_eq = (u8)m; save_store(); }
        audio_sfx(SFX_CONFIRM); s_mag_sub = 0; break;
    }
}
// Photon Blast list of the selected MAG (rows in the order it learns them): Up / Down, A = equip (learned only), B = back
static void pbmenu_update(const Input *in, int ok)
{
    int m = s_mag_sel, lv = mag_level(g_save.mag_exp[m]);
    hover(in, &s_pick, NUM_PB);
    if (in->up) s_pick = (s_pick + NUM_PB - 1) % NUM_PB;
    if (in->down) s_pick = (s_pick + 1) % NUM_PB;
    if (in->b) { go(M_MAG); s_mag_sub = 0; return; }
    if (ok && s_t > 0.2f && !(in->click && in->hot != s_pick && in->hot != HOT_KEY + 'A')) {
        int pb = g_mag_pb_order[m][s_pick];
        if (!mag_pb_known(m, lv, pb)) { audio_sfx(SFX_BACK); return; }   // not learned yet: still only a description
        g_save.mag_pb_sel[m] = (u8)(pb == g_mag_pb_order[m][0] ? 0 : pb + 1); save_store();
        audio_sfx(SFX_CONFIRM);
    }
}
// appearances window: Up / Down = row, Left / Right = preview that row's options, A = keep (only unlocked ones), B = cancel
static int app_rows(int cls, int *rows)
{
    if (g_classes[cls].android) { rows[0] = COS_BODY; rows[1] = COS_STYLE; return 2; }
    rows[0] = COS_BODY; rows[1] = COS_STYLE; rows[2] = COS_HAIR; rows[3] = COS_FACE; rows[4] = COS_TONE; return 5;
}
// Meseta unlock (user 2026-12-10): Y on a locked option arms it ("Y:Confirm"), a second Y buys it. s_buy_key = what is
// armed (anything that moves the highlight disarms it).
static int s_buy_key = -1;
static int buy_pressed(const Input *in) { return in->y || (in->click && in->hot == HOT_KEY + 'Y'); }
// one Y press on a locked option: 1 = buy now (it was armed), 0 = armed / refused
static int buy_step(int key, u32 cost)
{
    if (g_save.meseta < cost) { s_buy_key = -1; audio_sfx(SFX_BACK); return 0; }
    if (s_buy_key != key) { s_buy_key = key; audio_sfx(SFX_MOVE); return 0; }
    s_buy_key = -1;
    return 1;
}
static void color_update(const Input *in, int ok)
{
    int cls = s_sel, rows[NUM_COS], nr = app_rows(cls, rows), r0 = s_col_row;
    if (in->up) { s_col_row = (s_col_row + nr - 1) % nr; audio_sfx(SFX_MOVE); }
    if (in->down) { s_col_row = (s_col_row + 1) % nr; audio_sfx(SFX_MOVE); }
    if (in->click && in->hot >= 210 && in->hot < 210 + nr) s_col_row = in->hot - 210;
    s_col_row %= nr;
    int dl = (in->left || (in->click && in->hot == HOT_PREV)) ? -1 : (in->right || (in->click && in->hot == HOT_NEXT)) ? 1 : 0;
    if (dl) {
        int t = rows[s_col_row], n = cos_count(cls, t);
        s_capp.v[t] = (s_capp.v[t] + n + dl) % n;
        audio_sfx(SFX_MOVE);
    }
    if (dl || s_col_row != r0) s_buy_key = -1;
    if (in->b) { s_buy_key = -1; go(M_CLASS); return; }
    if (buy_pressed(in) && s_t > 0.2f) {   // buy the highlighted row's option with meseta
        int t = rows[s_col_row], v = s_capp.v[t];
        if (!cos_unlocked(cls, t, v) && buy_step(t * 64 + v, cos_buy_cost(cls, t)) && cos_buy(cls, t, v)) {
            save_store(); audio_sfx(SFX_RARE);
        }
        return;
    }
    if (ok && s_t > 0.2f && !(in->click && in->hot != HOT_KEY + 'A')) {
        int all = 1;
        for (int r = 0; r < nr; r++) all &= cos_unlocked(cls, rows[r], s_capp.v[rows[r]]);
        if (all) { appear_store(cls, &s_capp); save_store(); audio_sfx(SFX_CONFIRM); go(M_CLASS); }
        else audio_sfx(SFX_BACK);   // locked: still only a preview
    }
}
// MAG look / color pickers: Left / Right = preview, A = take it (unlocked only), B = back
static void pick_update(const Input *in, int ok)
{
    int m = s_mag_sel, n = s_mode == M_MAGLOOK ? NUM_MAG_LOOKS + 1 : NUM_MAG_COLORS;
    int dl = (in->left || (in->click && in->hot == HOT_PREV)) ? -1 : (in->right || (in->click && in->hot == HOT_NEXT)) ? 1 : 0;
    if (dl) { s_pick = (s_pick + n + dl) % n; audio_sfx(SFX_MOVE); s_buy_key = -1; }
    if (in->b) { s_buy_key = -1; go(M_MAG); s_mag_sub = 0; return; }   // back on the MAG grid with the small menu closed
    if (s_mode == M_MAGCOL && buy_pressed(in) && s_t > 0.2f) {   // buy the highlighted color with meseta (MAG looks: cells only)
        if (!mag_color_unlocked(m, s_pick) && buy_step(1000 + m * 32 + s_pick, mag_color_cost(m)) && mag_color_buy(m, s_pick)) {
            save_store(); audio_sfx(SFX_RARE);
        }
        return;
    }
    if (!ok || s_t < 0.2f || (in->click && in->hot != HOT_KEY + 'A')) return;
    if (s_mode == M_MAGLOOK) {
        int v = look_at(s_pick);
        if (v == 0 || look_unlocked(v - 1)) { g_save.mag_look[m] = (u8)v; save_store(); audio_sfx(SFX_CONFIRM); go(M_MAG); }
        else audio_sfx(SFX_BACK);
    } else {
        if (mag_color_unlocked(m, s_pick)) {
            int c = mag_color_at(m, s_pick);
            g_save.mag_col[m] = (u8)(c == g_mag_default_color[m] ? 0 : c + 1); save_store(); audio_sfx(SFX_CONFIRM); go(M_MAG);
        } else audio_sfx(SFX_BACK);
    }
}

void menus_update(const Input *in, float dt)
{
    s_t += dt; s_ragol_t += dt;
    if (s_mode != M_RUN) g_pad_lost = 0;   // a pad removed on a menu: nothing to pause, now or later
    s_preview_t += dt;
    if (s_preview_t > 0.6f) { s_preview_t = 0; s_preview_dir = (s_preview_dir + 1) % 8; }
    {   // MAG windows: the turn starts at facing 1 (a 3/4 view shows the MAG better than straight on; user 2026-12-10)
        // whenever a MAG screen opens or the highlighted MAG / look / color changes
        static int pm = -1, ps = -1, pp = -1;
        int mag = s_mode == M_MAG || s_mode == M_MAGLOOK || s_mode == M_MAGCOL || s_mode == M_PBMENU;
        if (mag && (s_mode != pm || s_mag_sel != ps || s_pick != pp)) { s_preview_dir = MAG_VIEW_DIR; s_preview_t = 0; }
        pm = s_mode; ps = s_mag_sel; pp = s_pick;
    }
#ifndef NXDK
    if (getenv("RS_PREVDIR")) s_preview_dir = atoi(getenv("RS_PREVDIR")) & 7;   // PC screenshot: preview facing held
#endif
    // demo mode (attract): the test bot plays; any button returns to the title
    if (s_demo && (in->a || in->b || in->start || in->y || in->x || in->pause)) {
        s_demo = 0; g_autoplay = 0; s_cfg = s_demo_saved;
        audio_sfx(SFX_BACK); go(M_TITLE);
        return;
    }
    int ok = in->a || in->start || in->click;
    if (g_autoplay && s_mode != M_RUN && s_t > 0.3f && !getenv("RS_MENU_HOLD")) ok = 1;   // RS_MENU_HOLD: PC screenshots stay on the screen
    int demo_now = in->y || s_t > 40;
#ifdef CFG_TEST_DEMO_NOW   // Xbox test ISOs (unattended checks in xemu): the demo starts 2 s after the title
    if (s_t > 2) demo_now = 1;
#endif
#ifndef NXDK
    if (getenv("RS_DEMO") && s_t > 0.5f) demo_now = 1;   // test: enter the demo from the title at once
#endif
    if (s_mode == M_TITLE && !g_autoplay && demo_now) {
        s_demo_saved = s_cfg;
        do s_cfg.cls = rng_int(NUM_CLASSES); while (!cls_unlocked(s_cfg.cls));   // demo: open characters only (asked before g_autoplay, which opens all)
        s_demo = 1; g_autoplay = 1;
        s_cfg.secid = rng_int(NUM_SECID); s_cfg.diff = 0;
        go(M_HUB);
        return;
    }
    // music as in PSO: TITLE on the title screen, ADVR (its front-end menu theme) on every menu; the run picks its own.
    // After a run, from its results on: one of PSO's shop and holiday lobby songs instead
    if (s_mode == M_TITLE) { s_after_run = -1; audio_music("title.adx"); }
    else if (s_mode != M_RUN) { audio_music(s_after_run < 0 ? "menu.adx" : s_after_songs[s_after_run]); audio_music_volume(150); }
    // generic menu sounds (the shop, the difficulty list and the options screen make their own)
    if (s_mode != M_RUN && s_mode != M_TITLE && s_mode != M_OPTIONS && s_mode != M_RECIPES) {
        if (in->up || in->down || in->left || in->right) audio_sfx(SFX_MOVE);
        if (in->b) { if (s_mode != M_RESULTS) audio_sfx(SFX_BACK); }
        else if (ok && s_t > 0.2f && s_mode != M_RESULTS && s_mode != M_SHOP && s_mode != M_AREA && s_mode != M_MAG && s_mode < M_COLOR
                 && !((s_mode == M_CLASS || s_mode == M_MATCLASS) && !cls_unlocked(s_sel) && !g_autoplay)) audio_sfx(SFX_CONFIRM);
    } else if (s_mode == M_TITLE && ok && s_t > 0.3f) audio_sfx(SFX_CONFIRM);
    switch (s_mode) {
    case M_TITLE:
        if (ok && s_t > 0.3f) { s_note_seen = 1; go(M_HUB); }
        break;
    case M_HUB:
        hover(in, &s_hub_sel, HUB_ITEMS);
        if (in->up) s_hub_sel = (s_hub_sel + HUB_ITEMS - 1) % HUB_ITEMS;
        if (in->down) s_hub_sel = (s_hub_sel + 1) % HUB_ITEMS;
        if (ok && s_t > 0.2f) {
            if (g_autoplay) s_hub_sel = 0;
            if (s_hub_sel == 0) { s_sel = s_cfg.cls; go(M_CLASS); }
            else if (s_hub_sel == 1) { s_mag_sel = g_save.mag_eq % NUM_MAGS; go(M_MAG); }
            else if (s_hub_sel == 2) { s_sel = s_cfg.cls; go(M_MATCLASS); }   // whose materials first, then the shop
            else if (s_hub_sel == 3) { book_open(NULL); if (g_save.book_new) { g_save.book_new = 0; save_store(); } go(M_RECIPES); }
            else if (s_hub_sel == 4) { s_hist = -1; s_rec_sel = s_rec_top = 0; go(M_RECORDS); }
            else if (s_hub_sel == 5) { s_opt_sel = 0; go(M_OPTIONS); }
            else plat_exit();
        }
        if (in->b) go(M_TITLE);
        break;
    case M_MATCLASS:   // materials: pick the character, then their shop page
        hover(in, &s_sel, NUM_CLASSES);
        if (in->left) s_sel = (s_sel % 4 == 0) ? s_sel + 3 : s_sel - 1;
        if (in->right) s_sel = (s_sel % 4 == 3) ? s_sel - 3 : s_sel + 1;
        if (in->up) s_sel = (s_sel + NUM_CLASSES - 4) % NUM_CLASSES;
        if (in->down) s_sel = (s_sel + 4) % NUM_CLASSES;
        if (ok && s_t > 0.2f && !cls_unlocked(s_sel) && !g_autoplay) audio_sfx(SFX_BACK);   // locked: a buzz
        else if (ok && s_t > 0.2f) { s_shop_cls = s_sel; s_shop_sel = 0; go(M_SHOP); }
        if (in->b) go(M_HUB);
        break;
    case M_CLASS:
        hover(in, &s_sel, NUM_CLASSES);
        if (in->left) s_sel = (s_sel % 4 == 0) ? s_sel + 3 : s_sel - 1;
        if (in->right) s_sel = (s_sel % 4 == 3) ? s_sel - 3 : s_sel + 1;
        if (in->up) s_sel = (s_sel + NUM_CLASSES - 4) % NUM_CLASSES;
        if (in->down) s_sel = (s_sel + 4) % NUM_CLASSES;
        if (ok && s_t > 0.2f && !cls_unlocked(s_sel) && !g_autoplay) audio_sfx(SFX_BACK);   // locked: a buzz
        else if (ok && s_t > 0.2f) { s_cfg.cls = s_sel; s_sel = s_cfg.secid; go(M_SECID); }
        else if ((in->x || (in->click && in->hot == HOT_KEY + 'X')) && cls_unlocked(s_sel)) { s_cls_details ^= 1; audio_sfx(SFX_MOVE); }   // Details page on / off
        else if ((in->y || (in->click && in->hot == HOT_KEY + 'Y')) && cls_unlocked(s_sel)) {   // appearances of the highlighted character
            s_col_row = 0; appear_saved(s_sel, &s_capp);
            audio_sfx(SFX_CONFIRM); go(M_COLOR);
        }
        if (in->b) go(M_HUB);
        break;
    case M_SECID:
        hover(in, &s_sel, NUM_SECID);
        if (in->left) s_sel = (s_sel + NUM_SECID - 1) % NUM_SECID;
        if (in->right) s_sel = (s_sel + 1) % NUM_SECID;
        if (in->up || in->down) s_sel = (s_sel + 5) % NUM_SECID;
        if (ok && s_t > 0.2f) {
            // start on the last difficulty played, if this class has it open
            s_cfg.secid = s_sel;
            if (cave_unlocked()) { s_sel = g_save.last_area < NUM_AREAS ? g_save.last_area : 0; go(M_LEVEL); }
            else { s_cfg.area = AREA_FOREST; s_sel = s_cfg.diff; if (s_sel > top_unlocked()) s_sel = top_unlocked(); go(M_AREA); }
        }
        if (in->b) { s_sel = s_cfg.cls; go(M_CLASS); }
        break;
    case M_AREA:
        hover(in, &s_sel, NUM_DIFF);
        if (in->up) s_sel = (s_sel + NUM_DIFF - 1) % NUM_DIFF;
        if (in->down) s_sel = (s_sel + 1) % NUM_DIFF;
        if (ok && s_t > 0.2f && !diff_unlocked(s_sel)) audio_sfx(SFX_BACK);   // locked: a buzz, not the confirm chime
        if (ok && s_t > 0.2f && diff_unlocked(s_sel)) {
            audio_sfx(SFX_CONFIRM);
            s_cfg.diff = s_sel;
            if (!s_demo) { g_save.last_class = (u8)s_cfg.cls; g_save.last_secid = (u8)s_cfg.secid; g_save.last_diff = (u8)s_cfg.diff; }
#ifndef NXDK
            if (getenv("RS_CLASSES")) {   // PC test (tools/looktest.js): "11,0" = the class of the 1st, 2nd... run of one session
                static int run; const char *p = getenv("RS_CLASSES");
                for (int k = 0; k < run && strchr(p, ','); k++) p = strchr(p, ',') + 1;
                s_cfg.cls = atoi(p) % NUM_CLASSES; run++;
            }
#endif
            game_start(&s_cfg);
            go(M_RUN);
        }
        if (in->b) { if (cave_unlocked()) { s_sel = s_cfg.area; go(M_LEVEL); } else { s_sel = s_cfg.secid; go(M_SECID); } }
        break;
    case M_LEVEL:   // stage select (shown once the Cave is open)
        hover(in, &s_sel, NUM_LEVELS);
        if (in->up) { s_sel = (s_sel + NUM_LEVELS - 1) % NUM_LEVELS; audio_sfx(SFX_MOVE); }
        if (in->down) { s_sel = (s_sel + 1) % NUM_LEVELS; audio_sfx(SFX_MOVE); }
        if (ok && s_t > 0.2f) {
            if (!level_open(s_sel)) audio_sfx(SFX_BACK);
            else {
                audio_sfx(SFX_CONFIRM); s_cfg.area = s_sel;
                if (!s_demo) g_save.last_area = (u8)s_sel;
                s_sel = s_cfg.diff; if (s_sel > top_unlocked()) s_sel = top_unlocked();
                go(M_AREA);
            }
        }
        if (in->b) { s_sel = s_cfg.secid; go(M_SECID); }
        break;
    case M_RUN:;
        unsigned long long gpt = prof_t(); int gr = game_update(in, dt); prof_add(PF_GAME, gpt);
        if (gr) {
            const RunResult *r = game_result();
            if (s_demo) { s_demo = 0; g_autoplay = 0; s_cfg = s_demo_saved; go(M_TITLE); break; }   // demo runs never count
            {   // the menus' next song: any of them but the last one
                static int last = -1; int n = (int)ARRAY_LEN(s_after_songs), k = last < 0 ? rng_int(n) : (last + 1 + rng_int(n - 1)) % n;
                s_after_run = last = k;
            }
            g_save.meseta += r->meseta;
            pssp_run(r->meseta, r->cleared, s_cfg.area, r->diff);   // PSO reward tokens (only when PSO started the game)
            {   // the equipped MAG keeps the EXP it earned (capped at Lv200)
                u32 *x = &g_save.mag_exp[r->mag % NUM_MAGS], cap = mag_exp_at(MAG_MAX_LV);
                s_mag_lv0 = mag_level(*x);
                *x = *x + r->mag_exp > cap || *x + r->mag_exp < *x ? cap : *x + r->mag_exp;
                s_mag_lv1 = mag_level(*x);
            }
            {   // cosmetics: play time unlocks character / MAG colors; a MAG cell (already saved in the run) unlocked a look
                int cls = r->cls, m = r->mag % NUM_MAGS; u32 mc0 = mag_colors_mask(m);
                u32 t0 = g_save.cls_time[cls];
                g_save.cls_time[cls] += (u32)r->time; g_save.mag_time[m] += (u32)r->time;
                u32 mcnew = mag_colors_mask(m) & ~mc0; int nnew = 0, nt = 0, ni = 0;
                for (int t = 0; t < NUM_COS; t++) for (int i = 0; i < cos_count(cls, t); i++)   // what this run's play time unlocked
                    if (!cos_unlocked_at(cls, t, i, t0) && cos_unlocked(cls, t, i)) { nnew++; nt = t; ni = i; }
                s_res_nmsg = 0;
#ifndef NXDK
                if (getenv("RS_RESLV")) sscanf(getenv("RS_RESLV"), "%d:%d", &s_mag_lv0, &s_mag_lv1);   // PC screenshot: the MAG went from level a to b
#endif
                {   // run options its new levels unlocked, with the new counts (first line: it matters for the next run)
                    char *b = s_res_msg[0]; int o = 0;
                    for (int u = 0; u < NUM_UNL; u++) {
                        int k = (u + UNL_SKIP) % NUM_UNL, c1 = mag_unlock(m, s_mag_lv1, k);   // Skip, Reroll, Rare reroll, Banish
                        if (c1 == mag_unlock(m, s_mag_lv0, k)) continue;
                        o += snprintf(b + o, 80 - o, "%s%s", o ? ", " : "Your MAG unlocked ", g_unl_names[k]);
                        if (k != UNL_SKIP) o += snprintf(b + o, 80 - o, " x%d", c1);
                    }
                    if (o) { snprintf(b + o, 80 - o, "!"); s_res_nmsg = 1; }
                }
                if (nnew) {
                    char nm[24]; const char *yk = key_name('Y'); if (!yk) yk = "Y";   // the button as the prompts name it (keyboard: F)
                    if (nnew > 1) snprintf(s_res_msg[s_res_nmsg++], 80, "%d new appearances for %s! (%s on the class select)", nnew, g_classes[cls].name, yk);
                    else snprintf(s_res_msg[s_res_nmsg++], 80, "New %s for %s: %s (%s on the class select)", cos_kind(cls, nt), g_classes[cls].name, cos_name(cls, nt, ni, nm, sizeof nm), yk);
                }
                if (mcnew) { int k = 31; while (!(mcnew >> k & 1)) k--; snprintf(s_res_msg[s_res_nmsg++], 80, "New MAG color: %s", g_mag_color_names[mag_color_at(m, k)]); }
                if (r->cell >= 0 && r->cell < NUM_MAG_CELLS) {
                    const MagCell *c = &g_mag_cells[r->cell];
                    if (c->look2 >= 0) snprintf(s_res_msg[s_res_nmsg++], 80, "%s: new MAG appearances %s and %s!", c->name, g_mag_looks[c->look].name, g_mag_looks[c->look2].name);
                    else snprintf(s_res_msg[s_res_nmsg++], 80, "%s: new MAG look %s!", c->name, g_mag_looks[c->look].name);
                }
                if (r->new_recipes > 0 && s_res_nmsg < RES_MSGS)
                    snprintf(s_res_msg[s_res_nmsg++], 80, r->new_recipes > 1 ? "%d new recipes in the Recipe Book!" : "%d new recipe in the Recipe Book!", r->new_recipes);
            }
            records_snapshot(r->cls % NUM_CLASSES);   // results > Records compares with the bests before this run
            g_save.runs++;
            {   // per-character records (class select > Details)
                int c = r->cls % NUM_CLASSES;
                g_save.rec_runs[c]++;
                if ((u32)r->kills > g_save.rec_kills[c]) g_save.rec_kills[c] = (u32)r->kills;
                if ((u32)r->time > g_save.rec_time[c]) g_save.rec_time[c] = (u32)r->time;
                if (r->meseta > g_save.rec_meseta[c]) g_save.rec_meseta[c] = r->meseta;
                if (r->dmg_total > g_save.rec_dmg[c]) g_save.rec_dmg[c] = r->dmg_total;
                for (int i = 0; i < NUM_ITEMS; i++) { u32 *d = &g_save.item_dmg[c][i]; *d = *d + r->item_raw[i] < *d ? 0xFFFFFFFFu : *d + r->item_raw[i]; }
            }
            records_apply(r);   // Records menu stats + Run History
            g_save.total_kills += r->kills;
            if ((u32)r->time > g_save.best_time) g_save.best_time = (u32)r->time;
            s_new_unlock = 0; s_new_cls = -1;
            if (r->cleared && r->cls % 4 != 3 && !cls_unlocked(r->cls + 1)) s_new_cls = r->cls + 1;   // before the clear is saved
            if (r->cleared) {
                int mine_was = mine_unlocked(), ruins_was = ruins_unlocked();
                if (r->diff + 1 < NUM_DIFF && !diff_unlocked(r->diff + 1)) s_new_unlock = 1;   // s_cfg.cls == r->cls
                *save_cleared(s_cfg.area, r->cls) |= (u8)(1 << r->diff);
                if (s_cfg.area == AREA_FOREST && !g_save.cave_seen) { g_save.cave_seen = 1; if (s_res_nmsg < RES_MSGS) snprintf(s_res_msg[s_res_nmsg++], 80, "A new stage opened: the Cave!"); }
                if (s_cfg.area == AREA_CAVE && !mine_was && s_res_nmsg < RES_MSGS) snprintf(s_res_msg[s_res_nmsg++], 80, "A new stage opened: the Mine!");
                if (s_cfg.area == AREA_MINE && !ruins_was && s_res_nmsg < RES_MSGS) snprintf(s_res_msg[s_res_nmsg++], 80, "A new stage opened: the Ruins!");
            }
            save_store();
            s_res_tab = 0; dmg_reset(); s_res_ontabs = 1;
#ifndef NXDK
            if (getenv("RS_RESTAB")) s_res_tab = atoi(getenv("RS_RESTAB"));   // PC screenshot: results tab
            if (getenv("RS_DMGTOP")) s_dmg_top = atoi(getenv("RS_DMGTOP"));   // PC screenshot: breakdown scrolled
            if (getenv("RS_DMGOPEN")) { int m = atoi(getenv("RS_DMGOPEN")), k = 0; const RunDetail *d = &game_result()->det;   // PC screenshot: open the k-th lineages (bit k)
                for (int i = 0; i < d->nnode; i++) if (d->node[i].depth == 0) { if (m >> k & 1) s_dmg_open[i] = 1; k++; } }
            if (getenv("RS_DMGSEL")) s_dmg_sel = atoi(getenv("RS_DMGSEL"));
#endif
            go(M_RESULTS);
        }
        break;
    case M_RESULTS:
#ifndef NXDK
        if (g_autoplay && getenv("RS_HOLD_RESULTS")) break;   // PC screenshot: the bot stays on the results screen
#endif
        {   // tabs: LT / RT or Left / Right, a click on a tab
            int ot = s_res_tab;
            if (in->lt || in->left) s_res_tab = (s_res_tab + 2) % 3;
            if (in->rt || in->right) s_res_tab = (s_res_tab + 1) % 3;
            if (in->click && in->hot >= HOT_RTAB && in->hot < HOT_RTAB + 3) s_res_tab = in->hot - HOT_RTAB;
            if (s_res_tab != ot && (in->lt || in->rt || in->click)) audio_sfx(SFX_MOVE);   // Left / Right already click
            if (in->click && in->hot >= HOT_RTAB && in->hot < HOT_RTAB + 3) s_res_ontabs = 1;
        }
        {   // tab bar focused: A = next tab (out after Records). Damage tab with a breakdown: Down enters it, A there
            // opens / closes lineages (0.9.31), Up on its first row goes back to the tabs. B / Esc / Start: main menu
            const RunDetail *d = &game_result()->det; int tree = s_res_tab == 0 && d->ok && d->nnode, used = 0;
            int rowhot = in->hot >= HOT_DROW && in->hot < HOT_DROW + RS_NODES;
            if (!tree) s_res_ontabs = 1;
            if (s_res_ontabs) {
                if (tree && (in->down || rowhot)) { s_res_ontabs = 0; if (in->down) { s_dmg_sel = 0; used = 1; } }
                else if (s_res_tab == 0 && !tree) dmg_scroll(in);
                if (s_res_ontabs && in->a && s_res_tab < 2) { s_res_tab++; audio_sfx(SFX_MOVE); used = 1; }
            }
            if (!s_res_ontabs && !used) {
                if (in->up && s_dmg_sel == 0) { s_res_ontabs = 1; used = 1; }
                else used = dmg_tree_input(in, d);
            }
            int go_on = !s_res_ontabs && !g_autoplay ? in->start : ok;
            if (in->b && s_t > 0.3f) { audio_sfx(SFX_BACK); go(M_HUB); }
            else if (go_on && !used && s_t > 1.0f && !(in->click && in->hot >= HOT_RTAB && in->hot < HOT_RTAB + 3)) { audio_sfx(SFX_CONFIRM); go(M_HUB); }
        }
        break;
    case M_SHOP:
        hover(in, &s_shop_sel, NUM_MATS);
        if (in->up) s_shop_sel = (s_shop_sel + NUM_MATS - 1) % NUM_MATS;
        if (in->down) s_shop_sel = (s_shop_sel + 1) % NUM_MATS;
        // materials belong to one character (picked on the screen before); left / right switch to the next one
        if (in->left || (in->click && in->hot == HOT_PREV)) s_shop_cls = cls_next_open(s_shop_cls, -1);   // skips locked ones
        if (in->right || (in->click && in->hot == HOT_NEXT)) s_shop_cls = cls_next_open(s_shop_cls, 1);
        if (in->click && in->hot >= HOT_PREV) audio_sfx(SFX_MOVE);
        if (in->a || (in->click && in->hot >= 0 && in->hot < NUM_MATS)) {
            int mi = g_mat_order[s_shop_sel];   // the rows are in display order
            const MatDef *m = &g_mats[mi];
            u8 *have = &g_save.mats[s_shop_cls][mi];
            u32 cost = mat_cost(mi, *have);
            if (*have < m->max && g_save.meseta >= cost) { g_save.meseta -= cost; (*have)++; save_store(); audio_sfx(SFX_MESETA); }
            else audio_sfx(SFX_BACK);
        }
        if (in->x) {   // X: another role's class items on / off for this character (0.9.31, off by default; needs the material at Lv10)
            int role = mat_role(g_mat_order[s_shop_sel], s_shop_cls);
            if (role >= 0 && role_reached(s_shop_cls, role)) { g_save.role_on[s_shop_cls] ^= (u8)(1 << role); save_store(); audio_sfx(SFX_CONFIRM); }
            else audio_sfx(SFX_BACK);
        }
        if (in->b || in->start) { s_sel = s_shop_cls; go(M_MATCLASS); }   // back to the character select
        break;
    case M_MAG:   // 3 x 2 grid of the six MAGs; A equips
        if (s_mag_sub) { mag_sub_update(in, ok); break; }   // the small menu owns the pad while open (grid frozen)
        hover(in, &s_mag_sel, NUM_MAGS);
        if (in->left) s_mag_sel = (s_mag_sel % 3 == 0) ? s_mag_sel + 2 : s_mag_sel - 1;
        if (in->right) s_mag_sel = (s_mag_sel % 3 == 2) ? s_mag_sel - 2 : s_mag_sel + 1;
        if (in->up || in->down) s_mag_sel = (s_mag_sel + 3) % NUM_MAGS;
        if (ok && s_t > 0.2f) {
            if (mag_sub_count(s_mag_sel) > 1) { s_mag_sub = 1; s_mag_sub_sel = 0; audio_sfx(SFX_CONFIRM); }
            else if (g_save.mag_eq != s_mag_sel) { g_save.mag_eq = (u8)s_mag_sel; save_store(); audio_sfx(SFX_CONFIRM); }
        } else if (in->x) { s_mag_details ^= 1; audio_sfx(SFX_MOVE); }   // Details page on / off
        if (in->b) go(M_HUB);
        break;
    case M_RECORDS:
        records_update(in, ok);
        break;
    case M_RECIPES:
        if (s_t > 0.1f && book_update(in)) go(M_HUB);
        break;
    case M_COLOR: color_update(in, ok); break;
    case M_MAGLOOK: case M_MAGCOL: pick_update(in, ok); break;
    case M_PBMENU: pbmenu_update(in, ok); break;
    case M_OPTIONS:   // volumes + toggles, saved when leaving
        if (s_t > 0.1f) { int r = options_update(in, &s_opt_sel, s_t, 1); if (r == 1) go(M_HUB); else if (r == 2) go(M_TITLE); }
        break;
    }
}

// ------------------------------------------------------------------ draw
static int s_planet = 1;     // Ragol only behind the title and the hub (it showed through the other screens' panels and their button prompts)
#define RAGOL_X (560 + UI_X0)   // frame x: the planet is drawn on the whole frame (backdrop)
#define RAGOL_Y (430 + FRAME_H - UI_H)   // it stays on the frame's lower edge

static void backdrop_planet(void);
// menu background over the whole frame: space, and Ragol on most screens (s_planet)
static void backdrop(void)
{
    gfx_ui(0);
    gfx_space(s_t);   // nebulae, galaxies and stars (baked once in gfx.c)
    if (s_planet) backdrop_planet();
    gfx_ui(1);
}
// Ragol: a globe in the backdrop's 2 px blocks, turning. assets/ragol.dat (tools/ragol.c) holds a map of the surface and one
// of the clouds; each block of the disc knows its latitude, longitude and light. Without the file: just space.
#define RG_W 154
#define RG_H 100
#define RG_RB 70                       // radius in blocks
static struct Ragol { char id[4]; u32 pal[16]; u8 map[128][256], cloud[128][256]; } *s_rg;
static struct RgBlk { u16 lon; u8 lat, li, rim; } s_rg_blk[RG_H][RG_W];   // lon: 1/256 of a map column
static u32 s_rg_px[RG_H][RG_W];
static int ragol_load(void)
{
    FILE *f = fopen(asset_path("ragol.dat"), "rb");
    int ok = f && (s_rg = malloc(sizeof *s_rg)) && fread(s_rg, sizeof *s_rg, 1, f) == 1 && !memcmp(s_rg->id, "RGL1", 4);
    if (f) fclose(f);
    if (!ok) { free(s_rg); s_rg = NULL; return 0; }
    const float lx = -0.56f, ly = -0.50f, lz = 0.66f, ti = 0.30f;   // the sun, and the tilt of the axis
    for (int by = 0; by < RG_H; by++) for (int bx = 0; bx < RG_W; bx++) {
        float nx = (bx + 0.5f - RG_W / 2) / RG_RB, ny = (by + 0.5f - (RG_RB + 6)) / RG_RB, d2 = nx * nx + ny * ny;
        struct RgBlk *b = &s_rg_blk[by][bx];
        if (d2 >= 1) {   // the air around it, on the lit side
            float d = sqrtf(d2), k = 1 - (d - 1) * RG_RB / 6.0f, l = (nx * lx + ny * ly) / d * 0.75f + 0.35f;
            b->rim = k > 0 && l > 0 ? (u8)(150 * k * k * MINF(l, 1)) : 0; continue;
        }
        float nz = sqrtf(1 - d2), px = nx * cosf(ti) + ny * sinf(ti), py = -nx * sinf(ti) + ny * cosf(ti), l = nx * lx + ny * ly + nz * lz;
        b->lat = (u8)CLAMP(acosf(-py) / PI_F * 128, 0, 127); b->lon = (u16)((int)(atan2f(px, nz) / (2 * PI_F) * 65536) & 65535);
        b->li = (u8)CLAMP(255 * (l * 1.05f + 0.10f), 1, 255);
        b->rim = (u8)(255 * CLAMP((1 - nz) * (1 - nz) * 1.1f * CLAMP(l + 0.35f, 0, 1), 0, 0.8f));
    }
    return 1;
}
static u32 rg_mix(u32 a, u32 b, float t)
{
    int k = (int)(256 * CLAMP(t, 0, 1)), j = 256 - k;
    return RGB(((a >> 16 & 255) * j + (b >> 16 & 255) * k) >> 8, ((a >> 8 & 255) * j + (b >> 8 & 255) * k) >> 8, ((a & 255) * j + (b & 255) * k) >> 8);
}
static void backdrop_planet(void)
{
    static int tried, last = -1;
    if (!s_rg && (tried || (tried = 1, !ragol_load()))) return;
    static const u8 bay[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    int turn = (int)(s_ragol_t * 7), fresh = turn != last;   // 7 new pictures a second; each block changes when its own spot moves on, so it glides at any speed
    if (fresh) {
        last = turn; int su = (int)(turn * (65536 / 7.0f / CFG_RAGOL_TURN)) & 65535, cu = (int)(turn * (65536 / 7.0f / CFG_RAGOL_CLOUDS)) & 65535;
        for (int by = 0; by < RG_H; by++) for (int bx = 0; bx < RG_W; bx++) {
            const struct RgBlk *b = &s_rg_blk[by][bx]; u32 *o = &s_rg_px[by][bx];
            if (!b->li) { *o = (u32)b->rim << 24 | RGB(96, 168, 236); continue; }
            u32 c = s_rg->pal[s_rg->map[b->lat][(b->lon - su) >> 8 & 255] & 15]; int di = bay[by & 3][bx & 3];
            int cl = (s_rg->cloud[b->lat][(b->lon - cu) >> 8 & 255] + di * 4) >> 6;
            if (cl) c = rg_mix(c, RGB(236, 242, 250), cl > 3 ? 0.92f : cl * 0.27f);     // clouds in 4 steps
            c = rg_mix(RGB(3, 7, 20), c, ((b->li + di) >> 4) / 14.0f);                 // light in 16 dithered steps
            *o = 0xFF000000u | rg_mix(c, RGB(110, 184, 246), b->rim / 255.0f);
        }
    }
    gfx_blocks(&s_rg_px[0][0], RG_W, RG_H, (RAGOL_X - RG_W) & ~1, (RAGOL_Y - (RG_RB + 6) * 2) & ~1, fresh);
}

// PSO menu header: a dark band, a glowing rule, the screen name and your meseta
static void title_bar(const char *t)
{
    gfx_ui(0);   // the band spans the whole frame; name at its left edge, meseta at its right
    for (int y = 0; y < 40; y++) gfx_rect_blend(0, y, FRAME_W, 1, RGB(4, 18 + y / 3, 46 + y), 225);
    const short gx[4] = { 0, 200, (short)(FRAME_W - 124), (short)FRAME_W }, gk[4] = { 170, 255, 30, 30 };   // brightest at 200 (pixel by pixel this was
    for (int s = 0; s < 3; s++) for (int l = 0; l < 2; l++) {                          // 6,800 vertices of the Xbox's 32,768)
        u32 c = l ? RGB(40, 90, 160) : RGB(120, 200, 255);
        gfx_add_hgrad(gx[s], 40 + l, gx[s + 1] - gx[s], 1, gfx_col_scale(c, gk[s]), gfx_col_scale(c, gk[s + 1]));
    }
    gfx_rect(18, 16, 6, 6, RGB(150, 225, 255));
    gfx_text_grad(32, 4, t, RGB(255, 255, 255), RGB(150, 200, 255), 2);
    char buf[40]; snprintf(buf, sizeof buf, "%u", (unsigned)g_save.meseta);
    int x = FRAME_W - 22 - gfx_text_width(buf);
    gfx_text_shadow(x, 13, buf, RGB(255, 230, 120));
    gfx_text_shadow(x - 10 - gfx_text_width("Meseta"), 13, "Meseta", RGB(200, 170, 70));
    gfx_ui(1);
}

static void stat_bar(int x, int y, const char *name, int v, int max, u32 c)
{
    gfx_text_shadow(x, y, name, RGB(200, 210, 230));
    gfx_gauge(x + 60, y + 4, 160, 8, (float)v / max, c);
    char buf[8]; snprintf(buf, sizeof buf, "%d", v);
    gfx_text(x + 228, y, buf, RGB(255, 255, 255));
}

static int mats_used(int cls, int *all)
{
    int n = 0; *all = 0;
    for (int i = 0; i < NUM_MATS; i++) {
        n += g_save.mats[cls][i]; *all += g_mats[i].max;
    }
    return n;
}

// the 4 x 3 character grid (class select and the materials' character select); mats = show materials used per cell
static void class_grid(int sel, int mats)
{
    char nm[24];
    for (int i = 0; i < NUM_CLASSES; i++) {
        // the characters use the bigger class-select renders (plbig_*), clipped to
        // their cell so long weapons don't cross into the neighbours
        int col = i % 4, row = i / 4;
        int x = 12 + col * 78, y = 52 + row * 132, w = 74, h = 126;
        int s_sel = sel, lk = !cls_unlocked(i);
        gfx_panel(x, y, w, h);
        ui_hot(x, y, w, h, i);
        if (i == s_sel) {
            gfx_rect_blend(x + 2, y + 2, w - 4, h - 4, g_classes[i].color, 30);
            gfx_select_frame(x, y, w, h, s_t);
        }
        // the selected class runs in place, turning (player sprites exist for all 8 facings)
        int dir = i == s_sel ? s_preview_dir : 0, flip = 0, sd = dir;
        snprintf(nm, sizeof nm, "plbig_%c_%d_%d", g_classes[i].model, sd, (int)(s_t * 11) % 8);
        int id = i == s_sel ? gfx_sprite_id(nm) : -1;
        if (id < 0) { snprintf(nm, sizeof nm, "plbig_%c_%d", g_classes[i].model, sd); id = gfx_sprite_id(nm); }
        if (id < 0) { snprintf(nm, sizeof nm, "pl_%c_%d", g_classes[i].model, sd); id = gfx_sprite_id(nm); }
        // both grids: feet (and shadow) just above the name banner, same for every frame / turn
        int fx = x + w / 2, fy = y + h - 32;
        gfx_ellipse_blend(fx, fy, 20, 6, RGB(0, 0, 0), 110);
        gfx_clip(x + 2, y + 2, w - 4, h - 4);
        if (id >= 0) player_draw(i, NULL, id, fx, fy, 1, flip, 0, lk ? RGB(24, 28, 40) : 0);   // body + head layers; locked: a dark silhouette
        if (id < 0) { gfx_rect(fx - 8, y + 50, 16, 30, g_classes[i].color); gfx_circle(fx, y + 42, 9, RGB(240, 200, 170)); }
        gfx_clip_reset();
        gfx_rect_blend(x + 2, y + h - 22, w - 4, 20, RGB(0, 0, 0), 150);
        gfx_ftext_center(FA_SMALL, fx, y + h - 17, g_classes[i].name, lk ? RGB(110, 115, 130) : g_classes[i].color);   // smooth Tahoma: fits every name without squeezing
        if (lk) {   // locked: a tag on top of the cell
            gfx_rect_blend(x + 2, y + 2, w - 4, 18, RGB(0, 0, 0), 140);
            gfx_ftext_center(FA_SMALL, fx, y + 4, "LOCKED", RGB(255, 120, 110));
        } else if (mats) {   // materials used, top of the cell (yellow when all are used)
            int all, n = mats_used(i, &all);
            snprintf(nm, sizeof nm, "%d/%d", n, all);
            gfx_rect_blend(x + 2, y + 2, w - 4, 18, RGB(0, 0, 0), 140);
            gfx_text_center(fx, y + 3, nm, n >= all ? COL_TIER_YELLOW : n ? RGB(200, 215, 240) : RGB(110, 120, 140));
        }
    }
}

// 1234567 -> "1,234,567"
static const char *num_commas(u32 v)
{
    static char out[4][20]; static int k; k = (k + 1) & 3;
    char t[16]; int n = snprintf(t, sizeof t, "%u", (unsigned)v), o = 0;
    for (int i = 0; i < n; i++) { if (i && (n - i) % 3 == 0) out[k][o++] = ','; out[k][o++] = t[i]; }
    out[k][o] = 0; return out[k];
}
static void hms(char *b, int n, u32 secs)   // "1:02:03" / "12:34"
{
    if (secs >= 3600) snprintf(b, n, "%u:%02u:%02u", (unsigned)(secs / 3600), (unsigned)(secs / 60 % 60), (unsigned)(secs % 60));
    else snprintf(b, n, "%u:%02u", (unsigned)(secs / 60), (unsigned)(secs % 60));
}
static int app_rows(int cls, int *rows);

// a "label ........ value" row of the Details page
static void detail_row(int x, int y, int w, const char *k, const char *v, u32 vc)
{
    gfx_ftext(FA_BODY, x, y, k, RGB(160, 178, 210));
    gfx_ftext(FA_BODY, x + w - gfx_ftext_width(FA_BODY, v), y, v, vc);
}
static void detail_head(int x, int y, int w, const char *t)
{
    gfx_ftext(FA_SMALL, x, y, t, RGB(120, 190, 255));
    gfx_line(x + gfx_ftext_width(FA_SMALL, t) + 8, y + 7, x + w, y + 7, RGB(45, 75, 120));
}
// Details page (right window): clears per stage, appearance unlocks, records of this character
static void draw_class_details(int x, int y, int cls)
{
    static const char *const stage[NUM_LEVELS] = { "Forest", "Cave", "Mine", "Ruins" };
    static const char *const dn[NUM_DIFF] = { "N", "H", "VH", "U" };
    char b[64];
    int lx = x + 16, w = 264;
    detail_head(lx, y + 66, w, "STAGE CLEARS");
    for (int a = 0; a < NUM_LEVELS; a++) {
        int ry = y + 84 + a * 19, open = level_open(a);
        gfx_ftext(FA_BODY, lx, ry, open ? stage[a] : "????", open ? RGB(225, 232, 245) : RGB(90, 100, 120));
        for (int d = 0; d < NUM_DIFF; d++) {
            int bx = lx + 112 + d * 38, on = a < NUM_AREAS && (*save_cleared(a, cls) & (1 << d));
            gfx_rect(bx, ry + 1, 34, 16, on ? RGB(120, 95, 20) : RGB(18, 26, 44));
            gfx_frame(bx, ry + 1, 34, 16, on ? RGB(255, 220, 90) : RGB(50, 70, 105));
            int il, ir, it, ib; gfx_ftext_ink(FA_SMALL, dn[d], &il, &ir, &it, &ib);   // centred on the inked pixels (the font box sat a little low)
            gfx_ftext(FA_SMALL, bx + (34 - (ir - il + 1) + 1) / 2 - il, ry + 1 + (16 - (ib - it + 1) + 1) / 2 - it, dn[d], on ? RGB(255, 235, 150) : open ? RGB(80, 95, 125) : RGB(50, 58, 75));
        }
    }
    // appearances: one bar per kind (costume, hairstyle, ...) + the total
    int rows[NUM_COS], nr = app_rows(cls, rows), got = 0, all = 0;
    for (int r = 0; r < nr; r++) for (int i = 0; i < cos_count(cls, rows[r]); i++) { all++; got += cos_unlocked(cls, rows[r], i); }
    snprintf(b, sizeof b, "APPEARANCES  %d/%d", got, all);
    detail_head(lx, y + 166, w, b);
    for (int r = 0; r < nr; r++) {
        int t = rows[r], n = cos_count(cls, t), g = 0, ry = y + 184 + (r / 2) * 24, cx = lx + (r & 1) * 136;
        for (int i = 0; i < n; i++) g += cos_unlocked(cls, t, i);
        snprintf(b, sizeof b, "%d/%d", g, n);
        gfx_ftext(FA_SMALL, cx, ry, cos_kind(cls, t), RGB(150, 170, 205));
        gfx_ftext(FA_SMALL, cx + 128 - gfx_ftext_width(FA_SMALL, b), ry, b, g >= n ? COL_TIER_YELLOW : RGB(215, 225, 240));
        gfx_gauge(cx, ry + 14, 128, 3, (float)g / n, g >= n ? RGB(255, 220, 90) : RGB(100, 180, 255));
    }
    // records
    int ry = y + 258;
    detail_head(lx, ry, w, "RECORDS");
    char t1[16], t2[16]; hms(t1, sizeof t1, g_save.cls_time[cls]); hms(t2, sizeof t2, g_save.rec_time[cls]);
    u32 wv = RGB(235, 240, 250);
    snprintf(b, sizeof b, "%s  (%s played)", num_commas(g_save.rec_runs[cls]), t1);
    detail_row(lx, ry + 18, w, "Runs", b, wv);
    detail_row(lx, ry + 36, w, "Longest run", g_save.rec_time[cls] ? t2 : "-", wv);
    detail_row(lx, ry + 54, w, "Most kills in a run", g_save.rec_kills[cls] ? num_commas(g_save.rec_kills[cls]) : "-", wv);
    detail_row(lx, ry + 72, w, "Most Meseta in a run", g_save.rec_meseta[cls] ? num_commas(g_save.rec_meseta[cls]) : "-", RGB(255, 230, 120));
    detail_row(lx, ry + 90, w, "Most damage in a run", g_save.rec_dmg[cls] ? num_commas(g_save.rec_dmg[cls]) : "-", RGB(255, 170, 140));
    int best = -1; for (int i = 0; i < NUM_ITEMS; i++) if (g_save.item_dmg[cls][i] && (best < 0 || g_save.item_dmg[cls][i] > g_save.item_dmg[cls][best])) best = i;
    if (best >= 0) {   // top item over all runs: its icon + name on the left, the damage it dealt on the right
        const char *dv = num_commas(g_save.item_dmg[cls][best]);
        int ic = item_icon(best, item_is_combo(best), 0);
        if (ic >= 0) gfx_icon(ic, lx + 10, ry + 116, 200);
        gfx_ftext(FA_BODY, lx + 24, ry + 108, g_items[best].name, item_is_combo(best) ? COL_TIER_RED : COL_TIER_WHITE);
        gfx_ftext(FA_SMALL, lx + 28 + gfx_ftext_width(FA_BODY, g_items[best].name), ry + 110, "best item", RGB(110, 130, 165));
        gfx_ftext(FA_BODY, lx + w - gfx_ftext_width(FA_BODY, dv), ry + 108, dv, RGB(255, 170, 140));
    } else detail_row(lx, ry + 108, w, "Best item (all runs)", "-", wv);
}

static void draw_class_select(void)
{
    title_bar("Choose your class");
    class_grid(s_sel, 0);
    const ClassDef *c = &g_classes[s_sel];
    int x = 330, y = 52, lk = !cls_unlocked(s_sel), det = s_cls_details && !lk;
    gfx_window(x, y, 296, 392, lk ? "Locked" : det ? "Details" : c->race);
    gfx_text_big(x + 14, y + 28, c->name, lk ? RGB(130, 135, 150) : c->color, 2);
    if (lk) {   // locked: only the name and what opens it (any boss kill = a clear with the character before it in the row)
        char lb[64];
        gfx_text_shadow(x + 14, y + 74, "LOCKED", RGB(255, 120, 110));
        snprintf(lb, sizeof lb, "Defeat a boss as %s", g_classes[s_sel - 1].name);
        gfx_text(x + 14, y + 96, lb, RGB(230, 235, 245));
        gfx_text(x + 14, y + 114, "to unlock this class.", RGB(230, 235, 245));
        gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "B:Back");
        return;
    }
    if (det) {
        draw_class_details(x, y, s_sel);
        gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "A:Choose|X:Class info|Y:Appearances|B:Back");
        return;
    }
    // stats in their own inset box (like the MAG screen); fixed layout, so nothing jumps between locked and open
    gfx_panel_ex(x + 10, y + 76, 276, 4 * 22 + 14, 235);
    // (1.0.6) with the character's materials and the equipped MAG; damage, area and cooldown per kind instead of ATP / MST
    ClassStats cs; class_stats(s_sel, &cs);
    stat_bar(x + 22, y + 82, "HP", (int)cs.maxhp, 220, RGB(70, 220, 90));
    stat_bar(x + 22, y + 99, "Speed", c->speed, 160, RGB(240, 220, 90));
    {   static const char *const kn[3] = { "Melee", "Gun", "Tech" }, *const rn[3] = { "Damage", "Area", "Cooldown" };
        const float *v[3] = { cs.dmg, cs.area, cs.cd }; char b[12];
        for (int k = 0; k < 3; k++) {
            int xr = x + 152 + k * 58, y0 = y + 118;
            const char *h = k == 2 && c->android ? "Trap" : kn[k];
            gfx_ftext(FA_BODY, xr - gfx_ftext_width(FA_BODY, h), y0, h, RGB(120, 190, 255));
            for (int r = 0; r < 3; r++) {
                if (!k) gfx_ftext(FA_BODY, x + 22, y0 + 14 + r * 14, rn[r], RGB(200, 210, 230));
                snprintf(b, sizeof b, "%d%%", (int)(v[r][k] * 100 + 0.5f));
                gfx_ftext(FA_BODY, xr - gfx_ftext_width(FA_BODY, b), y0 + 14 + r * 14, b, RGB(255, 255, 255));
            }
        }
    }
    // starting weapon: icon in front, name + what it does under it
    int sy = y + 194;
    gfx_ftext(FA_SMALL, x + 16, sy, "STARTS WITH", RGB(120, 190, 255));
    int ic = item_icon(c->start_item, 0, 0);
    if (ic >= 0) gfx_icon(ic, x + 30, sy + 30, 256);
    gfx_text_shadow(x + 52, sy + 16, g_items[c->start_item].name, COL_TIER_WHITE);
    gfx_ftext(FA_BODY, x + 52, sy + 34, g_items[c->start_item].desc, RGB(200, 212, 232));
    // class signature
    int gy = y + 262;
    gfx_ftext(FA_SMALL, x + 16, gy, "SIGNATURE", RGB(120, 190, 255));
    gfx_text_shadow(x + 16, gy + 16, c->sig, c->color);   // the class signature (2026-12-10c)
    gfx_ftext(FA_BODY, x + 16, gy + 36, c->passive_text, RGB(255, 240, 200));
    if (c->passive_text2[0]) gfx_ftext(FA_BODY, x + 16, gy + 54, c->passive_text2, RGB(255, 240, 200));
    // role
    int ry = y + 344;
    gfx_line(x + 16, ry - 6, x + 280, ry - 6, RGB(45, 75, 120));
    gfx_ftext(FA_BODY, x + 16, ry, role_text(s_sel), RGB(150, 230, 255));
    gfx_ftext(FA_BODY, x + 16, ry + 18, c->android ? "Android: traps, no techniques" : "Can learn techniques", RGB(170, 182, 205));
    gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "A:Choose|X:Details|Y:Appearances|B:Back");
}

// materials, step 1: whose (the shop page for that character comes next)
static void draw_mat_class_select(void)
{
    title_bar("Materials: choose a character");
    class_grid(s_sel, 1);
    const ClassDef *c = &g_classes[s_sel];
    int x = 330, y = 52, all, n = mats_used(s_sel, &all);
    char buf[48];
    gfx_window(x, y, 296, 392, c->race);
    gfx_text_big(x + 14, y + 28, c->name, c->color, 2);
    snprintf(buf, sizeof buf, "%d / %d used", n, all);
    gfx_text_shadow(x + 14, y + 70, "Materials", RGB(140, 160, 200));
    gfx_text_shadow(x + 282 - gfx_text_width(buf), y + 70, buf, n >= all ? COL_TIER_YELLOW : RGB(230, 235, 245));
    for (int r = 0; r < NUM_MATS; r++) {
        int i = g_mat_order[r];
        const MatDef *m = &g_mats[i];
        int lv = g_save.mats[s_sel][i], ry = y + 100 + r * 36;
        gfx_text_shadow(x + 14, ry, m->name, lv >= m->max ? COL_TIER_YELLOW : RGB(235, 240, 250));
        for (int k = 0; k < m->max; k++) {
            int px = x + 14 + k * 12, py = ry + 19;
            gfx_rect(px, py, 9, 9, k < lv ? RGB(255, 220, 90) : RGB(30, 40, 60)); gfx_frame(px, py, 9, 9, RGB(60, 100, 150));
        }
    }
    gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "A:Choose|B:Back");
}

static void draw_secid_select(void)
{
    title_bar("Choose your Section ID");
    // Emblems are 64 px = 2x the 32 px PSO texture. Their left edge sits on an ODD UI x (UI_X0 = 107 is odd, so the
    // frame x is even) and an even y, so the Xbox 720p 1.5x blow-up turns every texel into a clean 3x3 block.
    // All ten tiles are the same fixed size; the grid starts at x 31 for that alignment (1 px off centre).
    enum { TW = 108, TH = 104, GX = 31, GY = 66, PX = 118, PY = 114, EM = 64 };
    char nm[24];
    for (int i = 0; i < NUM_SECID; i++) {
        int x = GX + (i % 5) * PX, y = GY + (i / 5) * PY, sel = i == s_sel;
        gfx_panel(x, y, TW, TH);
        ui_hot(x, y, TW, TH, i);
        if (sel) { gfx_rect_blend(x + 2, y + 2, TW - 4, TH - 4, g_secids[i].color, 14); gfx_select_frame(x, y, TW, TH, s_t); }
        snprintf(nm, sizeof nm, "secidbig_%d", i);
        int id = gfx_sprite_id(nm), ex = x + (TW - EM) / 2, ey = y + 12;   // emblem box top-left
        if (id >= 0) gfx_sprite(id, ex + EM / 2, gfx_sprite_center_y(id, ey + EM / 2, 1), 0);
        else { gfx_circle(ex + EM / 2, ey + EM / 2, 30, g_secids[i].color); gfx_circle(ex + EM / 2, ey + EM / 2, 21, RGB(10, 20, 40)); }
        gfx_text_center(x + TW / 2, ey + EM + 6, g_secids[i].name, sel ? g_secids[i].color : RGB(205, 215, 235));
    }

    // detail (refinement 2026-12-11): LEFT = emblem, name and the bonus (split at its comma, so it never runs into the
    // divider); RIGHT = the leans as a list, one row each = item icon + name (the icons never drop out). A lean the
    // chosen class cannot use (role-locked, draft 2) is greyed with what opens it.
    const SecIdDef *s = &g_secids[s_sel];
    int wx = 30, wy = 298, ww = 580, wh = 134;
    gfx_window(wx, wy, ww, wh, "Section ID");
    snprintf(nm, sizeof nm, "secidbig_%d", s_sel);
    int id = gfx_sprite_id(nm), ex = wx + 13, ey = wy + 36, nx = ex + EM + 12, dv = wx + 300;
    if (id >= 0) gfx_sprite(id, ex + EM / 2, gfx_sprite_center_y(id, ey + EM / 2, 1), 0);
    // androids on a Force ID play as Yellowboze (user 2026-12-10c): its perk and leans are shown instead
    int cls = s_cfg.cls, android = g_classes[cls].android, eff = secid_effective(cls, s_sel);
    int sc = gfx_text_width(s->name) * 2 <= dv - 12 - nx ? 2 : 1;   // scale 2 fits every PSO ID name; 1 = safety net
    gfx_text_big(nx, ey + (sc == 2 ? 2 : 8), s->name, s->color, sc);
    s = &g_secids[eff];
    {   // the bonus under the name: one line per comma part
        char pb[48]; snprintf(pb, sizeof pb, "%s", s->perk);
        char *cm = strstr(pb, ", ");
        if (cm) { *cm = 0; gfx_text_shadow(nx, ey + 40, pb, RGB(255, 240, 200)); gfx_text_shadow(nx, ey + 56, cm + 2, RGB(255, 240, 200)); }   // +8: clear of the name's descenders (y, p)
        else gfx_text_shadow(nx, ey + 40, pb, RGB(255, 240, 200));
    }
    gfx_line(dv, wy + 34, dv, wy + wh - 12, RGB(50, 80, 130));
    int cx = dv + 14;
    gfx_text(cx, wy + 30, "Leans toward", RGB(140, 160, 200));
    if (eff == SID_YELLOWBOZE) {   // nothing fixed: one of each, rolled at the run start
        static const char *yb[3] = { "Random weapon", "Random gun", "Random technique" };
        for (int k = 0; k < 3; k++) {
            int ry = wy + 50 + k * 26;
            gfx_rect_blend(cx, ry - 2, 26, 22, RGB(30, 50, 90), 200); gfx_frame(cx, ry - 2, 26, 22, RGB(90, 120, 170));
            gfx_text_center(cx + 13, ry + 1, "?", RGB(240, 220, 50));
            gfx_text(cx + 34, ry + 1, k == 2 && android ? "Random trap" : yb[k], RGB(225, 232, 245));
        }
    } else for (int k = 0, row = 0; k < 4; k++) if (s->lean[k] >= 0) {
        int it = s->lean[k], ry = wy + 50 + row++ * 26, role = item_role_lock(it), ok = role_unlocked(cls, role);
        if (android && g_items[it].kind == K_TECH) ok = 0;
        int ic = item_icon(it, 0, 0);
        if (ic >= 0) gfx_icon(ic, cx + 13, ry + 9, ok ? 256 : 90);
        gfx_text(cx + 34, ry + 1, g_items[it].name, ok ? RGB(225, 232, 245) : RGB(105, 115, 135));
        if (!ok) {   // what opens it for this character (the Materials shop: TP = Hunter, Power = Ranger, Mind = Force)
            static const char *how[3] = { "TP Mat Lv10", "Power Mat Lv10", "Mind Mat Lv10" };
            static const char *off[3] = { "TP Mat: off", "Power Mat: off", "Mind Mat: off" };   // reached, switched off (0.9.31)
            const char *t = android && (role == ROLE_FORCE || g_items[it].kind == K_TECH) ? "no techs" : role_reached(cls, role) ? off[role] : how[role];
            gfx_text(wx + ww - 14 - gfx_text_width(t), ry + 1, t, RGB(200, 120, 110));
        }
    }
    gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "A:Choose|B:Back");
}

static void draw_area_select(void)
{
    title_bar(s_cfg.area == AREA_RUINS ? "Ragol: Ruins" : s_cfg.area == AREA_MINE ? "Ragol: Mine" : s_cfg.area == AREA_CAVE ? "Ragol: Cave" : "Ragol: Forest");
    gfx_window(160, 72, 320, 270, "Difficulty");
    gfx_text_shadow(180, 104, "Good luck out there!", RGB(220, 230, 240));
    for (int d = 0; d < NUM_DIFF; d++) {
        int y = 140 + d * 44, un = diff_unlocked(d);
        // the scale-2 letters' ink spans y+4..y+26 (font rows 2-12), so the bar spans y-4..y+34: centred on y+15
        if (d == s_sel) gfx_cursor(186, y - 4, 276, 38, s_t);
        ui_hot(186, y - 4, 276, 38, d);
        gfx_text_big(196, y, g_diff_names[d], un ? RGB(255, 255, 255) : RGB(90, 100, 120), 2);
        if (!un) gfx_text(400, y + 8, "locked", RGB(150, 100, 100));
    }
    char buf[80];
    if (!diff_unlocked(s_sel)) {   // what opens it: the difficulty below, with this class, on this stage
        snprintf(buf, sizeof buf, "Clear %s here as %s to unlock", g_diff_names[s_sel - 1], g_classes[s_cfg.cls].name);
        gfx_text_center_fit(SCREEN_W / 2, 318, buf, RGB(230, 150, 130), 300);   // (long class names ran out of the window)
    }
    snprintf(buf, sizeof buf, "%s  /  %s", g_classes[s_cfg.cls].name, g_secids[s_cfg.secid].name);
    gfx_text_center(SCREEN_W / 2, 360, buf, RGB(200, 210, 230));
    gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "A:Travel to Ragol|B:Back");
}

static void draw_level_select(void)
{
    static const char *const names[NUM_LEVELS] = { "Forest", "Cave", "Mine", "Ruins" };
    static const char *const blurb[NUM_LEVELS] = { "Boomas, Rappies and the Dragon.", "Sharks, lilies and De Rol Le.", "Machines, Sinows and Vol Opt.", "Dimenians, Sorcerers and Dark Falz." };
    title_bar("Ragol");
    gfx_window(150, 64, 340, 300, "Stage");
    for (int a = 0; a < NUM_LEVELS; a++) {
        int y = 98 + a * 62, open = level_open(a), known = a < NUM_AREAS;
        if (a == s_sel) gfx_cursor(170, y - 6, 300, 54, s_t);
        ui_hot(170, y - 6, 300, 54, a);
        gfx_text_big(182, y, open ? names[a] : "????", open ? RGB(255, 255, 255) : RGB(90, 100, 120), 2);
        if (known && open) {
            gfx_text(184, y + 30, blurb[a], RGB(170, 190, 215));
            for (int d = 0; d < NUM_DIFF; d++) {   // this character's clears here (N H VH U)
                u32 col = (*save_cleared(a, s_cfg.cls) & (1 << d)) ? RGB(255, 220, 90) : RGB(40, 50, 70);
                gfx_rect(380 + d * 20, y + 8, 14, 12, col); gfx_frame(380 + d * 20, y + 8, 14, 12, RGB(60, 100, 150));
            }
        } else if (known) gfx_text(184, y + 30, a == AREA_RUINS ? "Clear the Mine with any character" : a == AREA_MINE ? "Clear the Cave with any character" : "Clear the Forest with any character", RGB(150, 110, 110));
    }
    char buf[80];
    snprintf(buf, sizeof buf, "%s  /  %s", g_classes[s_cfg.cls].name, g_secids[s_cfg.secid].name);
    gfx_text_center(SCREEN_W / 2, 380, buf, RGB(200, 210, 230));
    gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "A:Select|B:Back");
}

static void draw_run_view(const RunSummary *u, const RunResult *live, const RunDetail *det, int y);
static void draw_results(void)
{
    const RunResult *r = game_result();
    s_planet = 0; backdrop(); s_planet = 1;
    title_bar(r->cleared ? "Mission complete" : r->quit ? "Run abandoned" : "Mission failed");
    char buf[80];
    int lx = RW_X;
    draw_run_view(&r->sum, r, &r->det, 48);
    {   // the equipped MAG: EXP earned, level, and an evolution if it reached a new form
        int m = r->mag % NUM_MAGS, evo = mag_stage(s_mag_lv1) > mag_stage(s_mag_lv0);
        const MagForm *fm = &g_mag_forms[mag_form(m, s_mag_lv1)];
        int my = 400;
        gfx_panel(lx, my, SCREEN_W - 2 * lx, 30);
        char key[16], nm[32]; snprintf(nm, sizeof nm, "magc_%s_0", mag_cur_key(m, s_mag_lv1, key, sizeof key));   // both pieces of a pair
        int id = gfx_sprite_id(nm);
        mag_skin_apply(m);
        if (id >= 0) gfx_sprite(id, lx + 24, my + 19 + (int)(sinf(s_t * 2.6f) * 2), 0);
        gfx_skin_reset();
        // a new Photon Blast: the newest one learned (two milestones in one run are rare; the menu lists both)
        int pc0 = mag_pb_count(s_mag_lv0), pc1 = mag_pb_count(s_mag_lv1);
        const char *npb = pc1 > pc0 ? g_pbs[g_mag_pb_order[m][pc1 - 1]].name : NULL;
        if (evo || npb) {
            if (evo && npb) snprintf(buf, sizeof buf, "Evolved into %s and learned %s!", fm->name, npb);
            else if (evo) snprintf(buf, sizeof buf, "Your MAG evolved into %s!", fm->name);
            else if (pc1 >= 2) snprintf(buf, sizeof buf, "New Photon Blast: %s! (MAG > Photon Blast)", npb);
            else snprintf(buf, sizeof buf, "Your MAG learned %s!", npb);
            gfx_text_shadow(lx + 46, my + 9, buf, ((int)(s_t * 4) & 1) ? RGB(255, 240, 150) : RGB(255, 210, 90));
        } else {
            if (s_mag_lv1 > s_mag_lv0) snprintf(buf, sizeof buf, "%s  Lv%d > Lv%d", fm->name, s_mag_lv0, s_mag_lv1);
            else snprintf(buf, sizeof buf, "%s  Lv%d", fm->name, s_mag_lv1);
            gfx_text_shadow(lx + 46, my + 9, buf, s_mag_lv1 > s_mag_lv0 ? RGB(150, 255, 160) : RGB(220, 225, 240));
        }
        snprintf(buf, sizeof buf, "+%u EXP", (unsigned)r->mag_exp);
        gfx_text_shadow(SCREEN_W - lx - 14 - gfx_text_width(buf), my + 9, buf, RGB(150, 190, 255));
    }
    {   // unlock lines: a new difficulty, cosmetics; more than one = they take turns
        const char *lines[RES_MSGS + 2]; int n = 0;
        static char cbuf[80];
        if (s_new_cls >= 0) { snprintf(cbuf, sizeof cbuf, "New character: %s unlocked!", g_classes[s_new_cls].name); lines[n++] = cbuf; }
        if (s_new_unlock) { snprintf(buf, sizeof buf, "%s %s unlocked for %s!", g_diff_names[r->diff + 1], g_areas[s_cfg.area].name, g_classes[r->cls].name); lines[n++] = buf; }
        for (int i = 0; i < s_res_nmsg; i++) lines[n++] = s_res_msg[i];
        if (n) gfx_text_center(SCREEN_W / 2, 436, lines[(int)(s_t / 2.5f) % n], RGB(255, 230, 120));
    }
    if (s_t > 1) gfx_prompts(SCREEN_W / 2, 460, !s_res_ontabs ? "L:Prev tab|R:Next tab|A:Open/Close|B:Main menu"
                                              : s_res_tab < 2 ? "L:Prev tab|R:Next tab|A:Next tab|B:Main menu" : "L:Prev tab|R:Next tab|A:Continue|B:Main menu");
}

// word-wrapped text in a column (font -1 = PSO font, else FA_*); returns the rows used (stops after maxrows)
int wrap_text_f(int font, int x, int y, int maxw, int pitch, const char *s, u32 c, int maxrows)
{
    char line[96]; int row = 0;
    while (*s && row < maxrows) {
        int n = 0, fit = 0;
        for (;;) {   // take words while the line still fits
            int e = n; while (s[e] && s[e] != 0x20) e++;
            snprintf(line, sizeof line, "%.*s", e, s);
            if (fit && (font < 0 ? gfx_text_width(line) : gfx_ftext_width(font, line)) > maxw) break;
            fit = e;
            if (!s[e]) break;
            n = e + 1;
        }
        snprintf(line, sizeof line, "%.*s", fit, s);
        if (font < 0) gfx_text(x, y + row * pitch, line, c); else gfx_ftext(font, x, y + row * pitch, line, c);
        row++; s += fit; while (*s == 0x20) s++;
    }
    return row;
}
#define wrap_text(...) wrap_text_f(FA_BODY, __VA_ARGS__)

// Materials (user 2026-12-10 refinement): three columns. Left = the character (turning preview, name banner with
// < > to switch, basic info), middle = the seven materials, right = the highlighted material: what each use gives,
// where it stands, and what it unlocks (reached ones ticked).
#define SH_LX 8
#define SH_LW 188
#define SH_MX 202
#define SH_MW 238
#define SH_RX 446
#define SH_RW 186
#define SH_Y 50
#define SH_H 394
static void draw_shop(void)
{
    s_planet = 0; backdrop(); s_planet = 1;
    title_bar("Pioneer 2: Materials");
    int cls = s_shop_cls; const ClassDef *c = &g_classes[cls];
    char buf[96];
    int total = 0, all = 0;
    for (int i = 0; i < NUM_MATS; i++) { total += g_save.mats[cls][i]; all += g_mats[i].max; }
    const u8 *ml = g_save.mats[cls];

    // ---- left: the character
    {
        int x = SH_LX, y = SH_Y, w = SH_LW, cx = x + w / 2;
        gfx_window(x, y, w, SH_H, c->race);
        char fa[16], fb[16];
        snprintf(fa, sizeof fa, "plbig_%c_%%d_%%d", c->model); snprintf(fb, sizeof fb, "plbig_%c_%%d", c->model);
        gfx_clip(x + 4, y + 26, w - 8, 158);
        s_bp_cls = cls; s_bp_app = NULL;
        big_preview(1, fa, fb, cx, y + 172, y + 172, 0, 2);
        s_bp_cls = -1;
        gfx_clip_reset();
        // name banner (class colour), < > switch character
        int by = y + 186, bh = 30;
        gfx_rect_blend(x + 6, by, w - 12, bh, RGB(0, 0, 0), 170);
        gfx_rect_blend(x + 6, by, w - 12, 2, c->color, 200); gfx_rect_blend(x + 6, by + bh - 2, w - 12, 2, c->color, 200);
        arrows(x + 6, by, w - 12, bh);
        gfx_text_center(cx, by + 7, c->name, c->color);
        // basic info
        int iy = by + bh + 10, ix = x + 12, iw = w - 24;
        gfx_ftext(FA_BODY, ix, iy, c->android ? "Traps, no techniques" : "Can learn techniques", RGB(180, 190, 210)); iy += 24;
        snprintf(buf, sizeof buf, "%d / %d", total, all);
        gfx_ftext(FA_BODY, ix, iy, "Materials used", RGB(140, 160, 200));
        gfx_ftext(FA_BODY, ix + iw - gfx_ftext_width(FA_BODY, buf), iy, buf, total >= all ? COL_TIER_YELLOW : RGB(230, 235, 245));
        gfx_gauge(ix, iy + 18, iw, 5, (float)total / all, total >= all ? COL_TIER_YELLOW : RGB(120, 200, 255));
        iy += 32;
        wrap_text(ix, iy, iw, 16, "Rerolls, banishes and Skip come from your MAG's level.", RGB(140, 160, 200), 4);   // (0.9.8.4: materials gave them before)
    }

    // ---- middle: the materials
    {
        int x = SH_MX, y = SH_Y, w = SH_MW;
        gfx_window(x, y, w, SH_H, "Materials");
        for (int r = 0; r < NUM_MATS; r++) {
            int i = g_mat_order[r];   // rows in display order (HP, TP, Power, Mind, Defense, Evade, Luck)
            const MatDef *m = &g_mats[i];
            int lv = ml[i], ry = y + 32 + r * 51, mx = lv >= m->max;
            u32 cost = mat_cost(i, lv);
            if (r == s_shop_sel) gfx_cursor(x + 8, ry - 4, w - 16, 46, s_t);
            ui_hot(x + 8, ry - 4, w - 16, 46, r);
            gfx_text_shadow(x + 16, ry, m->name, mx ? COL_TIER_YELLOW : RGB(255, 255, 255));
            for (int k = 0; k < m->max; k++) { int px = x + 16 + k * 12; gfx_rect(px, ry + 22, 9, 9, k < lv ? RGB(255, 220, 90) : RGB(30, 40, 60)); gfx_frame(px, ry + 22, 9, 9, RGB(60, 100, 150)); }
            if (!mx) snprintf(buf, sizeof buf, "%u", (unsigned)cost); else snprintf(buf, sizeof buf, "MAX");
            gfx_text_shadow(x + w - 16 - gfx_text_width(buf), ry + 18, buf, mx ? COL_TIER_YELLOW : g_save.meseta >= cost ? RGB(240, 210, 80) : RGB(150, 100, 100));
        }
    }

    // ---- right: the highlighted material
    {
        int x = SH_RX, y = SH_Y, w = SH_RW, tx = x + 12, tw = w - 24;
        int i = g_mat_order[s_shop_sel], lv = ml[i];
        const MatDef *m = &g_mats[i];
        u32 head = RGB(140, 160, 200), dim = RGB(120, 130, 155), txt = RGB(235, 240, 250), good = RGB(150, 230, 170);
        gfx_window(x, y, w, SH_H, m->name);
        int ty = y + 32;
        gfx_ftext(FA_BODY, tx, ty, "Each use", head); ty += 17;
        ty += 16 * wrap_text(tx, ty, tw, 16, mat_desc(i, c->android), txt, 2) + 8;
        snprintf(buf, sizeof buf, "Now   Lv%d / %d", lv, m->max);
        gfx_ftext(FA_BODY, tx, ty, buf, head); ty += 17;
        if (lv) mat_total_text(i, c->android, lv, buf, sizeof buf); else snprintf(buf, sizeof buf, "No bonus yet");
        ty += 16 * wrap_text(tx, ty, tw, 16, buf, lv ? good : dim, 2) + 8;
        if (lv < m->max) {
            u32 cost = mat_cost(i, lv);
            snprintf(buf, sizeof buf, "Next  Lv%d", lv + 1);
            gfx_ftext(FA_BODY, tx, ty, buf, head); ty += 17;
            mat_total_text(i, c->android, lv + 1, buf, sizeof buf);
            ty += 16 * wrap_text(tx, ty, tw, 16, buf, txt, 2) + 2;
            snprintf(buf, sizeof buf, "%u Meseta", (unsigned)cost);
            gfx_ftext(FA_BODY, tx, ty, buf, g_save.meseta >= cost ? RGB(240, 210, 80) : RGB(200, 110, 110)); ty += 24;
        } else { gfx_ftext(FA_BODY, tx, ty, "Fully upgraded", COL_TIER_YELLOW); ty += 24; }
        // unlocks: another role's class items
        gfx_rect_blend(tx, ty, tw, 1, RGB(120, 170, 230), 160); ty += 8;
        gfx_ftext(FA_BODY, tx, ty, "Unlocks", head); ty += 19;
        int any = 0;
        int role = mat_role(i, cls);
        if (role >= 0 && mat_role_text(i, cls, buf, sizeof buf)) {   // another role weapons at Lv10 ("Lv10: Hunter weapons (...)")
            int got = lv >= 10, on = role_on(cls, role); const char *t = strchr(buf, 0x3A); t = t ? t + 2 : buf;
            if (got) gfx_rect_blend(tx - 4, ty - 2, tw + 8, 18, RGB(60, 160, 90), 60);
            gfx_ftext(FA_BODY, tx, ty, "Lv10", got ? good : dim);
            ty += 16 * wrap_text(tx + 34, ty, tw - 34, 16, t, got ? txt : dim, 4) + 6;
            // the switch (0.9.31): off by default, X turns these items on / off for this character's runs
            static const char *const rn[3] = { "Hunter weapons", "Ranger guns", "Force techs" };
            // one width for every state, wide enough for LOCKED plus 6 px a side; box centred on the label's capitals,
            // the state word centred in the box (user 2026-12-18: LOCKED filled the box and both sat low)
            int sw = gfx_ftext_width(FA_SMALL, "LOCKED") + 12, sx = tx + tw - sw, sh = 18, sy = ty - 3;
            u32 onc = RGB(90, 220, 130), offc = RGB(200, 110, 100);
            gfx_ftext(FA_BODY, tx, ty, "Add to loot pool", got ? head : dim);
            gfx_rect(sx, sy, sw, sh, !got ? RGB(30, 34, 46) : on ? RGB(25, 80, 45) : RGB(70, 30, 30));
            gfx_frame(sx, sy, sw, sh, !got ? RGB(60, 66, 85) : on ? onc : offc);
            {   const char *st = !got ? "LOCKED" : on ? "ON" : "OFF";
                gfx_ftext(FA_SMALL, sx + (sw - gfx_ftext_width(FA_SMALL, st) + 1) / 2, sy + 4, st, !got ? dim : on ? onc : offc); }
            ty += 22;
            if (got) {   // the locked case has no line (user 2026-12-18: the LOCKED switch says it)
                snprintf(buf, sizeof buf, on ? "%s will be added to your loot pool and will show up when you level up." : "%s will NOT be added to your loot pool.", rn[role]);   // user 2026-12-18 (the prompt bar shows X)
                ty += 15 * wrap_text_f(FA_SMALL, tx, ty, tw, 15, buf, RGB(185, 195, 215), 4) + 4;
            }
            any = 1;
        }
        if (!any) gfx_ftext(FA_BODY, tx, ty, "Stat bonus only", dim);
    }
    {   int role = mat_role(g_mat_order[s_shop_sel], cls);
        gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, role >= 0 && role_reached(cls, role) ? "A:Buy|X:Class items on/off|Left/Right:Character|B:Characters"
                                                                                      : "A:Buy|Left/Right:Character|B:Characters"); }
}

// ------------------------------------------------------------------ MAG screen
static void pct_text(char *b, int n, const char *pre, int hundredths, const char *post)
{
    snprintf(b, n, "%s%d.%d%%%s", pre, hundredths / 100, hundredths % 100 / 10, post);
}

// A MAG look's resting / starting facing in the menus. The console MAGs sit the other way round in PSO's models: at
// facing 1 you see their back and underside, at 5 their top and front, like every other MAG at 1 (user 2026-12-13).
static int mag_view_dir(const char *key)
{
    static const char *const back[] = { "mark3", "mastersys", "genesis", "saturn", "dreamcast" };
    for (int i = 0; i < (int)(sizeof back / sizeof *back); i++) if (!strcmp(key, back[i])) return 5;
    return MAG_VIEW_DIR;
}
// the menu sprite of a MAG look at facing d: its own sprite, or (dirs 5-7 of a symmetric look) 3/2/1 to flip
static int mag_big_sprite(const char *key, int d, int *flip)
{
    char nm[40];
    snprintf(nm, sizeof nm, "magbig_%s_%d", key, d);
    int id = gfx_sprite_id(nm);
    *flip = 0;
    if (id < 0 && d > 4) { snprintf(nm, sizeof nm, "magbig_%s_%d", key, 8 - d); id = gfx_sprite_id(nm); *flip = 1; }
    return id;
}

// A MAG look's menu sprites over all 8 facings (the previews turn): rows above / below the shared anchor and the widest
// box. Previews are sized and centred on this, so no facing leaves its window or covers its shadow (2026-12-09).
typedef struct { int top, bot, w; } MagExt;
static MagExt mag_big_extent(const char *key)
{
    MagExt e = { 0, 0, 0 };
    for (int d = 0; d < 8; d++) {
        int fl, id = mag_big_sprite(key, d, &fl), w = 0, h = 0, ax = 0, ay = 0;
        if (!gfx_sprite_size(id, &w, &h)) continue;
        gfx_sprite_anchor(id, &ax, &ay);
        e.top = MAXF(e.top, ay); e.bot = MAXF(e.bot, h - ay); e.w = MAXF(e.w, w);
    }
    return e;
}
// anchor y that centres that extent on cy
static int mag_center_y(MagExt e, int cy, int sc) { return cy + (e.top - (e.top + e.bot) / 2) * sc; }

// "Next: Rare reroll at Lv110": the next run option this MAG unlocks
static void mag_next_text(int m, int lv, char *b, int n)
{
    int u = 0, l = mag_unlock_next(m, lv, &u);
    if (l) snprintf(b, n, "Next: %s at Lv%d", g_unl_names[u], l); else snprintf(b, n, "All unlocked");
}
// Details page (right window): the level of every run option, the evolutions, records with this MAG
static void draw_mag_details(int x, int y, int m, int lv)
{
    char b[64], key[16]; int lx = x + 16, w = 264;
    mag_next_text(m, lv, b, sizeof b);
    gfx_ftext(FA_BODY, lx + w - gfx_ftext_width(FA_BODY, b), y + 73, b, RGB(150, 170, 200));
    int un = -1, nl = mag_unlock_next(m, lv, &un);
    for (int u = 0; u < NUM_UNL; u++) {
        int ry = y + 91 + u * 19;
        gfx_ftext(FA_BODY, lx, ry + 2, g_unl_names[u], mag_unlock(m, lv, u) ? RGB(225, 232, 245) : RGB(150, 160, 185));
        for (int k = 0; k < UNL_MAX; k++) {
            int l = mag_unlock_lv(m, u, k), bx = lx + 100 + k * 41; if (!l) break;
            int got = lv >= l, nx = u == un && l == nl, il, ir, it, ib;   // yellow = unlocked, bright frame = the next one
            gfx_rect(bx, ry, 40, 16, got ? RGB(120, 95, 20) : RGB(18, 26, 44));
            gfx_frame(bx, ry, 40, 16, got ? RGB(255, 220, 90) : nx ? RGB(120, 190, 255) : RGB(50, 70, 105));
            snprintf(b, sizeof b, "Lv%d", l); gfx_ftext_ink(FA_SMALL, b, &il, &ir, &it, &ib);
            gfx_ftext(FA_SMALL, bx + (40 - (ir - il + 1) + 1) / 2 - il, ry + (16 - (ib - it + 1) + 1) / 2 - it, b, got ? RGB(255, 235, 150) : nx ? RGB(215, 230, 250) : RGB(80, 95, 125));
        }
    }
    detail_head(lx, y + 172, w, "EVOLUTION");
    for (int s = 0; s < MAG_STAGES; s++) {
        int bx = lx + s * 67, by = y + 190, bw = 63, bh = 64, on = lv >= g_mag_evo_lv[s], cur = mag_stage(lv) == s;
        gfx_rect(bx, by, bw, bh, cur ? RGB(28, 52, 104) : RGB(14, 21, 38));
        gfx_frame(bx, by, bw, bh, cur ? RGB(150, 200, 255) : RGB(45, 62, 95));
        snprintf(b, sizeof b, "magc_%s_0", mag_sprite_key(m, g_mag_evo_lv[s], key, sizeof key));
        int id = gfx_sprite_id(b);
        if (id >= 0) {
            gfx_clip(bx + 1, by + 1, bw - 2, 34);
            mag_skin_apply(m);
            gfx_sprite_scaled(id, bx + bw / 2, gfx_sprite_center_y(id, by + 18, 1), 1, 0, on ? 0 : GFX_TEASE);
            gfx_skin_reset(); gfx_clip_reset();
        }
        gfx_ftext_center(FA_SMALL, bx + bw / 2, by + 36, g_mag_forms[g_mags[m].forms[s]].name, on ? RGB(255, 255, 255) : RGB(105, 115, 140));
        snprintf(b, sizeof b, "Lv%d", g_mag_evo_lv[s]);
        gfx_ftext_center(FA_SMALL, bx + bw / 2, by + 48, b, cur ? COL_TIER_YELLOW : on ? RGB(160, 175, 205) : RGB(80, 90, 115));
    }
    detail_head(lx, y + 264, w, "STATS");
    const MagRec *r = &g_save.mag_rec[m]; u32 wv = RGB(235, 240, 250); int c = -1, l = -1, ry = y + 282;
    for (int i = 0; i < NUM_CLASSES; i++) if (r->cls_time[i] && (c < 0 || r->cls_time[i] > r->cls_time[c])) c = i;
    for (int i = 0; i <= NUM_MAG_LOOKS; i++) if (r->look_time[i] && (l < 0 || r->look_time[i] > r->look_time[l])) l = i;
    hms(b, sizeof b, g_save.mag_time[m]);
    detail_row(lx, ry, w, "Time played", b, wv);
    if (r->clears) snprintf(b, sizeof b, "%s (%s clear%s)", num_commas(r->runs), num_commas(r->clears), r->clears == 1 ? "" : "s"); else snprintf(b, sizeof b, "%s", num_commas(r->runs));
    detail_row(lx, ry + 17, w, "Runs", b, wv);
    detail_row(lx, ry + 34, w, "Enemies defeated", num_commas(r->kills), wv);
    detail_row(lx, ry + 51, w, "Photon Blasts cast", num_commas(r->pbs), wv);
    detail_row(lx, ry + 68, w, "Favourite character", c >= 0 ? g_classes[c].name : "-", wv);
    detail_row(lx, ry + 85, w, "Favourite appearance", l > 0 ? g_mag_looks[l - 1].name : l == 0 ? g_mag_forms[mag_form(m, lv)].name : "-", wv);
}

static void draw_mag_menu(void)
{
    title_bar("MAG");
    char buf[80], key[16];
    int eq = g_save.mag_eq % NUM_MAGS;
    for (int m = 0; m < NUM_MAGS; m++) {
        int col = m % 3, row = m / 3, x = 12 + col * 104, y = 52 + row * 196, w = 100, h = 190, on = m == s_mag_sel;
        int lv = mag_level(g_save.mag_exp[m]), pb = mag_pb(m, lv);
        u32 pc = g_pbs[g_mags[m].pb].color;
        gfx_panel(x, y, w, h);
        ui_hot(x, y, w, h, m);
        if (on) { gfx_rect_blend(x + 2, y + 2, w - 4, h - 4, pc, 26); gfx_select_frame(x, y, w, h, s_t); }
        // the selected MAG turns; sprites exist for dirs 0-4, 5-7 are mirrored unless the look is asymmetric
        const char *mk = mag_cur_key(m, lv, key, sizeof key);
        int vd = mag_view_dir(mk), dir = on ? MAG_TURN_DIR_V(vd) : vd, flip;
        // centred between the Lv row and the name block by the front view's box (every turn uses the same anchor)
        int id = mag_big_sprite(mk, dir, &flip);
        MagExt ex = mag_big_extent(mk);   // every facing, so the turning one keeps its place
        int mid = y + 24 + (h - 40 - 24) / 2 - 4;
        int ay0 = mag_center_y(ex, mid, 1), cy = ay0 + (int)(sinf(s_t * 2.6f + m) * 3);
        int shy = MINF(y + h - 46, ay0 + ex.bot + 6);   // shadow just under the MAG, clear of the name block
        gfx_ellipse_blend(x + w / 2, shy, 22, 6, RGB(0, 0, 0), 90);
        gfx_clip(x + 2, y + 2, w - 4, h - 4);
        mag_skin_apply(m);
        if (id >= 0) gfx_sprite_ex(id, x + w / 2, cy, 0, flip);
        else gfx_glow(x + w / 2, cy - 30, 16, pc);
        gfx_skin_reset();
        gfx_clip_reset();
        snprintf(buf, sizeof buf, "Lv%d", lv);
        gfx_text_shadow(x + w - 8 - gfx_text_width(buf), y + 6, buf, lv >= MAG_MAX_LV ? COL_TIER_YELLOW : RGB(230, 235, 245));
        if (m == eq) { gfx_rect(x + 6, y + 6, 18, 17, RGB(40, 140, 80)); gfx_glyph_center(x + 6, y + 6, 18, 17, 'E', RGB(255, 255, 255)); }
        gfx_rect_blend(x + 2, y + h - 40, w - 4, 38, RGB(0, 0, 0), 150);
        gfx_text_center_fit(x + w / 2, y + h - 38, mag_cur_name(m, lv), mag_name_color(lv), w - 8);   // tier by level (CFG_MAG_TIER_LV)
        {   // below Lv10 its own Photon Blast in dim colour: you can see what it will be
            int sp = pb >= 0 ? pb : g_mag_pb_order[m][0];
            gfx_ftext_center(FA_SMALL, x + w / 2, y + h - 18, g_pbs[sp].name, pb >= 0 ? RGB(255, 255, 255) : RGB(130, 135, 150));   // small on every card: Mylla & Youlla fits with 7 px a side
        }
    }
    // details
    int m = s_mag_sel, lv = mag_level(g_save.mag_exp[m]), pb = mag_pb(m, lv), st[NUM_MAG_STATS];
    mag_stats(m, lv, st);
    int x = 330, y = 52, w = 296;
    gfx_window(x, y, w, 392, s_mag_details ? "Details" : m == eq ? "Equipped" : "MAG");
    gfx_text_big(x + 14, y + 26, g_mag_forms[mag_form(m, lv)].name, g_pbs[g_mags[m].pb].color, 2);
    snprintf(buf, sizeof buf, "Lv%d", lv);
    gfx_text_big(x + w - 14 - gfx_text_width(buf) * 2, y + 26, buf, RGB(255, 255, 255), 2);
    if (lv < MAG_MAX_LV) {   // EXP to the next level: the bar alone (the number was redundant, user 2026-12-10)
        u32 a = mag_exp_at(lv), b = mag_exp_at(lv + 1), e = g_save.mag_exp[m];
        gfx_gauge(x + 14, y + 64, w - 28, 6, (float)(e - a) / (float)(b - a), RGB(60, 140, 255));
    } else gfx_gauge(x + 14, y + 64, w - 28, 6, 1, COL_TIER_YELLOW);
    if (s_mag_details) {
        draw_mag_details(x, y, m, lv);
        if (s_mag_sub) mag_sub_draw();
        else gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, mag_sub_count(m) > 1 ? "A:Options|X:MAG info|B:Back" : m == eq ? "X:MAG info|B:Back" : "A:Equip|X:MAG info|B:Back");
        return;
    }
    // Photon Blast: the equipped one (its own until another is chosen), then when the next one comes
    const PBDef *p = &g_pbs[pb >= 0 ? pb : g_mag_pb_order[m][0]];
    gfx_text_shadow(x + 14, y + 80, "Photon Blast", RGB(140, 160, 200));
    gfx_text_shadow(x + 24 + gfx_text_width("Photon Blast"), y + 80, p->name, pb >= 0 ? p->color : RGB(120, 125, 140));
    gfx_text(x + 14, y + 98, p->desc, pb >= 0 ? RGB(210, 220, 235) : RGB(150, 155, 175));   // shown before Lv10 too (user 2026-12-10)
    { int ic = pb_icon(pb >= 0 ? pb : g_mag_pb_order[m][0], 1); if (ic >= 0) gfx_icon(ic, x + w - 35, y + 96, pb >= 0 ? 256 : 110); }
    if (pb < 0) { snprintf(buf, sizeof buf, "Learned at Lv%d", g_mag_pb_lv[0]); gfx_ftext(FA_BODY, x + 14, y + 117, buf, RGB(220, 150, 130)); }
    {
        int next = mag_pb_count(lv);
        if (next >= 1 && next < NUM_PB) {
            snprintf(buf, sizeof buf, "Next Photon Blast: %s at Lv%d", g_pbs[g_mag_pb_order[m][next]].name, g_mag_pb_lv[next]);
            gfx_ftext(FA_BODY, x + 14, y + 117, buf, RGB(150, 170, 200));
        } else if (next >= NUM_PB) gfx_ftext(FA_BODY, x + 14, y + 117, "Knows every Photon Blast", RGB(150, 170, 200));
    }
    // stats and what they do (each point +0.12%): own inset box, smaller Tahoma text
    static const u32 sc[NUM_MAG_STATS] = { RGB(90, 200, 120), RGB(240, 110, 80), RGB(240, 220, 90), RGB(120, 140, 255) };
    int bx = x + 10, bw = w - 20, vw = gfx_ftext_width(FA_SMALL, "888"), fav[2];
    mag_fav_stats(m, fav);   // its two biggest growth stats: named in their colour + "Favourite" (user 2026-12-10)
    gfx_panel_ex(bx, y + 140, bw, 4 * 30 + 16, 235);
    for (int k = 0; k < NUM_MAG_STATS; k++) {
        int ry = y + 150 + k * 30, v = st[k], h = v * 12;
        int isfav = k == fav[0] || k == fav[1];
        gfx_ftext(FA_SMALL, bx + 12, ry, g_mag_stat_names[k], isfav ? sc[k] : RGB(200, 210, 230));
        if (isfav) gfx_ftext(FA_BODY, bx + bw - 12 - gfx_ftext_width(FA_BODY, "Favourite"), ry + 13, "Favourite", sc[k]);
        gfx_gauge(bx + 52, ry + 1, bw - 52 - 12 - vw - 8, 7, v / (MAG_MAX_LV * 0.55f), sc[k]);
        snprintf(buf, sizeof buf, "%d", v);
        gfx_ftext(FA_SMALL, bx + bw - 12 - gfx_ftext_width(FA_SMALL, buf), ry, buf, RGB(255, 255, 255));
        switch (k) {
        case MS_DEF: pct_text(buf, sizeof buf, "-", h, " damage taken"); break;
        case MS_POW: pct_text(buf, sizeof buf, "+", h, " melee damage"); break;
        case MS_DEX: { char c2[24]; pct_text(c2, sizeof c2, ", +", v * 5, " crit"); pct_text(buf, sizeof buf, "+", h, " gun dmg"); strncat(buf, c2, sizeof buf - strlen(buf) - 1); break; }
        default: pct_text(buf, sizeof buf, "+", h, " tech/trap dmg"); break;
        }
        gfx_ftext(FA_BODY, bx + 20, ry + 13, buf, RGB(170, 180, 200));
    }
    // run options its level unlocks (the evolutions are on the Details page), the next one centred under them: five lines
    // 21 apart, the same gap above and below them (user 2026-12-24)
    for (int u = 0; u < NUM_UNL; u++) {
        int ry = y + 287 + u * 21, n = mag_unlock(m, lv, u);
        gfx_ftext(FA_BODY, x + 24, ry, g_unl_names[u], n ? RGB(225, 232, 245) : RGB(130, 140, 165));
        for (int k = 0; k < UNL_MAX && mag_unlock_lv(m, u, k); k++) {
            gfx_rect(x + 128 + k * 14, ry + 1, 10, 10, k < n ? RGB(255, 220, 90) : RGB(30, 40, 60)); gfx_frame(x + 128 + k * 14, ry + 1, 10, 10, RGB(60, 100, 150));
        }
        if (u == UNL_SKIP) snprintf(buf, sizeof buf, n ? "Unlocked" : "-"); else snprintf(buf, sizeof buf, n ? "%d per run" : "-", n);
        gfx_ftext(FA_BODY, x + w - 14 - gfx_ftext_width(FA_BODY, buf), ry, buf, n ? RGB(150, 230, 170) : RGB(110, 120, 145));
    }
    mag_next_text(m, lv, buf, sizeof buf);
    gfx_ftext(FA_BODY, x + (w - gfx_ftext_width(FA_BODY, buf)) / 2, y + 287 + NUM_UNL * 21, buf, RGB(150, 170, 200));
    if (s_mag_sub) mag_sub_draw();
    else gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, mag_sub_count(m) > 1 ? "A:Options|X:Details|B:Back" : m == eq ? "X:Details|B:Back" : "A:Equip|X:Details|B:Back");
}

// ------------------------------------------------------------------ cosmetics (draw)
static void mag_sub_draw(void)
{
    static const char *lbl[4] = { "Change appearance", "Change color", "Equip", "Photon Blast" };
    int it[4], n = mag_sub_items(s_mag_sel, it);
    int col = s_mag_sel % 3, row = s_mag_sel / 3, x = 12 + col * 104 + 8, w = 196, h = 30 + n * 30;
    int y = 52 + row * 196 + 40;
    if (x + w > 326) x = 326 - w;
    gfx_window(x, y, w, h, "MAG");
    for (int i = 0; i < n; i++) {
        int ry = y + 28 + i * 30, on = i == s_mag_sub_sel;
        if (on) gfx_cursor(x + 8, ry - 4, w - 16, 26, s_t);
        ui_hot(x + 8, ry - 4, w - 16, 26, 200 + i);
        int eqd = it[i] == 2 && g_save.mag_eq == s_mag_sel;
        gfx_text_shadow(x + 18, ry, eqd ? "Equipped" : lbl[it[i]], eqd ? RGB(130, 140, 160) : on ? RGB(255, 255, 255) : RGB(190, 200, 220));
    }
    gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "A:Select|B:Back");
}
// Photon Blast menu: the MAG's six blasts in the order it learns them (left), the highlighted one in full (right)
#define PBD_FONT FA_MENU   // Photon Blast menu description: font and line pitch
#define PBD_PITCH 27
static void draw_pbmenu(void)
{
    int m = s_mag_sel, lv = mag_level(g_save.mag_exp[m]), eq = mag_pb(m, lv);
    char buf[80];
    title_bar("Photon Blast");
    int lx = 20, ly = 52, lw = 272, lh = 352;
    gfx_window(lx, ly, lw, lh, mag_cur_name(m, lv));
    for (int k = 0; k < NUM_PB; k++) {
        int pb = g_mag_pb_order[m][k], known = mag_pb_known(m, lv, pb), on = k == s_pick;
        int ry = ly + 32 + k * 52;
        if (on) gfx_cursor(lx + 8, ry, lw - 16, 38, s_t);
        ui_hot(lx + 8, ry, lw - 16, 38, k);
        u32 pc = g_pbs[pb].color;
        { int ic = pb_icon(pb, 1); if (ic >= 0) gfx_icon(ic, lx + 32, ry + 19, known ? 256 : 70); else gfx_glow(lx + 30, ry + 19, 11, known ? pc : RGB(60, 64, 80)); }
        gfx_text_shadow(lx + 60, ry + 4, g_pbs[pb].name, known ? RGB(255, 255, 255) : RGB(100, 105, 125));
        gfx_ftext(FA_SMALL, lx + 60, ry + 21, g_pbs[pb].desc, known ? RGB(190, 200, 220) : RGB(90, 95, 115));
        if (pb == eq) {   // equipped: the same green E badge as the MAG grid
            gfx_rect(lx + lw - 36, ry + 10, 18, 17, RGB(40, 140, 80)); gfx_glyph_center(lx + lw - 36, ry + 10, 18, 17, 'E', RGB(255, 255, 255));
        } else if (!known) {
            snprintf(buf, sizeof buf, "Lv%d", g_mag_pb_lv[k]);
            gfx_text(lx + lw - 18 - gfx_text_width(buf), ry + 4, buf, RGB(220, 150, 130));   // on the name line: the description runs under it
        }
    }
    // the highlighted blast
    int pb = g_mag_pb_order[m][s_pick % NUM_PB], known = mag_pb_known(m, lv, pb);
    int dx = 304, dy = 52, dw = 316;
    gfx_window(dx, dy, dw, lh, "Details");
    gfx_text_big(dx + 16, dy + 30, g_pbs[pb].name, known ? RGB(255, 255, 255) : RGB(120, 125, 140), 2);
    { int ic = pb_icon(pb, 1); if (ic >= 0) gfx_icon(ic, dx + dw - 38, dy + 48, known ? 256 : 110); }
    if (pb == eq) snprintf(buf, sizeof buf, "Equipped");
    else if (known) snprintf(buf, sizeof buf, "Learned at Lv%d", g_mag_pb_lv[s_pick % NUM_PB]);
    else snprintf(buf, sizeof buf, "Learned at Lv%d  (now Lv%d)", g_mag_pb_lv[s_pick % NUM_PB], lv);
    gfx_text(dx + 16, dy + 64, buf, pb == eq ? RGB(120, 230, 150) : known ? RGB(170, 180, 200) : RGB(220, 150, 130));
    {   // charge speed: a bar, nearly full for the fast blasts, a fifth for the slowest (user 2026-12-10)
        float k = MINF(1, g_pbs[pb].charge / CFG_PB_CHARGE_BAR_FULL);
        const char *word = k >= 0.75f ? "Fast" : k >= 0.35f ? "Slow" : "Very slow";
        gfx_ftext(FA_SMALL, dx + 16, dy + 90, "Charge speed", RGB(170, 185, 210));
        gfx_ftext(FA_SMALL, dx + dw - 16 - gfx_ftext_width(FA_SMALL, word), dy + 90, word, known ? RGB(255, 255, 255) : RGB(130, 135, 150));
        gfx_gauge(dx + 16, dy + 106, dw - 32, 7, k, known ? g_pbs[pb].color : RGB(110, 115, 135));
    }
    int bh = lh - 30 - 124 - 12;   // the box runs down to the "Next" line
    gfx_panel_ex(dx + 10, dy + 124, dw - 20, bh, 235);
    {   // the description, word-wrapped to the box in the big menu font (user 2026-12-10: fills at least half the box)
        char full[320];   // damaging blasts: + how they scale (0.9.31, user 2026-12-18)
        if (pb <= PB_PILLA) snprintf(full, sizeof full, "%s Damage x%s at this MAG level, +%d%% per player level in a run.", g_pb_detail[pb],
                                     dec_text(pb_scale(lv, 1), 2, 0), (int)(CFG_PB_DMG_PLAYER_LV * 100 + 0.5f));
        else snprintf(full, sizeof full, "%s", g_pb_detail[pb]);
        const char *s = full; int row = 0, maxw = dw - 20 - 24;
        while (*s && 12 + (row + 1) * PBD_PITCH <= bh) {
            int n = 0, fit = 0;
            for (;;) {   // take words while the line still fits
                int e = n; while (s[e] && s[e] != ' ') e++;
                snprintf(buf, sizeof buf, "%.*s", e, s);
                if (fit && gfx_ftext_width(PBD_FONT, buf) > maxw) break;
                fit = e; n = e;
                if (!s[e]) break;
                n = e + 1;
            }
            snprintf(buf, sizeof buf, "%.*s", fit, s);
            gfx_ftext(PBD_FONT, dx + 22, dy + 134 + row * PBD_PITCH, buf, known ? RGB(225, 232, 245) : RGB(140, 145, 165));
            row++; s += fit; while (*s == ' ') s++;
        }
    }
    {   // when the next one comes
        int next = mag_pb_count(lv);
        if (next < NUM_PB) snprintf(buf, sizeof buf, "Next: %s at Lv%d", g_pbs[g_mag_pb_order[m][next]].name, g_mag_pb_lv[next]);
        else snprintf(buf, sizeof buf, "All Photon Blasts learned");
        gfx_text(dx + 16, dy + lh - 30, buf, RGB(150, 170, 200));
    }
    gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, known && pb != eq ? "A:Equip|B:Back" : "B:Back");
}
// big preview windows (colors, MAG look/color): "LOCKED" and the unlock hint right under it (offsets from the window top)
#define LOCK_Y 40
#define LOCK_HINT_Y 58
static void mmss(char *b, int n, u32 secs) { snprintf(b, n, "%u:%02u", (unsigned)(secs / 60), (unsigned)(secs % 60)); }
// a big turning preview (2x) inside a window; locked = darkened + faded (GFX_TEASE)
// fy = sprite anchor, shy = shadow y (feet for characters; just under the box for floating MAGs)
static void big_preview(int id_base_fmt_is_player, const char *fmt_a, const char *fmt_b, int cx, int fy, int shy, int locked, int scale)
{
    char nm[40];
    // player sprites exist for all 8 facings; MAGs 0-4 (5-7 = 3/2/1 mirrored), all 8 when the look is asymmetric
    int dir = id_base_fmt_is_player ? s_preview_dir : MAG_TURN_DIR_V(s_pick_view), flip = !id_base_fmt_is_player && dir > 4, sd = flip ? 8 - dir : dir;
    if (flip && fmt_b) { snprintf(nm, sizeof nm, fmt_b, dir); if (gfx_sprite_id(nm) >= 0) { flip = 0; sd = dir; } }
    int id = -1;
    if (fmt_a) { snprintf(nm, sizeof nm, fmt_a, sd, (int)(s_t * 11) % 8); id = gfx_sprite_id(nm); }
    if (id < 0 && fmt_b) { snprintf(nm, sizeof nm, fmt_b, sd); id = gfx_sprite_id(nm); }
    gfx_ellipse_blend(cx, shy, 20 * scale, 6 * scale, RGB(0, 0, 0), 110);
    if (id_base_fmt_is_player && s_bp_cls >= 0 && id >= 0) player_draw(s_bp_cls, s_bp_app, id, cx, fy, scale, flip, 0, locked ? GFX_TEASE : 0);
    else gfx_sprite_scaled(id, cx, fy, scale, flip, locked ? GFX_TEASE : 0);
}
static void arrows(int x, int y, int w, int h)
{
    int pulse = (int)(s_t * 3) & 1;
    u32 c = pulse ? RGB(255, 230, 120) : RGB(200, 170, 80);
    int cy = y + h / 2;
    gfx_tri(x + 6, cy, x + 18, cy - 10, x + 18, cy + 10, c);
    gfx_tri(x + w - 6, cy, x + w - 18, cy - 10, x + w - 18, cy + 10, c);
    ui_hot(x, y, 28, h, HOT_PREV); ui_hot(x + w - 28, y, 28, h, HOT_NEXT);
}
// Meseta unlock: "or 212 Meseta  (you have 1500)" under the LOCKED lines (red when you can't afford it), and the
// "Y:Unlock" / "Y:Confirm" prompt appended to pr (the cost is on the buy line; with it the Appearances bar ran off screen)
// big = the MAG color screen's PSO text font (its LOCKED lines use it; the small font there was easy to miss)
static void buy_line(int cx, int y, u32 cost, int big)
{
    char b[64]; snprintf(b, sizeof b, "or %u Meseta  (you have %u)", (unsigned)cost, (unsigned)g_save.meseta);
    u32 col = g_save.meseta >= cost ? RGB(255, 230, 120) : RGB(240, 140, 120);
    if (big) gfx_text_center(cx, y, b, col); else gfx_ftext_center(FA_BODY, cx, y, b, col);
}
static void buy_prompt(char *pr, int n, int key, u32 cost)
{
    (void)cost;
    char b[24]; snprintf(b, sizeof b, "Y:%s|", s_buy_key == key ? "Confirm" : "Unlock");
    strncat(pr, b, n - strlen(pr) - 1);
}
static void draw_color(void)
{
    int cls = s_sel; const ClassDef *c = &g_classes[cls];
    char buf[96], nm[24], fa[16], fb[16];
    snprintf(buf, sizeof buf, "%s: appearances", c->name);
    title_bar(buf);
    int rows[NUM_COS], nr = app_rows(cls, rows), lock = 0;
    for (int r = 0; r < nr; r++) lock |= !cos_unlocked(cls, rows[r], s_capp.v[rows[r]]);
    // left: the turning preview (2x), right: one row per option kind
    int x = 40, y = 52, w = 560, h = 384, pw = 230, pcx = x + pw / 2 + 4;
    gfx_window(x, y, w, h, c->race);
    snprintf(fa, sizeof fa, "plbig_%c_%%d_%%d", c->model); snprintf(fb, sizeof fb, "plbig_%c_%%d", c->model);
    gfx_clip(x + 4, y + 26, pw, h - 60);
    s_bp_cls = cls; s_bp_app = &s_capp;
    big_preview(1, fa, fb, pcx, y + 262, y + 262, lock, 2);
    s_bp_cls = -1; s_bp_app = NULL;
    gfx_clip_reset();
    if (lock) {   // LOCKED, and what unlocks the highlighted option (the other locked rows say LOCKED on their own)
        gfx_text_center(pcx, y + LOCK_Y, "LOCKED", RGB(255, 120, 110));
        int t = rows[s_col_row % nr];
        if (!cos_unlocked(cls, t, s_capp.v[t])) {
            char tm[16]; mmss(tm, sizeof tm, cos_unlock_wait(cls, t, s_capp.v[t]));
            snprintf(buf, sizeof buf, "%s: play %s more", cos_kind(cls, t), tm);
            gfx_ftext_center(FA_BODY, pcx, y + 276, buf, RGB(220, 150, 130));
            buy_line(pcx, y + 296, cos_buy_cost(cls, t), 0);
        }
    }
    int rx = x + pw + 14, rw = w - pw - 30, rh = 50, ry0 = y + 36 + (5 - nr) * rh / 2;
    for (int r = 0; r < nr; r++) {
        int t = rows[r], ry = ry0 + r * (rh + 4), on = r == s_col_row, cur = s_capp.v[t], n = cos_count(cls, t);
        int lk = !cos_unlocked(cls, t, cur), got = 0;
        for (int i = 0; i < n; i++) got += cos_unlocked(cls, t, i);
        gfx_rect_blend(rx, ry, rw, rh, on ? RGB(40, 70, 120) : RGB(0, 0, 0), on ? 170 : 110);
        if (on) { gfx_select_frame(rx, ry, rw, rh, s_t); arrows(rx, ry, rw, rh); }
        ui_hot(rx + 30, ry, rw - 60, rh, 210 + r);
        gfx_ftext(FA_SMALL, rx + 32, ry + 6, cos_kind(cls, t), RGB(150, 175, 215));
        snprintf(buf, sizeof buf, "%d/%d", cur + 1, n);
        gfx_ftext(FA_SMALL, rx + rw - 32 - gfx_ftext_width(FA_SMALL, buf), ry + 6, buf, RGB(170, 185, 210));
        cos_name(cls, t, cur, nm, sizeof nm);
        if (t == COS_TONE && cur == cos_default(t)) snprintf(nm + strlen(nm), sizeof nm - strlen(nm), " (default)");
        gfx_text_shadow(rx + 32, ry + 24, nm, lk ? RGB(150, 120, 120) : RGB(255, 255, 255));
        if (lk) gfx_ftext(FA_SMALL, rx + rw - 32 - gfx_ftext_width(FA_SMALL, "LOCKED"), ry + 28, "LOCKED", RGB(255, 120, 110));
        else { snprintf(buf, sizeof buf, "%d unlocked", got); gfx_ftext(FA_SMALL, rx + rw - 32 - gfx_ftext_width(FA_SMALL, buf), ry + 28, buf, RGB(120, 150, 190)); }
    }
    {   // the highlighted kind's own clock: progress to its next unlock
        int t = rows[s_col_row % nr], nx = cos_next_of(cls, t), py = y + h - 28, n = cos_count(cls, t), got = 0;
        for (int i = 0; i < n; i++) got += cos_unlocked(cls, t, i);
        char kind[24]; snprintf(kind, sizeof kind, "%s", cos_kind(cls, t)); kind[0] = (char)tolower(kind[0]);
        if (nx >= 0) {
            u32 per = cos_period(t), left = cos_unlock_wait(cls, t, nx);
            char tm[16]; mmss(tm, sizeof tm, left);
            snprintf(buf, sizeof buf, "Next %s in %s of play  (%d/%d unlocked)", kind, tm, got, n);
            gfx_gauge(x + 16, py + 18, w - 32, 4, left >= per ? 0.0f : 1.0f - (float)left / per, RGB(120, 200, 255));
        } else snprintf(buf, sizeof buf, "All %d %s options unlocked", n, kind);
        gfx_ftext_center(FA_BODY, x + w / 2, py, buf, RGB(170, 190, 220));
    }
    {   // Y unlocks the highlighted row's option with meseta when it's locked
        int t = rows[s_col_row % nr], v = s_capp.v[t];
        char pr[160] = "A:Keep|";
        if (!cos_unlocked(cls, t, v)) buy_prompt(pr, sizeof pr, t * 64 + v, cos_buy_cost(cls, t));
        strncat(pr, "Up/Down:Option|Left/Right:Preview|B:Cancel", sizeof pr - strlen(pr) - 1);
        gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, pr);
    }
}
static void draw_pick(void)
{
    int m = s_mag_sel, lv = mag_level(g_save.mag_exp[m]), looks = s_mode == M_MAGLOOK;
    char buf[96], key[16], fa[40];
    title_bar(looks ? "MAG: change appearance" : "MAG: color");
    int x = 70, y = 52, w = 500, h = 384;
    // colors: the look being colored (a cosmetic look over the form, e.g. Elenor); appearance: the MAG whose look changes
    gfx_window(x, y, w, h, looks ? g_mag_forms[mag_form(m, lv)].name : mag_cur_name(m, lv));
    const char *k, *name; int locked, lk = looks ? look_at(s_pick) : 0;
    if (looks) {
        if (lk == 0) { k = mag_sprite_key(m, lv, key, sizeof key); name = g_mag_forms[mag_form(m, lv)].name; locked = 0; }
        else { k = g_mag_looks[lk - 1].key; name = g_mag_looks[lk - 1].name; locked = !look_unlocked(lk - 1); }
    } else { k = mag_cur_key(m, lv, key, sizeof key); name = g_mag_color_names[mag_color_at(m, s_pick)]; locked = !mag_color_unlocked(m, s_pick); }
    snprintf(fa, sizeof fa, "magbig_%s_%%d", k);
    // 2x when every facing fits the preview area at 2x (the turn shows them all; a pair seen from the side is tall):
    // y+32 .. y+250, shadow under it, centred on the extent of all facings. A locked look is dark (GFX_TEASE), so the
    // LOCKED lines may sit over its top.
    MagExt ex = mag_big_extent(k);
    int sc = ex.top + ex.bot && (ex.top + ex.bot) * 2 <= 212 && ex.w * 2 <= 480 ? 2 : 1;
    int mid = y + (32 + 250) / 2;
    int fy = mag_center_y(ex, mid, sc);
    int shy = MINF(y + 256, fy + ex.bot * sc + 6);
    gfx_clip(x + 4, y + 26, w - 8, 236);
    gfx_skin(looks ? mag_color(m) : mag_color_at(m, s_pick), 0);
    s_pick_view = mag_view_dir(k);
    big_preview(0, NULL, fa, x + w / 2, fy - (int)(sinf(s_t * 2.6f) * 4), shy, locked, sc);
    gfx_skin_reset();
    gfx_clip_reset();
    if (locked) {   // LOCKED, and right under it what unlocks it
        gfx_text_center(x + w / 2, y + LOCK_Y, "LOCKED", RGB(255, 120, 110));
        buf[0] = 0;
        if (looks) {
            for (int c = 0; c < NUM_MAG_CELLS; c++) if (g_mag_cells[c].look == lk - 1 || g_mag_cells[c].look2 == lk - 1)
                snprintf(buf, sizeof buf, "Find %s in a grey crate", g_mag_cells[c].name);
        } else {
            char t[16]; mmss(t, sizeof t, mag_color_wait(m, s_pick));
            snprintf(buf, sizeof buf, "Equip this MAG for %s more", t);
        }
        if (buf[0]) gfx_text_center(x + w / 2, y + LOCK_HINT_Y, buf, RGB(220, 150, 130));
        if (!looks) buy_line(x + w / 2, y + LOCK_HINT_Y + 20, mag_color_cost(m), 1);
    }
    int ry = y + 268;
    gfx_rect_blend(x + 16, ry - 4, w - 32, 34, RGB(40, 70, 120), 170);
    gfx_select_frame(x + 16, ry - 4, w - 32, 34, s_t); arrows(x + 16, ry - 4, w - 32, 34);
    snprintf(buf, sizeof buf, looks && lk == 0 ? "%s (evolution form)" : "%s", name);
    gfx_text_shadow(x + 50, ry + 6, buf, locked ? RGB(150, 120, 120) : RGB(255, 255, 255));
    snprintf(buf, sizeof buf, "%d/%d", s_pick + 1, looks ? NUM_MAG_LOOKS + 1 : NUM_MAG_COLORS);
    gfx_text_shadow(x + w - 50 - gfx_text_width(buf), ry + 6, buf, RGB(170, 185, 210));
    if (looks) {
        int found = 0; for (int l = 0; l < NUM_MAG_LOOKS; l++) found += look_unlocked(l);
        if (lk && !locked && !mag_look_varies(k)) gfx_text(x + 50, ry + 40, "This look keeps its own colors", RGB(150, 170, 200));
        snprintf(buf, sizeof buf, "%d/%d MAG cells found!", found, NUM_MAG_LOOKS);
        gfx_text_center(x + w / 2, y + h - 26, buf, RGB(170, 190, 220));
    } else {
        int n = mag_colors_unlocked(m), nx = mag_color_next(m);
        if (nx >= 0) {
            char t[16]; mmss(t, sizeof t, mag_color_wait(m, nx));
            snprintf(buf, sizeof buf, "Next color in %s with this MAG equipped  (%d/%d)", t, n, NUM_MAG_COLORS);
        } else snprintf(buf, sizeof buf, "All %d colors unlocked", NUM_MAG_COLORS);
        gfx_text_center(x + w / 2, y + h - 26, buf, RGB(170, 190, 220));
    }
    {   // Y unlocks a locked color with meseta (MAG looks only come from cells)
        char pr[160] = "A:Keep|";
        if (!looks && locked) buy_prompt(pr, sizeof pr, 1000 + m * 32 + s_pick, mag_color_cost(m));
        strncat(pr, "Left/Right:Preview|B:Back", sizeof pr - strlen(pr) - 1);
        gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, pr);
    }
}

// main menu: seconds since the highlighted entry changed (the entry slides in a little)
static float s_hub_t0; static int s_hub_last = -1;
static float hub_since(void)
{
    // s_t restarts at 0 whenever a screen opens (go): a start time left over from an earlier visit lay in the
    // "future" and the text began far to the left (even off screen) before sliding in. Restart the slide then.
    if (s_hub_sel != s_hub_last || s_hub_t0 > s_t) { s_hub_last = s_hub_sel; s_hub_t0 = s_t; }
    return s_t - s_hub_t0;
}

// main menu info card (right side, above the planet): what the highlighted entry holds right now
static void card_row(int x, int y, int w, const char *k, const char *v, u32 vc)
{
    gfx_text_shadow(x, y, k, RGB(140, 160, 200));
    gfx_text_shadow(x + w - gfx_text_width(v), y, v, vc);
}
static void hub_card(int sel)
{
    static const char *titles[HUB_ITEMS] = { "Forest", "Equipped MAG", "Materials", "Recipe Book", "Hunter's License", "Options", "Pioneer 2" };
    int x = 348, y = 64, w = 256, h = 176, ix = x + 16, iw = w - 32;
    char buf[64], key[16], nm[32];
    const AreaDef *la = &g_areas[g_save.last_area < NUM_AREAS && level_open(g_save.last_area) ? g_save.last_area : 0];   // the stage played last
    gfx_window(x, y, w, h, sel ? titles[sel] : la->name);
    int cy = y + 34;
    switch (sel) {
    case 0: {
        int clears = 0, all = NUM_CLASSES * NUM_DIFF;
        for (int a = 0; a < NUM_AREAS; a++) for (int c = 0; c < NUM_CLASSES; c++) for (int d = 0; d < NUM_DIFF; d++) clears += (*save_cleared(a, c) >> d) & 1;
        all *= NUM_AREAS;
        gfx_ftext(FA_BODY, ix, cy, "Survive until the boss portal opens,", RGB(225, 232, 245));
        snprintf(buf, sizeof buf, "then go in and defeat %s%s.", la->boss == E_DRAGON ? "the " : "", g_enemies[la->boss].name);
        gfx_ftext(FA_BODY, ix, cy + 18, buf, RGB(225, 232, 245));
        card_row(ix, cy + 46, iw, "Last class", g_classes[s_cfg.cls].name, g_classes[s_cfg.cls].color);
        card_row(ix, cy + 66, iw, "Section ID", g_secids[s_cfg.secid].name, g_secids[s_cfg.secid].color);
        snprintf(buf, sizeof buf, "%d / %d", clears, all);
        card_row(ix, cy + 86, iw, "Clears", buf, clears >= all ? COL_TIER_YELLOW : RGB(230, 235, 245));
        break; }
    case 1: {
        int m = g_save.mag_eq % NUM_MAGS, lv = mag_level(g_save.mag_exp[m]), pb = mag_pb(m, lv);
        const char *mk = mag_cur_key(m, lv, key, sizeof key);
        snprintf(nm, sizeof nm, "magbig_%s_%d", mk, mag_view_dir(mk));
        // centred in the card's left cell by the sprite box (the anchor sits far below a floating MAG)
        int id = gfx_sprite_id(nm), bw = 0, bh = 0, mid = y + (26 + h) / 2;
        gfx_sprite_size(id, &bw, &bh);
        int my = gfx_sprite_center_y(id, mid, 1) + (int)(sinf(s_t * 2.6f) * 3);
        gfx_ellipse_blend(ix + 46, MINF(y + h - 10, mid + bh / 2 + 8), 22, 6, RGB(0, 0, 0), 90);
        gfx_clip(x + 4, y + 26, 100, h - 30);
        mag_skin_apply(m);
        if (id >= 0) gfx_sprite(id, ix + 46, my, 0); else gfx_glow(ix + 46, my - 30, 16, g_pbs[g_mags[m].pb].color);
        gfx_skin_reset();
        gfx_clip_reset();
        int tx = ix + 100;
        gfx_ftext(FA_SMALL, tx, cy + 4, mag_cur_name(m, lv), mag_name_color(lv));
        snprintf(buf, sizeof buf, "Lv %d", lv);
        gfx_text_shadow(tx, cy + 22, buf, lv >= MAG_MAX_LV ? COL_TIER_YELLOW : RGB(230, 235, 245));
        gfx_text_shadow(tx, cy + 46, "Photon Blast", RGB(140, 160, 200));
        {   // PSO's blast hex + its name (below Lv10: its own, dimmed)
            int sp = pb >= 0 ? pb : g_mag_pb_order[m][0], ic = pb_icon(sp, 0);
            if (ic >= 0) gfx_icon(ic, tx + 13, cy + 71, pb >= 0 ? 256 : 110);
            gfx_text_shadow(tx + 30, cy + 64, g_pbs[sp].name, pb >= 0 ? RGB(255, 255, 255) : RGB(130, 135, 150));
        }
        break; }
    case 2: {
        int used = 0, all = 0;
        for (int c = 0; c < NUM_CLASSES; c++) { int a; used += mats_used(c, &a); all += a; }
        snprintf(buf, sizeof buf, "%u", (unsigned)g_save.meseta);
        card_row(ix, cy + 6, iw, "Meseta", buf, RGB(255, 230, 120));
        snprintf(buf, sizeof buf, "%d / %d", used, all);
        card_row(ix, cy + 30, iw, "Used (all)", buf, used >= all ? COL_TIER_YELLOW : RGB(230, 235, 245));
        gfx_ftext(FA_BODY, ix, cy + 64, "Each character has its own.", RGB(200, 210, 230));
        gfx_ftext(FA_BODY, ix, cy + 82, "Some unlock class items.", RGB(200, 210, 230));
        break; }
    case 3: {
        int made = 0, known = 0;
        for (int i = 0; i < g_nrecipes; i++) { made += recipe_made(&g_recipes[i]); known += recipe_known(&g_recipes[i], -1); }
        snprintf(buf, sizeof buf, "%d / %d", book_revealed_count(), g_nrecipes);
        card_row(ix, cy + 6, iw, "Revealed", buf, book_revealed_count() >= g_nrecipes ? COL_TIER_YELLOW : RGB(230, 235, 245));
        snprintf(buf, sizeof buf, "%d", made); card_row(ix, cy + 30, iw, "Made", buf, RGB(230, 235, 245));
        snprintf(buf, sizeof buf, "%d", known - book_revealed_count()); card_row(ix, cy + 54, iw, "Partly known", buf, RGB(230, 235, 245));
        gfx_ftext(FA_BODY, ix, cy + 88, "Evolutions and combos you", RGB(200, 210, 230));
        gfx_ftext(FA_BODY, ix, cy + 106, "have found, for every class.", RGB(200, 210, 230));
        break; }
    case 4:
        snprintf(buf, sizeof buf, "%u", (unsigned)g_save.runs); card_row(ix, cy + 6, iw, "Runs", buf, RGB(230, 235, 245));
        snprintf(buf, sizeof buf, "%u", (unsigned)g_save.total_kills); card_row(ix, cy + 30, iw, "Total kills", buf, RGB(230, 235, 245));
        snprintf(buf, sizeof buf, "%02u:%02u", (unsigned)g_save.best_time / 60, (unsigned)g_save.best_time % 60);
        card_row(ix, cy + 54, iw, "Best time", buf, RGB(230, 235, 245));
        break;
    case 5:
        snprintf(buf, sizeof buf, "%d", audio_music_level()); card_row(ix, cy + 6, iw, "Music", buf, RGB(230, 235, 245));
        snprintf(buf, sizeof buf, "%d", audio_sfx_level()); card_row(ix, cy + 30, iw, "Sound effects", buf, RGB(230, 235, 245));
        card_row(ix, cy + 54, iw, "Auto cast PB", opt_on(OPT_AUTOPB) ? "On" : "Off", opt_on(OPT_AUTOPB) ? RGB(150, 255, 170) : RGB(200, 200, 210));
        break;
    default:
        gfx_ftext(FA_BODY, ix, cy + 8, "The Hunter's Guild will", RGB(225, 232, 245));
        gfx_ftext(FA_BODY, ix, cy + 26, "keep your progress safe.", RGB(225, 232, 245));
        break;
    }
}

// ------------------------------------------------------------------ Records menu + run summaries (2026-12-13)
// Records: four tabs (Overview, Characters, Arsenal, Run History), a class filter (All / one character).
// Results: three tabs (Damage, Run stats, Records); Run History opens an old run with the first two.
enum { RT_OVERVIEW, RT_CHARS, RT_ARSENAL, RT_HISTORY, NUM_RTABS };
static ClassRec s_prev_rec;             // the character's records before this run (results > Records)
static u32 s_prev_kills, s_prev_time, s_prev_meseta, s_prev_dmg;
#define ARS_ROWS 12
static const char *const s_kind_names[] = { "All", "Melee", "Guns", "Techniques", "Traps", "Gear", "Combos" };
#define NUM_KFILT 7
static const char *const s_isort_names[] = { "Damage", "Kills", "Runs held", "Best run", "Name" };
#define NUM_ISORT 5
static const char *const s_csort_names[] = { "Runs", "Clears", "Kills", "Damage", "Best DPS", "Play time" };
#define NUM_CSORT 6
static const char *const s_stage_short[NUM_LEVELS] = { "Forest", "Cave", "Mine", "Ruins" };
static const char *const s_diff_short[NUM_DIFF] = { "N", "H", "VH", "U" };

static void sat_add(u32 *a, u32 b) { *a = *a + b < *a ? 0xFFFFFFFFu : *a + b; }
static void sat_add16(u16 *a, u32 b) { u32 v = *a + b; *a = (u16)(v > 65535 ? 65535 : v); }
// 1234 -> "1,234"; 1234567 -> "1.23M"; 1234567890 -> "1.23B" (tight columns)
static const char *num_short(double v)
{
    static char out[6][16]; static int k; k = (k + 1) % 6;
    if (v < 100000) snprintf(out[k], 16, "%s", num_commas((u32)(v + 0.5)));
    else if (v < 999500) snprintf(out[k], 16, "%dk", (int)(v / 1e3 + 0.5));
    else if (v < 999.995e6) snprintf(out[k], 16, "%sM", dec_text((float)(v / 1e6), 2, 0));   // (dec_text: the Xbox's printf shows nothing for %f)
    else snprintf(out[k], 16, "%sB", dec_text((float)(v / 1e9), 2, 0));
    return out[k];
}
static const char *tstr(u32 secs) { static char b[4][16]; static int k; k = (k + 1) & 3; hms(b[k], 16, secs); return b[k]; }
static const char *hit_item_name(int it) { return it == 255 ? "Photon Blast" : it < NUM_ITEMS ? g_items[it].name : "-"; }

// before a run's records are written: what the character had (results > Records compares with it)
static void records_snapshot(int c)
{
    s_prev_rec = g_save.crec[c];
    s_prev_kills = g_save.rec_kills[c]; s_prev_time = g_save.rec_time[c]; s_prev_meseta = g_save.rec_meseta[c]; s_prev_dmg = g_save.rec_dmg[c];
}
// the death counter of enemy e for character c: E_* 0..31 in ClassRec.deaths_by, 32..63 in SaveData.deaths_by2 (RSGD)
static u16 *deaths_slot(int c, int e) { return e < 32 ? &g_save.crec[c].deaths_by[e] : &g_save.deaths_by2[c][e - 32]; }
// deaths by enemy e: one character, or all of them (cls < 0)
static u32 deaths_by(int cls, int e)
{
    if (cls >= 0) return *deaths_slot(cls % NUM_CLASSES, e);
    u32 n = 0; for (int c = 0; c < NUM_CLASSES; c++) n += *deaths_slot(c, e);
    return n;
}
// after a run: lifetime stats of the character + the run into the history (newest first)
static void records_apply(const RunResult *r)
{
    int c = r->cls % NUM_CLASSES; ClassRec *k = &g_save.crec[c]; const RunSummary *u = &r->sum;
    if (u->result == RUN_CLEARED) k->clears++; else if (u->result == RUN_QUIT) k->quits++;
    if (u->died) { k->deaths++; if (u->death_enemy >= 1 && u->death_enemy <= NUM_KILLERS) sat_add16(deaths_slot(c, u->death_enemy - 1), 1); }
    sat_add(&k->kills, u->kills); sat_add(&k->dmg_k, u->dmg_total / 1000); sat_add(&k->meseta, u->meseta);
    sat_add(&k->bosses, u->bosses); sat_add(&k->redboxes, u->redboxes); sat_add(&k->pbs, u->pb_casts);
    sat_add(&k->levels, u->level > 1 ? u->level - 1 : 0); if (u->level > k->best_level) k->best_level = u->level;
    sat_add(&k->taken, u->dmg_taken); sat_add(&k->healed, u->healed); sat_add(&k->distance, u->distance);
    u32 dps = u->time >= 30 ? u->dmg_total / u->time : 0;   // very short runs don't count (a lucky first second)
    if (dps > k->best_dps) k->best_dps = dps;
    if (u->best_hit > k->best_hit) { k->best_hit = u->best_hit; k->best_hit_item = u->best_hit_item; }
    if (u->boss_time && u->area < NUM_LEVELS && u->diff < NUM_DIFF) { u16 *f = &k->fastest[u->area][u->diff]; if (!*f || u->boss_time < *f) *f = u->boss_time; }
    if (u->area < NUM_LEVELS && u->diff < NUM_DIFF) { u16 *l = &g_save.rec_longest[c][u->area][u->diff]; if (u->time > *l) *l = u->time; }
    for (int i = 0; i < NUM_ITEMS; i++) {
        if (r->item_held[i]) sat_add16(&k->item_picks[i], 1);
        sat_add16(&k->item_evos[i], r->item_evo[i]);
        sat_add(&k->item_kills[i], r->item_kills[i]);
        if (r->item_raw[i] > k->item_best[i]) k->item_best[i] = r->item_raw[i];
    }
    memmove(&g_save.history[1], &g_save.history[0], sizeof g_save.history[0] * (NUM_HISTORY - 1));
    g_save.history[0] = *u; g_save.history[0].run_no = g_save.runs;
    memmove(&g_save.hist_det[1], &g_save.hist_det[0], sizeof g_save.hist_det[0] * (NUM_HISTORY - 1));   // its breakdown goes along (0.9.31)
    g_save.hist_det[0] = r->det;
    if (g_save.nhistory < NUM_HISTORY) g_save.nhistory++;
    mag_rec_add(u, mag_look_slot(u->mag % NUM_MAGS));   // MAG menu > Details
}

// longest run on a stage / difficulty: one character, or the longest of all (cls < 0)
static u16 rec_longest(int cls, int a, int d)
{
    if (cls >= 0) return g_save.rec_longest[cls % NUM_CLASSES][a][d];
    u16 m = 0;
    for (int c = 0; c < NUM_CLASSES; c++) if (g_save.rec_longest[c][a][d] > m) m = g_save.rec_longest[c][a][d];
    return m;
}
// all characters (cls < 0) or one: counters summed, bests the highest, fastest clears the lowest
static void rec_total(int cls, ClassRec *o)
{
    if (cls >= 0) { *o = g_save.crec[cls]; return; }
    memset(o, 0, sizeof *o);
    for (int c = 0; c < NUM_CLASSES; c++) {
        const ClassRec *k = &g_save.crec[c];
        sat_add(&o->clears, k->clears); sat_add(&o->deaths, k->deaths); sat_add(&o->quits, k->quits); sat_add(&o->kills, k->kills);
        sat_add(&o->dmg_k, k->dmg_k); sat_add(&o->meseta, k->meseta); sat_add(&o->bosses, k->bosses); sat_add(&o->redboxes, k->redboxes);
        sat_add(&o->pbs, k->pbs); sat_add(&o->levels, k->levels); sat_add(&o->taken, k->taken); sat_add(&o->healed, k->healed);
        sat_add(&o->distance, k->distance);
        if (k->best_level > o->best_level) o->best_level = k->best_level;
        if (k->best_dps > o->best_dps) o->best_dps = k->best_dps;
        if (k->best_hit > o->best_hit) { o->best_hit = k->best_hit; o->best_hit_item = k->best_hit_item; }
        for (int a = 0; a < NUM_LEVELS; a++) for (int d = 0; d < NUM_DIFF; d++) { u16 f = k->fastest[a][d]; if (f && (!o->fastest[a][d] || f < o->fastest[a][d])) o->fastest[a][d] = f; }
        for (int e = 0; e < 32; e++) sat_add16(&o->deaths_by[e], k->deaths_by[e]);
        for (int i = 0; i < 64; i++) {
            sat_add16(&o->item_picks[i], k->item_picks[i]); sat_add16(&o->item_evos[i], k->item_evos[i]);
            sat_add(&o->item_kills[i], k->item_kills[i]); if (k->item_best[i] > o->item_best[i]) o->item_best[i] = k->item_best[i];
        }
    }
}
static u32 rec_item_dmg(int cls, int i) { if (cls >= 0) return g_save.item_dmg[cls][i]; u32 s = 0; for (int c = 0; c < NUM_CLASSES; c++) sat_add(&s, g_save.item_dmg[c][i]); return s; }
static u32 rec_runs(int cls) { if (cls >= 0) return g_save.rec_runs[cls]; return g_save.runs; }
static u32 rec_playtime(int cls) { if (cls >= 0) return g_save.cls_time[cls]; u32 s = 0; for (int c = 0; c < NUM_CLASSES; c++) sat_add(&s, g_save.cls_time[c]); return s; }

// Vertical centring (fonts measured 2026-12-13): PSO font capitals ink rows 0..12, descenders to 16;
// FA_BODY capitals 0..9, descenders to 12; FA_SMALL capitals 0..8, descenders to 10; "<" ">" ink 2..10.
// Text is centred on its capitals (descenders hang below), boxes are tall enough to hold the descenders.
#define CAP_MID_PSO 6                   // capital centre below the y passed to gfx_text
#define CAP_MID_BODY 5                  // ... gfx_ftext(FA_BODY)
#define CAP_MID_SMALL 4                 // ... gfx_ftext(FA_SMALL)
#define TAB_H 26
#define CHIP_H 24
#define ROW_H 20                        // list row cursor height
// list row highlight + mouse area, centred on a FA_BODY row drawn at ty
static void row_cursor(int x, int ty, int w, int on, int hot)
{
    int y = ty + CAP_MID_BODY - ROW_H / 2;
    if (on) gfx_cursor(x, y, w, ROW_H, s_t);
    ui_hot(x, y, w, ROW_H, hot);
}
// a row of tabs (the active one lit), LT / RT keys at its ends
static void tab_row(int cx, int y, int tw, const char *const *names, int n, int cur, int hot)
{
    int x0 = cx - (n * tw + (n - 1) * 6) / 2, mid = y + TAB_H / 2;
    for (int k = 0; k < n; k++) {
        int tx = x0 + k * (tw + 6), on = k == cur;
        gfx_rect(tx, y, tw, TAB_H, RGB(6, 12, 28));
        gfx_rect(tx + 1, y + 1, tw - 2, TAB_H - 2, on ? RGB(34, 92, 160) : RGB(18, 30, 54));
        if (on) gfx_add_rect(tx + 1, y + 1, tw - 2, TAB_H / 2 - 2, gfx_col_scale(RGB(255, 255, 255), 30));
        ui_hot(tx, y, tw, TAB_H, hot + k);
        gfx_text_center(tx + tw / 2, mid - CAP_MID_PSO, names[k], on ? RGB(255, 255, 255) : RGB(110, 125, 150));
    }
    gfx_key(x0 - 8 - gfx_key_width('L'), mid - 8, 'L');
    gfx_key(x0 + n * tw + (n - 1) * 6 + 8, mid - 8, 'R');
}
// "[key] Label  < value >" filter chip; key = the button that cycles it (0 = Left / Right). Returns its width.
static int chip(int x, int y, const char *label, const char *value, char key, int hot)
{
    const int pad = 10, gap = 7;
    int kw = key ? gfx_key_width(key) : 0, lw = gfx_ftext_width(FA_SMALL, label), vw = gfx_ftext_width(FA_BODY, value);
    int aw = gfx_text_width("<"), bw = gfx_text_width(">");
    int w = pad + (key ? kw + gap : 0) + lw + gap + aw + gap + vw + gap + bw + pad, mid = y + CHIP_H / 2;
    gfx_rect_blend(x, y, w, CHIP_H, RGB(10, 20, 40), 200); gfx_frame(x, y, w, CHIP_H, RGB(50, 80, 125));
    ui_hot(x, y, w, CHIP_H, hot);
    int cx = x + pad;
    if (key) { gfx_key(cx, mid - 8, key); cx += kw + gap; }
    gfx_ftext(FA_SMALL, cx, mid - CAP_MID_SMALL, label, RGB(130, 155, 195)); cx += lw + gap;
    gfx_text(cx, mid - 6, "<", RGB(120, 190, 255)); cx += aw + gap;   // "<" ink rows 2..10: centre 6
    gfx_ftext(FA_BODY, cx, mid - CAP_MID_BODY, value, RGB(255, 255, 255)); cx += vw + gap;
    gfx_text(cx, mid - 6, ">", RGB(120, 190, 255));
    return w;
}
static const char *cls_filter_name(int c) { return c < 0 ? "All characters" : cls_unlocked(c) ? g_classes[c].name : "????"; }
static int cls_filter_step(int c, int d)   // All -> HUmar -> ... -> All, skipping locked characters
{
    for (int n = 0; n <= NUM_CLASSES; n++) {
        c += d; if (c >= NUM_CLASSES) c = -1; if (c < -1) c = NUM_CLASSES - 1;
        if (c < 0 || cls_unlocked(c)) return c;
    }
    return -1;
}

// ---- Arsenal: the items the filters let through, sorted
static int ars_list(int *out)
{
    ClassRec t; rec_total(s_rec_cls, &t);
    int n = 0, hidden[NUM_ITEMS], nh = 0;
    for (int i = 0; i < NUM_ITEMS; i++) {
        int k = g_items[i].kind, combo = item_is_combo(i);
        int ok = s_rec_kind == 0 || (s_rec_kind == 6 ? combo : s_rec_kind == 5 ? is_gear_kind(k) : k == s_rec_kind - 1 && !combo);
        if (!ok) continue;
        if (part_seen(i) || t.item_picks[i] || rec_item_dmg(s_rec_cls, i)) out[n++] = i; else hidden[nh++] = i;
    }
    // sort (insertion: 64 items at most)
    for (int a = 1; a < n; a++) {
        int v = out[a], b = a - 1;
        for (; b >= 0; b--) {
            int w = out[b]; double kv, kw;
            switch (s_rec_isort) {
            case 1: kv = t.item_kills[v]; kw = t.item_kills[w]; break;
            case 2: kv = t.item_picks[v]; kw = t.item_picks[w]; break;
            case 3: kv = t.item_best[v]; kw = t.item_best[w]; break;
            case 4: kv = strcmp(g_items[v].name, g_items[w].name) < 0; kw = 0; break;   // A-Z
            default: kv = rec_item_dmg(s_rec_cls, v); kw = rec_item_dmg(s_rec_cls, w);
            }
            if (kv > kw) out[b + 1] = w; else break;
        }
        out[b + 1] = v;
    }
    for (int h = 0; h < nh; h++) out[n + h] = -1 - hidden[h];   // undiscovered: "???" rows at the end
    return n + nh;
}
static int hist_list(int *out)   // Run History rows the class filter lets through
{
    int n = 0;
    for (int i = 0; i < (int)g_save.nhistory && i < NUM_HISTORY; i++) if (s_rec_cls < 0 || g_save.history[i].cls == s_rec_cls) out[n++] = i;
    return n;
}
static int chars_list(int *out)   // Characters tab rows, sorted by the chosen column (locked characters last)
{
    int n = 0;
    for (int c = 0; c < NUM_CLASSES; c++) out[n++] = c;
    for (int a = 1; a < n; a++) {
        int v = out[a], b = a - 1;
        for (; b >= 0; b--) {
            int w = out[b]; double kv, kw; const ClassRec *x = &g_save.crec[v], *y = &g_save.crec[w];
            switch (s_rec_sort) {
            case 0: kv = g_save.rec_runs[v]; kw = g_save.rec_runs[w]; break;
            case 1: kv = x->clears; kw = y->clears; break;
            case 2: kv = x->kills; kw = y->kills; break;
            case 4: kv = x->best_dps; kw = y->best_dps; break;
            case 5: kv = g_save.cls_time[v]; kw = g_save.cls_time[w]; break;
            default: kv = x->dmg_k; kw = y->dmg_k;
            }
            if (!cls_unlocked(v)) kv = -1;
            if (!cls_unlocked(w)) kw = -1;
            if (kv > kw) out[b + 1] = w; else break;
        }
        out[b + 1] = v;
    }
    return n;
}

static void records_update(const Input *in, int ok)
{
    int rows[64], nr = 0;
    if (s_hist >= 0) {   // an old run, opened from Run History
        if (in->lt || in->left || (in->click && in->hot == HOT_RTAB)) s_res_tab = 0;
        if (in->rt || in->right || (in->click && in->hot == HOT_RTAB + 1)) s_res_tab = 1;
        {   const RunDetail *d = &g_save.hist_det[s_hist % NUM_HISTORY]; int tree = s_res_tab == 0 && d->ok && d->nnode, used = 0;
            if (s_res_tab == 0) { if (tree) used = dmg_tree_input(in, d); else dmg_scroll(in); }
            if (in->b || (!used && (tree ? in->start : ok) && s_t > 0.2f)) { s_hist = -1; s_t = 0.3f; }   // the tree: A opens rows, B / Start go back
        }
        return;
    }
    int ot = s_rec_tab;
    if (in->lt) s_rec_tab = (s_rec_tab + NUM_RTABS - 1) % NUM_RTABS;
    if (in->rt) s_rec_tab = (s_rec_tab + 1) % NUM_RTABS;
    if (in->click && in->hot >= HOT_RTAB && in->hot < HOT_RTAB + NUM_RTABS) s_rec_tab = in->hot - HOT_RTAB;
    if (s_rec_tab != ot) { audio_sfx(SFX_MOVE); s_rec_sel = 0; s_rec_top = 0; return; }
    if (s_rec_tab == RT_CHARS) nr = chars_list(rows);
    else if (s_rec_tab == RT_ARSENAL) nr = ars_list(rows);
    else if (s_rec_tab == RT_HISTORY) nr = hist_list(rows);
    // Left / Right: the class filter (Characters: the sort column)
    int d = in->right - in->left;
    if (in->click && in->hot == HOT_RCHIP) d = 1;
    if (d) {
        if (s_rec_tab == RT_CHARS) s_rec_sort = (s_rec_sort + NUM_CSORT + d) % NUM_CSORT;
        else { s_rec_cls = cls_filter_step(s_rec_cls, d); s_rec_sel = 0; s_rec_top = 0; }
    }
    if (s_rec_tab == RT_ARSENAL) {
        if (in->x || (in->click && in->hot == HOT_RCHIP + 1)) { s_rec_kind = (s_rec_kind + 1) % NUM_KFILT; s_rec_sel = s_rec_top = 0; audio_sfx(SFX_MOVE); }
        if (in->y || (in->click && in->hot == HOT_RCHIP + 2)) { s_rec_isort = (s_rec_isort + 1) % NUM_ISORT; s_rec_sel = s_rec_top = 0; audio_sfx(SFX_MOVE); }
    }
    if (s_rec_tab != RT_OVERVIEW && nr > 0) {
        int vis = s_rec_tab == RT_ARSENAL ? ARS_ROWS : s_rec_tab == RT_HISTORY ? HIST_ROWS : nr;
        if (in->up) s_rec_sel = (s_rec_sel + nr - 1) % nr;
        if (in->down) s_rec_sel = (s_rec_sel + 1) % nr;
        if (in->wheel && s_rec_tab != RT_CHARS) s_rec_sel = CLAMP(s_rec_sel + in->wheel * 3, 0, nr - 1);
        if (in->hot >= HOT_RROW && in->hot < HOT_RROW + vis && s_rec_top + in->hot - HOT_RROW < nr) s_rec_sel = s_rec_top + in->hot - HOT_RROW;
        if (s_rec_sel >= nr) s_rec_sel = nr - 1;
        if (s_rec_sel < s_rec_top) s_rec_top = s_rec_sel;
        if (s_rec_sel >= s_rec_top + vis) s_rec_top = s_rec_sel - vis + 1;
        int pick = in->a || (in->click && in->hot >= HOT_RROW && in->hot < HOT_RROW + vis);
        if (pick && s_t > 0.2f) {
            if (s_rec_tab == RT_HISTORY) { s_hist = rows[s_rec_sel]; s_res_tab = 0; dmg_reset(); s_res_ontabs = 0; s_t = 0; }
            else if (s_rec_tab == RT_CHARS && cls_unlocked(rows[s_rec_sel])) { s_rec_cls = rows[s_rec_sel]; s_rec_tab = RT_OVERVIEW; }   // that character's Overview
            return;
        }
    }
    if (in->b) go(M_HUB);
}

// ---- drawing
static void draw_rec_overview(int y0)
{
    ClassRec t; rec_total(s_rec_cls, &t);
    char b[64];
    // rows 17 apart: room under the two lists for all four stages' boss kill times (Mine / Ruins, user 2026-12-13)
    int lx = RW_X + 18, rx = RW_X + RW_W / 2 + 10, w = RW_W / 2 - 28, y = y0 + 12, p = 17;
    u32 wv = RGB(235, 240, 250), gold = RGB(255, 230, 120), dmgc = RGB(255, 170, 140);
    u32 runs = rec_runs(s_rec_cls), lr = s_rec_cls < 0 ? g_save.best_time : g_save.rec_time[s_rec_cls];
    detail_head(lx, y, w, "RUNS");
    detail_row(lx, y + p * 1, w, "Runs", num_commas(runs), wv);
    snprintf(b, sizeof b, "%s  (%u%%)", num_commas(t.clears), runs ? (unsigned)(t.clears * 100 / runs) : 0);
    detail_row(lx, y + p * 2, w, "Clears", b, COL_TIER_YELLOW);
    detail_row(lx, y + p * 3, w, "Deaths", num_commas(t.deaths), RGB(255, 140, 130));
    detail_row(lx, y + p * 4, w, "Runs abandoned", num_commas(t.quits), wv);
    detail_row(lx, y + p * 5, w, "Play time", tstr(rec_playtime(s_rec_cls)), wv);
    detail_row(lx, y + p * 6, w, "Longest run", lr ? tstr(lr) : "-", wv);
    detail_row(lx, y + p * 7, w, "Enemies defeated", num_commas(s_rec_cls < 0 ? MAXF(g_save.total_kills, t.kills) : t.kills), wv);
    detail_row(lx, y + p * 8, w, "Bosses defeated", num_commas(t.bosses), wv);
    detail_row(lx, y + p * 9, w, "Meseta found", num_commas(t.meseta), gold);
    detail_row(lx, y + p * 10, w, "Level-ups", num_commas(t.levels), wv);
    detail_head(rx, y, w, "FEATS");
    detail_row(rx, y + p * 1, w, "Damage dealt", num_short(t.dmg_k * 1000.0), dmgc);
    detail_row(rx, y + p * 2, w, "Best average DPS", t.best_dps ? num_commas(t.best_dps) : "-", dmgc);
    if (t.best_hit) snprintf(b, sizeof b, "%s (%s)", num_commas(t.best_hit), hit_item_name(t.best_hit_item)); else snprintf(b, sizeof b, "-");
    detail_row(rx, y + p * 3, w, "Highest hit", b, dmgc);
    detail_row(rx, y + p * 4, w, "Highest level", t.best_level ? num_commas(t.best_level) : "-", wv);
    detail_row(rx, y + p * 5, w, "Damage taken", num_commas(t.taken), RGB(255, 140, 130));
    detail_row(rx, y + p * 6, w, "HP healed", num_commas(t.healed), RGB(140, 255, 170));
    detail_row(rx, y + p * 7, w, "Photon Blasts cast", num_commas(t.pbs), wv);
    detail_row(rx, y + p * 8, w, "Red boxes opened", num_commas(t.redboxes), RGB(255, 120, 110));
    snprintf(b, sizeof b, "%u.%u km", (unsigned)(t.distance / 1000), (unsigned)(t.distance % 1000 / 100));
    detail_row(rx, y + p * 9, w, "Distance walked", b, wv);
    {   // favourite item: the most damage over all runs
        int best = -1; u32 bv = 0;
        for (int i = 0; i < NUM_ITEMS; i++) { u32 v = rec_item_dmg(s_rec_cls, i); if (v > bv) { bv = v; best = i; } }
        detail_row(rx, y + p * 10, w, "Top item", best >= 0 ? g_items[best].name : "-", best >= 0 && item_is_combo(best) ? COL_TIER_RED : wv);
    }
    // longest run: a stage x difficulty grid (was fastest boss kill, user 2026-12-13), every stage (one not open yet: "????", like Class Details)
    int gy = y + p * 11 + 12, gx = lx + w + 1 - (NUM_DIFF - 1) * 46 - 42;   // the last column ends with the header's line and the values above
    detail_head(lx, gy, w, "LONGEST RUN");
    for (int d = 0; d < NUM_DIFF; d++) gfx_ftext_center(FA_SMALL, gx + d * 46 + 20, gy + 15, s_diff_short[d], RGB(110, 130, 165));
    for (int a = 0; a < NUM_LEVELS; a++) {
        int ry = gy + 28 + a * 19, open = level_open(a);
        gfx_ftext(FA_BODY, lx, ry + 8 - CAP_MID_BODY, open ? s_stage_short[a] : "????", open ? RGB(200, 210, 230) : RGB(90, 100, 120));
        for (int d = 0; d < NUM_DIFF; d++) {
            u16 f = open ? rec_longest(s_rec_cls, a, d) : 0; int bx = gx + d * 46;
            gfx_rect(bx, ry, 42, 16, f ? RGB(70, 58, 18) : RGB(18, 26, 44)); gfx_frame(bx, ry, 42, 16, f ? RGB(200, 170, 70) : open ? RGB(45, 62, 95) : RGB(32, 44, 68));
            gfx_ftext_center(FA_SMALL, bx + 21, ry + 8 - CAP_MID_SMALL, f ? tstr(f) : "-", f ? RGB(255, 235, 150) : open ? RGB(70, 85, 110) : RGB(45, 55, 75));
        }
    }
    // deadliest enemies: who killed you the most
    detail_head(rx, gy, w, "DEADLIEST ENEMIES");
    int top[3] = { -1, -1, -1 };
    for (int e = 0; e < NUM_KILLERS && e < NUM_ENEMIES; e++) {
        if (!deaths_by(s_rec_cls, e)) continue;
        for (int k = 0; k < 3; k++) if (top[k] < 0 || deaths_by(s_rec_cls, e) > deaths_by(s_rec_cls, top[k])) { for (int m = 2; m > k; m--) top[m] = top[m - 1]; top[k] = e; break; }
    }
    if (top[0] < 0) gfx_ftext(FA_BODY, rx, gy + 18, t.deaths ? "-" : "Nobody has beaten you yet.", RGB(110, 125, 150));
    for (int k = 0; k < 3 && top[k] >= 0; k++) {
        u32 nd = deaths_by(s_rec_cls, top[k]); snprintf(b, sizeof b, "%u %s", (unsigned)nd, nd == 1 ? "time" : "times");
        char nm[40]; snprintf(nm, sizeof nm, "%d. %s", k + 1, g_enemies[top[k]].name);
        detail_row(rx, gy + 18 + k * 18, w, nm, b, k == 0 ? RGB(255, 130, 120) : RGB(225, 200, 200));
    }
}
static void draw_rec_chars(int y0)
{
    int rows[NUM_CLASSES], n = chars_list(rows), y = y0 + 10;
    static const int cxr[NUM_CSORT] = { 196, 252, 330, 410, 486, 576 };   // right edges of the value columns
    gfx_ftext(FA_SMALL, RW_X + 22, y, "CHARACTER", RGB(110, 130, 165));
    for (int k = 0; k < NUM_CSORT; k++) {
        const char *h = s_csort_names[k]; int on = k == s_rec_sort;
        gfx_ftext(FA_SMALL, RW_X + cxr[k] - gfx_ftext_width(FA_SMALL, h), y, h, on ? RGB(255, 230, 120) : RGB(110, 130, 165));
        if (on) gfx_rect(RW_X + cxr[k] - gfx_ftext_width(FA_SMALL, h), y + 13, gfx_ftext_width(FA_SMALL, h), 1, RGB(255, 230, 120));
    }
    for (int i = 0; i < n; i++) {
        int c = rows[i], ry = y + 20 + i * 23, lk = !cls_unlocked(c);
        const ClassRec *k = &g_save.crec[c];
        row_cursor(RW_X + 14, ry, RW_W - 28, i == s_rec_sel, HOT_RROW + i);
        gfx_ftext(FA_BODY, RW_X + 22, ry, lk ? "????" : g_classes[c].name, lk ? RGB(80, 90, 110) : g_classes[c].color);
        if (lk) continue;
        const char *v[NUM_CSORT] = { num_commas(g_save.rec_runs[c]), num_commas(k->clears), num_short(k->kills), num_short(k->dmg_k * 1000.0),
                                     k->best_dps ? num_commas(k->best_dps) : "-", tstr(g_save.cls_time[c]) };
        for (int j = 0; j < NUM_CSORT; j++)
            gfx_ftext(FA_BODY, RW_X + cxr[j] - gfx_ftext_width(FA_BODY, v[j]), ry, v[j], j == s_rec_sort ? RGB(255, 255, 255) : RGB(185, 195, 215));
    }
}
static void draw_rec_arsenal(int y0)
{
    int rows[NUM_ITEMS], n = ars_list(rows), y = y0 + 10, seen = 0;
    ClassRec t; rec_total(s_rec_cls, &t);
    for (int i = 0; i < n; i++) seen += rows[i] >= 0;
    static const int cr[5] = { 330, 400, 448, 520, 584 };   // Damage, Kills, Runs, Evolved, Best run (right edges)
    static const char *const hn[5] = { "Damage", "Kills", "Runs", "Evolved", "Best run" };
    static const int hs[5] = { 0, 1, 2, -1, 3 };            // the sort each column stands for
    gfx_ftext(FA_SMALL, RW_X + 48, y, "ITEM", RGB(110, 130, 165));
    for (int k = 0; k < 5; k++) {
        int on = hs[k] == s_rec_isort;
        gfx_ftext(FA_SMALL, RW_X + cr[k] - gfx_ftext_width(FA_SMALL, hn[k]), y, hn[k], on ? RGB(255, 230, 120) : RGB(110, 130, 165));
    }
    if (!n) gfx_ftext(FA_BODY, RW_X + 22, y + 24, "No items of this kind.", RGB(110, 125, 150));
    for (int r = 0; r < ARS_ROWS && s_rec_top + r < n; r++) {
        int idx = s_rec_top + r, it = rows[idx], ry = y + 20 + r * 22, hidden = it < 0;
        if (hidden) it = -1 - it;
        row_cursor(RW_X + 14, ry, RW_W - 30, idx == s_rec_sel, HOT_RROW + r);
        if (hidden) { gfx_ftext(FA_BODY, RW_X + 48, ry, "???", RGB(80, 90, 110)); continue; }
        int ic = item_icon(it, item_is_combo(it), 0);
        if (ic >= 0) gfx_icon(ic, RW_X + 34, ry + CAP_MID_BODY, 220);
        gfx_ftext(FA_BODY, RW_X + 48, ry, g_items[it].name, item_is_combo(it) ? COL_TIER_RED : COL_TIER_WHITE);
        u32 dm = rec_item_dmg(s_rec_cls, it);
        const char *v[5] = { dm ? num_short(dm) : "-", t.item_kills[it] ? num_short(t.item_kills[it]) : "-", t.item_picks[it] ? num_commas(t.item_picks[it]) : "-",
                             item_is_combo(it) ? "" : t.item_evos[it] ? num_commas(t.item_evos[it]) : "-", t.item_best[it] ? num_short(t.item_best[it]) : "-" };
        for (int k = 0; k < 5; k++)
            gfx_ftext(FA_BODY, RW_X + cr[k] - gfx_ftext_width(FA_BODY, v[k]), ry, v[k], k == 0 ? RGB(255, 170, 140) : hs[k] == s_rec_isort ? RGB(255, 255, 255) : RGB(185, 195, 215));
    }
    if (n > ARS_ROWS) {   // scroll bar
        int bx = RW_X + RW_W - 8, by = y + 18, bh = ARS_ROWS * 22, th = MAXF(16, bh * ARS_ROWS / n);
        gfx_rect(bx, by, 3, bh, RGB(20, 32, 55));
        gfx_rect(bx, by + (bh - th) * s_rec_top / MAXF(1, n - ARS_ROWS), 3, th, RGB(100, 160, 230));
    }
    char b[96];
    int fy = y + 22 + ARS_ROWS * 22;
    int sel = s_rec_sel < n ? rows[s_rec_sel] : -1;
    if (sel >= 0 && t.item_picks[sel]) {
        snprintf(b, sizeof b, "%s: %s damage per run held", g_items[sel].name, num_short(rec_item_dmg(s_rec_cls, sel) / (double)t.item_picks[sel]));
        gfx_ftext(FA_SMALL, RW_X + 22, fy, b, RGB(150, 170, 205));
    }
    snprintf(b, sizeof b, "Discovered %d/%d", seen, n);
    gfx_ftext(FA_SMALL, RW_X + RW_W - 18 - gfx_ftext_width(FA_SMALL, b), fy, b, RGB(150, 170, 205));
}
// shortens s in place until it fits maxw ("..." at the end)
static void ftext_fit(int font, char *s, int maxw)
{
    int n = (int)strlen(s);
    if (gfx_ftext_width(font, s) <= maxw) return;
    while (n > 1) { n--; s[n] = 0; char t[96]; snprintf(t, sizeof t, "%s...", s); if (gfx_ftext_width(font, t) <= maxw) { strcpy(s + n, "..."); return; } }
}
static const char *run_result_text(const RunSummary *u, char *b, int n)
{
    if (u->result == RUN_CLEARED) snprintf(b, n, "Cleared");
    else if (u->result == RUN_QUIT) snprintf(b, n, "Abandoned");
    else if (u->death_enemy) snprintf(b, n, "Died: %s", u->diff == 3 ? g_enemies[u->death_enemy - 1].ult_name : g_enemies[u->death_enemy - 1].name);
    else snprintf(b, n, "Died");
    return b;
}
static void draw_rec_history(int y0)
{
    int rows[NUM_HISTORY], n = hist_list(rows), y = y0 + 10;
    static const char *const hn[] = { "RUN", "CHARACTER", "STAGE", "TIME", "LV", "KILLS", "DAMAGE", "RESULT" };
    static const int hx[] = { 22, 68, 150, 250, 284, 346, 410, 426 };   // left edges (TIME..DAMAGE: right edges)
    for (int k = 0; k < 8; k++) {
        int right = k >= 3 && k <= 6, x = RW_X + hx[k] - (right ? gfx_ftext_width(FA_SMALL, hn[k]) : 0);
        gfx_ftext(FA_SMALL, x, y, hn[k], RGB(110, 130, 165));
    }
    if (!n) gfx_ftext(FA_BODY, RW_X + 22, y + 26, g_save.nhistory ? "No runs with this character yet." : "No runs yet. Your next run will show up here.", RGB(110, 125, 150));
    for (int r = 0; r < HIST_ROWS && s_rec_top + r < n; r++) {   // HIST_ROWS on screen, the rest scrolls
        int i = s_rec_top + r;
        const RunSummary *u = &g_save.history[rows[i]];
        int ry = y + 20 + r * 23; char b[64];
        row_cursor(RW_X + 14, ry, RW_W - 30, i == s_rec_sel, HOT_RROW + r);
        snprintf(b, sizeof b, "#%u", (unsigned)u->run_no); gfx_ftext(FA_BODY, RW_X + hx[0], ry, b, RGB(130, 145, 175));
        gfx_ftext(FA_BODY, RW_X + hx[1], ry, g_classes[u->cls % NUM_CLASSES].name, g_classes[u->cls % NUM_CLASSES].color);
        snprintf(b, sizeof b, "%s %s", s_stage_short[u->area % NUM_LEVELS], s_diff_short[u->diff % NUM_DIFF]); gfx_ftext(FA_BODY, RW_X + hx[2], ry, b, RGB(200, 210, 230));
        const char *v[4] = { tstr(u->time), num_commas(u->level), num_commas(u->kills), num_short(u->dmg_total) };
        for (int k = 0; k < 4; k++) gfx_ftext(FA_BODY, RW_X + hx[3 + k] - gfx_ftext_width(FA_BODY, v[k]), ry, v[k], k == 3 ? RGB(255, 170, 140) : RGB(225, 232, 245));
        run_result_text(u, b, sizeof b);
        ftext_fit(FA_BODY, b, RW_W - 22 - hx[7]);   // long enemy names: cut with "..." before the panel edge
        gfx_ftext(FA_BODY, RW_X + hx[7], ry, b, u->result == RUN_CLEARED ? COL_TIER_YELLOW : u->result == RUN_QUIT ? RGB(150, 160, 180) : RGB(255, 130, 120));
    }
    if (n > HIST_ROWS) {   // scroll bar
        int bx = RW_X + RW_W - 8, by = y + 18, bh = HIST_ROWS * 23, th = MAXF(16, bh * HIST_ROWS / n);
        gfx_rect(bx, by, 3, bh, RGB(20, 32, 55));
        gfx_rect(bx, by + (bh - th) * s_rec_top / MAXF(1, n - HIST_ROWS), 3, th, RGB(100, 160, 230));
    }
}

static void draw_run_view(const RunSummary *u, const RunResult *live, const RunDetail *det, int y);
static void draw_records(void)
{
    s_planet = 0; backdrop(); s_planet = 1;
    if (s_hist >= 0) {   // an old run from Run History
        const RunSummary *u = &g_save.history[s_hist % NUM_HISTORY];
        char t[32]; snprintf(t, sizeof t, "Run #%u", (unsigned)u->run_no);
        title_bar(t);
        draw_run_view(u, NULL, &g_save.hist_det[s_hist % NUM_HISTORY], 48);
        {   const RunDetail *d = &g_save.hist_det[s_hist % NUM_HISTORY];
            gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, s_res_tab == 0 && d->ok && d->nnode ? "L:Damage|R:Run stats|A:Open/Close|B:Back"
                        : s_res_tab == 0 && s_dmg_rows > s_dmg_vis ? "L:Damage|R:Run stats|Up/Down:Scroll|B:Back" : "L:Damage|R:Run stats|B:Back"); }
        return;
    }
    title_bar("Records");
    static const char *const tn[NUM_RTABS] = { "Overview", "Characters", "Arsenal", "Run History" };
    tab_row(SCREEN_W / 2, 48, 132, tn, NUM_RTABS, s_rec_tab, HOT_RTAB);
    int cy = 80;
    if (s_rec_tab == RT_CHARS) chip(RW_X, cy, "Sort", s_csort_names[s_rec_sort], 0, HOT_RCHIP);
    else {
        int x = RW_X + chip(RW_X, cy, "Show", cls_filter_name(s_rec_cls), 0, HOT_RCHIP) + 8;
        if (s_rec_tab == RT_ARSENAL) { x += chip(x, cy, "Filter", s_kind_names[s_rec_kind], 'X', HOT_RCHIP + 1) + 8; chip(x, cy, "Sort", s_isort_names[s_rec_isort], 'Y', HOT_RCHIP + 2); }
    }
    int py = 110, ph = SCREEN_H - 40 - py;
    gfx_panel(RW_X, py, RW_W, ph);
    switch (s_rec_tab) {
    case RT_OVERVIEW: draw_rec_overview(py); break;
    case RT_CHARS: draw_rec_chars(py); break;
    case RT_ARSENAL: draw_rec_arsenal(py); break;
    default: draw_rec_history(py); break;
    }
    if (s_rec_tab == RT_OVERVIEW) gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "Left/Right:Character|B:Back");
    else if (s_rec_tab == RT_CHARS) gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "Left/Right:Sort|A:Overview|B:Back");
    else if (s_rec_tab == RT_ARSENAL) gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "Left/Right:Character|X:Filter|Y:Sort|B:Back");
    else gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "Left/Right:Character|A:Open run|B:Back");
}

// ---- one run: header strip + tabs (results screen, Run History)
static void run_header(const RunSummary *u, int y)
{
    char b[128], why[96];
    gfx_panel(RW_X, y, RW_W, 40);
    const ClassDef *c = &g_classes[u->cls % NUM_CLASSES];
    int x = RW_X + 14;
    gfx_text_shadow(x, y + 6, c->name, c->color); x += gfx_text_width(c->name) + 12;   // one baseline: PSO caps end 12 below y, FA_BODY 9
    snprintf(b, sizeof b, "%s  %s", g_areas[u->area % NUM_AREAS].name, g_diff_names[u->diff % NUM_DIFF]);
    gfx_ftext(FA_BODY, x, y + 9, b, RGB(170, 185, 215));
    snprintf(b, sizeof b, "%s   Lv %u   %s kills   +%s Meseta", tstr(u->time), (unsigned)u->level, num_commas(u->kills), num_commas(u->meseta));
    gfx_ftext(FA_BODY, RW_X + RW_W - 14 - gfx_ftext_width(FA_BODY, b), y + 9, b, RGB(235, 240, 250));
    // the second line: how the run ended
    u32 lc = RGB(255, 140, 130);
    if (u->died) death_text_for(u->death_enemy ? u->death_enemy - 1 : -1, u->death_kind, u->diff, why, sizeof why);
    if (u->result == RUN_CLEARED && u->died) snprintf(b, sizeof b, "Boss defeated at %s. Then: %s", tstr(u->boss_time), why);
    else if (u->result == RUN_CLEARED) { snprintf(b, sizeof b, u->boss_time ? "Boss defeated at %s." : "Stage cleared.", tstr(u->boss_time)); lc = COL_TIER_YELLOW; }
    else if (u->result == RUN_QUIT) { snprintf(b, sizeof b, "Run abandoned at %s.", tstr(u->time)); lc = RGB(160, 170, 190); }
    else snprintf(b, sizeof b, "%s", why);
    gfx_ftext(FA_SMALL, RW_X + 14, y + 25, b, lc);
}
// the item rows, most damage first (armor / barrier without damage and Resta left out); the Photon Blast is item -1
static int run_rows(const RunSummary *u, int *out)
{
    int n = 0;
    for (int i = 0; i < u->nslots && i < RS_SLOTS; i++) {
        int it = u->slot_item[i];
        if (it >= NUM_ITEMS || it == I_RESTA) continue;
        if (is_gear_kind(g_items[it].kind) && !u->slot_dmg[i]) continue;
        out[n++] = i;
    }
    if (u->pb_dmg || u->pb_casts) out[n++] = -1;
    for (int a = 1; a < n; a++) {
        int v = out[a], b = a - 1; u32 dv = v < 0 ? u->pb_dmg : u->slot_dmg[v];
        for (; b >= 0 && (out[b] < 0 ? u->pb_dmg : u->slot_dmg[out[b]]) < dv; b--) out[b + 1] = out[b];
        out[b + 1] = v;
    }
    return n;
}
// an item's share of the run's damage: whole percents, below 1% one decimal ("0.4%"; "<0.1%" = next to nothing)
static void share_text(char *b, int n, u32 dmg, u32 tot)
{
    double p = (double)dmg * 100 / tot;
    if (!dmg || p >= 0.95) snprintf(b, n, "%u%%", (unsigned)(p + 0.5));
    else if (p < 0.05) snprintf(b, n, "<0.1%%");
    else snprintf(b, n, "0.%u%%", (unsigned)(p * 10 + 0.5));
}
static void run_tab_damage(const RunSummary *u, int y, int h)
{
    int rows[RS_SLOTS + 1], n = run_rows(u, rows);
    u32 top = 1, tot = u->dmg_total ? u->dmg_total : 1;
    for (int i = 0; i < n; i++) { u32 v = rows[i] < 0 ? u->pb_dmg : u->slot_dmg[rows[i]]; if (v > top) top = v; }
    static const char *const hn[] = { "Damage", "Share", "DPS", "Kills", "From" };
    static const int hr[] = { 330, 386, 454, 524, 584 };   // right edges
    int hy = y + 8;
    gfx_ftext(FA_SMALL, RW_X + 48, hy, "WEAPON / TECHNIQUE", RGB(110, 130, 165));
    for (int k = 0; k < 5; k++) gfx_ftext(FA_SMALL, RW_X + hr[k] - gfx_ftext_width(FA_SMALL, hn[k]), hy, hn[k], RGB(110, 130, 165));
    int pitch = n > 7 ? (h - 50) / n : 28;
    if (!n) gfx_ftext(FA_BODY, RW_X + 22, hy + 24, "Nothing dealt any damage.", RGB(110, 125, 150));
    for (int r = 0; r < n; r++) {
        int s = rows[r], ry = hy + 20 + r * pitch, ic; char nm[48]; u32 v, kills, col; int got;
        if (s >= 0) {
            int it = u->slot_item[s];
            snprintf(nm, sizeof nm, "%s Lv%d", item_slot_name(it, u->slot_evo[s]), u->slot_lv[s]);
            v = u->slot_dmg[s]; kills = u->slot_kills[s]; got = u->slot_got[s];
            col = rarity_color(u->slot_lv[s], 8, u->slot_evo[s]); ic = item_icon_lv(it, u->slot_lv[s], u->slot_evo[s], 0);
        } else {
            int pb = u->pb ? u->pb - 1 : -1;
            snprintf(nm, sizeof nm, "%s  x%u", pb >= 0 ? g_pbs[pb].name : "Photon Blast", (unsigned)u->pb_casts);
            v = u->pb_dmg; kills = u->pb_kills; got = -1; col = RGB(255, 255, 255); ic = pb_icon(pb, 0);
        }
        if (ic >= 0) gfx_icon(ic, RW_X + 30, ry + 9, 256);
        gfx_ftext(FA_BODY, RW_X + 48, ry, nm, col);
        char pct[16], dps[16], gs[16];
        share_text(pct, sizeof pct, v, tot);
        int held = got >= 0 ? (int)u->time - got : (int)u->time;
        snprintf(dps, sizeof dps, "%s", num_commas(held > 0 ? (u32)(v / (double)held) : v));
        snprintf(gs, sizeof gs, "%s", got < 0 ? "-" : got == 0 ? "start" : tstr(got));
        const char *vals[5] = { num_short(v), pct, dps, num_commas(kills), gs };
        static const u32 vc[5] = { RGB(255, 170, 140), RGB(235, 240, 250), RGB(235, 240, 250), RGB(235, 240, 250), RGB(150, 165, 195) };
        for (int k = 0; k < 5; k++) gfx_ftext(FA_BODY, RW_X + hr[k] - gfx_ftext_width(FA_BODY, vals[k]), ry, vals[k], vc[k]);
        gfx_gauge(RW_X + 48, ry + 17, 282, 3, (float)v / top, col);
    }
    char b[128];
    snprintf(b, sizeof b, "Total %s    Average DPS %s    Peak DPS %s", num_commas(u->dmg_total), num_commas(u->time ? u->dmg_total / u->time : 0), num_commas(u->graph_peak));
    gfx_ftext(FA_SMALL, RW_X + RW_W / 2 - gfx_ftext_width(FA_SMALL, b) / 2, y + h - 20, b, RGB(150, 170, 205));
}
// Damage tab with a breakdown (0.9.31, user 2026-12-18, after BALLxPIT's end screen): every weapon's lineage as a tree.
// A total row heads each lineage; under it each stage with what it dealt itself: the item at every evolution it
// reached, the stage before as its ingredient, a combo's two parts under the combo. Scrolls with Up / Down.
#define DT_PITCH 24
#define DT_IND 16                       // indent per tree level
static void run_tab_tree(const RunSummary *u, const RunDetail *d, int y, int h)
{
    u32 top = 1, tot = u->dmg_total ? u->dmg_total : 1;
    for (int i = 0; i < d->nnode; i++) if (d->node[i].depth == 0 && d->node[i].dmg > top) top = d->node[i].dmg;
    static const char *hn[] = { "Damage", "Share", "DPS", "Kills", "From" };
    static const int hr[] = { 330, 386, 454, 524, 584 };   // right edges
    int hy = y + 8, ry0 = hy + 20, vis = (h - 28 - 26) / DT_PITCH;
    gfx_ftext(FA_SMALL, RW_X + 48, hy, "WEAPON / TECHNIQUE", RGB(110, 130, 165));
    for (int k = 0; k < 5; k++) gfx_ftext(FA_SMALL, RW_X + hr[k] - gfx_ftext_width(FA_SMALL, hn[k]), hy, hn[k], RGB(110, 130, 165));
    int vl[RS_NODES], nv = dmg_vis_rows(d, vl);   // closed lineages show only their TOTAL row
    s_dmg_rows = nv; s_dmg_vis = vis;
    s_dmg_top = CLAMP(s_dmg_top, 0, MAXF(0, nv - vis));
    s_dmg_sel = CLAMP(s_dmg_sel, 0, MAXF(0, nv - 1));
    if (!d->nnode) gfx_ftext(FA_BODY, RW_X + 22, ry0 + 4, "Nothing dealt any damage.", RGB(110, 125, 150));
    gfx_clip(RW_X + 4, ry0 - 2, RW_W - 8, vis * DT_PITCH + 2);
    for (int r = s_dmg_top; r < nv && r < s_dmg_top + vis; r++) {
        int ni = vl[r];
        const RunNode *n = &d->node[ni];
        int ry = ry0 + (r - s_dmg_top) * DT_PITCH, dep = n->depth, icx = RW_X + 30 + dep * DT_IND, mid = ry + 9;
        if (r == s_dmg_sel && !s_res_ontabs) gfx_cursor(RW_X + 6, ry - 3, RW_W - 18, DT_PITCH - 1, s_t);
        ui_hot(RW_X + 6, ry - 3, RW_W - 18, DT_PITCH - 1, HOT_DROW + r - s_dmg_top);
        if (n->flags & RN_TOTAL) {   // open / closed marker left of the icon
            int ox = RW_X + 12, oy = mid - 4;
            if (s_dmg_open[ni]) for (int k = 0; k < 4; k++) gfx_rect(ox + k, oy + 2 + k, 7 - 2 * k, 1, RGB(170, 200, 240));   // pointing down
            else for (int k = 0; k < 4; k++) gfx_rect(ox + 1 + k, oy + k, 1, 7 - 2 * k, RGB(170, 200, 240));          // pointing right
        }
        // tree lines: from the parent's icon down and across; ancestors that have more children keep their line going
        u32 lc = RGB(70, 95, 140);
        if (dep > 0) {
            int px = icx - DT_IND;
            gfx_rect(px, ry - 4, 1, (n->flags & RN_LAST) ? mid - ry + 4 : DT_PITCH, lc);
            gfx_rect(px, mid, DT_IND - 9, 1, lc);
            for (int L = 1; L < dep; L++) {   // the ancestor at depth L: is it a last child?
                int a = ni - 1; while (a >= 0 && d->node[a].depth != L) a--;
                if (a >= 0 && !(d->node[a].flags & RN_LAST)) gfx_rect(RW_X + 30 + (L - 1) * DT_IND, ry - 4, 1, DT_PITCH, lc);
            }
        }
        char nm[64]; u32 col; int ic;
        int slot = -1;
        for (int s = 0; s < u->nslots && s < RS_SLOTS; s++) if (u->slot_item[s] == n->item) slot = s;
        if (n->flags & RN_PB) {
            int pb = n->item < NUM_PB ? n->item : -1;
            snprintf(nm, sizeof nm, "%s  x%u", pb >= 0 ? g_pbs[pb].name : "Photon Blast", (unsigned)n->pad);
            col = RGB(255, 255, 255); ic = pb_icon(pb, 0);
        } else if (n->item < NUM_ITEMS) {
            int lv = (n->flags & RN_TOTAL) || dep == 0 ? (slot >= 0 ? u->slot_lv[slot] : 8) : n->evo ? 8 : 1;
            if (n->flags & RN_TOTAL) snprintf(nm, sizeof nm, "%s", item_slot_name(n->item, n->evo));   // the TOTAL tag says what it is (user: no Lv)
            else if (dep == 0) snprintf(nm, sizeof nm, "%s Lv%d", item_slot_name(n->item, n->evo), lv);
            else snprintf(nm, sizeof nm, "%s", item_slot_name(n->item, n->evo));
            col = rarity_color(lv, 8, n->evo); ic = item_icon_lv(n->item, lv, n->evo, 0);
        } else { snprintf(nm, sizeof nm, "?"); col = RGB(200, 200, 200); ic = -1; }
        int sub = dep > 0 && !(n->flags & RN_TOTAL);
        if (sub) col = gfx_col_scale(col, 215);
        if (ic >= 0) gfx_icon(ic, icx, mid, sub ? 220 : 256);
        int nx = icx + 18;
        ftext_fit(FA_BODY, nm, RW_X + hr[0] - 64 - nx);
        gfx_ftext(FA_BODY, nx, ry, nm, col);
        if (n->flags & RN_TOTAL) { int tw = gfx_ftext_width(FA_BODY, nm); if (nx + tw + 6 + gfx_ftext_width(FA_SMALL, "TOTAL") < RW_X + hr[0] - 62) gfx_ftext(FA_SMALL, nx + tw + 6, ry + 4, "TOTAL", RGB(120, 140, 180)); }
        char pct[16], dps[16], ks[16]; const char *gs;
        share_text(pct, sizeof pct, n->dmg, tot);
        snprintf(dps, sizeof dps, "%s", num_commas(n->held > 0 ? (u32)(n->dmg / (double)n->held) : n->dmg));
        snprintf(ks, sizeof ks, "%s", num_commas(n->kills));
        gs = (n->flags & RN_PB) ? "-" : n->got == 0 ? "start" : tstr(n->got);
        const char *vals[5] = { num_short(n->dmg), pct, dps, ks, gs };
        u32 vc[5] = { RGB(255, 170, 140), RGB(235, 240, 250), RGB(235, 240, 250), RGB(235, 240, 250), RGB(150, 165, 195) };
        if (sub) for (int k = 0; k < 5; k++) vc[k] = gfx_col_scale(vc[k], 200);
        for (int k = 0; k < 5; k++) gfx_ftext(FA_BODY, RW_X + hr[k] - gfx_ftext_width(FA_BODY, vals[k]), ry, vals[k], vc[k]);
        int bx = nx, bw = RW_X + 330 - nx;   // the bar: against the biggest lineage
        if (!sub) gfx_gauge(bx, ry + 17, bw, 3, (float)n->dmg / top, col);
        else gfx_gauge(bx, ry + 17, bw, 2, (float)n->dmg / top, gfx_col_scale(col, 170));
    }
    gfx_clip_reset();
    if (nv > vis) {   // scroll bar
        int bx = RW_X + RW_W - 8, by = ry0, bh = vis * DT_PITCH - 4, th = MAXF(16, bh * vis / nv);
        gfx_rect(bx, by, 3, bh, RGB(20, 32, 55));
        gfx_rect(bx, by + (bh - th) * s_dmg_top / MAXF(1, nv - vis), 3, th, RGB(100, 160, 230));
    }
    char b[128];
    snprintf(b, sizeof b, "Total %s    Average DPS %s    Peak DPS %s", num_commas(u->dmg_total), num_commas(u->time ? u->dmg_total / u->time : 0), num_commas(u->graph_peak));
    gfx_ftext(FA_SMALL, RW_X + RW_W / 2 - gfx_ftext_width(FA_SMALL, b) / 2, y + h - 20, b, RGB(150, 170, 205));
}
// a graph pick-up's small icon (0.9.7: units as well); -1 = none
static int pick_icon(const RunPick *p)
{
    if (p->evo >= RP_UNIT) return p->item < NUM_UNITS ? (p->evo == RP_UNIT ? unit_icon_lv(p->item, 1, 0) : unit_icon_tier(p->item, 3, 0)) : -1;
    return p->item < NUM_ITEMS ? item_icon_lv(p->item, p->evo ? 8 : 1, p->evo, 0) : -1;
}
static void run_tab_stats(const RunSummary *u, const RunResult *live, const RunDetail *det, int y, int h)
{
    char b[64];
    int lx = RW_X + 18, w = 250, p = 18, ry = y + 10;
    u32 wv = RGB(235, 240, 250), dmgc = RGB(255, 170, 140);
    detail_row(lx, ry + p * 0, w, "Damage dealt", num_commas(u->dmg_total), dmgc);
    detail_row(lx, ry + p * 1, w, "Average DPS", num_commas(u->time ? u->dmg_total / u->time : 0), dmgc);
    if (u->best_hit) snprintf(b, sizeof b, "%s (%s)", num_short(u->best_hit), hit_item_name(u->best_hit_item)); else snprintf(b, sizeof b, "-");
    detail_row(lx, ry + p * 2, w, "Highest hit", b, dmgc);
    detail_row(lx, ry + p * 3, w, "Critical hits", num_commas(u->crits), wv);
    detail_row(lx, ry + p * 4, w, "Damage taken", num_commas(u->dmg_taken), RGB(255, 140, 130));
    detail_row(lx, ry + p * 5, w, "HP healed", num_commas(u->healed), RGB(140, 255, 170));
    snprintf(b, sizeof b, "%u  (%s kills)", (unsigned)u->pb_casts, num_commas(u->pb_kills));
    detail_row(lx, ry + p * 6, w, "Photon Blasts", b, wv);
    detail_row(lx, ry + p * 7, w, "Bosses defeated", num_commas(u->bosses), wv);
    detail_row(lx, ry + p * 8, w, "Red boxes opened", num_commas(u->redboxes), RGB(255, 120, 110));
    snprintf(b, sizeof b, "%s / min", num_commas(u->time >= 60 ? u->kills * 60 / u->time : u->kills));
    detail_row(lx, ry + p * 9, w, "Kill rate", b, wv);
    snprintf(b, sizeof b, "%u m", (unsigned)u->distance);
    detail_row(lx, ry + p * 10, w, "Distance walked", b, wv);
    detail_row(lx, ry + p * 11, w, "Level reached", num_commas(u->level), wv);
    // damage per second over the run (+ every 10th level when the run is live)
    int gx = RW_X + 300, gw = RW_W - 318, gy = y + 30, gh = h - 74;
    gfx_ftext(FA_SMALL, gx, y + 10, "DAMAGE PER SECOND", RGB(120, 190, 255));
    snprintf(b, sizeof b, "peak %s", num_commas(u->graph_peak));
    gfx_ftext(FA_SMALL, gx + gw - gfx_ftext_width(FA_SMALL, b), y + 10, b, RGB(150, 170, 205));
    gfx_rect(gx, gy, gw, gh, RGB(8, 14, 28)); gfx_frame(gx, gy, gw, gh, RGB(45, 70, 110));
    for (int q = 1; q < 4; q++) gfx_rect(gx + 1, gy + gh * q / 4, gw - 2, 1, RGB(20, 32, 55));
    int bw = (gw - 4) / RS_GRAPH;
    for (int k = 0; k < RS_GRAPH; k++) {
        int bh = u->graph[k] * (gh - 6) / 255, bx = gx + 2 + k * bw;
        if (bh > 0) { gfx_rect(bx + 1, gy + gh - 2 - bh, bw - 2, bh, RGB(190, 90, 70)); gfx_rect(bx + 1, gy + gh - 2 - bh, bw - 2, 2, RGB(255, 190, 150)); }
    }
    if (live && u->time > 0)
        for (int l = 0; l < live->nlv; l++) {
            int lvl = l + 2; if (lvl % 10) continue;   // lv_time[0] = reaching Lv2
            int lxp = gx + 2 + (int)((float)live->lv_time[l] / u->time * (gw - 4));
            gfx_rect(lxp, gy + 2, 1, gh - 4, RGB(90, 150, 230));
            snprintf(b, sizeof b, "%d", lvl); gfx_ftext(FA_SMALL, lxp + 2, gy + 3, b, RGB(120, 180, 255));
        }
    // pick-ups (0.9.31, user 2026-12-18): an icon where each item came in, evolved or was combined; icons that would
    // overlap stack upwards from the time axis. 0.9.7: units too (new, made Heavenly, fused)
    if (det && det->ok && u->time > 0) {
        enum { MAXLV = 16 };
        int PS = 17;   // icon pitch: the small icons' size + 1
        for (int i = 0; i < det->npick; i++) if (pick_icon(&det->pick[i]) >= 0) {
            int iw, ih, ic = pick_icon(&det->pick[i]);
            if (ic >= 0 && gfx_icon_size(ic, &iw, &ih)) { PS = MAXF(iw, ih) + 1; break; }
        }
        int lastx[MAXLV]; for (int k = 0; k < MAXLV; k++) lastx[k] = -1000;
        int maxlv = MINF(MAXLV, (gh - 6) / PS);
        short ix[RS_PICKS], iy[RS_PICKS];
        for (int i = 0; i < det->npick; i++) {   // places first
            const RunPick *p = &det->pick[i];
            ix[i] = -1; if (pick_icon(p) < 0) continue;
            int px = gx + 2 + (int)((float)MINF(p->t, u->time) / u->time * (gw - 4));
            px = CLAMP(px, gx + PS / 2 + 1, gx + gw - PS / 2 - 1);
            int lv = 0; while (lv < maxlv - 1 && px - lastx[lv] < PS) lv++;
            lastx[lv] = px;
            ix[i] = (short)px; iy[i] = (short)(gy + gh - 3 - PS / 2 - lv * PS);
        }
        for (int i = 0; i < det->npick; i++) if (ix[i] >= 0) {   // then every tick down to the time axis, behind all the icons (user 2026-12-18)
            const RunPick *p = &det->pick[i];
            u32 tc = p->evo == 0 || p->evo == RP_UNIT ? RGB(120, 140, 170) : p->evo == RP_UNIT_FUSED || (p->evo < RP_UNIT && item_is_combo(p->item)) ? COL_TIER_RED : COL_TIER_YELLOW;
            gfx_rect(ix[i], iy[i] + PS / 2, 1, gy + gh - 2 - (iy[i] + PS / 2), gfx_col_scale(tc, 150));
        }
        for (int i = 0; i < det->npick; i++) if (ix[i] >= 0) {   // the icons on top
            const RunPick *p = &det->pick[i];
            gfx_rect_blend(ix[i] - PS / 2, iy[i] - PS / 2, PS, PS, RGB(0, 0, 0), 150);
            int ic = pick_icon(p);
            if (ic >= 0) gfx_icon(ic, ix[i], iy[i], 256);
        }
    }
    gfx_ftext(FA_SMALL, gx, gy + gh + 3, "0:00", RGB(110, 130, 165));
    gfx_ftext(FA_SMALL, gx + gw - gfx_ftext_width(FA_SMALL, tstr(u->time)), gy + gh + 3, tstr(u->time), RGB(110, 130, 165));
    {   const char *lg = det && det->ok ? "Icons: new items and units, evolutions, combos"
                                        : live ? "blue lines: every 10th level" : "";
        gfx_ftext(FA_SMALL, gx + gw / 2 - gfx_ftext_width(FA_SMALL, lg) / 2, gy + gh + (det && det->ok ? 17 : 3), lg, RGB(90, 130, 190)); }
}
// personal bests: this run against the character's best before it
static void run_tab_records(const RunResult *r, int y, int h)
{
    const RunSummary *u = &r->sum; const ClassRec *k = &s_prev_rec;
    int lx = RW_X + 18, ry = y + 8;
    static const int cx[3] = { 300, 420, 470 };
    gfx_ftext(FA_SMALL, lx, ry, "RECORD", RGB(110, 130, 165));
    gfx_ftext(FA_SMALL, RW_X + cx[0] - gfx_ftext_width(FA_SMALL, "THIS RUN"), ry, "THIS RUN", RGB(110, 130, 165));
    gfx_ftext(FA_SMALL, RW_X + cx[1] - gfx_ftext_width(FA_SMALL, "BEST BEFORE"), ry, "BEST BEFORE", RGB(110, 130, 165));
    u32 dps = u->time >= 30 ? u->dmg_total / u->time : 0;
    int bt = u->boss_time && u->area < NUM_LEVELS && u->diff < NUM_DIFF ? k->fastest[u->area][u->diff] : 0;
    struct { const char *k; u32 now, before; int time, lower; } rw[] = {
        { "Enemies defeated", u->kills, s_prev_kills, 0, 0 }, { "Time survived", u->time, s_prev_time, 1, 0 },
        { "Damage dealt", u->dmg_total, s_prev_dmg, 0, 0 }, { "Average DPS", dps, k->best_dps, 0, 0 },
        { "Meseta found", u->meseta, s_prev_meseta, 0, 0 }, { "Level reached", u->level, k->best_level, 0, 0 },
        { "Highest hit", u->best_hit, k->best_hit, 0, 0 }, { "Boss defeated at", u->boss_time, (u32)bt, 1, 1 },
    };
    int nrw = (int)(sizeof rw / sizeof rw[0]), nbest = 0;
    for (int i = 0; i < nrw; i++) {
        int yy = ry + 18 + i * 21;
        int has = rw[i].now > 0, beat = has && rw[i].before > 0 && (rw[i].lower ? rw[i].now < rw[i].before : rw[i].now > rw[i].before);
        gfx_ftext(FA_BODY, lx, yy, rw[i].k, RGB(160, 178, 210));
        const char *nv = !has ? "-" : rw[i].time ? tstr(rw[i].now) : num_commas(rw[i].now);
        const char *bv = !rw[i].before ? "-" : rw[i].time ? tstr(rw[i].before) : num_commas(rw[i].before);
        gfx_ftext(FA_BODY, RW_X + cx[0] - gfx_ftext_width(FA_BODY, nv), yy, nv, beat ? RGB(255, 255, 255) : RGB(200, 208, 225));
        gfx_ftext(FA_BODY, RW_X + cx[1] - gfx_ftext_width(FA_BODY, bv), yy, bv, RGB(130, 145, 175));
        if (beat) {
            nbest++;
            int bw2 = gfx_ftext_width(FA_SMALL, "NEW BEST") + 12, by = yy + CAP_MID_BODY - 8;   // 16 tall, centred on the row
            gfx_rect(RW_X + cx[2], by, bw2, 16, ((int)(s_t * 3) & 1) ? RGB(140, 105, 20) : RGB(110, 80, 15));
            gfx_frame(RW_X + cx[2], by, bw2, 16, RGB(255, 220, 90));
            gfx_ftext(FA_SMALL, RW_X + cx[2] + 6, by + 8 - CAP_MID_SMALL, "NEW BEST", RGB(255, 240, 160));
        }
    }
    // items that beat their own best run (this character)
    int iy = ry + 26 + nrw * 21, ni = 0;
    detail_head(lx, iy, RW_W - 36, "ITEM BESTS");
    for (int i = 0; i < NUM_ITEMS && ni < 4; i++) {
        if (!r->item_held[i] || !k->item_best[i] || r->item_raw[i] <= k->item_best[i]) continue;
        char b[96]; snprintf(b, sizeof b, "%s  %s damage  (best before %s)", g_items[i].name, num_commas(r->item_raw[i]), num_commas(k->item_best[i]));
        gfx_ftext(FA_BODY, lx + (ni & 1) * 0, iy + 18 + ni * 18, b, item_is_combo(i) ? COL_TIER_RED : RGB(235, 240, 250));
        ni++; nbest++;
    }
    if (!ni) gfx_ftext(FA_BODY, lx, iy + 18, "No item beat its best run this time.", RGB(110, 125, 150));
    (void)h; (void)nbest;
}
static int run_new_bests(const RunResult *r)   // the Records tab's badge count
{
    const RunSummary *u = &r->sum; const ClassRec *k = &s_prev_rec; int n = 0;
    u32 dps = u->time >= 30 ? u->dmg_total / u->time : 0;
    n += s_prev_kills && u->kills > s_prev_kills; n += s_prev_time && u->time > s_prev_time; n += s_prev_dmg && u->dmg_total > s_prev_dmg;
    n += k->best_dps && dps > k->best_dps; n += s_prev_meseta && u->meseta > s_prev_meseta; n += k->best_level && u->level > k->best_level;
    n += k->best_hit && u->best_hit > k->best_hit;
    if (u->boss_time && u->area < NUM_LEVELS && u->diff < NUM_DIFF) { u16 f = k->fastest[u->area][u->diff]; n += f && u->boss_time < f; }
    return n;
}
static void draw_run_view(const RunSummary *u, const RunResult *live, const RunDetail *det, int y)
{
    run_header(u, y);
    int nb = live ? run_new_bests(live) : 0;
    char rt[24]; snprintf(rt, sizeof rt, nb ? "Records (%d)" : "Records", nb);
    const char *tn[3] = { "Damage", "Run stats", rt };
    int nt = live ? 3 : 2;
    tab_row(SCREEN_W / 2, y + 46, 150, tn, nt, s_res_tab % nt, HOT_RTAB);
    if (s_res_ontabs) {   // results: the highlight sits on the tab bar
        int x0 = SCREEN_W / 2 - (nt * 150 + (nt - 1) * 6) / 2;
        gfx_cursor(x0 + (s_res_tab % nt) * 156 - 2, y + 46 - 2, 154, TAB_H + 4, s_t);
    }
    int py = y + 46 + TAB_H + 4, ph = live ? 394 - py : SCREEN_H - 40 - py;
    gfx_panel(RW_X, py, RW_W, ph);
    switch (s_res_tab % nt) {
    case 0: if (det && det->ok) run_tab_tree(u, det, py, ph); else { s_dmg_rows = s_dmg_vis = 0; run_tab_damage(u, py, ph); } break;   // runs before 0.9.31: the flat list
    case 1: run_tab_stats(u, live, det, py, ph); break;
    default: run_tab_records(live, py, ph); break;
    }
}

void menus_draw(void)
{
    gfx_ui(1);   // menus draw in the centred 4:3 column; backdrop() and title_bar() widen what spans the frame
    switch (s_mode) {
    case M_TITLE:
        backdrop();
        {   // logo: gradient letters over a soft glow, a rule of light between the words
            gfx_glow_ex(SCREEN_W / 2, 175, 260, 70, RGB(20, 50, 110));
            gfx_text_grad(SCREEN_W / 2 - gfx_text_width("RAGOL") * 6 / 2, 112, "RAGOL", RGB(230, 250, 255), RGB(60, 140, 240), 6);
            for (int x = 0; x < 420; x++) {
                int k = 255 - abs(x - 210) * 255 / 210;
                gfx_add_rect(SCREEN_W / 2 - 210 + x, 214, 1, 2, gfx_col_scale(RGB(140, 210, 255), k));
            }
            gfx_text_grad(SCREEN_W / 2 - gfx_text_width("SURVIVORS") * 3 / 2, 226, "SURVIVORS", RGB(255, 255, 255), RGB(170, 190, 220), 3);
        }
        if ((int)(s_t * 1.5f) & 1 || s_t < 0.5f) {
            if (key_name('A')) gfx_text_center(SCREEN_W / 2, 330, "Press SPACE", RGB(255, 255, 255));   // PC
            else {
                int w = gfx_text_width("Press START") + 20;
                gfx_button(SCREEN_W / 2 - w / 2, 330, 'S');
                gfx_text_shadow(SCREEN_W / 2 - w / 2 + 20, 330, "Press START", RGB(255, 255, 255));
            }
        }
        ui_hot(-UI_X0, -UI_Y0, FRAME_W, FRAME_H, 0);   // a click anywhere starts
        if (!s_note_seen && save_note()) gfx_text_center(SCREEN_W / 2, 384, save_note(), RGB(255, 200, 120));
        gfx_text_center(SCREEN_W / 2, 275, "A fan-made Survivor-like inspired by Phantasy Star Online", RGB(140, 160, 200));
        gfx_ui(0);   // the corners of the whole frame, 16 px in (TVs crop the edges); bottom left: the planet is on the right
        {
#ifdef NXDK
            const char *on = pssp_linked() ? "PSSP" : xbox_on_hdd() ? "XboxHDD" : "XBOX";
#else
            const char *on = pssp_linked() ? "PSSP" : "PC";   // (PSSP on PC: RS_PSSP, tests)
#endif
            char b[40]; snprintf(b, sizeof b, "Ver. " RS_VERSION " | %s", on);
            gfx_text_shadow(FRAME_W - 16 - gfx_text_width(b), 14, b, RGB(140, 160, 200));
            gfx_ftext_ex(FA_SMALL, 16, FRAME_H - 45, "Phantasy Star Online is a property of SEGA.", RGB(140, 160, 200), 256, 1);
            gfx_ftext_ex(FA_SMALL, 16, FRAME_H - 30, "SEGA is not affiliated with this game.", RGB(140, 160, 200), 256, 1);
            const char *k = key_name('Y'); snprintf(b, sizeof b, "%s: demo", k ? k : "Y");
            gfx_text((FRAME_W - gfx_text_width(b)) / 2, FRAME_H - 35, b, RGB(70, 85, 110));   // on the notice's last line, clear of the planet
        }
        gfx_ui(1);
#ifdef NXDK   // Xbox only: on PC most players use the keyboard, the hint was just noise
        if (!g_pad_ok && s_t > 2) gfx_text_center(SCREEN_W / 2, 360, "(no controller detected)", RGB(200, 120, 120));
#endif
        break;
    case M_HUB: {
        backdrop();
        title_bar("Pioneer 2");
        static const char *items[HUB_ITEMS] = { "Travel to Ragol", "MAG", "Materials", "Recipes", "Records", "Options", "Exit" };
        static const char *help[HUB_ITEMS] = { "Choose a class and descend to Ragol.", "Equip a MAG: its Photon Blast and stats go with you.",
                                               "Spend meseta on permanent upgrades.", "Every evolution and combo you have found.",
                                               "Your runs and clears.", "Volume, Photon Blast auto cast and more.", "Leave Ragol Survivors." };
        // menu list (smooth Tahoma, user 2026-12-05) on the left, an info card for the highlighted entry on the right
        gfx_window(36, 64, 292, 318, "Main Menu");
        for (int i = 0; i < HUB_ITEMS; i++) {
            int y = 94 + i * 40, on = i == s_hub_sel;
            if (on) gfx_cursor(52, y, 262, 36, s_t);
            ui_hot(52, y, 262, 36, i);
            // a small diamond in front of each entry, lit on the selected one
            int dx = 70, dy = y + 18;
            u32 dc = on ? RGB(150, 225, 255) : RGB(55, 80, 115);
            gfx_tri(dx - 5, dy, dx, dy - 5, dx + 5, dy, dc); gfx_tri(dx - 5, dy, dx + 5, dy, dx, dy + 5, dc);
            if (on) gfx_glow(dx, dy, 9, RGB(40, 90, 140));
            int slide = on ? (int)CLAMP(hub_since() * 60, 0, 6) : 0;   // 0..6 px, never further
            gfx_ftext_ex(FA_MENU, 86 + slide, y + 10, items[i], on ? RGB(255, 255, 255) : RGB(140, 158, 190), 256, 1);
            if (i == 3 && g_save.book_new && ((int)(s_t * 2) & 1 || on)) {   // a run revealed a recipe the book hasn't shown yet
                int nx = 86 + slide + gfx_ftext_width(FA_MENU, items[i]) + 10;
                gfx_rect(nx, y + 10, gfx_tiny_width("NEW", 2) + 8, 16, RGB(170, 40, 30));
                gfx_tiny(nx + 4, y + 13, "NEW", RGB(255, 240, 220), 2);
            }
        }
        hub_card(s_hub_sel);
        gfx_panel(36, 396, 568, 32);
        gfx_text_center(SCREEN_W / 2, 404, s_hub_sel == HUB_ITEMS - 1 && pssp_linked() ? "Return to Phantasy Star Online." : help[s_hub_sel], RGB(210, 225, 245));
        gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "A:Select|B:Title");
        break; }
    case M_CLASS: s_planet = 0; backdrop(); s_planet = 1; draw_class_select(); break;
    case M_SECID: s_planet = 0; backdrop(); s_planet = 1; draw_secid_select(); break;
    case M_AREA: s_planet = 0; backdrop(); s_planet = 1; draw_area_select(); break;
    case M_LEVEL: s_planet = 0; backdrop(); s_planet = 1; draw_level_select(); break;
    case M_RUN:
        { unsigned long long pt = prof_t(); gfx_ui(0); game_draw(); gfx_ui(1); prof_add(PF_GDRAW, pt); }   // the run uses the whole frame
        if (s_demo) {
            char b[48]; snprintf(b, sizeof b, "DEMO  %d fps", (int)g_fps);
            gfx_rect_blend(SCREEN_W / 2 - 90, SCREEN_H - 30, 180, 22, RGB(0, 0, 0), 150);
            gfx_text_center(SCREEN_W / 2, SCREEN_H - 27, ((int)(s_t * 2) & 1) ? b : key_name('A') ? "Press Space to play" : "Press A to play", RGB(255, 230, 120));
        }
        break;
    case M_RESULTS: draw_results(); break;
    case M_SHOP: draw_shop(); break;
    case M_RECORDS: draw_records(); break;
    case M_RECIPES:
        s_planet = 0; backdrop(); s_planet = 1;
        title_bar("Recipes");
        book_draw(2, 50, 636, 392, s_t);
        gfx_prompts(SCREEN_W / 2, SCREEN_H - 24, "B:Back");
        break;
    case M_MAG: s_planet = 0; backdrop(); s_planet = 1; draw_mag_menu(); break;
    case M_COLOR: s_planet = 0; backdrop(); s_planet = 1; draw_color(); break;
    case M_MAGLOOK: case M_MAGCOL: s_planet = 0; backdrop(); s_planet = 1; draw_pick(); break;
    case M_PBMENU: s_planet = 0; backdrop(); s_planet = 1; draw_pbmenu(); break;
    case M_MATCLASS: s_planet = 0; backdrop(); s_planet = 1; draw_mat_class_select(); break;
    case M_OPTIONS:
        s_planet = 0; backdrop(); s_planet = 1;
        title_bar("Options");
        options_draw(56, s_opt_sel, s_t, 1);
#ifdef NXDK   // Xbox only: which audio path is playing (meaningless on PC)
        gfx_text_center(SCREEN_W / 2, SCREEN_H - 22, audio_follows_system_volume() ? "Master: console / emulator volume"
                                                                                  : "Master: direct AC97 (no emulator volume)", RGB(110, 125, 150));
#endif
        break;
    }
    gfx_ui(0);
}
