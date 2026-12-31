"""Reads a mod the Room Maker built (svrfmt/room_build.cpp) back with other code than wrote it.

    py room_check.py <mod folder> <the game's pac folder> [<port/tools of the HCTP branch>] [--picture <out.png>]

Checks: every stage entry unpacks and is smaller packed; entries outside the rooms are the game's own, byte for byte; no
model over 64 pieces, every picture a mesh names is in the stage; the collision index is the one rebuilt from the
records; walls push into the room; door marks, arrivals, start places and weapons stand inside; every door leads to one
that exists; the package keeps the wrestlers' common motions. Exit 1 on any fault. --picture: the rooms from above.
"""
import collections
import math
import os
import struct
import sys

a = sys.argv[1:]
pic = a[a.index('--picture') + 1] if '--picture' in a else None
if pic:
    del a[a.index('--picture'):a.index('--picture') + 2]
mod, pac = a[:2]
sys.path.insert(0, a[2] if len(a) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import numpy as np  # noqa: E402
import svrfmt as f  # noqa: E402
import jboy  # noqa: E402
import arena_tool as at  # noqa: E402
import svr08_stage as s8  # noqa: E402
import svr08_gimmick as G  # noqa: E402

bad = []


def need(ok, what):
    if not ok:
        bad.append(what)


man = dict(l.split('=', 1) for l in open(os.path.join(mod, 'manifest.txt'), encoding='utf-8').read().splitlines() if '=' in l)
lines = [l.split() for l in open(os.path.join(mod, 'hctp.txt'), encoding='utf-8').read().splitlines() if l.strip()]
h, g, t, (gi, ei), ents = s8.stage(os.path.join(mod, 'arena.pac'))
h0, g0, t0, (gi0, ei0), ents0 = s8.stage(os.path.join(pac, 'bg', 'bg78.pac'))
stored, stored0 = dict(ents), dict(ents0)
need((gi, ei) == (gi0, ei0), 'the stage is at another place in the pac')
need([i for i, _ in ents] == [i for i, _ in ents0], 'entries differ')
d = {i: s8.unpack(b) for i, b in ents}
changed = [i for i in stored if stored[i] != stored0.get(i)]
need(all(i < 200 or i in (400, 1003, 1004, 30000, 50001) for i in changed), f'other entries changed: {changed}')
for i in changed:
    need(len(stored[i]) + 64 <= len(d[i]), f'entry {i}: {len(stored[i])} packed, {len(d[i])} unpacked')
tex = {n.rsplit('.', 1)[0].lower() for n, _ in at.tex_bundle(d[400])}
rooms = [l for l in lines if l[0] == 'room']
flags = s8.flags_lines(d[50001].decode('cp932', 'replace'))
for i, u in d.items():
    if u[:4] != b'JBOY':
        continue
    m = jboy.read(u)
    need(all(x.lower() in tex for x in m.textures), f'model {i}: a picture is missing {m.textures}')
    if i < 200:
        need(len(m.meshes) <= 64, f'model {i}: {len(m.meshes)} pieces')
        if sum(len(s.verts) for s in m.meshes) > 3:
            need('n' in flags.get(i, []) and 'w' not in flags[i], f'model {i}: letters {flags.get(i)}')
            need(i % 20 not in (2, 5, 18, 6, 7, 11, 16), f'model {i}: a number the game hides')
R = s8.hmd_read(d[1004])
C = [np.array(s8.tri_corners(r)) for r in R]
filler = [k for k in range(len(R)) if C[k][:, 1].min() > 4000]
cells, may = [[] for _ in range(200)], [[] for _ in range(200)]   # (on a strip's edge: may be in both)
for k, c in enumerate(C):
    if k not in filler:
        for by, to in ((-.01, cells), (.1, may)):
            a0, a1 = c[:, 2].min() - by, c[:, 2].max() + by
            for q in s8._cells(a0, a1) if a0 <= a1 else ():   # (thinner than that: in one of the two is enough)
                if q < 200:
                    to[q].append(k)
idx = struct.unpack(f'<{len(d[1003]) // 2}H', d[1003])
for q in range(200):
    s, n = idx[2 * q], idx[2 * q + 1]
    got = idx[400 + s:400 + s + n]
    need(set(cells[q]) <= set(got) <= set(may[q]), f'index cell {q}: {sorted(set(cells[q]) ^ set(got))[:8]}')
listed = {v for v in idx[400:400 + max(idx[2 * q] + idx[2 * q + 1] for q in range(200))]}
need(all(k in listed for k in range(len(R)) if k not in filler), 'a solid is in no strip of the index')
used = 400 + max(idx[2 * q] + idx[2 * q + 1] for q in range(200))
need(not any(v & 0xFF == 0xFF for v in idx[:used]), 'the index holds a number ending in 0xFF')
for k, r in enumerate(R):
    M = r[:16].reshape(4, 4)
    need(np.allclose(M[:3, :3].T @ M[:3, :3], np.eye(3), atol=1e-3) and np.linalg.det(M[:3, :3]) > 0, f'solid {k}: frame')
    c = C[k]
    nn = np.cross(c[1] - c[0], c[2] - c[0])
    need(np.dot(nn, M[:3, 1]) > 0, f'solid {k}: wound the wrong way')
    need(k in filler or abs(c[:, 2]).max() <= 590, f'solid {k}: past z 590')
    need(abs(r[3] - c[:, 0].min()) < .02 and abs(r[7] - c[:, 0].max()) < .02, f'solid {k}: x range')
by_room, doors, last = {}, {}, None
for l in lines:
    if l[0] == 'room':
        last = int(l[1])
        by_room[last] = dict(area=[float(x) for x in l[7:11]], tri=(int(l[11]), int(l[12])), model=(int(l[2]), int(l[3])))
    elif l[0] == 'door':
        doors[int(l[1])] = (last, l)
for no, r in by_room.items():
    x0, x1, z0, z1 = r['area']
    mid = np.array([(x0 + x1) / 2, -10, (z0 + z1) / 2])
    walls = [k for k in range(r['tri'][0], r['tri'][1] + 1) if k not in filler]
    need(len(walls) >= 8, f'room {no}: {len(walls)} solids')
    for k in walls[-8:] if len(walls) == 8 else []:
        M = R[k][:16].reshape(4, 4)
        need(np.dot(C[k][0] - mid, M[:3, 1]) > 0, f'room {no}: outer wall {k} pushes out')


def inside(no, x, z, by, what):
    x0, x1, z0, z1 = by_room[no]['area']
    need(x0 + by <= x <= x1 - by and z0 + by <= z <= z1 - by, f'{what} at ({x}, {z}) is not inside room {no}')


def walls_of(no):
    """the room's solids from above: segments"""
    out = []
    for k in range(by_room[no]['tri'][0], by_room[no]['tri'][1] + 1):
        if k not in filler:
            c = C[k][:, [0, 2]]
            out.append(max(((c[a0], c[a1]) for a0, a1 in ((0, 1), (1, 2), (2, 0))), key=lambda e: np.linalg.norm(e[1] - e[0])))
    return np.array(out)


def away(w, x, z):
    a0, d0 = w[:, 0], w[:, 1] - w[:, 0]
    k = np.clip((((x, z) - a0) * d0).sum(1) / np.maximum((d0 * d0).sum(1), 1e-9), 0, 1)
    return np.linalg.norm(a0 + d0 * k[:, None] - (x, z), axis=1).min()


def crosses(w, p, q):
    p, q = np.array(p), np.array(q)
    side = lambda a0, b0, c0: (b0[..., 0] - a0[..., 0]) * (c0[..., 1] - a0[..., 1]) - (b0[..., 1] - a0[..., 1]) * (c0[..., 0] - a0[..., 0])
    a0, b0 = w[:, 0], w[:, 1]
    return ((side(a0, b0, p) * side(a0, b0, q) < 0) & (side(p, q, a0) * side(p, q, b0) < 0)).any()


for i, (no, l) in doors.items():
    need(int(l[2]) in doors, f'door {i} leads nowhere')
    need(doors.get(int(l[2]), (None, [0, 0, 0]))[1][2] == str(i), f'door {i}: the way back is another')
    inside(no, float(l[3]), float(l[5]), 7.9, f'door {i}')
    out = float(l[7])
    fx, fz = -math.sin(out), -math.cos(out)
    w, me = walls_of(no), (float(l[3]), float(l[5]))
    need(crosses(w, me, (me[0] + 9 * fx, me[1] + 9 * fz)), f'door {i}: no wall within 9 of it on its way out')
    need(away(w, *me) > 6.5, f'door {i}: {away(w, *me):.1f} from something solid')
    spots = [tuple(map(float, s.split(','))) for s in l[8].split(';')]
    need(len(spots) == 8, f'door {i}: {len(spots)} places')
    for s in spots:
        inside(no, *s, 8.9, f'door {i} arrival')
        need(away(w, *s) > 6.9, f'door {i} arrival at {s}: {away(w, *s):.1f} from something solid')
        need(not crosses(w, me, s), f'door {i} arrival at {s}: something solid between')
    close = min(math.dist(p, q) for n, p in enumerate(spots) for q in spots[:n])
    need(close > 8, f'door {i}: arrivals {close:.1f} apart')
first = int(man['hctp'])
starts = [tuple(map(float, s.split(','))) for s in man['start'].split(';')]
need(len(starts) == 15, f'{len(starts)} start places')
for s in starts:
    inside(first, s[0], s[1], 8, 'start')
    need(away(walls_of(first), s[0], s[1]) > 6.9, f'start place {s[:2]} in something solid')
for a0, a1 in ((0, 2), (2, 5), (5, 9), (9, 15)):
    q = starts[a0:a1]
    need(min(math.dist(p[:2], r[:2]) for n, p in enumerate(q) for r in q[:n]) > 14, f'start places {a0}-{a1} too close')
need(len(man['gimmick']) == 4, 'gimmick= name')
_, _, pk = G.find(os.path.join(mod, 'gimmick.pac'), b'GMGB', man['gimmick'].encode())
sub = {i: G.unpack(b) for i, b in f.pach_read(dict(f.pach_read(pk))[0])}
_, ents5, _ = G.bank_parse(sub[5])
need({e[2] for e in ents5} >= {12200, 12201, 12210, 12231}, 'common motions missing')
# ---- objects that react ('prop' + 'thing' lines): record, place, model and pictures in the package; walls their own
words = struct.unpack(f'<{len(sub[2]) // 4}f', sub[2])
moving = {r[0]: words[r[3]:r[3] + r[2]] for r in G.records(sub[0]) if r[1] != 0}
need(all(r[1] in (0, 23) for r in G.records(sub[0])), 'a hot spot is left in the package')
spots_ = G.unpack(dict(f.pach_read(sub[3]))[10000])
where = {struct.unpack_from('<I', spots_, 28 + 32 * k)[0]: struct.unpack_from('<3fI3f', spots_, 16 + 32 * k) for k in range(struct.unpack_from('<I', spots_, 0)[0])}
need(set(where) == set(moving), 'places and records of the objects differ')
shapes = {i: b for i, b in f.pach_read(sub[4])}
attr = lambda k: struct.unpack_from('<I', d[1004], 8 + 96 * k + 92)[0]
named, own, things = set(), set(), 0
last = None
for n, l in enumerate(lines):
    if l[0] == 'room':
        last, objects = int(l[1]), (int(l[4]), int(l[5]))
    if l[0] != 'prop':
        continue
    kv = dict(x.split('=', 1) for x in l[9:])
    ints = lambda k: [int(v) for v in kv.get(k, '').split(',') if v]
    recs, models, tris, box = ints('recs'), ints('m'), ints('tris'), [float(v) for v in kv['box'].split(',')]
    who = f'{l[1]} in room {last}'
    things += 1
    need(len(recs) == len(models) and ints('still') == recs[:1], f'{who}: records')
    need(all(objects[0] <= m <= objects[1] for m in models), f'{who}: a model outside its room\'s range')
    need(not named & set(recs) and not own & set(tris), f'{who}: shares a record or a wall')
    named |= set(recs)
    own |= set(tris)
    for r, m in zip(recs, models):
        if r not in moving or m not in shapes:
            need(False, f'{who}: record {r} or model {m} missing')
            continue
        need(moving[r][0] == m and moving[r][6] == 1, f'{who}: record {r}')
        need(np.allclose(where[r][:3], [float(v) for v in l[5:8]], atol=.01) and abs(where[r][5] - float(l[8])) < 1e-3, f'{who}: record {r} stands elsewhere')
        J = jboy.read(shapes[m])
        P = np.array([v[:3] for me in J.meshes for v in me.verts], float)
        need(abs(P[:, 1].max()) < .02, f'{who}: model {m} is not about its foot')
        need(all(t.encode() in shapes[0] for t in J.textures), f'{who}: a picture of model {m} is missing')
        if r == recs[0]:
            a0 = float(l[8])
            X, Z = P[:, 0] * math.cos(a0) + P[:, 2] * math.sin(a0) + float(l[5]), P[:, 2] * math.cos(a0) - P[:, 0] * math.sin(a0) + float(l[7])
            got = (X.min(), X.max(), P[:, 1].min() + float(l[6]), P[:, 1].max() + float(l[6]), Z.min(), Z.max())
            need(np.allclose(got, box, atol=.03), f'{who}: box {box} is not {np.round(got, 2)}')
    lo, hi = by_room[last]['tri']
    need(all(lo <= t <= hi and attr(t) == int(l[4]) for t in tris), f'{who}: a wall of something else')
    need(all(box[0] - .5 <= C[t][:, 0].min() and C[t][:, 0].max() <= box[1] + .5 and box[4] - .5 <= C[t][:, 2].min() and C[t][:, 2].max() <= box[5] + .5
             for t in tris), f'{who}: a wall away from it')
    t = lines[n + 1] if n + 1 < len(lines) else ['']
    need(t[0] == 'thing' and t[1] == l[1] and t[2] in ('break', 'tip', 'drop'), f'{who}: no thing line after it')
    opt = dict(x.split('=', 1) for x in t[3:])
    if 'leaves' in opt:
        need(opt['leaves'] in man.get('load_weapons', '').split(','), f'{who}: the weapon it leaves is not loaded')
    if 'se' in opt:
        se = [x for x in lines if x[0] == 'se' and x[1] == str(last) and x[2] == opt['se']]
        need(len(se) == 1 and os.path.exists(os.path.join(mod, se[0][4])), f'{who}: its sound')
need(set(moving) == named, 'an object in the package that no line names')
need(all(attr(k) == 0xFF or k in own for k in range(len(R)) if k not in filler), 'a wall of an object that no line names')
if things:
    print(f'objects that react {things}, models {len(moving)}, walls {len(own)}')
need(struct.unpack_from('<II', sub[1], 4) == (len(sub[0]) // 8, len(sub[2]) // 4), 'package counts')
for l in lines:
    if l[0] == 'amb':
        need(os.path.exists(os.path.join(mod, l[2])), f'{l[2]} missing')
if pic:
    from PIL import Image, ImageDraw
    im = Image.new('RGB', (420 * len(by_room), 420), 'white')
    dr = ImageDraw.Draw(im)
    for n, (no, r) in enumerate(by_room.items()):
        x0, x1, z0, z1 = r['area']
        k = 380 / max(x1 - x0, z1 - z0)
        p = lambda x, z: (420 * n + 20 + (x1 - x) * k, 20 + (z - z0) * k)   # (as the camera sees it: its right is -x)
        for q in range(r['tri'][0], r['tri'][1] + 1):
            if q not in filler:
                c = C[q]
                dr.line([p(v[0], v[2]) for v in (*c, c[0])], fill='black', width=3)
        for i, (rn, l) in doors.items():
            if rn == no:
                x, y = p(float(l[3]), float(l[5]))
                dr.ellipse((x - 6, y - 6, x + 6, y + 6), fill='red')
                dr.text((x + 8, y - 5), f'{i}>{l[2]}', fill='red')
                for s in l[8].split(';'):
                    x, y = p(*map(float, s.split(',')))
                    dr.ellipse((x - 3, y - 3, x + 3, y + 3), fill='blue')
        if no == first:
            for s in starts[:2]:
                x, y = p(s[0], s[1])
                dr.ellipse((x - 5, y - 5, x + 5, y + 5), fill='green')
                w = math.radians(s[2])
                dr.line((x, y, *p(s[0] - 12 * math.sin(w), s[1] - 12 * math.cos(w))), fill='green', width=2)
    im.save(pic)
# ---- effects: each fx line has its script in the pack, a picture (own or shared), the right memory sum
fx = [l.split() for l in open(os.path.join(mod, 'hctp.txt'), encoding='utf-8') if l.startswith('fx ')]
pack = dict(f.pach_read(f.unbpe(dict(f.pach_read(pk))[1])))
ids = [int(l[3]) for l in fx]
need(len(set(ids)) == len(ids), 'two fx lines share an effect id')
need(all(i < 255 for i in pack if i != 16000), 'effect id over 254')
tab = f.unbpe(pack[16000])
need(len(tab) >= 2 + 36 * tab[0], 'share table too short')
share = {}
for k in range(tab[0]):
    z, two, c, m = struct.unpack_from('<2H2f', tab, 2 + 36 * k)
    need(z == 0 and two == 2 and int(c) not in share, 'share table row')
    share[int(c)] = int(m)


def pictures(eid):
    d = dict(f.pach_read(f.unbpe(pack[eid])))
    if 1 not in d:
        return None
    b, out = d[1], []
    for k in range(struct.unpack_from('<I', b, 0)[0]):
        nm, kind, size, off = struct.unpack_from('<16s4s2I', b, 16 + 32 * k)
        need(kind == b'dds\0' and b[off:off + 4] == b'DDS ' and off + size <= len(b), f'effect {eid}: picture')
        out.append(nm.rstrip(b'\0'))
    return out


def script(eid):
    """walks the script; the head's size and memory are summed again (hctp_fx.write_prtc)"""
    d = dict(f.pach_read(f.unbpe(pack[eid])))[0]
    h = struct.unpack_from('<22I', d, 4)
    kind, blend = struct.unpack_from('<2I', d, 100)
    pool, n = struct.unpack_from('<2H', d, 124)
    at_, mem, vals, seen, tex, ends = 148, 0, 0, set(), None, []
    for _ in range(n):
        need(d[at_:at_ + 8] == b'cmd_chk\0', f'effect {eid}: command mark')
        c, st, en, cnt = struct.unpack_from('<4I', d, at_ + 8)
        body = at_ + 24
        extra, = struct.unpack_from('<I', d, body + 4 * cnt)
        if c == 22:
            tex = d[body:body + 16].rstrip(b'\0')
        if c == 0:
            ends.append(en)
        mem += (extra + 15) & ~15
        vals += 4 * cnt
        seen.add(c)
        at_ = body + 4 * cnt + 4
    mem += sum(({13: 4, 25: 4, 30: 4, 27: 8, 19: 4}.get(c, 0) * pool + 15) & ~15 for c in seen)
    need(d[at_:at_ + 8] == b'texture\0', f'effect {eid}: texture mark')
    need(d[at_ + 32:].rstrip(b'\0') == tex and len(d) == at_ + 48, f'effect {eid}: texture name')
    need(h[21] == mem and h[15] == n and h[16] == pool, f'effect {eid}: head {h[21]} for {mem}')
    need(h[1] == 288 + 336 + 48 * n + vals + 144 * pool + mem + 304 + (64 * pool if kind == 2 else 0), f'effect {eid}: size')
    need(ends == [0xFFFFFFFF], f'effect {eid}: an always-on effect ends')
    return tex, pool


for l, i in zip(fx, ids):
    need(len(l) == 9 and l[2] == '3', 'fx line')
    if i not in pack:
        need(False, f'effect {i} not in the pack')
        continue
    tex, pool = script(i)
    pics = pictures(i)
    if pics is None:
        need(i in share and share[i] in pack, f'effect {i}: a copy without a master')
        pics = pictures(share[i]) if i in share else []
    need(tex[:-4] in (pics or []), f'effect {i}: its picture {tex} is not there')
if fx:
    print('effects %d: ' % len(fx) + ' '.join('%d(%s)' % (i, 'own' if i not in share else 'of %d' % share[i]) for i in ids))
print('rooms %d, doors %d, solids %d (+%d fillers), arena %d bytes' % (len(by_room), len(doors), len(R) - len(filler), len(filler),
                                                                      os.path.getsize(os.path.join(mod, 'arena.pac'))))
for b, n in collections.Counter(bad).items():
    print('FAULT', b)
print('OK' if not bad else f'{len(bad)} FAULTS')
sys.exit(bool(bad))
