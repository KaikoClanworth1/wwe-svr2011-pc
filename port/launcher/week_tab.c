/* WWE SmackDown vs. Raw 2011 PC launcher - Extra Universe Mode's week plan page (week_tab.h).
 *
 * The plan file is the game's (src/extra_universe.cpp ReadPlan): "#" lines and lines without "=" are skipped; the
 * day is the key's first three letters; a value is raw / smackdown / superstars / none, or "<name>,<base>[,<arena>]".
 * The game refuses the whole plan (the stock week, a log line) when a stock show is on two days - counting the days
 * left out on their stock show - so Save refuses it here first, with the reason on the status line.
 *
 * Later: show mods (Mods\Shows\<folder>\manifest.txt, type=show) add their shows to the Show lists after
 * "Custom show" (name and base from the manifest) - week_build's items are the fixed part. */
#include "week_tab.h"

#include <stdio.h>
#include <string.h>
#include <wchar.h>

enum { W_BACK, W_STOCK, W_SAVE, W_STATUS, W_RULES, W_HEAD, W_ROWS = W_HEAD + 5, W_COUNT = W_ROWS + 7 * 5 };
enum { R_DAY, R_SHOW, R_NAME, R_BASE, R_ARENA };       /* a row's controls */
enum { S_STOCK, S_NONE, S_RAW, S_SMACKDOWN, S_SUPERSTARS, S_CUSTOM };  /* the Show list */
#define NAME_MAX 47   /* (the game keeps 47 bytes of a name) */

static const WCHAR *const k_days[7] = { L"Monday", L"Tuesday", L"Wednesday", L"Thursday", L"Friday", L"Saturday",
                                        L"Sunday" };
static const char *const k_keys[7] = { "mon", "tue", "wed", "thu", "fri", "sat", "sun" };
/* The stock week (extra_universe.cpp StockType): 1 RAW, 2 SmackDown, 4 Superstars; Sunday's pay-per-view is the
   month's last Sunday only, outside the plan. */
static const int k_stock[7] = { 1, 0, 0, 4, 2, 0, 0 };
static const char *const k_base_keys[3] = { "raw", "smackdown", "superstars" };
static const WCHAR *const k_base_names[3] = { L"RAW", L"SmackDown", L"Superstars" };

static HWND s_wnd, s_c[W_COUNT];
static int s_base, s_dirty, s_mode_on, s_filling;
static void (*s_back)(void);
static WCHAR s_file[MAX_PATH];

static HWND row(int d, int k) { return s_c[W_ROWS + d * 5 + k]; }
static int type_of_sel(int sel) { return sel == S_RAW ? 1 : sel == S_SMACKDOWN ? 2 : sel == S_SUPERSTARS ? 4 : 0; }
static const WCHAR *type_name(int t) { return t == 1 ? L"RAW" : t == 2 ? L"SmackDown" : L"Superstars"; }

static void status(const WCHAR *text) { SetWindowTextW(s_c[W_STATUS], text); }

static void row_enable(int d)
{
    const int custom = (int)SendMessageW(row(d, R_SHOW), CB_GETCURSEL, 0, 0) == S_CUSTOM;
    EnableWindow(row(d, R_NAME), custom);
    EnableWindow(row(d, R_BASE), custom);
    EnableWindow(row(d, R_ARENA), custom);
}

