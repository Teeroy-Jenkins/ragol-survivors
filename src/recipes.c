// Recipes (rare evolutions + combo rares) and the Recipe Book.
// The list is built from the item tables (ItemDef.evo_unit, g_combos), so new items / combos only need
// their table entries. Discovery is shared by every character (SaveData RSG5): a recipe shows up in the
// book once any of its parts was picked up in some run; the other parts and the result stay "???" until
// every part was picked up at least once. Level-ups use the same rule, but the offered item counts as seen.
#include "common.h"

#define ITEM_MAX_LV 8                      // = MAX_LV in game.c
#define UNIT_MAX_LV 5

Recipe g_recipes[MAX_RECIPES];
int g_nrecipes;

// SaveData.made bits: evolution = base item id, combo / set = result id (both < 64), second evolution 64 + g_evo2
// index, Heavenly 72 + unit, fused unit 84 + (fused - NUM_BASE_UNITS)
_Static_assert(NUM_ITEMS <= 64, "made[] keys: items must stay below 64");
_Static_assert(NUM_UNITS <= 32, "seen_units is 32 bits");
static void add(int type, int a, int b, int result, int key)
{
    if (g_nrecipes < MAX_RECIPES) g_recipes[g_nrecipes++] = (Recipe){ type, a, b, result, key };
}
void recipes_init(void)
{
    g_nrecipes = 0;
    for (int i = 0; i < NUM_ITEMS; i++)
        if (!item_is_combo(i) && g_items[i].evo_unit >= 0) add(RC_EVO, i, PART_UNIT + g_items[i].evo_unit, i, i);
    for (int e = 0; e < NUM_EVO2; e++) add(RC_EVO2, g_evo2[e].item, PART_UNIT + g_evo2[e].unit, g_evo2[e].item, 64 + e);
    for (int c = 0; c < NUM_COMBOS; c++) add(RC_COMBO, g_combos[c].a, g_combos[c].b, g_combos[c].result, g_combos[c].result);
    for (int u = 0; u < NUM_BASE_UNITS; u++) add(RC_UEVO, PART_UNIT + u, PART_REQ + g_units[u].req, PART_UNIT + u, 72 + u);
    for (int u = NUM_BASE_UNITS; u < NUM_UNITS; u++) add(RC_UCOMBO, PART_UNIT + g_units[u].lead, PART_UNIT + g_units[u].other, PART_UNIT + u, 84 + u - NUM_BASE_UNITS);
}

// ------------------------------------------------------------------ parts and discovery
static const char *req_name(int mask)
{
    switch (mask) {
    case REQ_ANY: return "Any rare item";
    case 1 << K_WEAPON: return "Rare melee weapon";
    case 1 << K_GUN: return "Rare gun";
    case 1 << K_TECH: return "Rare technique";
    case (1 << K_TECH) | (1 << K_TRAP): return "Rare tech or trap";
    case (1 << K_WEAPON) | (1 << K_GUN) | (1 << K_TRAP): return "Rare weapon, gun or trap";
    case 1 << K_ARMOR: return "Rare armor";
    case 1 << K_BARRIER: return "Rare barrier";
    default: return "Rare item";
    }
}
const char *req_short(int mask)   // inside the equation's part box
{
    switch (mask) {
    case REQ_ANY: return "ANY";
    case 1 << K_WEAPON: return "MELEE";
    case 1 << K_GUN: return "GUN";
    case 1 << K_TECH: return "TECH";
    case (1 << K_TECH) | (1 << K_TRAP): return "TECH";
    case (1 << K_WEAPON) | (1 << K_GUN) | (1 << K_TRAP): return "WPN";
    case 1 << K_ARMOR: return "ARMOR";
    case 1 << K_BARRIER: return "BARR";
    default: return "RARE";
    }
}
static const char *req_word(int mask)   // the kind under "Any" in a large part box
{
    switch (mask) {
    case REQ_ANY: return "Rare";
    case 1 << K_WEAPON: return "Melee";
    case 1 << K_GUN: return "Gun";
    case 1 << K_TECH: return "Tech";
    case (1 << K_TECH) | (1 << K_TRAP): return "Tech";
    case (1 << K_WEAPON) | (1 << K_GUN) | (1 << K_TRAP): return "Attack";   // melee, gun or trap ("Weapon" is too wide)
    case 1 << K_ARMOR: return "Armor";
    case 1 << K_BARRIER: return "Barrier";
    default: return "Rare";
    }
}
const char *part_name(int part)
{
    static char buf[4][40]; static int k;
    if (part >= PART_REQ) return req_name(part - PART_REQ);
    if (part >= PART_UNIT) { k = (k + 1) & 3; snprintf(buf[k], sizeof buf[k], "%s", unit_name_lv(part - PART_UNIT, 1, 0)); return buf[k]; }
    return g_items[part].name;
}
// the evolution an item part must be at (user 2026-12-12: combos need each part's highest evolution, so a part
// with a second evolution needs it); 0 = not an evolved-item part
int part_need_evo(const Recipe *r, int part)
{
    if (part >= PART_UNIT || r->type == RC_EVO) return 0;
    return r->type == RC_COMBO && evo2_of(part) >= 0 ? 2 : 1;
}
// how a part reads in a recipe: what the recipe needs of it
static const char *part_label(const Recipe *r, int part)
{
    static char buf[4][48]; static int k;
    if (part >= PART_REQ || part < PART_UNIT) {
        if (part < PART_UNIT && r->type != RC_EVO) return item_slot_name(part, part_need_evo(r, part));   // needs it evolved
        return part_name(part);
    }
    int u = part - PART_UNIT;
    if (r->type == RC_EVO2 || r->type == RC_UCOMBO) return unit_name_lv(u, 5, 1);    // needs it Heavenly
    if (r->type == RC_UEVO) { k = (k + 1) & 3; snprintf(buf[k], sizeof buf[k], "%s", unit_name_lv(u, UNIT_MAX_LV, 0)); return buf[k]; }
    return part_name(part);
}
// item parts need Lv8: shown in the max (yellow) tier, evolved parts red, the result red
int part_icon(int part, int large)
{
    if (part >= PART_REQ) return -1;
    return part >= PART_UNIT ? unit_icon(part - PART_UNIT, large) : item_icon_tier(part, 2, large);
}
static int part_icon_r(const Recipe *r, int part, int large)
{
    if (part < PART_UNIT && r->type != RC_EVO) return item_icon(part, part_need_evo(r, part), large);
    if (part >= PART_UNIT && part < PART_REQ && (r->type == RC_EVO2 || r->type == RC_UCOMBO || r->type == RC_UEVO))
        return unit_icon_tier(part - PART_UNIT, r->type == RC_UEVO ? 2 : 3, large);
    return part_icon(part, large);
}

