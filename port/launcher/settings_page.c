/* WWE SmackDown vs. Raw 2011 PC launcher - the Settings pages' newer rows and the CONTROLS editor (settings_page.h). */
#include "settings_page.h"

#include <commctrl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* ── the rows ──────────────────────────────────────────────────────────── */

enum { R_PLAIN, R_SHADOWS, R_CPU_PRESET, R_VS_STYLE };
enum { MAX_CHOICES = 24 };

typedef struct {
    int page, row, special;
    const WCHAR *label, *help;
    const char *key;
    const WCHAR *choices;   /* "A\0B\0" (NULL: filled at start - gen_rows) */
    const char *values;     /* "true\0false\0": the file's text for each, strings quoted */
    int def;
    int numeric;            /* a number: the nearest choice is taken when the file's isn't one of them */
    /* (as it runs) */
    HWND combo;
    int n, sel, present, touched;
    const WCHAR *ch[MAX_CHOICES];
    char val[MAX_CHOICES][72];
} Row;

#define ON_OFF L"On\0Off\0"
#define TRUE_FALSE "true\0false\0"
#define LEVELS L"Auto (the match's difficulty)\0Easy\0Normal\0Hard\0Legend\0"
#define LEVEL_VALUES "-1\0" "0\0" "1\0" "2\0" "3\0"

/* (the game's rows: graphics_page.cpp - their keys, values, defaults and help) */
static Row s_rows[] = {
    { SP_DISPLAY, 4, R_PLAIN, L"Full speed",
      L"On: the game keeps its normal speed when the frame rate drops (and at 30 FPS). Off: one game step a frame, as "
      L"the Xbox 360 - the game slows down below 60 FPS.",
      "full_speed", L"On\0Off (as the Xbox 360)\0", TRUE_FALSE, 0 },
    { SP_DISPLAY, 7, R_PLAIN, L"Performance corner",
      L"Which corner of the screen the performance numbers sit in.",
      "perf_overlay_corner", L"Top left\0Top right\0Bottom left\0Bottom right\0", "0\0" "1\0" "2\0" "3\0", 0, 1 },
    { SP_DISPLAY, 8, R_PLAIN, L"Online ping",
      L"Online matches: the delay to the other players at the top right (bars: green under 150 ms, yellow under 250, "
      L"red above).",
      "show_ping", ON_OFF, TRUE_FALSE, 0 },
    { SP_DISPLAY, 9, R_PLAIN, L"Router port (UPnP)",
      L"Online: your router opens the game's port while you play (UPnP), so far-off players connect directly. Off: "
      L"never touched.",
      "p2p_port_mapping", ON_OFF, TRUE_FALSE, 0 },
    { SP_DISPLAY, 10, R_PLAIN, L"Wide screens",
      L"Screens wider than 16:9: matches fill the width (menus stay 16:9).",
      "native_widescreen", L"Full width\0" L"16:9\0", TRUE_FALSE, 0 },

    { SP_ADVANCED, 0, R_SHADOWS, L"Shadow quality",
      L"The real-time shadows, on the wrestlers and around them. Low / Med: a smaller shadow map, softer and faster "
      L"than High. Off: none, fastest.",
      "native_shadows", L"Off\0Low\0Med\0High\0", NULL, 3 },
    { SP_ADVANCED, 1, R_PLAIN, L"Effect detail",
      L"High: shadows, reflections and glow at the render resolution. Normal: at the Xbox 360's size, faster.",
      "native_scale_effects", L"High\0Normal\0", TRUE_FALSE, 0 },
    { SP_ADVANCED, 2, R_PLAIN, L"Depth of field",
      L"Wide shots blur what is out of focus. Off: the whole ring stays sharp.",
      "depth_of_field", ON_OFF, TRUE_FALSE, 0 },
    { SP_ADVANCED, 3, R_PLAIN, L"Motion blur", L"Blur and trails on fast moves and replays.",
      "motion_blur", ON_OFF, TRUE_FALSE, 0 },
    { SP_ADVANCED, 4, R_PLAIN, L"Soft filter",
      L"The game's 720p smoothing filter: blurs wide shots at higher resolutions.",
      "soft_filter", L"On (Xbox 360)\0Off\0", TRUE_FALSE, 1 },
    { SP_ADVANCED, 5, R_PLAIN, L"Ring mat",
      L"Smooth: the game's ring mats without the rows of light patches in their art. Original: as on the Xbox 360. "
      L"From the next arena that loads.",
      "native_mat_fix", L"Smooth\0Original\0", TRUE_FALSE, 0 },
    { SP_ADVANCED, 6, R_VS_STYLE, L"VS screen style",
      L"The match set-up screen's look: SvR 2011's, or an older game's made by the Mod Maker from your disc (From "
      L"another game). From the next start of the game.",
      "vs_style", NULL, NULL, 0 },
    { SP_ADVANCED, 7, R_PLAIN, L"Entrance frame rate",
      L"Entrances and cutscenes at 60 fps, or 30 as on the Xbox 360 (half the work).",
      "unlock_30fps", L"60 FPS\0" L"30 FPS (original)\0", TRUE_FALSE, 0 },

    { SP_GAMEPLAY, 2, R_PLAIN, L"Replays",
      L"Instant replays after finishers and the highlights at the end of a match.",
      "replays", ON_OFF, TRUE_FALSE, 0 },
    { SP_GAMEPLAY, 3, R_PLAIN, L"CAW limits",
      L"Off: Create a Superstar with no points budget, stack any parts (they may clip). Stock: the game's own points "
      L"budget and part counts.",
      "caw_no_limits", L"Off (no limits)\0Stock\0", TRUE_FALSE, 0 },
    { SP_GAMEPLAY, 7, R_PLAIN, L"Backstage: normal moves and pins",
      L"On: in backstage matches superstars use their own move-sets, and a pin wins, not a K.O. Offline matches only, "
      L"not in story matches.",
      "backstage_normal", ON_OFF, TRUE_FALSE, 1 },

    { SP_CPU, 0, R_CPU_PRESET, L"Preset",
      L"Auto: the CPU as the Difficulty you pick in the game. Legend+: harder than Legend - every row below at its "
      L"hard end. Online the host's settings count.",
      NULL, L"Auto\0Legend+\0Custom\0", NULL, 0 },
    { SP_CPU, 1, R_PLAIN, L"CPU reversal chance",
      L"How often the CPU takes a chance to reverse. Auto: the difficulty's (Easy 30%, Normal 55%, Hard 80%, Legend "
      L"100%). Over 100%: more than Legend.",
      "cpu_reversal_chance", NULL, NULL, 0, 1 },
    { SP_CPU, 2, R_PLAIN, L"CPU reversal rates",
      L"The game's A.I. Reversal Balancing sliders for every kind of move (its default 50, most 100). Auto: your own "
      L"settings there.",
      "cpu_reversal_rates", NULL, NULL, 0, 1 },
    { SP_CPU, 3, R_PLAIN, L"Damage",
      L"Damage as on that difficulty (Easy less, Legend more). Auto: the match's difficulty.",
      "cpu_damage_level", LEVELS, LEVEL_VALUES, 0, 1 },
    { SP_CPU, 4, R_PLAIN, L"Pin kick-out",
      L"The pin kick-out as on that difficulty (Legend: the shortest window). Auto: the match's difficulty.",
      "cpu_pin_level", LEVELS, LEVEL_VALUES, 0, 1 },
    { SP_CPU, 5, R_PLAIN, L"Momentum",
      L"Momentum and stamina rates as on that difficulty. Auto: the match's difficulty.",
      "cpu_momentum_level", LEVELS, LEVEL_VALUES, 0, 1 },
    { SP_CPU, 7, R_PLAIN, L"Title belt at ringside",
      L"On: in a title match the title belt lies by the ringside bell - pick it up and use it as a weapon. Offline "
      L"matches only.",
      "title_belt_weapon", ON_OFF, TRUE_FALSE, 0 },

    { SP_CONTROLS, 2, R_PLAIN, L"Keyboard and mouse",
      L"On: the keyboard (and the mouse's buttons) play as player 1's controller, with the keys below. Off: only "
      L"controllers play.",
      "mnk_mode", ON_OFF, TRUE_FALSE, 0 },
    { SP_CONTROLS, 3, R_PLAIN, L"Mouse look",
      L"On: the mouse moves the right stick, and the game's window holds the cursor.",
      "mnk_mouse", ON_OFF, TRUE_FALSE, 1 },
    { SP_CONTROLS, 4, R_PLAIN, L"Mouse speed", L"How fast the mouse moves the right stick (1.00: normal).",
      "mnk_sensitivity", NULL, NULL, 3, 1 },
};
#define N_ROWS ((int)(sizeof s_rows / sizeof s_rows[0]))

