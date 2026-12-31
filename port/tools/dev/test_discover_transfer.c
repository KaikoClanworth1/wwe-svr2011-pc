/* The launcher's Discovery uploads and downloads (launcher/discover_tab.c itself, the rest of the launcher stubbed)
 * from the command line, for test_discover_transfer.py:
 *   up   <server> <token> <file.svrmod> <picture> [<mod id> <version>]   a new mod, or a new version of one
 *   down <server> <mod id> <part file> [cancel at MB]
 *   zip  <file.svrmod>                                                   what it takes unpacked
 * One line: <status> | <words> | <peak memory in MB>. */
#include "../../launcher/discover_tab.c"
#include "../../launcher/unzip.h"
#include <psapi.h>

/* the rest of the launcher (none of it is used here) */
int mods_install_update(const WCHAR *g, const WCHAR *z, const WCHAR *f) { return 0; }
const WCHAR *mods_last_installed(void) { return L""; }
int mods_svrmod_type(const WCHAR *z, WCHAR *t, size_t n, int *w) { return 0; }
int mods_folder_new_title(const WCHAR *f) { return 0; }
int mods_find_installed(const WCHAR *g, const WCHAR *n, const WCHAR *a, WCHAR *f, size_t fn, WCHAR *v, size_t vn) { return 0; }
void mods_folder_version(const WCHAR *f, WCHAR *v, size_t n) { if (n) v[0] = 0; }
int mods_version_newer(const WCHAR *a, const WCHAR *b) { return 0; }
void mods_set_status(const WCHAR *t) { }
void mods_updates_changed(void) { }
/* (only a server on this PC, ever) */
int test_run_refuses(const WCHAR *host, const char *what) { return wcscmp(host, L"127.0.0.1") != 0; }

static WCHAR t_server[260];
static void srv(WCHAR *out, int n) { wcscpy_s(out, (size_t)n, t_server); }

static DWORD WINAPI cancel_at(LPVOID p)
{
    const WCHAR *part = ((WCHAR **)p)[0];
    const long long at = _wtoi64(((WCHAR **)p)[1]) << 20;
    WIN32_FILE_ATTRIBUTE_DATA a;
    for (;; Sleep(20))
        if (GetFileAttributesExW(part, GetFileExInfoStandard, &a) && (long long)a.nFileSizeLow >= at) break;
    s_dl_cancel = 1;
    return 0;
}

int wmain(int argc, WCHAR **argv)
{
    static Job j;
    uint8_t *data = NULL;
    size_t n = 0;
    WCHAR why[200] = L"", said[300] = L"";
    int st = -9;
    PROCESS_MEMORY_COUNTERS mem = { sizeof mem };
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (argc >= 3) wcscpy_s(t_server, 260, argv[2]);
    s_server = srv;
    if (argc >= 6 && !wcscmp(argv[1], L"up")) {
        const int id = argc >= 8 ? _wtoi(argv[6]) : 0;
        char *f = j.fields = (char *)calloc(1, 1024);
        const char *info[] = { "name", "Transfer test", "version", "1.0", "tags", "test", "description", "", "types", "backstage" };
        char ver[20] = "1.0";
        int i;
        if (id) WideCharToMultiByte(CP_UTF8, 0, argv[7], -1, ver, 20, NULL, NULL);
        for (i = 0; i < (id ? 4 : 10); i++) {
            strcpy(f, i == 3 ? ver : info[i]);
            f += strlen(f) + 1;
        }
        j.fields_n = (size_t)(f - j.fields);
        WideCharToMultiByte(CP_UTF8, 0, argv[3], -1, j.token, sizeof j.token, NULL, NULL);
        wcscpy_s(j.file, MAX_PATH, argv[4]);
        for (i = 0; i < 4; i++) wcscpy_s(j.pics[i], MAX_PATH, argv[5]);
        if (!(st = size_refused(&j, id, &data, &n))) {
            WCHAR url[96] = L"/api/mods";
            if (id) swprintf_s(url, 96, L"/api/mods/%d/file", id);
            st = send_multipart(&j, !id, id ? L"PUT" : L"POST", url, &data, &n, why);
        }
        if (data) jstr(jkey((const char *)data, (const char *)data + n, "error"), (const char *)data + n, said, 300);
        if (st == 200 && !id) swprintf_s(said, 300, L"id %d", (int)jnum(jkey((const char *)data, (const char *)data + n, "id")));
    } else if (argc >= 5 && !wcscmp(argv[1], L"down")) {
        swprintf_s(j.path, 700, L"/api/mods/%s/file", argv[3]);
        s_wnd = GetConsoleWindow();
        if (argc >= 6) CreateThread(NULL, 0, cancel_at, &argv[4], 0, NULL);
        st = download_to(&j, argv[4], why);
        if (s_dl_cancel) part_delete(argv[4]);
    } else if (argc >= 3 && !wcscmp(argv[1], L"zip")) {
        st = 1;
        swprintf_s(said, 300, L"%lld", unzip_total(argv[2]));
    }
    GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof mem);
    wprintf(L"%d | %s | %d\n", st, why[0] ? why : said, (int)(mem.PeakWorkingSetSize >> 20));
    return 0;
}