static u8 *bit_of(int part, int *b)
{
    if (part >= PART_UNIT) { *b = part - PART_UNIT; return g_save.seen_units; }
    *b = part; return g_save.seen_items;
}
int part_seen(int part)
{
    if (part >= PART_REQ) return 1;
    int b; u8 *s = bit_of(part, &b);
    return (s[b >> 3] >> (b & 7)) & 1;
}
int part_mark_seen(int part)
{
    if (part < 0 || part >= PART_REQ || part_seen(part)) return 0;
    int b; u8 *s = bit_of(part, &b);
    s[b >> 3] |= (u8)(1 << (b & 7));
    return 1;
}

const char *recipe_result_name(const Recipe *r)
{
    switch (r->type) {
    case RC_EVO: return g_items[r->a].evo_name;
    case RC_EVO2: return g_evo2[r->key - 64].name;
    case RC_UEVO: return unit_name_lv(r->result - PART_UNIT, 5, 1);
    case RC_UCOMBO: return g_units[r->result - PART_UNIT].name;
    default: return g_items[r->result].name;
    }
}
const char *recipe_desc(const Recipe *r)
{
    static char buf[96];
    switch (r->type) {
    case RC_EVO: return g_items[r->a].evo_desc;
    case RC_EVO2: return g_evo2[r->key - 64].desc;
    case RC_UEVO: return g_units[r->result - PART_UNIT].heav;   // 0.9.5: its Heavenly perk on top (like an evolution's new effect)
    case RC_UCOMBO: unit_heav_stats(r->result - PART_UNIT, buf, sizeof buf); return buf;   // the Lv6 totals (0.9.32)
    default: return g_items[r->result].desc;
    }
}
const char *recipe_tag(const Recipe *r)
{
    static const char *t[] = { "EVOLVE", "COMBO", "EVOLVE II", "HEAVENLY", "FUSION" };
    if (r->type == RC_COMBO && item_is_set(r->result)) return "SET";
    return t[r->type];
}
u32 recipe_tag_color(const Recipe *r)
{
    switch (r->type) {
    case RC_EVO: case RC_EVO2: return RGB(230, 120, 110);
    case RC_UEVO: return RGB(255, 215, 120);
    case RC_UCOMBO: return RGB(240, 180, 90);
    default: return item_is_set(r->result) ? RGB(130, 200, 255) : RGB(200, 140, 240);
    }
}
int recipe_result_icon(const Recipe *r, int large)
{
    if (r->type == RC_UEVO || r->type == RC_UCOMBO) return unit_icon_tier(r->result - PART_UNIT, 3, large);
    return item_icon(r->result, r->type == RC_EVO2 ? 2 : 1, large);
}
// the second line under a recipe: what else it does
const char *recipe_note(const Recipe *r)
{
    switch (r->type) {
    case RC_EVO: return !is_gear_kind(g_items[r->a].kind) ? "Also x1.5 damage, +20% area, -15% cooldown."
                      : g_items[r->a].dmg > 0 ? "Its effect also deals x1.5 damage." : NULL;
    case RC_EVO2: return "Also +15% damage.";
    case RC_UEVO: { static char ub[112]; char t[96]; unit_heav_stats(r->result - PART_UNIT, t, sizeof t);   // 0.9.5: the Lv6 totals under it
        snprintf(ub, sizeof ub, "Also %s", t); return ub; }
    case RC_UCOMBO: { static char ub[96]; const UnitDef *u = &g_units[r->result - PART_UNIT];
        (void)u; snprintf(ub, sizeof ub, "Keeps both Heavenly perks; frees a unit slot."); return ub; }
    default:
        if (item_is_set(r->result)) return "Keeps both evolved effects; frees the barrier slot.";
        for (int c = 0; c < NUM_COMBOS; c++) if (g_combos[c].result == r->result && g_combos[c].keeps) {
            static char buf[128];
            snprintf(buf, sizeof buf, "Keeps: %s", g_combos[c].keeps);
            return buf;
        }
        return "The two parts fuse into one, freeing a slot.";
    }
}
int recipe_has(const Recipe *r, int part) { return r->a == part || r->b == part; }
static int seen_or(int part, int extra) { return part == extra || part_seen(part); }
int recipe_known(const Recipe *r, int extra) { return seen_or(r->a, extra) || seen_or(r->b, extra); }
int recipe_revealed(const Recipe *r, int extra) { return seen_or(r->a, extra) && seen_or(r->b, extra); }
int recipe_made(const Recipe *r) { int k = r->key; return (g_save.made[k >> 3] >> (k & 7)) & 1; }
// level-up preview (user 2026-12-12): only recipes the player has discovered parts of. "Seen" = picked up in this
// run or an earlier one (the offered item does NOT count). Evolutions / Heavenly: at least one real part seen;
// combos / fusions: every part seen; second evolutions: the first evolution of that item was made once.
int recipe_levelup_shown(const Recipe *r)
{
#define REAL_SEEN(p) ((p) < PART_REQ && part_seen(p))
    switch (r->type) {
    case RC_EVO: case RC_UEVO: return REAL_SEEN(r->a) || REAL_SEEN(r->b);
    case RC_EVO2:
        for (int i = 0; i < g_nrecipes; i++)
            if (g_recipes[i].type == RC_EVO && g_recipes[i].a == r->a) return recipe_made(&g_recipes[i]);
        return 0;
    default:   // combos that need a second evolution: shown once that second evolution was made
        if (!part_seen(r->a) || !part_seen(r->b)) return 0;
        for (int k = 0; k < 2; k++) {
            int p = k ? r->b : r->a, e = part_need_evo(r, p) > 1 ? evo2_of(p) : -1;
            if (e >= 0) for (int i = 0; i < g_nrecipes; i++)
                if (g_recipes[i].type == RC_EVO2 && g_recipes[i].key == 64 + e && !recipe_made(&g_recipes[i])) return 0;
        }
        return 1;
    }
#undef REAL_SEEN
}
void recipe_mark_made(const Recipe *r) { int k = r->key; g_save.made[k >> 3] |= (u8)(1 << (k & 7)); }
int book_revealed_count(void)
{
    int n = 0;
    for (int i = 0; i < g_nrecipes; i++) n += recipe_revealed(&g_recipes[i], -1);
    return n;
}

