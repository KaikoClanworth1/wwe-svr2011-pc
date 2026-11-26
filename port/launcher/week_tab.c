/* WWE SmackDown vs. Raw 2011 PC launcher - Extra Universe Mode's week plan page (week_tab.h).
 *
 * The plan file is the game's (src/extra_universe.cpp ReadPlan): "#" lines and lines without "=" are skipped; the
 * day is the key's first three letters; a value is raw / smackdown / superstars / none, a show mod (its folder or
 * name: "tue=nxt"), or a show typed by hand "<name>,<base>[,<arena>]". The game refuses the whole plan (the stock
 * week, a log line) when a stock show is on two days - counting the days left out on their stock show - so Save
 * refuses it here first, with the reason on the status line.
 *
 * Show mods: Mods\Shows\<folder>\manifest.txt (type=show; name=, base=raw|smackdown|superstars, arena=<number>,
 * day=<weekday> - a suggestion this page uses when there is no plan yet); a "disabled" file in the folder turns it
 * off. Each Show list: the fixed items, "New custom show...", then the installed show mods.
 *
 * Arena: "Base show's arena" (no number written), then the arenas known by name, 0-18 (the Universe chat: the game's
 * own show tables; 19-28 unknown, 29 the practice ring, 20 likely a Chamber-only set - not offered). The game passes
 * 0-29 on, so 19-29 read from a plan or a manifest stay ("Arena <n>"); a number above 29 shows as
 * "Arena <n> (not used - base show's arena)" and is saved without it. Later: arena mods through arena_mod=<folder>. */
#include "week_tab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum { W_BACK, W_STOCK, W_SAVE, W_STATUS, W_RULES, W_HEAD, W_ROWS = W_HEAD + 5, W_COUNT = W_ROWS + 7 * 5 };
enum { R_DAY, R_SHOW, R_NAME, R_BASE, R_ARENA };       /* a row's controls */
enum { S_STOCK, S_NONE, S_RAW, S_SMACKDOWN, S_SUPERSTARS, S_CUSTOM, S_MODS };  /* the Show list (mods from S_MODS) */
#define NAME_MAX 47   /* (the game keeps 47 bytes of a name) */
#define MODS_MAX 64
#define N_ARENAS 19   /* (the list: 0-18, the arenas known by name - the Universe chat, UNIVERSE.md 4.7) */
#define N_PASSED 30   /* (the numbers the game passes on for a show: 0-29; others give the base show's arena) */
#define A_EXTRA (N_ARENAS + 1)   /* (the Arena list's "Arena <n>" item, when there is one) */

static const WCHAR *const k_days[7] = { L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday",
                                        L"Sunday" };
static const char *const k_keys[7] = { "mon", "tue", "wed", "thu", "fri", "sat", "sun" };
/* The stock week (extra_universe.cpp StockType): 1 RAW, 2 SmackDown, 4 Superstars; Sunday's pay-per-view is the
   month's last Sunday only, outside the plan. */
static const int k_stock[7] = { 1, 0, 0, 4, 2, 0, 0 };
static const char *const k_base_keys[3] = { "raw", "smackdown", "superstars" };
static const WCHAR *const k_base_names[3] = { L"RAW", L"SmackDown", L"Superstars" };
/* The stock arenas by number (bgNN.pac; names as the Mod Maker's g_arenas). */
static const WCHAR *const k_arenas[N_ARENAS] = {
    L"SmackDown", L"RAW", L"ECW", L"Tribute to the Troops", L"SummerSlam", L"Breaking Point", L"Hell in a Cell",
    L"Survivor Series", L"TLC", L"Royal Rumble", L"Elimination Chamber", L"WrestleMania XXVI", L"Backlash",
    L"Judgment Day", L"Night of Champions", L"The Bash", L"Extreme Rules", L"Superstars", L"Bragging Rights" };

typedef struct {
    WCHAR folder[64], name[NAME_MAX + 1];
    int base, arena, day;   /* (arena / day: -1 when the manifest has none) */
} ShowMod;

