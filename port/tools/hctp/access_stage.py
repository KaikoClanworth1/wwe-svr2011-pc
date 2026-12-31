"""A ring arena with one HCTP room, or all of a world's, in its file, for backstage access (docs/BACKSTAGE_ACCESS.md, the proof).

    py access_stage.py <arena pac, as pac/bg/bg00.pac> <room mod folder, as Mods/Backstage/hctpworld> <room, as 30, or all> <out pac> [first model]

From the player's own two files; the result is theirs only. The room's models get free numbers (370 on), its textures and its
collision (1004 / 1003) go in beside the arena's own. One room must be the first of its mod (its collision keeps its numbers); all:
the models without gaps in between, the first room's as far apart as they were.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import arena_tool as at  # noqa: E402
import jboy  # noqa: E402
import stage_wrap as sw  # noqa: E402
import svr08_stage as s8  # noqa: E402
import svrfmt as f  # noqa: E402

FILE_MAX = 17 << 20   # (the converters' limit: world_stage.ARENA_FILE_MAX)
ROOM_HMD, ROOM_INDEX = 1004, 1003


def all_rooms(mod):
    return [int(ln.split()[1]) for ln in open(os.path.join(mod, 'hctp.txt'), encoding='utf-8', errors='replace') if ln.startswith('room ')]


def room_line(mod, room):
    for line in open(os.path.join(mod, 'hctp.txt'), encoding='utf-8', errors='replace'):
        p = line.split()
        if p[:2] == ['room', str(room)]:
            return [int(p[2]), int(p[3])], [int(p[-4]), int(p[-3])]
    raise SystemExit('%s has no room %d' % (mod, room))


def build(arena, mod, room, out, first=370):
    rooms = all_rooms(mod) if room == 'all' else [int(room)]
    (lo, hi), (t0, t1) = room_line(mod, rooms[0])
    if t0:
        raise SystemExit('room %d is not the first of its mod' % rooms[0])
    ha, ga, ta, (gi, ei), ea = s8.stage(arena)
    if gi != len(ga) - 1 or ei != len(ga[gi][1]) - 1:
        raise SystemExit("the stage is not the arena file's last entry: it can't grow")
    da, dr = {i: s8.unpack(b) for i, b in ea}, {i: s8.unpack(b) for i, b in s8.stage(os.path.join(mod, 'arena.pac'))[4]}
    new = {i: first + i - lo for i in range(lo, hi + 1) if dr.get(i, b'')[:4] == b'JBOY'}
    for r in rooms[1:]:
        a, b = room_line(mod, r)[0]
        for i in range(a, b + 1):
            if dr.get(i, b'')[:4] == b'JBOY':
                new[i] = max(new.values()) + 1
    taken = sorted(set(da) & (set(new.values()) | {ROOM_HMD, ROOM_INDEX}))
    if taken or max(new.values()) > 398:
        raise SystemExit('these numbers are not free in the arena: %s' % (taken or 'past 398'))
    bundle = at.tex_bundle(da[400])
    have, room_tex = {n.rsplit('.', 1)[0].lower() for n, _ in bundle}, {n.rsplit('.', 1)[0].lower(): (n, d) for n, d in at.tex_bundle(dr[400])}
    names, meshes = set(), 0
    for i in new:
        m = jboy.read(dr[i])
        meshes += len(m.meshes)
        names |= {t.lower() for t in m.textures}
    clash = [n for n in names & have if n in room_tex and room_tex[n][1] != dict((a.rsplit('.', 1)[0].lower(), b) for a, b in bundle)[n]]
    if clash:
        raise SystemExit('both have a texture of this name: %s' % clash)
    add = [room_tex[n] for n in sorted(names - have) if n in room_tex]
    lost = sorted(n for n in names - have if n not in room_tex)
    recs = s8.hmd_read(dr[ROOM_HMD])
    if len(rooms) == 1:
        recs = [r for r in recs[t0:t1 + 1] if not sw.is_dummy(r)]
    # (its lines of 50001; a light or a motion is named by its number in the room's own banks, which the arena's file doesn't have)
    flags, dropped = [], []
    for line in dr[50001].decode('cp932', 'replace').splitlines():
        p = line.split()
        if p and p[0].isdigit() and int(p[0]) in new:
            keep = [x for x in p[1:] if not re.match(r'[lm]\(', x)]
            dropped += ['%s %s' % (p[0], x) for x in p[1:] if x not in keep]
            flags.append(' '.join([str(new[int(p[0])])] + keep))
    entries = {400: at.tex_bundle_write(bundle + add), ROOM_HMD: sw.hmd_write(recs) if len(rooms) == 1 else dr[ROOM_HMD],
               ROOM_INDEX: sw.index_build(recs) if len(rooms) == 1 else dr[ROOM_INDEX],
               # (before the arena's: the game reads this table up to its first '/', and every arena's ends with a comment)
               50001: '\r\n'.join(flags).encode() + b'\r\n' + da[50001]}
    entries.update({new[i]: dr[i] for i in new})
    packed = {i: f.bpe_pack(u) for i, u in entries.items()}
    for i, b in packed.items():
        if len(b) + 64 > len(entries[i]):
            raise SystemExit('entry %d does not compress enough to load in place' % i)
    every = sorted([(i, b) for i, b in ea if i not in packed] + list(packed.items()), key=lambda e: e[0])
    groups = [(t, list(en)) for t, en in ga]
    groups[gi][1][ei] = (groups[gi][1][ei][0], f.pach_write(every))
    data = f.epac_write(ha, groups, ta)
    if len(data) > FILE_MAX:
        raise SystemExit('the file would be %.1f MB: over %.0f' % (len(data) / 1e6, FILE_MAX / 1e6))
    open(out, 'wb').write(data)
    old = sum(len(jboy.read(u).meshes) for i, u in da.items() if i < 1000 and u[:4] == b'JBOY')
    size = sum(len(u) for u in da.values()) - sum(len(da[i]) for i in entries if i in da) + sum(len(u) for u in entries.values())
    print('room %s: models %d-%d, %d meshes (the arena %d), %d textures added, %d triangles, %.2f MB file (was %.2f), %.1f MB unpacked (was %.1f)' % (
        '/'.join(map(str, rooms)), min(new.values()), max(new.values()), meshes, old, len(add), len(recs), len(data) / 1e6, os.path.getsize(arena) / 1e6, size / 1e6,
        sum(len(u) for u in da.values()) / 1e6))
    for what, l in (('textures found nowhere', lost), ('left out of its lines', dropped)):
        if l:
            print('  %s: %s' % (what, ', '.join(l)))


if __name__ == '__main__':
    a = sys.argv[1:]
    build(a[0], a[1], a[2], a[3], *(int(x) for x in a[4:5]))
