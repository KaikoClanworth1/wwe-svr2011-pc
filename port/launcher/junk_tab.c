/* WWE SmackDown vs. Raw 2011 PC launcher - the Remove junk files page (junk_tab.h; the rules: junk_files.c). */
#include "junk_tab.h"

#include <commctrl.h>
#include <objbase.h>
#include <stdio.h>
#include <stdlib.h>

enum { J_INTRO, J_LIST, J_STATUS, J_LEFT, J_BACK, J_AGAIN, J_CLEAN, J_COUNT };

static HWND s_wnd, s_c[J_COUNT];
static int s_base, s_filling;
static JunkHooks s_hooks;
static WCHAR s_game[MAX_PATH], s_launcher[MAX_PATH];
static JunkList s_list;                 /* (the window's thread's; a worker's comes in with WM_APP_JUNK) */
static int s_have;                      /* s_list is a finished look */
static volatile LONG s_working;         /* 1 looks, 2 cleans */
static char s_done[RECEIPTS_DONE_MAX][40];
static int s_ndone;
static WCHAR s_said[700];               /* (what a clean did, kept over the look after it) */
static int s_stars;                     /* (superstar mods that went: the save cleaner is offered after that look) */

typedef struct { int ok; JunkList list; WCHAR err[200]; JunkResult res; } Job;

int junk_working(void) { return s_working != 0; }
int junk_is_primary(int id) { return s_base && id == s_base + J_CLEAN; }

void junk_size(unsigned long long b, WCHAR *out, size_t n)
{
    if (b >= 1000000000ull) swprintf_s(out, n, L"%.1f GB", b / 1e9);
    else if (b >= 9950000ull) swprintf_s(out, n, L"%.0f MB", b / 1e6);
    else if (b >= 100000ull) swprintf_s(out, n, L"%.1f MB", b / 1e6);
    else if (b) swprintf_s(out, n, L"%llu KB", (b + 999) / 1000);
    else wcscpy_s(out, n, L"0 KB");
}

static int report_done(const char *id)
{
    int i;
    for (i = 0; i < s_ndone; i++) if (!strcmp(s_done[i], id)) return 1;
    return 0;
}

static void status(const WCHAR *t) { SetWindowTextW(s_c[J_STATUS], t); }

void junk_question(const JunkPlan *p, WCHAR *out, size_t n)
{
    WCHAR size[32], good[32];
    const WCHAR *things = p->n == 1 ? L"thing" : L"things";
    junk_size(p->size, size, 32);
    junk_size(p->good_size, good, 32);
    if (!p->for_good)
        _snwprintf_s(out, n, _TRUNCATE, L"Remove %d %s (%s)?\n\nThey go to the Recycle Bin: you can put them back from there.%s",
                     p->n, things, size, p->pushes_out ? L"\n\nThe Recycle Bin is nearly full: Windows drops the oldest things in it "
                                                         L"to make room." : L"");
    else if (p->for_good == p->n)
        _snwprintf_s(out, n, _TRUNCATE, L"DELETED FOR GOOD: %d %s (%s).\n\nThey can't go to the Recycle Bin, so they can't be put "
                     L"back:\n%s\n\nDelete them for good?", p->n, things, size, p->why);
    else
        _snwprintf_s(out, n, _TRUNCATE, L"Remove %d %s (%s)?\n\n%d of them (%s) are DELETED FOR GOOD: they can't go to the Recycle "
                     L"Bin.\n%s\n\nThe others go to the Recycle Bin.", p->n, things, size, p->for_good, good, p->why);
}

/* ---- the list: a row per group, its things under it. A row's lParam: an item's index, or -1 - group. */

static LPARAM row_of(int i)
{
    LVITEMW it;
    ZeroMemory(&it, sizeof it);
    it.mask = LVIF_PARAM;
    it.iItem = i;
    return ListView_GetItem(s_c[J_LIST], &it) ? it.lParam : -1000;
}