static HWND s_wnd, s_c[W_COUNT];
static int s_base, s_dirty, s_mode_on, s_filling;
static void (*s_back)(void);
static WCHAR s_file[MAX_PATH];
static ShowMod s_mods[MODS_MAX];
static int s_nmods;
static int s_arena_extra[7];   /* (a row's "Arena <n>" number) */

static HWND row(int d, int k) { return s_c[W_ROWS + d * 5 + k]; }
static int sel_of(int d) { return (int)SendMessageW(row(d, R_SHOW), CB_GETCURSEL, 0, 0); }
static int type_of_sel(int sel) { return sel == S_RAW ? 1 : sel == S_SMACKDOWN ? 2 : sel == S_SUPERSTARS ? 4 : 0; }
static const WCHAR *type_name(int t) { return t == 1 ? L"RAW" : t == 2 ? L"SmackDown" : L"Superstars"; }
static const ShowMod *mod_of_sel(int sel) { return sel >= S_MODS && sel < S_MODS + s_nmods ? &s_mods[sel - S_MODS] : NULL; }

static void status(const WCHAR *text) { SetWindowTextW(s_c[W_STATUS], text); }

/* The Arena list: -1 the base show's, 0-18 by name; 19-29 from a plan or manifest: "Arena <n>" (kept - the game
   takes it); more: "Arena <n> (not used ...)" (saved without it). */
static void arena_set(int d, int n)
{
    HWND c = row(d, R_ARENA);
    if ((int)SendMessageW(c, CB_GETCOUNT, 0, 0) > A_EXTRA)
        SendMessageW(c, CB_DELETESTRING, A_EXTRA, 0);
    if (n >= N_ARENAS) {   /* (the game takes arena numbers 0-29 only: an arena mod has none) */
        WCHAR t[64];
        swprintf_s(t, 64, n < N_PASSED ? L"Arena %d" : L"Arena %d (not used - base show's arena)", n);
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)t);
        s_arena_extra[d] = n;
    }
    SendMessageW(c, CB_SETCURSEL, (WPARAM)(n < 0 ? 0 : n < N_ARENAS ? n + 1 : A_EXTRA), 0);
}
static int arena_get(int d)
{
    const int a = (int)SendMessageW(row(d, R_ARENA), CB_GETCURSEL, 0, 0);
    return a > 0 && a <= N_ARENAS ? a - 1                                     /* (by name) */
         : a == A_EXTRA && s_arena_extra[d] < N_PASSED ? s_arena_extra[d] : -1;  /* (above 29: saved without it) */
}
static int arena_unused(int d)
{
    return (int)SendMessageW(row(d, R_ARENA), CB_GETCURSEL, 0, 0) == A_EXTRA && s_arena_extra[d] >= N_PASSED;
}

/* A row's Name / Based on / Arena: typed for a new custom show, the manifest's (greyed) for a show mod. */
static void row_enable(int d)
{
    const int sel = sel_of(d), custom = sel == S_CUSTOM;
    const ShowMod *m = mod_of_sel(sel);
    if (m) {
        SetWindowTextW(row(d, R_NAME), m->name);
        SendMessageW(row(d, R_BASE), CB_SETCURSEL, (WPARAM)m->base, 0);
        arena_set(d, m->arena);
    }
    EnableWindow(row(d, R_NAME), custom);
    EnableWindow(row(d, R_BASE), custom);
    EnableWindow(row(d, R_ARENA), custom);
}

static void row_set(int d, int sel, const WCHAR *name, int base, int arena)
{
    SendMessageW(row(d, R_SHOW), CB_SETCURSEL, (WPARAM)sel, 0);
    SetWindowTextW(row(d, R_NAME), name ? name : L"");
    SendMessageW(row(d, R_BASE), CB_SETCURSEL, (WPARAM)(base >= 0 && base < 3 ? base : 0), 0);
    arena_set(d, arena);
    row_enable(d);
}

