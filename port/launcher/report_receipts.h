/* WWE SmackDown vs. Raw 2011 - the reports a player sent and what became of them (report_receipts.c).
   A send's answer carries a receipt (the report's id and a secret, server/reports.py): kept in
   <game>\UserData\reports.json - one report a line, shared by the launcher, the Mod Maker and the Android app -
   with the date, the problem and a short "what happened". The launcher's Reports tab asks the server for their
   state with them (POST /api/reports/status), sends an answer to a question (POST /api/reports/reply) and the
   player's changes to a report (POST /api/reports/edit: more text, pictures - 5 a report in all).
   Suggestions (the Suggestions tab: a report of kind "suggestion") keep theirs in <game>\UserData\suggestions.json
   (RECEIPTS_SUGGESTIONS); their answers: planned ("Sure"), not_planned ("No, not planned"), fixed ("Done in").
   Plain C: the launcher and the Mod Maker build it. */
#pragma once

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { RECEIPTS_MAX = 200, RECEIPT_MAX_IMAGES = 3, RECEIPT_MAX_EDIT_IMAGES = 5 };

/* The receipts files: the reports' (reports.json) and the suggestions' (suggestions.json). */
#define RECEIPTS_REPORTS L"reports.json"
#define RECEIPTS_SUGGESTIONS L"suggestions.json"

typedef struct {
    /* kept on this PC */
    char id[40], secret[80], date[24], app[16], problem[120], what[200];
    int pictures_later;      /* the game's form sent it without pictures, "add them later in the launcher" */
    /* the server's answer ("" until asked) */
    char state[16];          /* received / looking / fixed / needs_info / replied / done / duplicate / unknown;
                                a suggestion's also planned / not_planned */
    char kind[12];           /* the server's: "report" or "suggestion" ("" not asked yet) */
    char note[1000];         /* fixed: how (reports.py mark --fixed) */
    char version[24];        /* fixed: the update it's in */
    char question[1000];     /* needs_info / replied: our question */
    int replies;             /* the player's answers so far */
    int edits, pictures;     /* the player's changes so far; the pictures it has (sent + added) */
    int from_account;        /* sent from another PC, listed by the signed-in account (no secret here) */
} ReportReceipt;

/* Keeps a sent report's receipt (newest last in the file). 1 on success. */
int receipt_add(const WCHAR *game_dir, const char *app, const char *id, const char *secret, const char *problem,
                const char *what);
/* ... pictures_later: the player chose to add pictures later in the launcher ("pictures_later":1 on its line - the
   Reports tab offers an edit with pictures; left out when 0). */
int receipt_add_ex(const WCHAR *game_dir, const char *app, const char *id, const char *secret, const char *problem,
                   const char *what, int pictures_later);

/* The kept receipts, newest first; how many. */
int receipts_load(const WCHAR *game_dir, ReportReceipt *out, int max);

/* The same for one of the receipts files (RECEIPTS_REPORTS / RECEIPTS_SUGGESTIONS). */
int receipt_add_file(const WCHAR *game_dir, const WCHAR *file, const char *app, const char *id, const char *secret,
                     const char *problem, const char *what);
int receipts_load_file(const WCHAR *game_dir, const WCHAR *file, ReportReceipt *out, int max);

/* A test run's guard for the writes (an answer): 1 refuses this server (the launcher's test_run_refuses_url). */
typedef int (*receipts_guard_fn)(const WCHAR *server, const char *what);
void receipts_set_guard(receipts_guard_fn guard);

/* Asks the server for their state (token: the signed-in account's, or NULL - its reports from other PCs are added
   after the kept ones, up to max). *n: how many there are now. 1 when it answered; 0 and why when not. */
int receipts_status(const WCHAR *server, const char *token, ReportReceipt *items, int *n, int max, WCHAR *why,
                    int why_n);
/* ... kind: the account's ones from other PCs of this kind only ("report" / "suggestion"; receipts_status:
   "report"). */
int receipts_status_kind(const WCHAR *server, const char *token, const char *kind, ReportReceipt *items, int *n,
                         int max, WCHAR *why, int why_n);

/* The player's answer to our question: text (UTF-8) and up to 3 pictures (PNG / JPEG / WebP). 1 when the server
   took it; 0 and why (its words) when not. */
int receipt_reply(const WCHAR *server, const char *token, const ReportReceipt *r, const char *text,
                  const WCHAR *const *images, int n_images, WCHAR *why, int why_n);

/* The player's changes to a report it sent (until it's done or a duplicate): text to add to what happened (UTF-8,
   may be ""), and up to 5 pictures - the report's 5 at most with the ones it has. *pictures: how many it has now.
   1 when the server took it; 0 and why (its words) when not. */
int receipt_edit(const WCHAR *server, const char *token, const ReportReceipt *r, const char *what,
                 const WCHAR *const *images, int n_images, int *pictures, WCHAR *why, int why_n);

/* 1 when the report can still be changed: not done, a duplicate or unknown to the server. */
int receipt_editable(const ReportReceipt *r);

/* 1 when it waits for pictures: sent from the game with "add pictures later", none added yet. */
int receipt_wants_pictures(const ReportReceipt *r);

/* The player's words for its state: a short badge ("Fixed") and the line under it ("Fixed - in the next update
   (2.1.9): <note>", "We need more information: <question>"). */
void receipt_state_text(const ReportReceipt *r, WCHAR *badge, int badge_n, WCHAR *line, int line_n);

/* A form's open check - POST /api/reports/blocked, with the account's token when signed in. 1 when the server
   answered, 0: no answer (the form stays open - the server still refuses a send).
   - the reports blacklist (24 Nov 2026, server/report_blacklist.py): report / suggestion 1 for the forms this account
     is kept off, message its words ("You have been blacklisted from ... due to <reason>"; "" when none);
   - the dashboard's messages for everyone (2.3.0), "" when off: closed - Suggestions are closed, and why; notice -
     what Report a problem says on top (reports can still be sent). */
typedef struct {
    int report, suggestion;
    WCHAR message[600], closed[600], notice[600];
} ReportForms;
int receipts_forms(const WCHAR *server, const char *token, ReportForms *forms);

/* A report that reads like a suggestion (report_english.h's report_text_suggestion, the player's YES): its text
   kept in <game>\UserData\suggestion_draft.txt (UTF-8: what happened, a blank line, what was before) for the
   Suggestions form - the launcher's tab or the app's My suggestions puts it in its text box. 1 when written. */
#define REPORT_SUGGESTION_DRAFT L"suggestion_draft.txt"
int report_draft_save(const WCHAR *game_dir, const char *what, const char *before);
/* The kept draft (UTF-8, into out) - and the file goes. 1 when there was one. */
int report_draft_take(const WCHAR *game_dir, char *out, size_t out_n);

#ifdef __cplusplus
}
#endif