static HWND s_wnd;
static int s_base, s_tabs[SP_PAGES];
static void (*s_changed)(void);
static void (*s_note)(const WCHAR *);
static WCHAR s_game[MAX_PATH];
static WCHAR s_gen[96][40];   /* (the made-up choices' text) */
static int s_ngen;
static WCHAR s_vs_names[MAX_CHOICES][48];
static int s_shadows_on;      /* (reading: native_shadows, native_shadow_size) */
static double s_shadow_size;

static Row *row_of(const char *key)
{
    int i;
    for (i = 0; i < N_ROWS; i++)
        if (s_rows[i].key && !strcmp(s_rows[i].key, key)) return &s_rows[i];
    return NULL;
}

static void add_choice(Row *r, const WCHAR *text, const char *value)
{
    if (r->n >= MAX_CHOICES) return;
    r->ch[r->n] = text;
    strcpy_s(r->val[r->n], sizeof r->val[0], value);
    r->n++;
}

static const WCHAR *gen(const WCHAR *fmt, double v)
{
    WCHAR *t = s_gen[s_ngen < 95 ? s_ngen++ : 95];
    swprintf_s(t, 40, fmt, v);
    return t;
}

/* The choices of each row: its lists, or made here (the CPU's numbers, the mouse speeds). */
static void gen_rows(void)
{
    int i, k;
    for (i = 0; i < N_ROWS; i++) {
        Row *r = &s_rows[i];
        const WCHAR *c = r->choices;
        const char *v = r->values;
        r->n = 0;
        for (; c && *c; c += wcslen(c) + 1) {
            add_choice(r, c, v && *v ? v : "");
            if (v && *v) v += strlen(v) + 1;
        }
        if (r->key && !strcmp(r->key, "cpu_reversal_chance")) {   /* (AUTO, 0-200 % in 10s) */
            char n[8];
            add_choice(r, L"Auto (the difficulty's)", "-1");
            for (k = 0; k <= 200; k += 10) sprintf_s(n, 8, "%d", k), add_choice(r, gen(L"%.0f%%", k), n);
        } else if (r->key && !strcmp(r->key, "cpu_reversal_rates")) {   /* (AUTO, 0-10: shown x 10) */
            char n[8];
            add_choice(r, L"Auto (your own sliders)", "-1");
            for (k = 0; k <= 10; k++) sprintf_s(n, 8, "%d", k), add_choice(r, gen(L"%.0f", k * 10), n);
        } else if (r->key && !strcmp(r->key, "mnk_sensitivity")) {   /* (0.25 - 4.00, the game's steps) */
            char n[16];
            for (k = 1; k <= 16; k++) sprintf_s(n, 16, "%f", k * 0.25), add_choice(r, gen(L"%.2f", k * 0.25), n);
        }
    }
}

static void fill(Row *r)
{
    int k;
    if (!r->combo) return;
    SendMessageW(r->combo, CB_RESETCONTENT, 0, 0);
    for (k = 0; k < r->n; k++) SendMessageW(r->combo, CB_ADDSTRING, 0, (LPARAM)r->ch[k]);
    SendMessageW(r->combo, CB_SETCURSEL, (WPARAM)r->sel, 0);
}

/* VS SCREEN STYLE: SvR 2011's, then the installed styles (<game>\Mods\VsStyles\<folder>: vs.pac, manifest.txt with
   type=VsStyle and its name - vs_styles.cpp), sorted as the game lists them. */
static int vs_cmp(const void *a, const void *b) { return _wcsicmp((const WCHAR *)a, (const WCHAR *)b); }
static void vs_styles(Row *r)
{
    WCHAR pat[MAX_PATH], folders[MAX_CHOICES][64];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    int n = 0, i;
    r->n = 0;
    add_choice(r, L"SvR 2011", "\"\"");
    if (!s_game[0]) return;
    swprintf_s(pat, MAX_PATH, L"%s\\Mods\\VsStyles\\*", s_game);
    if ((h = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE) return;
    do {
        WCHAR p[MAX_PATH];
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.' || n >= MAX_CHOICES - 2 ||
            wcslen(fd.cFileName) > 60)
            continue;
        swprintf_s(p, MAX_PATH, L"%s\\Mods\\VsStyles\\%s\\vs.pac", s_game, fd.cFileName);
        if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) continue;
        swprintf_s(p, MAX_PATH, L"%s\\Mods\\VsStyles\\%s\\disabled", s_game, fd.cFileName);
        if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) continue;
        wcscpy_s(folders[n++], 64, fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    qsort(folders, (size_t)n, sizeof folders[0], vs_cmp);
    for (i = 0; i < n; i++) {
        WCHAR p[MAX_PATH], line[200];
        char v[72], u[64];
        FILE *f;
        wcscpy_s(s_vs_names[i], 48, folders[i]);
        swprintf_s(p, MAX_PATH, L"%s\\Mods\\VsStyles\\%s\\manifest.txt", s_game, folders[i]);
        if (!_wfopen_s(&f, p, L"r, ccs=UTF-8") && f) {
            while (fgetws(line, 200, f))
                if (!wcsncmp(line, L"name=", 5)) {
                    size_t k = wcslen(line);
                    while (k && (line[k - 1] == L'\n' || line[k - 1] == L'\r')) line[--k] = 0;
                    if (line[5]) wcsncpy_s(s_vs_names[i], 48, line + 5, _TRUNCATE);
                }
            fclose(f);
        }
        WideCharToMultiByte(CP_UTF8, 0, folders[i], -1, u, sizeof u, NULL, NULL);
        sprintf_s(v, sizeof v, "\"%s\"", u);
        add_choice(r, s_vs_names[i], v);
    }
}

