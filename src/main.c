// Platform layer: Xbox (nxdk) or PC (SDL2) window, input, timing, files, main loop.
#include "common.h"
#include "rgpu.h"

#ifdef NXDK
#include <hal/video.h>
#include <hal/xbox.h>
#include <hal/debug.h>
#include <windows.h>
#include <nxdk/mount.h>
#include <nxdk/xbe.h>
#include <xboxkrnl/xboxkrnl.h>
#include "xgpu.h"
#define SAVE_DIR "E:\\UDATA\\52530001"
#else
#include <time.h>
// save.dat: Documents\My Games\Ragol Survivors on Windows (src/pcpaths.c, with the sf_* file functions)
void pc_save_init(const char *exe_dir, const char *override, int migrate);
const char *pc_save_path(void);
#endif

SaveData g_save;
_Static_assert(sizeof(RunSummary) == 204 && sizeof(ClassRec) == 932, "RunSummary / ClassRec layout changed (PC and Xbox must agree)");
_Static_assert(SAVE_VB_SIZE == SAVE_VA_SIZE + 12 * 932 + NUM_HISTORY * 204 + 4, "RSGB size");
_Static_assert(SAVE_VC_SIZE == SAVE_VB_SIZE + NUM_CLASSES * NUM_LEVELS * NUM_DIFF * 2, "RSGC size");
_Static_assert(offsetof(SaveData, deaths_by2) == SAVE_VC_SIZE, "RSGD must start with the RSGC layout");
_Static_assert(SAVE_VD_SIZE == SAVE_VC_SIZE + NUM_CLASSES * 32 * 2, "RSGD size");
_Static_assert(offsetof(SaveData, role_on) == SAVE_VD_SIZE, "RSGE must start with the RSGD layout");
_Static_assert(sizeof(RunNode) == 16 && sizeof(RunDetail) == 4 + RS_NODES * 16 + RS_PICKS * 4, "RunDetail layout changed (PC and Xbox must agree)");
_Static_assert(SAVE_VE_SIZE == SAVE_VD_SIZE + NUM_CLASSES + NUM_HISTORY * sizeof(RunDetail), "RSGE size");
_Static_assert(offsetof(SaveData, mag_rec) == SAVE_VE_SIZE, "RSGF must start with the RSGE layout");
_Static_assert(sizeof(MagRec) == (4 + 12 + MAG_LOOK_SLOTS) * 4 && NUM_CLASSES == 12, "MagRec layout changed (PC and Xbox must agree)");
_Static_assert(sizeof(SaveData) == SAVE_VE_SIZE + NUM_MAGS * sizeof(MagRec), "SaveData layout changed: old saves would no longer load");
_Static_assert(offsetof(SaveData, rec_longest) == SAVE_VB_SIZE, "RSGC must start with the RSGB layout");
_Static_assert(offsetof(SaveData, crec) == SAVE_VA_SIZE, "RSGB must start with the RSGA layout");
_Static_assert(offsetof(SaveData, rec_runs) == SAVE_V9_SIZE, "RSGA must start with the RSG9 layout");
_Static_assert(offsetof(SaveData, cleared_more) == SAVE_V8_SIZE, "RSG9 must start with the RSG8 layout");
u8 *save_cleared(int area, int cls)
{
    static u8 dummy;
    if (cls < 0 || cls >= NUM_CLASSES || area < 0 || area >= NUM_LEVELS) { dummy = 0; return &dummy; }
    return area == 0 ? &g_save.cleared[0][cls] : &g_save.cleared_more[area - 1][cls];
}
_Static_assert(offsetof(SaveData, cos_buy) == SAVE_V7_SIZE, "RSG8 must start with the RSG7 layout");
_Static_assert(offsetof(SaveData, cls_style) == SAVE_V6_SIZE, "RSG7 must start with the RSG6 layout");
_Static_assert(offsetof(SaveData, mag_pb_sel) == SAVE_V5_SIZE, "RSG6 must start with the RSG5 layout");
_Static_assert(offsetof(SaveData, seen_items) == SAVE_V4_SIZE, "RSG5 must start with the RSG4 layout");
_Static_assert(offsetof(SaveData, cls_time) == SAVE_V3_SIZE, "RSG4 must start with the RSG3 layout");
_Static_assert(offsetof(SaveData, mag_exp) == SAVE_V2_SIZE, "RSG3 must start with the RSG2 layout");
int g_autoplay;
float g_fps;
int g_pad_ok;   // a pad is open (title screen diagnostics)
int g_pad_lost;
int g_pad_glyphs; // PC: 1 = show Xbox pad glyphs in prompts (last input came from a pad), 0 = keyboard key names

// ------------------------------------------------------------------ rng (xorshift)
static u32 s_rng = 0x9E3779B9u;
u32 rng_u32(void) { s_rng ^= s_rng << 13; s_rng ^= s_rng >> 17; s_rng ^= s_rng << 5; return s_rng; }
float rng_f(void) { return (rng_u32() >> 8) * (1.0f / 16777216.0f); }
float rng_range(float lo, float hi) { return lo + (hi - lo) * rng_f(); }
int rng_int(int n) { return n > 0 ? (int)(rng_u32() % (u32)n) : 0; }

// ------------------------------------------------------------------ files
#ifndef NXDK
static char s_asset_dir[256] = "assets";
#endif
const char *asset_path(const char *name)
{
    static char buf[2][320]; static int k;
    k ^= 1;
#ifdef NXDK
    snprintf(buf[k], sizeof buf[k], "D:\\assets\\%s", name);
#else
    snprintf(buf[k], sizeof buf[k], "%s/%s", s_asset_dir, name);
    const char *st = getenv("RS_STAGE");   // PC test: files in this folder win over assets/ (staged bakes, before they are installed)
    if (st) { static char sb[2][320]; snprintf(sb[k], sizeof sb[k], "%s/%s", st, name); FILE *f = fopen(sb[k], "rb"); if (f) { fclose(f); return sb[k]; } }
#endif
    return buf[k];
}

