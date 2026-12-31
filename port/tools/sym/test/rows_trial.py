"""rows_trial.py - a trial package: rows that start in different rooms of one world and share its files (world=), as the release is to have them.

    py rows_trial.py <mods folder> <trial folder> <hctp-effects' tools/hctp> [--thin] [world=symworld] [start rooms=132,120,133,127]

A set is put together in <trial folder>/_set from hard links: the world as a data folder in no row of its own, and sym<room> with a manifest and vs/ only. New are those
manifests and the world's hctp.txt (spawn lines for the world's first room: they are its weapons= only, so a match that starts elsewhere would have none there; the game
drops them where the match starts). Then the release's own packer (pack_combined.py of the tools named, 2db65771 or later) makes backstage_classics.svrmod of it, and that
is unpacked to <trial folder>/symrows: the game sees the form that is delivered. At its top lie also row=, area= .. in the manifest, arena.pac and hctp.txt for the FIRST of
the start rooms: our own test tools read them, the game takes none of them (a rows= mod has only its rows) and match.txt does not cover them. Nothing is converted.
--thin: stubs for the sounds and songs, to try this script; not for a game.
"""
import math
import os
import shutil
import subprocess
import sys
import zipfile

NAME = 'symrows'


def keys(path):
    return dict(l.rstrip('\r\n').split('=', 1) for l in open(path, encoding='utf-8') if '=' in l)


def write(path, man):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(''.join('%s=%s\n' % kv for kv in man.items()))


def link(a, b, skip=()):
    for at, _, names in os.walk(a):
        to = os.path.normpath(os.path.join(b, os.path.relpath(at, a)))
        os.makedirs(to, exist_ok=True)
        for n in names:
            if n not in skip:
                os.link(os.path.join(at, n), os.path.join(to, n))


def spawns(man):
    """the lines build_room.weapon_list writes, from weapons= (degrees)"""
    out = []
    for w in man['weapons'].split(';') if man.get('weapons', 'none') != 'none' else []:
        n, x, y, z, a = w.split(',')
        out.append('spawn %s %s %s %s %.4f' % (n, x, y, z, math.radians((float(a) + 180) % 360 - 180)))
    return out


def main(src, out, packer, *more):
    thin, more = '--thin' in more, [m for m in more if m != '--thin']
    world, starts = (more + ['symworld', '132,120,133,127'][len(more):])[:2]
    top, tmp, starts = os.path.join(out, NAME), os.path.join(out, '_set'), [int(r) for r in starts.split(',')]
    if os.path.exists(top) or os.path.exists(tmp):
        sys.exit('%s or its _set is there already' % top)
    man = keys(os.path.join(src, world, 'manifest.txt'))
    text = open(os.path.join(src, world, 'hctp.txt'), encoding='utf-8').read().split('\n')
    at = [i for i, l in enumerate(text) if l.startswith('room ')]
    rooms = [int(text[i].split()[1]) for i in at]
    assert rooms[0] == int(man['hctp']) and not any(l.startswith('spawn ') for l in text[at[0]:at[1]]) and all(r in rooms for r in starts)
    first = spawns(man)
    text[at[0] + 1:at[0] + 1] = first
    link(os.path.join(src, world), os.path.join(tmp, world), ('hctp.txt', 'actsrc.txt', 'made_from.txt'))
    with open(os.path.join(tmp, world, 'hctp.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(text))
    for d in ('_hctp_weapons', '_sym_music'):
        link(os.path.join(src, d), os.path.join(tmp, d))
    new = {}
    for r in starts:
        own = keys(os.path.join(src, 'sym%d' % r, 'manifest.txt'))
        new[r] = dict(own, gimmick=man['gimmick'], load_weapons=man['load_weapons'], world=world)
        write(os.path.join(tmp, 'sym%d' % r, 'manifest.txt'), new[r])
        link(os.path.join(src, 'sym%d' % r, 'vs'), os.path.join(tmp, 'sym%d' % r, 'vs'))
    if thin:
        for d, _, names in os.walk(tmp):
            for n in names:
                if n.endswith(('.wav', '.mp3')):
                    p = os.path.join(d, n)
                    os.remove(p)                # (the link, never the set's file)
                    with open(p, 'w') as f:
                        f.write(os.path.relpath(p, tmp))
    rows = ['sym%d' % r for r in starts]
    subprocess.run([sys.executable, os.path.join(packer, 'pack_combined.py'), '-', tmp, out, '--rows', ','.join(rows), '--version', '0.1'], check=True)
    with zipfile.ZipFile(os.path.join(out, 'backstage_classics.svrmod')) as z:
        z.extractall(top)
    # (from here on for our tools: they take the file's first room as the start)
    pack = keys(os.path.join(top, 'manifest.txt'))
    write(os.path.join(top, 'manifest.txt'), {**{k: v for k, v in new[starts[0]].items() if k != 'world'}, **pack})
    at = [i for i, l in enumerate(text) if l.startswith('room ')]
    k = rooms.index(starts[0])
    end = at[k + 1] if k + 1 < len(at) else next(i for i in range(at[k], len(text)) if text[i].startswith('key '))
    with open(os.path.join(top, 'hctp.txt'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(text[:at[0]] + text[at[k]:end] + text[at[0]:at[k]] + text[end:]))
    os.link(os.path.join(src, world, 'arena.pac'), os.path.join(top, 'arena.pac'))
    os.remove(os.path.join(out, 'backstage_classics.svrmod'))
    shutil.rmtree(tmp)
    print('%s: rows %s, %d spawn lines for room %d' % (top, ', '.join(rows), len(first), rooms[0]))


if __name__ == '__main__':
    main(*sys.argv[1:])