// ------------------------------------------------------------------ run state
// level held (items: Lv, units: Lv) and whether it meets what this recipe needs of it
int part_held(const Recipe *r, int part, const BookRun *run, int *ok)
{
    int lv = 0, good = 0;
    if (run) {
        if (part >= PART_REQ) {   // any held evolved item of these kinds
            for (int i = 0; i < NUM_ITEMS; i++)
                if (run->lv[i] && run->evo[i] && ((part - PART_REQ) >> g_items[i].kind & 1)) { lv = 1; good = 1; break; }
        } else if (part >= PART_UNIT) {
            int u = part - PART_UNIT;
            lv = run->unit_lv[u];
            good = r->type == RC_EVO ? lv > 0 : r->type == RC_UEVO ? lv >= UNIT_MAX_LV : run->unit_evo[u];
            if (run->unit_infused[u] && r->type == RC_UCOMBO) good = 0;   // already inside a fused unit: never an ingredient (0.9.3)
        } else {
            lv = run->lv[part];
            good = r->type == RC_EVO ? lv >= run->maxlv : run->evo[part] >= part_need_evo(r, part);
        }
    }
    if (ok) *ok = good;
    return lv;
}
int recipe_done_in_run(const Recipe *r, const BookRun *run)
{
    if (!run) return 0;
    switch (r->type) {
    case RC_EVO: return run->evo[r->a] > 0;
    case RC_EVO2: return run->evo[r->a] > 1;
    case RC_UEVO: return run->unit_evo[r->result - PART_UNIT];
    case RC_UCOMBO: return run->unit_lv[r->result - PART_UNIT] > 0;
    default: return run->lv[r->result] > 0;
    }
}
int recipe_ready_in_run(const Recipe *r, const BookRun *run)
{
    int oa, ob;
    if (!run || recipe_done_in_run(r, run)) return 0;
    if (r->type == RC_EVO2 && !run->evo[r->a]) return 0;
    part_held(r, r->a, run, &oa); part_held(r, r->b, run, &ob);
    return oa && ob;
}
int recipe_ready_list(const BookRun *run, int *out, int max)
{
    int n = 0;
    for (int i = 0; i < g_nrecipes && n < max; i++) if (recipe_ready_in_run(&g_recipes[i], run)) out[n++] = i;
    return n;
}
static int part_allowed(int part, const BookRun *run)
{
    if (part >= PART_REQ) return 1;
    if (part >= PART_UNIT) return run->unit_allowed[part - PART_UNIT] || run->unit_lv[part - PART_UNIT];
    return run->allowed[part] || run->lv[part];
}
static int recipe_allowed(const Recipe *r, const BookRun *run)
{
    if (!run) return 1;
    return part_allowed(r->a, run) && part_allowed(r->b, run);
}

// ------------------------------------------------------------------ equation drawing
static void unknown_box(int cx, int cy, int large)
{
    int w = large ? 38 : 24, h = large ? 32 : 20, x = cx - w / 2, y = cy - h / 2;
    gfx_rect(x, y, w, h, RGB(16, 22, 38));
    gfx_frame(x, y, w, h, RGB(70, 85, 120));
    gfx_glyph_center(x, y, w, h, '?', RGB(150, 165, 200));
}
static void req_box(int part, int cx, int cy, int large, int alpha)   // "any rare <kind>": a red-rimmed label box
{
    // large: wider than an icon (into the gaps) so "Barrier" fits unsqueezed
    int w = large ? 46 : 24, h = large ? 32 : 20, x = cx - w / 2, y = cy - h / 2;
    const char *t = req_short(part - PART_REQ);
    gfx_rect(x, y, w, h, RGB(30, 12, 14));
    gfx_frame(x, y, w, h, alpha > 200 ? COL_TIER_RED : RGB(120, 60, 60));
    u32 tc = alpha > 200 ? RGB(255, 200, 190) : RGB(170, 130, 130);
    if (large) {   // two lines in the smooth small font: "Any" over the kind (user 2026-12-13: never squeezed)
        // centred by the inked pixels (the font's advance adds space on the right); the 1-px shadow counts
        const char *ln[2] = { "Any", req_word(part - PART_REQ) };
        int l[2], r[2], t[2], b[2], step = gfx_ftext_cap(FA_SMALL) + 4;
        for (int i = 0; i < 2; i++) gfx_ftext_ink(FA_SMALL, ln[i], &l[i], &r[i], &t[i], &b[i]);
        int top = t[0], bot = MAXF(b[0], b[1] + step) + 1;   // block: line 1 ink top .. line 2 ink bottom + shadow
        int y0 = cy - (top + bot + 1) / 2;
        for (int i = 0; i < 2; i++)
            gfx_ftext_ex(FA_SMALL, cx - (l[i] + r[i] + 2) / 2, y0 + i * step, ln[i], tc, 256, 1);
        return;
    }
    gfx_tiny_fit(cx, cy, w, h, 2, t, tc);
}
static void part_cell(const Recipe *r, int part, int cx, int cy, int extra, const BookRun *run, int large)
{
    if (!seen_or(part, extra)) { unknown_box(cx, cy, large); return; }
    int ok, lv = part_held(r, part, run, &ok), ic = part_icon_r(r, part, large);
    int alpha = !run || part == extra ? 256 : ok ? 256 : lv ? 210 : 110;
    if (part >= PART_REQ) req_box(part, cx, cy, large, alpha);
    else if (ic >= 0) gfx_icon(ic, cx, cy, alpha);
    else {   // no picture yet (new items / fused units): the name's first letters
        int w = large ? 38 : 24, h = large ? 32 : 20, x = cx - w / 2, y = cy - h / 2;
        const char *nm = part >= PART_UNIT ? unit_name_lv(part - PART_UNIT, 1, 0) : g_items[part].name;
        char ab[3] = { nm[0], nm[1], 0 };
        gfx_rect(x, y, w, h, RGB(16, 22, 38)); gfx_frame(x, y, w, h, RGB(120, 140, 180));
        gfx_tiny(cx - gfx_tiny_width(ab, large ? 2 : 1) / 2, cy - (large ? 5 : 3), ab, RGB(230, 235, 250), large ? 2 : 1);
    }
    if (run && ok) {   // a green tick in the corner: this part is ready
        int s = large ? 7 : 5, x = cx + (large ? 13 : 8), y = cy + (large ? 10 : 6);
        gfx_rect(x - 1, y - 1, s + 2, s + 2, RGB(5, 20, 10));
        gfx_rect(x, y, s, s, RGB(110, 235, 120));
    }
}
int equation_width(int large) { return large ? 3 * 42 + 2 * 18 : 3 * 26 + 2 * 14; }
int draw_equation(int x, int cy, const Recipe *r, int extra, const BookRun *run, int large)
{
    int S = large ? 42 : 26, G = large ? 18 : 14, ty = cy - 8;
    u32 op = RGB(150, 170, 210);
    part_cell(r, r->a, x + S / 2, cy, extra, run, large);
    gfx_text_center(x + S + G / 2, ty, "+", op);
    part_cell(r, r->b, x + S + G + S / 2, cy, extra, run, large);
    gfx_text_center(x + 2 * S + G + G / 2, ty, "=", op);
    int rx = x + 2 * S + 2 * G + S / 2;
    if (recipe_revealed(r, extra)) {
        int ready = recipe_ready_in_run(r, run), done = recipe_done_in_run(r, run);
        if (ready) gfx_glow(rx, cy, large ? 26 : 16, RGB(120, 40, 30));
        int ic = recipe_result_icon(r, large);
        if (ic >= 0) gfx_icon(ic, rx, cy, !run || ready || done ? 256 : 170);
        else {
            int w = large ? 38 : 24, h = large ? 32 : 20, bx = rx - w / 2, by = cy - h / 2;
            const char *nm = recipe_result_name(r); char ab[3] = { nm[0], nm[1], 0 };
            if (!strncmp(nm, "Heavenly/", 9)) { ab[0] = 'H'; ab[1] = nm[9]; }
            gfx_rect(bx, by, w, h, RGB(30, 12, 14)); gfx_frame(bx, by, w, h, COL_TIER_RED);
            gfx_tiny(rx - gfx_tiny_width(ab, large ? 2 : 1) / 2, cy - (large ? 5 : 3), ab, RGB(255, 210, 200), large ? 2 : 1);
        }
    } else unknown_box(rx, cy, large);
    return equation_width(large);
}

