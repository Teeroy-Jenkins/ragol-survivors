// The link to PSO (PSSP's quest "Survivors of Ragol", _modtools/ragol/RAGOL_QUEST_DESIGN.md). Xbox only: on PC, and when
// the game was not started from PSO, nothing here does anything and Exit works as before.
//
// PSO starts the game with a launch page naming the character (a random key) and how many reward tokens it has received
// in all. A hidden counter, new with every launch, goes up by 1 per 1,000 Meseta earned and by a few for a clear;
// every CFG_PSSP_PER_TOKEN is a token, what is left over is lost. Exit goes back to PSO with the character's total
// number of tokens ever earned; PSO gives it what it hasn't received yet. Reporting a total (not "new tokens") means
// nothing is lost or paid twice when a console is switched off on either side.
// The totals are in pssp.dat next to save.dat, not in the save itself: the PC and Xbox saves stay the same.
#ifndef PSSP_TEST   // tools/pssptest.c builds this file with its own files and launch page
#include "common.h"
#ifdef NXDK
#include <hal/xbox.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>
#endif
#endif
#ifndef CFG_PSSP_PER_TOKEN
#define CFG_PSSP_PER_TOKEN 20      // counters for one PSO reward token
#endif
#define PSSP_MESETA 1000           // Meseta for one counter
#define PSSP_IN  0x4C505352u       // "RSPL": PSO -> game { magic, key, received, path of PSO's disc / folder }
#define PSSP_OUT 0x52505352u       // "RSPR": game -> PSO { magic, key, total }
#define PSSP_FILE 0x31505352u      // "RSP1"
#define PSSP_PATH 480              // with ";default.xbe" it still fits the launch page's 520
#define PSSP_RECS 64

static int s_on;                   // started from PSO
int pssp_linked(void) { return s_on; }

#if defined(NXDK) || defined(PSSP_TEST)
static u32 s_key, s_base, s_meseta, s_clears;   // the character; its total before this launch; this launch's Meseta and clear counters
static char s_path[PSSP_PATH];
static struct { u32 magic, stamp; struct { u32 key, total, stamp; } rec[PSSP_RECS]; u32 sum; } s_file;

static int pssp_clear_counters(int area, int diff)
{
    static const u8 by_diff[4] = { 1, 2, 3, 5 };
    return 4 + (area & 3) + by_diff[diff & 3];
}
static int pssp_counters(void) { return (int)(s_meseta / PSSP_MESETA + s_clears); }
#ifdef NXDK
static int t_read(int which, void *d, int cap) { FILE *f = sf_open(which, "rb"); if (!f) return 0; int n = (int)fread(d, 1, cap, f); fclose(f); return n; }
static const void *t_page(void) { return LaunchDataPage && LaunchDataPage->Header.dwLaunchDataType == LDT_TITLE ? LaunchDataPage->LaunchData : NULL; }
// `path` = "<device path>;default.xbe": XLaunchXBEEx can't do this, it only takes paths on this game's own drives
static void t_launch(const char *path, const void *data, int n)
{
    if (!LaunchDataPage) LaunchDataPage = MmAllocateContiguousMemory(0x1000);
    if (!LaunchDataPage) return;
    PLAUNCH_DATA_PAGE p = LaunchDataPage;
    MmPersistContiguousMemory(p, 0x1000, TRUE);
    memset(p, 0, 0x1000);
    p->Header.dwLaunchDataType = LDT_TITLE;
    p->Header.dwTitleId = CURRENT_XBE_HEADER->CertificateHeader->TitleID;
    snprintf(p->Header.szLaunchPath, sizeof p->Header.szLaunchPath, "%s", path);
    memcpy(p->LaunchData, data, n);
    HalReturnToFirmware(HalQuickRebootRoutine);
}
#endif

static u32 file_sum(void) { const u32 *p = (const u32 *)&s_file; u32 s = 0x5053u; for (unsigned i = 0; i < sizeof s_file / 4 - 1; i++) s = (s << 5 | s >> 27) ^ p[i]; return s; }
static int file_load(int which) { return t_read(which, &s_file, sizeof s_file) == (int)sizeof s_file && s_file.magic == PSSP_FILE && s_file.sum == file_sum(); }
static u32 file_total(u32 key) { for (int i = 0; i < PSSP_RECS; i++) if (s_file.rec[i].key == key) return s_file.rec[i].total; return 0; }
static void file_store(u32 key, u32 total)
{
    int at = 0;   // its own record, else an empty one or the one unused for the longest (stamp 0 = empty)
    for (int i = 0; i < PSSP_RECS; i++) { if (s_file.rec[i].key == key) { at = i; break; } if (s_file.rec[i].stamp < s_file.rec[at].stamp) at = i; }
    s_file.magic = PSSP_FILE; s_file.rec[at].key = key; s_file.rec[at].total = total; s_file.rec[at].stamp = ++s_file.stamp;
    s_file.sum = file_sum();
    if (!sf_write(SF_PSSP_TMP, &s_file, sizeof s_file)) return;   // pssp.dat stays as it was
    sf_delete(SF_PSSP); sf_move(SF_PSSP_TMP, SF_PSSP);
}
static u32 total(void) { return s_base + (u32)pssp_counters() / CFG_PSSP_PER_TOKEN; }

// once at start-up, after E: is there: were we started from PSO?
void pssp_init(void)
{
    s_on = 0; s_meseta = s_clears = 0;
    const u32 *p = t_page();
    if (!p || p[0] != PSSP_IN || !p[1]) return;
    u32 received = p[2];
    s_key = p[1];
    memcpy(s_path, p + 3, sizeof s_path);
    if (!s_path[0] || !memchr(s_path, 0, sizeof s_path)) return;
    if (!file_load(SF_PSSP)) {
        if (file_load(SF_PSSP_TMP)) { sf_delete(SF_PSSP); sf_move(SF_PSSP_TMP, SF_PSSP); }   // switched off between the two steps of file_store
        else memset(&s_file, 0, sizeof s_file);
    }
    s_base = file_total(s_key);
    if (s_base < received) s_base = received;   // our file was lost: go on from what PSO has
    s_on = 1;
}

// after every finished run (failed and abandoned ones too, demo runs never)
void pssp_run(u32 meseta, int cleared, int area, int diff)
{
    if (!s_on) return;
    u32 had = total();
    s_meseta += meseta;
    if (cleared) s_clears += pssp_clear_counters(area, diff);
    if (total() > had) file_store(s_key, total());   // at once: a power-off must not cost tokens
}

// Exit: back to PSO with the total. 0 = not started from PSO (the caller goes to the dashboard)
int pssp_exit(void)
{
    if (!s_on) return 0;
    u32 out[3] = { PSSP_OUT, s_key, total() };
    char path[PSSP_PATH + 16]; snprintf(path, sizeof path, "%s;default.xbe", s_path);
    t_launch(path, out, sizeof out);
    return 1;
}
#else   // PC: never linked (RS_PSSP=1: the menu texts as they are when it is, for screenshots)
void pssp_init(void) { s_on = getenv("RS_PSSP") != NULL; }
void pssp_run(u32 meseta, int cleared, int area, int diff) { (void)meseta; (void)cleared; (void)area; (void)diff; }
int pssp_exit(void) { return 0; }
#endif
