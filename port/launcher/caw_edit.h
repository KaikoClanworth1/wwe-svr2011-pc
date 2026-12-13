/* WWE SmackDown vs. Raw 2011 - a Created Superstar's profile edited outside the game (Saves tab, "Edit
 * Superstar..."): names, gender, weight class, the seven ratings and the height. Research and the byte map:
 * port/docs/CAW_EDITOR.md. */
#pragma once

#include <windows.h>
#include <stdint.h>

#define CAW_EDIT_NAME   68   /* the record's ASCII name field; a changed name: 31 characters at most (its UTF-16 copy) */
#define CAW_EDIT_NAME_MAX 31
#define CAW_EDIT_SHORT  38   /* the short name: 37 characters */

typedef struct {
    WCHAR file[64];           /* NNCreateSuperStar.cas */
    int slot;                 /* the SaveData.dat slot (record +0x20) */
    char name[CAW_EDIT_NAME];
    char short_name[CAW_EDIT_SHORT];
    int gender;               /* 0 male, 1 diva */
    int weight_class;         /* 1-4 */
    int rating[7];            /* as the game shows them: 1-100 (stored 0-99) - order: kCawRatingNames */
    int height;               /* the height slider, 0-255 (5'3" .. 7'2") */
    WCHAR problem[160];       /* not empty: this one can't be edited (and why) */
} CawProfile;

extern const WCHAR *const kCawRatingNames[7];

/* Feet and inches for a height slider value (out: e.g. 6'4"). */
void caw_height_text(int height, WCHAR *out, size_t n);

/* Every Created Superstar in the saves folder, read from SaveData.dat's copy (the one the game shows) and the
 * .cas (the height). *out is malloc'd. Returns the count, or -1 with a message in err. */
int caw_edit_list(const WCHAR *saves, CawProfile **out, WCHAR *err, size_t err_n);

/* Writes p's fields into both copies (the .cas record and SaveData.dat's) and redoes every checksum. Both
 * files are first copied into backup_dir (made if missing), and both are written through a .new file; if the
 * second write fails the first is put back. Returns 1, or 0 with a message in err. */
int caw_edit_write(const WCHAR *saves, const CawProfile *p, const WCHAR *backup_dir, WCHAR *err, size_t err_n);

/* The editor window (modal over parent): a pick of list[0..n-1] and its fields. font: the launcher's; scale: its
 * DPI scale in percent. Returns the index the player saved (list[i] holds the new values), or -1. */
int caw_edit_dialog(HWND parent, HINSTANCE inst, HFONT font, int scale, const WCHAR *title, CawProfile *list, int n,
                    int first);

/* Tests (--capture saves <file> --caw-edit): the window drawn off-screen, handed to shot(window, file), closed. */
void caw_edit_capture(HWND parent, HINSTANCE inst, HFONT font, int scale, CawProfile *list, int n, int first,
                      void (*shot)(HWND, const WCHAR *), const WCHAR *file);