static void row_set(int d, int sel, const WCHAR *name, int base, const WCHAR *arena)
{
    SendMessageW(row(d, R_SHOW), CB_SETCURSEL, (WPARAM)sel, 0);
    SetWindowTextW(row(d, R_NAME), name ? name : L"");
    SendMessageW(row(d, R_BASE), CB_SETCURSEL, (WPARAM)(base >= 0 && base < 3 ? base : 0), 0);
    SetWindowTextW(row(d, R_ARENA), arena ? arena : L"");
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

/* The rules (the game's, and one show per custom name a week): 0 and why in msg when one is broken. */
static int check(WCHAR *msg, size_t n)
{
    int d, e, count[5] = { 0 };
    int first[5] = { -1, -1, -1, -1, -1 };
    WCHAR names[7][NAME_MAX + 2];
    for (d = 0; d < 7; d++) {
        const int sel = (int)SendMessageW(row(d, R_SHOW), CB_GETCURSEL, 0, 0);
        const int t = sel == S_STOCK ? k_stock[d] : type_of_sel(sel);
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
        if (sel == S_CUSTOM) {
            const WCHAR *p;
            GetWindowTextW(row(d, R_NAME), names[d], NAME_MAX + 2);
            trim(names[d]);
            if (!names[d][0]) {
                swprintf_s(msg, n, L"%s: the custom show needs a name.", k_days[d]);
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
            for (e = 0; e < d; e++)
                if (names[e][0] && !_wcsicmp(names[e], names[d])) {
                    swprintf_s(msg, n, L"%s is on %s and %s: each custom show once a week (give the second one "
                                       L"another name).", names[d], k_days[e], k_days[d]);
                    return 0;
                }
        }
    }
    msg[0] = 0;
    return 1;
}

static void show_state(void)
{
    WCHAR msg[400];
    if (!s_file[0]) {
        status(L"Choose the game folder on the Play tab first.");
        return;
    }
    if (!check(msg, 400)) {
        status(msg);
        return;
    }
    status(s_mode_on ? (s_dirty ? L"Not saved yet." : L"")
                     : L"Extra Universe Mode is off (Settings -> Universe): the game keeps the stock week until it "
                       L"is ticked.");
}

void week_build(HWND wnd, mods_add_fn add, int tab, int id_base, int x0, void (*back)(void))
{
    static const WCHAR *const items[] = { L"No show", L"RAW", L"SmackDown", L"Superstars", L"Custom show" };
    int d, k, x;
#define C(i, cls, text, style, x, y, w, h) (s_c[i] = add(tab, cls, text, style, x, y, w, h, id_base + (i)))
    s_wnd = wnd;
    s_base = id_base;
    x = x0;
    s_back = back;
    s_filling = 1;  /* (row_set's EN_CHANGE: not a change) */
    add(tab, L"Button", L"Week plan", BS_GROUPBOX, x, 14, 560, 270, 0);
    C(W_HEAD + 0, L"Static", L"Day", SS_LEFT, x + 16, 40, 66, 18);
    C(W_HEAD + 1, L"Static", L"Show", SS_LEFT, x + 92, 40, 140, 18);
    C(W_HEAD + 2, L"Static", L"Custom show's name", SS_LEFT | SS_NOPREFIX, x + 244, 40, 136, 18);
    C(W_HEAD + 3, L"Static", L"Based on", SS_LEFT, x + 386, 40, 100, 18);
    C(W_HEAD + 4, L"Static", L"Arena", SS_LEFT, x + 494, 40, 54, 18);
    for (d = 0; d < 7; d++) {
        const int y = 62 + 30 * d, i = W_ROWS + d * 5;
        WCHAR stock[40];
        C(i + R_DAY, L"Static", k_days[d], SS_LEFT, x + 16, y + 4, 74, 20);
        C(i + R_SHOW, L"ComboBox", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x + 92, y, 144, 220);
        swprintf_s(stock, 40, L"Stock: %s", k_stock[d] ? type_name(k_stock[d]) : L"no show");
        SendMessageW(s_c[i + R_SHOW], CB_ADDSTRING, 0, (LPARAM)stock);
        for (k = 0; k < 5; k++)
            SendMessageW(s_c[i + R_SHOW], CB_ADDSTRING, 0, (LPARAM)items[k]);
        /* (later: the show mods' shows here, after Custom show) */
        C(i + R_NAME, L"Edit", L"", ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, x + 244, y, 134, 24);
        SendMessageW(s_c[i + R_NAME], EM_LIMITTEXT, NAME_MAX, 0);
        C(i + R_BASE, L"ComboBox", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x + 386, y, 100, 200);
        for (k = 0; k < 3; k++)
            SendMessageW(s_c[i + R_BASE], CB_ADDSTRING, 0, (LPARAM)k_base_names[k]);
        C(i + R_ARENA, L"Edit", L"", ES_AUTOHSCROLL | ES_NUMBER | WS_BORDER | WS_TABSTOP, x + 494, y, 50, 24);
        SendMessageW(s_c[i + R_ARENA], EM_LIMITTEXT, 4, 0);
        row_set(d, S_STOCK, NULL, 0, NULL);
    }
    add(tab, L"Button", L"Rules", BS_GROUPBOX, x, 294, 560, 136, 0);
    C(W_RULES, L"Static",
      L"One show a day. RAW, SmackDown and Superstars at most once a week each - a day left on its stock show "
      L"counts.\r\n"
      L"The pay-per-view keeps the last Sunday of the month: the plan's Sunday runs on the other Sundays.\r\n"
      L"A custom show plays like the show it is based on (match style and roster). Arena: a stock arena's number, "
      L"or empty for the base show's arena.\r\n"
      L"Saved in Saves\\.universe\\extra_plan.txt; the game reads it when it starts.",
      SS_LEFT | SS_NOPREFIX, x + 16, 318, 528, 104);
    C(W_STATUS, L"Static", L"", SS_LEFT | SS_NOPREFIX, x, 440, 560, 52);
    C(W_BACK, L"Button", L"Back", BS_PUSHBUTTON | WS_TABSTOP, x, 552, 140, 28);
    C(W_STOCK, L"Button", L"Stock week", BS_PUSHBUTTON | WS_TABSTOP, x + 150, 552, 120, 28);
    C(W_SAVE, L"Button", L"Save week", BS_PUSHBUTTON | WS_TABSTOP, x + 452, 552, 108, 28);
    s_filling = 0;
#undef C
}

void week_show(const WCHAR *plan_file, int mode_on)
{
    FILE *f = NULL;
    char line[256];
    int d, odd = 0;
    s_mode_on = mode_on;
    s_filling = 1;
    for (d = 0; d < 7; d++)
        row_set(d, S_STOCK, NULL, 0, NULL);
    wcscpy_s(s_file, MAX_PATH, plan_file ? plan_file : L"");
    if (s_file[0] && _wfopen_s(&f, s_file, L"rb") == 0 && f) {
        while (fgets(line, sizeof line, f)) {
            char *eq = strchr(line, '='), *v, *parts[4];
            int n = 0, k, sel = -1, base = -1;
            WCHAR name[NAME_MAX + 2] = L"", arena[8] = L"";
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
            for (k = 0; k < n; k++) {  /* (trimmed) */
                char *a = parts[k], *b;
                while (*a == ' ' || *a == '\t')
                    a++;
                b = a + strlen(a);
                while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r' || b[-1] == '\n'))
                    *--b = 0;
                parts[k] = a;
            }
            if (n == 1) {
                sel = !_stricmp(parts[0], "none") ? S_NONE : !_stricmp(parts[0], "raw") ? S_RAW
                    : !_stricmp(parts[0], "smackdown") ? S_SMACKDOWN : !_stricmp(parts[0], "superstars") ? S_SUPERSTARS
                    : -1;
            } else if (n <= 3) {
                for (k = 0; k < 3; k++)
                    if (!_stricmp(parts[1], k_base_keys[k]))
                        base = k;
                if (base >= 0 && parts[0][0]) {
                    sel = S_CUSTOM;
                    MultiByteToWideChar(CP_UTF8, 0, parts[0], -1, name, NAME_MAX + 1);
                    if (n == 3)
                        MultiByteToWideChar(CP_UTF8, 0, parts[2], -1, arena, 8);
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
    s_filling = 0;
    s_dirty = 0;
    show_state();
    if (odd)
        status(L"The plan file had lines the launcher doesn't understand - those days show their stock show. "
               L"Save week writes the plan as shown.");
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
        const int sel = (int)SendMessageW(row(d, R_SHOW), CB_GETCURSEL, 0, 0);
        if (sel == S_STOCK)
            continue;
        if (sel == S_CUSTOM) {
            WCHAR name[NAME_MAX + 2], arena[8];
            char n8[NAME_MAX * 3 + 1];
            const int base = (int)SendMessageW(row(d, R_BASE), CB_GETCURSEL, 0, 0);
            GetWindowTextW(row(d, R_NAME), name, NAME_MAX + 2);
            trim(name);
            GetWindowTextW(row(d, R_ARENA), arena, 8);
            trim(arena);
            WideCharToMultiByte(CP_UTF8, 0, name, -1, n8, (int)sizeof n8, NULL, NULL);
            fprintf(f, "%s=%s,%s", k_keys[d], n8, k_base_keys[base >= 0 && base < 3 ? base : 0]);
            if (arena[0])
                fprintf(f, ",%d", _wtoi(arena));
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
            row_set(d, S_STOCK, NULL, 0, NULL);
        s_dirty = 1;
        show_state();
    } else if (k >= W_ROWS && !s_filling && (code == CBN_SELCHANGE || code == EN_CHANGE)) {
        d = (k - W_ROWS) / 5;
        if ((k - W_ROWS) % 5 == R_SHOW)
            row_enable(d);
        s_dirty = 1;
        show_state();
    }
    return 1;
}
