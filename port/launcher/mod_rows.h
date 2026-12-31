/* A backstage mod with several areas in it: its manifest names them in rows=<a>,<b>,... and each is the folder
 * rows\<name>, made like a mod with one area. The game reads them with src/backstage_rows.h (BackstageRowNames): the
 * same rules here, in C. ModsPage.java has Android's. tools/dev/test_mod_rows.cpp compares the two. */
#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "../src/backstage_switch.h"

/* no_mods.h BackstageModsOff, the other way round (with the same test variable). */
static int backstage_mods_on(void)
{
    return SVR2011_BACKSTAGE_MODS_ON || GetEnvironmentVariableW(L"SVR2011_TEST_BACKSTAGE_MODS", NULL, 0) != 0;
}

/* "2.10" -> 2010000: a version as a number (what isn't one counts as 0), to compare. */
static long mod_version_number(const char *v)
{
    long n = 0;
    int k;
    while (*v == ' ') v++;
    for (k = 0; k < 3; k++) {
        long part = 0;
        while (*v >= '0' && *v <= '9') part = part < 999 ? part * 10 + (*v - '0') : part, v++;
        n = n * 1000 + (part > 999 ? 999 : part);
        if (*v == '.') v++;
        else v = "";
    }
    return n;
}

/* backstage_rows.h BackstageLayout above its kBackstageLayout: the files lie in a way this version doesn't know. In the mod's own
 * manifest, the last line counts. */
#define MOD_ROWS_LAYOUT 1
static int mod_rows_newer(const WCHAR *dir)
{
    static char line[65536];
    WCHAR path[MAX_PATH * 2];
    FILE *f = NULL;
    int n = 1;
    if (wcslen(dir) + 16 > MAX_PATH * 2) return 0;
    swprintf_s(path, MAX_PATH * 2, L"%s\\manifest.txt", dir);
    if (_wfopen_s(&f, path, L"rb") || !f) return 0;
    while (fgets(line, sizeof line, f))
        if (!strncmp(line, "layout=", 7)) n = atoi(line + 7);
    fclose(f);
    return n > MOD_ROWS_LAYOUT;
}

/* backstage_rows.h BackstageDataDir, whether arena.pac is there: in the row's own folder, or in the one beside it that its world=
 * names (several rows can start in one world; a folder's name: more than that is never there; the last line counts). of: that world's name, "" its own. */
static int mod_row_pac(const WCHAR *row, WCHAR *of, size_t cap)
{
    static char line[65536], text[512];
    char *world = text;
    WCHAR path[MAX_PATH * 2], name[512];
    FILE *f = NULL;
    size_t n = wcslen(row);
    of[0] = 0;
    if (n + 16 > MAX_PATH * 2) return 0;
    text[0] = 0;
    swprintf_s(path, MAX_PATH * 2, L"%s\\manifest.txt", row);
    if (!_wfopen_s(&f, path, L"rb") && f) {
        while (fgets(line, sizeof line, f))
            if (!strncmp(line, "world=", 6)) strncpy_s(text, sizeof text, line + 6, _TRUNCATE);
        fclose(f);
    }
    for (n = strlen(world); n && (world[n - 1] == '\n' || world[n - 1] == '\r' || world[n - 1] == ' ');) world[--n] = 0;
    while (*world == ' ') world++;
    if (*world && (*world == '.' || strpbrk(world, "/\\:") || !MultiByteToWideChar(CP_UTF8, 0, world, -1, name, 512))) return 0;
    if (!*world) {
        swprintf_s(path, MAX_PATH * 2, L"%s\\arena.pac", row);
    } else {
        wcscpy_s(path, MAX_PATH * 2, row);
        for (n = wcslen(path); n && path[n - 1] != '\\' && path[n - 1] != '/';) path[--n] = 0;
        if (n + wcslen(name) + 12 > MAX_PATH * 2) return 0;
        wcscat_s(path, MAX_PATH * 2, name);
        wcscat_s(path, MAX_PATH * 2, L"\\arena.pac");
        wcsncpy_s(of, cap, name, _TRUNCATE);
    }
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

static int mod_row_has_pac(const WCHAR *row)
{
    WCHAR of[8];
    return mod_row_pac(row, of, 8);
}

/* backstage_rows.h BackstageRowAwake, with the row's arena.pac there. In the row's own manifest: type=backstage, row=, hctp=
 * above 0 and needs= 2.3.0 or later (2.1.0 to 2.1.5 made hctp= rows in an older layout); the last line of each counts. */
static int mod_row_plays(const WCHAR *row)
{
    static char line[65536];
    WCHAR path[MAX_PATH * 2], all[8];
    FILE *f = NULL;
    int type = 0, name = 0, room = 0, needs = 0;
    if (wcslen(row) + 16 > MAX_PATH * 2) return 0;
    if (!mod_row_has_pac(row)) return 0;
    if (GetEnvironmentVariableW(L"SVR2011_TEST_BACKSTAGE_MODS", all, 8) == 3 && !wcscmp(all, L"all")) return 1;
    swprintf_s(path, MAX_PATH * 2, L"%s\\manifest.txt", row);
    if (_wfopen_s(&f, path, L"rb") || !f) return 0;
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "row=", 4)) name = strspn(line + 4, " \r\n") != strlen(line + 4);
        else if (!strncmp(line, "hctp=", 5)) room = atoi(line + 5) > 0;
        else if (!strncmp(line, "needs=", 6)) needs = mod_version_number(line + 6) >= mod_version_number("2.3.0");
        else if (!strncmp(line, "type=", 5)) type = !strncmp(line + 5, "backstage", 9) && strspn(line + 14, " \r\n") == strlen(line + 14);
    }
    fclose(f);
    return type && name && room && needs;
}