static void trim(WCHAR *s)
{
    size_t n = wcslen(s), a = 0;
    while (n && (s[n - 1] == L' ' || s[n - 1] == L'\t' || s[n - 1] == L'\r' || s[n - 1] == L'\n'))
        s[--n] = 0;
    while (s[a] == L' ' || s[a] == L'\t')
        a++;
    if (a)
        memmove(s, s + a, (n - a + 1) * sizeof(WCHAR));
}
static void trim8(char *s)
{
    size_t n = strlen(s), a = 0;
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n'))
        s[--n] = 0;
    while (s[a] == ' ' || s[a] == '\t')
        a++;
    if (a)
        memmove(s, s + a, n - a + 1);
}
static int base_of(const char *s)
{
    int k;
    for (k = 0; k < 3; k++)
        if (!_stricmp(s, k_base_keys[k]))
            return k;
    return -1;
}

/* The installed, switched-on show mods (Mods\Shows\<folder>\manifest.txt, type=show, a base). */
static void mods_scan(const WCHAR *shows_dir)
{
    WIN32_FIND_DATAW fd;
    WCHAR pat[MAX_PATH];
    HANDLE h;
    s_nmods = 0;
    if (!shows_dir || !shows_dir[0])
        return;
    swprintf_s(pat, MAX_PATH, L"%s\\*", shows_dir);
    if ((h = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE)
        return;
    do {
        WCHAR p[MAX_PATH];
        FILE *f = NULL;
        char line[256];
        ShowMod m;
        int is_show = 0, d;
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.' || s_nmods >= MODS_MAX ||
            wcslen(fd.cFileName) >= 64)
            continue;
        swprintf_s(p, MAX_PATH, L"%s\\%s\\disabled", shows_dir, fd.cFileName);
        if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES)
            continue;   /* (switched off) */
        swprintf_s(p, MAX_PATH, L"%s\\%s\\manifest.txt", shows_dir, fd.cFileName);
        if (_wfopen_s(&f, p, L"rb") || !f)
            continue;
        memset(&m, 0, sizeof m);
        m.base = m.arena = m.day = -1;
        wcscpy_s(m.folder, 64, fd.cFileName);
        while (fgets(line, sizeof line, f)) {
            char *eq = strchr(line, '='), *v;
            if (!eq || line[0] == '#')
                continue;
            *eq = 0;
            v = eq + 1;
            trim8(line);
            trim8(v);
            if (!_stricmp(line, "type")) is_show = !_stricmp(v, "show");
            else if (!_stricmp(line, "name")) MultiByteToWideChar(CP_UTF8, 0, v, -1, m.name, NAME_MAX + 1);
            else if (!_stricmp(line, "base")) m.base = base_of(v);
            else if (!_stricmp(line, "arena") && v[0] >= '0' && v[0] <= '9') m.arena = atoi(v);
            else if (!_stricmp(line, "day"))
                for (d = 0; d < 7; d++)
                    if (!_strnicmp(v, k_keys[d], 3))
                        m.day = d;
        }
        fclose(f);
        m.name[NAME_MAX] = 0;
        if (!is_show || m.base < 0)
            continue;
        if (!m.name[0])
            wcscpy_s(m.name, NAME_MAX + 1, m.folder);
        s_mods[s_nmods++] = m;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

/* A plan value that names a show mod (its folder or its name), or -1. */
static int mod_named(const WCHAR *v)
{
    int i;
    for (i = 0; i < s_nmods; i++)
        if (!_wcsicmp(v, s_mods[i].folder) || !_wcsicmp(v, s_mods[i].name))
            return i;
    return -1;
}

/* The rules (the game's, and each show once a week - its cards are kept per name): 0 and why in msg. */
static int check(WCHAR *msg, size_t n)
{
    int d, e, count[5] = { 0 };
    int first[5] = { -1, -1, -1, -1, -1 };
    WCHAR names[7][NAME_MAX + 2];
    for (d = 0; d < 7; d++) {
        const int sel = sel_of(d);
        const int t = sel == S_STOCK ? k_stock[d] : type_of_sel(sel);
        const ShowMod *m = mod_of_sel(sel);
        names[d][0] = 0;
        if (t) {
            if (count[t]++ && first[t] >= 0) {
                swprintf_s(msg, n, L"%s is on %s and %s: a stock show at most once a week (a day left on its stock "
                                   L"show counts). Make one of them a custom show based on %s.",
                           type_name(t), k_days[first[t]], k_days[d], type_name(t));
                return 0;
            }
            first[t] = d;
        }
        if (m)
            wcscpy_s(names[d], NAME_MAX + 2, m->name);
        if (sel == S_CUSTOM) {
            const WCHAR *p;
            GetWindowTextW(row(d, R_NAME), names[d], NAME_MAX + 2);
            trim(names[d]);
            if (!names[d][0]) {
                swprintf_s(msg, n, L"%s: the new custom show needs a name.", k_days[d]);
                return 0;
            }
            for (p = names[d]; *p; p++)
                if (*p < 32 || *p > 126 || *p == L',' || *p == L'=') {
                    swprintf_s(msg, n, L"%s: a show's name is letters, numbers, spaces and simple marks (no commas, "
                                       L"no = and no accents - the game's menus show plain letters).", k_days[d]);
                    return 0;
                }
            if (names[d][0] == L'#') {
                swprintf_s(msg, n, L"%s: a show's name can't start with #.", k_days[d]);
                return 0;
            }
            if (mod_named(names[d]) >= 0) {
                swprintf_s(msg, n, L"%s: a show mod is called %s - pick it in the Show list, or give this show "
                                   L"another name.", k_days[d], names[d]);
                return 0;
            }
        }
        if (names[d][0])
            for (e = 0; e < d; e++)
                if (names[e][0] && !_wcsicmp(names[e], names[d])) {
                    swprintf_s(msg, n, L"%s is on %s and %s: each show once a week (its cards are kept by its name).",
                               names[d], k_days[e], k_days[d]);
                    return 0;
                }
    }
    msg[0] = 0;
    return 1;
}

static void show_state(void)
{
    WCHAR msg[400];
    int d;
    if (!s_file[0]) {
        status(L"Choose the game folder on the Play tab first.");
        return;
    }
    if (!check(msg, 400)) {
        status(msg);
        return;
    }
    for (d = 0; d < 7; d++)
        if (sel_of(d) == S_CUSTOM && arena_unused(d)) {
            swprintf_s(msg, 400, L"%s: arena %d is outside 0-29 - the game uses the base show's arena there, and "
                                 L"Save week writes the day without it.", k_days[d], s_arena_extra[d]);
            status(msg);
            return;
        }
    status(s_mode_on ? (s_dirty ? L"Not saved yet." : L"")
                     : L"Extra Universe Mode is off (Settings -> Universe): the game keeps the stock week until it "
                       L"is ticked.");
}

void week_build(HWND wnd, mods_add_fn add, int tab, int id_base, int x0, void (*back)(void))
{
    static const WCHAR *const items[] = { L"No show", L"RAW", L"SmackDown", L"Superstars", L"New custom show\x2026" };
    int d, k, x;
#define C(i, cls, text, style, x, y, w, h) (s_c[i] = add(tab, cls, text, style, x, y, w, h, id_base + (i)))
    s_wnd = wnd;
    s_base = id_base;
    x = x0;
    s_back = back;
    s_filling = 1;  /* (row_set's EN_CHANGE: not a change) */
    add(tab, L"Button", L"Week plan", BS_GROUPBOX, x, 14, 620, 270, 0);
    C(W_HEAD + 0, L"Static", L"Day", SS_LEFT, x + 16, 40, 62, 18);
    C(W_HEAD + 1, L"Static", L"Show", SS_LEFT, x + 86, 40, 136, 18);
    C(W_HEAD + 2, L"Static", L"Name", SS_LEFT, x + 228, 40, 118, 18);
    C(W_HEAD + 3, L"Static", L"Based on", SS_LEFT, x + 352, 40, 96, 18);
    C(W_HEAD + 4, L"Static", L"Arena", SS_LEFT, x + 454, 40, 150, 18);
    for (d = 0; d < 7; d++) {
        const int y = 62 + 30 * d, i = W_ROWS + d * 5;
        WCHAR stock[40];
        C(i + R_DAY, L"Static", k_days[d], SS_LEFT, x + 16, y + 4, 68, 20);
        C(i + R_SHOW, L"ComboBox", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x + 86, y, 136, 260);
        swprintf_s(stock, 40, L"Stock: %s", k_stock[d] ? type_name(k_stock[d]) : L"no show");
        SendMessageW(s_c[i + R_SHOW], CB_ADDSTRING, 0, (LPARAM)stock);
        for (k = 0; k < 5; k++)
            SendMessageW(s_c[i + R_SHOW], CB_ADDSTRING, 0, (LPARAM)items[k]);
        C(i + R_NAME, L"Edit", L"", ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, x + 228, y, 118, 24);
        SendMessageW(s_c[i + R_NAME], EM_LIMITTEXT, NAME_MAX, 0);
        C(i + R_BASE, L"ComboBox", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x + 352, y, 96, 200);
        for (k = 0; k < 3; k++)
            SendMessageW(s_c[i + R_BASE], CB_ADDSTRING, 0, (LPARAM)k_base_names[k]);
        C(i + R_ARENA, L"ComboBox", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x + 454, y, 150, 300);
        SendMessageW(s_c[i + R_ARENA], CB_ADDSTRING, 0, (LPARAM)L"Base show's arena");
        for (k = 0; k < N_ARENAS; k++)
            SendMessageW(s_c[i + R_ARENA], CB_ADDSTRING, 0, (LPARAM)k_arenas[k]);
        row_set(d, S_STOCK, NULL, 0, -1);
    }
    add(tab, L"Button", L"Rules", BS_GROUPBOX, x, 294, 620, 136, 0);
    C(W_RULES, L"Static",
      L"One show a day. RAW, SmackDown and Superstars at most once a week each - a day left on its stock show "
      L"counts. Each custom show once a week.\r\n"
      L"The pay-per-view keeps the last Sunday of the month: the plan's Sunday runs on the other Sundays.\r\n"
      L"A custom show plays like the show it is based on (match style and roster). Show mods (Mods\\Shows) are "
      L"in the Show list; a new custom show is a name you type.\r\n"
      L"Saved in Saves\\.universe\\extra_plan.txt; the game reads it when it starts.",
      SS_LEFT | SS_NOPREFIX, x + 16, 318, 588, 104);
    C(W_STATUS, L"Static", L"", SS_LEFT | SS_NOPREFIX, x, 440, 620, 52);
    C(W_BACK, L"Button", L"Back", BS_PUSHBUTTON | WS_TABSTOP, x, 552, 140, 28);
    C(W_STOCK, L"Button", L"Stock week", BS_PUSHBUTTON | WS_TABSTOP, x + 150, 552, 120, 28);
    C(W_SAVE, L"Button", L"Save week", BS_PUSHBUTTON | WS_TABSTOP, x + 512, 552, 108, 28);
    s_filling = 0;
#undef C
}

void week_show(const WCHAR *plan_file, const WCHAR *shows_dir, int mode_on)
{
    FILE *f = NULL;
    char line[256];
    int d, i, odd = 0, have_plan = 0, suggested = 0;
    s_mode_on = mode_on;
    s_filling = 1;
    mods_scan(shows_dir);
    for (d = 0; d < 7; d++) {   /* (the Show lists: fixed items, then this folder's show mods) */
        HWND c = row(d, R_SHOW);
        while ((int)SendMessageW(c, CB_GETCOUNT, 0, 0) > S_MODS)
            SendMessageW(c, CB_DELETESTRING, S_MODS, 0);
        for (i = 0; i < s_nmods; i++) {
            WCHAR t[NAME_MAX + 16];
            swprintf_s(t, NAME_MAX + 16, L"Show: %s", s_mods[i].name);
            SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)t);
        }
        row_set(d, S_STOCK, NULL, 0, -1);
    }
    wcscpy_s(s_file, MAX_PATH, plan_file ? plan_file : L"");
    if (s_file[0] && _wfopen_s(&f, s_file, L"rb") == 0 && f) {
        have_plan = 1;
        while (fgets(line, sizeof line, f)) {
            char *eq = strchr(line, '='), *v, *parts[4];
            int n = 0, k, sel = -1, base = -1, arena = -1;
            WCHAR name[NAME_MAX + 2] = L"";
            char *s = line;
            while (*s == ' ' || *s == '\t')
                s++;
            if (!*s || *s == '#' || *s == '\r' || *s == '\n' || !eq)
                continue;
            *eq = 0;
            for (d = 0; d < 7; d++)
                if (!_strnicmp(s, k_keys[d], 3))
                    break;
            if (d == 7) {
                odd = 1;
                continue;
            }
            for (v = eq + 1; n < 4;) {
                char *c = strchr(v, ',');
                parts[n++] = v;
                if (!c)
                    break;
                *c = 0;
                v = c + 1;
            }
            for (k = 0; k < n; k++)
                trim8(parts[k]);
            if (n == 1) {
                sel = !_stricmp(parts[0], "none") ? S_NONE : !_stricmp(parts[0], "raw") ? S_RAW
                    : !_stricmp(parts[0], "smackdown") ? S_SMACKDOWN : !_stricmp(parts[0], "superstars") ? S_SUPERSTARS
                    : -1;
                if (sel < 0 && parts[0][0]) {   /* (a show mod, by folder or name) */
                    MultiByteToWideChar(CP_UTF8, 0, parts[0], -1, name, NAME_MAX + 1);
                    k = mod_named(name);
                    sel = k >= 0 ? S_MODS + k : -1;
                }
            } else if (n <= 3) {
                base = base_of(parts[1]);
                if (base >= 0 && parts[0][0]) {
                    sel = S_CUSTOM;
                    MultiByteToWideChar(CP_UTF8, 0, parts[0], -1, name, NAME_MAX + 1);
                    if (n == 3 && parts[2][0] >= '0' && parts[2][0] <= '9')
                        arena = atoi(parts[2]);
                }
            }
            if (sel < 0) {
                odd = 1;
                continue;
            }
            row_set(d, sel, name, base, arena);
        }
        fclose(f);
    }
    if (!have_plan)   /* (no plan yet: the show mods on the days their makers suggest) */
        for (i = 0; i < s_nmods; i++)
            if (s_mods[i].day >= 0 && sel_of(s_mods[i].day) == S_STOCK) {
                row_set(s_mods[i].day, S_MODS + i, NULL, 0, -1);
                suggested = 1;
            }
    s_filling = 0;
    s_dirty = suggested;
    show_state();
    if (odd)
        status(L"The plan file had lines the launcher doesn't understand (or a show mod that is not installed or "
               L"is switched off) - those days show their stock show. Save week writes the plan as shown.");
    else if (suggested && s_file[0] && s_mode_on)
        status(L"No plan yet: the show mods are on the days they suggest. Save week to keep it.");
}

