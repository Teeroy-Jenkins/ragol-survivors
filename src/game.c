// The run: player, enemies, weapons, pickups, level-ups, HUD.
#include "common.h"
#include "rgpu.h"   // rg_cat: vertex categories

#define MAX_ENEMIES 400
#define MAX_SHOTS 600
#define MAX_ESHOTS 200
#define MAX_PICKUPS 800
#define MAX_FX 300
#define MAX_NUMS 300                  // damage numbers: a late full-build crowd has up to about this many up, most of them off the screen
#define MAX_BOXES 12
#define MAX_SLOTS 6
#define GEAR_BARRIER 0                // P.gear[]: barrier first (HUD unit row slot 0), then armor
#define GEAR_ARMOR 1
#define MAX_LV 8
#define RUN_TIME CFG_RUN_TIME

#define GRID_CELL 64
#define GRID_N 40

enum { ST_RUN, ST_LEVELUP, ST_REDBOX, ST_PAUSE, ST_DEAD, ST_CLEAR };

typedef struct {
    float x, y, kx, ky;           // position, knockback velocity
    float hp, maxhp, dmg, speed;
    float flash, frozen, confused, t, t2, tx, ty, anim;
    float knock_cd, knock_m;      // 0.9.5: knockback window left (s) + the strongest push taken in it
    u32 hits[8];
    u32 bbit;                     // bosses, Vol Opt's parts and elites: their own bit in every shot's bhit (0 = none: hits[] is enough)
    float chase;                  // red box runner: s you have gone after it, up to CFG_REDBOX_CHASE_SECS
    u8 type, alive, hitpos, state, dir;
    u8 hunt;                      // Canane / Canadine: 1 = locked on and chasing (drawn horizontal, PSO wait02), 0 = searching (upright)
    u8 freeze_n;                  // 0.9.5: times frozen (each freeze lasts CFG_FREEZE_DR shorter, up to CFG_FREEZE_DR_MAX)
    u8 confuse_n;                 // 0.9.7: times confused (each confusion lasts CFG_CONFUSE_DR shorter, up to CFG_CONFUSE_DR_MAX)
    u8 revived;                   // a Dubchic its Dubswitch brought back: no exp / meseta / drops the second time
    u8 lost;                      // Hildebear / Delsaber: rock or a push has put its landing mark out of reach (mark gone, no slam)
    u8 elite;                     // endless elite: gold outline, CFG_ELITE_* HP / damage / rewards, always a red box
} Enemy;

enum { SK_BULLET, SK_ARC, SK_LINE, SK_BOOMERANG, SK_ORBIT, SK_BLAST, SK_NOVA, SK_TRAP, SK_HOMING, SK_WAVE, SK_PATCH };
// SK_WAVE: Katana crescent rolling out from where it was cut (r grows to len); SK_PATCH: a burning patch on the ground
#define SF_FREEZE 1
#define SF_CONFUSE 2
#define SF_MEGID 4
#define SF_KNOCK 8
#define SF_EXPLODE 16      // spawn a blast when it dies (Foie)
#define SF_ALWAYS_CRIT 32
#define SF_SHELL 64        // Bazooka shell: flies over enemies, explodes where it lands (life end)
#define SF_SPLIT 128       // its blast splits into 3 more (Cannon Rouge, inherited by Baranz Launcher's every 3rd shell)
#define SF_FORK 256        // a Heavenly/Arms fork: never splits again (0.9.32)
// PC test (RS_SIGLOG): how often each 0.9.32 perk fired. 0 opener 1 Mind burst 2 forks 3 adrenaline 4 second wind
// 5 Ability recompute 6 Luck stack 7 Mag vacuum 8 Battle cut 9 shards 10 TP blast 11 freeze pass 12 flow stacks
static int s_perk_n[13];
#define PERK(k) (s_perk_n[k]++)
#define SF_PROC 512        // a unit perk's own hit (Mind burst, TP crit blast, Technique shards): can't crit, sets off no perks

typedef struct {
    float x, y, vx, vy, life, maxlife, dmg, r, ang, angw, len, delay, rehit, rehit_t, chance, blast_r;
    int pierce, kind, flags, item, target, alive;
    int owner;                    // item credited with the damage (combo rares and gear fire their parts' shots: item = look)
    u32 sid, bhit;                // bhit: the big foes (Enemy.bbit) this sid has hit
    // fading tail (effects pass 2026-12-14): where it was over the last TAIL_N 60ths of a second (th = newest)
#define TAIL_N 16
    float tx[TAIL_N], ty[TAIL_N], tacc;
    u8 tn, th;
} Shot;
#if defined(NXDK) && (defined(CFG_TEST_AREA) || defined(CFG_TEST_T0))
#define getenv_test(n) (!strcmp(n, "RS_GOD"))   // Xbox GPU test ISOs: no damage
#elif defined(NXDK)
#define getenv_test(n) 0
#else
#define getenv_test(n) (getenv(n) != NULL)
#endif
static int s_rscroll;              // level-up recipe panel: first row shown (Up / Down while it has the focus, mouse wheel)
static int s_rfocus, s_rtotal;     // 1 = Right moved the cursor into that panel; s_rtotal = its recipes (last frame)
static int s_rpanel[4];            // that panel's x, y, w, h as drawn last frame (0 size = not shown)
static int s_owner = -1;          // >= 0: shots made now are credited to this item (see shot_add)

typedef struct { float x, y, vx, vy, life, dmg, r; int alive, src, kind; float turn, burst; } EShot;   // src = E_* that fired it (death text); turn: missile rad/s (0 = CFG_MISSILE_TURN); burst: Dal Ra Lie's mine, damage of each bullet it bursts into
#define PBS_PILLAR (-3)      // Shot.item: a Pilla pillar
#define PBS_BOLT (-4)        // Shot.item: a Golla lightning strike
static float pbs_boss(int i);
enum { ES_BALL, ES_MISSILE, ES_LASER, ES_ICE };   // kind: fireball (default) / Garanz homing missile / Gillchic laser bolt / Barta (chills you, drawn as a ball)

enum { PK_EXP, PK_MESETA, PK_MONOMATE, PK_TRIMATE, PK_TELEPIPE, PK_SCAPE, PK_REDBOX, PK_CELL };
typedef struct { float x, y, value; int type, alive; float magnet, t; } Pickup;   // magnet: 0 = lying, else 60ths of a second pulled in; t: age (a telepipe arms after 0.8 s)

enum { FX_LINE, FX_RING, FX_FLASH, FX_SPARK, FX_TEXT, FX_CORPSE, FX_PIPE, FX_PBWAVE, FX_SLAM };   // FX_SLAM: a foe's slam on the floor, widening to the area it hit
typedef struct { float x, y, x2, y2, life, maxlife, r; u32 color; int kind, alive, spr, flip; const char *text; } Fx;
typedef struct { float x, y, life, age; int value; u32 color; int alive; short en; u16 gen; u8 crit, kill, mine; } Num;   // mine: damage you took (always shown); en, gen: the foe it belongs to (num_hit; en -1 = none)
typedef struct { float x, y; int alive; } Box;

typedef struct { int id, lv, evo; float timer, aux_t; int aux_n, combo, tgt; u16 tgt_gen; } Slot;   // combo: HUmar swing count; tgt, tgt_gen: the foe a Foie volley is aimed at

typedef struct {
    float x, y, fx, fy;               // position, facing (unit)
    int dir;
    float hp, maxhp, armor, speed;
    int level, exp, exp_next;
    float invuln, hurt_flash, regen;
    Slot slots[MAX_SLOTS]; int nslots;
    Slot gear[2];                 // [GEAR_BARRIER], [GEAR_ARMOR]; id -1 = empty
    int unit_lv[NUM_UNITS]; int nunits;
    int unit_evo[NUM_UNITS];      // Heavenly (fused units are always Heavenly)
    float shield;                 // Resta / Snow Queen / Sacred Cloth: takes hits before your HP (<= shield_max())
    float shield_cd, sacred_t;    // broken: time until it can be gained again; Sacred Cloth: time until a kill counts again
    float plasma_t;               // Plasma Barrier / Yata Mirror: time until it can delete the next enemy shot
    float crit_dmg, proj_k, melee_knock;   // crit multiplier, shot speed (guns, techs), melee push
    float knock_k;                // Psy Armor: knockback on every hit (1 = none; +12.5% per level, Lv8 = x2) (0.9.2)
    float slow_r, slow;           // Hard Shield / Shield of Delsaber: foes within slow_r move (1 - slow) as fast
    int chain_bonus;              // Shock Frame / Electro Frame: lightning chains to more foes
    int bubbles, bubble_max;      // Barrier / Kasami Bracer charges
    float pb, mylla_t;            // mylla_t: Mylla & Youlla buff time left
    // class signatures (2026-12-10c): RAmarl gun buff, FOmarl Shifta/Deband, HUnewearl cooldown budget, FOmar cast count, FOnewm last element
    float medic_t, shifta_t, sb_budget; int tech_casts, last_elem;
    // 0.9.32: FOnewm element stacks (timer per element 1-5), Heavenly Legs adrenaline, Heavenly Luck crit stacks, Heavenly HP save used
    float flow_t[6], adren_t, luck_t[10]; int second_wind;
    // run options unlocked by the equipped MAG's level at the start of the run (mag_unlock): 0 = not unlocked, the prompt is hidden
    int scapes, rerolls;          // rerolls: level-up re-rolls left this run (Y)
    int rb_rerolls;               // red box level roll re-rolls left this run (Y on the red box screen)
    int banishes; u8 banished[(NUM_ITEMS + NUM_UNITS + 7) / 8];   // VS-style Banish (X): removes an offer from this run's pool; bit = item, NUM_ITEMS + unit (was a u64: unit bits overflowed it)
    int can_reroll, can_rbreroll, can_banish, can_skip;   // unlocked at all (the counts can run out)
    float chill_t;                // Barta / Dark Falz freeze: moving slowed while > 0 (CFG_CHILL_*)
    float haste_t, bubble_t, gear_cd; int bubble;   // Cross Armor speed burst, Barrier bubble (bubble_t = recharge), shock/freeze cooldown
    // derived
    float m_wdmg, m_tdmg, m_cd, m_area, m_tarea, m_speed, crit, luck, pickup_r, pb_rate, dodge;
    float brave, exp_mult, dmg_taken;            // (regen: Regenerate Gear, HP/s)
    int gun_count, gun_pierce;
    float m_gun;                  // extra gun damage (MAG DEX)
    float m_melee;                // extra melee damage (MAG POW)
    float m_trap;                 // extra trap damage (androids: MAG MIND, as techniques for the others)
    // split stats (session 38): final multipliers per item kind (K_*) and per Photon Blast. recompute() builds them
    // from the shared values above, so new units / gear / passives can boost one kind ("gun cooldown -5%") or one PB
    float dmg_k[NUM_KINDS], cd_k[NUM_KINDS], area_k[NUM_KINDS];
    float pb_boost[NUM_PB];       // extra charge rate for one PB (added to pb_rate); the PB's base rate is g_pbs[].charge
    // the equipped MAG (fixed for the run: its EXP is added to the save when the run ends)
    int mag, mag_lv, mag_pb;      // mag_pb: PB_* or -1 (MAG below Lv10: no Photon Blast)
    int mag_st[NUM_MAG_STATS];
    float mag_x, mag_y, mag_fx, mag_fy;   // where it floats (ground position) and its smoothed facing
    float walk_t;
    int moving;
} Player;

static RunConfig s_cfg;
// Ultimate (difficulty 3, ULTIMATE_DRAFT.md): a longer run, its own late waves / events, Ultimate looks and attacks
static int is_ult(void) { return s_cfg.diff == 3; }
static float run_portal_time(void) { return !is_ult() ? CFG_RUN_TIME : s_cfg.area == AREA_RUINS ? CFG_RUN_TIME_ULT_RUINS : CFG_RUN_TIME_ULT; }
static float endless2_start(void) { return is_ult() ? run_portal_time() + CFG_ULT_ENDLESS2_AFTER : CFG_ENDLESS2_START; }
// the run's wave rows and events: the stage's own, and on Ultimate the ones before 15:00 + the Ultimate late ones
static int run_nwaves_base(const AreaDef *a) { int n = 0; if (!is_ult()) return a->nwaves; while (n < a->nwaves && a->waves[n].t1 <= 900) n++; return n; }
static int run_nwaves(void) { const AreaDef *a = &g_areas[s_cfg.area]; return run_nwaves_base(a) + (is_ult() ? a->nult_waves : 0); }
static const WaveDef *run_wave(int i) { const AreaDef *a = &g_areas[s_cfg.area]; int nb = run_nwaves_base(a); return i < nb ? &a->waves[i] : &a->ult_waves[i - nb]; }
static int run_nevents_base(const AreaDef *a) { int n = 0; if (!is_ult()) return a->nevents; while (n < a->nevents && a->events[n].t < 900) n++; return n; }
static int run_nevents(void) { const AreaDef *a = &g_areas[s_cfg.area]; return run_nevents_base(a) + (is_ult() ? a->nult_events : 0); }
static const EventDef *run_event(int i) { const AreaDef *a = &g_areas[s_cfg.area]; int nb = run_nevents_base(a); return i < nb ? &a->events[i] : &a->ult_events[i - nb]; }
static RunResult s_res;
static Player P;
// run stats for the results screen + Records (2026-12-13). kills / got follow s_item_dmg (moved into combos), kraw = the item itself
static u32 s_item_kills[NUM_ITEMS], s_item_kraw[NUM_ITEMS], s_pb_kills, s_pb_cast_n, s_crit_n, s_redbox_n, s_boss_n;
static float s_item_got[NUM_ITEMS];   // second the item came into the run (-1 = never)
static u8 s_item_evo_n[NUM_ITEMS];
// 0.9.31 damage breakdown (results tree, BALLxPIT style) + pick-up times (graph icons): per item and evolution stage
// (0 base, 1 evolved / combo made, 2 second evolution) what it dealt, when the stage began and when a combo ate it
static float s_stage_dmg[NUM_ITEMS][3], s_stage_t[NUM_ITEMS][3], s_item_gone[NUM_ITEMS];
static u32 s_stage_kills[NUM_ITEMS][3];
static u8 s_item_stage[NUM_ITEMS];
static RunPick s_picks[RS_PICKS]; static int s_npick;
static float s_dmg_taken, s_healed, s_best_hit, s_dist, s_dist_x, s_dist_y; static int s_best_hit_item = 254, s_died;
#define DMG_STEPS 200                 // damage-graph buckets
static float s_dmg_step[DMG_STEPS];
static int s_dmg_sec = 10;            // seconds per bucket (10 at run start)
// damage v dealt at run time t. Past the last step (33:20 at first) the steps are joined in pairs, twice as long each
static void dmg_step_add(float t, float v)
{
    while (t >= (float)DMG_STEPS * s_dmg_sec) {
        for (int i = 0; i < DMG_STEPS / 2; i++) s_dmg_step[i] = s_dmg_step[2 * i] + s_dmg_step[2 * i + 1];
        memset(s_dmg_step + DMG_STEPS / 2, 0, sizeof s_dmg_step / 2); s_dmg_sec *= 2;
    }
    s_dmg_step[(int)(t / s_dmg_sec)] += v;
}
// damage over time: the steps of a run `time` s long squeezed (or stretched) into RS_GRAPH points, damage per second
static void graph_build(RunSummary *u, float time)
{
    if (time > (float)DMG_STEPS * s_dmg_sec) dmg_step_add(time, 0);   // no damage since the last step filled: join here
    int nb = (int)MINF(DMG_STEPS, ceilf(time / s_dmg_sec)); if (nb < 1) nb = 1;
    float pt[RS_GRAPH], peak = 0;
    for (int k = 0; k < RS_GRAPH; k++) {
        int b0 = k * nb / RS_GRAPH, b1 = (k + 1) * nb / RS_GRAPH; if (b1 <= b0) b1 = b0 + 1;
        float sum = 0; for (int b = b0; b < b1 && b < DMG_STEPS; b++) sum += s_dmg_step[b];
        float secs = (b1 - b0) * (float)s_dmg_sec;
        if (b1 >= nb) { float last = time - (nb - 1) * s_dmg_sec; secs -= s_dmg_sec - CLAMP(last, 1, s_dmg_sec); }   // the last step is partial
        pt[k] = sum / MAXF(secs, 1); if (pt[k] > peak) peak = pt[k];
    }
    u->graph_peak = (u32)MINF(peak, 4.0e9f);
    for (int k = 0; k < RS_GRAPH; k++) u->graph[k] = peak > 0 ? (u8)(pt[k] * 255 / peak + 0.5f) : 0;
}
static u16 s_lv_time[100]; static int s_nlv;
static float heal_note_pre;
static void heal_note(float before) { if (P.hp > before) s_healed += P.hp - before; }
static int s_yb_lean[3] = { -1, -1, -1 };   // Yellowboze: leans rolled at the run start (one weapon, gun, tech / trap)
static float s_cast_k = 1;
static int s_sig_n __attribute__((unused)); static float s_sig_sum __attribute__((unused));   // test log (RS_SIGLOG): signature triggers / summed bonus this run                  // this cast's own multiplier (HUmar finisher, FOnewm flow), applied in wdmg
#ifndef NXDK
static int s_neutral;   // PC balance test RS_NEUTRAL=1: no class passive / stats / role bonus / Section ID perk (items judged on their own)
static int s_runtest; static void runner_test_report(void);
static int s_leapstat;  // PC test RS_LEAPSTAT=1: log how leaps end (leap_done)
#else
#define s_neutral 0
#endif
static int sid(void) { return s_neutral ? -1 : secid_effective(s_cfg.cls, s_cfg.secid); }   // the Section ID whose perks apply
static int passive(void) { return s_neutral ? -1 : g_classes[s_cfg.cls].passive; }
static Enemy s_en[MAX_ENEMIES];
static u16 s_en_gen[MAX_ENEMIES];   // goes up with every spawn: a new foe isn't taken for the one that had its slot (damage numbers)
static Shot s_sh[MAX_SHOTS];
static EShot s_es[MAX_ESHOTS];
// Dubswitch (Mine): wrecks of fallen Dubchics, each restarted by switch sw (s_en index) at time t
#define MAX_REVIVE 48
typedef struct { float x, y, t; int sw; } Revive;
static Revive s_rv[MAX_REVIVE];
static int s_nrv;
// a monster shot's colours by who fired it: rim, body, heart (fire by default)
static void eshot_cols(const EShot *e, u32 *c0, u32 *c1, u32 *c2)
{
    int src = e->src;
    *c0 = RGB(150, 40, 10); *c1 = RGB(255, 150, 50); *c2 = RGB(255, 250, 200);
    if (e->kind == ES_ICE) { *c0 = RGB(30, 90, 160); *c1 = RGB(140, 215, 255); *c2 = RGB(235, 250, 255); }
    else if (e->kind == ES_LASER && (src == E_DARK_GUNNER || src == E_GILLCHIC)) { *c0 = RGB(10, 60, 150); *c1 = RGB(60, 160, 255); *c2 = RGB(215, 240, 255); }   // PSO's blue photon
    else if (e->kind == ES_LASER && src == E_CHAOS_SORCERER) { *c0 = RGB(120, 100, 10); *c1 = RGB(255, 230, 70); *c2 = RGB(255, 255, 220); }   // Zonde
    else if (e->kind == ES_LASER) { *c0 = RGB(160, 20, 20); *c1 = RGB(255, 70, 60); *c2 = RGB(255, 230, 220); }
    else if (e->kind == ES_MISSILE) { *c0 = RGB(150, 60, 10); *c1 = RGB(255, 140, 50); *c2 = RGB(255, 240, 200); }
    else if (src == E_POISON_LILY || src == E_NAR_LILY) { *c0 = RGB(70, 20, 90); *c1 = RGB(190, 90, 220); *c2 = RGB(240, 210, 255); }
    else if (src == E_GRASS_ASSASSIN) { *c0 = RGB(30, 70, 20); *c1 = RGB(150, 220, 110); *c2 = RGB(235, 255, 220); }
    else if (src == E_FALZ3) { *c0 = RGB(50, 10, 80); *c1 = RGB(170, 70, 255); *c2 = RGB(240, 210, 255); }   // Megid
    else if (src == E_DEROLLE) { *c0 = RGB(110, 20, 80); *c1 = RGB(255, 110, 210); *c2 = RGB(255, 240, 255); }
    else if (src == E_DARK_BELRA) { *c0 = RGB(90, 60, 20); *c1 = RGB(230, 180, 80); *c2 = RGB(255, 240, 200); }   // rocket fist
}
// Monster shots stand apart from yours (0.9.31, user 2026-12-18: some looked like player shots): a dark backing under
// the light (yours are pure light) and a thin pulsing red / magenta danger rim. back = before the shot, else after.
static float s_anim;   // (defined below)
static void eshot_mark(int sx, int sy, int R, int i, int back)
{
    if (back) { gfx_ellipse_blend(sx, sy, R + 2, R + 2, RGB(0, 0, 0), 150); return; }
    float k = 0.5f + 0.5f * sinf(s_anim * 9 + i * 1.3f);
    u32 c = RGB(255, (int)(40 + 30 * k), (int)(70 + 150 * k));   // red <-> magenta
    gfx_ring(sx, sy, R + 3, 1, gfx_col_scale(c, (int)(170 + 86 * k)));
    gfx_glow_ring(sx, sy, R + 4, 2, 256, gfx_col_scale(c, (int)(90 + 80 * k)));
}
// Gillchic + Dark Gunner: a short photon laser, CFG_LASER_BOLT_LEN px long: blue as in PSO, inside the thin red edge
// monster shots wear (user 2026-12-24: look A, rounded)
static void bolt_pill(float x, float y, float nx, float ny, float h, float w, u32 c)   // solid bar with round ends, 2h long and 2w thick
{
    // the ends are half circles of radius w, drawn with their corners at 30 and 90 degrees
    static const float ea[8] = { 0, 0.866f, 0.866f, 0, 0, -0.866f, -0.866f, 0 }, eb[8] = { 1, 0.5f, -0.5f, -1, -1, -0.5f, 0.5f, 1 };
    float px[8], py[8], m = h - w;
    for (int k = 0; k < 8; k++) {
        float a = (k < 4 ? m : -m) + ea[k] * w * 1.1f, b = eb[k] * w;
        px[k] = x + nx * a - ny * b; py[k] = y + ny * a + nx * b;
    }
    for (int k = 1; k < 7; k++) gfx_tri(px[0], py[0], px[k], py[k], px[k + 1], py[k + 1], c);
}
static void draw_photon_bolt(int sx, int sy, float nx, float ny, int i)
{
    float h = CFG_LASER_BOLT_LEN * 0.5f, k = 0.5f + 0.5f * sinf(s_anim * 9 + i * 1.3f), x = sx + 0.5f, y = sy + 0.5f;
    bolt_pill(x, y, nx, ny, h + 2.5f, 4.4f, RGB(24, 0, 8));   // dark casing, blue glow round it
    gfx_beam(x - nx * (h + 2), y - ny * (h + 2), x + nx * (h + 2), y + ny * (h + 2), 7.0f, RGB(20, 60, 190));
    bolt_pill(x, y, nx, ny, h + 1.5f, 3.4f, RGB(255, (int)(40 + 40 * k), (int)(60 + 80 * k)));
    bolt_pill(x, y, nx, ny, h + 0.4f, 2.4f, RGB(20, 115, 255));
    gfx_beam(x - nx * (h - 2), y - ny * (h - 2), x + nx * (h - 2), y + ny * (h - 2), 2.4f, RGB(130, 150, 40));   // light blue heart
}
static EShot *eshot_add(float x, float y, float vx, float vy, float life, float dmg, float r, int src, int kind)
{
    for (int k = 0; k < MAX_ESHOTS; k++) if (!s_es[k].alive) { s_es[k] = (EShot){ x, y, vx, vy, life, dmg, r, 1, src, kind, 0 }; return &s_es[k]; }
    return NULL;
}
static Pickup s_pk[MAX_PICKUPS];
static Fx s_fx[MAX_FX];
static Num s_num[MAX_NUMS];
#ifndef NXDK
static unsigned s_numstat[3];     // PC test (RS_NUMSTAT): damage numbers asked for / added to one already up / pushed out early or never placed
#define NUMSTAT(k) (s_numstat[k]++)
#else
#define NUMSTAT(k) ((void)0)
#endif
static Box s_box[MAX_BOXES];
static int s_npk;                 // live pickups
static const char *s_hurt_by __attribute__((unused)) = "?";  // last damage source (autoplay log)
// what hit you last, for the line under YOU DIED: enemy type (E_*, -1 = none) + how (DK_*)
enum { DK_TOUCH, DK_LUNGE, DK_SLAM, DK_SHOT, DK_DIVE, DK_SWARM, DK_BEAM };
static int s_hurt_enemy = -1, s_hurt_kind, s_kill_enemy = -1, s_kill_kind;   // s_kill_*: the hit that killed you (later hits of the same frame used to replace it)
static int s_state, s_redbox_ret;       // s_redbox_ret: state to return to after the red box screen
static float s_time, s_spawn_acc, s_box_t, s_state_t;
// s_time = the run clock (waves, events, the timer); with the boss portal open it stands still only once no enemies are left, and until the boss
// lands in the arena (user 2026-12-09). s_anim always runs: animations, pulses, the bot's own pacing.
static float s_anim;
static float s_gem_streak, s_gem_streak_t;   // gem pickups in a row raise the chime pitch
static int s_eq_col, s_eq_row;      // pause menu: the Equipment cursor (s_pause_sel 4 = in the Equipment window)
#define EQ_COLS 3
static int eq_list(int col, int *out);
static int s_pause_sel, s_quit_confirm, s_pause_opts, s_opt_sel, s_pause_recipes;   // pause menu (s_pause_opts: the Options page is open)
static const char *s_toast; static float s_toast_t;               // short centred message (auto cast on / off)
static float s_lvl_flash, s_pause_fps, s_pipe_flash;    // s_pause_fps: frame rate when the run was paused
static float s_pbg_t = -1;   // Photon Blast floor glyph: seconds since the cast (-1 = none)
static int s_next_event, s_kills, s_boss_idx, s_boss_spawned, s_pending_levels;
static u32 s_meseta, s_sid;
static int s_grid_head[GRID_N * GRID_N], s_grid_next[MAX_ENEMIES];
static float s_grid_x0, s_grid_y0, s_grid_pad;   // pad: the biggest ordinary foe alive, by radius (gather looks that much further)
static int s_vis[MAX_ENEMIES], s_nvis;
static int s_alive_count;
static int s_cam_x, s_cam_y;
static int on_screen(float x, float y) { int sx = (int)x - s_cam_x, sy = (int)y - s_cam_y; return sx >= 0 && sx < FRAME_W && sy >= 0 && sy < SCREEN_H; }
static float s_shake;
static u32 s_mag_exp;             // EXP the equipped MAG earned this run
// MAG cells (cosmetics): grey crates drop at most one per run, CELL_CHANCE per crate while cells are left
// (aimed at ~1 run in 2.5). Picking it up unlocks its MAG look at once.
#define CELL_CHANCE CFG_CELL_CHANCE   // bots break ~2 crates a minute (6-31 a run, ~18 average): ~40% of runs, ~60% of full clears
static int s_cell_dropped, s_cell_found; static int s_crates __attribute__((unused));
static int s_spr_mag[2][8];       // the equipped MAG's look, per piece (2 = a pair), dirs 0-7 (5-7 = -1: mirrored)
static const MagPlace *s_mag_place; // where its pieces float (PSO's placement)
static int s_mag_tail;              // the look is a tail (Panzer's / Devil's): fixed to the hips, no lag, sorted by facing
// Boss portal + arena (user 2026-12-05): at 15:00 a red boss portal opens near you instead of the boss. Step in
// and you warp into a walled copy of PSO's Dragon room (a round pit, ARENA_R radius, cliff face along the far
// half like PSO's crater; round since 2026-12-05, user), where the boss spawns. Its death clears the area and opens a second portal in the middle:
// step in to go back out to where you left and keep going (endless, ramping VS-style); Start > End run ends it.
#define ARENA_R 540             // the procedural pit's radius; the baked one (arena_map.dat) brings its own radii
static int s_arx = ARENA_R, s_ary = ARENA_R;   // pit half axes in screen px (2026-12-12: an ellipse = a round crater seen at 40 deg)
#define ARENA_W (2 * s_arx)     // bounding box, for the camera
#define ARENA_H (2 * s_ary)
// distance from the pit centre to its rim along the direction (dx, dy), r = its length
static float arena_rim(float dx, float dy, float r)
{
    float u = dx / (r * s_arx), v = dy / (r * s_ary);
    return 1.0f / sqrtf(u * u + v * v);
}
#define ARENA_OFF 6000.0f        // the arena sits this far south of where you left (never on screen together)
enum { PORTAL_NONE, PORTAL_BOSS, PORTAL_EXIT };
#define PORTAL_VIEW_MARGIN 110   // the warp's half size + its frame: it opens fully out of view
#define PORTAL_CLEAR_R 90        // no scenery within this of the warp
static int s_portal; static float s_portal_x, s_portal_y, s_portal_t;
static int s_arena; static float s_arena_cx, s_arena_cy, s_ret_x, s_ret_y, s_boss_wait;
// the Cave's boss arena is De Rol Le's raft (user 2026-12-11): the raft stays put while the sewer scrolls past
static int s_raft; static float s_raft_scroll;
#define RAFT_HOLD_X (RAFT_HW - 16)   // the deck's walkable half width
#define RAFT_HOLD_TOP 96             // walkable above the deck centre
#define RAFT_HOLD_BOT 90             // ... and below it (the front face shows under that)
#define RAFT_SCROLL_SPEED 150.0f     // px/s the water and walls slide past
// De Rol Le's hazards on the deck (beam lanes, falling debris)
// endless field hazards (stage flavour): HZ_FIRE Dragon fire rain (Forest), HZ_JUNK cave-in (Cave), HZ_LASER Vol Opt's
// security lasers across the field (Mine; a = angle), HZ_DARK Dark Falz's shadow blasts (Ruins; r = radius)
enum { HZ_BEAM, HZ_JUNK, HZ_FIRE, HZ_LASER, HZ_DARK, HZ_FROST, HZ_LEAP };   // HZ_LEAP: Ultimate Dal Ra Lie's crash lane across the raft   // HZ_FROST: Ultimate Sil Dragon's frost patch
typedef struct { int kind, alive; float x, y, t, warn, fire, dmg, a, r; } Hazard;
#define MAX_HAZ 32
static Hazard s_hz[MAX_HAZ];

// Round attacks on the floor (0.9.8.3): what the ring shows is what hits, r wide and r * VO_CP high. The ring drawn, the
// hit test (in_ring) and the impact ring (FX_SLAM) of an attack share its radius and its centre.
#define VO_CP 0.643f                       // depth squash of the camera
#define RING_SQ ((int)(VO_CP * 256))       // ... as gfx_glow_ring takes it
enum { R_DELSABER = 56, R_BELRA = 90, R_HILDE = 70, R_ROCK = 40 };   // R_ROCK: HZ_JUNK and HZ_FIRE; HZ_DARK and HZ_FROST carry their own (r)
static int in_ring(float x, float y, float r) { float dx = P.x - x, dy = (P.y - y) / VO_CP; return dx * dx + dy * dy < r * r; }

// keeps a point inside the round arena: 'side' px clear of the rim, 'top' px along the far (cliff) half
static void vo_hold(float *x, float *y, float side, float top);
static float s_bf_t0, s_bf_p2;   // PC test log: when the boss fight began / Vol Opt's phase 2 began (BOSSFIGHT line)
static struct VoRoomFlag { int on; } s_vo_room;
// Dark Falz's fight (fz_update): phases, its own hazards (telegraphed blasts, freezing lanes)
enum { FZ_P1 = 1, FZ_P2, FZ_P3, FZ_P4, FZ_P5, FZ_WON };   // FZ_P5: Ultimate only (form 3 in the glyph circle)
enum { FZH_BLAST, FZH_ICE, FZH_GRANTS, FZH_SLASH };   // phase 5: Grants pillar (as a blast), arm slash (as a lane)
enum { FZ5_GRANTS = 1, FZ5_MEGID, FZ5_SLASH };
#define MAX_FZH 24
#define FZ_BIRDS 5
typedef struct { int kind, alive; float x, y, x2, y2, t, warn, fire, r, dmg; int hit; } FzHaz;
static struct { int on, phase, trans, skip, music, scatter, hold, form2, down; float t, tt, anim, night, ring, dmg, goal, flash, dark, obel_a, swirl,
    atk_blast, atk_ice, atk_orb, atk_darv, spawn_t, ang, camk, camx, camy, tot, tot2, bx[FZ_BIRDS], by[FZ_BIRDS], bv[FZ_BIRDS],
    odir, turn_t, stop_t, p2_blast,
    p5in, atk5, up, tell, pose_t, glyph; int n5, kind5, pose5, pack5; } s_fz;   // phase 5: intro / next attack / risen / tell left / pose clock / glyph fade-in; attacks made, current one, pose (1 point 2 cast 3 4 slashes), form 3 pack in   // 0.9.32: phase 4 circling direction / next stop / stop left; phase 2 blast timer
static FzHaz s_fzh[MAX_FZH];
static int s_fz_room;
static void fz_boss_down(int i);
static void arena_hold(float *x, float *y, float side, float top)
{
    if (s_vo_room.on) { vo_hold(x, y, side, top); return; }
    if (s_raft) {   // the raft's deck: a rectangle
        *x = CLAMP(*x, s_arena_cx - RAFT_HOLD_X, s_arena_cx + RAFT_HOLD_X);
        *y = CLAMP(*y, s_arena_cy - RAFT_HOLD_TOP, s_arena_cy + RAFT_HOLD_BOT);
        (void)side; (void)top; return;
    }
    float dx = *x - s_arena_cx, dy = *y - s_arena_cy, r = sqrtf(dx * dx + dy * dy);
    if (r < 1) return;
    float lim = arena_rim(dx, dy, r) - (dy < 0 ? side + (top - side) * (-dy / r) : side);
    if (r > lim) { *x = s_arena_cx + dx * lim / r; *y = s_arena_cy + dy * lim / r; }
}
static void arena_enter(void);
static void arena_exit(void);
static int s_boss_beaten; static float s_beaten_t __attribute__((unused)), s_beaten_a __attribute__((unused)), s_clear_banner;   // s_beaten_a: on s_anim (the run clock stands still after the boss)
static int s_endless, s_endless_ev_i, s_endless_dragons; static float s_endless_t0, s_endless_ev_t, s_endless_dragon_t;
#define ENDLESS_MIN() (s_endless ? (s_time - s_endless_t0) / 60.0f : 0.0f)   // minutes since endless began
// endless per-stage extras: hazards, elites, milestones, and ENDLESS+ (the compounding ramp from CFG_ENDLESS2_START)
static int s_endless_hz_i, s_endless_ms, s_endless2_on; static float s_endless_hz_t, s_elite_t, s_endless2_t0;
static float s_ult_elite_t;   // Ultimate regular run: next elite (reset at run start)
static void fz_trail_update(const Enemy *e, float dt);   // Ultimate Falz afterimages (defined with the Falz draw)
#define ENDLESS2_MIN() (s_endless2_on ? (s_time - s_endless2_t0) / 60.0f : 0.0f)   // minutes since ENDLESS+ began

// level-up choices: value < NUM_ITEMS = item, < NUM_ITEMS+NUM_UNITS = unit, else special
#define CH_MONOMATE 1000
#define CH_MESETA 1001
// meseta earned in a run: x0.6 since 2026-12-05 (user: 40% less). Drops scale by MESETA_GAIN; the fixed
// rewards are written out (level-up / red box "Meseta" choice was 50, Skip was 30).
#define MESETA_GAIN CFG_MESETA_GAIN
#define MESETA_CHOICE CFG_MESETA_CHOICE
#define MESETA_SKIP CFG_MESETA_SKIP
#define STR_(x) #x
#define XSTR(x) STR_(x)
static int s_choices[4], s_nchoices, s_choice_sel;
// what a red box gave, for its screen: an evolution, or up to 3 items / units / small rewards
enum { RB_RECIPE, RB_ITEM, RB_UNIT, RB_OTHER };   // RB_RECIPE: id = g_recipes index (evolution, combo, set, Heavenly, fusion)
typedef struct { int kind, id, lv, isnew, gain; } RedboxLine;   // RB_ITEM / RB_UNIT: lv = level now, gain = levels the box adds
static RedboxLine s_redbox[3]; static int s_redbox_lines;
// red box with an evolution / combo ready: the player picks (user 2026-12-09): each ready evolution and combo,
// "1-3 levels" (rolled after picking, the Y rare reroll works there as before), Skip when unlocked
enum { RBO_RECIPE, RBO_LEVELS, RBO_SKIP };
typedef struct { int kind, idx; } RbOpt;   // RBO_RECIPE: idx = g_recipes index
#define MAX_RBO 26     // every ready recipe + the levels card (the last place: Skip)
static RbOpt s_rbo[MAX_RBO]; static int s_nrbo, s_rbo_sel, s_rbo_top, s_rb_choose;
// a card with a second line (Heavenly perk, combo perks) makes all of them taller
static int rbo_notes(void) { for (int i = 0; i < s_nrbo; i++) if (s_rbo[i].kind == RBO_RECIPE && recipe_note(&g_recipes[s_rbo[i].idx])) return 1; return 0; }
// cards shown at once, the list scrolls past that (0.9.9.2: only 4 recipes were ever listed, and 5 tall cards ran off the top)
static int rbo_vis(void) { return rbo_notes() ? 4 : 5; }
static int s_redbox_pending;   // the rolled levels are only shown: A takes them, Y re-rolls (P.rb_rerolls)
// telepipe color: PSO's telepipe is a column of light tinted per player (red / green / yellow, the 4th
// untinted = blue); here it takes the one nearest your Section ID color (user 2026-12-06: keep it; the
// green monomate arrow is told apart by its white cross badge instead)
static const u32 s_pipe_col[4] = { RGB(90, 150, 255), RGB(110, 255, 150), RGB(255, 235, 110), RGB(255, 110, 110) };
static const u8 s_secid_pipe[NUM_SECID] = { 1, 1, 0, 0, 0, 3, 3, 2, 2, 0 };   // Viridia G, Greenill G, Skyly B, Bluefull B, Purplenum B, Pinkal R, Redria R, Oran Y, Yellowboze Y, Whitill B
static u32 pipe_color(void) { return s_pipe_col[s_secid_pipe[s_cfg.secid % NUM_SECID]]; }

// sprite ids
// Enemies and MAGs have directions 0-4 as sprites; 5/6/7 are drawn as 3/2/1 mirrored (sprite_dir()) unless the model
// is asymmetric (tools/sprites.js symmetry check: consoles, Monest, the MAG pairs...), then 5-7 exist as sprites too.
// The player has all 8 (a mirrored body held the weapon in the other hand).
#define PLAYER_FRAMES 8
#define PLAYER_STRIDE CFG_PLAYER_STRIDE   // px travelled per run cycle (44 frantic, 88 too slow, 59 then -30% leg speed = 84, user 2026-12-05)
static int s_spr_player[8], s_spr_run[8][PLAYER_FRAMES], s_spr_run_nf;
static Appear s_app;                          // the character's appearance (saved choice) and its head / hair layer sprites
static int s_lay_player[8][2], s_lay_run[8][PLAYER_FRAMES][2];   // all 8 facings (mirroring swapped the weapon hand)
// the equipped barrier drawn on the player like PSO (tools/sprites.js BARRIER_LOOKS): overlay sprites
// br_<key>_<class>_<dir>[_<frame>] hold only the shield's visible pixels, anchored like the body frame.
// Looked up again only when the barrier (or its rare evolution) changes; s_bar_key = id * 2 + evo, -1 none.
// All 8 directions, like the body.
static int s_spr_bar[8], s_spr_bar_run[8][PLAYER_FRAMES], s_bar_key = -2;
// ---- equipped looks (user 2026-12-10): a made evolution / combo can be shown in the player's hands (held in PSO's
// hold pose for its weapon type), a rare barrier on the arm. Weapons come from the class's equip pack
// (assets/eq_<L>.dat, tools/sprites.js --packs; equip_looks.h = look keys + the pose set each class uses), read in
// blocks when a look is equipped. s_look = k_look_key index, -1 = the starting weapon (core pl_ sprites).
#include "equip_looks.h"
static u8 s_had_look[NUM_LOOKS], s_had_bar[NUM_ITEMS];   // made this run (the recipe book can equip them again)
static int s_eq_offer = -1;                       // the red box window asks "Equip this ... now?" (recipe_offer), -1 = no
static int s_look = -1, s_pack, s_eq_ready;        // s_eq_ready: the look's sprites are resident (ids below valid)
static int s_eq_body[8][1 + PLAYER_FRAMES], s_eq_lay[8][1 + PLAYER_FRAMES][2], s_eq_wpn[8][1 + PLAYER_FRAMES], s_eq_bar[8][1 + PLAYER_FRAMES];
static int s_eq_dirty = 1;
// the barrier look shown: follows the barrier you hold, except a rare barrier evolution with its own PSO model (Red Ring,
// Standstill Shield, Yata Mirror) only shows when you say Yes; a look stays when the barrier is fused into a set
static int s_bar_show_id = -1, s_bar_show_evo, s_bar_gear_id = -1, s_bar_gear_evo;
static int look_index(const char *key) { for (int i = 0; i < NUM_LOOKS; i++) if (!strcmp(k_look_key[i], key)) return i; return -1; }
// the look an item makes at an evolution level (1 rare, 2 second evolution; combos: 0), -1 = none
static int look_of(int item, int evo)
{
    static const struct { int item, evo; const char *key; } t[] = {
        { I_SABER, 1, "dbs" }, { I_SWORD, 1, "flo" }, { I_DAGGER, 1, "rip" }, { I_PARTISAN, 1, "gae" }, { I_SLICER, 1, "soa" },
        { I_HANDGUN, 1, "var" }, { I_RIFLE, 1, "fsh" }, { I_MECHGUN, 1, "yas" }, { I_SHOT, 1, "spn" }, { I_KATANA, 1, "agi" },
        { I_KATANA, 2, "oro" }, { I_TWINSWORD, 1, "asu" }, { I_BAZOOKA, 1, "ano" }, { I_BAZOOKA, 2, "cro" }, { I_LAUNCHER, 1, "pho" },
        { I_LAUNCHER, 2, "gli" }, { I_SABER, 2, "exc" }, { I_GIFOIE, 2, "agn" }, { I_GRANTS, 2, "mer" },
        { I_LAVIS, 0, "lav" }, { I_BLADEDANCE, 0, "bld" }, { I_VJAYA, 0, "vja" }, { I_JUSTICE, 0, "jus" }, { I_BARANZ, 0, "brz" },
        { I_SANGE, 0, "san" }, { I_FIMPACT, 0, "fim" }, { I_AGNI, 0, "psy" }, { I_DAGON, 0, "dgn" }, { I_INDRA, 0, "ind" },
        { I_SOULBANISH, 0, "sob" }, { I_MOTAV, 0, "mgp" }, { I_SNOWQUEEN, 0, "snq" }, { I_METEORMINE, 0, "met" },
    };
    if (item_is_combo(item)) evo = 0;
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i].item == item && t[i].evo == evo) {
        int l = look_index(t[i].key), cl = g_classes[s_cfg.cls].model - 'A';
        return l >= 0 && cl >= 0 && cl < 12 && k_look_pose[cl][l] >= 0 ? l : -1;
    }
    return -1;
}
static int bar_prompts(int item) { return item == I_FLAMEB || item == I_FREEZEB || item == I_PLASMAB || item == I_BARRIER || item == I_REGENE || item == I_HARDSH; }   // every rare barrier now has a PSO model (2026-12-11: Kasami Bracer, Safety Heart, Shield of Delsaber)
static const char *barrier_look(int id, int evo)
{
    switch (id) {
    case I_BARRIER: return evo ? "ig" : "bar";     // Kasami Bracer (key kept)
    case I_FLAMEB:  return evo ? "rr" : "flm";     // Red Ring
    case I_FREEZEB: return evo ? "ss" : "frz";     // Standstill Shield
    case I_REGENE:  return evo ? "rg" : "prg";     // Safety Heart
    case I_PLASMAB: return evo ? "ym" : NULL;      // Yata Mirror (Plasma Barrier: no PSO model)
    case I_HARDSH:  return evo ? "rw" : NULL;      // Shield of Delsaber (Hard Shield: no PSO model)
    }
    return NULL;
}
// what a recipe makes, as an equip offer: look index (weapon), 1000 + barrier item (barrier), -1 = no question
static int recipe_offer(const Recipe *r)
{
    if (r->type == RC_EVO || r->type == RC_EVO2) {
        if (g_items[r->result].kind == K_BARRIER) return r->type == RC_EVO && bar_prompts(r->result) ? 1000 + r->result : -1;
        return look_of(r->result, r->type == RC_EVO2 ? 2 : 1);
    }
    if (r->type == RC_COMBO && !item_is_set(r->result)) return look_of(r->result, 0);
    return -1;
}
static void equip_offer_take(int off)
{
    if (off >= 1000) { s_bar_show_id = off - 1000; s_bar_show_evo = 1; }
    else if (off >= 0) s_look = off;
    s_eq_dirty = 1;
}
// the recipe book (pause > Recipes): A equips the highlighted recipe's look if it was made this run
static int book_offer(void)
{
    int ri = book_sel_recipe(); if (ri < 0) return -1;
    int o = recipe_offer(&g_recipes[ri]);
    if (o >= 1000) return s_had_bar[o - 1000] ? o : -1;
    return o >= 0 && s_pack && s_had_look[o] ? o : -1;
}
static int offer_worn(int o) { return o >= 1000 ? s_bar_show_id == o - 1000 && s_bar_show_evo : o == s_look; }
static void barrier_track(void)
{
    const Slot *b = &P.gear[GEAR_BARRIER];
    if (b->id < 0) { s_bar_gear_id = -1; return; }                  // fused into a set (or none): the look stays
    if (b->id != s_bar_gear_id) { s_bar_show_id = b->id; s_bar_show_evo = b->evo ? 1 : 0; s_eq_dirty = 1; }
    else if (b->evo && !s_bar_gear_evo && !bar_prompts(b->id)) { s_bar_show_evo = 1; s_eq_dirty = 1; }   // no model of its own: follows
    s_bar_gear_id = b->id; s_bar_gear_evo = b->evo ? 1 : 0;
}
static void barrier_sprites(void)
{
    barrier_track();
    int k = s_bar_show_id >= 0 ? s_bar_show_id * 2 + s_bar_show_evo : -1;
    if (k == s_bar_key) return;
    s_bar_key = k;
    const char *look = s_bar_show_id >= 0 ? barrier_look(s_bar_show_id, s_bar_show_evo) : NULL;
    char nm[40];
    for (int d = 0; d < 8; d++) {
        s_spr_bar[d] = -1;
        if (look) { snprintf(nm, sizeof nm, "br_%s_%c_%d", look, g_classes[s_cfg.cls].model, d); s_spr_bar[d] = gfx_sprite_id(nm); }
        for (int f = 0; f < PLAYER_FRAMES; f++) {
            s_spr_bar_run[d][f] = -1;
            if (look) { snprintf(nm, sizeof nm, "br_%s_%c_%d_%d", look, g_classes[s_cfg.cls].model, d, f); s_spr_bar_run[d][f] = gfx_sprite_id(nm); }
        }
    }
}
// loads the equipped look's blocks of the pack and looks up its sprites (after an equip, a barrier or appearance change)
static void equip_refresh(void)
{
    if (!s_eq_dirty) return;
    s_eq_dirty = 0; s_eq_ready = 0;
    const ClassDef *c = &g_classes[s_cfg.cls];
    int cl = c->model - 'A', pose = s_look >= 0 && cl >= 0 && cl < 12 ? k_look_pose[cl][s_look] : -1;
    if (!s_pack || pose < 0) { if (s_pack) gfx_pack_need(NULL, 0); return; }
    const char *bl = s_bar_show_id >= 0 ? barrier_look(s_bar_show_id, s_bar_show_evo) : NULL;
    char p[5][28]; int n = 0, L = c->model, st = s_app.v[COS_STYLE];
    snprintf(p[n++], 28, "qp_%c_%d_", L, pose);
    if (c->android) snprintf(p[n++], 28, "qd_%c_%d_%02d_", L, pose, st);
    else { snprintf(p[n++], 28, "qf_%c_%d_", L, pose); snprintf(p[n++], 28, "qh_%c_%d_%02d_", L, pose, st); }
    if (bl) snprintf(p[n++], 28, "qr_%s_%c_%d_", bl, L, pose);
    snprintf(p[n++], 28, "qw_%s_%c_", k_look_key[s_look], L);
    const char *pp[5]; for (int i = 0; i < n; i++) pp[i] = p[i];
    if (gfx_pack_need(pp, n)) return;   // a block is missing: keep the starting weapon
    char nm[40], tail[12];
    for (int d = 0; d < 8; d++) for (int f = 0; f <= PLAYER_FRAMES; f++) {
        if (f) snprintf(tail, sizeof tail, "_%d_%d", d, f - 1); else snprintf(tail, sizeof tail, "_%d", d);
        snprintf(nm, sizeof nm, "qp_%c_%d%s", L, pose, tail); s_eq_body[d][f] = gfx_sprite_id(nm);
        if (c->android) { snprintf(nm, sizeof nm, "qd_%c_%d_%02d%s", L, pose, st, tail); s_eq_lay[d][f][0] = gfx_sprite_id(nm); s_eq_lay[d][f][1] = -1; }
        else { snprintf(nm, sizeof nm, "qf_%c_%d%s", L, pose, tail); s_eq_lay[d][f][0] = gfx_sprite_id(nm);
               snprintf(nm, sizeof nm, "qh_%c_%d_%02d%s", L, pose, st, tail); s_eq_lay[d][f][1] = gfx_sprite_id(nm); }
        s_eq_bar[d][f] = -1;
        if (bl) { snprintf(nm, sizeof nm, "qr_%s_%c_%d%s", bl, L, pose, tail); s_eq_bar[d][f] = gfx_sprite_id(nm); }
        snprintf(nm, sizeof nm, "qw_%s_%c%s", k_look_key[s_look], L, tail); s_eq_wpn[d][f] = gfx_sprite_id(nm);
        if (s_eq_body[d][f] < 0) return;
    }
    s_eq_ready = 1;
}
#define ENEMY_FRAMES 8
static int s_spr_enemy[NUM_ENEMIES][8][ENEMY_FRAMES];
static int s_spr_xcan[2][8][ENEMY_FRAMES], s_xcan_nf[2];   // Canane / Canadine chase pose (en_xcanane / en_xcanadine), user 2026-12-18
static int s_spr_balclaw[8][ENEMY_FRAMES], s_balclaw_nf = 1;   // Bulclaw opened up (below half HP): en_balclaw   // dirs 5-7 = -1 for symmetric enemies (mirrored)
static int s_spr_enemy_nf[NUM_ENEMIES];
static int s_spr_f3[4][5][4];   // Ultimate Falz form 3 poses yubi / uptec / lkiri / rkiri x facings 0-4 x frames (game_start)
static int s_spr_secid;
#define BOX_FRAMES 16                         // PSO drop boxes (tools/sprites.js box_tool_* / box_rare_*), one turn
static int s_spr_box[3][BOX_FRAMES];          // [0] green tool box (tool drops), [1] red rare box, [2] MAG cell (PSO's dark box ixm_box06)
static int s_spr_meseta[BOX_FRAMES];          // meseta drop (item.bml ixm_box04, the yellow crystal)
static int s_spr_fbox[4][4];                  // breakable field box: the Forest crate (fs_obj_hako01), 4 resting angles; [1] = PSO's
                                              // other Forest set (fs_obj_hako01_a), [2] / [3] = the Ruins' glyph crate (fbox_r / fbox_s, 2026-12-18)


// ------------------------------------------------------------------ helpers
static float dist2(float ax, float ay, float bx, float by) { float dx = ax - bx, dy = ay - by; return dx * dx + dy * dy; }

static int dir8(float dx, float dy)
{
    // 0 = down (south, toward camera), 2 = right, 4 = up, 6 = left
    float a = atan2f(dx, dy);                 // 0 when dy>0 (down)
    int d = (int)floorf(a / (PI_F / 4) + 0.5f);
    return (d % 8 + 8) % 8;
}

// rendered sprite direction (0-4) for a facing; *flip set for the mirrored left side
static int sprite_dir(int d, int *flip)
{
    *flip = d > 4;
    return d > 4 ? 8 - d : d;
}
// an enemy's sprite direction: its own facing when the type has sprites for 5-7 (asymmetric model), else mirrored
static int enemy_dir(const Enemy *e, int *flip)
{
    if (e->dir > 4 && s_spr_enemy[e->type][e->dir][0] >= 0) { *flip = 0; return e->dir; }
    return sprite_dir(e->dir, flip);
}

static Fx *fx_add(int kind, float x, float y, float life, u32 color)
{
    for (int i = 0; i < MAX_FX; i++) if (!s_fx[i].alive) {
        Fx *f = &s_fx[i]; memset(f, 0, sizeof *f);
        f->kind = kind; f->x = x; f->y = y; f->life = f->maxlife = life; f->color = color; f->alive = 1;
        return f;
    }
    return NULL;
}

static void fx_text(float x, float y, const char *t, u32 c)
{
    Fx *f = fx_add(FX_TEXT, x, y, 1.6f, c); if (f) f->text = t;
}

static float num_keep(const Num *n)   // a full pool: the lowest one makes room. Off the screen first, then the least time left
{
    float x = n->x - s_cam_x, y = n->y - s_cam_y;
    return n->life + (x > -30 && x < SCREEN_W + 30 && y > -20 && y < SCREEN_H + 10 ? 10 : 0);
}
// kind: 0 = plain, 1 = crit (red ring), 2 = Megid curse (number + "CURSED"), 3 = damage you took (shown even with numbers off)
static Num *num_add_ex(float x, float y, int v, u32 c, int kind)
{
    if (opt_on(OPT_NONUMS) && kind != 3) return NULL;   // option off: only the damage you take is shown
    NUMSTAT(0);
    Num *q = NULL;
    for (int i = 0; i < MAX_NUMS; i++) {
        Num *n = &s_num[i];
        if (!n->alive) { q = n; break; }
        if (!n->mine && (!q || num_keep(n) < num_keep(q))) q = n;   // every place taken
    }
    if (!q || q->alive) NUMSTAT(2);
    if (!q) return NULL;
    *q = (Num){ x + rng_range(-6, 6), y, kind == 2 ? 0.8f : 0.6f, 0, v, c, 1, -1, 0, kind == 1, kind == 2, kind == 3 };
    return q;
}
// damage dealt to a foe. Hits of one colour in the first CFG_NUM_MERGE s of a number add up in it: it goes on rising from where it
// is, the last hit gives it its 0.6 s back. Then the next number starts, so none stays for good. Curses always get their own.
static void num_hit(int enemy, int v, u32 c, int kind)
{
    if (opt_on(OPT_NONUMS)) return;
    if (kind < 2) for (int i = 0; i < MAX_NUMS; i++) {
        Num *n = &s_num[i];
        if (!n->alive || n->en != enemy || n->gen != s_en_gen[enemy] || n->color != c || n->kill || n->age >= CFG_NUM_MERGE) continue;
        n->value += v; n->crit |= kind == 1; n->life = 0.6f;
        NUMSTAT(0); NUMSTAT(1);
        return;
    }
    Num *n = num_add_ex(s_en[enemy].x, s_en[enemy].y - 30, v, c, kind);
    if (n) { n->en = (short)enemy; n->gen = s_en_gen[enemy]; }
}
static void nums_update(float dt)
{
    for (int i = 0; i < MAX_NUMS; i++) if (s_num[i].alive) {
        Num *n = &s_num[i];
        n->y -= 30 * dt; n->age += dt;
        if ((n->life -= dt) <= 0) n->alive = 0;
    }
}
static void num_add(float x, float y, int v, u32 c) { num_add_ex(x, y, v, c, 0); }

// damage number colour by damage type (user 2026-12-10b), medium saturation: melee orange, guns lime, traps reddish
// brown, fire red, ice blue, lightning yellow, Grants cream, Megid purple, Photon Blasts white, armor / barrier grey.
// item = the shot's look (combo rares fire their parts' shots, so Lavis Cannon's slash is orange and its cannon lime)
#define DMG_MELEE   RGB(235, 150, 75)
#define DMG_GUN     RGB(175, 225, 90)
#define DMG_TRAP    RGB(190, 115, 85)
#define DMG_FIRE    RGB(235, 90, 75)
#define DMG_ICE     RGB(105, 170, 240)
#define DMG_BOLT    RGB(235, 220, 95)
#define DMG_GRANTS  RGB(240, 228, 190)
#define DMG_MEGID   RGB(180, 115, 230)
#define DMG_PB      RGB(255, 255, 255)
#define DMG_GEAR    RGB(170, 172, 178)
static u32 dmg_color(int item)
{
    if (item < 0 || item >= NUM_ITEMS) return DMG_PB;   // Photon Blasts (-1 / -2), Scape Doll
    switch (item) {
    case I_FOIE: case I_GIFOIE: case I_RAFOIE: case I_AGNI: case I_MOTAV: return DMG_FIRE;
    case I_BARTA: case I_RABARTA: case I_GIBARTA: case I_DAGON: case I_SNOWQUEEN: return DMG_ICE;
    case I_ZONDE: case I_GIZONDE: case I_INDRA: return DMG_BOLT;
    case I_GRANTS: return DMG_GRANTS;
    case I_MEGID: case I_SOULBANISH: return DMG_MEGID;
    }
    switch (g_items[item].kind) {
    case K_WEAPON: return DMG_MELEE;
    case K_GUN: return DMG_GUN;
    case K_TRAP: return DMG_TRAP;
    case K_TECH: return DMG_GRANTS;
    default: return DMG_GEAR;
    }
}
static int s_hit_item = -1;   // the look of what is hitting right now (set around damage_enemy), -1 = use src

// ------------------------------------------------------------------ particles
// Light effects: glows and sparks are additive (photon light), smoke is blended, shards are solid.
// z = height above the ground (drawn y - z), so embers can arc up and fall back.
static int s_pfx_a = 256;   // Effects opacity this frame, 0..256 (game_draw)
#define MAX_PARTS 700
// PT_EMBER: a fleck of fire that cools white-yellow -> orange -> deep red as it dies (color unused); PT_WISP: a dark
// curl of Megid smoke with a faint violet rim; PT_STAR: a twinkling four-point sparkle (holy light, Resta, Confuse)
enum { PT_GLOW, PT_SPARK, PT_SMOKE, PT_SHARD, PT_EMBER, PT_WISP, PT_STAR };
typedef struct { float x, y, z, vx, vy, vz, life, maxlife, size, drag, grav; u32 color; u8 kind, alive, foe; } Part;   // foe: from a monster's attack (drawn at full strength, not the Effects opacity)
static Part s_pt[MAX_PARTS];
static int s_pt_next, s_pt_count;

static int s_part_foe;   // 1 while a monster's attack makes particles (drawn at full strength, not the Effects opacity)
static Part *part_add(int kind, float x, float y, float z, u32 color, float life, float size)
{
    for (int k = 0; k < MAX_PARTS; k++) {
        int i = (s_pt_next + k) % MAX_PARTS;
        if (s_pt[i].alive) continue;
        s_pt_next = i + 1;
        Part *q = &s_pt[i]; memset(q, 0, sizeof *q); q->foe = (u8)s_part_foe;
        q->kind = (u8)kind; q->x = x; q->y = y; q->z = z; q->color = color; q->life = q->maxlife = life; q->size = size; q->alive = 1;
        s_pt_count++;
        return q;
    }
    return NULL;
}

// n particles flying out from x,y (height z): speed v0..v1 along the ground, up vz0..vz1
static void part_burst(int kind, float x, float y, float z, u32 color, int n, float v0, float v1, float vz0, float vz1, float life, float size, float grav)
{
    if (s_pt_count > MAX_PARTS - 80) n = n / 3;     // busy screen: thin out
    for (int k = 0; k < n; k++) {
        Part *q = part_add(kind, x, y, z, color, life * rng_range(0.7f, 1.2f), size * rng_range(0.8f, 1.2f));
        if (!q) return;
        float a = rng_range(0, 2 * PI_F), v = rng_range(v0, v1);
        q->vx = cosf(a) * v; q->vy = sinf(a) * v * 0.7f; q->vz = rng_range(vz0, vz1); q->grav = grav; q->drag = 2.5f;
    }
}

static void update_parts(float dt)
{
    for (int i = 0; i < MAX_PARTS; i++) {
        Part *q = &s_pt[i];
        if (!q->alive) continue;
        if ((q->life -= dt) <= 0) { q->alive = 0; s_pt_count--; continue; }
        float dr = 1 - q->drag * dt; if (dr < 0) dr = 0;
        q->vx *= dr; q->vy *= dr;
        q->x += q->vx * dt; q->y += q->vy * dt;
        q->vz -= q->grav * dt; q->z += q->vz * dt;
        if (q->z < 0) { q->z = 0; q->vz = -q->vz * 0.3f; q->vx *= 0.6f; q->vy *= 0.6f; }
        if (q->kind == PT_SMOKE) q->size += 14 * dt;
        else if (q->kind == PT_WISP) q->size += 6 * dt;
    }
}

#define PIPE_R 20
#define PIPE_SQ 0.36f
static float pipe_scale(const Pickup *p) { float g = MINF(1, p->t / 0.4f); return g * (2 - g); }   // ease out

static void pipe_emit(const Pickup *p, float dt)
{
    if (s_pt_count > MAX_PARTS - 60) return;
    float k = pipe_scale(p), want = 20 * dt;           // motes per frame (fractional part rolled); halved again 2026-12-05 (user: 50% fewer orbs)
    int n = (int)want + (rng_f() < want - (int)want);
    u32 c = pipe_color();
    for (int i = 0; i < n; i++) {
        float a = rng_range(0, 2 * PI_F), rr = PIPE_R * k * rng_range(0.75f, 1.05f);
        int white = rng_f() < 0.25f;
        Part *q = part_add(PT_GLOW, p->x + cosf(a) * rr, p->y + sinf(a) * rr * PIPE_SQ, rng_range(0, 6),
                           white ? RGB(235, 245, 255) : c, rng_range(0.8f, 1.3f), white ? rng_range(2.5f, 3.5f) : rng_range(4, 6.5f));
        if (!q) return;
        q->vx = -sinf(a) * 14; q->vy = cosf(a) * 14 * PIPE_SQ;     // a slow swirl
        q->vz = rng_range(50, 90); q->grav = -45; q->drag = 0.6f;
    }
}

static void shot_add_trail(float dt);
static Shot *shot_add(int kind, int item, float x, float y, float dmg)
{
    for (int i = 0; i < MAX_SHOTS; i++) if (!s_sh[i].alive) {
        Shot *s = &s_sh[i]; memset(s, 0, sizeof *s);
        s->kind = kind; s->item = item; s->x = x; s->y = y; s->dmg = dmg; s->alive = 1;
        s->pierce = 1; s->sid = ++s_sid; s->target = -1; s->life = s->maxlife = 1;
        s->owner = s_owner >= 0 ? s_owner : item;
        return s;
    }
    return NULL;
}

static void drop_clear(float *x, float *y);
static int pk_merges(int t) { return t == PK_EXP || t == PK_MESETA; }
// the pile of type t nearest (x, y) that is still lying there (not flying to you), except slot skip; -1 if none
static int pk_nearest(int t, float x, float y, float maxd2, int skip)
{
    int best = -1; float bd = maxd2;
    for (int i = 0; i < MAX_PICKUPS; i++) if (i != skip && s_pk[i].alive && s_pk[i].type == t && !s_pk[i].magnet) {
        float d = dist2(s_pk[i].x, s_pk[i].y, x, y);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}
static void pickup_collect(Pickup *p, int quiet);
static void pickup_add(int type, float x, float y, float value)
{
    drop_clear(&x, &y);   // never inside / under the scenery, never out of reach
    if (pk_merges(type) && s_npk > 350) {
        // crowded floor: merge into a nearby chip (it grows into a green / red one) or Meseta pile, VS-style
        // (0.9.3: Meseta too - it never merged, and in the Mine it took over the floor)
        int k = pk_nearest(type, x, y, 120 * 120, -1);
        if (k >= 0) { s_pk[k].value += value; return; }
    }
    int slot = -1;
    for (int i = 0; i < MAX_PICKUPS; i++) if (!s_pk[i].alive) { slot = i; s_npk++; break; }
    if (slot < 0) {
        // floor full (user 2026-12-18): nothing that drops is ever lost - the oldest thing on the floor is collected
        // for you (EXP, Meseta, Monomates, Trimates, Scape Dolls, cells: as if you had walked over it) and the new
        // drop takes its slot, where it fell. Red boxes and Telepipes are never collected this way (a red box opens
        // its choice window, a Telepipe warps you): they wait on the floor for you.
        int old = -1; float ot = -1;
        for (int i = 0; i < MAX_PICKUPS; i++) if (s_pk[i].alive && s_pk[i].type != PK_REDBOX && s_pk[i].type != PK_TELEPIPE && s_pk[i].t > ot) { ot = s_pk[i].t; old = i; }
        if (old < 0 && type != PK_REDBOX && type != PK_TELEPIPE) {   // (the floor is all red boxes / Telepipes) the new drop itself is yours
            Pickup np = { x, y, value, type, 1, 0, 0 }; s_npk++; pickup_collect(&np, 1);
            return;
        }
        if (old < 0) for (int i = 0; i < MAX_PICKUPS; i++) if (s_pk[i].alive && s_pk[i].type == PK_TELEPIPE && s_pk[i].t > ot) { ot = s_pk[i].t; old = i; }   // (800 red boxes / pipes) the oldest Telepipe goes
        if (old < 0) return;   // (800 red boxes on the floor: cannot happen)
        if (s_pk[old].type == PK_TELEPIPE) { s_pk[old].alive = 0; s_npk--; }
        else pickup_collect(&s_pk[old], 1);
        slot = old; s_npk++;
    }
    s_pk[slot] = (Pickup){ x + rng_range(-4, 4), y + rng_range(-4, 4), value, type, 1, 0, 0 };
    if (type == PK_REDBOX) audio_sfx(SFX_RAREDROP);    // the Ephinea rare drop chime (same clip as the PSO mod), once it is really on the floor
}

// ------------------------------------------------------------------ stats
// The shield: one pool over your HP. Resta and Snow Queen turn RESTA_CONV(s) of their overheal into it, Sacred Cloth adds
// some per kill. It holds SHIELD_CAPF(s) x max HP, s = the strength of the strongest of them you have: Lv1 0.10 .. Lv8 0.66,
// highest evolution 1.0 (10% / 35% / 50%). Once it breaks nothing fills it for CFG_SHIELD_BREAK_SECS.
#define SHIELD_STR(lv, evo) ((evo) ? 1.0f : 0.10f + 0.08f * ((lv) - 1))
#define RESTA_CONV(s) ((0.30f + 0.70f * (s)) * CFG_RESTA_SHIELD)
#define SHIELD_CAPF(s) (CFG_SHIELD_CAP_LV1 + (CFG_SHIELD_CAP_MAX - CFG_SHIELD_CAP_LV1) * ((s) - 0.10f) / 0.90f)
static float shield_max(void);
#ifndef NXDK
static void pause_text_check(void);
#endif
// fused units held that contain base unit u (lead or other part)
static int fused_with(int u, int *lead)
{
    for (int f = NUM_BASE_UNITS; f < NUM_UNITS; f++)
        if (P.unit_lv[f] && (g_units[f].lead == u || g_units[f].other == u)) { if (lead) *lead = g_units[f].lead == u; return f; }
    return -1;
}
static int has_unit(int u) { return P.unit_lv[u] > 0 || fused_with(u, NULL) >= 0; }
static int unit_heavenly(int u) { return P.unit_evo[u] || fused_with(u, NULL) >= 0; }
// a unit's strength in levels: its level, +1 when Heavenly ("Lv6"); inside a fused unit 6 x 1.10 (lead) or 6 (other part)
static float ulv(int u)
{
    int lead;
    if (fused_with(u, &lead) >= 0) return 6 * (lead ? 1.10f : 1.0f);   // 0.9.32: no downside (was x0.85)
    return P.unit_lv[u] + (P.unit_evo[u] ? 1 : 0);
}
// gear sets: the armor slot holds the set, its two parts keep working from here (full level, evolved)
static Slot s_setpart[2];
static int gear_active(Slot **out)   // every armor / barrier whose effect runs: barrier, armor or a set's parts
{
    int n = 0;
    if (P.gear[GEAR_BARRIER].id >= 0) out[n++] = &P.gear[GEAR_BARRIER];
    if (P.gear[GEAR_ARMOR].id >= 0) {
        if (item_is_set(P.gear[GEAR_ARMOR].id)) { out[n++] = &s_setpart[0]; out[n++] = &s_setpart[1]; }
        else out[n++] = &P.gear[GEAR_ARMOR];
    }
    return n;
}
static Slot *gear_eff(int item)      // the active slot of this armor / barrier, NULL if not worn
{
    Slot *g[3]; int n = gear_active(g);
    for (int i = 0; i < n; i++) if (g[i]->id == item) return g[i];
    return NULL;
}

static void recompute(void)
{
    const ClassDef *c = &g_classes[s_cfg.cls];
    const u8 *m = g_save.mats[s_cfg.cls];
    float maxhp_before = P.maxhp;
    Slot *gl[3]; int ng = gear_active(gl);
    P.maxhp = c->hp + 20 * ulv(U_HP) + CFG_MAT_HP * m[2] + (sid() == SID_REDRIA ? 10 : 0);
    // armor (flat damage reduction) only comes from the armor and barrier you wear (HUcast: +50%); a set's parts both count
    P.armor = 0;
    for (int g = 0; g < ng; g++)
        P.armor += g_items[gl[g]->id].dfp + gl[g]->lv * (g_items[gl[g]->id].kind == K_ARMOR ? ARMOR_DFP_LV : BARRIER_DFP_LV);
    if (c->passive == PASS_HEAVY) P.armor *= 1.5f;
    P.dmg_taken = 1 - CFG_MAT_DEF * m[3];                  // Def Material
    P.exp_mult = 1 + 0.08f * ulv(U_ABILITY);
    P.m_speed = 1 + CFG_LEGS_SPEED * ulv(U_LEGS) + (sid() == SID_ORAN ? 0.05f : 0);
    P.speed = CFG_PLAYER_SPEED * c->speed / 100.0f * P.m_speed;
    P.m_wdmg = (c->atp / 100.0f) * (1 + 0.10f * ulv(U_POWER) + CFG_MAT_POWER * m[0]);
    float tbonus = (c->passive == PASS_GLASS ? 0.15f : 0) + (sid() == SID_BLUEFULL ? 0.05f : 0);
    P.m_tdmg = (c->mst / 100.0f) * (1 + 0.10f * ulv(U_MIND) + CFG_MAT_MIND * m[1] + tbonus);
    P.m_cd = 1;   // (Arms used to cut every cooldown; now Arms = guns, Battle = melee, Technique = techs + traps)
    P.m_area = 1 + CFG_MAT_TP * m[6];
    P.m_tarea = P.m_area * (1 + CFG_TP_AREA * ulv(U_TP) + (sid() == SID_WHITILL ? 0.08f : 0));   // tech area: TP unit (was Mind)
    P.luck = 0.05f * ulv(U_LUCK) + CFG_MAT_LUCK * m[5] + (c->passive == PASS_GAMBLER ? 0.10f : 0);
    P.crit = 0.05f + P.luck + (c->passive == PASS_ASSASSIN ? 0.10f : 0);   // (Skyly's +8% is melee only: damage_enemy)
    P.pickup_r = CFG_PICKUP_RADIUS * (1 + 0.25f * ulv(U_MAG));
    P.pb_rate = 1 + 0.05f * ulv(U_MAG);   // Mag Booster: +5% PB charge per level (user 2026-12-10)
    P.dodge = CFG_MAT_EVADE * m[4];
    P.regen = unit_heavenly(U_HP) ? 0.3f : 0; P.brave = 0;
    P.crit_dmg = 2 + (c->passive == PASS_ASSASSIN ? 0.5f : 0);   // (0.9.32: Heavenly Technique / Luck perks changed)
    P.proj_k = 1; P.melee_knock = 1; P.knock_k = 1; P.slow_r = 0; P.slow = 0; P.chain_bonus = 0; P.bubble_max = 0;
    float melee_area = 1;
    for (int g = 0; g < ng; g++) {   // armor / barrier passives (draft 2: no on-hit effects)
        const Slot *a = gl[g]; float e25 = a->evo ? 1.25f : 1;   // new gear evolves: effect +25%
        switch (a->id) {
        case I_PSYARM: P.knock_k += CFG_PSY_KNOCK_LV * a->lv * (a->evo ? CFG_PSY_KNOCK_EVO : 1); break;   // knockback (user 2026-12-15; was PB charge), Spirit Garment: same cap (x2)
        case I_CROSSARM: P.dodge += 0.02f * a->lv + (a->evo ? 0.08f : 0); break;
        case I_BRAVEARM: P.brave = 0.03f * a->lv * (a->evo ? 1.5f : 1); if (a->evo) P.crit += 0.10f; break;
        case I_SHOCKF: P.chain_bonus = a->evo ? 2 : 1; break;
        case I_INFANTRY: P.proj_k += 0.04f * a->lv * e25; break;
        case I_SAMURAI: melee_area *= 1 + CFG_GRAND_AREA * a->lv * e25; if (a->evo) P.melee_knock = 1.5f; break;
        case I_CRIMSON: P.crit_dmg += 0.06f * a->lv * e25; break;
        case I_REGENE: P.regen += 0.12f * a->lv * (a->evo ? 2 : 1); break;
        case I_BARRIER: P.bubble_max = a->evo ? 2 : 1; break;
        case I_HARDSH: P.slow_r = g_items[I_HARDSH].area * (1 + 0.05f * a->lv) * (a->evo ? 1.3f : 1); P.slow = (0.15f + 0.02f * a->lv) * (a->evo ? 1.25f : 1); break;
        }
    }
    if (P.bubbles > P.bubble_max) P.bubbles = P.bubble_max;
    // MAG stats ("light": +0.12% per point): POW melee damage, DEX gun damage + crit,
    // MIND technique damage (androids: trap damage, they have no techniques), DEF less damage taken
    P.m_melee = 1 + MAG_PT * P.mag_st[MS_POW];
    P.m_gun = 1 + MAG_PT * P.mag_st[MS_DEX];
    P.crit += 0.0005f * P.mag_st[MS_DEX];
    P.m_trap = 1 + (c->android ? CFG_MAT_MIND * m[1] : 0);   // Mind Material: androids trap damage (user 2026-12-09), the others techniques
    if (c->android) P.m_trap += MAG_PT * P.mag_st[MS_MIND]; else P.m_tdmg *= 1 + MAG_PT * P.mag_st[MS_MIND];
    P.dmg_taken *= 1 - MAG_PT * P.mag_st[MS_DEF];
    P.gun_count = (c->passive == PASS_GUN_COUNT ? 1 : 0);
    P.gun_pierce = (c->passive == PASS_SNIPER ? 1 : 0) + (sid() == SID_GREENILL ? 1 : 0) + (unit_heavenly(U_ARMS) ? 1 : 0);
    // per-kind multipliers (same numbers as before the split)
    for (int k = 0; k < NUM_KINDS; k++) { P.cd_k[k] = P.m_cd; P.area_k[k] = P.m_area; }
    P.area_k[K_TECH] = P.m_tarea;
    P.area_k[K_WEAPON] *= melee_area * (sid() == SID_VIRIDIA ? 1.10f : 1);
    if (sid() == SID_REDRIA) P.area_k[K_GUN] *= 1.15f;
    P.cd_k[K_GUN] *= 1 - 0.07f * ulv(U_ARMS);
    P.cd_k[K_WEAPON] *= 1 - 0.07f * ulv(U_BATTLE);
    P.cd_k[K_TECH] *= 1 - 0.07f * ulv(U_TECHNIQUE);
    P.cd_k[K_TRAP] *= 1 - 0.07f * ulv(U_TECHNIQUE);
    if (class_role(s_cfg.cls) == ROLE_HUNTER) P.area_k[K_WEAPON] *= 1 + CFG_HUNTER_AREA;   // role bonuses (user 2026-12-12): Hunters melee area +20% ...
    if (class_role(s_cfg.cls) == ROLE_RANGER) P.cd_k[K_GUN] /= 1.15f;        // ... Rangers guns fire 15% faster (Forces: role_bonus, techniques +15% damage)
    if (sid() == SID_PURPLENUM) P.cd_k[K_GUN] *= 0.92f;
    if (sid() == SID_ORAN) P.cd_k[K_WEAPON] *= 0.95f;
    P.dmg_k[K_WEAPON] = P.m_wdmg * P.m_melee;
    P.dmg_k[K_GUN] = P.m_wdmg * P.m_gun;
    P.dmg_k[K_TECH] = P.m_tdmg;
    P.dmg_k[K_TRAP] = P.m_wdmg * P.m_trap;
    P.dmg_k[K_ARMOR] = P.dmg_k[K_BARRIER] = MAXF(P.m_wdmg, P.m_tdmg);
    if (s_neutral) {   // RS_NEUTRAL: every multiplier 1
        P.m_wdmg = P.m_tdmg = 1; P.gun_count = P.gun_pierce = 0; P.crit = 0.05f; P.crit_dmg = 2;
        for (int k = 0; k < NUM_KINDS; k++) { P.dmg_k[k] = 1; P.area_k[k] = 1; P.cd_k[k] = 1; }
    }
    if (unit_heavenly(U_ABILITY) && !s_neutral) {   // Heavenly/Ability (0.9.32): +0.1% damage, area, cooldown, speed, HP, pickup per player level
        float ab = 1 + CFG_ABILITY_LV * P.level;
        for (int k = 0; k < NUM_KINDS; k++) { P.dmg_k[k] *= ab; P.area_k[k] *= ab; P.cd_k[k] /= ab; }
        P.speed *= ab; P.maxhp = floorf(P.maxhp * ab + 0.5f); P.pickup_r *= ab;   // whole HP (the HUD shows ceil(hp) / max)
    }
    for (int b = 0; b < NUM_PB; b++) P.pb_boost[b] = 0;
    if (P.maxhp > maxhp_before && maxhp_before > 0) P.hp += P.maxhp - maxhp_before;
    if (P.hp > P.maxhp) P.hp = P.maxhp;
    P.shield = MINF(P.shield, shield_max());
}

static int slot_of(int item) { for (int i = 0; i < P.nslots; i++) if (P.slots[i].id == item) return i; return -1; }
static int gear_slot(int item) { return g_items[item].kind == K_BARRIER ? GEAR_BARRIER : GEAR_ARMOR; }
static int is_gear(int item) { return item >= 0 && item < NUM_ITEMS && is_gear_kind(g_items[item].kind); }
// the slot holding an item (weapon slots or the armor / barrier slot), NULL if you don't have it
static Slot *find_slot(int item)
{
    if (is_gear(item)) { Slot *g = &P.gear[gear_slot(item)]; return g->id == item ? g : NULL; }
    int s = slot_of(item); return s >= 0 ? &P.slots[s] : NULL;
}
static int item_lv(int item) { Slot *s = find_slot(item); return s ? s->lv : 0; }
static float shield_max(void)   // the most shield you can hold, HP
{
    const Slot *r = find_slot(I_RESTA), *c = gear_eff(I_SACRED); float s = 0;
    if (r) s = SHIELD_STR(r->lv, r->evo);
    if (c) s = MAXF(s, SHIELD_STR(c->lv, c->evo));
    if (find_slot(I_SNOWQUEEN)) s = 1;
    return s > 0 ? P.maxhp * SHIELD_CAPF(s) : 0;
}
// ---- the numbers of the pause menu's stats, per item kind, as the hits use them (wdmg / warea / wcd /
// damage_enemy). What only lasts a few seconds (Shifta, Elemental Flow, crit streaks, Photon Blasts ...) is not in them
static float stat_dmg(int k)
{
    float v = P.dmg_k[k] * (s_neutral ? 1 : role_bonus(s_cfg.cls, k)) * (sid() == SID_YELLOWBOZE ? 1.03f : 1);
    if (P.brave > 0) { const Slot *ba = gear_eff(I_BRAVEARM); if ((ba && ba->evo) || P.hp > P.maxhp * 0.5f) v *= 1 + P.brave; }
    if (passive() == PASS_HEAVY && k == K_WEAPON && P.hp < P.maxhp * 0.35f) v *= 1.35f;
    return v;
}
static float stat_crit(int k) { return MINF(1, P.crit + (sid() == SID_SKYLY && k == K_WEAPON ? 0.08f : 0)); }
static float stat_knock(int k) { return P.knock_k * (k == K_WEAPON ? P.melee_knock : 1); }
static int stat_kind(int col, int cls) { return col == 0 ? K_WEAPON : col == 1 ? K_GUN : g_classes[cls].android ? K_TRAP : K_TECH; }
static float shield_add(float v)   // returns what went in: nothing while it is broken or full
{
    v = MINF(v, shield_max() - P.shield);
    if (P.shield_cd > 0 || v <= 0) return 0;
    P.shield += v; return v;
}

// recipe book: parts picked up are remembered (shared by every character); test / demo runs don't count
static int s_book_mark, s_book_rev0;
static void book_see(int part) { if (s_book_mark) part_mark_seen(part); }
static void stage_begin(int it, int st)   // an item reached an evolution stage (0 = picked up)
{
    if (it < 0 || it >= NUM_ITEMS || st < 0 || st > 2) return;
    s_item_stage[it] = (u8)st;
    if (s_stage_t[it][st] >= 0) return;
    s_stage_t[it][st] = s_time;
    if (s_npick < RS_PICKS) s_picks[s_npick++] = (RunPick){ (u8)it, (u8)st, (u16)MINF(s_time, 65535) };
}
static void unit_pick(int u, int kind)   // 0.9.7: a unit's moment on the damage graph (RP_UNIT*)
{
    if (u >= 0 && u < NUM_UNITS && s_npick < RS_PICKS) s_picks[s_npick++] = (RunPick){ (u8)u, (u8)kind, (u16)MINF(s_time, 65535) };
}
static void give_item(int item)
{
    book_see(item);
    Slot *s = find_slot(item);
    if (s) { if (s->lv < MAX_LV) s->lv++; recompute(); return; }
    if (is_gear(item)) {
        Slot *g = &P.gear[gear_slot(item)];
        if (g->id >= 0) return;               // one armor and one barrier per run
        *g = (Slot){ item, 1, 0, 0, 0, 0 };
        if (s_item_got[item] < 0) s_item_got[item] = s_time;
        stage_begin(item, 0);
        recompute();
        if (item == I_BARRIER) P.bubbles = P.bubble_max;
        return;
    }
    if (P.nslots >= MAX_SLOTS) return;
    P.slots[P.nslots++] = (Slot){ item, 1, 0, 0.3f, 0, 0 };
    if (s_item_got[item] < 0) s_item_got[item] = s_time;
    stage_begin(item, 0);
}

static void give_unit(int u)
{
    book_see(PART_UNIT + u);
    if (P.unit_lv[u] == 0) { if (P.nunits >= MAX_UNITS) return; P.nunits++; unit_pick(u, RP_UNIT); }
    if (P.unit_lv[u] < g_units[u].max) P.unit_lv[u]++;
    recompute();
}
// Monogrinder (2026-12-18): a picked-up monomate may also level one random thing you own that isn't maxed yet: a weapon
// slot item, your armor, your barrier, or a unit. Combos, sets and fused units start maxed, so they never take it.
// Returns its name (for the "<name> +1" line), NULL if nothing went up.
static const char *monogrinder(void)
{
    if (rng_f() >= CFG_MONOGRINDER_CHANCE) return NULL;
    int pool[MAX_SLOTS + 2 + NUM_UNITS], n = 0;   // < NUM_ITEMS = item, else NUM_ITEMS + unit
    for (int i = 0; i < P.nslots; i++) if (P.slots[i].lv < MAX_LV) pool[n++] = P.slots[i].id;
    for (int k = 0; k < 2; k++) if (P.gear[k].id >= 0 && P.gear[k].lv < MAX_LV) pool[n++] = P.gear[k].id;
    for (int u = 0; u < NUM_UNITS; u++) if (P.unit_lv[u] > 0 && P.unit_lv[u] < g_units[u].max) pool[n++] = NUM_ITEMS + u;
    if (!n) return NULL;
    int c = pool[rng_int(n)];
    if (c < NUM_ITEMS) { give_item(c); return g_items[c].name; }
    give_unit(c - NUM_ITEMS); return g_units[c - NUM_ITEMS].name;
}

// ------------------------------------------------------------------ enemies
static void wall_clear(float *x, float *y, float r);
static int ground_walker(const EnemyDef *d);
static int count_alive(void) { return s_alive_count; }

#ifndef NXDK
static int s_dummy, s_appr_spawned;   // RS_DUMMY: the RS_CROWD foe is a training dummy held 55 px to your right (no instant kill)
static int s_appr_on; static float s_appr_rate, s_appr_acc, s_appr_dist, s_appr_r = 470; static int s_appr_leaks, s_appr_kills;   // PC balance test RS_APPROACH: foes walk in from off-screen (kill distance, leaks)
static unsigned s_item_hits[NUM_ITEMS], s_item_casts[NUM_ITEMS]; static float s_item_over[NUM_ITEMS];   // PC balance tests: hits / casts / overkill per item
static int s_crowd_n, s_crowd_type = 1, s_crowd_pb = -1, s_pb_casts; static float s_crowd_r0 = 60, s_crowd_r1 = 260, s_crowd_hp, s_crowd_pb_every;   // PC balance test RS_CROWD (tools/crowddps.sh): a constant dense crowd
#else
#define s_dummy 0
#endif
static int s_solo; static float s_solo_hp;   // PC balance test (RS_SOLO): only the given items, no level-up picks, no damage taken; RS_ENHP = foe HP x
// a base damage scaled by difficulty, the clock, endless and ENDLESS+ (as a foe spawned now; the stage factor comes after)
static float endless_dmg_scale(float base, int boss)
{
    float tmin = s_time / 60.0f;
    return base * (boss ? g_diff_boss_dmg : g_diff_dmg)[s_cfg.diff] * (1 + tmin * CFG_ENEMY_DMG_PER_MIN) * (1 + ENDLESS_MIN() * CFG_ENDLESS_DMG_PER_MIN) * powf(CFG_ENDLESS2_DMG_GROWTH, ENDLESS2_MIN());
}
#ifndef NXDK
// PC test (tools/redboxtest.js): RS_HUNT=1 = the bot goes after red box runners and boxes in view, as a player does (2 = straight at
// them, 0 = not at all); a line per runner / box
static int hunt_test(void) { static int h = -1; if (h < 0) h = getenv("RS_HUNT") != NULL; return h; }
static void rb_log(const char *what, int type) { if (hunt_test()) { printf("RBOX %s %d %.0f\n", what, type, s_time); fflush(stdout); } }
#else
#define rb_log(what, type) ((void)0)
#endif
static int redbox_carrier(const Enemy *e);
static u32 big_bit(void)   // a bit no other big foe on the field uses (0 = all 32 taken)
{
    u32 used = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) if (s_en[i].alive) used |= s_en[i].bbit;
    u32 bit = ~used & (used + 1);
    for (int k = 0; k < MAX_SHOTS; k++) s_sh[k].bhit &= ~bit;   // a dead one's bit: shots still flying have not hit the new one
    return bit;
}
static int enemy_spawn(int type, float x, float y)
{
    for (int i = 0; i < MAX_ENEMIES; i++) if (!s_en[i].alive) {
        Enemy *e = &s_en[i]; memset(e, 0, sizeof *e); s_en_gen[i]++;
        // after 4:50 a Hildebear is sometimes the rare Hildeblue (this used to be rolled only on an
        // enemy's first frame, but e->t starts random, so it almost never happened)
        if (type == E_HILDEBEAR && s_time > 290 && rng_f() < 0.04f + P.luck * 0.05f) type = E_HILDEBLUE;
        if (type == E_POISON_LILY && rng_f() < 0.04f + P.luck * 0.05f) type = E_NAR_LILY;   // the rare lily (red box)
        const EnemyDef *d = &g_enemies[type];
        float tmin = s_time / 60.0f;
        e->type = (u8)type; e->alive = 1; e->x = x; e->y = y;
        if (d->boss || d->behavior == B_VOPART) e->bbit = big_bit();
        if (redbox_carrier(e)) rb_log("runner", type);
        // endless: on top of the clock's own growth, +CFG_ENDLESS_HP_PER_MIN HP and +CFG_ENDLESS_DMG_PER_MIN damage per minute
        // past the boss; ENDLESS+ (21:00) compounds on top (x CFG_ENDLESS2_*_GROWTH per minute)
        float em = ENDLESS_MIN(), e2 = ENDLESS2_MIN();
        e->maxhp = e->hp = d->hp * (d->boss ? g_diff_boss_hp : g_diff_hp)[s_cfg.diff] * (d->boss ? 1 : (1 + tmin * CFG_ENEMY_HP_PER_MIN + tmin * tmin * CFG_ENEMY_HP_PER_MIN2) * (1 + em * CFG_ENDLESS_HP_PER_MIN) * powf(CFG_ENDLESS2_HP_GROWTH, e2));
        e->dmg = endless_dmg_scale(d->dmg, d->boss);
        if (s_cfg.area == AREA_CAVE) { if (!d->boss) e->maxhp = e->hp *= CFG_CAVE_HP; e->dmg *= d->boss ? CFG_BOSS_DMG_CAVE : CFG_CAVE_DMG; }   // the Cave is the harder stage
        if (s_cfg.area == AREA_MINE) { if (!d->boss) e->maxhp = e->hp *= CFG_MINE_HP; e->dmg *= d->boss ? CFG_BOSS_DMG_MINE : CFG_MINE_DMG; }   // the Mine, harder again
        if (s_cfg.area == AREA_RUINS) { if (!d->boss) e->maxhp = e->hp *= CFG_RUINS_HP; e->dmg *= d->boss ? CFG_BOSS_DMG_RUINS : CFG_RUINS_DMG; }   // the Ruins, the hardest
        if (s_solo_hp > 0 && !d->boss) e->maxhp = e->hp *= s_solo_hp;   // RS_SOLO balance test: RS_ENHP=x tougher foes (no kill cap on damage)
        e->speed = d->speed * rng_range(0.9f, 1.1f);
        e->t = rng_range(0, 3);
        if (ground_walker(d)) wall_clear(&e->x, &e->y, d->radius + 4);   // never inside the Cave's rock
        s_alive_count++;
        // Mine attackers start part-charged, so the first volley / laser / blink comes while they close in (not on top of you)
        if (type == E_GARANZ) e->t2 = CFG_GARANZ_CD - 1.5f;
        if (type == E_GILLCHIC) e->t2 = rng_range(1.0f, 2.5f);
        if (type == E_SINOW_BEAT) e->t2 = rng_range(1.5f, 3.0f);
        if (type == E_DELSABER) e->t2 = rng_range(1.5f, 2.8f);   // Ruins: their first attack comes soon after they show up
        if (type == E_DARK_BELRA) e->t2 = CFG_BELRA_CD - rng_range(1.0f, 2.0f);
        if (type == E_CHAOS_SORCERER) { e->t2 = CFG_SORC_CD - rng_range(0.8f, 1.6f); e->ty = (float)rng_int(3); }
        if (type == E_CHAOS_BRINGER) e->t2 = CFG_BRINGER_CD - rng_range(1.5f, 2.5f);
        if (type == E_DARK_GUNNER) e->t2 = rng_range(1.0f, 2.5f);
        if (type == E_DUBSWITCH && count_alive() < MAX_ENEMIES - 60)   // a switch comes with its own Dubchics standing round it
            for (int k = 0; k < 4; k++) { float a = k * PI_F / 2 + 0.4f; enemy_spawn(E_DUBCHIC, x + cosf(a) * 70, y + sinf(a) * 50); }
        if (type == E_CANANE && count_alive() < 220)   // a Canane leads a ring of Canadines (they scatter when it falls)
            for (int k = 0; k < CFG_CANANE_ESCORTS; k++) {
                float a = k * 2 * PI_F / CFG_CANANE_ESCORTS;
                int c = enemy_spawn(E_CANADINE, x + cosf(a) * CFG_CANANE_RING, y + sinf(a) * CFG_CANANE_RING * 0.75f);
                if (c >= 0) { s_en[c].state = 4; s_en[c].tx = (float)i; s_en[c].ty = a; }
            }
        return i;
    }
    return -1;
}

// pushes a spot out along the line from the player until it is outside the view, with room for a sprite
// (the camera centres 20 px above the player, sprites stand up to ~80 px tall on their feet). A plain ring
// (400-460 px) still reached into the corners of the 640x480 view, so enemies sometimes appeared in sight.
static void push_out_of_view(float *x, float *y, float margin)
{
    float dx = *x - P.x, dy = *y - P.y, t = 1e9f;
    float hx = SCREEN_W / 2 + 40 + margin, top = SCREEN_H / 2 + 20 + 16 + margin, bot = SCREEN_H / 2 - 20 + 80 + margin;
    if (fabsf(dx) > 0.01f) t = MINF(t, hx / fabsf(dx));
    if (dy < -0.01f) t = MINF(t, top / -dy); else if (dy > 0.01f) t = MINF(t, bot / dy);
    if (t > 1 && t < 1e8f) { *x = P.x + dx * t; *y = P.y + dy * t; }
}

static void ring_pos(float r, float *x, float *y)
{
    float a = rng_range(0, 2 * PI_F);
    *x = P.x + cosf(a) * r; *y = P.y + sinf(a) * r;
    push_out_of_view(x, y, 0);
}

// a field box spot just outside the view, so crates never pop into sight (user 2026-12-05). Half lean
// toward where you face, VS-style, so you still walk into them.
static void offscreen_pos(float *x, float *y)
{
    float a = rng_f() < 0.5f ? atan2f(P.fy, P.fx) + rng_range(-1.0f, 1.0f) : rng_range(0, 2 * PI_F);
    *x = P.x + cosf(a) * 100; *y = P.y + sinf(a) * 100;
    push_out_of_view(x, y, rng_range(10, 160));
}

// ------------------------------------------------------------------ Forest scenery (user 2026-12-09)
// The field is one baked tile repeated forever (tools/forestmap.js): a looping dirt path with connectors to the
// neighbouring tiles, and PSO Forest scenery placed off the paths. Each prop has a ground ellipse (src/props.h)
// that blocks you and the walking enemies (they slide around it); flyers, bosses and every shot pass over.
#include "props.h"
#define MAX_PROPS 256
#define PATH_CLEAR 84   // px from a path's centre line that count as path (dirt + its ragged edge, forestmap.js)
typedef struct { float cx, cy; short rx, ry, ox, oy; short spr; } Prop;
static Prop s_props[MAX_PROPS];
static int s_nprops;
static int s_pg_n;
static void prop_grid_build(void);
static void props_init(void)
{
    s_nprops = 0; s_pg_n = 0;
    if (!map_tile()) return;
    for (int i = 0; i < map_prop_count() && s_nprops < MAX_PROPS; i++) {
        int k, x, y; map_prop(i, &k, &x, &y);
        if (k < 0 || k >= NUM_PROP_KINDS) continue;
        Prop *p = &s_props[s_nprops++];
        p->ox = g_prop_kinds[k].ox; p->oy = g_prop_kinds[k].oy;
        p->cx = (float)(x + p->ox); p->cy = (float)(y + p->oy);
        p->rx = g_prop_kinds[k].collide ? g_prop_kinds[k].rx : 0; p->ry = g_prop_kinds[k].collide ? g_prop_kinds[k].ry : 0;
        p->spr = (short)gfx_sprite_id(g_prop_kinds[k].spr);
    }
    prop_grid_build();
}
// Collidable props by place: each cell of the tile lists the props whose ellipse grown by PG_R reaches into it, in table
// order. A walker tests the few round it, not all of them (a full crowd made ~11,000 tests a frame, 40% of the game's own time)
#define PG_SH 7          // cells of 128 px
#define PG_N 32          // at most this many a side
#define PG_R 40          // for circles up to this radius; a bigger one tests every prop
#define PG_MAX 4096
static u16 s_pg_at[PG_N * PG_N + 1];
static u8 s_pg_i[PG_MAX];
static int s_pg_T;   // s_pg_n = cells a side, 0 = no grid
static u32 pg_axis(float c, int r)   // the cells along one axis that c +- r covers, the tile's repeats included
{
    u32 m = 0;
    for (int k = 0; k < s_pg_n; k++) for (int q = -1; q <= 1; q++)
        if (c - r - 2 + q * s_pg_T < (k + 1) << PG_SH && c + r + 2 + q * s_pg_T > k << PG_SH) m |= 1u << k;
    return m;
}
static void prop_grid_build(void)
{
    static u32 mx[MAX_PROPS], my[MAX_PROPS];
    _Static_assert(MAX_PROPS <= 256, "s_pg_i holds prop numbers in a byte");
    s_pg_T = map_tile(); s_pg_n = (s_pg_T + (1 << PG_SH) - 1) >> PG_SH;
    if (s_pg_n > PG_N) { s_pg_n = 0; return; }
    for (int i = 0; i < s_nprops; i++) {
        const Prop *p = &s_props[i];
        mx[i] = p->rx ? pg_axis(p->cx, p->rx + PG_R) : 0; my[i] = p->rx ? pg_axis(p->cy, p->ry + PG_R) : 0;
    }
    int n = 0;
    for (int c = 0; c < s_pg_n * s_pg_n; c++) {
        s_pg_at[c] = (u16)n;
        for (int i = 0; i < s_nprops; i++) if ((mx[i] >> (c % s_pg_n) & 1) && (my[i] >> (c / s_pg_n) & 1)) {
            if (n >= PG_MAX) { s_pg_n = 0; return; }
            s_pg_i[n++] = (u8)i;
        }
    }
    s_pg_at[s_pg_n * s_pg_n] = (u16)n;
}
// the props a circle of radius r at (x, y) can touch: *n of them; NULL = all, 0 .. *n - 1
static const u8 *props_near(float x, float y, float r, int *n)
{
    if (!s_pg_n || r > PG_R) { *n = s_nprops; return NULL; }
    int ix = (int)x % s_pg_T, iy = (int)y % s_pg_T;   // (a pixel off below 0: pg_axis has 2 px to spare)
    if (ix < 0) ix += s_pg_T;
    if (iy < 0) iy += s_pg_T;
    int c = (iy >> PG_SH) * s_pg_n + (ix >> PG_SH);
    *n = s_pg_at[c + 1] - s_pg_at[c];
    return s_pg_i + s_pg_at[c];
}
static int props_on(void) { return (s_nprops || map_has_walls()) && !s_arena; }   // the arena (far south) has none
static int walls_on(void) { return map_has_walls() && !s_arena; }                    // the Cave's rock walls
// walks a spot outward in a spiral to the nearest place at least r px clear of rock
static void wall_clear(float *x, float *y, float r)
{
    if (!walls_on() || map_wall_field(*x, *y, NULL, NULL) >= r) return;
    for (int k = 1; k < 6400; k++) {   // out to 800 px: the Forest's ledge is ~600 px thick (2026-12-12; was 200 px, enough for the Cave)
        float a = k * 2.4f, d = 10.0f * sqrtf((float)k), tx = *x + cosf(a) * d, ty = *y + sinf(a) * d;
        if (map_wall_field(tx, ty, NULL, NULL) >= r + 2) { *x = tx; *y = ty; return; }
    }
}
// pushes a circle out of the rock along the distance field's gradient; returns 1 and the outward normal on contact
static int wall_push(float *x, float *y, float r, float *nx, float *ny)
{
    if (!walls_on()) return 0;
    float gx, gy, d = map_wall_field(*x, *y, &gx, &gy);
    if (d >= r) return 0;
    float gl = sqrtf(gx * gx + gy * gy);
    if (gl < 0.05f) { wall_clear(x, y, r); if (nx) { *nx = 0; *ny = 1; } return 1; }   // deep inside: out the nearest way
    gx /= gl; gy /= gl;
    float push = MINF(r - d, 24.0f);
    *x += gx * push; *y += gy * push;
    if (nx) { *nx = gx; *ny = gy; }
    return 1;
}
// Flow field (user 2026-12-11: enemies path around the Cave's walls): Dijkstra from your cell over the wall grid in
// a window around you, rebuilt a few times a second. A walker whose cell is about as far as the straight line
// runs straight at you; one with rock in the way steps to its lowest neighbour.
#define FF_N 112
#define FF_INF 0xFFFF
#define FF_WALK 12   // a cell is open when its centre is this many px from rock
#define FF_EDGE 16   // ff_reach (0.9.3): cells this close to the window edge are not judged
static u16 s_ff_buf[2][FF_N * FF_N], *s_ff = s_ff_buf[0];   // s_ff = the finished field the walkers read
static int s_ff_ox, s_ff_oy, s_ff_pcx = 1 << 30, s_ff_pcy, s_ff_ok; static float s_ff_t;
static int ff_open(int gx, int gy) { return map_wall_cell(gx, gy) >= FF_WALK; }
// A rebuild runs in slices (2026-12-19 real HW: one whole Dijkstra = ~9 ms of a frame on the Xbox, 4x a second) into
// the other buffer, FF_SLICE cells a frame, while the walkers keep the previous field; done = swapped in. The very
// first field (s_ff_ok 0) is built at once. Dial's algorithm: costs 2 (straight) / 3 (diagonal), 4 rotating buckets.
#define FF_SLICE 3500
static struct {
    int busy, ox, oy, nq, pending, cost, head[4];
    u8 open[FF_N * FF_N]; u16 qcell[FF_N * FF_N * 4]; int qnext[FF_N * FF_N * 4];
} s_fb;
static int ff_step(int budget)   // returns 1 when the build is complete
{
    static const int ox[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, oy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    u16 *f = s_ff == s_ff_buf[0] ? s_ff_buf[1] : s_ff_buf[0];
    const u8 *open = s_fb.open;
    while (s_fb.pending > 0 && s_fb.cost < 60000) {
        int b = s_fb.cost & 3;
        while (s_fb.head[b] >= 0) {
            if (budget-- <= 0) return 0;   // (resumes inside this bucket next frame)
            int e = s_fb.head[b]; s_fb.head[b] = s_fb.qnext[e];
            s_fb.pending--;
            int cell = s_fb.qcell[e]; if (f[cell] != s_fb.cost) continue;
            int lx = cell % FF_N, ly = cell / FF_N;
            for (int k = 0; k < 8; k++) {
                int nx = lx + ox[k], ny = ly + oy[k];
                if (nx < 0 || ny < 0 || nx >= FF_N || ny >= FF_N) continue;
                if (!open[ny * FF_N + nx]) continue;
                if (k >= 4 && (!open[ly * FF_N + nx] || !open[ny * FF_N + lx])) continue;   // no corner cutting
                int nc = ny * FF_N + nx, nd = s_fb.cost + (k >= 4 ? 3 : 2);
                if (nd >= f[nc] || s_fb.nq >= FF_N * FF_N * 4) continue;
                f[nc] = (u16)nd; s_fb.qcell[s_fb.nq] = (u16)nc; s_fb.qnext[s_fb.nq] = s_fb.head[nd & 3]; s_fb.head[nd & 3] = s_fb.nq++; s_fb.pending++;
            }
        }
        s_fb.cost++;
    }
    s_ff = f; s_ff_ox = s_fb.ox; s_ff_oy = s_fb.oy; s_ff_ok = 1; s_fb.busy = 0;
    return 1;
}
static void flow_update(float dt)
{
    if (!walls_on()) { s_ff_ok = 0; s_fb.busy = 0; return; }
    int c = map_cell(), pcx = (int)floorf(P.x / c), pcy = (int)floorf(P.y / c);
    s_ff_t -= dt;
    if (!s_fb.busy) {
        if (s_ff_ok && (s_ff_t > 0 || (pcx == s_ff_pcx && pcy == s_ff_pcy && s_ff_t > -1))) return;
        s_ff_t = 0.25f; s_ff_pcx = pcx; s_ff_pcy = pcy;
        s_fb.ox = pcx - FF_N / 2; s_fb.oy = pcy - FF_N / 2;
        u16 *f = s_ff == s_ff_buf[0] ? s_ff_buf[1] : s_ff_buf[0];
        for (int i = 0; i < FF_N * FF_N; i++) f[i] = FF_INF;
        for (int ly = 0; ly < FF_N; ly++) map_open_row(s_fb.ox, s_fb.oy + ly, FF_N, FF_WALK, s_fb.open + ly * FF_N);   // (= ff_open per cell)
        int start = (FF_N / 2) * FF_N + FF_N / 2;
        for (int k = 0; k < 4; k++) s_fb.head[k] = -1;
        f[start] = 0; s_fb.qcell[0] = (u16)start; s_fb.qnext[0] = -1; s_fb.head[0] = 0; s_fb.nq = 1; s_fb.pending = 1; s_fb.cost = 0;
        s_fb.busy = 1;
    }
    ff_step(s_ff_ok ? FF_SLICE : 1 << 30);
}
// steers (*ux, *uy) (a unit vector toward you) around rock for a walker at (x, y)
static void flow_dir(float x, float y, float *ux, float *uy)
{
    if (!s_ff_ok) return;
    int c = map_cell(), lx = (int)floorf(x / c) - s_ff_ox, ly = (int)floorf(y / c) - s_ff_oy;
    if (lx < 1 || ly < 1 || lx >= FF_N - 1 || ly >= FF_N - 1) return;
    int here = s_ff[ly * FF_N + lx];
    int ax = abs(lx - FF_N / 2), ay = abs(ly - FF_N / 2), oct = 2 * (ax > ay ? ax : ay) + (ax < ay ? ax : ay);   // straight-line cost
    if (here != FF_INF && here <= oct + 3) return;   // nothing in the way
    int best = here, bx = 0, by = 0;
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
        if (!dx && !dy) continue;
        int v = s_ff[(ly + dy) * FF_N + lx + dx];
        if (v < best) { best = v; bx = dx; by = dy; }
    }
    if (!bx && !by) return;   // boxed in / unreachable: keep heading at you
    float tx = (s_ff_ox + lx + bx + 0.5f) * c - x, ty = (s_ff_oy + ly + by + 0.5f) * c - y, tl = sqrtf(tx * tx + ty * ty) + 0.01f;
    *ux = tx / tl; *uy = ty / tl;
}
static int ground_walker(const EnemyDef *d) { return !d->boss && d->behavior != B_FLYER && d->behavior != B_DRAGON && d->behavior != B_NANO; }
// offset of prop p's nearest copy from (x, y) (the tile repeats)
static inline void prop_delta(const Prop *p, float x, float y, float *dx, float *dy)
{
    float T = (float)map_tile();
    *dx = x - p->cx; *dx -= T * floorf(*dx / T + 0.5f);
    *dy = y - p->cy; *dy -= T * floorf(*dy / T + 0.5f);
}
// pushes a circle of radius r out of every prop ellipse it overlaps; returns 1 and the outward normal if it hit one
static int prop_push(float *x, float *y, float r, float *nx, float *ny)
{
    if (!props_on()) return 0;
    int hit = wall_push(x, y, r, nx, ny), n; const u8 *near = props_near(*x, *y, r, &n);
    for (int k = 0; k < n; k++) {
        const Prop *p = &s_props[near ? near[k] : k];
        if (!p->rx) continue;
        float dx, dy; prop_delta(p, *x, *y, &dx, &dy);
        float ex = p->rx + r, ey = p->ry + r;
        if (fabsf(dx) >= ex || fabsf(dy) >= ey) continue;
        float q = (dx * dx) / (ex * ex) + (dy * dy) / (ey * ey);
        if (q >= 1) continue;
        float d = sqrtf(q);
        if (d < 0.001f) { dx = 0; dy = ey; d = 1; }
        *x += dx / d - dx; *y += dy / d - dy;
        if (nx) { float gx = dx / (ex * ex), gy = dy / (ey * ey), gl = sqrtf(gx * gx + gy * gy) + 1e-6f; *nx = gx / gl; *ny = gy / gl; }
        hit = 1;
        if (near) {   // pushed, maybe into the next cell: go on there after this prop
            int i = (int)(p - s_props); near = props_near(*x, *y, r, &n);
            for (k = -1; k + 1 < n && near[k + 1] <= i; k++) { }
        }
    }
    return hit;
}
static int prop_blocked(float x, float y, float r)
{
    if (!props_on()) return 0;
    if (walls_on() && map_wall_field(x, y, NULL, NULL) < r + 2) return 1;
    int n; const u8 *near = props_near(x, y, r, &n);
    for (int k = 0; k < n; k++) {
        const Prop *p = &s_props[near ? near[k] : k];
        if (!p->rx) continue;
        float dx, dy; prop_delta(p, x, y, &dx, &dy);
        float ex = p->rx + r, ey = p->ry + r;
        if (fabsf(dx) < ex && fabsf(dy) < ey && (dx * dx) / (ex * ex) + (dy * dy) / (ey * ey) < 1) return 1;
    }
    return 0;
}
static int on_path(float x, float y) { return map_tile() && !s_arena && map_path_dist(x, y) < PATH_CLEAR; }
// something of radius r at (x, y) would sit in a prop's footprint or under its sprite (drops, crates and the warp
// are drawn beneath the scenery: canopies, tank tops); the sprite box loses a little at the sides, where the art is
// mostly see-through
static int spot_hidden(float x, float y, float r)
{
    if (prop_blocked(x, y, r)) return 1;
    for (int i = 0; i < s_nprops; i++) {
        const Prop *p = &s_props[i];
        if (p->spr < 0) continue;
        float dx, dy; prop_delta(p, x, y, &dx, &dy);
        if (fabsf(dx) > 200 + r || dy < -340 - r || dy > 80 + r) continue;
        int w = 0, h = 0, sax = 0, say = 0;
        gfx_sprite_size(p->spr, &w, &h); gfx_sprite_anchor(p->spr, &sax, &say);
        float px = dx + p->ox + sax, py = dy + p->oy + say;   // the drop's spot in the sprite's pixels
        if (px > w * 0.12f - r && px < w * 0.88f + r && py > -r && py < h - 2 + r) return 1;
    }
    return 0;
}
// nudges a spot outward in a spiral until nothing of the scenery is within r (footprints and sprites)
static void place_clear(float *x, float *y, float r)
{
    if (!props_on() || !spot_hidden(*x, *y, r)) return;
    for (int k = 1; k < 160; k++) {
        float a = k * 2.4f, d = 16.0f * sqrtf((float)k), tx = *x + cosf(a) * d, ty = *y + sinf(a) * d;
        if (!spot_hidden(tx, ty, r)) { *x = tx; *y = ty; return; }
    }
}
// the boss portal needs open floor (user 2026-12-14: it opened inside a Mine wall): no scenery within PORTAL_CLEAR_R,
// and no wall under the slab or behind its height on screen (a raised wall's face and roof are drawn north of its foot)
#define PORTAL_SLAB_HW 70
static int portal_spot_ok(float x, float y)
{
    if (props_on() && spot_hidden(x, y, PORTAL_CLEAR_R)) return 0;
    if (!walls_on()) return 1;
    if (map_wall_field(x, y, NULL, NULL) < PORTAL_CLEAR_R) return 0;
    for (int h = 0; h <= 170; h += 30)   // the slab, its frame and roof stand ~170 px tall on screen
        for (int k = -1; k <= 1; k++) if (map_wall_field(x + k * PORTAL_SLAB_HW, y - h, NULL, NULL) < 16) return 0;
    return 1;
}
// keeps the portal out of view if it can, but on open floor always: the nearest spot that passes, out of view first
static void portal_place(float *x, float *y)
{
    float bx = *x, by = *y;
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < 2400; k++) {
            float a = k * 2.4f, d = 14.0f * sqrtf((float)k), tx = bx + cosf(a) * d, ty = by + sinf(a) * d;
            if (!pass) push_out_of_view(&tx, &ty, PORTAL_VIEW_MARGIN);
            if (portal_spot_ok(tx, ty)) { *x = tx; *y = ty; return; }
        }
}
// drops land in the open (user 2026-12-10): nudged outward in a spiral to the nearest spot nothing hides
// can you walk to (x, y)? The flow field (Dijkstra from your cell, flow_update) knows for the window around you;
// outside it (far off screen) we trust the spot
static int ff_reach(float x, float y)
{
    if (!s_ff_ok) return 1;
    int c = map_cell(), lx = (int)floorf(x / c) - s_ff_ox, ly = (int)floorf(y / c) - s_ff_oy;
    // near the window's edge a way round may leave the window (looks cut off): trust only the inner part
    if (lx < FF_EDGE || ly < FF_EDGE || lx >= FF_N - FF_EDGE || ly >= FF_N - FF_EDGE) return 1;
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)   // a cell hugging the rock counts as closed: a reached
        if (s_ff[(ly + dy) * FF_N + lx + dx] != FF_INF) return 1;       // neighbour means you can walk up to it
    return 0;
}
static void vo_solids(float *x, float *y);
// Loot always lands where you can get it (0.9.3: enemies knocked into rock, flying over the ledge or hit outside an
// arena dropped their EXP / Meseta / red boxes out of reach). Arenas: inside the walls (the raft's deck, clear of
// Vol Opt's pillars). Rock maps: out of the rock, then the nearest spot the flow field reaches from where you are
// (no closed-off pockets).
static void drop_reach(float *x, float *y)
{
    if (s_arena) { arena_hold(x, y, 30, 40); if (s_vo_room.on) vo_solids(x, y); return; }
    if (!walls_on()) return;
    if (map_wall_field(*x, *y, NULL, NULL) < 16) wall_clear(x, y, 16);
    if (ff_reach(*x, *y)) return;
    for (int k = 1; k < 6400; k++) {   // out to 800 px (the Forest's ledge is ~600 px thick)
        float a = k * 2.4f, d = 10.0f * sqrtf((float)k), tx = *x + cosf(a) * d, ty = *y + sinf(a) * d;
        if (map_wall_field(tx, ty, NULL, NULL) >= 16 && ff_reach(tx, ty)) { *x = tx; *y = ty; return; }
    }
}
static void drop_clear(float *x, float *y)
{
    drop_reach(x, y);
    if (!props_on() || !spot_hidden(*x, *y, 6)) return;
    for (int k = 1; k < 120; k++) {
        float a = k * 2.4f, d = 14.0f * sqrtf((float)k), tx = *x + cosf(a) * d, ty = *y + sinf(a) * d;
        if (!spot_hidden(tx, ty, 6) && (!walls_on() || ff_reach(tx, ty))) { *x = tx; *y = ty; return; }
    }
}
// where a run starts: on the path loop, bottom of the tile's loop
static void map_start_spot(float *x, float *y)
{
    *x = 0; *y = 0;
    int T = map_tile(); if (!T) return;
    float bx = T * 0.5f, by = T * 0.5f + 700;
    for (int k = 0; k < 400; k++) {
        float a = k * 2.4f, d = 6.0f * sqrtf((float)k), tx = bx + cosf(a) * d, ty = by + sinf(a) * d;
        if (map_path_dist(tx, ty) <= 6 && !prop_blocked(tx, ty, 20)) { *x = tx; *y = ty; return; }
    }
    // no path there (Forest v2 2026-12-12: the ledge sits south of the centre): from the tile centre, farther out
    for (int k = 0; k < 6000; k++) {
        float a = k * 2.4f, d = 6.0f * sqrtf((float)k), tx = T * 0.5f + cosf(a) * d, ty = T * 0.5f + sinf(a) * d;
        if (map_path_dist(tx, ty) <= 6 && !prop_blocked(tx, ty, 20)) { *x = tx; *y = ty; return; }
    }
    *x = bx; *y = by;
}

// VS-style swarm (its bat walls): a line of flyers enters from angle a and flies straight across, ignoring you
static void line_swarm(int type, int count, float a)
{
    float dx = cosf(a), dy = sinf(a), px = -dy, py = dx;
    float sx0 = P.x - dx * 430, sy0 = P.y - dy * 330;
    push_out_of_view(&sx0, &sy0, 20);
    for (int i = 0; i < count; i++) {
        float o = (i - (count - 1) * 0.5f) * 26 + rng_range(-6, 6), back = rng_range(0, 50);
        int k = enemy_spawn(type, sx0 + px * o - dx * back, sy0 + py * o - dy * back);
        if (k >= 0) { s_en[k].state = 3; s_en[k].tx = dx; s_en[k].ty = dy; }   // (flyers: Mothmants, Nano Dragons, Canadines)
    }
}
static void spawn_event(const EventDef *ev)
{
    float x, y;
#ifndef NXDK
    if (g_autoplay) { printf("EVENT %.0f s: pattern %d type %d x%d (alive %d)\n", s_time, ev->pattern, ev->type, ev->count, count_alive()); fflush(stdout); }   // (was PATTERN, EV_WALL+ only)
#endif
    switch (ev->pattern) {
    case EV_WALL: {   // endless: a ring of foes right at the view's edge, all closing in, with one gap to slip out through
        float g = rng_range(0, 2 * PI_F);
        for (int i = 0; i < ev->count; i++) {
            float a = g + 0.45f + (2 * PI_F - 0.9f) * i / MAXF(1, ev->count - 1);   // 0.9 rad left open around g
            int k = enemy_spawn(ev->type, P.x + cosf(a) * 350, P.y - 20 + sinf(a) * (280 + (SCREEN_H - UI_H) / 2));   // (taller views: its top and bottom stay outside)
            if (k >= 0) { Fx *f = fx_add(FX_RING, s_en[k].x, s_en[k].y - 10, 0.4f, RGB(255, 120, 90)); if (f) f->r = 16; }
        }
        fx_text(P.x, P.y - 80, "Surrounded!", RGB(255, 150, 120));
        audio_sfx_ex(SFX_WARNING, 120, 1.0f, 0);
        break; }
    case EV_GARDEN: {   // endless: foes rise around you in sight (turrets and spawners), a flash where each one appears
        float a0 = rng_range(0, 2 * PI_F);
        for (int i = 0; i < ev->count; i++) {
            float a = a0 + 2 * PI_F * i / ev->count + rng_range(-0.15f, 0.15f), r = rng_range(200, 250);
            int k = enemy_spawn(ev->type, P.x + cosf(a) * r, P.y + sinf(a) * r * 0.75f);
            if (k >= 0) { Fx *f = fx_add(FX_RING, s_en[k].x, s_en[k].y - 10, 0.5f, RGB(255, 230, 140)); if (f) f->r = 24; }
        }
        fx_text(P.x, P.y - 80, "Ambush!", RGB(255, 220, 140));
        audio_sfx_ex(SFX_WARNING, 120, 1.15f, 0);
        break; }
    case EV_CROSS: {   // endless: two swarms crossing at right angles
        float a = rng_range(0, 2 * PI_F);
        line_swarm(ev->type, ev->count, a); line_swarm(ev->type, ev->count, a + PI_F / 2 * (rng_f() < 0.5f ? 1 : -1));
        fx_text(P.x, P.y - 80, "Crossfire!", RGB(200, 190, 255));
        audio_sfx_ex(SFX_WARNING, 120, 1.3f, 0);
        break; }
    case EV_RING:
        for (int i = 0; i < ev->count; i++) {
            float a = 2 * PI_F * i / ev->count;
            x = P.x + cosf(a) * 380; y = P.y + sinf(a) * 300; push_out_of_view(&x, &y, 0);
            enemy_spawn(ev->type, x, y);
        }
        break;
    case EV_PACK:
        ring_pos(440, &x, &y); push_out_of_view(&x, &y, 60);   // the pack spreads +-50 px
        for (int i = 0; i < ev->count; i++) {
            int t = ev->type;   // Rappy rush (Forest 5:30 + endless): a blue bird is 4x as likely
            if (t == E_RAPPY && rng_f() < 4 * (CFG_ALRAPPY_CHANCE + P.luck * CFG_ALRAPPY_LUCK)) t = E_AL_RAPPY;
            enemy_spawn(t, x + rng_range(-50, 50), y + rng_range(-50, 50));
        }
        if (ev->type == E_RAPPY) fx_text(P.x, P.y - 80, "Rappy rush!", RGB(255, 235, 110));
        break;
    case EV_LINE: {   // step out of its lane; they leave once past
        line_swarm(ev->type, ev->count, rng_range(0, 2 * PI_F));
        fx_text(P.x, P.y - 80, "Swarm!", RGB(200, 190, 255));
        audio_sfx_ex(SFX_WARNING, 120, 1.3f, 0);
        break; }
    case EV_BOSS:
        if (g_autoplay) { printf("BOSS EVENT at %.1f s (diff %d)\n", s_time, s_cfg.diff); fflush(stdout); }
        // the boss portal opens just out of view, roughly ahead of you, so it never pops in on screen (user
        // 2026-12-09); the edge arrow points the way. The boss waits behind it (arena_enter)
        s_portal = PORTAL_BOSS; s_portal_t = 0;
        { float a = atan2f(P.fy, P.fx) + rng_range(-0.6f, 0.6f);
          s_portal_x = P.x + cosf(a) * 100; s_portal_y = P.y + sinf(a) * 100;
          push_out_of_view(&s_portal_x, &s_portal_y, PORTAL_VIEW_MARGIN);
          portal_place(&s_portal_x, &s_portal_y); }   // clear of scenery and walls, out of view if possible
#ifndef NXDK
        if (getenv("RS_PORTAL_NEAR")) { s_portal_x = P.x + 40; s_portal_y = P.y - 90; }   // PC screenshot: the warp in view
        if (getenv("RS_PORTAL_SHOW")) { P.x = s_portal_x; P.y = s_portal_y + 170; }   // PC screenshot: you, right by where it opened
#endif
        s_boss_spawned = 1;
        fx_text(P.x, P.y - 90, "A boss portal has opened!", RGB(255, 90, 70));
        audio_sfx(SFX_WARNING);
        break;
    default:
        for (int i = 0; i < ev->count; i++) { ring_pos(400, &x, &y); enemy_spawn(ev->type, x, y); }
    }
}

static void grid_build(void)
{
    s_grid_x0 = P.x - GRID_N * GRID_CELL / 2; s_grid_y0 = P.y - GRID_N * GRID_CELL / 2;
    for (int i = 0; i < GRID_N * GRID_N; i++) s_grid_head[i] = -1;
    s_nvis = 0; s_grid_pad = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &s_en[i];
        if (!e->alive) continue;
        if (!g_enemies[e->type].boss && g_enemies[e->type].behavior != B_VOPART) s_grid_pad = MAXF(s_grid_pad, g_enemies[e->type].radius);   // bosses (and Vol Opt's screen, pillars) are reached as before: their HP is tuned to it
        int cx = (int)((e->x - s_grid_x0) / GRID_CELL), cy = (int)((e->y - s_grid_y0) / GRID_CELL);
        if (cx >= 0 && cy >= 0 && cx < GRID_N && cy < GRID_N) {
            int c = cy * GRID_N + cx; s_grid_next[i] = s_grid_head[c]; s_grid_head[c] = i;
        }
        // on-screen enemies = auto-aim targets. The Al Rappy counts too: it used to be left out, so guns and
        // targeted techniques never shot at the rare you were chasing.
        if (fabsf(e->x - P.x) < SCREEN_W / 2 + 10 && fabsf(e->y - P.y) < SCREEN_H / 2 + 10)
            s_vis[s_nvis++] = i;
    }
}

// collect enemies within r of (x,y)
static int gather(float x, float y, float r, int *out, int max)
{
    int n = 0;
    float q = r + s_grid_pad;   // cells hold a foe's centre: a foe whose edge is in reach can be centred one cell further out
    int cx0 = (int)((x - q - s_grid_x0) / GRID_CELL), cx1 = (int)((x + q - s_grid_x0) / GRID_CELL);
    int cy0 = (int)((y - q - s_grid_y0) / GRID_CELL), cy1 = (int)((y + q - s_grid_y0) / GRID_CELL);
    cx0 = CLAMP(cx0, 0, GRID_N - 1); cx1 = CLAMP(cx1, 0, GRID_N - 1);
    cy0 = CLAMP(cy0, 0, GRID_N - 1); cy1 = CLAMP(cy1, 0, GRID_N - 1);
    for (int cy = cy0; cy <= cy1; cy++) for (int cx = cx0; cx <= cx1; cx++)
        for (int i = s_grid_head[cy * GRID_N + cx]; i >= 0; i = s_grid_next[i]) {
            Enemy *e = &s_en[i];
            float rr = r + g_enemies[e->type].radius;
            if (e->alive && dist2(e->x, e->y, x, y) <= rr * rr) { out[n++] = i; if (n >= max) return n; }
        }
    return n;
}

static int nearest_enemy(float x, float y, float maxr, const int *excl, int nexcl)
{
    int best = -1; float bd = maxr * maxr;
    for (int k = 0; k < s_nvis; k++) {
        int i = s_vis[k]; Enemy *e = &s_en[i];
        if (!e->alive) continue;
        int skip = 0; for (int j = 0; j < nexcl; j++) if (excl[j] == i) skip = 1;
        if (skip) continue;
        float d = dist2(e->x, e->y, x, y);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static int random_visible(void) { return s_nvis ? s_vis[rng_int(s_nvis)] : -1; }

// Zonde's and Storm Wand: Indra's next target (user 2026-12-25): a red box runner within CFG_ZONDE_RUNNER, else the nearest enemy on screen that
// this cast's earlier strikes (used, radius r) don't reach yet: bolts on top of each other mostly hit ground where the
// first one has just killed everything. Round again once every enemy is covered.
static int zonde_target(int *used, int *nu, float r)
{
    for (int pass = 0; pass < 2; pass++) {
        int best = -1, runner = 0; float bd = 1e12f;
        for (int k = 0; k < s_nvis; k++) {
            int i = s_vis[k], skip = 0; const Enemy *e = &s_en[i];
            if (!e->alive) continue;
            float d = dist2(e->x, e->y, P.x, P.y);
            int run = g_enemies[e->type].behavior == B_RAPPY_RARE && d < CFG_ZONDE_RUNNER * CFG_ZONDE_RUNNER;
            if (run < runner || (run == runner && d >= bd)) continue;
            for (int j = 0; j < *nu; j++) if (used[j] == i || dist2(e->x, e->y, s_en[used[j]].x, s_en[used[j]].y) < r * r) skip = 1;
            if (!skip) { bd = d; best = i; runner = run; }
        }
        if (best >= 0) { used[(*nu)++] = best; return best; }
        *nu = 0;
    }
    return -1;
}

// ---- monomate / telepipe drop rules (user 2026-12-10; numbers in config.h)
static float s_mono_cd;                       // monomate cooldown left (s) after one was picked up
static float s_pipe_since, s_pipe_xp_t;      // s since the last telepipe dropped / was used (or the run began); EXP check timer
static int s_pipe_xp_rich;                    // the EXP on the field is worth CFG_TELEPIPE_XP_LEVELS level-ups or more
static void pipe_reset(void) { s_pipe_since = 0; }
// monomate chance multiplier: x FULL at full HP .. x LOW at LOW_HP_FRAC of max HP and below; 0 while cooling down
static float mono_mult(void)
{
    if (s_mono_cd > 0) return 0;
    float f = P.maxhp > 0 ? P.hp / P.maxhp : 1, k = (1 - f) / (1 - CFG_MONOMATE_LOW_HP_FRAC);
    k = CLAMP(k, 0.0f, 1.0f);
    static const float cls_mult[NUM_CLASSES] = CFG_MONOMATE_CLASS_MULT;   // per-class tuning (config.h)
    float cm = (s_cfg.cls >= 0 && s_cfg.cls < NUM_CLASSES) ? cls_mult[s_cfg.cls] : 1.0f;
    static const float diff_mult[NUM_DIFF] = CFG_MONOMATE_DIFF_MULT;      // ... and per difficulty
    if (s_cfg.diff >= 0 && s_cfg.diff < NUM_DIFF) cm *= diff_mult[s_cfg.diff];
    return cm * (CFG_MONOMATE_FULL_HP_MULT + (CFG_MONOMATE_LOW_HP_MULT - CFG_MONOMATE_FULL_HP_MULT) * k);
}
// what a monomate heals: a share of max HP, but never less than CFG_MONOMATE_HEAL_MIN
static float monomate_heal(void) { return MAXF(CFG_MONOMATE_HEAL_MIN, floorf(P.maxhp * CFG_MONOMATE_HEAL + 0.5f)); }
// telepipe chance multiplier: 0 during the cooldown, x LATE_MULT after LATE_SECS without one, x XP_BOOST with lots of EXP out
static float pipe_mult(void)
{
    if (s_pipe_since < CFG_TELEPIPE_COOLDOWN) return 0;
    return (s_pipe_since >= CFG_TELEPIPE_LATE_SECS ? CFG_TELEPIPE_LATE_MULT : 1.0f) * (s_pipe_xp_rich ? CFG_TELEPIPE_XP_BOOST : 1.0f);
}
static void pipe_update(float dt)
{
    if ((s_pipe_xp_t -= dt) <= 0) {   // twice a second: is the EXP on the field worth XP_LEVELS level-ups?
        s_pipe_xp_t = 0.5f;
        double ground = 0, need = P.exp_next - P.exp;
        for (int l = 1; l < CFG_TELEPIPE_XP_LEVELS; l++) need += exp_to_next(P.level + l);
        for (int k = 0; k < MAX_PICKUPS; k++) if (s_pk[k].alive && s_pk[k].type == PK_EXP) ground += ceilf(s_pk[k].value * P.exp_mult);
        s_pipe_xp_rich = ground >= need;
    }
    s_pipe_since += dt;
    if (s_mono_cd > 0) s_mono_cd -= dt;
}

// the foes that always drop a red box (rare Rappy kinds incl. Pouilly Slime, Sinow Gold, La Dimenian; Hildeblue, Nar Lily)
static int redbox_carrier(const Enemy *e)
{
    return g_enemies[e->type].behavior == B_RAPPY_RARE || e->type == E_HILDEBLUE || e->type == E_NAR_LILY;
}
static int s_rb_drops, s_rb_base, s_rb_late; static float s_rb_next, s_rb_th;   // boxes dropped this run, those before 8:00, the pacer's state
static int s_rb_lost;   // runners that got away and aren't replaced (this part of the plan): their boxes are gone
static int rb_chased(const Enemy *e) { return e->chase >= CFG_REDBOX_CHASE_SECS; }
// a runner is gone (user 2026-12-25): the chance that redbox_pacer sends another one for it depends on whether you chased it
static void runner_gone(const Enemy *e)
{
    int chased = rb_chased(e), again = rng_f() < (chased ? CFG_REDBOX_AGAIN : CFG_REDBOX_AGAIN_IDLE);
    if (!again) s_rb_lost++;
    rb_log(chased ? (again ? "again" : "lost") : (again ? "again_idle" : "lost_idle"), e->type);
}
static void drop_redbox(float x, float y) { s_rb_drops++; rb_log("drop", 0); pickup_add(PK_REDBOX, x, y, 0); }
static void drop_loot(Enemy *e)
{
    const EnemyDef *d = &g_enemies[e->type];
    if (s_fz_room && s_fz.phase >= FZ_P3) return;   // Dark Falz: nothing drops after phase 2 (user 2026-12-15)
    if (e->revived || d->behavior == B_VOPART) return;   // a restarted Dubchic: its loot was already dropped the first time; Vol Opt's parts drop nothing
    float ex = e->x, ey = e->y; drop_reach(&ex, &ey);   // one reachable spot for all of it (0.9.3)
    float rw = g_diff_reward[s_cfg.diff] * (e->elite ? CFG_ELITE_REWARD : 1);   // an endless elite: x5 EXP / meseta, sure meseta, a red box
    pickup_add(PK_EXP, ex, ey, d->exp * rw);
    if (e->elite) drop_redbox(ex - 10, ey);
    float mes_chance = CFG_ENEMY_MESETA_CHANCE + P.luck * 0.5f;
    if (rng_f() < mes_chance || d->boss || e->elite) {
        float amt = (CFG_ENEMY_MESETA_MIN + rng_int(CFG_ENEMY_MESETA_RAND)) * rw * (sid() == SID_YELLOWBOZE ? CFG_YELLOWBOZE_MESETA : 1) * (d->boss ? CFG_BOSS_MESETA_MULT : 1) * MESETA_GAIN;
        pickup_add(PK_MESETA, ex + 6, ey, amt);
    }
    if (rng_f() < (CFG_ENEMY_MONOMATE + P.luck * CFG_ENEMY_MONOMATE_LUCK) * mono_mult()) pickup_add(PK_MONOMATE, ex, ey, 0);
    if (rng_f() < CFG_ENEMY_TELEPIPE * pipe_mult()) { pickup_add(PK_TELEPIPE, ex, ey, 0); pipe_reset(); }
    if (d->behavior == B_RAPPY_RARE || e->type == E_HILDEBLUE || e->type == E_NAR_LILY
        || ((e->type == E_HILDEBEAR || e->type == E_GRASS_ASSASSIN || e->type == E_GARANZ || e->type == E_DARK_BELRA) && rng_f() < CFG_HILDEBEAR_REDBOX + P.luck)) drop_redbox(ex, ey);   // the Hildebear event enemy of each stage (0.9.3: + Mine Garanz, Ruins Dark Belra)
    if (d->boss) { pickup_add(PK_REDBOX, ex, ey, 0); pickup_add(PK_TRIMATE, ex + 20, ey, 0); }
}

static int enemy_sprite(const Enemy *e, int idx, int sd);
static void kill_enemy(int i);
// a Dubchic fell: the nearest live Dubswitch in reach restarts it later
static void dubchic_down(const Enemy *e)
{
    int best = -1; float bd = CFG_DUBSWITCH_R * CFG_DUBSWITCH_R;
    for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && s_en[k].type == E_DUBSWITCH) { float d = dist2(s_en[k].x, s_en[k].y, e->x, e->y); if (d < bd) { bd = d; best = k; } }
    if (best < 0 || s_nrv >= MAX_REVIVE) return;
    s_rv[s_nrv++] = (Revive){ e->x, e->y, s_time + CFG_DUBSWITCH_REVIVE, best };
}
// a Dubswitch broke: its restarts are off and every Dubchic it powers shuts down with it
static void dubswitch_down(int sw, float x, float y)
{
    for (int k = 0; k < s_nrv; ) { if (s_rv[k].sw == sw) { s_rv[k] = s_rv[--s_nrv]; continue; } k++; }
    for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && s_en[k].type == E_DUBCHIC && dist2(s_en[k].x, s_en[k].y, x, y) < CFG_DUBSWITCH_R * CFG_DUBSWITCH_R) kill_enemy(k);
    for (int k = 0; k < s_nrv; ) { if (!s_en[s_rv[k].sw].alive || s_en[s_rv[k].sw].type != E_DUBSWITCH) { s_rv[k] = s_rv[--s_nrv]; continue; } k++; }   // the shut-down ones' wrecks too
    Fx *f = fx_add(FX_RING, x, y - 10, 0.5f, RGB(255, 225, 80)); if (f) f->r = 90;
}
static void vo_beaten(void);
static void kill_enemy(int i)
{
    Enemy *e = &s_en[i];
    if (!e->alive) return;
#ifndef NXDK
    if (s_appr_on) { s_appr_kills++; s_appr_dist += sqrtf(dist2(e->x, e->y, P.x, P.y)); }
#endif
    {   // the body flashes and blinks out (drawn by FX_CORPSE)
        int flip, sd = enemy_dir(e, &flip), id = enemy_sprite(e, i, sd);
        Fx *c = id >= 0 ? fx_add(FX_CORPSE, e->x, e->y - (g_enemies[e->type].behavior == B_FLYER ? 18 : 0), 0.3f, 0) : NULL;
        if (c) { c->spr = id; c->flip = flip; }
    }
    e->alive = 0; s_alive_count--;
    if (!e->revived && g_enemies[e->type].behavior != B_VOPART) s_kills++;   // a restarted Dubchic is not a new kill (user 2026-12-14)
    if (g_enemies[e->type].boss) s_boss_n++;
    drop_loot(e);
    if (e->type == E_DUBCHIC) dubchic_down(e);
    if (e->type == E_DUBSWITCH) dubswitch_down(i, e->x, e->y);
    if (e->type == E_POFUILLY && e->tx == 0) {   // a Pofuilly splits in two smaller ones once (they don't split again)
        const float x = e->x, y = e->y;   // (the first half may take this very slot)
        for (int s2 = -1; s2 <= 1; s2 += 2) {
            int k = enemy_spawn(E_POFUILLY, x + s2 * 14, y);
            if (k >= 0) { s_en[k].tx = 1; s_en[k].maxhp = s_en[k].hp *= 0.35f; s_en[k].kx = s2 * 140; }
        }
    }
    Fx *f = fx_add(FX_RING, e->x, e->y - 10, 0.3f, RGB(200, 220, 255)); if (f) f->r = g_enemies[e->type].radius + 6;
    {   // PSO-style dissolve: motes of the enemy's color (lightened) drift up and fade
        const EnemyDef *d = &g_enemies[e->type];
        u32 c = d->color, lc = RGB(((c >> 16) & 255) / 2 + 110, ((c >> 8) & 255) / 2 + 110, (c & 255) / 2 + 110);
        int n = d->boss ? 70 : d->radius > 20 ? 14 : 7;
        part_burst(PT_GLOW, e->x, e->y, d->radius, lc, n, 20, d->boss ? 260 : 90, 30, d->boss ? 260 : 120, 0.55f, d->boss ? 16 : 8, 60);
        part_burst(PT_SPARK, e->x, e->y, d->radius, RGB(255, 255, 255), d->boss ? 30 : 3, 100, 260, 60, 200, 0.25f, 1, 400);
    }
    audio_sfx_ex(SFX_KILL, 120, rng_range(0.85f, 1.15f), (int)(e->x - P.x) / 2);
    if (g_enemies[e->type].boss) {
        s_shake = 0.6f;
        audio_sfx(SFX_BLAST); audio_sfx(SFX_LEVELUP);
#ifndef NXDK
        if (s_arena && !s_boss_beaten) {
            if (s_vo_room.on) printf("BOSSFIGHT area %d: %.1f s (phase 1 %.1f s, phase 2 %.1f s) hurt %.0f\n", s_cfg.area, s_time - s_bf_t0, s_bf_p2 - s_bf_t0, s_time - s_bf_p2, s_dmg_taken);
            else printf("BOSSFIGHT area %d: %.1f s hurt %.0f\n", s_cfg.area, s_time - s_bf_t0, s_dmg_taken);
            fflush(stdout);
            if (getenv_test("RS_QUIT_BOSS")) exit(0);   // tools/bossfight.sh: done once the boss is down
        }
#endif
        if (s_arena && !s_boss_beaten) {
            // area clear: the run counts as cleared from here on, and the exit portal opens in the middle
            s_boss_beaten = 1; s_beaten_t = s_time; s_beaten_a = s_anim; s_clear_banner = 5.0f; s_boss_idx = -1;
            s_portal = PORTAL_EXIT; s_portal_t = 0; s_portal_x = s_arena_cx; s_portal_y = s_arena_cy;
            vo_beaten();   // Vol Opt's body stood on the portal: no longer solid, fades out (0.9.3)
            audio_music_volume(90);
            // its drops (red box, trimate, meseta) fly to you, so none is left behind in the arena
            for (int k = 0; k < MAX_PICKUPS; k++) if (s_pk[k].alive && s_pk[k].type != PK_TELEPIPE) s_pk[k].magnet = 1;
        } else {   // Endless Forest: the bar and arrow go to a Dragon still alive
            fx_text(P.x, P.y - 90, "Dragon defeated!", RGB(255, 230, 120)); s_boss_idx = -1;
            for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && g_enemies[s_en[k].type].boss) s_boss_idx = k;
        }
        if (s_raft) for (int k = 0; k < MAX_HAZ; k++) s_hz[k].alive = 0;   // his beams and junk stop with him
    }
}

static int s_ftrap_evo, s_ctrap_evo;   // evolved Freeze / Confuse Trap owned (bonuses in damage_enemy)
// Knockback with a per-enemy window (0.9.5): once pushed, an enemy is not pushed again for CFG_KNOCK_IMMUNE s. A
// stronger hit inside the window only adds what it has over the push already taken, so the pushes inside one window
// never add up to more than its strongest single hit (no juggling); bosses never move.
static void enemy_push(Enemy *e, float kx, float ky)
{
    if (g_enemies[e->type].boss) return;
    float m = sqrtf(kx * kx + ky * ky);
    if (m < 0.01f) return;
    if (e->knock_cd > 0) { if (m <= e->knock_m) return; float s = (m - e->knock_m) / m; kx *= s; ky *= s; }
    else e->knock_cd = CFG_KNOCK_IMMUNE;
    e->knock_m = m;
    float fk = e->frozen > 0 ? CFG_FROZEN_KNOCK : 1;   // frozen: 3% (0.9.32)
    e->kx += kx * fk; e->ky += ky * fk;
}
// Freeze with diminishing returns (0.9.5): every freeze that lands on one enemy lasts CFG_FREEZE_DR shorter than the
// one before, down to (1 - CFG_FREEZE_DR_MAX) of the full time. A freeze shorter than what is left changes nothing.
static void enemy_freeze(Enemy *e, float dur)
{
    dur *= MAXF(1 - CFG_FREEZE_DR * e->freeze_n, 1 - CFG_FREEZE_DR_MAX);
    if (dur <= e->frozen) return;
    if (e->frozen <= 0) { e->kx *= CFG_FROZEN_KNOCK; e->ky *= CFG_FROZEN_KNOCK; }   // a fresh freeze stops the slide
    e->frozen = dur;
    if (e->freeze_n < 255) e->freeze_n++;
}
// Confusion (0.9.7): the same diminishing returns as freezes, counted on its own
static void enemy_confuse(Enemy *e, float dur)
{
    dur *= MAXF(1 - CFG_CONFUSE_DR * e->confuse_n, 1 - CFG_CONFUSE_DR_MAX);
    if (dur <= e->confused) return;
    e->confused = dur;
    if (e->confuse_n < 255) e->confuse_n++;
}
static int s_freeze_pass;           // Gibarta Lv.30 / Ice Staff: Dagon held: a frozen foe's death freezes the closest foe (0.9.32, was the shatter)
static void blast(int item, float x, float y, float r, float dmg, int flags, float chance, u32 color);
static float s_item_dmg[NUM_ITEMS], s_pb_dmg, s_item_raw[NUM_ITEMS];   // damage dealt per weapon / by Photon Blasts (results screen)
static void flow_mark(int item, int flags);
static void tech_shards(float x, float y);
static float wcd(const Slot *sl);
static void damage_enemy(int i, float dmg, int flags, float chance, float kx, float ky, int src)
{
    Enemy *e = &s_en[i];
    if (!e->alive) return;
    const EnemyDef *d = &g_enemies[e->type];
    if (s_fz_room && d->boss && s_fz.trans) return;   // Dark Falz between phases: untouchable
    if (e->type == E_FALZ3 && (s_fz.p5in > 0 || s_fz.up > 0)) return;   // form 3 descending / risen out of reach
    int hit_it = src >= 0 && src < NUM_ITEMS ? src : s_hit_item >= 0 && s_hit_item < NUM_ITEMS ? s_hit_item : -1;
    int hit_k = hit_it >= 0 ? g_items[hit_it].kind : -1;
    float crit_ch = P.crit + (sid() == SID_SKYLY && hit_k == K_WEAPON ? 0.08f : 0);
    int lucky = unit_heavenly(U_LUCK);
    if (lucky) for (int k = 0; k < 10; k++) if (P.luck_t[k] > 0) crit_ch += CFG_LUCK_STACK;   // Heavenly/Luck streak
    int crit = !(flags & SF_PROC) && ((flags & SF_ALWAYS_CRIT) || rng_f() < crit_ch);
    if (crit && lucky) { int lo = 0; for (int k = 1; k < 10; k++) if (P.luck_t[k] < P.luck_t[lo]) lo = k; P.luck_t[lo] = CFG_LUCK_STACK_T; PERK(6); }
    if (unit_heavenly(U_POWER) && e->hp > e->maxhp * 0.75f) { dmg *= 1.25f; PERK(0); }   // Heavenly/Power: opener
    if (passive() == PASS_FLOW) flow_mark(hit_it, flags);                    // FOnewm: element stacks
    if (P.shifta_t > 0) { dmg *= 1.10f; s_sig_n++; }   // FOmarl: Shifta
    if (passive() == PASS_SNIPER && hit_k == K_GUN)   // RAcast: +1% per 50 px between you and the foe, max +10%
    {   float sb = MINF(0.10f, 0.01f * sqrtf(dist2(e->x, e->y, P.x, P.y)) / 50); dmg *= 1 + sb; s_sig_sum += sb; s_sig_n++; }
    if (passive() == PASS_SPELLBLADE && hit_k == K_WEAPON && P.sb_budget > 0) {   // HUnewearl: melee hits cut tech cooldowns
        float c = MINF(0.05f, P.sb_budget); P.sb_budget -= c; s_sig_sum += c;
        for (int q = 0; q < P.nslots; q++) if (g_items[P.slots[q].id].kind == K_TECH) P.slots[q].timer -= c;
    }
    if (sid() == SID_BLUEFULL && (flags & SF_FREEZE)) chance += 0.10f;
    if (crit) dmg *= P.crit_dmg;   // x2, Heavenly/Luck and Crimson Coat add
    if (e->confused > 0) dmg *= 1 + CFG_CONFUSED_DMG;   // 0.9.5: +10% (was +30%); frozen enemies no longer take more (Freeze Trap+ had +30%)
    if (P.mylla_t > 0) dmg *= CFG_PB_MYLLA_DMG;   // Mylla & Youlla buff
    if (P.brave > 0) { Slot *ba = gear_eff(I_BRAVEARM); if ((ba && ba->evo) || P.hp > P.maxhp * 0.5f) dmg *= 1 + P.brave; }   // Brave Armor / DB's Armor
    dmg *= rng_range(0.9f, 1.1f);
    int instakill = 0;
    if ((flags & SF_MEGID) && !d->boss && !s_dummy && rng_f() < chance && dmg < e->hp) { dmg += e->maxhp * CFG_MEGID_CURSE; instakill = 1; }   // 0.9.32: a curse (+10% max HP) instead of the kill
    {   float dealt = MINF(dmg, MAXF(e->hp, 0));
        if (src >= 0 && src < NUM_ITEMS) { s_item_dmg[src] += dealt; s_item_raw[src] += dealt; s_stage_dmg[src][s_item_stage[src] % 3] += dealt;
#ifndef NXDK
            s_item_hits[src]++; s_item_over[src] += dmg - dealt;
#endif
        } else if (src == -1 || src == -2) s_pb_dmg += dealt;
        dmg_step_add(s_time, dealt);
        if (crit) s_crit_n++;
        if (!instakill && dmg > s_best_hit && ((src >= 0 && src < NUM_ITEMS) || src == -1 || src == -2)) { s_best_hit = dmg; s_best_hit_item = src >= 0 ? src : 255; } }
    if (s_fz_room) {
        if (s_fz.phase == FZ_P2 && !s_fz.trans && e->type == E_DARVANT) s_fz.dmg += MINF(dmg, MAXF(e->hp, 0));   // fills the phase 2 bar
        if (d->boss && e->hp - dmg < 1) { dmg = MAXF(0, e->hp - 1); fz_boss_down(i); }   // the script ends each form
    }
    e->hp -= dmg;
    if (crit && hit_k == K_TECH && unit_heavenly(U_TP))   // Heavenly/TP: technique crits explode
        { blast(hit_it, e->x, e->y, CFG_TP_BLAST_R, dmg * CFG_TP_BLAST, SF_PROC, 0, 0); PERK(10); }
    if (e->flash < (d->boss ? -0.25f : -0.12f)) e->flash = d->boss ? 0.05f : 0.08f;   // a blink (bosses at most ~3x a second, others ~5x) instead of staying white under constant hits
    if (instakill) {   // Megid curse (0.9.32, was an instant kill): the damage in violet with "CURSED" under it, a dark-violet flash ring
        num_hit(i, (int)(dmg + 0.5f), DMG_MEGID, 2);
        Fx *kf = fx_add(FX_RING, e->x, e->y - 10, 0.35f, RGB(120, 40, 190)); if (kf) kf->r = d->radius + 14;
    } else num_hit(i, (int)(dmg + 0.5f), dmg_color(s_hit_item >= 0 ? s_hit_item : src), crit);
    audio_sfx_ex(SFX_HIT, crit ? 150 : 90, rng_range(0.9f, 1.1f) * (crit ? 0.8f : 1), (int)(e->x - P.x) / 2);
    {   // hit sparks (fewer when the screen is busy)
        int ns = s_nvis > 120 ? (rng_f() < 0.3f) : crit ? 4 : 2;
        float hy = e->y - g_enemies[e->type].radius - (d->behavior == B_FLYER ? 18 : 0);
        float hz = e->y - hy;
        u32 tc = dmg_color(s_hit_item >= 0 ? s_hit_item : src);   // sparks in the damage type's colour (effects pass)
        u32 sc = crit ? RGB(255, 210, 90) : tc;
        part_burst(PT_SPARK, e->x, e->y, hz, sc, ns + 1, 120, 260, 40, 160, 0.2f, 1, 500);
        Part *g = part_add(PT_GLOW, e->x, e->y, hz, crit ? RGB(255, 200, 80) : gfx_col_scale(tc, 205), 0.12f, crit ? 18 : 12);
        if (crit) { Part *st = part_add(PT_STAR, e->x, e->y, hz + 4, RGB(255, 235, 150), 0.22f, 7); (void)st; }
        (void)g;
    }
    if ((flags & SF_FREEZE) && !d->boss && rng_f() < chance) {   // 0.9.32: freezes last CFG_FREEZE_DUR as long; a fresh freeze stops the slide
        enemy_freeze(e, (src == I_FTRAP || src == I_FROSTCHAOS ? 2.0f : 1.8f) * CFG_FREEZE_DUR);
    }
    if (flags & SF_CONFUSE) enemy_confuse(e, s_ctrap_evo == 2 ? 6.5f : s_ctrap_evo ? 5.5f : 4.5f);   // Confuse Trap+ 5.5 s (Frost Chaos Mine 6.5 s)
    enemy_push(e, kx, ky);   // 0.9.5: once per CFG_KNOCK_IMMUNE s
    if (e->hp <= 0 && e->alive && e->frozen > 0 && !d->boss) {
        if (s_freeze_pass) {   // Gibarta Lv.30 / Ice Staff: Dagon (0.9.32): half the freeze left goes to the closest foe
            int near[16], nn = gather(e->x, e->y, CFG_FREEZE_PASS_R, near, 16), best = -1; float bd = 1e9f;
            for (int k = 0; k < nn; k++) {
                const Enemy *f = &s_en[near[k]];
                if (near[k] == i || !f->alive || f->hp <= 0 || g_enemies[f->type].boss) continue;
                float dd = dist2(f->x, f->y, e->x, e->y); if (dd < bd) { bd = dd; best = near[k]; }
            }
            if (best >= 0) {
                Enemy *f = &s_en[best]; enemy_freeze(f, e->frozen * 0.5f); PERK(11);
                part_burst(PT_SHARD, f->x, f->y, 14, RGB(180, 230, 255), 6, 60, 160, 30, 140, 0.4f, 2, 400);
            }
        }
        if (unit_heavenly(U_TECHNIQUE)) { tech_shards(e->x, e->y); PERK(9); }   // Heavenly/Technique: 8 ice shards
    }
    if (e->hp <= 0 && e->alive && !(flags & SF_PROC)) {
        if (hit_k == K_TECH && unit_heavenly(U_MIND))   // Heavenly/Mind: the kill bursts
            { blast(hit_it, e->x, e->y, CFG_MIND_BURST_R, dmg * CFG_MIND_BURST, SF_PROC, 0, 0); PERK(1); }
        if (hit_k == K_WEAPON && unit_heavenly(U_BATTLE) && src >= 0)   // Heavenly/Battle: the kill cuts that weapon's cooldown
            for (int q = 0; q < P.nslots; q++) if (P.slots[q].id == src) { P.slots[q].timer -= CFG_BATTLE_KILL_CD * wcd(&P.slots[q]); PERK(8); }
    }
    if (e->hp <= 0 && e->alive && !e->revived && d->behavior != B_VOPART) {   // kill credit (results screen / Records; not for restarted Dubchics)
        if (src >= 0 && src < NUM_ITEMS) { s_item_kills[src]++; s_item_kraw[src]++; s_stage_kills[src][s_item_stage[src] % 3]++; }
        else if (src == -1 || src == -2) s_pb_kills++;
        const Slot *sc = P.sacred_t <= 0 ? gear_eff(I_SACRED) : NULL;   // Sacred Cloth / Morning Prayer: some shield per kill
        if (sc && shield_add(P.maxhp * (sc->evo ? CFG_SACRED_SHIELD_EVO : CFG_SACRED_SHIELD)) > 0) P.sacred_t = CFG_SACRED_CD;
    }
    if (e->hp <= 0) kill_enemy(i);
}

// knockback multiplier of an item (config.h CFG_KNOCK_TABLE; 1 for anything not listed)
static float item_knock(int item)
{
    static float t[NUM_ITEMS]; static int ready;
    if (!ready) {
        for (int k = 0; k < NUM_ITEMS; k++) t[k] = 1;
#define KNOCK_SET(it, v) t[it] = (v);
        CFG_KNOCK_TABLE(KNOCK_SET)
#undef KNOCK_SET
        ready = 1;
    }
    return item >= 0 && item < NUM_ITEMS ? t[item] : 1;
}
// shot can hit enemy once per sid
static int try_hit(Shot *s, int i)
{
    Enemy *e = &s_en[i];
    if (e->bbit) {   // a boss takes more than 8 different shots in a moment: hits[] forgot the first ones and they hit again, every frame
        if (s->bhit & e->bbit) return 0;
        s->bhit |= e->bbit;
    } else {
        for (int k = 0; k < 8; k++) if (e->hits[k] == s->sid) return 0;
        e->hits[e->hitpos++ & 7] = s->sid;
    }
    // every hit nudges the enemy away (more for knockback weapons, less for big enemies)
    float dx = e->x - P.x, dy = e->y - P.y, l = sqrtf(dx * dx + dy * dy) + 0.01f;
    float push = ((s->flags & SF_KNOCK) ? CFG_KNOCK_HEAVY : CFG_KNOCK_NUDGE) * MINF(1, 16 / g_enemies[e->type].radius);
    if (s->item >= 0 && g_items[s->item].kind == K_WEAPON) push *= P.melee_knock;
    push *= item_knock(s->owner);   // per item (owner: a combo's shots count as the combo, e.g. Baranz = half)
    push *= P.knock_k;              // Psy Armor
    float kx = dx / l * push, ky = dy / l * push;
    int hi = s_hit_item; s_hit_item = s->item;
    damage_enemy(i, s->item == PBS_PILLAR ? s->dmg * pbs_boss(i) : s->dmg, s->flags, s->chance, kx, ky, s->owner);
    s_hit_item = hi;
    return 1;
}

static void blast(int item, float x, float y, float r, float dmg, int flags, float chance, u32 color)
{
    Shot *s = shot_add(SK_BLAST, item, x, y, dmg);
    if (!s) return;
    s->r = r; s->flags = flags; s->chance = chance; s->life = s->maxlife = item == I_FTRAP || item == I_CTRAP || item == I_GIBARTA ? 0.55f : item == I_BAZOOKA || item == I_SHOT ? 0.42f : 0.25f;   // freeze / confuse: long enough to read (hits land on frame 1)
    (void)color;
}

// ------------------------------------------------------------------ weapons
// evolved items: x damage on top of the evolution bonus { evolved, second evolution } (0.9.8.2 curve pass; 0 = 1)
static const float s_evo_dmg[NUM_ITEMS][2] = {
    [I_SABER] = { 1.20f, 1.30f },
    [I_DAGGER] = { 0.90f, 1.00f },
    [I_PARTISAN] = { 0.65f, 1.00f },
    [I_SLICER] = { 0.60f, 1.00f },
    [I_SHOT] = { 1.20f, 1.00f },
    [I_FOIE] = { 0.55f, 1.00f },
    [I_GIFOIE] = { 1.45f, 1.65f },
    [I_RAFOIE] = { 0.75f, 1.00f },
    [I_BARTA] = { 1.10f, 1.00f },
    [I_RABARTA] = { 1.20f, 1.00f },
    [I_GIZONDE] = { 1.10f, 1.00f },
    [I_GRANTS] = { 1.50f, 1.30f },
    [I_MEGID] = { 1.20f, 1.00f },
    [I_DTRAP] = { 1.15f, 1.00f },
    [I_CTRAP] = { 0.90f, 1.00f },
    [I_KATANA] = { 1.20f, 1.40f },
    [I_BAZOOKA] = { 0.65f, 0.60f },
    [I_LAUNCHER] = { 1.00f, 1.10f },
};
static float evo_dmg(const Slot *sl)
{
    float k = sl->evo ? s_evo_dmg[sl->id][sl->evo > 1] : 1;
    return k > 0 ? k : 1;
}
static float wdmg(const Slot *sl)
{
    const ItemDef *d = &g_items[sl->id];
    float k = s_cast_k;
    if (sid() == SID_YELLOWBOZE) k *= 1.03f;
    if (sid() == SID_PINKAL && sl->id == I_GRANTS) k *= 1.10f;
    if (passive() == PASS_HEAVY && d->kind == K_WEAPON && P.hp < P.maxhp * 0.35f) k *= 1.35f;   // HUcast: Heavy Frame
    if (passive() == PASS_MEDIC && d->kind == K_GUN && P.medic_t > 0) k *= 1.05f;               // RAmarl: after a Resta
    float grow = 0.22f;   // gear sets keep the old growth and no trim (crowd tune 2026-12-12)
    if (d->kind != K_ARMOR && d->kind != K_BARRIER) { k *= CFG_ITEM_DMG; grow = CFG_ITEM_LV_GROWTH; }
    if (sl->id == I_FOIE) grow = CFG_FOIE_LV_GROWTH;   // a level adds a fireball instead
    if (d->kind == K_TECH) k *= CFG_TECH_DMG;   // 0.9.32: techniques -15%
    return d->dmg * (1 + grow * (sl->lv - 1)) * (sl->evo ? 1.5f : 1) * (sl->evo > 1 ? 1.15f : 1) * evo_dmg(sl) * P.dmg_k[d->kind] * (s_neutral ? 1 : role_bonus(s_cfg.cls, d->kind)) * k;
}
static int flow_stacks(void);
static float warea(const Slot *sl)
{
    const ItemDef *d = &g_items[sl->id];
    float fl = d->kind == K_TECH && passive() == PASS_FLOW ? 1 + CFG_FLOW_AREA * flow_stacks() : 1;   // FOnewm stacks
    return d->area * (1 + 0.07f * (sl->lv - 1)) * P.area_k[d->kind] * (sl->evo ? 1.2f : 1) * fl;
}
static float wcd(const Slot *sl)
{
    const ItemDef *d = &g_items[sl->id];
    float cd = d->cooldown * (sl->id == I_FOIE ? 1 : 1 - 0.04f * (sl->lv - 1)) * P.cd_k[d->kind] * (sl->evo ? 0.85f : 1);   // (Foie: longer volleys instead of faster casts)
#ifndef NXDK
    static float cdk; if (!cdk) cdk = getenv("RS_CDK") ? (float)atof(getenv("RS_CDK")) : 1;   // PC test (tools/bursttest.js): cooldown factor
    cd *= cdk;
#endif
    return MAXF(cd, 0.08f);
}
// Mechgun / H&S25 Justice / Foie / Psycho Wand: a cast starts a burst, update_weapons sends its rounds out (aux_n = rounds left, aux_t = time to the next)
static int volley_len(const Slot *sl) { return sl->id == I_FOIE ? sl->lv : g_items[sl->id].count; }   // fireballs in one volley
static int burst_rounds(const Slot *sl)
{
    const ItemDef *d = &g_items[sl->id];
    if (sl->id == I_FOIE) return volley_len(sl) * (sl->evo ? 2 : 1);
    if (sl->id == I_AGNI) return volley_len(sl) * 2;   // Foie Lv.30's second volley, at 60%
    if (sl->id == I_JUSTICE) return d->count + 1 + 2 * P.gun_count;   // Yasminkov 9000M: +1 round (it has +2)
    return d->count + sl->lv / 3 + P.gun_count + (sl->evo ? 2 : 0);
}
#ifndef NXDK
static unsigned s_burst_promised, s_burst_fired;   // PC test (RS_BURSTSTAT): rounds promised by casts, rounds fired
#endif
static void burst_start(Slot *sl)
{
#ifndef NXDK
    s_burst_promised += burst_rounds(sl);
#endif
    if (!sl->aux_n) sl->aux_t = 0;
    sl->aux_n += burst_rounds(sl);   // rounds still waiting (a burst a few frames long can run late) stay queued
}

static void aim_at(int target, float *ax, float *ay)
{
    if (target >= 0) {
        float dx = s_en[target].x - P.x, dy = s_en[target].y - P.y, l = sqrtf(dx * dx + dy * dy) + 0.001f;   // feet to feet = body to body (it aimed 12 px high)
        *ax = dx / l; *ay = dy / l;
    } else { *ax = P.fx; *ay = P.fy; }
}

static void fire_bullet(int item, float ax, float ay, float spd, float dmg, float life, int pierce, int flags, float chance, float r)
{
    Shot *s = shot_add(SK_BULLET, item, P.x, P.y - 14, dmg);
    if (!s) return;
    if (item >= 0 && (g_items[item].kind == K_GUN || g_items[item].kind == K_TECH)) spd *= P.proj_k;   // Infantry Gear
    s->vx = ax * spd; s->vy = ay * spd; s->life = s->maxlife = life; s->pierce = pierce; s->flags = flags; s->chance = chance; s->r = r;
}

// Katana: a crescent that rolls out from where you stand toward ang (half = half its width), reaching len
static void fire_wave(int item, float ang, float half, float len, float dmg, float life)
{
    Shot *s = shot_add(SK_WAVE, item, P.x, P.y, dmg);
    if (!s) return;
    s->ang = ang; s->angw = half; s->len = len; s->r = 12; s->flags = SF_KNOCK; s->life = s->maxlife = life; s->pierce = 999;
}
// the spot on screen where a blast of radius r hits the most enemies (Bazooka); 0 = nothing in reach
static int densest_point(float reach, float r, float *ox, float *oy)
{
    int best = -1, bn = 0, step = s_nvis > 48 ? s_nvis / 48 : 1;
    for (int a = 0; a < s_nvis; a += step) {
        const Enemy *e = &s_en[s_vis[a]];
        if (!e->alive || dist2(e->x, e->y, P.x, P.y) > reach * reach) continue;
        int n = 0;
        for (int b = 0; b < s_nvis; b++) { const Enemy *f = &s_en[s_vis[b]]; if (f->alive && dist2(e->x, e->y, f->x, f->y) < r * r) n++; }
        if (n > bn) { bn = n; best = s_vis[a]; }
    }
    if (best < 0) return 0;
    *ox = s_en[best].x; *oy = s_en[best].y;
    return 1;
}
static void fire_shell(int item, float tx, float ty, float spd, float dmg, float blast_r)
{
    float dx = tx - P.x, dy = ty - (P.y - 14), l = sqrtf(dx * dx + dy * dy) + 0.01f;
    spd *= P.proj_k;
    Shot *s = shot_add(SK_BULLET, item, P.x, P.y - 14, dmg);
    if (!s) return;
    s->vx = dx / l * spd; s->vy = dy / l * spd; s->life = s->maxlife = MAXF(0.15f, l / spd); s->r = 8;
    s->pierce = 999; s->flags = SF_SHELL; s->blast_r = blast_r;
}
static Slot *find_slot(int item);
// Cannon Rouge's split: 3 smaller blasts around a blast (dmg = the blast's damage)
static void split_blasts(int item, float x, float y, float r, float dmg)
{
    for (int k = 0; k < 3; k++) {
        float a = s_anim * 3 + k * 2.094f;
        Shot *q = shot_add(SK_BLAST, item, x + cosf(a) * r * 0.8f, y + sinf(a) * r * 0.6f, dmg * 0.45f);
        if (q) { q->r = r * 0.6f; q->delay = 0.18f + 0.06f * k; q->life = q->maxlife = item == I_BAZOOKA || item == I_SHOT ? 0.36f : 0.25f; q->flags = SF_KNOCK; }
    }
}
// a shell landing: the blast, Ano Bazooka's burning patch, Cannon Rouge's 3 splits (Meteor Smash inherits them)
static void shell_impact(const Shot *s)
{
    int so = s_owner; s_owner = s->owner;   // the blast, patch and splits are credited to the weapon that fired the shell
    blast(I_BAZOOKA, s->x, s->y + 14, s->blast_r, s->dmg, SF_KNOCK, 0, 0);
    s_shake = MAXF(s_shake, 0.15f);
    Slot *l = find_slot(I_BAZOOKA);
    int evo = l ? l->evo : s->owner == I_BARANZ || s->owner == I_METEORMINE;
    if (evo) {   // a burning patch: hurts what stands in it twice a second
        Shot *q = shot_add(SK_PATCH, I_BAZOOKA, s->x, s->y + 14, s->dmg * 0.15f);
        if (q) { q->r = s->blast_r * 0.7f; q->life = q->maxlife = 2.5f; q->rehit = 0.5f; q->pierce = 999; }
    }
    if ((l && l->evo > 1) || s->owner == I_METEORMINE) split_blasts(I_BAZOOKA, s->x, s->y + 14, s->blast_r, s->dmg);
    s_owner = so;
}
// Resta / Snow Queen: heal; part of what would overheal goes into the shield (strength s: SHIELD_STR above)
static void resta_heal(float heal, float str)
{
    heal *= CFG_RESTA_HEAL;   // 0.9.32: Resta weaker overall (Snow Queen too)
    if (passive() == PASS_SHIFTA) { heal *= 1 + CFG_RESTA_CLASS; P.shifta_t = 3; }   // FOmarl: Shifta / Deband for 3 s (+20%, was +50%)
    if (passive() == PASS_MEDIC) P.medic_t = 3;                        // RAmarl: guns +5% for 3 s (0.7.91)
    if (sid() == SID_PINKAL) heal *= 1.25f;
    float room = P.maxhp - P.hp, to_hp = MINF(room, heal), over = heal - to_hp;
    P.hp += to_hp; s_healed += to_hp;
    float add = shield_add(over * RESTA_CONV(str));
    if (to_hp >= 1) num_add(P.x, P.y - 50, (int)to_hp, RGB(120, 255, 160));
    if (add >= 1) num_add(P.x + 14, P.y - 62, (int)add, RGB(150, 220, 255));
}

static void fire_arc(int item, float ang, float half, float r, float dmg, int flags, float life)
{
    Shot *s = shot_add(SK_ARC, item, P.x, P.y, dmg);
    if (!s) return;
    s->ang = ang; s->angw = half; s->r = r; s->flags = flags; s->life = s->maxlife = life; s->pierce = 999;
}

static void fire_line(int item, float ax, float ay, float len, float width, float dmg, int flags, float chance)
{
    if (item == I_BARTA)
        for (float t = 20; t < len; t += 22) {
            Part *q = part_add(PT_SHARD, P.x + ax * t, P.y + ay * t, 6, RGB(190, 235, 255), rng_range(0.4f, 0.7f), 3);
            if (q) { q->vx = rng_range(-30, 30); q->vy = rng_range(-20, 20); q->vz = rng_range(80, 200); q->grav = 600; }
        }
    if (item == I_RIFLE) part_add(PT_GLOW, P.x + ax * 16, P.y + ay * 16, 14, RGB(255, 210, 140), 0.1f, 16);
    Shot *s = shot_add(SK_LINE, item, P.x, P.y - 12, dmg);
    if (!s) return;
    s->vx = ax; s->vy = ay; s->len = len; s->r = width; s->flags = flags; s->chance = chance;
    s->life = s->maxlife = 0.2f; s->pierce = 999; s->delay = 0; s->rehit = 1;  // rehit=1: needs initial hit pass
}

// Launcher: the direction (from your feet) whose beam of half-width w and length len crosses the most enemies;
// 0 = nobody in reach. Candidate directions = toward each visible enemy (at most ~40 of them).
// how far a beam from the muzzle (your feet - 12) runs in direction (ux, uy) before it leaves the screen
static float beam_edge(float ux, float uy)
{
    float px = P.x - s_cam_x, py = P.y - 12 - s_cam_y, t = 4000;
    if (ux > 0.001f) t = MINF(t, (SCREEN_W - px) / ux); else if (ux < -0.001f) t = MINF(t, -px / ux);
    if (uy > 0.001f) t = MINF(t, (SCREEN_H - py) / uy); else if (uy < -0.001f) t = MINF(t, -py / uy);
    return MAXF(t, 40);
}
// Launcher range (user 2026-12-10b): at its furthest the beam reaches the edge of the screen. k = the share of the
// way to the edge it covers (Launcher 0.8, Phonon Maser and up 1.0; Giga Frame's range bonus also stops at the edge)
static float beam_len(float ux, float uy, float k) { return beam_edge(ux, uy) * MINF(1, k * P.proj_k); }
static int best_line(float k, float w, float *ax, float *ay, float *olen)
{
    int bn = 0, step = s_nvis > 40 ? s_nvis / 40 : 1;
    for (int a = 0; a < s_nvis; a += step) {
        const Enemy *e = &s_en[s_vis[a]];
        float dx = e->x - P.x, dy = e->y - P.y, l = sqrtf(dx * dx + dy * dy);
        if (!e->alive || l < 1) continue;
        float ux = dx / l, uy = dy / l, len = beam_len(ux, uy, k); int n = 0;
        if (l > len) continue;
        for (int b = 0; b < s_nvis; b++) {
            const Enemy *f = &s_en[s_vis[b]];
            if (!f->alive) continue;
            float fx = f->x - P.x, fy = f->y - P.y, t = fx * ux + fy * uy;
            if (t < 0 || t > len) continue;
            if (fabsf(fx * uy - fy * ux) < w + g_enemies[f->type].radius) n++;
        }
        if (n > bn) { bn = n; *ax = ux; *ay = uy; if (olen) *olen = len; }
    }
    return bn > 0;
}
// a wide photon beam (SK_LINE, drawn as telepipe light laid on its side): hits everything along it once;
// linger > 0 (Guilty Light): it stays that much longer, and foes that walk in take burn once
static void fire_beam(int item, float ax, float ay, float len, float w, float dmg, float linger, float burn)
{
    Shot *s = shot_add(SK_LINE, item, P.x, P.y - 12, dmg);
    if (!s) return;
    s->vx = ax; s->vy = ay; s->len = len; s->r = w; s->pierce = 999; s->rehit = 1;   // rehit 1: the first hit pass
    s->life = s->maxlife = 0.35f + linger; s->ang = linger; s->blast_r = burn; s->rehit_t = 0.12f;
    u32 c = g_items[I_LAUNCHER].color;
    part_add(PT_GLOW, P.x + ax * 14, P.y + ay * 14, 14, RGB(230, 250, 255), 0.12f, 26);   // muzzle flash
    for (float t = 20; t < MINF(len, 110); t += 15) {   // motes thrown off the sides of the beam, near the muzzle only
        float side = rng_f() < 0.5f ? -1 : 1, sp = rng_range(40, 110);
        Part *q = part_add(PT_SPARK, P.x + ax * t - ay * w * 0.5f * side, P.y + ay * t + ax * w * 0.5f * side, 12, c, rng_range(0.2f, 0.4f), 1);
        if (q) { q->vx = -ay * side * sp + ax * 60; q->vy = ax * side * sp + ay * 60; q->vz = rng_range(20, 80); q->drag = 3; }
    }
}

// Gifoie, Magical Piece: how far their spirals wind out. They run on an oval round your body (SPIRAL_Q as high as wide);
// its top stops CFG_SPIRAL_REACH of the way to the top of the screen, measured with the camera centred on you, so a boss
// room's edges don't change it. The spiral's time goes with the reach: a longer way out takes longer
#define SPIRAL_Q 0.8f
static float spiral_reach(float area) { return MINF(area, (SCREEN_H / 2 + 20 - 14) * CFG_SPIRAL_REACH / SPIRAL_Q); }

static void use_weapon(Slot *sl)
{
    const ItemDef *d = &g_items[sl->id];
    float dmg = wdmg(sl), area = warea(sl);
    int lv = sl->lv, evo = sl->evo;
    float fang = atan2f(P.fy, P.fx);
    float ax, ay;
    // directional weapons aim at the closest enemy in reach (else where you face), so retreating
    // from a swarm doesn't throw every swing or ice line away from it
    float fx = P.fx, fy = P.fy;
    if (sl->id == I_SABER || sl->id == I_SWORD || sl->id == I_PARTISAN || sl->id == I_BARTA || sl->id == I_LAVIS || sl->id == I_VJAYA) {
        int t = nearest_enemy(P.x, P.y, area + 30, NULL, 0);
        if (t >= 0) { aim_at(t, &ax, &ay); fang = atan2f(ay, ax); fx = ax; fy = ay; }
    }
    {   // firing sound (delayed blasts - Rafoie, Zonde, Grants, traps - sound when they go off)
        static const signed char snd[NUM_ITEMS] = {
            SFX_SLASH, SFX_SLASH, SFX_SLASH, SFX_SLASH, SFX_SLASH, SFX_SHOT, SFX_SHOT, -1, SFX_SHOT,
            -1, SFX_FIRE, -1, SFX_ICE, SFX_ICE, -1, SFX_ZAP, -1, SFX_FIRE, SFX_HEAL, -1, -1, -1 };   // (Foie: each fireball, fire_volley)
        static const float pitch[NUM_ITEMS] = {
            1.0f, 0.7f, 1.35f, 0.85f, 1.6f, 1.1f, 0.7f, 1, 0.8f, 1.0f, 0.8f, 1, 1.0f, 0.8f, 1, 1.0f, 1, 0.55f, 1.0f, 1, 1, 1 };
        if (sl->id <= I_CTRAP && snd[sl->id] >= 0) audio_sfx_ex(snd[sl->id], sl->id == I_RESTA ? 200 : 130, pitch[sl->id], 0);
    }
    switch (sl->id) {
    case I_SABER:
        fire_arc(sl->id, fang, evo ? PI_F : 1.05f, area, dmg, SF_KNOCK, d->duration);
        if (lv >= 4 && !evo) fire_arc(sl->id, fang + PI_F, 1.05f, area, dmg, SF_KNOCK, d->duration);
        // Excalibur (second evolution, user 2026-12-12): every 3rd slash a ring of light rolls out through everything
        if (evo > 1 && ++sl->aux_n >= 3) { sl->aux_n = 0; fire_wave(sl->id, fang, PI_F, area * 2.6f, dmg * 0.5f, 0.45f); audio_sfx_ex(SFX_SLASH, 120, 0.6f, 0); }   // ring dmg 0.8 -> 0.5 (crowd tune 2026-12-12)
        break;
    case I_SWORD:
        fire_arc(sl->id, fang, 1.65f, area, dmg, SF_KNOCK, d->duration);
        if (evo) for (int k = -1; k <= 1; k++)
            fire_bullet(sl->id, cosf(fang + k * 0.3f), sinf(fang + k * 0.3f), 340, dmg * 0.6f, 0.7f, 99, 0, 0, 14);
        break;
    case I_DAGGER: {
        int n = d->count + lv / 3 + (evo ? 2 : 0), used[8], nu = 0;
        for (int k = 0; k < n && k < 8; k++) {
            int t = nearest_enemy(P.x, P.y, area * 3, used, nu);
            if (t >= 0) used[nu++] = t;
            aim_at(t, &ax, &ay);
            fire_arc(sl->id, atan2f(ay, ax), 0.45f, area, dmg, evo ? SF_ALWAYS_CRIT * (rng_f() < 0.3f) : 0, d->duration);
        }
        break; }
    case I_PARTISAN:
        fire_line(sl->id, fx, fy, area, 20, dmg, SF_KNOCK, 0);
        if (evo) { fire_line(sl->id, cosf(fang + 0.35f), sinf(fang + 0.35f), area, 20, dmg, SF_KNOCK, 0);
                   fire_line(sl->id, cosf(fang - 0.35f), sinf(fang - 0.35f), area, 20, dmg, SF_KNOCK, 0); }
        break;
    case I_SLICER: {
        int n = d->count + lv / 3 + (evo ? 2 : 0);
        for (int k = 0; k < n; k++) {
            int t = random_visible();
            aim_at(t, &ax, &ay);
            float a = atan2f(ay, ax) + rng_range(-0.3f, 0.3f);
            Shot *s = shot_add(SK_BOOMERANG, sl->id, P.x, P.y - 14, dmg);
            if (!s) break;
            s->vx = cosf(a) * d->speed; s->vy = sinf(a) * d->speed; s->life = s->maxlife = d->duration; s->pierce = 999; s->r = area;
            s->rehit = 0.5f; if (evo && rng_f() < 0.4f) s->flags |= SF_ALWAYS_CRIT;
        }
        break; }
    case I_HANDGUN: {
        int n = d->count + lv / 4 + P.gun_count + (evo ? 1 : 0), used[12], nu = 0;   // Lv8 Varista: 4 shots (+1 RAmar), was 6
        for (int k = 0; k < n && k < 12; k++) {
            int t = nearest_enemy(P.x, P.y, 500, used, nu);
            if (t >= 0) used[nu++] = t;
            aim_at(t, &ax, &ay);
            fire_bullet(sl->id, ax, ay, d->speed, dmg, d->duration, d->pierce + P.gun_pierce + (evo ? 1 : 0), 0, 0, 5);
        }
        break; }
    case I_RIFLE:
        aim_at(nearest_enemy(P.x, P.y, area, NULL, 0), &ax, &ay);
        fire_line(sl->id, ax, ay, area, 40, dmg, evo ? SF_FREEZE : 0, 0.35f);   // line width 10 -> 24 (crowd tune 2026-12-12)
        if (lv >= 5) fire_line(sl->id, -ax, -ay, area * 0.7f, 40, dmg * 0.8f, evo ? SF_FREEZE : 0, 0.35f);
        break;
    case I_MECHGUN:
        burst_start(sl);
        break;
    case I_SHOT: {
        int n = d->count + lv / 2 + P.gun_count + (evo ? 3 : 0);
        float spread = evo ? 1.0f : 0.6f;
        float rng_k = evo ? 1.25f : 1;   // Spread Needle: range +25% (user 2026-12-07)
        aim_at(nearest_enemy(P.x, P.y, 260 * rng_k, NULL, 0), &ax, &ay);
        float a0 = atan2f(ay, ax);
        for (int k = 0; k < n; k++) {
            float a = a0 + spread * ((float)k / (n - 1 > 0 ? n - 1 : 1) - 0.5f);
            fire_bullet(sl->id, cosf(a), sinf(a), d->speed * rng_range(0.9f, 1.1f), dmg, d->duration * rng_k, 3 + P.gun_pierce + (evo ? 2 : 0), 0, 0, 4);   // pierce 1 -> 3 (crowd tune 2026-12-12)
        }
        break; }
    case I_FOIE:   // the volley leaves one fireball at a time: fire_volley
        burst_start(sl);
        break;
    case I_GIFOIE: {   // spirals wind out from you (draft 2): area = how far they go and how long they last; a new
        // cast starts before the last one ends, so late runs have several layers going at once
        int n = d->count + lv / 4 + (evo ? 2 : 0) + (evo > 1 ? 1 : 0);
        area = spiral_reach(area);
        float dur = d->duration * (area / d->area), a0   /* Agni's +20% duration dropped (crowd tune 2026-12-12) */ = rng_range(0, 2 * PI_F);
        for (int k = 0; k < n; k++) {
            Shot *s = shot_add(SK_ORBIT, sl->id, P.x, P.y, dmg);
            if (!s) break;
            s->ang = a0 + 2 * PI_F * k / n; s->len = area; s->r = 13; s->life = s->maxlife = dur;
            s->pierce = 999; s->rehit = 0.5f; s->vx = d->speed; s->blast_r = 1;   // blast_r 1 = spiral (radius grows)
        }
        break; }
    case I_RAFOIE: {
        int n = d->count + lv / 3 + (evo ? 1 : 0);
        for (int k = 0; k < n; k++) {
            int t = random_visible();
            float x = t >= 0 ? s_en[t].x : P.x + rng_range(-200, 200), y = t >= 0 ? s_en[t].y : P.y + rng_range(-150, 150);
            Shot *s = shot_add(SK_BLAST, sl->id, x, y, dmg);
            if (!s) break;
            s->r = area; s->delay = 0.35f + 0.1f * k; s->life = s->maxlife = 0.42f; s->flags = SF_KNOCK;   // 0.42: room to grow then fade
        }
        break; }
    case I_BARTA:
        fire_line(sl->id, fx, fy, area, 28, dmg, SF_FREEZE, evo ? 0.5f : 0.25f);
        if (evo || lv >= 6) fire_line(sl->id, -fx, -fy, area, 28, dmg, SF_FREEZE, evo ? 0.5f : 0.25f);
        break;
    case I_RABARTA: {
        Shot *s = shot_add(SK_NOVA, sl->id, P.x, P.y, dmg);
        if (s) { s->len = area; s->life = s->maxlife = d->duration; s->flags = SF_FREEZE; s->chance = evo ? 0.6f : 0.35f; s->pierce = 999; }
        break; }
    case I_ZONDE: {
        int n = d->count + lv / 2 + (evo ? 2 : 0), used[16], nu = 0;
        for (int k = 0; k < n && k < 16; k++) {
            int t = zonde_target(used, &nu, area);
            if (t < 0) break;
            Shot *s = shot_add(SK_BLAST, sl->id, s_en[t].x, s_en[t].y, dmg);
            if (!s) break;
            s->r = area; s->delay = 0.06f * k; s->life = s->maxlife = 0.2f;
            Fx *f = fx_add(FX_LINE, s_en[t].x + rng_range(-20, 20), s_en[t].y - 300, 0.2f, d->color);
            if (f) { f->x2 = s_en[t].x; f->y2 = s_en[t].y - 10; }
            int ch[4] = { t }, nc = 1; float lx = s_en[t].x, ly = s_en[t].y - 14;
            for (int j = 0; j < P.chain_bonus && j < 3; j++) {   // Shock Frame / Electro Frame: the strike jumps on
                int u = nearest_enemy(lx, ly + 14, 120, ch, nc);
                if (u < 0) break;
                ch[nc++] = u;
                Fx *g = fx_add(FX_LINE, lx, ly, 0.2f, d->color); if (g) { g->x2 = s_en[u].x; g->y2 = s_en[u].y - 14; }
                lx = s_en[u].x; ly = s_en[u].y - 14;
                damage_enemy(u, dmg * 0.6f, 0, 0, 0, 0, I_ZONDE);
            }
        }
        break; }
    case I_GIZONDE: {
        int n = d->count + lv + (evo ? 4 : 0) + P.chain_bonus, chain[24], nc = 0;   // crowd tune 2026-12-12: +1 jump per level (was per 2), evo +4
        float lx = P.x, ly = P.y - 14;
        int t = nearest_enemy(P.x, P.y, 280, NULL, 0);
        while (t >= 0 && nc < n && nc < 24) {
            {   Shot *sp = shot_add(SK_BLAST, I_GIZONDE, s_en[t].x, s_en[t].y, dmg * 0.5f);   // each hop crackles around the foe it hits
                if (sp) { sp->r = 32; sp->delay = 0.03f * nc; sp->life = sp->maxlife = 0.15f; } }
            chain[nc++] = t;
            Fx *f = fx_add(FX_LINE, lx, ly, 0.25f, d->color);
            if (f) { f->x2 = s_en[t].x; f->y2 = s_en[t].y - 14; }
            lx = s_en[t].x; ly = s_en[t].y - 14;
            damage_enemy(t, dmg, 0, 0, 0, 0, I_GIZONDE);
            t = nearest_enemy(lx, ly + 14, area, chain, nc);
        }
        break; }
    case I_GRANTS: {
        int n = 1, used[4], nu = 0;   // 0.9.32 (user): always one pillar (was +1 at Lv4 / Lv8 / evolved)
        for (int k = 0; k < n && k < 4; k++) {
            int best = -1; float bh = -1;
            for (int j = 0; j < s_nvis; j++) {
                Enemy *e = &s_en[s_vis[j]]; int skip = 0;
                for (int q = 0; q < nu; q++) if (used[q] == s_vis[j]) skip = 1;
                if (!skip && e->alive && e->hp > bh) { bh = e->hp; best = s_vis[j]; }
            }
            if (best < 0) break;
            used[nu++] = best;
            Shot *s = shot_add(SK_BLAST, sl->id, s_en[best].x, s_en[best].y, dmg);
            if (!s) break;
            s->r = area * (evo ? 1.3f : 1); s->delay = 0.4f;   // Grants Lv.30: +30% area instead of the 2nd pillar (0.9.32)
            s->life = s->maxlife = 0.35f;
            if (evo > 1) {   // Mercurius Rod: the pillar leaves holy ground that hurts what stands in it twice a second
                Shot *q = shot_add(SK_PATCH, I_GRANTS, s->x, s->y, dmg * 0.12f);
                if (q) { q->r = area * 0.9f; q->delay = 0.4f; q->life = q->maxlife = 3.0f; q->rehit = 0.5f; q->pierce = 999; }
            }
        }
        break; }
    case I_MEGID: {
        int n = d->count + lv / 4 + (evo ? 1 : 0), used[6], nu = 0;
        for (int k = 0; k < n && k < 6; k++) {
            int t = nearest_enemy(P.x, P.y, 400, used, nu); if (t >= 0) used[nu++] = t;
            aim_at(t, &ax, &ay);
            fire_bullet(sl->id, ax, ay, d->speed, dmg, d->duration, d->pierce + (evo ? 2 : 0), SF_MEGID, 0.08f + 0.01f * lv + (evo ? 0.07f : 0), 8);
        }
        break; }
    case I_RESTA: {
        resta_heal((d->dmg + 3 * lv) * (evo ? 1.6f : 1), SHIELD_STR(lv, evo));   // 0.9.32: no Mind bonus (tech damage boosts never heal)
        Fx *f = fx_add(FX_RING, P.x, P.y - 10, 0.5f, d->color); if (f) f->r = area * 0.5f;
        for (int k = 0; k < 16; k++) {   // green motes rising around you
            float a = rng_range(0, 2 * PI_F), rr = rng_range(4, area * 0.45f);
            Part *q = part_add(PT_GLOW, P.x + cosf(a) * rr, P.y + sinf(a) * rr * 0.6f, rng_range(0, 20), RGB(90, 255, 140), rng_range(0.5f, 0.9f), rng_range(5, 9));
            if (q) { q->vz = rng_range(40, 110); q->drag = 1; }
        }
        break; }
    case I_DTRAP: case I_FTRAP: case I_CTRAP: {
        // PSO-style trap: set where you stand (a little behind), floats at head height, goes off when an
        // enemy comes close. Extra mines fan out sideways so a throw covers a wider strip.
        int n = 1 + lv / 4 + (evo ? 1 : 0);   // +1 mine at Lv4 and Lv8 (was Lv3/6: androids cleared ~95%)
        for (int k = 0; k < n; k++) {
            float side = (k - (n - 1) * 0.5f) * 34;
            Shot *s = shot_add(SK_TRAP, sl->id, P.x - P.fx * 18 - P.fy * side, P.y - P.fy * 18 + P.fx * side, dmg);
            if (!s) break;
            s->life = s->maxlife = d->duration; s->delay = 0.4f; s->blast_r = area;
            s->flags = sl->id == I_FTRAP ? SF_FREEZE : sl->id == I_CTRAP ? SF_CONFUSE : SF_KNOCK;
            s->chance = 1.0f; s->r = 30; s->ang = rng_range(0, 2 * PI_F);   // ang: spin phase
        }
        break; }

    // ---- combo rares (g_combos): their shots borrow the parts' looks (s_owner credits the combo)
    case I_LAVIS:   // DB's Saber's all-round slash + a photon cannon both ways
        fire_arc(I_SABER, fang, PI_F, area, dmg, SF_KNOCK, d->duration);
        aim_at(nearest_enemy(P.x, P.y, d->speed, NULL, 0), &ax, &ay);
        fire_line(I_RIFLE, ax, ay, d->speed, 14, dmg * 1.3f, SF_KNOCK | SF_FREEZE, 0.15f);   // Frozen Shooter: can freeze (15%, it has 35%)
        fire_line(I_RIFLE, -ax, -ay, d->speed * 0.7f, 14, dmg, SF_KNOCK, 0);
        if (++sl->aux_n >= 3) { sl->aux_n = 0; fire_wave(I_SABER, fang, PI_F, area * 2.0f, dmg * 0.4f, 0.45f); }   // Excalibur: the ring of light every 3rd cast (half damage, shorter reach)
        audio_sfx_ex(SFX_SLASH, 140, 0.8f, 0); audio_sfx_ex(SFX_SHOT, 120, 0.6f, 0);
        break;
    case I_BLADEDANCE: {
        int n = d->count + 1, used[8], nu = 0;   // Ripper: +1 stab (it has +2)
        for (int k = 0; k < n && k < 8; k++) {
            int t = nearest_enemy(P.x, P.y, area * 3, used, nu);
            if (t >= 0) used[nu++] = t;
            aim_at(t, &ax, &ay);
            fire_arc(I_DAGGER, atan2f(ay, ax), 0.5f, area, dmg, SF_ALWAYS_CRIT * (rng_f() < 0.35f), 0.12f);
        }
        if ((sl->aux_n++ & 1) == 0) for (int k = 0; k < 3; k++) {   // every other dance: 2 discs + 1 (Slicer of Assassin: +1 disc, it has +2)
            int t = random_visible(); aim_at(t, &ax, &ay);
            float a = atan2f(ay, ax) + rng_range(-0.3f, 0.3f);
            Shot *s = shot_add(SK_BOOMERANG, I_SLICER, P.x, P.y - 14, dmg * 0.8f);
            if (!s) break;
            s->vx = cosf(a) * d->speed; s->vy = sinf(a) * d->speed; s->life = s->maxlife = d->duration; s->pierce = 999; s->r = 14;
            s->rehit = 0.5f; if (rng_f() < 0.4f) s->flags |= SF_ALWAYS_CRIT;
        }
        audio_sfx_ex(SFX_SLASH, 120, 1.4f, 0);
        break; }
    case I_VJAYA:   // Sword cleave + a fan of five Partisan thrusts
        fire_arc(I_SWORD, fang, 1.65f, area * 0.75f, dmg, SF_KNOCK, d->duration);
        for (int k = -2; k <= 2; k++) fire_line(I_PARTISAN, cosf(fang + k * 0.3f), sinf(fang + k * 0.3f), area, 22, dmg * 0.8f, SF_KNOCK, 0);
        fire_bullet(I_SWORD, cosf(fang), sinf(fang), 340, dmg * 0.5f, 0.7f, 99, 0, 0, 14);   // Flowen's Sword: 1 crescent (it fires 3)
        audio_sfx_ex(SFX_SLASH, 150, 0.7f, 0);
        break;
    case I_JUSTICE:   // the rounds go out in update_weapons, each at a different target
        burst_start(sl);
        break;
    case I_BARANZ: {
        int n = d->count + P.gun_count;
        aim_at(nearest_enemy(P.x, P.y, 420,   /* shells fly ~420 px (0.95 s at 440) */ NULL, 0), &ax, &ay);
        float a0 = atan2f(ay, ax);
        for (int k = 0; k < n; k++) {
            float a = a0 + 1.1f * ((float)k / (n - 1) - 0.5f);   // Spread Needle: wider spread (0.9 -> 1.1)
            Shot *s = shot_add(SK_BULLET, I_SHOT, P.x, P.y - 14, dmg);
            if (!s) break;
            float v = d->speed * rng_range(0.9f, 1.1f);
            s->vx = cosf(a) * v; s->vy = sinf(a) * v; s->life = s->maxlife = d->duration; s->r = 5;
            s->pierce = d->pierce + 1 + P.gun_pierce; s->flags = SF_EXPLODE | SF_KNOCK; s->blast_r = area;   // Spread Needle: +1 pierce (it has +2)
            if (k % 3 == 1) s->flags |= SF_SPLIT;   // Cannon Rouge: every 3rd shell splits into 3
        }
        audio_sfx_ex(SFX_SHOT, 150, 0.6f, 0);
        break; }
    case I_AGNI: {
        burst_start(sl);   // two volleys of big fireballs, the second at 60% (fire_volley)
        for (int k = 0; k < 3; k++) {   // and Rafoie bursts on random foes (Rafoie Lv.30: a 3rd one at 60%)
            int t = random_visible(); if (t < 0) break;
            Shot *s = shot_add(SK_BLAST, I_RAFOIE, s_en[t].x, s_en[t].y, k < 2 ? dmg : dmg * 0.6f);
            if (!s) break;
            s->r = area; s->delay = 0.35f + 0.12f * k; s->life = s->maxlife = 0.3f; s->flags = SF_KNOCK;
        }
        audio_sfx_ex(SFX_FIRE, 150, 0.8f, 0);
        break; }
    case I_DAGON: {   // four ice lines, turning 45 degrees each cast, + a frost nova
        float a0 = sl->aux_t; sl->aux_t += PI_F / 4;
        for (int k = 0; k < d->count; k++) fire_line(I_BARTA, cosf(a0 + k * PI_F / 2), sinf(a0 + k * PI_F / 2), area, 28, dmg, SF_FREEZE, 0.5f);
        aim_at(nearest_enemy(P.x, P.y, area, NULL, 0), &ax, &ay);
        Shot *s = shot_add(SK_ARC, I_GIBARTA, P.x, P.y, dmg * 0.9f);
        if (s) { s->ang = atan2f(ay, ax); s->angw = 0.7f; s->r = area * 0.7f; s->flags = SF_FREEZE; s->chance = 0.7f; s->life = s->maxlife = 0.3f; s->pierce = 999; }
        audio_sfx_ex(SFX_ICE, 150, 0.8f, 0);
        break; }
    case I_INDRA: {   // Zonde strikes, each jumping on to 4 more foes like Gizonde
        int n = d->count + 1, used[16], nu = 0;   // Zonde Lv.30: +1 strike (it has +2)
        for (int k = 0; k < n && k < 16; k++) {
            int t = zonde_target(used, &nu, 40);
            if (t < 0) break;
            Shot *s = shot_add(SK_BLAST, I_ZONDE, s_en[t].x, s_en[t].y, dmg);
            if (s) { s->r = 40; s->delay = 0.06f * k; s->life = s->maxlife = 0.2f; }
            Fx *f = fx_add(FX_LINE, s_en[t].x + rng_range(-20, 20), s_en[t].y - 300, 0.2f, d->color);
            if (f) { f->x2 = s_en[t].x; f->y2 = s_en[t].y - 10; }
            int chain[6] = { t }, nc = 1;
            float lx = s_en[t].x, ly = s_en[t].y - 14;
            for (int j = 0; j < 4 + P.chain_bonus && nc < 6; j++) {   // Gizonde Lv.30: +1 jump (3 -> 4)
                int u = nearest_enemy(lx, ly + 14, area, chain, nc);
                if (u < 0) break;
                chain[nc++] = u;
                Fx *g = fx_add(FX_LINE, lx, ly, 0.25f, g_items[I_GIZONDE].color);
                if (g) { g->x2 = s_en[u].x; g->y2 = s_en[u].y - 14; }
                lx = s_en[u].x; ly = s_en[u].y - 14;
                damage_enemy(u, dmg * 0.7f, 0, 0, 0, 0, I_INDRA);
            }
        }
        audio_sfx_ex(SFX_ZAP, 150, 0.8f, 0);
        break; }
    case I_SOULBANISH: {   // Grants pillars on the toughest foes + Megid bolts; both may kill outright
        int used[6], nu = 0;
        for (int k = 0; k < d->count; k++) {
            int best = -1; float bh = -1;
            for (int j = 0; j < s_nvis; j++) {
                Enemy *e = &s_en[s_vis[j]]; int skip = 0;
                for (int q = 0; q < nu; q++) if (used[q] == s_vis[j]) skip = 1;
                if (!skip && e->alive && e->hp > bh) { bh = e->hp; best = s_vis[j]; }
            }
            if (best < 0) break;
            used[nu++] = best;
            Shot *s = shot_add(SK_BLAST, I_GRANTS, s_en[best].x, s_en[best].y, dmg);
            if (!s) break;
            s->r = area; s->delay = 0.4f; s->life = s->maxlife = 0.35f; s->flags = SF_MEGID; s->chance = 0.03f;   // was 10% (combo pass 2026-12-12b)
            Shot *q = shot_add(SK_PATCH, I_GRANTS, s->x, s->y, dmg * 0.06f);   // Mercurius Rod: holy ground at 50%
            if (q) { q->r = area * 0.9f; q->delay = 0.4f; q->life = q->maxlife = 3.0f; q->rehit = 0.5f; q->pierce = 999; }
        }
        nu = 0;
        for (int k = 0; k < 3; k++) {
            int t = nearest_enemy(P.x, P.y, 420, used, nu); if (t >= 0 && nu < 6) used[nu++] = t;
            aim_at(t, &ax, &ay);
            fire_bullet(I_MEGID, ax, ay, d->speed, dmg * 0.5f, d->duration, d->pierce + 1, SF_MEGID, 0.18f, 8);   // Megid Lv.30: +1 pierce, +3% kill (it has +2, +7%)
        }
        audio_sfx_ex(SFX_FIRE, 150, 0.5f, 0);
        break; }
    case I_KATANA: {   // a crescent wave rolling out toward the nearest foe (Agito wider and longer, Orotiagito: lightning trail)
        int t = nearest_enemy(P.x, P.y, area + 120, NULL, 0);
        if (t >= 0) { aim_at(t, &ax, &ay); fang = atan2f(ay, ax); }
        fire_wave(sl->id, fang, evo > 1 ? 1.40f : evo ? 1.25f : 1.00f, area, dmg, d->duration);   // crowd tune 2026-12-12: 0.36/0.50 -> 1.00/1.25, Orotiagito 1.40   // user 2026-12-11: faster (0.35 -> 0.20 s), +40% reach (190 -> 266), narrower (0.55/0.75 -> 0.36/0.50)
        if (evo > 1) for (int k = 1; k <= 3; k++) {
            Shot *s = shot_add(SK_BLAST, I_ZONDE, P.x + cosf(fang) * area * k / 3.2f, P.y + sinf(fang) * area * k / 3.2f, dmg * 0.5f);   // Orotiagito trail r 34 -> 44 (crowd tune 2026-12-12)
            if (s) { s->r = 44; s->delay = 0.1f * k; s->life = s->maxlife = 0.2f; }
        }
        audio_sfx_ex(SFX_SLASH, 140, 0.9f, 0);
        break; }
    case I_TWINSWORD: {   // short diagonal slashes, one at each of the nearest foes (Asuka: 4)
        int n = d->count + (evo ? 2 : 0), used[4], nu = 0;
        for (int k = 0; k < n && k < 4; k++) {
            int t = nearest_enemy(P.x, P.y, area * 3, used, nu);
            if (t >= 0) used[nu++] = t;
            aim_at(t, &ax, &ay);
            fire_arc(sl->id, atan2f(ay, ax) + (k & 1 ? 0.25f : -0.25f), 0.4f, area, dmg, 0, d->duration);
        }
        audio_sfx_ex(SFX_SLASH, 120, 1.25f, 0);
        break; }
    case I_BAZOOKA: {   // one big shell at the densest crowd on screen
        float tx, ty, br = area * (evo ? 1.25f : 1);
        if (!densest_point(460, br, &tx, &ty)) break;
        fire_shell(sl->id, tx, ty, d->speed, dmg, br);
        audio_sfx_ex(SFX_SHOT, 160, 0.5f, 0);
        break; }
    case I_LAUNCHER: {   // a wide piercing beam down the line with the most foes (Phonon Maser: wider + longer,
        // Guilty Light: it lingers 0.5 s and burns foes that walk in for 60%)
        float len;
        if (!best_line(evo ? 1.0f : 0.8f, area, &ax, &ay, &len)) break;
        fire_beam(sl->id, ax, ay, len, area, dmg, evo > 1 ? 0.5f : 0, dmg * 0.6f);
        audio_sfx_ex(SFX_SHOT, 170, 0.45f, 0); audio_sfx_ex(SFX_ZAP, 90, 0.6f, 0);
        break; }
    case I_GIBARTA: {   // a cone of cold toward the nearest foe, high freeze chance
        int t = nearest_enemy(P.x, P.y, area + 30, NULL, 0);
        if (t >= 0) { aim_at(t, &ax, &ay); fang = atan2f(ay, ax); }
        Shot *s = shot_add(SK_ARC, sl->id, P.x, P.y, dmg);
        if (s) { s->ang = fang; s->angw = evo ? 0.75f : 0.5f; s->r = area; s->flags = SF_FREEZE; s->chance = evo ? 0.75f : 0.6f; s->life = s->maxlife = d->duration; s->pierce = 999; }
        audio_sfx_ex(SFX_ICE, 140, 0.9f, 0);
        break; }
    case I_SANGE: {   // a Katana wave flanked by Twin Swords slashes at the 2 nearest
        int t = nearest_enemy(P.x, P.y, area + 120, NULL, 0), used[3], nu = 0;
        if (t >= 0) { aim_at(t, &ax, &ay); fang = atan2f(ay, ax); }
        fire_wave(I_KATANA, fang, 1.25f, area, dmg, d->duration);   // 0.75 -> 1.25 like Agito (crowd tune 2026-12-12)
        for (int k = 1; k <= 3; k++) {   // Orotiagito: the lightning trail, at half its damage
            Shot *s = shot_add(SK_BLAST, I_ZONDE, P.x + cosf(fang) * area * k / 3.2f, P.y + sinf(fang) * area * k / 3.2f, dmg * 0.25f);
            if (s) { s->r = 34; s->delay = 0.1f * k; s->life = s->maxlife = 0.2f; }
        }
        for (int k = 0; k < d->count + 1; k++) {   // Asuka: +1 slash target (it has +2)
            int u = nearest_enemy(P.x, P.y, 260, used, nu); if (u >= 0) used[nu++] = u;
            aim_at(u, &ax, &ay);
            fire_arc(I_TWINSWORD, atan2f(ay, ax) + (k & 1 ? 0.25f : -0.25f), 0.45f, 95, dmg * 0.7f, 0, 0.14f);
        }
        audio_sfx_ex(SFX_SLASH, 150, 0.8f, 0);
        break; }
    case I_FIMPACT: {   // Final Impact: a Rifle line at the nearest + the Launcher beam down the best line, both ways

        aim_at(nearest_enemy(P.x, P.y, d->speed, NULL, 0), &ax, &ay);
        fire_line(I_RIFLE, ax, ay, d->speed, 40, dmg, SF_KNOCK | SF_FREEZE, 0.15f);   // Frozen Shooter: can freeze (15%, it has 35%)
        float bx = ax, by = ay;
        best_line(1.0f, area, &bx, &by, NULL);   // nobody in a line: the beam follows the rifle line
        fire_beam(I_LAUNCHER, bx, by, beam_len(bx, by, 1.0f), area, dmg * 0.8f, 0.5f, dmg * 0.48f);   // Guilty Light: forward beam lingers + burns
        fire_beam(I_LAUNCHER, -bx, -by, beam_len(-bx, -by, 0.7f), area, dmg * 0.6f, 0, 0);
        audio_sfx_ex(SFX_SHOT, 150, 0.55f, 0); audio_sfx_ex(SFX_ZAP, 90, 0.6f, 0);
        break; }
    case I_MOTAV: {    // Gifoie spirals that throw lightning at foes close to them
        int n = d->count + 1;   // Fire Scepter: Agni: +1 spiral arm (not its +20% duration)
        area = spiral_reach(area);
        float dur = d->duration * (area / d->area), a0 = rng_range(0, 2 * PI_F);
        for (int k = 0; k < n; k++) {
            Shot *s = shot_add(SK_ORBIT, I_GIFOIE, P.x, P.y, dmg);
            if (!s) break;
            s->ang = a0 + 2 * PI_F * k / n; s->len = area; s->r = 13; s->life = s->maxlife = dur;
            s->pierce = 999; s->rehit = 0.5f; s->vx = d->speed; s->blast_r = 1; s->chance = 0.4f + 0.2f * k;   // chance = zap timer
        }
        audio_sfx_ex(SFX_FIRE, 140, 0.8f, 0);
        break; }
    case I_SNOWQUEEN: {   // a frost nova + a Resta heal / shield
        Shot *s = shot_add(SK_NOVA, I_RABARTA, P.x, P.y, dmg);
        if (s) { s->len = area; s->life = s->maxlife = d->duration; s->flags = SF_FREEZE; s->chance = 0.60f; s->pierce = 999; }   // Rabarta Lv.30: 60%
        resta_heal(36, 1.0f);   // Resta Lv.30: heal +20% (30 -> 36), full-strength shield
        Fx *f = fx_add(FX_RING, P.x, P.y - 10, 0.5f, g_items[I_RESTA].color); if (f) f->r = area * 0.4f;
        audio_sfx_ex(SFX_ICE, 150, 0.7f, 0); audio_sfx_ex(SFX_HEAL, 120, 1.1f, 0);
        break; }
    case I_METEORMINE: {   // Damage Trap mines + a shell at the densest crowd
        int n = d->count;
        for (int k = 0; k < n; k++) {
            float side = (k - (n - 1) * 0.5f) * 34;
            Shot *s = shot_add(SK_TRAP, I_DTRAP, P.x - P.fx * 18 - P.fy * side, P.y - P.fy * 18 + P.fx * side, dmg);
            if (!s) break;
            s->life = s->maxlife = d->duration; s->delay = 0.4f; s->blast_r = area * 1.15f;   // Damage Trap+: bigger blast (+15%)
            s->flags = SF_KNOCK; s->chance = 1.0f; s->r = 30; s->ang = rng_range(0, 2 * PI_F);
        }
        float tx, ty;
        if (densest_point(460, area, &tx, &ty)) fire_shell(I_BAZOOKA, tx, ty, d->speed, dmg * 1.2f, area);
        break; }
    case I_FROSTCHAOS: {
        int n = d->count;
        for (int k = 0; k < n; k++) {
            float side = (k - (n - 1) * 0.5f) * 34;
            Shot *s = shot_add(SK_TRAP, k & 1 ? I_CTRAP : I_FTRAP, P.x - P.fx * 18 - P.fy * side, P.y - P.fy * 18 + P.fx * side, dmg);
            if (!s) break;
            s->life = s->maxlife = d->duration; s->delay = 0.4f; s->blast_r = area;
            s->flags = SF_FREEZE | SF_CONFUSE; s->chance = 1.0f; s->r = 30; s->ang = rng_range(0, 2 * PI_F);
        }
        break; }
    }
}

// ------------------------------------------------------------------ armor and barrier effects
static void gear_freeze(const Slot *g, float r)   // Freeze Barrier / Standstill Shield: freezes everything close
{
    s_owner = g->id;
    Shot *s = shot_add(SK_BLAST, I_FTRAP, P.x, P.y, wdmg(g));
    s_owner = -1;
    if (s) { s->r = r; s->life = s->maxlife = 0.3f; s->flags = SF_FREEZE; s->chance = 1; }
    audio_sfx_ex(SFX_ICE, 140, 0.9f, 0);
}
static float barrier_recharge(const Slot *b) { return (g_items[I_BARRIER].cooldown - 0.9f * (b->lv - 1)) * (b->evo ? 0.6f : 1); }
static float flameb_recharge(const Slot *b) { return CFG_FLAMEB_CD - (CFG_FLAMEB_CD - CFG_FLAMEB_CD_MAXLV) * (b->lv - 1) / (MAX_LV - 1.0f); }
static float flameb_radius(const Slot *b) { return warea(b) * (1 + 0.05f * b->lv) * (b->evo ? 1.3f : 1); }
static float plasma_recharge(const Slot *b) { return (g_items[I_PLASMAB].cooldown - 0.4f * (b->lv - 1)) * (b->evo ? 0.75f : 1); }
static void gear_on_dodge(void)
{
    Slot *a = gear_eff(I_CROSSARM);
    if (a) P.haste_t = a->evo ? 1.4f : 0.8f;   // speed burst (Sense Plate: longer; its counter slash is gone, draft 2)
}
// armor / barrier effects that run on their own (draft 2: nothing triggers on being hit)
static void update_gear(float dt)
{
    if (P.haste_t > 0) P.haste_t -= dt;
    if (P.chill_t > 0) {
        P.chill_t -= dt;
        if (rng_f() < 24 * dt) { Part *q = part_add(PT_SPARK, P.x + rng_range(-12, 12), P.y, rng_range(4, 40), RGB(200, 240, 255), 0.5f, 1); if (q) { q->vz = 40; q->foe = 1; } }   // flakes rising
    }
    if (P.plasma_t > 0) P.plasma_t -= dt;
    if (P.shield_cd > 0) P.shield_cd -= dt;
    if (P.sacred_t > 0) P.sacred_t -= dt;
    if (P.regen > 0 && P.hp > 0 && P.hp < P.maxhp && s_state == ST_RUN) {   // Regenerate Gear, Heavenly/HP
        Slot *rg = gear_eff(I_REGENE);
        float r = P.regen * (rg && rg->evo && P.hp < P.maxhp * 0.3f ? 1.5f : 1);   // Safety Heart: x3 below 30% HP
        { float h0 = P.hp; P.hp = MINF(P.maxhp, P.hp + r * dt); heal_note(h0); }
    }
    Slot *gl[3]; int ng = gear_active(gl);
    for (int g = 0; g < ng; g++) {
        Slot *b = gl[g];
        switch (b->id) {
        case I_BARRIER:     // bubbles come back one at a time (Kasami Bracer holds 2)
            if (P.bubbles < P.bubble_max && (P.bubble_t -= dt) <= 0) {
                P.bubbles++; P.bubble_t = barrier_recharge(b);
                audio_sfx_ex(SFX_HEAL, 90, 1.5f, 0);
            }
            break;
        case I_FLAMEB: {    // once recharged it waits for a foe that can hurt you to come close, then bursts: singes and pushes all in the ring
            if (b->timer > 0) b->timer -= dt;
            if (b->timer > 0) break;
            int near[MAX_ENEMIES], n = gather(P.x, P.y, CFG_FLAMEB_TRIGGER, near, MAX_ENEMIES), hit = 0;
            for (int k = 0; k < n && !hit; k++) hit = s_en[near[k]].frozen <= 0 && g_enemies[s_en[near[k]].type].dmg > 0;
            if (!hit) break;
            b->timer = flameb_recharge(b);
            float r = flameb_radius(b), push = CFG_KNOCK_FLAMEB * (b->evo ? CFG_KNOCK_FLAMEB_EVO : 1) * item_knock(I_FLAMEB) * P.knock_k;   // Psy Armor too (user 2026-12-15)
            n = gather(P.x, P.y, r, near, MAX_ENEMIES);
            for (int k = 0; k < n; k++) {
                Enemy *e = &s_en[near[k]];
                float dx = e->x - P.x, dy = e->y - P.y, l = sqrtf(dx * dx + dy * dy) + 0.1f;
                damage_enemy(near[k], wdmg(b), 0, 0, 0, 0, I_FLAMEB);
                if (e->alive && g_enemies[e->type].behavior != B_RAPPY_RARE) enemy_push(e, dx / l * push, dy / l * push);   // (not a red box runner you are catching)
            }
            Fx *f = fx_add(FX_RING, P.x, P.y - 4, 0.35f, b->evo ? RGB(255, 70, 45) : RGB(255, 130, 50)); if (f) f->r = r;
            for (int k = 0; k < 12; k++) {
                float ang = rng_range(0, 2 * PI_F), rr = rng_range(r * 0.5f, r);
                Part *q = part_add(PT_EMBER, P.x + cosf(ang) * rr, P.y + sinf(ang) * rr * 0.6f, 4, RGB(255, 120, 40), 0.5f, 5);
                if (q) q->vz = rng_range(30, 90);
            }
            audio_sfx_ex(SFX_FIRE, 80, 1.3f, 0);
#ifndef NXDK
            if (getenv_test("RS_GEARLOG")) { printf("FLAMEB %.2f lv %d r %.0f hit %d push %.0f\n", s_time, b->lv, r, n, push); fflush(stdout); }
#endif
            break; }
        case I_FREEZEB: {   // a freezing pulse every 7 s (Standstill Shield: 5 s, 25% bigger), held until foes are close
            float r = warea(b) * (b->evo ? 1.25f : 1);
            if (b->timer > 0) b->timer -= dt;
            if (b->timer <= 0 && nearest_enemy(P.x, P.y, r, NULL, 0) >= 0) {
                b->timer = (g_items[I_FREEZEB].cooldown - 0.2f * (b->lv - 1)) * (b->evo ? 5.0f / 7 : 1);
                gear_freeze(b, r);
            }
            break; }
        }
    }
}

// technique elements (FOnewm's Elemental Flow): 0 = none (Resta), 1 fire, 2 ice, 3 lightning, 4 light, 5 dark
static int tech_elem(int it)
{
    switch (it) {
    case I_FOIE: case I_GIFOIE: case I_RAFOIE: case I_AGNI: case I_MOTAV: return 1;
    case I_BARTA: case I_GIBARTA: case I_RABARTA: case I_DAGON: case I_SNOWQUEEN: return 2;
    case I_ZONDE: case I_GIZONDE: case I_INDRA: return 3;
    case I_GRANTS: case I_SOULBANISH: return 4;
    case I_MEGID: return 5;
    default: return 0;
    }
}
// FOnewm (0.9.32): each technique element that deals damage gives / refreshes its stack: +2% technique area, own 3 s
// timer, max 5. Soul Banish = light + dark, Magical Piece = fire + lightning (both per hit); Heavenly/Technique shards = ice.
static void flow_mark(int item, int flags)
{
    (void)flags;
    if (item < 0 || item >= NUM_ITEMS || g_items[item].kind != K_TECH) return;
    int e1 = tech_elem(item), e2 = item == I_SOULBANISH ? 5 : item == I_MOTAV ? 3 : 0;
    if (e1) { if (P.flow_t[e1] <= 0) { s_sig_n++; PERK(12); } P.flow_t[e1] = CFG_FLOW_T; }
    if (e2) P.flow_t[e2] = CFG_FLOW_T;
}
static int flow_stacks(void) { int n = 0; for (int k = 1; k <= 5; k++) if (P.flow_t[k] > 0) n++; return n; }
// Heavenly/Technique (0.9.32): a frozen foe that dies sends 8 weak ice shards out, one per direction; technique damage
// (androids: trap damage), pierce 1, count as ice, never freeze
static void tech_shards(float x, float y)
{
    int k = g_classes[s_cfg.cls].android ? K_TRAP : K_TECH;
    float dm = CFG_TECH_SHARD_DMG * CFG_ITEM_DMG * P.dmg_k[k] * (s_neutral ? 1 : role_bonus(s_cfg.cls, k));
    if (k == K_TECH) dm *= CFG_TECH_DMG;
    for (int q = 0; q < 8; q++) {
        float a = q * (PI_F / 4);
        Shot *s = shot_add(SK_BULLET, I_RABARTA, x, y - 14, dm);
        if (!s) break;
        s->vx = cosf(a) * CFG_TECH_SHARD_SPEED; s->vy = sinf(a) * CFG_TECH_SHARD_SPEED;
        s->life = s->maxlife = 0.45f; s->pierce = 1; s->flags = SF_PROC; s->r = 9;
        s->owner = -3;   // a unit's, not Rabarta's (the look only)
    }
}
// class signatures that work per cast: HUmar's 3rd swing x1.8, FOmar's 10th technique twice (FOnewm: flow_mark, per hit)
static float cast_bonus(Slot *sl, int *twice)
{
    int k = g_items[sl->id].kind; float m = 1;
    *twice = 0;
    if (passive() == PASS_COMBO && k == K_WEAPON && ++sl->combo >= 3) { sl->combo = 0; m *= 1.8f; s_sig_n++; }
    if (k == K_TECH && sl->id != I_RESTA && sl->id != I_GRANTS) {   // 0.9.32: Grants only ever casts once
        if (passive() == PASS_OVERLOAD && ++P.tech_casts >= 10) {
            P.tech_casts = 0; *twice = 1; s_sig_n++;
            fx_text(P.x, P.y - 70, "Overload!", RGB(200, 140, 255));
        }
    }
    return m;
}

// Foie / Psycho Wand: the fireballs of a volley leave one by one at the same foe, the closest; when it dies (or gets out
// of reach) the rest go for the next closest. A short pause splits two volleys; each volley picks its target anew.
static void fire_volley(Slot *sl, float dt)
{
    const ItemDef *d = &g_items[sl->id];
    int len = volley_len(sl), rounds = burst_rounds(sl), wand = sl->id == I_AGNI;
    float gap = MINF(CFG_FOIE_GAP, wcd(sl) * 0.9f / (MAXF(rounds, sl->aux_n) + CFG_FOIE_PAUSE * (rounds > len)));
    for (int k = 0; k < 8 && sl->aux_n > 0 && sl->aux_t <= 0; k++) {
        int left = (sl->aux_n - 1) % rounds, nth = rounds - 1 - left, second = nth >= len;   // this fireball's place in the cast
        if (nth % len == 0) sl->tgt = -1;
        if (sl->tgt < 0 || !s_en[sl->tgt].alive || s_en_gen[sl->tgt] != sl->tgt_gen || dist2(s_en[sl->tgt].x, s_en[sl->tgt].y, P.x, P.y) > 440 * 440) {
            sl->tgt = nearest_enemy(P.x, P.y, 420, NULL, 0);
            if (sl->tgt >= 0) sl->tgt_gen = s_en_gen[sl->tgt];
        }
        float ax, ay; aim_at(sl->tgt, &ax, &ay);
        float a = atan2f(ay, ax) + rng_range(-0.05f, 0.05f);
        s_owner = sl->id;
        Shot *s = shot_add(SK_BULLET, I_FOIE, P.x, P.y - 14, wdmg(sl) * (wand && second ? 0.6f : 1));
        s_owner = -1;
        if (s) {
            s->vx = cosf(a) * d->speed; s->vy = sinf(a) * d->speed; s->life = s->maxlife = d->duration; s->r = wand ? 9 : 7;
            s->flags = SF_EXPLODE | (wand ? SF_KNOCK : 0); s->blast_r = warea(sl);
        }
        audio_sfx_ex(SFX_FIRE, 90, wand ? 0.9f : 1.0f + 0.03f * (nth % len), 0);
        sl->aux_n--; sl->aux_t += gap * (rounds > len && nth == len - 1 ? 1 + CFG_FOIE_PAUSE : 1);
#ifndef NXDK
        s_burst_fired++;
#endif
    }
    sl->aux_t -= dt;
}
static void update_weapons(float dt)
{
    s_ftrap_evo = s_ctrap_evo = 0; s_freeze_pass = 0;
    for (int i = 0; i < P.nslots; i++) {
        if (P.slots[i].id == I_FROSTCHAOS) s_ftrap_evo = s_ctrap_evo = 2;   // 2 = the combo's half-strength Trap+ perks
        if ((P.slots[i].id == I_GIBARTA && P.slots[i].evo) || P.slots[i].id == I_DAGON) s_freeze_pass = 1;
        if (!P.slots[i].evo) continue;
        if (P.slots[i].id == I_FTRAP) s_ftrap_evo = 1;
        if (P.slots[i].id == I_CTRAP) s_ctrap_evo = 1;
    }
    for (int i = 0; i < P.nslots; i++) {
        Slot *sl = &P.slots[i];
        if ((sl->id == I_MECHGUN || sl->id == I_JUSTICE) && sl->aux_n > 0) {
            // the whole burst fits inside the cooldown; the time carries over, so several rounds
            // can leave in one frame and the frame rate doesn't matter (their shot sounds merge: audio_sfx_ex, 35 ms)
            float gap = MINF(sl->id == I_JUSTICE ? 0.05f : 0.07f, wcd(sl) * 0.9f / burst_rounds(sl));
            for (int k = 0; k < 8 && sl->aux_n > 0 && sl->aux_t <= 0; k++) {
                float ax, ay;
                // Mechgun: all rounds at the nearest; H&S25 Justice: each round at a random foe in range
                int t = sl->id == I_JUSTICE && s_nvis ? random_visible() : nearest_enemy(P.x, P.y, 500, NULL, 0);
                if (t >= 0 && dist2(s_en[t].x, s_en[t].y, P.x, P.y) > 520 * 520) t = nearest_enemy(P.x, P.y, 500, NULL, 0);
                aim_at(t, &ax, &ay);
                float a = atan2f(ay, ax) + rng_range(-0.08f, 0.08f);
                s_owner = sl->id;
                if (sl->id == I_JUSTICE) fire_bullet(I_HANDGUN, cosf(a), sinf(a), g_items[I_JUSTICE].speed, wdmg(sl), 1.0f, g_items[I_JUSTICE].pierce + 1 + P.gun_pierce, 0, 0, 5);   // Varista: +1 pierce
                else fire_bullet(I_MECHGUN, cosf(a), sinf(a), g_items[I_MECHGUN].speed, wdmg(sl), 1.0f, 9 + P.gun_pierce, 0, 0, 4);   // pierce 1 -> 9 (crowd tune 2026-12-12)
                s_owner = -1;
                audio_sfx_ex(SFX_SHOT, 90, sl->id == I_JUSTICE ? 1.0f : 1.25f, 0);
                sl->aux_n--; sl->aux_t += gap;
#ifndef NXDK
                s_burst_fired++;
#endif
            }
            sl->aux_t -= dt;
        }
        if ((sl->id == I_FOIE || sl->id == I_AGNI) && sl->aux_n > 0) fire_volley(sl, dt);
        sl->timer -= dt;
        if (sl->timer <= 0) {
            sl->timer += wcd(sl);
#ifndef NXDK
            s_item_casts[sl->id]++;
#endif
            if (sl->timer < 0) sl->timer = 0;   // (HUnewearl's cut can push it far below 0: one cast per frame at most)
            s_owner = sl->id;
            int twice = 0;
            s_cast_k = cast_bonus(sl, &twice);
            use_weapon(sl);
            if (twice) use_weapon(sl);
            s_cast_k = 1;
            s_owner = -1;
        }
    }
    update_gear(dt);
}

// The damage Photon Blasts (0.9.8.4) play out over 1-2 s like Estlla's missiles: waves that roll outward and hit each foe as
// they reach it (Farlla three, Golla and Pilla one), then Golla's lightning on the toughest foes, Pilla's pillars of light.
#define PBS_WAVES 3
static struct { int pb, step, up; float t, pw, x[PBS_WAVES], y[PBS_WAVES], ang; u8 hit[MAX_ENEMIES], bolt[MAX_ENEMIES]; } s_pbs = { -1 };
static float pbs_wave_r(float r, float p) { float e = 1 - (1 - p) * (1 - p); return r * (0.15f + 0.85f * e); }   // = FX_PBWAVE's ring
static float pbs_boss(int i) { const EnemyDef *d = &g_enemies[s_en[i].type]; return d->boss || d->behavior == B_VOPART ? CFG_PB_BOSS : 1; }
// one wave: launched at t0, reaches r after secs; hits what its front passed
static void pbs_wave(int w, float t0, float r, float secs, float dmg, float knock, u32 col, float dt)
{
    if (s_pbs.t < t0 || s_pbs.t - dt > t0 + secs) return;
    if (!(s_pbs.up & (1 << w))) {   // it starts
        s_pbs.up |= 1 << w;
        s_pbs.x[w] = P.x; s_pbs.y[w] = P.y;
        Fx *f = fx_add(FX_PBWAVE, P.x, P.y, secs, col); if (f) f->r = r;
        audio_sfx_ex(SFX_BLAST, 150, 0.7f + 0.12f * w, 0);
    }
    float p = MINF(1, (s_pbs.t - t0) / secs), rr = pbs_wave_r(r, p);
    for (int k = 0; k < s_nvis; k++) {
        int i = s_vis[k]; Enemy *e = &s_en[i];
        if (!e->alive || (s_pbs.hit[i] & (1 << w))) continue;
        float dx = e->x - s_pbs.x[w], dy = e->y - s_pbs.y[w], l = sqrtf(dx * dx + dy * dy) + 0.1f;
        if (l > rr + MAXF(20, g_enemies[e->type].radius)) continue;   // it touches the body (a boss is wide)
        s_pbs.hit[i] |= 1 << w;
        damage_enemy(i, dmg * s_pbs.pw * pbs_boss(i), SF_KNOCK, 0, dx / l * knock, dy / l * knock, -1);
    }
    if (s_pbs.pb == PB_FARLLA) for (int k = 0; k < 5; k++) {   // flames riding the ring
        float a = rng_range(0, 2 * PI_F), q = rr;
        Part *e = part_add(PT_EMBER, s_pbs.x[w] + cosf(a) * q, s_pbs.y[w] + sinf(a) * q * 0.5f, 6, k & 1 ? RGB(255, 190, 80) : RGB(255, 110, 30), rng_range(0.3f, 0.55f), 5);
        if (e) { e->vz = rng_range(60, 170); e->vx = cosf(a) * 90; e->vy = sinf(a) * 45; e->grav = 120; }
    }
}
static void pbs_strike(int item, float x, float y, float r, float dmg, float secs)
{
    Shot *s = shot_add(SK_BLAST, item, x, y, dmg);
    if (!s) return;
    s->owner = -1; s->r = r; s->life = s->maxlife = secs;
}
static void pb_show(float dt)
{
    if (s_pbs.pb < 0) return;
    s_pbs.t += dt;
    switch (s_pbs.pb) {
    case PB_FARLLA:
        for (int w = 0; w < PBS_WAVES; w++) pbs_wave(w, w * CFG_PB_FARLLA_EVERY, CFG_PB_FARLLA_R, 0.55f, CFG_PB_FARLLA_DMG, 300, g_pbs[PB_FARLLA].color, dt);
        if (s_pbs.t > 2 * CFG_PB_FARLLA_EVERY + 0.6f) s_pbs.pb = -1;
        break;
    case PB_GOLLA:
        pbs_wave(0, 0, 560, 0.7f, CFG_PB_GOLLA_DMG, 500, g_pbs[PB_GOLLA].color, dt);
        while (s_pbs.step < CFG_PB_GOLLA_BOLTS && s_pbs.t >= 0.35f + s_pbs.step * 0.1f) {   // each bolt: the toughest foe on screen, those not struck yet first
            int best = -1; float bv = -1;
            for (int k = 0; k < s_nvis; k++) {
                int i = s_vis[k]; const Enemy *e = &s_en[i]; if (!e->alive) continue;
                float v = e->hp / (1 + 3 * s_pbs.bolt[i]); if (v > bv) { bv = v; best = i; }
            }
            if (best >= 0) { s_pbs.bolt[best]++; pbs_strike(PBS_BOLT, s_en[best].x, s_en[best].y, CFG_PB_GOLLA_BOLT_R, CFG_PB_GOLLA_BOLT_DMG * s_pbs.pw, 0.22f); }
            s_pbs.step++;
        }
        if (s_pbs.step >= CFG_PB_GOLLA_BOLTS && s_pbs.t > 0.8f) s_pbs.pb = -1;
        break;
    case PB_PILLA:
        pbs_wave(0, 0, CFG_PB_PILLA_R, 0.3f, CFG_PB_PILLA_DMG, 420, g_pbs[PB_PILLA].color, dt);
        while (s_pbs.step < CFG_PB_PILLA_STEPS && s_pbs.t >= 0.3f + s_pbs.step * 0.13f) {   // three arms of pillars wind outward around you
            float q = 55 + 36 * s_pbs.step;
            for (int arm = 0; arm < 3; arm++) {
                float a = s_pbs.ang + arm * 2.094f + s_pbs.step * 0.5f;
                pbs_strike(PBS_PILLAR, P.x + cosf(a) * q, P.y + sinf(a) * q, CFG_PB_PILLAR_R, CFG_PB_PILLAR_DMG * s_pbs.pw, 0.4f);
            }
            s_pbs.step++;
        }
        if (s_pbs.step >= CFG_PB_PILLA_STEPS) s_pbs.pb = -1;
        break;
    }
}
static void pb_show_start(int pb, float pw)
{
    memset(&s_pbs, 0, sizeof s_pbs);
    s_pbs.pb = pb; s_pbs.pw = pw; s_pbs.ang = rng_range(0, 2 * PI_F);
}
// ------------------------------------------------------------------ photon blast
float pb_scale(int mag_lv, int level)   // damaging blasts: base x MAG level x player level (the PB menu shows it too)
{
    return CFG_PB_DMG_BASE * (1 + CFG_PB_DMG_MAG_LV * MAXF(0, mag_lv)) * (1 + CFG_PB_DMG_PLAYER_LV * MAXF(0, level - 1));
}
static void photon_blast(void)
{
    int pb = P.mag_pb;
    if (pb < 0) return;
    P.pb = 0;
    s_pb_cast_n++;
    audio_sfx(SFX_PB);
    if (unit_heavenly(U_MAG))   // Heavenly/Mag Booster (0.9.32): EXP and Meseta on screen fly to you
        for (int k = 0; k < MAX_PICKUPS; k++) if (s_pk[k].alive && (s_pk[k].type == PK_EXP || s_pk[k].type == PK_MESETA) &&
            fabsf(s_pk[k].x - P.x) < SCREEN_W * 0.5f + 20 && fabsf(s_pk[k].y - P.y) < SCREEN_H * 0.5f + 20) { s_pk[k].magnet = 1; PERK(7); }
    s_pbg_t = 0;   // PSO's magic circle opens under you (rainbow, user 2026-12-10); no screen flash
    fx_text(P.x, P.y - 80, g_pbs[pb].name, RGB(255, 255, 255));
    // The six blasts (user 2026-12-10): everything is over within 4 s, since a fast-charging blast comes round quickly.
    // Charge speed per blast = g_pbs[].charge. Damage scales with your best weapon / technique multiplier.
    // 0.9.31 (user 2026-12-18): stronger, and growing with the MAG's level and your level (pb_scale)
    float pw = MAXF(P.m_wdmg, P.m_tdmg) * pb_scale(P.mag_lv, P.level);
    switch (pb) {
    case PB_FARLLA:   // three rings of fire roll out around you: medium damage, fast charge
        pb_show_start(pb, pw);
        part_burst(PT_EMBER, P.x, P.y, 10, RGB(255, 140, 60), 30, 80, 260, 40, 260, 0.6f, 6, 300);
        break;
    case PB_ESTLLA: { // 0.9.5 missile barrage (user: "like a gundam"): the missiles leave your back in quick pairs, fanning
        // up and out, each locked on to its OWN foe (nearest first; with fewer foes than missiles they share round
        // robin), snake in on curling paths and burst in a small blast. Medium damage, fast charge.
        int tg[CFG_PB_ESTLLA_N], nt = 0;
        while (nt < CFG_PB_ESTLLA_N) { int e = nearest_enemy(P.x, P.y, 900, tg, nt); if (e < 0) break; tg[nt++] = e; }
        for (int k = 0; k < CFG_PB_ESTLLA_N; k++) {
            Shot *s = shot_add(SK_HOMING, -1, P.x, P.y - 20, CFG_PB_ESTLLA_DMG * pw);
            if (!s) break;
            float side = (k & 1) ? 1 : -1;
            s->blast_r = side * 7;                                         // launch rail: left / right shoulder
            s->ang = -PI_F / 2 + side * rng_range(0.25f, 1.45f);           // fans up and out
            s->len = rng_range(150, 230);                                  // launch speed (accelerates in flight)
            s->angw = rng_range(0, 2 * PI_F);                              // its own snaking phase
            s->chance = rng_range(0.8f, 1.2f);                             // its own turn rate
            s->delay = (k / 2) * CFG_PB_ESTLLA_STAGGER;
            s->target = nt ? tg[k % nt] : -1;
            s->life = s->maxlife = 3.2f; s->r = 9;
        }
        break; }
    case PB_GOLLA:    // a shockwave across the screen, then lightning on the toughest foes: strong, slow charge
        pb_show_start(pb, pw);
        s_shake = 0.5f;
        break;
    case PB_PILLA:    // a small nuke around you, then pillars of light winding outward: the strongest, slow charge
        pb_show_start(pb, pw);
        part_burst(PT_GLOW, P.x, P.y, 14, RGB(255, 120, 110), 36, 60, 320, 40, 300, 0.5f, 8, 200);
        s_shake = 0.35f;
        break;
    case PB_LEILLA: { float h0 = P.hp; P.hp = P.maxhp; heal_note(h0); } break;   // full heal: the slowest charge
    case PB_MYLLA: P.mylla_t = CFG_PB_MYLLA_SECS; break;   // damage x2.5 and defense x1.5 for 4 s: slow charge
    }
    {   Slot *sg = gear_eff(I_PSYARM); if (sg && sg->evo) {   // Spirit Garment
        { float h0 = P.hp; P.hp = MINF(P.maxhp, P.hp + P.maxhp * 0.25f); heal_note(h0); }   // heal only (invulnerability removed)
    } }
}

// auto cast (option): fire when the blast does something. The heal (Leilla) waits until you are hurt, the bursts
// around you (Farlla, Pilla) until 3 enemies are in reach;
// the rest wait until enemies are on screen (Golla only hits visible ones). s_vis is filled by grid_build.
static int autocast_ready(void)
{
    int pb = P.mag_pb;
    if (pb == PB_LEILLA) return P.hp < P.maxhp * 0.5f;   // the heal waits until you are hurt
    if (pb == PB_FARLLA || pb == PB_PILLA) {   // the bursts around you wait for 3 enemies in reach (or the boss)
        float r = pb == PB_FARLLA ? CFG_PB_FARLLA_R : CFG_PB_PILLA_R; int n = 0;
        for (int k = 0; k < s_nvis; k++) { Enemy *e = &s_en[s_vis[k]]; float dx = e->x - P.x, dy = e->y - P.y;
            float q = r + (s_vis[k] == s_boss_idx ? g_enemies[e->type].radius : 0);   // (a blast reaches a wide boss at its edge)
            if (dx * dx + dy * dy < q * q) { if (s_vis[k] == s_boss_idx) return 1; n++; } }
        return n >= 3;
    }
    return s_nvis >= 3 || (s_boss_idx >= 0 && s_en[s_boss_idx].alive && s_nvis >= 1);
}

// ------------------------------------------------------------------ player damage
// the line under YOU DIED: one per enemy and attack (Ultimate uses the enemies' Ultimate names)
static void death_text_ex(int t, int k, int diff, char *out, int n);
static void death_text(char *out, int n) { death_text_ex(s_kill_enemy, s_kill_kind, s_cfg.diff, out, n); }
void death_text_for(int enemy, int kind, int diff, char *out, int n) { death_text_ex(enemy, kind, diff, out, n); }   // results / Run History
static void death_text_ex(int t, int k, int diff, char *out, int n)
{
    if (t < 0 || t >= NUM_ENEMIES) { snprintf(out, n, "Your journey on Ragol ends here."); return; }
    const char *nm = diff == 3 ? g_enemies[t].ult_name : g_enemies[t].name;
    const char *an = strchr("AEIOU", nm[0]) ? "an" : "a";
    const char *f;
    switch (t) {
    case E_BOOMA:          f = "Mauled by %s %s."; break;
    case E_GOBOOMA:        f = "Torn apart by %s %s."; break;
    case E_GIGOBOOMA:      f = "Crushed in the claws of %s %s."; break;
    case E_RAPPY:          f = "Pecked to pieces by %s %s. How embarrassing."; break;
    case E_MOTHMANT:       f = k == DK_SWARM ? "Swallowed by a passing swarm of %ss." : "Stung to death by a cloud of %ss."; break;
    case E_SAVAGE_WOLF:    f = k == DK_LUNGE ? "%s %s lunged straight for your throat." : "Run down by the %s pack."; break;
    case E_BARBAROUS_WOLF: f = k == DK_LUNGE ? "Pounced on by %s %s." : "Dragged down by %s %s."; break;
    case E_HILDEBEAR:      f = k == DK_SLAM ? "Flattened by %s %s's leap." : k == DK_SHOT ? "Burned by %s %s's fireball." : "Pummeled by %s %s."; break;
    case E_HILDEBLUE:      f = k == DK_SLAM ? "%s rare %s came down on top of you." : k == DK_SHOT ? "Blasted by %s rare %s's fireball." : "Beaten senseless by %s rare %s."; break;
    case E_DRAGON:         f = k == DK_SHOT ? "Incinerated by the %s's breath." : k == DK_DIVE ? "Struck down by the %s's dive." : "Trampled beneath the %s."; break;
    case E_EVIL_SHARK: case E_PAL_SHARK: case E_GUIL_SHARK:
                           f = k == DK_LUNGE ? "Shredded by %s %s's rush." : "Clawed down by %s %s."; break;
    case E_POISON_LILY:    f = k == DK_SHOT ? "Poisoned by %s %s." : "Wrapped up by %s %s."; break;
    case E_NAR_LILY:       f = "Poisoned by %s rare %s. Beautiful, though."; break;
    case E_GRASS_ASSASSIN: f = k == DK_SHOT ? "Cut down by %s %s's blades." : "Skewered by %s %s."; break;
    case E_NANO_DRAGON:    f = k == DK_SWARM ? "Caught in a flight of %ss." : k == DK_SHOT ? "Singed to death by %s %s." : "Nibbled to death by %s %s."; break;
    case E_POFUILLY:       f = "Smothered by %s %s."; break;
    case E_PAN_ARMS: case E_MIGIUM: case E_HIDOOM:
                           f = "Pummeled by %s %s."; break;
    case E_DEROLLE:        f = k == DK_BEAM ? "Burned through by %s's beam." : k == DK_SLAM ? "Crushed by falling debris in %s's sewer." : "Struck down by %s's photon bullets."; break;
    case E_VOLOPT:         f = k == DK_BEAM ? "Cut down by %s's lasers." : k == DK_SLAM ? "Crushed by falling debris in %s's chamber." : k == DK_SHOT ? "Blown apart by %s's missiles." : "Electrocuted by %s's pillar."; break;
    case E_DIMENIAN: case E_SO_DIMENIAN: f = "Hacked down by %s %s."; break;
    case E_CLAW:           f = "Shredded by a pack of %ss."; break;
    case E_BULCLAW:        f = "Crushed by %s %s."; break;
    case E_DELSABER:       f = k == DK_SLAM ? "%s %s leapt down and cut you in two." : "Cut down by %s %s."; break;
    case E_CHAOS_SORCERER: f = k == DK_SHOT ? "Undone by %s %s's techniques." : "Struck down by %s %s."; break;
    case E_DARK_BELRA:     f = k == DK_SLAM ? "Smashed into the floor by %s %s." : k == DK_SHOT ? "Knocked flat by %s %s's flying fist." : "Pounded into the floor by %s %s."; break;
    case E_CHAOS_BRINGER:  f = k == DK_LUNGE ? "Ridden down by %s %s." : "Run through by %s %s."; break;
    case E_DARK_GUNNER:    f = "Gunned down by %s %s."; break;
    case E_DARVANT:        f = "Cut to ribbons by Darvants."; break;
    case E_DARK_FALZ: case E_FALZ2: case E_FALZ3: f = k == DK_SLAM ? "Blown apart by %s." : k == DK_BEAM ? "Frozen where you stood by %s." : k == DK_SHOT ? "Struck down by %s's orbs." : "Consumed by %s."; break;
    default:               f = "Slain by %s %s."; break;
    }
    // formats with one %s take the name only; with two, the article then the name
    const char *p1 = strstr(f, "%s"), *p2 = p1 ? strstr(p1 + 2, "%s") : NULL;
    if (p2) snprintf(out, n, f, an, nm); else snprintf(out, n, f, nm);
    if (out[0] >= 'a' && out[0] <= 'z') out[0] -= 32;   // "a Savage Wolf lunged..." -> "A Savage Wolf..."
}


static int hurt(float dmg)   // 1 = the hit landed (not dodged, blocked by a barrier or while invulnerable)
{
    if (P.invuln > 0 || s_state != ST_RUN || s_solo) return 0;
#ifndef NXDK
    { static int god = -1; if (god < 0) god = getenv_test("RS_GOD") ? 1 : 0; if (god) return 0; }   // PC test: no damage (endless / pattern logs)
#endif
    if (rng_f() < P.dodge) { fx_text(P.x, P.y - 50, "MISS", RGB(200, 200, 255)); P.invuln = CFG_DODGE_INVULN; gear_on_dodge(); return 0; }
    Slot *bar = gear_eff(I_BARRIER);
    if (bar && P.bubbles > 0) {   // Barrier: a bubble takes the hit (the next one starts recharging)
        if (P.bubbles == P.bubble_max) P.bubble_t = barrier_recharge(bar);
        P.bubbles--;
        P.invuln = bar->evo ? 1.2f : 0.5f;
        fx_text(P.x, P.y - 50, "BLOCK", g_items[I_BARRIER].color);
        Fx *f = fx_add(FX_RING, P.x, P.y - 14, 0.35f, g_items[I_BARRIER].color); if (f) f->r = 34;
        part_burst(PT_SHARD, P.x, P.y, 20, RGB(190, 225, 255), 14, 80, 200, 40, 180, 0.5f, 2, 400);
        audio_sfx_ex(SFX_ICE, 160, 1.4f, 0);
        return 0;
    }
    if (unit_heavenly(U_LEGS)) { P.adren_t = CFG_ADREN_T; PERK(3); }   // Heavenly/Legs: adrenaline
    float d = MAXF(1, (dmg - P.armor) * P.dmg_taken / (P.mylla_t > 0 ? CFG_PB_MYLLA_DEF : 1) * (P.shifta_t > 0 ? 0.9f : 1));   // Mylla & Youlla: defense x1.5; FOmarl Deband -10%
    d = MINF(d, MAXF(1, P.maxhp * CFG_HIT_MAX));   // nothing kills from full HP in one hit: every enemy, every class (user 2026-12-25)
    if (P.shield > 0) {   // the shield takes it first
        float a = MINF(P.shield, d);
        P.shield -= a; d -= a;
        if (P.shield <= 0) P.shield_cd = CFG_SHIELD_BREAK_SECS;   // broken
        if (d <= 0) { P.invuln = CFG_HIT_INVULN; num_add(P.x, P.y - 50, (int)(a + 0.5f), RGB(150, 220, 255)); audio_sfx_ex(SFX_ICE, 110, 1.6f, 0); return 1; }
    }
    s_dmg_taken += MINF(d, MAXF(P.hp, 0));
#ifndef NXDK
    if (getenv_test("RS_HURTLOG")) printf("HURT %s %.0f\n", s_hurt_by, d);   // PC test (0.9.32): what hits you in a boss fight
#endif
    P.hp -= d; P.invuln = CFG_HIT_INVULN; P.hurt_flash = 0.15f;
    num_add_ex(P.x, P.y - 50, (int)d, RGB(255, 80, 80), 3);
    audio_sfx(SFX_HURT);
    s_shake = MAXF(s_shake, 0.1f);
    if (P.hp <= 0) {
        if (P.scapes > 0) {
            P.scapes--; P.hp = P.maxhp * CFG_SCAPE_REVIVE_HP; P.invuln = CFG_SCAPE_INVULN;
            fx_text(P.x, P.y - 70, "Scape Doll!", RGB(255, 200, 255));
            audio_sfx(SFX_HEAL);
            int near[MAX_ENEMIES]; int n = gather(P.x, P.y, 160, near, MAX_ENEMIES);
            for (int k = 0; k < n; k++) if (!g_enemies[s_en[near[k]].type].boss) damage_enemy(near[k], 9999, 0, 0, 0, 0, -9);
        } else if (unit_heavenly(U_HP) && !P.second_wind) {   // Heavenly/HP (0.9.32): once per run a killing hit leaves 25% HP
            P.second_wind = 1; PERK(4); P.hp = P.maxhp * CFG_SECOND_WIND_HP; P.invuln = CFG_SCAPE_INVULN;
            fx_text(P.x, P.y - 70, "Second Wind!", RGB(120, 255, 170));
            audio_sfx(SFX_HEAL);
        } else {
            P.hp = 0; s_state = ST_DEAD; s_state_t = 0; s_died = 1; s_kill_enemy = s_hurt_enemy; s_kill_kind = s_hurt_kind;
            audio_sfx(SFX_DEATH); audio_music_volume(60);
        }
    }
    return 1;
}

// ------------------------------------------------------------------ level-up choices
// units the class can get: no Mind / TP for androids (no techniques), fused units only from red boxes, and a unit
// that went into a fused unit is gone for the run
static int allowed_unit(int u)
{
    if (unit_is_fused(u)) return 0;
    if ((u == U_MIND || u == U_TP) && g_classes[s_cfg.cls].android) return 0;
    return fused_with(u, NULL) < 0;
}
static int allowed_item(int it)
{
    int android = g_classes[s_cfg.cls].android;
    int k = g_items[it].kind;
    if (item_is_combo(it)) return 0;       // only made by red boxes
    for (int q = 0; q < NUM_COMBOS; q++)   // a fused combo's parts are gone from the pool for the rest of the run
        if ((g_combos[q].a == it || g_combos[q].b == it) && find_slot(g_combos[q].result)) return 0;
    if (k == K_TECH && android) return 0;
    if (it == I_SHOCKF && android) return 0;   // 0.9.7: Shock Frame only helps lightning techniques
    if (k == K_TRAP && !android) return 0;
    {   int role = item_role_lock(it); if (role >= 0 && !role_unlocked(s_cfg.cls, role)) return 0; }   // class-locked (draft 2)
    return 1;
}

// returns how many offers there were to draw from (0 = everything maxed / no free slot: s_choices gets the
// Monomate/Meseta fallback, but level-ups skip the menu then, see levelup_take_maxed)
static int s_offer_pool;   // how many offers the last draw had to pick from
static int make_choices(void)
{
    int cand[64], w[64], n = 0;
    if (s_solo) return 0;
    for (int it = 0; it < NUM_ITEMS; it++) {
        if (!allowed_item(it) || (P.banished[it >> 3] >> (it & 7) & 1)) continue;
        Slot *sl = find_slot(it);
        if (sl && sl->lv >= MAX_LV) continue;
        if (is_gear(it)) {   // one armor and one barrier: offered until you wear one, then only that one levels
            if (!sl && P.gear[gear_slot(it)].id >= 0) continue;
            cand[n] = it; w[n++] = sl ? 26 : 12;
            continue;
        }
        if (!sl && P.nslots >= MAX_SLOTS) continue;
        int weight = sl ? 30 : 20;
        for (int k = 0; k < 4; k++) if (g_secids[sid()].lean[k] == it) weight += 15;
        if (sid() == SID_YELLOWBOZE) for (int k = 0; k < 3; k++) if (s_yb_lean[k] == it) weight += 15;
        // offers lean toward the class role: Forces techniques, Hunters melee weapons, Rangers guns
        if (role_kind(s_cfg.cls) == g_items[it].kind) weight += 10;
        cand[n] = it; w[n++] = weight;
    }
    int lean_units = g_secid_units[sid()];
    if (sid() == SID_YELLOWBOZE) for (int k = 0; k < 3; k++) if (s_yb_lean[k] >= 0 && g_items[s_yb_lean[k]].evo_unit >= 0) lean_units |= 1 << g_items[s_yb_lean[k]].evo_unit;
    for (int u = 0; u < NUM_UNITS; u++) {
        if (!allowed_unit(u) || P.unit_lv[u] >= g_units[u].max) continue;
        if (!P.unit_lv[u] && P.nunits >= MAX_UNITS) continue;
        { int bb = NUM_ITEMS + u; if (P.banished[bb >> 3] >> (bb & 7) & 1) continue; }
        int uw = P.unit_lv[u] ? 22 : 16;
        if (lean_units >> u & 1) uw += CFG_SECID_UNIT_W;   // 0.9.32: units that evolve the Section ID's lean items
        cand[n] = NUM_ITEMS + u; w[n++] = uw;
    }
    s_nchoices = 0;
    int ncand = s_offer_pool = n;
    const int want = 3;   // always 3 offers (Luck used to add a 4th at Lv3)
    while (s_nchoices < want && n > 0) {
        int tot = 0; for (int i = 0; i < n; i++) tot += w[i];
        int r = rng_int(tot), i = 0;
        while (r >= w[i]) { r -= w[i]; i++; }
        s_choices[s_nchoices++] = cand[i];
        cand[i] = cand[n - 1]; w[i] = w[n - 1]; n--;
    }
    if (s_nchoices == 0) { s_choices[0] = CH_MONOMATE; s_choices[1] = CH_MESETA; s_nchoices = 2; }
    s_choice_sel = 0; s_rscroll = 0; s_rfocus = 0;
    return ncand;
}

// level-up with nothing left to offer (all maxed, no free slot): no menu, the pickup just gives
// CFG_MAXED_MESETA meseta + CFG_MAXED_HP HP (user 2026-12-06). Takes every pending level that has nothing to
// offer; returns 1 if a level with offers is still pending (s_choices is then rolled).
// the "everything maxed" reward, n times (maxed level-ups, and red boxes with nothing to evolve, fuse or level)
static void maxed_reward(int n)
{
    s_meseta += CFG_MAXED_MESETA * n;
#if CFG_MAXED_HP > 0
    P.hp = MINF(P.maxhp, P.hp + CFG_MAXED_HP * n);
    fx_text(P.x, P.y - 60, "+" XSTR(CFG_MAXED_MESETA) " Meseta  +" XSTR(CFG_MAXED_HP) " HP", RGB(255, 220, 120));
#else
    fx_text(P.x, P.y - 60, "+" XSTR(CFG_MAXED_MESETA) " Meseta", RGB(255, 220, 120));   // 0.9.7: meseta only
#endif
    if (getenv("RS_MAXED")) printf("maxed reward x%d: meseta %u, hp %.0f/%.0f\n", n, (unsigned)s_meseta, P.hp, P.maxhp);
    audio_sfx(SFX_MESETA);
}
static int levelup_take_maxed(void)
{
    int took = 0;
    while (s_pending_levels > 0 && make_choices() == 0) { s_pending_levels--; took++; }
    if (took) maxed_reward(took);
    return s_pending_levels > 0;
}

#ifdef RS_BENCH   // balance tests only (build_crowd.sh): RS_BOTPICK=1 picks upgrades that fit the build, not offer 0 of a shuffled list
static int bal_pick(void)
{
    static int mode=-1; if(mode<0) mode=getenv("RS_BOTPICK")?atoi(getenv("RS_BOTPICK")):0;
    if(!mode) return 0;
    int rk=role_kind(s_cfg.cls), best=0; float bs=-1e9f; int natk=P.nslots;
    for(int i=0;i<s_nchoices;i++){ int c=s_choices[i]; float sc=0;
        if(c<NUM_ITEMS){ const ItemDef*d=&g_items[c]; Slot*sl=find_slot(c);
            if(is_gear(c)) sc=sl?30+sl->lv:(s_time>150?34:12);
            else if(sl){ sc=60+3*sl->lv; if(d->evo_unit>=0&&P.unit_lv[d->evo_unit]) sc+=14; if(d->kind==rk) sc+=8; }
            else { sc=natk<3?62:natk<5?44:30; if(d->kind==rk) sc+=16; else if(mode==1) sc-=14; if(item_role_lock(c)>=0) sc+=6;
                if(d->evo_unit>=0&&P.unit_lv[d->evo_unit]) sc+=8;
                for(int q=0;q<NUM_COMBOS;q++){ int o=g_combos[q].a==c?g_combos[q].b:g_combos[q].b==c?g_combos[q].a:-1; if(o>=0&&!is_gear(o)&&find_slot(o)) sc+=16; } }
        } else if(c<NUM_ITEMS+NUM_UNITS){ int u=c-NUM_ITEMS; sc=P.unit_lv[u]?40+2*P.unit_lv[u]:36; int need=0;
            for(int s=0;s<P.nslots;s++){ const ItemDef*d=&g_items[P.slots[s].id]; if(!P.slots[s].evo&&d->evo_unit==u&&!P.unit_lv[u]) need+=10+2*P.slots[s].lv; }
            sc+=MINF(need,40);
            if(rk==K_TECH&&(u==U_MIND||u==U_TECHNIQUE)) sc+=16; if(rk==K_GUN&&(u==U_ARMS||u==U_POWER)) sc+=16; if(rk==K_WEAPON&&(u==U_BATTLE||u==U_POWER)) sc+=16;
            if(u==U_HP) sc+=8; }
        if(sc>bs){bs=sc;best=i;} }
    return best;
}
#endif
// what Banish and Reroll can do right now (else the button buzzes and its prompt is grey)
static int offer_held(int c) { return c < NUM_ITEMS ? find_slot(c) != NULL : c < NUM_ITEMS + NUM_UNITS && P.unit_lv[c - NUM_ITEMS] > 0; }
static int banish_ok(int c) { return P.banishes > 0 && c < NUM_ITEMS + NUM_UNITS && !offer_held(c); }   // new items and units only
static int reroll_ok(void) { return P.rerolls > 0 && s_offer_pool > s_nchoices; }                          // there is something else to draw
static void apply_choice(int c)
{
    if (c == CH_MONOMATE) { float h0 = P.hp; P.hp = MINF(P.maxhp, P.hp + monomate_heal()); heal_note(h0); }
    else if (c == CH_MESETA) s_meseta += MESETA_CHOICE;
    else if (c < NUM_ITEMS) give_item(c);
    else give_unit(c - NUM_ITEMS);
}

static void fill_bookrun(BookRun *br);
// a combo / set takes over its parts' kills and the earlier pick-up time (its damage includes theirs)
static void combo_stats(const Recipe *r)
{
    s_item_kills[r->result] += s_item_kills[r->a] + s_item_kills[r->b];
    float ga = s_item_got[r->a], gb = s_item_got[r->b], g = ga < 0 ? gb : gb < 0 ? ga : MINF(ga, gb);
    s_item_got[r->result] = g >= 0 ? g : s_time;
    stage_begin(r->result, 1);   // combos and sets start evolved
    if (!item_is_set(r->result)) { s_item_gone[r->a] = s_time; s_item_gone[r->b] = s_time; }   // a set's parts keep working
}
// two evolved items -> the combo in the first part's slot; the second part's slot is freed
static void fuse_combo(const Recipe *r)
{
    int ia = slot_of(r->a), ib = slot_of(r->b);
    s_item_dmg[r->result] += s_item_dmg[r->a] + s_item_dmg[r->b];   // the report shows what both parts dealt
    combo_stats(r);
    P.slots[ia] = (Slot){ r->result, MAX_LV, 1, 0.3f, 0, 0 };
    for (int i = ib; i < P.nslots - 1; i++) P.slots[i] = P.slots[i + 1];
    P.nslots--;
}
// evolved armor + evolved barrier -> a set in the armor slot (both keep working), the barrier slot is free again
static void fuse_set(const Recipe *r)
{
    s_setpart[0] = P.gear[GEAR_ARMOR]; s_setpart[1] = P.gear[GEAR_BARRIER];
    s_item_dmg[r->result] += s_item_dmg[r->a] + s_item_dmg[r->b];
    combo_stats(r);
    P.gear[GEAR_ARMOR] = (Slot){ r->result, MAX_LV, 1, 0, 0, 0 };
    P.gear[GEAR_BARRIER].id = -1;
}
// two Heavenly units -> one fused unit; a unit slot is freed
static void fuse_units(const Recipe *r)
{
    int a = r->a - PART_UNIT, b = r->b - PART_UNIT, f = r->result - PART_UNIT;
    P.unit_lv[a] = P.unit_lv[b] = 0; P.unit_evo[a] = P.unit_evo[b] = 0;
    P.unit_lv[f] = g_units[f].max; P.unit_evo[f] = 1; unit_pick(f, RP_UNIT_FUSED);
    P.nunits = 0; for (int u = 0; u < NUM_UNITS; u++) if (P.unit_lv[u]) P.nunits++;   // recount (0.9.3: was nunits--, which a bad fuse could push below the real count)
    book_see(r->result);
}
static void apply_recipe(const Recipe *r)
{
    Slot *sl;
    switch (r->type) {
    case RC_EVO: if ((sl = find_slot(r->a))) sl->evo = 1; if (r->a >= 0 && r->a < NUM_ITEMS && s_item_evo_n[r->a] < 255) s_item_evo_n[r->a]++; stage_begin(r->a, 1); break;
    case RC_EVO2: if ((sl = find_slot(r->a))) sl->evo = 2; if (r->a >= 0 && r->a < NUM_ITEMS && s_item_evo_n[r->a] < 255) s_item_evo_n[r->a]++; stage_begin(r->a, 2); break;
    case RC_UEVO: P.unit_evo[r->result - PART_UNIT] = 1; unit_pick(r->result - PART_UNIT, RP_UNIT_HEAVEN); break;
    case RC_UCOMBO: fuse_units(r); break;
    default: if (item_is_set(r->result)) fuse_set(r); else fuse_combo(r);
    }
    recompute();
}
// ready recipes for the next red box (g_recipes indices)
static int ready_recipes(int *out, int max)
{
    if (s_solo) return 0;   // RS_SOLO: keep the parts apart
    static BookRun br; fill_bookrun(&br);
    return recipe_ready_list(&br, out, max);
}

static int redbox_roll_levels(void);
static int redbox_can_level(void);
static Slot *rbo_slot(int idx) { return idx >= 100 ? &P.gear[idx - 100] : &P.slots[idx]; }
// the recipe a red box option makes (book "made" marks, level-up equations)
static void redbox_do_recipe(int ri)
{
    const Recipe *r = &g_recipes[ri];
    apply_recipe(r);
#ifndef NXDK
    if (getenv("RS_RECIPELOG")) printf("recipe made: %s %s (slots %d, units %d)\n", recipe_tag(r), recipe_result_name(r), P.nslots, P.nunits);
#endif
    if (s_book_mark) recipe_mark_made(r);
    s_eq_offer = recipe_offer(r);
    if (s_eq_offer >= 1000) s_had_bar[s_eq_offer - 1000] = 1; else if (s_eq_offer >= 0) s_had_look[s_eq_offer] = 1;
    if (s_eq_offer >= 0 && s_eq_offer < 1000 && !s_pack) s_eq_offer = -1;   // no equip pack on the disc: nothing to show
    s_redbox_lines = 0;
    s_redbox[s_redbox_lines++] = (RedboxLine){ RB_RECIPE, ri, 0, 0, 0 };
    s_state = ST_REDBOX; s_state_t = 0; s_rb_choose = 0;
    audio_sfx(SFX_LEVELUP);
}
static void redbox_do_levels(void)
{
    s_rb_choose = 0; s_eq_offer = -1;
    if (redbox_roll_levels()) { s_redbox_pending = 1; s_state = ST_REDBOX; s_state_t = 0; audio_sfx(SFX_CONFIRM); return; }
    // everything maxed, nothing to choose: no window, no pause, the same meseta + HP as a maxed level-up
    // (user 2026-12-07; was a Monomate / Meseta window)
    maxed_reward(1);
    s_state = s_redbox_ret == ST_CLEAR ? ST_CLEAR : ST_RUN;
}
static void open_redbox(void)
{
    s_redbox_pending = 0;
    s_redbox_lines = 0;
    s_redbox_ret = s_state == ST_CLEAR ? ST_CLEAR : ST_RUN;
    // every ready recipe (evolution, second evolution, combo, set, Heavenly unit, fused unit) is an option; one per box
    s_nrbo = 0; s_rbo_sel = 0; s_rbo_top = 0;
    {   int rl[MAX_RBO]; int n = ready_recipes(rl, MAX_RBO - 2);
        for (int i = 0; i < n; i++) s_rbo[s_nrbo++] = (RbOpt){ RBO_RECIPE, rl[i] }; }
    if (s_nrbo) {
        if (redbox_can_level()) s_rbo[s_nrbo++] = (RbOpt){ RBO_LEVELS, 0 };
        s_rb_choose = 1; s_state = ST_REDBOX; s_state_t = 0;
        audio_sfx(SFX_CONFIRM);
        return;
    }
    // nothing to evolve: 1-3 levels spread over what you hold (weapons, armor, barrier, units), the same
    // item can get several (user 2026-12-05). Only rolled here: A takes them, Y re-rolls (3 a run, own count).
    redbox_do_levels();
}
static void redbox_choose(int k)
{
    const RbOpt *o = &s_rbo[k];
    switch (o->kind) {
    case RBO_RECIPE: redbox_do_recipe(o->idx); break;
    case RBO_LEVELS: redbox_do_levels(); break;
    default:   // Skip: the rare stays ready for the next red box
        s_rb_choose = 0;
        s_meseta += MESETA_SKIP; fx_text(P.x, P.y - 60, "+" XSTR(MESETA_SKIP) " Meseta", RGB(255, 220, 120));
        audio_sfx(SFX_MESETA);
        s_state = s_redbox_ret; if (s_state == ST_CLEAR) s_state_t = 3.0f;
    }
}
// how many levels the red box roll can still hand out, capped at 3 (the roll's max): the sum of every held item's
// room (one item can take several). The "1-3 levels" card says 1 / 1-2 when fewer are left (user 2026-12-10).
static int redbox_level_room(void)
{
    int t = 0;
    for (int i = 0; i < P.nslots; i++) if (P.slots[i].lv < MAX_LV && !item_is_combo(P.slots[i].id)) t += MAX_LV - P.slots[i].lv;
    for (int g = 0; g < 2; g++) if (P.gear[g].id >= 0 && P.gear[g].lv < MAX_LV) t += MAX_LV - P.gear[g].lv;
    for (int u = 0; u < NUM_UNITS; u++) if (P.unit_lv[u] && P.unit_lv[u] < g_units[u].max) t += g_units[u].max - P.unit_lv[u];
    return t < 3 ? t : 3;
}
static int redbox_can_level(void) { return redbox_level_room() > 0; }

// what the run holds, for the recipe book and the level-up equations
static void fill_bookrun(BookRun *br)
{
    memset(br, 0, sizeof *br);
    br->maxlv = MAX_LV;
    for (int i = 0; i < P.nslots; i++) { br->lv[P.slots[i].id] = (u8)P.slots[i].lv; br->evo[P.slots[i].id] = (u8)P.slots[i].evo; }
    for (int g = 0; g < 2; g++) if (P.gear[g].id >= 0) { br->lv[P.gear[g].id] = (u8)P.gear[g].lv; br->evo[P.gear[g].id] = (u8)P.gear[g].evo; }
    if (P.gear[GEAR_ARMOR].id >= 0 && item_is_set(P.gear[GEAR_ARMOR].id))
        for (int k = 0; k < 2; k++) br->evo[s_setpart[k].id] = (u8)s_setpart[k].evo;   // (lv 0: the parts are gone)
    for (int u = 0; u < NUM_UNITS; u++) {
        br->unit_lv[u] = (u8)P.unit_lv[u]; br->unit_evo[u] = (u8)P.unit_evo[u];
        if (!unit_is_fused(u) && fused_with(u, NULL) >= 0) { br->unit_lv[u] = (u8)g_units[u].max; br->unit_evo[u] = 1; br->unit_infused[u] = 1; }   // Book shows it owned; not an ingredient
        br->unit_allowed[u] = (u8)(unit_is_fused(u) ? allowed_unit(g_units[u].lead) || fused_with(g_units[u].lead, NULL) >= 0 : allowed_unit(u));
    }
    for (int it = 0; it < NUM_ITEMS; it++) br->allowed[it] = (u8)allowed_item(it);
}

// the red box's level roll: 1-3 levels (luck adds), each to a random held item with room left (duplicates
// allowed, never past its max). Fills s_redbox; returns 0 when nothing can level.
static int redbox_roll_levels(void)
{
    int own[MAX_SLOTS + 2 + NUM_UNITS], room[MAX_SLOTS + 2 + NUM_UNITS], no = 0, total = 0;
    for (int i = 0; i < P.nslots; i++) if (P.slots[i].lv < MAX_LV && !item_is_combo(P.slots[i].id)) { own[no] = P.slots[i].id; room[no++] = MAX_LV - P.slots[i].lv; }
    for (int g = 0; g < 2; g++) if (P.gear[g].id >= 0 && P.gear[g].lv < MAX_LV) { own[no] = P.gear[g].id; room[no++] = MAX_LV - P.gear[g].lv; }
    for (int u = 0; u < NUM_UNITS; u++) if (P.unit_lv[u] && P.unit_lv[u] < g_units[u].max) { own[no] = NUM_ITEMS + u; room[no++] = g_units[u].max - P.unit_lv[u]; }
    for (int i = 0; i < no; i++) total += room[i];
    s_redbox_lines = 0;
    if (!total) return 0;
    int n = 1 + (rng_f() < CFG_REDBOX_LV2 + P.luck) + (rng_f() < CFG_REDBOX_LV3 + P.luck);   // 1 level is the rarest
#ifndef NXDK
    if (getenv("RS_RBLEVELS")) n = atoi(getenv("RS_RBLEVELS"));   // PC screenshots: force the roll size
#endif
    for (int k = 0; k < n && total > 0; k++) {
        int q; do q = rng_int(no); while (!room[q]);   // uniform over items, not over levels left
        room[q]--; total--;
        int c = own[q], li = -1;
        for (int i = 0; i < s_redbox_lines; i++) if ((s_redbox[i].kind == RB_UNIT ? NUM_ITEMS + s_redbox[i].id : s_redbox[i].id) == c) li = i;
        if (li < 0) {
            RedboxLine *l = &s_redbox[li = s_redbox_lines++];
            if (c < NUM_ITEMS) *l = (RedboxLine){ RB_ITEM, c, item_lv(c), 0, 0 };
            else *l = (RedboxLine){ RB_UNIT, c - NUM_ITEMS, P.unit_lv[c - NUM_ITEMS], 0, 0 };
        }
        s_redbox[li].gain++;
    }
    return 1;
}
static void redbox_take_levels(void)
{
    for (int i = 0; i < s_redbox_lines; i++)
        for (int g = 0; g < s_redbox[i].gain; g++) apply_choice(s_redbox[i].kind == RB_UNIT ? NUM_ITEMS + s_redbox[i].id : s_redbox[i].id);
    s_redbox_pending = 0;
}

// ------------------------------------------------------------------ start
static int vop_state(void);
static void boss_rooms_reset(void);   // (defined after the Vol Opt state)
#ifndef NXDK
// PC test (RS_NUMSTAT=2): the rules of the damage numbers on real foes, prints PASS / FAIL and exits
static int num_live(void) { int n = 0; for (int i = 0; i < MAX_NUMS; i++) n += s_num[i].alive; return n; }
static void num_test(void)
{
    int bad = 0;
#define NCHK(what, ok) do { int ok_ = (ok); bad += !ok_; printf("NUMSTAT %s %s\n", ok_ ? "PASS" : "FAIL", what); } while (0)
#define NNEW() memset(s_num, 0, sizeof s_num)
    int a = enemy_spawn(E_BOOMA, P.x + 100, P.y), b = enemy_spawn(E_BOOMA, P.x - 100, P.y);
    NNEW(); num_hit(a, 10, DMG_GUN, 0); nums_update(0.2f); float y = s_num[0].y; num_hit(a, 5, DMG_GUN, 1);
    NCHK("0.2 s later, same foe and colour: one number, summed, crit ring, stays where it is, 0.6 s left",
         num_live() == 1 && s_num[0].value == 15 && s_num[0].crit && s_num[0].y == y && s_num[0].life == 0.6f);
    nums_update(0.1f); num_hit(a, 7, DMG_GUN, 0);
    NCHK("0.3 s after the first hit: a new number", num_live() == 2);
    NNEW(); num_hit(a, 10, DMG_GUN, 0); num_hit(a, 10, DMG_FIRE, 0); num_hit(b, 10, DMG_GUN, 0);
    NCHK("another colour, another foe: a number each", num_live() == 3);
    NNEW(); num_hit(a, 10, DMG_MEGID, 2); num_hit(a, 10, DMG_MEGID, 0); num_hit(a, 10, DMG_MEGID, 2);
    num_add_ex(s_en[a].x, s_en[a].y, 10, DMG_MEGID, 3); num_add_ex(s_en[a].x, s_en[a].y, 10, DMG_MEGID, 3);
    NCHK("curses and the damage you take: a number each", num_live() == 5);
    NNEW(); num_hit(a, 10, DMG_GUN, 0); s_en[a].alive = 0; s_alive_count--;
    int c = enemy_spawn(E_BOOMA, P.x + 100, P.y); num_hit(c, 10, DMG_GUN, 0);
    NCHK("a new foe in the same slot: a new number", c == a && num_live() == 2);
    NNEW(); for (int i = 0; i < MAX_NUMS; i++) num_add_ex(P.x, P.y, i, DMG_GUN, i == 5 ? 3 : 0);
    s_num[5].life = 0.1f; s_num[9].life = 0.2f; num_add_ex(P.x, P.y, 777, DMG_GUN, 0);
    NCHK("all places taken: the one with the least time left goes, never damage you took", s_num[5].value == 5 && s_num[9].value == 777);
    s_cam_x = (int)P.x - SCREEN_W / 2; s_cam_y = (int)P.y - SCREEN_H / 2;
    NNEW(); for (int i = 0; i < MAX_NUMS; i++) { num_add_ex(P.x + (i == 7 ? 2000 : 0), P.y, i, DMG_GUN, 0); if (i != 7) s_num[i].life = 0.1f; }
    num_add_ex(P.x, P.y, 777, DMG_GUN, 0);
    NCHK("all places taken: one off the screen goes before any you can see", s_num[7].value == 777);
    printf("NUMSTAT %s\n", bad ? "FAIL" : "PASS"); fflush(stdout); exit(bad ? 1 : 0);
#undef NCHK
#undef NNEW
}
#endif
void game_start(const RunConfig *cfg)
{
    s_cfg = *cfg;
#ifndef NXDK
    if (getenv("RS_AREA")) s_cfg.area = atoi(getenv("RS_AREA")) % NUM_AREAS;   // PC tests: RS_AREA=1 = the Cave
    if (getenv("RS_DIFF")) s_cfg.diff = atoi(getenv("RS_DIFF")) % NUM_DIFF;     // PC tests: RS_DIFF=3 = Ultimate
#endif
#ifdef CFG_TEST_AREA   // Xbox GPU test ISOs only (make XDEFS="-DCFG_XBOX_GPU=1 -DCFG_TEST_AREA=n"): every run = that stage's boss
    s_cfg.area = CFG_TEST_AREA % NUM_AREAS;
#endif
#ifdef CFG_TEST_DIFF   // Xbox test ISOs only (XDEFS="... -DCFG_TEST_DIFF=3"): every run on that difficulty (Ultimate memory checks)
    s_cfg.diff = CFG_TEST_DIFF % NUM_DIFF;
#endif
    boss_rooms_reset();
#ifndef NXDK
    if (g_autoplay) { printf("RUN START diff %d area %d: fz_room %d vo_room %d vo %d vop %d\n", s_cfg.diff, s_cfg.area, s_fz_room, s_vo_room.on, vop_state() >> 8, vop_state() & 255); fflush(stdout); }   // stale boss-room state check (review 2026-12-20)
#endif
    memset(&P, 0, sizeof P);
    s_arena = 0; s_raft = 0; s_ff_ok = 0; s_fb.busy = 0; gfx_set_ult(is_ult()); map_load(s_cfg.area); props_init(); map_start_spot(&P.x, &P.y);
    if (getenv("RS_START") && map_tile()) { float fx = 0.5f, fy = 0.5f; sscanf(getenv("RS_START"), "%f,%f", &fx, &fy); P.x = fx * map_tile(); P.y = fy * map_tile(); }   // PC test: start at tile fractions
    P.mag_x = P.x; P.mag_y = P.y;
    memset(s_hz, 0, sizeof s_hz);
    memset(s_en, 0, sizeof s_en); memset(s_sh, 0, sizeof s_sh); memset(s_es, 0, sizeof s_es); s_nrv = 0;
    memset(s_pk, 0, sizeof s_pk); memset(s_fx, 0, sizeof s_fx); memset(s_num, 0, sizeof s_num); memset(s_box, 0, sizeof s_box);
    memset(&s_res, 0, sizeof s_res);
    s_hurt_enemy = -1; s_hurt_kind = DK_TOUCH; s_sig_n = 0; s_sig_sum = 0;
    memset(s_item_dmg, 0, sizeof s_item_dmg); memset(s_item_raw, 0, sizeof s_item_raw); s_pb_dmg = 0;
    memset(s_item_kills, 0, sizeof s_item_kills); memset(s_item_kraw, 0, sizeof s_item_kraw); memset(s_item_evo_n, 0, sizeof s_item_evo_n);
    for (int i = 0; i < NUM_ITEMS; i++) s_item_got[i] = -1;
    memset(s_stage_dmg, 0, sizeof s_stage_dmg); memset(s_stage_kills, 0, sizeof s_stage_kills); memset(s_item_stage, 0, sizeof s_item_stage); s_npick = 0;
    for (int i = 0; i < NUM_ITEMS; i++) { s_item_gone[i] = -1; s_stage_t[i][0] = s_stage_t[i][1] = s_stage_t[i][2] = -1; }
    memset(s_dmg_step, 0, sizeof s_dmg_step); s_dmg_sec = 10; s_nlv = 0;
    s_pb_kills = s_pb_cast_n = s_crit_n = s_redbox_n = s_boss_n = 0; s_died = 0;
    s_dmg_taken = s_healed = s_best_hit = s_dist = 0; s_best_hit_item = 254; s_dist_x = s_dist_y = -1e9f;
    memset(s_pt, 0, sizeof s_pt); s_pt_count = 0; s_pt_next = 0;
    s_rb_drops = s_rb_base = s_rb_late = s_rb_lost = 0; s_rb_next = 0; s_rb_th = rng_range(0.1f, 1.0f);
    s_state = ST_RUN; s_time = 0; s_anim = 0; s_spawn_acc = 0; s_box_t = 5; s_next_event = 0; s_ult_elite_t = 0; s_kills = 0; s_boss_idx = -1;
    s_boss_spawned = 0; s_pending_levels = 0;
    s_portal = PORTAL_NONE; s_arena = 0; s_boss_beaten = 0; s_endless = 0; s_endless2_on = 0; s_clear_banner = 0; s_boss_wait = 0; s_meseta = 0; s_alive_count = 0; s_shake = 0;
    s_ftrap_evo = s_ctrap_evo = 0;
    s_npk = 0; s_gem_streak = 0; s_gem_streak_t = 0; s_lvl_flash = 0; s_pipe_flash = 0; s_pbg_t = -1; s_pbs.pb = -1; s_redbox_ret = ST_RUN;
    s_mono_cd = 0; s_pipe_xp_t = 0; s_pipe_xp_rich = 0; pipe_reset();
    audio_music_volume(150);
    audio_music(g_areas[s_cfg.area].music);
    const ClassDef *c = &g_classes[cfg->cls];
    P.fx = 0; P.fy = 1; P.level = 1; P.exp_next = exp_to_next(1); memset(P.banished, 0, sizeof P.banished);
    {   // Yellowboze (and androids on a Force ID): leans = one weapon, one gun, one technique (androids: trap) it may use
        int kinds[3] = { K_WEAPON, K_GUN, c->android ? K_TRAP : K_TECH };
        for (int q = 0; q < 3; q++) {
            int pool[NUM_ITEMS], np = 0;
            for (int it = 0; it < NUM_ITEMS; it++)
                if (g_items[it].kind == kinds[q] && !item_is_combo(it) && allowed_item(it) && it != I_RESTA) pool[np++] = it;
            s_yb_lean[q] = np ? pool[rng_int(np)] : -1;
        }
    }
    P.gear[0].id = P.gear[1].id = -1;
    s_setpart[0].id = s_setpart[1].id = -1;
    s_book_mark = !g_autoplay || getenv_test("RS_BOOKMARK");
    s_book_rev0 = book_revealed_count();
    s_rb_choose = 0;
    s_mag_exp = 0;
    s_cell_dropped = 0; s_cell_found = -1; s_crates = 0;
    P.mag = g_save.mag_eq % NUM_MAGS;
    P.mag_lv = mag_level(g_save.mag_exp[P.mag]);
#ifndef NXDK
    if (getenv("RS_MAG")) {         // PC test: RS_MAG="mag:level" (e.g. 3:100 = Pitri, Pilla)
        const char *p = getenv("RS_MAG"), *q = strchr(p, ':');
        P.mag = atoi(p) % NUM_MAGS; P.mag_lv = q ? CLAMP(atoi(q + 1), 1, MAG_MAX_LV) : 1;
        if (g_autoplay) { g_save.mag_eq = (u8)P.mag; g_save.mag_exp[P.mag] = P.mag_lv < MAG_MAX_LV ? mag_exp_at(P.mag_lv + 1) - 1 : mag_exp_at(P.mag_lv); }   // 1 EXP short of the next level; test saves are never written
    }
#endif
    P.can_reroll = P.rerolls = mag_unlock(P.mag, P.mag_lv, UNL_REROLL);
    P.can_rbreroll = P.rb_rerolls = mag_unlock(P.mag, P.mag_lv, UNL_RAREROLL);
    P.can_banish = P.banishes = mag_unlock(P.mag, P.mag_lv, UNL_BANISH);
    P.can_skip = mag_unlock(P.mag, P.mag_lv, UNL_SKIP);
    if (c->passive == PASS_GAMBLER) { P.rerolls++; P.banishes++; P.can_reroll = P.can_banish = 1; }   // RAcaseal: on top of the MAG's
#ifndef NXDK
    if (getenv("RS_RUNOPT")) printf("RUNOPT %s mag %d Lv%d: reroll %d rare %d banish %d skip %d\n", c->name, P.mag, P.mag_lv, P.rerolls, P.rb_rerolls, P.banishes, P.can_skip);   // tools/magtest.js
#endif
    P.mag_pb = mag_pb(P.mag, P.mag_lv);
    mag_stats(P.mag, P.mag_lv, P.mag_st);
    P.mag_x = P.x - 10; P.mag_y = P.y - 10; P.mag_fx = 0; P.mag_fy = 1;
    {   char key[16], nm2[32]; mag_cur_key(P.mag, P.mag_lv, key, sizeof key);
        for (int pc = 0; pc < 2; pc++) for (int d = 0; d < 8; d++) { snprintf(nm2, sizeof nm2, "%s_%s_%d", pc ? "mag2" : "mag", key, d); s_spr_mag[pc][d] = gfx_sprite_id(nm2); }
        s_mag_place = mag_cur_place(P.mag, P.mag_lv);
        s_mag_tail = !strcmp(key, "panzer") || !strcmp(key, "devtail"); }
    recompute();
    P.hp = P.maxhp;
    give_item(c->start_item);
    if (c->passive == PASS_MEDIC) give_item(I_RESTA);
    // sprites
    char nm[40];
    s_spr_run_nf = PLAYER_FRAMES; s_bar_key = -2;
    memset(s_had_look, 0, sizeof s_had_look); memset(s_had_bar, 0, sizeof s_had_bar); s_eq_offer = -1;
    s_look = -1; s_eq_dirty = 1; s_eq_ready = 0; s_bar_show_id = s_bar_gear_id = -1; s_bar_gear_evo = s_bar_show_evo = 0;
    gfx_packs_run(s_cfg.area, c->model, is_ult());   // sprite packs: this stage + this class only (before the equip pack's reads)
    snprintf(nm, sizeof nm, "eq_%c.dat", c->model); s_pack = gfx_pack_open(nm);   // equip looks (none: starting weapon only)
    gfx_atlas_warm_run(s_cfg.area, c->model);   // GPU: the run's sprites into the atlas now (a loading screen past 0.8 s)
#ifndef NXDK
    // PC tests: RS_EQUIP=key wears that look from the start, RS_EQBAR=item,evo shows that barrier look,
    // RS_EQOFFER=key opens the red box window asking to equip it
    if (getenv("RS_EQUIP")) { int l = look_index(getenv("RS_EQUIP")); if (l >= 0) { s_look = l; s_had_look[l] = 1; } }
    if (getenv("RS_EQBAR")) { int it = 0, ev = 0; sscanf(getenv("RS_EQBAR"), "%d,%d", &it, &ev); s_bar_show_id = it; s_bar_show_evo = ev; s_bar_gear_id = -2; }
    if (getenv("RS_EQOFFER")) { int l = look_index(getenv("RS_EQOFFER"));
        for (int ri = 0; l >= 0 && ri < g_nrecipes; ri++) if (recipe_offer(&g_recipes[ri]) == l) {
            s_redbox_lines = 1; s_redbox[0] = (RedboxLine){ RB_RECIPE, ri, 0, 0, 0 }; s_eq_offer = l; s_had_look[l] = 1;
            s_redbox_ret = ST_RUN; s_rb_choose = 0; s_redbox_pending = 0; s_state = ST_REDBOX; s_state_t = 0; break; } }
#endif
    for (int d = 0; d < 8; d++) {
        snprintf(nm, sizeof nm, "pl_%c_%d", c->model, d); s_spr_player[d] = gfx_sprite_id(nm);
        for (int f = 0; f < PLAYER_FRAMES; f++) {
            snprintf(nm, sizeof nm, "pl_%c_%d_%d", c->model, d, f); s_spr_run[d][f] = gfx_sprite_id(nm);
            if (s_spr_run[d][f] < 0) s_spr_run_nf = 0;     // no run cycle in this sprite set: bob instead
        }
    }
    appear_saved(cfg->cls, &s_app);
    for (int d = 0; d < 8; d++) {
        player_layer_ids(cfg->cls, &s_app, s_spr_player[d], s_lay_player[d]);
        for (int f = 0; f < PLAYER_FRAMES; f++) player_layer_ids(cfg->cls, &s_app, s_spr_run[d][f], s_lay_run[d][f]);
    }
    // enemy walk frames "en_<name>_<dir>_<frame>" (missing frames repeat earlier ones;
    // falls back to the frame-less "en_<name>_<dir>")
    for (int e = 0; e < NUM_ENEMIES; e++) {
        s_spr_enemy_nf[e] = 0;
        for (int d = 0; d < 8; d++) for (int f = 0; f < ENEMY_FRAMES; f++) {
            const char *base = g_enemies[e].sprite;
            snprintf(nm, sizeof nm, "en_%s_%d_%d", base, d, f);
            int id = gfx_sprite_id(nm);
            if (id < 0 && f == 0) { snprintf(nm, sizeof nm, "en_%s_%d", base, d); id = gfx_sprite_id(nm); }
            if (id >= 0 && d == 0 && f == s_spr_enemy_nf[e]) s_spr_enemy_nf[e] = f + 1;   // contiguous frames only
            s_spr_enemy[e][d][f] = id >= 0 ? id : f > 0 ? s_spr_enemy[e][d][0] : d > 0 && d < 5 ? s_spr_enemy[e][0][f] : -1;   // one-facing sprites (Dark Falz): the front
        }
        if (!s_spr_enemy_nf[e]) s_spr_enemy_nf[e] = 1;
    }
    s_balclaw_nf = 0;
    for (int d = 0; d < 8; d++) for (int f = 0; f < ENEMY_FRAMES; f++) {
        snprintf(nm, sizeof nm, "en_balclaw_%d_%d", d, f); int id = gfx_sprite_id(nm);
        if (id >= 0 && d == 0 && f == s_balclaw_nf) s_balclaw_nf = f + 1;
        s_spr_balclaw[d][f] = id >= 0 ? id : f > 0 ? s_spr_balclaw[d][0] : d > 0 && d < 5 ? s_spr_balclaw[0][f] : -1;
    }
    if (!s_balclaw_nf) s_balclaw_nf = 1;
    for (int k = 0; k < 2; k++) {
        s_xcan_nf[k] = 0;
        for (int d = 0; d < 8; d++) for (int f = 0; f < ENEMY_FRAMES; f++) {
            snprintf(nm, sizeof nm, "en_%s_%d_%d", k ? "xcanadine" : "xcanane", d, f); int id = gfx_sprite_id(nm);
            if (id >= 0 && d == 0 && f == s_xcan_nf[k]) s_xcan_nf[k] = f + 1;
            s_spr_xcan[k][d][f] = id >= 0 ? id : f > 0 ? s_spr_xcan[k][d][0] : d > 0 && d < 5 ? s_spr_xcan[k][0][f] : -1;
        }
        if (!s_xcan_nf[k]) s_xcan_nf[k] = 1;
    }
    {   static const char *const f3m[4] = { "yubi", "uptec", "lkiri", "rkiri" };   // Ultimate Falz form 3's attack poses
        for (int m = 0; m < 4; m++) for (int d = 0; d < 5; d++) for (int f = 0; f < 4; f++) { snprintf(nm, sizeof nm, "en_falz3_%s_%d_%d", f3m[m], d, f); s_spr_f3[m][d][f] = gfx_sprite_id(nm); }
    }
    snprintf(nm, sizeof nm, "secid_%d", cfg->secid); s_spr_secid = gfx_sprite_id(nm);
    for (int f = 0; f < BOX_FRAMES; f++) {
        snprintf(nm, sizeof nm, "box_tool_%d", f); s_spr_box[0][f] = gfx_sprite_id(nm);
        snprintf(nm, sizeof nm, "box_rare_%d", f); s_spr_box[1][f] = gfx_sprite_id(nm);
        snprintf(nm, sizeof nm, "box_cell_%d", f); s_spr_box[2][f] = gfx_sprite_id(nm);
        snprintf(nm, sizeof nm, "box_meseta_%d", f); s_spr_meseta[f] = gfx_sprite_id(nm);
    }
    for (int v = 0; v < 4; v++) for (int f = 0; f < 4; f++) {
        snprintf(nm, sizeof nm, "fbox_%c_%d", "nars"[v], f); s_spr_fbox[v][f] = gfx_sprite_id(nm);
        if (s_spr_fbox[v][f] < 0) s_spr_fbox[v][f] = s_spr_fbox[0][f];
    }
#ifndef NXDK
    if (getenv("RS_MONOTEST")) {    // PC test: a monomate at your feet (with RS_HP=0.1: what it heals), and the drop chance factor at full HP
        pickup_add(PK_MONOMATE, P.x, P.y, 0);
        printf("MONOTEST %s diff %d: x%.2f per kill at full HP, max HP %.0f, heals %.0f\n", g_classes[s_cfg.cls].name, s_cfg.diff, mono_mult(), P.maxhp, monomate_heal()); fflush(stdout);
    }
    if (getenv("RS_BOXTEST")) {     // PC test: a tool box and a rare box next to the start
        s_box[0] = (Box){ P.x - 60, P.y - 40, 1 };
        pickup_add(PK_REDBOX, P.x + 200, P.y - 130, 0);
        pickup_add(PK_TELEPIPE, P.x - 90, P.y + 70, 0);
    }
    if (getenv("RS_CRATES")) {      // PC test: a row of field crates (both looks, all 4 angles) above the start
        for (int i = 0; i < 8 && i < MAX_BOXES; i++) s_box[i] = (Box){ P.x - 245 + i * 70 + (i & 1) * 3, P.y - 120 + (i % 3) * 7, 1 };
    }
    if (getenv("RS_ARROWTEST")) {   // PC test: a monomate and a telepipe off screen (edge arrows side by side)
        pickup_add(PK_MONOMATE, P.x + 600, P.y + 60, 0);
        pickup_add(PK_TELEPIPE, P.x + 600, P.y - 160, 0);
    }
    if (getenv("RS_PIPETEST")) pickup_add(PK_TELEPIPE, P.x + (atoi(getenv("RS_PIPETEST")) > 1 ? 110 : 0), P.y, 0);   // PC test: a telepipe at your feet (warps once armed); =2: 110 px to the right
    if (getenv("RS_REDBOXES")) for (int k = 0; k < atoi(getenv("RS_REDBOXES")); k++)   // PC test: N red boxes in a row to the right
        pickup_add(PK_REDBOX, P.x + 50 + k * 45, P.y, 0);
    if (getenv("RS_NUMTEST")) {     // PC test: every damage-number colour, plain / crit, and a Megid "KILL", around you
        static const u32 cols[10] = { DMG_MELEE, DMG_GUN, DMG_TRAP, DMG_FIRE, DMG_ICE, DMG_BOLT, DMG_GRANTS, DMG_MEGID, DMG_PB, DMG_GEAR };
        for (int k = 0; k < 10; k++) for (int cr = 0; cr < 2; cr++) {
            num_add_ex(P.x - 270 + k * 60, P.y - 120 + cr * 40, 88 + k * 11, cols[k], cr);
            Num *q = NULL; for (int i = 0; i < MAX_NUMS; i++) if (s_num[i].alive) q = &s_num[i];
            if (q) { q->x = P.x - 270 + k * 60; q->life = 99; }
        }
        num_add_ex(P.x, P.y + 60, 1234, DMG_MEGID, 2);
        for (int i = 0; i < MAX_NUMS; i++) if (s_num[i].alive) { s_num[i].life = 99; if (s_num[i].kill) s_num[i].x = P.x; }
    }
#ifndef NXDK
    if (getenv("RS_TEXTCHECK")) {   // PC test (0.9.32): every unit / item / recipe text against the space it is drawn in
        // limits (px): level-up card 370 (gfx_text, condensed past it); red box card text 372 + note (FA_BODY) 372;
        // red box result line 414 (fit) + note 414 (plain); Recipe Book desc 592 / note 472 (path) (plain, cut);
        // boss bar name 144 (its gauge starts right behind); a MAG card's Photon Blast 88 (6 px free a side)
        void recipes_text_check(void);
        #define TCHK(where, s, w, lim) do { const char *s_ = (s); if (s_ && s_[0] && (w) > (lim)) printf("OVER %-14s %4d > %4d  %s\n", where, (int)(w), (int)(lim), s_); } while (0)
        char t[128];
        for (int it = 0; it < NUM_ITEMS; it++) {
            const ItemDef *d = &g_items[it];
            for (int e = 0; e < 3; e++) TCHK("pause-item", item_slot_name(it, e), gfx_text_width(item_slot_name(it, e)), is_gear(it) ? 169 : 151);   // the pause menu's Equipment columns
            TCHK("levelup-new", d->desc, gfx_text_width(d->desc), 370);
            if (gfx_text_width_condensed(d->desc) > 370) printf("CUT  levelup-new %s\n", d->desc);
            for (int c = 0; c < NUM_CLASSES; c++) if (g_classes[c].start_item == it) TCHK("start-item", d->desc, gfx_ftext_width(FA_BODY, d->desc), 236);
        }
        for (int u = 0; u < NUM_UNITS; u++) for (int e = 0; e < 2; e++) for (int lv = 1; lv <= g_units[u].max; lv++) TCHK("pause-unit", unit_name_lv(u, lv, e), gfx_text_width(unit_name_lv(u, lv, e)), 167);
        for (int u = 0; u < NUM_BASE_UNITS; u++) for (int lv = 1; lv <= 5; lv++) {
            char sc[72]; scale_text(g_units[u].desc, (float)lv, sc, sizeof sc);
            snprintf(t, sizeof t, lv == 1 ? "%s" : "Total %s", lv == 1 ? g_units[u].desc : sc);
            TCHK("levelup-unit", t, gfx_text_width(t), 370);
        }
        for (int i = 0; i < g_nrecipes; i++) {
            const Recipe *r = &g_recipes[i]; const char *ds = recipe_desc(r), *nt = recipe_note(r);
            TCHK("rb-card", ds, MINF(gfx_text_width(ds), gfx_ftext_width(FA_BODY, ds)), 372);   // 0.9.5: body font when the big one is too wide
            if (ds && gfx_text_width(ds) > 372 && gfx_ftext_width(FA_BODY, ds) <= 372) printf("BODY rb-card %s\n", ds);
            if (ds && gfx_text_width_condensed(ds) > 372) printf("CUT  rb-card %s\n", ds);
            TCHK("rb-card-note", nt, gfx_ftext_width(FA_BODY, nt), 372);
            TCHK("rb-result", ds, MINF(gfx_text_width(ds), gfx_ftext_width(FA_BODY, ds)), 414);
            TCHK("rb-result-note", nt, gfx_text_width(nt), 414);
            TCHK("book-desc", ds, gfx_text_width(ds), 592);
            if (ds && gfx_text_width_condensed(ds) > 592) printf("CUT  book-desc %s\n", ds);
            TCHK("book-note", nt, gfx_text_width(nt), 472);
            if (nt && gfx_text_width_condensed(nt) > 472) printf("CUT  book-note %s\n", nt);
            if (nt && gfx_text_width_condensed(nt) > 414) printf("CUT  rb-result-note %s\n", nt);
            if (nt && gfx_ftext_width(FA_BODY, nt) > 372 && gfx_text_width_condensed(nt) > 372) printf("CUT  rb-card-note %s\n", nt);
            if (ds && gfx_text_width_condensed(ds) > 414) printf("CUT  rb-result %s\n", ds);
        }
        for (int e = 0; e < NUM_ENEMIES; e++) if (g_enemies[e].boss) {
            TCHK("boss-bar", g_enemies[e].name, gfx_text_width(g_enemies[e].name), 144);
            TCHK("boss-bar", g_enemies[e].ult_name, gfx_text_width(g_enemies[e].ult_name), 144);
        }
        TCHK("boss-bar", "Ultimate Darvants", gfx_text_width("Ultimate Darvants"), 144);
        for (int p = 0; p < NUM_PB; p++) TCHK("mag-card-pb", g_pbs[p].name, gfx_ftext_width(FA_SMALL, g_pbs[p].name), 88);
        recipes_text_check();
        pause_text_check();
        for (int c = 0; c < NUM_CLASSES; c++) {
            TCHK("class-sig1", g_classes[c].passive_text, gfx_ftext_width(FA_BODY, g_classes[c].passive_text), 264);
            TCHK("class-sig2", g_classes[c].passive_text2, gfx_ftext_width(FA_BODY, g_classes[c].passive_text2), 264);
        }
        printf("TEXTCHECK done\n"); fflush(stdout); exit(0);
    }
#endif
    if (getenv("RS_EVONAME")) {     // PC test (0.9.32): RS_EVONAME="Gibarta,Barta" gives those items at Lv8, evolved
        char nl[128]; snprintf(nl, sizeof nl, ",%s,", getenv("RS_EVONAME"));
        for (int it = 0; it < NUM_ITEMS; it++) { char k[48]; snprintf(k, sizeof k, ",%s,", g_items[it].name); if (!strstr(nl, k)) continue;
            for (int k = 0; k < MAX_LV; k++) give_item(it);
            Slot *sl = find_slot(it); if (sl) sl->evo = 1;
        }
        recompute();
    }
    if (getenv("RS_HEAVEN")) {      // PC test (0.9.32): RS_HEAVEN="u,u,.." these base units Heavenly ("all" = every allowed one)
        const char *p = getenv("RS_HEAVEN"); int all = !strcmp(p, "all");
        for (int u = 0; u < NUM_BASE_UNITS; u++) {
            int want = all && allowed_unit(u);
            for (const char *q = p; !all && *q; ) { if (atoi(q) == u && *q >= '0' && *q <= '9') want = 1; const char *c = strchr(q, ','); if (!c) break; q = c + 1; }
            if (want) { if (!P.unit_lv[u]) P.nunits++; P.unit_lv[u] = g_units[u].max; P.unit_evo[u] = 1; }
        }
        recompute();
    }
    if (getenv("RS_GIVE")) {        // PC test: RS_GIVE="item:lv,item:lv,..." (item enum numbers; NUM_ITEMS+u = unit u), e.g. evolutions / combos
        const char *p = getenv("RS_GIVE");
        while (*p) {
            int it = atoi(p), lv = 1; const char *q = strchr(p, ':'), *e = strchr(p, ',');
            if (q && (!e || q < e)) lv = atoi(q + 1);
            for (int k = 0; k < lv; k++) { if (it < NUM_ITEMS) give_item(it); else if (it < NUM_ITEMS + NUM_UNITS) give_unit(it - NUM_ITEMS); }
            if (!e) break;
            p = e + 1;
        }
        P.hp = P.maxhp;
    }
    if (getenv("RS_EQTEST")) {      // PC screenshots: the longest names in every Equipment column (pause menu layout check)
        static const int it[6] = { I_INDRA, I_SLICER, I_MECHGUN, I_AGNI, I_FROSTCHAOS, I_BARANZ }, ev[6] = { 0, 1, 1, 0, 0, 0 };
        P.nslots = 6;
        for (int i = 0; i < 6; i++) P.slots[i] = (Slot){ it[i], MAX_LV, ev[i], 0.3f, 0, 0 };
        P.gear[GEAR_ARMOR] = (Slot){ I_SAMURAI, MAX_LV, 1, 0, 0, 0 }; P.gear[GEAR_BARRIER] = (Slot){ I_HARDSH, 6, 1, 0, 0, 0 };
        memset(P.unit_lv, 0, sizeof P.unit_lv); memset(P.unit_evo, 0, sizeof P.unit_evo);
        P.unit_lv[U_SWORDSAINT] = 5; P.unit_lv[U_DIVINE] = 5; P.unit_lv[U_TECHNIQUE] = 5; P.unit_evo[U_TECHNIQUE] = 1; P.unit_lv[U_MAG] = 3; P.nunits = 4;
        recompute(); P.hp = P.maxhp;
    }
    if (getenv("RS_SOLO")) {        // PC balance test: RS_SOLO="item:evo,..." = only these, Lv8 at that evolution (tools/combodps.sh)
        const char *p = getenv("RS_SOLO");
        P.nslots = 0; s_solo = 1; if (getenv("RS_ENHP")) s_solo_hp = (float)atof(getenv("RS_ENHP"));
        while (*p && *p != '-' && P.nslots < MAX_SLOTS) {   // "-" = no weapons at all (behaviour screenshots)
            int it = atoi(p), ev = 0, lv = MAX_LV; const char *q = strchr(p, ':'), *e = strchr(p, ',');
            if (q && (!e || q < e)) { ev = atoi(q + 1); const char *q2 = strchr(q + 1, ':'); if (q2 && (!e || q2 < e)) lv = CLAMP(atoi(q2 + 1), 1, MAX_LV); }   // item:evo[:lv]
            P.slots[P.nslots++] = (Slot){ it, lv, ev, 0.3f, 0, 0 };
            if (!e) break;
            p = e + 1;
        }
        recompute(); P.hp = P.maxhp;
    }
    if (getenv("RS_DUMMY")) s_dummy = 1;
    if (getenv("RS_PORTALTEST")) {   // PC test: boss portal placement from 3000 random open spots; prints how many land on bad floor
        int bad = 0, near = 0, n = 0; float px0 = P.x, py0 = P.y;
        for (int t = 0; t < 3000; t++) {
            P.x = px0 + rng_range(-1400, 1400); P.y = py0 + rng_range(-1400, 1400); P.fx = 0; P.fy = 1;
            if (walls_on() && map_wall_field(P.x, P.y, NULL, NULL) < 16) continue;
            n++;
            float a = rng_range(0, 2 * PI_F), x = P.x + cosf(a) * 100, y = P.y + sinf(a) * 100;
            push_out_of_view(&x, &y, PORTAL_VIEW_MARGIN); portal_place(&x, &y);
            if (!portal_spot_ok(x, y)) bad++;
            if (fabsf(x - P.x) < SCREEN_W / 2 + 40 && fabsf(y - P.y) < SCREEN_H / 2 + 20) near++;
        }
        printf("PORTALTEST area %d: %d spots, %d on bad floor, %d in view\n", s_cfg.area, n, bad, near); fflush(stdout);
        P.x = px0; P.y = py0;
    }
    if (getenv("RS_GRAPHTEST")) {   // PC test (0.9.8.3): the results graph after runs of these lengths, then exit
        static const int dur[] = { 200, 200, 1500, 2000, 2001, 5000 };   // the first ramps (100 + t damage/s), the others deal 100/s
        static const u8 ramp[RS_GRAPH] = { 91, 91, 99, 99, 108, 117, 117, 125, 134, 134, 143, 143, 151, 160, 160, 169,   // the ramp's points
                                         177, 177, 186, 186, 194, 203, 203, 212, 220, 220, 229, 229, 238, 246, 246, 255 };     // as 0.9.8.2 drew them
        int fails = 0; RunSummary u;
        for (int c = 0; c < 6; c++) {
            memset(s_dmg_step, 0, sizeof s_dmg_step); s_dmg_sec = 10;
            for (int i = 0; i < dur[c] * 2; i++) { float t = i * 0.5f + 0.25f; dmg_step_add(t, (c ? 100 : 100 + t) * 0.5f); }
            graph_build(&u, (float)dur[c]);
            int bad = 0; float lo = 1e9f, hi = 0;
            for (int k = 0; k < RS_GRAPH; k++) {
                float v = u.graph[k] * (float)u.graph_peak / 255; lo = MINF(lo, v); hi = MAXF(hi, v);
                bad += c ? v < 95 || v > 105 : u.graph[k] != ramp[k];
            }
            fails += bad > 0;
            printf("GRAPHTEST %s %d s%s: step %d s, points %.0f-%.0f, %d bad\n", bad ? "FAIL" : "PASS", dur[c], c ? "" : " ramp", s_dmg_sec, lo, hi, bad);
            if (!c) { printf("GRAPHTEST ramp peak %u points", (unsigned)u.graph_peak); for (int k = 0; k < RS_GRAPH; k++) printf(" %d,", u.graph[k]); printf("\n"); }
        }
        memset(s_dmg_step, 0, sizeof s_dmg_step); s_dmg_sec = 10;   // a jump far past the last step: joined as often as needed, nothing lost
        dmg_step_add(5, 100); dmg_step_add(9000, 100);
        float sum = 0; for (int b = 0; b < DMG_STEPS; b++) sum += s_dmg_step[b];
        int bad = s_dmg_sec != 80 || sum != 200 || s_dmg_step[0] != 100 || s_dmg_step[112] != 100; fails += bad;
        printf("GRAPHTEST %s jump to 9000 s: step %d s, total %.0f\n", bad ? "FAIL" : "PASS", s_dmg_sec, sum);
        printf("GRAPHTEST %s\n", fails ? "FAIL" : "PASS"); fflush(stdout); exit(fails ? 1 : 0);
    }
    if (getenv("RS_SPAWN")) {   // PC test: RS_SPAWN="type:count,..." (E_* ids) placed round you at the start
        const char *p = getenv("RS_SPAWN");
        while (*p) { int t = 0, c = 1, n = 0, n2 = 0; float r = 240; if (sscanf(p, "%d:%d%n", &t, &c, &n) < 2 || t < 0 || t >= NUM_ENEMIES) break;
            if (p[n] == ':' && sscanf(p + n + 1, "%f%n", &r, &n2) == 1) n += 1 + n2;   // optional :distance
            for (int k = 0; k < c; k++) { float a = rng_range(0, 2 * PI_F); enemy_spawn(t, P.x + cosf(a) * r, P.y + sinf(a) * r * 0.75f); }
            p += n; if (*p == ',') p++; }
    }
    if (getenv("RS_RINGTEST")) {    // PC test: what in_ring hits for r = 56 ({ you are dx, dy off its centre, hit })
        static const int pt[5][3] = { { 55, 0, 1 }, { 0, 35, 1 }, { 0, 37, 0 }, { 0, 55, 0 }, { 57, 0, 0 } };
        int bad = 0;
        for (int k = 0; k < 5; k++) {
            int hit = in_ring(P.x - pt[k][0], P.y - pt[k][1], 56); if (hit != pt[k][2]) bad++;
            printf("RINGTEST %s (%d, %d) %s\n", hit == pt[k][2] ? "PASS" : "FAIL", pt[k][0], pt[k][1], hit ? "hit" : "miss");
        }
        printf("RINGTEST %s\n", bad ? "FAIL" : "PASS"); fflush(stdout);
    }
    if (getenv("RS_NUMSTAT") && atoi(getenv("RS_NUMSTAT")) == 2) num_test();
    if (getenv("RS_NEUTRAL")) { s_neutral = 1; recompute(); }
    if (getenv("RS_LEAPSTAT")) s_leapstat = 1;
    if (getenv("RS_RUNNERTEST")) { s_runtest = atoi(getenv("RS_RUNNERTEST")); atexit(runner_test_report); P.nslots = 0; }
    if (getenv("RS_APPROACH")) {    // PC balance test: RS_APPROACH=foes per second walking in (RS_CROWD_TYPE, RS_CROWD_HP as RS_CROWD)
        s_appr_on = 1; s_appr_rate = (float)atof(getenv("RS_APPROACH"));
        if (getenv("RS_CROWD_TYPE")) s_crowd_type = atoi(getenv("RS_CROWD_TYPE"));
        if (getenv("RS_CROWD_HP")) s_crowd_hp = (float)atof(getenv("RS_CROWD_HP"));
    }
    if (getenv("RS_CROWD")) {       // PC balance test: RS_CROWD=n foes kept around you (RS_CROWD_TYPE enemy id, RS_CROWD_HP fixed HP, RS_CROWD_R0/R1 ring)
        s_crowd_n = atoi(getenv("RS_CROWD"));
        if (getenv("RS_CROWD_TYPE")) s_crowd_type = atoi(getenv("RS_CROWD_TYPE"));
        if (getenv("RS_CROWD_HP")) s_crowd_hp = (float)atof(getenv("RS_CROWD_HP"));
        if (getenv("RS_CROWD_R0")) s_crowd_r0 = (float)atof(getenv("RS_CROWD_R0"));
        if (getenv("RS_CROWD_R1")) s_crowd_r1 = (float)atof(getenv("RS_CROWD_R1"));
        if (getenv("RS_CROWD_PB")) { s_crowd_pb = atoi(getenv("RS_CROWD_PB")); s_crowd_pb_every = getenv("RS_CROWD_PB_EVERY") ? (float)atof(getenv("RS_CROWD_PB_EVERY")) : 5; }
    }
    if (getenv("RS_MAXED")) {       // PC test: take level-up offers until nothing is left (level-ups then give meseta + HP, no menu)
        for (int k = 0; k < 500 && make_choices() > 0; k++) apply_choice(s_choices[0]);
        P.hp = P.maxhp * 0.5f;
        printf("RS_MAXED: %d slots, %d units, nothing left to offer\n", P.nslots, P.nunits);
    }
    if (getenv("RS_RECIPETEST")) {   // PC test: make every ready recipe, again and again, printing each (evolve -> combo -> fusion chains)
        int rl[MAX_RECIPES], n, guard = 0;
        if (getenv("RS_ALLUNITS")) for (int u = 0; u < NUM_BASE_UNITS; u++) if (allowed_unit(u) && !P.unit_lv[u]) { P.unit_lv[u] = g_units[u].max; P.nunits++; }
        while ((n = ready_recipes(rl, MAX_RECIPES)) > 0 && guard++ < 64) {
            const Recipe *r = &g_recipes[rl[0]];
            apply_recipe(r);
            printf("RECIPE %-6s %-24s slots %d units %d gear %d/%d hp %.0f armor %.1f\n", recipe_tag(r), recipe_result_name(r), P.nslots, P.nunits,
                   P.gear[0].id, P.gear[1].id, P.maxhp, P.armor);
        }
        for (int i = 0; i < P.nslots; i++) printf("  slot %s lv%d evo%d\n", g_items[P.slots[i].id].name, P.slots[i].lv, P.slots[i].evo);
        for (int u = 0; u < NUM_UNITS; u++) if (P.unit_lv[u]) printf("  unit %s\n", unit_name_lv(u, P.unit_lv[u], P.unit_evo[u]));
    }
    if (getenv("RS_HP")) P.hp = P.maxhp * (float)atof(getenv("RS_HP"));   // PC test: start at this HP fraction (low-HP pulse)
    if (getenv("RS_TRAPTEST") && c->android) {   // PC test: all three traps at Lv3 (2 mines a throw)
        for (int it = I_DTRAP; it <= I_CTRAP; it++) for (int k = 0; k < 3; k++) give_item(it);
    }
    if (getenv("RS_T0")) {          // PC test: start the clock at RS_T0 seconds (e.g. 893 = boss soon), Lv30
        s_time = (float)atof(getenv("RS_T0"));
        const AreaDef *a = &g_areas[s_cfg.area];
        (void)a; while (s_next_event < run_nevents() && run_event(s_next_event)->t < s_time) s_next_event++;
        s_pending_levels = 29;
    }
    if (getenv("RS_ENDLESS_NOW")) {   // PC test: start straight in endless at 16:00, boss counted beaten, 29 level-ups to pick (tools: endless logs)
        s_time = run_portal_time() + 60; s_boss_spawned = 1; s_boss_beaten = 1; s_beaten_t = s_time; s_beaten_a = s_anim;
        s_next_event = run_nevents(); s_pending_levels = 29;
        s_ret_x = P.x; s_ret_y = P.y; arena_exit();
    }
    static int s_runs_started; s_runs_started++;
    if (getenv("RS_ARENA") && !(getenv("RS_ARENA_ONCE") && s_runs_started > 1)) {     // PC test (RS_ARENA_ONCE: the first run only): start at 15:00 standing in the boss portal (RS_BOSSHP=f scales the boss's HP)
        s_time = run_portal_time(); s_boss_spawned = 1;
        const AreaDef *a = &g_areas[s_cfg.area];
        (void)a; s_next_event = run_nevents();
        s_portal = PORTAL_BOSS; s_portal_t = 5; s_portal_x = P.x; s_portal_y = P.y;
        if (s_cfg.area == AREA_MINE || s_cfg.area == AREA_RUINS) arena_enter();   // test only: straight in (the walls can keep the bot off the portal)
    }
#endif
#ifdef CFG_TEST_AREA   // (as RS_ARENA) 15:00, standing in the boss portal / straight into the room
    s_time = run_portal_time(); s_boss_spawned = 1; s_next_event = run_nevents();
    s_portal = PORTAL_BOSS; s_portal_t = 5; s_portal_x = P.x; s_portal_y = P.y;
    if (s_cfg.area == AREA_MINE || s_cfg.area == AREA_RUINS) arena_enter();
#endif
#ifdef CFG_TEST_T0   // Xbox GPU perf ISOs only (XDEFS="... -DCFG_TEST_T0=780"): as RS_T0 (late, crowded, Lv30) + no damage
    s_time = CFG_TEST_T0;
    { while (s_next_event < run_nevents() && run_event(s_next_event)->t < s_time) s_next_event++; }
    s_pending_levels = 29;
#endif
}

const RunResult *game_result(void) { return &s_res; }

// ---- the damage breakdown tree (0.9.31): one lineage per final weapon / gear, most damage first, then the Photon Blast
static RunNode s_tn[RS_NODES]; static int s_ntn;
static int stage_top(int it) { for (int s = 2; s >= 0; s--) if (s_stage_t[it][s] >= 0) return s; return -1; }
static void tree_stage(int it, int st, int depth)   // item it at stage st, then what it was made from
{
    if (s_ntn >= RS_NODES || depth > 6) return;
    float t0 = s_stage_t[it][st], t1 = st < 2 && s_stage_t[it][st + 1] >= 0 ? s_stage_t[it][st + 1] : s_item_gone[it] >= 0 ? s_item_gone[it] : s_time;
    s_tn[s_ntn++] = (RunNode){ (u8)it, (u8)st, (u8)depth, 0, (u16)MINF(MAXF(t0, 0), 65535), (u16)MINF(MAXF(t1 - t0, 0), 65535),
                               (u32)MINF(s_stage_dmg[it][st], 4.0e9f), (u16)MINF(s_stage_kills[it][st], 65535), 0 };
    if (st > 0 && s_stage_t[it][st - 1] >= 0) { tree_stage(it, st - 1, depth + 1); return; }   // evolved from the stage before
    if (st == 1 && item_is_combo(it))   // a combo / set: its two parts
        for (int k = 0; k < g_nrecipes; k++) {
            const Recipe *r = &g_recipes[k];
            if (r->type != RC_COMBO || r->result != it) continue;
            int pa[2] = { r->a, r->b };
            for (int j = 0; j < 2; j++) if (pa[j] >= 0 && pa[j] < NUM_ITEMS && stage_top(pa[j]) >= 0) tree_stage(pa[j], stage_top(pa[j]), depth + 1);
            break;
        }
}
static void build_detail(RunDetail *d)
{
    memset(d, 0, sizeof *d);
    static RunNode tmp[RS_SLOTS][RS_NODES]; int tn[RS_SLOTS], nt = 0; u32 tot[RS_SLOTS];
    int ids[RS_SLOTS], nid = 0;
    for (int i = 0; i < P.nslots && nid < RS_SLOTS; i++) ids[nid++] = P.slots[i].id;
    for (int g = 0; g < 2 && nid < RS_SLOTS; g++) if (P.gear[g].id >= 0) ids[nid++] = P.gear[g].id;
    for (int k = 0; k < nid; k++) {
        int it = ids[k], top = it >= 0 && it < NUM_ITEMS ? stage_top(it) : -1;
        if (top < 0 || it == I_RESTA) continue;
        s_ntn = 0; tree_stage(it, top, 1);
        double sum = 0; u32 kills = 0; float got = 1e9f;
        for (int j = 0; j < s_ntn; j++) { sum += s_tn[j].dmg; kills += s_tn[j].kills; if (s_tn[j].got < got) got = s_tn[j].got; }
        if (sum <= 0 && is_gear_kind(g_items[it].kind)) continue;   // armor / barrier that dealt nothing
        RunNode *o = tmp[nt]; int n = 0;
        if (s_ntn > 1) {   // a lineage: a total row on top, the stages under it
            o[n++] = (RunNode){ (u8)it, (u8)top, 0, RN_TOTAL, (u16)MINF(got, 65535), (u16)MINF(MAXF(s_time - got, 0), 65535),
                                (u32)MINF(sum, 4.0e9), (u16)MINF(kills, 65535), 0 };
            for (int j = 0; j < s_ntn && n < RS_NODES; j++) o[n++] = s_tn[j];
        } else { o[n] = s_tn[0]; o[n].depth = 0; n++; }
        tn[nt] = n; tot[nt] = (u32)MINF(sum, 4.0e9); nt++;
    }
    for (int done = 0; done < nt; done++) {   // most damage first
        int best = -1; for (int k = 0; k < nt; k++) if (tn[k] >= 0 && (best < 0 || tot[k] > tot[best])) best = k;
        if (best < 0) break;
        for (int j = 0; j < tn[best] && d->nnode < RS_NODES; j++) d->node[d->nnode++] = tmp[best][j];
        tn[best] = -1;
    }
    if ((s_pb_dmg > 0 || s_pb_cast_n) && d->nnode < RS_NODES)
        d->node[d->nnode++] = (RunNode){ (u8)(P.mag_pb >= 0 ? P.mag_pb : 255), 0, 0, RN_PB, 0, (u16)MINF(s_time, 65535),
                                         (u32)MINF(s_pb_dmg, 4.0e9f), (u16)MINF(s_pb_kills, 65535), (u16)MINF(s_pb_cast_n, 65535) };
    for (int i = 0; i < d->nnode; i++) {   // tree lines: last child of its parent
        int last = 1;
        for (int j = i + 1; j < d->nnode && d->node[j].depth >= d->node[i].depth; j++) if (d->node[j].depth == d->node[i].depth) { last = 0; break; }
        if (last) d->node[i].flags |= RN_LAST;
    }
    for (int i = 0; i < s_npick; i++) d->pick[i] = s_picks[i];
    d->npick = (u8)s_npick; d->ok = 1;
}

static void finish(int cleared)
{
    cleared |= s_boss_beaten;     // after the boss, dying or ending the run (endless) still counts as a clear
    s_res.cleared = cleared; s_res.quit = s_state == ST_PAUSE && !cleared; s_res.level = P.level; s_res.kills = s_kills; s_res.meseta = s_meseta;
    s_res.time = s_time; s_res.cls = s_cfg.cls; s_res.diff = s_cfg.diff;
    s_res.nslots = P.nslots;
    for (int i = 0; i < P.nslots; i++) { const Slot *sl = &P.slots[i]; s_res.slot_item[i] = sl->id; s_res.slot_lv[i] = sl->lv; s_res.slot_evo[i] = sl->evo; s_res.slot_dmg[i] = (u32)s_item_dmg[sl->id]; }
    for (int g = 0; g < 2; g++) if (P.gear[g].id >= 0) {   // barrier / armor after the weapons
        const Slot *sl = &P.gear[g]; int i = s_res.nslots++;
        s_res.slot_item[i] = sl->id; s_res.slot_lv[i] = sl->lv; s_res.slot_evo[i] = sl->evo; s_res.slot_dmg[i] = (u32)s_item_dmg[sl->id];
    }
    s_res.pb_dmg = (u32)s_pb_dmg;
    {   double tot = s_pb_dmg;   // character records (menus.c): what each item dealt itself + the run total
        for (int i = 0; i < NUM_ITEMS; i++) { s_res.item_raw[i] = (u32)MINF(s_item_raw[i], 4.0e9f); tot += s_item_raw[i]; }
        s_res.dmg_total = tot > 4.0e9 ? 4000000000u : (u32)tot; }
    s_res.mag = P.mag; s_res.mag_exp = s_mag_exp; s_res.cell = s_cell_found;
    {   // run summary (results screen tabs + Records > Run History)
        RunSummary *u = &s_res.sum;
        memset(u, 0, sizeof *u);
        u->cls = (u8)s_cfg.cls; u->area = (u8)s_cfg.area; u->diff = (u8)s_cfg.diff;
        u->result = cleared ? RUN_CLEARED : s_res.quit ? RUN_QUIT : RUN_DIED;
        u->level = (u8)MINF(P.level, 255); u->mag = (u8)P.mag; u->pb = (u8)(P.mag_pb + 1);
        u->died = (u8)s_died; u->death_enemy = s_died && s_kill_enemy >= 0 ? (u8)(s_kill_enemy + 1) : 0; u->death_kind = (u8)s_kill_kind;
        u->time = (u16)MINF(s_time, 65535); u->boss_time = s_boss_beaten ? (u16)MAXF(1, MINF(s_beaten_t, 65535)) : 0;
        u->kills = (u32)s_kills; u->meseta = s_meseta; u->dmg_total = s_res.dmg_total;
        u->dmg_taken = (u32)s_dmg_taken; u->healed = (u32)s_healed; u->best_hit = (u32)MINF(s_best_hit, 4.0e9f); u->best_hit_item = (u8)s_best_hit_item;
        u->distance = (u32)(s_dist / 32);
        u->nslots = (u8)MINF(s_res.nslots, RS_SLOTS);
        for (int i = 0; i < u->nslots; i++) {
            int it = s_res.slot_item[i];
            u->slot_item[i] = (u8)it; u->slot_lv[i] = (u8)s_res.slot_lv[i]; u->slot_evo[i] = (u8)s_res.slot_evo[i];
            u->slot_got[i] = (u16)MAXF(0, s_item_got[it]); u->slot_dmg[i] = s_res.slot_dmg[i]; u->slot_kills[i] = s_item_kills[it];
        }
        u->pb_dmg = s_res.pb_dmg; u->pb_kills = (u16)MINF(s_pb_kills, 65535); u->pb_casts = (u16)MINF(s_pb_cast_n, 65535);
        u->redboxes = (u16)MINF(s_redbox_n, 65535); u->bosses = (u16)MINF(s_boss_n, 65535); u->crits = s_crit_n;
        graph_build(u, s_time);
        for (int i = 0; i < NUM_ITEMS; i++) { s_res.item_kills[i] = s_item_kraw[i]; s_res.item_evo[i] = s_item_evo_n[i]; s_res.item_held[i] = s_item_got[i] >= 0; }
        s_res.nlv = s_nlv; memcpy(s_res.lv_time, s_lv_time, sizeof s_lv_time);
        build_detail(&s_res.det);
    }
    s_res.new_recipes = s_book_mark ? book_revealed_count() - s_book_rev0 : 0;
    if (s_res.new_recipes > 0) g_save.book_new = 1;
#ifndef NXDK
    if (g_autoplay) { printf("run over: %s, %s at %d:%02d, Lv%d, %d kills, %u meseta, %d crates%s, MAG +%u EXP%s%s\n", g_classes[s_cfg.cls].name, cleared ? "CLEARED" : "died", (int)s_time / 60, (int)s_time % 60, P.level, s_kills, (unsigned)s_meseta, s_crates, s_cell_dropped ? " (MAG cell)" : "", (unsigned)s_mag_exp, cleared ? "" : ", killed by ", cleared ? "" : s_hurt_by);
    if (g_autoplay && getenv("RS_SIGLOG")) printf("sig: %s secid %s (as %s) triggers %d sum %.2f yb %d/%d/%d\n", g_classes[s_cfg.cls].name, g_secids[s_cfg.secid].name, g_secids[sid()].name, s_sig_n, s_sig_sum, s_yb_lean[0], s_yb_lean[1], s_yb_lean[2]);
#ifdef RS_BENCH   // RS_BAL: one summary per run, then quit (tools/sweep.js)
    if (getenv("RS_BAL")) { int ne=0,nc=0,nh=0; float tot=0,top=0; for(int i=0;i<P.nslots;i++){int id=P.slots[i].id; if(item_is_combo(id)) nc++; else if(P.slots[i].evo) ne++;}
        for(int i=0;i<NUM_ITEMS;i++){tot+=s_item_raw[i]; if(s_item_raw[i]>top)top=s_item_raw[i];} for(int u=0;u<NUM_UNITS;u++) if(P.unit_evo[u]) nh++;
        printf("BAL evo %d combo %d heav %d top %.2f taken %.0f healed %.0f boss_reached %d\n",ne,nc,nh,tot>0?top/tot:0,s_dmg_taken,s_healed,s_boss_spawned);
        for(int i=0;i<NUM_ITEMS;i++) if(s_item_raw[i]>0) printf("ITEM %s|%d|%.0f|%.0f|%.0f\n",g_items[i].name,s_item_stage[i],s_item_raw[i],s_item_got[i],s_item_gone[i]);
        fflush(stdout); exit(0); }
#endif
    if (g_autoplay && !cleared) { char why[96]; death_text(why, sizeof why); printf("death text: %s\n", why); }
        if (getenv("RS_LOADOUT")) {   // PC balance check: what the run ended with
            for (int i = 0; i < s_res.nslots; i++) printf("  %s Lv%d%s %u dmg\n", g_items[s_res.slot_item[i]].name, s_res.slot_lv[i], s_res.slot_evo[i] ? " EVO" : "", (unsigned)s_res.slot_dmg[i]);
            for (int u = 0; u < NUM_UNITS; u++) if (P.unit_lv[u]) printf("  unit %s %d\n", g_units[u].name, P.unit_lv[u]);
            printf("  hp %.0f armor %.0f\n", P.maxhp, P.armor);
        }
        fflush(stdout); }
#endif
}

// ------------------------------------------------------------------ De Rol Le (the Cave's boss, user 2026-12-11)
// He swims beside the raft (always hittable). Attacking, he keeps off the raft's edge, so only guns, techniques
// and long reach find him; between rounds he idles right next to the raft for 3-5 s (melee time), then dives
// and comes up on the other side. Attacks after PSO's (decomp boss2): beam lanes across the raft, photon bullet
// fans, mines that float over the deck, debris from the ceiling. Below half HP his rounds are longer and faster.
static Hazard *hz_add(int kind, float x, float y, float warn, float fire, float dmg)
{
    for (int k = 0; k < MAX_HAZ; k++) if (!s_hz[k].alive) { s_hz[k] = (Hazard){ kind, 1, x, y, 0, warn, fire, dmg }; return &s_hz[k]; }
    return NULL;
}
#define DRL_FAR 272    // attacking: off the raft's edge, his 138 px sprite (fins) inside the water (edge 350; was 330 = 49 px into the wall, user 2026-12-15)
#define DRL_NEAR 235   // idling: right next to it (his body just clear of the deck, in reach of a melee swing from the edge)
static void derolle_shot(const Enemy *e, float ang, float spd, float dmg)
{
    for (int k = 0; k < MAX_ESHOTS; k++) if (!s_es[k].alive) {
        s_es[k] = (EShot){ e->x, e->y - 120, cosf(ang) * spd, sinf(ang) * spd, 4, dmg, 9, 1, e->type }; return;
    }
}
static void derolle_update(Enemy *e, float dt)
{
    int p2 = e->hp < e->maxhp * CFG_BOSS_ENRAGE_HP;
    static int last_pick = -1;   // 0.9.32: no attack twice in a row
    float side = e->tx == 0 ? -1 : e->tx;   // tx: which side of the raft (-1 west, +1 east)
    e->tx = side;
    e->t2 += dt;
    float gx = s_arena_cx + side * DRL_FAR, gy = s_arena_cy + sinf(e->t * 0.7f) * 50, spd = 300;
    switch (e->state) {
    case 0:   // swimming into the attack lane
        if (fabsf(e->x - gx) + fabsf(e->y - gy) < 30) { e->state = 1; e->t2 = 0; e->ty = 0; }
        break;
    case 1: { // attacking: a new attack every CFG_DRL_ATK_CD s (CFG_DRL_ATK_CD2 at half HP), rounds of 7 s (9 s)
        float every = p2 ? CFG_DRL_ATK_CD2 : CFG_DRL_ATK_CD;   // 0.9.32 (was 1.1 / 0.8)
        if (e->t2 - e->ty >= every) {
            e->ty = e->t2;
            int pick = rng_int(p2 ? 5 : 4);
            if (pick == last_pick || (pick | last_pick) == 4) pick = rng_int(p2 ? 5 : 4);   // re-roll a repeat once (0 and 4 are both beams)
            last_pick = pick;
            float aim = atan2f(P.y - (e->y - 120), P.x - e->x);
            if (pick == 0 || pick == 4) {   // beam lane(s) across the raft at your height (two at half HP)
                hz_add(HZ_BEAM, side, P.y, 0.7f, 0.35f, e->dmg * CFG_ATK_DRL_BEAM);
                if (p2) hz_add(HZ_BEAM, side, P.y + (P.y < s_arena_cy ? 70 : -70), 0.9f, 0.35f, e->dmg * CFG_ATK_DRL_BEAM);
                audio_sfx_ex(SFX_WARNING, 90, 1.6f, 0);
            } else if (pick == 1) {   // photon bullet fan
                int n = p2 ? 7 : 5;
                for (int k = 0; k < n; k++) derolle_shot(e, aim + (k - (n - 1) * 0.5f) * 0.14f, CFG_DRL_SHOT_SPD, e->dmg * CFG_ATK_DRL_BULLET);
                audio_sfx_ex(SFX_ZAP, 120, 0.8f, 0);
            } else if (pick == 2) {   // mines onto the deck
                for (int k = 0; k < (p2 ? 4 : 3); k++)
                    for (int j = 0; j < MAX_ESHOTS; j++) if (!s_es[j].alive) {
                        float mx = s_arena_cx + rng_range(-RAFT_HOLD_X + 10, RAFT_HOLD_X - 10), my = s_arena_cy + rng_range(-RAFT_HOLD_TOP + 10, RAFT_HOLD_BOT - 10) - 14;
                        s_es[j] = (EShot){ mx, my, 0, 0, 6, e->dmg * CFG_ATK_DRL_MINE, 9, 1, e->type, ES_BALL, is_ult() ? -1.0f : 0, e->dmg * CFG_ATK_DRL_MINE_BURST };   // turn -1: an Ultimate drifting mine
                        Fx *f = fx_add(FX_RING, mx, my, 0.3f, RGB(255, 140, 220)); if (f) f->r = 16;
                        break;
                    }
            } else {   // debris from the ceiling: shadows grow, then it lands
                for (int k = 0; k < (p2 ? 5 : 3); k++) {
                    float jx = k == 0 ? P.x : s_arena_cx + rng_range(-RAFT_HOLD_X, RAFT_HOLD_X), jy = k == 0 ? P.y : s_arena_cy + rng_range(-RAFT_HOLD_TOP, RAFT_HOLD_BOT);
                    hz_add(HZ_JUNK, jx, jy, 0.9f + k * 0.15f, 0.15f, e->dmg * CFG_ATK_DRL_DEBRIS);
                }
            }
        }
        // ty = how long he idles (NOT e->t: that is the enemy's running clock, it would keep pace with t2 and he never left)
        if (e->t2 > (p2 ? 9 : 7)) { e->state = 2; e->t2 = 0; e->ty = rng_range(CFG_DRL_IDLE_MIN, CFG_DRL_IDLE_MAX); }
        break; }
    case 2:   // idling close (3-5 s): your turn
        gx = s_arena_cx + side * DRL_NEAR; spd = 160;
        if (e->t2 > e->ty) {
            e->state = is_ult() ? 4 : 3; e->t2 = 0;
            if (e->state == 4) {   // Ultimate: the crash lane across the deck at his height, he arcs over it
                hz_add(HZ_LEAP, side, e->y, CFG_DRL_LEAP_TELL, 0.3f, e->dmg * CFG_ATK_DRL_LEAP);
                audio_sfx_ex(SFX_WARNING, 80, 1.2f, 0);
                if (g_autoplay) { printf("DRL LEAP at %.1f s\n", s_time); fflush(stdout); }
            }
        }
        break;
    case 4: { // Ultimate leap: across the raft in CFG_DRL_LEAP_TELL s (drawn lifted, enemy_pose), lands on the far side
        float p = MINF(1.0f, e->t2 / CFG_DRL_LEAP_TELL);
        e->x = s_arena_cx + side * DRL_NEAR * (1 - 2 * p); gx = e->x; gy = e->y; spd = 0;
        if (p >= 1) { e->tx = -side; e->x = s_arena_cx - side * DRL_FAR; e->state = 0; e->t2 = 0; s_shake = MAXF(s_shake, 0.25f); }
        break; }
    case 3:   // dives back and comes up on the other side
        if (e->t2 <= dt && g_autoplay) { printf("DRL DIVE at %.1f s\n", s_time); fflush(stdout); }
        gx = s_arena_cx + side * DRL_NEAR; gy = s_arena_cy + 560; spd = 420;
        if (e->y > s_arena_cy + 520) { e->tx = -side; e->x = s_arena_cx - side * DRL_FAR; e->state = 0; e->t2 = 0; }
        break;
    }
    float mx = gx - e->x, my = gy - e->y, ml = sqrtf(mx * mx + my * my);
    if (ml > 1) { float st = MINF(ml, spd * dt); e->x += mx / ml * st; e->y += my / ml * st; }
    e->anim += dt * (e->state == 2 ? 3 : 6);
}
static void hazards_update(float dt)
{
    for (int k = 0; k < MAX_HAZ; k++) {
        Hazard *h = &s_hz[k];
        if (!h->alive) continue;
        float t0 = h->t; h->t += dt;
        if (h->t < h->warn) continue;
        if (t0 < h->warn) {   // goes off
            if (h->kind == HZ_JUNK) {
                s_shake = MAXF(s_shake, 0.15f); audio_sfx_ex(SFX_BLAST, 100, 1.2f, 0);
                s_part_foe = 1;   // impact: rock shards, hot sparks and a flash (no dust: no smoke in attacks)
                part_burst(PT_SHARD, h->x, h->y, 16, RGB(120, 115, 100), 10, 60, 160, 80, 220, 0.6f, 3, 700);
                part_burst(PT_SPARK, h->x, h->y, 6, RGB(255, 200, 110), 10, 120, 260, 60, 200, 0.3f, 1, 600);
                Part *g = part_add(PT_GLOW, h->x, h->y, 4, RGB(255, 190, 110), 0.18f, 34); (void)g;
                s_part_foe = 0;
                if (in_ring(h->x, h->y, R_ROCK)) { s_hurt_by = "debris"; s_hurt_enemy = g_areas[s_cfg.area].boss; s_hurt_kind = DK_SLAM; hurt(h->dmg); }
            } else if (h->kind == HZ_FIRE) {   // a Dragon fireball lands: flames, embers, a flash
                s_shake = MAXF(s_shake, 0.12f); audio_sfx_ex(SFX_BLAST, 90, 1.1f, 0);
                s_part_foe = 1;
                part_burst(PT_SPARK, h->x, h->y, 14, RGB(255, 170, 60), 14, 80, 240, 60, 220, 0.45f, 2, 500);
                part_burst(PT_GLOW, h->x, h->y, 18, RGB(255, 110, 40), 8, 20, 90, 30, 140, 0.4f, 7, 80);
                part_add(PT_GLOW, h->x, h->y, 4, RGB(255, 220, 140), 0.2f, 40);
                s_part_foe = 0;
                if (in_ring(h->x, h->y, R_ROCK)) { s_hurt_by = "dragon fire"; s_hurt_enemy = E_DRAGON; s_hurt_kind = DK_SHOT; hurt(h->dmg); }
            } else if (h->kind == HZ_DARK) {   // Dark Falz's shadow bursts: a dark flash, motes flung out
                s_shake = MAXF(s_shake, 0.15f); audio_sfx_ex(SFX_BLAST, 110, 0.75f, 0);
                s_part_foe = 1;
                part_burst(PT_GLOW, h->x, h->y, h->r * 0.6f, RGB(150, 60, 200), 14, 40, 160, 30, 160, 0.5f, 8, 60);
                part_burst(PT_SPARK, h->x, h->y, h->r * 0.5f, RGB(230, 180, 255), 8, 100, 260, 60, 200, 0.3f, 1, 400);
                s_part_foe = 0;
                Fx *f = fx_add(FX_SLAM, h->x, h->y, 0.35f, RGB(190, 110, 255)); if (f) f->r = h->r;
                if (in_ring(h->x, h->y, h->r)) { s_hurt_by = "darkness"; s_hurt_enemy = E_DARK_FALZ; s_hurt_kind = DK_SLAM; hurt(h->dmg); }
            } else if (h->kind != HZ_FROST) audio_sfx_ex(SFX_BLAST, 130, h->kind == HZ_LASER ? 1.0f : 0.7f, 0);
        }
        if (h->kind == HZ_LEAP && t0 < h->warn + 0.05f && fabsf(P.y - h->y) < 28 && P.invuln <= 0) { s_hurt_by = "crash"; s_hurt_enemy = E_DEROLLE; s_hurt_kind = DK_SLAM; hurt(h->dmg); }
        if (h->kind == HZ_BEAM && fabsf(P.y - h->y) < 16 && P.invuln <= 0) { s_hurt_by = "beam"; s_hurt_enemy = E_DEROLLE; s_hurt_kind = DK_BEAM; hurt(h->dmg); }
        if (h->kind == HZ_LASER && P.invuln <= 0 && fabsf((P.x - h->x) * -sinf(h->a) + (P.y - 14 - h->y) * cosf(h->a)) < 14) {   // across the line, any length
            s_hurt_by = "laser"; s_hurt_enemy = E_VOLOPT; s_hurt_kind = DK_BEAM; hurt(h->dmg);
        }
        if (h->kind == HZ_FROST && in_ring(h->x, h->y, h->r)) P.chill_t = MAXF(P.chill_t, 0.25f);   // inside: chilled (no damage)
        if (h->kind == HZ_FROST && g_autoplay && t0 < h->warn && h->t >= h->warn) { printf("FROST PATCH at %.0f,%.0f\n", h->x, h->y); fflush(stdout); }
        if (h->kind == HZ_FROST && g_autoplay && h->t >= h->warn + h->fire) { printf("FROST PATCH over after %.2f s\n", h->t - h->warn); fflush(stdout); }
        if (h->t >= h->warn + h->fire) h->alive = 0;
    }
}
// a falling rock (user 2026-12-18: the 3 stacked circles read as a ball): an irregular 8-sided chunk from seed,
// tumbling by spin, each facet shaded by which way it faces (light from the upper left), dark rim, a few glints
static void draw_rock(int cx, int cy, int r, u32 seed, float spin, u32 base)
{
    float vx[8], vy[8];
    for (int i = 0; i < 8; i++) {
        u32 hh = (seed + i * 0x9E3779B9u) * 2246822519u; hh ^= hh >> 15;
        float a = spin + i * (2 * PI_F / 8) + ((hh & 255) / 255.0f - 0.5f) * 0.45f, rr = r * (0.72f + ((hh >> 8) & 255) / 255.0f * 0.4f);
        vx[i] = cx + cosf(a) * rr; vy[i] = cy + sinf(a) * rr * 0.85f;
    }
    float ox = cx - r * 0.22f, oy = cy - r * 0.25f;   // the top facet sits up-left of the middle
    for (int i = 0; i < 8; i++) {   // dark rim: the outline pushed out a pixel
        int j = (i + 1) & 7;
        gfx_tri(cx, cy, cx + (vx[i] - cx) * 1.12f, cy + (vy[i] - cy) * 1.12f, cx + (vx[j] - cx) * 1.12f, cy + (vy[j] - cy) * 1.12f, gfx_col_scale(base, 50));
    }
    for (int i = 0; i < 8; i++) {
        int j = (i + 1) & 7;
        float mx = (vx[i] + vx[j]) * 0.5f - cx, my = (vy[i] + vy[j]) * 0.5f - cy, ml = sqrtf(mx * mx + my * my) + 0.01f;
        float lit = (-mx * 0.6f - my * 0.8f) / ml;   // -1 .. 1
        int k = (int)(150 + 100 * lit);   // gfx_col_scale clamps at 256: base = the lit colour
        gfx_tri(ox, oy, vx[i], vy[i], vx[j], vy[j], gfx_col_scale(base, k));
    }
    // the top facet + a crack, then glints on the lit edge
    gfx_tri(ox, oy, ox + (vx[4] - ox) * 0.35f, oy + (vy[4] - oy) * 0.35f, ox + (vx[6] - ox) * 0.4f, oy + (vy[6] - oy) * 0.4f, gfx_col_scale(base, 250));
    gfx_line((int)ox, (int)oy, (int)(ox + (vx[1] - ox) * 0.7f), (int)(oy + (vy[1] - oy) * 0.7f), gfx_col_scale(base, 80));
    gfx_rect((int)(ox - 1), (int)(oy - 1), 2, 2, RGB(225, 215, 195));
}
static void hazards_draw(int over)
{
    int pcx = (int)s_arena_cx - s_cam_x;
    for (int k = 0; k < MAX_HAZ; k++) {
        const Hazard *h = &s_hz[k];
        if (!h->alive) continue;
        int sy = (int)h->y - s_cam_y, sx = (int)h->x - s_cam_x;
        float w = MINF(1, h->t / h->warn);
        if (h->kind == HZ_LASER) {   // Vol Opt's security laser: a line across the whole view through (x, y)
            float ca = cosf(h->a), sa = sinf(h->a), L = 900;
            float x0 = sx - ca * L, y0 = sy - 14 - sa * L, x1 = sx + ca * L, y1 = sy - 14 + sa * L;
            if (h->t < h->warn) { if (!over) {
                int on = w < 0.7f || ((int)(h->t * 20) & 1);
                gfx_beam(x0, y0, x1, y1, 2 + 9 * w * w, gfx_col_scale(RGB(220, 30, 30), (int)(50 + 120 * w)));
                if (on) gfx_beam(x0, y0, x1, y1, 1.0f, RGB(255, 140, 120));
            } } else if (over) {
                float wob = 1 + 0.12f * sinf(s_anim * 40 + k);
                gfx_beam(x0, y0, x1, y1, 15 * wob, RGB(200, 30, 25));
                gfx_beam(x0, y0, x1, y1, 7 * wob, RGB(255, 120, 90));
                gfx_beam(x0, y0, x1, y1, 2.5f, RGB(255, 255, 255));
            }
            continue;
        }
        if (h->kind == HZ_DARK) {   // Falz's shadow: a dark pool grows to the blast size, a violet ring closes in on its edge
            if (!over && h->t < h->warn) {
                int rx = (int)(h->r * (0.3f + 0.7f * w));
                gfx_ellipse_blend(sx, sy, rx, (int)(rx * VO_CP), RGB(30, 0, 50), (int)(70 + 110 * w));
                u32 rc = w > 0.7f && ((int)(h->t * 16) & 1) ? RGB(255, 120, 255) : gfx_col_scale(RGB(180, 90, 255), (int)(110 + 146 * w));
                gfx_glow_ring(sx, sy, (int)h->r, 2, RING_SQ, RGB(170, 80, 240));
                gfx_glow_ring(sx, sy, (int)(h->r * (1.6f - 0.6f * w)), 2, RING_SQ, rc);
            } else if (over && h->t >= h->warn) gfx_glow(sx, sy - 10, (int)(h->r * 0.9f), RGB(170, 80, 255));
            continue;
        }
        if (h->kind == HZ_LEAP) {   // Dal Ra Lie's shadow lane across the raft: darkens as he comes down, a flash on the crash
            int x0 = pcx - 350, x1 = pcx + 350;
            if (!over && h->t < h->warn) {
                gfx_beam((float)x0, (float)sy, (float)x1, (float)sy, 8 + 40 * w, RGB(0, 0, 0));
                if (w > 0.6f && ((int)(h->t * 16) & 1)) gfx_beam((float)x0, (float)sy, (float)x1, (float)sy, 2.0f, RGB(255, 120, 200));
            } else if (over && h->t >= h->warn) gfx_beam((float)x0, (float)sy, (float)x1, (float)sy, 30 * (1 - (h->t - h->warn) / h->fire), RGB(255, 200, 240));
            continue;
        }
        if (h->kind == HZ_FROST) {   // Sil Dragon frost: a pale icy pool once the shard has passed, fading out at the end
            if (!over && h->t >= h->warn) {
                float left = h->warn + h->fire - h->t, a = MINF(1.0f, left * 2.0f);
                gfx_ellipse_blend(sx, sy, (int)h->r, (int)(h->r * VO_CP), RGB(150, 215, 255), (int)(110 * a));
                gfx_glow_ring(sx, sy, (int)h->r, 2, RING_SQ, gfx_col_scale(RGB(220, 245, 255), (int)(256 * a)));
            }
            continue;
        }
        if (h->kind == HZ_FIRE) {   // Dragon fire rain: a red ring closes in, the fireball streaks down into it
            if (!over) {
                gfx_ellipse_blend(sx, sy, (int)(10 + 18 * w), (int)((10 + 18 * w) * VO_CP), RGB(60, 10, 0), (int)(60 + 90 * w));
                u32 rc = w > 0.7f && ((int)(h->t * 16) & 1) ? RGB(255, 230, 120) : gfx_col_scale(RGB(255, 80, 30), (int)(110 + 146 * w));
                gfx_glow_ring(sx, sy, R_ROCK, 2, RING_SQ, RGB(200, 60, 30));
                gfx_glow_ring(sx, sy, R_ROCK - (int)(14 * w), 2, RING_SQ, rc);
            } else if (h->t < h->warn) {
                int fy = sy - (int)(220 * (1 - w * w)), fx = sx + (int)(90 * (1 - w * w));   // falls in at a slant
                gfx_needle((float)fx, (float)fy, fx + 26.0f, fy - 60.0f, 8, RGB(255, 120, 30));
                gfx_glow(fx, fy, 14, RGB(255, 140, 40));
                gfx_circle(fx, fy, 6, RGB(255, 230, 150));
            }
            continue;
        }
        if (h->kind == HZ_BEAM) {
            int x0 = pcx - 350, x1 = pcx + 350;
            if (h->t < h->warn) { if (!over) {   // warning: a thin charge line that thickens, light gathering at his side
                int on = w < 0.75f || ((int)(h->t * 20) & 1);
                gfx_beam((float)x0, (float)sy, (float)x1, (float)sy, 2 + 10 * w * w, gfx_col_scale(RGB(220, 40, 150), (int)(60 + 120 * w)));
                if (on) gfx_beam((float)x0, (float)sy, (float)x1, (float)sy, 1.0f, RGB(255, 150, 230));
                int hx = h->x < s_arena_cx ? x0 : x1;
                gfx_glow(hx, sy, (int)(8 + 22 * w), RGB(255, 90, 210));
            } }
            else if (over) {   // the beam: from his side across the whole tunnel - a photon beam that wobbles, with sparks
                float wob = 1 + 0.12f * sinf(s_anim * 40 + k);
                gfx_beam((float)x0, (float)sy, (float)x1, (float)sy, 16 * wob, RGB(200, 40, 160));
                gfx_beam((float)x0, (float)sy, (float)x1, (float)sy, 8 * wob, RGB(255, 150, 235));
                gfx_beam((float)x0, (float)sy, (float)x1, (float)sy, 2.5f, RGB(255, 255, 255));
                for (int q = 0; q < 6; q++) {   // light running along it
                    int px = x0 + (int)(fmodf(s_anim * 900 + q * 117, (float)(x1 - x0)));
                    gfx_glow(px, sy, 10, RGB(255, 120, 220));
                }
            }
        } else {   // junk: a shadow growing on the deck, the rock falling into it
            if (!over) {   // a shadow growing under it, the area it hits, a ring closing in inside that, hotter as it lands
                gfx_ellipse_blend(sx, sy, (int)(10 + 18 * w), (int)((10 + 18 * w) * VO_CP), RGB(0, 0, 0), (int)(60 + 90 * w));
                u32 rc = w > 0.7f && ((int)(h->t * 16) & 1) ? RGB(255, 90, 50) : gfx_col_scale(RGB(255, 170, 60), (int)(110 + 146 * w));
                gfx_glow_ring(sx, sy, R_ROCK, 2, RING_SQ, RGB(200, 80, 40));
                gfx_glow_ring(sx, sy, R_ROCK - (int)(14 * w), 2, RING_SQ, rc);
            } else if (h->t < h->warn) {   // the rock: shaded chunk, a hot streak above it as it falls
                int fy = sy - (int)(170 * (1 - w * w));
                gfx_needle((float)sx, (float)(fy - 14), (float)sx, (float)(fy - 44), 6, RGB(160, 90, 40));
#ifndef NXDK
                if (getenv_test("RS_HZLOG")) fprintf(stderr, "ROCK t %.2f at %d,%d\n", s_time, sx, fy);   // PC screenshots: when a rock is in the air
#endif
                draw_rock(sx, fy - 13, 14, (u32)k * 7919u + (u32)(int)h->x, h->t * 5.0f + k, RGB(160, 148, 128));   // tumbling as it falls
            }
        }
    }
}


// ------------------------------------------------------------------ Vol Opt (the Mine's boss, 0.8.0, user 2026-12-14)
// A hexagonal room one screen wide (assets/volopt_arena.dat). Phase 1 loops two rounds:
//   pillars: six pillars rise; one at a time turns red and shocks you after CFG_VO_PILLAR_CHARGE s unless you break it
//            (only the red one can be hit). CFG_VO_PILLARS_PER_ROUND of them, then they sink, machinery rumbles, and
//   face:    his face lights one of the three back screens red (that screen can be hit) and moves to the next one
//            every CFG_VO_FACE_SECS s; past the last screen it is out of view and the pillars come back. Meanwhile the
//            ceiling drops chunks where you stand. Each screen has its own HP; broken screens stay broken.
// All three broken: the lights go out, Vol Opt comes down from the ceiling (phase 2): sweeping floor lasers and homing
// missiles, worse every CFG_VO_ESCALATE_SECS s - a damage race. His body is solid.
static u32 csc(u32 c, float k);
#define VO_RX 345.0f                       // hex half width (pointy left / right), ground px
#define VO_S (VO_RX * 0.8660254f)          // apothem
#define VO_FADE 1.2f                       // s: the beaten body fades out (0.9.3)
#define VO_IMG_TOP 372                     // image rows above the hex centre (tools/volbake.js), 600 rows in all
enum { VO_PILLARS, VO_GAP, VO_FACE, VO_AWAY, VO_LIGHTS };
static struct {
    int room, on, phase, sub, red, face, fdir, nred, scr_e, pil_e, level, broken[3], pil_gone[6];
    float sub_t, wait, charge, deb_t, mis_t, las_t, las_a, las_dir, scr_hp[3], scr_max, pil_h[6], zap_t, zx, zy;
    int dead; float dead_t;   // beaten (0.9.3): body not solid, fades out from s_anim = dead_t (the exit portal opens under it)
} s_vo;
static float vo_dmg(void) { return g_enemies[E_VOLOPT].dmg * g_diff_boss_dmg[s_cfg.diff] * (1 + s_time / 60.0f * CFG_ENEMY_DMG_PER_MIN) * CFG_BOSS_DMG_MINE; }
static void vo_pillar_pos(int k, float *x, float *y) { float a = k * PI_F / 3 + PI_F / 6; *x = s_arena_cx + cosf(a) * 205; *y = s_arena_cy + sinf(a) * 205 * VO_CP; }
static void vo_wall_pos(int w, float *x, float *y)   // the foot of back wall w (0 NW, 1 N, 2 NE), a little inside
{
    static const float vx[4] = { -1, -0.5f, 0.5f, 1 }, vy[4] = { 0, -1, -1, 0 };
    float mx = (vx[w] + vx[w + 1]) * 0.5f * VO_RX, my = (vy[w] + vy[w + 1]) * 0.5f * VO_S * VO_CP, l = sqrtf(mx * mx + my * my);
    *x = s_arena_cx + mx - mx / l * 34; *y = s_arena_cy + my - my / l * 34;
}
// keeps a point inside the hexagon: side / top = px clear of the near / far (wall) edges
static void vo_hold(float *x, float *y, float side, float top)
{
    float dx = *x - s_arena_cx, dyp = (*y - s_arena_cy) / VO_CP, sx = dx < 0 ? -1.0f : 1.0f, sy = dyp < 0 ? -1.0f : 1.0f;
    float ax = fabsf(dx), ay = fabsf(dyp), m = dyp < 0 ? top / VO_CP : side;
    if (ay > VO_S - m) ay = VO_S - m;
    float g = ax * 0.8660254f + ay * 0.5f, lim = VO_S - m;
    if (g > lim) { float ex = g - lim; ax -= ex * 0.8660254f; ay -= ex * 0.5f; if (ax < 0) ax = 0; if (ay < 0) ay = 0; }
    *x = s_arena_cx + sx * ax; *y = s_arena_cy + sy * ay * VO_CP;
}
static void vo_push_ellipse(float *x, float *y, float cx, float cy, float rx, float ry)
{
    float u = (*x - cx) / rx, v = (*y - cy) / ry, d = sqrtf(u * u + v * v);
    if (d >= 1) return;
    if (d < 0.01f) { u = 0; v = 1; d = 1; }
    *x = cx + u / d * rx; *y = cy + v / d * ry;
}
static void vo_solids(float *x, float *y)   // the pillars that stand and (phase 2) his body
{
    for (int k = 0; k < 6; k++) if (s_vo.pil_h[k] > 0.5f) { float px, py; vo_pillar_pos(k, &px, &py); vo_push_ellipse(x, y, px, py + 4, 30, 16); }
    if (s_vo.phase == 2 && !s_vo.dead) vo_push_ellipse(x, y, s_arena_cx, s_arena_cy, 108, 52);
}
static void vo_beaten(void) { if (s_vo_room.on && s_vo.on) { s_vo.dead = 1; s_vo.dead_t = s_anim; } }   // the boss died (0.9.3)
static int vo_part_alive(int idx, int type) { return idx >= 0 && s_en[idx].alive && s_en[idx].type == type; }
static void vo_part_remove(int *idx, int type)   // takes a part off the field quietly (no kill, no loot)
{
    if (vo_part_alive(*idx, type)) { s_en[*idx].alive = 0; s_alive_count--; }
    *idx = -1;
}
static int vo_part_spawn(int type, float x, float y, float hp)
{
    int i = enemy_spawn(type, x, y);
    if (i < 0) return -1;
    Enemy *e = &s_en[i];
    e->maxhp = g_enemies[type].hp * g_diff_boss_hp[s_cfg.diff]; e->hp = hp > 0 ? hp : e->maxhp;   // boss scaling (not the clock's)
    e->tx = x; e->ty = y;
    return i;
}
static void vo_face_on(int w)
{
    float x, y; vo_wall_pos(w, &x, &y);
    s_vo.face = w; s_vo.sub_t = 0;
    s_vo.scr_e = vo_part_spawn(E_VO_SCREEN, x, y, s_vo.scr_hp[w]);
    audio_sfx_ex(SFX_ZAP, 110, 0.6f, (int)(x - P.x) / 2);
}
static void vo_face_next(void)   // the face moves along (broken screens skipped); off the end = out of view
{
    if (s_vo.face >= 0 && vo_part_alive(s_vo.scr_e, E_VO_SCREEN)) s_vo.scr_hp[s_vo.face] = s_en[s_vo.scr_e].hp;
    vo_part_remove(&s_vo.scr_e, E_VO_SCREEN);
    int w = s_vo.face + s_vo.fdir;
    while (w >= 0 && w <= 2 && s_vo.broken[w]) w += s_vo.fdir;
    if (w < 0 || w > 2) { s_vo.face = -1; s_vo.sub = VO_AWAY; s_vo.sub_t = 0; return; }
    vo_face_on(w);
}
static void vo_pillars_start(void)
{
    s_vo.sub = VO_PILLARS; s_vo.sub_t = 0; s_vo.red = -1; s_vo.nred = 0; s_vo.wait = 1.4f;
    for (int k = 0; k < 6; k++) s_vo.pil_gone[k] = 0;
    audio_sfx_ex(SFX_BLAST, 90, 0.5f, 0); s_shake = MAXF(s_shake, 0.25f);
}
static void vo_start(void)
{
    memset(&s_vo.on, 0, sizeof s_vo - offsetof(__typeof__(s_vo), on));
    s_vo.on = 1; s_vo.phase = 1; s_vo.face = -1; s_vo.scr_e = s_vo.pil_e = -1;
    s_vo.scr_max = g_enemies[E_VO_SCREEN].hp * g_diff_boss_hp[s_cfg.diff];
#ifndef NXDK
    if (getenv("RS_BOSSHP")) s_vo.scr_max *= (float)atof(getenv("RS_BOSSHP"));   // PC tests: reach phase 2 quickly
#endif
    for (int w = 0; w < 3; w++) s_vo.scr_hp[w] = s_vo.scr_max;
    vo_pillars_start();
}
static void vo_shock(float px, float py)
{
    s_vo.zap_t = 0.35f; s_vo.zx = px; s_vo.zy = py - 92;
    audio_sfx_ex(SFX_ZAP, 200, 0.45f, 0); s_shake = MAXF(s_shake, 0.3f);
    s_hurt_by = "pillar"; s_hurt_enemy = E_VOLOPT; s_hurt_kind = DK_TOUCH; hurt(vo_dmg() * CFG_ATK_VO1_PILLAR);
}
static void vo_debris(float cd, float k, float dt)   // k = CFG_ATK_VO1_DEBRIS / CFG_ATK_VO2_DEBRIS
{
    if ((s_vo.deb_t -= dt) > 0) return;
    s_vo.deb_t = cd;
    float x = P.x + rng_range(-20, 20), y = P.y + rng_range(-14, 14);
    vo_hold(&x, &y, 20, 30);
    hz_add(HZ_JUNK, x, y, 1.0f, 0.15f, vo_dmg() * k);
}
// one of his homing missiles (0.9.32: they turn fast enough to come back at you inside the room)
static void vo_missile(float x, float y, float ang, float k)   // k = CFG_ATK_VO1_MISSILE / CFG_ATK_VO2_MISSILE
{
    EShot *m = eshot_add(x, y, cosf(ang) * CFG_MISSILE_SPD, sinf(ang) * CFG_MISSILE_SPD, CFG_VO_MIS_LIFE, vo_dmg() * k, 7, E_VOLOPT, ES_MISSILE);
    if (m) m->turn = CFG_VO_MIS_TURN;
}
// face round: the lit screen fires two missiles that fan out and curl in at you
static void vo_face_missiles(float dt)
{
    if (s_vo.face < 0 || (s_vo.mis_t -= dt) > 0) return;
    s_vo.mis_t = CFG_VO_FACE_MIS_CD;
    float x, y; vo_wall_pos(s_vo.face, &x, &y); y -= 60;
    float a = atan2f(P.y - y, P.x - x);
    vo_missile(x - 30, y, a - 0.9f, CFG_ATK_VO1_MISSILE); vo_missile(x + 30, y, a + 0.9f, CFG_ATK_VO1_MISSILE);
    audio_sfx_ex(SFX_SHOT, 120, 0.5f, (int)(x - P.x) / 2);
}
// Ultimate Vol Opt ver.2 electric prison (face round): 1 = the square glows round where you stood, 2 = caged
static struct { int st, done; float t, x, y, zap; } s_vop;
static int vop_state(void) { return s_vo.on << 8 | (s_vop.st & 255); }   // (game_start logs Vol Opt on + cage state: stale check)
// a new run: a boss room left on by dying / quitting inside it (finish() never runs arena_exit) is switched off, and Vol Opt's
// cage is cleared (review 2026-12-20: else the next run drew the Falz room / zapped you in an old cage)
static void boss_rooms_reset(void) { if (s_fz.pack5) gfx_falz_glyph_free(); s_fz_room = 0; s_fz.on = 0; s_fz.pack5 = 0; s_vo_room.on = 0; s_vo.on = 0; memset(&s_vop, 0, sizeof s_vop); }
static void vo_prison_update(float dt)
{
    if (!s_vop.st) {
        if (!is_ult() || s_vop.done || s_vo.sub != VO_FACE || s_vo.sub_t < 1.5f) return;
        s_vop.st = 1; s_vop.done = 1; s_vop.t = 0; s_vop.x = P.x; s_vop.y = P.y;
        audio_sfx_ex(SFX_WARNING, 100, 1.5f, 0);
        return;
    }
    s_vop.t += dt;
    int in = fabsf(P.x - s_vop.x) < CFG_VO_PRISON_HALF && fabsf(P.y - s_vop.y) < CFG_VO_PRISON_HALF;
    if (s_vop.st == 1 && s_vop.t >= CFG_VO_PRISON_TELL) {
        if (g_autoplay) { printf("VO PRISON %s at %.1f s\n", in ? "caught" : "escaped", s_time); fflush(stdout); }
        if (in) { s_vop.st = 2; s_vop.t = 0; s_vop.zap = 0; audio_sfx_ex(SFX_ZAP, 140, 0.7f, 0); } else s_vop.st = 0;
        return;
    }
    if (s_vop.st == 2) {
        P.x = CLAMP(P.x, s_vop.x - CFG_VO_PRISON_HALF + 8, s_vop.x + CFG_VO_PRISON_HALF - 8);   // held inside the bars
        P.y = CLAMP(P.y, s_vop.y - CFG_VO_PRISON_HALF + 8, s_vop.y + CFG_VO_PRISON_HALF - 8);
        if ((s_vop.zap -= dt) <= 0) { s_vop.zap = 0.5f; if (P.invuln <= 0) { s_hurt_by = "electric prison"; s_hurt_enemy = E_VOLOPT; s_hurt_kind = DK_BEAM; hurt(vo_dmg() * CFG_ATK_VO1_PRISON); } }
        if (s_vop.t >= CFG_VO_PRISON_SECS) { s_vop.st = 0; if (g_autoplay) { printf("VO PRISON released after %.1f s\n", s_vop.t); fflush(stdout); } }
    }
}
static void vo_update(float dt)
{
    if (!s_vo.on) return;
    if (s_vo.zap_t > 0) s_vo.zap_t -= dt;
    for (int k = 0; k < 6; k++) {   // pillars rise in the pillar round, sink otherwise (a broken one at once)
        int up = s_vo.phase == 1 && s_vo.sub == VO_PILLARS && !s_vo.pil_gone[k];
        s_vo.pil_h[k] = CLAMP(s_vo.pil_h[k] + (up ? dt : -dt * (s_vo.pil_gone[k] ? 2.5f : 1.0f)), 0.0f, 1.0f);
    }
    if (s_vo.phase != 1) { s_vop.st = 0; return; }
    s_vo.sub_t += dt;
    vo_prison_update(dt);
    switch (s_vo.sub) {
    case VO_PILLARS:
        if (s_vo.red < 0) {
            if ((s_vo.wait -= dt) > 0) break;
            if (s_vo.nred >= CFG_VO_PILLARS_PER_ROUND) { s_vo.sub = VO_GAP; s_vo.sub_t = 0; audio_sfx_ex(SFX_BLAST, 120, 0.35f, 0); s_shake = MAXF(s_shake, 0.35f); break; }
            int c[6], n = 0; for (int k = 0; k < 6; k++) if (!s_vo.pil_gone[k]) c[n++] = k;
            if (!n) { s_vo.nred = CFG_VO_PILLARS_PER_ROUND; break; }
            s_vo.red = c[rng_int(n)]; s_vo.charge = 0;
            float px, py; vo_pillar_pos(s_vo.red, &px, &py);
            s_vo.pil_e = vo_part_spawn(E_VO_PILLAR, px, py + 2, 0);
            audio_sfx_ex(SFX_WARNING, 80, 1.4f, (int)(px - P.x) / 2);
            break;
        }
        float px, py; vo_pillar_pos(s_vo.red, &px, &py);
        if (!vo_part_alive(s_vo.pil_e, E_VO_PILLAR)) {   // broken in time
            s_vo.pil_gone[s_vo.red] = 1; s_vo.red = -1; s_vo.pil_e = -1; s_vo.nred++; s_vo.wait = 1.2f;
            part_burst(PT_SHARD, px, py - 40, 20, RGB(200, 70, 50), 16, 80, 220, 120, 260, 0.7f, 3, 700);
            audio_sfx_ex(SFX_BLAST, 150, 0.8f, (int)(px - P.x) / 2); s_shake = MAXF(s_shake, 0.25f);
            break;
        }
        if ((s_vo.charge += dt) >= CFG_VO_PILLAR_CHARGE) {   // not broken: it shocks you and stays up, blue again
            vo_shock(px, py);
            vo_part_remove(&s_vo.pil_e, E_VO_PILLAR);
            s_vo.red = -1; s_vo.nred++; s_vo.wait = 1.2f;
        }
        break;
    case VO_GAP:   // pillars sink, machinery rumbles
        if (((int)(s_vo.sub_t * 3)) != ((int)((s_vo.sub_t - dt) * 3))) { audio_sfx_ex(SFX_BLAST, 70, 0.3f + rng_range(0, 0.1f), 0); s_shake = MAXF(s_shake, 0.12f); }
        if (s_vo.sub_t > 2.4f) {
            int c[3], n = 0; for (int w = 0; w < 3; w++) if (!s_vo.broken[w]) c[n++] = w;
            s_vo.sub = VO_FACE; s_vo.deb_t = 0.6f; s_vo.mis_t = 1.2f; s_vop.done = 0;   // (a new prison this round, Ultimate)
            s_vo.fdir = rng_int(2) ? 1 : -1;
            vo_face_on(c[rng_int(n)]);
        }
        break;
    case VO_FACE:
        vo_debris(CFG_VO_DEBRIS_CD, CFG_ATK_VO1_DEBRIS, dt); vo_face_missiles(dt);
        if (!vo_part_alive(s_vo.scr_e, E_VO_SCREEN)) {   // broke that screen
            int w = s_vo.face; float x, y; vo_wall_pos(w, &x, &y);
            s_vo.broken[w] = 1; s_vo.scr_hp[w] = 0; s_vo.scr_e = -1;
            part_burst(PT_SHARD, x, y - 120, 40, RGB(200, 210, 230), 24, 80, 240, 60, 260, 0.8f, 3, 700);
            audio_sfx_ex(SFX_BLAST, 200, 0.7f, (int)(x - P.x) / 2); s_shake = MAXF(s_shake, 0.4f);
            if (s_vo.broken[0] && s_vo.broken[1] && s_vo.broken[2]) {   // phase 2
                s_vo.sub = VO_LIGHTS; s_vo.sub_t = 0; s_vo.face = -1;
                for (int k = 0; k < MAX_HAZ; k++) s_hz[k].alive = 0;
                fx_text(P.x, P.y - 90, "The lights go out...", RGB(255, 120, 90));
                audio_music(NULL);
                break;
            }
            vo_face_next();
        } else if (s_vo.sub_t >= CFG_VO_FACE_SECS) vo_face_next();
        break;
    case VO_AWAY:
        vo_debris(CFG_VO_DEBRIS_CD, CFG_ATK_VO1_DEBRIS, dt);
        if (s_vo.sub_t > 1.2f) vo_pillars_start();
        break;
    case VO_LIGHTS:   // the room flickers dark, he comes down from the ceiling
        if (s_vo.sub_t > 2.6f) {
            s_vo.phase = 2; s_bf_p2 = s_time; s_vo.sub_t = 0; s_vo.las_t = 0; s_vo.mis_t = 2.5f; s_vo.las_dir = 1; s_vo.level = 0; s_vo.las_a = PI_F * 0.3f;
            s_boss_idx = enemy_spawn(E_VOLOPT, s_arena_cx, s_arena_cy);
            if (s_boss_idx >= 0) { s_en[s_boss_idx].tx = s_arena_cx; s_en[s_boss_idx].ty = s_arena_cy; }
#ifndef NXDK
            if (s_boss_idx >= 0 && getenv("RS_BOSSHP")) s_en[s_boss_idx].maxhp = s_en[s_boss_idx].hp *= (float)atof(getenv("RS_BOSSHP"));
#endif
            vo_push_ellipse(&P.x, &P.y, s_arena_cx, s_arena_cy, 108, 52);
            audio_sfx(SFX_WARNING); audio_music_volume(150); audio_music("volopt2.adx");
            s_shake = 0.6f;
        }
        break;
    }
}
// phase 2 lasers: n beams from under his nose across the floor, angle a + k * 2pi / n
// beam b of n: Ultimate (ver.2) splits them into two sets sweeping opposite ways, so they cross
static float vo_beam_angle(int b, int n, float a0)
{
    if (!is_ult() || n < 2) return a0 + b * 2 * PI_F / n;
    int h = (n + 1) / 2;
    return b < h ? a0 + b * 2 * PI_F / h : -a0 + PI_F * 0.5f + (b - h) * 2 * PI_F / (n - h);
}
static int vo_beams(float *a0)
{
    *a0 = s_vo.las_a;
    int n = 2 + s_vo.level / 2; return n > 6 ? 6 : n;
}
#define VO_LAS_WARM 0.9f
#define VO_LAS_FIRE 4.0f
#define VO_LAS_REST 1.6f
static void volopt_update(Enemy *e, float dt)
{
    e->x = e->tx; e->y = e->ty; e->kx = e->ky = 0;
    s_vo.sub_t += dt;
    int lv = (int)(s_vo.sub_t / CFG_VO_ESCALATE_SECS);
    if (lv > s_vo.level) { s_vo.level = lv; fx_text(e->x, e->y - 220, "Vol Opt overheats!", RGB(255, 110, 70)); audio_sfx_ex(SFX_WARNING, 120, 1.1f + 0.05f * lv, 0); }
    float k = 1 + 0.15f * s_vo.level;
    s_vo.las_t += dt;
    if (s_vo.las_t > VO_LAS_WARM + VO_LAS_FIRE + VO_LAS_REST) { s_vo.las_t = 0; s_vo.las_dir = -s_vo.las_dir; }
    if (s_vo.las_t < VO_LAS_WARM + VO_LAS_FIRE) s_vo.las_a += s_vo.las_dir * CFG_VO_SWEEP * k * dt;
    if (s_vo.las_t >= VO_LAS_WARM && s_vo.las_t < VO_LAS_WARM + VO_LAS_FIRE) {
        if (s_vo.las_t - dt < VO_LAS_WARM) { audio_sfx_ex(SFX_ZAP, 160, 0.5f, 0); if (g_autoplay && is_ult()) { printf("VO TWIN LASERS at %.1f s\n", s_time); fflush(stdout); } }
        float a0; int n = vo_beams(&a0), hitp = 0;
        float px = P.x - e->x, py = (P.y - e->y) / VO_CP;
        for (int b = 0; b < n; b++) {
            float a = vo_beam_angle(b, n, a0), al = px * cosf(a) + py * sinf(a), pe = fabsf(-px * sinf(a) + py * cosf(a));
            if (al > 60 && pe < 16 / VO_CP * 0.8f) hitp = 1;
        }
        if (hitp && P.invuln <= 0) { s_hurt_by = "laser"; s_hurt_enemy = E_VOLOPT; s_hurt_kind = DK_BEAM; hurt(vo_dmg() * CFG_ATK_VO2_LASER); }
    }
    if ((s_vo.mis_t -= dt) <= 0) {   // homing missiles from both flanks
        // 0.9.32: they went straight up and left the room before they could turn (nobody saw one): now they leave
        // sideways, fanned a little downward, and turn at CFG_VO_MIS_TURN
        s_vo.mis_t = MAXF(1.2f, CFG_VO_P2_MIS_CD - 0.3f * s_vo.level);
        int n = CFG_VO_P2_MIS_N + s_vo.level; if (n > 8) n = 8;
        for (int m = 0; m < n; m++) {
            float side = (m & 1) ? 1.0f : -1.0f, dn = 0.15f + 0.3f * (m >> 1), ang = side > 0 ? dn : PI_F - dn;
            vo_missile(e->x + side * 90, e->y - 40, ang, CFG_ATK_VO2_MISSILE);
        }
        audio_sfx_ex(SFX_SHOT, 120, 0.5f, 0);
    }
    if (s_vo.level >= 2) vo_debris(MAXF(1.0f, 2.6f - 0.2f * s_vo.level), CFG_ATK_VO2_DEBRIS, dt);
}
// draw: the room + screen overlays (background), pillars + body sort with the sprites, beams + bolts over them
static int vo_dark(void) { return s_vo.phase == 2 || (s_vo.sub == VO_LIGHTS && (s_vo.sub_t > 1.4f || ((int)(s_vo.sub_t * 11) & 1))); }
// ------------------------------------------------------------------ Dark Falz (the Ruins' boss, 0.9.0, user 2026-12-14/15)
// A round arena (assets/falz_arena.dat), four phases, scripted 2-4 s transitions (you can move, nothing attacks):
//   P1  a peaceful flower field: grave, obelisk, birds. Walking up to the obelisk starts the fight.
//   P2  night: faces spread over the floor from the obelisk, Darvants come from every side. The bar fills with the
//       damage you do to them (CFG_FZ_DARV_GOAL); full, they are pulled into a dark swirl at the back,
//   P3  out of which form 1 rises: telegraphed blasts, freezing lanes (slow, not a hard freeze), orb volleys, more
//       Darvants. Beaten, he shudders, flashes white; the arena falls away to a floating platform,
//   P4  form 2 bursts out and circles just outside the rim (no contact), blasts / freezing lanes / volleys, faster.
//   Beaten: white flash, slow fade to white, then DARK FALZ DEFEATED. Nothing drops after phase 2 (user).
#define FZ_OB_Y (-0.6f)    // the obelisk / form 1 spots, fractions of RY from the centre
#define FZ_F1_Y (-0.5f)
#define FZ_ORBIT 1.14f     // form 2 circles at this fraction of the radii (just past the rim)
static int s_fz_rx = 560, s_fz_ry = 360, s_fz_img[4];   // radii, image w h ox oy (camera clamp)
static int s_spr_obelisk = -2, s_spr_bird = -2;
static float fz_dmg_base(void) { return g_enemies[E_DARK_FALZ].dmg * g_diff_boss_dmg[s_cfg.diff] * (1 + s_time / 60.0f * CFG_ENEMY_DMG_PER_MIN) * CFG_BOSS_DMG_RUINS; }
static void fz_obelisk(float *x, float *y) { *x = s_arena_cx; *y = s_arena_cy + FZ_OB_Y * s_fz_ry; }
static FzHaz *fzh_add(int kind, float x, float y, float x2, float y2, float r, float warn, float fire, float dmg)
{
    for (int k = 0; k < MAX_FZH; k++) if (!s_fzh[k].alive) { s_fzh[k] = (FzHaz){ kind, 1, x, y, x2, y2, 0, warn, fire, r, dmg, 0 }; return &s_fzh[k]; }
    return NULL;
}
static void fz_clear_attacks(void)
{
    for (int k = 0; k < MAX_FZH; k++) s_fzh[k].alive = 0;
    for (int i = 0; i < MAX_ESHOTS; i++) s_es[i].alive = 0;
}
// distance from (px, py) to the lane (x, y) -> (x2, y2), in ground px (the lane runs on the floor); al = how far along
static float fz_lane_d(const FzHaz *h, float px, float py, float *al)
{
    float dx = h->x2 - h->x, dy = (h->y2 - h->y) / VO_CP, l = sqrtf(dx * dx + dy * dy) + 0.01f, ux = dx / l, uy = dy / l;
    float qx = px - h->x, qy = (py - h->y) / VO_CP, a = qx * ux + qy * uy;
    if (al) *al = a / l;
    if (a < 0 || a > l) return 1e9f;
    return fabsf(-qx * uy + qy * ux);
}
static void fz_start(void)
{
    memset(&s_fz, 0, sizeof s_fz);
    s_fz.on = 1; s_fz.phase = FZ_P1; s_fz.obel_a = 1;
    s_fz.goal = CFG_FZ_DARV_GOAL * g_diff_boss_hp[s_cfg.diff];
#ifndef NXDK
    if (getenv("RS_BOSSHP")) s_fz.goal *= (float)atof(getenv("RS_BOSSHP"));
    if (getenv("RS_FZPHASE")) s_fz.skip = atoi(getenv("RS_FZPHASE"));   // PC test: jump to phase 2 / 3 / 4
#endif
#ifdef CFG_TEST_BOSSHP   // Xbox test ISOs (memory checks): weaker Dark Falz, every phase in reach of the demo bot
    s_fz.goal *= CFG_TEST_BOSSHP;
#endif
#ifdef CFG_TEST_FZPHASE   // Xbox test ISOs: as RS_FZPHASE (through the transitions to phase 2 / 3 / 4)
    s_fz.skip = CFG_TEST_FZPHASE;
#endif
    for (int k = 0; k < MAX_FZH; k++) s_fzh[k].alive = 0;
    for (int b = 0; b < FZ_BIRDS; b++) { s_fz.bx[b] = rng_range(-500, 500); s_fz.by[b] = rng_range(-330, -150); s_fz.bv[b] = rng_range(30, 55) * (rng_int(2) ? 1 : -1); }
}
static void fz_darvant_ring(int n, float rr, int cap)
{
    int alive = 0; for (int k = 0; k < MAX_ENEMIES; k++) alive += s_en[k].alive && s_en[k].type == E_DARVANT;
    if (alive >= cap) return;
    float a0 = rng_range(0, 2 * PI_F);
    for (int k = 0; k < n; k++) {
        float a = a0 + k * 2 * PI_F / n, x = P.x + cosf(a) * rr, y = P.y + sinf(a) * rr * 0.75f;
        arena_hold(&x, &y, 30, 40);
        if (dist2(x, y, P.x, P.y) < 160 * 160) continue;   // pushed in by the rim right next to you: skip that one
        int i = enemy_spawn(E_DARVANT, x, y);
        if (i >= 0) { Fx *f = fx_add(FX_RING, x, y - 10, 0.35f, RGB(170, 120, 255)); if (f) f->r = 22; }
    }
}
static int fz_spawn_form(int type, float x, float y)
{
    int i = enemy_spawn(type, x, y);
    if (i < 0) return -1;
    Enemy *e = &s_en[i]; e->tx = x; e->ty = y;
#ifndef NXDK
    if (getenv("RS_BOSSHP")) e->maxhp = e->hp *= (float)atof(getenv("RS_BOSSHP"));
#endif
#ifdef CFG_TEST_BOSSHP
    e->maxhp = e->hp *= CFG_TEST_BOSSHP;
#endif
    return i;
}
// the forms never die by damage: at 1 HP the script takes over (damage_enemy calls this)
static void fz_boss_down(int i)
{
    if (s_fz.trans) return;
    s_fz.trans = 1; s_fz.tt = 0; s_fz.down = i;
    fz_clear_attacks();
    for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && s_en[k].type == E_DARVANT) { s_en[k].alive = 0; s_alive_count--; Fx *f = fx_add(FX_RING, s_en[k].x, s_en[k].y - 10, 0.3f, RGB(170, 120, 255)); if (f) f->r = 18; }
    audio_music(NULL); audio_sfx(SFX_WARNING); s_shake = MAXF(s_shake, 0.5f);
#ifndef NXDK
    printf("FALZ form %d down at %.1f s (phase %d took %.1f s)\n", s_fz.phase == FZ_P3 ? 1 : s_fz.phase == FZ_P5 ? 3 : 2, s_time, s_fz.phase, s_fz.t); fflush(stdout);
#endif
}
static void fz_shudder(float tt, float dt, const Enemy *e)   // the beaten form: small blasts on its body, white pulses
{
    if (((int)(tt * 5)) != ((int)((tt - dt) * 5))) {
        float x = e->x + rng_range(-90, 90), y = e->y - rng_range(30, 220);
        s_part_foe = 1;
        part_burst(PT_SPARK, x, y, 0, RGB(255, 230, 200), 10, 120, 300, 60, 200, 0.35f, 1, 500);
        part_add(PT_GLOW, x, y, 0, RGB(255, 200, 160), 0.25f, 40);
        s_part_foe = 0;
        audio_sfx_ex(SFX_BLAST, 110, rng_range(0.8f, 1.2f), (int)(x - P.x) / 2); s_shake = MAXF(s_shake, 0.2f);
    }
    if (((int)(tt * 2.5f)) != ((int)((tt - dt) * 2.5f))) s_fz.flash = MAXF(s_fz.flash, 0.35f);
}
static void fz_attack(Enemy *e, float dt, int p4)
{
    float sx = e->x, sy = e->y - (p4 ? 40 : 110), dmg = fz_dmg_base();   // shots come from his chest
    if ((s_fz.atk_blast -= dt) <= 0) {   // blasts: one on you, the rest round you
        int n = p4 ? 4 : 3;
        s_fz.atk_blast = p4 ? CFG_FZ_BLAST_CD4 : CFG_FZ_BLAST_CD;
        for (int k = 0; k < n; k++) {
            float x = P.x, y = P.y;
            if (k) { float a = rng_range(0, 2 * PI_F), r = rng_range(90, 170); x += cosf(a) * r; y += sinf(a) * r * VO_CP; }
            arena_hold(&x, &y, 20, 30);
            fzh_add(FZH_BLAST, x, y, 0, 0, 64 * (is_ult() ? CFG_ULT_FZ_BLAST_R : 1), 1.25f + k * 0.12f, 0.2f, dmg * (p4 ? CFG_ATK_FZ4_BLAST : CFG_ATK_FZ3_BLAST));
            if (g_autoplay && !k) { printf("FZ RING r %.0f\n", 64 * (is_ult() ? CFG_ULT_FZ_BLAST_R : 1)); fflush(stdout); }
        }
        audio_sfx_ex(SFX_WARNING, 70, 1.5f, 0);
    }
    if ((s_fz.atk_ice -= dt) <= 0) {   // a freezing lane from him across you (slows, a little damage)
        s_fz.atk_ice = p4 ? CFG_FZ_ICE_CD4 : CFG_FZ_ICE_CD;
        float dx = P.x - sx, dy = (P.y - e->y) / VO_CP, l = sqrtf(dx * dx + dy * dy) + 0.01f, len = l + 320;
        fzh_add(FZH_ICE, sx, e->y, sx + dx / l * len, e->y + dy / l * len * VO_CP, 30, 0.95f, 0.7f, dmg * (p4 ? CFG_ATK_FZ4_ICE : CFG_ATK_FZ3_ICE));
        if (p4) {   // phase 4: a second lane, angled off
            float a = atan2f(dy, dx) + (rng_int(2) ? 0.5f : -0.5f);
            fzh_add(FZH_ICE, sx, e->y, sx + cosf(a) * len, e->y + sinf(a) * len * VO_CP, 30, 1.15f, 0.7f, dmg * CFG_ATK_FZ4_ICE);
        }
        audio_sfx_ex(SFX_ZAP, 90, 0.7f, 0);
    }
    if ((s_fz.atk_orb -= dt) <= 0) {   // orb volley: fire and ice in turn, fanned at you
        int n = p4 ? 7 : 5;
        s_fz.atk_orb = p4 ? CFG_FZ_ORB_CD4 : CFG_FZ_ORB_CD;
        float a0 = atan2f(P.y - sy, P.x - sx);
        for (int k = 0; k < n; k++) {
            float a = a0 + (k - (n - 1) * 0.5f) * 0.16f, v = p4 ? CFG_FZ_ORB_SPD4 : CFG_FZ_ORB_SPD;
            eshot_add(sx, sy, cosf(a) * v, sinf(a) * v, 4.0f * (is_ult() ? CFG_ULT_FZ_ORB_LIFE : 1), dmg * (p4 ? CFG_ATK_FZ4_ORB : CFG_ATK_FZ3_ORB), 12, E_DARK_FALZ, (k & 1) ? ES_ICE : ES_BALL);
        }
        audio_sfx_ex(SFX_ZAP, 110, 1.2f, (int)(sx - P.x) / 2);
        if (g_autoplay) { printf("FZ ORB life %.1f\n", 4.0f * (is_ult() ? CFG_ULT_FZ_ORB_LIFE : 1)); fflush(stdout); }
    }
    if (!p4 && (s_fz.atk_darv -= dt) <= 0) { s_fz.atk_darv = CFG_FZ_DARV_CD; fz_darvant_ring(8, 300, 40); }
}
static void fz_haz_update(float dt)
{
    for (int k = 0; k < MAX_FZH; k++) {
        FzHaz *h = &s_fzh[k];
        if (!h->alive) continue;
        float t0 = h->t; h->t += dt;
        if (h->t < h->warn) continue;
        if (h->kind == FZH_GRANTS && t0 < h->warn) {   // the pillar comes down
            s_part_foe = 1; part_burst(PT_SPARK, h->x, h->y, 6, RGB(255, 240, 190), 18, 120, 340, 120, 320, 0.4f, 1, 600); s_part_foe = 0;
            audio_sfx_ex(SFX_BLAST, 110, 1.3f, (int)(h->x - P.x) / 2); s_shake = MAXF(s_shake, 0.2f);
            float dx = P.x - h->x, dy = (P.y - h->y) / VO_CP;
            if (dx * dx + dy * dy < h->r * h->r && P.invuln <= 0) { s_hurt_by = "Grants"; s_hurt_enemy = E_FALZ3; s_hurt_kind = DK_SLAM; hurt(h->dmg); }
        }
        if (h->kind == FZH_SLASH && !h->hit && P.invuln <= 0 && fz_lane_d(h, P.x, P.y, NULL) < h->r) {   // the arm cuts down the lane
            h->hit = 1; s_hurt_by = "slash"; s_hurt_enemy = E_FALZ3; s_hurt_kind = DK_SLAM; hurt(h->dmg);
        }
        if (h->kind == FZH_BLAST && t0 < h->warn) {   // bursts
            s_part_foe = 1;
            part_burst(PT_SPARK, h->x, h->y, 6, RGB(255, 150, 80), 16, 120, 320, 80, 260, 0.35f, 1, 600);
            part_add(PT_GLOW, h->x, h->y, 6, RGB(255, 110, 60), 0.25f, 70);
            s_part_foe = 0;
            audio_sfx_ex(SFX_BLAST, 120, rng_range(0.85f, 1.1f), (int)(h->x - P.x) / 2); s_shake = MAXF(s_shake, 0.18f);
            float dx = P.x - h->x, dy = (P.y - h->y) / VO_CP;
            if (dx * dx + dy * dy < h->r * h->r && P.invuln <= 0) { s_hurt_by = "blast"; s_hurt_enemy = E_DARK_FALZ; s_hurt_kind = DK_SLAM; hurt(h->dmg); }
        }
        if (h->kind == FZH_ICE && !h->hit && P.invuln <= 0 && fz_lane_d(h, P.x, P.y, NULL) < h->r) {   // the lane freezes over: slowed
            h->hit = 1;
            s_hurt_by = "freeze"; s_hurt_enemy = E_DARK_FALZ; s_hurt_kind = DK_BEAM; if (hurt(h->dmg)) P.chill_t = CFG_CHILL_SECS;
        }
        if (h->t >= h->warn + h->fire) h->alive = 0;
    }
}
// the last form is gone: AREA CLEAR, the exit portal (phase 4 on Very Hard and below, phase 5 on Ultimate)
static void fz_win(void)
{
    s_fz.phase = FZ_WON;
    s_boss_beaten = 1; s_beaten_t = s_time; s_beaten_a = s_anim; s_boss_idx = -1;
#ifndef NXDK
    printf("BOSSFIGHT area %d: %.1f s (Darvants %.1f s) hurt %.0f\n", s_cfg.area, s_fz.tot, s_fz.tot2, s_dmg_taken); fflush(stdout);
    if (getenv_test("RS_QUIT_BOSS")) exit(0);
#endif
    // as every boss: AREA CLEAR, and the exit portal opens in the middle (step in: back to the Ruins, Endless)
    s_fz.hold = 0; s_clear_banner = 5.0f;
    s_portal = PORTAL_EXIT; s_portal_t = 0; s_portal_x = s_arena_cx; s_portal_y = s_arena_cy;
    if (s_fz.glyph > 0) s_portal_y += CFG_FZ5_PORTAL_DY;   // Ultimate phase 5: on the glyph ring's south side (the middle is empty) (user 2026-12-20)
    for (int k = 0; k < MAX_PICKUPS; k++) if (s_pk[k].alive && s_pk[k].type != PK_TELEPIPE) s_pk[k].magnet = 1;
    audio_music_volume(90);
}
// ---- Ultimate phase 5 (ULTIMATE_PLAN.md Task 11): Dark Falz form 3 stands in the rainbow glyph circle, points at you,
// casts Grants (a pillar under you) and Megid (dark bolts), every 3rd attack an arm slash down a marked lane; after a
// slash he rises out of reach, then sinks. Uses s_fz.p5in / atk5 / up / tell / pose_t / glyph / n5 / kind5 / pose5.
#define FZ5_Y (-30.0f)   // where he stands: just behind the platform's centre (ground px)
static int s_fz_trail_n;   // (the afterimages, defined with the Falz draw)   // poses yubi / uptec / lkiri / rkiri x facings 0-4 x frames (game_start)
static void fz5_start(void)
{
    s_fz.phase = FZ_P5; s_fz.trans = 0; s_fz.t = 0; s_fz.tt = 0; s_fz.hold = 0; s_fz.flash = 1;
    fz_clear_attacks(); s_fz_trail_n = 0;
    for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && (s_en[k].type == E_FALZ2 || s_en[k].type == E_DARVANT)) { s_en[k].alive = 0; s_alive_count--; }
    s_boss_idx = fz_spawn_form(E_FALZ3, s_arena_cx, s_arena_cy + FZ5_Y);
    s_fz.p5in = CFG_FZ5_INTRO; s_fz.atk5 = 0.6f; s_fz.up = 0; s_fz.tell = 0; s_fz.n5 = 0; s_fz.kind5 = 0; s_fz.pose5 = 0; s_fz.glyph = 0;
    audio_music_volume(150); audio_music("falz2.adx"); audio_sfx(SFX_WARNING); s_shake = MAXF(s_shake, 0.5f);
#ifndef NXDK
    { int nb = 0, f2 = 0, sh = 0, hz = 0;
      for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive) { nb += g_enemies[s_en[k].type].boss; f2 += s_en[k].type == E_FALZ2; }
      for (int k = 0; k < MAX_ESHOTS; k++) sh += s_es[k].alive;
      for (int k = 0; k < MAX_FZH; k++) hz += s_fzh[k].alive;
      printf("FZ5 START bosses %d form2 %d shots %d haz %d\n", nb, f2, sh, hz); fflush(stdout); }
#endif
}
static void fz5_begin(Enemy *e)   // he points / raises his arms: the attack is marked now and lands after CFG_FZ5_TELL
{
    s_fz.n5++;
    s_fz.kind5 = s_fz.n5 % CFG_FZ5_SLASH_EVERY == 0 ? FZ5_SLASH : (s_fz.n5 & 1) ? FZ5_GRANTS : FZ5_MEGID;
    s_fz.tell = CFG_FZ5_TELL; s_fz.pose_t = 0;
    if (s_fz.kind5 == FZ5_GRANTS) {   // the pillar's mark under you (it does not follow)
        s_fz.pose5 = 1;
        fzh_add(FZH_GRANTS, P.x, P.y, 0, 0, CFG_FZ5_GRANTS_R, CFG_FZ5_TELL + 0.3f, 0.45f, fz_dmg_base() * CFG_ATK_FZ5_GRANTS);
        audio_sfx_ex(SFX_WARNING, 80, 1.3f, 0);
    } else if (s_fz.kind5 == FZ5_MEGID) {
        s_fz.pose5 = 2;
        audio_sfx_ex(SFX_ZAP, 80, 0.6f, 0);
    } else {   // the arm slash: a lane from him through you, a little past
        s_fz.pose5 = P.x < e->x ? 3 : 4;
        float dx = P.x - e->x, dy = (P.y - e->y) / VO_CP, l = sqrtf(dx * dx + dy * dy) + 0.01f, len = l + 260;
        fzh_add(FZH_SLASH, e->x, e->y, e->x + dx / l * len, e->y + dy / l * len * VO_CP, CFG_FZ5_SLASH_W, CFG_FZ5_TELL, 0.3f, fz_dmg_base() * CFG_ATK_FZ5_SLASH);
        audio_sfx_ex(SFX_WARNING, 90, 0.9f, 0);
    }
#ifndef NXDK
    printf("FZ5 %s at %.1f s (attack %d)\n", s_fz.kind5 == FZ5_GRANTS ? "GRANTS" : s_fz.kind5 == FZ5_MEGID ? "MEGID" : "SLASH", s_time, s_fz.n5); fflush(stdout);
#endif
}
static void fz5_fire(Enemy *e)   // the tell is over: Megid's bolts fly (Grants / the slash land through their hazards)
{
    if (s_fz.kind5 == FZ5_MEGID) {
        float sx = e->x, sy = e->y - 150, a0 = atan2f(P.y - sy, P.x - sx);
        for (int k = 0; k < CFG_FZ5_MEGID_N; k++) {
            float a = a0 + (k - (CFG_FZ5_MEGID_N - 1) * 0.5f) * 0.2f;
            eshot_add(sx, sy, cosf(a) * CFG_FZ5_MEGID_SPD, sinf(a) * CFG_FZ5_MEGID_SPD, 3.5f, fz_dmg_base() * CFG_ATK_FZ5_MEGID, 11, E_FALZ3, ES_BALL);
        }
        audio_sfx_ex(SFX_ZAP, 120, 0.8f, (int)(sx - P.x) / 2);
    }
    if (s_fz.kind5 == FZ5_SLASH) { audio_sfx_ex(SFX_BLAST, 110, 1.4f, 0); s_shake = MAXF(s_shake, 0.25f); }
    s_fz.atk5 = s_fz.kind5 == FZ5_MEGID ? CFG_FZ5_MEGID_CD : CFG_FZ5_GRANTS_CD;
    if (s_fz.kind5 == FZ5_SLASH) {   // then up out of reach for a while
        s_fz.up = CFG_FZ5_UP_SECS;
        s_part_foe = 1; part_burst(PT_GLOW, e->x, e->y - 80, 20, RGB(220, 200, 255), 16, 40, 220, 40, 180, 0.6f, 8, 80); s_part_foe = 0;
#ifndef NXDK
        printf("FZ5 RISE at %.1f s\n", s_time); fflush(stdout);
#endif
    }
}
static void fz5_update(float dt)
{
    Enemy *e = s_boss_idx >= 0 && s_en[s_boss_idx].alive && s_en[s_boss_idx].type == E_FALZ3 ? &s_en[s_boss_idx] : NULL;
    s_fz.glyph = MINF(1, s_fz.glyph + dt / 1.4f);
    if (!s_fz.trans) {
        if (!e) return;
        e->tx = s_arena_cx; e->ty = s_arena_cy + FZ5_Y;
        e->dir = (u8)dir8(P.x - e->x, P.y - e->y);   // he faces you
        s_fz.pose_t += dt;
        if (s_fz.pose5 && s_fz.tell <= 0 && s_fz.pose_t > CFG_FZ5_TELL + 0.35f) s_fz.pose5 = 0;   // back to his idle
        if (s_fz.p5in > 0) { s_fz.p5in -= dt; return; }
        if (s_fz.up > 0) { s_fz.up -= dt; return; }
        if (s_fz.tell > 0) { if ((s_fz.tell -= dt) <= 0) fz5_fire(e); return; }
        if ((s_fz.atk5 -= dt) <= 0) fz5_begin(e);
#ifndef NXDK
        if (((int)(s_fz.t / 10)) != ((int)((s_fz.t - dt) / 10))) { printf("FALZ P5 %.0f s: form 3 HP %.0f / %.0f\n", s_fz.t, e->hp, e->maxhp); fflush(stdout); }
#endif
        return;
    }
    // beaten: shudder, then the slow fade to white, AREA CLEAR
    s_fz.tt += dt; P.invuln = MAXF(P.invuln, 0.5f); s_fz.up = 0; s_fz.tell = 0;
    if (e && s_fz.tt < 2.0f) fz_shudder(s_fz.tt, dt, e);
    if (s_fz.tt >= 1.6f) { s_fz.hold = 1; s_fz.flash = MAXF(s_fz.flash, MINF(1, (s_fz.tt - 1.6f) / 2.0f)); }
    if (s_fz.tt >= 2.0f && e) { e->alive = 0; s_alive_count--; s_kills++; s_boss_n++; s_boss_idx = -1; audio_sfx(SFX_BLAST); audio_sfx(SFX_LEVELUP); }
    if (s_fz.tt >= 3.8f) fz_win();
}
static void fz_update(float dt)
{
    if (!s_fz.on) return;
    s_fz.t += dt; s_fz.anim += dt; if (s_fz.phase > FZ_P1 || s_fz.trans) s_fz.tot += dt;
    if (s_fz.flash > 0 && !s_fz.hold) s_fz.flash = MAXF(0, s_fz.flash - dt * 1.6f);
    for (int b = 0; b < FZ_BIRDS; b++) {   // birds: drift over the field; scattered by the night, they fly off
        if (s_fz.scatter) { s_fz.by[b] -= 160 * dt; s_fz.bx[b] += s_fz.bv[b] * 4 * dt; }
        else { s_fz.bx[b] += s_fz.bv[b] * dt; if (fabsf(s_fz.bx[b]) > 620) s_fz.bv[b] = -s_fz.bv[b]; }
    }
#if defined(NXDK) && defined(CFG_TEST_AREA)
    { extern volatile u32 g_rg_debug[40]; g_rg_debug[32] = (u32)(s_fz.phase * 16 + s_fz.trans); g_rg_debug[33] = (u32)s_alive_count; }   // test ISOs: Falz phase for xemu memory checks
#endif
#ifndef NXDK
    { static int lp = -1, lt = -1; if (s_fz.phase != lp || s_fz.trans != lt) { printf("FALZ phase %d%s at run %.1f s (P %.0f,%.0f HP %.0f)\n", s_fz.phase, s_fz.trans ? " (transition)" : "", s_time, P.x - s_arena_cx, P.y - s_arena_cy, P.hp); fflush(stdout); lp = s_fz.phase; lt = s_fz.trans; } }
#endif
    fz_haz_update(dt);
    {   // transitions after phase 1: the camera leans toward him (the swirl, form 1 rising / breaking up, form 2)
        int look = s_fz.trans && s_fz.phase >= FZ_P2 && s_fz.phase <= FZ_P4;
        s_fz.camk = look ? MINF(1, s_fz.camk + dt * 1.6f) : MAXF(0, s_fz.camk - dt * 1.2f);
        if (look) { if (s_boss_idx >= 0 && s_en[s_boss_idx].alive) { s_fz.camx = s_en[s_boss_idx].x; s_fz.camy = s_en[s_boss_idx].y - 90; }
                    else { s_fz.camx = s_arena_cx; s_fz.camy = s_arena_cy + FZ_F1_Y * s_fz_ry - 90; } }
    }
    float ox, oy; fz_obelisk(&ox, &oy);
    float f1x = s_arena_cx, f1y = s_arena_cy + FZ_F1_Y * s_fz_ry;
    if (s_fz.skip && s_fz.phase == FZ_P1 && !s_fz.trans) { s_fz.trans = 1; s_fz.tt = 2.95f; s_fz.scatter = 1; }   // PC test jump
    if (s_fz.trans || s_fz.phase != FZ_P1) s_boss_wait = 0;   // the fight is on: the run clock goes (0.9.9.2: it stood still until he was beaten)
    switch (s_fz.phase) {
    case FZ_P1:
        if (!s_fz.trans) {
            if (dist2(P.x, P.y, ox, oy + 30) < CFG_FZ_OBELISK_R * CFG_FZ_OBELISK_R) {   // it starts
                s_fz.trans = 1; s_fz.tt = 0; s_fz.scatter = 1;
                audio_music(NULL); audio_sfx_ex(SFX_BLAST, 150, 0.45f, 0); s_shake = 0.6f;
                s_bf_t0 = s_time;
            }
            break;
        }
        s_fz.tt += dt;
        s_fz.night = CLAMP((s_fz.tt - 0.3f) / 1.5f, 0.0f, 1.0f);
        s_fz.ring = MAXF(0, (s_fz.tt - 0.4f) * 650);
        s_fz.obel_a = s_fz.tt < 0.8f ? 1 : s_fz.tt < 1.7f ? (((int)(s_fz.tt * 14)) & 1 ? 0.9f : 0.25f) : 0;
        if (s_fz.tt >= 2.4f && !s_fz.music) { s_fz.music = 1; audio_music_volume(150); audio_music("falz.adx"); }
        if (s_fz.tt >= 3.0f) {
            s_fz.phase = FZ_P2; s_fz.trans = 0; s_fz.t = 0; s_fz.spawn_t = 0.3f; s_fz.p2_blast = 3.0f;
            if (!s_fz.music) { s_fz.music = 1; audio_music_volume(150); audio_music("falz.adx"); }
            if (s_fz.skip >= 3) s_fz.dmg = s_fz.goal;
        }
        break;
    case FZ_P2:
        if (!s_fz.trans) {
            if ((s_fz.spawn_t -= dt) <= 0) { s_fz.spawn_t = CFG_FZ_DARV_RING_CD; fz_darvant_ring(CFG_FZ_DARV_RING_N, 340, CFG_FZ_DARV_CAP); }
            if ((s_fz.p2_blast -= dt) <= 0) {   // 0.9.32: the obelisk answers too - a blast on you, one next to you
                s_fz.p2_blast = CFG_FZ_P2_BLAST_CD;
                for (int k = 0; k < 2; k++) {
                    float x = P.x, y = P.y;
                    if (k) { float a = rng_range(0, 2 * PI_F); x += cosf(a) * 110; y += sinf(a) * 110 * VO_CP; }
                    arena_hold(&x, &y, 20, 30);
                    fzh_add(FZH_BLAST, x, y, 0, 0, 64 * (is_ult() ? CFG_ULT_FZ_BLAST_R : 1), 1.3f + k * 0.15f, 0.2f, fz_dmg_base() * CFG_ATK_FZ2_BLAST);
                }
                audio_sfx_ex(SFX_WARNING, 70, 1.5f, 0);
            }
            if (s_fz.dmg >= s_fz.goal) {   // enough: they freeze and are pulled into the swirl
                s_fz.trans = 1; s_fz.tt = 0; s_fz.dmg = s_fz.goal;
                for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && s_en[k].type == E_DARVANT) s_en[k].frozen = 10;
                fz_clear_attacks();   // (0.9.9.2: a marked blast still went off during the change)
                audio_music(NULL); audio_sfx(SFX_WARNING); s_shake = 0.4f;
                s_bf_p2 = s_time; s_fz.tot2 = s_fz.tot;
            }
            break;
        }
        s_fz.tt += dt;
        s_fz.swirl = MINF(1, s_fz.tt / 1.2f);
        for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && s_en[k].type == E_DARVANT) {
            Enemy *e = &s_en[k]; float pull = MINF(1, dt * (1.5f + s_fz.tt * 3));
            e->x += (f1x - e->x) * pull; e->y += (f1y - e->y) * pull; e->frozen = 10;
            if (s_fz.tt > 0.5f && dist2(e->x, e->y, f1x, f1y) < 40 * 40) { e->alive = 0; s_alive_count--; }   // swallowed (no loot)
        }
        if (s_fz.tt >= 2.0f && s_boss_idx < 0) {   // form 1 rises out of it
            for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && s_en[k].type == E_DARVANT) { s_en[k].alive = 0; s_alive_count--; }
            s_boss_idx = fz_spawn_form(E_DARK_FALZ, f1x, f1y);
            s_fz.dark = 1; s_shake = 0.8f;
            audio_sfx(SFX_BLAST); audio_sfx(SFX_WARNING);
            part_burst(PT_GLOW, f1x, f1y, 40, RGB(140, 70, 220), 40, 40, 260, 80, 300, 0.8f, 14, 60);
        }
        if (s_fz.dark > 0) s_fz.dark = MAXF(0, s_fz.dark - dt * 0.9f);
        if (s_fz.tt >= 3.6f) {
            s_fz.phase = FZ_P3; s_fz.trans = 0; s_fz.t = 0; s_fz.swirl = 0;
            s_fz.atk_blast = 1.2f; s_fz.atk_ice = 3.0f; s_fz.atk_orb = 2.0f; s_fz.atk_darv = 3.0f;
            audio_music_volume(150); audio_music("falz.adx");
            if (s_fz.skip >= 4 && s_boss_idx >= 0) fz_boss_down(s_boss_idx);
        }
        break;
    case FZ_P3: {
        Enemy *e = s_boss_idx >= 0 && s_en[s_boss_idx].alive ? &s_en[s_boss_idx] : NULL;
        if (s_fz.dark > 0) s_fz.dark = MAXF(0, s_fz.dark - dt * 0.9f);
        if (!s_fz.trans) { if (e) fz_attack(e, dt, 0); break; }
        // transformation: he shudders, white flash, the arena falls away, form 2 bursts out
        s_fz.tt += dt;
        if (e && s_fz.tt < 1.8f) fz_shudder(s_fz.tt, dt, e);
        if (s_fz.tt >= 1.4f && s_fz.tt < 1.8f) { s_fz.hold = 1; s_fz.flash = MAXF(s_fz.flash, (s_fz.tt - 1.4f) / 0.4f); }
        if (s_fz.tt >= 1.8f && !s_fz.form2) {
            s_fz.form2 = 1; s_fz.hold = 0; s_fz.flash = 1;
            if (e) { e->alive = 0; s_alive_count--; s_kills++; s_boss_n++; }
            s_boss_idx = fz_spawn_form(E_FALZ2, f1x, f1y);
            s_fz.ang = -PI_F / 2;
            audio_sfx(SFX_BLAST); s_shake = 0.9f;
            audio_music_volume(150); audio_music("falz2.adx");
        }
        if (s_fz.form2 && s_boss_idx >= 0) {   // flies out to his circle
            Enemy *f = &s_en[s_boss_idx]; float k = MINF(1, (s_fz.tt - 1.8f) / 1.4f);
            f->tx = f1x + (s_arena_cx + cosf(s_fz.ang) * s_fz_rx * FZ_ORBIT - f1x) * k;
            f->ty = f1y + (s_arena_cy + sinf(s_fz.ang) * s_fz_ry * FZ_ORBIT - f1y) * k;
        }
        if (s_fz.tt >= 3.3f) {
            s_fz.phase = FZ_P4; s_fz.trans = 0; s_fz.t = 0;
            s_fz.atk_blast = 1.4f; s_fz.atk_ice = 2.4f; s_fz.atk_orb = 1.0f;
            s_fz.odir = 1; s_fz.turn_t = rng_range(CFG_FZ_TURN_MIN, CFG_FZ_TURN_MAX); s_fz.stop_t = 0;
            if (s_fz.skip >= 5 && is_ult() && s_boss_idx >= 0) fz_boss_down(s_boss_idx);   // PC test jump to phase 5
        }
        break; }
    case FZ_P4: {
        Enemy *e = s_boss_idx >= 0 && s_en[s_boss_idx].alive ? &s_en[s_boss_idx] : NULL;
        if (!s_fz.trans) {
            if (!e) break;
            // 0.9.32: every few s he stops on his circle (a shudder of light), then flies the other way
            if (s_fz.stop_t > 0) { if ((s_fz.stop_t -= dt) <= 0) s_fz.odir = -s_fz.odir; }
            else if ((s_fz.turn_t -= dt) <= 0) {
                s_fz.stop_t = CFG_FZ_STOP_SECS; s_fz.turn_t = rng_range(CFG_FZ_TURN_MIN, CFG_FZ_TURN_MAX);
                s_part_foe = 1; part_burst(PT_GLOW, e->x, e->y - 60, 20, RGB(200, 120, 255), 14, 40, 200, 40, 160, 0.5f, 8, 80); s_part_foe = 0;
                audio_sfx_ex(SFX_WARNING, 90, 0.8f, (int)(e->x - P.x) / 2);
            }
            if (s_fz.stop_t <= 0) s_fz.ang += s_fz.odir * CFG_FZ_ORBIT_SPEED4 * dt;
            e->tx = s_arena_cx + cosf(s_fz.ang) * s_fz_rx * FZ_ORBIT; e->ty = s_arena_cy + sinf(s_fz.ang) * s_fz_ry * FZ_ORBIT;
            fz_attack(e, dt, 1); fz_trail_update(e, dt);
#ifndef NXDK
            if (((int)(s_fz.t / 10)) != ((int)((s_fz.t - dt) / 10))) { printf("FALZ P4 %.0f s: form 2 HP %.0f / %.0f, you %.0f px from him\n", s_fz.t, e->hp, e->maxhp, sqrtf(dist2(P.x, P.y, e->x, e->y))); fflush(stdout); }
#endif
            break;
        }
        // beaten: shudder, then a slow fade to white
        s_fz.tt += dt; P.invuln = MAXF(P.invuln, 0.5f);
        if (e && s_fz.tt < 2.0f) fz_shudder(s_fz.tt, dt, e);
        if (s_fz.tt >= 1.6f) { s_fz.hold = 1; s_fz.flash = MAXF(s_fz.flash, MINF(1, (s_fz.tt - 1.6f) / 2.0f)); }
        if (s_fz.tt >= 2.0f && e) { e->alive = 0; s_alive_count--; s_kills++; s_boss_n++; s_boss_idx = -1; audio_sfx(SFX_BLAST); audio_sfx(SFX_LEVELUP); }
        if (is_ult()) {   // Ultimate: in the white, form 3's sprites replace the stage's, then phase 5
            if (s_fz.tt >= 2.0f && !s_fz.pack5) { s_fz.pack5 = 1; gfx_packs_falz3(1); gfx_falz_glyph_load();
#ifndef NXDK
                printf("FZ5 PACK swap at %.1f s\n", s_time); fflush(stdout);
#endif
            }
            if (s_fz.tt >= 3.8f) fz5_start();
            break;
        }
        if (s_fz.tt >= 3.8f) fz_win();
        break; }
    case FZ_P5: fz5_update(dt); break;
    case FZ_WON: if (s_fz.flash > 0) s_fz.flash = MAXF(0, s_fz.flash + dt * 0.95f); break;   // the white fades back slowly (~1.5 s) onto the platform and the exit portal
    }
}
// the room + what lies on its floor (telegraphs, the swirl, the obelisk's glow)
static void fz_draw_room(void)
{
    FalzView v = { 0 };
    v.mode = s_fz.phase == FZ_P1 ? 0 : (s_fz.phase >= FZ_P4 || s_fz.form2) ? 2 : 1;
    v.night = s_fz.night; v.ring = s_fz.ring; v.t = s_fz.anim;
    float ox, oy; fz_obelisk(&ox, &oy); v.rx = ox - s_arena_cx; v.ry = (oy - s_arena_cy) / VO_CP;
    v.par = (int)((s_cam_x - (s_arena_cx - SCREEN_W / 2)) * 0.15f) + 85;
    v.gone = s_fz.glyph;   // Ultimate phase 5 (and its win): the platform fades away as the glyph comes in (PSO: the glyph is his floor)
    gfx_falz_room((int)s_arena_cx - s_cam_x, (int)s_arena_cy - s_cam_y, &v);
    if (s_fz.glyph > 0) gfx_falz_rainbow(s_fz.anim * 14 + v.par, (int)(s_fz.glyph * 256));   // the sky turns to PSO's scrolling rainbow
    if (s_fz.glyph > 0)   // Ultimate phase 5 (and its win): PSO's form 3 floor glyph over the sky, still; brighter while he is risen
        gfx_falz_glyph((int)s_arena_cx - s_cam_x, (int)s_arena_cy - s_cam_y, (int)(s_fz.glyph * (s_fz.up > 0 ? 256 : 225)));
    if (s_fz.phase == FZ_P1 && !s_fz.trans) {   // the obelisk glows softly: walk up to it
        float p = 0.5f + 0.5f * sinf(s_fz.anim * 2.2f);
        gfx_ellipse_blend((int)ox - s_cam_x, (int)oy - s_cam_y + 4, 90, 32, RGB(255, 240, 180), (int)(30 + 30 * p));
    }
}
static void fz_draw_ground(void)
{
    for (int k = 0; k < MAX_FZH; k++) {
        const FzHaz *h = &s_fzh[k];
        if (!h->alive) continue;
        float w = MINF(1, h->t / h->warn);
        int sx = (int)h->x - s_cam_x, sy = (int)h->y - s_cam_y;
        if (h->kind == FZH_GRANTS) {   // a cream ring that fills, then the pillar of light (drawn over everything in fz_draw_over)
            if (h->t >= h->warn) continue;
            int rx = (int)h->r, ry = (int)(h->r * VO_CP), on = w < 0.7f || ((int)(h->t * 16) & 1);
            gfx_ellipse_blend(sx, sy, (int)(rx * w), (int)(ry * w), RGB(255, 230, 160), (int)(40 + 70 * w));
            gfx_glow_ring(sx, sy, rx, 2, (int)(VO_CP * 256), on ? RGB(255, 240, 190) : RGB(150, 120, 70));
            continue;
        }
        if (h->kind == FZH_SLASH) {   // a violet lane while it warns, a white cut when it lands
            float ex = (float)((int)h->x2 - s_cam_x), ey = (float)((int)h->y2 - s_cam_y);
            if (h->t < h->warn) {
                gfx_beam_across((float)sx, (float)sy, ex, ey, 2 * h->r * (0.3f + 0.7f * w), gfx_col_scale(RGB(150, 60, 200), (int)(80 + 130 * w)), 0.5f);
                if (w > 0.6f && ((int)(h->t * 16) & 1)) gfx_beam((float)sx, (float)sy, ex, ey, 1.0f, RGB(240, 200, 255));
            } else {
                float k = 1 - (h->t - h->warn) / h->fire;
                gfx_beam_across((float)sx, (float)sy, ex, ey, 2 * h->r * k, RGB(200, 140, 255), 0.6f);
                gfx_beam((float)sx, (float)sy, ex, ey, 8 * k + 1, RGB(255, 245, 255));
            }
            continue;
        }
        if (h->kind == FZH_BLAST) {
            if (h->t >= h->warn) continue;
            int rx = (int)h->r, ry = (int)(h->r * VO_CP), on = w < 0.7f || ((int)(h->t * 16) & 1);
            gfx_ellipse_blend(sx, sy, (int)(rx * w), (int)(ry * w), RGB(255, 60, 30), (int)(50 + 70 * w));   // fills toward the burst
            gfx_glow_ring(sx, sy, rx, 2, (int)(VO_CP * 256), on ? RGB(255, 90, 50) : RGB(140, 30, 20));
        } else {   // ice lane: edges + a faint fill while it warns, a bright frozen streak when it fires
            float ex = (float)((int)h->x2 - s_cam_x), ey = (float)((int)h->y2 - s_cam_y);
            if (h->t < h->warn) {
                gfx_beam_across((float)sx, (float)sy, ex, ey, 2 * h->r * (0.4f + 0.6f * w), gfx_col_scale(RGB(60, 120, 170), (int)(90 + 120 * w)), 0.5f);
                if (w > 0.6f && ((int)(h->t * 16) & 1)) gfx_beam((float)sx, (float)sy, ex, ey, 1.0f, RGB(200, 240, 255));
            } else {
                gfx_beam_across((float)sx, (float)sy, ex, ey, 2 * h->r, RGB(120, 200, 255), 0.6f);
                gfx_beam((float)sx, (float)sy, ex, ey, 6, RGB(220, 245, 255));
            }
        }
    }
    if (s_fz.swirl > 0 || (s_fz.phase == FZ_P2 && s_fz.trans)) {   // the dark swirl at the back
        int cx = (int)s_arena_cx - s_cam_x, cy = (int)(s_arena_cy + FZ_F1_Y * s_fz_ry) - s_cam_y;
        float k = s_fz.swirl * (s_fz.phase == FZ_P3 ? MAXF(0, 1 - s_fz.t) : 1);
        gfx_ellipse_blend(cx, cy, (int)(150 * k), (int)(56 * k), RGB(10, 0, 20), (int)(200 * k));
        for (int q = 0; q < 3; q++) { int r = (int)((60 + q * 40 + fmodf(s_fz.anim * 70, 40)) * k); gfx_glow_ring(cx, cy, r, 2, (int)(VO_CP * 256), RGB(120, 60, 200)); }
    }
}
static void fz_draw_obelisk(void)
{
    if (s_spr_obelisk == -2) { s_spr_obelisk = gfx_sprite_id("rprop_obelisk_0"); s_spr_bird = gfx_sprite_id("rprop_bird_0"); }
    if (s_fz.obel_a <= 0 || s_spr_obelisk < 0) return;
    float ox, oy; fz_obelisk(&ox, &oy);
    if (s_fz.obel_a >= 1) gfx_sprite(s_spr_obelisk, (int)ox - s_cam_x, (int)oy - s_cam_y, SPR_NORMAL);
    else gfx_sprite_blend(s_spr_obelisk, (int)ox - s_cam_x, (int)oy - s_cam_y, (int)(s_fz.obel_a * 255));
}
// Ultimate (PSO TBoss4Zanzo): form 2 leaves fading afterimages as it flies its circle
#define FZ_TRAIL 3
static float s_fz_trail[FZ_TRAIL][2], s_fz_trail_t; static int s_fz_trail_n;
static void fz_trail_update(const Enemy *e, float dt)
{
    if (!is_ult() || (s_fz_trail_t -= dt) > 0) return;
    s_fz_trail_t = 0.09f;
    for (int k = FZ_TRAIL - 1; k > 0; k--) { s_fz_trail[k][0] = s_fz_trail[k - 1][0]; s_fz_trail[k][1] = s_fz_trail[k - 1][1]; }
    s_fz_trail[0][0] = e->x; s_fz_trail[0][1] = e->y; if (s_fz_trail_n < FZ_TRAIL) s_fz_trail_n++;
}
static void fz_draw_over(void)   // birds, the white flash / fade, the black of form 1's rise
{
    if (s_fz.phase == FZ_P1 && s_spr_bird >= 0)
        for (int b = 0; b < FZ_BIRDS; b++) { int x = (int)(s_arena_cx + s_fz.bx[b]) - s_cam_x, y = (int)(s_arena_cy + s_fz.by[b]) - s_cam_y + (int)(6 * sinf(s_fz.anim * 3 + b));
            if (y > -40) gfx_sprite_ex(s_spr_bird, x, y, SPR_NORMAL, s_fz.bv[b] < 0); }
    for (int k = 0; k < MAX_FZH; k++) {   // phase 5: Grants pillars, over everything (you stand in the light)
        const FzHaz *h = &s_fzh[k];
        if (!h->alive || h->kind != FZH_GRANTS || h->t < h->warn) continue;
        float q = (h->t - h->warn) / h->fire, a = q < 0.2f ? q / 0.2f : 1 - (q - 0.2f) / 0.8f;
        int sx = (int)h->x - s_cam_x, sy = (int)h->y - s_cam_y, w = (int)(h->r * (0.8f + 0.4f * a));
        gfx_beam_across((float)sx, (float)sy, (float)sx, (float)(sy - 420), (float)w * 2, gfx_col_scale(RGB(255, 230, 160), (int)(200 * a)), 0.4f);
        gfx_beam((float)sx, (float)sy, (float)sx, (float)(sy - 420), w * 0.5f * a + 1, gfx_col_scale(RGB(255, 255, 235), (int)(255 * a)));
        gfx_ellipse_blend(sx, sy, w, (int)(w * VO_CP), RGB(255, 245, 210), (int)(160 * a));
    }
    if (s_fz.dark > 0) gfx_dim(RGB(0, 0, 0), (int)(MINF(1, s_fz.dark) * 200));
    if (s_fz.flash > 0) gfx_dim(RGB(255, 255, 255), (int)(MINF(1, s_fz.flash) * 255));
}

static void vo_draw_room(void)
{
    int cx = (int)s_arena_cx - s_cam_x, cy = (int)s_arena_cy - s_cam_y, dark = vo_dark();
    gfx_vo_room(cx, cy, dark);
    if (dark) return;
    for (int w = 0; w < 3; w++) {
        if (s_vo.broken[w]) { gfx_vo_layer(VO_BROKE0 + w, cx, cy, 0, SCREEN_H); continue; }
        if (s_vo.on && s_vo.phase == 1 && s_vo.face == w) {
            int fl = vo_part_alive(s_vo.scr_e, E_VO_SCREEN) && s_en[s_vo.scr_e].flash > 0;
            if (s_vo.sub_t < 0.3f && ((int)(s_vo.sub_t * 20) & 1)) continue;   // flickers on
            gfx_vo_layer(VO_RED0 + w, cx, cy, fl ? 1 : 0, SCREEN_H);
        }
    }
}
static void vo_draw_piece(int k)   // 0-5 pillar, 6 body
{
    int cx = (int)s_arena_cx - s_cam_x, cy = (int)s_arena_cy - s_cam_y;
    if (k == 6) {
        float p = s_vo.phase == 2 ? 1 : s_vo.sub == VO_LIGHTS ? MINF(1, s_vo.sub_t / 2.6f) : 0;
        if (p <= 0) return;
        p = 1 - (1 - p) * (1 - p);
        int fl = s_boss_idx >= 0 && s_en[s_boss_idx].alive && s_en[s_boss_idx].flash > 0, mode = fl ? 1 : 0;
        float a = 1;
        if (s_vo.dead) {   // beaten (0.9.3): fades out over VO_FADE s so the exit portal under him shows
            a = 1 - (s_anim - s_vo.dead_t) / VO_FADE;
            if (a <= 0) return;
            mode = 0x100 | (int)(a * 255);
        }
        gfx_ellipse_blend(cx, cy, (int)(150 * p), (int)(46 * p), RGB(0, 0, 0), (int)(110 * p * a));
        gfx_vo_layer(VO_BODY, cx, cy - 18 - (int)((1 - p) * 360) + (int)(4 * sinf(s_anim * 2)), mode, SCREEN_H);
        return;
    }
    if (s_vo.pil_h[k] <= 0) return;
    float px, py; vo_pillar_pos(k, &px, &py);
    int sx = (int)px - s_cam_x, ay = (int)py - s_cam_y + 6, h = gfx_vo_layer_h(VO_PILLAR);
    int red = s_vo.red == k && vo_part_alive(s_vo.pil_e, E_VO_PILLAR);
    int fl = red && s_en[s_vo.pil_e].flash > 0;
    gfx_ellipse_blend(sx, ay - 3, (int)(28 * s_vo.pil_h[k]), (int)(9 * s_vo.pil_h[k]), RGB(0, 0, 0), 90);
    gfx_vo_layer(red ? VO_PILLAR_RED : VO_PILLAR, sx, ay + (int)((1 - s_vo.pil_h[k]) * h), fl ? 1 : 0, ay);
    if (red) {   // charge: a glow on its head that grows, and an HP bar
        float c = s_vo.charge / CFG_VO_PILLAR_CHARGE;
        gfx_glow(sx, ay - h + 22, 8 + (int)(14 * c), csc(RGB(255, 60, 40), 0.35f + 0.5f * c * (0.8f + 0.2f * sinf(s_anim * 20))));
        const Enemy *e = &s_en[s_vo.pil_e];
        gfx_rect(sx - 26, ay - h - 12, 52, 5, RGB(30, 10, 10)); gfx_rect(sx - 26, ay - h - 12, (int)(52 * e->hp / e->maxhp), 5, RGB(255, 70, 50));
        gfx_rect(sx - 26, ay - h - 6, (int)(52 * c), 2, RGB(140, 200, 255));
    }
}
static void draw_bolt_lightning(int x0, int y0, int x1, int y1, u32 c, float k);
static void vo_bolt(int x0, int y0, int x1, int y1, u32 col, int bright)
{
    if (bright) { draw_bolt_lightning(x0, y0, x1, y1, col, 1); return; }   // the shock (effects pass 2026-12-14)
    int px = x0, py = y0;   // the warning arc: faint and thin
    for (int s = 1; s <= 10; s++) {
        float t = s / 10.0f; int nx = x0 + (int)((x1 - x0) * t) + (s < 10 ? rng_int(23) - 11 : 0), ny = y0 + (int)((y1 - y0) * t) + (s < 10 ? rng_int(15) - 7 : 0);
        gfx_beam((float)px, (float)py, (float)nx, (float)ny, 1.2f, col);
        px = nx; py = ny;
    }
}
static void vo_draw_over(void)
{
    int cx = (int)s_arena_cx - s_cam_x, cy = (int)s_arena_cy - s_cam_y;
    if (s_vop.st) {   // Ultimate electric prison: a glowing square (warning), then crackling bars
        int x0 = (int)(s_vop.x - CFG_VO_PRISON_HALF) - s_cam_x, x1 = (int)(s_vop.x + CFG_VO_PRISON_HALF) - s_cam_x;
        int y0 = (int)(s_vop.y - CFG_VO_PRISON_HALF) - s_cam_y - 14, y1 = (int)(s_vop.y + CFG_VO_PRISON_HALF) - s_cam_y - 14;
        float w = s_vop.st == 1 ? s_vop.t / CFG_VO_PRISON_TELL : 1;
        u32 c = s_vop.st == 1 ? ((w > 0.7f && ((int)(s_anim * 16) & 1)) ? RGB(255, 255, 160) : gfx_col_scale(RGB(255, 220, 80), (int)(90 + 160 * w))) : RGB(140, 200, 255);
        float th = s_vop.st == 1 ? 1 + 2 * w : 3;
        gfx_beam((float)x0, (float)y0, (float)x1, (float)y0, th, c); gfx_beam((float)x0, (float)y1, (float)x1, (float)y1, th, c);
        gfx_beam((float)x0, (float)y0, (float)x0, (float)y1, th, c); gfx_beam((float)x1, (float)y0, (float)x1, (float)y1, th, c);
        if (s_vop.st == 2) for (int k = 0; k < 4; k++) if (((int)(s_anim * 12) + k) & 1) { int bx = x0 + (x1 - x0) * k / 3; vo_bolt(bx, y0, bx, y1, RGB(120, 180, 255), 1); }
    }
    if (s_vo.red >= 0 && vo_part_alive(s_vo.pil_e, E_VO_PILLAR) && s_vo.charge > CFG_VO_PILLAR_CHARGE - 1.5f && ((int)(s_anim * 15) & 1)) {   // about to shock: a faint arc
        float px, py; vo_pillar_pos(s_vo.red, &px, &py);
        vo_bolt((int)px - s_cam_x, (int)py - s_cam_y - 92, (int)P.x - s_cam_x, (int)P.y - s_cam_y - 30, RGB(90, 120, 200), 0);
    }
    if (s_vo.zap_t > 0) vo_bolt((int)s_vo.zx - s_cam_x, (int)s_vo.zy - s_cam_y, (int)P.x - s_cam_x, (int)P.y - s_cam_y - 30, RGB(150, 210, 255), 1);
    if (s_vo.phase == 2 && s_boss_idx >= 0 && s_en[s_boss_idx].alive && s_vo.las_t < VO_LAS_WARM + VO_LAS_FIRE) {
        float a0; int n = vo_beams(&a0), fire = s_vo.las_t >= VO_LAS_WARM;
        int nx = cx, ny = cy - 58;   // the nose
        for (int b = 0; b < n; b++) {
            float a = vo_beam_angle(b, n, a0), ca = cosf(a), sa = sinf(a);
            int fx = cx + (int)(ca * 60), fy = cy + (int)(sa * 60 * VO_CP), r = 60;   // where it meets the floor, then to the wall
            for (; r < 700; r += 8) { float x = s_arena_cx + ca * r, y = s_arena_cy + sa * r * VO_CP, x2 = x, y2 = y; vo_hold(&x2, &y2, 0, 0); if (fabsf(x2 - x) + fabsf(y2 - y) > 1) break; }
            int ex = cx + (int)(ca * r), ey = cy + (int)(sa * r * VO_CP);
            if (!fire) { if ((int)(s_vo.las_t * 14) & 1) gfx_beam((float)fx, (float)fy, (float)ex, (float)ey, 1.2f, RGB(150, 30, 50)); continue; }
            gfx_beam((float)fx, (float)fy, (float)ex, (float)ey, 5.0f, RGB(230, 40, 90));    // photon laser: red body, white core
            gfx_beam((float)fx, (float)fy, (float)ex, (float)ey, 1.3f, RGB(255, 230, 235));
            gfx_beam((float)nx, (float)ny, (float)fx, (float)fy, 2.0f, RGB(255, 140, 170));
            gfx_glow(fx, fy, 12, RGB(200, 40, 90));
            gfx_glow(ex, ey, 9 + ((int)(s_anim * 30) & 3), RGB(255, 120, 150));   // where it burns the wall
        }
    }
}

// enemies of one type within r of a point (Bulclaw keeps its Claws to 8)
static int near_count(float x, float y, float r, int type)
{
    int n = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) if (s_en[i].alive && s_en[i].type == type && dist2(s_en[i].x, s_en[i].y, x, y) < r * r) n++;
    return n;
}
// a Hildebear or Delsaber in the air
static int leaping(const Enemy *e) { int b; return e->state == 1 && ((b = g_enemies[e->type].behavior) == B_HILDE || b == B_DELSABER); }
// a landing mark is up: Hildebear in the air, Delsaber from its crouch on, as long as it can still get there
static int leap_marked(const Enemy *e)
{
    int b = g_enemies[e->type].behavior;
    return !e->lost && ((b == B_HILDE && e->state == 1) || (b == B_DELSABER && e->state));
}
// the foes' attack warnings, over the floor: Delsaber's and Hildebear's landing marks, Belra's smash, Chaos Bringer's lane,
// the Sorcerer's casting glow
static void ruins_telegraphs(void)
{
    for (int k = 0; k < MAX_ENEMIES; k++) {
        const Enemy *e = &s_en[k]; if (!e->alive) continue;
        int b = g_enemies[e->type].behavior, sx = (int)e->x - s_cam_x, sy = (int)e->y - s_cam_y;
        if (b == B_DELSABER && leap_marked(e)) {   // where it will land: a ring closing in, hot when it comes down
            int tx = (int)e->tx - s_cam_x, ty = (int)e->ty - s_cam_y; float w = e->state == 2 ? e->t2 / 1.0f : 0.45f + e->t2;
            gfx_glow_ring(tx, ty, R_DELSABER, 2, RING_SQ, RGB(200, 60, 50));
            gfx_glow_ring(tx, ty, R_DELSABER - (int)(40 * MINF(1, w)), 2, RING_SQ, ((int)(e->t2 * 16) & 1) && e->state == 1 ? RGB(255, 200, 160) : RGB(255, 80, 60));
        } else if (b == B_HILDE && leap_marked(e)) {   // where Hildebear comes down, for the whole leap (0.8 s)
            int tx = (int)e->tx - s_cam_x, ty = (int)e->ty - s_cam_y; float w = MINF(1, e->t2 / 0.8f);
            gfx_glow_ring(tx, ty, R_HILDE, 2, RING_SQ, RGB(230, 200, 140));
            gfx_glow_ring(tx, ty, R_HILDE - (int)(50 * w), 2, RING_SQ, (int)(e->t2 * 16) & 1 ? RGB(255, 245, 215) : RGB(230, 200, 140));
        } else if (b == B_BRINGER && e->state == 2) {   // the lane it will gallop down: two edges, a soft glow between, arrows once locked
            float len = 430 * 1.1f, nx = -e->ty * 30, ny = e->tx * 30; int x1 = sx + (int)(e->tx * len), y1 = sy + (int)(e->ty * len);
            int locked = e->t2 >= 0.55f, on = locked && ((int)(e->t2 * 20) & 1);
            u32 ec = locked ? (on ? RGB(255, 80, 60) : RGB(200, 50, 40)) : RGB(130, 40, 30);
            gfx_beam((float)sx, (float)sy, (float)x1, (float)y1, 30.0f, locked ? RGB(90, 15, 10) : RGB(45, 10, 8));
            gfx_beam(sx + nx, sy + ny, x1 + nx, y1 + ny, 1.6f, ec); gfx_beam(sx - nx, sy - ny, x1 - nx, y1 - ny, 1.6f, ec);
            if (locked) for (int q = 1; q <= 5; q++) {   // chevrons running down the lane
                float d = fmodf(q * 90 + e->t2 * 300, len - 40) + 30, cx = sx + e->tx * d, cy = sy + e->ty * d;
                gfx_beam(cx - e->tx * 14 + nx * 0.5f, cy - e->ty * 14 + ny * 0.5f, cx, cy, 1.4f, RGB(255, 140, 110));
                gfx_beam(cx - e->tx * 14 - nx * 0.5f, cy - e->ty * 14 - ny * 0.5f, cx, cy, 1.4f, RGB(255, 140, 110));
            }
        } else if (b == B_BELRA && e->state == 2 && dist2(e->x, e->y, P.x, P.y) < 130 * 130) {   // about to smash: the floor it will hit
            float w = MINF(1, e->t2 / 0.6f); gfx_glow_ring(sx, sy, R_BELRA, 2, RING_SQ, RGB(200, 140, 60)); gfx_glow_ring(sx, sy, R_BELRA - (int)(60 * w), 2, RING_SQ, RGB(255, 190, 90));
        } else if (b == B_SORCERER && e->state == 2) {   // the spell gathering in his hands, in its colour
            int sp = (int)e->ty % 3; u32 c = sp == 0 ? RGB(255, 120, 40) : sp == 1 ? RGB(130, 210, 255) : RGB(255, 230, 80);
            int r = 6 + (int)(10 * MINF(1, e->t2 / 0.7f)); gfx_glow(sx, sy - 50, r + 4, c); gfx_glow(sx, sy - 50, r / 2 + 2, RGB(255, 255, 255));
        }
    }
}
#ifndef NXDK
// PC test (RS_HITAREA=1): 48 dots round every live round warning, where in_ring turns from hit to miss
static void hitarea_dots(float x, float y, float r)
{
    for (int k = 0; k < 48; k++) {
        float a = k * 2 * PI_F / 48, ca = cosf(a), sa = sinf(a), in = 0, out = r * 2;
        for (int q = 0; q < 12; q++) { float m = (in + out) / 2; if (in_ring(P.x - ca * m, P.y - sa * m, r)) in = m; else out = m; }   // you, m px out at this angle
        gfx_rect((int)floorf(x + ca * in + 0.5f) - s_cam_x - 1, (int)floorf(y + sa * in + 0.5f) - s_cam_y - 1, 2, 2, RGB(90, 255, 120));
    }
}
static void hitarea_draw(void)
{
    for (int k = 0; k < MAX_ENEMIES; k++) {
        const Enemy *e = &s_en[k]; if (!e->alive) continue;
        int b = g_enemies[e->type].behavior;
        if (leap_marked(e)) hitarea_dots(e->tx, e->ty, b == B_HILDE ? R_HILDE : R_DELSABER);
        else if (b == B_BELRA && e->state == 2 && dist2(e->x, e->y, P.x, P.y) < 130 * 130) hitarea_dots(e->x, e->y, R_BELRA);
    }
    for (int k = 0; k < MAX_HAZ; k++) {
        const Hazard *h = &s_hz[k]; if (!h->alive) continue;
        if ((h->kind == HZ_JUNK || h->kind == HZ_FIRE) && h->t < h->warn) hitarea_dots(h->x, h->y, R_ROCK);
        else if ((h->kind == HZ_DARK && h->t < h->warn) || (h->kind == HZ_FROST && h->t >= h->warn)) hitarea_dots(h->x, h->y, h->r);
    }
}
#endif
// ------------------------------------------------------------------ update
// Knockback that never carries an enemy through rock, scenery or an arena wall (0.9.3: hits pushed them through, and
// frozen enemies skipped the scenery check entirely). The push is applied in steps no longer than half the enemy's
// radius, so the distance-field push-out always sees which side it came from; after each step a walker is pushed out
// of what it touched and the push into that surface is cancelled (it slides along). In an arena the adds are held
// inside its walls like the boss. Walkers also get the scenery check here every frame, so frozen ones crowded
// against a wall by the others stay out of it.
static void enemy_knock_move(Enemy *e, const EnemyDef *d, float dt)
{
    int walker = ground_walker(d), held = s_arena && !d->boss && d->behavior != B_VOPART && d->behavior != B_FALZ;
    float mx = e->kx * dt, my = e->ky * dt, len = sqrtf(mx * mx + my * my), r = d->radius * 0.8f;
    if (!walker && !held) { e->x += mx; e->y += my; return; }   // flyers pass over the scenery
    int n = len > 0.01f ? 1 + (int)(len / MAXF(3.0f, MINF(r * 0.5f, 12.0f))) : 0;
    for (int s = 0; s < n; s++) {
        e->x += mx / n; e->y += my / n;
        float nx, ny;
        if (walker && prop_push(&e->x, &e->y, r, &nx, &ny)) {
            float vn = e->kx * nx + e->ky * ny;
            if (vn < 0) { e->kx -= vn * nx; e->ky -= vn * ny; mx = e->kx * dt; my = e->ky * dt; }   // keep only the slide
        }
        if (held) arena_hold(&e->x, &e->y, 20, 30);
    }
    if (walker && !n) prop_push(&e->x, &e->y, r, NULL, NULL);
}
// where a leap comes down: the player's spot, or as far toward it as the leap gets (reach px); never in rock (pulled back
// toward the foe until its middle is clear, then pushed out as far as the foe itself will be)
static void leap_mark(Enemy *e, float reach)
{
    float dx = P.x - e->x, dy = P.y - e->y, l = sqrtf(dx * dx + dy * dy) + 0.01f, d = MINF(l, reach);
    while (d > 8 && prop_blocked(e->x + dx / l * d, e->y + dy / l * d, 0)) d -= 8;
    e->tx = e->x + dx / l * d; e->ty = e->y + dy / l * d;
    prop_push(&e->tx, &e->ty, g_enemies[e->type].radius * 0.8f, NULL, NULL);
    e->lost = 0;
}
#ifndef NXDK
// PC test (RS_LEAPSTAT=1, tools/leaptest.js): how the leaps of Hildebear [0] and Delsaber [1] end, and why some end without a slam
enum { LEAP_ROCK, LEAP_PUSH, LEAP_OTHER, LEAP_OWN, LEAP_START };
static struct { float x, y, by[4]; } s_leap[MAX_ENEMIES];   // where each foe was at the last call, px it was moved by each cause in this leap
static struct { unsigned slams, miss[3], stay; float far; } s_leaps[2];   // stay = no slam, yet the mark was up to the end; far = most px between a mark and the foe that slammed there
static void leap_moved(int i, int by)   // what has moved foe i since the last call
{
    if (!s_leapstat) return;
    if (by == LEAP_START) memset(&s_leap[i], 0, sizeof(s_leap[i])); else s_leap[i].by[by] += sqrtf(dist2(s_en[i].x, s_en[i].y, s_leap[i].x, s_leap[i].y));
    s_leap[i].x = s_en[i].x; s_leap[i].y = s_en[i].y;
}
static void leap_done(int i, int slam, float off)   // off = px short of the mark; a miss that rock and pushes don't explain is "other"
{
    if (!s_leapstat) return;
    int k = g_enemies[s_en[i].type].behavior == B_DELSABER; const float *by = s_leap[i].by;
    if (slam) { s_leaps[k].slams++; s_leaps[k].far = MAXF(s_leaps[k].far, off); }
    else s_leaps[k].miss[by[LEAP_OTHER] >= MAXF(by[LEAP_ROCK], by[LEAP_PUSH]) || off > by[LEAP_ROCK] + by[LEAP_PUSH] + 8 ? LEAP_OTHER : by[LEAP_ROCK] >= by[LEAP_PUSH] ? LEAP_ROCK : LEAP_PUSH]++;
    s_leaps[k].stay += !slam && !s_en[i].lost;
}
#else
#define leap_moved(i, by)
#define leap_done(i, slam, off)
#endif
// The red box runners (0.9.8.4): they used to run straight away from you, into walls. Now they look for an open way out.
#define RUN_LOOK 110.0f      // px a runner looks ahead
#define RUN_BLINK_MIN 90.0f  // px of open ground the Mine's Sinow needs to blink (else it keeps running)
// px of clear ground from (x, y) toward (dx, dy), up to reach
static float run_clear(float x, float y, float dx, float dy, float reach, float r)
{
    float q = 0;
    while (q < reach && !prop_blocked(x + dx * (q + 10), y + dy * (q + 10), r)) q += 10;
    return MINF(q, reach);
}
// how far (px, on foot) a spot is from you
static float run_dist(float x, float y)
{
    float l = sqrtf(dist2(x, y, P.x, P.y));
    if (!walls_on() || !s_ff_ok) return l;
    int c = map_cell(), lx = (int)floorf(x / c) - s_ff_ox, ly = (int)floorf(y / c) - s_ff_oy;
    if (lx < 0 || ly < 0 || lx >= FF_N || ly >= FF_N || s_ff[ly * FF_N + lx] == FF_INF) return l;
    return MAXF(l, s_ff[ly * FF_N + lx] * 0.5f * c);
}
// the heading (e->tx, e->ty): of 16 ways the one that gets it farthest from you (flee) or closest to its stroll (wx, wy),
// looked up 8 times a second; a little loyalty to the current heading keeps it from dithering
static void runner_steer(Enemy *e, const EnemyDef *d, int flee, float *ux, float *uy, float dt)
{
    float r = d->radius * 0.8f, here = run_dist(e->x, e->y);
    if ((int)(e->t * 8) != (int)((e->t - dt) * 8) || (!e->tx && !e->ty)) {
        float best = -1e9f, bx = *ux, by = *uy;
        for (int k = 0; k < 16; k++) {
            float a = k * PI_F / 8, cx = cosf(a), cy = sinf(a), q = run_clear(e->x, e->y, cx, cy, flee ? RUN_LOOK : 50, r);
            float v = flee ? (run_dist(e->x + cx * q, e->y + cy * q) - here) / RUN_LOOK + 0.35f * (cx * e->tx + cy * e->ty)
                           : q / 50 + cx * *ux + cy * *uy;
            if (q < 10) v -= 2;
            if (v > best) { best = v; bx = cx; by = cy; }
        }
        e->tx = bx; e->ty = by;
    }
    *ux = e->tx; *uy = e->ty;
}
// the Mine's rare Sinow: blinks along open ground only, never through walls or over gaps; 0 = no room
static int runner_blink(Enemy *e, const EnemyDef *d)
{
    float best = 0, bx = 0, by = 0, r = d->radius + 2;
    for (int k = 0; k < 16; k++) {
        float a = k * PI_F / 8 + rng_range(-0.15f, 0.15f), cx = cosf(a), cy = sinf(a), q = run_clear(e->x, e->y, cx, cy, 200, r);
        if (q < RUN_BLINK_MIN) continue;
        float x = e->x + cx * q, y = e->y + cy * q, v = run_dist(x, y) + rng_range(0, 40);
        if (v > best && dist2(x, y, P.x, P.y) > 170 * 170) { best = v; bx = x; by = y; }
    }
    if (best <= 0) return 0;
    e->x = bx; e->y = by; e->tx = e->ty = 0;
    return 1;
}
static void update_enemies(float dt)
{
    float kdec = powf(0.86f, dt * 60);   // knockback decay: x0.86 per 1/60 s at any frame rate (was per frame, so 30 fps pushed twice as far)
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &s_en[i];
        if (!e->alive) continue;
        const EnemyDef *d = &g_enemies[e->type];
        e->flash -= dt; e->t += dt;
        if (e->confused > 0) e->confused -= dt;
        if (e->knock_cd > 0 && (e->knock_cd -= dt) <= 0) e->knock_m = 0;
        // knockback (wall-checked, 0.9.3) + decay
        leap_moved(i, LEAP_OTHER);
        enemy_knock_move(e, d, dt);
        leap_moved(i, LEAP_PUSH);
        e->kx *= kdec; e->ky *= kdec;
        if (leap_marked(e)) {   // rock or a push has put the mark out of reach: more to go than it can still fly + the 24 px a slam allows
            float r = 24 + (d->behavior == B_HILDE ? 380 * MAXF(0, 0.8f - dt - e->t2) : 520 * MAXF(0, 0.55f - dt - (e->state == 1 ? e->t2 : 0)));
            if (dist2(e->x, e->y, e->tx, e->ty) > r * r) e->lost = 1;
        }
        if (e->frozen > 0) { e->frozen -= dt; continue; }
        float dx = P.x - e->x, dy = P.y - e->y, l = sqrtf(dx * dx + dy * dy) + 0.001f;
        float ux = dx / l, uy = dy / l, spd = e->speed;
        if (s_ff_ok && ground_walker(d) && e->state != 1) flow_dir(e->x, e->y, &ux, &uy);   // around the Cave's rock (not mid-lunge)
        if (P.slow_r > 0 && l < P.slow_r && !d->boss) spd *= 1 - P.slow;   // Hard Shield / Shield of Delsaber aura
        if (e->confused > 0) { ux = cosf(e->t * 1.7f + i); uy = sinf(e->t * 1.3f + i); }
        if (e->state == 3 && (d->behavior == B_FLYER || d->behavior == B_NANO)) {   // swarm: straight across, gone once well past you
            if (l > 600 + VIEW_EXTRA && (e->x - P.x) * e->tx + (e->y - P.y) * e->ty > 0) { e->alive = 0; s_alive_count--; continue; }
            if (e->confused <= 0) { ux = e->tx; uy = e->ty; }
            spd *= 1.25f;
        }
        // recycle far enemies (not bosses/spawners)
        if (l > 760 + VIEW_EXTRA && !d->boss && d->behavior != B_SPAWNER && d->behavior != B_SWITCH && d->behavior != B_RAPPY_RARE && d->behavior != B_LILY) {
            float a = atan2f(P.fy, P.fx) + rng_range(-0.8f, 0.8f);
            e->x = P.x + cosf(a) * 430; e->y = P.y + sinf(a) * 330;
            push_out_of_view(&e->x, &e->y, 0);   // ahead of you, but never inside the view
            if (ground_walker(d)) wall_clear(&e->x, &e->y, d->radius + 4);
            continue;
        }
        switch (d->behavior) {
        case B_CHASE: break;
        case B_RAPPY: spd *= 0.6f + 0.8f * fabsf(sinf(e->t * 6)); break;
        case B_RAPPY_RARE:
            if (e->confused <= 0) {
                e->state = l < (e->state == 2 ? 300 : 260) ? 2 : 0;   // 2 = running from you, until it is well away
                if (e->state != 2) { ux = cosf(e->t * 0.7f + i); uy = sinf(e->t * 0.9f); spd *= 0.5f; }
                if (!rb_chased(e)) {   // you head for it (within 37 degrees): counts while it flees, holds while it is well ahead, else runs back down
                    if (!P.moving || -(P.fx * dx + P.fy * dy) < 0.8f * l) e->chase = MAXF(0, e->chase - dt);
                    else if (e->state == 2) e->chase += dt;
                }
                runner_steer(e, d, e->state == 2, &ux, &uy, dt);
            }
            if (e->type == E_SINOW_GOLD) {   // the Mine's rare Sinow blinks away once you close in (catch it at the end of a blink)
                float every = CFG_SINOWGOLD_BLINK + CFG_SINOWGOLD_TIRE * e->t;   // it tires
                e->t2 += dt;
                if (l < 150 && e->t2 > every) {
                    float x0 = e->x, y0 = e->y;
                    if (runner_blink(e, d)) {
                        e->t2 = 0;
                        Fx *f = fx_add(FX_RING, x0, y0 - 20, 0.3f, RGB(255, 220, 110)); if (f) f->r = 24;
                        f = fx_add(FX_RING, e->x, e->y - 20, 0.3f, RGB(255, 220, 110)); if (f) f->r = 24;
                        audio_sfx_ex(SFX_ZAP, 90, 1.6f, (int)(e->x - P.x) / 2);
                    } else e->t2 = every - 0.4f;   // no open ground: looks again in 0.4 s
                }
            }
            // gives up after 30 s, but only once it is off screen: one you are chasing never blinks out
            if (e->t > 30 && (fabsf(e->x - P.x) > SCREEN_W / 2 + 60 || fabsf(e->y - P.y) > SCREEN_H / 2 + 60)) { runner_gone(e); e->alive = 0; s_alive_count--; continue; }
            break;
        case B_FLYER: {
            // Canane / Canadine stance (user 2026-12-18): upright while searching (circling its Canane, or still far off),
            //   horizontal once it locks on and chases (inside CFG_CAN_HUNT_R, let go past +80 px so it does not flicker)
            if (e->type == E_CANANE || e->type == E_CANADINE) {
                float hd2 = dist2(e->x, e->y, P.x, P.y), hr = CFG_CAN_HUNT_R + (e->hunt ? 80 : 0);
                e->hunt = e->state != 4 && (e->state == 3 || hd2 < hr * hr);
            }
            if (e->state == 3) break;
            if (e->state == 4) {   // a Canadine circling its Canane
                const Enemy *ld = &s_en[(int)e->tx];
                if (!ld->alive || ld->type != E_CANANE) { e->state = 0; float a = rng_range(0, 2 * PI_F); e->kx = cosf(a) * 160; e->ky = sinf(a) * 160; break; }   // leader down: scatter
                float a = e->ty + e->t * 1.8f, ox = ld->x + cosf(a) * CFG_CANANE_RING, oy = ld->y + sinf(a) * CFG_CANANE_RING * 0.75f;
                float mx = ox - e->x, my = oy - e->y, ml = sqrtf(mx * mx + my * my) + 0.01f;
                ux = mx / ml; uy = my / ml; spd = MINF(e->speed * 1.8f, ml * 6);
                break;
            }
            float w = sinf(e->t * 5 + i) * (e->type == E_CANANE ? 0.3f : 0.8f);
            float px = -uy, py = ux; ux += px * w; uy += py * w;
            break; }
        case B_SPAWNER:
            if (e->type != E_BULCLAW) spd = 0;   // Bulclaw lumbers after you, the Monest stays put
            if (e->type == E_BULCLAW && !e->state && e->hp < e->maxhp * 0.5f) {   // below half HP it opens up (PSO's aggressive form): faster, more Claws
                e->state = 1; e->t2 = 3.0f; s_shake = MAXF(s_shake, 0.12f);
#ifndef NXDK
                if (getenv_test("RS_BEHLOG")) fprintf(stderr, "Bulclaw opens at %.0f / %.0f HP (t %.1f)\n", e->hp, e->maxhp, s_time);
#endif
                Fx *f = fx_add(FX_RING, e->x, e->y - 30, 0.4f, RGB(255, 80, 70)); if (f) f->r = 60;
                part_burst(PT_SPARK, e->x, e->y, 40, RGB(255, 120, 100), 14, 100, 260, 60, 220, 0.35f, 1, 500);
                audio_sfx_ex(SFX_WARNING, 90, 0.7f, (int)(e->x - P.x) / 2);
            }
            if (e->type == E_BULCLAW && e->state) spd *= 1.5f;
            e->t2 += dt;
            if (e->type == E_BULCLAW && e->t2 > 2.5f && near_count(e->x, e->y, 420, E_CLAW) >= 8) e->t2 = 1.5f;   // at most 8 Claws round it
            if (s_portal != PORTAL_BOSS && e->t2 > (e->type == E_BULCLAW ? (e->state ? 2.5f : 4.0f) : 2.5f) && count_alive() < MAX_ENEMIES - 40 && l < 600) {
                e->t2 = 0;
                for (int k = 0; k < 3; k++) enemy_spawn(e->type == E_BULCLAW ? E_CLAW : E_MOTHMANT, e->x + rng_range(-20, 20), e->y - 20 + rng_range(-10, 10));   // Bulclaw: Claws
            }
            break;
        case B_SWITCH: {   // Dubswitch: stands still, restarts fallen Dubchics, boots fresh ones while you are near
            spd = 0; e->t2 += dt;
            for (int k = 0; k < s_nrv; ) {
                Revive *r = &s_rv[k];
                if (r->sw == i && s_time >= r->t) {
                    float rx = r->x, ry = r->y;
                    *r = s_rv[--s_nrv];
                    int n = enemy_spawn(E_DUBCHIC, rx, ry);
                    if (n >= 0) { s_en[n].revived = 1; s_en[n].flash = 0.25f; }
#ifndef NXDK
                    if (getenv_test("RS_REVLOG")) fprintf(stderr, "revive: Dubchic at %.0f,%.0f (t %.1f, slot %d)\n", rx, ry, s_time, n);
#endif
                    Fx *f = fx_add(FX_RING, rx, ry - 10, 0.4f, RGB(255, 225, 80)); if (f) f->r = 26;
                    part_burst(PT_SPARK, rx, ry, 30, RGB(255, 230, 120), 6, 80, 200, 60, 180, 0.3f, 1, 400);
                    audio_sfx_ex(SFX_ZAP, 80, 0.7f, (int)(rx - P.x) / 2);
                    continue;
                }
                k++;
            }
            if (s_portal != PORTAL_BOSS && e->t2 > CFG_DUBSWITCH_BOOT && l < 600 && count_alive() < MAX_ENEMIES - 40) {
                e->t2 = 0;
                int nearby = 0;
                for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && s_en[k].type == E_DUBCHIC && dist2(s_en[k].x, s_en[k].y, e->x, e->y) < 260 * 260) nearby++;
                if (nearby < 4) for (int k = -1; k <= 1; k += 2) enemy_spawn(E_DUBCHIC, e->x + k * 40, e->y + 36);
            }
            break; }
        case B_GARANZ:   // walks in, stops, warns (0.7 s), fires 4 homing missiles fanned out to both sides
            e->t2 += dt;
            if (e->state == 0) { if (e->t2 > CFG_GARANZ_CD && l > 90 && l < 520) { e->state = 2; e->t2 = 0; audio_sfx_ex(SFX_WARNING, 70, 1.3f, (int)(e->x - P.x) / 2); } }
            else if (e->state == 2) { spd = 0; if (e->t2 > 0.7f) { e->state = 1; e->t2 = 0; e->tx = 0; } }
            else {
                spd = 0;
                if (e->t2 >= e->tx * 0.14f) {
                    int k = (int)e->tx; float side = (k & 1) ? 1.0f : -1.0f, ang = atan2f(dy, dx) + side * (0.9f + 0.25f * (k >> 1));
                    eshot_add(e->x + side * 18, e->y - 70, cosf(ang) * CFG_MISSILE_SPD, sinf(ang) * CFG_MISSILE_SPD, 3.2f, e->dmg * CFG_MISSILE_DMG, 7, e->type, ES_MISSILE);
                    audio_sfx_ex(SFX_SHOT, 70, 0.6f, (int)(e->x - P.x) / 2);
                    e->tx += 1;
                }
                if (e->tx >= 4) { e->state = 0; e->t2 = rng_range(0, 1); }
            }
            break;
        case B_GILLCHIC:   // keeps a little range, aims a red line at you (tracks, then locks), fires a fast laser bolt down it
            e->t2 += dt;
            if (e->state == 0) {
                if (l < 220) spd *= 0.3f;
                if (e->t2 > CFG_GILLCHIC_CD && l < 320 && on_screen(e->x, e->y - 40)) { e->state = 2; e->t2 = 0; e->tx = P.x; e->ty = P.y - 14; }
            } else {
                spd = 0;
                if (e->t2 < 0.35f) { e->tx = P.x; e->ty = P.y - 14; }
                int burst = e->type == E_DARK_GUNNER ? 3 : 1;   // Dark Gunner: three bolts down the locked line, 0.15 s apart
                for (int q = 0; q < burst; q++) { float th = 0.6f + 0.15f * q; if (e->t2 >= th && e->t2 - dt < th) {
                    float ax = e->tx - e->x, ay = e->ty - (e->y - 40), al = sqrtf(ax * ax + ay * ay) + 0.01f;
                    const float sp = CFG_LASER_BOLT_SPD;
                    eshot_add(e->x, e->y - 40, ax / al * sp, ay / al * sp, 1.6f, e->dmg * (burst > 1 ? 0.45f : 0.8f), CFG_LASER_BOLT_R, e->type, ES_LASER);
                    audio_sfx_ex(SFX_ZAP, 70, burst > 1 ? 1.8f : 1.4f, (int)(e->x - P.x) / 2); } }
                if (e->t2 > 0.6f + 0.15f * (burst - 1)) { e->state = 0; e->t2 = rng_range(0, 1); }
            }
            break;
        case B_SINOW:   // cloaked while far; blinks in beside / behind you, crouches ("!", 0.45 s), lunges
            e->t2 += dt;
            if (e->state == 0) {
                if (e->t2 > CFG_SINOW_BLINK_CD && l > 170 && l < 430) { e->state = 5; e->t2 = 0; }
                else if (e->t2 > 2.6f && l < 190) { e->state = 2; e->t2 = 0; }
            } else if (e->state == 5) {   // fading out
                spd = 0;
                if (e->t2 > 0.3f) {
                    float a = atan2f(-P.fy, -P.fx) + rng_range(-0.9f, 0.9f);
                    Fx *f = fx_add(FX_RING, e->x, e->y - 20, 0.3f, RGB(150, 140, 255)); if (f) f->r = 22;
                    e->x = P.x + cosf(a) * 110; e->y = P.y + sinf(a) * 85;
                    if (walls_on()) wall_clear(&e->x, &e->y, d->radius + 4);
                    f = fx_add(FX_RING, e->x, e->y - 20, 0.3f, RGB(150, 140, 255)); if (f) f->r = 22;
                    audio_sfx_ex(SFX_ZAP, 90, 1.2f, (int)(e->x - P.x) / 2);
                    e->state = 2; e->t2 = 0;
                }
            } else if (e->state == 2) { spd = 0; e->tx = ux; e->ty = uy; if (e->t2 > 0.45f) { e->state = 1; e->t2 = 0; } }
            else if (e->state == 1) { ux = e->tx; uy = e->ty; spd *= 2.7f; if (e->t2 > 0.38f) { e->state = 0; e->t2 = rng_range(0, 1); } }
            break;
        case B_DELSABER:   // stalks; crouches (0.45 s, "!") marking where you stand, leaps there (0.55 s) and cuts on landing
            e->t2 += dt;
            if (e->state == 0) {
                if (e->t2 > CFG_DELSABER_CD && l > 80 && l < 340) { e->state = 2; e->t2 = 0; leap_mark(e, 520 * (0.55f - dt)); }
                else if (l < 190 && e->confused <= 0) { float px = -uy, py = ux; if (i & 1) { px = -px; py = -py; } ux = px * 0.9f - ux * 0.45f; uy = py * 0.9f - uy * 0.45f; spd *= 1.1f; }   // circles you, just out of reach, until it can leap
            }
            else if (e->state == 2) { spd = 0; if (e->t2 < 0.25f) leap_mark(e, 520 * (0.55f - dt)); if (e->t2 > 0.45f) { e->state = 1; e->t2 = 0; leap_moved(i, LEAP_START); } }
            else {
                float jx = e->tx - e->x, jy = e->ty - e->y, jl = sqrtf(jx * jx + jy * jy) + 0.01f;
                ux = jx / jl; uy = jy / jl; spd = MINF(520, jl / MAXF(0.05f, 0.55f - e->t2));
                if (e->t2 > 0.55f || jl < 5) {
                    e->state = 0; e->t2 = rng_range(0, 1);
                    leap_done(i, jl < 24.1f && !e->lost, jl);
                    if (jl >= 24.1f || e->lost) break;   // stopped short of its mark (rock, a push): no cut
                    Fx *f = fx_add(FX_SLAM, e->tx, e->ty, 0.3f, RGB(255, 90, 70)); if (f) f->r = R_DELSABER;
                    part_burst(PT_SPARK, e->x, e->y, 8, RGB(200, 220, 255), 10, 100, 240, 60, 180, 0.25f, 1, 500);
                    audio_sfx_ex(SFX_SLASH, 90, 0.8f, (int)(e->x - P.x) / 2);
                    if (in_ring(e->tx, e->ty, R_DELSABER)) { s_hurt_by = "Delsaber leap"; s_hurt_enemy = e->type; s_hurt_kind = DK_SLAM; hurt(e->dmg * 1.3f); }
                }
            }
            break;
        case B_BELRA:   // lumbers in; winds up (0.6 s, blinks + "!") and fires both fists at you
            e->t2 += dt;
            if (e->state == 0) { if (e->t2 > CFG_BELRA_CD && l < 520) { e->state = 2; e->t2 = 0; audio_sfx_ex(SFX_WARNING, 60, 0.8f, (int)(e->x - P.x) / 2); } }
            else {
                spd = 0;
                if (e->t2 > 0.6f && l < 130) {   // up close: both fists into the floor instead
                    Fx *f = fx_add(FX_SLAM, e->x, e->y, 0.35f, RGB(230, 180, 90)); if (f) f->r = R_BELRA;
                    s_shake = MAXF(s_shake, 0.2f); audio_sfx_ex(SFX_BLAST, 90, 0.8f, (int)(e->x - P.x) / 2);
                    if (in_ring(e->x, e->y, R_BELRA)) { s_hurt_by = "Dark Belra smash"; s_hurt_enemy = e->type; s_hurt_kind = DK_SLAM; hurt(e->dmg * 1.2f); }
                    e->state = 0; e->t2 = 1.5f;
                } else if (e->t2 > 0.6f) {
                    for (int s2 = -1; s2 <= 1; s2 += 2) { float ang = atan2f(dy, dx) + s2 * 0.13f; eshot_add(e->x + s2 * 26, e->y - 60, cosf(ang) * 240, sinf(ang) * 240, 2.6f, e->dmg * 0.9f, 13, e->type, ES_BALL); }
                    audio_sfx_ex(SFX_BLAST, 70, 1.3f, (int)(e->x - P.x) / 2);
                    e->state = 0; e->t2 = rng_range(0, 1);
                }
            }
            break;
        case B_SORCERER: {   // keeps his distance; casts (0.7 s, glow in the spell's colour) Foie fan / Barta / Zonde; teleports away if you close in
            if (e->state == 0) {
                e->t2 += dt;
                if (l < 230) { ux = -ux; uy = -uy; spd *= 0.8f; }
                else if (l < 340) { float px = -uy, py = ux; ux = px; uy = py; spd *= 0.35f; }   // drifts round you
                if (l < 170 && e->t > e->tx) { e->state = 5; e->t2 = 0; }
                else if (e->t2 > CFG_SORC_CD && l < 440) { e->state = 2; e->t2 = 0; }
            } else if (e->state == 2) {
                spd = 0; e->t2 += dt;
                if (e->t2 > 0.7f) {
                    int sp = (int)e->ty % 3; float ang = atan2f(dy + 30, dx);
                    if (sp == 0) for (int q = -1; q <= 1; q++) eshot_add(e->x, e->y - 50, cosf(ang + q * 0.26f) * 185, sinf(ang + q * 0.26f) * 185, 2.6f, e->dmg * 0.6f, 9, e->type, ES_BALL);
                    else if (sp == 1) eshot_add(e->x, e->y - 50, cosf(ang) * 150, sinf(ang) * 150, 3.0f, e->dmg * 0.5f, 11, e->type, ES_ICE);
                    else eshot_add(e->x, e->y - 50, cosf(ang) * 390, sinf(ang) * 390, 1.4f, e->dmg * 0.8f, 6, e->type, ES_LASER);
                    audio_sfx_ex(sp == 2 ? SFX_ZAP : SFX_SHOT, 75, sp == 1 ? 0.7f : 1.1f, (int)(e->x - P.x) / 2);
                    e->ty = (float)(((int)e->ty + 1 + rng_int(2)) % 3);   // never the same spell twice in a row
                    e->state = 0; e->t2 = rng_range(0, 0.8f);
                }
            } else {   // 5: fading out, then reappears ~280 px away
                spd = 0; e->t2 += dt;
                if (e->t2 > 0.3f) {
                    Fx *f = fx_add(FX_RING, e->x, e->y - 30, 0.3f, RGB(190, 110, 255)); if (f) f->r = 26;
                    float a = rng_range(0, 2 * PI_F); e->x = P.x + cosf(a) * 280; e->y = P.y + sinf(a) * 210;
                    if (walls_on()) wall_clear(&e->x, &e->y, d->radius + 4);
                    f = fx_add(FX_RING, e->x, e->y - 30, 0.3f, RGB(190, 110, 255)); if (f) f->r = 26;
                    audio_sfx_ex(SFX_ZAP, 80, 0.9f, (int)(e->x - P.x) / 2);
                    e->state = 0; e->t2 = CFG_SORC_CD - 0.8f; e->tx = e->t + CFG_SORC_BLINK_CD;   // casts soon after
                }
            }
            break; }
        case B_BRINGER:   // walks; rears (0.9 s) as a red lane shows its path, then gallops straight down it
            e->t2 += dt;
            if (e->state == 0) { if (e->t2 > CFG_BRINGER_CD && l > 140 && l < 560) { e->state = 2; e->t2 = 0; audio_sfx_ex(SFX_WARNING, 80, 0.6f, (int)(e->x - P.x) / 2); } }
            if (e->state == 2) { spd = 0; if (e->t2 < 0.55f) { e->tx = ux; e->ty = uy; } if (e->t2 > 0.9f) { e->state = 1; e->t2 = 0; s_shake = MAXF(s_shake, 0.12f); } }
            else if (e->state == 1) {
                ux = e->tx; uy = e->ty; spd = 430;
                if (rng_f() < 0.5f) part_burst(PT_SHARD, e->x, e->y, 4, RGB(110, 100, 120), 2, 40, 90, 40, 120, 0.4f, 2, 600);
                if (e->t2 > 1.1f) { e->state = 0; e->t2 = rng_range(0, 1); }
            }
            break;
        case B_WOLF:
            // stalk, crouch (0.35 s, telegraphed), then lunge in a straight line that can be sidestepped
            e->t2 += dt;
            if (e->state == 0 && e->t2 > 3.0f && l < 200) { e->state = 2; e->t2 = 0; }
            if (e->state == 2) {
                spd = 0; e->tx = ux; e->ty = uy;               // lock the lunge direction while crouching
                if (e->t2 > 0.35f) { e->state = 1; e->t2 = 0; }
            } else if (e->state == 1) {
                ux = e->tx; uy = e->ty; spd *= 2.6f;
                if (e->t2 > 0.4f) { e->state = 0; e->t2 = rng_range(0, 1); }
            }
            break;
        case B_HILDE:
            e->t2 += dt;
            if (e->state == 0) {
                if (e->t2 > 4 && l > 140 && l < 450) { e->state = 1; e->t2 = 0; leap_mark(e, 380 * (0.8f - dt)); leap_moved(i, LEAP_START); }   // (its mark: ruins_telegraphs)
                else if (e->t2 > 3 && l < 380 && rng_f() < 0.6f * dt) {   // (per second, 0.9.9.2: was 1% a frame)
                    for (int k = 0; k < MAX_ESHOTS; k++) if (!s_es[k].alive) {
                        s_es[k] = (EShot){ e->x, e->y - 40, ux * 170, uy * 170, 3, e->dmg, 9, 1, e->type }; break;
                    }
                    e->t2 = 1.5f;
                }
            } else {
                // leaping toward tx,ty (its first step is a frame after the start, so it flies 0.8 s - dt)
                float jx = e->tx - e->x, jy = e->ty - e->y, jl = sqrtf(jx * jx + jy * jy) + 0.01f;
                ux = jx / jl; uy = jy / jl; spd = MINF(380, jl / MAXF(0.05f, 0.8f - e->t2));
                if (e->t2 > 0.8f || jl < 6) {
                    e->state = 0; e->t2 = 0;
                    leap_done(i, jl < 24.1f && !e->lost, jl);
                    if (jl >= 24.1f || e->lost) break;   // stopped short of its mark (rock, a push): no slam
                    Fx *f = fx_add(FX_SLAM, e->tx, e->ty, 0.35f, RGB(230, 200, 140)); if (f) f->r = R_HILDE;
                    s_shake = MAXF(s_shake, 0.2f);
                    if (in_ring(e->tx, e->ty, R_HILDE)) { s_hurt_by = "Hildebear slam"; s_hurt_enemy = e->type; s_hurt_kind = DK_SLAM; hurt(e->dmg * 1.2f); }
                }
            }
            break;
        case B_SHARK:   // PSO's sharks: stalk, then a quick claw rush (0.25 s tell, 0.3 s dash) you can sidestep
            e->t2 += dt;
            if (e->state == 0 && e->t2 > 2.6f && l < 150) { e->state = 2; e->t2 = 0; }
            if (e->state == 2) { spd = 0; e->tx = ux; e->ty = uy; if (e->t2 > 0.25f) { e->state = 1; e->t2 = 0; } }
            else if (e->state == 1) { ux = e->tx; uy = e->ty; spd *= 2.3f; if (e->t2 > 0.3f) { e->state = 0; e->t2 = rng_range(0, 1); } }
            break;
        case B_LILY:    // rooted; spits poison at you in range; wilts away once long off screen
            spd = 0; e->t2 += dt;
            if (e->t2 > 2.8f && l < 380) {
                e->t2 = rng_range(0, 0.6f);
                for (int k = 0; k < MAX_ESHOTS; k++) if (!s_es[k].alive) { s_es[k] = (EShot){ e->x, e->y - 30, ux * 150, uy * 150, 3, e->dmg, 8, 1, e->type }; break; }
            }
            if (e->t > 45 && (fabsf(e->x - P.x) > SCREEN_W / 2 + 60 || fabsf(e->y - P.y) > SCREEN_H / 2 + 80)) { e->alive = 0; s_alive_count--; continue; }
            break;
        case B_GRASS:   // Grass Assassin: stalks, winds up (0.5 s), throws two blades in a V
            e->t2 += dt;
            if (e->state == 0) { if (e->t2 > 3.5f && l < 360) { e->state = 2; e->t2 = 0; } }
            else {
                spd = 0;
                if (e->t2 > 0.5f) {
                    for (int s2 = -1; s2 <= 1; s2 += 2) {
                        float ang = atan2f(dy, dx) + s2 * 0.28f;
                        for (int k = 0; k < MAX_ESHOTS; k++) if (!s_es[k].alive) { s_es[k] = (EShot){ e->x, e->y - 50, cosf(ang) * 210, sinf(ang) * 210, 2.5f, e->dmg * 0.8f, 11, 1, e->type }; break; }
                    }
                    e->state = 0; e->t2 = 0;
                }
            }
            break;
        case B_NANO: {  // Nano Dragon: flies over the rock, keeps ~200 px off and circles, spits a fireball
            if (e->state == 3) break;
            e->t2 += dt;
            float side = (i & 1) ? 1.0f : -1.0f, in = l > 240 ? 1.0f : l < 170 ? -0.7f : 0.0f;
            float nx = ux * in - uy * side * 0.8f, ny = uy * in + ux * side * 0.8f, nl = sqrtf(nx * nx + ny * ny) + 0.001f;
            ux = nx / nl; uy = ny / nl;
            if (e->t2 > 3.2f && l < 420) {
                e->t2 = rng_range(0, 0.8f);
                float fx = dx / l, fy = dy / l;
                for (int k = 0; k < MAX_ESHOTS; k++) if (!s_es[k].alive) { s_es[k] = (EShot){ e->x, e->y - 40, fx * 170, fy * 170, 3, e->dmg * 0.8f, 8, 1, e->type }; break; }
            }
            break; }
        case B_SLIME: spd *= 0.5f + 0.75f * fabsf(sinf(e->t * 4 + i)); break;   // hops (averages its base speed, peaks 1.25x)
        case B_PANARMS:   // halved, it comes apart into Migium and Hidoom (PSO's bunri)
            if (e->hp < e->maxhp * 0.5f) {
                float x = e->x, y = e->y;
                e->alive = 0; s_alive_count--;
                Fx *f = fx_add(FX_RING, x, y - 20, 0.35f, RGB(230, 220, 160)); if (f) f->r = 40;
                audio_sfx_ex(SFX_BLAST, 110, 1.3f, 0);
                int a = enemy_spawn(E_MIGIUM, x - 26, y), b = enemy_spawn(E_HIDOOM, x + 26, y);
                if (a >= 0) { s_en[a].kx = -160; }
                if (b >= 0) { s_en[b].kx = 160; }
                continue;
            }
            break;
        case B_DEROLLE: derolle_update(e, dt); ux = uy = 0; spd = 0; break;
        case B_VOLOPT: volopt_update(e, dt); ux = uy = 0; spd = 0; break;
        case B_VOPART: e->x = e->tx; e->y = e->ty; e->kx = e->ky = 0; ux = uy = 0; spd = 0; break;
        case B_FALZ: e->x = e->tx; e->y = e->ty; e->kx = e->ky = 0; ux = uy = 0; spd = 0; e->anim += dt * 5; break;
        case B_DRAGON: {
            e->t2 += dt;
            // circle the player, breathe fire, dive
            if (e->state == 0) {
                float a = atan2f(-dy, -dx) + 0.6f * dt;
                float tx = P.x + cosf(a) * 270, ty = P.y + sinf(a) * 200;   // wider orbit for the 1.5x sprite
                float mx = tx - e->x, my = ty - e->y, ml = sqrtf(mx * mx + my * my) + 0.01f;
                ux = mx / ml; uy = my / ml; spd = MINF(e->speed * 1.5f, ml * 3);
                int rage = e->hp < e->maxhp * CFG_BOSS_ENRAGE_HP;   // 0.9.32: faster fans; enraged = wider fan, a dive after each
                if (e->t2 > CFG_DRAGON_BREATH_CD * (rage ? 0.8f : 1)) {
                    e->t2 = 0; e->tx += 1;
                    int hw = rage ? 6 : 4, ice = is_ult();   // Ultimate (Sil Dragon): ice shards that chill, frost patches on the line
                    for (int k = -hw; k <= hw; k++) {
                        float ang = atan2f(dy, dx) + k * 0.13f;
                        eshot_add(e->x, e->y - 80, cosf(ang) * CFG_DRAGON_BREATH_SPD, sinf(ang) * CFG_DRAGON_BREATH_SPD, 3.5f, e->dmg * CFG_ATK_DRAGON_BREATH, 10, e->type, ice ? ES_ICE : ES_BALL);
                    }
                    if (ice) for (int j = 1; j <= 3; j++) {   // patches where the centre shard passes, 120 / 200 / 280 px out
                        float d = 40 + j * 80, ang = atan2f(dy, dx);
                        Hazard *h = hz_add(HZ_FROST, e->x + cosf(ang) * d, e->y - 80 + 60 + sinf(ang) * d, d / CFG_DRAGON_BREATH_SPD, CFG_ULT_FROST_SECS, 0);
                        if (h) h->r = CFG_ULT_FROST_R;
                    }
                    if (g_autoplay) { printf("DRAGON FAN %s at %.1f s\n", ice ? "ice" : "fire", s_time); fflush(stdout); }
                    if ((int)e->tx >= (rage ? 1 : CFG_DRAGON_DIVE_EVERY)) { e->state = 2; e->t2 = 0; e->tx = 0; e->ty = atan2f(dy, dx); }
                }
            } else if (e->state == 2) {
                // wind-up before the dive: hovers, tracks you for 0.45 s, then the lane locks (red warning lane drawn)
                ux = uy = 0; spd = 0;
                if (e->t2 < 0.45f) e->ty = atan2f(dy, dx);
                e->dir = (u8)dir8(cosf(e->ty), sinf(e->ty));
                if (e->t2 > CFG_DRAGON_WINDUP) { e->state = 1; e->t2 = 0; audio_sfx_ex(SFX_BLAST, 160, 0.6f, 0); }
            } else {
                ux = cosf(e->ty); uy = sinf(e->ty); spd = 330;
                if (e->t2 > 1.4f) { e->state = 0; e->t2 = 0; }
            }
            break; }
        }
        float ox = e->x, oy = e->y;
        e->x += ux * spd * dt; e->y += uy * spd * dt;
        leap_moved(i, LEAP_OWN);
        // the scenery: walkers slide around it (sideways along the ellipse, toward where they were heading)
        if (ground_walker(d)) {
            float nx, ny;
            if (prop_push(&e->x, &e->y, d->radius * 0.8f, &nx, &ny) && spd > 1) {
                float tx = -ny, ty = nx; if (tx * ux + ty * uy < 0) { tx = -tx; ty = -ty; }
                // up to 90% of its speed along the surface, counting what this step already covered (0.9.8.4: it came on top, up to x2)
                float more = spd * dt * 0.9f - ((e->x - ox) * tx + (e->y - oy) * ty);
                if (more > 0) {
                    e->x += tx * more; e->y += ty * more;
                    prop_push(&e->x, &e->y, d->radius * 0.8f, NULL, NULL);
                }
            }
            leap_moved(i, LEAP_ROCK);
        }
        if (s_arena && d->boss && !s_raft && d->behavior != B_FALZ) {   // the arena's walls hold the boss too (it flies, so it may hug them)
            arena_hold(&e->x, &e->y, 50, 70);
        }
        if (d->behavior == B_DEROLLE) e->dir = (u8)dir8(0, -1);   // swims alongside the raft, head first
        else if (d->behavior == B_BRINGER && e->state == 2) e->dir = (u8)dir8(e->tx, e->ty);
        else if (spd > 1 || ((d->behavior == B_WOLF || d->behavior == B_SHARK || d->behavior == B_SINOW || d->behavior == B_GARANZ || d->behavior == B_BELRA || d->behavior == B_SORCERER || d->behavior == B_DELSABER) && e->state == 2)) e->dir = (u8)dir8(ux, uy);
        else if (d->behavior == B_GILLCHIC && e->state == 2) e->dir = (u8)dir8(e->tx - e->x, e->ty - e->y);
        if (d->behavior == B_DRAGON) e->anim += dt * (e->state ? 6.5f : 4.5f);   // 8 frames: one wingbeat ~1.8 s, dive a bit faster
        else if (e->type == E_DARVANT) { e->dir = 0; e->anim += dt * 36; }   // 0.9.7: spins like a blade: one facing, 8 frames = a quarter turn (~1.1 turns a second)
        else e->anim += dt * (spd > 1 ? 5 + spd / 10 : 6);     // walk-cycle frames per second follow speed
    }
    // separation: each enemy checks its own cell and the next ones (right, down-left, down,
    // down-right) so swarms spread out instead of stacking on cell borders; a few pairs per cell.
    // A leaping Hildebear or Delsaber passes over the others: neither pushes, so it comes down on its mark
    const float sepk = 1 - powf(0.7f, dt * 60);   // 0.3 of the overlap per 60th of a second at any frame rate
    static const int nb[5][2] = { { 0, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
    for (int cy = 0; cy < GRID_N; cy++) for (int cx = 0; cx < GRID_N; cx++) {
        int guard = 0;
        for (int a = s_grid_head[cy * GRID_N + cx]; a >= 0 && guard < 16; a = s_grid_next[a], guard++) {
            Enemy *ea = &s_en[a];
            if (!ea->alive || leaping(ea)) continue;
            int checks = 0;
            for (int q = 0; q < 5 && checks < 8; q++) {
                int nx = cx + nb[q][0], ny = cy + nb[q][1];
                if (nx < 0 || ny >= GRID_N || nx >= GRID_N) continue;
                int b = q == 0 ? s_grid_next[a] : s_grid_head[ny * GRID_N + nx];
                for (; b >= 0 && checks < 8; b = s_grid_next[b], checks++) {
                    Enemy *eb = &s_en[b];
                    if (!eb->alive) continue;
                    float dx = eb->x - ea->x, dy = eb->y - ea->y, rr = (g_enemies[ea->type].radius + g_enemies[eb->type].radius) * 0.85f;
                    float d2 = dx * dx + dy * dy;
                    if (d2 < rr * rr && !leaping(eb)) {
                        float d = sqrtf(d2);
                        if (d < 0.01f) { dx = rng_range(-1, 1); dy = 1; d = 1; }
                        float push = (rr - d) * sepk;
                        dx /= d; dy /= d;
                        // the bigger enemy is pushed less
                        float ra = g_enemies[ea->type].radius, rb = g_enemies[eb->type].radius, wa = rb / (ra + rb), wb = ra / (ra + rb);
                        if (!g_enemies[ea->type].boss) { ea->x -= dx * push * wa * 2; ea->y -= dy * push * wa * 2; }
                        if (!g_enemies[eb->type].boss) { eb->x += dx * push * wb * 2; eb->y += dy * push * wb * 2; }
                    }
                }
            }
        }
    }
    // contact damage
    int near[32]; int n = gather(P.x, P.y, 14, near, 32);
    for (int k = 0; k < n; k++) {
        Enemy *e = &s_en[near[k]];
        if (e->frozen > 0 || g_enemies[e->type].dmg <= 0 || g_enemies[e->type].behavior == B_DEROLLE || g_enemies[e->type].behavior == B_VOLOPT || g_enemies[e->type].behavior == B_FALZ) continue;   // De Rol Le / Vol Opt hurt with their attacks only
        s_hurt_by = g_enemies[e->type].name; s_hurt_enemy = e->type;
        int beh = g_enemies[e->type].behavior;   // wolves lunge in state 1, the Dragon dives in state 1, swarms fly in state 3
        s_hurt_kind = (beh == B_WOLF || beh == B_SHARK || beh == B_SINOW || beh == B_BRINGER) && e->state == 1 ? DK_LUNGE : beh == B_DRAGON && e->state == 1 ? DK_DIVE
                    : (beh == B_FLYER || beh == B_NANO) && e->state == 3 ? DK_SWARM : DK_TOUCH;
        hurt(beh != B_DRAGON ? e->dmg : e->dmg * (e->state == 1 ? CFG_ATK_DRAGON_DIVE : CFG_ATK_DRAGON_TOUCH));
    }
}

// a field box opens (weapon hit or walking into it): a recovery item, a telepipe or a scape doll, else meseta
static void box_break(int b)
{
    if (!s_box[b].alive) return;
    float bx = s_box[b].x, by = s_box[b].y, r = rng_f();
    s_box[b].alive = 0; audio_sfx(SFX_BOX);
    Fx *f = fx_add(FX_RING, bx, by - 10, 0.3f, RGB(160, 200, 255)); if (f) f->r = 18;
    part_burst(PT_SHARD, bx, by, 14, RGB(190, 200, 210), 10, 60, 160, 80, 220, 0.6f, 3, 700);
    part_burst(PT_SHARD, bx, by, 14, RGB(255, 120, 60), 3, 60, 140, 80, 200, 0.6f, 2, 700);
    part_burst(PT_SMOKE, bx, by, 10, RGB(120, 120, 120), 3, 10, 30, 10, 30, 0.5f, 7, 0);
    s_crates++;
    if (!s_cell_dropped && !menus_in_demo() && cells_left() && (rng_f() < CELL_CHANCE || getenv("RS_CELLTEST"))) {   // a MAG cell (cosmetics), at most one a run
        s_cell_dropped = 1; pickup_add(PK_CELL, bx, by, 0);
        return;
    }
    // monomate (scaled by HP, mono_mult), telepipe (cooldown + boosts, pipe_mult), scape doll, else meseta
    float mono = CFG_CRATE_MONOMATE * mono_mult(), pipe = mono + CFG_CRATE_TELEPIPE * pipe_mult();
    if (r >= mono && r < pipe) { pickup_add(PK_TELEPIPE, bx, by, 0); pipe_reset(); return; }
    pickup_add(r < mono ? PK_MONOMATE : r < pipe + CFG_CRATE_SCAPE ? PK_SCAPE : PK_MESETA, bx, by, (CFG_CRATE_MESETA_MIN + rng_int(CFG_CRATE_MESETA_RAND)) * MESETA_GAIN);
}

// particles when a blast goes off
static void blast_burst(const Shot *s)
{
    float r = s->r;
    switch (s->item) {
    case PBS_BOLT:
        part_burst(PT_SPARK, s->x, s->y, 10, RGB(200, 175, 255), 8, 140, 320, 50, 240, 0.25f, 1, 300);
        break;
    case PBS_PILLAR:
        for (int k = 0; k < 5; k++) {
            Part *q = part_add(k & 1 ? PT_STAR : PT_GLOW, s->x + rng_range(-r, r) * 0.5f, s->y + rng_range(-r, r) * 0.3f, rng_range(0, 20), RGB(255, 130, 110), rng_range(0.35f, 0.6f), k & 1 ? 4 : 7);
            if (q) { q->vz = rng_range(140, 300); q->drag = 1; }
        }
        break;
    case I_ZONDE:
        part_burst(PT_SPARK, s->x, s->y, 10, RGB(255, 250, 160), 10, 140, 320, 50, 240, 0.25f, 1, 300);
        part_burst(PT_STAR, s->x, s->y, 6, RGB(255, 245, 170), 2, 20, 60, 30, 80, 0.2f, 5, 0);
        break;
    case I_GRANTS:
        for (int k = 0; k < 16; k++) {
            Part *q = part_add(k & 1 ? PT_STAR : PT_GLOW, s->x + rng_range(-r, r) * 0.5f, s->y + rng_range(-r, r) * 0.3f, rng_range(0, 20), RGB(255, 240, 170), rng_range(0.4f, 0.8f), k & 1 ? 4 : rng_range(6, 11));
            if (q) { q->vz = rng_range(140, 320); q->drag = 1; }
        }
        break;
    case I_FTRAP:
        part_burst(PT_SHARD, s->x, s->y, 8, RGB(170, 230, 255), 16, 60, 220, 80, 260, 0.7f, 3, 600);
        part_burst(PT_STAR, s->x, s->y, 20, RGB(220, 245, 255), 8, 20, 90, 30, 90, 0.8f, 3, 60);   // glittering frost
        break;
    case I_CTRAP:
        part_burst(PT_GLOW, s->x, s->y, 8, RGB(255, 215, 60), 10, 30, 150, 20, 120, 0.6f, 9, 50);
        part_burst(PT_STAR, s->x, s->y, 14, RGB(255, 240, 140), 5, 40, 140, 60, 160, 0.6f, 4, 150);
        part_burst(PT_STAR, s->x, s->y, 14, RGB(255, 140, 215), 5, 40, 140, 60, 160, 0.6f, 4, 150);
        part_burst(PT_SPARK, s->x, s->y, 8, RGB(255, 250, 180), 8, 120, 260, 40, 200, 0.3f, 1, 300);
        break;
    default: {   // fire: Rafoie, Foie's burst, Damage Trap
        int big = s->item == I_RAFOIE || s->item == I_DTRAP;
        part_burst(PT_EMBER, s->x, s->y, 6, RGB(255, 150, 50), big ? 18 : 7, 60, r * 3.2f, 80, 280, 0.7f, 4, 420);
        part_burst(PT_EMBER, s->x, s->y, 10, RGB(255, 150, 50), big ? 6 : 2, 10, 40, 30, 70, 1.0f, 3, -30);   // a few float up off it
        // no smoke from any attack (user 2026-12-14)
        break; }
    }
}

// per-frame trails for moving shots (embers behind Foie, Gifoie, Megid's dark motes...) + each shot's tail history
static void shot_add_trail(float dt)
{
    for (int i = 0; i < MAX_SHOTS; i++) {   // tail history: one point per 60th of a second
        Shot *s = &s_sh[i];
        if (!s->alive || s->delay > 0) continue;
        if (s->kind != SK_BULLET && s->kind != SK_HOMING && s->kind != SK_ORBIT && s->kind != SK_BOOMERANG) continue;
        s->tacc += dt;
        if (s->tn && s->tacc < 1.0f / 60) continue;
        s->tacc = 0; s->th = (u8)((s->th + 1) % TAIL_N); s->tx[s->th] = s->x; s->ty[s->th] = s->y;
        if (s->tn < TAIL_N) s->tn++;
    }
    if (s_pt_count > MAX_PARTS - 120) return;
    float pe = MINF(1, dt * 60);   // emit chances below are per 60th of a second
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &s_sh[i];
        if (!s->alive || s->delay > 0) continue;
        Part *q = NULL;
        if (rng_f() > pe) continue;
        switch (s->kind) {
        case SK_BULLET:
            if (s->item == I_FOIE) { q = part_add(PT_EMBER, s->x + rng_range(-3, 3), s->y + 14, 14 + rng_range(-3, 3), RGB(255, 130, 40), rng_range(0.35f, 0.6f), 3); if (q) { q->vz = rng_range(20, 50); q->grav = -30; q->drag = 3; q->vx = rng_range(-15, 15); } }
            else if (s->item == I_MEGID && rng_f() < 0.6f) {   // violet motes drifting up off it (no smoke: user 2026-12-14)
                q = part_add(PT_GLOW, s->x + rng_range(-4, 4), s->y + 14, 14 + rng_range(-4, 4), RGB(150, 60, 210), rng_range(0.35f, 0.55f), rng_range(3, 5));
                if (q) { q->vz = rng_range(15, 40); q->grav = -20; q->drag = 2; }
            }
            break;
        case SK_HOMING:   // exhaust sparks + a faint pale vapour line (light, not smoke)
            q = part_add(PT_GLOW, s->x, s->y + 14, 14, RGB(255, 190, 90), 0.16f, 5);
            if (rng_f() < 0.5f) { Part *v = part_add(PT_GLOW, s->x, s->y + 14, 14, RGB(150, 150, 165), rng_range(0.35f, 0.5f), 3); if (v) { v->vz = 8; v->drag = 2; } }
            break;
        case SK_ORBIT:
            if (s->item == I_GIFOIE && rng_f() < 0.45f) {   // light embers shed along the spiral: drift up, cool and fade
                q = part_add(PT_EMBER, s->x + rng_range(-5, 5), s->y + 14, 14 + rng_range(-4, 4), RGB(255, 120, 30), rng_range(0.5f, 0.9f), 3);
                if (q) { q->vz = rng_range(20, 55); q->grav = -25; q->drag = 2.5f; q->vx = rng_range(-12, 12); }
            }
            else if (s->item == -2 && rng_f() < 0.5f) q = part_add(PT_GLOW, s->x, s->y + 14, 14, RGB(160, 200, 255), 0.25f, 6);
            break;
        case SK_BOOMERANG: if (rng_f() < 0.35f) { q = part_add(PT_SPARK, s->x, s->y + 14, 14, g_items[I_SLICER].color, 0.2f, 1); if (q) { q->vx = rng_range(-90, 90); q->vy = rng_range(-60, 60); q->vz = rng_range(20, 80); q->grav = 300; q->drag = 3; } } break;
        case SK_ARC: {   // glints thrown off the blade's leading edge as it sweeps
            if (s->item == I_GIBARTA) {   // cone of cold: frost mist + ice flecks blown out along the cone
                float pr = 1 - s->life / s->maxlife; if (pr > 0.7f) break;
                for (int m = 0; m < 3; m++) {
                    float a = s->ang + rng_range(-s->angw, s->angw) * 0.9f, sp = rng_range(0.9f, 1.6f) * s->r / 0.35f, r0 = rng_range(8, 20);
                    int sm = m == 0;
                    q = part_add(sm ? PT_SMOKE : PT_SHARD, s->x + cosf(a) * r0, s->y + sinf(a) * r0 * 0.82f, 12, sm ? RGB(150, 200, 240) : RGB(200, 240, 255), rng_range(0.25f, 0.45f), sm ? 3 : 1);
                    if (q) { q->vx = cosf(a) * sp; q->vy = sinf(a) * sp * 0.82f; q->vz = rng_range(-10, 20); q->drag = sm ? 3.5f : 2.5f; }
                }
                break;
            }
            float sweep = MINF(1, (1 - s->life / s->maxlife) * 2.2f); if (sweep >= 1 || rng_f() > 0.6f) break;
            float a = s->ang - s->angw + 2 * s->angw * sweep, rr = s->r * rng_range(0.55f, 1.0f);
            u32 c = s->item >= 0 ? g_items[s->item].color : RGB(255, 255, 255);
            q = part_add(s->item == I_GIBARTA ? PT_SHARD : PT_SPARK, s->x + cosf(a) * rr, s->y + sinf(a) * rr * 0.82f, 10, s->item == I_GIBARTA ? RGB(190, 235, 255) : c, rng_range(0.15f, 0.3f), s->item == I_GIBARTA ? 2 : 1);
            if (q) { float t = a + PI_F / 2; q->vx = cosf(t) * 120 + cosf(a) * 60; q->vy = (sinf(t) * 120 + sinf(a) * 60) * 0.82f; q->vz = rng_range(10, 60); q->grav = 300; q->drag = 4; }
            break; }
        case SK_PATCH:   // burning ground: embers lift off it; Mercurius' holy ground: pale motes
            if (s->item == I_GRANTS) {
                if (rng_f() < 0.25f) {
                    q = part_add(PT_STAR, s->x + rng_range(-s->r, s->r) * 0.6f, s->y + rng_range(-s->r, s->r) * 0.35f, 0, RGB(255, 240, 170), rng_range(0.4f, 0.7f), 3);
                    if (q) { q->vz = rng_range(50, 120); q->drag = 1; }
                }
            } else if (rng_f() < 0.5f) {
                q = part_add(PT_EMBER, s->x + rng_range(-s->r, s->r) * 0.6f, s->y + rng_range(-s->r, s->r) * 0.35f, 2, RGB(255, 120, 30), rng_range(0.5f, 0.9f), 3);
                if (q) { q->vz = rng_range(40, 80); q->grav = -20; q->drag = 2; q->vx = rng_range(-10, 10); }
            }
            break;
        case SK_LINE:    // Barta: cold mist drifting off the crystals
            if (s->item == I_BARTA && rng_f() < 0.5f) {
                float t = rng_f() * MINF(1, (1 - s->life / s->maxlife) * 3);
                q = part_add(PT_GLOW, s->x + s->vx * s->len * t + rng_range(-8, 8), s->y + 12 + s->vy * s->len * t, rng_range(2, 10), RGB(90, 150, 210), rng_range(0.5f, 0.8f), rng_range(5, 8));
                if (q) { q->vz = rng_range(8, 25); q->drag = 1.5f; q->vx = rng_range(-10, 10); }
            }
            break;
        case SK_NOVA: {
            float t = 1 - s->life / s->maxlife, r = s->len * t;
            for (int k = 0; k < 1 + (rng_f() < 0.5f); k++) {
                float a = rng_range(0, 2 * PI_F);
                q = part_add(PT_SHARD, s->x + cosf(a) * r, s->y + sinf(a) * r * 0.7f, 8, RGB(170, 225, 255), 0.4f, 2);
                if (q) { q->vx = cosf(a) * 60; q->vy = sinf(a) * 40; q->vz = rng_range(60, 160); q->grav = 500; }
            }
            q = NULL;
            break; }
        default: break;
        }
        (void)q;
    }
}

// Heavenly/Arms (0.9.32): a gun shot that pierces throws 2 forks at +-30 deg: 10% damage, its pierce left and its effects,
// same id (so they skip the foes it hit), never split again
static void fork_shot(Shot *s)
{
    for (int side = -1; side <= 1; side += 2) {
        Shot *c = shot_add(SK_BULLET, s->item, s->x, s->y, 0);
        if (!c) return;
        *c = *s;
        float a = side * CFG_FORK_ANGLE, ca = cosf(a), sa = sinf(a);
        c->vx = s->vx * ca - s->vy * sa; c->vy = s->vx * sa + s->vy * ca;
        c->dmg = s->dmg * CFG_FORK_DMG; c->flags |= SF_FORK; c->tn = 0; c->th = 0; c->tacc = 0;
    }
}
// an Estlla missile bursts (0.9.5): a small blast (CFG_PB_ESTLLA_R) for the missile's damage, a white flash, sparks
static void estlla_pop(const Shot *s)
{
    blast(-1, s->x, s->y + 14, CFG_PB_ESTLLA_R, s->dmg, 0, 0, 0);
    Fx *f = fx_add(FX_RING, s->x, s->y + 4, 0.18f, RGB(255, 230, 170)); if (f) f->r = CFG_PB_ESTLLA_R;
    part_add(PT_GLOW, s->x, s->y + 14, 14, RGB(255, 250, 230), 0.09f, 12);
    part_burst(PT_SPARK, s->x, s->y + 14, 14, RGB(255, 210, 120), 5, 120, 280, 40, 180, 0.22f, 1, 500);
    s_shake = MAXF(s_shake, 0.07f);
}
static void update_shots(float dt)
{
    int hits[MAX_ENEMIES];
    int owner_saved = s_owner;
    for (int i = 0; i < MAX_SHOTS; i++) {
        Shot *s = &s_sh[i];
        if (!s->alive) continue;
        if (s->delay > 0) {
            s->delay -= dt;
            if (s->kind == SK_HOMING) {   // Estlla missile waiting on its rail: rides along at your shoulder, then fires
                s->x = P.x + s->blast_r; s->y = P.y - 20;
                if (s->delay <= 0) {
                    s->tn = 0;   // no tail from the rail
                    part_add(PT_GLOW, s->x, s->y + 14, 14, RGB(255, 235, 180), 0.1f, 8);
                    if (!(s->sid & 1)) audio_sfx_ex(SFX_SHOT, 70, rng_range(1.3f, 1.6f), (int)s->blast_r * 4);
                }
            }
            if (s->kind == SK_TRAP) s->life -= dt;
            continue;
        }
        s->life -= dt;
        int n = 0;
        s_owner = s->owner;          // blasts this shot sets off (Foie bursts, trap explosions) credit its owner
        switch (s->kind) {
        case SK_BULLET: case SK_HOMING:
            if (s->kind == SK_HOMING) {   // Estlla missile (0.9.5): steers with a turn rate that tightens over time (a
                // curling path that never orbits forever), snakes early on, speeds up; bursts on the first foe it touches
                s->rehit_t += dt;   // age
                if (s->target < 0 || !s_en[s->target].alive) s->target = nearest_enemy(s->x, s->y + 14, 700, NULL, 0);
                s->len = MINF(CFG_PB_ESTLLA_SPEED, s->len + 900 * dt);
                if (s->rehit_t > 0.15f && s->target >= 0) {
                    float da = atan2f(s_en[s->target].y - 14 - s->y, s_en[s->target].x - s->x) - s->ang;
                    while (da > PI_F) da -= 2 * PI_F;
                    while (da < -PI_F) da += 2 * PI_F;
                    float turn = (3.5f + 11.0f * MINF(1, (s->rehit_t - 0.15f) / 0.7f)) * s->chance * dt;
                    s->ang += CLAMP(da, -turn, turn);
                }
                s->ang += sinf(s->rehit_t * 13 + s->angw) * 2.4f * dt * MAXF(0, 1 - s->rehit_t / 1.0f);
                s->vx = cosf(s->ang) * s->len; s->vy = sinf(s->ang) * s->len;
                s->x += s->vx * dt; s->y += s->vy * dt;
                if ((s->rehit_t > CFG_PB_ESTLLA_ARM && gather(s->x, s->y + 14, s->r, hits, 1)) || s->life <= 0) { estlla_pop(s); s->alive = 0; }   // armed after its launch arc
                break;
            }
            s->x += s->vx * dt; s->y += s->vy * dt;
            if (s->flags & SF_SHELL) { if (s->life <= 0) shell_impact(s); break; }   // flies over everything
            n = gather(s->x, s->y + 14, s->r, hits, 8);
            for (int k = 0; k < n && s->pierce > 0; k++)
                if (try_hit(s, hits[k])) {
                    s->pierce--;
                    if (s->pierce > 0 && s->kind == SK_BULLET && !(s->flags & (SF_FORK | SF_PROC)) && s->item >= 0 && g_items[s->item].kind == K_GUN && unit_heavenly(U_ARMS))
                        { fork_shot(s); PERK(2); }   // Heavenly/Arms: 2 forks
                    if (s->flags & SF_EXPLODE) {
                        blast(s->item, s->x, s->y + 14, s->blast_r, s->dmg * 0.7f, 0, 0, 0); s->flags &= ~SF_EXPLODE;
                        if (s->flags & SF_SPLIT) split_blasts(s->item, s->x, s->y + 14, s->blast_r, s->dmg * 0.7f);
                    }
                }
            if (s->pierce <= 0) s->alive = 0;
            if (s->life <= 0 && (s->flags & SF_EXPLODE)) {
                blast(s->item, s->x, s->y + 14, s->blast_r, s->dmg * 0.7f, 0, 0, 0);
                if (s->flags & SF_SPLIT) split_blasts(s->item, s->x, s->y + 14, s->blast_r, s->dmg * 0.7f);
            }
            break;
        case SK_ARC: {
            s->x = P.x; s->y = P.y;
            if (s->rehit_t == 0) {     // hit once, on the first frame
                s->rehit_t = 1;
                n = gather(s->x, s->y, s->r, hits, MAX_ENEMIES);
                for (int k = 0; k < n; k++) {
                    Enemy *e = &s_en[hits[k]];
                    float a = atan2f(e->y - s->y, e->x - s->x), da = a - s->ang;
                    while (da > PI_F) da -= 2 * PI_F;
                    while (da < -PI_F) da += 2 * PI_F;
                    if (fabsf(da) <= s->angw + 0.25f || dist2(e->x, e->y, s->x, s->y) < 20 * 20) try_hit(s, hits[k]);
                }
            }
            break; }
        case SK_LINE:
            if (s->ang > 0 && s->blast_r > 0 && s->maxlife - s->life > 0.12f && (s->rehit_t -= dt) <= 0) {
                // Guilty Light: the lingering beam; same sid, so only foes it has not hit yet (walking in) take the burn
                s->rehit_t = 0.1f; s->dmg = s->blast_r; s->rehit = 1;
            }
            if (s->rehit > 0) {
                s->rehit = 0;
                // sample circles along the line
                for (float t = 0; t <= s->len; t += s->r) {
                    float cx = s->x + s->vx * t, cy = s->y + 12 + s->vy * t;
                    n = gather(cx, cy, s->r, hits, MAX_ENEMIES);
                    for (int k = 0; k < n; k++) try_hit(s, hits[k]);
                }
            }
            break;
        case SK_BOOMERANG: {
            float half = s->maxlife * 0.5f;
            if (s->life < half) {
                float dx = P.x - s->x, dy = P.y - 14 - s->y, l = sqrtf(dx * dx + dy * dy) + 0.01f;
                float v = sqrtf(s->vx * s->vx + s->vy * s->vy);
                s->vx = dx / l * v; s->vy = dy / l * v;
                if (l < 16) s->alive = 0;
            }
            s->x += s->vx * dt; s->y += s->vy * dt;
            s->rehit_t -= dt;
            if (s->rehit_t <= 0) { s->rehit_t = s->rehit; s->sid = ++s_sid; s->bhit = 0; }
            n = gather(s->x, s->y + 14, s->r, hits, MAX_ENEMIES);
            for (int k = 0; k < n; k++) try_hit(s, hits[k]);
            s->ang += dt * 18;
            break; }
        case SK_ORBIT: {
            float rad = s->len;
            if (s->blast_r > 0) {   // Gifoie spiral: winds out from you, a bit slower as it widens
                float pr = 1 - s->life / s->maxlife;
                rad = s->len * (0.08f + 0.92f * sqrtf(pr));
                s->ang += s->vx * dt * (1.3f - 0.5f * pr);
            } else s->ang += s->vx * dt;
            s->x = P.x + cosf(s->ang) * rad; s->y = P.y - 14 + sinf(s->ang) * rad * SPIRAL_Q;
            if (s->owner == I_MOTAV && (s->chance -= dt) <= 0) {   // Magical Piece (was Psycho Wand, Prophets of Motav): a bolt to the nearest foe close by
                s->chance = 0.8f;
                int t = nearest_enemy(s->x, s->y + 14, 130, NULL, 0);
                if (t >= 0) {
                    Fx *f = fx_add(FX_LINE, s->x, s->y, 0.2f, g_items[I_GIZONDE].color); if (f) { f->x2 = s_en[t].x; f->y2 = s_en[t].y - 14; }
                    s_hit_item = I_GIZONDE; damage_enemy(t, s->dmg * 0.8f, 0, 0, 0, 0, I_MOTAV);
                    int u = nearest_enemy(s_en[t].x, s_en[t].y, 120, &t, 1);   // Gizonde Lv.30: the bolt jumps on once (50%)
                    if (u >= 0) {
                        Fx *g = fx_add(FX_LINE, s_en[t].x, s_en[t].y - 14, 0.2f, g_items[I_GIZONDE].color); if (g) { g->x2 = s_en[u].x; g->y2 = s_en[u].y - 14; }
                        damage_enemy(u, s->dmg * 0.4f, 0, 0, 0, 0, I_MOTAV);
                    }
                    s_hit_item = -1;
                }
            }
            s->rehit_t -= dt;
            if (s->rehit_t <= 0) { s->rehit_t = s->rehit; s->sid = ++s_sid; s->bhit = 0; }
            n = gather(s->x, s->y + 14, s->r, hits, MAX_ENEMIES);
            for (int k = 0; k < n; k++) try_hit(s, hits[k]);
            if (s->item == -2 && P.mylla_t <= 0) s->alive = 0;
            break; }
        case SK_WAVE: {   // Katana crescent: grows out to len; hits everything its arc passes once
            float pr = 1 - s->life / s->maxlife;
            s->r = 12 + (s->len - 12) * sqrtf(MINF(1, pr * 1.15f));
            n = gather(s->x, s->y, s->r, hits, MAX_ENEMIES);
            for (int k = 0; k < n; k++) {
                Enemy *e = &s_en[hits[k]];
                float a = atan2f(e->y - s->y, e->x - s->x), da = a - s->ang;
                while (da > PI_F) da -= 2 * PI_F;
                while (da < -PI_F) da += 2 * PI_F;
                if (fabsf(da) <= s->angw + 0.2f) try_hit(s, hits[k]);
            }
            break; }
        case SK_PATCH:    // burning ground (Ano Bazooka)
            s->rehit_t -= dt;
            if (s->rehit_t <= 0) {
                s->rehit_t = s->rehit; s->sid = ++s_sid; s->bhit = 0;
                n = gather(s->x, s->y, s->r, hits, MAX_ENEMIES);
                s_hit_item = s->item;
                for (int k = 0; k < n; k++) if (dist2(s_en[hits[k]].x, s_en[hits[k]].y, s->x, s->y) < s->r * s->r) damage_enemy(hits[k], s->dmg, 0, 0, 0, 0, s->owner);
                s_hit_item = -1;
            }
            break;
        case SK_BLAST:
            if (s->rehit_t == 0) {
                s->rehit_t = 1;
                n = gather(s->x, s->y, s->r, hits, MAX_ENEMIES);
                for (int k = 0; k < n; k++) try_hit(s, hits[k]);
                for (int b = 0; b < MAX_BOXES; b++) if (s_box[b].alive && dist2(s_box[b].x, s_box[b].y, s->x, s->y) < s->r * s->r) box_break(b);
                if (s->item == I_RAFOIE) s_shake = MAXF(s_shake, 0.12f);
                blast_burst(s);
                if (s->item == PBS_BOLT) audio_sfx_ex(SFX_ZAP, 120, rng_range(0.6f, 0.8f), 0);
                else if (s->item == PBS_PILLAR) audio_sfx_ex(SFX_ICE, 110, 0.75f, 0);
                else if (s->item == I_ZONDE) audio_sfx_ex(SFX_ZAP, 120, rng_range(0.9f, 1.2f), 0);
                else if (s->item == I_GRANTS) audio_sfx_ex(SFX_ICE, 200, 0.6f, 0);
                else if (s->item == I_RAFOIE || (s->item >= I_DTRAP && s->item <= I_CTRAP)) audio_sfx_ex(SFX_BLAST, s->item == I_RAFOIE ? 170 : 130, rng_range(0.9f, 1.1f), 0);
                else audio_sfx_ex(SFX_BLAST, 80, 1.4f, 0);      // Foie burst
            }
            break;
        case SK_NOVA: {
            float t = 1 - s->life / s->maxlife, r = s->len * t;
            s->x = P.x; s->y = P.y;
            n = gather(s->x, s->y, r, hits, MAX_ENEMIES);
            for (int k = 0; k < n; k++) {
                Enemy *e = &s_en[hits[k]];
                if (dist2(e->x, e->y, s->x, s->y) > (r - 40) * (r - 40) || r < 40) try_hit(s, hits[k]);
            }
            break; }
        case SK_TRAP:
            n = gather(s->x, s->y, s->r, hits, 4);
            if (n > 0 || s->life <= 0) {   // an enemy came close, or its time ran out: it goes off either way
                blast(s->item, s->x, s->y, s->blast_r, s->dmg, s->flags, s->chance, 0);
                s->alive = 0;
            }
            break;
        }
        // boxes for moving shots
        if (s->kind == SK_BULLET || s->kind == SK_ARC || s->kind == SK_LINE || s->kind == SK_BOOMERANG || s->kind == SK_ORBIT) {
            for (int b = 0; b < MAX_BOXES; b++) {
                if (!s_box[b].alive) continue;
                float bx = s_box[b].x, by = s_box[b].y, hit = 0;
                if (s->kind == SK_ARC || s->kind == SK_LINE) hit = dist2(bx, by, P.x, P.y) < (s->kind == SK_LINE ? s->len : s->r) * (s->kind == SK_LINE ? s->len : s->r) * 0.6f;
                else hit = dist2(bx, by - 8, s->x, s->y + 14) < (s->r + 18) * (s->r + 18);
                if (hit) box_break(b);
            }
        }
        if (s->life <= 0) s->alive = 0;
    }
    s_owner = owner_saved;
    Slot *plasma = gear_eff(I_PLASMAB);
    for (int i = 0; i < MAX_ESHOTS; i++) {
        EShot *e = &s_es[i];
        if (!e->alive) continue;
        if (e->kind == ES_MISSILE) {   // Garanz missile: turns toward you at a limited rate, trails smoke
            float a = atan2f(e->vy, e->vx), want = atan2f(P.y - 14 - e->y, P.x - e->x), da = want - a;
            while (da > PI_F) da -= 2 * PI_F;
            while (da < -PI_F) da += 2 * PI_F;
            float mt = (e->turn > 0 ? e->turn : CFG_MISSILE_TURN) * dt; a += da > mt ? mt : da < -mt ? -mt : da;
            e->vx = cosf(a) * CFG_MISSILE_SPD; e->vy = sinf(a) * CFG_MISSILE_SPD;
            if (rng_f() < 0.6f) {   // exhaust: embers left behind it (no smoke, 2026-12-14)
                Part *q = part_add(PT_EMBER, e->x - e->vx * 0.04f + rng_range(-2, 2), e->y + 14, 14 + rng_range(-2, 2), 0, rng_range(0.25f, 0.45f), 3);
                if (q) { q->foe = 1; q->vx = -e->vx * 0.15f + rng_range(-15, 15); q->vy = -e->vy * 0.15f + rng_range(-15, 15); q->drag = 3; }
            }
        }
        if (e->turn < 0) {   // Ultimate Dal Ra Lie mine: drifts toward you
            float mx = P.x - e->x, my = P.y - 14 - e->y, ml = sqrtf(mx * mx + my * my) + 0.1f;
            e->vx = mx / ml * CFG_DRL_MINE_DRIFT; e->vy = my / ml * CFG_DRL_MINE_DRIFT;
        }
        e->x += e->vx * dt; e->y += e->vy * dt; e->life -= dt;
        if (e->turn < 0 && e->life <= 0) {   // ... and bursts into a ring of photon bullets as it times out
            for (int k = 0; k < CFG_DRL_MINE_BURST_N; k++) { float a = k * 2 * PI_F / CFG_DRL_MINE_BURST_N;
                EShot *q = eshot_add(e->x, e->y, cosf(a) * CFG_DRL_SHOT_SPD * 0.7f, sinf(a) * CFG_DRL_SHOT_SPD * 0.7f, 2.5f, e->burst, 7, e->src, ES_BALL); (void)q; }
            if (g_autoplay) { printf("DRL MINE BURST at %.1f s\n", s_time); fflush(stdout); }
            e->alive = 0; continue;
        }
        if (plasma && P.plasma_t <= 0 && dist2(e->x, e->y, P.x, P.y - 14) < 70 * 70) {   // Plasma Barrier
            e->alive = 0; P.plasma_t = plasma_recharge(plasma);
            Fx *f = fx_add(FX_RING, e->x, e->y, 0.3f, g_items[I_PLASMAB].color); if (f) f->r = 22;
            audio_sfx_ex(SFX_ZAP, 120, 1.5f, 0);
            if (plasma->evo) {   // Yata Mirror: the shot flies back at the nearest foe
                int t = nearest_enemy(e->x, e->y, 600, NULL, 0);
                Shot *q = t >= 0 ? shot_add(SK_BULLET, I_PLASMAB, e->x, e->y, wdmg(plasma)) : NULL;
                if (q) { float dx = s_en[t].x - e->x, dy = s_en[t].y - 14 - e->y, l = sqrtf(dx * dx + dy * dy) + 0.1f;
                    q->vx = dx / l * 420; q->vy = dy / l * 420; q->life = q->maxlife = 2; q->r = 10; q->pierce = 3; q->owner = I_PLASMAB; }
            }
            continue;
        }
        if (s_arena) { float ex = (e->x - s_arena_cx) / (s_arx + 60), ey = (e->y - s_arena_cy) / (s_ary + 60); if (ex * ex + ey * ey > 1) e->life = 0; }
        if (e->vx == 0 && e->vy == 0 && e->life < 0.6f && ((int)(e->life * 12) & 1)) {}   // a mine blinks before it fizzles (drawn)
        if (e->life <= 0) e->alive = 0;
        else if (dist2(e->x, e->y, P.x, P.y - 14) < (e->r + 10) * (e->r + 10)) {
            s_hurt_by = "projectile"; s_hurt_enemy = e->src; s_hurt_kind = DK_SHOT; if (hurt(e->dmg) && e->kind == ES_ICE) P.chill_t = CFG_CHILL_SECS;   // (a dodged or blocked one does not chill)
            e->alive = 0;
            u32 c0, c1, c2; eshot_cols(e, &c0, &c1, &c2);   // it bursts on you (effects pass 2026-12-14)
            for (int k = 0; k < 8; k++) {
                Part *q = part_add(PT_SPARK, e->x, e->y + 14, 14, c1, rng_range(0.15f, 0.3f), 1);
                if (q) { float a = rng_range(0, 2 * PI_F), v = rng_range(100, 220); q->foe = 1; q->vx = cosf(a) * v; q->vy = sinf(a) * v * 0.7f; q->vz = rng_range(30, 120); q->grav = 400; q->drag = 3; }
            }
            Part *g = part_add(PT_GLOW, e->x, e->y + 14, 14, c1, 0.15f, e->r * 2 + 6); if (g) g->foe = 1;
        }
    }
}

// Telepipe: you warp to the safest spot nearby (fewest enemies close by), and every chip and meseta
// on the field flies to you (VS's vacuum)
static void pipe_burst(float x, float y)
{
    u32 c = pipe_color();
    fx_add(FX_PIPE, x, y, 0.7f, c);
    for (int k = 0; k < 40; k++) {
        float a = rng_range(0, 2 * PI_F), rr = rng_range(4, PIPE_R);
        Part *q = part_add(PT_GLOW, x + cosf(a) * rr, y + sinf(a) * rr * PIPE_SQ, rng_range(0, 10), k & 3 ? c : RGB(235, 245, 255), rng_range(0.5f, 0.9f), rng_range(3, 6));
        if (q) { q->vz = rng_range(160, 340); q->drag = 1; q->grav = -60; }
    }
}
static void telepipe_use(void)
{
    float bx = P.x, by = P.y, best = -1;
    pipe_reset();   // the cooldown before the next telepipe can drop starts now
    for (int k = 0; k < 32; k++) {
        float a = 2 * PI_F * k / 32 + rng_range(-0.1f, 0.1f), r = rng_range(CFG_TELEPIPE_WARP_MIN, CFG_TELEPIPE_WARP_MAX);
        float x = P.x + cosf(a) * r, y = P.y + sinf(a) * r * 0.8f, score = 1e9f;
        if (s_arena) arena_hold(&x, &y, 30, 40);
        if (prop_blocked(x, y, 24)) continue;   // never into the scenery
        for (int i = 0; i < MAX_ENEMIES; i++) if (s_en[i].alive) {
            float d = dist2(s_en[i].x, s_en[i].y, x, y) - g_enemies[s_en[i].type].radius * g_enemies[s_en[i].type].radius * 4;
            if (d < score) score = d;
        }
        for (int e = 0; e < MAX_ESHOTS; e++) if (s_es[e].alive) { float d = dist2(s_es[e].x, s_es[e].y, x, y); if (d < score) score = d; }
        if (score > best) { best = score; bx = x; by = y; }
    }
    pipe_burst(P.x, P.y);                         // light where you left...
    P.x = bx; P.y = by; P.invuln = MAXF(P.invuln, CFG_TELEPIPE_INVULN);
    pipe_burst(P.x, P.y);                         // ...and where you arrive
    s_pipe_flash = 0.3f;
    fx_text(P.x, P.y - 60, "Telepipe!", pipe_color());
    audio_sfx_ex(SFX_PB, 140, 1.5f, 0);
    for (int k = 0; k < MAX_PICKUPS; k++) if (s_pk[k].alive && (s_pk[k].type == PK_EXP || s_pk[k].type == PK_MESETA)) s_pk[k].magnet = 1;
}

// every chip and meseta on the floor is taken at once (the portals' vacuum)
static void vacuum_drops(void)
{
    int got = 0;
    for (int k = 0; k < MAX_PICKUPS; k++) {
        Pickup *p = &s_pk[k];
        if (!p->alive || (p->type != PK_EXP && p->type != PK_MESETA)) continue;
        if (p->type == PK_EXP) { int ex = (int)ceilf(p->value * P.exp_mult); P.exp += ex; s_mag_exp += (u32)(ex * MAG_EXP_GAIN + 0.5f); }
        else s_meseta += (u32)p->value;
        p->alive = 0; s_npk--; got++;
    }
    if (got) audio_sfx_ex(SFX_GEM, 140, 1.4f, 0);
}
static void portal_burst(float x, float y)
{
    for (int k = 0; k < 50; k++) {
        float a = rng_range(0, 2 * PI_F), rr = rng_range(4, 34);
        Part *q = part_add(PT_GLOW, x + cosf(a) * rr, y + sinf(a) * rr * 0.42f, rng_range(0, 10), k & 3 ? RGB(255, 70, 50) : RGB(255, 220, 190), rng_range(0.5f, 1.0f), rng_range(3, 7));
        if (q) { q->vz = rng_range(160, 360); q->drag = 1; q->grav = -60; }
    }
}
// rising motes over a portal (red, a few hot white ones), a slow swirl like PSO's warp
static void portal_emit(float dt)
{
    if (s_pt_count > MAX_PARTS - 60) return;
    float want = 30 * dt;
    int n = (int)want + (rng_f() < want - (int)want);
    for (int i = 0; i < n; i++) {
        float a = rng_range(0, 2 * PI_F), rr = 58 * rng_range(0.3f, 1.05f);   // over the warp slab (PSO model, ~150 px)
        int white = rng_f() < 0.2f;
        Part *q = part_add(PT_GLOW, s_portal_x + cosf(a) * rr, s_portal_y + sinf(a) * rr * 0.42f, rng_range(0, 6),
                           white ? RGB(255, 225, 200) : RGB(255, 60 + rng_int(60), 40), rng_range(0.8f, 1.4f), white ? 3 : rng_range(4, 7));
        if (!q) return;
        q->vx = -sinf(a) * 22; q->vy = cosf(a) * 22 * 0.42f;
        q->vz = rng_range(60, 110); q->grav = -40; q->drag = 0.5f;
    }
}
static void arena_enter(void)
{
    s_ret_x = s_portal_x; s_ret_y = s_portal_y + 60;   // you come back just south of where the portal stood
    vacuum_drops();
    // the field's enemies and their shots stay behind (gone); the boss is all there is in here
    for (int i = 0; i < MAX_ENEMIES; i++) if (s_en[i].alive) { s_en[i].alive = 0; s_alive_count--; }
    s_nrv = 0;   // nor fallen Dubchics waiting for a restart
    for (int i = 0; i < MAX_ESHOTS; i++) s_es[i].alive = 0;
    for (int i = 0; i < MAX_SHOTS; i++) if (s_sh[i].alive && s_sh[i].kind == SK_TRAP) s_sh[i].alive = 0;   // mines don't come along
    portal_burst(P.x, P.y);
    s_arena = 1; s_arena_cx = s_ret_x; s_arena_cy = s_ret_y + ARENA_OFF;
    s_arx = s_ary = ARENA_R; if (s_cfg.area != AREA_CAVE && s_cfg.area != AREA_RUINS) gfx_arena_radii(&s_arx, &s_ary);   // (the Ruins has its own arena: no Dragon pit in memory)
    P.x = s_arena_cx; P.y = s_arena_cy + s_ary - 120; P.fx = 0; P.fy = -1; P.dir = dir8(0, -1);
    s_raft = s_cfg.area == AREA_CAVE && gfx_raft_ready();
    if (s_raft) { P.y = s_arena_cy + 50; s_raft_scroll = 0; for (int k = 0; k < MAX_HAZ; k++) s_hz[k].alive = 0; }
    s_vo_room.on = s_cfg.area == AREA_MINE && gfx_vo_ready(); s_vo.on = 0; s_vo.phase = 0;
    if (s_vo_room.on) {   // Vol Opt's hexagon: you come in at the near side
        s_arx = 360; s_ary = 260; P.y = s_arena_cy + 120;
        for (int k = 0; k < 6; k++) s_vo.pil_h[k] = 0;
        for (int w = 0; w < 3; w++) s_vo.broken[w] = 0;
        for (int k = 0; k < MAX_HAZ; k++) s_hz[k].alive = 0;
    }
    s_fz_room = s_cfg.area == AREA_RUINS && gfx_falz_ready(); s_fz.on = 0;
    if (s_fz_room) {   // Dark Falz's arena: you come in at the near side of the flower field
        int wh = 0; gfx_falz_geom(&s_fz_rx, &s_fz_ry, &wh, &s_fz_img[0], &s_fz_img[1], &s_fz_img[2], &s_fz_img[3]);
        s_arx = s_fz_rx; s_ary = s_fz_ry; P.y = s_arena_cy + s_fz_ry * 0.65f;
        fz_start();
    }
    P.invuln = MAXF(P.invuln, 1.5f);
    P.mag_x = P.x; P.mag_y = P.y;
    portal_burst(P.x, P.y);
    s_pipe_flash = 0.4f;
    s_portal = PORTAL_NONE; s_boss_wait = CFG_BOSS_LAND_DELAY; s_boss_idx = -1;
    audio_sfx_ex(SFX_PB, 160, 0.7f, 0);
    audio_music(NULL);
}
static void arena_exit(void)
{
#ifndef NXDK
    if (g_autoplay) { printf("ARENA EXIT area %d at %.1f s (%.1f s after the boss)\n", s_cfg.area, s_time, s_anim - s_beaten_a); fflush(stdout); }   // PC tests: the exit portal was reachable
#endif
    vacuum_drops();
    for (int i = 0; i < MAX_ESHOTS; i++) s_es[i].alive = 0;
    portal_burst(P.x, P.y);
    if (s_fz.pack5) { gfx_packs_falz3(0); gfx_falz_glyph_free(); s_fz.pack5 = 0; }   // Ultimate: back out to the Ruins, its sprites back in place of form 3's
    s_arena = 0; s_raft = 0; s_portal = PORTAL_NONE; s_clear_banner = 0; s_vo_room.on = 0; s_vo.on = 0; s_fz_room = 0; s_fz.on = 0;
    for (int k = 0; k < MAX_HAZ; k++) s_hz[k].alive = 0;
    P.x = s_ret_x; P.y = s_ret_y; P.invuln = MAXF(P.invuln, 2.0f);
    P.mag_x = P.x; P.mag_y = P.y;
    portal_burst(P.x, P.y);
    s_pipe_flash = 0.4f;
    // endless (VS's "after the Reaper"): the waves come back harder every minute, events every 45 s,
    // and a Dragon returns in the field every 5 minutes
    s_endless = 1; s_endless_t0 = s_time; s_endless_ev_t = s_time + 25; s_endless_ev_i = 0;
    s_endless_dragon_t = s_time + CFG_ENDLESS_DRAGON_SECS; s_endless_dragons = 0;
    s_endless_hz_t = s_time + CFG_ENDLESS_HAZARD_FIRST; s_endless_hz_i = 0; s_elite_t = s_time + CFG_ELITE_SECS; s_endless_ms = 0;
    s_endless2_on = 0;   // (ENDLESS+ switches on in endless_director at CFG_ENDLESS2_START, or at once if past it)
    s_box_t = 3;
    fx_text(P.x, P.y - 90, "ENDLESS: survive!", RGB(255, 120, 90));
    audio_sfx_ex(SFX_PB, 160, 0.9f, 0);
    audio_sfx(SFX_WARNING);
    audio_music_volume(150); audio_music(g_areas[s_cfg.area].music);
}

// a pickup is yours: its effect, sound and text. quiet: a full floor collected it for you (no EXP / Meseta sounds)
static void pickup_collect(Pickup *p, int quiet)
{
    p->alive = 0; s_npk--;
    switch (p->type) {
    case PK_EXP:
        { int ex = (int)ceilf(p->value * P.exp_mult); P.exp += ex; s_mag_exp += (u32)(ex * MAG_EXP_GAIN + 0.5f); }   // the MAG earns the EXP you pick up x MAG_EXP_GAIN (its levels cost far more)
        if (quiet) break;
        audio_sfx_ex(SFX_GEM, 110, 1.0f + MINF(s_gem_streak, 30) * 0.025f, 0);
        s_gem_streak += 1; s_gem_streak_t = 0.6f;
        break;
    case PK_MESETA: s_meseta += (u32)p->value; if (!quiet) audio_sfx_ex(SFX_MESETA, 120, 1, 0); break;
    case PK_MONOMATE: s_mono_cd = CFG_MONOMATE_COOLDOWN; heal_note_pre = P.hp; P.hp = MINF(P.maxhp, P.hp + monomate_heal()); audio_sfx(SFX_HEAL); heal_note(heal_note_pre);
#ifndef NXDK
        if (getenv("RS_MONOTEST")) { printf("MONOTEST picked up: HP %.0f -> %.0f\n", heal_note_pre, P.hp); fflush(stdout); }
#endif
        { const char *mg = monogrinder();   // Monogrinder: "Monomate", then "MONOGRINDER", then "<name> +1" under it
          if (mg) {
              static char mg_txt[48];   // fx_text keeps the pointer
              snprintf(mg_txt, sizeof mg_txt, "%s +1", mg);
              fx_text(P.x, P.y - 92, "Monomate", RGB(120, 255, 160));
              fx_text(P.x, P.y - 76, "MONOGRINDER", RGB(255, 220, 90));
              fx_text(P.x, P.y - 60, mg_txt, RGB(255, 245, 200));
              audio_sfx(SFX_LEVELUP);
#ifndef NXDK
              if (g_autoplay) { printf("MONOGRINDER %.0f s: %s\n", s_time, mg_txt); fflush(stdout); }
#endif
          } else fx_text(P.x, P.y - 60, "Monomate", RGB(120, 255, 160)); }
        break;
    case PK_TRIMATE: heal_note_pre = P.hp; P.hp = P.maxhp; heal_note(heal_note_pre); fx_text(P.x, P.y - 60, "Trimate", RGB(120, 255, 160)); audio_sfx(SFX_HEAL); break;
    case PK_SCAPE: P.scapes++; fx_text(P.x, P.y - 60, "Scape Doll", RGB(255, 200, 255)); audio_sfx(SFX_CONFIRM); break;
    case PK_REDBOX: s_redbox_n++; rb_log("open", 0); open_redbox(); break;   // (a second box waits, below)
    case PK_CELL: {   // a MAG cell nobody has found yet: its look unlocks for every MAG at once
        int left = cells_left(), k = left ? rng_int(left) : -1;
        for (int c = 0; c < NUM_MAG_CELLS && k >= 0; c++) if (!(g_save.cells >> c & 1) && k-- == 0) {
            g_save.cells |= 1u << c; s_cell_found = c; save_store();
            fx_text(P.x, P.y - 74, g_mag_cells[c].name, RGB(120, 230, 255));
            fx_text(P.x, P.y - 58, "New MAG look!", RGB(255, 240, 150));
        }
        audio_sfx(SFX_RARE);
        break; }
    }
}
static void update_pickups(float dt)
{
#ifndef NXDK
    if (getenv("RS_PKLOG") && (int)(s_time / 60) != (int)((s_time - dt) / 60)) {   // PC test (0.9.3): the floor never fills up
        int mg = 0, ty[8] = { 0 }, far = 0; for (int i = 0; i < MAX_PICKUPS; i++) if (s_pk[i].alive) { if (s_pk[i].magnet > 120) mg++; ty[s_pk[i].type & 7]++; if (dist2(s_pk[i].x, s_pk[i].y, P.x, P.y) > 1200.0f * 1200) far++; }
        printf("PKLOG   exp %d meseta %d mono %d tri %d pipe %d scape %d redbox %d cell %d, %d over 1200 px away\n", ty[0], ty[1], ty[2], ty[3], ty[4], ty[5], ty[6], ty[7], far);
        if (walls_on()) { int inr = 0, bad = 0; for (int i = 0; i < MAX_ENEMIES; i++) if (s_en[i].alive && ground_walker(&g_enemies[s_en[i].type]) && map_wall_field(s_en[i].x, s_en[i].y, NULL, NULL) < 0) inr++;
            for (int i = 0; i < MAX_PICKUPS; i++) if (s_pk[i].alive && !s_pk[i].magnet && (map_wall_field(s_pk[i].x, s_pk[i].y, NULL, NULL) < 0 || !ff_reach(s_pk[i].x, s_pk[i].y))) bad++;
            printf("PKLOG   walkers inside rock %d, pickups out of reach %d\n", inr, bad); }
        printf("PKLOG %.0f s: %d pickups on the floor, %d pulled in for 2 s+, Lv%d\n", s_time, s_npk, mg, P.level); fflush(stdout);
    }
#endif
    for (int b = 0; b < MAX_BOXES; b++) if (s_box[b].alive && dist2(s_box[b].x, s_box[b].y, P.x, P.y) < 30 * 30) box_break(b);   // crate drawn 1.5x since 2026-12-05
    float pr2 = P.pickup_r * P.pickup_r;
    for (int i = 0; i < MAX_PICKUPS; i++) {
        Pickup *p = &s_pk[i];
        if (!p->alive) continue;
        p->t += dt;
        if (p->type == PK_TELEPIPE) {
            // a telepipe stands where it dropped, as in PSO: step into it to warp. It arms after 0.8 s,
            // so one that drops at your feet doesn't fire at once
            pipe_emit(p, dt);
            if (p->t > CFG_TELEPIPE_ARM_SECS && dist2(p->x, p->y, P.x, P.y) < 18 * 18) { p->alive = 0; s_npk--; telepipe_use(); }
            continue;
        }
        float d2 = dist2(p->x, p->y, P.x, P.y - 10);
        if (!p->magnet && d2 < pr2 && p->type != PK_REDBOX) p->magnet = 1;
        if (p->type == PK_REDBOX && d2 < 26 * 26) p->magnet = 1;
        if (p->magnet) {
            float dx = P.x - p->x, dy = P.y - 10 - p->y, l = sqrtf(dx * dx + dy * dy) + 0.01f;
            float v = CFG_PICKUP_MAGNET_SPEED + (p->magnet * 6);
            if (p->magnet < 600) p->magnet += dt * 60;   // (per time, 0.9.9.2: was per frame)
            // never past you (0.9.3): a fast one used to jump over the 14 px catch circle and then bounce from side to
            // side for good, its slot taken forever - enough of them (telepipe / boss vacuums from far away, low frame
            // rates) filled the floor, and every later drop (red boxes too) was lost
            float step = v * dt;
            if (step >= l - 13) { p->x = P.x; p->y = P.y - 10; l = 0; }
            else { p->x += dx / l * step; p->y += dy / l * step; }
            // a second red box reached the same frame waits for the first one's screen to close
            if (l < 14 && !(p->type == PK_REDBOX && s_state == ST_REDBOX)) {
                pickup_collect(p, 0);
            }
        }
    }
    while (P.exp >= P.exp_next) {
        P.exp -= P.exp_next; P.level++; P.exp_next = exp_to_next(P.level);
        if (unit_heavenly(U_ABILITY)) { recompute(); PERK(5); }
        if (s_nlv < 100) s_lv_time[s_nlv++] = (u16)MINF(s_time, 65535);
        s_pending_levels++;
    }
}

// the boss portal phase: spawns stop when the portal opens, but the clock keeps running while enemies are left;
// it only stands still once you have cleared the field before going in (user 2026-12-15), and until the boss lands
static int portal_field_clear(void)   // nothing left that could come to you (nests, switches and lilies stand still)
{
    if (s_alive_count <= 0) return 1;
    for (int i = 0; i < MAX_ENEMIES; i++) if (s_en[i].alive && g_enemies[s_en[i].type].speed > 0) return 0;
    return 1;
}
static int run_clock_paused(void) { return (s_portal == PORTAL_BOSS && portal_field_clear()) || (s_arena && (s_boss_wait > 0 || s_boss_beaten)); }   // (0.9.9.2: and in the empty arena after the boss)

// the Forest enemy a list names, as the Cave's counterpart when in the Cave (endless events)
static int area_type(int t)
{
    if (s_cfg.area == AREA_RUINS) switch (t) {
    case E_BOOMA: return E_DIMENIAN;   case E_GOBOOMA: return E_DELSABER;   case E_GIGOBOOMA: return E_SO_DIMENIAN;
    case E_RAPPY: case E_SAVAGE_WOLF: return E_CLAW;   case E_BARBAROUS_WOLF: return E_DARK_GUNNER;   case E_MOTHMANT: return E_CLAW;
    case E_MONEST: return E_BULCLAW;   case E_HILDEBEAR: return E_DARK_BELRA;
    default: return t;
    }
    if (s_cfg.area == AREA_MINE) switch (t) {
    case E_BOOMA: return E_DUBCHIC;   case E_GOBOOMA: case E_BARBAROUS_WOLF: return E_GILLCHIC;   case E_GIGOBOOMA: return E_CANANE;
    case E_RAPPY: case E_SAVAGE_WOLF: return E_SINOW_BEAT;   case E_MOTHMANT: return E_CANADINE;   case E_MONEST: return E_DUBSWITCH;
    case E_HILDEBEAR: return E_GARANZ;
    default: return t;
    }
    if (s_cfg.area != AREA_CAVE) return t;
    switch (t) {
    case E_BOOMA: return E_EVIL_SHARK;   case E_GOBOOMA: return E_PAL_SHARK;   case E_GIGOBOOMA: return E_GUIL_SHARK;
    case E_RAPPY: case E_SAVAGE_WOLF: return E_POFUILLY;   case E_BARBAROUS_WOLF: return E_PAL_SHARK;
    case E_MOTHMANT: return E_NANO_DRAGON;   case E_MONEST: return E_POISON_LILY;   case E_HILDEBEAR: return E_GRASS_ASSASSIN;
    default: return t;
    }
}
// ------------------------------------------------------------------ endless, per stage (refine 2026-12-18)
// Each stage has its own endless: an event list (cycled, half again bigger each lap), its own big threat every
// CFG_ENDLESS_DRAGON_SECS, a stage hazard every CFG_ENDLESS_HAZARD_SECS, gold elites every CFG_ELITE_SECS and a
// meseta milestone every CFG_ENDLESS_MILESTONE_SECS. From CFG_ENDLESS2_START (21:00) ENDLESS+ compounds on top:
// HP / damage grow by a % a minute, the stream speeds up, and events / hazards / elites / threats come sooner.
// After VS (walls of foes that close in, bat swarms across the screen, the curse ramp), HoloCure / Halls of Torment
// (elites with sure loot, time milestones) and the open-source vs-clone event lists.
static float stage_dmg_mult(void)
{
    return s_cfg.area == AREA_CAVE ? CFG_CAVE_DMG : s_cfg.area == AREA_MINE ? CFG_MINE_DMG : s_cfg.area == AREA_RUINS ? CFG_RUINS_DMG : 1.0f;
}
// a hazard hit: a Hildebear-tier hit as of now (difficulty, clock, endless, ENDLESS+, stage)
static float endless_hz_dmg(void) { return endless_dmg_scale(g_enemies[E_HILDEBEAR].dmg, 0) * stage_dmg_mult() * CFG_ENDLESS_HAZARD_DMG; }
// a spot near you (dist r0..r1 px), round
static void near_pos(float r0, float r1, float *x, float *y)
{
    float a = rng_range(0, 2 * PI_F), r = rng_range(r0, r1);
    *x = P.x + cosf(a) * r; *y = P.y + sinf(a) * r * 0.8f;
}
// Forest: the Dragon circles overhead and rains fireballs - one on you, the rest scattered around
static void hz_forest(int i, int more)
{
    int n = MINF(12, 5 + i / 2 + more);
    float dmg = endless_hz_dmg();
    for (int j = 0; j < n; j++) {
        float x = P.x, y = P.y; if (j) near_pos(50, 260, &x, &y);
        Hazard *h = hz_add(HZ_FIRE, x, y, 1.1f + j * 0.12f, 0.15f, dmg); (void)h;
    }
    fx_text(P.x, P.y - 90, "Fire rain!", RGB(255, 150, 60)); audio_sfx_ex(SFX_WARNING, 110, 0.9f, 0);
}
// Cave: the ceiling comes down - rocks on you and all around
static void hz_cave(int i, int more)
{
    int n = MINF(14, 6 + i / 2 + more);
    float dmg = endless_hz_dmg();
    for (int j = 0; j < n; j++) {
        float x = P.x, y = P.y; if (j) near_pos(40, 240, &x, &y);
        hz_add(HZ_JUNK, x, y, 1.0f + j * 0.1f, 0.15f, dmg);
    }
    s_shake = MAXF(s_shake, 0.3f);
    fx_text(P.x, P.y - 90, "Cave-in!", RGB(220, 190, 140)); audio_sfx_ex(SFX_WARNING, 110, 0.8f, 0);
}
// Mine: Vol Opt's security system - laser lines crossing where you stand, or a volley of homing missiles
static void hz_mine(int i, int more)
{
    float dmg = endless_hz_dmg();
    if (!(i & 1)) {
        int n = MINF(4, 2 + i / 4 + more / 2);
        float a0 = rng_range(0, PI_F);
        for (int j = 0; j < n; j++) {
            Hazard *h = hz_add(HZ_LASER, P.x + rng_range(-30, 30), P.y + rng_range(-30, 30), 1.1f + j * 0.25f, 0.45f, dmg * 0.8f);
            if (h) h->a = a0 + j * PI_F / n;
        }
        fx_text(P.x, P.y - 90, "Security lasers!", RGB(255, 90, 80)); audio_sfx_ex(SFX_WARNING, 120, 1.4f, 0);
    } else {
        int n = MINF(10, 4 + i / 3 + more);
        for (int j = 0; j < n; j++) {
            float x, y; ring_pos(430, &x, &y);
            float ang = atan2f(P.y - y, P.x - x) + rng_range(-0.4f, 0.4f);
            eshot_add(x, y, cosf(ang) * CFG_MISSILE_SPD, sinf(ang) * CFG_MISSILE_SPD, 4.5f, dmg * 0.5f, 7, E_VOLOPT, ES_MISSILE);
        }
        fx_text(P.x, P.y - 90, "Incoming missiles!", RGB(255, 160, 80)); audio_sfx_ex(SFX_WARNING, 120, 1.2f, 0);
    }
}
// Ruins: Dark Falz's shadow - dark bursts under and around you, or a closing ring of frost orbs with one gap
static void hz_ruins(int i, int more)
{
    float dmg = endless_hz_dmg();
    if (!(i & 1)) {
        int n = MINF(8, 4 + i / 3 + more);
        Hazard *h = hz_add(HZ_DARK, P.x, P.y, 1.2f, 0.2f, dmg); if (h) h->r = 70;
        float a0 = rng_range(0, 2 * PI_F);
        for (int j = 0; j < n; j++) {
            float a = a0 + j * 2 * PI_F / n;
            h = hz_add(HZ_DARK, P.x + cosf(a) * 150, P.y + sinf(a) * 120, 1.5f + (j & 1) * 0.3f, 0.2f, dmg); if (h) h->r = 60;
        }
        fx_text(P.x, P.y - 90, "Darkness gathers!", RGB(200, 130, 255)); audio_sfx_ex(SFX_WARNING, 110, 0.7f, 0);
    } else {
        int n = 24, gap = rng_int(n), gw = MAXF(2, 4 - (i + more) / 4);   // the gap narrows as it goes on (4 orbs -> 2)
        for (int j = 0; j < n; j++) {
            int d = (j - gap + n) % n; if (d < gw) continue;
            float a = j * 2 * PI_F / n, x = P.x + cosf(a) * 380, y = P.y + sinf(a) * 300;
            eshot_add(x, y, -cosf(a) * 140, -sinf(a) * 110, 4.5f, dmg * 0.6f, 11, E_DARK_FALZ, ES_ICE);
        }
        fx_text(P.x, P.y - 90, "Frost closes in!", RGB(150, 220, 255)); audio_sfx_ex(SFX_WARNING, 110, 1.1f, 0);
    }
}

// each stage's endless events. EV_WALL = a ring of foes at the view's edge closing in (one gap), EV_GARDEN = foes appear
// around you in sight (turrets: lilies, Gillchics, Dark Gunners), EV_CROSS = two flyer swarms crossing (EV_LINE x2)
static const EventDef s_end_forest[] = {
    { 0, E_GIGOBOOMA, 36, EV_WALL },    { 0, E_MOTHMANT, 30, EV_CROSS },    { 0, E_RAPPY, 20, EV_PACK },        // Rappy rush: blue birds more likely
    { 0, E_HILDEBEAR, 4, EV_PACK },     { 0, E_BARBAROUS_WOLF, 14, EV_PACK }, { 0, E_MONEST, 4, EV_GARDEN },
    { 0, E_GOBOOMA, 50, EV_RING },      { 0, E_MOTHMANT, 70, EV_RING },
};
static const EventDef s_end_cave[] = {
    { 0, E_GUIL_SHARK, 36, EV_WALL },   { 0, E_NANO_DRAGON, 16, EV_CROSS }, { 0, E_POISON_LILY, 10, EV_GARDEN },
    { 0, E_POFUILLY, 24, EV_PACK },     { 0, E_GRASS_ASSASSIN, 2, EV_PACK }, { 0, E_PAL_SHARK, 50, EV_RING },
    { 0, E_NANO_DRAGON, 24, EV_RING },  { 0, E_PAN_ARMS, 2, EV_SINGLE },
};
static const EventDef s_end_mine[] = {
    { 0, E_CANANE, 10, EV_WALL },       { 0, E_CANADINE, 30, EV_CROSS },    { 0, E_GILLCHIC, 10, EV_GARDEN },
    { 0, E_SINOW_BEAT, 16, EV_PACK },   { 0, E_DUBSWITCH, 3, EV_GARDEN },   { 0, E_DUBCHIC, 40, EV_RING },
    { 0, E_GARANZ, 2, EV_PACK },        { 0, E_CANADINE, 60, EV_RING },
};
static const EventDef s_end_ruins[] = {
    { 0, E_SO_DIMENIAN, 36, EV_WALL },  { 0, E_DARK_GUNNER, 8, EV_GARDEN }, { 0, E_CHAOS_SORCERER, 3, EV_PACK },
    { 0, E_DARVANT, 24, EV_WALL },      { 0, E_DELSABER, 14, EV_PACK },     { 0, E_BULCLAW, 3, EV_GARDEN },
    { 0, E_DARK_BELRA, 2, EV_PACK },    { 0, E_CLAW, 60, EV_RING },
};
typedef struct { const EventDef *ev; int nev; int threat, threat_n; const char *warn; void (*hazard)(int i, int more); } EndlessDef;
static const EndlessDef s_endless_defs[NUM_AREAS] = {
    { s_end_forest, ARRAY_LEN(s_end_forest), E_DRAGON, 1, "WARNING: DRAGON", hz_forest },
    { s_end_cave,   ARRAY_LEN(s_end_cave),   E_PAN_ARMS, 3, "WARNING: PAN ARMS", hz_cave },
    { s_end_mine,   ARRAY_LEN(s_end_mine),   E_GARANZ, 3, "WARNING: GARANZ", hz_mine },
    { s_end_ruins,  ARRAY_LEN(s_end_ruins),  E_CHAOS_BRINGER, 2, "WARNING: CHAOS BRINGER", hz_ruins },
};

#ifndef NXDK
#define ELOG(...) do { if (g_autoplay) { printf("ENDLESS %5.0f s: ", s_time); printf(__VA_ARGS__); printf("\n"); fflush(stdout); } } while (0)
#else
#define ELOG(...) do { } while (0)
#endif
// an elite: one of the stream's foes, gold, tougher, sure loot (endless; Ultimate from CFG_ULT_ELITE_START too)
static void elite_spawn(const WaveDef *w)
{
    int pool[4], np = 0;
    for (int t = 0; t < 4; t++) if (w->types[t] >= 0 && g_enemies[w->types[t]].dmg > 0 && g_enemies[w->types[t]].hp >= 20) pool[np++] = w->types[t];
    if (!np) return;
    float x, y; ring_pos(420, &x, &y);
    int k = enemy_spawn(pool[rng_int(np)], x, y);
    if (k < 0) return;
    Enemy *e = &s_en[k]; e->elite = 1; if (!e->bbit) e->bbit = big_bit();
    e->maxhp = e->hp *= CFG_ELITE_HP; e->dmg *= CFG_ELITE_DMG;
    fx_text(P.x, P.y - 90, "An elite appears!", RGB(255, 210, 80)); audio_sfx_ex(SFX_RARE, 90, 0.8f, 0);
    if (g_autoplay) { printf("ELITE %d at %.1f s (hp %.0f dmg %.1f)\n", e->type, s_time, e->maxhp, e->dmg); fflush(stdout); }
}
static void endless_director(const WaveDef *w)
{
    const EndlessDef *ed = &s_endless_defs[s_cfg.area];
    float gapk = s_endless2_on ? (float)CFG_ENDLESS2_EVENT_SECS / CFG_ENDLESS_EVENT_SECS : 1.0f;   // ENDLESS+: everything comes sooner
    int more = (int)(ENDLESS2_MIN() / 2);   // ENDLESS+: +1 to hazard counts every 2 min
    // ENDLESS+ begins (21:00, or as endless starts if the boss took longer)
    if (!s_endless2_on && s_time >= endless2_start()) {
        s_endless2_on = 1; s_endless2_t0 = s_time;
        s_endless_ev_t = MINF(s_endless_ev_t, s_time + 8);   // and the first harder event right away
        fx_text(P.x, P.y - 104, "ENDLESS+", RGB(255, 70, 50));
        fx_text(P.x, P.y - 88, "They grow stronger every minute", RGB(255, 190, 170));
        audio_sfx(SFX_WARNING); audio_sfx_ex(SFX_PB, 150, 0.7f, 0); s_shake = MAXF(s_shake, 0.4f);
        ELOG("ENDLESS+ on");
    }
    // events
    if (s_time >= s_endless_ev_t) {
        EventDef e = ed->ev[s_endless_ev_i % ed->nev];
        e.count += e.count * (s_endless_ev_i / ed->nev) / 2;   // each lap of the list is half again bigger
        if (e.pattern == EV_SINGLE || e.type == E_HILDEBEAR || e.type == E_GRASS_ASSASSIN || e.type == E_GARANZ || e.type == E_DARK_BELRA || e.type == E_CHAOS_SORCERER)
            e.count = MINF(e.count, 8);   // the heavies stay countable
        spawn_event(&e);
        ELOG("event %d: type %d x%d pattern %d (alive %d)", s_endless_ev_i, e.type, e.count, e.pattern, count_alive());
        s_endless_ev_i++; s_endless_ev_t = s_time + CFG_ENDLESS_EVENT_SECS * gapk;
    }
    // the stage hazard
    if (s_time >= s_endless_hz_t) {
        ed->hazard(s_endless_hz_i, more);
        { int nh = 0; for (int q = 0; q < MAX_HAZ; q++) nh += s_hz[q].alive; (void)nh; ELOG("hazard %d (more %d): %d hazards live, hazard dmg %.1f", s_endless_hz_i, more, nh, endless_hz_dmg()); }
        s_endless_hz_i++; s_endless_hz_t = s_time + CFG_ENDLESS_HAZARD_SECS * gapk;
    }
    // the stage's big threat: the Dragon (tougher each time), or a group that grows by one each time
    if (s_time >= s_endless_dragon_t) {
        if (ed->threat == E_DRAGON) {
            float x, y; ring_pos(380, &x, &y);
            int k = enemy_spawn(E_DRAGON, x, y);
            if (k >= 0) { s_en[k].maxhp = s_en[k].hp *= 1 + 0.5f * (s_endless_dragons + 1); s_boss_idx = k; }   // the boss's full HP (user 2026-12-14: endless isn't meant to be survived long)
        } else { EventDef th = { 0, ed->threat, MINF(8, ed->threat_n + s_endless_dragons), EV_SINGLE }; spawn_event(&th); }
        s_endless_dragons++;   // (the Ruins' pair never grew before: fixed)
        ELOG("threat %d #%d", ed->threat, s_endless_dragons);
        fx_text(P.x, P.y - 90, ed->warn, RGB(255, 80, 60)); audio_sfx(SFX_WARNING);
        s_endless_dragon_t = s_time + (s_endless2_on ? CFG_ENDLESS2_BOSS_SECS : CFG_ENDLESS_DRAGON_SECS);
    }
    // an elite: one of the stream's foes, gold, tougher, sure loot
    if (w && s_time >= s_elite_t) {
        elite_spawn(w);
        s_elite_t = s_time + CFG_ELITE_SECS * gapk;
    }
    // milestones: every 5 min survived in endless, meseta (more each time)
    if ((s_time - s_endless_t0) >= (s_endless_ms + 1) * (float)CFG_ENDLESS_MILESTONE_SECS) {
        static char ms_txt[2][40];   // fx_text keeps the pointer
        s_endless_ms++;
        u32 amt = (u32)(CFG_ENDLESS_MILESTONE_MESETA * s_endless_ms * g_diff_reward[s_cfg.diff] * MESETA_GAIN + 0.5f);
        s_meseta += amt;
        snprintf(ms_txt[0], sizeof ms_txt[0], "Endless %d:00 survived", s_endless_ms * CFG_ENDLESS_MILESTONE_SECS / 60);
        snprintf(ms_txt[1], sizeof ms_txt[1], "+%u Meseta", (unsigned)amt);
        fx_text(P.x, P.y - 104, ms_txt[0], RGB(255, 240, 160));
        fx_text(P.x, P.y - 88, ms_txt[1], RGB(255, 220, 90));
        audio_sfx(SFX_RARE); audio_sfx_ex(SFX_MESETA, 160, 1, 0);
        ELOG("milestone %d: +%u meseta", s_endless_ms, (unsigned)amt);
    }
}
// Red boxes keep to a plan until 15:00 (user 2026-12-25: there were long gaps, and most runners got away): CFG_REDBOX_EARLY boxes
// by 8:00, CFG_REDBOX_LATE more by 15:00, evenly spread. Counted are the boxes that dropped (from any foe), the runners on the field
// and those that got away for good (runner_gone); when that falls behind the plan, a runner comes, whatever else the stage sends
// just then.
static void redbox_pacer(void)
{
    static const float early[] = CFG_REDBOX_EARLY, late[] = CFG_REDBOX_LATE;
    static const u8 runner[] = { E_AL_RAPPY, E_POUILLY, E_SINOW_GOLD, E_LA_DIMENIAN };
    if (s_endless || s_time < CFG_REDBOX_START || s_time >= CFG_REDBOX_END || s_time < s_rb_next) return;
    if (!s_rb_late && s_time >= CFG_REDBOX_SPLIT) { s_rb_late = 1; s_rb_base = s_rb_drops; s_rb_lost = 0; }   // the second part starts fresh
    float t0 = s_rb_late ? CFG_REDBOX_SPLIT : CFG_REDBOX_START, t1 = s_rb_late ? CFG_REDBOX_END : CFG_REDBOX_SPLIT;
    float plan = (s_rb_late ? late : early)[s_cfg.area] * (1 + P.luck * CFG_REDBOX_LUCK) * MINF(1, (s_time + CFG_REDBOX_LEAD - t0) / (t1 - t0));
    int near = 0, have = s_rb_drops - s_rb_base + s_rb_lost;
    for (int i = 0; i < MAX_ENEMIES; i++) if (s_en[i].alive && g_enemies[s_en[i].type].behavior == B_RAPPY_RARE) {
        have++; near += dist2(s_en[i].x, s_en[i].y, P.x, P.y) < 800 * 800;
    }
    if (near >= CFG_REDBOX_RUNNERS || plan - have < s_rb_th) return;
    float a = atan2f(P.fy, P.fx) + rng_range(-1.0f, 1.0f), x = P.x + cosf(a) * 430, y = P.y + sinf(a) * 430;   // ahead of you, just out of view
    push_out_of_view(&x, &y, 0);
    if (enemy_spawn(runner[s_cfg.area], x, y) < 0) return;
    s_rb_next = s_time + CFG_REDBOX_GAP; s_rb_th = rng_range(0.1f, 1.0f);   // uneven gaps
}
static void spawn_director(float dt)
{
#ifndef NXDK
    if (s_appr_on) {   // RS_APPROACH: s_appr_rate foes/s appear on a ring just off-screen and walk in; one that reaches you is a leak (removed)
        s_appr_acc += s_appr_rate * dt;
        for (; s_appr_acc >= 1; s_appr_acc -= 1) {
            float a = rng_range(0, 2 * PI_F);
            int k = enemy_spawn(s_crowd_type, P.x + cosf(a) * s_appr_r, P.y + sinf(a) * s_appr_r * 0.75f);
            if (k >= 0 && s_crowd_hp > 0) s_en[k].maxhp = s_en[k].hp = s_crowd_hp * rng_range(0.6f, 1.4f);
            if (k >= 0) s_appr_spawned++;
        }
        for (int i = 0; i < MAX_ENEMIES; i++) {
            Enemy *e = &s_en[i];
            if (!e->alive) continue;
            float rr = g_enemies[e->type].radius + 18;
            if (dist2(e->x, e->y, P.x, P.y) < rr * rr) { e->alive = 0; s_appr_leaks++; }
        }
        return;
    }
    if (s_crowd_n > 0) {   // RS_CROWD: keep s_crowd_n foes in a ring around you (killed ones come straight back), no waves / events
        for (int g = 0; g < 400 && count_alive() < s_crowd_n; g++) {
            float a = rng_range(0, 2 * PI_F), r = sqrtf(rng_range(s_crowd_r0 * s_crowd_r0, s_crowd_r1 * s_crowd_r1));
            int k = enemy_spawn(s_crowd_type, P.x + cosf(a) * r, P.y + sinf(a) * r);
            if (k < 0) break;
            if (s_crowd_hp > 0) s_en[k].maxhp = s_en[k].hp = s_crowd_hp * rng_range(0.6f, 1.4f);   // a mixed crowd (no single kill breakpoint)
        }
        if (s_dummy) for (int i = 0; i < MAX_ENEMIES; i++) if (s_en[i].alive) { s_en[i].x = P.x + 55; s_en[i].y = P.y + 12; s_en[i].kx = s_en[i].ky = 0; s_en[i].frozen = 0.5f; }
        (void)dt; return;
    }
#endif
    while (s_next_event < run_nevents() && s_time >= run_event(s_next_event)->t) {
        if (!(run_event(s_next_event)->pattern == EV_BOSS && s_boss_spawned)) spawn_event(run_event(s_next_event));
        s_next_event++;
    }
    if (s_arena || s_portal == PORTAL_BOSS || run_clock_paused()) return;   // the boss arena: just the boss; no new enemies while the portal waits
    const WaveDef *w = NULL;
    for (int i = 0; i < run_nwaves(); i++) if (s_time >= run_wave(i)->t0 && s_time < run_wave(i)->t1) w = run_wave(i);
    static WaveDef ew;
    if (!w && run_nwaves()) {
        // past the last wave: until you take the portal it keeps going as is; in endless it ramps up
        ew = *run_wave(run_nwaves() - 1);
        if (s_endless) {
            float k = ENDLESS_MIN();
            ew.t0 = (int)s_endless_t0; ew.t1 = ew.t0 + 3600;
            float k2 = ENDLESS2_MIN();   // ENDLESS+: faster and more on top
            ew.rate = MINF(s_endless2_on ? CFG_ENDLESS2_RATE_MAX : 18, ew.rate * (1 + 0.12f * k) * (1 + CFG_ENDLESS2_RATE_PER_MIN * k2));
            ew.cap = (int)MINF(MAX_ENEMIES - 40, ew.cap + 15 * k + CFG_ENDLESS2_CAP_PER_MIN * k2);
            if (k >= 3) ew.types[3] = area_type(E_HILDEBEAR);   // the odd Hildebear (Grass Assassin) joins the stream
        } else { ew.t0 = (int)s_time - 60; ew.t1 = (int)s_time + 60; }
        w = &ew;
    }
#ifndef NXDK
    { static const WaveDef *lw; if (g_autoplay && w && w != &ew && w != lw) { printf("WAVE %d-%d rate %.1f at %.0f s\n", w->t0, w->t1, w->rate, s_time); fflush(stdout); } lw = w; }
#endif
    if (s_endless) endless_director(w);
    else if (w && is_ult() && s_time >= CFG_ULT_ELITE_START && s_time >= s_ult_elite_t) {   // Ultimate: elites from 12:00
        elite_spawn(w); s_ult_elite_t = s_time + CFG_ELITE_SECS;
    }
    if (!w) return;
    redbox_pacer();
    // VS-style pressure: below the wave's minimum (half its cap, growing through the wave)
    // the director spawns much faster, so killing everything only buys a few seconds
    float wp = (s_time - w->t0) / (float)(w->t1 - w->t0);
    int minimum = s_time < 60 ? 0 : (int)(w->cap * (0.3f + 0.25f * wp));   // a gentle first minute
    float rate = w->rate * (count_alive() < minimum ? 2.5f : 1.0f);
    s_spawn_acc += rate * dt;
    while (s_spawn_acc >= 1) {
        s_spawn_acc -= 1;
        if (count_alive() >= w->cap) continue;
        int nt = 0; while (nt < 4 && w->types[nt] >= 0) nt++;
        int type = w->types[rng_int(nt)];
        // rare variants, after redbox_pacer's time (Luck: more of them)
        if ((s_endless || s_time >= CFG_REDBOX_END) && rng_f() < CFG_ALRAPPY_CHANCE + P.luck * CFG_ALRAPPY_LUCK)
            type = type == E_RAPPY ? E_AL_RAPPY : type == E_POFUILLY ? E_POUILLY : type == E_SINOW_BEAT ? E_SINOW_GOLD : type == E_DIMENIAN || type == E_SO_DIMENIAN ? E_LA_DIMENIAN : type;
        float x, y; ring_pos(rng_range(400, 460), &x, &y);
        enemy_spawn(type, x, y);
    }
    // breakable boxes
    s_box_t -= dt;
    if (s_box_t <= 0) {
        s_box_t = CFG_CRATE_EVERY_MIN + rng_range(0, CFG_CRATE_EVERY_RAND);
        // crates left far behind are recycled (all 12 slots used to fill up on a long walk and none came again)
        for (int b = 0; b < MAX_BOXES; b++) if (s_box[b].alive && dist2(s_box[b].x, s_box[b].y, P.x, P.y) > 1400.0f * 1400.0f) s_box[b].alive = 0;
        for (int b = 0; b < MAX_BOXES; b++) if (!s_box[b].alive) {
            float x, y; offscreen_pos(&x, &y);   // never in view (user 2026-12-05: crates popping in were obvious)
            for (int t = 0; t < 12 && (on_path(x, y) || spot_hidden(x, y, 30)); t++) offscreen_pos(&x, &y);   // never on a path or in the scenery (user 2026-12-09)
            if (on_path(x, y) || spot_hidden(x, y, 30)) break;   // no clear spot this time: try again next round
            s_box[b] = (Box){ x, y, 1 }; break;
        }
    }
}

// The pre-2026-12-05 bot (twitchy, but the balance numbers in DESIGN.md were measured with it): RS_BOT=old
static void autoplay_input_old(Input *in)
{
    float ax = 0, ay = 0, nd = 1e9f, nx = 0, ny = 0;
    for (int k = 0; k < s_nvis; k++) {
        Enemy *e = &s_en[s_vis[k]];
        float dx = P.x - e->x, dy = P.y - e->y, d2 = dx * dx + dy * dy + 1;
        if (d2 < 75 * 75) { ax += dx / d2; ay += dy / d2; }
        if (d2 < nd) { nd = d2; nx = -dx; ny = -dy; }
    }
    float l = sqrtf(ax * ax + ay * ay);
    if (l > 0) { ax /= l; ay /= l; }
    else if (nd < 1e8f && nd > 130 * 130) { float q = sqrtf(nd); ax = nx / q * 0.7f; ay = ny / q * 0.7f; }
    ax += cosf(s_anim * 0.3f) * 0.5f; ay += sinf(s_anim * 0.3f) * 0.5f;
    if (l == 0) {
        float bd = 260 * 260; int bi = -1;
        for (int i = 0; i < MAX_PICKUPS; i++) if (s_pk[i].alive && !s_pk[i].magnet) {
            float d = dist2(s_pk[i].x, s_pk[i].y, P.x, P.y);
            if (d < bd) { bd = d; bi = i; }
        }
        if (bi >= 0) { float dx = s_pk[bi].x - P.x, dy = s_pk[bi].y - P.y, q = sqrtf(bd) + 0.01f; ax += dx / q * 1.5f; ay += dy / q * 1.5f; }
    }
    for (int i = 0; i < MAX_PICKUPS; i++) if (s_pk[i].alive && s_pk[i].type == PK_REDBOX && dist2(s_pk[i].x, s_pk[i].y, P.x, P.y) < 300 * 300) {
        float dx = s_pk[i].x - P.x, dy = s_pk[i].y - P.y, q = sqrtf(dx * dx + dy * dy) + 0.01f; ax += dx / q * 2; ay += dy / q * 2; break;
    }
    if (s_portal && (s_portal == PORTAL_BOSS || getenv_test("RS_ENDLESS"))) {
        float dx = s_portal_x - P.x, dy = s_portal_y - P.y, q = sqrtf(dx * dx + dy * dy) + 0.01f; ax += dx / q * 4; ay += dy / q * 4;
    }
    l = sqrtf(ax * ax + ay * ay) + 0.001f;
    in->mx = ax / l; in->my = ay / l;
}
#ifndef NXDK
static int s_runtest = -1;   // PC test RS_RUNNERTEST=enemy id: you chase that red box runner, again and again (tools/runnertest.js)
static struct { int i; float t, x, y, lx, ly; unsigned n, wall, fast, fastw, jump, cross, stuck, flip; float top, far, near, sum, seen_t; int chases, caught, seen, seen1; } s_rt = { -1 };
static void runner_test_input(Input *in)
{
    if (s_rt.i < 0 || !s_en[s_rt.i].alive) return;
    float dx = s_en[s_rt.i].x - P.x, dy = s_en[s_rt.i].y - P.y, l = sqrtf(dx * dx + dy * dy) + 0.01f;
    in->mx = l > 45 ? dx / l : 0; in->my = l > 45 ? dy / l : 0;
}
static void runner_test_pre(float dt)
{
    s_rt.t -= dt; P.hp = P.maxhp;
    if (s_rt.i < 0 || !s_en[s_rt.i].alive || s_en[s_rt.i].type != s_runtest || s_rt.t <= 0) {
        if (s_rt.i >= 0 && s_en[s_rt.i].alive) { s_en[s_rt.i].alive = 0; s_alive_count--; s_rt.chases++; s_rt.caught += s_rt.near < 60; }
        s_rt.near = 9999;
        for (int k = 0; k < 200; k++) { float x = rng_range(-3000, 3000), y = rng_range(-3000, 3000); if (!walls_on() || map_wall_field(x, y, NULL, NULL) > 30) { P.x = x; P.y = y; break; } }
        s_ff_ok = 0; s_fb.busy = 0; s_ff_t = 0; flow_update(0);
        for (int k = 0; k < 200; k++) { float a = rng_range(0, 2 * PI_F), x = P.x + cosf(a) * 200, y = P.y + sinf(a) * 200;
            if (walls_on() && (map_wall_field(x, y, NULL, NULL) < 20 || !ff_reach(x, y))) continue;
            s_rt.i = enemy_spawn(s_runtest, x, y); if (s_rt.i >= 0) { s_en[s_rt.i].hp = s_en[s_rt.i].maxhp = 1e9f; } break; }
        s_rt.t = 10; s_rt.lx = s_rt.ly = 0; s_rt.seen1 = 0;
    }
    if (s_rt.i >= 0) { s_rt.x = s_en[s_rt.i].x; s_rt.y = s_en[s_rt.i].y; }
}
static void runner_test_post(float dt)
{
    if (s_rt.i < 0 || !s_en[s_rt.i].alive) return;
    const Enemy *e = &s_en[s_rt.i]; float mx = e->x - s_rt.x, my = e->y - s_rt.y, m = sqrtf(mx * mx + my * my), k = m / (e->speed * dt + 1e-6f), l = sqrtf(dist2(e->x, e->y, P.x, P.y));
    int wall = walls_on() && map_wall_field(e->x, e->y, NULL, NULL) < g_enemies[e->type].radius * 0.8f + 1.5f;
    if (!s_rt.seen1 && rb_chased(e)) { s_rt.seen1 = 1; s_rt.seen++; s_rt.seen_t += 10 - s_rt.t; }
    s_rt.n++; s_rt.wall += wall; s_rt.sum += l; s_rt.near = MINF(s_rt.near, l);
    if (m > 25) {
        s_rt.jump++; int rock = 0; s_rt.far = MAXF(s_rt.far, m);
        for (float q = 0; q < m; q += 3) if (walls_on() && map_wall_field(s_rt.x + mx * q / m, s_rt.y + my * q / m, NULL, NULL) < 1) rock = 1;
        s_rt.cross += rock;
    } else {
        if (k > 1.15f) { s_rt.fast++; s_rt.fastw += wall; }
        s_rt.top = MAXF(s_rt.top, k);
        if (l < 240 && k < 0.3f) s_rt.stuck++;
        if (m > 0.3f) { if (mx * s_rt.lx + my * s_rt.ly < 0) s_rt.flip++; s_rt.lx = mx; s_rt.ly = my; }
    }
}
static void runner_test_report(void)
{
    if (s_runtest < 0 || !s_rt.n) return;
    printf("RUNNER %s: frames %u | at a wall %.1f%% | faster than its speed %.2f%% (at walls %u of %u, top x%.2f) | jumps %u, through rock %u, longest %.0f px | stuck %.1f%% | about-turns %.2f a second\n", g_enemies[s_runtest].name,
           s_rt.n, 100.0 * s_rt.wall / s_rt.n, 100.0 * s_rt.fast / s_rt.n, s_rt.fastw, s_rt.fast, s_rt.top, s_rt.jump, s_rt.cross, s_rt.far, 100.0 * s_rt.stuck / s_rt.n, s_rt.flip * 60.0 / s_rt.n);
    printf("RUNCATCH %s: chases %d, within 60 px %d, mean distance %.0f, counted as chased %d, after %.1f s\n", g_enemies[s_runtest].name, s_rt.chases, s_rt.caught, s_rt.sum / s_rt.n, s_rt.seen, s_rt.seen_t / MAXF(1, s_rt.seen));
    fflush(stdout);
}
#else
#define s_runtest (-1)
#define runner_test_pre(dt)
#define runner_test_post(dt)
#endif
static void autoplay_input(Input *in)
{
#ifndef NXDK
    if (getenv_test("RS_BOT") && !strcmp(getenv("RS_BOT"), "old")) { autoplay_input_old(in); goto bot_done; }
#endif
    // Demo / test bot (rewritten 2026-12-05, user: it moved erratically). Context steering (Andrew Fray,
    // Game AI Pro 2): 16 headings, each scored interest - danger, then the heading turns toward the best one
    // at a limited rate so it glides instead of twitching.
    //   danger   = enemies / enemy shots close by in that direction (closer = much worse), the arena rim
    //   interest = open ground (fewest enemies around a point 170 px out; weighs more and more up to 5:00),
    //              gems and red boxes on the way, the portal, melee classes edging toward the nearest foe
    //              while nothing is close, and keeping the current heading
    enum { NDIR = 16 };
    static float hx = 0, hy = -1, last_t = -1;
    float dt = s_anim - last_t;
    if (dt <= 0 || dt > 0.25f) dt = 1 / 60.0f;
    last_t = s_anim;
    float late = CLAMP((s_time - 120) / 180, 0, 1);  // 0 until 2:00, 1 from 5:00 on: fights early, hunts open ground late
    int melee = g_items[g_classes[s_cfg.cls].start_item].kind == K_WEAPON;
    float ux[NDIR], uy[NDIR], dang[NDIR], inter[NDIR];
    for (int i = 0; i < NDIR; i++) { float a = 2 * PI_F * i / NDIR; ux[i] = cosf(a); uy[i] = sinf(a); dang[i] = inter[i] = 0; }
    float nd = 1e9f, nx = 0, ny = 0, close = 0;
    for (int k = 0; k < s_nvis; k++) {   // danger: enemies within 260 px
        const Enemy *e = &s_en[s_vis[k]];
        float dx = e->x - P.x, dy = e->y - P.y, d = sqrtf(dx * dx + dy * dy) + 0.01f, rad = g_enemies[e->type].radius;
        if (d < nd) { nd = d; nx = dx / d; ny = dy / d; }
        int bh = g_enemies[e->type].behavior;
        if (bh == B_DELSABER && leap_marked(e) && dist2(e->tx, e->ty, P.x, P.y) < 80 * 80) {   // inside a Delsaber landing ring: out of it
            float ox = P.x - e->tx, oy = P.y - e->ty, ol = sqrtf(ox * ox + oy * oy) + 0.01f;
            for (int i = 0; i < NDIR; i++) dang[i] -= 1.5f * (ux[i] * ox + uy[i] * oy) / ol;
            close = 1;
        }
        if ((bh == B_WOLF || bh == B_SINOW || bh == B_BRINGER) && (e->state == 1 || e->state == 2) && d < (bh == B_BRINGER ? 520 : 300)) {   // crouched / lunging wolf: get out of its lane, sideways
            float ox = P.x - e->x, oy = P.y - e->y, along = ox * e->tx + oy * e->ty, side = -ox * e->ty + oy * e->tx;
            if (along > -20 && fabsf(side) < 50) {
                float sx = side >= 0 ? -e->ty : e->ty, sy = side >= 0 ? e->tx : -e->tx;   // perpendicular, away from the lane
                for (int i = 0; i < NDIR; i++) { float dp = ux[i] * sx + uy[i] * sy; dang[i] += 1.2f * (1 - fabsf(dp)) + (dp < 0 ? -dp * 1.2f : 0); }
                close = 1;
            }
        }
        if (bh == B_HILDE && leap_marked(e) && dist2(e->tx, e->ty, P.x, P.y) < 110 * 110) {   // Hildebear landing spot: leave it
            float ox = P.x - e->tx, oy = P.y - e->ty, q = sqrtf(ox * ox + oy * oy) + 0.01f;
            for (int i = 0; i < NDIR; i++) { float dp = (ux[i] * ox + uy[i] * oy) / q; if (dp < 0.3f) dang[i] += 1.2f * (0.3f - dp); }
            close = 1;
        }
        float gap = d - rad;
        float reach = 110 + 60 * late;   // how far out a foe starts to count as danger
        if (gap > reach) continue;
        float w = 1 - MAXF(gap, 0) / reach; w *= w;
        if (gap < 60) { float c = 1 - MAXF(gap, 0) / 60; w += 2.5f * c * c; close = MAXF(close, c); }
        if (g_enemies[e->type].boss) w *= 2.5f;
        for (int i = 0; i < NDIR; i++) { float dot = (ux[i] * dx + uy[i] * dy) / d; if (dot > -0.3f) dang[i] += w * (dot + 0.3f) / 1.3f; }
    }
    for (int k = 0; k < MAX_ESHOTS; k++) if (s_es[k].alive) {   // enemy shots: where they will be shortly
        const EShot *e = &s_es[k];
        float dx = e->x + e->vx * 0.25f - P.x, dy = e->y + e->vy * 0.25f - P.y, d = sqrtf(dx * dx + dy * dy) + 0.01f;
        if (d > 170) continue;
        float w = 1.6f * (1 - d / 170);
        for (int i = 0; i < NDIR; i++) { float dot = (ux[i] * dx + uy[i] * dy) / d; if (dot > 0) dang[i] += w * dot; }
    }
    // open ground: how crowded the spot 170 px out in each direction is (all enemies, not just visible ones)
    float crowd_w = 0.04f + 0.2f * late;
    for (int i = 0; i < NDIR; i++) {
        float sx = P.x + ux[i] * 160, sy = P.y + uy[i] * 160, c = 0;
        for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive) {
            float d2 = dist2(s_en[k].x, s_en[k].y, sx, sy);
            if (d2 < 260 * 260) c += 1 / (1 + d2 / (80 * 80));
        }
        inter[i] -= crowd_w * c;
        if (s_raft) {   // the raft: its edges, and De Rol Le's beam lanes / falling debris where this way leads
            float tx = P.x + ux[i] * 60, ty = P.y + uy[i] * 60, ox = fabsf(tx - s_arena_cx) - (RAFT_HOLD_X - 20);
            float oy = ty < s_arena_cy ? (s_arena_cy - RAFT_HOLD_TOP + 20) - ty : ty - (s_arena_cy + RAFT_HOLD_BOT - 20);
            if (ox > 0) dang[i] += ox / 20;
            if (oy > 0) dang[i] += oy / 20;
            for (int k = 0; k < MAX_HAZ; k++) if (s_hz[k].alive) {
                const Hazard *h = &s_hz[k];
                if (h->kind == HZ_BEAM && fabsf(ty - h->y) < 34) dang[i] += 3;
                if (h->kind == HZ_JUNK && dist2(tx, ty, h->x, h->y) < 56 * 56) dang[i] += 3;
            }
        } else if (s_vo_room.on) {   // Vol Opt's hexagon: its walls, falling debris, phase 2's lasers
            float tx = P.x + ux[i] * 60, ty = P.y + uy[i] * 60, cx_ = tx, cy_ = ty; vo_hold(&cx_, &cy_, 30, 40);
            dang[i] += (fabsf(cx_ - tx) + fabsf(cy_ - ty)) / 20;
            for (int k = 0; k < MAX_HAZ; k++) if (s_hz[k].alive && s_hz[k].kind == HZ_JUNK && dist2(tx, ty, s_hz[k].x, s_hz[k].y) < 56 * 56) dang[i] += 3;
            if (s_vo.phase == 2 && s_vo.las_t < VO_LAS_WARM + VO_LAS_FIRE) {
                float a0; int nb = vo_beams(&a0), px2 = (int)(tx - s_arena_cx); float py2 = (ty - s_arena_cy) / VO_CP;
                for (int b = 0; b < nb; b++) { float a = vo_beam_angle(b, nb, a0), al = px2 * cosf(a) + py2 * sinf(a), pe = fabsf(-px2 * sinf(a) + py2 * cosf(a)); if (al > 50 && pe < 40) dang[i] += 1.5f; }
            }
        } else if (s_arena) {   // the rim: danger when the point 140 px out is near it
            float ox = P.x + ux[i] * 140 - s_arena_cx, oy = P.y + uy[i] * 140 - s_arena_cy, r = sqrtf(ox * ox + oy * oy);
            float rl = r > 1 ? arena_rim(ox, oy, r) : 1e9f; if (r > rl - 80) dang[i] += (r - (rl - 80)) / 40;
            if (s_fz_room) { float tx = P.x + ux[i] * 60, ty = P.y + uy[i] * 60;   // Dark Falz: blast rings + freezing lanes
                for (int k = 0; k < MAX_FZH; k++) if (s_fzh[k].alive && s_fzh[k].t < s_fzh[k].warn + s_fzh[k].fire) {
                    const FzHaz *h = &s_fzh[k];
                    if (h->kind == FZH_BLAST) { float ddx = tx - h->x, ddy = (ty - h->y) / VO_CP; if (ddx * ddx + ddy * ddy < (h->r + 24) * (h->r + 24)) dang[i] += 3; }
                    else if (fz_lane_d(h, tx, ty, NULL) < h->r + 24) dang[i] += 3;
                } }
        } else if (props_on()) {   // the field's walls + scenery (2026-12-12): blocked points ahead are danger, nearer = worse
            static const float look[3] = { 50, 110, 170 }, wt[3] = { 1.6f, 0.9f, 0.4f };
            for (int k = 0; k < 3; k++) if (prop_blocked(P.x + ux[i] * look[k], P.y + uy[i] * look[k], 20)) { dang[i] += wt[k]; break; }
        }
    }
    // things worth walking to: every loose gem / item within 400 px pulls its way (nearer = stronger), so the
    // bot sweeps gem clusters; red boxes pull hardest. Saturates (g / (1 + g)) so a carpet of gems can't
    // outweigh a real threat.
    float gsum[NDIR];
    for (int i = 0; i < NDIR; i++) gsum[i] = 0;
    for (int k = 0; k < MAX_PICKUPS; k++) if (s_pk[k].alive && !s_pk[k].magnet) {
        float dx = s_pk[k].x - P.x, dy = s_pk[k].y - P.y, d2 = dx * dx + dy * dy;
        if (d2 > 400 * 400) continue;
        float d = sqrtf(d2) + 0.01f, w = (s_pk[k].type == PK_REDBOX ? 4.0f : 1.0f) / (1 + d / 90);
        for (int i = 0; i < NDIR; i++) { float dot = (ux[i] * dx + uy[i] * dy) / d; if (dot > 0) gsum[i] += w * dot * dot; }
    }
    float gx = 0, gy = 0, gw = 0;
    float px_ = 0, py_ = 0, pw = 0;
    if (s_portal && (s_portal == PORTAL_BOSS || getenv_test("RS_ENDLESS"))) {
        float dx = s_portal_x - P.x, dy = s_portal_y - P.y, q = sqrtf(dx * dx + dy * dy) + 0.01f; px_ = dx / q; py_ = dy / q; pw = 3.0f;
    }
    if (s_fz_room && s_fz.phase == FZ_P1 && !s_fz.trans) {   // Dark Falz phase 1: walk up to the obelisk
        float ox, oy; fz_obelisk(&ox, &oy); float dx = ox - P.x, dy = oy + 30 - P.y, q = sqrtf(dx * dx + dy * dy) + 0.01f; px_ = dx / q; py_ = dy / q; pw = 4.0f;
    }
    if (s_fz_room && s_fz.phase == FZ_P4 && !s_fz.trans && s_boss_idx >= 0 && s_en[s_boss_idx].alive) {   // phase 4: follow form 2 round the rim, a little inside it
        float tx = s_arena_cx + (s_en[s_boss_idx].x - s_arena_cx) * 0.72f, ty = s_arena_cy + (s_en[s_boss_idx].y - s_arena_cy) * 0.72f, dx = tx - P.x, dy = ty - P.y, q = sqrtf(dx * dx + dy * dy) + 0.01f;
        if (q > 50) { px_ = dx / q; py_ = dy / q; pw = 2.5f; }
    }
    if (s_fz_room && s_fz.phase == FZ_P5 && !s_fz.trans && s_boss_idx >= 0 && s_en[s_boss_idx].alive) {   // phase 5: keep near him, off the slash lane
        float a = atan2f(P.y - s_en[s_boss_idx].y, P.x - s_en[s_boss_idx].x) + 0.6f, tx = s_en[s_boss_idx].x + cosf(a) * 200, ty = s_en[s_boss_idx].y + sinf(a) * 140, dx = tx - P.x, dy = ty - P.y, q = sqrtf(dx * dx + dy * dy) + 0.01f;
        if (q > 40) { px_ = dx / q; py_ = dy / q; pw = 2.5f; }
    }
    if (s_vo_room.on && s_vo.phase == 1) {   // Vol Opt phase 1: walk to what can be hit (the red pillar, the lit screen)
        int t = vo_part_alive(s_vo.pil_e, E_VO_PILLAR) ? s_vo.pil_e : vo_part_alive(s_vo.scr_e, E_VO_SCREEN) ? s_vo.scr_e : -1;
        if (t >= 0) { float dx = s_en[t].x - P.x, dy = s_en[t].y + 40 - P.y, q = sqrtf(dx * dx + dy * dy) + 0.01f;
            if (q > (melee ? 60 : 160)) { px_ = dx / q; py_ = dy / q; pw = 3.0f; } }
    }
#ifndef NXDK
    if (hunt_test() && getenv("RS_HUNT")[0] != '0' && !s_arena) {   // RS_HUNT: the nearest runner or red box in view
        float bd = 1e9f;
        for (int k = 0; k < MAX_ENEMIES + MAX_PICKUPS; k++) {
            float tx, ty;
            if (k < MAX_ENEMIES) { if (!s_en[k].alive || g_enemies[s_en[k].type].behavior != B_RAPPY_RARE) continue; tx = s_en[k].x; ty = s_en[k].y; }
            else { const Pickup *q = &s_pk[k - MAX_ENEMIES]; if (!q->alive || q->type != PK_REDBOX) continue; tx = q->x; ty = q->y; }
            float dx = tx - P.x, dy = ty - P.y, d = sqrtf(dx * dx + dy * dy) + 0.01f;
            if (fabsf(dx) < SCREEN_W / 2 + 40 && fabsf(dy) < SCREEN_H / 2 + 40 && d < bd) { bd = d; px_ = dx / d; py_ = dy / d; pw = getenv("RS_HUNT")[0] == '2' ? 12.0f : 3.0f; }   // 2 = straight at it, through anything
        }
    }
#endif
    // edge toward the nearest foe when nothing is close: melee needs reach, everyone needs kills
    float cw = 0;
    // (only with nothing close and HP above half; the old bot's spacing: approach past 130 px, ranged past 230)
    if (nd < 500 && close == 0 && P.hp > P.maxhp * 0.5f) { if (melee && nd > 130) cw = 0.8f - 0.4f * late; else if (!melee && nd > 230) cw = 0.5f - 0.3f * late; }
    int best = 0; float bs = -1e9f;
    for (int i = 0; i < NDIR; i++) {
        float sc = inter[i];
        sc += 2.0f * gsum[i] / (1 + gsum[i]);
        sc += gw * MAXF(0, ux[i] * gx + uy[i] * gy) + pw * MAXF(0, ux[i] * px_ + uy[i] * py_) + cw * MAXF(0, ux[i] * nx + uy[i] * ny);
        sc += 0.3f * (ux[i] * hx + uy[i] * hy);   // momentum: keep going the way it goes
        sc += 0.5f * (ux[i] * cosf(s_anim * 0.3f) + uy[i] * sinf(s_anim * 0.3f));   // a slow loop (kiting: the horde trails behind)
        sc -= (P.hp < P.maxhp * 0.5f ? 3.6f : 2.6f) * dang[i];   // more careful when hurt   // more careful when hurt
        if (sc > bs) { bs = sc; best = i; }
    }
    // turn toward it at a limited rate (faster when something is about to touch it)
    float ah = atan2f(hy, hx), at = 2 * PI_F * best / NDIR, df = at - ah;
    while (df > PI_F) df -= 2 * PI_F;
    while (df < -PI_F) df += 2 * PI_F;
    float rate = (6.0f + 12.0f * close) * dt;
    ah += CLAMP(df, -rate, rate);
    hx = cosf(ah); hy = sinf(ah);
    // the scenery: look 40 px ahead; if blocked, turn to the nearest open heading
    if (prop_blocked(P.x + hx * 40, P.y + hy * 40, 14))
        for (int k = 1; k <= 6; k++) {
            float t = ah + (k & 1 ? 1 : -1) * ((k + 1) / 2) * 0.55f;
            if (!prop_blocked(P.x + cosf(t) * 40, P.y + sinf(t) * 40, 14)) { hx = cosf(t); hy = sinf(t); break; }
        }
    in->mx = hx; in->my = hy;
#ifndef NXDK
bot_done:
#endif
    in->pb = P.pb >= 100 && P.mag_pb >= 0 && !opt_on(OPT_AUTOPB);   // with auto cast on (RS_OPTS=1) the option fires it
#ifndef NXDK
    if (getenv("RS_FACE")) {   // PC screenshots: run in direction 0-7 (0 = down, 2 = right, 6 = left); with RS_STILL just face it
        int d = atoi(getenv("RS_FACE")) & 7; float a = d * PI_F / 4;
        in->mx = sinf(a); in->my = cosf(a); P.dir = d;
    }
    if (s_runtest >= 0) runner_test_input(in);
    if (getenv("RS_STILL")) { in->mx = in->my = 0; }   // PC screenshots: stand still
#endif
}

// ------------------------------------------------------------------ MAG
// The MAG floats where PSO puts it, mirrored (s_mag_place: most over your right shoulder, pairs over both, Apsaras / Diwari
// and the consoles behind your back, the tails at your hips) and drifts after you with a little lag, turning with
// you. mag_x / mag_y = the lagged spot the pieces hang off; each piece's ground spot = that + its offset.
static void mag_piece_pos(int pc, float *gx, float *gy)
{
    // a tail is part of the body: on the player's own spot and facing (the lagged float slid it off the hips)
    float fx = s_mag_tail ? P.fx : P.mag_fx, fy = s_mag_tail ? P.fy : P.mag_fy, back = s_mag_place->p[pc].back, side = s_mag_place->p[pc].side;
    float ox = s_mag_tail ? P.x : P.mag_x, oy = s_mag_tail ? P.y : P.mag_y;
    // right of the facing: facing down the screen (toward the camera) puts your right hand on screen left
    float rx = -fy, ry = fx;
    *gx = ox - fx * back + rx * side;
    *gy = oy - fy * back * 0.6f + ry * side * 0.6f;   // the ground is seen at a slant: depth offsets shrink
}
static void mag_target(float fx, float fy, float *tx, float *ty) { (void)fx; (void)fy; *tx = P.x; *ty = P.y; }
static void mag_follow(float dt)
{
    // turn toward the player's facing by angle at a fixed rate (a vector blend stalls on a 180 degree turn:
    // old + (new - old) * k still points the old way, so the MAG faced backwards for over a second)
    float a = atan2f(P.mag_fy, P.mag_fx), want = atan2f(P.fy, P.fx), d = want - a;
    while (d > PI_F) d -= 2 * PI_F;
    while (d < -PI_F) d += 2 * PI_F;
    float step = CFG_MAG_TURN_RATE * dt;
    if (P.mag_fx * P.mag_fx + P.mag_fy * P.mag_fy < 0.5f || fabsf(d) <= step) a = want;
    else a += d > 0 ? step : -step;
    P.mag_fx = cosf(a); P.mag_fy = sinf(a);
    float tx, ty; mag_target(P.mag_fx, P.mag_fy, &tx, &ty);
    float kk = 1 - expf(-dt * CFG_MAG_FOLLOW);
    P.mag_x += (tx - P.mag_x) * kk; P.mag_y += (ty - P.mag_y) * kk;
    // never left behind by a telepipe warp
    if (dist2(P.mag_x, P.mag_y, P.x, P.y) > 120 * 120) { P.mag_x = tx; P.mag_y = ty; }
}

static void pause_open(void)   // the Start button, or the pad unplugged in a run
{
    s_state = ST_PAUSE; s_state_t = 0; s_pause_sel = 0; s_eq_col = 0; s_eq_row = 0; s_pause_opts = 0; s_pause_recipes = 0; s_quit_confirm = 0; s_pause_fps = g_fps;
    audio_sfx(SFX_CONFIRM); audio_music_volume(60);
}

int game_update(const Input *in_real, float dt)
{
    Input in = *in_real;
    if (g_autoplay && s_state == ST_RUN) autoplay_input(&in);   // (PC bot: not timed, the Xbox has none)
    unsigned long long pre_t = prof_t();   // perf overlay: PF_PRE = from here to the enemy update
#ifndef NXDK
    {   // PC test (tools/padtest.js): RS_PADLOST=<s>[,<state>] = the pad goes at run time s (in that ST_* state, default ST_RUN);
        // prints the state a frame later and 1 s later
        static int since = -1; const char *e = getenv("RS_PADLOST");
        if (e && since < 0) { float at = 0; int st = ST_RUN; sscanf(e, "%f,%d", &at, &st); if (s_state == st && s_time >= at) { g_pad_lost = 1; since = 0; } }
        else if (e && (++since == 1 || since == 61)) { printf("PADLOST state=%d after=%d t=%.2f\n", s_state, since, s_time); fflush(stdout); }
    }
#endif
    int pad_lost = g_pad_lost; g_pad_lost = 0;   // taken every frame: only a run being played (below) acts on it
    s_state_t += dt;
    switch (s_state) {
    case ST_PAUSE: {
        // 0 Resume, 1 Rare recipes, 2 Options (the hub's Options page), 3 Quit run (second press confirms)
#ifndef NXDK
        if (g_autoplay && getenv("RS_PAUSE_OPTS")) s_pause_opts = 1;
        if (g_autoplay && getenv("RS_PAUSE_RECIPES") && !s_pause_recipes) { static BookRun br; fill_bookrun(&br); book_open(&br); s_pause_recipes = 1; }
        if (g_autoplay && getenv("RS_PAUSE_EQ")) { s_pause_sel = 4; sscanf(getenv("RS_PAUSE_EQ"), "%d,%d", &s_eq_col, &s_eq_row); }   // PC screenshots: Equipment cursor col,row
        if (g_autoplay) return 0;
#endif
        if (s_pause_opts) {
            if (s_state_t > 0.1f && options_update(&in, &s_opt_sel, s_state_t, 0)) { s_pause_opts = 0; s_state_t = 0.15f; }
            return 0;
        }
        if (s_pause_recipes) {
            if (in.a && s_state_t > 0.1f) { int o = book_offer(); if (o >= 0 && !offer_worn(o)) { equip_offer_take(o); audio_sfx(SFX_CONFIRM); } in.a = 0; }   // A: equip it
            if (s_state_t > 0.1f && book_update(&in)) { s_pause_recipes = 0; s_state_t = 0.15f; }
            return 0;
        }
        int resume = in.start || in.b || in.pause, old = s_pause_sel, oldc = s_eq_col, oldr = s_eq_row;
        int el[NUM_UNITS], en;
        if (in.hot >= 0 && in.hot < 4) s_pause_sel = in.hot;
        else if (in.hot >= 20 && in.hot < 20 + EQ_COLS * 32) { s_pause_sel = 4; s_eq_col = (in.hot - 20) / 32; s_eq_row = (in.hot - 20) % 32; }
        if (s_pause_sel < 4) {   // the buttons: Down from Quit run goes into the Equipment window (when it holds anything)
            if (in.up) s_pause_sel = (s_pause_sel + 3) % 4;
            else if (in.down) {
                int any = -1; for (int c2 = 0; c2 < EQ_COLS && any < 0; c2++) if (eq_list(c2, el)) any = c2;
                if (s_pause_sel == 3 && any >= 0) { s_pause_sel = 4; if (!eq_list(s_eq_col, el)) s_eq_col = any; s_eq_row = 0; }
                else s_pause_sel = (s_pause_sel + 1) % 4;
            }
        } else {                 // Equipment: Up / Down in a column (Up from the top = back to the buttons), Left / Right = column
            en = eq_list(s_eq_col, el);
            if (in.up) { if (s_eq_row > 0) s_eq_row--; else s_pause_sel = 3; }
            else if (in.down && s_eq_row < en - 1) s_eq_row++;
            if (in.left || in.right) {
                int d = in.right ? 1 : -1;
                for (int c2 = s_eq_col + d; c2 >= 0 && c2 < EQ_COLS; c2 += d) if (eq_list(c2, el)) { s_eq_col = c2; break; }
            }
            en = eq_list(s_eq_col, el);
            if (s_eq_row >= en) s_eq_row = en > 0 ? en - 1 : 0;
            in.a = 0; in.click = 0;   // nothing to press on an item (it's only described)
        }
        if (s_pause_sel != old || s_eq_col != oldc || s_eq_row != oldr) { s_quit_confirm = 0; audio_sfx(SFX_MOVE); }
        if ((in.a || in.click) && s_state_t > 0.15f) {
            if (s_pause_sel == 0) resume = 1;
            else if (s_pause_sel == 1) { static BookRun br; fill_bookrun(&br); book_open(&br); s_pause_recipes = 1; s_state_t = 0; audio_sfx(SFX_CONFIRM); }
            else if (s_pause_sel == 2) { s_pause_opts = 1; s_opt_sel = 0; s_state_t = 0; audio_sfx(SFX_CONFIRM); }
            else {
                if (!s_quit_confirm) { s_quit_confirm = 1; audio_sfx(SFX_WARNING); }
                else { finish(s_boss_beaten); return 1; }
            }
        }
        if (resume) { s_state = ST_RUN; audio_sfx(SFX_BACK); audio_music_volume(150); }
        return 0; }
    case ST_LEVELUP:
#ifndef NXDK
        if (getenv("RS_OFFERS")) { int n = sscanf(getenv("RS_OFFERS"), "%d,%d,%d,%d", &s_choices[0], &s_choices[1], &s_choices[2], &s_choices[3]); if (n > 0) s_nchoices = n; }   // PC screenshot: these offers
        if (getenv("RS_LVSEL")) s_choice_sel = atoi(getenv("RS_LVSEL")) % s_nchoices;   // PC screenshot: highlighted offer
        if (getenv("RS_RFOCUS")) { s_rfocus = 1; s_rscroll = atoi(getenv("RS_RFOCUS")); }   // PC screenshot: cursor in the recipe window, scrolled

#endif
        if (in.hot >= 0 && in.hot < s_nchoices && (in.hot != s_choice_sel || s_rfocus)) { s_choice_sel = in.hot; s_rscroll = 0; s_rfocus = 0; audio_sfx(SFX_MOVE); }
        // the recipe window scrolls when it lists more than 3: Right moves the cursor into it, Up / Down scroll a row,
        // Left (or A / B) goes back to the offers; the mouse wheel scrolls it from anywhere over it
        if (in.wheel && s_rpanel[3] && in_rect(in.mouse_x, in.mouse_y, s_rpanel[0], s_rpanel[1], s_rpanel[2], s_rpanel[3]))
            s_rscroll += in.wheel;   // one row a notch (in.wheel > 0 = down, as in the book; clamped when drawn)
        if (s_rfocus) {
            if (s_rtotal <= 3 || in.left || ((in.a || in.b) && !in.click)) { s_rfocus = 0; audio_sfx(SFX_BACK); }
            else if (in.up || in.down) { int o = s_rscroll; s_rscroll = CLAMP(s_rscroll + (in.down ? 1 : -1), 0, s_rtotal - 3); if (s_rscroll != o) audio_sfx(SFX_MOVE); }
            return 0;
        }
        if (in.right && s_rtotal > 3) { s_rfocus = 1; audio_sfx(SFX_MOVE); return 0; }
        if (in.up || in.down) s_rscroll = 0;
        if (in.click && s_state_t > 0.25f) in.a = 1;   // click a choice = take it
        if (in.up) { s_choice_sel = (s_choice_sel + s_nchoices - 1) % s_nchoices; audio_sfx(SFX_MOVE); }
        if (in.down) { s_choice_sel = (s_choice_sel + 1) % s_nchoices; audio_sfx(SFX_MOVE); }
        // VS-style Reroll (Y) and Skip (B: MESETA_SKIP meseta instead), both unlocked by the MAG's level
        if (in.y && s_state_t > 0.25f && !g_autoplay && P.can_reroll) {
            if (reroll_ok()) { P.rerolls--; make_choices(); s_state_t = 0.1f; audio_sfx(SFX_BOX); }
            else audio_sfx(SFX_BACK);
        }
        // Banish (X): the highlighted offer, if it is new to you, never comes back this run; the offers are drawn again
        if (in.x && s_state_t > 0.25f && !g_autoplay && P.can_banish) {
            int c = s_choices[s_choice_sel];
            if (banish_ok(c)) {
                P.banishes--; P.banished[c >> 3] |= (u8)(1 << (c & 7)); make_choices(); s_state_t = 0.1f; audio_sfx(SFX_BACK);
                fx_text(P.x, P.y - 60, "Banished", RGB(200, 160, 255));
            } else audio_sfx(SFX_BACK);
        }
#ifdef RS_BENCH
        if (g_autoplay) s_choice_sel = bal_pick();
#endif
        int skip = in.b && s_state_t > 0.25f && !g_autoplay && P.can_skip;
        if ((in.a && s_state_t > 0.25f) || skip || (g_autoplay && s_state_t > 0.3f && !getenv("RS_HOLD_PICK"))) {
            audio_sfx(skip ? SFX_MESETA : SFX_CONFIRM);
            if (skip) { s_meseta += MESETA_SKIP; fx_text(P.x, P.y - 60, "+" XSTR(MESETA_SKIP) " Meseta", RGB(255, 220, 120)); }
            else apply_choice(s_choices[s_choice_sel]);
            s_pending_levels--;
            if (levelup_take_maxed()) s_state_t = 0; else s_state = ST_RUN;
        }
        return 0;
    case ST_REDBOX:
#ifndef NXDK
        if (getenv("RS_WSFRAME")) break;   // PC screenshots: the window stays open
#endif
        if (s_rb_choose) {   // pick what the box makes
#ifndef NXDK
            if (getenv("RS_RBSEL")) s_rbo_sel = atoi(getenv("RS_RBSEL")) % s_nrbo;
#endif
            if (in.hot >= 0 && in.hot < s_nrbo && in.hot != s_rbo_sel) { s_rbo_sel = in.hot; audio_sfx(SFX_MOVE); }
            if (in.click && s_state_t > 0.4f) in.a = 1;
            if (in.up) { s_rbo_sel = (s_rbo_sel + s_nrbo - 1) % s_nrbo; audio_sfx(SFX_MOVE); }
            if (in.down) { s_rbo_sel = (s_rbo_sel + 1) % s_nrbo; audio_sfx(SFX_MOVE); }
            if (in.wheel) { int o = s_rbo_sel; s_rbo_sel = CLAMP(s_rbo_sel + in.wheel, 0, s_nrbo - 1); if (s_rbo_sel != o) audio_sfx(SFX_MOVE); }
            s_rbo_top = CLAMP(s_rbo_top, s_rbo_sel - rbo_vis() + 1, s_rbo_sel);   // the cursor's card stays in view
            if (in.b && s_state_t > 0.4f && !g_autoplay && P.can_skip) { s_rbo[MAX_RBO - 1] = (RbOpt){ RBO_SKIP, 0 }; redbox_choose(MAX_RBO - 1); return 0; }   // Skip: B (prompt), not a card
            if ((in.a && s_state_t > 0.4f) || (g_autoplay && s_state_t > 0.6f && !getenv_test("RS_HOLD_PICK"))) {
                redbox_choose(g_autoplay ? 0 : s_rbo_sel);   // the bot evolves first, as before
                if (s_state == ST_REDBOX) s_state_t = 0;
            }
            return 0;
        }
        // a level roll can be re-rolled (Y: separate from the level-up rerolls)
        if (s_redbox_pending && in.y && s_state_t > 0.25f && !g_autoplay && P.can_rbreroll) {
            if (P.rb_rerolls > 0) { P.rb_rerolls--; redbox_roll_levels(); s_state_t = 0.1f; audio_sfx(SFX_BOX); }
            else audio_sfx(SFX_BACK);
        }
        if (s_eq_offer >= 0 && in.b && s_state_t > 0.4f) in.a = 1, in.b = 0, s_eq_offer = -1;   // No: nothing changes
        if ((in.a && s_state_t > 0.4f) || (g_autoplay && s_state_t > 0.6f && !getenv("RS_HOLD_PICK"))) {
            if (s_eq_offer >= 0) { equip_offer_take(s_eq_offer); s_eq_offer = -1; }   // Yes: show it on the player
            if (s_redbox_pending) { redbox_take_levels(); audio_sfx(SFX_LEVELUP); }
            s_state = s_redbox_ret;            // back to the run, or to AREA CLEAR when the boss box was opened
            if (s_state == ST_CLEAR) s_state_t = 3.0f;
        }
        return 0;
    case ST_DEAD:
        if (s_state_t > 2.5f && (in.a || g_autoplay)) { finish(s_boss_beaten); return 1; }
        return 0;
    case ST_CLEAR:
        if (s_state_t > 3.0f && (in.a || g_autoplay)) { finish(1); return 1; }
        break;   // keep the world moving (pickups fly in)
    default: break;
    }
#ifndef NXDK
    // PC screenshots: RS_PAUSE=secs opens the pause menu then (RS_PAUSE_OPTS=1: its Options page), RS_TOAST=secs presses X
    if (g_autoplay && s_state == ST_RUN && getenv("RS_PAUSE") && s_time >= atof(getenv("RS_PAUSE"))) { in.start = 1; }
    if (g_autoplay && s_state == ST_RUN && getenv("RS_TOAST") && s_time < atof(getenv("RS_TOAST")) && s_time + dt >= atof(getenv("RS_TOAST"))) { in.x = 1; }
    if (g_autoplay && s_state == ST_RUN && getenv("RS_BEAMTEST")) {   // PC screenshots: Launcher beams (half-width RS_BEAMTEST) at 6 angles, every 0.5 s
        static float bt = -1;
        if (bt < 0 || s_time - bt >= 0.5f) {
            float deg[6] = { 12, 38, 63, 140, 205, 300 }; int nd = 6;   // RS_BEAMANG="a,b,.." degrees instead
            if (getenv("RS_BEAMANG")) nd = sscanf(getenv("RS_BEAMANG"), "%f,%f,%f,%f,%f,%f", &deg[0], &deg[1], &deg[2], &deg[3], &deg[4], &deg[5]);
            bt = s_time;
            for (int k = 0; k < nd; k++) fire_beam(I_LAUNCHER, cosf(deg[k] * PI_F / 180), sinf(deg[k] * PI_F / 180), 230, (float)atof(getenv("RS_BEAMTEST")), 0, 0, 0);
        }
    }
#endif
    if (s_state == ST_RUN && (in.start || in.pause || (pad_lost && !menus_in_demo()))) { pause_open(); return 0; }
    // X (PC: C) toggles Photon Blast auto cast, with a short message
    if (s_state == ST_RUN && in.x && (!g_autoplay || getenv_test("RS_TOAST"))) {
        g_save.opts ^= OPT_AUTOPB; save_store();
        s_toast = opt_on(OPT_AUTOPB) ? "Auto cast Photon Blast: ON" : "Auto cast Photon Blast: OFF"; s_toast_t = 1.6f;
        audio_sfx(opt_on(OPT_AUTOPB) ? SFX_CONFIRM : SFX_BACK);
    }
    if (s_toast_t > 0) s_toast_t -= dt;

    if (s_state == ST_RUN) { s_anim += dt; if (!run_clock_paused()) s_time += dt; }
#ifndef NXDK
    if (s_state == ST_RUN && getenv("RS_ENDAT") && s_time >= atof(getenv("RS_ENDAT"))) { P.hp = 0; s_state = ST_DEAD; s_state_t = 0; s_died = 1; s_kill_enemy = s_hurt_enemy; s_kill_kind = s_hurt_kind; }   // PC screenshot: the run ends here (results)
    if (s_state == ST_RUN && getenv("RS_RECIPEAT")) {   // PC screenshot: "t1,t2,..": at each time, one pass of the ready recipes (evolve, then combos, ...)
        static int pass; float t[8]; int nt = sscanf(getenv("RS_RECIPEAT"), "%f,%f,%f,%f,%f,%f,%f,%f", &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &t[6], &t[7]);
        if (s_time < 1) pass = 0;
        if (pass < nt && s_time >= t[pass]) {
            int rl[MAX_RECIPES], n = ready_recipes(rl, MAX_RECIPES); Recipe list[MAX_RECIPES];
            for (int k = 0; k < n; k++) list[k] = g_recipes[rl[k]];
            for (int k = 0; k < n; k++) { int again[MAX_RECIPES], m = ready_recipes(again, MAX_RECIPES), ok = 0;
                for (int j = 0; j < m; j++) if (g_recipes[again[j]].type == list[k].type && g_recipes[again[j]].a == list[k].a && g_recipes[again[j]].result == list[k].result) ok = 1;
                if (ok) apply_recipe(&list[k]); }
            pass++;
        }
    }
#endif
    if (s_state == ST_RUN) {   // distance walked (a jump = a teleport / warp, not counted)
        float dd = sqrtf(dist2(P.x, P.y, s_dist_x, s_dist_y));
        if (dd < 40) s_dist += dd;
        s_dist_x = P.x; s_dist_y = P.y;
    }
#ifndef NXDK
    // PC test: after a clear the bot ends the run (balance tools), unless RS_ENDLESS sends it on
    if (g_autoplay && s_boss_beaten && s_state == ST_RUN && !getenv("RS_ENDLESS") && !getenv("RS_HOLD_RESULTS") && s_anim - s_beaten_a > 4 && !s_pending_levels) { finish(1); return 1; }
#endif
    // player movement
    float mx = in.mx, my = in.my, ml = sqrtf(mx * mx + my * my);
    if (ml > 1) { mx /= ml; my /= ml; ml = 1; }
    if (ml > 0.15f) {
        float spd = P.speed * (P.haste_t > 0 ? 1.35f : 1) * (P.chill_t > 0 ? CFG_CHILL_MOVE : 1) * (P.adren_t > 0 ? 1 + CFG_ADREN_SPEED : 1);   // Heavenly/Legs   // Cross Armor: a burst of speed after a dodge; chilled: slow
        P.x += mx * spd * dt; P.y += my * spd * dt;
        P.fx = mx / ml; P.fy = my / ml; P.dir = dir8(P.fx, P.fy);
        P.walk_t += spd * dt * ml;     // distance run, drives the run cycle
        P.moving = 1;
    } else P.moving = 0;
    if (s_arena) {   // the arena's walls
        arena_hold(&P.x, &P.y, 14, 28);
        if (s_vo_room.on) vo_solids(&P.x, &P.y);   // (top: stand clear of the cliff face)
        if (s_fz_room && s_boss_idx >= 0 && s_en[s_boss_idx].alive && (s_en[s_boss_idx].type == E_DARK_FALZ || s_en[s_boss_idx].type == E_FALZ3)) vo_push_ellipse(&P.x, &P.y, s_en[s_boss_idx].x, s_en[s_boss_idx].y + 6, 100, 40);   // form 1 stands on the floor (solid)
    }
    prop_push(&P.x, &P.y, 12, NULL, NULL);   // the Forest scenery / the Cave's rock
    flow_update(dt);
    if (s_raft) { s_raft_scroll += RAFT_SCROLL_SPEED * dt; hazards_update(dt); }
    if (s_endless && !s_arena && s_state == ST_RUN) hazards_update(dt);   // endless stage hazards in the field
    if (s_vo_room.on) { hazards_update(dt); if (s_state == ST_RUN) vo_update(dt); }
    if (s_arena && !s_raft && !s_vo_room.on && s_cfg.area == AREA_FOREST && is_ult()) hazards_update(dt);   // Ultimate Sil Dragon: frost patches
    mag_follow(dt);
    P.invuln -= dt; P.hurt_flash -= dt;
    if (s_clear_banner > 0) s_clear_banner -= dt;
    // portals: armed after 1 s; step into the ring
    if (s_portal && s_state == ST_RUN) {
        s_portal_t += dt;
        portal_emit(dt);
        if (s_portal_t > 1.0f && dist2(s_portal_x, s_portal_y, P.x, P.y) < 44 * 44) {   // anywhere on the slab's middle
            if (s_portal == PORTAL_BOSS) arena_enter(); else arena_exit();
        }
    }
    // in the arena the boss lands a moment after you
    if (s_arena && s_boss_wait > 0 && s_state == ST_RUN && s_vo_room.on && (s_boss_wait -= dt) <= 0) {   // Vol Opt: the room wakes up
        vo_start(); s_bf_t0 = s_time;
        fx_text(P.x, P.y - 90, "WARNING: VOL OPT", RGB(255, 80, 60));
        audio_sfx(SFX_WARNING); audio_music_volume(150); audio_music(g_areas[s_cfg.area].boss_music);
    }
    if (s_fz_room && s_state == ST_RUN) fz_update(dt);
    if (s_arena && s_boss_wait > 0 && s_state == ST_RUN && !s_vo_room.on && !s_fz_room && (s_boss_wait -= dt) <= 0) {
        s_bf_t0 = s_time; s_bf_p2 = 0;
        s_boss_idx = s_raft ? enemy_spawn(g_areas[s_cfg.area].boss, s_arena_cx - DRL_FAR, s_arena_cy + 520)   // swims up from behind
                            : enemy_spawn(g_areas[s_cfg.area].boss, s_arena_cx, s_arena_cy - s_ary + 200);
#ifndef NXDK
        if (s_boss_idx >= 0 && getenv("RS_BOSSHP")) s_en[s_boss_idx].maxhp = s_en[s_boss_idx].hp *= (float)atof(getenv("RS_BOSSHP"));
#endif
        fx_text(P.x, P.y - 90, s_raft ? "WARNING: DE ROL LE" : "WARNING: DRAGON", RGB(255, 80, 60));
        audio_sfx(SFX_WARNING); audio_music_volume(150); audio_music(g_areas[s_cfg.area].boss_music);
        s_shake = 0.4f;
        if (!s_raft) portal_burst(s_arena_cx, s_arena_cy - s_ary + 200);
    }
    if (s_pbg_t >= 0 && (s_pbg_t += dt) > CFG_PB_GLYPH_SECS + 0.5f) s_pbg_t = -1;
    if (s_state == ST_RUN) pb_show(dt);
    if (P.mylla_t > 0) P.mylla_t -= dt;
    if (P.medic_t > 0) P.medic_t -= dt;
    if (P.shifta_t > 0) P.shifta_t -= dt;
    if (P.adren_t > 0) P.adren_t -= dt;
    for (int k = 0; k < 10; k++) if (P.luck_t[k] > 0) P.luck_t[k] -= dt;
    for (int k = 1; k <= 5; k++) if (P.flow_t[k] > 0) P.flow_t[k] -= dt;
    P.sb_budget = MINF(0.5f, P.sb_budget + 0.5f * dt);   // HUnewearl: at most 0.5 s of cooldown cut per second
    // the Photon Blast gauge fills with time (user 2026-12-10; was: from damage dealt): mostly set by the equipped blast's
    // charge speed, a little faster with each player level; Mag Booster adds to pb_rate. No PB below MAG Lv10
    if (P.mag_pb >= 0 && s_state == ST_RUN && P.pb < 100) {
        if (!run_clock_paused())   // waiting at the portal or in the empty arena does not charge it
            P.pb += dt * (100.0f / CFG_PB_FILL_SECS) * g_pbs[P.mag_pb].charge * (1 + CFG_PB_LEVEL_RATE * (P.level - 1))
              * (P.pb_rate + P.pb_boost[P.mag_pb]);
        if (P.pb > 100) P.pb = 100;
    }
#ifndef NXDK
    if (getenv("RS_PBAT") && P.mag_pb >= 0 && s_state == ST_RUN) {   // PC screenshots: RS_PBAT=secs casts the Photon Blast then (glyph check)
        static float last = -1; float at = (float)atof(getenv("RS_PBAT"));
        if (s_time >= at && last < at) { P.pb = 100; photon_blast(); }
        last = s_time;
    }
#endif
#ifndef NXDK
    if (s_crowd_pb >= 0 && s_state == ST_RUN) {   // RS_CROWD_PB: cast that Photon Blast every RS_CROWD_PB_EVERY s (gauge ignored)
        static float next = -1; P.mag_pb = s_crowd_pb;
        if (next < 0) next = s_time + 2;
        if (s_time >= next) { next += s_crowd_pb_every; P.pb = 100; photon_blast(); s_pb_casts++; }
    }
#endif
    if (in.pb && P.pb >= 100 && s_state == ST_RUN) photon_blast();

    prof_add(PF_PRE, pre_t);
    unsigned long long pt = prof_t();   // perf overlay slots (main.c)
    grid_build();
    if (P.pb >= 100 && s_state == ST_RUN && opt_on(OPT_AUTOPB) && autocast_ready()) photon_blast();
    if (s_state == ST_RUN && s_runtest < 0) spawn_director(dt);
    if (s_runtest >= 0) runner_test_pre(dt);
    update_enemies(dt);
    if (s_runtest >= 0) runner_test_post(dt);
    prof_add(PF_ENEMY, pt); pt = prof_t();
    if (s_state == ST_RUN) update_weapons(dt);
    prof_add(PF_WEAPON, pt); pt = prof_t();
    update_shots(dt);
    shot_add_trail(dt);
    prof_add(PF_SHOT, pt); pt = prof_t();
    update_parts(dt);
    if (s_state != ST_DEAD) update_pickups(dt);   // a red box or monomate reached on the frame you die is too late (it brought you back with 0 HP)
    pipe_update(dt);
    prof_add(PF_PICK, pt);
    for (int i = 0; i < MAX_FX; i++) if (s_fx[i].alive) {
        Fx *f = &s_fx[i];
        if ((f->life -= dt) <= 0) { f->alive = 0; continue; }
        if (f->kind == FX_SPARK) { f->x += f->x2 * dt; f->y += f->y2 * dt; f->y2 += 500 * dt; }
    }
    if (s_gem_streak_t > 0 && (s_gem_streak_t -= dt) <= 0) s_gem_streak = 0;
    if (s_lvl_flash > 0) s_lvl_flash -= dt;
    if (s_pipe_flash > 0) s_pipe_flash -= dt;
    nums_update(dt);
    if (s_shake > 0) s_shake -= dt;

    if (s_state == ST_RUN && s_pending_levels > 0 && levelup_take_maxed()) {
        s_state = ST_LEVELUP; s_state_t = 0;
        audio_sfx(SFX_LEVELUP); s_lvl_flash = 0.35f;
        for (int k = 0; k < 28; k++) {   // a column of light rises from you
            float a = rng_range(0, 2 * PI_F), rr = rng_range(0, 22);
            Part *q = part_add(PT_GLOW, P.x + cosf(a) * rr, P.y + sinf(a) * rr * 0.5f, rng_range(0, 30), RGB(255, 230, 140), rng_range(0.5f, 1.0f), rng_range(6, 11));
            if (q) { q->vz = rng_range(90, 260); q->drag = 1; }
        }
    }
    return 0;
}

// ------------------------------------------------------------------ draw
typedef struct { int y, kind, idx; } DrawItem;
#define MAX_DL (MAX_ENEMIES + 160)
int g_shadow_prepass = CFG_SHADOW_PREPASS;   // (PC dev: RS_SHCMP redraws shot frames with it off)
static DrawItem s_dl[MAX_DL];

// a scenery prop (footprint centre at screen y sy); see-through while you stand behind it
static void draw_prop(int i, int sy)
{
    const Prop *p = &s_props[i];
    float dx, dy; prop_delta(p, (float)(s_cam_x + SCREEN_W / 2), (float)(s_cam_y + SCREEN_H / 2), &dx, &dy);
    int ax = SCREEN_W / 2 - (int)dx - p->ox, ay = sy - p->oy;   // the sprite's anchor
    int w = 0, h = 0, sax = 0, say = 0;
    gfx_sprite_size(p->spr, &w, &h); gfx_sprite_anchor(p->spr, &sax, &say);
    int px = (int)P.x - s_cam_x, py = (int)P.y - s_cam_y;
    int behind = py < sy && px > ax - sax + 6 && px < ax - sax + w - 6 && py - 30 > ay - say;
    if (behind) gfx_sprite_blend(p->spr, ax, ay, 120);
    else gfx_sprite(p->spr, ax, ay, SPR_NORMAL);
}

static int cmp_dl(const void *a, const void *b) { return ((const DrawItem *)a)->y - ((const DrawItem *)b)->y; }

static int enemy_sprite(const Enemy *e, int idx, int sd)
{
    if (e->type == E_BULCLAW && e->state && s_spr_balclaw[0][0] >= 0) return s_spr_balclaw[sd][((int)e->anim + idx) % s_balclaw_nf];   // opened up
    if ((e->type == E_CANANE || e->type == E_CANADINE) && e->hunt) {   // chasing: the horizontal stance
        int k = e->type == E_CANADINE;
        if (s_spr_xcan[k][0][0] >= 0) return s_spr_xcan[k][sd][((int)e->anim + idx) % s_xcan_nf[k]];
    }
    if (e->type == E_FALZ3 && s_fz.pose5 && sd < 5) {   // phase 5: pointing / casting / slashing, played once over the tell
        int fr = MINF(3, (int)(s_fz.pose_t / (CFG_FZ5_TELL + 0.2f) * 4)), id = s_spr_f3[s_fz.pose5 - 1][sd][fr];
        if (id >= 0) return id;
    }
    int nf = s_spr_enemy_nf[e->type];
    return s_spr_enemy[e->type][sd][((int)e->anim + idx) % nf];
}

static void draw_placeholder_enemy(const Enemy *e, int sx, int sy)
{
    const EnemyDef *d = &g_enemies[e->type];
    int r = (int)d->radius;
    u32 c = e->flash > 0 ? RGB(255, 255, 255) : e->frozen > 0 ? RGB(150, 210, 255) : d->color;
    int h = d->behavior == B_FLYER ? 26 : 0;
    gfx_circle(sx, sy - r - h, r, c);
    gfx_ring(sx, sy - r - h, r, 2, RGB(20, 20, 20));
    gfx_rect(sx - r / 3 - 2, sy - r - h - 3, 3, 3, RGB(255, 40, 40));
    gfx_rect(sx + r / 3, sy - r - h - 3, 3, 3, RGB(255, 40, 40));
}

static void draw_mag(int pc)
{
    float gx, gy; mag_piece_pos(pc, &gx, &gy);
    // dirs 5-7 draw dirs 1-3 flipped: a flipped left piece looks like the right one, so a pair swaps sprites there.
    // Asymmetric looks have their own 5-7 sprites (no flip, no swap).
    int d8 = s_mag_tail ? P.dir : dir8(P.mag_fx, P.mag_fy), flip, id;
    if (d8 > 4 && s_spr_mag[pc][d8] >= 0) { flip = 0; id = s_spr_mag[pc][d8]; }
    else { int sd = sprite_dir(d8, &flip); id = s_spr_mag[flip && s_mag_place->n == 2 ? 1 - pc : pc][sd]; }
    int sx = (int)gx - s_cam_x, sy = (int)(gy - s_mag_place->p[pc].height + sinf(s_anim * 2.6f + pc * 0.7f) * 2.5f) - s_cam_y;
    mag_skin_apply(P.mag);
    if (id >= 0) gfx_sprite_ex(id, sx, sy, SPR_NORMAL, flip);
    else gfx_glow(sx, sy - 6, 6, g_pbs[g_mags[P.mag].pb].color);
    gfx_skin_reset();
}

static void draw_player(int sx, int sy)
{
    if (P.invuln > 0 && ((int)(P.invuln * 20) & 1) && P.hurt_flash > -0.4f) return;
    if (passive() == PASS_HEAVY && P.hp < P.maxhp * 0.35f && P.hp > 0)   // HUcast Heavy Frame active: a pulsing red glow
        gfx_glow(sx, sy - 22, 38, gfx_col_scale(RGB(170, 30, 15), 150 + (int)(70 * sinf(s_time * 8))));
    int sd = P.dir, id = s_spr_player[sd], bob = 0, wid = -1; const int *lay = s_lay_player[sd];
#ifndef NXDK
    if (getenv("RS_EQCYCLE")) {   // PC test (tools/looktest.js): another weapon look and facing every 0.05 s
        int k = (int)(s_time * 20), l = k % NUM_LOOKS; sd = P.dir = k % 8; id = s_spr_player[sd]; lay = s_lay_player[sd];
        if (k_look_pose[g_classes[s_cfg.cls].model - 'A'][l] >= 0 && l != s_look) { s_look = l; s_eq_dirty = 1; }
    }
#endif
    barrier_sprites(); equip_refresh();
    int bid = s_spr_bar[P.dir];
    if (P.moving && s_spr_run_nf) {
        int f = (int)(P.walk_t / PLAYER_STRIDE * s_spr_run_nf) % s_spr_run_nf;
        id = s_spr_run[sd][f]; lay = s_lay_run[sd][f]; bid = s_spr_bar_run[P.dir][f];
        if (s_eq_ready) { id = s_eq_body[sd][f + 1]; lay = s_eq_lay[sd][f + 1]; bid = s_eq_bar[sd][f + 1]; wid = s_eq_wpn[sd][f + 1]; }
    } else {
        if (P.moving) bob = (int)(fabsf(sinf(P.walk_t * 0.075f)) * 3);
        if (s_eq_ready) { id = s_eq_body[sd][0]; lay = s_eq_lay[sd][0]; bid = s_eq_bar[sd][0]; wid = s_eq_wpn[sd][0]; }
    }
    if (id >= 0) {
        int mode = P.hurt_flash > 0 ? SPR_FLASH : SPR_NORMAL;
        player_draw_ids(s_cfg.cls, &s_app, id, lay, sx, sy - bob, 1, 0, mode, 0);   // headless body + head / hair layers (cosmetics)
        if (bid >= 0) gfx_sprite_ex(bid, sx, sy - bob, mode, 0);   // the barrier on the left forearm
        if (wid >= 0) gfx_sprite_ex(wid, sx, sy - bob, mode, 0);   // the equipped weapon (its visible pixels)
    } else {
        u32 c = P.hurt_flash > 0 ? RGB(255, 255, 255) : g_classes[s_cfg.cls].color;
        gfx_rect(sx - 8, sy - 40 - bob, 16, 26, c);
        gfx_circle(sx, sy - 46 - bob, 8, RGB(240, 200, 170));
        gfx_rect(sx - 7, sy - 14 - bob, 5, 14, RGB(60, 60, 80));
        gfx_rect(sx + 2, sy - 14 - bob, 5, 14, RGB(60, 60, 80));
        gfx_rect(sx + (int)(P.fx * 10) - 2, sy - 30 - bob + (int)(P.fy * 6), 4, 4, RGB(255, 255, 255));
    }
}

static u32 csc(u32 c, float k) { return gfx_col_scale(c, (int)(k * 256)); }

static float pipe_hash(u32 a, u32 b);
// Effects pass 2026-12-14 (user: juicier, PSO colours, same crisp pixels as the characters). Light is drawn by the
// additive primitives in the crisp style game_draw sets (stepped shades + ordered dither), at the Effects opacity.

// a fading tail behind a moving shot: segments through its last n positions (Shot.tx/ty), each thinner and
// dimmer than the one before; core = a thin bright centre line (0 = none)
static int s_shot_lite;   // detail 2+: your shots without trails and with one glow each (game_draw)
static void draw_tail(const Shot *s, int n, float yoff, float w0, u32 c, u32 core, float fade)
{
    if (s_shot_lite) return;
    if (n > s->tn) n = s->tn;
    if (n < 2) return;
    float px = s->x - s_cam_x, py = s->y - s_cam_y - yoff;
    for (int i = 0; i < n; i++) {
        int j = (s->th - i + TAIL_N) % TAIL_N;
        float qx = s->tx[j] - s_cam_x, qy = s->ty[j] - s_cam_y - yoff, u = 1 - (float)i / n, w = w0 * (0.2f + 0.8f * u);
        if (fabsf(qx - px) + fabsf(qy - py) >= 0.5f) {
            gfx_beam(px, py, qx, qy, w, csc(c, fade * (0.15f + 0.85f * u)));
            if (core) gfx_beam(px, py, qx, qy, MAXF(0.6f, w * 0.35f), csc(core, fade * u * u));
        }
        px = qx; py = qy;
    }
}

// a fireball head: dark-red rim, orange body, white-yellow heart, flickering (Foie, Gifoie, Agni)
static void draw_fire_head(int x, int y, float size, int seed)
{
    int fl = (seed * 13 + (int)(s_anim * 24)) % 3;
    gfx_glow(x, y, (int)(size * 2.0f) + fl, RGB(170, 50, 10));
    gfx_glow(x, y, (int)(size * 1.2f), RGB(255, 125, 35));
    gfx_glow(x, y - 1, (int)(size * 0.5f) + 1, RGB(255, 235, 160));
    gfx_add_rect(x - 1, y - 1, 2, 2, RGB(255, 255, 230));
}

// photon bolt: a tracer tail in the gun's colour with a white core, and a small bright head
static void draw_bolt_shot(const Shot *s, int sx, int sy, float w, int n, u32 c)
{
    draw_tail(s, n, 0, w, csc(c, 0.85f), RGB(230, 240, 255), 1);
    gfx_glow(sx, sy, (int)(w * 2.4f) + 1, csc(c, 0.9f));
    gfx_add_rect(sx - 1, sy - 1, 2, 2, RGB(255, 255, 255));
}

// photon bolt: soft colored streak with a white core and a bright head (beams that have no tail history)
static void draw_bolt(float sx, float sy, float vx, float vy, float len_s, float w, u32 c)
{
    float tx = sx - vx * len_s, ty = sy - vy * len_s;
    gfx_beam(tx, ty, sx, sy, w, csc(c, 0.75f));
    gfx_beam(sx - vx * len_s * 0.5f, sy - vy * len_s * 0.5f, sx, sy, w * 0.4f, RGB(200, 200, 200));
    gfx_glow((int)sx, (int)sy, (int)(w * 2.2f), c);
}

// jagged lightning between two points (re-rolled every frame = flicker): a wide coloured glow, a white-hot core,
// one or two short forks off the middle, and a flash where it lands
static void draw_bolt_lightning(int x0, int y0, int x1, int y1, u32 c, float k)
{
    int px = x0, py = y0, segs = 8, fx[8], fy[8];
    float dx = (float)(x1 - x0), dy = (float)(y1 - y0), l = sqrtf(dx * dx + dy * dy) + 0.01f, nx = -dy / l, ny = dx / l;
    for (int i = 1; i <= segs; i++) {
        float t = (float)i / segs, off = i == segs ? 0 : rng_range(-1, 1) * l * 0.08f;
        int qx = x0 + (int)(dx * t + nx * off), qy = y0 + (int)(dy * t + ny * off);
        fx[i - 1] = qx; fy[i - 1] = qy;
        gfx_beam((float)px, (float)py, (float)qx, (float)qy, 4.5f, csc(c, 0.45f * k));
        gfx_beam((float)px, (float)py, (float)qx, (float)qy, 1.2f, csc(RGB(255, 255, 255), k));
        px = qx; py = qy;
    }
    for (int f = 0; f < 2; f++) {   // forks: short jagged branches leaving the bolt
        int i = 2 + rng_int(4); if (f && rng_f() < 0.5f) break;
        float a = atan2f(dy, dx) + (rng_f() < 0.5f ? -1 : 1) * rng_range(0.5f, 1.0f), fl = l * rng_range(0.12f, 0.22f);
        int ax = fx[i], ay = fy[i];
        for (int k2 = 0; k2 < 3; k2++) {
            int bx = ax + (int)(cosf(a) * fl / 3 + rng_range(-4, 4)), by = ay + (int)(sinf(a) * fl / 3 + rng_range(-4, 4));
            gfx_beam((float)ax, (float)ay, (float)bx, (float)by, 2.5f, csc(c, 0.4f * k));
            gfx_beam((float)ax, (float)ay, (float)bx, (float)by, 0.7f, csc(RGB(255, 255, 255), 0.7f * k));
            ax = bx; ay = by;
        }
    }
    gfx_glow(x1, y1, 18, csc(c, 0.8f * k));
    gfx_glow(x1, y1, 6, csc(RGB(255, 255, 255), k));
}

// a solid-ish ice crystal standing on the ground: two lit facets (left pale, right blue) and a white glint
static void draw_crystal(int cx, int cy, int h, float k)
{
    if (h < 2) return;
    int w = h / 2 + 1;
    if (s_pfx_a < 200) {   // Effects opacity turned down: the crystal as light only (solid facets can't fade)
        gfx_beam((float)cx, (float)(cy - h * 2), (float)cx, (float)cy, (float)w, csc(RGB(140, 200, 245), s_pfx_a / 256.0f * 2));
        return;
    }
    gfx_tri((float)cx, (float)(cy - h * 2), (float)(cx - w), (float)cy, (float)cx, (float)(cy + 1), RGB(205, 240, 255));
    gfx_tri((float)cx, (float)(cy - h * 2), (float)cx, (float)(cy + 1), (float)(cx + w), (float)cy, RGB(105, 170, 230));
    gfx_line(cx, cy - h * 2, cx, cy, RGB(235, 250, 255));
    if (k > 0.3f) gfx_add_rect(cx - 1, cy - h * 2 + 1, 2, 2, csc(RGB(255, 255, 255), k));
}

static int s_sph_pass;   // 1 while the depth-sorted list draws a blast's sphere (it sorts with you and the foes, 0.8.2)
static int is_sphere_blast(const Shot *s) { return s->kind == SK_BLAST && s->delay <= 0 && (s->item == I_RAFOIE || s->item == I_BAZOOKA || s->item == I_SHOT); }
static void draw_shot(const Shot *s)
{
    int sx = (int)s->x - s_cam_x, sy = (int)s->y - s_cam_y;
    u32 c = s->item >= 0 ? g_items[s->item].color : s->item == -2 ? RGB(160, 200, 255) : RGB(255, 200, 90);
    float prog = 1 - s->life / s->maxlife, fade = s->life / s->maxlife;
    if (sx < -400 || sx > SCREEN_W + 400 || sy < -400 || sy > SCREEN_H + 400) return;
    switch (s->kind) {
    case SK_BULLET:
        if (s->item == I_FOIE) {             // a fireball with a long tail that cools from orange to red
            draw_tail(s, 12, 0, 6, RGB(235, 90, 25), RGB(255, 205, 110), 1);
            draw_fire_head(sx, sy, 8, s->sid);
        } else if (s->item == I_MEGID) {     // a hole of darkness ringed in violet, trailing violet smoke
            draw_tail(s, 10, 0, 4, RGB(110, 30, 160), RGB(200, 120, 255), 0.8f);
            gfx_ellipse_blend(sx, sy, 8, 8, RGB(12, 0, 24), 200 * s_pfx_a >> 8);
            gfx_glow_ring(sx, sy, 9, 3, 256, RGB(160, 50, 220));
            for (int k = 0; k < 3; k++) {
                float a = s_anim * 9 + k * 2.094f;
                gfx_glow(sx + (int)(cosf(a) * 12), sy + (int)(sinf(a) * 9), 4, RGB(210, 120, 255));
                gfx_add_rect(sx + (int)(cosf(a) * 12), sy + (int)(sinf(a) * 9), 1, 1, RGB(255, 230, 255));
            }
        } else if (s->item == I_SWORD) {      // Flowen's Sword: a crescent of light with an afterimage behind it
            float a = atan2f(s->vy, s->vx), px = -sinf(a), py = cosf(a);
            for (int g = 2; g >= 0; g--) {    // g 0 = the crescent, 1-2 = fainter copies where it was
                float bx = sx - cosf(a) * g * 9, by = sy - sinf(a) * g * 9, gk = g ? 0.45f / g : 1;
                for (int k = -3; k < 3; k++) {
                    float t0 = k / 3.0f, t1 = (k + 1) / 3.0f, b0 = 1 - t0 * t0, b1 = 1 - t1 * t1;
                    float x0 = bx + px * t0 * 16 + cosf(a) * b0 * 6, y0 = by + py * t0 * 16 + sinf(a) * b0 * 6;
                    float x1 = bx + px * t1 * 16 + cosf(a) * b1 * 6, y1 = by + py * t1 * 16 + sinf(a) * b1 * 6;
                    gfx_beam(x0, y0, x1, y1, 3.5f, csc(c, 0.75f * gk));
                    if (!g) gfx_beam(x0, y0, x1, y1, 1.0f, RGB(240, 240, 240));
                }
            }
        } else if (s->flags & SF_SHELL) {   // Bazooka shell: a glowing round that arcs up and down, smoke behind (trail)
            float h = sinf(prog * PI_F) * 40;
            gfx_ellipse_blend(sx, sy + 14, 7, 3, RGB(0, 0, 0), 90 * s_pfx_a >> 8);
            draw_tail(s, 6, 0, 4, RGB(200, 90, 30), 0, 0.6f);
            gfx_glow(sx, sy - (int)h, 14, RGB(140, 60, 20));
            gfx_glow(sx, sy - (int)h, 7, RGB(255, 170, 90));
            gfx_add_rect(sx - 1, sy - (int)h - 1, 3, 3, RGB(255, 250, 220));
        } else draw_bolt_shot(s, sx, sy, s->item == I_MECHGUN ? 1.8f : s->item == I_SHOT ? 2.2f : 2.6f, s->item == I_MECHGUN ? 4 : 6, c);
        break;
    case SK_WAVE: {   // Katana: a crescent of light rolling out, with fading speed arcs behind it
        int cy = sy - 10;
        gfx_swing(sx, cy, s->ang - s->angw, s->ang + s->angw, s->r * 0.72f, s->r, 200, csc(c, 0.85f * fade + 0.15f));
        int segs = s->angw > 2 ? 20 : 6;   // Excalibur's full ring needs more than the crescent's 6
        for (int g = 0; g < 3; g++) {      // g 0 = the edge, 1-2 = speed arcs inside it
            float rr = s->r * (1 - 0.13f * g), gk = g ? 0.5f / g : 1;
            if (rr < 4) break;
            for (int k = 0; k < segs; k++) {
                float a0 = s->ang - s->angw * (1 - 0.15f * g) + 2 * s->angw * (1 - 0.15f * g) * k / segs, a1 = a0 + 2 * s->angw * (1 - 0.15f * g) / segs;
                gfx_beam(sx + cosf(a0) * rr, cy + sinf(a0) * rr * 0.82f, sx + cosf(a1) * rr, cy + sinf(a1) * rr * 0.82f, g ? 1.0f : 1.6f, csc(g ? c : RGB(255, 255, 255), fade * gk));
            }
        }
        break; }
    case SK_PATCH: {   // burning ground: a pool of embers with flame tongues licking up (Mercurius Rod: pale gold holy ground)
        float k = MINF(1, s->life * 2);
        int holy = s->item == I_GRANTS;
        gfx_glow_ex(sx, sy, (int)s->r, 120, csc(holy ? RGB(200, 180, 90) : RGB(200, 70, 20), (holy ? 0.45f : 0.55f) * k));
        gfx_glow_ex(sx, sy, (int)(s->r * 0.5f), 120, csc(holy ? RGB(255, 250, 210) : RGB(255, 170, 80), 0.45f * k));
        {   // tongues: thin needles of flame at fixed spots, each flickering up and down on its own beat
            u32 seed = s->sid * 2654435761u; int nt = 4 + (int)(s->r / 14);
            for (int i = 0; i < nt && i < 10; i++) {
                float ox = (pipe_hash(seed, i) * 2 - 1) * s->r * 0.7f, oy = (pipe_hash(seed, i + 30) * 2 - 1) * s->r * 0.3f;
                float ph = pipe_hash(seed, i + 60) * 6.283f, hh = (8 + 10 * pipe_hash(seed, i + 90)) * (0.55f + 0.45f * sinf(s_anim * 11 + ph)) * k;
                gfx_spike(sx + ox, sy + oy, hh, 2.2f, holy ? RGB(255, 235, 150) : RGB(255, 120, 30));
                gfx_spike(sx + ox, sy + oy, hh * 0.55f, 1.0f, holy ? RGB(255, 255, 230) : RGB(255, 220, 140));
            }
        }
        break; }
    case SK_HOMING: {   // Estlla missile (0.9.5): long hot exhaust trail, a pale body streak along its heading, nozzle glow
        if (s->delay > 0) break;   // still on the rail
        draw_tail(s, TAIL_N, 0, 2.6f, RGB(255, 140, 50), RGB(255, 240, 200), 1);
        float ca = cosf(s->ang), sa = sinf(s->ang);
        gfx_glow(sx - (int)(ca * 4), sy - (int)(sa * 4), 6, csc(RGB(255, 170, 70), 0.9f));
        gfx_beam(sx - ca * 4, sy - sa * 4, sx + ca * 4, sy + sa * 4, 2.2f, RGB(235, 240, 255));
        gfx_add_rect(sx + (int)(ca * 4) - 1, sy + (int)(sa * 4) - 1, 2, 2, RGB(255, 255, 255));
        break; }
    case SK_ARC: {
        if (s->item == I_GIBARTA) {   // a cone of cold blown from the caster (user 2026-12-18: was the saber swing, read as a sword)
            //   the frost front rushes out (eased, first 35%), a pale streaked breath fills the cone, a white-blue core at the mouth
            float g = MINF(1, prog / 0.35f), front = s->r * (1 - (1 - g) * (1 - g) * (1 - g)), k = fade < 0.6f ? fade / 0.6f : 1;
            int cy = sy - 12;
            float mx = sx + cosf(s->ang) * 10, my = cy + sinf(s->ang) * 10 * 0.82f;   // the mouth: just in front of the caster
            gfx_cone((int)mx, (int)my, s->ang, s->angw * 1.05f, 2, front, 210, csc(RGB(70, 150, 255), 0.75f * k), prog * 2.5f);
            gfx_cone((int)mx, (int)my, s->ang, s->angw * 0.55f, 2, front * 0.7f, 210, csc(RGB(190, 230, 255), 0.55f * k), prog * 3.2f + 0.37f);
            gfx_glow_ex((int)mx, (int)my, 14, 200, csc(RGB(210, 240, 255), 0.7f * k));
            break;
        }
   // photon swing: a swept band of the blade's colour, brightest at the leading edge, with a
        // white edge line and a thin afterimage arc just inside it (no orb at the tip: user 2026-12-14)
        float half = s->angw, sweep = MINF(1, prog * 2.2f), k = fade < 0.5f ? fade * 2 : 1;
        float a0 = s->ang - half, a1 = a0 + 2 * half * sweep, tail = MAXF(a0, a1 - 2 * half * 0.9f);
        int cy = sy - 10, ice = s->item == I_GIBARTA;
        u32 bc = ice ? RGB(120, 200, 255) : c;
        gfx_swing(sx, cy, tail, a1, s->r * 0.3f, s->r, 210, csc(bc, 0.85f * k));
        gfx_swing(sx, cy, MAXF(a0, a1 - 2 * half * 0.35f), a1, s->r * 0.82f, s->r * 0.93f, 210, csc(RGB(255, 255, 255), 0.5f * k));
        float co = cosf(a1), si = sinf(a1) * 0.82f;   // the edge line ends where the band does (user 2026-12-14)
        gfx_beam(sx + co * s->r * 0.3f, cy + si * s->r * 0.3f, sx + co * s->r * 0.93f, cy + si * s->r * 0.93f, 1.6f, csc(RGB(255, 255, 255), k));
        break; }
    case SK_LINE: {
        float x1 = sx + s->vx * s->len, y1 = sy + s->vy * s->len;
        if (s->item == I_BARTA) {          // a trail of ice: crystals burst up along the line, glint, then sink and melt
            int n = (int)(s->len / 20);
            for (int i = 1; i <= n; i++) {
                float t = (float)i / n; if (t > prog * 3) break;
                int cx = sx + (int)(s->vx * s->len * t), cy = sy + 12 + (int)(s->vy * s->len * t);
                float grow = MINF(1, (prog * 3 - t) * 6);   // each crystal pops up as the line reaches it
                int h = (int)((9 + (i * 7) % 6) * MINF(1, fade * 1.6f) * grow);
                gfx_glow_ex(cx, cy, 16, 120, csc(RGB(60, 130, 220), 0.8f * fade));
                draw_crystal(cx - 4, cy, h * 2 / 3, fade);
                draw_crystal(cx + (i & 1 ? 3 : -2), cy + 1, h, fade);
                if (grow < 1) gfx_glow(cx, cy - h, 10, csc(RGB(200, 240, 255), 1 - grow));   // the pop
            }
        } else if (s->item == I_LAUNCHER) {
            // photon beam (user 2026-12-10b): one big beam - soft wide halo, bright body, white-hot core, a gentle
            // pulse along it - with small sparks of light only near the muzzle
            float age = s->maxlife - s->life, main = 0.35f;
            float br = age < main ? 1 - 0.55f * (age / main) : 0.45f * s->life / MAXF(s->ang, 0.01f);
            if (age >= main) br *= 0.85f + 0.15f * sinf(s_anim * 31);   // Guilty Light's linger flickers
            float reach = s->len * MINF(1, age / 0.06f), W = s->r * (age < main ? 1 - 0.3f * age / main : 0.7f);
            float ex = sx + s->vx * reach, ey = sy + s->vy * reach, px = -s->vy, py = s->vx;
            u32 core = RGB(((c >> 16) & 255) / 4 + 190, ((c >> 8) & 255) / 4 + 190, (c & 255) / 4 + 190);
            // the body runs to 70% of the reach, then tapers to a point and fades out (user: no flat end); both pieces are cut
            // across the beam, not along x / y (flat edges at the muzzle of a wide slanted beam, user 2026-12-13), a rounded back
            float mx = sx + s->vx * reach * 0.7f, my = sy + s->vy * reach * 0.7f;
            gfx_beam_across((float)sx, (float)sy, mx, my, W * 1.15f, csc(c, 0.28f * br), 0.35f);     // halo
            gfx_beam_across((float)sx, (float)sy, mx, my, W * 0.7f, csc(c, 0.75f * br), 0.35f);      // body
            gfx_beam_across((float)sx, (float)sy, mx, my, W * 0.3f, csc(core, 0.9f * br), 0.35f);    // bright centre
            gfx_beam_across((float)sx, (float)sy, mx, my, 2.0f, csc(RGB(255, 255, 255), br), 0.35f); // white-hot core
            gfx_needle_across(mx, my, ex, ey, W * 1.15f, csc(c, 0.28f * br));                 // tapering tip, same layers
            gfx_needle_across(mx, my, ex, ey, W * 0.7f, csc(c, 0.75f * br));
            gfx_needle_across(mx, my, ex, ey, W * 0.3f, csc(core, 0.9f * br));
            gfx_needle_across(mx, my, ex, ey, 2.0f, csc(RGB(255, 255, 255), br));
            for (int i = 1; i <= 3; i++) {   // pulses of light running out along the beam
                float t = fmodf(age * 3.5f + i / 3.0f, 1.0f) * reach;
                gfx_glow(sx + (int)(s->vx * t), sy + (int)(s->vy * t), (int)(W * 0.9f), csc(core, 0.35f * br));
            }
            u32 seed = s->sid * 2654435761u;
            for (int i = 0; i < 14; i++) {   // small sparks near the start, drifting out and fading
                float per = 0.12f + 0.12f * pipe_hash(seed, i), tt = age / per + pipe_hash(seed, i + 50);
                u32 cyc = (u32)(int)tt; float u = tt - (int)tt;
                float along = (8 + 70 * pipe_hash(seed + cyc, i + 200)) + 40 * u;
                float off = (pipe_hash(seed + cyc, i + 100) * 2 - 1) * (W * 0.6f + 14 * u);
                float b = (1 - u) * br; if (along > reach) continue;
                int qx = sx + (int)(s->vx * along + px * off), qy = sy + (int)(s->vy * along + py * off);
                gfx_glow(qx, qy, 4, csc(c, b));
                gfx_glow(qx, qy, 1, csc(RGB(255, 255, 255), b));
            }
            gfx_glow(sx, sy, (int)(W + 10 * br), csc(c, br));                          // muzzle
            gfx_glow(sx, sy, (int)(W * 0.5f), csc(RGB(255, 255, 255), br));
        } else if (s->item == I_RIFLE) {   // a photon laser: a bright core that thins out, a flare where it ends
            gfx_beam((float)sx, (float)sy, x1, y1, 5 * fade + 1, csc(c, 0.6f * fade));
            gfx_beam((float)sx, (float)sy, x1, y1, 1.5f, csc(RGB(255, 255, 255), fade));
            gfx_glow((int)x1, (int)y1, 12, csc(c, fade));
            gfx_glow_ring((int)x1, (int)y1, (int)(6 + 14 * prog), 2, 220, csc(c, fade));
            gfx_glow(sx, sy, (int)(10 * fade) + 2, csc(RGB(255, 255, 255), fade));   // muzzle
        } else {                           // Partisan thrust: a tapering lance of light with speed lines alongside
            float w = s->r * 0.35f * (1 - prog) + 2, px = -s->vy, py = s->vx;
            gfx_beam((float)sx, (float)sy, x1, y1, w, csc(c, 0.7f * fade + 0.2f));
            gfx_beam((float)sx, (float)sy, x1, y1, w * 0.3f, csc(RGB(255, 255, 255), fade));
            for (int k = -1; k <= 1; k += 2) {
                float o = (w + 5) * k, t0 = 0.25f + 0.2f * prog;
                gfx_beam(sx + s->vx * s->len * t0 + px * o, sy + s->vy * s->len * t0 + py * o, sx + s->vx * s->len * 0.85f + px * o * 0.6f, sy + s->vy * s->len * 0.85f + py * o * 0.6f, 0.8f, csc(c, 0.6f * fade));
            }
        }
        break; }
    case SK_BOOMERANG: {   // Slicer (user 2026-12-14: a boomerang): a V of two photon arms spinning round its middle -
        // each arm thick at the elbow tapering to a point, white core - with a faint afterimage of the last spin (no tail:
        // its spin path read as lightning)
        float L = CLAMP(s->r * 0.5f + 8, 14, 24), sq = 0.8f;
        gfx_glow(sx, sy, (int)(L * 0.9f), csc(c, 0.25f));
        for (int g = 0; g >= 0; g--) {   // (an afterimage copy made it read as a zigzag: dropped)
            float a = s->ang - g * 0.55f, open = 1.75f, gk = g ? 0.35f : 1;
            float u1x = cosf(a), u1y = sinf(a), u2x = cosf(a + open), u2y = sinf(a + open);
            float ex = sx - (u1x + u2x) * L * 0.28f, ey = sy - (u1y + u2y) * L * 0.28f * sq;   // elbow, so it spins round its middle
            for (int k = 0; k < 2; k++) {
                float ux = k ? u2x : u1x, uy = k ? u2y : u1y, bx = -uy * 0.12f, by = ux * 0.12f;   // a slight curve along each arm
                float mx = ex + (ux * 0.5f + bx) * L, my = ey + (uy * 0.5f + by) * L * sq, tx = ex + ux * L, ty = ey + uy * L * sq;
                gfx_beam(ex, ey, mx, my, 4.2f, csc(c, gk));
                gfx_needle(mx, my, tx, ty, 4.2f, csc(c, gk));
                if (!g) { gfx_beam(ex, ey, mx, my, 1.3f, RGB(235, 250, 245)); gfx_needle(mx, my, tx, ty, 1.3f, RGB(235, 250, 245)); }
            }
            if (!g) { gfx_glow((int)ex, (int)ey, 5, csc(c, 0.8f)); gfx_add_rect((int)ex - 1, (int)ey - 1, 2, 2, RGB(240, 255, 250)); }
        }
        break; }
    case SK_ORBIT:
        if (s->item == I_GIFOIE) {   // long fading fire tail along the spiral, embers shed off it (shot_add_trail)
            draw_tail(s, 16, 0, 8, RGB(235, 85, 20), RGB(255, 200, 100), 1);
            draw_fire_head(sx, sy, 9, s->sid);
        } else {                           // Mylla & Youlla bits
            draw_tail(s, 8, 0, 4, csc(c, 0.6f), RGB(230, 240, 255), 0.8f);
            gfx_glow(sx, sy, 16, csc(c, 0.55f));
            gfx_glow_ring(sx, sy, 9, 2, 256, c);
            gfx_glow(sx, sy, 4, RGB(255, 255, 255));
        }
        break;
    case SK_BLAST:
        if (s->delay > 0) {                // telegraph: a pulsing ring on the ground, a dot of light closing in
            float pul = 0.35f + 0.25f * fabsf(sinf(s_anim * 14));
            gfx_warn_ring(sx, sy, (int)s->r, 2, 150, csc(c, pul));
            gfx_warn_ring(sx, sy, (int)(s->r * MINF(1, 0.3f + s->delay * 2)) | 1, 1, 150, csc(c, 0.5f));   // (| 1: half as many sizes to keep, it closes 2 px a frame)
            if (s->item == I_GRANTS) gfx_glow_ex(sx, sy, (int)s->r, 150, csc(RGB(255, 250, 210), pul * 0.5f));
        } else if (s->item == PBS_PILLAR) {   // Pilla: a red pillar of photon light, a ring spreading at its foot
            float w = 20 * fade + 3;
            gfx_beam((float)sx, -10, (float)sx, (float)sy, w, csc(RGB(255, 70, 70), fade * 0.8f));
            gfx_beam((float)sx, -10, (float)sx, (float)sy, w * 0.3f, csc(RGB(255, 225, 215), fade));
            gfx_glow_ex(sx, sy, (int)(s->r * 1.2f), 130, csc(RGB(255, 90, 80), fade * 0.8f));
            gfx_glow_ring(sx, sy, (int)(s->r * (0.5f + 0.7f * prog)), 3, 130, csc(RGB(255, 170, 150), fade));
        } else if (s->item == PBS_BOLT) {     // Golla: violet lightning out of the sky
            draw_bolt_lightning(sx + (int)(sinf((float)s->sid * 2.4f) * 60), -10, sx, sy, RGB(150, 100, 255), fade);
            gfx_glow_ex(sx, sy, (int)(s->r * 1.2f), 130, csc(RGB(160, 120, 255), fade));
            gfx_glow_ring(sx, sy, (int)(s->r * (0.4f + 0.8f * prog)), 2, 128, csc(RGB(215, 200, 255), fade));
        } else if (s->item == I_GRANTS) {  // a pillar of holy light: bright core, rays fanning at its foot, a widening ring
            float w = 26 * fade + 4;
            gfx_beam((float)sx, -10, (float)sx, (float)sy, w, csc(RGB(255, 240, 170), fade * 0.8f));
            gfx_beam((float)sx, -10, (float)sx, (float)sy, w * 0.25f, csc(RGB(255, 255, 255), fade));
            for (int k = 0; k < 6; k++) {   // rays standing up round the foot
                float a = k * 1.047f + s->sid;
                gfx_spike(sx + cosf(a) * s->r * 0.55f, sy + sinf(a) * s->r * 0.3f, 30 * fade + 8, 2.0f, csc(RGB(255, 240, 170), fade));
            }
            gfx_glow_ex(sx, sy, (int)(s->r * 1.4f), 130, csc(RGB(255, 240, 170), fade));
            gfx_glow_ring(sx, sy, (int)(s->r * (0.6f + prog)), 3, 130, csc(RGB(255, 255, 220), fade));
        } else if (s->item == I_ZONDE) {   // the strike's flash + a ring of static
            gfx_glow_ex(sx, sy - 6, (int)(s->r * 1.3f), 200, csc(RGB(255, 250, 150), fade));
            gfx_glow(sx, sy - 6, 10, csc(RGB(255, 255, 255), fade));
            gfx_glow_ring(sx, sy, (int)(s->r * (0.4f + 0.8f * prog)), 2, 128, csc(RGB(255, 240, 120), fade));
        } else if (s->item == I_FTRAP || s->item == I_GIBARTA) {   // freezing burst (2026-12-14): a frost snowflake spreads
            //   over the ground, a ring of ice crystals shoots up round it, a cold white flash
            float g = MINF(1, prog / 0.4f), gr = 1 - (1 - g) * (1 - g);
            int r = (int)(s->r * (0.3f + 0.75f * gr));
            const float SQ = 0.55f;
            if (prog < 0.12f) gfx_glow_ex(sx, sy - 6, (int)(s->r * 0.5f), 200, csc(RGB(200, 235, 255), 0.45f * (1 - prog / 0.12f)));
            gfx_glow_ex(sx, sy, r, 140, csc(RGB(60, 130, 230), fade * 0.5f));                 // cold light on the floor
            for (int k = 0; k < 6; k++) {   // snowflake arms with side branches, lying flat on the ground
                float a = k * 1.0472f + s->sid * 0.3f, ca = cosf(a), sa = sinf(a);
                float ex = sx + ca * r, ey = sy + sa * r * SQ;
                gfx_beam((float)sx, (float)sy, ex, ey, 2.2f, csc(RGB(170, 225, 255), fade));
                for (int b = 1; b <= 2; b++) {   // two pairs of branches
                    float bx = sx + ca * r * b * 0.33f, by = sy + sa * r * SQ * b * 0.33f, bl = r * (0.28f - b * 0.06f);
                    for (int sd = -1; sd <= 1; sd += 2) {
                        float ba = a + sd * 0.8f;
                        gfx_beam(bx, by, bx + cosf(ba) * bl, by + sinf(ba) * bl * SQ, 1.4f, csc(RGB(200, 240, 255), fade));
                    }
                }
                gfx_add_rect((int)ex - 1, (int)ey - 1, 2, 2, csc(RGB(255, 255, 255), fade));
            }
            gfx_glow_ring(sx, sy, r, 2, 140, csc(RGB(230, 248, 255), fade));
            u32 seed = s->sid * 2654435761u;
            for (int k = 0; k < 9; k++) {   // ice crystals jutting up round the rim, tallest first, shrinking as it melts
                float a = k * 0.698f + pipe_hash(seed, k) * 0.4f;
                int h = (int)((7 + 7 * pipe_hash(seed, k + 20)) * MINF(1, prog * 5) * (fade < 0.35f ? fade / 0.35f : 1));
                draw_crystal(sx + (int)(cosf(a) * r * 0.85f), sy + (int)(sinf(a) * r * 0.85f * SQ), h, fade);
            }
        } else if (s->item == I_CTRAP) {   // confusion (2026-12-14): a hypnotic spiral whirling on the ground, yellow and
            //   pink arms twisting in, a wobbling ring, and dizzy stars circling above
            float g = MINF(1, prog / 0.3f), gr = 1 - (1 - g) * (1 - g);
            int r = (int)(s->r * (0.35f + 0.7f * gr));
            const float SQ = 0.55f;
            float spin = s_anim * 9 + s->sid;
            gfx_glow_ex(sx, sy, r, 140, csc(RGB(200, 120, 60), fade * 0.4f));
            for (int arm = 0; arm < 4; arm++) {   // spiral arms: from the rim curling into the middle
                u32 ac = arm & 1 ? RGB(255, 110, 200) : RGB(255, 225, 70);
                float px = 0, py = 0;
                for (int q = 0; q <= 14; q++) {
                    float u = q / 14.0f, a = spin + arm * 1.5708f + u * 4.2f, rr = r * (1 - u);
                    float x = sx + cosf(a) * rr, y = sy + sinf(a) * rr * SQ;
                    if (q) gfx_beam(px, py, x, y, 2.4f * (1 - u * 0.6f), csc(ac, fade * (1 - u * 0.5f)));
                    px = x; py = y;
                }
            }
            float wob = 1 + 0.08f * sinf(s_anim * 30);
            gfx_glow_ring(sx, sy, (int)(r * wob), 2, 140, csc(RGB(255, 240, 160), fade));
            for (int k = 0; k < 6; k++) {   // dizzy stars: a halo circling above it, alternating colour
                float a = k * 1.0472f - s_anim * 6;
                int qx = sx + (int)(cosf(a) * r * 0.5f), qy = sy - 22 - (int)(10 * prog) + (int)(sinf(a) * r * 0.18f), z = (int)(3 * fade) + 1;
                u32 sc = csc(k & 1 ? RGB(255, 150, 220) : RGB(255, 245, 150), fade);
                gfx_add_rect(qx - z, qy, 2 * z + 1, 1, sc); gfx_add_rect(qx, qy - z, 1, 2 * z + 1, sc);
                gfx_add_rect(qx, qy, 1, 1, csc(RGB(255, 255, 255), fade));
            }
        } else if (s->item == I_RAFOIE || s->item == I_BAZOOKA || s->item == I_SHOT) {   // I_SHOT blasts = Baranz Launcher shells  // Rafoie (user 2026-12-14), Bazooka family shells (0.8.2): a see-through orange sphere growing from its middle
            //   to full size, then fading quickly
            float g = MINF(1, prog / 0.55f), gr = 1 - (1 - g) * (1 - g) * (1 - g);   // ease-out growth
            float fk = prog < 0.55f ? 1 : MAXF(0, 1 - (prog - 0.55f) / 0.45f);       // quick fade after
            if (!s_sph_pass) break;   // drawn from the sorted sprite list, so you stand in front of it when you're nearer
            // user idea 2026-12-14: a 3D-rendered, unlit, translucent ball floating with its centre at half the Lv1 radius,
            // so at the basic size its bottom quarter is under the ground (bigger ones sink in more); grows from its middle
            // Bazooka (Ano, Cannon Rouge + its splits, Baranz, Meteor Smash): the same ball at its own base size, a
            // deeper orange; small ones (splits) float no higher than half their size so they still touch the ground
            float R = s->r * (0.06f + 0.94f * gr), h = (s->item == I_RAFOIE ? MINF(g_items[I_RAFOIE].area, s->r) : s->r) * 0.5f;
            gfx_sphere3d_ex(sx, sy, R, h, RGB(255, 125, 35), (int)(66 * fk), 1);   // one look for every ball (user 0.8.2): stacks once on itself, merges with others
        } else {                           // fire: Foie's burst, Damage Trap - white flash, fireball, shock ring
            int r = (int)(s->r * (0.45f + prog * 0.75f));
            int up = (int)(r * 0.35f);
            if (prog < 0.15f) gfx_glow(sx, sy - up, (int)(r * 0.8f), csc(RGB(255, 255, 230), 1 - prog / 0.15f));   // the first flash
            gfx_glow_ex(sx, sy - up, (int)(r * 1.3f), 210, csc(RGB(255, 100, 25), fade));
            gfx_glow_ex(sx, sy - up, (int)(r * 0.7f), 210, csc(RGB(255, 230, 150), fade * fade));
            gfx_glow_ring(sx, sy, (int)(s->r * (0.5f + 1.3f * prog)), 2, 140, csc(RGB(255, 210, 140), fade));   // shock ring runs ahead
            u32 seed = s->sid * 2654435761u;
            for (int k = 0; k < 6; k++) {   // flame tongues round the rim
                float a = pipe_hash(seed, k) * 6.283f;
                gfx_spike(sx + cosf(a) * r * 0.75f, sy + sinf(a) * r * 0.35f, (10 + r * 0.4f) * fade, 2.5f, csc(RGB(255, 140, 40), fade));
            }
        }
        break;
    case SK_NOVA: {   // Rabarta: a frost ring rolling outward with ice spikes riding its edge
        int r = (int)(s->len * prog);
        gfx_glow_ring(sx, sy - 6, r, 10, 180, csc(c, fade * 0.6f));
        gfx_glow_ring(sx, sy - 6, r, 2, 180, csc(RGB(255, 255, 255), fade));
        gfx_glow_ring(sx, sy - 6, (int)(r * 0.8f), 1, 180, csc(c, fade * 0.5f));
        for (int k = 0; k < 14; k++) {
            float a = k * 0.4488f + s->sid;
            gfx_spike(sx + cosf(a) * r, sy - 6 + sinf(a) * r * 0.7f, 12 * fade + 2, 2.0f, csc(RGB(190, 235, 255), fade));
        }
        break; }
    case SK_TRAP: {   // ground part of a trap: its shadow and a faint pool of its light (the body floats, draw_trap)
        float pul = s->delay > 0 ? 1 : 0.55f + 0.45f * sinf(s_anim * 4 + s->ang);
        gfx_ellipse_blend(sx, sy, 9, 3, RGB(0, 0, 0), 110);
        gfx_glow_ex(sx, sy, 16, 90, csc(c, 0.25f * pul));
        break; }
    }
}

// PSO's player trap: a diamond (octahedron) floating at head height, spinning slowly, dark metal with a band of
// the trap's color round its middle and a glowing core (red = Damage, blue = Freeze, yellow = Confuse).
// The core blinks fast while the trap arms. Only the faces turned to the camera are drawn (it is convex).
#define TRAP_FLOAT 40
static void draw_trap(const Shot *s)
{
    int sx = (int)s->x - s_cam_x, sy = (int)s->y - s_cam_y;
    if (sx < -30 || sx > SCREEN_W + 30 || sy < -10 || sy > SCREEN_H + 60) return;
    u32 c = g_items[s->item].color;
    float t = s_anim, ph = s->ang;
    float cy = sy - TRAP_FLOAT + sinf(t * 2.2f + ph) * 3;
    float grow = MINF(1, (s->maxlife - s->life) / 0.25f), H = 16 * grow, R = 10.5f * grow;
    if (s->life < 1.5f && ((int)(s->life * 10) & 1)) return;      // about to expire: flickers out
    const float CP = 0.766f, SP = 0.643f;                           // camera pitch 40 deg: up -> screen, depth -> screen
    const float LX = -0.42f, LY = 0.78f, LZ = 0.46f;               // light from the upper left, toward the camera
    float a0 = ph + t * 1.6f;
    for (int half = 0; half < 2; half++) {                          // 0 = upper pyramid, 1 = lower
        float up = half ? -H : H;
        for (int i = 0; i < 4; i++) {
            float a = a0 + i * PI_F / 2, b = a + PI_F / 2;
            float Ax = cosf(a) * R, Az = sinf(a) * R, Bx = cosf(b) * R, Bz = sinf(b) * R;
            // normal = (A - T) x (B - T), turned outward
            float ux = Ax, uy = -up, uz = Az, vx = Bx, vy = -up, vz = Bz;
            float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
            float mx = (Ax + Bx) / 3, my = up / 3, mz = (Az + Bz) / 3;
            if (nx * mx + ny * my + nz * mz < 0) { nx = -nx; ny = -ny; nz = -nz; }
            float nl = sqrtf(nx * nx + ny * ny + nz * nz) + 1e-6f; nx /= nl; ny /= nl; nz /= nl;
            if (ny * SP + nz * CP <= 0) continue;                    // faces away from the camera
            float sh = 0.45f + 0.65f * MAXF(0, nx * LX + ny * LY + nz * LZ);
            // screen points: tip, equator A / B, and the band edge (40% of the way up from the equator)
            float tx = (float)sx, ty = cy - up * CP;
            float ax = sx + Ax, ay = cy + Az * SP, bx = sx + Bx, by = cy + Bz * SP;
            float a2x = ax + (tx - ax) * 0.4f, a2y = ay + (ty - ay) * 0.4f, b2x = bx + (tx - bx) * 0.4f, b2y = by + (ty - by) * 0.4f;
            int g = (int)(125 * sh), mr = CLAMP(g, 0, 255), mg = CLAMP(g + 4, 0, 255), mb = CLAMP(g + 16, 0, 255);
            gfx_tri(tx, ty, a2x, a2y, b2x, b2y, RGB(mr, mg, mb));                      // metal tip
            u32 band = gfx_col_scale(c, (int)(150 * sh));
            gfx_tri(ax, ay, bx, by, b2x, b2y, band);                                   // colored band
            gfx_tri(ax, ay, b2x, b2y, a2x, a2y, band);
            gfx_line((int)a2x, (int)a2y, (int)b2x, (int)b2y, gfx_col_scale(c, (int)(230 * sh)));   // band rim
        }
    }
    // glowing core (additive), blinking while it arms
    int on = s->delay > 0 ? ((int)(t * 12) & 1) : 1;
    float pul = s->delay > 0 ? 1 : 0.7f + 0.3f * sinf(t * 4 + ph);
    if (on) {
        gfx_glow(sx, (int)cy, (int)(R * 1.8f) + 2, csc(c, 0.32f * pul));
        gfx_glow(sx, (int)cy, 3, csc(RGB(255, 255, 255), 0.7f * pul));
    }
}

static void draw_parts(int additive, int foe)
{
    int det = foe ? 0 : gfx_detail();   // (monsters' particles: always all of them)
    if (det >= 3) return;               // detail 3: none of yours; 1-2: every other one
    for (int i = 0; i < MAX_PARTS; i++) {
        const Part *q = &s_pt[i];
        if (!q->alive || q->foe != foe) continue;
        if (det >= 1 && (i & 1)) continue;
        int sx = (int)q->x - s_cam_x, sy = (int)(q->y - q->z) - s_cam_y;
        if (sx < -30 || sy < -30 || sx > SCREEN_W + 30 || sy > SCREEN_H + 30) continue;
        float k = q->life / q->maxlife;
        switch (q->kind) {
        case PT_WISP:
            if (!additive) gfx_ellipse_blend(sx, sy, (int)q->size, (int)(q->size * 0.8f), RGB(20, 6, 34), (int)(170 * k) * s_pfx_a >> 8);
            else gfx_glow_ring(sx, sy, (int)q->size, 1, 220, csc(q->color, 0.6f * k));
            break;
        case PT_STAR: if (additive) {   // four-point twinkle: arms shrink as it dies, flicker
                int a = (int)(q->size * k + 1); float tw = 0.6f + 0.4f * sinf(s_anim * 25 + i);
                u32 c = csc(q->color, k * tw);
                gfx_add_rect(sx - a, sy, 2 * a + 1, 1, csc(c, 0.7f)); gfx_add_rect(sx, sy - a, 1, 2 * a + 1, csc(c, 0.7f));
                gfx_add_rect(sx, sy, 1, 1, csc(RGB(255, 255, 255), k * tw));
                gfx_glow(sx, sy, a + 1, csc(c, 0.4f));
            } break;
        case PT_SMOKE: if (!additive) gfx_ellipse_blend(sx, sy, (int)q->size, (int)(q->size * 0.8f), q->color, (int)(140 * k) * s_pfx_a >> 8); break;
        case PT_SHARD:
            if (!additive) { int z = (int)q->size;
                if (s_pfx_a >= 256) { gfx_rect(sx - z / 2, sy - z / 2, z, z, q->color); if (z > 2) gfx_rect(sx - z / 2, sy - z / 2, z, 1, RGB(255, 255, 255)); }
                else gfx_rect_blend(sx - z / 2, sy - z / 2, z, z, q->color, s_pfx_a); }
            break;
        case PT_GLOW: if (additive) gfx_glow(sx, sy, (int)(q->size * (0.4f + 0.6f * k)), csc(q->color, k)); break;
        case PT_EMBER: if (additive) {   // cools as it dies: white-yellow -> orange -> deep red, flickering; 1-2 px hot core
                u32 c = k > 0.66f ? RGB(255, 200, 90) : k > 0.33f ? RGB(255, 120, 30) : RGB(190, 45, 15);
                float fl = 0.7f + 0.3f * (((i * 7 + (int)(s_anim * 30)) & 3) != 0);
                int z = q->size * k > 2 ? 2 : 1;
                gfx_glow(sx, sy, (int)(q->size * (0.6f + 0.8f * k)) + 1, csc(c, 0.55f * fl * MINF(1, k * 2)));
                gfx_add_rect(sx, sy, z, z, csc(k > 0.66f ? RGB(255, 225, 150) : c, fl * MINF(1, k * 2.5f)));
            } break;
        case PT_SPARK:
            if (additive) gfx_beam((float)sx, (float)sy, sx - q->vx * 0.03f, sy - (q->vy - q->vz) * 0.03f, 1.0f, csc(q->color, k));
            break;
        }
    }
}

// PSO's telepipe (TTelepipeEffect) has no model: it is particle light in the owner's color - a cluster of tall
// thin needles of light standing on the ground, each bright at its foot (a flare where it meets the floor) and
// tapering to a point, flickering up and dying back at random spots inside a small circle, with sparkles rising
// (pipe_emit). draw_telepipe = the ground pool (under sprites), draw_telepipe_light = needles + flares (over
// them). k = size, grows in over the first 0.4 s.
static void draw_telepipe(int sx, int sy, float k)
{
    u32 c = pipe_color();
    int R = (int)(PIPE_R * k), sq = (int)(256 * PIPE_SQ);
    gfx_glow_ex(sx, sy, (int)(R * 1.9f), sq, csc(c, 0.30f));                                // light pool
    gfx_glow_ring(sx, sy, R, 2, sq, csc(c, 0.35f + 0.1f * sinf(s_anim * 5)));              // faint rim
}
static float pipe_hash(u32 a, u32 b)       // 0..1, fixed per (a, b)
{
    u32 h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return (h & 0xFFFFFF) / 16777216.0f;
}
#define PIPE_NEEDLES 9
static void draw_telepipe_light(const Pickup *p)
{
    int sx = (int)p->x - s_cam_x, sy = (int)p->y - s_cam_y;
    if (sx < -60 || sx > SCREEN_W + 60 || sy < -30 || sy > SCREEN_H + 140) return;
    float k = pipe_scale(p), R = PIPE_R * k;
    u32 c = pipe_color(), seed = (u32)(int)p->x * 73u ^ (u32)(int)p->y * 151u;
    u32 core = RGB(((c >> 16) & 255) / 4 + 190, ((c >> 8) & 255) / 4 + 190, (c & 255) / 4 + 190);   // white, tinted
    for (int i = 0; i < PIPE_NEEDLES; i++) {
        // each needle lives for `per` seconds, then reappears somewhere else in the circle
        float per = 0.8f + 0.7f * pipe_hash(seed, i), tt = s_anim / per + pipe_hash(seed, i + 50);
        u32 cyc = (u32)(int)tt; float u = tt - (int)tt;
        float a = 2 * PI_F * pipe_hash(seed + cyc, i + 100), rr = R * (0.15f + 0.85f * sqrtf(pipe_hash(seed + cyc, i + 200)));
        float hmax = (85 + 85 * pipe_hash(seed + cyc, i + 300)) * k;          // 2-4x the player's height
        float rise = MINF(1, u / 0.12f), br = MINF(1, u / 0.08f) * powf(1 - u, 0.6f);   // shoots up, then fades
        float x = sx + cosf(a) * rr, y = sy + sinf(a) * rr * PIPE_SQ, h = hmax * rise * (1 - 0.35f * u);
        float flick = 0.85f + 0.15f * sinf(s_anim * 23 + i * 2.1f);
        gfx_spike(x, y, h * 1.05f, 6.5f, csc(c, 0.35f * br * flick));   // soft halo
        gfx_spike(x, y, h, 3.2f, csc(c, 0.9f * br * flick));            // colored sheath
        gfx_spike(x, y, h * 0.85f, 1.3f, csc(core, br * flick));        // white-hot core
        gfx_glow_ex((int)x, (int)y, 12, 140, csc(c, 0.8f * br));        // flare where it meets the floor
        gfx_glow((int)x, (int)y - 1, 4, csc(RGB(255, 250, 235), br));
    }
}

// spin frame 0..BOX_FRAMES-1. The world is unbounded, so drops left of the start have x < 0 and a plain % went
// negative (a red box at x < 0 read s_spr_box[0] = the green tool box over its red glow)
static int box_frame(float t)
{
    int f = (int)floorf(t) % BOX_FRAMES;
    return f < 0 ? f + BOX_FRAMES : f;
}

static void draw_pickup(const Pickup *p)
{
    int sx = (int)p->x - s_cam_x, sy = (int)p->y - s_cam_y, m = p->type == PK_TELEPIPE ? 50 : 20;
    if (sx < -m || sy < -m || sx > SCREEN_W + m || sy > SCREEN_H + m) return;
    switch (p->type) {
    case PK_EXP: {
        // photon chip: outlined diamond, blue / green / red by value, bigger when worth more
        int big = p->value < 3 ? 0 : p->value < 15 ? 1 : 2, r = 3 + big;
        u32 c = big == 0 ? RGB(70, 160, 255) : big == 1 ? RGB(70, 240, 130) : RGB(255, 80, 80);
        int bob = (int)(sinf(s_anim * 4 + p->x * 0.1f) * 1.5f);
        sy += bob;
        if (s_npk < 300 && gfx_detail() < 1) gfx_glow(sx, sy, r + 5, gfx_col_scale(c, 70));   // (detail 1+: no glow)
        gfx_chip(sx, sy, r, c, RGB(10, 20, 30));
        break; }
    case PK_MESETA: {   // PSO's meseta drop: the spinning yellow crystal
        int f = box_frame(s_anim * BOX_FRAMES / 2.1f + p->x * 0.37f), id = s_spr_meseta[f];
        if (id >= 0) { if (gfx_detail() < 1) gfx_ellipse_blend(sx, sy, 6, 2, RGB(0, 0, 0), 80); gfx_sprite(id, sx, sy - 2, SPR_NORMAL); }
        else { gfx_circle(sx, sy, 4, RGB(240, 200, 60)); gfx_rect(sx - 1, sy - 2, 2, 4, RGB(255, 255, 200)); }
        break; }
    case PK_TELEPIPE:
        draw_telepipe(sx, sy, pipe_scale(p));
        break;
    case PK_MONOMATE: case PK_TRIMATE: case PK_SCAPE: {
        // every tool drops as PSO's green tool box, spinning
        int f = box_frame(s_anim * BOX_FRAMES / 2.1f + p->x * 0.37f), id = s_spr_box[0][f];
        if (gfx_detail() < 1) gfx_ellipse_blend(sx, sy, 11, 4, RGB(0, 0, 0), 90);
        if (id >= 0 && gfx_detail() >= 3 && dist2(p->x, p->y, P.x, P.y) > 300 * 300) gfx_sprite(id, sx, sy - 3, SPR_NORMAL);   // detail 3: far ones bare
        else if (id >= 0) gfx_sprite_outlined(id, sx, sy - 3, SPR_NORMAL, RGB(255, 255, 255));
        else { gfx_frame(sx - 9, sy - 15, 18, 16, RGB(255, 255, 255)); gfx_rect(sx - 8, sy - 14, 16, 14, RGB(60, 160, 80)); }
        break; }
    case PK_CELL: {   // MAG cell: PSO's dark item box, spinning over a cyan glow
        int pulse = (int)(fabsf(sinf(s_anim * 4)) * 3), f = box_frame(s_anim * BOX_FRAMES / 2.1f + p->x), id = s_spr_box[2][f];
        gfx_ellipse_blend(sx, sy, 14 + pulse, 5, RGB(80, 220, 255), 110);
        if (id >= 0 && gfx_detail() >= 3 && dist2(p->x, p->y, P.x, P.y) > 300 * 300) gfx_sprite(id, sx, sy - 4 - (int)(sinf(s_anim * 3) * 2), SPR_NORMAL);
        else if (id >= 0) gfx_sprite_outlined(id, sx, sy - 4 - (int)(sinf(s_anim * 3) * 2), SPR_NORMAL, RGB(160, 240, 255));
        else { gfx_rect(sx - 8, sy - 16, 16, 16, RGB(30, 34, 44)); gfx_frame(sx - 9, sy - 17, 18, 18, RGB(160, 240, 255)); }
        break; }
    case PK_REDBOX: {
        // PSO's rare box: the red drop box spinning (PSO turns it 0x200 BAMS a frame = one turn in ~2.1 s),
        // floating over a pulsing red glow
        int pulse = (int)(fabsf(sinf(s_anim * 5)) * 4), f = box_frame(s_anim * BOX_FRAMES / 2.1f + p->x);
        gfx_ellipse_blend(sx, sy, 18 + pulse, 7, RGB(255, 60, 60), 110);
        int id = s_spr_box[1][f];
        if (id >= 0) gfx_sprite_outlined(id, sx, sy - 4 - (int)(sinf(s_anim * 3) * 2), SPR_NORMAL, RGB(255, 255, 255));
        else { gfx_rect(sx - 9, sy - 14, 18, 14, RGB(200, 30, 30)); gfx_frame(sx - 10, sy - 15, 20, 16, RGB(255, 255, 255)); }
        break; }
    }
}

// HUD panels (screen rects); a red box or the boss hidden under one gets an edge arrow too
#define HUD_ST_X 8
#define HUD_ST_Y 13
#define HUD_ST_W 262
#define HUD_ST_H 72
#define HUD_CT_W 150
#define HUD_CT_X (SCREEN_W - 8 - HUD_CT_W)
#define HUD_CT_Y 13
#define HUD_CT_H 44
#define HUD_PAL_W (6 * 33 + 14)
#define HUD_PAL_X (SCREEN_W - 8 - HUD_PAL_W)
#define HUD_PAL_Y (SCREEN_H - 82)
static int hud_covers(int x, int y)
{
    if (x >= HUD_ST_X && x < HUD_ST_X + HUD_ST_W && y >= HUD_ST_Y && y < HUD_ST_Y + HUD_ST_H) return 1;
    if (x >= HUD_CT_X && x < HUD_CT_X + HUD_CT_W && y >= HUD_CT_Y && y < HUD_CT_Y + HUD_CT_H) return 1;
    if (x >= HUD_PAL_X && y >= HUD_PAL_Y) return 1;
    if (x >= FRAME_W / 2 - 80 && x < FRAME_W / 2 + 80 && y < (s_endless ? 64 : 54)) return 1;   // the clock (ENDLESS under it)
    return 0;
}

// icons.dat names (tools/icons.js): weapons have a rare picture of their own (_r), techniques/traps share theirs
static const char *const s_icon_names[NUM_ITEMS] = { "w_saber", "w_sword", "w_dagger", "w_partisan", "w_slicer", "w_handgun",
    "w_rifle", "w_mechgun", "w_shot", "t_foie", "t_gifoie", "t_rafoie", "t_barta", "t_rabarta", "t_zonde", "t_gizonde",
    "t_grants", "t_megid", "t_resta", "t_dtrap", "t_ftrap", "t_ctrap",
    "g_shock", "g_psy", "g_cross", "g_brave", "g_barrier", "g_flame", "g_freeze", "g_regene",
    "c_lavis", "c_bdance", "c_vjaya", "c_justice", "c_crush", "c_agni", "c_dagon", "c_indra", "c_sbanish", "c_fchaos",
    // item overhaul: no pictures yet (the HUD shows the name's first letters until the icons are approved + baked)
    "w_katana", "w_dsaber", "w_bazooka", "t_gibarta", "g_giga", "g_grand", "g_sacred", "g_dragon", "g_plasma", "g_hard",
    "c_sange", "c_fimpact", "c_motav", "c_snowq", "c_msmash",
    "s_guardwave", "s_dffield", "s_luminous", "s_aura", "s_revival", "s_guardian", "s_holiness", "s_ignition",
    "w_launcher" };
static const char *const s_unit_icon_names[NUM_UNITS] = { "u_power", "u_mind", "u_arms", "u_legs", "u_hp", "u_ability", "u_luck", "u_mag",
    "u_battle", "u_technique", "u_tp", "u_v101", "u_ssaint", "u_gunner", "u_smartlink", "u_v502", "u_adept", "u_divine", "u_magres" };
// one icon per level tier (rim colour, rarity_tier): suffix "" / "_1" / "_2" / "_r"; combos only come red
int item_icon_tier(int item, int tier, int large)
{
    static int ids[NUM_ITEMS][5][2], ready;   // tier 4 (_r2) = second evolve
    if (!ready) {
        static const char *const suf[5] = { "", "_1", "_2", "_r", "_r2" };
        char nm[24];
        for (int i = 0; i < NUM_ITEMS; i++) for (int t = 0; t < 5; t++) for (int l = 0; l < 2; l++) {
            snprintf(nm, sizeof nm, "%s%s_%c", s_icon_names[i], item_is_combo(i) ? "" : suf[t], l ? 'l' : 's');
            ids[i][t][l] = gfx_icon_id(nm);
            if (ids[i][t][l] < 0 && t == 4) ids[i][t][l] = ids[i][3][l];   // no own picture: the evolved one
        }
        ready = 1;
    }
    if (item < 0 || item >= NUM_ITEMS) return -1;
    return ids[item][CLAMP(tier, 0, 4)][large ? 1 : 0];
}
int item_icon(int item, int evo, int large) { return item_icon_tier(item, evo > 1 ? 4 : evo ? 3 : 0, large); }
int item_icon_lv(int item, int lv, int evo, int large) { return item_icon_tier(item, evo > 1 ? 4 : rarity_tier(lv, MAX_LV, evo), large); }
int unit_icon_tier(int unit, int tier, int large)
{
    static int ids[NUM_UNITS][4][2], ready;   // tier 3 (_r) = Heavenly / fused (red rim)
    if (!ready) {
        static const char *const suf[4] = { "", "_1", "_2", "_r" };
        char nm[24];
        for (int u = 0; u < NUM_UNITS; u++) for (int t = 0; t < 4; t++) for (int l = 0; l < 2; l++) {
            snprintf(nm, sizeof nm, "%s%s_%c", s_unit_icon_names[u], suf[t], l ? 'l' : 's'); ids[u][t][l] = gfx_icon_id(nm);
            if (ids[u][t][l] < 0 && t == 3) ids[u][t][l] = ids[u][2][l];   // no red version: the max one
        }
        ready = 1;
    }
    return unit >= 0 && unit < NUM_UNITS ? ids[unit][CLAMP(tier, 0, 3)][large ? 1 : 0] : -1;
}
int unit_icon(int unit, int large) { return unit_icon_tier(unit, 0, large); }
int unit_icon_lv(int unit, int lv, int large) { return unit >= 0 && unit < NUM_UNITS ? unit_icon_tier(unit, rarity_tier(lv, g_units[unit].max, 0), large) : -1; }

static void draw_slot(int x, int y, int w, int h, const Slot *sl)
{
    const ItemDef *d = &g_items[sl->id];
    u32 rim = rarity_color(sl->lv, MAX_LV, sl->evo || item_is_combo(sl->id));   // level tier (icon rim matches)
    gfx_rect(x, y, w, h, RGB(6, 16, 36));
    gfx_rect_blend(x + 1, y + 1, w - 2, h / 2, RGB(30, 70, 130), 120);
    float cd = wcd(sl), ready = 1 - CLAMP(sl->timer / cd, 0, 1);
    int fh = (int)((h - 2) * ready);
    gfx_rect_blend(x + 1, y + h - 1 - fh, w - 2, fh, d->color, 55);
    if (ready >= 1) gfx_add_rect(x + 1, y + 1, w - 2, h - 2, gfx_col_scale(d->color, 30));
    gfx_frame(x, y, w, h, rim);
    gfx_frame(x - 1, y - 1, w + 2, h + 2, RGB(4, 10, 24));
    int ic = item_icon_lv(sl->id, sl->lv, sl->evo, 0);
    if (ic >= 0) gfx_icon(ic, x + w / 2, y + h / 2 - 2, ready >= 1 ? 256 : 200);   // a little dimmer while recharging
    else {
        static const char *abbr[NUM_ITEMS] = { "Sa", "Sw", "Dg", "Pa", "Sl", "Hg", "Ri", "Mg", "Sh",
            "Fo", "Gf", "Rf", "Ba", "Gb", "Zo", "Gz", "Gr", "Me", "Re", "DT", "FT", "CT",
            "Sh", "Ps", "Cr", "Br", "Ba", "Fl", "Fr", "Rg", "LC", "BD", "Vj", "HS", "BL", "Ag", "Dg", "In", "SB", "FC",
            "Ka", "Tw", "Bz", "Gb", "In", "Sa", "Sc", "Cc", "Pl", "Hd", "SY", "FI", "PM", "SQ", "MM",
            "GW", "DF", "LF", "UF", "RS", "SS", "SC", "CS", "La" };
        gfx_tiny(x + (w - gfx_tiny_width(abbr[sl->id], 2)) / 2, y + 5, abbr[sl->id], RGB(255, 255, 255), 2);
    }
    for (int k = 0; k < sl->lv; k++) gfx_rect(x + 3 + k * 3, y + h - 5, 2, 3, sl->lv >= MAX_LV ? RGB(255, 220, 90) : RGB(170, 220, 255));
    if (sl->evo) gfx_rect(x + w - 5, y + 2, 3, 3, RGB(255, 80, 80));
}

// barrier / armor cell on the action palette's second row: empty = a faint "Bar" / "Arm" label;
// the Barrier's cell fills while its bubble recharges and glows when it is up (Flame Barrier: its burst)
static void draw_gear_cell(int x, int y, int w, int h, int g)
{
    const Slot *sl = &P.gear[g];
    if (sl->id < 0) {
        gfx_rect_blend(x, y, w, h, RGB(0, 0, 0), 90); gfx_frame(x, y, w, h, RGB(50, 60, 80));
        const char *tag = g == GEAR_BARRIER ? "BAR" : "ARM";
        gfx_tiny(x + (w - gfx_tiny_width(tag, 1)) / 2, y + (h - 5) / 2, tag, RGB(70, 88, 118), 1);
        return;
    }
    const ItemDef *d = &g_items[sl->id];
    gfx_rect(x, y, w, h, RGB(12, 16, 26));
    gfx_rect_blend(x + 1, y + 1, w - 2, h / 2, RGB(60, 70, 100), 110);
    if (sl->id == I_BARRIER || (item_is_set(sl->id) && gear_eff(I_BARRIER))) {
        const Slot *bs = gear_eff(I_BARRIER);
        float f = P.bubbles >= P.bubble_max ? 1 : 1 - CLAMP(P.bubble_t / barrier_recharge(bs), 0, 1);
        int fh = (int)((h - 2) * f);
        gfx_rect_blend(x + 1, y + h - 1 - fh, w - 2, fh, d->color, 60);
        if (P.bubbles) gfx_add_rect(x + 1, y + 1, w - 2, h - 2, gfx_col_scale(d->color, 40));
    } else if (gear_eff(I_FLAMEB) && (sl->id == I_FLAMEB || item_is_set(sl->id))) {   // Flame Barrier: the same, filling until it can burst again
        const Slot *bs = gear_eff(I_FLAMEB);
        int fh = (int)((h - 2) * (1 - CLAMP(bs->timer / flameb_recharge(bs), 0, 1)));
        gfx_rect_blend(x + 1, y + h - 1 - fh, w - 2, fh, d->color, 60);
        if (bs->timer <= 0) gfx_add_rect(x + 1, y + 1, w - 2, h - 2, gfx_col_scale(d->color, 40));
    }
    gfx_frame(x, y, w, h, rarity_color(sl->lv, MAX_LV, sl->evo));
    gfx_frame(x - 1, y - 1, w + 2, h + 2, RGB(4, 10, 24));
    int ic = item_icon_lv(sl->id, sl->lv, sl->evo, 0);
    if (ic >= 0) gfx_icon(ic, x + w / 2, y + h / 2 - 2, 256);
    else { char ab[3] = { d->name[0], d->name[1], 0 }; gfx_tiny(x + (w - gfx_tiny_width(ab, 2)) / 2, y + 4, ab, d->color, 2); }
    for (int k = 0; k < sl->lv; k++) gfx_rect(x + 3 + k * 3, y + h - 4, 2, 2, sl->lv >= MAX_LV ? RGB(255, 220, 90) : RGB(200, 210, 230));
}

// low HP warning (survivor-likes): a red band pulses in from the screen edges below 35% HP, beating faster
// the lower it gets. 7 strips of 4 px per edge, so it costs a few rect fills, not a full-screen pass.
static void draw_low_hp(void)
{
    if (s_state != ST_RUN || P.hp <= 0 || P.hp >= P.maxhp * 0.35f) return;
    float k = 1 - P.hp / (P.maxhp * 0.35f);                    // 0 at 35% -> 1 at 0 HP
    float beat = 0.5f + 0.5f * sinf(s_anim * (5 + 5 * k));
    int amax = (int)((40 + 60 * k) * (0.45f + 0.55f * beat));
    for (int s = 0; s < 7; s++) {
        int a = amax * (7 - s) / 7, o = s * 4;
        u32 c = RGB(200, 20, 20);
        gfx_rect_blend(o, o, SCREEN_W - 2 * o, 4, c, a);                   // top
        gfx_rect_blend(o, SCREEN_H - o - 4, SCREEN_W - 2 * o, 4, c, a);    // bottom
        gfx_rect_blend(o, o + 4, 4, SCREEN_H - 2 * o - 8, c, a);           // left
        gfx_rect_blend(SCREEN_W - o - 4, o + 4, 4, SCREEN_H - 2 * o - 8, c, a);   // right
    }
}

// PSO status gauges (TWindowSimpleStatus / f256_hyouji tex 0xB): a thin dark slot with round ends, and a
// FLAT-ended fill strip inside it, shaded in two tones (lighter top half, darker bottom) with no highlight line.
static int cap_inset(int row, int h)
{
    float r = h * 0.5f, dy = fabsf(row + 0.5f - r);
    return dy >= r ? (int)r : (int)(r - sqrtf(r * r - dy * dy) + 0.5f);
}
static void hud_slot(int x, int y, int w, int h)   // the trough: rim, then the dark inside, both round-ended
{
    for (int r = 0; r < h; r++) { int in = cap_inset(r, h); gfx_rect(x + in, y + r, w - 2 * in, 1, RGB(50, 96, 120)); }
    for (int r = 0; r < h - 2; r++) { int in = cap_inset(r, h - 2); gfx_rect(x + 1 + in, y + 1 + r, w - 2 - 2 * in, 1, r < (h - 2) / 2 ? RGB(4, 12, 24) : RGB(8, 20, 36)); }
}
// fill rows of the slot's inside from x0 to x1 (flat end at x1; the left end follows the slot's round cap)
static u32 shade(u32 c, int r, int h)
{
    int top = r < (h + 1) / 2;   // two tones like PSO's gauge texture
    return gfx_col_scale(c, top ? 256 : 176);
}
#define HUD_RAINBOW_PX 240     // one full rainbow along this many pixels
#define HUD_RAINBOW_SPEED 60   // scroll, pixels per second
static void hud_fill(int x, int y, int w, int h, int x0, int x1, u32 c, int rainbow)
{
    int ih = h - 2;
    for (int r = 0; r < ih; r++) {
        int in = cap_inset(r, ih), lo = x + 1 + in, hi = x + w - 1 - in;
        int a = MAXF(lo, x0), e = MINF(hi, x1);
        if (e <= a) continue;
        if (!rainbow) { gfx_rect(a, y + 1 + r, e - a, 1, shade(c, r, ih)); continue; }
        // PB ready: a rainbow scrolling along the bar, pixelated like the sprites (1-px cells): 12 hard colour steps,
        // a 4x4 ordered dither between neighbours, one rainbow per HUD_RAINBOW_PX, scrolled in whole pixels
        static const u32 rb[12] = { RGB(255, 90, 90), RGB(255, 150, 80), RGB(255, 210, 80), RGB(230, 245, 90), RGB(140, 240, 100), RGB(90, 235, 160),
                                    RGB(90, 220, 235), RGB(95, 160, 255), RGB(130, 110, 255), RGB(190, 100, 250), RGB(245, 100, 220), RGB(255, 90, 150) };
        static const u8 bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
        int off = (int)(s_anim * HUD_RAINBOW_SPEED);
        u8 col[256]; int n = MINF(e - a, 256);
        for (int k = 0; k < n; k++) {
            int u = ((a + k - x - off) % HUD_RAINBOW_PX + HUD_RAINBOW_PX) % HUD_RAINBOW_PX;   // texture column
            int v16 = u * 12 * 16 / HUD_RAINBOW_PX, idx = v16 >> 4;
            if ((v16 & 15) > bayer[r & 3][u & 3]) idx++;
            col[k] = (u8)(idx % 12);
        }
        for (int k = 0; k < n; ) {   // a run may skip over single odd pixels: it is laid down whole and they go on top
            int q = k + 1;
            while (q < n && (col[q] == col[k] || (q + 1 < n && col[q + 1] == col[k]) || (q + 2 < n && col[q + 2] == col[k]))) q++;
            while (q > k + 1 && col[q - 1] != col[k]) q--;
            gfx_rect(a + k, y + 1 + r, q - k, 1, shade(rb[col[k]], r, ih));
            for (int p = k + 1; p < q; ) {
                if (col[p] == col[k]) { p++; continue; }
                int w = 1; while (p + w < q && col[p + w] == col[p]) w++;
                gfx_rect(a + p, y + 1 + r, w, 1, shade(rb[col[p]], r, ih)); p += w;
            }
            k = q;
        }
    }
}
// slot + fill (f 0..1); trail > f = HP lost (red), trail < f = HP gained (teal), as PSO's TWindowStatusGaugeFeedback
static void hud_bar(int x, int y, int w, int h, float f, u32 c, float trail, int rainbow)
{
    hud_slot(x, y, w, h);
    int x0 = x + 1, iw = w - 2;
    f = CLAMP(f, 0, 1);
    if (trail >= 0 && trail > f + 0.002f) hud_fill(x, y, w, h, x0, x0 + (int)(iw * CLAMP(trail, 0, 1) + 0.5f), (c >> 8 & 255) < 100 ? RGB(255, 196, 180) : RGB(255, 41, 36), 0);   // (pale on a red bar: low HP)
    if (trail >= 0 && trail < f - 0.002f) { hud_fill(x, y, w, h, x0, x0 + (int)(iw * f + 0.5f), RGB(0, 202, 158), 0); f = trail; }
    hud_fill(x, y, w, h, x0, x0 + (int)(iw * f + 0.5f), c, rainbow);
}
static void hud_otext_px(int x, int y, const char *t, u32 c)   // PSO pixel font, 1-px black outline
{
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (dx || dy) gfx_text(x + dx, y + dy, t, RGB(0, 0, 0));
    gfx_text(x, y, t, c);
}
// text with a 1-px black outline (reads on any gauge colour)
static void hud_otext(int font, int x, int y, const char *t, u32 c)
{
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)
        if (dx || dy) gfx_ftext_ex(font, x + dx, y + dy, t, RGB(0, 0, 0), 256, 0);
    gfx_ftext_ex(font, x, y, t, c, 256, 0);
}
// HP gauge trail (PSO: the old width holds, then slides to the new one). Timed to end with the hit invulnerability.
// A hit starts it, and a heal of 1% or more in one go; regeneration does not (it restarted the hold for ever: the red stayed).
static float s_hp_trail = -1, s_hp_last = -1, s_hp_hold, s_hp_slide;
static void hp_trail_update(float hpf, float dt)
{
    if (s_hp_last < 0) s_hp_last = hpf;
    float was = s_hp_last, d = hpf - was; s_hp_last = hpf;
    int red = s_hp_trail > was, hit = d < -0.0005f, heal = d >= 0.01f && !(red && s_hp_trail > hpf);   // a heal inside the red leaves it shrinking
    if (hit || heal) {
        if (s_hp_trail < 0 || red != hit) s_hp_trail = was;   // more of the same while one is showing keeps the shown width
        s_hp_hold = CFG_HP_TRAIL_HOLD; s_hp_slide = CFG_HP_TRAIL_SLIDE;
    }
    if (s_hp_trail < 0) return;
    if (s_hp_hold > 0) { s_hp_hold -= dt; return; }
    if (s_hp_slide <= dt) { s_hp_trail = -1; return; }
    s_hp_trail += (hpf - s_hp_trail) * dt / s_hp_slide;
    s_hp_slide -= dt;
}

// action palette (bottom right): weapons / techniques, then units. hl = a level-up offer: its cell (the slot it
// levels up, or the free one it would take) gets the selection frame. Drawn again over the level-up dim, so it stays readable
static void draw_palette(int hl)
{
    int n = P.nslots, aw = HUD_PAL_W, ax = HUD_PAL_X, ay = HUD_PAL_Y;
    gfx_panel(ax, ay, aw, 74);
    for (int i = 0; i < MAX_SLOTS; i++) {
        int x = ax + 8 + i * 33, y = ay + 7;
        if (i < n) draw_slot(x, y, 30, 30, &P.slots[i]);
        else { gfx_rect_blend(x, y, 30, 30, RGB(0, 0, 0), 90); gfx_frame(x, y, 30, 30, RGB(30, 50, 80)); }
    }
    // second row: barrier, armor (under weapon slots 1-2), then the 4 unit slots
    for (int g = 0; g < 2; g++) draw_gear_cell(ax + 8 + g * 33, ay + 43, 30, 26, g);
    int k = 0;
    for (int u = 0; u < NUM_UNITS; u++) {
        if (!P.unit_lv[u]) continue;
        int x = ax + 74 + k * 25, y = ay + 43;
        gfx_rect(x, y, 22, 26, RGB(26, 20, 10)); gfx_frame(x, y, 22, 26, rarity_color(P.unit_lv[u], g_units[u].max, P.unit_evo[u]));
        int ic = P.unit_evo[u] ? unit_icon_tier(u, 3, 0) : unit_icon_lv(u, P.unit_lv[u], 0);
        if (ic >= 0) gfx_icon(ic, x + 11, y + 10, 256);
        else { char ab[3] = { g_units[u].name[0], g_units[u].name[1], 0 }; gfx_tiny(x + (22 - gfx_tiny_width(ab, 1)) / 2, y + 7, ab, RGB(240, 210, 140), 1); }
        for (int q = 0; q < P.unit_lv[u]; q++) gfx_rect(x + 2 + q * 4, y + 21, 3, 2, P.unit_evo[u] ? COL_TIER_RED : RGB(255, 255, 255));
        k++;
    }
    for (; k < MAX_UNITS; k++) {   // empty unit slots: the cap is 4
        int x = ax + 74 + k * 25, y = ay + 43;
        gfx_rect_blend(x, y, 22, 26, RGB(0, 0, 0), 90); gfx_frame(x, y, 22, 26, RGB(60, 50, 30));
    }

    if (hl >= 0) {
        int hx = -1, hy = 0, hw = 30, hh = 30;
        if (hl < NUM_ITEMS && is_gear(hl)) { int g = gear_slot(hl); hx = ax + 8 + g * 33; hy = ay + 43; hh = 26; }
        else if (hl < NUM_ITEMS) {
            int i = 0; while (i < n && P.slots[i].id != hl) i++;
            if (i < MAX_SLOTS) { hx = ax + 8 + i * 33; hy = ay + 7; }
        } else if (hl < NUM_ITEMS + NUM_UNITS) {
            int u = hl - NUM_ITEMS, j = 0;
            for (int v = 0; v < NUM_UNITS && v < u; v++) if (P.unit_lv[v]) j++;   // held units before it (or the next free cell)
            if (!P.unit_lv[u]) { j = 0; for (int v = 0; v < NUM_UNITS; v++) if (P.unit_lv[v]) j++; }
            if (j < MAX_UNITS) { hx = ax + 74 + j * 25; hy = ay + 43; hw = 22; hh = 26; }
        }
        if (hx >= 0) gfx_select_frame(hx - 1, hy - 1, hw + 2, hh + 2, s_state_t);
    }
}

// boss bar (top centre under the timer and the Mylla & Youlla icon, clear of the status window): name and gauge on one line.
// The gauge starts at the same x for every boss, clear of the longest name ("Ultimate Darvants", 144 px: RS_TEXTCHECK)
#define BB_X (SCREEN_W / 2 - 170)
#define BB_Y 90
#define BB_GX 165                       // the gauge: x in the panel, width
#define BB_GW 161
static const char *boss_name(int type) { return s_cfg.diff == 3 ? g_enemies[type].ult_name : g_enemies[type].name; }
static void boss_bar(const char *name, u32 name_col, float frac, u32 bar_col)
{
    gfx_panel(BB_X, BB_Y, 340, 22);
    gfx_text(BB_X + 14, BB_Y + 4, name, name_col);   // centred on its capitals; no shadow: under a p or g it would cut into the rim
    gfx_gauge(BB_X + BB_GX, BB_Y + 7, BB_GW, 7, frac, bar_col);
}

static void draw_hud(void)
{
    char buf[64];
#ifndef NXDK
    if (getenv("RS_HUDTEST")) {   // PC screenshot: HUD worst case (Resta shield, PB ready, big numbers, Scape Doll)
        P.maxhp = 188; P.hp = 141; P.shield = 94; P.pb = 100; P.scapes = 1; if (P.mag_pb < 0) P.mag_pb = 0; P.level = 47;
        if (!strcmp(getenv("RS_HUDTEST"), "2")) { P.shield = 0; P.hp = ((int)s_anim & 1) ? 96 : 170; }
    }
#endif
    // EXP: a thin gauge along the top
    gfx_gauge(3, 3, SCREEN_W - 6, 5, (float)P.exp / P.exp_next, RGB(60, 140, 255));
    // timer
    // PSO's timer plate (a capsule window, scanlines + vignette), our big xx:xx digits on it (user 2026-12-09).
    // It stands still while the boss portal waits (run_clock_paused) and blinks dim then.
    int t = (int)s_time;   // keeps running past 15:00 (arena, endless)
    snprintf(buf, sizeof buf, "%02d:%02d", t / 60, t % 60);
    {
        int tw = gfx_text_width(buf) * 2, pw = tw + 44, ph = 38, tx = SCREEN_W / 2 - pw / 2, ty = 11;
        gfx_pill(tx, ty, pw, ph, 215);
        int dim = run_clock_paused() && ((int)(s_anim * 2) & 1);
        u32 c0 = s_endless ? RGB(255, 235, 225) : RGB(255, 255, 255), c1 = s_endless ? RGB(255, 100, 80) : RGB(170, 225, 240);
        if (dim) { c0 = gfx_col_scale(c0, 150); c1 = gfx_col_scale(c1, 150); }
        gfx_text_grad(SCREEN_W / 2 - tw / 2, ty + 6, buf, c0, c1, 2);
        if (s_endless) { const char *el = s_endless2_on ? "ENDLESS+" : "ENDLESS";   // ENDLESS+ (21:00): the compounding ramp, pulsing
            u32 ec = s_endless2_on ? (((int)(s_anim * 3) & 1) ? RGB(255, 60, 50) : RGB(255, 150, 90)) : RGB(255, 110, 90);
            gfx_tiny(SCREEN_W / 2 - gfx_tiny_width(el, 1) / 2, ty + ph + 3, el, ec, 1); }
    }
    {   // running timed Photon Blasts under the clock: PSO's blast hex + a bar of the time left
        const struct { float t, max; int pb; } tb[1] = { { P.mylla_t, CFG_PB_MYLLA_SECS, PB_MYLLA } };   // (one timed blast; room for more)
        int n = 0; for (int i = 0; i < 1; i++) n += tb[i].t > 0;
        int bx = SCREEN_W / 2 - n * 46 / 2;
        for (int i = 0; i < 1; i++) if (tb[i].t > 0) {
            int ic = pb_icon(tb[i].pb, 0), cx = bx + 23;
            if (ic >= 0) gfx_icon(ic, cx, 66, 256); else gfx_text_center(cx, 60, g_pbs[tb[i].pb].name, g_pbs[tb[i].pb].color);
            gfx_gauge(cx - 18, 80, 36, 4, tb[i].t / tb[i].max, g_pbs[tb[i].pb].color);
            bx += 46;
        }
    }

    // player status (top left), after PSO's TWindowSimpleStatus: a round socket on the left (Section ID) with the
    // level pill under it; on the right "HP  141/188" over a thin HP gauge, "PB  54%" over the PB gauge, the class
    // name under them. Text sits above the gauges (never on them), every label has a black outline.
    int px = HUD_ST_X, py = HUD_ST_Y, pw = HUD_ST_W, ph = HUD_ST_H;
    gfx_panel(px, py, pw, ph);
    {   // socket: dark disc, cyan rim, the emblem inside
        int sx = px + 29, sy = py + 26;   // 0.9.7: centred between the window top and the level pill (was py + 29)
        gfx_ellipse_blend(sx, sy, 22, 22, RGB(80, 200, 230), 160);
        gfx_ellipse_blend(sx, sy, 20, 20, RGB(4, 12, 24), 235);
        if (s_spr_secid >= 0) gfx_sprite(s_spr_secid, sx, sy + 3, 0);
        snprintf(buf, sizeof buf, "Lv %d", P.level);   // level pill under the socket
        int lw = 50, lxp = sx - lw / 2, ly = py + ph - 19;
        hud_slot(lxp - 1, ly - 1, lw + 2, 17);
        gfx_text_center(sx, ly + 1, buf, RGB(240, 245, 255));   // +1: centred in the pill (font ink rows 1-12)
    }
    int lx = px + 62, rx = px + pw - 12, bw = rx - lx;
    float hpf = CLAMP(P.hp / P.maxhp, 0, 1);
    int low = hpf < 0.3f;
    {   static float last; float dt = s_anim - last; last = s_anim;
        if (dt < 0) s_hp_trail = s_hp_last = -1;   // a new run
        hp_trail_update(hpf, CLAMP(dt, 0, 0.1f)); }
    // the HP + PB block (55 px: text 16, gauge 8, shield line 3, gap 4, text 16, gauge 8) centred in the window
    int hty = py + (ph - 55) / 2;
    // HP: label + numbers, then the gauge
    hud_otext_px(lx, hty, "HP", RGB(225, 235, 245));
    snprintf(buf, sizeof buf, "%d/%d", (int)ceilf(P.hp), (int)P.maxhp);
    int tx = rx - gfx_text_width(buf);
    hud_otext_px(tx, hty, buf, low ? RGB(255, 235, 60) : RGB(240, 245, 255));   // PSO: the HP number turns yellow when low
    if (P.shield >= 1) { char sb[16]; snprintf(sb, sizeof sb, "+%d", (int)P.shield); hud_otext_px(tx - 6 - gfx_text_width(sb), hty, sb, RGB(130, 220, 255)); }
    u32 hc = low ? RGB(235, 60, 45) : RGB(20, 230, 40);
    hud_bar(lx, hty + 16, bw, 8, hpf, hc, s_hp_trail, 0);
    if (P.shield >= 1) {   // Resta shield: a thin cyan line just under the HP gauge (shield / max HP)
        int sw = (int)((bw - 6) * MINF(1, P.shield / P.maxhp));
        gfx_rect(lx + 3, hty + 25, sw, 2, RGB(110, 205, 255));
    }
    // PB: label + charge / READY + the cast key, then the gauge (rainbow scrolling when ready)
    int pby = hty + 31;   // 4 px under the shield line
    hud_otext_px(lx, pby, "PB", RGB(225, 235, 245));
    if (P.mag_pb < 0) {   // MAG below Lv10: no Photon Blast yet; the gauge stays, empty (user 2026-12-05/06)
        hud_bar(lx, pby + 16, bw, 8, 0, RGB(90, 90, 110), -1, 0);
        goto hud_name;
    }
    {
        const PBDef *pb = &g_pbs[P.mag_pb];
        int full = P.pb >= 100;
        if (full) {   // (same with auto cast on: A still casts by hand)
            int kw = gfx_key_width('A'), rw = gfx_text_width("READY");
            hud_otext_px(rx - rw, pby, "READY", RGB(255, 255, 255));
            gfx_key(rx - rw - 6 - kw, pby, 'A');
        } else {
            snprintf(buf, sizeof buf, "%d%%", (int)P.pb);
            hud_otext_px(rx - gfx_text_width(buf), pby, buf, RGB(210, 215, 240));
        }
        hud_bar(lx, pby + 16, bw, 8, P.pb / 100, pb->color, -1, full);
    }
hud_name:;
    if (passive() == PASS_FLOW) {   // FOnewm (0.9.32): one pip per element under the status window, lit while its stack runs
        static const u32 ec[6] = { 0, RGB(255, 120, 40), RGB(150, 220, 255), RGB(255, 245, 110), RGB(255, 255, 225), RGB(170, 80, 220) };
        int fy = py + ph + 10, fx0 = px + 14;
        for (int k = 1; k <= 5; k++) {
            int cx = fx0 + (k - 1) * 18; float tl = P.flow_t[k];
            gfx_ellipse_blend(cx, fy, 7, 7, RGB(0, 0, 0), 170);
            if (tl > 0) {
                gfx_ellipse_blend(cx, fy, 6, 6, ec[k], tl < 0.8f && ((int)(s_anim * 8) & 1) ? 120 : 235);   // blinks in its last 0.8 s
                gfx_add_rect(cx - 6, fy + 9, (int)(12 * CLAMP(tl / CFG_FLOW_T, 0, 1)), 2, ec[k]);
            } else gfx_ellipse_blend(cx, fy, 5, 5, gfx_col_scale(ec[k], 70), 200);
        }
        int n = flow_stacks();
        if (n) { snprintf(buf, sizeof buf, "+%d%% tech area", (int)(CFG_FLOW_AREA * 100 * n + 0.5f)); hud_otext_px(fx0 + 5 * 18 + 2, fy - 8, buf, RGB(250, 220, 90)); }
    }

    if (P.shield_cd > 0) {   // the shield is broken: a small plate under the status window (under FOnewm's stacks), filling until it can be gained again
        static const char *const ic[12] = { "111101111", "122202221", "122202221", "122022221", "122022221", "122202221", "122202221", ".1222021.", ".1220221.", "..12021..", "...101...", "....1...." };
        int w = 112, x = px + 6, y = py + ph + 4 + (passive() == PASS_FLOW ? 24 : 0);
        gfx_pill(x, y, w, 20, 215);
        for (int r = 0; r < 12; r++) for (int k = 0; k < 9; k++) if (ic[r][k] == '1' || ic[r][k] == '2') gfx_rect(x + 9 + k, y + 4 + r, 1, 1, ic[r][k] == '1' ? RGB(150, 205, 235) : RGB(52, 96, 132));
        hud_bar(x + 23, y + 6, 54, 8, 1 - P.shield_cd / CFG_SHIELD_BREAK_SECS, RGB(110, 205, 255), -1, 0);
        snprintf(buf, sizeof buf, "%s", dec_text(ceilf(P.shield_cd * 10) / 10, 1, 0));   // (the Xbox printf prints nothing for %f)
        gfx_text(x + w - 9 - gfx_text_width(buf), y + 3, buf, RGB(190, 225, 245));
    }

    // counters (top right): meseta, kills
    int cx = HUD_CT_X, cy = HUD_CT_Y;
    gfx_panel(cx, cy, HUD_CT_W, HUD_CT_H);
    snprintf(buf, sizeof buf, "%u", (unsigned)s_meseta);
    gfx_text_shadow(cx + 12, cy + 5, "Meseta", RGB(200, 170, 70));
    gfx_text_shadow(cx + HUD_CT_W - 10 - gfx_text_width(buf), cy + 5, buf, RGB(255, 230, 120));
    snprintf(buf, sizeof buf, "%d", s_kills);
    gfx_text_shadow(cx + 12, cy + 23, "Kills", RGB(150, 170, 200));
    gfx_text_shadow(cx + HUD_CT_W - 10 - gfx_text_width(buf), cy + 23, buf, RGB(230, 230, 240));
    if (P.scapes) { snprintf(buf, sizeof buf, "Scape Doll x%d", P.scapes); gfx_text_shadow(SCREEN_W - 14 - gfx_text_width(buf), cy + HUD_CT_H + 4, buf, RGB(255, 200, 255)); }

    draw_palette(-1);

    // boss gauge (top centre, under the timer)
    if (s_vo_room.on && s_vo.on && s_vo.phase == 1) {   // Vol Opt phase 1: his screens' HP
        float hp = 0; for (int w = 0; w < 3; w++) hp += w == s_vo.face && vo_part_alive(s_vo.scr_e, E_VO_SCREEN) ? s_en[s_vo.scr_e].hp : s_vo.scr_hp[w];
        boss_bar(boss_name(E_VOLOPT), RGB(255, 160, 120), hp / (3 * s_vo.scr_max), RGB(230, 60, 40));
        for (int w = 1; w < 3; w++) gfx_rect(BB_X + BB_GX + BB_GW * w / 3, BB_Y + 6, 1, 9, RGB(20, 10, 10));
    } else if (s_fz_room && s_fz.phase == FZ_P2) {   // Dark Falz phase 2: the damage done to Darvants fills it
        boss_bar(s_cfg.diff == 3 ? "Ultimate Darvants" : "Darvants", RGB(200, 170, 255), s_fz.dmg / s_fz.goal, RGB(150, 90, 240));
    } else if (s_boss_idx >= 0 && s_en[s_boss_idx].alive) {
        Enemy *b = &s_en[s_boss_idx];
        boss_bar(boss_name(b->type), RGB(255, 160, 120), b->hp / b->maxhp, RGB(230, 60, 40));
    }
}

// what the next level of an item adds (level-up screen), e.g. "+1 stab, damage +28%"
static const char *upgrade_text(int it, int lv, char *buf, int n)
{
    // levels where the item gets more projectiles / a new trick (same formulas as use_weapon)
    const char *bump = NULL;
    switch (it) {
    case I_SABER: if (lv == 4) bump = "Adds a back slash"; break;
    case I_DAGGER: if (lv % 3 == 0) bump = "+1 stab"; break;
    case I_SLICER: if (lv % 3 == 0) bump = "+1 disc"; break;
    case I_HANDGUN: if (lv % 4 == 0) bump = "+1 shot"; break;
    case I_RIFLE: if (lv == 5) bump = "Adds a rear shot"; break;
    case I_MECHGUN: if (lv % 3 == 0) bump = "+1 round per burst"; break;
    case I_SHOT: if (lv % 2 == 0) bump = "+1 pellet"; break;
    case I_FOIE: snprintf(buf, n, "+1 fireball, damage +%d%%, area +7%%", (int)(CFG_FOIE_LV_GROWTH * 100 + 0.5f)); return buf;
    case I_MEGID: if (lv % 4 == 0) bump = "+1 bolt"; break;
    case I_GIFOIE: if (lv % 4 == 0) bump = "+1 spiral arm"; break;
    case I_RAFOIE: if (lv % 3 == 0) bump = "+1 explosion"; break;
    case I_BARTA: if (lv == 6) bump = "Fires both ways"; break;
    case I_ZONDE: if (lv % 2 == 0) bump = "+1 strike"; break;
    case I_GIZONDE: bump = "+1 chain jump"; break;
    case I_DTRAP: case I_FTRAP: case I_CTRAP: if (lv % 4 == 0) bump = "+1 mine"; break;
    }
    if (is_gear(it)) {
        const char *fx = "";
        switch (it) {
        case I_SHOCKF: fx = "armor only"; break;
        case I_PSYARM: fx = "knockback +12.5%"; break;
        case I_CROSSARM: fx = "dodge +2%"; break;
        case I_BRAVEARM: fx = "damage bonus +3%"; break;
        case I_BARRIER: fx = "recharge -0.9 s"; break;
        case I_FLAMEB: snprintf(buf, n, "Armor +0.25, bigger burst, recharge -%s s", dec_text((CFG_FLAMEB_CD - CFG_FLAMEB_CD_MAXLV) / (MAX_LV - 1.0f), 2, 1)); return buf;
        case I_FREEZEB: fx = "pulse -0.2 s, +22% damage"; break;
        case I_REGENE: fx = "regen +0.12/s"; break;
        case I_INFANTRY: fx = "shot speed +4%"; break;
        case I_SAMURAI: snprintf(buf, n, "Armor +0.5, melee area +%s%%", dec_text(CFG_GRAND_AREA * 100, 2, 1)); return buf;
        case I_SACRED: snprintf(buf, n, "Armor +0.5, shield limit +%s%% HP", dec_text((SHIELD_CAPF(0.18f) - SHIELD_CAPF(0.10f)) * 100, 1, 1)); return buf;
        case I_CRIMSON: fx = "crit damage +6%"; break;
        case I_PLASMAB: fx = "recharge -0.4 s"; break;
        case I_HARDSH: fx = "aura +5%, slow +2%"; break;
        }
        snprintf(buf, n, "Armor +%s, %s", g_items[it].kind == K_ARMOR ? "0.5" : "0.25", fx);
        return buf;
    }
    if (it == I_RESTA) snprintf(buf, n, "Heals +2, stronger shield, cooldown -4%%");
    else if (bump) snprintf(buf, n, "%s, damage +%d%%", bump, (int)(CFG_ITEM_LV_GROWTH * 100 + 0.5f));
    else snprintf(buf, n, "Damage +%d%%, area +7%%, cooldown -4%%", (int)(CFG_ITEM_LV_GROWTH * 100 + 0.5f));
    return buf;
}

// ---- pause menu stat sheet (1.0.6, user's layout A): You on the left of the buttons, one window per kind of attack on the
// right. Values are bonuses over a plain character ("+139%", not 239%), and only what differs from it is listed: Max HP and
// Armor always, the attack windows' five common rows always (a faint dash = no change), so the three can be compared
#define PS_Y 86
#define PS_H 160
#define PS_AW 118                         // an attack window's width; its rows: PS_AW - 2 * PS_PAD
#define PS_PAD 7
#define PS_CX 114                         // the Character window: x of the first stat column (the picture is left of it) and a column's width
#define PS_CW 118
#define PB_W 94                           // the buttons
typedef struct { const char *name; char val[16]; int dim; } StatRow;
static void stat_add(StatRow *r, int *n, const char *name, const char *val, int dim)
{
    r[*n].name = name; snprintf(r[*n].val, sizeof r[*n].val, "%s", val); r[*n].dim = dim; (*n)++;
}
static int pct_of(float v) { return (int)floorf(v * 100 + 0.5f); }
static void stat_bonus(StatRow *r, int *n, const char *name, float v, int always)   // v: 1 = plain. Left out (or a dash) when it rounds to no change
{
    char b[16]; int d = pct_of(v) - 100;
    if (d) { snprintf(b, sizeof b, "%s%d%%", d > 0 ? "+" : "", d); stat_add(r, n, name, b, 0); }
    else if (always) stat_add(r, n, name, "-", 1);
}
static void stat_share(StatRow *r, int *n, const char *name, float v)   // v: 0 = none
{
    char b[12];
    if (pct_of(v)) { snprintf(b, sizeof b, "%d%%", pct_of(v)); stat_add(r, n, name, b, 0); }
}
static void stat_count(StatRow *r, int *n, const char *name, int v, const char *plus)
{
    char b[12];
    if (v) { snprintf(b, sizeof b, "%s%d", plus, v); stat_add(r, n, name, b, 0); }
}
static int stat_pitch(int rows) { int p = (PS_H - 32) / (rows > 0 ? rows : 1); return p > 18 ? 18 : p; }
static void stat_rows(int x, int w, int p, const StatRow *r, int n)
{
    for (int i = 0, y = PS_Y + 28; i < n; i++, y += p) {
        gfx_ftext(FA_BODY, x, y, r[i].name, r[i].dim ? RGB(98, 114, 146) : RGB(190, 200, 220));
        gfx_ftext(FA_BODY, x + w - gfx_ftext_width(FA_BODY, r[i].val), y, r[i].val, r[i].dim ? RGB(98, 114, 146) : RGB(255, 255, 255));
    }
}
static void pause_portrait(int x, int y, int w, int h)   // you as you stand in the run: appearance, equipped weapon and barrier, twice the size
{
    int id = s_spr_player[0], bid = s_spr_bar[0], wid = -1, fx = x + w / 2, fy = y + h - 14; const int *lay = s_lay_player[0];
    if (s_eq_ready) { id = s_eq_body[0][0]; lay = s_eq_lay[0][0]; bid = s_eq_bar[0][0]; wid = s_eq_wpn[0][0]; }
    gfx_rect_blend(x, y, w, h, RGB(4, 12, 30), 150);
    gfx_frame(x, y, w, h, RGB(45, 75, 120));
    if (id < 0) return;
    gfx_ellipse_blend(fx, fy, 28, 9, RGB(0, 0, 0), 130);
    gfx_clip(x + 1, y + 1, w - 2, h - 2);
    player_draw_ids(s_cfg.cls, &s_app, id, lay, fx, fy, 2, 0, SPR_NORMAL, 0);
    if (bid >= 0) gfx_sprite_scaled(bid, fx, fy, 2, 0, 0);
    if (wid >= 0) gfx_sprite_scaled(wid, fx, fy, 2, 0, 0);
    gfx_clip_reset();
}
static void pause_perks(int x, int w, int top)   // your class signature and Section ID bonus along the bottom, while the stats leave room for them
{
    const ClassDef *c = &g_classes[s_cfg.cls]; const SecIdDef *d = &g_secids[sid()];
    const char *t[3] = { c->passive_text, c->passive_text2, d->perk }; int n = 0, i0 = 0, y;
    for (int i = 0; i < 3; i++) if (t[i] && t[i][0]) n += gfx_ftext_width(FA_BODY, t[i]) > w ? 2 : 1;
    if (PS_Y + PS_H - 14 - n * 15 < top) { i0 = 2; n = gfx_ftext_width(FA_BODY, t[2]) > w ? 2 : 1; }   // no room for both: the Section ID bonus alone
    y = PS_Y + PS_H - 9 - n * 15;
    if (y - 5 < top) return;
    gfx_line(x, y - 5, x + w, y - 5, RGB(45, 75, 120));
    for (int i = i0; i < 3; i++) if (t[i] && t[i][0]) y += 15 * wrap_text_f(FA_BODY, x, y, w, 15, t[i], i == 2 ? d->color : RGB(255, 240, 200), 2);
}
static void pause_stats(void)
{
    StatRow l[8], o[8], k3[3][10]; int nl = 0, no = 0, nk[3] = { 0, 0, 0 }, most = 0; char b[12];
    // you: what keeps you alive | the rest
    snprintf(b, sizeof b, "%d", (int)P.maxhp); stat_add(l, &nl, "Max HP", b, 0);
    stat_add(l, &nl, "Armor", dec_text(P.armor, 1, 1), 0);
    stat_bonus(l, &nl, "Dmg taken", P.dmg_taken, 0);
    stat_share(l, &nl, "Dodge", MINF(1, P.dodge));
    if (P.regen >= 0.005f) { snprintf(b, sizeof b, "%s/s", dec_text(P.regen, 2, 1)); stat_add(l, &nl, "HP regen", b, 0); }
    stat_count(l, &nl, "Max shield", (int)(shield_max() + 0.5f), "");
    stat_count(l, &nl, "Bubbles", P.bubble_max, "");
    stat_share(l, &nl, "Slow aura", P.slow);
    stat_bonus(o, &no, "Speed", P.speed / CFG_PLAYER_SPEED, 0);
    stat_bonus(o, &no, "Pickup", P.pickup_r / CFG_PICKUP_RADIUS, 0);
    stat_share(o, &no, "Luck", P.luck);
    stat_bonus(o, &no, "EXP", P.exp_mult, 0);
    stat_bonus(o, &no, "Meseta", sid() == SID_YELLOWBOZE ? CFG_YELLOWBOZE_MESETA : 1, 0);
    stat_bonus(o, &no, "PB charge", P.pb_rate, 0);
    const int cw = (WIDE_W - PB_W) / 2 - 6 - 8;   // from the screen's edge to the buttons
    gfx_panel(8, PS_Y, cw, PS_H);
    gfx_text_shadow(18, PS_Y + 6, g_classes[s_cfg.cls].name, g_classes[s_cfg.cls].color);
    gfx_text_shadow(8 + cw - 10 - gfx_text_width(g_secids[s_cfg.secid].name), PS_Y + 6, g_secids[s_cfg.secid].name, g_secids[s_cfg.secid].color);
    pause_portrait(16, PS_Y + 27, 88, PS_H - 35);
    int rows = nl > no ? nl : no, p = stat_pitch(rows), c2 = 8 + cw - 10 - PS_CW;
    stat_rows(PS_CX, PS_CW, p, l, nl);
    stat_rows(c2, PS_CW, p, o, no);
    pause_perks(PS_CX, c2 + PS_CW - PS_CX, PS_Y + 28 + rows * p);

    // your attacks, per kind; the last window: techniques, for androids traps
    const int trap = g_classes[s_cfg.cls].android;
    for (int k = 0; k < 3; k++) {
        StatRow *r = k3[k]; int *n = &nk[k], kd = stat_kind(k, s_cfg.cls);
        stat_bonus(r, n, "Damage", stat_dmg(kd), 1);
        stat_bonus(r, n, "Area", P.area_k[kd], 1);
        stat_bonus(r, n, "Cooldown", P.cd_k[kd], 1);
        snprintf(b, sizeof b, "%d%%", pct_of(stat_crit(kd))); stat_add(r, n, "Crit rate", b, pct_of(stat_crit(kd)) == 5);   // (everyone has 5%)
        stat_bonus(r, n, "Knock", stat_knock(kd), 1);
        if (pct_of(P.crit_dmg) != 200) { snprintf(b, sizeof b, "%d%%", pct_of(P.crit_dmg)); stat_add(r, n, "Crit dmg", b, 0); }
        if (k == 1) { stat_count(r, n, "Shots", P.gun_count, "+"); stat_count(r, n, "Pierce", P.gun_pierce, "+"); }
        if (k == 1 || (k == 2 && !trap)) stat_bonus(r, n, "Shot spd", P.proj_k, 0);
        if (k == 2 && !trap) {   // (androids have no techniques)
            stat_count(r, n, "Chain jumps", P.chain_bonus, "+");
            if (sid() == SID_BLUEFULL) stat_add(r, n, "Freeze", "+10%", 0);
        }
        if (*n > most) most = *n;
    }
    p = stat_pitch(most);   // the same in all three: their rows line up
    for (int k = 0; k < 3; k++) {
        int x = WIDE_W - 8 - (3 - k) * PS_AW - (2 - k) * 6;
        gfx_panel(x, PS_Y, PS_AW, PS_H);
        gfx_text_shadow(x + PS_PAD, PS_Y + 6, k == 0 ? "Melee" : k == 1 ? "Gun" : trap ? "Trap" : "Tech", RGB(140, 160, 200));
        stat_rows(x + PS_PAD, PS_AW - 2 * PS_PAD, p, k3[k], nk[k]);
    }
}
#ifndef NXDK
static void pause_text_check(void)   // RS_TEXTCHECK: every row with its widest value, and what the buttons can say
{
    static const struct { const char *n, *v; int w; } t[] = {
        { "Max HP", "8888", PS_CW }, { "Dmg taken", "-88%", PS_CW }, { "HP regen", "8.88/s", PS_CW }, { "Pickup", "+888%", PS_CW },
        { "Damage", "+888%", PS_AW - 2 * PS_PAD }, { "Area", "+888%", PS_AW - 2 * PS_PAD }, { "Cooldown", "-88%", PS_AW - 2 * PS_PAD },
        { "Crit rate", "100%", PS_AW - 2 * PS_PAD }, { "Knock", "+888%", PS_AW - 2 * PS_PAD }, { "Crit dmg", "888%", PS_AW - 2 * PS_PAD },
        { "Shot spd", "+88%", PS_AW - 2 * PS_PAD }, { "Chain jumps", "+8", PS_AW - 2 * PS_PAD } };
    for (int i = 0; i < (int)(sizeof t / sizeof t[0]); i++) {
        int w = gfx_ftext_width(FA_BODY, t[i].n) + 6 + gfx_ftext_width(FA_BODY, t[i].v);
        if (w > t[i].w) printf("OVER %-14s %4d > %4d  %s %s\n", "pause-stat", w, t[i].w, t[i].n, t[i].v);
    }
    static const char *const bt[] = { "Resume", "Recipes", "Options", "Quit run", "End run", "Sure?" };
    for (int i = 0; i < 6; i++) if (gfx_text_width(bt[i]) > PB_W - 20) printf("OVER %-14s %4d > %4d  %s\n", "pause-button", gfx_text_width(bt[i]), PB_W - 20, bt[i]);
}
#endif

// ---- pause menu Equipment window (0.8.3): three columns you can move through, the highlighted item described in
// the Info window beside it. Column 0 = weapon slots, 1 = armor / barrier worn, 2 = units held. Entry ids:
// slot i / GEAR_* / unit number.

static int eq_list(int col, int *out)
{
    int n = 0;
    if (col == 0) for (int i = 0; i < P.nslots; i++) out[n++] = i;
    else if (col == 1) { for (int g = 0; g < 2; g++) if (P.gear[g].id >= 0) out[n++] = g; }
    else for (int u = 0; u < NUM_UNITS; u++) if (P.unit_lv[u]) out[n++] = u;
    return n;
}
// a small filled tag ("NEW!", "UPGRADE") right-aligned at x1
static int draw_tag(int x1, int y, const char *t, u32 bg, u32 fg)
{
    int w = gfx_text_width(t) + 10, x = x1 - w;
    gfx_rect(x, y - 2, w, 19, bg); gfx_frame(x, y - 2, w, 19, ((bg >> 1) & 0x7F7F7F) + 0x707070);
    gfx_add_rect(x + 1, y - 1, w - 2, 8, gfx_col_scale(RGB(255, 255, 255), 40));
    gfx_text(x + 5, y, t, fg);
    return x;
}

// how many rare evolutions / combos the next red box could make
static int evo_count_ready(void)
{
    int rl[MAX_RECIPES];
    return ready_recipes(rl, MAX_RECIPES);
}

// ---- windows over the run (recipes, level up, red box, pause, death, clear): laid out for the 4:3 UI column
// (game_draw turns gfx_ui on around draw_overlays); full-frame dimming goes through gfx_dim
// in-run windows: laid out for the 640 x 480 column, or the 854 x 480 band round it (gfx_ui(2), WIDE_W)
#undef SCREEN_W
#define SCREEN_W UI_W
#undef SCREEN_H
#define SCREEN_H UI_H
// a level-up offer as a recipe part (-1: Monomate / Meseta)
static int choice_part(int c) { return c < NUM_ITEMS ? c : c < NUM_ITEMS + NUM_UNITS ? PART_UNIT + c - NUM_ITEMS : -1; }
// the recipe's other parts are all held this run (the offer would complete the pair)
static int choice_pairs(const Recipe *r, int part, const BookRun *br)
{
    int other = r->a == part ? r->b : r->a;
    return part_held(r, other, br, NULL) > 0;
}
// recipes the offer takes part in, most relevant first (other part held, then seen); total = all of them
static int choice_recipes(int c, const BookRun *br, int *out, int max, int *total)
{
    int part = choice_part(c), n = 0, sc[MAX_RECIPES];
    *total = 0;
    if (part < 0) return 0;
    for (int i = 0; i < g_nrecipes; i++) {
        const Recipe *r = &g_recipes[i];
        if (!recipe_has(r, part) || recipe_done_in_run(r, br) || !recipe_levelup_shown(r)) continue;
        int other = r->a == part ? r->b : r->a;
        if (other < PART_UNIT && !br->allowed[other] && !br->lv[other]) continue;   // the class can't get it
        int v = (part_held(r, other, br, NULL) ? 4 : 0) + (part_seen(other) ? 1 : 0), k = n++;
        while (k > 0 && sc[k - 1] < v) { out[k] = out[k - 1]; sc[k] = sc[k - 1]; k--; }
        out[k] = i; sc[k] = v;
    }
    *total = n;
    return n < max ? n : max;
}

static void draw_overlays(void)
{
    char buf[80];
    if (s_state == ST_LEVELUP) {
        // 0.8.3 layout (the 16:9 band): the offers on the left, the "Evolutions & Combos" window on the right,
        // both centred on the screen's middle line; the action palette is drawn again over the dim (fully readable)
        // with the highlighted offer's cell framed
        gfx_ui(2);
        gfx_dim(RGB(0, 6, 20), 140);
        static BookRun br; fill_bookrun(&br);
        int ch = 74, gap = 6, x = 14, w = 446, tx0 = x + 62, wx = x + w + 10, ww = WIDE_W - 14 - wx;   // ww 370: "Black Hound Cuirass" fits beside its equation
        int stack = s_nchoices * (ch + gap) - gap, y0 = (SCREEN_H - stack) / 2;
        // 0.9.5: title + button bar sit around the taller of the cards and the recipe window, so with only 1-2 offers
        // they stay where they always are (they used to move in with the cards and overlap the window)
        int lu_wh = stack > 32 + 3 * 60 ? stack : 32 + 3 * 68, lu_top = (SCREEN_H - lu_wh) / 2;
        gfx_text_grad(WIDE_W / 2 - gfx_text_width("LEVEL UP") * 3 / 2, lu_top - 50, "LEVEL UP", RGB(255, 250, 210), RGB(240, 170, 50), 3);
        for (int i = 0; i < s_nchoices; i++) {
            int y = y0 + i * (ch + gap), c = s_choices[i];
            gfx_panel(x, y, w, ch);
            ui_hot(x, y, w, ch, i);
            if (i == s_choice_sel) gfx_cursor(x + 6, y + 4, w - 12, ch - 8, s_state_t);
            int cur = -1, max = 0, isnew = 0;
            const char *nm, *kind = NULL; char line2[80]; u32 ncol = COL_TIER_WHITE;
            if (c < NUM_ITEMS) {
                const ItemDef *d = &g_items[c];
                cur = item_lv(c); max = MAX_LV; isnew = cur == 0;
                nm = d->name; ncol = rarity_color(cur + 1, max, 0);
                kind = d->kind == K_TECH ? "Technique" : d->kind == K_TRAP ? "Trap" : d->kind == K_GUN ? "Gun" :
                       d->kind == K_ARMOR ? "Armor" : d->kind == K_BARRIER ? "Barrier" : "Weapon";
                if (isnew) snprintf(line2, sizeof line2, "%s", d->desc); else upgrade_text(c, cur + 1, line2, sizeof line2);
            } else if (c < NUM_ITEMS + NUM_UNITS) {
                const UnitDef *u = &g_units[c - NUM_ITEMS];
                cur = P.unit_lv[c - NUM_ITEMS]; max = u->max; isnew = !cur;
                nm = unit_name_lv(c - NUM_ITEMS, cur + 1, 0); ncol = rarity_color(cur + 1, max, 0); kind = "Unit";
                if (isnew) snprintf(line2, sizeof line2, "%s", u->desc);
                else { char t[72]; scale_text(u->desc, (float)(cur + 1), t, sizeof t); snprintf(line2, sizeof line2, "Total %s", t); }   // 0.9.32
            } else {
                nm = c == CH_MONOMATE ? "Monomate" : XSTR(MESETA_CHOICE) " Meseta";
                if (c == CH_MONOMATE) snprintf(line2, sizeof line2, "Restore %d HP", (int)monomate_heal()); else snprintf(line2, sizeof line2, "Take " XSTR(MESETA_CHOICE) " meseta");
            }
            // the item's palette icon on the left (PSO hex / unit pictogram)
            int ic = c < NUM_ITEMS ? item_icon_lv(c, cur + 1, 0, 1) : c < NUM_ITEMS + NUM_UNITS ? unit_icon_lv(c - NUM_ITEMS, cur + 1, 1) : -1;   // rim = tier of the level offered
            if (ic >= 0) gfx_icon(ic, x + 34, y + ch / 2, 256);
            else { gfx_glow(x + 34, y + ch / 2, 18, c == CH_MONOMATE ? RGB(40, 120, 60) : RGB(120, 100, 30)); gfx_text_center(x + 34, y + ch / 2 - 8, c == CH_MONOMATE ? "+" : "M", RGB(255, 255, 255)); }
            // tag: NEW! for something you don't have, UPGRADE Lv a > b for one you do
            int tx = x + w - 14, lx = tx;
            if (max) {
                if (isnew) lx = draw_tag(tx, y + 9, "NEW!", RGB(150, 110, 10), RGB(255, 245, 190));
                else {
                    char tb[24]; snprintf(tb, sizeof tb, cur + 1 >= max ? "Lv%d > MAX" : "Lv%d > %d", cur, cur + 1);
                    int ux = draw_tag(tx, y + 9, tb, RGB(20, 70, 120), RGB(200, 235, 255));
                    lx = draw_tag(ux - 4, y + 9, "UPGRADE", RGB(20, 110, 70), RGB(200, 255, 220));
                }
            }
            // VS-style badge: this pick pairs with something you hold -> the rare it leads to (or ? if not revealed)
            {   int rr[MAX_RECIPES], tot, part = choice_part(c);
                int nr = choice_recipes(c, &br, rr, 1, &tot);
                if (nr && choice_pairs(&g_recipes[rr[0]], part, &br)) {
                    int bx = lx - 20, by = y + 16;
                    if ((int)(s_state_t * 2) & 1) gfx_glow(bx, by, 16, RGB(90, 30, 20));
                    int bi = recipe_revealed(&g_recipes[rr[0]], part) ? recipe_result_icon(&g_recipes[rr[0]], 0) : -1;
                    if (bi >= 0) gfx_icon(bi, bx, by, 256);
                    else { gfx_rect(bx - 11, by - 9, 22, 18, RGB(16, 22, 38)); gfx_frame(bx - 11, by - 9, 22, 18, RGB(200, 90, 80)); gfx_glyph_center(bx - 11, by - 9, 22, 18, '?', RGB(255, 150, 130)); }
                    lx = bx - 14;
                } }
            // name, then the kind if it still fits left of the tags
            int nmw = gfx_text_width(nm);
            gfx_text_fit(tx0, y + 9, nm, ncol, lx - 8 - tx0);
            if (kind && tx0 + nmw + 8 + gfx_text_width(kind) < lx - 8) gfx_text(tx0 + 8 + nmw, y + 9, kind, RGB(120, 140, 180));
            gfx_text_fit(tx0, y + 31, line2, RGB(215, 225, 240), x + w - 14 - tx0);
            // level pips (own row): filled = levels you have, blinking = the level this choice gives
            for (int k = 0; k < max; k++) {
                int px = tx0 + k * 10, py = y + 55;
                u32 pc = k < cur ? RGB(120, 170, 230) : k == cur ? (((int)(s_state_t * 4) & 1) ? RGB(255, 255, 255) : RGB(255, 220, 120)) : RGB(30, 45, 70);
                gfx_rect(px, py, 8, 8, RGB(5, 10, 25)); gfx_rect(px + 1, py + 1, 6, 6, pc);
            }
        }
        // the highlighted offer's evolutions and combos, as icon equations (A + B = rare), ??? for parts never picked up.
        // Window = the cards' height (3 rows, Left / Right scroll); always shown so nothing jumps while you move the cursor
        {   int c = s_choices[s_choice_sel], part = choice_part(c);
            int rr[MAX_RECIPES], tot, nr = choice_recipes(c, &br, rr, MAX_RECIPES, &tot);
            int wh = stack > 32 + 3 * 60 ? stack : 32 + 3 * 68, erow = (wh - 32) / 3, wy = (SCREEN_H - wh) / 2;   // as tall as the cards (3+ offers)
            gfx_window(wx, wy, ww, wh, "Evolutions & Combos");
            gfx_ui_origin(&s_rpanel[0], &s_rpanel[1]); s_rpanel[0] += wx; s_rpanel[1] += wy; s_rpanel[2] = ww; s_rpanel[3] = wh;
            s_rtotal = nr;
            if (s_rscroll > nr - 3) s_rscroll = nr - 3;
            if (s_rscroll < 0) s_rscroll = 0;
            if (s_rfocus && nr > 3) gfx_select_frame(wx, wy, ww, wh, s_state_t);
            if (nr > 3) {   // only when it scrolls: how many the list holds (= the rows you can scroll through, not every recipe in the game)
                snprintf(buf, sizeof buf, "Total: %d", nr);
                gfx_text(wx + ww - 14 - gfx_text_width(buf), wy + 4, buf, RGB(150, 170, 210));
            }
            if (nr > 3) {   // vertical scrollbar on the right edge: thumb = the 3 shown out of all of them
                int sx = wx + ww - 11, sy = wy + 28, sh = wh - 36, th = MAXF(14, sh * 3 / nr), tp = sy + (sh - th) * s_rscroll / (nr - 3);
                gfx_rect(sx, sy, 4, sh, RGB(10, 20, 40));
                gfx_frame(sx - 1, sy - 1, 6, sh + 2, RGB(30, 50, 86));
                gfx_rect(sx, tp, 4, th, s_rfocus ? RGB(170, 225, 255) : RGB(90, 140, 200));
            }
            if (!nr) {
                int my = wy + wh / 2 - 18;
                gfx_text_center(wx + ww / 2, my, part < 0 ? "Nothing to make" : "No known recipe", RGB(130, 145, 175));
                gfx_ftext_center(FA_BODY, wx + ww / 2, my + 22, part < 0 ? "with this pick." : "uses this item yet.", RGB(110, 125, 155));
            }
            for (int k = 0; k < 3 && s_rscroll + k < nr; k++) {
                const Recipe *r = &g_recipes[rr[s_rscroll + k]];
                int ey = wy + 30 + k * erow, ex = wx + 12, txt = ex + equation_width(1) + 10;
                if (k) gfx_rect(wx + 10, ey - 3, ww - (nr > 3 ? 26 : 20), 1, RGB(40, 66, 110));
                draw_equation(ex, ey + 22, r, part, &br, 1);
                int rev = recipe_revealed(r, part);
                gfx_text_fit(txt, ey + 6, rev ? recipe_result_name(r) : "???", rev ? COL_TIER_RED : RGB(140, 150, 170), wx + ww - 16 - txt);   // (16: clear of the scrollbar)
                if (rev) gfx_tiny(txt, ey + 26, recipe_tag(r), recipe_tag_color(r), 2);
                draw_recipe_needs(ex, ey + 46, r, part, &br, 0);   // no "5/8" here: the pause book shows progress
            }
        }
        gfx_ui(0); draw_palette(s_choices[s_choice_sel]); gfx_ui(2);   // (part of the HUD: in the frame's corner)
        // only the options the MAG has unlocked
        if (s_rfocus) snprintf(buf, sizeof buf, "Up/Down:Scroll|Left:Back to the offers");
        else {   int n = snprintf(buf, sizeof buf, "A:Take");
            if (s_rtotal > 3) n += snprintf(buf + n, sizeof buf - n, "|Right:More recipes");
            if (P.can_reroll) n += snprintf(buf + n, sizeof buf - n, "|Y:%sReroll (%d)", reroll_ok() ? "" : "~", P.rerolls);
            if (P.can_banish) n += snprintf(buf + n, sizeof buf - n, "|X:%sBanish (%d)", banish_ok(s_choices[s_choice_sel]) ? "" : "~", P.banishes);
            if (P.can_skip) snprintf(buf + n, sizeof buf - n, "|B:Skip (+" XSTR(MESETA_SKIP) " Meseta)"); }
        gfx_prompts(WIDE_W / 2, lu_top + lu_wh + 10, buf);   // centred on the screen, under the cards / window (0.9.5: never moves up)
        gfx_ui(1);
    } else if (s_state == ST_REDBOX && s_rb_choose) {
        // choose what the red box makes: a ready evolution / combo, 1-3 random levels, or Skip
        gfx_dim(RGB(40, 0, 0), 110);
        static BookRun br; fill_bookrun(&br);
        // the option cards are centred on screen (window header + RARE! sit above them)
        int notes = rbo_notes();   // 0.9.32: a recipe's second line under its text: taller cards
        int vis = rbo_vis(), nv = s_nrbo < vis ? s_nrbo : vis, more = s_nrbo > vis;   // cards in view
        int ch = notes ? 72 : 58, x = 20, w = 600, h = 70 + nv * (ch + 6) + 4, y = (SCREEN_H - (nv * (ch + 6) - 6)) / 2 - 66;
        gfx_window(x, y, w, h, "Rare item");
        gfx_text_grad(SCREEN_W / 2 - gfx_text_width("RARE!"), y + 30, "RARE!", RGB(255, 220, 210), RGB(240, 50, 40), 2);
        if (more) {   // scrollbar on the right edge + how many there are
            int sx = x + w - 11, sy = y + 66, sh = nv * (ch + 6) - 6, th = MAXF(14, sh * vis / s_nrbo), tp = sy + (sh - th) * s_rbo_top / (s_nrbo - vis);
            gfx_rect(sx, sy, 4, sh, RGB(10, 20, 40)); gfx_frame(sx - 1, sy - 1, 6, sh + 2, RGB(30, 50, 86)); gfx_rect(sx, tp, 4, th, RGB(170, 225, 255));
            char nb[24]; snprintf(nb, sizeof nb, "%d / %d", s_rbo_sel + 1, s_nrbo); gfx_text(x + w - 14 - gfx_text_width(nb), y + 40, nb, RGB(150, 170, 210));
        }
        for (int i = s_rbo_top; i < s_rbo_top + nv && i < s_nrbo; i++) {
            const RbOpt *o = &s_rbo[i];
            int cy = y + 66 + (i - s_rbo_top) * (ch + 6), cx = x + 12, cw = w - 24 - (more ? 6 : 0), lx = cx + 14, tx = lx + equation_width(1) + 16;
            gfx_panel(cx, cy, cw, ch);
            ui_hot(cx, cy, cw, ch, i);
            if (i == s_rbo_sel) gfx_cursor(cx + 6, cy + 4, cw - 12, ch - 8, s_state_t);
            const char *nm = "", *tag = NULL; char l2[96]; u32 nc = COL_TIER_RED, tbg = 0; l2[0] = 0;
            const Recipe *r = NULL;
            if (o->kind == RBO_RECIPE) {
                r = &g_recipes[o->idx]; nm = recipe_result_name(r); tag = recipe_tag(r);
                tbg = gfx_col_scale(recipe_tag_color(r), 120);
                snprintf(l2, sizeof l2, "%s", recipe_desc(r));
            } else if (o->kind == RBO_LEVELS) {
                int room = redbox_level_room();   // fewer than 3 levels left to give: say so
                const char *big = room == 1 ? "+1" : room == 2 ? "+1-2" : "+1-3";
                nm = room == 1 ? "1 item level" : room == 2 ? "1-2 random levels" : "1-3 random levels";
                nc = COL_TIER_GREEN; tag = "LEVELS"; tbg = RGB(20, 110, 70);
                snprintf(l2, sizeof l2, room == 1 ? "To the item with room left" : "Spread over items you hold");
                gfx_text_big(lx + equation_width(1) / 2 - gfx_text_width(big), cy + ch / 2 - 13, big, RGB(150, 255, 170), 2);
            } else {
                nm = "Skip"; nc = RGB(220, 225, 235);
                snprintf(l2, sizeof l2, "+" XSTR(MESETA_SKIP) " Meseta");
                gfx_text_big(lx + equation_width(1) / 2 - gfx_text_width("+" XSTR(MESETA_SKIP)), cy + ch / 2 - 13, "+" XSTR(MESETA_SKIP), RGB(255, 220, 120), 2);
            }
            if (r) draw_equation(lx, cy + ch / 2, r, -1, &br, 1);
            gfx_text_shadow(tx, cy + 9, nm, nc);
            if (tag) draw_tag(cx + cw - 12, cy + 9, tag, tbg, RGB(255, 245, 220));
            {   int aw = cx + cw - 12 - tx;   // 0.9.5: too wide for the big font (fused unit totals): the body font, never squeezed
                if (gfx_text_width(l2) > aw && gfx_ftext_width(FA_BODY, l2) <= aw) gfx_ftext(FA_BODY, tx, cy + 32, l2, RGB(230, 225, 215));
                else gfx_text_fit(tx, cy + 30, l2, RGB(230, 225, 215), aw); }
            if (r && recipe_note(r)) {
                int perk = r->type == RC_UCOMBO;   // 0.9.5: a Heavenly's perk is now its top line, its totals the grey note
                const char *nt = recipe_note(r); int nw = cx + cw - 12 - tx;
                if (gfx_ftext_width(FA_BODY, nt) <= nw) gfx_ftext(FA_BODY, tx, cy + 50, nt, perk ? COL_TIER_RED : RGB(175, 168, 180));
                else gfx_text_fit(tx, cy + 48, nt, perk ? COL_TIER_RED : RGB(175, 168, 180), nw);   // too wide for the body font: condensed
            }
        }
        if (s_state_t > 0.4f) gfx_prompts(SCREEN_W / 2, y + h + 8, P.can_skip ? "A:Choose|B:Skip (+" XSTR(MESETA_SKIP) " Meseta)" : "A:Choose");
    } else if (s_state == ST_REDBOX) {
        // what the rare box gave, each with what it does
        gfx_dim(RGB(40, 0, 0), 110);
        int big = s_redbox[0].kind == RB_RECIPE, off = big && s_eq_offer >= 0, sp = off && s_eq_offer < 1000 ? 100 : 0;   // sp: room for the spinning weapon
        int note = off ? 20 : 0;   // the "(You can still equip this later ...)" line under the question
        int x = 70, w = 500, row = 62, top = 10, h = 104 + top + row * s_redbox_lines + (big ? 18 : 0) + sp + note;   // top: gap above RARE! = the gap under it
        int y = (SCREEN_H - h) / 2;
        gfx_window(x, y, w, h, "Rare item");
        gfx_text_grad(SCREEN_W / 2 - gfx_text_width("RARE!"), y + 24 + top, "RARE!", RGB(255, 220, 210), RGB(240, 50, 40), 2);   // centred (scale 2)
        if (sp) {   // the weapon turning (ws_<key>_<frame>): the box all 16 frames cover together sits centred on the glow,
                    // so the turn stays in the middle (frame 0's box alone put wide/leaning frames off centre)
            static int s_ws_key = -1, s_ws_l, s_ws_t, s_ws_r, s_ws_b;
            char wn[24];
            if (s_ws_key != s_eq_offer) {
                s_ws_key = s_eq_offer; s_ws_l = s_ws_t = 1 << 20; s_ws_r = s_ws_b = -(1 << 20);
                for (int f = 0; f < 16; f++) {
                    int w0, h0, ax0, ay0; snprintf(wn, sizeof wn, "ws_%s_%d", k_look_key[s_eq_offer], f);
                    int id0 = gfx_sprite_id(wn);
                    if (id0 < 0 || !gfx_sprite_size(id0, &w0, &h0) || !gfx_sprite_anchor(id0, &ax0, &ay0)) continue;
                    if (-ax0 < s_ws_l) s_ws_l = -ax0;
                    if (-ay0 < s_ws_t) s_ws_t = -ay0;   // box relative to the anchor
                    if (w0 - ax0 > s_ws_r) s_ws_r = w0 - ax0;
                    if (h0 - ay0 > s_ws_b) s_ws_b = h0 - ay0;
                }
            }
            int wf = (int)(s_state_t * 10) % 16;
#ifndef NXDK
            if (getenv("RS_WSFRAME")) wf = atoi(getenv("RS_WSFRAME"));   // PC screenshots: hold one spin frame (16+ = none)
#endif
            snprintf(wn, sizeof wn, "ws_%s_%d", k_look_key[s_eq_offer], wf);
            int id = gfx_sprite_id(wn);
            int cx = SCREEN_W / 2, cy = y + 62 + top + sp / 2 - 6;
            gfx_glow(cx, cy, 52, RGB(70, 30, 25));
            if (id >= 0 && wf < 16 && s_ws_r > s_ws_l)
                gfx_sprite(id, cx - (s_ws_l + s_ws_r) / 2, cy - (s_ws_t + s_ws_b) / 2, SPR_NORMAL);
        }
        for (int i = 0; i < s_redbox_lines; i++) {
            const RedboxLine *l = &s_redbox[i];
            int ly = y + 62 + top + sp + i * row, lx = x + 66, rx = x + w - 20;
            char a[80], b[80], c3[80], gtag[16]; a[0] = b[0] = c3[0] = 0; u32 col = COL_TIER_WHITE; const char *tag = NULL; u32 tbg = 0;
            switch (l->kind) {
            case RB_RECIPE: {
                const Recipe *r = &g_recipes[l->id]; const char *note = recipe_note(r);
                if (r->type == RC_EVO) snprintf(a, sizeof a, "%s  (was %s)", recipe_result_name(r), g_items[r->a].name);
                else snprintf(a, sizeof a, "%s", recipe_result_name(r));
                col = COL_TIER_RED; tag = recipe_tag(r); tbg = gfx_col_scale(recipe_tag_color(r), 120);
                snprintf(b, sizeof b, "%s", recipe_desc(r));
                if (note) snprintf(c3, sizeof c3, "%s", note);
                break; }
            case RB_ITEM: {
                const ItemDef *d = &g_items[l->id];
                snprintf(a, sizeof a, "%s  Lv%d > %d", d->name, l->lv, l->lv + l->gain); col = rarity_color(l->lv + l->gain, MAX_LV, 0);
                snprintf(gtag, sizeof gtag, "+%d LEVEL%s", l->gain, l->gain > 1 ? "S" : ""); tag = gtag; tbg = RGB(20, 110, 70);
                upgrade_text(l->id, l->lv + l->gain, b, sizeof b);
                break; }
            case RB_UNIT: {
                const UnitDef *u = &g_units[l->id];
                snprintf(a, sizeof a, "%s  Lv%d > %d", unit_name_lv(l->id, l->lv + l->gain, 0), l->lv, l->lv + l->gain); col = rarity_color(l->lv + l->gain, u->max, 0);
                snprintf(gtag, sizeof gtag, "+%d LEVEL%s", l->gain, l->gain > 1 ? "S" : ""); tag = gtag; tbg = RGB(20, 110, 70);
                { char t[72]; scale_text(u->desc, (float)(l->lv + l->gain), t, sizeof t); snprintf(b, sizeof b, "Total %s", t); }   // 0.9.32
                break; }
            default:
                snprintf(a, sizeof a, "%s", l->id == CH_MONOMATE ? "Monomate" : XSTR(MESETA_CHOICE) " Meseta");
                if (l->id == CH_MONOMATE) snprintf(b, sizeof b, "Restored %d HP", (int)monomate_heal()); else snprintf(b, sizeof b, "Added to your meseta");
            }
            int ic = l->kind == RB_RECIPE ? recipe_result_icon(&g_recipes[l->id], 1) : l->kind == RB_ITEM ? item_icon_lv(l->id, l->lv + l->gain, 0, 1) : l->kind == RB_UNIT ? unit_icon_lv(l->id, l->lv + l->gain, 1) : -1;
            if (ic >= 0) gfx_icon(ic, x + 40, ly + 24, 256);
            gfx_text_shadow(lx, ly, a, col);
            if (tag) draw_tag(rx, ly, tag, tbg, RGB(255, 245, 220));
            if (gfx_text_width(b) > rx - lx && gfx_ftext_width(FA_BODY, b) <= rx - lx) gfx_ftext(FA_BODY, lx, ly + 22, b, RGB(230, 225, 215));   // 0.9.5: body font, not squeezed
            else gfx_text_fit(lx, ly + 20, b, RGB(230, 225, 215), rx - lx);
            if (c3[0]) gfx_text_fit(lx, ly + 38, c3, RGB(200, 170, 160), rx - lx);
        }
        if (off) {
            gfx_text_center(SCREEN_W / 2, y + h - 26 - note, s_eq_offer >= 1000 ? "Equip this barrier now?" : "Equip this weapon now?", RGB(255, 235, 200));
            const char *nt = "(You can still equip this later in the Recipe Book.)";   // smaller, faded
            gfx_ftext_ex(FA_BODY, SCREEN_W / 2 - gfx_ftext_width(FA_BODY, nt) / 2, y + h - 24, nt, RGB(225, 215, 200), 150, 1);
        }
        else gfx_text_center(SCREEN_W / 2, y + h - 26, s_redbox[0].kind == RB_RECIPE ? "A rare recipe, made" :
                        s_redbox_pending ? "You feel stronger..." : "Everything is maxed out", RGB(170, 150, 150));
        if (s_state_t > 0.4f) {
            if (s_redbox_pending) { if (P.can_rbreroll) snprintf(buf, sizeof buf, "A:Take|Y:%sReroll (%d)", P.rb_rerolls > 0 ? "" : "~", P.rb_rerolls); else snprintf(buf, sizeof buf, "A:Take"); gfx_prompts(SCREEN_W / 2, y + h + 8, buf); }
            else gfx_prompts(SCREEN_W / 2, y + h + 8, off ? "A:Yes|B:No" : "A:OK");
        }
    } else if (s_state == ST_PAUSE && s_pause_recipes) {
        gfx_dim(RGB(0, 6, 20), 215);
        book_draw(2, 22, 636, 420, s_state_t);
        {   int o = book_offer();
            gfx_prompts(SCREEN_W / 2, 452, o < 0 ? "B:Back" : offer_worn(o) ? "B:Back (equipped)" : o >= 1000 ? "A:Equip barrier|B:Back" : "A:Equip weapon|B:Back"); }
    } else if (s_state == ST_PAUSE) {
        gfx_dim(RGB(0, 6, 20), 215);
        gfx_text_grad(SCREEN_W / 2 - gfx_text_width("PAUSED") * 3 / 2, 12, "PAUSED", RGB(255, 255, 255), RGB(130, 190, 255), 3);
        snprintf(buf, sizeof buf, "%02d:%02d   Lv %d   %d kill%s   %u Meseta", (int)s_time / 60, (int)s_time % 60, P.level, s_kills, s_kills == 1 ? "" : "s", (unsigned)s_meseta);
        gfx_text_center(SCREEN_W / 2, 62, buf, RGB(200, 210, 230));
        if (s_pause_opts) {   // the Options page (same as the hub's)
            options_draw(86, s_opt_sel, s_state_t, 0);
            snprintf(buf, sizeof buf, "%d fps", (int)s_pause_fps);
            gfx_text(SCREEN_W - 8 - gfx_text_width(buf), SCREEN_H - 18, buf, RGB(80, 90, 110));
            return;
        }

        // buttons: a slim column in the middle, as tall as the stat windows beside it. Recipes is red when a red box could make one
        static const char *lbl[4] = { "Resume", "Recipes", "Options", "Quit run" };
        for (int i = 0; i < 4; i++) {
            int w = PB_W, h = 34, x = (SCREEN_W - w) / 2, y = PS_Y + i * 42, sel = i == s_pause_sel;
            gfx_panel(x, y, w, h);
            ui_hot(x, y, w, h, i);
            if (sel) gfx_cursor(x + 6, y + 4, w - 12, h - 8, s_state_t);
            const char *t = i == 3 && s_quit_confirm ? "Sure?" : i == 3 && s_boss_beaten ? "End run" : lbl[i];
            u32 tc = i == 3 ? (s_quit_confirm ? RGB(255, 120, 100) : sel ? RGB(255, 150, 130) : RGB(200, 130, 120)) :
                     i == 1 && evo_count_ready() > 0 ? COL_TIER_RED : sel ? RGB(255, 255, 255) : RGB(170, 180, 200);
            gfx_text_shadow(x + (w - gfx_text_width(t)) / 2, y + 9, t, tc);
        }
        // stat sheet beside the buttons, on the full 16:9 width: you on the left, your attacks per kind on the right
        gfx_ui(2);
        pause_stats();
        // Equipment (full 16:9 width, so the longest names fit unsqueezed beside their icons): weapons | armor + barrier |
        // units, each row an icon cell (level pips on it, as on the HUD) + the name, selectable; Info (right): what the
        // highlighted item does at its level / form. The columns leave room for the cursor's arrow (it reaches 13 px to the left of the
        // icon) after the longest name of the column before; RS_TEXTCHECK measures them all
        gfx_ui(2);
        {   int ex = 8, ey = 252, ew = 644, eh = 196, ix = ex + ew + 6, iw = WIDE_W - 8 - ix;
            static const int cx[EQ_COLS] = { 25, 227, 447 }, cw[EQ_COLS] = { 186, 204, 196 };
            gfx_window(ex, ey, ew, eh, "Equipment");
            gfx_text_shadow(cx[0], ey + 27, "Weapons", RGB(140, 160, 200));
            gfx_text_shadow(cx[1], ey + 27, "Armor / Barrier", RGB(140, 160, 200));
            snprintf(buf, sizeof buf, "Units %d/%d", P.nunits, MAX_UNITS);
            gfx_text_shadow(cx[2], ey + 27, buf, RGB(140, 160, 200));
            int el[NUM_UNITS], sel_kind = -1, sel_id = -1;   // sel_kind: the column of the highlighted entry
            for (int col = 0; col < EQ_COLS; col++) {
                int n = eq_list(col, el);
                if (!n) gfx_text(cx[col], ey + 52, col == 0 ? "none" : col == 1 ? "(none worn)" : "none yet", RGB(90, 100, 120));
                for (int r = 0; r < n; r++) {
                    int y = ey + 46 + r * 24, on = s_pause_sel == 4 && col == s_eq_col && r == s_eq_row;
                    ui_hot(cx[col] - 8, y, cw[col] + 8, 24, 20 + col * 32 + r);
                    if (on) { gfx_cursor(cx[col] - 4, y, cw[col] + 4, 24, s_state_t); sel_kind = col; sel_id = el[r]; }
                    u32 tc; int ic, lv, lvmax, red, cwid = col < 2 ? 30 : 24;
                    if (col < 2) {
                        const Slot *sl = col == 0 ? &P.slots[el[r]] : &P.gear[el[r]];
                        snprintf(buf, sizeof buf, "%s", item_slot_name(sl->id, sl->evo)); tc = rarity_color(sl->lv, MAX_LV, sl->evo);
                        ic = item_icon_lv(sl->id, sl->lv, sl->evo, 0); lv = sl->lv; lvmax = MAX_LV; red = sl->evo || item_is_combo(sl->id);
                    } else {
                        int u = el[r] < 0 ? 0 : el[r];   // (el is never negative; keeps -Warray-bounds quiet)
                        snprintf(buf, sizeof buf, "%s", unit_name_lv(u, P.unit_lv[u], P.unit_evo[u])); tc = rarity_color(P.unit_lv[u], g_units[u].max, P.unit_evo[u]);
                        ic = P.unit_evo[u] || unit_is_fused(u) ? unit_icon_tier(u, 3, 0) : unit_icon_lv(u, P.unit_lv[u], 0); lv = P.unit_lv[u]; lvmax = g_units[u].max; red = P.unit_evo[u] || unit_is_fused(u);
                    }
                    // the icon cell: dark box, tier-coloured rim, level pips along its bottom (gold at max, red when evolved)
                    int bx = cx[col], by = y + 1;
                    gfx_rect(bx, by, cwid, 23, RGB(6, 16, 36));
                    gfx_rect_blend(bx + 1, by + 1, cwid - 2, 11, RGB(30, 70, 130), 120);
                    gfx_frame(bx, by, cwid, 23, tc);
                    if (ic >= 0) gfx_icon(ic, bx + cwid / 2, by + 10, 256);
                    for (int k = 0; k < lv; k++) gfx_rect(bx + 2 + k * 3, by + 19, 2, 2, red ? COL_TIER_RED : lv >= lvmax ? RGB(255, 220, 90) : RGB(170, 220, 255));
                    gfx_text_fit(bx + cwid + 5, y + 6, buf, tc, cw[col] - cwid - 5);
                }
            }
            // Info
            gfx_window(ix, ey, iw, eh, "Info");
            int tx = ix + 10, tw = iw - 20, ty = ey + 28;
            if (sel_kind < 0) {
                wrap_text_f(FA_BODY, tx, ty + 4, tw, 15, "Move down into Equipment to see what each item does.", RGB(130, 145, 175), 6);
            } else if (sel_kind < 2) {
                const Slot *sl = sel_kind == 0 ? &P.slots[sel_id] : &P.gear[sel_id];
                const ItemDef *d = &g_items[sl->id];
                int e2 = sl->evo > 1 ? evo2_of(sl->id) : -1, combo = item_is_combo(sl->id);
                gfx_text_fit(tx, ty, item_slot_name(sl->id, sl->evo), rarity_color(sl->lv, MAX_LV, sl->evo), tw);
                const char *kn = d->kind == K_TECH ? "Technique" : d->kind == K_TRAP ? "Trap" : d->kind == K_GUN ? "Gun" :
                                 d->kind == K_ARMOR ? (item_is_set(sl->id) ? "Gear set" : "Armor") : d->kind == K_BARRIER ? "Barrier" : "Weapon";
                snprintf(buf, sizeof buf, "Lv%d/%d %s%s", sl->lv, MAX_LV, kn, combo ? " combo" : e2 >= 0 ? " EVO II" : sl->evo ? " evolved" : "");
                gfx_ftext(FA_BODY, tx, ty + 18, buf, RGB(150, 170, 205));
                // what it does: the form's own text; gear = its per-level effect at this level, + the evolved extra
                const char *ds = e2 >= 0 ? g_evo2[e2].desc : sl->evo && !combo && !is_gear(sl->id) ? d->evo_desc : d->desc;
                int evo_lv = is_gear(sl->id) && sl->evo && !combo && strstr(d->evo_desc, "per level");   // 0.9.32: "+5% ... per level" = the evolved effect itself
                char sc[96]; scale_text(evo_lv ? d->evo_desc : ds, is_gear(sl->id) && !combo ? (float)sl->lv : 1, sc, sizeof sc);
                int rows = wrap_text_f(FA_BODY, tx, ty + 36, tw, 14, sc, evo_lv ? COL_TIER_RED : RGB(220, 228, 242), 6);
                if (is_gear(sl->id) && sl->evo && !combo && !evo_lv) rows += wrap_text_f(FA_BODY, tx, ty + 36 + rows * 14, tw, 14, d->evo_desc, COL_TIER_RED, 2);
                int sy = ty + 40 + rows * 14;
                if (is_gear(sl->id)) {
                    float a = d->dfp + sl->lv * (d->kind == K_ARMOR ? ARMOR_DFP_LV : BARRIER_DFP_LV);
                    if (item_is_set(sl->id)) a = s_setpart[0].id >= 0 ? g_items[s_setpart[0].id].dfp + s_setpart[0].lv * ARMOR_DFP_LV + g_items[s_setpart[1].id].dfp + s_setpart[1].lv * BARRIER_DFP_LV : a;
                    snprintf(buf, sizeof buf, "Armor +%s", dec_text(a, 1, 0)); gfx_ftext(FA_BODY, tx, sy, buf, RGB(170, 220, 255));
                } else {
                    float dm = wdmg(sl), cd = wcd(sl);
                    if (dm > 0 && sl->id != I_RESTA) { snprintf(buf, sizeof buf, "Damage %d", (int)(dm + 0.5f)); gfx_ftext(FA_BODY, tx, sy, buf, RGB(255, 210, 150)); sy += 14; }
                    if (sy < ey + eh - 14) { snprintf(buf, sizeof buf, "Every %s s", dec_text(cd, 2, 0)); gfx_ftext(FA_BODY, tx, sy, buf, RGB(170, 220, 255)); }
                }
            } else {
                int u = sel_id; const UnitDef *ud = &g_units[u];
                gfx_text_fit(tx, ty, unit_name_lv(u, P.unit_lv[u], P.unit_evo[u]), rarity_color(P.unit_lv[u], ud->max, P.unit_evo[u]), tw);
                if (unit_is_fused(u)) snprintf(buf, sizeof buf, "Fused unit");
                else snprintf(buf, sizeof buf, P.unit_evo[u] ? "Lv%d/%d Heavenly" : "Lv%d/%d Unit", P.unit_lv[u], ud->max);
                gfx_ftext(FA_BODY, tx, ty + 18, buf, RGB(150, 170, 205));
                char t1[96], t2[96]; int sy = ty + 36;
                if (unit_is_fused(u)) {   // each part at its strength in the fusion (lead x1.10, other in full), then both perks
                    unit_heav_stats(u, t1, sizeof t1);
                    sy += 14 * wrap_text_f(FA_BODY, tx, sy, tw, 14, t1, RGB(220, 228, 242), 3) + 2;
                    if (sy < ey + eh - 14) sy += 14 * wrap_text_f(FA_BODY, tx, sy, tw, 14, g_units[ud->lead].heav, COL_TIER_RED, (ey + eh - 4 - sy) / 14);
                    if (sy < ey + eh - 14) wrap_text_f(FA_BODY, tx, sy, tw, 14, g_units[ud->other].heav, COL_TIER_RED, (ey + eh - 4 - sy) / 14);
                    (void)t2;
                } else {
                    scale_text(ud->desc, ulv(u), t1, sizeof t1);
                    sy += 14 * wrap_text_f(FA_BODY, tx, sy, tw, 14, t1, RGB(220, 228, 242), 3) + 2;
                    if (P.unit_evo[u] && ud->heav && sy < ey + eh - 14) wrap_text_f(FA_BODY, tx, sy, tw, 14, ud->heav, COL_TIER_RED, (ey + eh - 4 - sy) / 14);
                }
            }
        }
        gfx_ui(1);
        gfx_prompts(SCREEN_W / 2, 456, s_pause_sel == 4 ? "Up/Down:Move|B:Resume" : "A:Select|B:Resume");
        snprintf(buf, sizeof buf, "%d fps", (int)s_pause_fps);
        gfx_text(SCREEN_W - 8 - gfx_text_width(buf), SCREEN_H - 18, buf, RGB(80, 90, 110));
    } else if (s_state == ST_DEAD) {
        gfx_dim(RGB(60, 0, 0), (int)MINF(160, s_state_t * 100));
        gfx_text_grad(SCREEN_W / 2 - gfx_text_width("YOU DIED") * 3 / 2, 190, "YOU DIED", RGB(255, 200, 190), RGB(200, 30, 30), 3);
        if (s_state_t > 0.8f) {   // what killed you, fading in under the title
            char why[96]; death_text(why, sizeof why);
            int a = (int)MINF(256, (s_state_t - 0.8f) * 300);
            gfx_text_center(SCREEN_W / 2, 236, why, gfx_col_scale(RGB(255, 215, 205), a));
        }
        if (s_state_t > 2.5f) gfx_prompts(SCREEN_W / 2, 272, "A:Continue");
    } else if (s_state == ST_RUN && s_clear_banner > 0) {
        float a = MINF(1, s_clear_banner), k = MINF(1, (5.0f - s_clear_banner) * 3);
        gfx_glow_ex(SCREEN_W / 2, 214, 240, 60, gfx_col_scale(RGB(120, 90, 20), (int)(256 * a * k)));
        { const char *ct = s_fz_room ? "DARK FALZ DEFEATED" : "AREA CLEAR";
          gfx_text_grad(SCREEN_W / 2 - gfx_text_width(ct) * 3 / 2, 190, ct, RGB(255, 255, 220), RGB(240, 170, 40), 3); }
        gfx_text_center(SCREEN_W / 2, 250, "Step into the portal to keep going (Endless)", RGB(255, 200, 180));
        gfx_text_center(SCREEN_W / 2, 270, key_name('S') ? "or Esc > End run to finish" : "or START > End run to finish", RGB(200, 190, 180));
    } else if (s_state == ST_CLEAR) {
        const char *ct = s_fz_room ? "DARK FALZ DEFEATED" : "AREA CLEAR";
        gfx_glow_ex(SCREEN_W / 2, 214, 240, 60, gfx_col_scale(RGB(120, 90, 20), (int)MINF(256, s_state_t * 200)));
        gfx_text_grad(SCREEN_W / 2 - gfx_text_width(ct) * 3 / 2, 190, ct, RGB(255, 255, 220), RGB(240, 170, 40), 3);
        if (s_state_t > 3) gfx_prompts(SCREEN_W / 2, 260, "A:Continue");
    }
}

// arrows toward the red boxes and the boss when they are off screen or hidden under a HUD panel
#undef SCREEN_W
#define SCREEN_W FRAME_W
#undef SCREEN_H
#define SCREEN_H FRAME_H
enum { ARROW_PLAIN, ARROW_HEAL, ARROW_ALERT };
static void edge_arrow(float wx, float wy, u32 col, int badge)
{
    int sx = (int)wx - s_cam_x, sy = (int)wy - s_cam_y;
    int on = sx >= 0 && sy >= 0 && sx < SCREEN_W && sy < SCREEN_H;
    if (on && !hud_covers(sx, sy - 8)) return;
    float dx = sx - SCREEN_W / 2.0f, dy = sy - SCREEN_H / 2.0f, l = sqrtf(dx * dx + dy * dy) + 0.01f;
    float ux = dx / l, uy = dy / l;
    // at the screen edge (or at the object), then back toward the centre until clear of the HUD panels
    float q = on ? l : MINF((SCREEN_W / 2 - 24) / (fabsf(ux) + 1e-3f), (SCREEN_H / 2 - 24) / (fabsf(uy) + 1e-3f));
    if (hud_covers(SCREEN_W / 2 + (int)(ux * q), SCREEN_H / 2 + (int)(uy * q))) {
        while (q > 0 && hud_covers(SCREEN_W / 2 + (int)(ux * q), SCREEN_H / 2 + (int)(uy * q))) q -= 4;
        q -= 12; if (q < 0) q = 0;
    }
    int ax = SCREEN_W / 2 + (int)(ux * q), ay = SCREEN_H / 2 + (int)(uy * q);
    int pulse = (int)(fabsf(sinf(s_anim * 6)) * 3);
    // an arrowhead pointing outward: longer than wide with a notched back, so its direction reads at any angle; dark rim
    for (int o = 1; o >= 0; o--) {
        float t = 11 + pulse + o * 4, b = 8 + o * 2, w = 6.5f + o * 3, n = 4 + o * 2; u32 c = o ? RGB(0, 0, 0) : col;
        float tx = ax + ux * t, ty = ay + uy * t, bx = ax - ux * b, by = ay - uy * b, nx = ax - ux * n, ny = ay - uy * n;
        gfx_tri(tx, ty, nx, ny, bx - uy * w, by + ux * w, c); gfx_tri(tx, ty, nx, ny, bx + uy * w, by - ux * w, c);
    }
    if (badge == ARROW_HEAL) {   // monomate: a medical cross badge behind the arrow (a green Section ID telepipe arrow has none)
        int bx = ax - (int)(ux * 19), by = ay - (int)(uy * 19);
        gfx_rect(bx - 7, by - 7, 15, 15, RGB(10, 40, 20));
        gfx_frame(bx - 7, by - 7, 15, 15, col);
        gfx_rect(bx - 1, by - 5, 3, 11, RGB(255, 255, 255));
        gfx_rect(bx - 5, by - 1, 11, 3, RGB(255, 255, 255));
    }
    if (badge == ARROW_ALERT) {   // Dubswitch: a warning sign's "!" behind the arrow
        int bx = ax - (int)(ux * 19), by = ay - (int)(uy * 19);
        gfx_rect(bx - 7, by - 7, 15, 15, RGB(50, 34, 0));
        gfx_frame(bx - 7, by - 7, 15, 15, col);
        gfx_rect(bx - 1, by - 5, 3, 7, RGB(255, 255, 255));
        gfx_rect(bx - 1, by + 3, 3, 3, RGB(255, 255, 255));
    }
}
static void draw_edge_arrows(void)
{
    for (int i = -2; i < MAX_PICKUPS; i++) {
        float wx, wy; u32 col; int badge = 0;
        if (i == -2) {
            if (!s_portal) continue;
            wx = s_portal_x; wy = s_portal_y; col = RGB(255, 60, 50);
        } else if (i < 0) {
            if (s_boss_idx < 0 || !s_en[s_boss_idx].alive) continue;
            wx = s_en[s_boss_idx].x; wy = s_en[s_boss_idx].y; col = RGB(255, 140, 40);
        } else {
            if (!s_pk[i].alive) continue;
            if (s_pk[i].type == PK_TELEPIPE) {   // telepipes stay where they dropped: point at the ones close by
                if (dist2(s_pk[i].x, s_pk[i].y, P.x, P.y) > 900 * 900) continue;
                col = pipe_color();
            } else if (s_pk[i].type == PK_MONOMATE || s_pk[i].type == PK_TRIMATE) {   // heals: green, same range as telepipes
                if (dist2(s_pk[i].x, s_pk[i].y, P.x, P.y) > 900 * 900) continue;
                col = RGB(60, 235, 90); badge = ARROW_HEAL;
            } else if (s_pk[i].type == PK_REDBOX) col = RGB(255, 50, 50);
            else if (s_pk[i].type == PK_CELL) col = RGB(90, 220, 255);   // MAG cell
            else continue;
            wx = s_pk[i].x; wy = s_pk[i].y;
        }
        edge_arrow(wx, wy, col, badge);
    }
    // the Mine's Dubswitches keep restarting fallen Dubchics: point at the nearest few (user 2026-12-24)
    int seen[CFG_DUBSWITCH_ARROWS], ns = 0;
    for (; ns < CFG_DUBSWITCH_ARROWS; ns++) {
        int best = -1; float bd = 1e18f;
        for (int k = 0; k < MAX_ENEMIES; k++) {
            if (!s_en[k].alive || s_en[k].type != E_DUBSWITCH) continue;
            int dup = 0; for (int q = 0; q < ns; q++) dup |= seen[q] == k;
            float d = dist2(s_en[k].x, s_en[k].y, P.x, P.y); if (!dup && d < bd) { bd = d; best = k; }
        }
        if (best < 0) break;
        seen[ns] = best;
        edge_arrow(s_en[best].x, s_en[best].y, RGB(255, 205, 60), ARROW_ALERT);
    }
}

// PSO's Forest boss warp (TObjWarpBoss, bm_obj_warpboss.bml; user 2026-12-09): the floor slab (warp_base, under
// the sprites) and the frame floating over it (warp_top rim + warp_roof plate, over everything; the roof fades while the
// player is under it), both rendered from PSO's model at
// PORTAL_SCALE px per unit (tools/sprites.js WARP_SCALE). Between them red laser rings in the slab's chamfered-square
// shape rise from the floor and fade near the frame, like PSO's animated beam (fs_obj_warp_dai_beam): the back half of
// each ring is drawn under the sprites (layer 0), the front half over them (layer 1). The exit portal looks the same.
#define PORTAL_SCALE 2.8f
#define PORTAL_RING 22.0f    // ring half size, model units
#define PORTAL_RISE 34.0f    // rings fade out this high (the frame sits at 38)
static int s_spr_warp[3] = { -2, -2, -2 };
static void portal_ring(int sx, int sy, float h, u32 c, float w, int front)
{
    // chamfered square: 8 corners, model units (x right, z toward the camera), k = the cut corners
    const float R = PORTAL_RING, k = 5;
    float px[8] = { -R + k, R - k, R, R, R - k, -R + k, -R, -R }, pz[8] = { -R, -R, -R + k, R - k, R, R, R - k, -R + k };
    const float SY = PORTAL_SCALE * 0.643f, SH = PORTAL_SCALE * 0.766f;   // ground depth / height on screen (40 deg view)
    for (int i = 0; i < 8; i++) {
        int j = (i + 1) & 7;
        float zm = (pz[i] + pz[j]) * 0.5f;
        if ((zm > 0) != front) continue;   // back edge (far side) under the sprites, the rest over them
        gfx_beam(sx + px[i] * PORTAL_SCALE, sy + pz[i] * SY - h * SH, sx + px[j] * PORTAL_SCALE, sy + pz[j] * SY - h * SH, w, c);
    }
}
static void draw_portal(int layer)
{
    if (s_spr_warp[0] == -2) { s_spr_warp[0] = gfx_sprite_id("warp_base"); s_spr_warp[1] = gfx_sprite_id("warp_top"); s_spr_warp[2] = gfx_sprite_id("warp_roof"); }
    int sx = (int)s_portal_x - s_cam_x, sy = (int)s_portal_y - s_cam_y;
    if (sx < -160 || sx > SCREEN_W + 160 || sy < -60 || sy > SCREEN_H + 160) return;
    float g = MINF(1, s_portal_t), pul = 0.8f + 0.2f * sinf(s_anim * 4);
    if (!layer) {
        if (s_spr_warp[0] >= 0) gfx_sprite(s_spr_warp[0], sx, sy, SPR_NORMAL);
        else gfx_ellipse_blend(sx, sy, 70, 45, RGB(20, 20, 24), 200);
        gfx_glow_ex(sx, sy, 70, 150, csc(RGB(110, 15, 8), 0.7f * g * pul));   // red light pooled on the slab
    }
    int front = layer != 0;
    // two steady bright rings low down (PSO's beam02) and six rising ones
    portal_ring(sx, sy, 1.5f, csc(RGB(255, 70, 55), g * pul), 4.5f, front);
    portal_ring(sx, sy, 4.5f, csc(RGB(255, 50, 40), 0.75f * g * pul), 3.5f, front);
    for (int i = 0; i < 6; i++) {
        float t = s_anim * 0.42f + i / 6.0f; t -= floorf(t);
        float h = 6 + t * (PORTAL_RISE - 6), fade = MINF(1, t * 6) * (1 - t * t);
        portal_ring(sx, sy, h, csc(RGB(255, 60, 45), 0.8f * fade * g), 3.0f, front);
    }
    if (!layer) return;
    // the roof (centre plate) goes see-through while the player is under or right behind it
    if (s_spr_warp[2] >= 0) {
        float dx = P.x - s_portal_x, dy = P.y - s_portal_y + 30;
        gfx_sprite_blend(s_spr_warp[2], sx, sy, dx * dx + dy * dy < 75.0f * 75.0f ? 90 : 255);
    }
    if (s_spr_warp[1] >= 0) gfx_sprite(s_spr_warp[1], sx, sy, SPR_NORMAL);
    const char *lbl = s_portal == PORTAL_BOSS ? "BOSS" : "ENDLESS";
    gfx_tiny(sx - gfx_tiny_width(lbl, 2) / 2, sy - 132, lbl, RGB(255, 120, 100), 2);
}

// Photon Blast floor glyph: PSO's magic circle (TPhotonMagicSquare: grows in, holds, shrinks + fades) under you as a
// turning rainbow (user 2026-12-10); while the Mylla & Youlla buff runs, a small faint one stays under you
static void draw_pb_glyph(void)
{
    int nf = gfx_pbglyph_frames(); if (!nf) return;
    int sx = (int)P.x - s_cam_x, sy = (int)P.y - s_cam_y, fr = (int)(s_anim * 20) % nf;
    float hue = s_anim * 0.3f;
    if (s_pbg_t >= 0) {
        float t = s_pbg_t, T = CFG_PB_GLYPH_SECS, sc = 1, al = 1;
        if (t < 0.25f) { float u = t / 0.25f; sc = u * (2 - u); }
        else if (t > T) { float u = MINF(1, (t - T) / 0.5f); sc = 1 - 0.4f * u; al = 1 - u; }
        int r = (int)(CFG_PB_GLYPH_R * sc);
        gfx_pbglyph(sx, sy, r, r / 2, fr, hue, (int)(256 * al));
        return;
    }
    float left = P.mylla_t;
    if (left > 0) {
        int r = (int)(CFG_PB_GLYPH_R * 0.6f);
        gfx_pbglyph(sx, sy, r, r / 2, fr, hue, (int)(110 * MINF(1, left)));   // fades over its last second
    }
}

// Effects pass 2026-12-14: the world's light is crisp (gfx_light_style); your attacks and Photon Blasts are drawn at
// the Effects opacity option (s_pfx_a, 0..256), everything else (enemy shots, pickups, the warp) at full strength.
static void pfx_on(void) { gfx_light_style(s_pfx_a, 1); }
static void pfx_off(void) { gfx_light_style(256, 1); }
// where and how a foe's sprite is drawn this frame (the sorted draw and the crowd-shadow check share it)
typedef struct { int sx, sy, top, id, flip, mode, cloak, crouch, lift; } EnPose;
static void enemy_pose(const Enemy *e, int idx, EnPose *o)
{
    const EnemyDef *d = &g_enemies[e->type];
    int sx = (int)e->x - s_cam_x, sy = (int)e->y - s_cam_y;
    if (d->behavior == B_DEROLLE) { sy -= 104; if (e->state == 4) sy -= (int)(sinf(PI_F * MINF(1.0f, e->t2 / CFG_DRL_LEAP_TELL)) * 150); }   // Ultimate leap arc   // y = mid body (the head-up sprite hangs from its head: anchor 60 px down a 329 px body)
    int lift = 0;
    if (d->behavior == B_HILDE && e->state == 1) lift = (int)(sinf(MINF(1, e->t2 / 0.8f) * PI_F) * 60);
    if (d->behavior == B_DELSABER && e->state == 1) lift = (int)(sinf(MINF(1, e->t2 / 0.55f) * PI_F) * 50);
    if (d->behavior == B_RAPPY || d->behavior == B_RAPPY_RARE) lift = (int)(fabsf(sinf(e->t * 6)) * 6);
    int flip, sd = enemy_dir(e, &flip), id = enemy_sprite(e, idx, sd);
    int mode = e->flash > 0 ? SPR_FLASH : e->frozen > 0 ? SPR_FROZEN : SPR_NORMAL;
    int top = sy - lift - (d->behavior == B_FLYER ? 18 : 0);
    int crouch = (d->behavior == B_WOLF || d->behavior == B_SINOW || d->behavior == B_DELSABER || d->behavior == B_BRINGER) && e->state == 2 && e->frozen <= 0;
    if (crouch) { sx += ((int)(e->t2 * 40) & 1) ? 2 : -2; top += 3; }   // wolf about to lunge: shiver + dip
    int cloak = 0;   // Sinow Beat: see-through shimmer while far off, fading out before a blink
    if (d->behavior == B_SINOW && mode == SPR_NORMAL) {
        float l2 = dist2(e->x, e->y, P.x, P.y);
        if (e->state == 5) cloak = 255 - (int)(MINF(1, e->t2 / 0.3f) * 215);
        else if (e->state == 0 && l2 > 230 * 230) cloak = 60 + (int)(25 * sinf(s_anim * 9 + idx));
    }
    if ((d->behavior == B_GARANZ || d->behavior == B_BELRA) && e->state == 2 && ((int)(e->t2 * 10) & 1)) mode = SPR_FLASH;   // about to fire: blinks
    if (d->behavior == B_SORCERER && e->state == 5) cloak = 255 - (int)(MINF(1, e->t2 / 0.3f) * 215);   // teleporting: fades out
    if (e->type == E_FALZ3) {   // phase 5: descends out of the light at first; rises out of reach after a slash
        if (s_fz.p5in > 0) { float k = s_fz.p5in / CFG_FZ5_INTRO; lift = (int)(k * k * 260); cloak = 255 - (int)(k * 160); }
        else if (s_fz.up > 0) { lift = (int)(sinf(PI_F * (1 - s_fz.up / CFG_FZ5_UP_SECS)) * 150); cloak = 170; }
        top = sy - lift;
    }
    *o = (EnPose){ sx, sy, top, id, flip, mode, cloak, crouch, lift };
}

// crowd shadows (2026-12-19, user idea): a foe's ground shadow is skipped when it can't be seen - 9 points across the shadow
// (centre, ends, top, bottom, diagonals) all land on solid sprite pixels of foes drawn after it. See-through foes (Sinow
// cloak, Sorcerer teleport), bosses and De Rol Le never cover. The sprite boxes go into a coarse screen grid (64x32 cells)
// so the check stays linear in a 400-foe crowd.
#define CG_W 64
#define CG_H 32
#define CG_NX ((FRAME_W + 70) / CG_W + 3)   // (foes are drawn up to 70 px off-screen; 200 below for bosses, who never cover)
#define CG_NY ((SCREEN_H + 140) / CG_H + 3)
#define CG_NXM ((FRAME_W_MAX + 70) / CG_W + 3)
#define CG_NYM ((FRAME_H_MAX + 140) / CG_H + 3)
#define CG_CAP 64                           // (a 380-foe blob puts ~50 sprites on a cell; a full cell keeps the shadow)
static short s_cb[MAX_DL][4];               // sprite box per draw item (x0, y0, x1, y1); x1 <= x0 = none
static int s_cbid[MAX_DL]; static u8 s_cbflip[MAX_DL];
static short s_cg[CG_NYM][CG_NXM][CG_CAP];   // draw items whose body touches the cell
static u8 s_cgn[CG_NYM][CG_NXM];
static void shadow_cover_build(const DrawItem *dl, int n)
{
    memset(s_cgn, 0, sizeof s_cgn);
    for (int k = 0; k < n; k++) {
        s_cb[k][0] = s_cb[k][2] = 0;
        if (dl[k].kind != 0) continue;
        const Enemy *e = &s_en[dl[k].idx]; const EnemyDef *d = &g_enemies[e->type];
        if (d->boss || d->behavior == B_DEROLLE) continue;
        EnPose po; enemy_pose(e, dl[k].idx, &po);
        int w, h, ax, ay;
        if (po.id < 0 || po.cloak || !gfx_sprite_size(po.id, &w, &h) || !gfx_sprite_anchor(po.id, &ax, &ay)) continue;
        int bx0 = po.flip ? po.sx + ax - w + 1 : po.sx - ax, by0 = po.top - ay, bx1 = bx0 + w, by1 = by0 + h;
        s_cb[k][0] = (short)bx0; s_cb[k][1] = (short)by0; s_cb[k][2] = (short)bx1; s_cb[k][3] = (short)by1;
        s_cbid[k] = po.id; s_cbflip[k] = (u8)po.flip;
        int cx0 = MAXF(0, bx0 / CG_W + 1), cx1 = MINF(CG_NX - 1, (bx1 - 1) / CG_W + 1);
        int cy0 = MAXF(0, by0 / CG_H + 1), cy1 = MINF(CG_NY - 1, (by1 - 1) / CG_H + 1);
        for (int cy = cy0; cy <= cy1; cy++) for (int cx = cx0; cx <= cx1; cx++)
            if (s_cgn[cy][cx] < CG_CAP) s_cg[cy][cx][s_cgn[cy][cx]++] = (short)k;
    }
}
// 1 = foe item k's shadow is hidden under a foe drawn after it (needs shadow_cover_build this frame)
static int shadow_covered(int k, const DrawItem *dl, int n)
{
    (void)n;
    const Enemy *e = &s_en[dl[k].idx]; const EnemyDef *d = &g_enemies[e->type];
    int ex = (int)e->x - s_cam_x, ey = (int)e->y - s_cam_y, rx = (int)d->radius, ry = (int)(d->radius * 0.4f);
    int ax = rx * 7 / 10, ay = ry * 7 / 10;
    const int pt[9][2] = { { 0, 0 }, { -rx, 0 }, { rx, 0 }, { 0, -ry }, { 0, ry }, { -ax, -ay }, { ax, -ay }, { -ax, ay }, { ax, ay } };
    for (int q = 0; q < 9; q++) {
        int px = ex + pt[q][0], py = ey + pt[q][1], hit = 0;
        if (px < -CG_W || py < -CG_H) return 0;
        int cx = px / CG_W + 1, cy = py / CG_H + 1;
        if (cx < 0 || cy < 0 || cx >= CG_NX || cy >= CG_NY) return 0;
        for (int i = 0; i < s_cgn[cy][cx] && !hit; i++) {
            int j = s_cg[cy][cx][i];
            if (j <= k || px < s_cb[j][0] || px >= s_cb[j][2] || py < s_cb[j][1] || py >= s_cb[j][3]) continue;
            int lx = s_cbflip[j] ? s_cb[j][2] - 1 - px : px - s_cb[j][0];   // (flipped: pixel k of a row lands at x0 - k)
            hit = gfx_sprite_solid(s_cbid[j], lx, py - s_cb[j][1]);
        }
        if (!hit) return 0;
    }
    return 1;
}

int game_world_live(void) { return s_state == ST_RUN; }

static void fz_draw_trail(void)
{
    if (!is_ult() || s_fz.phase != FZ_P4 || s_fz.trans || s_boss_idx < 0 || !s_en[s_boss_idx].alive || s_fz.stop_t > 0) return;
    const Enemy *e = &s_en[s_boss_idx]; EnPose o; enemy_pose(e, s_boss_idx, &o);
    for (int k = s_fz_trail_n - 1; k >= 0; k--) {
        float dx = s_fz_trail[k][0] - e->x, dy = s_fz_trail[k][1] - e->y;
        if (dx * dx + dy * dy < 9) continue;
        gfx_sprite_blend(o.id, o.sx + (int)dx, o.sy + (int)dy, 110 - k * 30);
    }
}

#ifdef RS_BENCH
// RS_NODRAW: game_draw's camera without drawing (~10x faster). The Launcher family aims its beams with it: keep in step.
void game_cam_only(void)   // bench: the camera of game_draw, without drawing
{
    s_cam_x = (int)P.x - SCREEN_W / 2; s_cam_y = (int)P.y - SCREEN_H / 2 - 20;
    if (s_raft) { s_cam_x = (int)s_arena_cx - SCREEN_W / 2; s_cam_y = (int)s_arena_cy - SCREEN_H / 2 - 6; }
    else if (s_vo_room.on) { s_cam_x = (int)s_arena_cx - SCREEN_W / 2; s_cam_y = CLAMP(s_cam_y, (int)s_arena_cy - VO_IMG_TOP, (int)s_arena_cy - VO_IMG_TOP + 600 - SCREEN_H); }
    else if (s_fz_room) { int x0 = (int)s_arena_cx + s_fz_img[2], y0 = (int)s_arena_cy + s_fz_img[3];
        if (s_fz.camk > 0) { float k = s_fz.camk * s_fz.camk * (3 - 2 * s_fz.camk) * 0.7f; s_cam_x += (int)((s_fz.camx - P.x) * k); s_cam_y += (int)((s_fz.camy - P.y) * k); }
        s_cam_x = CLAMP(s_cam_x, x0, x0 + s_fz_img[0] - SCREEN_W); s_cam_y = CLAMP(s_cam_y, y0 + 60, y0 + s_fz_img[1] - SCREEN_H); }
    else if (s_arena) { int x0 = (int)s_arena_cx - ARENA_W / 2, y0 = (int)s_arena_cy - ARENA_H / 2;
        s_cam_x = CLAMP(s_cam_x, x0 - 60, x0 + ARENA_W + 60 - SCREEN_W); s_cam_y = CLAMP(s_cam_y, y0 - ARENA_WALL_H - 30, y0 + ARENA_H + 50 - SCREEN_H); }
}
#endif
void game_draw(void)
{
    s_pfx_a = FX_OPACITY_PCT() * 256 / 100;
#ifndef NXDK
    if (getenv("RS_FXALPHA")) s_pfx_a = atoi(getenv("RS_FXALPHA"));   // PC screenshots
#endif
    gfx_light_style(256, 1);
    gfx_sphere_frame();
    // GPU stage 2: with its ground on the GPU (field map, boss rooms) the world goes to the GPU, CPU-only effects into a
    // layer added over it; a room that could not get its textures holds the whole world on the CPU (stage 1)
    int world_gpu = gfx_gpu_on() && (s_raft ? gfx_raft_gpu() : s_vo_room.on ? gfx_vo_gpu() : s_fz_room ? gfx_falz_gpu()
                                     : s_arena ? gfx_arena_gpu() : gfx_ground_gpu());
    if (world_gpu) gfx_world_gpu(1); else gfx_gpu_hold(1);
    // shake only while the run is playing: the level-up / red box / pause screens froze s_shake (its countdown runs in
    // the run update), so a shake caught by one kept jolting the whole time it was open (fixed 0.8.2). Strength =
    // the Screen shake slider: 50% (default) = the old +-3 px, 100% = +-6 px.
    int sa = s_shake > 0 && s_state == ST_RUN ? (SHAKE_PCT() * 6 + 50) / 100 : 0;
    int shx = sa ? rng_int(2 * sa + 1) - sa : 0, shy = sa ? rng_int(2 * sa + 1) - sa : 0;
    s_cam_x = (int)P.x - SCREEN_W / 2 + shx; s_cam_y = (int)P.y - SCREEN_H / 2 - 20 + shy;
    if (s_raft) {   // the raft: the camera holds still on the deck (shake only)
        s_cam_x = (int)s_arena_cx - SCREEN_W / 2 + shx; s_cam_y = (int)s_arena_cy - SCREEN_H / 2 - 6 + shy;
        gfx_raft((int)s_arena_cx - s_cam_x, (int)s_arena_cy - s_cam_y, (int)s_arena_cx - s_cam_x, s_raft_scroll, s_anim);
        if (s_boss_idx >= 0 && s_en[s_boss_idx].alive) {
            const Enemy *b = &s_en[s_boss_idx];
            gfx_raft_swim_foam((int)b->x - s_cam_x, (int)b->y - s_cam_y - 100, 300, s_raft_scroll);   // collar starts at his head (was -150: ~50 px in front of it, user 2026-12-15)
        }
    } else if (s_vo_room.on) {   // Vol Opt's room: one screen wide, the camera only follows you up and down
        s_cam_x = (int)s_arena_cx - SCREEN_W / 2 + shx;
        s_cam_y = CLAMP(s_cam_y - shy, (int)s_arena_cy - VO_IMG_TOP, (int)s_arena_cy - VO_IMG_TOP + 600 - SCREEN_H) + shy;
        vo_draw_room();
    } else if (s_fz_room) {   // Dark Falz's arena: wider than the screen, the camera follows you both ways inside its image
        int x0 = (int)s_arena_cx + s_fz_img[2], y0 = (int)s_arena_cy + s_fz_img[3];
        if (s_fz.camk > 0) { float k = s_fz.camk * s_fz.camk * (3 - 2 * s_fz.camk) * 0.7f; s_cam_x += (int)((s_fz.camx - P.x) * k); s_cam_y += (int)((s_fz.camy - P.y) * k); }
        s_cam_x = CLAMP(s_cam_x - shx, x0, x0 + s_fz_img[0] - SCREEN_W) + shx;
        s_cam_y = CLAMP(s_cam_y - shy, y0 + 60, y0 + s_fz_img[1] - SCREEN_H) + shy;
        fz_draw_room();
    } else if (s_arena) {   // the camera stays inside the arena (a little rock around the floor shows)
        int x0 = (int)s_arena_cx - ARENA_W / 2, y0 = (int)s_arena_cy - ARENA_H / 2;
        s_cam_x = CLAMP(s_cam_x - shx, x0 - 60, x0 + ARENA_W + 60 - SCREEN_W) + shx;   // (shake added once, after the clamp)
        s_cam_y = CLAMP(s_cam_y - shy, y0 - ARENA_WALL_H - 30, y0 + ARENA_H + 50 - SCREEN_H) + shy;
        gfx_arena(s_cam_x, s_cam_y, (int)s_arena_cx, (int)s_arena_cy, ARENA_R);
    } else gfx_ground(s_cam_x, s_cam_y, s_cfg.area);
    if (s_portal) draw_portal(0);
    pfx_on();
    draw_pb_glyph();
    // ground layer: traps, pickups, telegraphs, boxes
    for (int i = 0; i < MAX_SHOTS; i++) if (s_sh[i].alive && (s_sh[i].kind == SK_TRAP || (s_sh[i].kind == SK_BLAST && s_sh[i].delay > 0))) draw_shot(&s_sh[i]);
    pfx_off();
    rg_cat(VC_PICKUPS);
    for (int i = 0; i < MAX_PICKUPS; i++) if (s_pk[i].alive) draw_pickup(&s_pk[i]);
    rg_cat(VC_GROUND);
    for (int b = 0; b < MAX_BOXES; b++) if (s_box[b].alive) {
        // the Forest's breakable crate (PSO's field box), resting at one of 4 angles; about 1 in CFG_FBOX_ALT_ONE_IN wears
        // PSO's other Forest texture set (user 2026-12-09: cosmetic variety). Both picks hash the spawn spot (stable).
        int sx = (int)s_box[b].x - s_cam_x, sy = (int)s_box[b].y - s_cam_y;
        u32 hh = (u32)(int)s_box[b].x * 73856093u ^ (u32)(int)s_box[b].y * 19349663u;
        int id = s_spr_fbox[(s_cfg.area == AREA_RUINS ? 2 : 0) + ((hh >> 8) % CFG_FBOX_ALT_ONE_IN == 0)][((int)s_box[b].x / 7 + (int)s_box[b].y / 13) & 3];   // the Ruins: its own crate
        gfx_ellipse_blend(sx, sy + 1, 25, 9, RGB(0, 0, 0), 100);
        if (id >= 0) gfx_sprite(id, sx, sy + 2, SPR_NORMAL);
        else { gfx_rect(sx - 16, sy - 30, 33, 30, RGB(60, 160, 80)); gfx_frame(sx - 16, sy - 30, 33, 30, RGB(20, 70, 30)); }
    }
    if (s_raft || s_vo_room.on || (s_endless && !s_arena) || (s_arena && s_cfg.area == AREA_FOREST && is_ult())) hazards_draw(0);
    if (s_fz_room) fz_draw_ground();   // Dark Falz: blast rings, freezing lanes, the swirl   // beam lanes + junk shadows on the deck
    // the dragon's dive lane while it winds up (flashes once it locks)
    if (s_boss_idx >= 0 && s_en[s_boss_idx].alive && s_en[s_boss_idx].state == 2 && g_enemies[s_en[s_boss_idx].type].behavior == B_DRAGON) {
        const Enemy *b = &s_en[s_boss_idx];
        float bx = b->x - s_cam_x, by = b->y - s_cam_y, len = 330 * 1.4f, k = MINF(1, b->t2 / 0.45f);
        int lock = b->t2 >= 0.45f, on = !lock || ((int)(b->t2 * 16) & 1);
        u32 c = on ? (lock ? RGB(150, 30, 10) : gfx_col_scale(RGB(110, 20, 5), (int)(80 + 176 * k))) : RGB(60, 10, 0);
        float ca = cosf(b->ty), sa = sinf(b->ty), wd = 30 + 55 * k, ex = bx + ca * len, ey = by + sa * len;
        gfx_beam_across(bx, by, ex, ey, wd, c, 0.6f);          // the lane, soft across its width (no hard sides)
        gfx_beam(bx, by, ex, ey, 1.0f, lock ? RGB(255, 120, 60) : RGB(150, 50, 20));   // centre line
        for (int q = 0; q < 5; q++) {   // chevrons running out along the lane: where it will go
            float u = fmodf(b->t2 * 1.6f + q * 0.2f, 1.0f), cx = bx + ca * len * u, cy = by + sa * len * u, hw = wd * 0.35f;
            u32 cc = gfx_col_scale(lock ? RGB(255, 130, 70) : RGB(200, 70, 30), (int)(255 * sinf(u * PI_F)));
            gfx_beam(cx, cy, cx - ca * 12 - sa * hw, cy - sa * 12 + ca * hw, 1.5f, cc);
            gfx_beam(cx, cy, cx - ca * 12 + sa * hw, cy - sa * 12 - ca * hw, 1.5f, cc);
        }
    }
    // sorted sprites
    int n = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        Enemy *e = &s_en[i];
        if (!e->alive) continue;
        int sx = (int)e->x - s_cam_x, sy = (int)e->y - s_cam_y;
        if (e->type == E_VOLOPT || e->type == E_VO_SCREEN || e->type == E_VO_PILLAR) continue;   // drawn by the room (vo_draw_piece)
        int m = g_enemies[e->type].boss ? 200 : 70;
        if (sx < -m || sx > SCREEN_W + m || sy < -m || sy > SCREEN_H + m * 2) continue;
        s_dl[n++] = (DrawItem){ sy, 0, i };
    }
    s_dl[n++] = (DrawItem){ (int)P.y - s_cam_y, 1, 0 };
    if (s_vo_room.on) for (int k = 0; k < 7; k++) {   // Vol Opt's pillars and body sort with you
        float px = s_arena_cx, py = s_arena_cy; if (k < 6) vo_pillar_pos(k, &px, &py);
        s_dl[n++] = (DrawItem){ (int)py - s_cam_y + (k < 6 ? 6 : 0), 5, k };
    }
    if (s_fz_room && s_fz.obel_a > 0) { float ox, oy; fz_obelisk(&ox, &oy); s_dl[n++] = (DrawItem){ (int)oy - s_cam_y, 7, 0 }; }   // the obelisk (phase 1)
    if (props_on()) for (int i = 0; i < s_nprops && n < MAX_DL; i++) {   // scenery sorts on its footprint centre
        float dx, dy; prop_delta(&s_props[i], (float)(s_cam_x + SCREEN_W / 2), (float)(s_cam_y + SCREEN_H / 2), &dx, &dy);
        int sx = SCREEN_W / 2 - (int)dx, sy = SCREEN_H / 2 - (int)dy;   // footprint centre on screen
        if (sx < -180 || sx > SCREEN_W + 180 || sy < -80 || sy > SCREEN_H + 320) continue;   // capped trees reach ~290 px up
        s_dl[n++] = (DrawItem){ sy, 4, i };
    }
    if (s_state != ST_DEAD || P.hp > 0)
        for (int pc = 0; pc < s_mag_place->n; pc++) {   // each piece sorts on its own spot (side views: one in front, one behind)
            float gx, gy; mag_piece_pos(pc, &gx, &gy);
            // a tail is drawn over the body only with your back to the camera, else under it
            int key = s_mag_tail ? (int)P.y - s_cam_y + (P.fy < -0.3f ? 1 : -1) : (int)gy - s_cam_y;
            s_dl[n++] = (DrawItem){ key, 3, pc };
        }
    for (int i = 0; i < MAX_SHOTS && n < MAX_DL; i++) if (s_sh[i].alive && s_sh[i].kind == SK_TRAP) s_dl[n++] = (DrawItem){ (int)s_sh[i].y - s_cam_y, 2, i };
    for (int i = 0; i < MAX_SHOTS && n < MAX_DL; i++) if (s_sh[i].alive && is_sphere_blast(&s_sh[i])) s_dl[n++] = (DrawItem){ (int)s_sh[i].y - s_cam_y, 6, i };
    qsort(s_dl, n, sizeof(DrawItem), cmp_dl);
    for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && s_en[k].type == E_DUBSWITCH) {   // (no link lines to its Dubchics: user 2026-12-14)
        for (int j = 0; j < s_nrv; j++) if (s_rv[j].sw == k) {   // wrecks waiting to restart: a spark that brightens toward the restart
            float p = 1 - (s_rv[j].t - s_time) / CFG_DUBSWITCH_REVIVE;
            gfx_glow((int)s_rv[j].x - s_cam_x, (int)s_rv[j].y - s_cam_y - 8, 4 + (int)(8 * p), csc(RGB(255, 220, 90), 0.3f + 0.5f * p));
        }
    }
    // shadows first (GPU stage 4, user 2026-12-19): your and every foe's ground shadow under all the sorted sprites, so the GPU
    // batch isn't split shadow / sprite / shadow / sprite... (a shadow no longer darkens the feet of a sprite standing behind it)
    rg_cat(VC_SHADOWS);
    shadow_cover_build(s_dl, n);
    if (g_shadow_prepass) for (int k = 0; k < n; k++) {
        if (s_dl[k].kind == 1) { gfx_ellipse_blend((int)P.x - s_cam_x, (int)P.y - s_cam_y, 14, 5, RGB(0, 0, 0), 100); continue; }
        if (s_dl[k].kind != 0) continue;
        const Enemy *e = &s_en[s_dl[k].idx]; const EnemyDef *d = &g_enemies[e->type];
        if (d->behavior != B_DEROLLE && !shadow_covered(k, s_dl, n)) gfx_ellipse_blend((int)e->x - s_cam_x, (int)e->y - s_cam_y, (int)d->radius, (int)(d->radius * 0.4f), RGB(0, 0, 0), 90);
    }
    for (int k = 0; k < n; k++) {
        rg_cat(s_dl[k].kind == 0 ? VC_ENEMIES : s_dl[k].kind == 6 ? VC_SPHERES : VC_SORTED);
        if (s_dl[k].kind == 2) { draw_trap(&s_sh[s_dl[k].idx]); continue; }
        if (s_dl[k].kind == 6) { pfx_on(); s_sph_pass = 1; draw_shot(&s_sh[s_dl[k].idx]); s_sph_pass = 0; pfx_off(); continue; }
        if (s_dl[k].kind == 4) { draw_prop(s_dl[k].idx, s_dl[k].y); continue; }
        if (s_dl[k].kind == 5) { vo_draw_piece(s_dl[k].idx); continue; }
        if (s_dl[k].kind == 7) { fz_draw_obelisk(); continue; }
        if (s_dl[k].kind == 3) { draw_mag(s_dl[k].idx); continue; }
        if (s_dl[k].kind == 1) {
            int sx = (int)P.x - s_cam_x, sy = (int)P.y - s_cam_y;
            if (!g_shadow_prepass) gfx_ellipse_blend(sx, sy, 14, 5, RGB(0, 0, 0), 100);
            const Slot *bar = gear_eff(I_FLAMEB);
            if (P.chill_t > 0) {   // chilled (Barta): frost on the ground round you, flakes rising
                gfx_glow_ring(sx, sy - 2, 20, 3, 200, RGB(150, 220, 255)); gfx_ellipse_blend(sx, sy, 18, 7, RGB(170, 230, 255), 70);
            }
            if (P.slow_r > 0)   // Hard Shield / Shield of Delsaber: a faint grey-blue ring where foes slow down
                gfx_glow_ring(sx, sy - 4, (int)P.slow_r, 4, 150, csc(RGB(150, 175, 210), 0.16f + 0.04f * sinf(s_anim * 3)));
            if (bar)   // Flame Barrier: a flickering ring of fire on the ground, faint while it recharges
                gfx_glow_ring(sx, sy - 4, (int)flameb_radius(bar), 6, 150, csc(bar->evo ? RGB(255, 60, 40) : RGB(255, 110, 40), bar->timer <= 0 ? 0.34f + 0.08f * sinf(s_anim * 9) : 0.05f + 0.12f * (1 - CLAMP(bar->timer / flameb_recharge(bar), 0, 1))));
            draw_player(sx, sy);
            if (gear_eff(I_BARRIER) && P.bubbles) {   // Barrier bubble while it is up
                float pul = 0.22f + 0.06f * sinf(s_anim * 5);
                gfx_glow_ring(sx, sy - 24, 26, 3, 256, csc(g_items[I_BARRIER].color, pul + 0.15f));
                gfx_glow(sx - 8, sy - 36, 5, csc(RGB(255, 255, 255), pul));
            }
            if (P.shield > 0) {   // Resta shield: a pale blue film around you
                float pul = 0.18f + 0.05f * sinf(s_anim * 4);
                gfx_glow_ring(sx, sy - 22, 24, 2, 256, csc(RGB(150, 220, 255), pul + 0.1f));
            }
            if ((P.hp < P.maxhp || P.shield > 0) && P.hp > 0) {   // VS-style HP bar at your feet while hurt (+ the shield after it)
                int w = 32, f = (int)(w * P.hp / P.maxhp), sw = (int)(w * P.shield / P.maxhp);
                u32 hc = P.hp < P.maxhp * 0.3f ? (((int)(s_anim * 5) & 1) ? RGB(255, 60, 40) : RGB(200, 30, 20)) : RGB(70, 220, 110);
                gfx_rect(sx - w / 2 - 1, sy + 7, w + 2, 5, RGB(0, 0, 0));
                gfx_rect(sx - w / 2, sy + 8, f, 3, hc);
                if (sw > 0) { gfx_rect(sx - w / 2, sy + 12, MINF(sw, w), 2, RGB(150, 220, 255)); }
            }
            continue;
        }
        Enemy *e = &s_en[s_dl[k].idx];
        const EnemyDef *d = &g_enemies[e->type];
        EnPose po; enemy_pose(e, s_dl[k].idx, &po);
        int sx = po.sx, sy = po.sy, lift = po.lift, flip = po.flip, id = po.id, mode = po.mode, top = po.top, crouch = po.crouch, cloak = po.cloak;
        if (d->behavior != B_DEROLLE && !g_shadow_prepass && !shadow_covered(k, s_dl, n)) gfx_ellipse_blend((int)e->x - s_cam_x, sy, (int)d->radius, (int)(d->radius * 0.4f), RGB(0, 0, 0), 90);
        // endless elite: a pulsing gold glow under it, the sprite outlined in gold. 0.9.7: the sure red-box carriers (rare
        // Rappy / Pouilly / Sinow Gold / La Dimenian, Hildeblue, Nar Lily) get the same highlight (CFG_CARRIER_HL_RED: in red)
        int hl = e->elite ? 1 : redbox_carrier(e) ? 2 : 0;
        u32 hl_glow = hl == 2 && CFG_CARRIER_HL_RED ? RGB(255, 70, 60) : RGB(255, 200, 60);
        u32 hl_line = ((int)(s_anim * 8) & 1) ? (hl == 2 && CFG_CARRIER_HL_RED ? RGB(255, 150, 130) : RGB(255, 230, 120))
                                              : (hl == 2 && CFG_CARRIER_HL_RED ? RGB(230, 40, 40) : RGB(255, 170, 40));
        if (hl && !cloak) {
            float pul = 0.5f + 0.5f * sinf(s_anim * 6 + s_dl[k].idx);
            gfx_ellipse_blend(sx, sy, (int)d->radius + 6, (int)(d->radius * 0.4f) + 3, hl_glow, (int)(70 + 60 * pul));
        }
        if (id >= 0 && cloak) gfx_sprite_blend_ex(id, sx, top, cloak, flip);
        else if (id >= 0 && hl && mode == SPR_NORMAL) gfx_sprite_outlined_ex(id, sx, top, SPR_NORMAL, hl_line, flip);
        else if (id >= 0) gfx_sprite_ex(id, sx, top, mode, flip);
        else draw_placeholder_enemy(e, sx, sy - lift);
        if (crouch || ((d->behavior == B_GARANZ || d->behavior == B_BELRA) && e->state == 2)) gfx_text_shadow(sx - 4, sy - (int)d->radius * 2 - 30, "!", RGB(255, 70, 50));
        if (e->confused > 0) gfx_text_shadow(sx - 4, sy - (int)d->radius * 2 - 24, "?", RGB(255, 225, 70));
        // HP bar over tough enemies once they are hurt (Hildebear, Monest...)
        // (by the type's base HP: late-run scaling would otherwise put bars on every Gigobooma)
        if (!d->boss && (d->hp >= 200 || e->elite) && e->hp < e->maxhp) {   // (+ endless elites: a gold bar)
            int w = 36, sw, sh2, hy = top - 64;
            if (id >= 0 && gfx_sprite_size(id, &sw, &sh2)) hy = top - sh2 + 2;
            gfx_rect(sx - w / 2 - 1, hy - 1, w + 2, 5, RGB(0, 0, 0));
            gfx_rect(sx - w / 2, hy, (int)(w * e->hp / e->maxhp), 3, e->elite ? RGB(255, 190, 50) : RGB(230, 70, 50));
        }
    }
    if (P.hp > 0) {   // foes standing in front of you: your character shimmers through them, so you never lose it in a crowd
        int hid = 0;
        for (int i = 0; i < MAX_ENEMIES && !hid; i++) if (s_en[i].alive && s_en[i].y > P.y && s_en[i].y < P.y + 60 && fabsf(s_en[i].x - P.x) < 14 + g_enemies[s_en[i].type].radius) hid = 1;
        if (hid) { gfx_sprite_alpha(160); draw_player((int)P.x - s_cam_x, (int)P.y - s_cam_y); gfx_sprite_alpha(256); }
    }
    rg_cat(VC_SPHERES);
    gfx_sphere_flush();   // GPU: the blast spheres (all drawn by the sorted list) laid in now, under what is drawn after
    rg_cat(VC_FX);   // (room overlays: hazards, Falz / Vol Opt)
    if (s_raft || s_vo_room.on || (s_endless && !s_arena) || (s_arena && s_cfg.area == AREA_FOREST && is_ult())) hazards_draw(1);
    if (s_fz_room) { fz_draw_trail(); fz_draw_over(); }   // birds, white flashes, the fade to white   // beams firing + junk falling, over the sprites
    if (s_vo_room.on) vo_draw_over();
    // projectiles + fx
    pfx_on();
    rg_cat(VC_PARTS);
    draw_parts(0, 0);    // shards under the light
    rg_cat(VC_SHOTS);
    s_shot_lite = gfx_detail() >= 2;   // detail 2+: each shot keeps its body + its first glow, loses trails and extra halos
    for (int i = 0; i < MAX_SHOTS; i++) if (s_sh[i].alive && s_sh[i].kind != SK_TRAP && !(s_sh[i].kind == SK_BLAST && s_sh[i].delay > 0)) {
        if (s_shot_lite) gfx_glow_cap(1);
        draw_shot(&s_sh[i]);
    }
    gfx_glow_cap(-1); s_shot_lite = 0;
    rg_cat(VC_PARTS);
    draw_parts(1, 0);
    pfx_off();
    draw_parts(0, 1); draw_parts(1, 1);   // monsters' attack particles: full strength
    rg_cat(VC_FX);
    for (int i = 0; i < MAX_PICKUPS; i++) if (s_pk[i].alive && s_pk[i].type == PK_TELEPIPE) draw_telepipe_light(&s_pk[i]);
    if (s_portal) draw_portal(1);
    ruins_telegraphs();
#ifndef NXDK
    if (getenv("RS_HITAREA")) hitarea_draw();
#endif
    for (int k = 0; k < MAX_ENEMIES; k++) if (s_en[k].alive && (s_en[k].type == E_GILLCHIC || s_en[k].type == E_DARK_GUNNER) && s_en[k].state == 2) {   // Gillchic / Dark Gunner aim: thin, then bright once locked
        const Enemy *e = &s_en[k]; float ax = e->tx - e->x, ay = e->ty - (e->y - 40), al = sqrtf(ax * ax + ay * ay) + 0.01f;
        int x0 = (int)e->x - s_cam_x, y0 = (int)e->y - 40 - s_cam_y, x1 = x0 + (int)(ax / al * 420), y1 = y0 + (int)(ay / al * 420);
        if (e->t2 < 0.35f) gfx_beam((float)x0, (float)y0, (float)x1, (float)y1, 1.2f, RGB(150, 40, 40));   // tracking: a thin dim line
        else {   // locked: brighter, flickering, a dot of light at the muzzle
            int on = ((int)(e->t2 * 30) & 1);
            gfx_beam((float)x0, (float)y0, (float)x1, (float)y1, 2.2f, on ? RGB(255, 90, 80) : RGB(200, 60, 50));
            gfx_beam((float)x0, (float)y0, (float)x1, (float)y1, 0.6f, RGB(255, 210, 200));
            gfx_glow(x0, y0, 6, RGB(255, 120, 100));
        }
    }
    for (int i = 0; i < MAX_ESHOTS; i++) if (s_es[i].alive && s_es[i].kind != ES_BALL && s_es[i].kind != ES_ICE) {
        int sx = (int)s_es[i].x - s_cam_x, sy = (int)s_es[i].y - s_cam_y; float vl = sqrtf(s_es[i].vx * s_es[i].vx + s_es[i].vy * s_es[i].vy) + 0.01f, nx = s_es[i].vx / vl, ny = s_es[i].vy / vl;
        if (s_es[i].kind == ES_LASER && (s_es[i].src == E_GILLCHIC || s_es[i].src == E_DARK_GUNNER)) { draw_photon_bolt(sx, sy, nx, ny, i); continue; }
        eshot_mark(sx, sy, 6, i, 1);
        if (s_es[i].kind == ES_LASER) {   // laser bolt (Gillchic red, Dark Gunner cyan, Zonde yellow): white-hot core and a fading tail
            u32 c0, c1, c2; eshot_cols(&s_es[i], &c0, &c1, &c2);
            if (s_es[i].src != E_DARK_GUNNER && s_es[i].src != E_CHAOS_SORCERER) { c0 = RGB(200, 40, 30); c1 = RGB(220, 40, 30); c2 = RGB(255, 230, 220); }   // Gillchic: as before
            gfx_needle((float)sx, (float)sy, sx - nx * 34, sy - ny * 34, 3.5f, c1);
            gfx_beam(sx - nx * 16, sy - ny * 16, (float)sx, (float)sy, 1.0f, c2);
            gfx_glow(sx, sy, 9, c0);
            gfx_add_rect(sx - 1, sy - 1, 2, 2, RGB(255, 255, 255));
        } else {   // Garanz / Vol Opt missile: dark body, a flickering flame jet behind (embers: update), shadow under
            gfx_ellipse_blend(sx, sy + 16, 6, 3, RGB(0, 0, 0), 90);
            float fl = 10 + 4 * (((int)(s_anim * 30) + i) & 1);
            gfx_needle(sx - nx * 5, sy - ny * 5, sx - nx * (5 + fl), sy - ny * (5 + fl), 3.0f, RGB(255, 130, 40));
            gfx_needle(sx - nx * 5, sy - ny * 5, sx - nx * (5 + fl * 0.5f), sy - ny * (5 + fl * 0.5f), 1.4f, RGB(255, 240, 190));
            gfx_line(sx - (int)(nx * 6), sy - (int)(ny * 6), sx + (int)(nx * 5), sy + (int)(ny * 5), RGB(70, 80, 75));
            gfx_line(sx - (int)(nx * 6) + 1, sy - (int)(ny * 6), sx + (int)(nx * 5) + 1, sy + (int)(ny * 5), RGB(150, 160, 150));
            gfx_glow(sx + (int)(nx * 5), sy + (int)(ny * 5), 3, ((int)(s_anim * 8) & 1) ? RGB(255, 60, 40) : RGB(120, 20, 10));   // blinking nose light
        }
        eshot_mark(sx, sy, 6, i, 0);
    }
    for (int i = 0; i < MAX_ESHOTS; i++) if (s_es[i].alive && (s_es[i].kind == ES_BALL || s_es[i].kind == ES_ICE)) {   // enemy fireballs (+ Barta)
        int sx = (int)s_es[i].x - s_cam_x, sy = (int)s_es[i].y - s_cam_y, r = (int)s_es[i].r;
        u32 c0, c1, c2; eshot_cols(&s_es[i], &c0, &c1, &c2);
        float vx = s_es[i].vx, vy = s_es[i].vy, vl = sqrtf(vx * vx + vy * vy);
        int mine = vl < 1 || s_es[i].turn < 0;   // (an Ultimate mine drifts)
        if (!(mine && s_es[i].life < 1 && ((int)(s_es[i].life * 10) & 1))) eshot_mark(sx, sy, r, i, 1);
        if (mine) {   // De Rol Le's mines: float over the deck, a ring pulsing round them, blink before they fizzle
            if (s_es[i].life < 1 && ((int)(s_es[i].life * 10) & 1)) continue;
            gfx_ellipse_blend(sx + 3, sy + 16, 11, 5, RGB(0, 0, 0), 120);
            gfx_glow_ring(sx, sy, r + 3 + (int)(2 * sinf(s_anim * 6 + i)), 2, 160, c1);
        } else {        // a tapering tail behind it (effects pass 2026-12-14)
            float nx = vx / vl, ny = vy / vl, tl = r * 3.5f;
            gfx_needle((float)sx, (float)sy, sx - nx * tl, sy - ny * tl, (float)r, gfx_col_scale(c1, 180));
            gfx_needle((float)sx, (float)sy, sx - nx * tl * 0.6f, sy - ny * tl * 0.6f, r * 0.35f, c2);
        }
        int fl = ((int)(s_anim * 20) + i) % 3;   // flicker
        gfx_glow(sx, sy, r * 2 + 2 + fl, c0); gfx_glow(sx, sy, r + 2, c1); gfx_glow(sx, sy, r / 2 + 2, c2);
        gfx_add_rect(sx - 1, sy - 1, 2, 2, RGB(255, 255, 255));
        eshot_mark(sx, sy, r, i, 0);
    }
    for (int i = 0; i < MAX_FX; i++) {
        Fx *f = &s_fx[i];
        if (!f->alive) continue;
        int sx = (int)f->x - s_cam_x, sy = (int)f->y - s_cam_y;
        float p = 1 - f->life / f->maxlife;
        if (f->kind == FX_LINE || f->kind == FX_RING || f->kind == FX_PBWAVE || f->kind == FX_SPARK) pfx_on(); else pfx_off();
        switch (f->kind) {
        case FX_LINE: {
            int x2 = (int)f->x2 - s_cam_x, y2 = (int)f->y2 - s_cam_y, mx = (sx + x2) / 2 + rng_int(17) - 8, my = (sy + y2) / 2 + rng_int(17) - 8;
            (void)mx; (void)my;
            draw_bolt_lightning(sx, sy, x2, y2, f->color, 1 - p * 0.6f);
            break; }
        case FX_RING: if (gfx_detail() < 2) gfx_glow_ring(sx, sy, (int)(f->r * (0.6f + p * 0.7f)), 3, 200, csc(f->color, 1 - p)); break;
        case FX_SLAM: if (gfx_detail() < 2) gfx_glow_ring(sx, sy, (int)(f->r * (0.6f + p * 0.4f)), 3, RING_SQ, csc(f->color, 1 - p)); break;
        case FX_PBWAVE: {   // a Photon Blast's reach: a ground wave that widens to r and fades (no screen flash)
            float e = 1 - (1 - p) * (1 - p);
            int rr = (int)(f->r * (0.15f + 0.85f * e));
            if (f->color == g_pbs[PB_FARLLA].color) {   // Farlla: a wall of flames rides the ring
                float k = p < 0.65f ? 1 : (1 - p) / 0.35f; int nf = 18 + rr / 7;
                gfx_glow_ring(sx, sy, rr, 14, 128, csc(RGB(190, 60, 10), 0.8f * k));
                for (int q = 0; q < nf; q++) {
                    float a = q * 2 * PI_F / nf + (float)(((int)(s_anim * 20) + q * 7) % 5) * 0.012f, fl = 0.7f + 0.3f * sinf(s_anim * 26 + q * 2.3f);
                    float fx = sx + cosf(a) * rr, fy = sy + sinf(a) * rr * 0.5f, h = (26 + 20 * k) * fl;
                    gfx_spike(fx, fy, h, 7.0f, csc(RGB(240, 90, 20), 0.75f * k));
                    gfx_spike(fx, fy, h * 0.55f, 3.6f, csc(RGB(255, 210, 110), k));
                }
            }
            gfx_glow_ring(sx, sy, rr, 4, 128, csc(f->color, 0.9f * (1 - p)));
            gfx_glow_ring(sx, sy, (int)(rr * 0.8f), 2, 128, csc(RGB(255, 255, 255), 0.35f * (1 - p)));
            gfx_glow_ex(sx, sy, rr, 128, csc(f->color, 0.25f * MINF(1, 180 / f->r) * (1 - p)));   // big waves: no screen wash
            break; }
        case FX_FLASH: gfx_rect_blend(0, 0, SCREEN_W, SCREEN_H, f->color, (int)(120 * (1 - p))); break;
        case FX_TEXT: gfx_text_center(sx, sy - (int)(p * 30), f->text, f->color); break;
        case FX_PIPE:     // warp: a ring of light widening on the floor (the motes are particles, pipe_burst)
            gfx_glow_ring(sx, sy, (int)(PIPE_R + p * 70), 3, 92, csc(f->color, 1 - p));
            gfx_glow_ex(sx, sy, (int)(PIPE_R * 2 * (1 - p)) + 2, 92, csc(f->color, 0.6f * (1 - p)));
            break;
        case FX_CORPSE: if (p < 0.25f || ((int)(f->life * 30) & 1)) gfx_sprite_ex(f->spr, sx, sy - (int)(p * 6), SPR_FLASH, f->flip); break;
        case FX_SPARK:
            gfx_line(sx, sy, sx - (int)(f->x2 * 0.035f), sy - (int)(f->y2 * 0.035f), f->color);
            gfx_rect(sx, sy, 2, 2, RGB(255, 255, 255));
            break;
        default: break;
        }
    }
    pfx_off();
    rg_cat(VC_NUMS);
    for (int i = 0; i < MAX_NUMS; i++) if (s_num[i].alive && (gfx_detail() < 2 || s_num[i].crit || s_num[i].kill || s_num[i].mine)) {   // detail 2+: crits, curses + damage you take
        char nb[12]; snprintf(nb, sizeof nb, "%d", s_num[i].value);   // kill = a Megid curse (0.9.32): the number 1.5x, "CURSED" under it
        int nx = (int)s_num[i].x - s_cam_x, ny = (int)s_num[i].y - s_cam_y;
        if (s_num[i].kill) { gfx_glow(nx, ny + 7, 20, RGB(70, 20, 110)); ny -= 3; }   // 1.5x size + a dark-violet halo behind
        gfx_dmgtext(nx, ny, nb, s_num[i].color, s_num[i].crit, s_num[i].kill ? 3 : 2);
        if (s_num[i].kill) gfx_dmgtext(nx, ny + 17, "CURSED", RGB(200, 120, 255), 0, 2);
    }
    rg_cat(VC_FX);
#define P_SX ((int)P.x - s_cam_x)
#define P_SY ((int)P.y - s_cam_y)
    // level-up and telepipe warp: a soft burst of light around you (were full-screen washes; no screen flashes, user 2026-12-10)
    pfx_on();
    if (s_lvl_flash > 0) { float k = s_lvl_flash / 0.35f; gfx_glow(P_SX, P_SY - 22, (int)(54 + 30 * (1 - k)), csc(RGB(255, 245, 200), 0.55f * k)); }
    if (s_pipe_flash > 0) { float k = MINF(1, s_pipe_flash / 0.3f); gfx_glow(P_SX, P_SY - 22, (int)(60 + 36 * (1 - k)), csc(pipe_color(), 0.5f * k)); }
    gfx_light_style(256, 0);   // HUD + menus: smooth as before
    if (s_cfg.area == AREA_CAVE && !s_raft && !opt_on(OPT_NOVIGNETTE)) gfx_vignette(110);   // the Cave's gloom (user: subtle, with an Options toggle)
    if (world_gpu) gfx_world_gpu(0); else gfx_gpu_hold(0);
    draw_low_hp();
    draw_hud();
    draw_edge_arrows();
    if (s_toast_t > 0 && s_toast && s_state == ST_RUN) {   // e.g. "Auto cast Photon Blast: ON", fades out
        int w = gfx_text_width(s_toast) + 40, x = (SCREEN_W - w) / 2, y = 96;
        gfx_panel_ex(x, y, w, 30, (int)MINF(230, s_toast_t * 400));
        gfx_text_center(SCREEN_W / 2, y + 7, s_toast, opt_on(OPT_AUTOPB) ? RGB(150, 255, 170) : RGB(255, 190, 170));
    }
    gfx_ui(1); draw_overlays(); gfx_ui(0);
}

// PC test: what the run holds right now, with damage per item (RS_LOADOUT; printed when an autoplay run is cut off)
void game_debug_loadout(void)
{
#ifndef NXDK
    if (getenv("RS_SIGLOG")) printf("sig (run end): %s triggers %d sum %.2f shifta %.1f medic %.1f\n", g_classes[s_cfg.cls].name, s_sig_n, s_sig_sum, P.shifta_t, P.medic_t);
    if (getenv("RS_SIGLOG")) { printf("PERKS"); for (int k = 0; k < 13; k++) printf(" %d", s_perk_n[k]); printf("  hp %.0f/%.0f spd %.1f lv %d\n", P.hp, P.maxhp, P.speed, P.level); }
    {   // every PC balance test: per slot item, damage, hits, casts, overkill
        for (int i = 0; i < P.nslots; i++) { int id = P.slots[i].id; printf("STAT slot %d %d %d dmg %.0f hits %u casts %u over %.0f\n", i, id, P.slots[i].evo, s_item_raw[id], s_item_hits[id], s_item_casts[id], s_item_over[id]); }
        if (s_appr_on) printf("APPROACH kills %d leaks %d spawned %d meandist %.1f t %.1f\n", s_appr_kills, s_appr_leaks, s_appr_spawned, s_appr_kills ? s_appr_dist / s_appr_kills : 0, s_time);
    }
    if (s_leapstat) for (int k = 0; k < 2; k++) {   // leaps that ended (a foe killed in the air counts nowhere)
        const unsigned *m = s_leaps[k].miss;
        printf("LEAP %s leaps %u slams %u rock %u push %u other %u stay %u far %.1f\n", k ? "Delsaber" : "Hildebear", s_leaps[k].slams + m[0] + m[1] + m[2],
            s_leaps[k].slams, m[LEAP_ROCK], m[LEAP_PUSH], m[LEAP_OTHER], s_leaps[k].stay, s_leaps[k].far); fflush(stdout);
    }
    if (getenv("RS_BURSTSTAT")) {   // promised - fired - running = rounds lost (those still waiting at the end are not)
        int running = 0;
        for (int i = 0; i < P.nslots; i++) if (P.slots[i].id == I_MECHGUN || P.slots[i].id == I_JUSTICE) running += P.slots[i].aux_n;
        printf("BURST promised %u fired %u running %d\n", s_burst_promised, s_burst_fired, running); fflush(stdout);
    }
    if (getenv("RS_NUMSTAT")) {   // every number asked for is one of: up for its whole time (shown), added to one already up (merged), pushed out early or never placed (dropped)
        unsigned n = s_numstat[0], mg = s_numstat[1], dr = s_numstat[2];
        printf("NUMSTAT all %u shown %u merged %u dropped %u (%.1f%%)\n", n, n - mg - dr, mg, dr, 100.0f * dr / MAXF(n, 1)); fflush(stdout);
    }
    if (s_crowd_n > 0) {   // RS_CROWD: one line per slot + Photon Blast total (tools/crowddps.sh)
        for (int i = 0; i < P.nslots; i++) printf("CROWD slot %d %d %d %.0f\n", i, P.slots[i].id, P.slots[i].evo, s_item_raw[P.slots[i].id]);
        printf("CROWD pb %d %d %.0f\nCROWD kills %d t %.1f\n", s_crowd_pb, s_pb_casts, s_pb_dmg, s_kills, s_time);
        fflush(stdout);
    }
    if (!getenv("RS_LOADOUT")) return;
    printf("loadout at %d:%02d (Lv%d, hp %.0f/%.0f, armor %.1f):\n", (int)s_time / 60, (int)s_time % 60, P.level, P.hp, P.maxhp, P.armor);
    for (int i = 0; i < P.nslots; i++) printf("  %s Lv%d%s %u dmg\n", item_slot_name(P.slots[i].id, P.slots[i].evo), P.slots[i].lv, P.slots[i].evo ? " EVO" : "", (unsigned)s_item_dmg[P.slots[i].id]);
    for (int g = 0; g < 2; g++) if (P.gear[g].id >= 0) printf("  %s Lv%d%s %u dmg\n", item_slot_name(P.gear[g].id, P.gear[g].evo), P.gear[g].lv, P.gear[g].evo ? " EVO" : "", (unsigned)s_item_dmg[P.gear[g].id]);
    fflush(stdout);
#endif
}

#ifndef NXDK
// PC dev (RS_WIDTHS): widest names the pause Equipment / Info windows can get, and the icon sizes
void recipes_debug_widths(void);
void game_debug_widths(void)
{
    char b[96]; int w;
    for (int col = 0; col < 2; col++) {
        int best = 0; char bn[96] = "";
        for (int i = 0; i < NUM_ITEMS; i++) {
            if ((col == 1) != is_gear(i)) continue;
            for (int e = 0; e < 3; e++) {
                if (e && item_is_combo(i)) break;
                if (e == 2 && evo2_of(i) < 0) break;
                snprintf(b, sizeof b, "%s Lv8", item_slot_name(i, e)); w = gfx_text_width(b);
                if (w > best) { best = w; snprintf(bn, sizeof bn, "%s", b); }
                if (w > 150) printf("  %s %d\n", b, w);
            }
        }
        printf("col %d widest %d: %s\n", col, best, bn);
    }
    int best = 0; const char *bn = "";
    for (int u = 0; u < NUM_UNITS; u++) for (int l = 1; l <= 6; l++) {
        const char *n = unit_name_lv(u, l > 5 ? 5 : l, l > 5); w = gfx_text_width(n);
        if (w > 120) printf("  %s %d\n", n, w);
        if (w > best) { best = w; bn = n; }
    }
    printf("units widest %d: %s\n", best, bn);
    int iw, ih;
    if (gfx_icon_size(item_icon_lv(I_SABER, 1, 0, 0), &iw, &ih)) printf("small item icon %dx%d\n", iw, ih);
    if (gfx_icon_size(item_icon_lv(I_SABER, 1, 0, 1), &iw, &ih)) printf("large item icon %dx%d\n", iw, ih);
    if (gfx_icon_size(unit_icon_lv(U_POWER, 1, 0), &iw, &ih)) printf("small unit icon %dx%d\n", iw, ih);
    printf("text cap: pixel %d\n", gfx_text_width("M"));
    recipes_debug_widths();
}
#endif
