// The PSO link (src/pssp.c): what a run is worth, the totals kept per PSO character, and what goes back to PSO.
//   gcc -Wall -O1 -o <out>.exe tools/pssptest.c && <out>.exe      (from the project folder; about 1 s, no game data needed)
// pssp.c is built in here with a pretend launch page and in-memory files, so the game and its save are never touched.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
enum { SF_DAT, SF_TMP, SF_BAK, SF_BAD, SF_PSSP = 100, SF_PSSP_TMP };
#define PSSP_TEST

// ---- files in memory: [0] pssp.dat, [1] pssp.tmp
static struct { u8 b[4096]; int n, there; } fs[2];
static int fail_write, fail_move;   // the disk is full / the rename fails
static int slot(int which) { return which == SF_PSSP ? 0 : which == SF_PSSP_TMP ? 1 : (printf("FAIL: file id %d is not the link's own\n", which), exit(1), 0); }
static int t_read(int which, void *d, int cap) { int s = slot(which); if (!fs[s].there) return 0; int n = fs[s].n < cap ? fs[s].n : cap; memcpy(d, fs[s].b, n); return n; }
int sf_write(int which, const void *d, int n) { int s = slot(which); if (fail_write) { fs[s].there = 1; fs[s].n = n / 2; memcpy(fs[s].b, d, n / 2); return 0; } memcpy(fs[s].b, d, n); fs[s].n = n; fs[s].there = 1; return 1; }
int sf_move(int a, int b) { int s = slot(a), t = slot(b); if (fail_move || fs[t].there || !fs[s].there) return 0; fs[t] = fs[s]; fs[s].there = 0; return 1; }
int sf_exists(int which) { return fs[slot(which)].there; }
int sf_delete(int which) { int s = slot(which), r = fs[s].there; fs[s].there = 0; return r; }

// ---- the launch page
static struct { u32 type, title; char path[520]; u8 data[3072]; int there; } page;
static struct { int n; char path[520]; u8 data[64]; } sent;
static const void *t_page(void) { return page.there ? page.data : NULL; }
static void t_launch(const char *path, const void *data, int n) { sent.n++; snprintf(sent.path, sizeof sent.path, "%s", path); memcpy(sent.data, data, n); }

#include "../src/pssp.c"

static int bad, checks;
static void eq(const char *what, long long got, long long want) { checks++; if (got != want) { bad++; printf("FAIL %s: %lld, want %lld\n", what, got, want); } }
static void eqs(const char *what, const char *got, const char *want) { checks++; if (strcmp(got, want)) { bad++; printf("FAIL %s: '%s', want '%s'\n", what, got, want); } }

static void from_pso(u32 key, u32 received, const char *d)
{
    memset(&page, 0, sizeof page); page.there = 1;
    u32 h[3] = { 0x4C505352u, key, received };   // "RSPL"
    memcpy(page.data, h, 12); strcpy((char *)page.data + 12, d);
    pssp_init();
}
static u32 back(u32 key)   // Exit: the total PSO is told
{
    int n = sent.n; eq("exit goes to PSO", pssp_exit(), 1); eq("one launch", sent.n, n + 1);
    u32 v[3]; memcpy(v, sent.data, 12);
    eq("report magic", v[0], 0x52505352u); eq("report key", v[1], key);
    return v[2];
}
static void wipe(void) { memset(fs, 0, sizeof fs); fail_write = fail_move = 0; }