static void tell(void)
{
    JunkPlan p;
    WCHAR t[900], size[32], all[32];
    unsigned long long total = 0;
    int i;
    if (!s_have) return;
    junk_plan(&s_list, &p);
    for (i = 0; i < s_list.n; i++) total += s_list.items[i].size;
    junk_size(p.size, size, 32);
    junk_size(total, all, 32);
    if (!s_list.n) swprintf_s(t, 900, L"%s%sNothing to remove: no junk files found.", s_said, s_said[0] ? L"\r\n" : L"");
    else swprintf_s(t, 900, L"%s%s%d of %d ticked: %s of %s.", s_said, s_said[0] ? L"\r\n" : L"", p.n, s_list.n, size, all);
    status(t);
    swprintf_s(t, 900, p.n ? L"Remove (%s)\x2026" : L"Remove\x2026", size);
    SetWindowTextW(s_c[J_CLEAN], t);
    EnableWindow(s_c[J_CLEAN], p.n > 0 && !s_working);
}

/* The boxes of the rows from the list (a group's: on when all of its things are). */
static void boxes(void)
{
    const int n = ListView_GetItemCount(s_c[J_LIST]);
    int i, k;
    s_filling++;
    for (i = 0; i < n; i++) {
        const LPARAM r = row_of(i);
        int on = 1;
        if (r >= 0) on = s_list.items[r].ticked;
        else for (k = 0; k < s_list.n; k++) if (s_list.items[k].group == -1 - (int)r && !s_list.items[k].ticked) on = 0;
        if ((ListView_GetCheckState(s_c[J_LIST], i) != 0) != on) ListView_SetCheckState(s_c[J_LIST], i, on);
    }
    s_filling--;
}

static void row_add(const WCHAR *a, const WCHAR *b, const WCHAR *c, LPARAM p)
{
    LVITEMW it;
    int i;
    ZeroMemory(&it, sizeof it);
    it.mask = LVIF_TEXT | LVIF_PARAM;
    it.iItem = ListView_GetItemCount(s_c[J_LIST]);
    it.pszText = (WCHAR *)a;
    it.lParam = p;
    i = ListView_InsertItem(s_c[J_LIST], &it);
    ListView_SetItemText(s_c[J_LIST], i, 1, (WCHAR *)b);
    ListView_SetItemText(s_c[J_LIST], i, 2, (WCHAR *)c);
}