#ifdef NXDK   // the save files (common.h); pdclib and the kernel need full paths
static void sf_path(char *out, int cap, int which)
{
    static const char *const ext[] = { "dat", "tmp", "bak", "bad" };
    if (which >= SF_PSSP) snprintf(out, cap, SAVE_DIR "\\pssp.%s", which == SF_PSSP ? "dat" : "tmp");
    else if (which > SF_BAD) snprintf(out, cap, SAVE_DIR "\\save.bad%d", which - SF_BAD + 1);
    else snprintf(out, cap, SAVE_DIR "\\save.%s", ext[which]);
}
FILE *sf_open(int which, const char *mode)
{
    char p[64]; sf_path(p, sizeof p, which);
    return fopen(p, mode);
}
// winapi, not pdclib: NtFlushBuffersFile needs the handle
int sf_write(int which, const void *data, int size)
{
    char p[64]; sf_path(p, sizeof p, which);
    CreateDirectoryA("E:\\UDATA", NULL); CreateDirectoryA(SAVE_DIR, NULL);
    HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD n = 0; IO_STATUS_BLOCK io;
    int ok = WriteFile(h, data, size, &n, NULL) && n == (DWORD)size;
    if (ok) NtFlushBuffersFile(h, &io);   // onto the disk when the driver will; a refused flush doesn't fail the save
    return CloseHandle(h) && ok;
}
// MoveFileA's own calls, but the handle is closed on every path: nxdk's leaves it open when the rename fails,
// and an open handle would also block writing that file
int sf_move(int from, int to)
{
    char a[64], b[64]; sf_path(a, sizeof a, from); sf_path(b, sizeof b, to);
    ANSI_STRING path; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; FILE_RENAME_INFORMATION ri; HANDLE h;
    RtlInitAnsiString(&path, a);
    InitializeObjectAttributes(&oa, &path, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), NULL);
    if (!NT_SUCCESS(NtOpenFile(&h, DELETE | SYNCHRONIZE, &oa, &io, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               FILE_SYNCHRONOUS_IO_NONALERT | FILE_OPEN_FOR_BACKUP_INTENT))) return 0;
    ri.ReplaceIfExists = FALSE; ri.RootDirectory = ObDosDevicesDirectory();
    RtlInitAnsiString(&ri.FileName, b);
    NTSTATUS st = NtSetInformationFile(h, &io, &ri, sizeof ri, FileRenameInformation);
    NtClose(h);
    return NT_SUCCESS(st);
}
int sf_exists(int which) { char p[64]; sf_path(p, sizeof p, which); return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
int sf_delete(int which) { char p[64]; sf_path(p, sizeof p, which); return DeleteFileA(p) != 0; }
// What retail games leave in their folder of E:\UDATA for dashboards: the name and the title image (section $$XTIMAGE,
// tools/xbetitle.js). Written once, when they aren't there.
static void title_file(const char *path, const void *data, DWORD size)
{
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD n = 0; int ok = WriteFile(h, data, size, &n, NULL) && n == size;
    CloseHandle(h);
    if (!ok) DeleteFileA(path);
}
static void title_files(void)
{
    static const WCHAR name[] = { 0xFEFF, 'T','i','t','l','e','N','a','m','e','=','R','a','g','o','l',' ','S','u','r','v','i','v','o','r','s','\r','\n' };
    CreateDirectoryA("E:\\UDATA", NULL); CreateDirectoryA(SAVE_DIR, NULL);
    title_file(SAVE_DIR "\\TitleMeta.xbx", name, sizeof name);
    if (GetFileAttributesA(SAVE_DIR "\\TitleImage.xbx") != INVALID_FILE_ATTRIBUTES) return;
    PXBE_SECTION_HEADER s = nxXbeGetSectionByName("$$XTIMAGE");
    if (!s || !NT_SUCCESS(XeLoadSection(s))) return;
    title_file(SAVE_DIR "\\TitleImage.xbx", (const void *)s->VirtualAddress, s->FileSize);
    XeUnloadSection(s);
}
// started from the console's hard drive (the XboxHDD version), not from a disc or disc image?
int xbox_on_hdd(void)
{
    static char hd[] = "\\Device\\Harddisk"; const USHORT n = sizeof hd - 1;
    STRING want = { n, n, hd }, start = { n, n, XeImageFileName->Buffer };
    return XeImageFileName->Length >= n && RtlEqualString(&start, &want, TRUE);
}
#define SAVE_STEP(n)
#define save_testwait(at)
#else
static int s_save_stop;   // RS_SAVETEST: quit after this writing step, as if the power went
#define SAVE_STEP(n) if (s_save_stop == (n)) exit(0);
// tools/savetest.js: RS_SAVEWAIT=<point> stops there until a line arrives on stdin (the test locks / frees save.dat meanwhile)
static void save_testwait(const char *at)
{
    const char *w = getenv("RS_SAVEWAIT");
    static int done;
    if (!done && w && !strcmp(w, at)) { done = 1; printf("SAVEWAIT %s\n", at); fflush(stdout); getchar(); }
}
#endif

#ifndef NXDK
static int s_from = -1;      // SF_* the save was loaded from, -1 none (RS_SAVETEST prints it)
#endif
static int s_keep_dat;       // an unreadable save.dat could not be set aside: it must not become the backup
static const char *s_note;   // title message; stays through the second load at PC start
static int s_tmp_only;       // save.tmp may be the only whole copy of a save: it is not to be truncated first
const char *save_note(void) { return s_note; }

// an unreadable save.dat moves to the first free save.bad, .bad2 .. .bad9 (all taken: the last one is replaced)
static int save_set_aside(void)
{
    int k = 0;
    while (k < 8 && sf_exists(SF_BAD + k)) k++;
    sf_delete(SF_BAD + k);
    return sf_move(SF_DAT, SF_BAD + k);
}

// another program holding a file (backup tool, cloud sync, virus scanner) or a read-only backup blocks a rename: a
// few tries, 300 ms in all for one save. An old backup goes first (the rename doesn't replace).
static int save_move(int from, int to, int *tries)
{
    for (;;) {
        if (to == SF_BAK) { sf_delete(SF_BAK); SAVE_STEP(2) }
        if (sf_move(from, to)) return 1;
        if (!*tries) return 0;
        save_testwait("move"); SDL_Delay(50); --*tries;
    }
}

// save.dat itself is written, as 0.9.8.2 did (a held file can often still be overwritten)
static int save_in_place(const void *data, int size)
{
#ifndef NXDK
    if (s_save_stop == 6) { sf_write(SF_DAT, data, size / 2); exit(0); }   // the power goes halfway
#endif
    return sf_write(SF_DAT, data, size);
}

// save.tmp is written first, then save.dat becomes save.bak and save.tmp becomes save.dat: a whole save is always on
// disk and the next start loads the newest it can. A blocked rename: save.dat is written in place, save.tmp being whole
// by then (a cut save.dat falls back to it). 1 = the new save is in save.dat.
int save_write(const void *data, int size)
{
    int tries = 6, blocked = 0;
    if (s_keep_dat && (!sf_exists(SF_DAT) || save_set_aside())) s_keep_dat = 0;   // still set: save.dat is not to be touched
    if (s_tmp_only) {   // give the save in save.tmp another name first, or leave it and write save.dat
        if (s_keep_dat) { if (!save_move(SF_TMP, SF_BAK, &tries)) return 0; }
        else if (sf_exists(SF_DAT) || !save_move(SF_TMP, SF_DAT, &tries)) {
            if (!save_in_place(data, size)) return 0;
            s_tmp_only = 0;
            return 1;
        }
        s_tmp_only = 0;
    }
    if (!sf_write(SF_TMP, data, size)) return 0;   // save.dat stays as it was
    SAVE_STEP(1)
    if (s_keep_dat) { s_tmp_only = 1; return 0; }   // waits in save.tmp: loaded as long as save.dat can't be read
    if (sf_exists(SF_DAT)) {
        if (save_move(SF_DAT, SF_BAK, &tries)) { SAVE_STEP(3) }
        else blocked = 1;
    }
    if (!blocked && save_move(SF_TMP, SF_DAT, &tries)) { SAVE_STEP(4) return 1; }
    if (save_in_place(data, size)) return 1;
    s_tmp_only = 1;
    return 0;
}

int save_read(void *data, int size)
{
    FILE *f = sf_open(SF_DAT, "rb");
    if (!f) return 0;
    int ok = fread(data, 1, size, f) == (size_t)size;
    fclose(f);
    return ok;
}

void save_store(void)
{
    if (g_autoplay) return;       // test runs never touch the real save
    g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
    save_write(&g_save, sizeof g_save);
}

// v1 save ("RSG1"): one set of materials shared by every character. Materials are per character now and
// cost a third, so the meseta spent on the old set is refunded (at the old prices) to buy them again per character.
typedef struct {
    u32 magic, size;
    u32 meseta;
    u8 mats[NUM_MATS];
    u8 cleared[1][NUM_CLASSES];
    u8 vol_ver;
    u32 runs, total_kills, best_time;
    u8 last_class, last_secid, last_diff;
    u8 volume;
} SaveDataV1;
// RSGF's records per MAG start from the saved runs (which appearance a MAG wore wasn't saved)
static void mag_recs_from_history(void)
{
    for (u32 i = 0; i < g_save.nhistory && i < NUM_HISTORY; i++) mag_rec_add(&g_save.history[i], -1);
}
// a save file's bytes into g_save: 0 = unreadable (g_save untouched), 1 = current format, 2 = an old one, upgraded
static int save_parse(const u8 *buf, int n)
{
    u32 magic = n >= 8 ? *(u32 *)buf : 0, size = n >= 8 ? *(u32 *)(buf + 4) : 0;
    if (magic == SAVE_MAGIC && size == sizeof g_save && n == (int)sizeof g_save) { memcpy(&g_save, buf, sizeof g_save); return 1; }
    if (magic == 0x52534745u && size == SAVE_VE_SIZE && n == SAVE_VE_SIZE) {   // RSGE: no records per MAG yet
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_VE_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        mag_recs_from_history();
        return 2;
    }
    if (magic == 0x52534744u && size == SAVE_VD_SIZE && n == SAVE_VD_SIZE) {   // RSGD: class items off, old runs have no breakdown (0.9.31)
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_VD_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        mag_recs_from_history();
        return 2;
    }
    if (magic == 0x52534743u && size == SAVE_VC_SIZE && n == SAVE_VC_SIZE) {   // RSGC: nobody died to a Ruins enemy yet
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_VC_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        mag_recs_from_history();
        return 2;
    }
    if (magic == 0x52534742u && size == SAVE_VB_SIZE && n == SAVE_VB_SIZE) {   // RSGB: no longest run per stage yet - start it from the run history
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_VB_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        for (u32 i = 0; i < g_save.nhistory && i < NUM_HISTORY; i++) {
            const RunSummary *u = &g_save.history[i];
            if (u->cls >= NUM_CLASSES || u->area >= NUM_LEVELS || u->diff >= NUM_DIFF) continue;
            u16 *l = &g_save.rec_longest[u->cls][u->area][u->diff]; if (u->time > *l) *l = u->time;
        }
        mag_recs_from_history();
        return 2;
    }
    if (magic == 0x52534741u && size == SAVE_VA_SIZE && n == SAVE_VA_SIZE) {   // RSGA: no Records menu stats / run history yet
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_VA_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    if (magic == 0x52534739u && size == SAVE_V9_SIZE && n == SAVE_V9_SIZE) {   // RSG9: no per-character records yet
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_V9_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    if (magic == 0x52534738u && size == SAVE_V8_SIZE && n == SAVE_V8_SIZE) {   // RSG8: only the Forest existed
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_V8_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    if (magic == 0x52534737u && size == SAVE_V7_SIZE && n == SAVE_V7_SIZE) {   // RSG7: nothing bought with meseta yet
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_V7_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    if (magic == 0x52534736u && size == SAVE_V6_SIZE && n == SAVE_V6_SIZE) {   // RSG6: no appearances chosen yet (PSO defaults)
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_V6_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    if (magic == 0x52534735u && size == SAVE_V5_SIZE && n == SAVE_V5_SIZE) {   // RSG5: every MAG keeps its own Photon Blast
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_V5_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    if (magic == 0x52534734u && size == SAVE_V4_SIZE && n == SAVE_V4_SIZE) {   // RSG4: no recipe book yet (nothing found)
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_V4_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    if (magic == 0x52534733u && size == SAVE_V3_SIZE && n == SAVE_V3_SIZE) {   // RSG3: no cosmetics yet (all defaults, no play time)
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_V3_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    if (magic == 0x52534732u && size == SAVE_V2_SIZE && n == SAVE_V2_SIZE) {   // RSG2: no MAGs yet (all Lv1, the first equipped)
        memset(&g_save, 0, sizeof g_save);
        memcpy(&g_save, buf, SAVE_V2_SIZE);
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    if (magic == 0x52534731u && size == sizeof(SaveDataV1) && n == (int)sizeof(SaveDataV1)) {
        SaveDataV1 o; memcpy(&o, buf, sizeof o);
        memset(&g_save, 0, sizeof g_save);
        u32 refund = 0;
        for (int m = 0; m < NUM_MATS; m++) for (int k = 0; k < o.mats[m] && k < g_mats[m].max; k++) refund += (u32)(g_mats[m].cost * (1 + k * 0.5f));
        g_save.meseta = o.meseta + refund;
        memcpy(g_save.cleared, o.cleared, sizeof g_save.cleared);
        g_save.vol_ver = o.vol_ver; g_save.runs = o.runs; g_save.total_kills = o.total_kills; g_save.best_time = o.best_time;
        g_save.last_class = o.last_class; g_save.last_secid = o.last_secid; g_save.last_diff = o.last_diff; g_save.volume = o.volume;
        g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
        return 2;
    }
    return 0;
}

// save.dat, else save.tmp, else save.bak. Test runs (g_autoplay) move and write nothing.
static int save_load(void)
{
    static u8 buf[sizeof(SaveData) + sizeof(SaveDataV1) + 64];
    int bad = 0, tries = 6;   // a file that is there but can't be opened (virus scanner, cloud sync): 300 ms in all
    for (int w = SF_DAT; w <= SF_BAK; w++) {
        FILE *f = sf_open(w, "rb");
        while (!f && tries && sf_exists(w)) { save_testwait("retry"); SDL_Delay(50); tries--; f = sf_open(w, "rb"); }
        int r = 0;
        if (f) { int n = (int)fread(buf, 1, sizeof buf, f); fclose(f); r = save_parse(buf, n); }
        if (r) {
#ifndef NXDK
            s_from = w;
#endif
            s_tmp_only = w == SF_TMP;
            if (w == SF_DAT && s_keep_dat) { s_keep_dat = 0; s_note = NULL; }   // the first load at PC start couldn't open it: it is fine after all
            if (w != SF_DAT) s_note = "Save damaged: backup restored";
            if (r == 2 && !g_autoplay) save_write(&g_save, sizeof g_save);
            return 1;
        }
        if (w == SF_DAT && sf_exists(SF_DAT)) { bad = 1; if (!g_autoplay) s_keep_dat = !save_set_aside(); }
    }
    if (bad) s_note = "Save could not be read (kept as save.bad)";
    return 0;
}

// volume a new save starts at (0-10): Xbox 10 = PSO loudness; the PC build starts at 3 (30%)
#ifdef NXDK
#define DEFAULT_VOLUME CFG_XBOX_DEFAULT_VOLUME
#else
#define DEFAULT_VOLUME CFG_PC_DEFAULT_VOLUME
#endif
void save_apply_volume(void)
{
    if (g_save.vol_ver < 1) { g_save.volume = 0; g_save.vol_ver = 1; }   // old scale (5 = default): back to the new default
    int m = g_save.volume & 15, s = g_save.volume >> 4;
    audio_set_levels(m ? m - 1 : DEFAULT_VOLUME, s ? s - 1 : DEFAULT_VOLUME);
}
void save_keep_volume(void) { g_save.volume = (u8)((audio_music_level() + 1) | (audio_sfx_level() + 1) << 4); }

int plat_month(void)
{
#ifdef NXDK
    LARGE_INTEGER now; TIME_FIELDS tf;
    KeQuerySystemTime(&now);
    RtlTimeToTimeFields(&now, &tf);
    return tf.Month;
#else
    time_t now = time(NULL); struct tm *tm = localtime(&now);
    return tm ? tm->tm_mon + 1 : 1;
#endif
}

static int s_quit;
void plat_exit(void)
{
#ifdef NXDK
    if (pssp_exit()) return;   // started from PSO: back to it (reboots at once)
    XReboot();     // back to the dashboard
#else
    s_quit = 1;
#endif
}

// ------------------------------------------------------------------ input
static SDL_GameController *s_pad;
typedef struct { int held; float rep; } Rep;
static Rep s_rep[4];
static int s_prev_a, s_prev_b, s_prev_start, s_prev_pb, s_prev_y;

static int repeat_edge(Rep *r, int held, float dt)
{
    if (!held) { r->held = 0; return 0; }
    if (!r->held) { r->held = 1; r->rep = 0.35f; return 1; }
    r->rep -= dt;
    if (r->rep <= 0) { r->rep = 0.11f; return 1; }
    return 0;
}

static int s_mouse_x, s_mouse_y, s_mouse_moved, s_lclick, s_rclick, s_wheel;   // PC mouse, filled from SDL events
static int s_gpu_ok;   // GPU drawing on (rgpu.c; CFG_PC_GPU / CFG_XBOX_GPU)
int pc_gpu_running(void) { return s_gpu_ok; }   // Options > System > GPU: "Restart" when the setting differs
#ifndef NXDK
static SDL_Renderer *s_ren; static SDL_Texture *s_tex;   // CFG_PC_VSYNC presentation (NULL = window surface)
static int s_fullscreen;   // the window's current mode (follows OPT_FULLSCREEN)
// 0.9.9.4 (ASPECT_DRAFT.md): the frame takes the window's shape. A wider window shows more left and right, a taller one
// more above and below, from 3:2 to 21:9 (2.4:1); only beyond those there are bars.
int g_frame_w = WIDE_W, g_frame_h = UI_H;
// where the picture goes in a ww x wh window: all of it, or the 3:2 / 21:9 middle
static SDL_Rect letterbox(int ww, int wh)
{
    SDL_Rect r = { 0, 0, ww, wh };
    if (ww * 5 > wh * 12) r.w = wh * 12 / 5;       // wider than 21:9: bars left and right
    else if (ww * 2 < wh * 3) r.h = ww * 2 / 3;    // squarer than 3:2: bars top and bottom
    r.x = (ww - r.w) / 2; r.y = (wh - r.h) / 2;
    return r;
}
// the frame's size for that window: 16:9 = 854 x 480; one side grows, in even pixels
static void view_fit(int ww, int wh, int *w, int *h)
{
    SDL_Rect r = letterbox(ww, wh);
    *w = WIDE_W; *h = UI_H;
    if (r.w <= 0 || r.h <= 0) return;   // (minimised)
    if ((float)r.w / r.h > (float)WIDE_W / UI_H) *w = CLAMP((int)((float)UI_H * r.w / r.h / 2 + 0.5f) * 2, WIDE_W, FRAME_W_MAX);
    else *h = CLAMP((int)((float)WIDE_W * r.h / r.w / 2 + 0.5f) * 2, UI_H, FRAME_H_MAX);
}
static int s_live_in;   // inside live_resize
static int view_apply(int ww, int wh)   // 1 = the frame has another size now
{
    int w, h; view_fit(ww, wh, &w, &h);
    if (w == g_frame_w && h == g_frame_h) return 0;
    if (getenv("RS_WINLOG")) fprintf(stderr, "view %dx%d for a %dx%d window%s\n", w, h, ww, wh, s_live_in ? " (while dragging)" : "");
    g_frame_w = w; g_frame_h = h;
    gfx_view_changed();
    return 1;
}
#else
// Xbox: the 16:9 frame is squeezed horizontally into the video mode (720x480 or 640x480, CFG_XBOX_VIDEO_W) as an
// anamorphic picture, like the PSO widescreen patch; a TV / xemu set to 16:9 stretches it back. 720 is the
// standard widescreen 480p width and keeps more of the frame's detail than 640 (640 made it look soft).
// With CFG_XBOX_VSYNC the squeeze writes into a second framebuffer that is shown at the next vblank
// (page flip), so the picture never changes while it is being scanned out (that was the tearing).
//
// HD (CFG_XBOX_HD, the default on an HDTV AV pack, which is xemu's default): 1280x720p instead. The frame is
// blown up 1.5x with square pixels, "sharp bilinear" style: every 2 frame pixels become 3 output pixels
// (a, a/b half-and-half, b), so all pixels are the same size and only their shared edge is blended. A
// display's (xemu's) own linear filter then has nothing left to blur but those edges: crisp pixels without
// the "nearest" filter. (The 480p squeeze resampled every pixel: soft, and it shimmered while scrolling.)
#define XBOX_MAX_W 720
#define HD_W 1280
#define HD_H 720
#define HD_MODE 0x880B0A02u   // nxdk's 1280x720p NTSC mode word (AvSetDisplayMode)
extern void XVideoInit(DWORD dwMode, int width, int height, int bpp);   // nxdk hal/video.c (not in its header)
static int s_vid_w = 640, s_vid_h = SCREEN_H, s_hd;
static u8 *s_fb[2]; static int s_fb_back = -1;   // -1: no page flipping (single buffer through SDL)
static u32 *s_gpu_tex;   // CFG_XBOX_GPU_PRESENT: the frame goes here and the GPU shows it (xgpu.c); NULL = page flip
static void xbox_video_init(void)
{
#if CFG_XBOX_VSYNC && CFG_XBOX_HD
    // 720p only when the console allows it: an HDTV (component) AV pack AND 720p ticked in the dashboard's video
    // settings (EEPROM video flags), as retail games do - nxdk's mode list applies both checks, so a TV that can't
    // take 720p never gets it. (Before 2026-12-11 the mode was forced past the dashboard setting.) In xemu: tick
    // 720p once in the Xbox dashboard's video settings. CFG_XBOX_HD 2 still forces it (test builds only).
    if (XVideoSetMode(HD_W, HD_H, 32, REFRESH_DEFAULT)) { s_hd = 1; s_vid_w = HD_W; s_vid_h = HD_H; }
    else if (CFG_XBOX_HD == 2) { XVideoInit(HD_MODE, HD_W, HD_H, 32); s_hd = 1; s_vid_w = HD_W; s_vid_h = HD_H; }
#endif
    if (!s_hd) {
        if (CFG_XBOX_VIDEO_W >= 720 && XVideoSetMode(720, SCREEN_H, 32, REFRESH_DEFAULT)) s_vid_w = 720;
        else { XVideoSetMode(640, SCREEN_H, 32, REFRESH_DEFAULT); s_vid_w = 640; }
    }
#if CFG_XBOX_VSYNC && CFG_XBOX_GPU_PRESENT
    if ((s_gpu_tex = xgpu_init()) != NULL) return;
#endif
#if CFG_XBOX_VSYNC
    int size = s_vid_w * s_vid_h * 4;
    s_fb[0] = XVideoGetFB();   // the buffer the mode set is showing
    s_fb[1] = (u8 *)MmAllocateContiguousMemoryEx(size, 0, 0x7FFFFFFF, 0x1000, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (s_fb[0] && s_fb[1]) { memset(s_fb[1], 0, size); s_fb_back = 1; }
#endif
}
// shows the back buffer at the next vblank and swaps
static void xbox_flip(void)
{
    __asm__ __volatile__("sfence");                   // flush the write-combined framebuffer writes
    XVideoWaitForVBlank();
    VIDEOREG(0x00600800) = (u32)s_fb[s_fb_back] & 0x7FFFFFFF;   // PCRTC_START: scan out the new frame
    s_fb_back ^= 1;
}
// 1.5x sharp upscale into the 1280x720 buffer (854 frame pixels -> 1281 output columns, the last one dropped)
static inline u32 px_avg(u32 a, u32 b) { return ((a >> 1) & 0x7F7F7F) + ((b >> 1) & 0x7F7F7F) + (a & b & 0x010101); }
static void hd_row(const u32 *s, u32 *d)
{
    int i = 0;
    for (; i < FRAME_W / 2 - 1; i++, s += 2, d += 3) { u32 a = s[0], b = s[1]; d[0] = a; d[1] = px_avg(a, b); d[2] = b; }
    d[0] = s[0]; d[1] = px_avg(s[0], s[1]);   // last pair: 2 of its 3 columns fit
}
static void hd_row_mid(const u32 *s0, const u32 *s1, u32 *d)
{
    int i = 0;
    for (; i < FRAME_W / 2 - 1; i++, s0 += 2, s1 += 2, d += 3) {
        u32 a = px_avg(s0[0], s1[0]), b = px_avg(s0[1], s1[1]);
        d[0] = a; d[1] = px_avg(a, b); d[2] = b;
    }
    u32 a = px_avg(s0[0], s1[0]), b = px_avg(s0[1], s1[1]);
    d[0] = a; d[1] = px_avg(a, b);
}
static void xbox_upscale_hd(SDL_Surface *src, u32 *dst)
{
    for (int y = 0; y < SCREEN_H; y += 2) {
        const u32 *s0 = (const u32 *)((const u8 *)src->pixels + y * src->pitch);
        const u32 *s1 = (const u32 *)((const u8 *)s0 + src->pitch);
        u32 *d = dst + (y / 2 * 3) * HD_W;
        hd_row(s0, d); hd_row_mid(s0, s1, d + HD_W); hd_row(s1, d + 2 * HD_W);
    }
}
// each output pixel blends the two frame pixels it falls between (or takes the nearest one)
static void xbox_squeeze(SDL_Surface *src, u32 *dst_px, int dst_pitch_px, int dst_w)
{
    static u16 sx[XBOX_MAX_W]; static u8 fr[XBOX_MAX_W]; static int ready_w;
    if (dst_w > XBOX_MAX_W) dst_w = XBOX_MAX_W;
    if (ready_w != dst_w) {
        for (int x = 0; x < dst_w; x++) {
            u32 p = (u32)(((x + 0.5f) * FRAME_W / dst_w - 0.5f) * 256);   // 8.8 source position of the pixel centre
            sx[x] = (u16)(p >> 8); fr[x] = (u8)(p & 255);
            if (!CFG_XBOX_SQUEEZE_LINEAR) { if (fr[x] >= 128 && sx[x] < FRAME_W - 1) sx[x]++; fr[x] = 0; }
            if (sx[x] >= FRAME_W - 1) { sx[x] = FRAME_W - 2; fr[x] = 255; }
        }
        ready_w = dst_w;
    }
    for (int y = 0; y < SCREEN_H; y++) {
        const u32 *s = (const u32 *)((const u8 *)src->pixels + y * src->pitch);
        u32 *d = dst_px + y * dst_pitch_px;
        for (int x = 0; x < dst_w; x++) {
            u32 a = s[sx[x]], b = s[sx[x] + 1], f = fr[x], g = 256 - f;
            d[x] = ((((a & 0xFF00FF) * g + (b & 0xFF00FF) * f) >> 8) & 0xFF00FF) | ((((a & 0x00FF00) * g + (b & 0x00FF00) * f) >> 8) & 0x00FF00);
        }
    }
}
#endif

static void read_input(Input *in, float dt)
{
    memset(in, 0, sizeof *in);
    int up = 0, down = 0, left = 0, right = 0, a = 0, b = 0, start = 0, pb = 0, y = 0, x = 0, lt = 0, rt = 0;
    float sx = 0, sy = 0;
    if (s_pad) {
        sx = SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0f;
        sy = SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0f;
        up = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_UP);
        down = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        left = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        right = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        a = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_A);
        y = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_Y);
        x = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_X);
        b = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_B);
        start = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_START);
        pb = a || SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;
        lt = SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000;
        rt = SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;
    }
    int esc = 0;
#ifndef NXDK
    // PC: WASD / arrows move, Space (or Enter) confirms + Photon Blast, Esc pauses / cancels, C = the pad's X
    // (Photon Blast auto cast in a run, Banish on level-up), Y = Reroll. Mouse: hover selects, left click
    // chooses (also the on-screen prompts), right click cancels (never pauses).
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    up |= k[SDL_SCANCODE_UP] | k[SDL_SCANCODE_W];
    down |= k[SDL_SCANCODE_DOWN] | k[SDL_SCANCODE_S];
    left |= k[SDL_SCANCODE_LEFT] | k[SDL_SCANCODE_A];
    right |= k[SDL_SCANCODE_RIGHT] | k[SDL_SCANCODE_D];
    a |= k[SDL_SCANCODE_RETURN] | k[SDL_SCANCODE_KP_ENTER] | k[SDL_SCANCODE_SPACE];
    esc = k[SDL_SCANCODE_ESCAPE];
    b |= k[SDL_SCANCODE_BACKSPACE] | esc;
    y |= k[SDL_SCANCODE_F];
    x |= k[SDL_SCANCODE_C];
    lt |= k[SDL_SCANCODE_Q] | k[SDL_SCANCODE_PAGEUP];
    rt |= k[SDL_SCANCODE_E] | k[SDL_SCANCODE_PAGEDOWN];
    pb |= k[SDL_SCANCODE_SPACE];
#endif
    // stick dead zone
    float l = sqrtf(sx * sx + sy * sy);
    if (l < 0.25f) { sx = sy = 0; } else { float s = MINF(1, (l - 0.25f) / 0.7f) / l; sx *= s; sy *= s; }
    float dx = (float)(right - left), dy = (float)(down - up);
    if (dx || dy) { float dl = sqrtf(dx * dx + dy * dy); sx = dx / dl; sy = dy / dl; }
    in->mx = sx; in->my = sy;
    in->up = repeat_edge(&s_rep[0], up || sy < -0.6f, dt);
    in->down = repeat_edge(&s_rep[1], down || sy > 0.6f, dt);
    in->left = repeat_edge(&s_rep[2], left || sx < -0.6f, dt);
    in->right = repeat_edge(&s_rep[3], right || sx > 0.6f, dt);
    in->a = a && !s_prev_a; in->b = b && !s_prev_b; in->start = start && !s_prev_start; in->pb = pb && !s_prev_pb;
    in->y = y && !s_prev_y; s_prev_y = y;
    static int s_prev_x; in->x = x && !s_prev_x; s_prev_x = x;
    static int s_prev_lt, s_prev_rt; in->lt = lt && !s_prev_lt; in->rt = rt && !s_prev_rt; s_prev_lt = lt; s_prev_rt = rt;
    in->a_held = a; in->pb_held = pb;
    static int s_prev_esc; in->pause = esc && !s_prev_esc; s_prev_esc = esc;
    s_prev_a = a; s_prev_b = b; s_prev_start = start; s_prev_pb = pb;
    // mouse: hover (only when the pointer moved, so it never fights the keys) and clicks on the UI drawn last frame
    in->hot = -1;
    in->mouse_x = s_mouse_x; in->mouse_y = s_mouse_y;
    if (s_mouse_moved || s_lclick) {
        int id = ui_hot_at(s_mouse_x, s_mouse_y);
#ifndef NXDK
        if (s_lclick && getenv("RS_WINLOG")) fprintf(stderr, "click at frame pixel %d,%d: button %d\n", s_mouse_x, s_mouse_y, id);
#endif
        if (id >= HOT_KEY) {   // an on-screen prompt: same as pressing that button
            if (s_lclick) {
                char kb = (char)(id - HOT_KEY);
                if (kb == 'A') in->a = 1; else if (kb == 'B') in->b = 1; else if (kb == 'X') in->x = 1;
                else if (kb == 'Y') in->y = 1; else if (kb == 'S') in->start = 1;
                else if (kb == 'L') in->lt = 1; else if (kb == 'R') in->rt = 1;
            }
        } else {
            in->hot = id;
            in->click = s_lclick && id >= 0;
        }
    }
    if (s_rclick) in->b = 1;   // right click = cancel (B), never pause
    in->l_held = (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK) != 0;
#ifndef NXDK
    {   // PC test: RS_WHEEL=x,y,notches -> the pointer at x,y turns the wheel once, on frame 20
        static int s_wf; const char *w = getenv("RS_WHEEL");
        if (w && ++s_wf == 20) { int wx = 0, wy = 0, wn = 0; sscanf(w, "%d,%d,%d", &wx, &wy, &wn); in->mouse_x = wx; in->mouse_y = wy; s_wheel = wn; }
    }
#endif
    in->wheel = s_wheel;
    s_mouse_moved = s_lclick = s_rclick = s_wheel = 0;
}

#ifndef NXDK
// what a test screenshot saves: the CPU frame, or the GPU render target read back
static SDL_Surface *shot_src(SDL_Surface *back)
{
    static SDL_Surface *s;
    if (!s_gpu_ok) return back;
    if (!s) s = SDL_CreateRGBSurfaceWithFormat(0, FRAME_W_MAX, FRAME_H_MAX, 32, SDL_PIXELFORMAT_RGB888);
    if (!s || !rg_read_pixels((u32 *)s->pixels, s->pitch)) return back;
    return s;
}
// 24-bit BMP writer for test screenshots (SDL_SaveBMP via sdl2-compat mangles paths)
static void save_bmp(SDL_Surface *s, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    int w = FRAME_W, h = FRAME_H, row = (w * 3 + 3) & ~3, size = 54 + row * h;   // (the frame = the surface's top left)
    u8 hd[54] = { 'B', 'M' };
    *(u32 *)(hd + 2) = size; *(u32 *)(hd + 10) = 54; *(u32 *)(hd + 14) = 40;
    *(i32 *)(hd + 18) = w; *(i32 *)(hd + 22) = h; *(u16 *)(hd + 26) = 1; *(u16 *)(hd + 28) = 24;
    *(u32 *)(hd + 34) = row * h;
    fwrite(hd, 1, 54, f);
    u8 *line = (u8 *)calloc(1, row);
    for (int y = h - 1; y >= 0; y--) {
        u32 *src = (u32 *)((u8 *)s->pixels + y * s->pitch);
        for (int x = 0; x < w; x++) { line[x * 3] = src[x] & 255; line[x * 3 + 1] = (src[x] >> 8) & 255; line[x * 3 + 2] = (src[x] >> 16) & 255; }
        fwrite(line, 1, row, f);
    }
    free(line);
    fclose(f);
}
#endif

// ------------------------------------------------------------------ perf overlay (GPU_DRAFT.md stage 4)
// Two lines bottom-left: frame rate, CPU ms (update + building the frame; peak over the last second), GPU ms, waits,
// batches, vertices, dropped vertices, forced GPU syncs, missed vblanks and free memory. For testing on real hardware.
// Xbox: CPU / waits from xgpu.c's rdtsc marks; GPU = a probe frame every 30 (that frame waits for its own GPU work).
// PC: CPU = update + draw, "pres" = submitting + presenting (includes the vsync wait).
static int s_perf_on = CFG_PERF_OVERLAY == 2;
// profile slots (common.h PF_*): s_pf_cur fills during a frame, prof_frame moves it to s_pf_last (ticks)
static volatile unsigned long long s_pf_cur[PF_N];
static unsigned long long s_pf_last[PF_N];
static float s_pf_avg[PF_N], s_pf_worst[PF_N], s_pf_worst_run[PF_N], s_pf_wtot, s_pf_wtot_run;
unsigned long long prof_t(void) { return SDL_GetPerformanceCounter(); }
float prof_ms(unsigned long long t) { return (float)t * 1000.0f / (float)SDL_GetPerformanceFrequency(); }
void prof_add(int slot, unsigned long long t0) { s_pf_cur[slot] += SDL_GetPerformanceCounter() - t0; }
static void prof_frame(void)
{
    for (int i = 0; i < PF_N; i++) { s_pf_last[i] = s_pf_cur[i]; s_pf_cur[i] = 0; }
}
static float s_pf_cpu, s_pf_gpu, s_pf_wait, s_pf_peak, s_pf_peak_run; static int s_pf_n, s_pf_miss0, s_pf_miss1, s_pf_miss_s;
static void fmt_ms(char *b, int n, float ms)   // "12.3" without printf's %f (kept off the Xbox paths)
{
    int t = (int)(ms * 10 + 0.5f); if (t < 0) t = 0; if (t > 99999) t = 99999;
    snprintf(b, n, "%d.%d", t / 10, t % 10);
}
static void perf_sample(float cpu, float gpu, float wait)
{
    s_pf_cpu += (cpu - s_pf_cpu) * 0.1f; s_pf_wait += (wait - s_pf_wait) * 0.1f;
    if (gpu > 0) s_pf_gpu = gpu;
    if (cpu > s_pf_peak_run) s_pf_peak_run = cpu;
    {   // profile slots: averages, and the worst frame of the second (by input + update + draw + audio + mixer)
        float ms[PF_N], k = 1000.0f / (float)SDL_GetPerformanceFrequency(), tot = 0;
        for (int i = 0; i < PF_N; i++) { ms[i] = s_pf_last[i] * k; s_pf_avg[i] += (ms[i] - s_pf_avg[i]) * 0.1f; }
        tot = ms[PF_INPUT] + ms[PF_UPDATE] + ms[PF_DRAW] + ms[PF_AUDIO] + ms[PF_MIX];
#ifndef NXDK
        { static float thr = -1; if (thr < 0) thr = getenv("RS_PROFLOG") ? (float)atof(getenv("RS_PROFLOG")) : 0;   // PC dev: log frames whose update has > thr ms outside the measured parts
          float rest = ms[PF_UPDATE] - ms[PF_ENEMY] - ms[PF_WEAPON] - ms[PF_SHOT] - ms[PF_PICK];
          if (thr > 0 && rest > thr) printf("PROF t=%.2f upd %.2f pre %.2f en %.2f wp %.2f sh %.2f pk %.2f post %.2f menu %.2f\n", (double)SDL_GetTicks() / 1000, ms[PF_UPDATE], ms[PF_PRE], ms[PF_ENEMY], ms[PF_WEAPON], ms[PF_SHOT], ms[PF_PICK],
                                             ms[PF_GAME] - ms[PF_PRE] - ms[PF_ENEMY] - ms[PF_WEAPON] - ms[PF_SHOT] - ms[PF_PICK], ms[PF_UPDATE] - ms[PF_GAME]); }
#endif
        if (tot > s_pf_wtot_run) { s_pf_wtot_run = tot; memcpy(s_pf_worst_run, ms, sizeof ms); }
        if (s_pf_n + 1 >= 60) { s_pf_wtot = s_pf_wtot_run; memcpy(s_pf_worst, s_pf_worst_run, sizeof ms); s_pf_wtot_run = 0; }
    }
    if (++s_pf_n >= 60) { s_pf_peak = s_pf_peak_run; s_pf_peak_run = 0; s_pf_n = 0; s_pf_miss_s = s_pf_miss1 - s_pf_miss0; s_pf_miss0 = s_pf_miss1; }   // (missed vblanks: per 60 frames)
}
static void perf_draw(void)
{
    if (!s_perf_on) return;
    float cpu = 0, gpu = 0, wait = 0; int missed = 0, overlap = 0, free_kb = 0;
#ifdef NXDK
    RgPerf p; memset(&p, 0, sizeof p); xgpu_perf(&p);
    cpu = p.cpu_ms; gpu = p.gpu_ms; wait = p.wait_ms; missed = p.missed; overlap = p.overlap; free_kb = p.free_kb;
#else
    extern float g_pf_pc_cpu, g_pf_pc_pres; cpu = g_pf_pc_cpu; gpu = g_pf_pc_pres;
#endif
    if (s_pf_miss0 == 0 && s_pf_miss1 == 0) s_pf_miss0 = missed;
    s_pf_miss1 = missed;
    perf_sample(cpu, gpu, wait);
    int nv = 0, nb = 0, nd = 0, ns = 0;
    if (rg_active()) { rg_stats(&nv, &nb, &nd); ns = rg_frame_syncs(); }
    char c1[16], c2[16], c3[16], c4[16], l1[112], l2[224];
    fmt_ms(c1, sizeof c1, s_pf_cpu); fmt_ms(c2, sizeof c2, s_pf_peak); fmt_ms(c3, sizeof c3, s_pf_gpu); fmt_ms(c4, sizeof c4, s_pf_wait);
#ifdef NXDK
    snprintf(l1, sizeof l1, "%d fps  cpu %s (pk %s)  gpu %s  wait %s ms%s", (int)(g_fps + 0.5f), c1, c2, c3, c4, overlap ? "  ovl" : "");
    snprintf(l2, sizeof l2, "%s  batch %d  vtx %d  drop %d  sync %d  miss/s %d  free %d KB", rg_active() ? "GPU" : "CPU", nb, nv, nd, ns, s_pf_miss_s, free_kb);
#else
    (void)missed; (void)overlap; (void)free_kb; (void)c4; (void)ns;
    snprintf(l1, sizeof l1, "%d fps  cpu %s (pk %s)  pres %s ms", (int)(g_fps + 0.5f), c1, c2, c3);
    snprintf(l2, sizeof l2, "%s  batch %d  vtx %d  drop %d", rg_active() ? "GPU" : "CPU", nb, nv, nd);
#endif
    if (rg_active() && rg_world_budget() > 0) {   // world share of its budget, the detail level, the 3 biggest categories
        static const char *nm[VC_N] = { "ground", "pickups", "shadows", "enemies", "spheres", "sorted", "shots", "parts", "fx", "nums", "ui" };
        int vc[VC_N], top[3] = { -1, -1, -1 }; rg_cat_stats(vc);
        for (int t = 0; t < 3; t++) for (int i = 0; i < VC_N; i++) {
            if (i == VC_UI || vc[i] <= 0 || i == top[0] || i == top[1]) continue;
            if (top[t] < 0 || vc[i] > vc[top[t]]) top[t] = i;
        }
        size_t L = strlen(l2);
        snprintf(l2 + L, sizeof l2 - L, "  world %d%% L%d", rg_world_used() * 100 / rg_world_budget(), gfx_detail());
        for (int t = 0; t < 3; t++) if (top[t] >= 0) { L = strlen(l2); snprintf(l2 + L, sizeof l2 - L, " %s %d", nm[top[t]], vc[top[t]]); }
    }
    // lines 3-4: where the CPU time goes (averages), then the worst frame of the last second
    char l3[256], l4[256], m[PF_N][16], wm[PF_N][16], wt[16], sub[16];
    for (int i = 0; i < PF_N; i++) { fmt_ms(m[i], sizeof m[i], s_pf_avg[i]); fmt_ms(wm[i], sizeof wm[i], s_pf_worst[i]); }
    fmt_ms(wt, sizeof wt, s_pf_wtot);
#ifdef NXDK
    fmt_ms(sub, sizeof sub, p.submit_ms);
#else
    snprintf(sub, sizeof sub, "-");
#endif
    // derived: post = the rest of game_update after the pickups, menu = the update outside game_update
    char mp[16], mm[16], wp_[16], wmm[16];
    { const float *a = s_pf_avg, *b = s_pf_worst;
      fmt_ms(mp, sizeof mp, a[PF_GAME] - a[PF_PRE] - a[PF_ENEMY] - a[PF_WEAPON] - a[PF_SHOT] - a[PF_PICK]); fmt_ms(mm, sizeof mm, a[PF_UPDATE] - a[PF_GAME]);
      fmt_ms(wp_, sizeof wp_, b[PF_GAME] - b[PF_PRE] - b[PF_ENEMY] - b[PF_WEAPON] - b[PF_SHOT] - b[PF_PICK]); fmt_ms(wmm, sizeof wmm, b[PF_UPDATE] - b[PF_GAME]); }
    snprintf(l3, sizeof l3, "in %s  upd %s (pre %s en %s wp %s sh %s pk %s post %s menu %s)  draw %s (run %s)  aud %s  mix %s  sub %s",
             m[PF_INPUT], m[PF_UPDATE], m[PF_PRE], m[PF_ENEMY], m[PF_WEAPON], m[PF_SHOT], m[PF_PICK], mp, mm, m[PF_DRAW], m[PF_GDRAW], m[PF_AUDIO], m[PF_MIX], sub);
    snprintf(l4, sizeof l4, "worst %s: in %s  upd %s (pre %s en %s wp %s sh %s pk %s post %s menu %s)  draw %s (run %s)  aud %s  mix %s",
             wt, wm[PF_INPUT], wm[PF_UPDATE], wm[PF_PRE], wm[PF_ENEMY], wm[PF_WEAPON], wm[PF_SHOT], wm[PF_PICK], wp_, wmm, wm[PF_DRAW], wm[PF_GDRAW], wm[PF_AUDIO], wm[PF_MIX]);
    gfx_ui(0); gfx_clip_reset();
    int w = gfx_text_width(l1), w2 = gfx_text_width(l2), w3 = gfx_text_width(l3), w4 = gfx_text_width(l4);
    if (w2 > w) w = w2;
    if (w3 > w) w = w3;
    if (w4 > w) w = w4;
    int x0 = 16, y0 = SCREEN_H - 16 - 56;   // bottom-left, a little in from the edges (TV overscan)
    gfx_rect_blend(x0 - 4, y0, w + 8, 56, RGB(0, 0, 0), 180);
    gfx_text(x0, y0 + 2, l1, RGB(255, 255, 160));
    gfx_text(x0, y0 + 15, l2, RGB(190, 230, 255));
    gfx_text(x0, y0 + 28, l3, RGB(200, 255, 200));
    gfx_text(x0, y0 + 41, l4, RGB(255, 190, 170));
}
#ifndef NXDK
float g_pf_pc_cpu, g_pf_pc_pres;
#endif

// ------------------------------------------------------------------ main
// GPU stage 2: one frame of a plain loading screen, shown while a run's sprites go into the atlas (gfx_atlas_warm_run)
// once that has taken over 0.8 s. frac = progress 0..1. Only with GPU drawing on (the atlas exists only then).
static SDL_Surface *s_back; static SDL_Window *s_win;
#ifndef NXDK
// the finished frame onto the window; present 0 = everything but showing it (fast test runs)
static void pc_show(int present)
{
    const SDL_Rect fr = { 0, 0, FRAME_W, FRAME_H };   // the frame = the buffers' top left
    if (s_ren) {   // vsync'd renderer: no tearing at any monitor refresh rate
        int ww, wh; SDL_GetRendererOutputSize(s_ren, &ww, &wh);
        SDL_Rect r = letterbox(ww, wh);
        if (!s_gpu_ok) SDL_UpdateTexture(s_tex, &fr, s_back->pixels, s_back->pitch);
        SDL_SetRenderDrawColor(s_ren, 0, 0, 0, 255);
        SDL_RenderClear(s_ren);
        SDL_RenderCopy(s_ren, s_gpu_ok ? rg_target() : s_tex, &fr, &r);
        if (present) SDL_RenderPresent(s_ren);
    } else if (present) {
        SDL_Surface *ws = SDL_GetWindowSurface(s_win);   // fetched every frame: the surface changes with the window size
        if (ws) {
            SDL_Rect r = letterbox(ws->w, ws->h);
            if (r.w != ws->w || r.h != ws->h) SDL_FillRect(ws, NULL, 0);
            SDL_BlitScaled(s_back, (SDL_Rect *)&fr, ws, &r);
            SDL_UpdateWindowSurface(s_win);
        }
    }
}
// While a window border is dragged Windows keeps the main loop waiting inside SDL_PollEvent. The size events still come
// through this watch: the frame is drawn again in the new shape (the game itself stands still) and the music goes on.
static int s_live;   // 1 = inside the main loop's event poll, with a frame drawn before
static SDL_threadID s_main_thread;
static int SDLCALL live_resize(void *u, SDL_Event *ev)
{
    (void)u;
    if (ev->type != SDL_WINDOWEVENT || !s_live || SDL_ThreadID() != s_main_thread) return 0;
    if (ev->window.event != SDL_WINDOWEVENT_SIZE_CHANGED && ev->window.event != SDL_WINDOWEVENT_RESIZED && ev->window.event != SDL_WINDOWEVENT_EXPOSED) return 0;
    if (SDL_GetWindowFlags(s_win) & SDL_WINDOW_MINIMIZED) return 0;
    s_live = 0; s_live_in = 1;
    int ww = 0, wh = 0; SDL_GetWindowSize(s_win, &ww, &wh);
    if (view_apply(ww, wh)) {
        u32 keep = s_rng;   // (a draw may roll the shake)
        ui_hot_clear();
        if (s_gpu_ok) { rg_begin(); gfx_gpu_frame(1); }
        menus_draw();
        if (s_gpu_ok) { gfx_gpu_frame(0); rg_end(); }
        s_rng = keep;
    }
    pc_show(1);
    audio_update();
    s_live = 1; s_live_in = 0;
    return 0;
}
// the window's size at the next start (window.txt): what it had when it was last neither maximised nor fullscreen
static int s_win_w, s_win_h, s_win_max;
static void window_note(void)
{
    Uint32 f = SDL_GetWindowFlags(s_win);
    if (f & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_FULLSCREEN_DESKTOP)) return;
    s_win_max = (f & SDL_WINDOW_MAXIMIZED) != 0;
    if (!s_win_max) SDL_GetWindowSize(s_win, &s_win_w, &s_win_h);
}
#endif
void main_loading_frame(float frac)
{
    if (!s_gpu_ok || !s_back) return;
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    rg_begin(); gfx_gpu_frame(1);
    gfx_clear(RGB(0, 0, 0));
    gfx_text_center(SCREEN_W / 2, SCREEN_H / 2 - 20, "Now loading...", RGB(220, 230, 255));
    gfx_gauge(SCREEN_W / 2 - 120, SCREEN_H / 2 + 6, 240, 8, frac, RGB(110, 170, 255));
    gfx_gpu_frame(0); rg_end();   // (Xbox: draws and shows it at the next vblank)
#ifndef NXDK
    if (s_ren) pc_show(1);
    SDL_PumpEvents();
#endif
    (void)s_win;
}

int main(int argc, char **argv)
{
#ifdef NXDK
    (void)argc; (void)argv;
    xbox_video_init();
    nxMountDrive('E', "\\Device\\Harddisk0\\Partition1\\");
    title_files();
    pssp_init();
    float auto_secs = 0, shot_every = 0; int fast = 0, auto_class = 0;
    (void)auto_secs; (void)shot_every; (void)auto_class;
#else
    float auto_secs = 0, shot_every = 0; int fast = 0, auto_class = 0, asset_arg = 0;
    const char *save_arg = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--auto") && i + 1 < argc) { g_autoplay = 1; auto_secs = (float)atof(argv[++i]); }
        else if (!strcmp(argv[i], "--shots") && i + 1 < argc) shot_every = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--fast")) fast = 1;
        else if (!strcmp(argv[i], "--save") && i + 1 < argc) save_arg = argv[++i];   // --save path\to\save.dat (tests)
        else if (!strcmp(argv[i], "--class") && i + 1 < argc) auto_class = atoi(argv[++i]) % NUM_CLASSES;
        else if (!strcmp(argv[i], "--assets") && i + 1 < argc) { snprintf(s_asset_dir, sizeof s_asset_dir, "%s", argv[++i]); asset_arg = 1; }
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc) s_rng = (u32)atoi(argv[++i]) | 1;
        else if (!strcmp(argv[i], "--wav") && i + 2 < argc) { audio_dump_wav(argv[i + 1], argv[i + 2], i + 3 < argc ? atoi(argv[i + 3]) : 20); return 0; }   // --wav in.adx out.wav [secs]
    }
    // portable: assets live next to the exe, wherever it is started from (double-click, shortcut, shell);
    // save.dat (progress + options) lives in Documents\My Games\Ragol Survivors (an old one next to the exe is copied there once)
    {
        char *base = SDL_GetBasePath();
        if (base && !asset_arg) snprintf(s_asset_dir, sizeof s_asset_dir, "%sassets", base);
        pc_save_init(base, save_arg, !g_autoplay);
        if (base) SDL_free(base);
        if (!g_autoplay) fprintf(stderr, "save: %s\n", pc_save_path());
    }
    pssp_init();
#endif
#ifndef NXDK
    // PC: SDL's DirectInput joystick scan can hang for tens of seconds on some PCs (one stuck device = 40 s startup,
    // measured 2026-12-10). Xbox / PlayStation / Switch pads come through XInput, HIDAPI and RawInput anyway.
    // Normal-priority hints: the environment variables SDL_JOYSTICK_DIRECTINPUT=1 / SDL_DIRECTINPUT_ENABLED=1 still win.
    SDL_SetHint("SDL_JOYSTICK_DIRECTINPUT", "0");
    SDL_SetHint("SDL_DIRECTINPUT_ENABLED", "0");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
#ifdef NXDK
        debugPrint("SDL_Init failed: %s\n", SDL_GetError()); Sleep(5000);
#else
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
#endif
        return 1;
    }
#ifdef NXDK
    SDL_Window *win = SDL_CreateWindow("Ragol Survivors", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, s_vid_w, SCREEN_H, SDL_WINDOW_SHOWN);
#else
    const int bot = g_autoplay;   // a test run (--auto): the 16:9 frame unless RS_VIEW says otherwise (g_autoplay itself is also the title's demo)
    if (getenv("RS_VIEWTEST")) {   // tools/viewtest.sh: "3440x1440 1920x1200 ..." -> the picture and the frame for those windows
        for (const char *p = getenv("RS_VIEWTEST"); p && *p; p = strchr(p, ' ') ? strchr(p, ' ') + 1 : NULL) {
            int ww = 0, wh = 0, w, h; if (sscanf(p, "%dx%d", &ww, &wh) != 2) break;
            SDL_Rect r = letterbox(ww, wh); view_fit(ww, wh, &w, &h);
            printf("VIEW %dx%d picture %dx%d+%d+%d frame %dx%d\n", ww, wh, r.w, r.h, r.x, r.y, w, h);
        }
        return 0;
    }
    s_win_w = WIDE_W * 2; s_win_h = UI_H * 2;
    {   // the last size, or twice the 16:9 frame; never bigger than the desktop (40: the title bar)
        SDL_Rect d; int known = !bot && pc_window_load(&s_win_w, &s_win_h, &s_win_max);
        if (!bot && SDL_GetDisplayUsableBounds(0, &d) == 0 && d.w > 0 && d.h > 40) {
            if (!known && (s_win_w > d.w || s_win_h > d.h - 40)) {   // small desktop: as large as fits in 16:9
                s_win_w = d.w; s_win_h = d.w * UI_H / WIDE_W;
                if (s_win_h > d.h - 40) { s_win_h = d.h - 40; s_win_w = s_win_h * WIDE_W / UI_H; }
            }
            if (s_win_w > d.w) s_win_w = d.w;
            if (s_win_h > d.h - 40) s_win_h = d.h - 40;
        }
        if (s_win_w < WIDE_W) s_win_w = WIDE_W;
        if (s_win_h < UI_H) s_win_h = UI_H;
    }
    const int win_w0 = s_win_w, win_h0 = s_win_h, win_max0 = s_win_max;
    SDL_Window *win = SDL_CreateWindow("Ragol Survivors", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, s_win_w, s_win_h,
                                       SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | (s_win_max ? SDL_WINDOW_MAXIMIZED : 0));
    if (win) SDL_SetWindowMinimumSize(win, WIDE_W, UI_H);
#endif
    if (!win) return 1;
#ifdef NXDK
    SDL_Surface *back = SDL_CreateRGBSurfaceWithFormat(0, SCREEN_W, SCREEN_H, 32, SDL_PIXELFORMAT_RGB888);
#else   // as large as the frame gets; it is the top left of it (view cycle test: + guard pixels all round the right and bottom)
    const int vcyc = getenv("RS_VIEWCYCLE") ? atoi(getenv("RS_VIEWCYCLE")) : 0, guard = vcyc > 0 ? 16 : 0;
    SDL_Surface *back = SDL_CreateRGBSurfaceWithFormat(0, FRAME_W_MAX + guard, FRAME_H_MAX + guard, 32, SDL_PIXELFORMAT_RGB888);
    if (!back) return 1;
#endif
#if defined(NXDK) && CFG_XBOX_GPU && CFG_XBOX_GPU_PRESENT && CFG_XBOX_VSYNC
    if (s_gpu_tex) {   // GPU drawing: the CPU frame surface becomes the GPU's "CPU layer" texture (contiguous, cached; pitch 64-byte aligned)
        int pitch = (SCREEN_W * 4 + 63) & ~63;
        void *mem = MmAllocateContiguousMemoryEx(pitch * SCREEN_H, 0, 0x03FFAFFF, 0x1000, PAGE_READWRITE);
        SDL_Surface *s = mem ? SDL_CreateRGBSurfaceWithFormatFrom(mem, SCREEN_W, SCREEN_H, 32, pitch, SDL_PIXELFORMAT_RGB888) : NULL;
        if (s && xgpu_rt_init((const u32 *)mem, pitch, CFG_GPU_XBOX_PAGES, CFG_GPU_XBOX_MAX_VERTS)) { SDL_FreeSurface(back); back = s; s_gpu_ok = 1; }
        else { if (s) SDL_FreeSurface(s); if (mem) MmFreeContiguousMemory(mem); }
    }
#endif
#ifndef NXDK
    if (CFG_PC_VSYNC && !g_autoplay) {   // present through a vsync'd renderer (falls back to the window surface)
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");   // nearest: crisp pixels
        s_ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (s_ren) s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STREAMING, FRAME_W_MAX, FRAME_H_MAX);
        if (s_ren && !s_tex) { SDL_DestroyRenderer(s_ren); s_ren = NULL; }
    }
    {   // GPU drawing (stage 1): the frame is drawn into a render target through the renderer (rgpu.c)
        int want = g_autoplay ? 0 : CFG_PC_GPU;   // headless bot runs (--auto) stay on the CPU unless RS_GPU=1
        if (want && save_load() && opt_on(OPT_NOGPU)) { want = 0; fprintf(stderr, "gpu: off (Options)\n"); }   // Options > System > GPU off (the save is read again below)
        if (getenv("RS_GPU")) want = atoi(getenv("RS_GPU"));
        if (want && !s_ren) s_ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_TARGETTEXTURE);   // test runs (no vsync; software on the dummy driver)
        if (want && s_ren) s_gpu_ok = rg_init_sdl(s_ren, (const u32 *)back->pixels, back->pitch);
        if (want) fprintf(stderr, "gpu: %s\n", s_gpu_ok ? "on" : "failed (CPU drawing)");
    }
