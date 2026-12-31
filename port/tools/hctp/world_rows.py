"""The other rows of an HCTP world: one for each room HCTP's stage menu offers as a start (re_play_rules.md 12.1b), the doors
working from each.

    py world_rows.py <mods folder> <2011 pac folder> [world, default hctpworld]

Writes <mods folder>/<world><room>/ beside the world, for every room but its first, which is the world's own row. Such a folder
has only a manifest.txt and vs/: its line world=<world> tells the game (build 47 on) to take arena.pac, gimmick.pac, hctp.txt and
the sounds from the world's folder. All of it comes from the converted world, so no disc is needed.
"""
import math
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE, os.path.join(HERE, 'mot')]
import build_room as B  # noqa: E402


def read_manifest(folder):
    with open(os.path.join(folder, 'manifest.txt'), encoding='utf-8') as f:
        return dict(l.rstrip('\r\n').split('=', 1) for l in f if '=' in l)


def write(mods, pac11, world='hctpworld', names=None, log=B.log):
    """-> the folders written"""
    src = os.path.join(mods, world)
    man = read_manifest(src)
    areas, spawns, room = {}, {}, None
    with open(os.path.join(src, 'hctp.txt')) as f:
        for l in f:
            w = l.split()
            if w[:1] == ['room']:
                room = int(w[1])
                areas[room] = [float(v) for v in w[7:11]]
            elif w[:1] == ['spawn']:
                spawns.setdefault(room, []).append('%s,%s,%s,%s,%d' % (*w[1:5], round(math.degrees(float(w[5])))))
    first = int(man['hctp'])
    if first not in areas:
        raise SystemExit('world_rows: %s is no world (no room line for room %d)' % (src, first))
    if man.get('weapons', 'none') != 'none' and first not in spawns:
        # (the core drops the spawn lines of the room a match starts in; a world made before 24 Dec has none for its first)
        log('warning: %s has no spawn lines for room %d: its weapons are missing in a match that starts in another room' % (world, first))
    done = []
    for room, (x0, x1, z0, z1) in areas.items():
        if room == first:
            continue
        name = (names or {}).get(room) or '%s (HCTP)' % B.ROOMS[room][3]
        row = '%s%d' % (world, room)
        out = os.path.join(mods, row)
        new = dict(man, id=row, name=name, row=name, hctp=room, world=world, weapons=';'.join(spawns.get(room, [])) or 'none',
                   box='%.1f,%.1f,%.1f,%.1f' % ((x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2), start=B.STARTS[room])
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(out)
        with open(os.path.join(out, 'manifest.txt'), 'w', newline='') as f:
            f.write(''.join('%s=%s\r\n' % e for e in new.items()))
        import vs_picture
        vs_picture.add(src, pac11, room, log, out)
        done.append(row)
    return done


if __name__ == '__main__':
    print('\n'.join(write(*sys.argv[1:])))