static void fill(void)
{
    int g, i;
    WCHAR t[600], size[32];
    s_filling++;
    SendMessageW(s_c[J_LIST], WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(s_c[J_LIST]);
    for (g = 0; g < JUNK_GROUPS; g++) {
        unsigned long long sum = 0;
        int n = 0;
        for (i = 0; i < s_list.n; i++) if (s_list.items[i].group == g) n++, sum += s_list.items[i].size;
        if (!n) continue;
        swprintf_s(t, 600, L"%s (%d)", junk_group_name(g), n);
        junk_size(sum, size, 32);
        row_add(t, size, g < JUNK_TICKED_GROUPS ? L"" : L"tick what you want to remove", -1 - g);
        for (i = 0; i < s_list.n; i++) {
            if (s_list.items[i].group != g) continue;
            swprintf_s(t, 600, L"      %s", s_list.items[i].name);
            junk_size(s_list.items[i].size, size, 32);
            row_add(t, size, s_list.items[i].why, i);
        }
    }
    s_filling--;
    boxes();
    SendMessageW(s_c[J_LIST], WM_SETREDRAW, TRUE, 0);
    InvalidateRect(s_c[J_LIST], NULL, TRUE);
    if (s_list.left_alone)
        swprintf_s(t, 600, L"Left alone: %d folder%s. The first: %s (%s).", s_list.left_alone, s_list.left_alone == 1 ? L"" : L"s",
                   s_list.left_first, s_list.left_why);
    else t[0] = 0;
    SetWindowTextW(s_c[J_LEFT], t);
}

/* ---- the work */

static DWORD WINAPI look_thread(LPVOID a)
{
    Job *j = (Job *)a;
    j->ok = junk_scan(s_game, s_launcher, report_done, &j->list, j->err, 200);
    PostMessageW(s_wnd, WM_APP_JUNK, 1, (LPARAM)j);
    return 0;
}

static DWORD WINAPI clean_thread(LPVOID a)
{
    Job *j = (Job *)a;
    const HRESULT co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    junk_clean(s_game, s_launcher, report_done, &s_list, s_wnd, 1, &j->res);
    if (SUCCEEDED(co)) CoUninitialize();
    PostMessageW(s_wnd, WM_APP_JUNK, 2, (LPARAM)j);
    return 0;
}

static int run(LPTHREAD_START_ROUTINE f, int what)
{
    Job *j = (Job *)calloc(1, sizeof *j);
    HANDLE t;
    if (!j) return 0;
    InterlockedExchange(&s_working, what);
    EnableWindow(s_c[J_AGAIN], FALSE);
    EnableWindow(s_c[J_CLEAN], FALSE);
    if ((t = CreateThread(NULL, 0, f, j, 0, NULL)) == NULL) {
        free(j);
        InterlockedExchange(&s_working, 0);
        EnableWindow(s_c[J_AGAIN], TRUE);
        return 0;
    }
    CloseHandle(t);
    return 1;
}

static void look(void)
{
    WCHAR why[200];
    if (s_working) return;
    junk_free(&s_list);
    s_have = 0;
    fill();
    SetWindowTextW(s_c[J_CLEAN], L"Remove\x2026");
    EnableWindow(s_c[J_CLEAN], FALSE);
    if (s_hooks.busy && s_hooks.busy(why, 200)) { status(why); return; }
    s_ndone = s_hooks.done_reports ? s_hooks.done_reports(s_done, RECEIPTS_DONE_MAX) : 0;
    if (!s_said[0]) status(L"Looking through the game folder\x2026");
    if (!run(look_thread, 1)) status(L"The look couldn't start (not enough memory).");
}

static void clean(void)
{
    JunkPlan p;
    WCHAR t[1200];
    if (s_working || !s_have) return;
    junk_plan(&s_list, &p);
    if (!p.n) return;
    if (s_hooks.busy && s_hooks.busy(t, 200)) { status(t); return; }
    junk_question(&p, t, 1200);
    if (MessageBoxW(s_wnd, t, L"Remove junk files", MB_OKCANCEL | MB_DEFBUTTON2 | (p.for_good ? MB_ICONWARNING : MB_ICONQUESTION)) != IDOK) return;
    if (s_hooks.busy && s_hooks.busy(t, 200)) { status(t); return; }   /* (something started while it asked) */
    s_said[0] = 0;
    status(L"Removing\x2026");
    EnableWindow(s_wnd, FALSE);   /* (nothing else starts meanwhile: an install, Play) */
    if (!run(clean_thread, 2)) {
        EnableWindow(s_wnd, TRUE);
        status(L"Nothing was removed (not enough memory).");
    }
}

int junk_message(UINT m, WPARAM wp, LPARAM lp)
{
    Job *j = (Job *)lp;
    if (m != WM_APP_JUNK) return 0;
    InterlockedExchange(&s_working, 0);
    EnableWindow(s_c[J_AGAIN], TRUE);
    if (wp == 1) {
        junk_free(&s_list);
        s_list = j->list;
        s_have = j->ok;
        fill();
        if (j->ok) tell();
        else status(j->err);
        if (s_stars) {
            s_stars = 0;
            if (s_hooks.clean_save &&
                MessageBoxW(s_wnd, L"Superstar mods were removed. Your save may still keep their data (moves, entrance, Universe).\n\n"
                                   L"Look now what the save keeps for mods that aren't installed? It shows them first, and backs "
                                   L"the save up before it takes anything out.", L"Remove junk files",
                            MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES)
                s_hooks.clean_save();
        }
    } else {
        WCHAR size[32];
        EnableWindow(s_wnd, TRUE);
        SetForegroundWindow(s_wnd);
        junk_size(j->res.size, size, 32);
        swprintf_s(s_said, 700, L"Removed %d thing%s (%s).", j->res.gone, j->res.gone == 1 ? L"" : L"s", size);
        if (j->res.stayed)
            swprintf_s(s_said + wcslen(s_said), 700 - wcslen(s_said), L" %d stayed, the first: %s (%s).", j->res.stayed,
                       j->res.first_stayed, j->res.first_why);
        s_stars = j->res.stars;
        look();
    }
    free(j);
    return 1;
}

/* ---- the page */

void junk_build(HWND wnd, mods_add_fn add, int tab, int id_base, int x0, const JunkHooks *hooks)
{
    static const struct { const WCHAR *t; int w; } col[] = { { L"What", 270 }, { L"Size", 66 }, { L"Why", 262 } };
    LVCOLUMNW c;
    int i;
    const int x = x0, dpi = (int)GetDpiForWindow(wnd);
    s_wnd = wnd;
    s_base = id_base;
    s_hooks = *hooks;
#define C(i, cls, text, style, x, y, w, h) (s_c[i] = add(tab, cls, text, style, x, y, w, h, id_base + (i)))
    C(J_INTRO, L"Static", L"Old mod copies, leftovers of installs and files older versions left here. Only what is ticked goes. "
                          L"Saves, Created Superstars, your music, movies, textures, screenshots, recordings and settings are never "
                          L"in this list.", SS_LEFT | SS_NOPREFIX, x, 8, 620, 38);
    C(J_LIST, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP | WS_BORDER, x, 52, 620, 400);
    ListView_SetExtendedListViewStyle(s_c[J_LIST], LVS_EX_FULLROWSELECT | LVS_EX_CHECKBOXES | LVS_EX_DOUBLEBUFFER | LVS_EX_INFOTIP);
    for (i = 0; i < 3; i++) {
        ZeroMemory(&c, sizeof c);
        c.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        c.fmt = i == 1 ? LVCFMT_RIGHT : LVCFMT_LEFT;
        c.cx = MulDiv(col[i].w, dpi, 96);
        c.pszText = (WCHAR *)col[i].t;
        ListView_InsertColumn(s_c[J_LIST], i, &c);
    }
    C(J_STATUS, L"Static", L"", SS_LEFT | SS_NOPREFIX, x, 460, 620, 40);
    C(J_LEFT, L"Static", L"", SS_LEFT | SS_NOPREFIX, x, 502, 620, 40);
    C(J_BACK, L"Button", L"Back", BS_PUSHBUTTON | WS_TABSTOP, x, 552, 110, 28);
    C(J_AGAIN, L"Button", L"Look again", BS_PUSHBUTTON | WS_TABSTOP, x + 120, 552, 120, 28);
    C(J_CLEAN, L"Button", L"Remove\x2026", BS_PUSHBUTTON | WS_TABSTOP, x + 440, 552, 180, 28);
#undef C
}

void junk_show(const WCHAR *game, const WCHAR *launcher)
{
    if (s_working) return;
    wcscpy_s(s_game, MAX_PATH, game ? game : L"");
    wcscpy_s(s_launcher, MAX_PATH, launcher ? launcher : L"");
    s_said[0] = 0;
    look();
}

int junk_command(int id, int code)
{
    if (!s_base || id < s_base || id >= s_base + J_COUNT) return 0;
    if (code != BN_CLICKED) return 1;
    if (id == s_base + J_BACK) s_hooks.back();
    else if (id == s_base + J_AGAIN) s_said[0] = 0, look();
    else if (id == s_base + J_CLEAN) clean();
    return 1;
}

int junk_notify(const NMHDR *nm)
{
    const NMLISTVIEW *v = (const NMLISTVIEW *)nm;
    if (!s_c[J_LIST] || nm->hwndFrom != s_c[J_LIST]) return 0;
    if (nm->code == LVN_ITEMCHANGED && !s_filling && s_have && (v->uChanged & LVIF_STATE) &&
        ((v->uOldState ^ v->uNewState) & LVIS_STATEIMAGEMASK) && (v->uOldState & LVIS_STATEIMAGEMASK)) {
        const int on = ListView_GetCheckState(s_c[J_LIST], v->iItem) != 0;
        const LPARAM r = row_of(v->iItem);
        int i;
        if (r >= 0 && r < s_list.n) s_list.items[r].ticked = on;
        else for (i = 0; i < s_list.n; i++) if (s_list.items[i].group == -1 - (int)r) s_list.items[i].ticked = on;
        boxes();
        tell();
    }
    return 1;
}