#endif
    s_back = back; s_win = win;
    gfx_init(back);
    gfx_load_sprites();
#ifndef NXDK
    if (getenv("RS_DETAILTEST")) {   // PC dev: the detail governor's level steps against a fixed frame sequence
        static const struct { int n, pct, drop, missed, want; } seq[] = {
            { 1, 80, 0, 0, 0 }, { 1, 80, 0, 0, 1 }, { 1, 80, 0, 0, 1 }, { 1, 80, 0, 0, 2 },   // 2 heavy frames = one level up
            { 1, 10, 1, 0, 2 }, { 1, 10, 1, 0, 3 },                                         // dropped draws count as heavy
            { 50, -1, 0, 0, 3 },                                                            // menus (no world): nothing changes
            { 119, 40, 0, 0, 3 }, { 1, 40, 0, 0, 2 },                                       // 2 s calm = one level down
            { 120, 40, 0, 0, 1 }, { 120, 40, 0, 0, 0 }, { 5, 40, 0, 0, 0 },
            { 1, 80, 0, 0, 0 }, { 1, 40, 0, 0, 0 }, { 1, 80, 0, 0, 0 }, { 1, 40, 0, 0, 0 },     // alternating: no flicker
            { 1, 80, 0, 0, 0 }, { 1, 40, 0, 0, 0 }, { 1, 80, 0, 0, 0 }, { 1, 40, 0, 0, 0 },
            { 1, 50, 0, 1, 0 }, { 1, 50, 0, 1, 1 },                                         // Xbox missed vblanks count as heavy
            { 1, 30, 0, 1, 1 }, { 1, 30, 0, 1, 1 },                                         // ...but not in a light scene (xemu pacing)
            { 60, 60, 0, 0, 1 }, { 120, 44, 0, 0, 0 },                                      // 45-70%: holds; under 45% for 2 s: down
        };
        int ok = 1, step = 0;
        for (unsigned i = 0; i < sizeof seq / sizeof seq[0]; i++) {
            for (int f = 0; f < seq[i].n; f++) gfx_detail_update(seq[i].pct < 0 ? 0 : seq[i].pct * 10, 1000, seq[i].drop, seq[i].missed, 1.0f / 60);
            step += seq[i].n;
            int got = gfx_detail();
            if (got != seq[i].want) { ok = 0; printf("detailtest step %u (frame %d): level %d, want %d\n", i, step, got, seq[i].want); }
        }
        printf("detailtest %s\n", ok ? "PASS" : "FAIL");
        return ok ? 0 : 1;
    }
    if (getenv("RS_MAGTABLE")) {   // tools/magtest.js: the run options of every MAG at every level
        for (int m = 0; m < NUM_MAGS; m++) for (int l = 1; l <= MAG_MAX_LV; l++)
            printf("UNL %d %d %d %d %d %d\n", m, l, mag_unlock(m, l, UNL_REROLL), mag_unlock(m, l, UNL_RAREROLL), mag_unlock(m, l, UNL_BANISH), mag_unlock(m, l, UNL_SKIP));
        return 0;
    }
    if (getenv("RS_WIDTHS")) { void game_debug_widths(void); recipes_init(); game_debug_widths(); return 0; }   // PC dev: name widths + recipe counts