int week_save(void)
{
    WCHAR msg[400], dir[MAX_PATH], tmp[MAX_PATH], *slash;
    FILE *f;
    int d, lines = 0;
    if (!s_file[0]) {
        show_state();
        return 0;
    }
    if (!check(msg, 400)) {
        status(msg);
        return 0;
    }
    wcscpy_s(dir, MAX_PATH, s_file);
    slash = wcsrchr(dir, L'\\');
    if (slash)
        *slash = 0;
    CreateDirectoryW(dir, NULL);  /* (Saves\.universe; Saves is there once the game ran) */
    swprintf_s(tmp, MAX_PATH, L"%s.tmp", s_file);
    if (_wfopen_s(&f, tmp, L"wb") || !f) {
        status(L"The week plan could not be saved (is the game folder read-only?).");
        return 0;
    }
    fputs("# Extra Universe Mode - the week plan (the launcher's Settings -> Universe -> Edit week).\n"
          "# A day left out keeps its stock show.\n", f);
    for (d = 0; d < 7; d++) {
        const int sel = sel_of(d);
        const ShowMod *m = mod_of_sel(sel);
        if (sel == S_STOCK)
            continue;
        if (m) {   /* (a show mod: by its folder) */
            char f8[200];
            WideCharToMultiByte(CP_UTF8, 0, m->folder, -1, f8, (int)sizeof f8, NULL, NULL);
            fprintf(f, "%s=%s\n", k_keys[d], f8);
        } else if (sel == S_CUSTOM) {
            WCHAR name[NAME_MAX + 2];
            char n8[NAME_MAX * 3 + 1];
            const int base = (int)SendMessageW(row(d, R_BASE), CB_GETCURSEL, 0, 0), arena = arena_get(d);
            GetWindowTextW(row(d, R_NAME), name, NAME_MAX + 2);
            trim(name);
            WideCharToMultiByte(CP_UTF8, 0, name, -1, n8, (int)sizeof n8, NULL, NULL);
            fprintf(f, "%s=%s,%s", k_keys[d], n8, k_base_keys[base >= 0 && base < 3 ? base : 0]);
            if (arena >= 0)
                fprintf(f, ",%d", arena);
            fputc('\n', f);
        } else {
            fprintf(f, "%s=%s\n", k_keys[d], sel == S_NONE ? "none" : k_base_keys[sel - S_RAW]);
        }
        lines++;
    }
    fclose(f);
    if (!lines) {  /* (the stock week: no plan) */
        DeleteFileW(tmp);
        DeleteFileW(s_file);
    } else if (!MoveFileExW(tmp, s_file, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp);
        status(L"The week plan could not be saved.");
        return 0;
    }
    s_dirty = 0;
    status(!s_mode_on ? L"Saved. Extra Universe Mode is off (Settings -> Universe): tick it for the game to use it."
                      : lines ? L"Saved. The game uses it the next time it starts."
                              : L"Saved: the stock week (no plan file).");
    return 1;
}

