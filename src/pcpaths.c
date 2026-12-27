// PC build only: where the save lives. Kept out of main.c because <windows.h> clashes with common.h (RGB etc.).
//   Windows: <Documents>\My Games\Ragol Survivors\save.dat (the Documents known folder, so OneDrive / moved
//            Documents folders work). Wide-char paths throughout, so non-ASCII user names are fine.
//   A save.dat left next to the exe by older builds is copied over once (the old file is left untouched).
//   Elsewhere (non-Windows test builds): next to the exe, as before.
//   The sf_* functions (common.h) work on save.dat and its .tmp / .bak / .bad neighbours: which = SF_*.
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>   // defines FOLDERID_Documents here (no -luuid needed)
#include <shlobj.h>
#include <knownfolders.h>
#include <io.h>

static wchar_t s_dir[MAX_PATH * 2], s_file[MAX_PATH * 2];
static char s_utf8[MAX_PATH * 4];

static void to_wide(const char *s, wchar_t *out, int cap) { if (!MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap)) out[0] = 0; }

// which 0 = the save file itself; the others replace its ".dat" ending (or are added to a name without one)
#define SF_CAP (MAX_PATH * 2 + 8)
static void sf_path(wchar_t *out, int which)
{
    static const wchar_t *const ext[] = { L"dat", L"tmp", L"bak", L"bad" };
    const wchar_t *f = s_file[0] ? s_file : L"save.dat";
    int n = (int)wcslen(f);
    if (n >= 4 && !_wcsicmp(f + n - 4, L".dat")) n -= 4;
    if (which == 0) _snwprintf(out, SF_CAP, L"%ls", f);
    else if (which > 3) _snwprintf(out, SF_CAP, L"%.*ls.bad%d", n, f, which - 2);
    else _snwprintf(out, SF_CAP, L"%.*ls.%ls", n, f, ext[which]);
}
int sf_exists(int which) { wchar_t p[SF_CAP]; sf_path(p, which); return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
int sf_move(int from, int to) { wchar_t a[SF_CAP], b[SF_CAP]; sf_path(a, from); sf_path(b, to); return MoveFileW(a, b) != 0; }
int sf_delete(int which) { wchar_t p[SF_CAP]; sf_path(p, which); return DeleteFileW(p) != 0; }

// exe_dir: SDL_GetBasePath() (UTF-8, trailing slash) or NULL. override: --save path or NULL. migrate: 0 for test runs.
void pc_save_init(const char *exe_dir, const char *override, int migrate)
{
    s_dir[0] = s_file[0] = 0;
    if (override && *override) {
        to_wide(override, s_file, MAX_PATH * 2);
    } else {
        PWSTR docs = NULL;
        if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_Documents, 0, NULL, &docs)) && docs) {
            _snwprintf(s_dir, MAX_PATH * 2, L"%ls\\My Games\\Ragol Survivors", docs);
            _snwprintf(s_file, MAX_PATH * 2, L"%ls\\save.dat", s_dir);
        }
        if (docs) CoTaskMemFree(docs);
        if (!s_file[0] && exe_dir) {   // no Documents folder (should not happen): fall back to the exe folder
            wchar_t w[MAX_PATH * 2]; to_wide(exe_dir, w, MAX_PATH * 2);
            _snwprintf(s_file, MAX_PATH * 2, L"%lssave.dat", w);
        }
        // one-time move from the old location (next to the exe): copy, never overwrite, never delete the old one
        // (nor when only a .tmp / .bak / .bad is there: the old file must not take the place of a newer save)
        if (migrate && s_dir[0] && exe_dir && !sf_exists(0) && !sf_exists(1) && !sf_exists(2) && !sf_exists(3)) {
            wchar_t w[MAX_PATH * 2], old[MAX_PATH * 2];
            to_wide(exe_dir, w, MAX_PATH * 2);
            _snwprintf(old, MAX_PATH * 2, L"%lssave.dat", w);
            if (GetFileAttributesW(old) != INVALID_FILE_ATTRIBUTES) {
                wchar_t mg[MAX_PATH * 2]; _snwprintf(mg, MAX_PATH * 2, L"%ls", s_dir);
                wchar_t *cut = wcsrchr(mg, L'\\'); if (cut) *cut = 0;   // ...\My Games
                CreateDirectoryW(mg, NULL); CreateDirectoryW(s_dir, NULL);
                CopyFileW(old, s_file, TRUE);
            }
        }
    }
    if (!WideCharToMultiByte(CP_UTF8, 0, s_file, -1, s_utf8, sizeof s_utf8, NULL, NULL)) s_utf8[0] = 0;
}

