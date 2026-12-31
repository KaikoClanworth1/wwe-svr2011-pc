/* WWE SmackDown vs. Raw 2011 PC launcher - Remove junk files, the rules (junk_files.h, docs/JUNK_FILES.md). */
#include "junk_files.h"

#include <shellapi.h>
#include <shlobj.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_rows.h"
#include "mods_tab.h"
#include "report_receipts.h"
#include "update_log.h"

/* A mod's kinds, and the file each can't do without (NULL: none). MatchTypes is not here on purpose: the game has a match
   type on unless its folder says "disabled". */
static const struct { const WCHAR *folder, *what, *main; } k_kinds[] = {
    { L"Arenas", L"arena", L"arena.pac" },       { L"Superstars", L"superstar", L"ch.pac" },
    { L"Signs", L"signs", NULL },                { L"Media", L"media", NULL },
    { L"Backstage", L"backstage", NULL },        { L"Moves", L"moves", L"pack.txt" },
    { L"Backgrounds", L"background", NULL },     { L"Attires", L"attire", L"attire.pac" },
    { L"Titles", L"title", NULL },               { L"CawParts", L"CAW part", NULL },
    { L"Staff", L"staff", NULL },                { L"Shows", L"show", NULL },
    { L"Cutscenes", L"cutscene", L"scenes.txt" }, { L"Weapons", L"weapon", L"weapon.pac" },
};
#define N_KINDS ((int)(sizeof k_kinds / sizeof *k_kinds))

static const struct { const WCHAR *path; unsigned long long size; uint32_t crc; const WCHAR *version; } k_shipped[] = {
#include "shipped_files.inc"
    { NULL, 0, 0, NULL }
};

const WCHAR *junk_group_name(int g)
{
    static const WCHAR *const n[JUNK_GROUPS] = {
        L"Older copies of a mod", L"Leftovers of installs and updates", L"Files older versions of the port shipped",
        L"Old updates and program files", L"Old crash reports and logs", L"Mods that are switched off",
        L"Mods this version can't use", L"Kept copies of mods you changed",
    };
    return g >= 0 && g < JUNK_GROUPS ? n[g] : L"";
}

/* ---- paths */

static int put(WCHAR *out, const WCHAR *a, const WCHAR *b)   /* a\b; 0 when it doesn't fit */
{
    const size_t n = wcslen(a), m = wcslen(b);
    if (n + m + 2 > MAX_PATH) return 0;
    if (out != a) wmemcpy(out, a, n);
    out[n] = L'\\';
    wmemcpy(out + n + 1, b, m + 1);
    return 1;
}