#endif
    if (!g_autoplay) audio_init();          // test runs stay silent
#ifndef NXDK
    save_testwait("between");   // after the GPU option's load above, before the game's
#endif
    if (!save_load()) memset(&g_save, 0, sizeof g_save);
#ifndef NXDK
    if (getenv("RS_SAVETEST")) {   // tools/savetest.js: report the load; 1-5 = +1 meseta, save, quit after that writing step (5 = done; 6 = halfway through save.dat in place); wipe = Clear save data
        static const char *const from[] = { "dat", "tmp", "bak" };
        const char *st = getenv("RS_SAVETEST");
        printf("SAVE from=%s meseta=%u note=%s\n", s_from < 0 ? "none" : from[s_from], (unsigned)g_save.meseta, s_note ? s_note : "-");
        fflush(stdout);
        if (!strcmp(st, "wipe")) save_wipe();
        else if (atoi(st)) {
            const char *x = strchr(st, 'x');   // "5x3": three saves in a row
            s_save_stop = atoi(st); g_save.magic = SAVE_MAGIC; g_save.size = sizeof g_save;
            for (int i = x ? atoi(x + 1) : 1; i > 0; i--) { g_save.meseta++; if (!save_write(&g_save, sizeof g_save)) printf("SAVE failed\n"); }
        }
        return 0;
    }