// "Saber Lv8 + Power unit" (run: "Saber 6/8 + Power unit") with per-part colours; returns the end x
int draw_recipe_needs(int x, int y, const Recipe *r, int extra, const BookRun *run, int progress)
{
    const u32 C_OK = RGB(120, 235, 140), C_PART = RGB(215, 222, 238), C_NO = RGB(120, 130, 150), C_OP = RGB(130, 150, 190);
    char buf[64];
    for (int k = 0; k < 2; k++) {
        int p = k ? r->b : r->a;
        if (k) { gfx_text(x, y, "+", C_OP); x += gfx_text_width("+") + 6; }
        if (!seen_or(p, extra)) { gfx_text(x, y, "???", C_NO); x += gfx_text_width("???") + 6; continue; }
        int ok, lv = part_held(r, p, run, &ok);
        if (p >= PART_UNIT || r->type != RC_EVO) snprintf(buf, sizeof buf, "%s", part_label(r, p));
        else if (!run) snprintf(buf, sizeof buf, "%s Lv%d", part_name(p), ITEM_MAX_LV);
        else if (lv && progress) snprintf(buf, sizeof buf, "%s %d/%d", part_name(p), lv, run->maxlv);
        else snprintf(buf, sizeof buf, "%s Lv%d", part_name(p), run->maxlv);
        gfx_text(x, y, buf, !run ? C_PART : ok ? C_OK : lv || p == extra ? C_PART : C_NO);
        x += gfx_text_width(buf) + 6;
    }
    return x;
}

// ------------------------------------------------------------------ the book
// Two lists side by side: Evolutions (evolve, evolve II, Heavenly) left, Combos (combos, gear sets, unit fusions)
// right, each A-Z and scrolled on its own. A filter bar sits above them: Up from a list's first row reaches it,
// Left / Right there switch filters; LT / RT switch filters from anywhere. A (main menu) / X (both): full path
// (the evolutions a combo needs, then the combo). Undiscovered recipes are listed as ??? at the end.
enum { F_RUN, F_ALL, F_HUNTER, F_RANGER, F_FORCE, F_WEAPONS, F_TECHS, F_GEAR, F_UNITS, NUM_FILTERS };
static const char *const s_fname[NUM_FILTERS] = { "This run", "All", "Hunter", "Ranger", "Force", "Weapons", "Techs", "Armors/Barriers", "Units" };

static const BookRun *s_run;
static int s_filter = F_ALL, s_focus = 1;             // s_focus 0 = filter bar, 1 = the lists
static int s_side, s_sel[2], s_top[2], s_vis = 8, s_path;
static int s_lrect[2][4];   // each list's first row x, y, width + rows height as drawn last frame (mouse wheel)
#define BOOK_ROW 24
static int s_list[2][MAX_RECIPES], s_nlist[2];
static char s_key[MAX_RECIPES][40];         // sort key (a copy: unit names come from rotating buffers)
static u8 s_grp[MAX_RECIPES];               // 0 revealed, 1 a part found, 2 unknown