int week_leave(void)
{
    int r;
    if (!s_dirty)
        return 1;
    r = MessageBoxW(s_wnd, L"Save the week plan?", L"Week plan", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL)
        return 0;
    if (r == IDYES && !week_save())
        return 0;  /* (a rule broken: stay, the status line says which) */
    s_dirty = 0;
    return 1;
}

int week_is_primary(int id) { return s_wnd && id == s_base + W_SAVE; }

int week_command(int id, int code)
{
    const int k = id - s_base;
    int d;
    if (!s_wnd || k < 0 || k >= W_COUNT)
        return 0;
    if (k == W_BACK && code == BN_CLICKED) {
        if (week_leave() && s_back)
            s_back();
    } else if (k == W_SAVE && code == BN_CLICKED) {
        week_save();
    } else if (k == W_STOCK && code == BN_CLICKED) {
        for (d = 0; d < 7; d++)
            row_set(d, S_STOCK, NULL, 0, -1);
        s_dirty = 1;
        show_state();
    } else if (k >= W_ROWS && !s_filling && (code == CBN_SELCHANGE || code == EN_CHANGE)) {
        d = (k - W_ROWS) / 5;
        if ((k - W_ROWS) % 5 == R_SHOW) {
            WCHAR name[NAME_MAX + 2];
            s_filling = 1;   /* (a show mod's name / arena filled in: not typed) */
            GetWindowTextW(row(d, R_NAME), name, NAME_MAX + 2);
            if (sel_of(d) == S_CUSTOM && mod_named(name) >= 0) {   /* (from a show mod to a new one: a fresh name) */
                SetWindowTextW(row(d, R_NAME), L"");
                arena_set(d, -1);
            }
            row_enable(d);
            s_filling = 0;
        }
        s_dirty = 1;
        show_state();
    }
    return 1;
}
