/* WWE SmackDown vs. Raw 2011 PC launcher - Remove junk files, the rules (junk_files.c; docs/JUNK_FILES.md says them all,
   for Android too). Only what a rule names is listed; nothing goes that wasn't listed. No windows in here: the page is
   junk_tab.c, the list-only switch --junk. */
#pragma once

#include <windows.h>

/* The groups, in the page's order (docs/JUNK_FILES.md 4). The first five are ticked from the start. */
enum { JUNK_OLDER_MODS, JUNK_LEFTOVERS, JUNK_SHIPPED, JUNK_UPDATES, JUNK_LOGS, JUNK_OFF_MODS, JUNK_UNUSABLE,
       JUNK_BACKUPS, JUNK_GROUPS };
#define JUNK_TICKED_GROUPS 5
#define JUNK_LOG_DAYS 28

typedef struct {
    int group, ticked;
    int dir;                   /* a folder (with everything in it) */
    int star;                  /* a superstar mod: its number is given back */
    WCHAR path[MAX_PATH];
    WCHAR name[200], why[260];
    unsigned long long size;
    WCHAR *files;              /* many files of one folder in one row (path: that folder): their names, each ended by 0 */
    int nfiles;
} JunkItem;

typedef struct {
    JunkItem *items;
    int n, cap;
    int left_alone;            /* folders a rule named that hold files no rule knows, or a link */
    WCHAR left_first[MAX_PATH], left_why[200];
    int no_memory;
} JunkList;

/* 1: the server said in this run of the launcher that this report is done (fixed, done, duplicate). NULL: ask nobody. */
typedef int (*junk_report_done_fn)(const char *id);

const WCHAR *junk_group_name(int group);
/* Looks in both folders (launcher NULL or the same: one). 0 and why when there is no game folder. Changes nothing. */
int junk_scan(const WCHAR *game, const WCHAR *launcher, junk_report_done_fn done, JunkList *out, WCHAR *err, size_t errn);
void junk_free(JunkList *l);

/* Where the ticked things of a list go. */
typedef struct {
    int n, for_good;                       /* how many; how many of them are deleted for good */
    unsigned long long size, good_size;
    int pushes_out;                        /* the bin has to drop older things to take these */
    WCHAR why[400];                        /* for_good: the drives and the reasons */
} JunkPlan;
void junk_plan(const JunkList *l, JunkPlan *p);

typedef struct {
    int gone, stayed, stars;
    unsigned long long size;
    WCHAR first_stayed[MAX_PATH], first_why[200];
} JunkResult;
/* Cleans what is ticked in `l`: looked at again first, only what the rules still name. warn: the shell may ask when it
   finds it has to delete for good after all (never for a console run). */
void junk_clean(const WCHAR *game, const WCHAR *launcher, junk_report_done_fn done, const JunkList *l, HWND wnd, int warn,
                JunkResult *r);