static int is_unit_rc(const Recipe *r) { return r->type == RC_UEVO || r->type == RC_UCOMBO; }
static int book_side(const Recipe *r) { return r->type == RC_COMBO || r->type == RC_UCOMBO; }
// the item kinds (K_* bits) a unit raises damage, cooldown or area of
static int unit_benefit(int u)
{
    if (unit_is_fused(u)) return unit_benefit(g_units[u].lead) | unit_benefit(g_units[u].other);
    switch (u) {
    case U_POWER: return (1 << K_WEAPON) | (1 << K_GUN) | (1 << K_TRAP);
    case U_MIND: case U_TP: return 1 << K_TECH;
    case U_ARMS: return 1 << K_GUN;
    case U_BATTLE: return 1 << K_WEAPON;
    case U_TECHNIQUE: return (1 << K_TECH) | (1 << K_TRAP);
    case U_LUCK: return (1 << K_WEAPON) | (1 << K_GUN) | (1 << K_TECH) | (1 << K_TRAP);   // crits: every attack
    default: return 0;   // Legs, HP, Ability, Mag Booster
    }
}
static int recipe_benefit(const Recipe *r)
{
    return is_unit_rc(r) ? unit_benefit(r->result - PART_UNIT) : 1 << g_items[r->result].kind;
}
static int filter_pass(const Recipe *r, int f)
{
    int m = recipe_benefit(r), u = is_unit_rc(r);
    switch (f) {
    case F_HUNTER: return m >> K_WEAPON & 1;   // the role's kind (role_kind)
    case F_RANGER: return m >> K_GUN & 1;
    case F_FORCE: return m >> K_TECH & 1;
    case F_WEAPONS: return !u && (m & ((1 << K_WEAPON) | (1 << K_GUN) | (1 << K_TRAP)));   // traps too (user 2026-12-11)
    case F_TECHS: return !u && (m & (1 << K_TECH));
    case F_GEAR: return !u && (m & ((1 << K_ARMOR) | (1 << K_BARRIER)));
    case F_UNITS: return u;
    default: return 1;
    }
}
static int run_rank(const Recipe *r)        // this-run order: ready, in progress, done
{
    if (recipe_ready_in_run(r, s_run)) return 0;
    if (recipe_done_in_run(r, s_run)) return 2;
    return 1;
}
static int in_this_run(const Recipe *r)
{
    if (!recipe_allowed(r, s_run)) return 0;
    if (recipe_done_in_run(r, s_run)) return 1;
    // an item part held (units alone would pull in every recipe that uses them)
    if (is_unit_rc(r)) return (r->a >= PART_UNIT && r->a < PART_REQ && s_run->unit_lv[r->a - PART_UNIT]) ||
                              (r->b >= PART_UNIT && r->b < PART_REQ && s_run->unit_lv[r->b - PART_UNIT]);
    return (r->a < PART_UNIT && s_run->lv[r->a]) || (r->b < PART_UNIT && s_run->lv[r->b]);
}
static void make_keys(void)
{
    for (int i = 0; i < g_nrecipes; i++) {
        const Recipe *r = &g_recipes[i];
        int g = recipe_revealed(r, -1) ? 0 : recipe_known(r, -1) ? 1 : 2;
        const char *k = g == 1 ? part_name(part_seen(r->a) && r->a < PART_REQ ? r->a : r->b) : recipe_result_name(r);
        s_grp[i] = (u8)g;
        snprintf(s_key[i], sizeof s_key[i], "%s", k);
    }
}
static int ci_cmp(const char *a, const char *b)   // case-blind A-Z (nxdk has no strcasecmp)
{
    for (;; a++, b++) {
        int ca = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, cb = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if (ca != cb || !ca) return ca - cb;
    }
}
static int rc_cmp(int x, int y)
{
    if (s_filter == F_RUN) { int d = run_rank(&g_recipes[x]) - run_rank(&g_recipes[y]); if (d) return d; }
    if (s_grp[x] != s_grp[y]) return s_grp[x] - s_grp[y];
    int d = ci_cmp(s_key[x], s_key[y]);
    return d ? d : x - y;
}
static void build_list(void)
{
    s_nlist[0] = s_nlist[1] = 0;
    for (int i = 0; i < g_nrecipes; i++) {
        const Recipe *r = &g_recipes[i];
        if (s_filter == F_RUN ? !s_run || !in_this_run(r) : !filter_pass(r, s_filter)) continue;
        int s = book_side(r);
        int *L = s_list[s], n = s_nlist[s]++;
        while (n > 0 && rc_cmp(L[n - 1], i) > 0) { L[n] = L[n - 1]; n--; }   // insertion sort (<= 128)
        L[n] = i;
    }
    for (int s = 0; s < 2; s++) if (s_sel[s] >= s_nlist[s]) s_sel[s] = s_nlist[s] ? s_nlist[s] - 1 : 0;
}
static void clamp_top(int s);
static const Recipe *cur_recipe(void)
{
    return s_nlist[s_side] && s_sel[s_side] < s_nlist[s_side] ? &g_recipes[s_list[s_side][s_sel[s_side]]] : NULL;
}
int book_sel_recipe(void)   // the highlighted recipe (g_recipes index), -1 on the filter bar
{
    return s_focus && cur_recipe() ? s_list[s_side][s_sel[s_side]] : -1;
}
static void set_filter(int f)
{
    s_filter = f; s_sel[0] = s_sel[1] = s_top[0] = s_top[1] = 0; s_path = 0;
    build_list();
    if (!s_nlist[s_side] && s_nlist[!s_side]) s_side = !s_side;
}
void book_open(const BookRun *run)
{
    s_run = run; s_side = 0; s_focus = 1; s_path = 0;
    make_keys();
    set_filter(run ? F_RUN : F_ALL);
#ifndef NXDK
    // PC screenshots: RS_BOOK=filter,side,sel,path,focus (filter = F_* index)
    if (getenv("RS_BOOK")) {
        int f = F_ALL, sd = 0, sl = 0, pa = 0, fo = 1;
        sscanf(getenv("RS_BOOK"), "%d,%d,%d,%d,%d", &f, &sd, &sl, &pa, &fo);
        set_filter(CLAMP(f, 0, NUM_FILTERS - 1)); s_side = sd & 1; s_sel[s_side] = sl; s_focus = fo;
        build_list(); s_vis = 7; clamp_top(s_side); s_path = pa;
    }
#endif
}
// the recipe that makes this part of r (its evolution / Heavenly unit), -1 none
static int sub_recipe(const Recipe *r, int part)
{
    if (r->type != RC_COMBO && r->type != RC_EVO2 && r->type != RC_UCOMBO) return -1;
    for (int i = 0; i < g_nrecipes; i++) {
        const Recipe *q = &g_recipes[i];
        if (part < PART_UNIT && q->type == (part_need_evo(r, part) > 1 ? RC_EVO2 : RC_EVO) && q->a == part) return i;
        if (part >= PART_UNIT && part < PART_REQ && q->type == RC_UEVO && q->result == part) return i;
    }
    return -1;
}
static int has_path(const Recipe *r) { return r && recipe_known(r, -1) && (sub_recipe(r, r->a) >= 0 || sub_recipe(r, r->b) >= 0); }
static void clamp_top(int s)
{
    if (s_sel[s] < s_top[s]) s_top[s] = s_sel[s];
    if (s_sel[s] >= s_top[s] + s_vis) s_top[s] = s_sel[s] - s_vis + 1;
    if (s_top[s] > MAXF(0, s_nlist[s] - s_vis)) s_top[s] = MAXF(0, s_nlist[s] - s_vis);
}
int book_update(const Input *in)
{
    build_list();
    int ofilter = s_filter, ofocus = s_focus, oside = s_side, osel = s_sel[s_side], opath = s_path;
    int nf = NUM_FILTERS - (s_run ? 0 : 1), f0 = s_run ? 0 : 1;   // the main menu has no "This run"
    int fi = s_filter - f0;
    if (in->lt) fi = (fi + nf - 1) % nf;
    if (in->rt) fi = (fi + 1) % nf;
    // mouse: tabs 90 + filter, rows 100 + row (left) / 200 + row (right)
    if (in->hot >= 90 && in->hot < 90 + NUM_FILTERS) { s_focus = 0; if (in->click) fi = in->hot - 90 - f0; }
    if (in->hot >= 100 && in->hot < 300) {
        int s = in->hot >= 200, k = in->hot - (s ? 200 : 100);
        if (s_top[s] + k < s_nlist[s]) { s_focus = 1; s_side = s; s_sel[s] = s_top[s] + k; if (in->click && has_path(cur_recipe()) && !s_run) s_path = !s_path; }
    }
    // mouse wheel over a list (PC): scroll it, the row under the pointer becomes the selection
    int wheeled = 0;
    if (in->wheel)
        for (int s = 0; s < 2; s++) {
            const int *R = s_lrect[s];
            int n = s_nlist[s];
            if (!n || in->mouse_x < R[0] || in->mouse_x >= R[0] + R[2] || in->mouse_y < R[1] - 20 || in->mouse_y >= R[1] + R[3]) continue;
            s_top[s] = CLAMP(s_top[s] + in->wheel * wheel_step(s_vis), 0, MAXF(0, n - s_vis));
            int k = CLAMP((in->mouse_y - R[1]) / BOOK_ROW, 0, s_vis - 1);
            s_focus = 1; s_side = s; s_sel[s] = MINF(s_top[s] + k, n - 1);
            wheeled = 1;
        }
    if (!s_focus) {
        if (in->left) fi = (fi + nf - 1) % nf;
        if (in->right) fi = (fi + 1) % nf;
        if ((in->down || (in->a && !s_run)) && (s_nlist[0] || s_nlist[1])) { s_focus = 1; if (!s_nlist[s_side]) s_side = !s_side; }
    } else {
        int n = s_nlist[s_side];
        if (in->up) { if (s_sel[s_side] > 0) s_sel[s_side]--; else s_focus = 0; }
        if (in->down && s_sel[s_side] < n - 1) s_sel[s_side]++;
        if ((in->left && s_side == 1) || (in->right && s_side == 0)) {
            int t = !s_side;
            if (s_nlist[t]) {   // keep the same screen row
                int row = s_sel[s_side] - s_top[s_side];
                s_sel[t] = CLAMP(s_top[t] + row, 0, s_nlist[t] - 1);
                s_side = t;
            }
        }
        if ((in->x || (in->a && !s_run)) && has_path(cur_recipe())) s_path = !s_path;
    }
    if (fi + f0 != s_filter) set_filter(fi + f0);
    for (int s = 0; s < 2; s++) clamp_top(s);
    if (s_focus != ofocus || s_side != oside || s_sel[s_side] != osel || s_filter != ofilter) { s_path = 0; if (!wheeled) audio_sfx(SFX_MOVE); }
    else if (s_path != opath) audio_sfx(SFX_CONFIRM);
    if (in->b || in->start || in->pause) { audio_sfx(SFX_BACK); return 1; }
    return 0;
}