/* The file's text of a choice without its quotes. */
static void bare(const char *v, char *out, size_t n)
{
    size_t len = strlen(v);
    if (len >= 2 && v[0] == '"' && v[len - 1] == '"') v++, len -= 2;
    if (len >= n) len = n - 1;
    memcpy(out, v, len);
    out[len] = 0;
}

/* The choice a value of the file is (-1: none of them). */
static int choice_of(const Row *r, const char *val)
{
    int k, best = -1;
    char b[72];
    for (k = 0; k < r->n; k++) {
        bare(r->val[k], b, sizeof b);
        if (!_stricmp(b, val)) return k;
    }
    if (r->numeric && (val[0] == '-' || (val[0] >= '0' && val[0] <= '9'))) {
        const double want = atof(val);
        for (k = 0; k < r->n; k++)
            if (best < 0 || fabs(atof(r->val[k]) - want) < fabs(atof(r->val[best]) - want)) best = k;
    }
    return best;
}

/* The CPU preset the five rows make: 0 AUTO, 1 LEGEND+ (200 %, 10, LEGEND x 3), 2 CUSTOM. */
static void cpu_preset_show(void)
{
    Row *p = NULL, *c[5];
    static const char *const keys[5] = { "cpu_reversal_chance", "cpu_reversal_rates", "cpu_damage_level",
                                         "cpu_pin_level", "cpu_momentum_level" };
    int i, autos = 1, top = 1;
    for (i = 0; i < N_ROWS; i++)
        if (s_rows[i].special == R_CPU_PRESET) p = &s_rows[i];
    for (i = 0; i < 5; i++) {
        c[i] = row_of(keys[i]);
        if (!c[i]) return;
        if (c[i]->sel != 0) autos = 0;
        if (c[i]->sel != c[i]->n - 1) top = 0;
    }
    if (!p) return;
    p->sel = autos ? 0 : top ? 1 : 2;
    if (p->combo) SendMessageW(p->combo, CB_SETCURSEL, (WPARAM)p->sel, 0);
}

static void cpu_preset_apply(int preset)
{
    static const char *const keys[5] = { "cpu_reversal_chance", "cpu_reversal_rates", "cpu_damage_level",
                                         "cpu_pin_level", "cpu_momentum_level" };
    int i;
    for (i = 0; i < 5 && preset < 2; i++) {
        Row *r = row_of(keys[i]);
        if (!r) continue;
        r->sel = preset ? r->n - 1 : 0;
        r->touched = 1;
        if (r->combo) SendMessageW(r->combo, CB_SETCURSEL, (WPARAM)r->sel, 0);
    }
    cpu_preset_show();
}

/* ── CONTROLS: the keys, the mouse's buttons, the controllers' layouts ─── */

typedef struct { const char *key; const WCHAR *input, *action; const char *keys; } Binding;
/* (graphics_page.cpp kBindings: the SDK keyboard driver's settings and defaults) */
static const Binding k_binds[] = {
    { "keybind_a", L"A", L"Action", "Semicolon,Space" },
    { "keybind_b", L"B", L"Irish whip / pin", "Quote,Backspace" },
    { "keybind_x", L"X", L"Strike", "L" },
    { "keybind_y", L"Y", L"Finisher / signature", "P" },
    { "keybind_left_shoulder", L"LB", L"Run", "1" },
    { "keybind_right_shoulder", L"RB", L"Turn", "3" },
    { "keybind_left_trigger", L"LT", L"Drag", "Q,I" },
    { "keybind_right_trigger", L"RT", L"Reverse", "E,O" },
    { "keybind_lstick_up", L"Left stick up", L"Move", "W" },
    { "keybind_lstick_down", L"Left stick down", L"Move", "S" },
    { "keybind_lstick_left", L"Left stick left", L"Move", "A" },
    { "keybind_lstick_right", L"Left stick right", L"Move", "D" },
    { "keybind_lstick_press", L"L3", L"Target", "F" },
    { "keybind_rstick_up", L"Right stick up", L"Grapple", "Up" },
    { "keybind_rstick_down", L"Right stick down", L"Grapple", "Down" },
    { "keybind_rstick_left", L"Right stick left", L"Grapple", "Left" },
    { "keybind_rstick_right", L"Right stick right", L"Grapple", "Right" },
    { "keybind_rstick_press", L"R3", L"Submit", "K" },
    { "keybind_dpad_up", L"D-pad up", L"Taunt", "Shift+Up" },
    { "keybind_dpad_down", L"D-pad down", L"Taunt", "Shift+Down" },
    { "keybind_dpad_left", L"D-pad left", L"Taunt", "Shift+Left" },
    { "keybind_dpad_right", L"D-pad right", L"Taunt", "Shift+Right" },
    { "keybind_start", L"Start", L"Pause", "X,Return" },
    { "keybind_back", L"Back", L"Back", "Z,Tab" },
};
#define N_BINDS ((int)(sizeof k_binds / sizeof k_binds[0]))
/* (pad_map.cpp kInputs: a layout's tokens) */
typedef struct { const char *token; const WCHAR *label, *action; } PadIn;
static const PadIn k_pad[16] = {
    { "a", L"A", L"Action" }, { "b", L"B", L"Irish whip / pin" }, { "x", L"X", L"Strike" },
    { "y", L"Y", L"Finisher / signature" }, { "lb", L"LB", L"Run" }, { "rb", L"RB", L"Turn" },
    { "lt", L"LT", L"Drag" }, { "rt", L"RT", L"Reverse" }, { "l3", L"L3", L"Target" }, { "r3", L"R3", L"Submit" },
    { "up", L"D-pad up", L"Taunt" }, { "down", L"D-pad down", L"Taunt" }, { "left", L"D-pad left", L"Taunt" },
    { "right", L"D-pad right", L"Taunt" }, { "start", L"Start", L"Pause" }, { "back", L"Back", L"Back" },
};
#define PAD_STANDARD 0xFEDCBA9876543210ull
enum { DEV_KEYS, DEV_MOUSE, DEV_PAD1, DEV_COUNT = DEV_PAD1 + 4 };
enum { C_DEVICE = 40, C_LIST, C_CHANGE, C_ADD, C_CLEAR, C_DEFAULT, C_RESET, C_LABEL };   /* (ids from s_base) */