static void make_dirs(void)   // folders are made on the first write, not just by starting the game
{
    if (!s_dir[0]) return;
    wchar_t mg[MAX_PATH * 2]; _snwprintf(mg, MAX_PATH * 2, L"%ls", s_dir);
    wchar_t *cut = wcsrchr(mg, L'\\'); if (cut) *cut = 0;
    CreateDirectoryW(mg, NULL); CreateDirectoryW(s_dir, NULL);
}

// window.txt in the save's folder: "width height maximised" (0.9.9.4). A file of its own: the save is shared with the Xbox
static FILE *win_open(const wchar_t *mode)
{
    wchar_t p[SF_CAP]; _snwprintf(p, SF_CAP, L"%ls", s_file); p[SF_CAP - 1] = 0;
    wchar_t *a = wcsrchr(p, L'\\'), *b = wcsrchr(p, L'/'), *cut = a > b ? a : b;
    int n = cut ? (int)(cut + 1 - p) : 0;
    _snwprintf(p + n, SF_CAP - n, L"window.txt"); p[SF_CAP - 1] = 0;
    return _wfopen(p, mode);
}
int pc_window_load(int *w, int *h, int *maxed)
{
    FILE *f = win_open(L"rb"); int a, b, c;
    if (!f) return 0;
    int n = fscanf(f, "%d %d %d", &a, &b, &c); fclose(f);
    if (n != 3 || a < 1 || b < 1 || a > 32767 || b > 32767) return 0;
    *w = a; *h = b; *maxed = c == 1;
    return 1;
}
void pc_window_save(int w, int h, int maxed)
{
    make_dirs();
    FILE *f = win_open(L"wb"); if (!f) return;
    fprintf(f, "%d %d %d\n", w, h, maxed); fclose(f);
}

FILE *sf_open(int which, const char *mode)
{
    if (strchr(mode, 'w')) make_dirs();
    wchar_t p[SF_CAP]; sf_path(p, which);
    wchar_t wm[8]; to_wide(mode, wm, 8);
    return _wfopen(p, wm);
}

int sf_write(int which, const void *data, int size)
{
    FILE *f = sf_open(which, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, size, f) == (size_t)size && fflush(f) == 0;
    // onto the disk, not only into Windows' cache (a power cut could leave the renamed file empty); where the drive
    // refuses, the save still counts
    if (ok) _commit(_fileno(f));
    return fclose(f) == 0 && ok;
}

const char *pc_save_path(void) { return s_utf8; }

#else   // non-Windows PC test build: next to the exe
#include <unistd.h>
static char s_file[1024] = "save.dat";
void pc_save_init(const char *exe_dir, const char *override, int migrate)
{
    (void)migrate;
    if (override && *override) snprintf(s_file, sizeof s_file, "%s", override);
    else if (exe_dir) snprintf(s_file, sizeof s_file, "%ssave.dat", exe_dir);
}
static void sf_path(char *out, int cap, int which)
{
    static const char *const ext[] = { "dat", "tmp", "bak", "bad" };
    int n = (int)strlen(s_file);
    if (n >= 4 && !strcmp(s_file + n - 4, ".dat")) n -= 4;
    if (which == 0) snprintf(out, cap, "%s", s_file);
    else if (which > 3) snprintf(out, cap, "%.*s.bad%d", n, s_file, which - 2);
    else snprintf(out, cap, "%.*s.%s", n, s_file, ext[which]);
}
FILE *sf_open(int which, const char *mode) { char p[1040]; sf_path(p, sizeof p, which); return fopen(p, mode); }
int sf_write(int which, const void *data, int size)
{
    FILE *f = sf_open(which, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, size, f) == (size_t)size && fflush(f) == 0;
    if (ok) fsync(fileno(f));   // best effort
    return fclose(f) == 0 && ok;
}
int sf_exists(int which) { FILE *f = sf_open(which, "rb"); if (f) fclose(f); return f != NULL; }
int sf_move(int from, int to) { char a[1040], b[1040]; sf_path(a, sizeof a, from); sf_path(b, sizeof b, to); return !sf_exists(to) && rename(a, b) == 0; }
int sf_delete(int which) { char p[1040]; sf_path(p, sizeof p, which); return remove(p) == 0; }
const char *pc_save_path(void) { return s_file; }
int pc_window_load(int *w, int *h, int *maxed) { (void)w; (void)h; (void)maxed; return 0; }   // (not kept here)
void pc_window_save(int w, int h, int maxed) { (void)w; (void)h; (void)maxed; }
#endif