// text cut to fit w (adds ".."), returns its width
static int text_fit(int x, int y, const char *s, int w, u32 c, int shadow)
{
    if (gfx_text_width(s) > w && gfx_text_width_condensed(s) <= w) {   // 0.9.32: condensed before cutting
        gfx_text_fit(x, y, s, c, w); return gfx_text_width_condensed(s);
    }
    char buf[128]; snprintf(buf, sizeof buf, "%s", s);
    if (gfx_text_width(buf) > w) {
        int n = (int)strlen(buf);
        while (n > 1 && (buf[n] = 0, gfx_text_width(buf) + gfx_text_width("..") > w)) n--;
        strcat(buf, "..");
    }
    if (shadow) gfx_text_shadow(x, y, buf, c); else gfx_text(x, y, buf, c);
    return gfx_text_width(buf);
}
// the kind tag at a row's right end (g: 0 revealed, 1 known), NULL when it is the list's plain kind
static const char *row_tag(const Recipe *r, int g)
{
    if (g > 1 || r->type == RC_EVO || (r->type == RC_COMBO && !item_is_set(r->result))) return NULL;
    return r->type == RC_EVO2 ? "EVO II" : recipe_tag(r);
}
static int row_room(int w, const char *tag) { return w - 32 - 6 - (tag ? gfx_tiny_width(tag, 2) + 4 : 0); }   // for the name, in a row w wide
static int list_w(int s, int iw) { return (iw - 8) / 2 + (s ? -14 : 14); }   // Evolutions a little wider: "Rare weapon, gun or trap" next to HEAVENLY
static void draw_row(const Recipe *r, int x, int y, int w, int h, int on, int dim, float t)
{
    int cy = y + h / 2, g = recipe_revealed(r, -1) ? 0 : recipe_known(r, -1) ? 1 : 2;
    if (on) { if (dim) gfx_frame(x, y, w, h, RGB(90, 120, 170)); else gfx_cursor(x, y, w, h, t); }
    if (g == 0) {
        int ic = recipe_result_icon(r, 0);
        if (ic >= 0) gfx_icon(ic, x + 14, cy, 256); else unknown_box(x + 14, cy, 0);
    } else unknown_box(x + 14, cy, 0);
    if (s_run && recipe_done_in_run(r, s_run)) {   // made this run: the green tick of the equations
        gfx_rect(x + 21, cy + 5, 7, 7, RGB(5, 20, 10)); gfx_rect(x + 22, cy + 6, 5, 5, RGB(110, 235, 120));
    }
    // right side: READY (blinks) or the kind tag when it isn't the list's plain kind
    const char *tag = row_tag(r, g); u32 tc = recipe_tag_color(r);
    if (s_run && recipe_ready_in_run(r, s_run)) { tag = ((int)(t * 3) & 1) ? "READY" : NULL; tc = RGB(255, 110, 90); if (!tag) tag = " "; }
    if (tag) gfx_tiny(x + w - 6 - gfx_tiny_width(tag, 2), cy - 5, tag, tc, 2);
    int nx = x + 32, nw = row_room(w, tag);
    if (g == 0) text_fit(nx, cy - 8, recipe_result_name(r), nw, COL_TIER_RED, 1);
    else {
        int tw = text_fit(nx, cy - 8, "???", nw, RGB(150, 160, 185), 1);
        if (g == 1) {   // the part already found
            u32 hc = on && !dim ? RGB(180, 190, 215) : RGB(105, 115, 140);   // lighter on the blue cursor
            char buf[48]; int p = part_seen(r->a) && r->a < PART_REQ ? r->a : r->b;
            snprintf(buf, sizeof buf, "- %s", part_name(p));
            if (p >= PART_REQ) gfx_ftext_ex(FA_SMALL, nx + tw + 6, cy - 4, buf, hc, 256, 0);   // a kind of rare, not a name: small, the longest is too wide for the big font
            else text_fit(nx + tw + 6, cy - 8, buf, nw - tw - 6, hc, 0);
        }
    }
}
static void draw_list(int s, int x, int y, int w, int h, float t)
{
    const int ROW = BOOK_ROW, HEAD = 20;
    char buf[48];
    int on = s_side == s;
    gfx_rect_blend(x, y, w, h, RGB(0, 0, 0), 70);
    gfx_frame(x, y, w, h, on && s_focus ? RGB(110, 150, 215) : RGB(45, 60, 92));
    int found = 0;
    for (int i = 0; i < s_nlist[s]; i++) found += s_grp[s_list[s][i]] == 0;
    gfx_text_shadow(x + 8, y + 3, s ? "Combos" : "Evolutions", s ? RGB(200, 140, 240) : RGB(230, 120, 110));
    snprintf(buf, sizeof buf, "%d / %d", found, s_nlist[s]);
    gfx_text(x + w - 8 - gfx_text_width(buf), y + 3, buf, RGB(130, 145, 175));
    int ly = y + HEAD, n = s_nlist[s];
    gfx_ui_origin(&s_lrect[s][0], &s_lrect[s][1]);   // (frame pixels, as the mouse: it was off by the column's left edge)
    s_lrect[s][0] += x; s_lrect[s][1] += ly; s_lrect[s][2] = w; s_lrect[s][3] = s_vis * ROW;
    for (int k = 0; k < s_vis && s_top[s] + k < n; k++) {
        int i = s_top[s] + k, ry = ly + k * ROW;
        if (k & 1) gfx_rect_blend(x + 2, ry, w - 4, ROW, RGB(255, 255, 255), 8);
        ui_hot(x + 2, ry, w - 4, ROW, (s ? 200 : 100) + k);
        draw_row(&g_recipes[s_list[s][i]], x + 2, ry, w - 4, ROW, on && i == s_sel[s], !s_focus, t);
    }
    if (!n) gfx_text(x + 10, ly + 6, s_filter == F_RUN ? "Nothing yet this run" : "None here", RGB(110, 120, 145));
    // scroll bar
    if (n > s_vis) {
        int bh = s_vis * ROW, th = MAXF(10, bh * s_vis / n), ty = ly + (bh - th) * s_top[s] / (n - s_vis);
        gfx_rect(x + w - 4, ly, 2, bh, RGB(30, 40, 62));
        gfx_rect(x + w - 4, ty, 2, th, RGB(130, 165, 220));
    }
}
static void draw_detail(int x, int y, int w, int h)
{
    gfx_panel_ex(x, y, w, h, 200);
    const Recipe *r = cur_recipe();
    if (!r) return;
    int ix = x + 10;
    if (s_path) {   // the full path: each sub-recipe, then this one
        // each part's evolution (a second evolution: its first evolution, then the second), then this recipe
        int list[5], nl = 0, n = 1;
        for (int k = 0; k < 2; k++) {
            int p = k ? r->b : r->a, sr = sub_recipe(r, p);
            if (sr < 0 || (k && sr == sub_recipe(r, r->a))) continue;
            if (g_recipes[sr].type == RC_EVO2)
                for (int i = 0; i < g_nrecipes; i++) if (g_recipes[i].type == RC_EVO && g_recipes[i].a == p) { list[nl++] = i; break; }
            list[nl++] = sr;
        }
        int rows = nl + 1, step = rows > 3 ? 24 : 27, ry = y + (h - ((rows - 1) * step + 20)) / 2 + 10;   // rows centred
        for (int k = 0; k <= nl; k++) {
            const Recipe *q = k < nl ? &g_recipes[list[k]] : r;
            char num[12]; snprintf(num, sizeof num, "%d.", n++);
            gfx_text(ix, ry - 8, num, RGB(130, 145, 175));
            int ex = ix + 20;
            draw_equation(ex, ry, q, -1, s_run, 0);
            int tx = ex + equation_width(0) + 12;
            const char *nm = recipe_revealed(q, -1) ? recipe_result_name(q) : "???";
            int tw = text_fit(tx, ry - 8, nm, 170, recipe_revealed(q, -1) ? COL_TIER_RED : RGB(150, 160, 185), 1);
            gfx_text(tx + tw + 8, ry - 8, "=", RGB(130, 150, 190));
            draw_recipe_needs(tx + tw + 24, ry - 8, q, -1, s_run, 1);
            ry += step;
        }
        gfx_tiny(x + w - 10 - gfx_tiny_width("FULL PATH", 2), rows > 3 ? y + 6 : y + h - 14, "FULL PATH", RGB(120, 235, 140), 2);   // 4 rows: top right, clear of the last row
        return;
    }
    int y0 = y + (h - 79) / 2 - 6;   // the block (name line .. second text line, 79 px) centred
    int cy = y0 + 24, ex = ix + 2, tx = ex + equation_width(1) + 14;
    draw_equation(ex, cy, r, -1, s_run, 1);
    int rev = recipe_revealed(r, -1), known = recipe_known(r, -1);
    text_fit(tx, y0 + 6, rev ? recipe_result_name(r) : "???", x + w - tx - 90, rev ? COL_TIER_RED : RGB(150, 160, 185), 1);
    const char *kind = recipe_tag(r);
    gfx_tiny(x + w - 10 - gfx_tiny_width(kind, 2), y0 + 9, kind, recipe_tag_color(r), 2);
    if (known) draw_recipe_needs(tx, y0 + 26, r, -1, s_run, 1);
    int dy = y0 + 50;
    if (rev) {
        text_fit(ix, dy, recipe_desc(r), w - 20, RGB(235, 225, 215), 1);
        const char *l2 = recipe_note(r);
        if (l2) text_fit(ix, dy + 19, l2, w - 20 - (has_path(r) ? 120 : 0), RGB(170, 160, 175), 0);
    } else if (known) {
        gfx_text_shadow(ix, dy, "Pick up every part once (any run, any character)", RGB(200, 205, 220));
        gfx_text(ix, dy + 19, "to reveal this recipe.", RGB(170, 175, 195));
    } else {
        gfx_text_shadow(ix, dy, "Not found yet. Pick up any of its parts in a run", RGB(200, 205, 220));
        gfx_text(ix, dy + 19, "to add it to the book.", RGB(170, 175, 195));
    }
    if (has_path(r)) {
        char hint[40];
        const char *k = s_run ? "X" : "A";
        snprintf(hint, sizeof hint, "%s:Full path", k);
        gfx_prompts(x + w - 10 - (gfx_key_width(k[0]) + 4 + gfx_text_width("Full path")) / 2, y + h - 22, hint);
    }
}
static void draw_filters(int x, int y, int w, float t)
{
    int f0 = s_run ? 0 : 1, gap = 3, nt = NUM_FILTERS - f0, sum = 0;
    for (int f = f0; f < NUM_FILTERS; f++) sum += gfx_text_width(s_fname[f]);
    int pad = CLAMP((w - sum - gap * (nt - 1)) / nt, 4, 16), tw = sum + pad * nt + gap * (nt - 1);
    int fx = x + (w - tw) / 2;
    for (int f = f0; f < NUM_FILTERS; f++) {
        int bw = gfx_text_width(s_fname[f]) + pad, on = f == s_filter;
        if (on) {
            gfx_rect(fx, y, bw, 20, s_focus ? RGB(30, 70, 120) : RGB(40, 90, 160));
            gfx_frame(fx, y, bw, 20, s_focus ? RGB(110, 170, 230) : ((int)(t * 4) & 1) ? RGB(255, 255, 255) : RGB(170, 210, 255));
            if (!s_focus) gfx_frame(fx - 1, y - 1, bw + 2, 22, RGB(90, 150, 230));
        } else gfx_frame(fx, y, bw, 20, RGB(50, 65, 95));
        gfx_text(fx + pad / 2, y + 2, s_fname[f], on ? RGB(255, 255, 255) : RGB(130, 145, 175));
        ui_hot(fx, y, bw, 20, 90 + f);
        fx += bw + gap;
    }
}