#endif
    if (!g_save.legacy_frozen) { legacy_unlocks_freeze(); save_store(); }   // the old 3-minute unlock clock is gone: keep what it gave (needs the sprites for option counts)
    if (g_autoplay && !getenv("RS_KEEPSAVE")) { memset(&g_save, 0, sizeof g_save); g_save.last_class = (u8)auto_class; if (getenv("RS_SECID")) g_save.last_secid = (u8)atoi(getenv("RS_SECID")); }   // RS_SECID: bot run Section ID
#ifndef NXDK
    if (g_autoplay && getenv("RS_MATS")) {   // test runs: RS_MATS="lv,lv,..." material levels (save order MAT_*) for every class
        const char *p = getenv("RS_MATS");
        for (int m = 0; m < NUM_MATS && p; m++) {
            for (int c = 0; c < NUM_CLASSES; c++) g_save.mats[c][m] = (u8)CLAMP(atoi(p), 0, g_mats[m].max);
            p = strchr(p, ','); if (p) p++;
        }
    }
    if (getenv("RS_OPTS")) g_save.opts = (u8)atoi(getenv("RS_OPTS"));   // test: OPT_* bits (1 = Photon Blast auto cast)
#endif
    save_apply_volume();
    s_rng ^= (u32)SDL_GetTicks() * (g_autoplay ? 0 : 2654435761u);
    menus_init();

    Uint64 freq = SDL_GetPerformanceFrequency(), last = SDL_GetPerformanceCounter();
    float sim_t __attribute__((unused)) = 0, next_shot = shot_every, fps_t __attribute__((unused)) = 0; int frames __attribute__((unused)) = 0, shot_n = 0;