static char s_bind[32][SP_VAL - 8];
static int s_bind_present[32], s_bind_touched[32];
static unsigned long long s_layout[4];
static int s_pad_present[4], s_pad_touched[4];
static HWND s_device, s_list, s_btn[5];
static int s_capture = -1, s_capture_add, s_capture_mod;   /* (waiting for a key: the binding; a modifier held) */

static int is_mouse(const char *k) { return !strcmp(k, "LMB") || !strcmp(k, "RMB") || !strcmp(k, "MMB"); }

static int split(const char *keys, char out[16][40])
{
    int n = 0;
    const char *a = keys;
    while (*a && n < 16) {
        const char *b = strchr(a, ',');
        size_t len = b ? (size_t)(b - a) : strlen(a);
        while (len && *a == ' ') a++, len--;
        while (len && a[len - 1] == ' ') len--;
        if (len && len < 40) memcpy(out[n], a, len), out[n][len] = 0, n++;
        if (!b) break;
        a = b + 1;
    }
    return n;
}

static void join(char k[16][40], int n, char *out, size_t size)
{
    int i;
    out[0] = 0;
    for (i = 0; i < n; i++) {
        if (out[0]) strcat_s(out, size, ",");
        strcat_s(out, size, k[i]);
    }
}

static void set_bind(int i, const char *keys)
{
    if (strcmp(s_bind[i], keys)) {
        strcpy_s(s_bind[i], sizeof s_bind[0], keys);
        s_bind_touched[i] = 1;
        if (s_changed) s_changed();
    }
}

/* The inputs the game's menus need: they always keep a keyboard key (graphics_page.cpp NeedsKey). */
static int needs_key(int i)
{
    const char *c = k_binds[i].key;
    return !strcmp(c, "keybind_a") || !strcmp(c, "keybind_b") || !strcmp(c, "keybind_start") ||
           !strncmp(c, "keybind_lstick_u", 16) || !strncmp(c, "keybind_lstick_d", 16) ||
           !strcmp(c, "keybind_lstick_left") || !strcmp(c, "keybind_lstick_right");
}

static int device_count(int i, int mouse)
{
    char k[16][40];
    int n = split(s_bind[i], k), j, c = 0;
    for (j = 0; j < n; j++) c += is_mouse(k[j]) == mouse;
    return c;
}

/* A binding's keyboard part or mouse part only. */
static void device_part(int i, int mouse, char *out, size_t size)
{
    char k[16][40], keep[16][40];
    int n = split(s_bind[i], k), j, m = 0;
    for (j = 0; j < n; j++)
        if (is_mouse(k[j]) == mouse) strcpy_s(keep[m++], 40, k[j]);
    join(keep, m, out, size);
}

static void note_f(const WCHAR *fmt, const WCHAR *a, const WCHAR *b, const WCHAR *c)
{
    WCHAR t[260];
    swprintf_s(t, 260, fmt, a, b, c);
    if (s_note) s_note(t);
}

/* A key (or a mouse button) given to a binding: taken from the one that had it; `add`: beside its other keys of
   that device, else in their place (graphics_page.cpp AssignKey). 0: not changed (the only key of a menu input). */
static int assign_key(int binding, const char *name, int add)
{
    const int mouse = is_mouse(name);
    char k[16][40], keep[16][40], out[SP_VAL - 8];
    WCHAR wname[48];
    int i, j, n, m;
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wname, 48);
    for (i = 0; i < N_BINDS; i++) {
        int has = 0;
        if (i == binding) continue;
        n = split(s_bind[i], k);
        for (j = 0; j < n; j++) has |= !strcmp(k[j], name);
        if (has && !mouse && needs_key(i) && device_count(i, 0) == 1) {
            note_f(L"%s is the only key for %s - not changed (the menus need it).", wname, k_binds[i].input, L"");
            return 0;
        }
    }
    for (i = 0; i < N_BINDS; i++) {
        if (i == binding) continue;
        n = split(s_bind[i], k);
        for (j = 0, m = 0; j < n; j++)
            if (strcmp(k[j], name)) strcpy_s(keep[m++], 40, k[j]);
        if (m != n) {
            join(keep, m, out, sizeof out);
            set_bind(i, out);
            note_f(L"%s moved from %s to %s.", wname, k_binds[i].input, k_binds[binding].input);
        }
    }
    n = split(s_bind[binding], k);
    for (j = 0, m = 0; j < n; j++)
        if ((add || is_mouse(k[j]) != mouse) && strcmp(k[j], name)) strcpy_s(keep[m++], 40, k[j]);
    if (m < 16) strcpy_s(keep[m++], 40, name);
    join(keep, m, out, sizeof out);
    set_bind(binding, out);
    return 1;
}

static void clear_bind(int i, int mouse)
{
    char out[SP_VAL - 8];
    if (!mouse && needs_key(i)) {
        note_f(L"%s must keep a key: the menus need it.", k_binds[i].input, L"", L"");
        return;
    }
    device_part(i, !mouse, out, sizeof out);
    set_bind(i, out);
}

/* This input's default keys (its mouse buttons as they are); the mouse: none. */
static void default_bind(int i, int mouse)
{
    char k[16][40], out[SP_VAL - 8];
    int n, j;
    if (mouse) {
        device_part(i, 0, out, sizeof out);
        set_bind(i, out);
        return;
    }
    n = split(k_binds[i].keys, k);
    for (j = 0; j < n; j++) assign_key(i, k[j], j > 0);
}

static int pad_physical(unsigned long long layout, int input) { return (int)((layout >> (input * 4)) & 0xF); }

/* The game input on a physical button: whichever was there takes the input's old one (pad_map.cpp PadMapAssign). */
static void pad_assign(unsigned long long *layout, int input, int physical)
{
    const int old = pad_physical(*layout, input);
    int other = -1, i;
    if (old == physical) return;
    for (i = 0; i < 16; i++)
        if (pad_physical(*layout, i) == physical) other = i;
    *layout = (*layout & ~(0xFull << (input * 4))) | ((unsigned long long)physical << (input * 4));
    if (other >= 0) *layout = (*layout & ~(0xFull << (other * 4))) | ((unsigned long long)old << (other * 4));
}

static int pad_token(const char *t)
{
    int i;
    for (i = 0; i < 16; i++)
        if (!_stricmp(k_pad[i].token, t)) return i;
    return -1;
}

