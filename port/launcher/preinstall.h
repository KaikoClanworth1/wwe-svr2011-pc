/* Preinstall: every mod that is on prepared now, without playing (user, 15 Dec 2026). The game does the work
 * itself in an install-only run (src/preinstall.h): no window, no sound, the start-up's own steps, and the
 * process ends before the game's code starts. This starts that run, follows its progress file and can cancel it. */
#ifndef SVR2011_LAUNCHER_PREINSTALL_H
#define SVR2011_LAUNCHER_PREINSTALL_H

#include <windows.h>

enum { PREINSTALL_DONE, PREINSTALL_CANCELLED, PREINSTALL_FAILED, PREINSTALL_NOSTART };

/* (step: "Installing superstar mods"; item: "Sabu" or ""; done of total, total 0 = the step has no count) */
typedef void (*preinstall_show_fn)(void *ctx, const WCHAR *step, const WCHAR *item, int done, int total);

/* Runs it and waits (call on a worker). game_dir: the game's folder. cancel: set to 1 to stop it - the run is asked
 * (a .cancel file it sees within a quarter second), and ended by its handle if it hasn't gone after 15 s.
 * report: the failed items' lines ("name: reason", one a line) on PREINSTALL_DONE, or why it did not start / stopped
 * early. failed: how many items failed. Returns a PREINSTALL_ value. */
int preinstall_run(const WCHAR *game_dir, volatile LONG *cancel, preinstall_show_fn show, void *ctx, WCHAR *report,
                   size_t report_n, int *failed);

#endif