void book_draw(int x, int y, int w, int h, float t)
{
    const int DET = 96;
    char buf[96];
    build_list();
    gfx_window(x, y, w, h, "Recipe Book");
    int ix = x + 12, iw = w - 24, hy = y + 28;
    snprintf(buf, sizeof buf, "Found %d / %d", book_revealed_count(), g_nrecipes);
    gfx_text_shadow(ix, hy, buf, RGB(230, 235, 245));
    {   // trigger hints on the right: [LT] [RT] Filter (also clickable)
        int rx = ix + iw - gfx_text_width("Filter");
        gfx_text(rx, hy, "Filter", RGB(150, 165, 195));
        rx -= 6 + gfx_key_width('R'); gfx_key(rx, hy, 'R'); ui_hot(rx, hy - 2, gfx_key_width('R'), 20, HOT_KEY + 'R');
        rx -= 4 + gfx_key_width('L'); gfx_key(rx, hy, 'L'); ui_hot(rx, hy - 2, gfx_key_width('L'), 20, HOT_KEY + 'L');
    }
    draw_filters(ix, hy + 20, iw, t);
    int ly = hy + 48, lh = y + h - DET - 10 - ly;
    s_vis = MAXF(1, (lh - 22) / 24);
    lh = 20 + s_vis * 24 + 2;
    for (int s = 0; s < 2; s++) clamp_top(s);
    int cw = list_w(0, iw);
    draw_list(0, ix, ly, cw, lh, t);
    draw_list(1, ix + cw + 8, ly, list_w(1, iw), lh, t);
    draw_detail(ix, ly + lh + 6, iw, y + h - 8 - (ly + lh + 6));
}