static DWORD attrs(const WCHAR *p) { return GetFileAttributesW(p); }
static int there(const WCHAR *p) { return attrs(p) != INVALID_FILE_ATTRIBUTES; }
static int is_dir(const WCHAR *p) { const DWORD a = attrs(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }

/* No link on the way from root to path (path itself too). path must start with root. */
static int no_link(const WCHAR *root, const WCHAR *path)
{
    WCHAR p[MAX_PATH];
    size_t i, n = wcslen(root);
    if (wcslen(path) >= MAX_PATH || _wcsnicmp(path, root, n) || path[n] != L'\\') return 0;
    wcscpy_s(p, MAX_PATH, path);
    for (i = n + 1;; i++)
        if (!p[i] || p[i] == L'\\') {
            const WCHAR c = p[i];
            DWORD a;
            p[i] = 0;
            a = attrs(p);
            if (a == INVALID_FILE_ATTRIBUTES || (a & FILE_ATTRIBUTE_REPARSE_POINT)) return 0;
            if (!c) return 1;
            p[i] = c;
        }
}

static unsigned long long fd_size(const WIN32_FIND_DATAW *fd) { return (unsigned long long)fd->nFileSizeHigh << 32 | fd->nFileSizeLow; }
static unsigned long long ft64(FILETIME t) { return (unsigned long long)t.dwHighDateTime << 32 | t.dwLowDateTime; }
static int dots(const WCHAR *n) { return n[0] == L'.' && (!n[1] || (n[1] == L'.' && !n[2])); }
static int ends(const WCHAR *s, const WCHAR *e)
{
    const size_t n = wcslen(s), m = wcslen(e);
    return n >= m && !_wcsicmp(s + n - m, e);
}

/* Each entry of dir\pat. */
typedef struct { HANDLE h; WIN32_FIND_DATAW fd; int first; } Dir;
static int dir_open(Dir *d, const WCHAR *dir, const WCHAR *pat)
{
    WCHAR p[MAX_PATH];
    d->h = INVALID_HANDLE_VALUE;
    if (!put(p, dir, pat)) return 0;
    d->h = FindFirstFileW(p, &d->fd);
    d->first = 1;
    return d->h != INVALID_HANDLE_VALUE;
}
static int dir_next(Dir *d)
{
    if (d->h == INVALID_HANDLE_VALUE) return 0;
    for (;;) {
        if (!d->first && !FindNextFileW(d->h, &d->fd)) {
            FindClose(d->h);
            d->h = INVALID_HANDLE_VALUE;
            return 0;
        }
        d->first = 0;
        if (!dots(d->fd.cFileName)) return 1;
    }
}

/* ---- the list */

typedef struct {
    const WCHAR *game, *launcher;      /* (launcher: "" when it is the game folder) */
    junk_report_done_fn done;
    JunkList *out;
    WCHAR *release;                    /* release_files.txt's paths, each ended by 0, an empty one last; NULL: no list of
                                          this version in the game folder */
    WCHAR *bundled;                    /* Mods\.bundled_state */
    int test;                          /* (.svr2011_test in the game folder) */
} Scan;

static JunkItem *add(Scan *s, int group, const WCHAR *root, const WCHAR *path, unsigned long long size, int dir, const WCHAR *name,
                     const WCHAR *why)
{
    JunkList *l = s->out;
    JunkItem *it;
    int i;
    if (!no_link(root, path)) return NULL;
    for (i = 0; i < l->n; i++) {   /* (listed already, or in a folder that is) */
        const size_t n = wcslen(l->items[i].path);
        if (!l->items[i].files && !_wcsnicmp(path, l->items[i].path, n) && (!path[n] || path[n] == L'\\')) return NULL;
    }
    if (l->n == l->cap) {
        const int cap = l->cap ? l->cap * 2 : 64;
        JunkItem *g = (JunkItem *)realloc(l->items, cap * sizeof *g);
        if (!g) { l->no_memory = 1; return NULL; }
        l->items = g;
        l->cap = cap;
    }
    it = &l->items[l->n++];
    ZeroMemory(it, sizeof *it);
    it->group = group;
    it->ticked = group < JUNK_TICKED_GROUPS;
    it->dir = dir;
    it->size = size;
    wcscpy_s(it->path, MAX_PATH, path);
    wcsncpy_s(it->name, 200, name, _TRUNCATE);
    wcsncpy_s(it->why, 260, why, _TRUNCATE);
    return it;
}

static void leave(Scan *s, const WCHAR *path, const WCHAR *why)
{
    if (s->out->left_alone++) return;
    wcsncpy_s(s->out->left_first, MAX_PATH, path, _TRUNCATE);
    wcsncpy_s(s->out->left_why, 200, why, _TRUNCATE);
}

/* ---- manifests */

typedef struct { WCHAR type[32], id[64], name[128], author[64], version[32], needs[32]; int ok; } Man;

static void man_read(const WCHAR *folder, Man *m)
{
    WCHAR path[MAX_PATH], w[512];
    char line[512];
    FILE *f = NULL;
    static const struct { const WCHAR *key; size_t at, n; } k[] = {
        { L"type", offsetof(Man, type), 32 },     { L"id", offsetof(Man, id), 64 },
        { L"name", offsetof(Man, name), 128 },    { L"author", offsetof(Man, author), 64 },
        { L"version", offsetof(Man, version), 32 }, { L"needs", offsetof(Man, needs), 32 },
    };
    ZeroMemory(m, sizeof *m);
    if (!put(path, folder, L"manifest.txt") || _wfopen_s(&f, path, L"rb") || !f) return;
    while (fgets(line, sizeof line, f)) {   /* (as mods_tab.c read_manifest: the last line of a key counts) */
        WCHAR *eq, *e, *b = w;
        int i;
        if (!MultiByteToWideChar(CP_UTF8, 0, line, -1, w, 512)) continue;
        while (*b == L' ' || *b == L'\t' || *b == 0xFEFF) b++;
        for (e = b + wcslen(b); e > b && (e[-1] == L'\n' || e[-1] == L'\r' || e[-1] == L' ' || e[-1] == L'\t');) *--e = 0;
        if (!(eq = wcschr(b, L'='))) continue;
        *eq++ = 0;
        for (i = 0; i < (int)(sizeof k / sizeof *k); i++)
            if (!wcscmp(b, k[i].key)) wcsncpy_s((WCHAR *)((char *)m + k[i].at), k[i].n, eq, _TRUNCATE);
    }
    fclose(f);
    m->ok = m->type[0] && m->id[0];
}

/* The same mod (mods_tab.c same_mod, and the same id=). */
static int same_mod(const Man *a, const Man *b)
{
    if (!a->ok || !b->ok || _wcsicmp(a->id, b->id)) return 0;
    if (a->author[0] && b->author[0]) return !_wcsicmp(a->author, b->author);
    return a->name[0] && !_wcsicmp(a->name, b->name);
}

/* 1 when a manifest in `folder` names this file as a value, or in a list of them. */
static int man_names(const WCHAR *folder, const WCHAR *rel)
{
    WCHAR path[MAX_PATH];
    char line[1024], want[MAX_PATH * 3];
    FILE *f = NULL;
    int found = 0;
    char *c;
    if (!WideCharToMultiByte(CP_UTF8, 0, rel, -1, want, sizeof want, NULL, NULL)) return 0;
    for (c = want; *c; c++) if (*c == '\\') *c = '/';
    if (!put(path, folder, L"manifest.txt") || _wfopen_s(&f, path, L"rb") || !f) return 0;
    while (!found && fgets(line, sizeof line, f)) {
        char *v = strchr(line, '='), *next;
        for (v = v ? v + 1 : NULL; v && !found; v = next) {
            char *e;
            if ((next = strchr(v, ',')) != NULL) *next++ = 0;
            while (*v == ' ') v++;
            for (e = v + strlen(v); e > v && (unsigned char)e[-1] <= ' ';) *--e = 0;
            for (e = v; *e; e++) if (*e == '\\') *e = '/';
            found = *v && !_stricmp(v, want);
        }
    }
    fclose(f);
    return found;
}

/* The bundled mods' record names it: "F <tab> <file> <tab> <rel> ..." of the bundle in this folder (Kind\id). */
static int bundled_folder(const Scan *s, const WCHAR *kind, const WCHAR *id, WCHAR *file, size_t n)
{
    WCHAR want[MAX_PATH];
    const WCHAR *l;
    if (!s->bundled || swprintf_s(want, MAX_PATH, L"%s\\%s", kind, id) < 0) return 0;
    for (l = s->bundled; *l; l += wcscspn(l, L"\n"), l += *l == L'\n') {
        const WCHAR *t[5];
        int k;
        if (l[0] != L'B' || l[1] != L'\t') continue;
        for (t[0] = l, k = 1; k < 5; k++) {
            const WCHAR *q = t[k - 1] + wcscspn(t[k - 1], L"\t\n");
            if (*q != L'\t') break;
            t[k] = q + 1;
        }
        if (k == 5 && (size_t)(t[4] - 1 - t[3]) == wcslen(want) && !_wcsnicmp(t[3], want, wcslen(want))) {
            if (file) wcsncpy_s(file, n, t[1], min((size_t)(t[2] - 1 - t[1]), n - 1));
            return 1;
        }
    }
    return 0;
}
static int bundled_file(const Scan *s, const WCHAR *file, const WCHAR *rel)
{
    WCHAR want[MAX_PATH * 2];
    const WCHAR *l;
    size_t n;
    if (!s->bundled || swprintf_s(want, MAX_PATH * 2, L"F\t%s\t%s\t", file, rel) < 0) return 0;
    n = wcslen(want);
    for (l = s->bundled; *l; l += wcscspn(l, L"\n"), l += *l == L'\n')
        if (!_wcsnicmp(l, want, n)) return 1;
    return 0;
}

/* ---- whole folders */

typedef struct { unsigned long long size; int files; WCHAR bad[MAX_PATH]; const WCHAR *why; int maker; } Tree;

/* docs/JUNK_FILES.md 5. */
static int mod_file(const Scan *s, const WCHAR *top, const WCHAR *here, const WCHAR *rel, const WCHAR *bundle)
{
    static const WCHAR *const ext[] = { L".pac", L".dds", L".bin", L".ymb", L".ymk", L".mp3", L".mp4", L".bik", L".wma", L".m4a",
                                        L".aac", L".wav", L".flac", L".off" };
    static const WCHAR *const names[] = { L"disabled", L"manifest.txt", L"manifest.new", L"info.txt", L"pack.txt", L"moves.txt",
                                          L"threads.txt", L"hctp.txt", L"scenes.txt", L"readme.txt", L"read me.txt", L"credits.txt",
                                          L"license.txt", L"licence.txt", L".applied", L".mm_project.txt" };
    const WCHAR *n = wcsrchr(rel, L'\\');
    int i;
    n = n ? n + 1 : rel;
    for (i = 0; i < (int)(sizeof ext / sizeof *ext); i++) if (ends(n, ext[i])) return 1;
    for (i = 0; i < (int)(sizeof names / sizeof *names); i++) if (!_wcsicmp(n, names[i])) return 1;
    return man_names(top, rel) || (n != rel && man_names(here, n)) || (bundle && bundle[0] && bundled_file(s, bundle, rel));
}

/* Size of a folder; 0 (t->bad, t->why) when it holds a link, a name too long, or - mod: - a file no mod has. */
static int tree(const Scan *s, const WCHAR *top, const WCHAR *rel, int mod, const WCHAR *bundle, Tree *t)
{
    WCHAR dir[MAX_PATH], sub[MAX_PATH];
    Dir d;
    int ok = 1;
    if (rel[0]) { if (!put(dir, top, rel)) return 0; }
    else wcscpy_s(dir, MAX_PATH, top);
    if (!dir_open(&d, dir, L"*")) { t->why = L"it can't be read"; wcscpy_s(t->bad, MAX_PATH, dir); return 0; }
    while (ok && dir_next(&d)) {
        if (rel[0]) { if (!put(sub, rel, d.fd.cFileName)) ok = 0; }
        else wcscpy_s(sub, MAX_PATH, d.fd.cFileName);
        if (!ok || wcslen(top) + wcslen(sub) + 2 > MAX_PATH) {
            ok = 0, t->why = L"a name in it is too long", wcscpy_s(t->bad, MAX_PATH, dir);
        } else if (d.fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
            ok = 0, t->why = L"there is a link in it", put(t->bad, dir, d.fd.cFileName);
        } else if (d.fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            ok = tree(s, top, sub, mod, bundle, t);
        } else if (mod && !mod_file(s, top, dir, sub, bundle)) {
            ok = 0, t->why = L"it holds a file that isn't a mod's", put(t->bad, dir, d.fd.cFileName);
        } else {
            t->size += fd_size(&d.fd);
            t->files++;
            if (!_wcsicmp(d.fd.cFileName, L".mm_project.txt")) t->maker = 1;
        }
    }
    if (d.h != INVALID_HANDLE_VALUE) FindClose(d.h);
    return ok;
}

/* A whole folder on the list, when each file in it may go. */
static JunkItem *add_tree(Scan *s, int group, const WCHAR *root, const WCHAR *path, int mod, const WCHAR *bundle, const WCHAR *name,
                          const WCHAR *why)
{
    Tree t;
    JunkItem *it;
    ZeroMemory(&t, sizeof t);
    if (!is_dir(path)) return NULL;
    if (!no_link(root, path)) { leave(s, path, L"it is a link, or lies in one"); return NULL; }
    if (!tree(s, path, L"", mod, bundle, &t)) { leave(s, t.bad[0] ? t.bad : path, t.why ? t.why : L"a name in it is too long"); return NULL; }
    it = add(s, group, root, path, t.size, 1, name, why);
    if (it && t.maker) {   /* (made or opened in the Mod Maker: maybe the player's own work, never ticked by itself) */
        wcsncat_s(it->why, 260, it->why[0] ? L"; made or opened in the Mod Maker" : L"made or opened in the Mod Maker", _TRUNCATE);
        it->ticked = 0;
        if (group == JUNK_OLDER_MODS) it->group = JUNK_OFF_MODS;
    }
    return it;
}

/* Every *.tmp / *.part under a folder of ours. */
static void halves(Scan *s, const WCHAR *root, const WCHAR *dir, int deep)
{
    WCHAR p[MAX_PATH];
    Dir d;
    if (!no_link(root, dir) || !dir_open(&d, dir, L"*")) return;
    while (dir_next(&d)) {
        if ((d.fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) || !put(p, dir, d.fd.cFileName)) continue;
        if (d.fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (deep) halves(s, root, p, deep);
        } else if (ends(d.fd.cFileName, L".tmp") || ends(d.fd.cFileName, L".part")) {
            add(s, JUNK_LEFTOVERS, root, p, fd_size(&d.fd), 0, d.fd.cFileName, L"half-written");
        }
    }
}

/* ---- groups 1, 2 (the folders of mods), 6, 7 */

typedef struct { WCHAR folder[MAX_PATH], name[MAX_PATH]; Man m; int off, listed; const WCHAR *cant; WCHAR cant_buf[80]; } ModDir;

static const WCHAR *cant_use(int kind, ModDir *d)
{
    WCHAR p[MAX_PATH];
    const int stage = !wcscmp(k_kinds[kind].folder, L"Backstage");
    if (d->m.needs[0] && mods_version_newer(d->m.needs, PORT_VERSION)) {
        if (stage && !backstage_mods_on()) return NULL;
        swprintf_s(d->cant_buf, 80, L"needs version %.32s", d->m.needs);
        return d->cant_buf;
    }
    if (stage) {
        if (!backstage_mods_on()) return NULL;   /* (off for everybody: they wait for the switch) */
        if (mod_rows_newer(d->folder)) return L"made for a newer version";
        return mod_rows_playing(d->folder) ? NULL : L"its areas don't play in this version";
    }
    if (k_kinds[kind].main && put(p, d->folder, k_kinds[kind].main) && !there(p)) {
        swprintf_s(d->cant_buf, 80, L"its %s is missing", k_kinds[kind].main);
        return d->cant_buf;
    }
    return NULL;
}

/* A folder with nothing in it but a marker. */
static int only_marker(const WCHAR *dir)
{
    Dir d;
    int ok = 1;
    if (!dir_open(&d, dir, L"*")) return 0;
    while (dir_next(&d))
        if ((d.fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (_wcsicmp(d.fd.cFileName, L"disabled") && _wcsicmp(d.fd.cFileName, L".applied"))) ok = 0;
    return ok;
}

static void mod_title(const ModDir *d, WCHAR *out, size_t n)
{
    WCHAR v[40] = L"";
    if (d->m.version[0]) swprintf_s(v, 40, L" %.32s", d->m.version);
    if (d->m.name[0] && _wcsicmp(d->m.name, d->name)) _snwprintf_s(out, n, _TRUNCATE, L"%s%s (%s)", d->m.name, v, d->name);
    else _snwprintf_s(out, n, _TRUNCATE, L"%s%s", d->name, v);
}

static void scan_kind(Scan *s, const WCHAR *mods, int kind)
{
    WCHAR dir[MAX_PATH], p[MAX_PATH], title[200], why[260], bundle[MAX_PATH];
    const int star = !wcscmp(k_kinds[kind].folder, L"Superstars");
    ModDir *v = NULL;
    int n = 0, cap = 0, i, k;
    Dir d;
    if (!put(dir, mods, k_kinds[kind].folder) || !is_dir(dir)) return;
    if (!no_link(s->game, dir)) { leave(s, dir, L"it is a link, or lies in one"); return; }
    if (!dir_open(&d, dir, L"*")) return;
    while (dir_next(&d)) {
        const WCHAR *f = d.fd.cFileName;
        ModDir *m;
        if (!(d.fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !put(p, dir, f)) continue;
        if (f[0] == L'.') {   /* the Mod Maker's .<id>.new / .<id>.old */
            WCHAR id[MAX_PATH], at[MAX_PATH];
            Man o;
            if (wcslen(f) < 6 || (!ends(f, L".new") && !ends(f, L".old"))) continue;
            wcscpy_s(id, MAX_PATH, f + 1);
            id[wcslen(id) - 4] = 0;
            if (ends(f, L".old")) {
                if (!put(at, dir, id)) continue;
                man_read(at, &o);
                if (!o.ok) continue;   /* (the only copy) */
            }
            swprintf_s(title, 200, L"%.80s: %.100s", k_kinds[kind].what, id);
            add_tree(s, JUNK_LEFTOVERS, s->game, p, 1, NULL, title,
                     ends(f, L".new") ? L"half of a save in the Mod Maker" : L"the copy before a save in the Mod Maker");
            continue;
        }
        if (d.fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { leave(s, p, L"it is a link, or lies in one"); continue; }
        if (only_marker(p)) {
            swprintf_s(title, 200, L"%.80s: %.100s", k_kinds[kind].what, f);
            add_tree(s, JUNK_LEFTOVERS, s->game, p, 1, NULL, title, L"an empty folder, the mod is gone");
            continue;
        }
        if (n == cap) {
            ModDir *g = (ModDir *)realloc(v, (cap = cap ? cap * 2 : 32) * sizeof *g);
            if (!g) { s->out->no_memory = 1; break; }
            v = g;
        }
        m = &v[n];
        ZeroMemory(m, sizeof *m);
        man_read(p, &m->m);
        if (put(why, p, L"manifest.new") && there(why))
            add(s, JUNK_LEFTOVERS, s->game, why, 0, 0, L"manifest.new", L"half of a rename");
        if (!m->m.ok) continue;   /* (no manifest that can be read: never compared, never listed) */
        wcscpy_s(m->folder, MAX_PATH, p);
        wcscpy_s(m->name, MAX_PATH, f);
        m->off = put(why, p, L"disabled") && there(why);
        n++;
    }
    if (d.h != INVALID_HANDLE_VALUE) FindClose(d.h);
    for (i = 0; i < n; i++) v[i].cant = cant_use(kind, &v[i]);   /* (after the list stopped moving: cant_buf) */
    for (i = 0; i < n; i++) {
        ModDir *m = &v[i];
        const ModDir *better = NULL;
        JunkItem *it = NULL;
        int group = -1;
        bundle[0] = 0;
        if (m->off && m->m.version[0])
            for (k = 0; k < n; k++)
                if (k != i && v[k].m.version[0] && !v[k].cant && same_mod(&m->m, &v[k].m) &&
                    mods_version_newer(v[k].m.version, m->m.version) &&
                    (!better || mods_version_newer(v[k].m.version, better->m.version))) better = &v[k];
        if (better) {
            group = JUNK_OLDER_MODS;
            _snwprintf_s(why, 260, _TRUNCATE, L"switched off; version %s is there (%s)", better->m.version, better->name);
        } else if (m->cant) {
            group = JUNK_UNUSABLE;
            _snwprintf_s(why, 260, _TRUNCATE, L"%s%s", m->cant, m->off ? L"; switched off" : L"");
        } else if (m->off) {
            group = JUNK_OFF_MODS;
            wcscpy_s(why, 260, k_kinds[kind].what);
        }
        if (group < 0) continue;
        if (bundled_folder(s, k_kinds[kind].folder, m->name, bundle, MAX_PATH))
            wcsncat_s(why, 260, L"; comes with the port", _TRUNCATE);
        mod_title(m, title, 200);
        it = add_tree(s, group, s->game, m->folder, 1, bundle, title, why);
        if (it) it->star = star;
    }
    free(v);
}

static int kind_of(const WCHAR *name, size_t n)
{
    int i;
    for (i = 0; i < N_KINDS; i++)
        if (wcslen(k_kinds[i].folder) == n && !_wcsnicmp(name, k_kinds[i].folder, n)) return i;
    return -1;
}

/* <Kind>-<rest> -> the kind's index, or -1. */
static int kind_prefix(const WCHAR *f, const WCHAR **rest)
{
    const WCHAR *dash = wcschr(f, L'-');
    *rest = dash ? dash + 1 : NULL;
    return dash && dash[1] ? kind_of(f, (size_t)(dash - f)) : -1;
}

static void scan_mods(Scan *s)
{
    static const WCHAR *const made[] = { L"ArenaOverlay", L"ArenaCrowdless", L"ArenaAccess", L"PacOverlay", L"SuperstarOverlay" };
    WCHAR mods[MAX_PATH], p[MAX_PATH], q[MAX_PATH], title[200];
    Dir d;
    int i;
    if (!put(mods, s->game, L"Mods") || !is_dir(mods)) return;
    if (!no_link(s->game, mods)) { leave(s, mods, L"it is a link, or lies in one"); return; }
    for (i = 0; i < N_KINDS; i++) scan_kind(s, mods, i);
    if (put(p, mods, L".incoming")) add_tree(s, JUNK_LEFTOVERS, s->game, p, 0, NULL, L"Mods\\.incoming", L"half of an install");
    if (put(p, mods, L".compare")) add_tree(s, JUNK_LEFTOVERS, s->game, p, 0, NULL, L"Mods\\.compare", L"half of an install");
    if (put(p, mods, L".bundled_state.part") && there(p))
        add(s, JUNK_LEFTOVERS, s->game, p, 0, 0, L".bundled_state.part", L"half-written");
    if (put(p, mods, L".old") && no_link(s->game, p) && dir_open(&d, p, L"*"))
        while (dir_next(&d)) {   /* <Kind>-<id>-<n> */
            WCHAR id[MAX_PATH], at[MAX_PATH], *e;
            const WCHAR *rest;
            const int k = kind_prefix(d.fd.cFileName, &rest);
            Man o;
            if (k < 0 || !put(q, p, d.fd.cFileName)) continue;
            wcscpy_s(id, MAX_PATH, rest);
            if (!(e = wcsrchr(id, L'-')) || e == id || !e[1] || wcsspn(e + 1, L"0123456789") != wcslen(e + 1)) continue;
            *e = 0;
            if (!put(at, mods, k_kinds[k].folder) || !put(at, at, id)) continue;
            man_read(at, &o);
            if (!o.ok) continue;   /* (what is in .old is the only copy) */
            swprintf_s(title, 200, L"%.80s: %.100s", k_kinds[k].what, id);
            add_tree(s, JUNK_LEFTOVERS, s->game, q, 1, NULL, title, L"the copy an update replaced");
        }
    if (put(p, mods, L".backup") && no_link(s->game, p) && dir_open(&d, p, L"*"))
        while (dir_next(&d)) {   /* <Kind>-<id>-<yyyymmdd>-<hhmmss> */
            const WCHAR *rest;
            const int k = kind_prefix(d.fd.cFileName, &rest);
            WCHAR id[MAX_PATH], bundle[MAX_PATH] = L"", why[200];
            size_t n;
            if (k < 0 || !put(q, p, d.fd.cFileName)) continue;
            n = wcslen(rest);
            if (n < 17 || rest[n - 7] != L'-' || rest[n - 16] != L'-') continue;
            wcscpy_s(id, MAX_PATH, rest);
            id[n - 16] = 0;
            bundled_folder(s, k_kinds[k].folder, id, bundle, MAX_PATH);
            swprintf_s(title, 200, L"%.80s: %.100s", k_kinds[k].what, id);
            swprintf_s(why, 200, L"kept on %.4s-%.2s-%.2s; may hold your own changes", rest + n - 15, rest + n - 11, rest + n - 9);
            add_tree(s, JUNK_BACKUPS, s->game, q, 1, bundle, title, why);
        }
    for (i = 0; i < (int)(sizeof made / sizeof *made); i++)
        if (put(p, mods, made[i]) && is_dir(p)) halves(s, s->game, p, 1);
}

/* ---- the other leftovers */

static int digits(const WCHAR *a, const WCHAR *e)
{
    if (a >= e) return 0;
    for (; a < e; a++) if (*a < L'0' || *a > L'9') return 0;
    return 1;
}

/* <prefix><digits><suffix> */
static int numbered(const WCHAR *f, const WCHAR *prefix, const WCHAR *suffix)
{
    const size_t n = wcslen(f), a = wcslen(prefix), b = wcslen(suffix);
    return n > a + b && !_wcsnicmp(f, prefix, a) && !_wcsicmp(f + n - b, suffix) && digits(f + a, f + n - b);
}

static void scan_downloads(Scan *s, const WCHAR *root)
{
    WCHAR dir[MAX_PATH], p[MAX_PATH];
    Dir d;
    if (!put(dir, root, L"Tools\\.downloads") || !no_link(root, dir) || !dir_open(&d, dir, L"*")) return;
    while (dir_next(&d)) {
        const WCHAR *f = d.fd.cFileName;
        const unsigned long long size = fd_size(&d.fd);
        if (!put(p, dir, f)) continue;
        if (d.fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!_wcsicmp(f, L"svr2011-setup-ffmpeg"))
                add_tree(s, JUNK_LEFTOVERS, root, p, 0, NULL, f, L"half of installing ffmpeg");
            else if (!_wcsicmp(f, L"svr2011-update") || !_wcsicmp(f, L"svr2011-update-finish"))
                add_tree(s, JUNK_UPDATES, root, p, 0, NULL, f, L"an update's unpacked files");
        } else if (numbered(f, L"discovery_", L".part")) {
            add(s, JUNK_LEFTOVERS, root, p, size, 0, f, L"half a download from Discovery");
        } else if (numbered(f, L"discovery_", L".part.tag")) {
            add(s, JUNK_LEFTOVERS, root, p, size, 0, f, L"belongs to half a download");
        } else if (!_wcsicmp(f, L"discovery.svrmod")) {
            add(s, JUNK_LEFTOVERS, root, p, size, 0, f, L"a download that is installed");
        } else if (numbered(f, L"svr2011-setup-", L".zip") || !_wcsicmp(f, L"svr2011-setup-ffmpeg.zip")) {
            add(s, JUNK_LEFTOVERS, root, p, size, 0, f, L"a tool's download");
        } else if (!_wcsnicmp(f, L"SvR2011-PC-v", 12)) {
            WCHAR v[32];
            const size_t n = wcslen(f);
            if (ends(f, L".zip.part")) {
                add(s, JUNK_UPDATES, root, p, size, 0, f, L"half a download of an update");
            } else if (ends(f, L".zip") && n - 16 > 0 && n - 16 < 32) {
                wcsncpy_s(v, 32, f + 12, n - 16);
                if (wcsspn(v, L"0123456789.") == wcslen(v) && mods_version_newer(PORT_VERSION, v))
                    add(s, JUNK_UPDATES, root, p, size, 0, f, L"an older version's package");
            }
        }
    }
}

static void scan_leftovers(Scan *s)
{
    WCHAR p[MAX_PATH], q[MAX_PATH], r[MAX_PATH], title[200];
    Dir d;
    int i;
    if (put(p, s->game, L"Reports\\.upload") && no_link(s->game, p) && dir_open(&d, p, L"*"))
        while (dir_next(&d)) {
            const WCHAR *f = d.fd.cFileName;
            if ((d.fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !put(q, p, f)) continue;
            if (!_wcsicmp(f, L"match.zip") || (wcslen(f) == 68 && ends(f, L".zip") && wcsspn(f, L"0123456789abcdefABCDEF") == 64))
                add(s, JUNK_LEFTOVERS, s->game, q, fd_size(&d.fd), 0, f, L"a report's part, packed for sending");
        }
    for (i = 0; i < N_KINDS; i++) {
        if (!put(p, s->game, L"UserData\\OnlineMods") || !put(p, p, k_kinds[i].folder) || !no_link(s->game, p) || !dir_open(&d, p, L"*"))
            continue;
        while (dir_next(&d)) {
            const WCHAR *at = wcsrchr(d.fd.cFileName, L'@');
            if (!at || at == d.fd.cFileName || !at[1] || wcsspn(at + 1, L"0123456789abcdefABCDEF") != wcslen(at + 1) || !put(r, p, d.fd.cFileName))
                continue;
            swprintf_s(title, 200, L"%.80s: %.100s", k_kinds[i].what, d.fd.cFileName);
            add_tree(s, JUNK_LEFTOVERS, s->game, r, 1, NULL, title, L"sent by another player for one online match");
        }
    }
    if (put(p, s->game, L"UserData\\cache") && is_dir(p)) halves(s, s->game, p, 0);
}

/* ---- groups 3 and 4: the port's own files */

/* release_files.txt of this version in the game folder: its paths ("a\b"), 0 between, or NULL. */
static WCHAR *release_paths(const WCHAR *game)
{
    WCHAR p[MAX_PATH], ver[32];
    char line[2 * MAX_PATH + 128];
    FILE *f = NULL;
    WCHAR *out = NULL;
    size_t used = 0, cap = 0;
    if (!put(p, game, L"release_files.txt") || _wfopen_s(&f, p, L"rb") || !f) return NULL;
    if (fgets(line, sizeof line, f) && !strncmp(line, "SvR2011 release ", 16)) {
        line[strcspn(line, "\r\n")] = 0;
        if (MultiByteToWideChar(CP_UTF8, 0, line + 16, -1, ver, 32) && !wcscmp(ver, PORT_VERSION))
            while (fgets(line, sizeof line, f)) {
                char *t = strchr(line, '\t');
                WCHAR rel[MAX_PATH], *c;
                line[strcspn(line, "\r\n")] = 0;
                if (!t || !(t = strchr(t + 1, '\t')) || !MultiByteToWideChar(CP_UTF8, 0, t + 1, -1, rel, MAX_PATH) || !rel[0]) continue;
                for (c = rel; *c; c++) if (*c == L'/') *c = L'\\';
                if (used + wcslen(rel) + 2 > cap) {
                    WCHAR *g = (WCHAR *)realloc(out, (cap = cap * 2 + 16384) * sizeof *g);
                    if (!g) { free(out); fclose(f); return NULL; }
                    out = g;
                }
                wcscpy_s(out + used, cap - used, rel);
                used += wcslen(rel) + 1;
                out[used] = 0;
            }
    }
    fclose(f);
    return out;
}

static int release_has(const Scan *s, const WCHAR *rel)
{
    const WCHAR *r;
    for (r = s->release; r && *r; r += wcslen(r) + 1)
        if (!_wcsicmp(r, rel)) return 1;
    return 0;
}

static int crc_file(const WCHAR *path, uint32_t *crc)
{
    static uint32_t t[256];
    static unsigned char b[1 << 16];
    uint32_t c = 0xFFFFFFFFu;
    size_t n, i;
    FILE *f = NULL;
    if (!t[1]) {
        uint32_t k, j, v;
        for (k = 0; k < 256; k++) {
            for (v = k, j = 0; j < 8; j++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            t[k] = v;
        }
    }
    if (_wfopen_s(&f, path, L"rb") || !f) return 0;
    while ((n = fread(b, 1, sizeof b, f)) > 0)
        for (i = 0; i < n; i++) c = t[(c ^ b[i]) & 255] ^ (c >> 8);
    i = ferror(f);
    fclose(f);
    *crc = ~c;
    return !i;
}

/* A path of the shipped list that never counts, whatever the list says. */
static int players(const WCHAR *rel)
{
    static const WCHAR *const k[] = { L"Saves\\", L"SaveBackups\\", L"UserData\\", L"Music\\", L"logs\\", L"Mods\\", L"DLC\\",
                                      L"recompdata\\", L"Custom Movies\\", L"Texture Packs\\", L"Screenshots\\", L"Sounds\\" };
    int i;
    for (i = 0; i < (int)(sizeof k / sizeof *k); i++)
        if (!_wcsnicmp(rel, k[i], wcslen(k[i]))) return 1;
    return ends(rel, L".toml") || ends(rel, L".ini") || wcsstr(rel, L"..") != NULL || rel[0] == L'\\' || wcschr(rel, L':') != NULL;
}

static void shipped(Scan *s, const WCHAR *root, const WCHAR *rel, unsigned long long size, uint32_t crc, const WCHAR *version)
{
    WCHAR p[MAX_PATH], why[200];
    WIN32_FILE_ATTRIBUTE_DATA a;
    uint32_t have;
    if (!root[0] || players(rel) || release_has(s, rel) || !put(p, root, rel)) return;
    if (!GetFileAttributesExW(p, GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        ((unsigned long long)a.nFileSizeHigh << 32 | a.nFileSizeLow) != size || !no_link(root, p)) return;
    if (!crc_file(p, &have) || have != crc) return;
    _snwprintf_s(why, 200, _TRUNCATE, L"came with version %s, no longer used", version);
    add(s, JUNK_SHIPPED, root, p, size, 0, rel, why);
}

static void shipped_rows(Scan *s, int from);
static void scan_shipped(Scan *s)
{
    const int from = s->out->n;
    int i;
    if (!s->release) return;   /* (it can't be known what this version has) */
    for (i = 0; k_shipped[i].path; i++) {
        shipped(s, s->game, k_shipped[i].path, k_shipped[i].size, k_shipped[i].crc, k_shipped[i].version);
        shipped(s, s->launcher, k_shipped[i].path, k_shipped[i].size, k_shipped[i].crc, k_shipped[i].version);
    }
    if (s->test) {   /* (tests: more lines "<path>|<size>|<crc>|<version>", as the list has them) */
        WCHAR file[MAX_PATH], line[MAX_PATH + 100], rel[MAX_PATH], ver[32];
        FILE *f = NULL;
        unsigned long long size;
        unsigned crc;
        if (GetEnvironmentVariableW(L"SVR2011_TEST_JUNK_SHIPPED", file, MAX_PATH) - 1u < MAX_PATH - 1u && !_wfopen_s(&f, file, L"r") && f) {
            while (fgetws(line, MAX_PATH + 100, f))
                if (swscanf_s(line, L"%259[^|]|%llu|%x|%31s", rel, MAX_PATH, &size, &crc, ver, 32) == 4) {
                    shipped(s, s->game, rel, size, crc, ver);
                    shipped(s, s->launcher, rel, size, crc, ver);
                }
            fclose(f);
        }
    }
    shipped_rows(s, from);
}

/* Many files of one folder: one row, one trip to the bin (up to 1.0.x shipped 2,400 loose shaders). */
#define ROW_FILES 6
static void shipped_rows(Scan *s, int from)
{
    JunkList *l = s->out;
    int i, k, n;
    for (i = from; i < l->n; i++) {
        JunkItem *it = &l->items[i];
        const WCHAR *slash = wcsrchr(it->path, L'\\');
        const size_t d = (size_t)(slash - it->path);
        WCHAR *at;
        size_t want = 1;
        if (it->files) continue;
#define SAME(o) (!(o)->files && !_wcsnicmp((o)->path, it->path, d + 1) && !wcschr((o)->path + d + 1, L'\\'))
        for (k = i, n = 0; k < l->n; k++) if (SAME(&l->items[k])) n++, want += wcslen(l->items[k].path + d + 1) + 1;
        if (n < ROW_FILES || !(at = (WCHAR *)calloc(want, sizeof *at))) continue;
        {
            JunkItem row = *it;
            WCHAR rel[MAX_PATH];
            row.size = 0;
            row.nfiles = n;
            row.files = at;
            for (k = i, n = i; k < l->n; k++) {
                const JunkItem *o = &l->items[k];
                if (SAME(o)) {
                    row.size += o->size;
                    wcscpy_s(at, want - (size_t)(at - row.files), o->path + d + 1);
                    at += wcslen(at) + 1;
                } else if (k != i) {
                    l->items[++n] = *o;   /* (the first of them makes room for the row) */
                }
            }
            row.path[d] = 0;
            wcsncpy_s(rel, MAX_PATH, it->name, _TRUNCATE);
            if ((at = wcsrchr(rel, L'\\')) != NULL) *at = 0;
            else wcscpy_s(rel, MAX_PATH, L"(the game folder)");
            _snwprintf_s(row.name, 200, _TRUNCATE, L"%s: %d files", rel, row.nfiles);
            wcscpy_s(row.why, 260, L"came with older versions, no longer used");
            l->items[i] = row;
            l->n = n + 1;
        }
#undef SAME
    }
}

static void scan_program(Scan *s, const WCHAR *root)
{
    const WCHAR *r;
    WCHAR p[MAX_PATH], n[MAX_PATH];
    int k;
    if (!root[0]) return;
    scan_downloads(s, root);
    for (r = s->release; r && *r; r += wcslen(r) + 1) {
        if (wcschr(r, L'\\')) continue;
        for (k = 0; k < 2; k++) {
            WIN32_FILE_ATTRIBUTE_DATA a;
            if (swprintf_s(n, MAX_PATH, L"%s%s", r, k ? L".new" : L".old") < 0 || !_wcsicmp(n, L"SvR2011 Updater.exe.new") || !put(p, root, n) ||
                !GetFileAttributesExW(p, GetFileExInfoStandard, &a) || (a.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            add(s, JUNK_UPDATES, root, p, (unsigned long long)a.nFileSizeHigh << 32 | a.nFileSizeLow, 0, n,
                k ? L"half of an update" : L"the program before an update");
        }
    }
}

/* ---- group 5: logs and crash reports */

typedef struct { WCHAR key[64]; unsigned long long time, size; int n, keep; } Run;   /* (one game's files, one crash's ...) */
typedef struct { Run *v; int n, cap; } Runs;

static Run *run_of(Runs *r, const WCHAR *key)
{
    int i;
    for (i = 0; i < r->n; i++) if (!_wcsicmp(r->v[i].key, key)) return &r->v[i];
    if (r->n == r->cap) {
        Run *g = (Run *)realloc(r->v, (r->cap = r->cap ? r->cap * 2 : 32) * sizeof *g);
        if (!g) { r->cap = r->n; return NULL; }
        r->v = g;
    }
    ZeroMemory(&r->v[r->n], sizeof *r->v);
    wcscpy_s(r->v[r->n].key, 64, key);
    return &r->v[r->n++];
}

enum { L_LOGS, L_MATCHBOX, L_CRASHES, L_ZIPS, L_KINDS };

/* What a file belongs to: its game's / crash's name, or 0. */
static int log_key(int kind, const WCHAR *f, WCHAR *key)
{
    const WCHAR *e = f, *dot = wcsrchr(f, L'.');
    if (!dot || wcslen(f) >= 64) return 0;
    if (kind == L_LOGS) {   /* svr2011_<n>.log, svr2011_<n>.<k>.log */
        if (_wcsnicmp(f, L"svr2011_", 8) || _wcsicmp(dot, L".log")) return 0;
        for (e = f + 8; *e >= L'0' && *e <= L'9';) e++;
        if (e == f + 8 || (e != dot && (*e != L'.' || !digits(e + 1, dot)))) return 0;
    } else if (kind == L_MATCHBOX) {
        if (_wcsnicmp(f, L"matchbox_", 9) || _wcsicmp(dot, L".txt")) return 0;
        e = dot;
    } else if (kind == L_CRASHES) {
        if (_wcsnicmp(f, L"crash_", 6) || (_wcsicmp(dot, L".dmp") && _wcsicmp(dot, L".txt"))) return 0;
        e = dot;
    } else {   /* SvR2011-report-<yyyymmdd>-<hhmmss>.zip */
        if (wcslen(f) != 34 || _wcsnicmp(f, L"SvR2011-report-", 15) || !digits(f + 15, f + 23) || f[23] != L'-' || !digits(f + 24, f + 30) ||
            _wcsicmp(dot, L".zip")) return 0;
        e = dot;
    }
    wcsncpy_s(key, 64, f, (size_t)(e - f));
    return 1;
}

/* What was newest when a report went (three before it, one after) stays. */
static void keep_for(Runs *r, unsigned long long t)
{
    unsigned long long under = t;
    int k, i;
    Run *after = NULL;
    for (k = 0; k < 3; k++) {
        Run *best = NULL;
        for (i = 0; i < r->n; i++)
            if ((k ? r->v[i].time < under : r->v[i].time <= under) && (!best || r->v[i].time > best->time)) best = &r->v[i];
        if (!best) break;
        for (i = 0; i < r->n; i++) if (r->v[i].time == best->time) r->v[i].keep = 1;
        under = best->time;
    }
    for (i = 0; i < r->n; i++)
        if (r->v[i].time > t && (!after || r->v[i].time < after->time)) after = &r->v[i];
    if (after) after->keep = 1;
}

static void scan_logs(Scan *s)
{
    static const WCHAR *const dirs[L_KINDS] = { L"logs", L"logs", L"UserData\\crashes", L"Reports" };
    static const WCHAR *const why[L_KINDS] = { L"a game's log", L"a match's record of events", L"a crash report", L"a report's zip" };
    ReportReceipt *rc = (ReportReceipt *)calloc(RECEIPTS_MAX, sizeof *rc);
    WCHAR dir[MAX_PATH], p[MAX_PATH], key[64], text[200];
    FILETIME nowf;
    unsigned long long now;
    int k, i, nrc;
    Dir d;
    if (!rc) { s->out->no_memory = 1; return; }
    nrc = receipts_load(s->game, rc, RECEIPTS_MAX);
    GetSystemTimeAsFileTime(&nowf);
    now = ft64(nowf);
    for (k = 0; k < L_KINDS; k++) {
        Runs r = { 0 };
        if (!put(dir, s->game, dirs[k]) || !no_link(s->game, dir) || !dir_open(&d, dir, L"*")) continue;
        while (dir_next(&d))
            if (!(d.fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && log_key(k, d.fd.cFileName, key)) {
                Run *g = run_of(&r, key);
                if (!g) { s->out->no_memory = 1; continue; }
                g->time = max(g->time, ft64(d.fd.ftLastWriteTime));
            }
        {
            unsigned long long newest = 0;
            for (i = 0; i < r.n; i++) newest = max(newest, r.v[i].time);
            for (i = 0; i < r.n; i++) r.v[i].keep = r.v[i].time == newest || r.v[i].time + (unsigned long long)JUNK_LOG_DAYS * 864000000000ull > now;
        }
        for (i = 0; i < nrc; i++) {
            SYSTEMTIME st, ut;
            FILETIME ft;
            int y, mo, dd, h, mi;
            if (s->done && s->done(rc[i].id)) continue;
            ZeroMemory(&st, sizeof st);
            if (sscanf_s(rc[i].date, "%d-%d-%d %d:%d", &y, &mo, &dd, &h, &mi) != 5) goto all;   /* (when it went isn't known) */
            st.wYear = (WORD)y, st.wMonth = (WORD)mo, st.wDay = (WORD)dd, st.wHour = (WORD)h, st.wMinute = (WORD)mi, st.wSecond = 59;
            if (!TzSpecificLocalTimeToSystemTime(NULL, &st, &ut) || !SystemTimeToFileTime(&ut, &ft)) goto all;
            keep_for(&r, ft64(ft));
            continue;
        all:
            { int j; for (j = 0; j < r.n; j++) r.v[j].keep = 1; }
        }
        if (!no_link(s->game, dir) || !dir_open(&d, dir, L"*")) { free(r.v); continue; }
        while (dir_next(&d))
            if (!(d.fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && log_key(k, d.fd.cFileName, key)) {
                Run *g = run_of(&r, key);
                FILETIME l;
                SYSTEMTIME st;
                if (!g || g->keep || !g->time || !put(p, dir, d.fd.cFileName)) continue;
                FileTimeToLocalFileTime(&d.fd.ftLastWriteTime, &l);
                FileTimeToSystemTime(&l, &st);
                swprintf_s(text, 200, L"%s from %04d-%02d-%02d", why[k], st.wYear, st.wMonth, st.wDay);
                add(s, JUNK_LOGS, s->game, p, fd_size(&d.fd), 0, d.fd.cFileName, text);
            }
        free(r.v);
    }
    free(rc);
}

/* ---- the scan */

static WCHAR *text_file(const WCHAR *path)   /* (UTF-8, with or without its mark) */
{
    FILE *f = NULL;
    char *b;
    WCHAR *w = NULL;
    long n;
    int k;
    if (_wfopen_s(&f, path, L"rb") || !f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n > 0 && (b = (char *)malloc((size_t)n + 1)) != NULL) {
        n = (long)fread(b, 1, (size_t)n, f);
        b[n] = 0;
        k = n >= 3 && !memcmp(b, "\xEF\xBB\xBF", 3) ? 3 : 0;
        if ((w = (WCHAR *)malloc(((size_t)n + 1) * sizeof *w)) != NULL && !MultiByteToWideChar(CP_UTF8, 0, b + k, -1, w, n + 1)) { free(w); w = NULL; }
        free(b);
    }
    fclose(f);
    return w;
}

static int by_group(const void *a, const void *b)
{
    const JunkItem *x = (const JunkItem *)a, *y = (const JunkItem *)b;
    return x->group != y->group ? x->group - y->group : _wcsicmp(x->name, y->name) ? _wcsicmp(x->name, y->name) : _wcsicmp(x->path, y->path);
}

int junk_scan(const WCHAR *game, const WCHAR *launcher, junk_report_done_fn done, JunkList *out, WCHAR *err, size_t errn)
{
    Scan s;
    WCHAR g[MAX_PATH], l[MAX_PATH] = L"", p[MAX_PATH];
    size_t n;
    ZeroMemory(out, sizeof *out);
    ZeroMemory(&s, sizeof s);
    if (!game || !game[0] || !GetFullPathNameW(game, MAX_PATH, g, NULL) || !is_dir(g)) {
        if (err) wcscpy_s(err, errn, L"There is no game folder yet.");
        return 0;
    }
    if ((n = wcslen(g)) > 3 && g[n - 1] == L'\\') g[n - 1] = 0;
    if (wcslen(g) <= 3) {   /* (a whole drive is nobody's game folder) */
        if (err) wcscpy_s(err, errn, L"The game folder is a whole drive: junk files are only looked for in a folder.");
        return 0;
    }
    if (launcher && launcher[0] && GetFullPathNameW(launcher, MAX_PATH, l, NULL)) {
        if ((n = wcslen(l)) > 3 && l[n - 1] == L'\\') l[n - 1] = 0;
        if (wcslen(l) <= 3 || !_wcsicmp(l, g)) l[0] = 0;
    }
    s.game = g;
    s.launcher = l;
    s.done = done;
    s.out = out;
    s.test = put(p, g, L".svr2011_test") && there(p);
    s.release = release_paths(g);
    if (put(p, g, L"Mods\\.bundled_state")) s.bundled = text_file(p);
    scan_mods(&s);
    scan_leftovers(&s);
    scan_shipped(&s);
    scan_program(&s, g);
    scan_program(&s, l);
    scan_logs(&s);
    free(s.release);
    free(s.bundled);
    if (out->n) qsort(out->items, out->n, sizeof *out->items, by_group);
    if (out->no_memory) {
        junk_free(out);
        if (err) wcscpy_s(err, errn, L"There wasn't enough memory to look through the folder.");
        return 0;
    }
    return 1;
}

void junk_free(JunkList *l)
{
    int i;
    for (i = 0; i < l->n; i++) free(l->items[i].files);
    free(l->items);
    ZeroMemory(l, sizeof *l);
}

/* ---- the Recycle Bin */

typedef struct { WCHAR root[MAX_PATH]; int bin; const WCHAR *why; unsigned long long cap, used, want; } Drive;

static DWORD reg_dword(HKEY root, const WCHAR *key, const WCHAR *name, DWORD none)
{
    DWORD v = none, n = sizeof v;
    return RegGetValueW(root, key, name, RRF_RT_REG_DWORD, NULL, &v, &n) == ERROR_SUCCESS ? v : none;
}

static void drive_read(Drive *d)
{
    static const WCHAR policy[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Policies\\Explorer";
    WCHAR vol[64], key[200], test[8], *a, *b;
    SHQUERYRBINFO q = { sizeof q };
    ULARGE_INTEGER total = { 0 };
    DWORD mb;
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    d->bin = 0;
    if (GetEnvironmentVariableW(L"SVR2011_TEST_JUNK_BIN", test, 8) && test[0] == L'0') { d->why = L"it has no Recycle Bin"; return; }
    if (nt && GetProcAddress(nt, "wine_get_version")) { d->why = L"there is no Recycle Bin under Wine / Proton"; return; }
    if (GetDriveTypeW(d->root) != DRIVE_FIXED) { d->why = L"it is a network or removable drive, without a Recycle Bin"; return; }
    if (reg_dword(HKEY_CURRENT_USER, policy, L"NoRecycleFiles", 0) || reg_dword(HKEY_LOCAL_MACHINE, policy, L"NoRecycleFiles", 0)) {
        d->why = L"the Recycle Bin is switched off on this PC";
        return;
    }
    if (SHQueryRecycleBinW(d->root, &q) != S_OK) { d->why = L"it has no Recycle Bin"; return; }
    d->used = (unsigned long long)q.i64Size;
    GetDiskFreeSpaceExW(d->root, NULL, &total, NULL);
    d->cap = total.QuadPart / 20;   /* (Windows' own choice, about 5% of a big drive, when none is set) */
    if (GetVolumeNameForVolumeMountPointW(d->root, vol, 64) && (a = wcschr(vol, L'{')) != NULL && (b = wcschr(a, L'}')) != NULL) {
        b[1] = 0;
        swprintf_s(key, 200, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\BitBucket\\Volume\\%s", a);
        if (reg_dword(HKEY_CURRENT_USER, key, L"NukeOnDelete", 0)) { d->why = L"its Recycle Bin is switched off"; return; }
        if ((mb = reg_dword(HKEY_CURRENT_USER, key, L"MaxCapacity", 0)) != 0) d->cap = (unsigned long long)mb << 20;
    }
    d->bin = 1;
}

/* The drives of the ticked things: what each gets, and whether its bin takes it. -> how many. */
static int drives(const JunkList *l, Drive *v, int max, int *of)
{
    int i, k, n = 0;
    for (i = 0; i < l->n; i++) {
        WCHAR root[MAX_PATH];
        if (of) of[i] = -1;
        if (!l->items[i].ticked) continue;
        if (!GetVolumePathNameW(l->items[i].path, root, MAX_PATH)) wcsncpy_s(root, MAX_PATH, l->items[i].path, 3);
        for (k = 0; k < n; k++) if (!_wcsicmp(v[k].root, root)) break;
        if (k == n) {
            if (n == max) continue;   /* (of: -1, for good) */
            ZeroMemory(&v[n], sizeof *v);
            wcscpy_s(v[n].root, MAX_PATH, root);
            drive_read(&v[n++]);
        }
        v[k].want += l->items[i].size;
        if (of) of[i] = k;
    }
    for (k = 0; k < n; k++)
        if (v[k].bin && v[k].want > v[k].cap) v[k].bin = 0, v[k].why = L"it is more than its Recycle Bin holds";
    return n;
}

void junk_plan(const JunkList *l, JunkPlan *p)
{
    Drive v[8];
    int i, k, n, *of = (int *)malloc((size_t)(l->n + 1) * sizeof *of);
    ZeroMemory(p, sizeof *p);
    if (!of) return;
    n = drives(l, v, 8, of);
    for (i = 0; i < l->n; i++) {
        if (!l->items[i].ticked) continue;
        p->n++;
        p->size += l->items[i].size;
        if (of[i] < 0 || !v[of[i]].bin) p->for_good++, p->good_size += l->items[i].size;
    }
    for (k = 0; k < n; k++) {
        if (v[k].bin) { if (v[k].want + v[k].used > v[k].cap) p->pushes_out = 1; continue; }
        if (p->why[0]) wcsncat_s(p->why, 400, L"\n", _TRUNCATE);
        wcsncat_s(p->why, 400, v[k].root, _TRUNCATE);
        wcsncat_s(p->why, 400, L": ", _TRUNCATE);
        wcsncat_s(p->why, 400, v[k].why, _TRUNCATE);
    }
    free(of);
}

/* ---- cleaning */

/* How many of a row's files are still there (one file or folder: itself). */
static int still(const JunkItem *it)
{
    const WCHAR *f;
    WCHAR p[MAX_PATH];
    int n = 0;
    if (!it->files) return there(it->path);
    for (f = it->files; *f; f += wcslen(f) + 1) n += put(p, it->path, f) && there(p);
    return n;
}

static int to_bin(const JunkItem *it, HWND wnd, int warn)
{
    const size_t cap = it->files ? (size_t)it->nfiles * MAX_PATH + 2 : MAX_PATH + 2;
    WCHAR *from = (WCHAR *)calloc(cap, sizeof *from), *at = from;   /* (each path ended by 0, one more 0 last) */
    const WCHAR *f;
    SHFILEOPSTRUCTW op;
    int ok;
    if (!from) return 0;
    if (!it->files) wcscpy_s(from, cap, it->path);
    else for (f = it->files; *f; f += wcslen(f) + 1) if (put(at, it->path, f)) at += wcslen(at) + 1;
    ZeroMemory(&op, sizeof op);
    op.hwnd = wnd;
    op.wFunc = FO_DELETE;
    op.pFrom = from;
    op.fFlags = (FILEOP_FLAGS)(FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT | (warn ? FOF_WANTNUKEWARNING : 0));
    ok = SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
    free(from);
    return ok && !still(it);
}

static int for_good(const JunkItem *it)
{
    const WCHAR *f;
    WCHAR p[MAX_PATH];
    if (!it->files) return mods_delete_tree(it->path);   /* (a file too) */
    for (f = it->files; *f; f += wcslen(f) + 1) if (put(p, it->path, f)) mods_delete_tree(p);
    return !still(it);
}

static void stayed(JunkResult *r, const WCHAR *game, const JunkItem *it, const WCHAR *why)
{
    if (!r->stayed++) {
        wcscpy_s(r->first_stayed, MAX_PATH, it->path);
        wcsncpy_s(r->first_why, 200, why, _TRUNCATE);
    }
    update_log(game, "launcher", L"junk files: stayed (%s): %s", why, it->path);
}

void junk_clean(const WCHAR *game, const WCHAR *launcher, junk_report_done_fn done, const JunkList *l, HWND wnd, int warn,
                JunkResult *r)
{
    JunkList now;
    Drive v[8];
    WCHAR err[200];
    int i, k, *of = (int *)malloc((size_t)(l->n + 1) * sizeof *of);
    ZeroMemory(r, sizeof *r);
    if (!of || !junk_scan(game, launcher, done, &now, err, 200)) { free(of); return; }
    drives(l, v, 8, of);
    for (i = 0; i < l->n; i++) {
        const JunkItem *it = &l->items[i];
        const int bin = of[i] >= 0 && v[of[i]].bin;
        int ok;
        if (!it->ticked) continue;
        for (k = 0; k < now.n; k++)   /* (the rules still name it, the same) */
            if (now.items[k].group == it->group && now.items[k].size == it->size && now.items[k].nfiles == it->nfiles && !_wcsicmp(now.items[k].path, it->path)) break;
        if (k == now.n) { stayed(r, game, it, L"it changed since the list was made"); continue; }
        ok = bin ? to_bin(it, wnd, warn) : for_good(it);
        if (!ok) { stayed(r, game, it, L"it is in use, or Windows didn't let it go"); continue; }
        r->gone++;
        r->size += it->size;
        if (it->star) r->stars++, mods_free_slot(game, it->path);
        update_log(game, "launcher", L"junk files: %s: %s (%s)", bin ? L"to the Recycle Bin" : L"deleted for good", it->path, it->why);
        if (it->group == JUNK_SHIPPED) {   /* (the release's folder, when that was its last file) */
            WCHAR p[MAX_PATH], *s;
            size_t root = wcslen(game);
            if (_wcsnicmp(it->path, game, root) || it->path[root] != L'\\') root = launcher ? wcslen(launcher) : 0;
            wcscpy_s(p, MAX_PATH, it->path);
            if (it->files) wcscat_s(p, MAX_PATH, L"\\");   /* (its path is the folder) */
            while (root && (s = wcsrchr(p, L'\\')) != NULL && (size_t)(s - p) > root) {
                *s = 0;
                if (!RemoveDirectoryW(p)) break;
            }
        }
    }
    junk_free(&now);
    free(of);
}