/* What a backstage mod's folder lacks: 0 nothing; 1 its arena.pac; 2 an area it names (missing: that name, or its world's);
   3 it has a rows= line that names no area; 4 a newer version of the game (layout=). */
static int mod_rows_read(const WCHAR *dir, WCHAR *missing, size_t cap, int *plays)
{
    static char line[65536];
    WCHAR path[MAX_PATH * 2], name[256], world[256];
    FILE *f = NULL;
    int found = 0, n = 0;
    int lacks = 0;
    missing[0] = 0;
    *plays = 0;
    if (wcslen(dir) + 280 > MAX_PATH * 2) return 1;
    if (mod_rows_newer(dir)) return 4;
    swprintf_s(path, MAX_PATH * 2, L"%s\\manifest.txt", dir);
    if (!_wfopen_s(&f, path, L"rb") && f) {
        while (!found && fgets(line, sizeof line, f)) found = !strncmp(line, "rows=", 5);
        fclose(f);
    }
    if (!found) {
        *plays = mod_row_plays(dir);
        return !mod_row_has_pac(dir);
    }
    {
        char *at = line + 5;
        while (at) {
            char *next = strchr(at, ','), *e;
            if (next) *next++ = 0;
            while (*at == ' ') at++;
            e = at + strlen(at);
            while (e > at && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
            if (*at && *at != '.' && !strpbrk(at, "/\\:")) {  /* (more than a folder's name: left out, as in the game) */
                n++;
                if (!MultiByteToWideChar(CP_UTF8, 0, at, -1, name, 256)) wcscpy_s(name, 256, L"?");
                swprintf_s(path, MAX_PATH * 2, L"%s\\rows\\%s", dir, name);
                if (!mod_row_pac(path, world, 256)) {
                    if (!lacks) wcsncpy_s(missing, cap, world[0] ? world : name, _TRUNCATE);
                    lacks = 1;
                } else {
                    if (mod_row_plays(path)) ++*plays;
                }
            }
            at = next;
        }
    }
    return lacks ? 2 : n ? 0 : 3;
}
static int mod_rows_missing(const WCHAR *dir, WCHAR *missing, size_t cap)
{
    int plays;
    return mod_rows_read(dir, missing, cap, &plays);
}

/* How many of its rows the game loads (backstage_rows.h BackstageRowsOf), the switch for all of them left aside. */
static int mod_rows_playing(const WCHAR *dir)
{
    WCHAR missing[8];
    int plays;
    mod_rows_read(dir, missing, 8, &plays);
    return plays;
}

/* A folder in Mods\\Backstage that is a mod: one with a manifest (the rooms' shared weapons lie there too). */
static int backstage_folder_is_mod(const WCHAR *dir)
{
    WCHAR path[MAX_PATH * 2];
    if (wcslen(dir) + 16 > MAX_PATH * 2) return 0;
    swprintf_s(path, MAX_PATH * 2, L"%s\\manifest.txt", dir);
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}
