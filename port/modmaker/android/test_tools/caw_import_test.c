/* Test aid (Windows): the launcher's own CAW import (launcher/caw_import.c + stfs.c) as a command, to compare what
 * it writes with what the Android build writes from the same made-up files (make_fake_caw.py).
 *     caw_import_test <.cas or 360 package> <saves folder>
 * Build: clang caw_import_test.c ../../../launcher/caw_import.c ../../../launcher/stfs.c -o caw_import_test.exe -lshell32 -lole32 */
#include <windows.h>
#include <stdio.h>
#include "../../../launcher/caw_import.h"

int wmain(int argc, wchar_t **argv)
{
    WCHAR name[40] = L"", err[512] = L"";
    CawLogo *logos = NULL;
    int n = 0, slot;
    if (argc != 3)
        return 2;
    slot = caw_import(argv[1], argv[2], name, 40, &logos, &n, err, 512);
    wprintf(L"slot %d, name of %d letters, %d logo(s) %s\n", slot + 1, (int)wcslen(name), n, err);
    return slot < 0;
}
