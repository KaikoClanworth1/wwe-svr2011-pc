"""quiet.py - hctp-baseline measures and wants a quiet PC: no check, no converter, no dry one either (Main, 25 Dec).

The mark is one file that only hctp-baseline makes and takes away; its text says since when and what for. `import quiet` ends the program with
code 7 while it is there (after the import nothing has been read yet); `py quiet.py` says it for a shell script: 0 free, 7 quiet. Never delete it: an old
one is asked about."""
import os
import sys

MARK = 'E:/SvR2011 Work/hctp/QUIET.flag'


def check():
    if os.path.exists(MARK):
        try:
            why = open(MARK, encoding='utf-8-sig', errors='replace').read().strip()
        except OSError:
            why = ''
        print('QUIET: hctp-baseline measures, nothing is started (%s): %s' % (MARK, why or 'no text'), flush=True)
        sys.exit(7)


check()