/* "a=x,x=a" -> a layout (not a whole permutation: the standard one). */
static unsigned long long pad_parse(const char *text)
{
    char k[16][40];
    unsigned long long l = PAD_STANDARD;
    int n = split(text, k), i, seen = 0;
    for (i = 0; i < n; i++) {
        char *eq = strchr(k[i], '=');
        int a, b;
        if (!eq) return PAD_STANDARD;
        *eq = 0;
        a = pad_token(k[i]), b = pad_token(eq + 1);
        if (a < 0 || b < 0) return PAD_STANDARD;
        l = (l & ~(0xFull << (a * 4))) | ((unsigned long long)b << (a * 4));
    }
    for (i = 0; i < 16; i++) seen |= 1 << pad_physical(l, i);
    return seen == 0xFFFF ? l : PAD_STANDARD;
}

static void pad_text(unsigned long long l, char *out, size_t size)
{
    int i;
    out[0] = 0;
    for (i = 0; i < 16; i++) {
        const int p = pad_physical(l, i);
        if (p == i) continue;
        if (out[0]) strcat_s(out, size, ",");
        strcat_s(out, size, k_pad[i].token);
        strcat_s(out, size, "=");
        strcat_s(out, size, k_pad[p].token);
    }
}

static int device(void) { return s_device ? (int)SendMessageW(s_device, CB_GETCURSEL, 0, 0) : 0; }

/* "Semicolon,Space" -> "Semicolon, Space"; none: "None". */
static void show_keys(const char *keys, WCHAR *out, int n)
{
    char t[SP_VAL];
    size_t o = 0;
    const char *s;
    for (s = keys; *s && o + 3 < sizeof t; s++) {
        t[o++] = *s;
        if (*s == ',') t[o++] = ' ';
    }
    t[o] = 0;
    if (!t[0]) strcpy_s(t, sizeof t, "None");
    MultiByteToWideChar(CP_UTF8, 0, t, -1, out, n);
}

static void list_set(int item, int col, const WCHAR *text)
{
    LVITEMW it;
    ZeroMemory(&it, sizeof it);
    it.mask = LVIF_TEXT;
    it.iItem = item;
    it.iSubItem = col;
    it.pszText = (WCHAR *)text;
    if (col == 0 && item >= ListView_GetItemCount(s_list)) ListView_InsertItem(s_list, &it);
    else ListView_SetItem(s_list, &it);
}

/* The list of the device picked: its inputs, what they do, their keys / button. */
static void list_show(void)
{
    const int dev = device(), n = dev >= DEV_PAD1 ? 16 : N_BINDS, sel = s_list ? ListView_GetNextItem(s_list, -1, LVNI_SELECTED) : -1;
    int i;
    if (!s_list) return;
    SendMessageW(s_list, WM_SETREDRAW, FALSE, 0);
    while (ListView_GetItemCount(s_list) > n) ListView_DeleteItem(s_list, n);
    for (i = 0; i < n; i++) {
        WCHAR t[SP_VAL];
        if (dev >= DEV_PAD1) {
            const int p = pad_physical(s_layout[dev - DEV_PAD1], i);
            list_set(i, 0, k_pad[i].label);
            list_set(i, 1, k_pad[i].action);
            if (p == i) wcscpy_s(t, SP_VAL, k_pad[p].label);
            else swprintf_s(t, SP_VAL, L"%s  (changed)", k_pad[p].label);
            list_set(i, 2, t);
        } else {
            char part[SP_VAL - 8];
            device_part(i, dev == DEV_MOUSE, part, sizeof part);
            list_set(i, 0, k_binds[i].input);
            list_set(i, 1, k_binds[i].action);
            if (s_capture == i)
                wcscpy_s(t, SP_VAL, s_capture_add ? L"Press a key to add\x2026  (Esc: cancel)" : L"Press a key\x2026  (Esc: cancel)");
            else
                show_keys(part, t, SP_VAL);
            list_set(i, 2, t);
        }
    }
    SendMessageW(s_list, WM_SETREDRAW, TRUE, 0);
    if (sel >= 0 && sel < n) ListView_SetItemState(s_list, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    InvalidateRect(s_list, NULL, TRUE);
    /* (a controller: its buttons swap - nothing to add or clear) */
    EnableWindow(s_btn[1], dev < DEV_PAD1);
    EnableWindow(s_btn[2], dev < DEV_PAD1);
}

static void capture_end(void)
{
    s_capture = -1;
    s_capture_mod = 0;
    list_show();
}

/* A key's name as the SDK's keyboard driver reads it (graphics_page.cpp KeyNames); NULL: not one it knows. */
static const char *key_name(UINT vk)
{
    static char one[12];
    static const struct { UINT vk; const char *name; } k[] = {
        { VK_UP, "Up" }, { VK_DOWN, "Down" }, { VK_LEFT, "Left" }, { VK_RIGHT, "Right" }, { VK_SPACE, "Space" },
        { VK_RETURN, "Return" }, { VK_TAB, "Tab" }, { VK_BACK, "Backspace" }, { VK_INSERT, "Insert" },
        { VK_HOME, "Home" }, { VK_END, "End" }, { VK_PRIOR, "PageUp" }, { VK_NEXT, "PageDown" },
        { VK_OEM_7, "Quote" }, { VK_OEM_1, "Semicolon" }, { VK_OEM_COMMA, "Comma" }, { VK_OEM_PERIOD, "Period" },
        { VK_OEM_2, "Slash" }, { VK_OEM_5, "Backslash" }, { VK_OEM_4, "LBracket" }, { VK_OEM_6, "RBracket" },
        { VK_OEM_MINUS, "Minus" }, { VK_OEM_PLUS, "Plus" }, { VK_OEM_3, "Backtick" }, { VK_ADD, "NumpadPlus" },
        { VK_SUBTRACT, "NumpadMinus" }, { VK_MULTIPLY, "NumpadStar" }, { VK_DIVIDE, "NumpadSlash" },
        { VK_CAPITAL, "CapsLock" } };
    size_t i;
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) { one[0] = (char)vk; one[1] = 0; return one; }
    if (vk >= VK_F1 && vk <= VK_F12) { sprintf_s(one, sizeof one, "F%u", vk - VK_F1 + 1); return one; }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) { sprintf_s(one, sizeof one, "Numpad%u", vk - VK_NUMPAD0); return one; }
    for (i = 0; i < sizeof k / sizeof k[0]; i++)
        if (k[i].vk == vk) return k[i].name;
    return NULL;
}

static int mod_of(UINT vk)
{
    return vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ? 1 : vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ? 2
           : vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ? 3 : 0;
}

/* Waiting for a key (the list has the keyboard): Shift / Ctrl / Alt + a key is a combination, tapped alone that
   key; Esc cancels. held: 1 Shift, 2 Ctrl, 4 Alt down. 1: the key was taken. */
