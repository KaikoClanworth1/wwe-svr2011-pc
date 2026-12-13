/* WWE SmackDown vs. Raw 2011 - a Created Superstar's profile edited outside the game (see caw_edit.h).
 *
 * A Created Superstar's record is in two places: NNCreateSuperStar.cas at 0x1483C4 and SaveData.dat at
 * 0x13FB8 + slot * 0x6BC (caw_import.c). The game shows and keeps SaveData.dat's copy (the CAW list, the
 * editor's ATTRIBUTES page) and rewrites the .cas record from it when the player saves in its editor; the two
 * are not byte-identical in a real save, so each field is written into both, one by one. Fields (record
 * offsets; mapped by a test run, port/docs/CAW_EDITOR.md):
 *   +0x00..+0x06  ratings, one byte each, shown + 1: grapple, submission, speed, technical, durability,
 *                 charisma, strikes. (+0x08..+0x0E, the maximums the weight class sets, are left alone.)
 *   +0x22         the name, ASCII, 68 bytes; its UTF-16BE copy at +0x391 (the .cas; SaveData.dat's is empty)
 *   +0xAA         the short name, ASCII, 38 bytes
 *   +0xD0         gender (1 = diva); +0xD1 weight class 1-4
 *   +0x6A0        the height slider, 0-255 = 5'3" .. 7'2" (the .cas only: file 0x148A64)
 * Checksums: the .cas's (+12, +0x148FC8, +0x148DBC; sub_828CBE28) sums the record region as plain bytes
 * (sub_828CB7E8: record bytes 0..3075 but 2552..2555), so an edit moves it by the change of the byte sum.
 * SaveData.dat's record +0x65C holds that checksum (checked: "damaged or missing" otherwise), and the file's
 * own checksum +0x18 is the byte sum of 0x1C..0x812DC. */
#include "caw_edit.h"

#include <commctrl.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define CAS_SIZE     1347532u
#define REC          0x1483C4u
#define REC_SIZE     0x6BCu
#define HEIGHT_AT    0x6A0u        /* record offset: file 0x148A64 */
#define SUM1         12u
#define SUM2         0x148FC8u
#define SUM3         0x148DBCu
#define SD_RECS      0x13FB8u
#define SD_REC       0x6BCu
#define SD_CAS_SUM   0x65Cu
#define SD_SUM       0x18u
#define SD_FROM      0x1Cu
#define SD_TO        0x812DCu
#define MAX_SLOTS    50
#define NAME_AT      0x22u
#define NAME_U16_AT  0x391u
#define NAME_U16_LEN 64u
#define SHORT_AT     0xAAu

const WCHAR *const kCawRatingNames[7] = { L"Grapple", L"Submission", L"Speed", L"Technical", L"Durability",
                                          L"Charisma", L"Strikes" };
static const int k_game_order[7] = { 0, 6, 1, 4, 3, 2, 5 };   /* as the game's ATTRIBUTES page lists them */
static const WCHAR *const k_classes[4] = { L"Cruiserweight", L"Light heavyweight", L"Heavyweight",
                                           L"Super heavyweight" };

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void wbe32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }

static uint32_t bytes_sum(const uint8_t *p, size_t n)
{
    uint32_t s = 0;
    while (n--)
        s += *p++;
    return s;
}

static uint8_t *read_all(const WCHAR *path, size_t *size)
{
    FILE *f;
    long n;
    uint8_t *d = NULL;
    if (_wfopen_s(&f, path, L"rb") || !f)
        return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n > 0 && n < 64 * 1024 * 1024 && (d = (uint8_t *)malloc((size_t)n)) != NULL) {
        if (fread(d, 1, (size_t)n, f) != (size_t)n) {
            free(d);
            d = NULL;
        } else {
            *size = (size_t)n;
        }
    }
    fclose(f);
    return d;
}

static int write_all(const WCHAR *path, const void *data, size_t n)
{
    WCHAR tmp[MAX_PATH + 8];
    FILE *f;
    int ok;
    swprintf_s(tmp, MAX_PATH + 8, L"%s.new", path);
    if (_wfopen_s(&f, tmp, L"wb") || !f)
        return 0;
    ok = fwrite(data, 1, n, f) == n;
    ok = fclose(f) == 0 && ok;
    if (!ok || !MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp);
        return 0;
    }
    return 1;
}

