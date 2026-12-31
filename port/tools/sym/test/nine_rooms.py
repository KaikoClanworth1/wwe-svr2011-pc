"""nine_rooms.py - a TEST set: symworld with the Plaza and the Station too (nine rooms), beside the real sets; the converter's own table stays as it is.

    py nine_rooms.py <SYM disc> <2011 pac folder> <work folder> <new mods folder>

Built as build_world.py builds every world, from sym_tables.WORLDS with one line changed in memory. The new rooms come last, so the seven of today keep their
numbers. Then, on the finished files: `start_check.py`, and the packer's limits (docs/sym_modding/20_rooms.md 7.6).
"""
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SYM = os.path.join(HERE, '..')
sys.path[:0] = [SYM, os.path.join(SYM, '../hctp'), os.path.join(SYM, '..')]
import build_world  # noqa: E402
import sym_tables as T  # noqa: E402

if __name__ == '__main__':
    iso, pac11, work, mods = sys.argv[1:5]
    mod = os.path.join(mods, 'symworld')
    if os.path.exists(mod):
        sys.exit(mod + ' is there already')
    row, code, rooms = T.WORLDS['symworld']
    T.WORLDS['symworld'] = (row, code, rooms + tuple(r for r in (122, 123) if r not in rooms))     # (in the table itself since 26 Dec)
    unpacked = os.path.join(work, 'unpacked')
    print(json.dumps(build_world.build('symworld', unpacked, pac11, os.path.join(work, 'nine'), mod), indent=1), flush=True)
    subprocess.run([sys.executable, os.path.join(SYM, 'sym_sound.py'), iso, mod, '--unpacked', unpacked], check=True)