int main(void)
{
    const char *D = "\\Device\\Cdrom0";
    // what a clear is worth: stage 4/5/6/7 + difficulty 1/2/3/5
    static const int want[4][4] = { { 5, 6, 7, 9 }, { 6, 7, 8, 10 }, { 7, 8, 9, 11 }, { 8, 9, 10, 12 } };
    for (int a = 0; a < 4; a++) for (int d = 0; d < 4; d++) { char b[32]; sprintf(b, "clear %d/%d", a, d); eq(b, pssp_clear_counters(a, d), want[a][d]); }

    // not from PSO: Exit stays the dashboard's, nothing is written
    wipe(); memset(&page, 0, sizeof page); pssp_init();
    eq("standalone linked", pssp_linked(), 0); pssp_run(50000, 1, 3, 3); eq("standalone exit", pssp_exit(), 0); eq("standalone file", fs[0].there, 0);
    page.there = 1; pssp_init(); eq("other launcher's page", pssp_linked(), 0);

    // Meseta adds up over the launch, not per run
    wipe(); from_pso(0x1234, 0, D); eq("linked", pssp_linked(), 1);
    pssp_run(999, 0, 0, 0); eq("999", pssp_counters(), 0); pssp_run(1, 0, 0, 0); eq("999 + 1", pssp_counters(), 1);
    pssp_run(18999, 0, 0, 0); eq("19,999", pssp_counters(), 19); eq("19 counters", back(0x1234), 0);
    eqs("path back", sent.path, "\\Device\\Cdrom0;default.xbe");
    eq("no token, no file", fs[0].there, 0);
    pssp_run(1, 0, 0, 0); eq("20 counters", back(0x1234), 1);
    // a clear counts on top, whatever the Meseta; a run that failed gives only its Meseta
    wipe(); from_pso(7, 0, D); pssp_run(7740, 1, 3, 3); eq("Ruins Ultimate + 7,740", pssp_counters(), 19);
    pssp_run(500, 1, 0, 0); eq("+ Forest Normal + 500", pssp_counters(), 25); eq("tokens", back(7), 1);
    pssp_run(0, 0, 3, 3); eq("failed run", pssp_counters(), 25);

    // the next launch: leftovers gone, the total goes on
    from_pso(7, 1, D); eq("fresh counter", pssp_counters(), 0); pssp_run(40000, 0, 0, 0); eq("1 + 2", back(7), 3);
    // power off (no Exit): the total is on the disk already
    from_pso(7, 3, D); pssp_run(20000, 0, 0, 0); from_pso(7, 3, D); eq("after a power-off", back(7), 4);
    // PSO lost what it was given (not saved): the same total again, not more
    from_pso(7, 3, D); eq("told again", back(7), 4); eq("and again", back(7), 4);
    // another character has its own total
    from_pso(8, 0, D); eq("other character", back(8), 0); pssp_run(20000, 0, 0, 0); eq("other character's token", back(8), 1);
    from_pso(7, 4, D); eq("first one untouched", back(7), 4);

    // file gone or damaged: never below what PSO already has
    wipe(); from_pso(7, 4, D); eq("file gone", back(7), 4); pssp_run(20000, 0, 0, 0); eq("goes on", back(7), 5);
    fs[0].b[9] ^= 0x40; from_pso(7, 5, D); eq("damaged", back(7), 5);
    fs[0].n = 11; from_pso(7, 5, D); eq("cut short", back(7), 5);
    // a write that breaks off leaves the old file, and this session still reports right
    wipe(); from_pso(7, 0, D); pssp_run(20000, 0, 0, 0); fail_write = 1; pssp_run(20000, 0, 0, 0); eq("disk full: report", back(7), 2);
    fail_write = 0; from_pso(7, 0, D); eq("disk full: file still good", back(7), 1);
    // power off between the two renames: only the .tmp is left, and it counts
    fs[1] = fs[0]; fs[0].there = 0; from_pso(7, 0, D); eq("only the .tmp", back(7), 1);
    // rename refused: nothing lost while the game runs, the .tmp is read next time
    wipe(); from_pso(7, 0, D); fail_move = 1; pssp_run(20000, 0, 0, 0); eq("rename fails: report", back(7), 1); fail_move = 0; from_pso(7, 0, D); eq("rename fails: next start", back(7), 1);

    // room for 64 characters; the one not played for the longest goes
    wipe(); for (u32 k = 1; k <= 65; k++) { from_pso(k, 0, D); pssp_run(20000, 0, 0, 0); }
    from_pso(1, 0, D); eq("oldest forgotten", back(1), 0); from_pso(65, 0, D); eq("newest kept", back(65), 1); from_pso(3, 0, D); eq("third kept", back(3), 1);

    // a PSO running from a hard disk folder
    wipe(); from_pso(5, 0, "\\Device\\Harddisk0\\Partition6\\Games\\PSO"); back(5); eqs("hard disk path", sent.path, "\\Device\\Harddisk0\\Partition6\\Games\\PSO;default.xbe");
    // a page with no usable path or key is not a link
    from_pso(5, 0, ""); eq("no path", pssp_linked(), 0); from_pso(0, 0, D); eq("no key", pssp_linked(), 0);
    memset(&page, 0, sizeof page); page.there = 1; { u32 h[3] = { 0x4C505352u, 9, 0 }; memcpy(page.data, h, 12); memset(page.data + 12, 'x', sizeof page.data - 12); } pssp_init(); eq("path without an end", pssp_linked(), 0);

    if (bad) printf("pssptest: %d of %d checks FAILED\n", bad, checks); else printf("pssptest: all %d checks pass\n", checks);
    return bad != 0;
}
