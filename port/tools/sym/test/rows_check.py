"""rows_check.py - how many backstage rows does a game folder hold? The game registers the first 8 by folder name and drops the rest
without a word (arena_mods.cpp, up to build 45 and exe_s9: a missing row in the menu may be only this).

    py rows_check.py <game folder>/Mods/Backstage [--shared | --48]

--shared: the game knows world= (HCTP's 82b2de16 and later): 24 rows, and rows of one world may share its gimmick= name. Without it
a row with world= is an error: that game does not list it.
--48: the same for a build from 2b038a0e on (the build after m4): 48 rows.

Counted as the game does: folders that are on (no file 'disabled', no name with a dot first), with an arena.pac and the four lines in
the row's own manifest (pack_combined.awake); a package with rows= counts each of its rows. Rows that an older game would still show
(needs= too low) are counted too: better one too many than a row lost. Exit 1 when there are more than that game holds, or when two rows have
the same gimmick= name (the second would play without its objects)."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '../../hctp')]
from pack_combined import awake  # noqa: E402

MENU, MENU47, MENU48 = 8, 24, 48      # (rows a game holds, all mods together: up to HCTP's build 46; from 239aada5 up to m4; from 2b038a0e on)


def manifest(folder):
    try:
        return open(os.path.join(folder, 'manifest.txt'), 'rb').read()
    except OSError:
        return b''


def keys_of(man):
    return dict(l.split('=', 1) for l in man.decode('utf-8', 'replace').splitlines() if '=' in l)


def twice(backstage, got):
    """gimmick= names more than one row has: the game gives the later one no gimmicks"""
    seen, out = {}, []
    for name, _, _ in got:
        keys = keys_of(manifest(os.path.join(backstage, name)))
        g = [keys['gimmick'].strip()] if keys.get('gimmick') else []
        at = os.path.normpath(os.path.join(os.path.dirname(name), keys['world'])) if keys.get('world') else os.path.normpath(name)
        if g and seen.setdefault(g[-1], at) != at:
            out.append('%s and %s both have gimmick=%s' % (seen[g[-1]], name, g[-1]))
    return out


def rows(backstage):
    """[(folder, start places, why this game leaves it off or '')]"""
    out = []
    for name in sorted(os.listdir(backstage)):
        at = os.path.join(backstage, name)
        if name[0] == '.' or not os.path.isdir(at) or os.path.exists(os.path.join(at, 'disabled')):
            continue
        named = [l[5:] for l in manifest(at).decode('utf-8', 'replace').splitlines() if l.startswith('rows=')]
        for r in ([os.path.join(at, 'rows', q.strip()) for q in named[-1].split(',')] if named else [at]):
            man = manifest(r)
            keys = keys_of(man)
            files = os.path.join(os.path.dirname(r), keys['world']) if keys.get('world') else r
            if os.path.exists(os.path.join(files, 'arena.pac')) and keys.get('type') == 'backstage' and keys.get('row'):
                out.append((os.path.relpath(r, backstage), len(keys.get('start', '').split(';')) if keys.get('start') else 0, awake(man)))
    return out


def main():
    new = '--48' in sys.argv[2:]
    knows = new or '--shared' in sys.argv[2:]
    most = MENU48 if new else MENU47 if knows else MENU
    got = rows(sys.argv[1])
    old = [] if knows else [n for n, _, _ in got if keys_of(manifest(os.path.join(sys.argv[1], n))).get('world')]
    for name, starts, off in got:
        print('  %-40s %2d start places%s%s' % (name, starts, '' if starts >= 15 else ' (1 on 1 only: the 3, 4 and 6 man menus ask for 15)', '; off from 2.3.0: ' + off if off else ''))
    print('backstage rows: %d of %d%s' % (len(got), most, '' if len(got) <= most else ' - TOO MANY, the game drops the last ones by name'))
    same = twice(sys.argv[1], got)
    for l in same:
        print('TWICE: ' + l)
    for n in old:
        print('NOT LISTED: %s has world=, this game does not know it (--shared: it does)' % n)
    return 1 if same or old or len(got) > most else 0


if __name__ == '__main__':
    sys.exit(main())
