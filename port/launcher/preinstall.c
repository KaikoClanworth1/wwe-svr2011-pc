/* Preinstall (preinstall.h): the game's install-only run started, followed and cancelled. */
#include "preinstall.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define PRE_GAME_EXE L"svr2011.exe"

/* The whole progress file (UTF-8; the game appends lines), as wide text. NULL: not there yet. */
static WCHAR *read_progress(const WCHAR *file)
{
    HANDLE h = CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           0, NULL);
    DWORD size, got = 0;
    char *bytes;
    WCHAR *text;
    int n;
    if (h == INVALID_HANDLE_VALUE) return NULL;
    size = GetFileSize(h, NULL);
    if (size == INVALID_FILE_SIZE || size > (4u << 20)) { CloseHandle(h); return NULL; }
    bytes = (char *)malloc(size + 1);
    if (!bytes || !ReadFile(h, bytes, size, &got, NULL)) { free(bytes); CloseHandle(h); return NULL; }
    CloseHandle(h);
    bytes[got] = 0;
    n = MultiByteToWideChar(CP_UTF8, 0, bytes, (int)got, NULL, 0);
    text = (WCHAR *)calloc((size_t)n + 1, sizeof(WCHAR));
    if (text) MultiByteToWideChar(CP_UTF8, 0, bytes, (int)got, text, n);
    free(bytes);
    return text;
}

/* The lines from line `from` on (complete ones only): steps shown, failed lines kept, the last word noted.
   Returns the number of complete lines. *end: 1 "done", 2 "cancelled". */
static int take_lines(WCHAR *text, int from, preinstall_show_fn show, void *ctx, WCHAR *report, size_t report_n,
                      int *failed, int *end)
{
    int line = 0;
    WCHAR *p = text;
    while (*p) {
        WCHAR *nl = wcschr(p, L'\n');
        if (!nl) break;   /* (a line still being written) */
        *nl = 0;
        if (nl > p && nl[-1] == L'\r') nl[-1] = 0;
        if (line >= from) {
            if (!wcsncmp(p, L"step\t", 5)) {
                WCHAR *f[4];   /* done, total, step, item */
                int k = 0;
                WCHAR *q = p + 5;
                for (; k < 4; k++) {
                    f[k] = q;
                    if (k < 3) {
                        q = wcschr(q, L'\t');
                        if (!q) break;
                        *q++ = 0;
                    }
                }
                if (k == 4 && show) show(ctx, f[2], f[3], _wtoi(f[0]), _wtoi(f[1]));
            } else if (!wcsncmp(p, L"failed\t", 7)) {
                ++*failed;
                if (report && wcslen(report) + wcslen(p + 7) + 2 < report_n) {
                    if (report[0]) wcscat_s(report, report_n, L"\n");
                    wcscat_s(report, report_n, p + 7);
                }
            } else if (!wcscmp(p, L"done")) {
                *end = 1;
            } else if (!wcscmp(p, L"cancelled")) {
                *end = 2;
            }
        }
        ++line;
        p = nl + 1;
    }
    return line;
}

int preinstall_run(const WCHAR *game_dir, volatile LONG *cancel, preinstall_show_fn show, void *ctx, WCHAR *report,
                   size_t report_n, int *failed)
{
    WCHAR exe[MAX_PATH], cmd[MAX_PATH + 4], dir[MAX_PATH], file[MAX_PATH], stop[MAX_PATH + 8], test[MAX_PATH];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    int lines = 0, end = 0, n_failed = 0, asked = 0;
    DWORD asked_at = 0, code = 0;
    if (report && report_n) report[0] = 0;
    if (failed) *failed = 0;
    /* (tests: SVR2011_TEST_PREINSTALL_EXE=<path> - another build of the game, e.g. svr2011_dbg.exe) */
    if (GetEnvironmentVariableW(L"SVR2011_TEST_PREINSTALL_EXE", test, MAX_PATH) && test[0]) wcscpy_s(exe, MAX_PATH, test);
    else swprintf_s(exe, MAX_PATH, L"%s\\%s", game_dir, PRE_GAME_EXE);
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) {
        if (report) swprintf_s(report, report_n, L"%s is missing from the game folder.", PRE_GAME_EXE);
        return PREINSTALL_NOSTART;
    }
    /* the progress file: in the game's UserData (the tests' own, SVR2011_USER_DATA, when set) */
    if (!(GetEnvironmentVariableW(L"SVR2011_USER_DATA", dir, MAX_PATH) && dir[0]))
        swprintf_s(dir, MAX_PATH, L"%s\\UserData", game_dir);
    CreateDirectoryW(dir, NULL);
    swprintf_s(file, MAX_PATH, L"%s\\preinstall_progress.txt", dir);
    swprintf_s(stop, MAX_PATH + 8, L"%s.cancel", file);
    DeleteFileW(file);
    DeleteFileW(stop);
    swprintf_s(cmd, MAX_PATH + 4, L"\"%s\"", exe);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    /* (the child's environment is this process's at CreateProcess: set, start, put back) */
    SetEnvironmentVariableW(L"SVR2011_PREINSTALL", file);
    SetEnvironmentVariableW(L"SVR2011_WINDOW_HIDDEN", L"1");
    SetEnvironmentVariableW(L"SVR2011_AUDIO_MUTE", L"1");
    code = CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, game_dir, &si, &pi) ? 0 : GetLastError();
    SetEnvironmentVariableW(L"SVR2011_PREINSTALL", NULL);
    SetEnvironmentVariableW(L"SVR2011_WINDOW_HIDDEN", NULL);
    SetEnvironmentVariableW(L"SVR2011_AUDIO_MUTE", NULL);
    if (code) {
        if (report) swprintf_s(report, report_n, L"Windows could not start the game (error %lu).", code);
        return PREINSTALL_NOSTART;
    }
    CloseHandle(pi.hThread);
    for (;;) {
        const DWORD w = WaitForSingleObject(pi.hProcess, 100);
        WCHAR *text = read_progress(file);
        if (text) {
            lines = take_lines(text, lines, show, ctx, report, report_n, &n_failed, &end);
            free(text);
        }
        if (w != WAIT_TIMEOUT) break;
        if (cancel && *cancel && !asked) {   /* (the run sees the file at its next beat and ends there) */
            HANDLE h = CreateFileW(stop, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
            if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
            asked = 1;
            asked_at = GetTickCount();
        }
        /* (a step that doesn't come to a beat for 15 s - one huge file: ended by its handle; every step stands a
           stop anywhere, as when the player closes the game during a start) */
        if (asked && GetTickCount() - asked_at > 15000) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 5000);
            end = 2;
            break;
        }
    }
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    DeleteFileW(stop);
    if (failed) *failed = n_failed;
    if (end == 1) return PREINSTALL_DONE;
    if (end == 2 || asked) return PREINSTALL_CANCELLED;
    if (report)
        swprintf_s(report, report_n, L"The game ended before the mods were ready (exit code %lu). Its log in the logs "
                                     L"folder says why.", code);
    return PREINSTALL_FAILED;
}