#ifndef NXDK
    s_main_thread = SDL_ThreadID();
    if (!bot) SDL_AddEventWatch(live_resize, NULL);
    int view_ww = WIDE_W, view_wh = UI_H;   // test runs: the pretended window (RS_VIEW=3440x1440)
    if (getenv("RS_VIEW") && sscanf(getenv("RS_VIEW"), "%dx%d", &view_ww, &view_wh) == 2 && bot) SDL_SetWindowSize(win, view_ww, view_wh);
#endif
    while (!s_quit) {
        unsigned long long pf_top = prof_t(); prof_frame();
        SDL_Event ev;
#ifndef NXDK
        {   // PC test: RS_CLICK=x,y[,frame] -> the mouse goes to that window pixel and clicks, on that frame (20)
            static int f; const char *c = getenv("RS_CLICK"); int cx, cy, cf = 20;
            if (c && sscanf(c, "%d,%d,%d", &cx, &cy, &cf) >= 2 && ++f == cf) {
                memset(&ev, 0, sizeof ev); ev.type = SDL_MOUSEMOTION; ev.motion.x = cx; ev.motion.y = cy; SDL_PushEvent(&ev);
                memset(&ev, 0, sizeof ev); ev.type = SDL_MOUSEBUTTONDOWN; ev.button.button = SDL_BUTTON_LEFT; ev.button.state = SDL_PRESSED; ev.button.clicks = 1; ev.button.x = cx; ev.button.y = cy; SDL_PushEvent(&ev);
            }
        }
        s_live = frames > 0;
#endif
        while (SDL_PollEvent(&ev)) {
#ifndef NXDK
            // button prompts follow the last device used: a pad button / stick or trigger push -> Xbox glyphs,
            // a key press or mouse click -> keyboard key names (mouse movement alone keeps the current set)
            if (ev.type == SDL_CONTROLLERBUTTONDOWN) g_pad_glyphs = 1;
            else if (ev.type == SDL_CONTROLLERAXISMOTION && (ev.caxis.value > 16000 || ev.caxis.value < -16000)) g_pad_glyphs = 1;
            else if (ev.type == SDL_KEYDOWN || ev.type == SDL_MOUSEBUTTONDOWN) g_pad_glyphs = 0;
#endif
#ifndef NXDK
            // another window came to the front (Alt+Tab, a notification clicked): a run pauses, as when a pad goes
            if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST && !bot) g_pad_lost = 1;
#endif
            if (ev.type == SDL_QUIT) s_quit = 1;
            else if (ev.type == SDL_CONTROLLERDEVICEADDED && !s_pad) { s_pad = SDL_GameControllerOpen(ev.cdevice.which); if (s_pad) g_pad_glyphs = 1; }   // (also at startup: a pad plugged in = pad glyphs)
            else if (ev.type == SDL_CONTROLLERDEVICEREMOVED && s_pad && SDL_GameControllerFromInstanceID(ev.cdevice.which) == s_pad) {
                if (g_pad_glyphs) g_pad_lost = 1;   // the pad was what played (PC: not the keyboard): a run pauses
                SDL_GameControllerClose(s_pad); s_pad = NULL; g_pad_glyphs = 0;
            }
#ifndef NXDK
            else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_RETURN && (ev.key.keysym.mod & KMOD_ALT) && !ev.key.repeat) {
                g_save.opts ^= OPT_FULLSCREEN; save_store();   // Alt+Enter = the Fullscreen option
            }
            else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F3 && !ev.key.repeat && CFG_PERF_OVERLAY) s_perf_on ^= 1;
            else if (ev.type == SDL_MOUSEWHEEL) {   // SDL: y > 0 = wheel turned away from the user = scroll up
                int dy = ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -ev.wheel.y : ev.wheel.y;
                s_wheel -= dy;
            }
            else if (ev.type == SDL_MOUSEMOTION || ev.type == SDL_MOUSEBUTTONDOWN) {
                int ww = SCREEN_W, wh = SCREEN_H, ex, ey;   // window pixels -> the frame as last drawn
                SDL_GetWindowSize(win, &ww, &wh);
                SDL_Rect r = letterbox(ww, wh);
                if (ev.type == SDL_MOUSEMOTION) { ex = ev.motion.x; ey = ev.motion.y; s_mouse_moved = 1; }
                else {
                    ex = ev.button.x; ey = ev.button.y;
                    if (ev.button.button == SDL_BUTTON_LEFT) s_lclick = 1;
                    else if (ev.button.button == SDL_BUTTON_RIGHT) s_rclick = 1;
                }
                s_mouse_x = r.w > 0 ? (ex - r.x) * SCREEN_W / r.w : ex; s_mouse_y = r.h > 0 ? (ey - r.y) * SCREEN_H / r.h : ey;
            }
