/* WWE SmackDown vs. Raw 2011 PC launcher - Extra Universe Mode's week plan page (week_tab.c), opened from
   Settings -> Universe -> Edit week. Seven rows, Monday to Sunday: the stock show, no show, RAW, SmackDown,
   Superstars, an installed show mod (Mods\Shows) or a new custom show (its name, the stock show it is based on, an
   optional arena). Saved as <saves>\.universe\extra_plan.txt, a line a day that is not the stock one - the game's
   format (src/extra_universe.h, docs/EXTRA_UNIVERSE.md):
     mon=none   wed=raw   tue=nxt (a show mod's folder)   tue=NXT,raw   tue=NXT,raw,17
   The rules the game also checks: one show a day; RAW, SmackDown and Superstars at most once a week (a day left
   on its stock show counts); the pay-per-view keeps the last Sunday of the month. */
#pragma once

#include <windows.h>

#include "mods_tab.h" /* (mods_add_fn: the launcher's control helper) */

/* x0: the page's left (the launcher's X0); back: the Back button (shows Settings). */
void week_build(HWND wnd, mods_add_fn add, int tab, int id_base, int x0, void (*back)(void));
/* The page opens: the plan read from plan_file (NULL: no game folder), the show mods from shows_dir
   (<game>\Mods\Shows); mode_on: Extra Universe Mode ticked. */
void week_show(const WCHAR *plan_file, const WCHAR *shows_dir, int mode_on);
int week_command(int id, int code);
/* The page is left with unsaved changes: asks Save / Don't save / Cancel. 0 for Cancel (stay). */
int week_leave(void);
/* Save week (1 saved; 0: a rule broken or no folder, the status line says why). */
int week_save(void);
/* Its Save button (the window draws it red). */
int week_is_primary(int id);