#ifndef NXDK
// PC test (RS_TEXTCHECK): every row of the lists, revealed and with one part found, with its tag or READY
void recipes_text_check(void)
{
    for (int i = 0; i < g_nrecipes; i++) for (int g = 0; g < 2; g++) for (int k = 0; k < 2; k++) {
        const Recipe *r = &g_recipes[i]; char b[64]; int p = k ? r->b : r->a;
        const char *tag = row_tag(r, g); if (!tag) tag = "READY";
        if (g == 0) { if (k) continue; snprintf(b, sizeof b, "%s", recipe_result_name(r)); }
        else snprintf(b, sizeof b, "- %s", part_name(p));
        int tw = g && p >= PART_REQ ? gfx_ftext_width(FA_SMALL, b) : gfx_text_width(b);
        int room = row_room(list_w(r->type == RC_COMBO || r->type == RC_UCOMBO, 612) - 4, tag) - (g ? gfx_text_width("???") + 6 : 0);
        if (tw > room) printf("OVER book-row %4d > %4d  %s  %s\n", tw, room, b, tag);
    }
}
// PC dev (RS_WIDTHS): how many recipes each part is in, and the widest result name / needs line
void recipes_debug_widths(void)
{
    int cnt[PART_UNIT + NUM_UNITS]; memset(cnt, 0, sizeof cnt);
    int wn = 0, wl = 0; const char *nn = "", *nl = "";
    for (int i = 0; i < g_nrecipes; i++) {
        const Recipe *r = &g_recipes[i];
        if (r->a >= 0 && r->a < PART_UNIT + NUM_UNITS) cnt[r->a]++;
        if (r->b >= 0 && r->b < PART_UNIT + NUM_UNITS && r->b != r->a) cnt[r->b]++;
        int w = gfx_text_width(recipe_result_name(r)); if (w > wn) { wn = w; nn = recipe_result_name(r); }
        char b[128];
        snprintf(b, sizeof b, "%s Lv8 + %s", r->type == RC_EVO && r->a < PART_UNIT ? part_name(r->a) : part_label(r, r->a), part_label(r, r->b));
        w = gfx_text_width(b); if (w > wl) { wl = w; nl = recipe_result_name(r); printf("needs %3d  %s  (%s)\n", w, b, nl); }
    }
    printf("widest result name %d: %s\n", wn, nn);
    for (int p = 0; p < PART_UNIT + NUM_UNITS; p++) if (cnt[p] > 3)
        printf("part %s: %d recipes\n", p < PART_UNIT ? g_items[p].name : g_units[p - PART_UNIT].name, cnt[p]);
}
#endif
