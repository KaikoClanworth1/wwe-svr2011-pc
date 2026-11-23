/* WWE SmackDown vs. Raw 2011 PC launcher - the Settings pages' rows the launcher didn't have before 2.2.7
   (settings_page.c): every setting of the game's OPTIONS pages (src/graphics_page.cpp - the same svr2011.toml keys
   and values, so the game and the launcher write alike) and the CONTROLS editor (keyboard keys, mouse buttons, each
   player's controller layout: keybind_*, mnk_*, pad_map_p1..4).

   A page is rows of 30: a label left, its control right (SP_ROW_Y / SP_LABEL_X / SP_CTL_X / SP_CTL_W - the launcher
   lays its own older rows out with the same numbers). A key that isn't in the file and wasn't changed here isn't
   written: the game keeps its own default for it. */
#pragma once

#include <windows.h>

#include "mods_tab.h" /* (mods_add_fn: the launcher's control helper) */

enum { SP_DISPLAY, SP_GRAPHICS, SP_ADVANCED, SP_GAMEPLAY, SP_CPU, SP_CONTROLS, SP_SYSTEM, SP_PAGES };
#define SP_ROWS 12
#define SP_ROW_Y(r) (58 + 30 * (r))
#define SP_LABEL_X 16
#define SP_LABEL_W 206
#define SP_CTL_X 230
#define SP_CTL_W 314
#define SP_MAX_PAIRS 64   /* (sp_save_pairs: at most this many keys) */
#define SP_VAL 256

/* tabs: the launcher's tab of each page; ids from id_base (80 of them); x0: the pages' left. changed: a row was
   changed (the settings are unsaved); note: a line for the status (a key moved, a key that must stay). */
void sp_build(HWND wnd, mods_add_fn add, const int *tabs, int id_base, int x0, void (*changed)(void),
              void (*note)(const WCHAR *text));
/* Reading svr2011.toml: begin (everything at its default; game_dir for the installed VS styles), each top-level
   key, end (the controls show it). */
void sp_load_begin(const WCHAR *game_dir);
void sp_load_kv(const char *key, const char *val);
void sp_load_end(void);
/* Saving: the keys to write and their values as the file has them (strings quoted). -> how many. */
int sp_save_pairs(const char **keys, char (*vals)[SP_VAL], int max);
/* A page's rows (-1: every page's) back at the game's defaults. */
void sp_defaults(int page);
int sp_command(int id, int code);
int sp_notify(const NMHDR *nm);
/* A row's help (NULL: not one of these rows) and its label. */
const WCHAR *sp_help(int page, int row, const WCHAR **label);
/* The graphics preset's two rows here: SHADOW QUALITY (0 off .. 3 high) and EFFECT DETAIL (1 high, 0 normal). */
enum { SPV_SHADOWS, SPV_EFFECTS };
int sp_get(int which);
void sp_set(int which, int value);
/* Tests (SVR2011_TEST_SETTINGS): steps, ';' between -
     <key>=<value>          a row set as if picked (the value as the file has it, unquoted)
     kb:<keybind>=<key>     Change with that key      kb+:<keybind>=<key>   Add
     clear:<keybind>        Clear                     default:<keybind>     Default
     mouse:<keybind>=LMB|RMB|MMB   mouse+:...         pad<1-4>:<input>=<button>   (a=x)
     reset:kb | reset:mouse | reset:pad<1-4>          defaults:<page 0-6 | all>
     capture:<keybind> | capture+:<keybind>           Change / Add pressed (waiting for a key), then
     vk:<code>[,<held>] | vkup:<code>                 that key down / up (held: 1 Shift, 2 Ctrl, 4 Alt) */
void sp_test(const char *script);
