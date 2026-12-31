"""py start_rooms.py <set> <new folder beside it>   one folder a room, each a whole world that starts in that room, for games of one room with working gates.
Hard links only (no disk space; NEVER edit a file in them), but for the manifest: the light row's own, without its world= line (test/room.ps1 starts a full folder only)."""
import os
import re
import sys


def link(a, b):
    for at, _, names in os.walk(a):
        to = os.path.join(b, os.path.relpath(at, a))
        os.makedirs(to, exist_ok=True)
        for n in names:
            os.link(os.path.join(at, n), os.path.join(to, n))


def main(old, new):
    if os.path.exists(new):
        raise SystemExit(new + ' is there already')
    os.makedirs(new)
    for d in sorted(os.listdir(old)):
        man = os.path.join(old, d, 'manifest.txt')
        if d.startswith('_'):                                       # (_hctp_weapons, _sym_music)
            link(os.path.join(old, d), os.path.join(new, d))
        elif os.path.isfile(man):
            text = open(man, encoding='utf-8', newline='').read()
            world = re.search(r'^world=(\S+)\s*$', text, re.M)
            if not world:
                if d == 'sym138':
                    link(os.path.join(old, d), os.path.join(new, d))
                continue
            link(os.path.join(old, world[1]), os.path.join(new, d))
            to = os.path.join(new, d, 'manifest.txt')
            os.remove(to)                                           # (the link, not the world's own file)
            open(to, 'w', encoding='utf-8', newline='').write(re.sub(r'^world=.*(\r?\n|$)', '', text, flags=re.M))
            print(d, 'starts in room', re.search(r'^hctp=(\d+)', text, re.M)[1], 'of', world[1])


if __name__ == '__main__':
    main(*sys.argv[1:3])