#endif
        }
#ifndef NXDK
        {   // the mouse pointer goes 2 s after it last moved (it stood on the field in the middle of a run)
            static Uint32 moved; static int shown = 1;
            if (s_mouse_moved || s_lclick || s_rclick || s_wheel) moved = SDL_GetTicks();
            int want = SDL_GetTicks() - moved < 2000;
            if (want != shown) { SDL_ShowCursor(want ? SDL_ENABLE : SDL_DISABLE); shown = want; }
        }
        s_live = 0;
        if (!bot) { if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_MINIMIZED)) SDL_GetWindowSize(win, &view_ww, &view_wh); }
        else if (vcyc > 0 && frames % vcyc == 0) {   // test: every shape in turn, in the middle of whatever is on screen
            static const short sz[][2] = { { 1920, 1080 }, { 3440, 1440 }, { 1920, 1200 }, { 3840, 1600 }, { 1500, 1000 }, { 1000, 1000 }, { 5120, 1440 }, { 1111, 653 }, { 2560, 1080 }, { 901, 480 } };
            int k = frames / vcyc % (int)(sizeof sz / sizeof sz[0]); view_ww = sz[k][0]; view_wh = sz[k][1];
        }
        view_apply(view_ww, view_wh);
        if (guard) for (int y = 0; y < back->h; y++) for (int x = y < FRAME_H ? FRAME_W : 0; x < back->w; x++) ((u32 *)((u8 *)back->pixels + y * back->pitch))[x] = 0xA5000000u + (u32)(y * 4096 + x);
