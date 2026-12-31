/* WWE SmackDown vs. Raw 2011 PC launcher - Setup -> This PC -> Remove junk files (junk_tab.c): what junk_files.c found,
   in groups with sizes and ticks; one button that asks once and cleans. */
#pragma once

#include <windows.h>

#include "junk_files.h"
#include "mods_tab.h" /* (mods_add_fn: the launcher's control helper) */
#define RECEIPTS_DONE_MAX 200

typedef struct {
    /* 1 and why when nothing may be looked for or cleaned now (a game runs, a download or an install is under way). */
    int (*busy)(WCHAR *why, size_t n);
    /* The reports the server said are done, asked from the window's thread: their ids; how many. */
    int (*done_reports)(char (*ids)[40], int max);
    void (*back)(void);
    void (*clean_save)(void);     /* Saves -> Clean save of unused mods */
} JunkHooks;

void junk_build(HWND wnd, mods_add_fn add, int tab, int id_base, int x0, const JunkHooks *hooks);
/* The page opens: looks through both folders. */
void junk_show(const WCHAR *game, const WCHAR *launcher);
int junk_command(int id, int code);
int junk_notify(const NMHDR *nm);
#define WM_APP_JUNK (WM_APP + 47)
int junk_message(UINT m, WPARAM wp, LPARAM lp);
int junk_is_primary(int id);
/* 1 while it looks or cleans. */
int junk_working(void);
/* The one question, and the sizes' words (--junk prints them too). */
void junk_question(const JunkPlan *p, WCHAR *out, size_t n);
void junk_size(unsigned long long b, WCHAR *out, size_t n);