static int capture_key(UINT msg, UINT vk, int held)
{
    static const char *const mods[4] = { "", "Shift", "Ctrl", "Alt" };
    const int down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN, binding = s_capture;
    if (s_capture < 0) return 0;
    if (down && vk == VK_ESCAPE) { capture_end(); return 1; }
    if (mod_of(vk)) {
        if (down) s_capture_mod = mod_of(vk);
        else if (s_capture_mod == mod_of(vk)) {   /* (tapped alone) */
            const int add = s_capture_add;
            capture_end();
            assign_key(binding, mods[mod_of(vk)], add);
            list_show();
        }
        return 1;
    }
    if (down) {
        const char *name = key_name(vk);
        char full[40] = "";
        const int add = s_capture_add;
        if (!name) return 1;   /* (not a key the game reads: still waiting) */
        if (held & 2) strcat_s(full, sizeof full, "Ctrl+");
        if (held & 4) strcat_s(full, sizeof full, "Alt+");
        if (held & 1) strcat_s(full, sizeof full, "Shift+");
        strcat_s(full, sizeof full, name);
        capture_end();
        assign_key(binding, full, add);
        list_show();
    }
    return 1;
}

static LRESULT CALLBACK list_keys(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref)
{
    (void)id; (void)ref;
    if (s_capture >= 0) {
        if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
        if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN || m == WM_KEYUP || m == WM_SYSKEYUP) {
            capture_key(m, (UINT)wp, (GetKeyState(VK_SHIFT) < 0 ? 1 : 0) | (GetKeyState(VK_CONTROL) < 0 ? 2 : 0) |
                                     (GetKeyState(VK_MENU) < 0 ? 4 : 0));
            return 0;
        }
        if (m == WM_CHAR || m == WM_SYSCHAR) return 0;
        if (m == WM_KILLFOCUS) capture_end();
    }
    return DefSubclassProc(h, m, wp, lp);
}

static int selected(void)
{
    const int i = s_list ? ListView_GetNextItem(s_list, -1, LVNI_SELECTED) : -1;
    if (i < 0 && s_note) s_note(L"Pick an input in the list first.");
    return i;
}

/* Change / Add on a mouse or controller row: its choices in a menu at the button. -> the choice, -1 none. */
static int pick_menu(HWND at, const WCHAR *const *names, int n)
{
    HMENU m = CreatePopupMenu();
    RECT r;
    int i, got;
    for (i = 0; i < n; i++) AppendMenuW(m, MF_STRING, (UINT_PTR)(i + 1), names[i]);
    GetWindowRect(at, &r);
    got = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_BOTTOMALIGN, r.left, r.top, 0, s_wnd, NULL);
    DestroyMenu(m);
    return got - 1;
}

static void reset_device(int dev)
{
    int i;
    if (dev >= DEV_PAD1) {
        if (s_layout[dev - DEV_PAD1] != PAD_STANDARD) {
            s_layout[dev - DEV_PAD1] = PAD_STANDARD;
            s_pad_touched[dev - DEV_PAD1] = 1;
            if (s_changed) s_changed();
        }
        return;
    }
    for (i = 0; i < N_BINDS; i++) {   /* (the device's own part goes back; the other's stays) */
        char keep[SP_VAL - 8], out[SP_VAL - 8];
        device_part(i, dev != DEV_MOUSE, keep, sizeof keep);
        if (dev == DEV_MOUSE) {
            set_bind(i, keep);
        } else {
            strcpy_s(out, sizeof out, k_binds[i].keys);
            if (keep[0]) strcat_s(out, sizeof out, ","), strcat_s(out, sizeof out, keep);
            set_bind(i, out);
        }
    }
    if (dev == DEV_MOUSE) {   /* (the game's reset: no mouse look, the normal speed) */
        Row *look = row_of("mnk_mouse"), *speed = row_of("mnk_sensitivity");
        if (look) look->sel = 1, look->touched = 1, fill(look);
        if (speed) speed->sel = 3, speed->touched = 1, fill(speed);
        if (s_changed) s_changed();
    }
}

static void controls_button(int which)
{
    static const WCHAR *const mouse_names[3] = { L"Left button", L"Right button", L"Middle button" };
    static const char *const mouse_keys[3] = { "LMB", "RMB", "MMB" };
    const int dev = device();
    int i;
    if (which == 4) {   /* Reset all */
        reset_device(dev);
        if (s_note)
            s_note(dev >= DEV_PAD1 ? L"That player's standard buttons." : dev == DEV_MOUSE ? L"The mouse: no buttons, no mouse look."
                                                                                           : L"The keyboard: the default keys.");
        list_show();
        return;
    }
    if ((i = selected()) < 0) return;
    if (dev >= DEV_PAD1) {
        unsigned long long *l = &s_layout[dev - DEV_PAD1], was = *l;
        if (which == 0) {
            const WCHAR *names[16];
            int k, p;
            for (k = 0; k < 16; k++) names[k] = k_pad[k].label;
            if ((p = pick_menu(s_btn[0], names, 16)) >= 0) pad_assign(l, i, p);
        } else if (which == 3) {
            pad_assign(l, i, i);
        }
        if (*l != was) {
            s_pad_touched[dev - DEV_PAD1] = 1;
            if (s_changed) s_changed();
        }
    } else if (dev == DEV_MOUSE) {
        if (which <= 1) {
            const int p = pick_menu(s_btn[which], mouse_names, 3);
            if (p >= 0) assign_key(i, mouse_keys[p], which == 1);
        } else {
            clear_bind(i, 1);   /* (Clear, Default: no button) */
        }
    } else {
        if (which <= 1) {
            s_capture = i, s_capture_add = which == 1, s_capture_mod = 0;
            SetFocus(s_list);
        } else if (which == 2) {
            clear_bind(i, 0);
        } else {
            default_bind(i, 0);
        }
    }
    list_show();
}

/* ── the pages ─────────────────────────────────────────────────────────── */