#endif
        g_pad_ok = s_pad != NULL;
        if (CFG_PERF_OVERLAY && s_pad) {   // perf overlay: click both sticks together
            static int s_prev_sticks;
            int st = SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_LEFTSTICK) && SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK);
            if (st && !s_prev_sticks) s_perf_on ^= 1;
            s_prev_sticks = st;
        }
#ifdef NXDK
        xgpu_probe(s_perf_on ? 30 : 0);
#ifdef CFG_TEST_SCREEN
        xgpu_screen_size(CFG_TEST_SCREEN);   // test builds: a fixed Screen size
#else
        xgpu_screen_size(SCREEN_SIZE_PCT());
#endif
#endif
        Uint64 now = SDL_GetPerformanceCounter();
        float dt = (float)(now - last) / (float)freq;
        last = now;
        if (dt > 0) g_fps += (1.0f / dt - g_fps) * 0.05f;     // smoothed real frame rate
        if (fast) {
            static int fps;
            if (!fps) {
                fps = 60;
#ifndef NXDK
                const char *e = getenv("RS_FPS"); if (e && atoi(e) > 0) fps = atoi(e);   // test: simulated frame rate (RS_FPS=30)
#endif
            }
            dt = 1.0f / fps;
        }
        if (dt > 0.05f) dt = 0.05f;
        Input in; read_input(&in, dt);
        prof_add(PF_INPUT, pf_top); pf_top = prof_t();   // (events, pad, input)
        menus_update(&in, dt);
        prof_add(PF_UPDATE, pf_top); pf_top = prof_t();
        ui_hot_clear();          // the draw registers this frame's clickable rectangles
        if (s_gpu_ok) { rg_begin(); gfx_gpu_frame(1); }
        u32 rng_draw = s_rng; (void)rng_draw;   // (RS_GPUCMP redraws from the same state)
#ifdef RS_BENCH
        { static int nd = -1; extern void game_cam_only(void); if (nd < 0) nd = getenv("RS_NODRAW") != NULL; if (nd) game_cam_only(); else menus_draw(); }
#else
        menus_draw();
#endif
        prof_add(PF_DRAW, pf_top);
        perf_draw();
#ifndef NXDK
        { static int hd = -1; if (hd < 0) hd = getenv("RS_HOTS") != NULL; if (hd) ui_hot_draw(); }
#endif
#ifndef NXDK
        if (guard) for (int y = 0; y < back->h; y++) for (int x = y < FRAME_H ? FRAME_W : 0; x < back->w; x++)
            if (((u32 *)((u8 *)back->pixels + y * back->pitch))[x] != 0xA5000000u + (u32)(y * 4096 + x)) { printf("GUARD frame %d: pixel %d,%d written outside the %dx%d view\n", frames, x, y, FRAME_W, FRAME_H); y = back->h; break; }
        Uint64 t_drawn = SDL_GetPerformanceCounter(); g_pf_pc_cpu = (float)(t_drawn - now) * 1000.0f / (float)freq;
#endif
        if (s_gpu_ok) {
            gfx_gpu_frame(0); rg_end();   // (Xbox: draws, presents and waits for the vblank)
            int missed = 0;
#ifdef NXDK
            { static int m0 = -1; RgPerf p; memset(&p, 0, sizeof p); xgpu_perf(&p); missed = m0 >= 0 && p.missed > m0; m0 = p.missed; }
#endif
            gfx_detail_update(game_world_live() ? rg_world_used() : 0, rg_world_budget(), rg_world_dropped(), missed, dt);   // next frame's detail level (windows over a frozen run: held)
        }
        audio_update();
        (void)next_shot; (void)shot_n;
        sim_t += dt; fps_t += (float)(SDL_GetPerformanceCounter() - now) / (float)freq; frames++;
#ifdef NXDK
        if (s_gpu_ok) { }       // shown by rg_end (xgpu_rt_draw)
        else if (s_gpu_tex) {        // GPU present: write the frame into the texture, the GPU shows it at the next vblank
            if (s_hd) xbox_upscale_hd(back, s_gpu_tex);
            else xbox_squeeze(back, s_gpu_tex, s_vid_w, s_vid_w);
            xgpu_present();
        } else if (s_fb_back >= 0) {   // page flip: draw the hidden buffer, show it at the next vblank
            if (s_hd) xbox_upscale_hd(back, (u32 *)s_fb[s_fb_back]);
            else xbox_squeeze(back, (u32 *)s_fb[s_fb_back], s_vid_w, s_vid_w);
            xbox_flip();
        } else {
            SDL_Surface *ws = SDL_GetWindowSurface(win);
            if (ws && ws->format->BytesPerPixel == 4) xbox_squeeze(back, (u32 *)ws->pixels, ws->pitch / 4, ws->w);
            else if (ws) SDL_BlitScaled(back, NULL, ws, NULL);   // (not expected: the video mode is 32-bit)
            if (ws) SDL_UpdateWindowSurface(win);
            XVideoWaitForVBlank();
        }
#else
        if (shot_every > 0 && sim_t >= next_shot) {
            char p[64]; snprintf(p, sizeof p, "shots/shot_%03d.bmp", shot_n++);
            save_bmp(shot_src(back), p);
            if (s_gpu_ok && getenv("RS_GPUCMP")) {   // dev (GPU checks): the same frame drawn again on the CPU -> shot_NNN_cpu.bmp
                u32 keep = s_rng;                    // (a draw may roll the shake: the same roll, and the run must not change)
                s_rng = rng_draw; ui_hot_clear(); menus_draw(); s_rng = keep;
                snprintf(p, sizeof p, "shots/shot_%03d_cpu.bmp", shot_n - 1); save_bmp(back, p);
                if (getenv("RS_SHCMP")) {   // dev: and once more without the shadow pre-pass (before/after of that look change)
                    extern int g_shadow_prepass; g_shadow_prepass = 0; s_rng = rng_draw; ui_hot_clear(); menus_draw(); s_rng = keep; g_shadow_prepass = CFG_SHADOW_PREPASS;
                    snprintf(p, sizeof p, "shots/shot_%03d_cpu_old.bmp", shot_n - 1); save_bmp(back, p);
                }
            }
            printf("shot %s at %.0fs, frame cost avg %.2f ms\n", p, sim_t, fps_t / frames * 1000);
            fflush(stdout);
            fps_t = 0; frames = 0;
            next_shot += shot_every;
        }
        {   // Fullscreen option: borderless at the desktop resolution (SDL "fullscreen desktop"), applied when it changes
            int want = opt_on(OPT_FULLSCREEN) && !bot;   // (not g_autoplay: the title's demo used to drop out of fullscreen)
            if (want != s_fullscreen) {
                SDL_SetWindowFullscreen(win, want ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                if (getenv("RS_WINLOG")) fprintf(stderr, "fullscreen %d%s\n", want, g_autoplay ? " (demo)" : "");
                s_fullscreen = want;
            }
        }
        pc_show(!fast || (frames & 15) == 0);
        if (s_ren) g_pf_pc_pres = (float)(SDL_GetPerformanceCounter() - t_drawn) * 1000.0f / (float)freq;
        if (!bot) window_note();
        // Options > System > FPS limit (60 default .. 300). Vsync stays on while the monitor's refresh rate is at or
        // under the limit (it holds the rate there, no tearing); a lower limit turns vsync off and paces the frames here
        if (!fast) {
            static int s_vs = 1; static Uint64 s_next;
            int lim = pc_fps_limit(), hz = 60;
            SDL_DisplayMode dm;
            if (SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(win) < 0 ? 0 : SDL_GetWindowDisplayIndex(win), &dm) == 0 && dm.refresh_rate > 0) hz = dm.refresh_rate;
            int vs = s_ren && lim >= hz - 1;
            if (s_ren && vs != s_vs) { SDL_RenderSetVSync(s_ren, vs); s_vs = vs; }
            if (!vs) {   // sleep to ~1.5 ms before the frame's slot ends, then spin (SDL_Delay is only good to ~1 ms)
                Uint64 slot = freq / (Uint64)lim, t = SDL_GetPerformanceCounter();
                if (s_next == 0 || t > s_next + slot * 4) s_next = t + slot;   // first frame / after a hitch: no catch-up burst
                else {
                    Uint64 margin = freq * 3 / 2000;
                    if (s_next > t + margin) SDL_Delay((Uint32)((s_next - t - margin) * 1000 / freq));
                    while (SDL_GetPerformanceCounter() < s_next) { }
                    s_next += slot;
                }
            } else s_next = 0;
        }
        if (g_autoplay && auto_secs > 0 && sim_t >= auto_secs) { s_quit = 1; if (shot_every > 0) save_bmp(shot_src(back), "shots/final.bmp"); game_debug_loadout(); }   // --auto only (last frame too): the title's demo mode sets g_autoplay too and used to close the game
#endif
    }
#ifndef NXDK
    if (!bot && (s_win_max != win_max0 || s_win_w != win_w0 || s_win_h != win_h0)) pc_window_save(s_win_w, s_win_h, s_win_max);
#endif
    SDL_Quit();
    return 0;
}