static int join(WCHAR *out, const WCHAR *a, const WCHAR *b)
{
    return swprintf_s(out, MAX_PATH, L"%s\\%s", a, b) > 0;
}

void caw_height_text(int height, WCHAR *out, size_t n)
{
    const int inches = 63 + (height < 0 ? 0 : height > 255 ? 255 : height) * 23 / 255;   /* 0 = 5'3", 255 = 7'2" */
    swprintf_s(out, n, L"%d'%d\"", inches / 12, inches % 12);
}

/* SaveData.dat in memory, checked: its own checksum. */
static uint8_t *read_savedata(const WCHAR *saves, size_t *size, WCHAR *err, size_t err_n)
{
    WCHAR path[MAX_PATH];
    uint8_t *sd;
    if (!join(path, saves, L"SaveData.dat") || (sd = read_all(path, size)) == NULL) {
        swprintf_s(err, err_n, L"No SaveData.dat in %s.", saves);
        return NULL;
    }
    if (*size < SD_TO || be32(sd + SD_SUM) != bytes_sum(sd + SD_FROM, SD_TO - SD_FROM)) {
        swprintf_s(err, err_n, L"SaveData.dat doesn't look right (its checksum doesn't match): nothing is changed.");
        free(sd);
        return NULL;
    }
    return sd;
}

/* A .cas checked against itself and SaveData.dat: its record's slot, or -1 with the reason in why. */
static int check_cas(const uint8_t *cas, size_t size, const uint8_t *sd, WCHAR *why, size_t why_n)
{
    int slot;
    uint32_t sum;
    if (size != CAS_SIZE) {
        swprintf_s(why, why_n, L"the file is %zu bytes, not %u", size, CAS_SIZE);
        return -1;
    }
    sum = be32(cas + SUM1);
    if (be32(cas + SUM2) != sum || be32(cas + SUM3) != sum) {
        swprintf_s(why, why_n, L"its three checksums don't agree (a damaged file)");
        return -1;
    }
    slot = cas[REC + 0x20] << 8 | cas[REC + 0x21];
    if (slot >= MAX_SLOTS) {
        swprintf_s(why, why_n, L"its slot number %d is out of range", slot);
        return -1;
    }
    if (be32(sd + SD_RECS + (size_t)slot * SD_REC + SD_CAS_SUM) != sum) {
        swprintf_s(why, why_n, L"SaveData.dat's record of slot %d doesn't match it (the game would call it damaged)",
                   slot);
        return -1;
    }
    return slot;
}

static void read_fields(CawProfile *p, const uint8_t *cas, const uint8_t *rec)
{
    int i;
    memcpy(p->name, rec + NAME_AT, CAW_EDIT_NAME);
    p->name[CAW_EDIT_NAME - 1] = 0;
    memcpy(p->short_name, rec + SHORT_AT, CAW_EDIT_SHORT);
    p->short_name[CAW_EDIT_SHORT - 1] = 0;
    p->gender = rec[0xD0];
    p->weight_class = rec[0xD1];
    for (i = 0; i < 7; i++)
        p->rating[i] = rec[i] + 1;
    p->height = cas[REC + HEIGHT_AT];
}

static int cmp_profile(const void *a, const void *b)
{
    return _wcsicmp(((const CawProfile *)a)->file, ((const CawProfile *)b)->file);
}