void sp_build(HWND wnd, mods_add_fn add, const int *tabs, int id_base, int x0, void (*changed)(void),
              void (*note)(const WCHAR *text))
{
    static const WCHAR *const devices[DEV_COUNT] = { L"Keyboard keys", L"Mouse buttons", L"Controller - player 1",
                                                     L"Controller - player 2", L"Controller - player 3",
                                                     L"Controller - player 4" };
    static const WCHAR *const buttons[5] = { L"Change\x2026", L"Add\x2026", L"Clear", L"Default", L"Reset all" };
    static const WCHAR *const cols[3] = { L"Input", L"In a match", L"Keys / button" };
    static const int col_w[3] = { 30, 30, 40 };   /* (per cent of the list) */
    const int ct = tabs[SP_CONTROLS];
    RECT rc;
    int i;
    s_wnd = wnd;
    s_base = id_base;
    s_changed = changed;
    s_note = note;
    memcpy(s_tabs, tabs, sizeof s_tabs);
    gen_rows();
    for (i = 0; i < N_ROWS; i++) {
        Row *r = &s_rows[i];
        add(tabs[r->page], L"Static", r->label, SS_LEFT, x0 + SP_LABEL_X, SP_ROW_Y(r->row) + 4, SP_LABEL_W, 20, 0);
        r->combo = add(tabs[r->page], L"ComboBox", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x0 + SP_CTL_X,
                       SP_ROW_Y(r->row), SP_CTL_W, 320, id_base + i);
        r->sel = r->def;
        fill(r);
    }
    /* The controls editor: whose (keyboard, mouse, a player's controller), the list, its buttons. */
    add(ct, L"Static", L"Change the controls of", SS_LEFT, x0 + SP_LABEL_X, SP_ROW_Y(5) + 4, SP_LABEL_W, 20,
        id_base + C_LABEL);
    s_device = add(ct, L"ComboBox", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x0 + SP_CTL_X, SP_ROW_Y(5),
                   SP_CTL_W, 240, id_base + C_DEVICE);
    for (i = 0; i < DEV_COUNT; i++) SendMessageW(s_device, CB_ADDSTRING, 0, (LPARAM)devices[i]);
    SendMessageW(s_device, CB_SETCURSEL, 0, 0);
    s_list = add(ct, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER | WS_BORDER |
                                         WS_TABSTOP,
                 x0 + SP_LABEL_X, SP_ROW_Y(6), 528, 140, id_base + C_LIST);
    ListView_SetExtendedListViewStyle(s_list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    GetClientRect(s_list, &rc);
    for (i = 0; i < 3; i++) {
        LVCOLUMNW c;
        ZeroMemory(&c, sizeof c);
        c.mask = LVCF_TEXT | LVCF_WIDTH;
        c.cx = (rc.right - GetSystemMetrics(SM_CXVSCROLL)) * col_w[i] / 100;
        c.pszText = (WCHAR *)cols[i];
        ListView_InsertColumn(s_list, i, &c);
    }
    SetWindowSubclass(s_list, list_keys, 1, 0);
    for (i = 0; i < 5; i++)
        s_btn[i] = add(ct, L"Button", buttons[i], BS_PUSHBUTTON | WS_TABSTOP, x0 + SP_LABEL_X + i * 107, SP_ROW_Y(11) - 2,
                       100, 28, id_base + C_CHANGE + i);
    sp_load_begin(NULL);
    sp_load_end();
}

void sp_load_begin(const WCHAR *game_dir)
{
    int i;
    if (game_dir) wcsncpy_s(s_game, MAX_PATH, game_dir, _TRUNCATE);
    for (i = 0; i < N_ROWS; i++) {
        Row *r = &s_rows[i];
        if (r->special == R_VS_STYLE) vs_styles(r);
        r->sel = r->def;
        r->present = r->touched = 0;
    }
    for (i = 0; i < N_BINDS; i++) {
        strcpy_s(s_bind[i], sizeof s_bind[0], k_binds[i].keys);
        s_bind_present[i] = s_bind_touched[i] = 0;
    }
    for (i = 0; i < 4; i++) s_layout[i] = PAD_STANDARD, s_pad_present[i] = s_pad_touched[i] = 0;
    s_shadows_on = 1;
    s_shadow_size = 1.0;
    s_capture = -1;
}

void sp_load_kv(const char *key, const char *val)
{
    Row *r;
    int i;
    if (!strcmp(key, "native_shadow_size")) { s_shadow_size = atof(val); return; }
    if (!strncmp(key, "pad_map_p", 9) && key[9] >= '1' && key[9] <= '4' && !key[10]) {
        s_layout[key[9] - '1'] = pad_parse(val);
        s_pad_present[key[9] - '1'] = 1;
        return;
    }
    if (!strncmp(key, "keybind_", 8)) {
        for (i = 0; i < N_BINDS; i++)
            if (!strcmp(k_binds[i].key, key)) {
                strncpy_s(s_bind[i], sizeof s_bind[0], val, _TRUNCATE);
                s_bind_present[i] = 1;
            }
        return;
    }
    if (!(r = row_of(key))) return;
    r->present = 1;
    if (r->special == R_SHADOWS) { s_shadows_on = strcmp(val, "false") != 0; return; }
    i = choice_of(r, val);
    if (i < 0 && r->special == R_VS_STYLE && val[0] && r->n < MAX_CHOICES) {   /* (a style not installed now: kept) */
        static WCHAR missing[72];
        char v[72];
        WCHAR w[48];
        MultiByteToWideChar(CP_UTF8, 0, val, -1, w, 48);
        swprintf_s(missing, 72, L"%s (not installed)", w);
        sprintf_s(v, sizeof v, "\"%.60s\"", val);
        add_choice(r, missing, v);
        i = r->n - 1;
    }
    if (i >= 0) r->sel = i;
}

void sp_load_end(void)
{
    int i;
    for (i = 0; i < N_ROWS; i++) {
        Row *r = &s_rows[i];
        if (r->special == R_SHADOWS && r->present)   /* (graphics_page.cpp: off, or by the shadow map's size) */
            r->sel = !s_shadows_on ? 0 : s_shadow_size < 0.375 ? 1 : s_shadow_size < 0.75 ? 2 : 3;
        fill(r);
    }
    cpu_preset_show();
    list_show();
}

int sp_save_pairs(const char **keys, char (*vals)[SP_VAL], int max)
{
    static const char *const pad_keys[4] = { "pad_map_p1", "pad_map_p2", "pad_map_p3", "pad_map_p4" };
    int n = 0, i;
    for (i = 0; i < N_ROWS && n + 2 <= max; i++) {
        Row *r = &s_rows[i];
        if (!r->key || (!r->present && !r->touched) || r->sel < 0 || r->sel >= r->n) continue;
        if (r->special == R_SHADOWS) {   /* (the size only with shadows on, as the game writes them) */
            keys[n] = "native_shadows", strcpy_s(vals[n++], SP_VAL, r->sel ? "true" : "false");
            if (r->sel) keys[n] = "native_shadow_size", strcpy_s(vals[n++], SP_VAL, r->sel == 1 ? "0.25" : r->sel == 2 ? "0.5" : "1.0");
            continue;
        }
        keys[n] = r->key;
        strcpy_s(vals[n++], SP_VAL, r->val[r->sel]);
    }
    for (i = 0; i < N_BINDS && n < max; i++)
        if (s_bind_present[i] || s_bind_touched[i]) {
            keys[n] = k_binds[i].key;
            sprintf_s(vals[n++], SP_VAL, "\"%s\"", s_bind[i]);
        }
    for (i = 0; i < 4 && n < max; i++)
        if (s_pad_present[i] || s_pad_touched[i]) {
            char t[SP_VAL - 8];
            pad_text(s_layout[i], t, sizeof t);
            keys[n] = pad_keys[i];
            sprintf_s(vals[n++], SP_VAL, "\"%s\"", t);
        }
    return n;
}

void sp_defaults(int page)
{
    int i;
    for (i = 0; i < N_ROWS; i++) {
        Row *r = &s_rows[i];
        if (page >= 0 && r->page != page) continue;
        if (r->sel != r->def) r->touched = 1;
        r->sel = r->def;
        fill(r);
    }
    if (page < 0 || page == SP_CONTROLS) {
        for (i = 0; i < DEV_COUNT; i++) reset_device(i);
        list_show();
    }
    cpu_preset_show();
}

int sp_command(int id, int code)
{
    const int k = id - s_base;
    if (k < 0 || k >= 80) return 0;
    if (k < N_ROWS && code == CBN_SELCHANGE) {
        Row *r = &s_rows[k];
        const int sel = (int)SendMessageW(r->combo, CB_GETCURSEL, 0, 0);
        if (r->special == R_CPU_PRESET) {
            cpu_preset_apply(sel);
        } else {
            r->sel = sel;
            r->touched = 1;
            if (r->page == SP_CPU) cpu_preset_show();
        }
        if (s_changed) s_changed();
        return 1;
    }
    if (k == C_DEVICE && code == CBN_SELCHANGE) {
        s_capture = -1;
        if (s_list) ListView_SetItemState(s_list, -1, 0, LVIS_SELECTED);
        list_show();
        return 1;
    }
    if (k >= C_CHANGE && k <= C_RESET && code == BN_CLICKED) {
        controls_button(k - C_CHANGE);
        return 1;
    }
    return k < N_ROWS || k >= C_DEVICE;
}

int sp_notify(const NMHDR *nm)
{
    if (!s_list || nm->hwndFrom != s_list) return 0;
    if (nm->code == NM_DBLCLK && s_capture < 0) {   /* (a double click: Change) */
        controls_button(0);
        return 1;
    }
    return 0;
}

const WCHAR *sp_help(int page, int row, const WCHAR **label)
{
    int i;
    for (i = 0; i < N_ROWS; i++)
        if (s_rows[i].page == page && s_rows[i].row == row) {
            if (label) *label = s_rows[i].label;
            return s_rows[i].help;
        }
    if (page == SP_CONTROLS && row >= 5) {
        const int dev = device();
        if (label) *label = L"Controls";
        return dev >= DEV_PAD1
                   ? L"That player's buttons in a match (menus keep the real buttons). Change: pick the button for the "
                     L"input - it swaps with the one using it. Default: its own button."
               : dev == DEV_MOUSE
                   ? L"The mouse's buttons as controller inputs. Change: that button only; Add: one more; Clear: none."
                   : L"The keyboard's keys for each controller input. Change: press the new key (Shift / Ctrl / Alt + a "
                     L"key is a combination). Add: one more key. Clear: none. Default: its first keys.";
    }
    return NULL;
}

int sp_get(int which)
{
    const Row *r = row_of(which == SPV_SHADOWS ? "native_shadows" : "native_scale_effects");
    if (!r) return 0;
    return which == SPV_SHADOWS ? r->sel : r->sel == 0;
}

void sp_set(int which, int value)
{
    Row *r = row_of(which == SPV_SHADOWS ? "native_shadows" : "native_scale_effects");
    const int sel = which == SPV_SHADOWS ? value : value ? 0 : 1;
    if (!r || sel < 0 || sel >= r->n) return;
    if (r->sel != sel) r->touched = 1;
    r->sel = sel;
    fill(r);
}

void sp_test(const char *script)
{
    char buf[2048], *ctx = NULL, *t;
    strncpy_s(buf, sizeof buf, script, _TRUNCATE);
    for (t = strtok_s(buf, ";", &ctx); t; t = strtok_s(NULL, ";", &ctx)) {
        char *colon = strchr(t, ':'), *eq = strchr(t, '=');
        int i, b = -1;
        while (*t == ' ') t++;
        if (colon && (!eq || colon < eq)) {
            const char *arg = colon + 1;
            *colon = 0;
            if (eq) *eq = 0;
            for (i = 0; i < N_BINDS; i++)
                if (!strcmp(k_binds[i].key, arg)) b = i;
            if (!strcmp(t, "kb") && b >= 0 && eq) assign_key(b, eq + 1, 0);
            else if (!strcmp(t, "kb+") && b >= 0 && eq) assign_key(b, eq + 1, 1);
            else if (!strcmp(t, "mouse") && b >= 0 && eq) assign_key(b, eq + 1, 0);
            else if (!strcmp(t, "mouse+") && b >= 0 && eq) assign_key(b, eq + 1, 1);
            else if (!strcmp(t, "clear") && b >= 0) clear_bind(b, 0);
            else if (!strcmp(t, "default") && b >= 0) default_bind(b, 0);
            else if (!strncmp(t, "pad", 3) && t[3] >= '1' && t[3] <= '4' && eq) {
                const int a = pad_token(arg), p = pad_token(eq + 1);
                if (a >= 0 && p >= 0) {
                    pad_assign(&s_layout[t[3] - '1'], a, p);
                    s_pad_touched[t[3] - '1'] = 1;
                }
            } else if (!strcmp(t, "reset")) {
                reset_device(!strcmp(arg, "kb") ? DEV_KEYS : !strcmp(arg, "mouse") ? DEV_MOUSE
                             : !strncmp(arg, "pad", 3) && arg[3] >= '1' && arg[3] <= '4' ? DEV_PAD1 + arg[3] - '1' : DEV_KEYS);
            } else if (!strcmp(t, "defaults")) {
                sp_defaults(!strcmp(arg, "all") ? -1 : atoi(arg));
            } else if (!strcmp(t, "device")) {
                SendMessageW(s_device, CB_SETCURSEL, (WPARAM)atoi(arg), 0);
                /* (as picked by hand: the window's own handling - the list, its help) */
                SendMessageW(s_wnd, WM_COMMAND, MAKEWPARAM(s_base + C_DEVICE, CBN_SELCHANGE), (LPARAM)s_device);
            } else if ((!strcmp(t, "capture") || !strcmp(t, "capture+")) && b >= 0) {   /* (Change / Add pressed) */
                s_capture = b, s_capture_add = t[7] == '+', s_capture_mod = 0;
            } else if (!strcmp(t, "vk") || !strcmp(t, "vkup")) {   /* (a key down / up: vk:<code>[,<held>]) */
                const char *comma = strchr(arg, ',');
                capture_key(t[2] ? WM_KEYUP : WM_KEYDOWN, (UINT)strtoul(arg, NULL, 0), comma ? atoi(comma + 1) : 0);
            }
        } else if (eq) {
            Row *r;
            *eq = 0;
            if (!strcmp(t, "cpu_preset")) {
                cpu_preset_apply(atoi(eq + 1));
            } else if (!strcmp(t, "native_shadows_level")) {
                sp_set(SPV_SHADOWS, atoi(eq + 1));
            } else if ((r = row_of(t)) != NULL) {
                i = choice_of(r, eq + 1);
                if (i >= 0) r->sel = i, r->touched = 1, fill(r);
            }
        }
    }
    cpu_preset_show();
    list_show();
    if (s_changed) s_changed();
}
