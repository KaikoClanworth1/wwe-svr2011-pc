"""The rows of the release: one for each of the 14 rooms SYM's own menu offers, in its order, named after it (docs/sym_modding/20_rooms.md 7.6).

    py sym_rows.py <unpacked disc parts> <2011 pac folder> <mods folder> [folder for the rows, default the mods folder]

Writes <folder>/sym<room>/ for every row of sym_tables.ROWS that shares a world's files: only a manifest.txt, whose line world=<world> tells the game where
arena.pac, gimmick.pac, hctp.txt and the sounds are, and vs/ (as hctp/world_rows.py for HCTP's). A row without a world is a whole room of build_room.py and
stays as it is. The folder names stay for good: they are half of a room's online id. All else comes from the finished worlds."""
import math
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import build_room as B  # noqa: E402
import sym_tables as T  # noqa: E402
import vs_picture  # noqa: E402


def names():
    """the rows' folders, in the menu's order"""
    return ['sym%d' % r for r, _ in T.ROWS]


def read_manifest(folder):
    with open(os.path.join(folder, 'manifest.txt'), encoding='utf-8') as f:
        return dict(l.rstrip('\r\n').split('=', 1) for l in f if '=' in l)


def read_world(folder):
    """-> {room: (its box x0, x1, z0, z1, its weapons as weapons= has them)}"""
    out, room = {}, None
    with open(os.path.join(folder, 'hctp.txt'), encoding='utf-8') as f:
        for w in map(str.split, f):
            if w[:1] == ['room']:
                room = int(w[1])
                out[room] = ([float(v) for v in w[7:11]], [])
            elif w[:1] == ['spawn']:
                out[room][1].append('%s,%s,%s,%s,%.0f' % (*w[1:5], round(math.degrees(float(w[5]))) % 360))
    return out


def write(unpacked, pac11, mods, out=None, log=B.say):
    """-> the folders written"""
    out, worlds, done = out or mods, {}, []
    for room, world in T.ROWS:
        if not world:
            continue
        src = os.path.join(mods, world)
        if world not in worlds:
            worlds[world] = read_manifest(src), read_world(src)
            man, rooms = worlds[world]
            # (the game drops the spawn lines of the room a match starts in; a world made before 26 Dec has none for its first room)
            if man.get('weapons', 'none') != 'none' and not rooms[int(man['hctp'])][1]:
                raise SystemExit('%s: no spawn lines for its first room (%s): a match that starts elsewhere would miss its weapons. Make the world anew' % (
                    world, man['hctp']))
        man, rooms = worlds[world]
        if room not in rooms:
            raise SystemExit('%s has no room %d' % (world, room))
        (x0, x1, z0, z1), weapons = rooms[room]
        row, name, stage = 'sym%d' % room, '%s (SYM)' % T.NAMES[room], os.path.join(unpacked, 'bg', 'stg_%04d' % room)
        new = dict(man, id=row, name=name, row=name, hctp=room, weapons=';'.join(weapons) or 'none', world=world,
                   box='%.1f,%.1f,%.1f,%.1f' % ((x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2), start=B.start_line(unpacked, room, *T.offset(stage)))
        to = os.path.join(out, row)
        if os.path.isdir(to):
            shutil.rmtree(to)
        os.makedirs(to)
        with open(os.path.join(to, 'manifest.txt'), 'w', encoding='utf-8', newline='') as f:
            f.write(''.join('%s=%s\r\n' % e for e in new.items()))
        B.sym_motion.root_in_pictures()
        vs_picture.CAMERAS[room] = B.camera(unpacked, room, (x0, x1, z0, z1), T.centre(unpacked, room)[1])
        vs_picture.add(src, pac11, room, log, to)
        done.append(row)
    return done


if __name__ == '__main__':
    print('\n'.join(write(*sys.argv[1:])))