int caw_edit_list(const WCHAR *saves, CawProfile **out, WCHAR *err, size_t err_n)
{
    WCHAR pat[MAX_PATH], path[MAX_PATH];
    WIN32_FIND_DATAW fd;
    HANDLE f;
    size_t sd_size = 0;
    uint8_t *sd;
    CawProfile *list = NULL;
    int n = 0, cap = 0;
    *out = NULL;
    if ((sd = read_savedata(saves, &sd_size, err, err_n)) == NULL)
        return -1;
    if (!join(pat, saves, L"*CreateSuperStar.cas") || (f = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE) {
        free(sd);
        return 0;
    }
    do {
        CawProfile *p;
        uint8_t *cas;
        size_t size = 0;
        int slot;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || wcslen(fd.cFileName) >= 64)
            continue;
        if (n == cap) {
            CawProfile *more = (CawProfile *)realloc(list, sizeof *list * (size_t)(cap ? cap * 2 : 16));
            if (!more)
                break;
            list = more;
            cap = cap ? cap * 2 : 16;
        }
        p = &list[n++];
        ZeroMemory(p, sizeof *p);
        wcscpy_s(p->file, 64, fd.cFileName);
        p->slot = -1;
        if (!join(path, saves, fd.cFileName) || (cas = read_all(path, &size)) == NULL) {
            wcscpy_s(p->problem, 160, L"the file can't be read");
            continue;
        }
        slot = check_cas(cas, size, sd, p->problem, 160);
        if (slot >= 0) {
            p->slot = slot;
            read_fields(p, cas, sd + SD_RECS + (size_t)slot * SD_REC);
        } else {
            memcpy(p->name, cas + REC + NAME_AT, size >= REC + 0x66 ? CAW_EDIT_NAME : 0);
            p->name[CAW_EDIT_NAME - 1] = 0;
        }
        free(cas);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    free(sd);
    if (n > 1)
        qsort(list, (size_t)n, sizeof *list, cmp_profile);
    *out = list;
    return n;
}

/* An ASCII name for the record: plain printable characters only. */
static int ascii_ok(const char *s)
{
    for (; *s; s++)
        if ((unsigned char)*s < 0x20 || (unsigned char)*s > 0x7E)
            return 0;
    return 1;
}

/* p's fields into one copy of the record. cas: the .cas (the UTF-16 name and the height are written there),
 * NULL for SaveData.dat's copy (its UTF-16 name only when it has one). */
static void put_fields(uint8_t *rec, const CawProfile *p, int name_changed, int is_cas)
{
    int i;
    for (i = 0; i < 7; i++)
        rec[i] = (uint8_t)(p->rating[i] - 1);
    if (name_changed) {
        memset(rec + NAME_AT, 0, 68);
        memcpy(rec + NAME_AT, p->name, strlen(p->name));
        if (is_cas || bytes_sum(rec + NAME_U16_AT, NAME_U16_LEN)) {
            memset(rec + NAME_U16_AT, 0, NAME_U16_LEN);
            for (i = 0; p->name[i] && i < (int)NAME_U16_LEN / 2 - 1; i++)
                rec[NAME_U16_AT + 2 * i + 1] = (uint8_t)p->name[i];   /* big-endian: high byte 0 */
        }
    }
    memset(rec + SHORT_AT, 0, CAW_EDIT_SHORT);
    memcpy(rec + SHORT_AT, p->short_name, strlen(p->short_name));
    rec[0xD0] = (uint8_t)p->gender;
    rec[0xD1] = (uint8_t)p->weight_class;
    if (is_cas)
        rec[HEIGHT_AT] = (uint8_t)p->height;
}

int caw_edit_write(const WCHAR *saves, const CawProfile *p, const WCHAR *backup_dir, WCHAR *err, size_t err_n)
{
    WCHAR cas_path[MAX_PATH], sd_path[MAX_PATH], b_cas[MAX_PATH], b_sd[MAX_PATH], why[160];
    uint8_t *cas = NULL, *sd = NULL, *rec;
    size_t cas_size = 0, sd_size = 0;
    uint32_t was, now;
    int slot, i, name_changed, ok = 0;
    char old_name[CAW_EDIT_NAME];
    err[0] = 0;
    /* the values, as the game's own editor allows them */
    for (i = 0; i < 7; i++)
        if (p->rating[i] < 1 || p->rating[i] > 100) {
            swprintf_s(err, err_n, L"%s must be 1 to 100.", kCawRatingNames[i]);
            return 0;
        }
    if (p->weight_class < 1 || p->weight_class > 4 || (p->gender != 0 && p->gender != 1) || p->height < 0 ||
        p->height > 255) {
        swprintf_s(err, err_n, L"A value is out of range (gender, weight class or height).");
        return 0;
    }
    if (!p->name[0] || !p->short_name[0] || strlen(p->short_name) >= CAW_EDIT_SHORT || !ascii_ok(p->name) ||
        !ascii_ok(p->short_name)) {
        swprintf_s(err, err_n, L"The names can't be empty, and take letters, digits and plain punctuation only.");
        return 0;
    }
    if (!join(cas_path, saves, p->file) || !join(sd_path, saves, L"SaveData.dat") ||
        (cas = read_all(cas_path, &cas_size)) == NULL) {
        swprintf_s(err, err_n, L"%s can't be read.", p->file);
        return 0;
    }
    if ((sd = read_savedata(saves, &sd_size, err, err_n)) == NULL)
        goto done;
    if ((slot = check_cas(cas, cas_size, sd, why, 160)) < 0 || slot != p->slot) {
        swprintf_s(err, err_n, L"%s: %s. Nothing is changed.", p->file, slot < 0 ? why : L"its slot changed since the list was read");
        goto done;
    }
    rec = sd + SD_RECS + (size_t)slot * SD_REC;
    memcpy(old_name, rec + NAME_AT, CAW_EDIT_NAME);
    old_name[CAW_EDIT_NAME - 1] = 0;
    name_changed = strcmp(old_name, p->name) != 0;
    if (name_changed && strlen(p->name) > CAW_EDIT_NAME_MAX) {
        swprintf_s(err, err_n, L"The name can be %d characters at most.", CAW_EDIT_NAME_MAX);
        goto done;
    }
    /* both files as they are now, first */
    if (SHCreateDirectoryExW(NULL, backup_dir, NULL) != ERROR_SUCCESS && GetLastError() != ERROR_ALREADY_EXISTS &&
        GetFileAttributesW(backup_dir) == INVALID_FILE_ATTRIBUTES) {
        swprintf_s(err, err_n, L"The backup folder %s can't be made: nothing is changed.", backup_dir);
        goto done;
    }
    if (!join(b_cas, backup_dir, p->file) || !join(b_sd, backup_dir, L"SaveData.dat") ||
        !CopyFileW(cas_path, b_cas, FALSE) || !CopyFileW(sd_path, b_sd, FALSE)) {
        swprintf_s(err, err_n, L"The backup into %s failed: nothing is changed.", backup_dir);
        goto done;
    }
    /* the .cas: its record, and the checksum moved by the record's byte-sum change (three copies) */
    was = bytes_sum(cas + REC, REC_SIZE);
    put_fields(cas + REC, p, name_changed, 1);
    now = be32(cas + SUM1) + (bytes_sum(cas + REC, REC_SIZE) - was);
    wbe32(cas + SUM1, now);
    wbe32(cas + SUM2, now);
    wbe32(cas + SUM3, now);
    /* SaveData.dat: its copy, the .cas checksum it keeps, its own checksum */
    put_fields(rec, p, name_changed, 0);
    wbe32(rec + SD_CAS_SUM, now);
    wbe32(sd + SD_SUM, bytes_sum(sd + SD_FROM, SD_TO - SD_FROM));
    if (!write_all(cas_path, cas, cas_size)) {
        swprintf_s(err, err_n, L"%s can't be written (read-only, or in use?): nothing is changed.", p->file);
        goto done;
    }
    if (!write_all(sd_path, sd, sd_size)) {
        CopyFileW(b_cas, cas_path, FALSE);   /* the pair as it was: a .cas without its record would be "damaged" */
        swprintf_s(err, err_n, L"SaveData.dat can't be written (read-only, or in use?): nothing is changed.");
        goto done;
    }
    ok = 1;
done:
    free(cas);
    free(sd);
    return ok;
}

/* ── the editor window ─────────────────────────────────────────────────── */

enum { ID_PICK = 100, ID_NAME, ID_SHORT, ID_GENDER, ID_CLASS, ID_HEIGHT, ID_HEIGHT_TEXT, ID_PROBLEM,
       ID_RATING = 120, ID_RATING_SPIN = 140 };

static struct {
    HWND w;
    CawProfile *list;
    int n, cur, done, scale;
} s_ed;

static int sc(int v) { return v * s_ed.scale / 100; }

static void ed_load(int i)
{
    const CawProfile *p = &s_ed.list[i];
    WCHAR t[96];
    int k, ok = !p->problem[0];
    s_ed.cur = i;
    MultiByteToWideChar(CP_ACP, 0, p->name, -1, t, 96);
    SetDlgItemTextW(s_ed.w, ID_NAME, t);
    MultiByteToWideChar(CP_ACP, 0, p->short_name, -1, t, 96);
    SetDlgItemTextW(s_ed.w, ID_SHORT, t);
    SendDlgItemMessageW(s_ed.w, ID_GENDER, CB_SETCURSEL, p->gender == 1 ? 1 : 0, 0);
    SendDlgItemMessageW(s_ed.w, ID_CLASS, CB_SETCURSEL, p->weight_class >= 1 && p->weight_class <= 4 ? p->weight_class - 1 : 2, 0);
    SendDlgItemMessageW(s_ed.w, ID_HEIGHT, TBM_SETPOS, TRUE, p->height);
    caw_height_text(p->height, t, 96);
    SetDlgItemTextW(s_ed.w, ID_HEIGHT_TEXT, t);
    for (k = 0; k < 7; k++)
        SendDlgItemMessageW(s_ed.w, ID_RATING_SPIN + k, UDM_SETPOS32, 0, p->rating[k_game_order[k]]);
    if (ok)
        t[0] = 0;
    else
        swprintf_s(t, 96, L"Can't be edited: %s.", p->problem);
    SetDlgItemTextW(s_ed.w, ID_PROBLEM, ok ? L"Weight in lbs follows the height in the game. The maximum "
                                            L"attributes stay as the weight class sets them." : t);
    for (k = ID_NAME; k <= ID_HEIGHT; k++)
        EnableWindow(GetDlgItem(s_ed.w, k), ok);
    for (k = 0; k < 7; k++) {
        EnableWindow(GetDlgItem(s_ed.w, ID_RATING + k), ok);
        EnableWindow(GetDlgItem(s_ed.w, ID_RATING_SPIN + k), ok);
    }
    EnableWindow(GetDlgItem(s_ed.w, IDOK), ok);
}

/* The window's values into a copy of the current profile; 0 with a message box when one is wrong. */
static int ed_collect(CawProfile *p)
{
    WCHAR t[96];
    int k, i;
    BOOL got;
    *p = s_ed.list[s_ed.cur];
    GetDlgItemTextW(s_ed.w, ID_NAME, t, 96);
    for (i = 0; t[i]; i++)
        if (t[i] < 0x20 || t[i] > 0x7E)
            break;
    if (t[i] || !t[0]) {
        MessageBoxW(s_ed.w, L"The name takes letters, digits and plain punctuation only, and can't be empty.",
                    L"Edit Superstar", MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    WideCharToMultiByte(CP_ACP, 0, t, -1, p->name, CAW_EDIT_NAME, NULL, NULL);
    GetDlgItemTextW(s_ed.w, ID_SHORT, t, 96);
    for (i = 0; t[i]; i++)
        if (t[i] < 0x20 || t[i] > 0x7E)
            break;
    if (t[i] || !t[0]) {
        MessageBoxW(s_ed.w, L"The short name takes letters, digits and plain punctuation only, and can't be empty.",
                    L"Edit Superstar", MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    WideCharToMultiByte(CP_ACP, 0, t, -1, p->short_name, CAW_EDIT_SHORT, NULL, NULL);
    p->gender = (int)SendDlgItemMessageW(s_ed.w, ID_GENDER, CB_GETCURSEL, 0, 0) == 1;
    p->weight_class = (int)SendDlgItemMessageW(s_ed.w, ID_CLASS, CB_GETCURSEL, 0, 0) + 1;
    p->height = (int)SendDlgItemMessageW(s_ed.w, ID_HEIGHT, TBM_GETPOS, 0, 0);
    for (k = 0; k < 7; k++) {
        const int v = (int)GetDlgItemInt(s_ed.w, ID_RATING + k, &got, FALSE);
        if (!got || v < 1 || v > 100) {
            swprintf_s(t, 96, L"%s must be 1 to 100.", kCawRatingNames[k_game_order[k]]);
            MessageBoxW(s_ed.w, t, L"Edit Superstar", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        p->rating[k_game_order[k]] = v;
    }
    return 1;
}

static LRESULT CALLBACK ed_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_COMMAND:
        if (LOWORD(wp) == ID_PICK && HIWORD(wp) == CBN_SELCHANGE) {
            const int i = (int)SendDlgItemMessageW(w, ID_PICK, CB_GETCURSEL, 0, 0);
            if (i >= 0 && i < s_ed.n)
                ed_load(i);
        } else if (LOWORD(wp) == IDOK) {
            CawProfile p;
            if (ed_collect(&p)) {
                s_ed.list[s_ed.cur] = p;
                s_ed.done = 1;
            }
        } else if (LOWORD(wp) == IDCANCEL) {
            s_ed.done = 2;
        }
        return 0;
    case WM_HSCROLL:
        if ((HWND)lp == GetDlgItem(w, ID_HEIGHT)) {
            WCHAR t[16];
            caw_height_text((int)SendMessageW((HWND)lp, TBM_GETPOS, 0, 0), t, 16);
            SetDlgItemTextW(w, ID_HEIGHT_TEXT, t);
        }
        return 0;
    case WM_CLOSE:
        s_ed.done = 2;
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static HWND ed_add(HFONT font, HINSTANCE inst, const WCHAR *cls, const WCHAR *text, DWORD style, int x, int y, int cx,
                   int cy, int id, DWORD ex)
{
    HWND c = CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, sc(x), sc(y), sc(cx), sc(cy), s_ed.w,
                             (HMENU)(INT_PTR)id, inst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
    return c;
}

static void (*s_shot)(HWND, const WCHAR *);
static const WCHAR *s_shot_file;

void caw_edit_capture(HWND parent, HINSTANCE inst, HFONT font, int scale, CawProfile *list, int n, int first,
                      void (*shot)(HWND, const WCHAR *), const WCHAR *file)
{
    s_shot = shot;
    s_shot_file = file;
    caw_edit_dialog(parent, inst, font, scale, L"Edit Superstar", list, n, first);
    s_shot = NULL;
    s_shot_file = NULL;
}

int caw_edit_dialog(HWND parent, HINSTANCE inst, HFONT font, int scale, const WCHAR *title, CawProfile *list, int n,
                    int first)
{
    static int registered;
    WNDCLASSW wc;
    RECT r = { 0, 0, 0, 0 }, pr;
    MSG msg;
    HWND c;
    int i, quit = 0;
    if (n <= 0)
        return -1;
    if (!registered) {
        ZeroMemory(&wc, sizeof wc);
        wc.lpfnWndProc = ed_proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"SvR2011CawEdit";
        RegisterClassW(&wc);
        registered = 1;
    }
    ZeroMemory(&s_ed, sizeof s_ed);
    s_ed.list = list;
    s_ed.n = n;
    s_ed.scale = scale > 0 ? scale : 100;
    r.right = sc(460);
    r.bottom = sc(470);
    AdjustWindowRectEx(&r, WS_CAPTION | WS_SYSMENU, FALSE, WS_EX_DLGMODALFRAME);
    GetWindowRect(parent, &pr);
    s_ed.w = CreateWindowExW(WS_EX_DLGMODALFRAME, L"SvR2011CawEdit", title, WS_POPUP | WS_CAPTION | WS_SYSMENU,
                             s_shot ? -8000 : pr.left + (pr.right - pr.left - (r.right - r.left)) / 2,
                             s_shot ? -8000 : pr.top + (pr.bottom - pr.top - (r.bottom - r.top)) / 2, r.right - r.left,
                             r.bottom - r.top, parent, NULL, inst, NULL);
    if (!s_ed.w)
        return -1;
    ed_add(font, inst, L"Static", L"Superstar:", 0, 16, 18, 110, 22, -1, 0);
    c = ed_add(font, inst, L"ComboBox", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 130, 14, 314, 300, ID_PICK, 0);
    for (i = 0; i < n; i++) {
        WCHAR t[160], nm[96];
        MultiByteToWideChar(CP_ACP, 0, list[i].name, -1, nm, 96);
        swprintf_s(t, 160, L"%.2s. %s%s", list[i].file, nm[0] ? nm : L"(no name)", list[i].problem[0] ? L" - can't be edited" : L"");
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)t);
    }
    ed_add(font, inst, L"Static", L"Name:", 0, 16, 56, 110, 22, -1, 0);
    c = ed_add(font, inst, L"Edit", L"", ES_AUTOHSCROLL | WS_TABSTOP, 130, 52, 314, 26, ID_NAME, WS_EX_CLIENTEDGE);
    SendMessageW(c, EM_LIMITTEXT, CAW_EDIT_NAME - 1, 0);
    ed_add(font, inst, L"Static", L"Short name:", 0, 16, 90, 110, 22, -1, 0);
    c = ed_add(font, inst, L"Edit", L"", ES_AUTOHSCROLL | WS_TABSTOP, 130, 86, 314, 26, ID_SHORT, WS_EX_CLIENTEDGE);
    SendMessageW(c, EM_LIMITTEXT, CAW_EDIT_SHORT - 1, 0);
    ed_add(font, inst, L"Static", L"Gender:", 0, 16, 124, 110, 22, -1, 0);
    c = ed_add(font, inst, L"ComboBox", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 130, 120, 150, 200, ID_GENDER, 0);
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"Male");
    SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)L"Female (Diva)");
    ed_add(font, inst, L"Static", L"Weight class:", 0, 16, 158, 110, 22, -1, 0);
    c = ed_add(font, inst, L"ComboBox", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 130, 154, 200, 200, ID_CLASS, 0);
    for (i = 0; i < 4; i++)
        SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)k_classes[i]);
    ed_add(font, inst, L"Static", L"Height:", 0, 16, 192, 110, 22, -1, 0);
    c = ed_add(font, inst, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 126, 188, 250, 30, ID_HEIGHT, 0);
    SendMessageW(c, TBM_SETRANGE, TRUE, MAKELPARAM(0, 255));
    SendMessageW(c, TBM_SETPAGESIZE, 0, 11);   /* (about an inch) */
    ed_add(font, inst, L"Static", L"", 0, 384, 192, 60, 22, ID_HEIGHT_TEXT, 0);
    ed_add(font, inst, L"Static", L"Attributes (1 - 100, as the game shows them):", 0, 16, 230, 428, 22, -1, 0);
    for (i = 0; i < 7; i++) {
        const int x = i < 4 ? 16 : 236, y = 258 + (i % 4) * 34;
        HWND e, s;
        ed_add(font, inst, L"Static", kCawRatingNames[k_game_order[i]], 0, x, y + 4, 100, 22, -1, 0);
        e = ed_add(font, inst, L"Edit", L"", ES_NUMBER | WS_TABSTOP, x + 104, y, 70, 26, ID_RATING + i, WS_EX_CLIENTEDGE);
        s = CreateWindowExW(0, UPDOWN_CLASSW, L"", WS_CHILD | WS_VISIBLE | UDS_SETBUDDYINT | UDS_ALIGNRIGHT |
                            UDS_ARROWKEYS | UDS_NOTHOUSANDS, 0, 0, 0, 0, s_ed.w, (HMENU)(INT_PTR)(ID_RATING_SPIN + i),
                            inst, NULL);
        SendMessageW(s, UDM_SETBUDDY, (WPARAM)e, 0);
        SendMessageW(s, UDM_SETRANGE32, 1, 100);
    }
    ed_add(font, inst, L"Static", L"", 0, 16, 394, 428, 36, ID_PROBLEM, 0);
    ed_add(font, inst, L"Button", L"Save", BS_DEFPUSHBUTTON | WS_TABSTOP, 262, 432, 86, 30, IDOK, 0);
    ed_add(font, inst, L"Button", L"Cancel", WS_TABSTOP, 358, 432, 86, 30, IDCANCEL, 0);
    first = first >= 0 && first < n ? first : 0;
    SendDlgItemMessageW(s_ed.w, ID_PICK, CB_SETCURSEL, first, 0);
    ed_load(first);
    if (s_shot) {   /* (tests: drawn off-screen, shot, closed) */
        ShowWindow(s_ed.w, SW_SHOWNOACTIVATE);
        UpdateWindow(s_ed.w);
        for (i = 0; i < 20; i++) {
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            Sleep(15);
        }
        s_shot(s_ed.w, s_shot_file);
        DestroyWindow(s_ed.w);
        return -1;
    }
    EnableWindow(parent, FALSE);
    ShowWindow(s_ed.w, SW_SHOW);
    SetFocus(GetDlgItem(s_ed.w, ID_PICK));
    while (!s_ed.done) {
        if (GetMessageW(&msg, NULL, 0, 0) <= 0) {
            quit = 1;
            break;
        }
        if (!IsDialogMessageW(s_ed.w, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
    if (IsWindow(s_ed.w))
        DestroyWindow(s_ed.w);
    if (quit) {
        PostQuitMessage(0);
        return -1;
    }
    return s_ed.done == 1 ? s_ed.cur : -1;
}
