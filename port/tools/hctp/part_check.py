"""Every part of a built mod's props on the bone HCTP has it on, and the door leaves posed by their built keys.

    py part_check.py <mod folder> [...] [--unpacked <HCTP unpacked folder>]

2011's palette entry p is node p - 1 (hctp2jboy.palette_from_1) and its node k plays track bone k; HCTP's track bone k
is the yobj's node k + 1 (behind the model's own node). For each prop / door model of hctp.txt: the set of points each
bone moves, by the bone's name, against the disc's yobj. For each door: the leaf's free edge at the rest key (shut:
every point within 1.2 of the frame's plane) and at its widest. Exit code 1 on any difference.
"""
import math
import os
import re
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..'), os.path.join(HERE, 'mot'), os.path.join(HERE, 'test')]
import svrfmt as f  # noqa: E402
import svr08_gimmick as G  # noqa: E402
import roomdata as R  # noqa: E402
import view as V  # noqa: E402
import yobj  # noqa: E402


def parts_2011(J):
    """{node name: {rounded points}} as 2011 reads it"""
    out = {}
    for s in J.meshes:
        for v, (b, w) in zip(s.verts, s.weights[0]):
            k = (s.palette[b[0]] if b[0] < len(s.palette) else 0) - 1
            name = J.nodes[k]['name'] if 0 <= k < len(J.nodes) else 'none'
            out.setdefault(name, set()).add(tuple(round(x, 1) + 0.0 for x in v[:3]))
    return out


def parts_hctp(M):
    out = {}
    for m in M.meshes:
        used = {v[0] & 0xffff for s in m['subs'] for st in s['strips'] if len(st) > 2 for v in st}
        for i in used:
            n = int(m['node'][i]) if m.get('node') is not None and i < len(m['node']) else 0
            name = M.nodes[n]['name'][:15]
            if n == 0 and len(M.nodes) > 1 and M.nodes[1]['name'] == 'root':
                name = 'root'
            out.setdefault(name, set()).add(tuple(round(float(x), 1) + 0.0 for x in m['pos'][i][:3]))
    return out


def track_turns(bank, key):
    """[(frame, {bone: y turn, radians})] of an object track of the built bank"""
    _, ents, data = G.bank_parse(bank)
    e = next(e for e in ents if e[2] == key)
    p, nf, out = e[3], 0, []
    while nf < e[4] and p < len(data):
        c = data[p]
        if c < 0x60:
            p, nf = p + 1, nf + c
            continue
        n, h = (struct.unpack_from('<H', data, p + 1)[0], 3) if c == 0x60 else (c - 0x60, 1)
        r = data[p + h:p + h + n]
        p, nf = p + h + n, nf + 1
        if not r or r[0] & 0x80:
            continue
        q, turns = 0, {}
        while q < len(r) and r[q] == 0x75:
            m, o = r[q + 8] | r[q + 9] << 8 | r[q + 10] << 16, q + 11
            for k in range(21):
                if m >> k & 1:
                    turns[k] = struct.unpack_from('<h', r, o + 2)[0] * math.tau / 65536
                    o += 6
            q = o
        if turns:
            out.append((nf - 1, turns))
    return out


def posed(J, turns):
    """points by node name, each turned about its node (the leaves' nodes hang straight on a still root)"""
    out = {}
    for s in J.meshes:
        for v, (b, w) in zip(s.verts, s.weights[0]):
            k = s.palette[b[0]] - 1
            t, a = J.nodes[k]['t'], turns.get(k, 0.0)
            x, z = v[0] - t[0], v[2] - t[2]
            out.setdefault(J.nodes[k]['name'], []).append((t[0] + x * math.cos(a) + z * math.sin(a), v[1],
                                                           t[2] - x * math.sin(a) + z * math.cos(a)))
    return {k: np.array(v) for k, v in out.items()}


def check(moddir, unpacked):
    man = R.manifest(moddir)
    bad, n = [], 0
    objs, _ = V.gimmick_models(moddir, man)
    pk = G.find(os.path.join(moddir, 'gimmick.pac'), b'GMGB', man.get('gimmick', '78H3').encode())[2]
    bank = G.unpack(dict(f.pach_read(dict(f.pach_read(pk))[0]))[5])
    model_of = {o['rec']: o['model'] for o in R.gimmick_objects(moddir, man)}
    rooms = range(30, 37)   # (a world's manifest names its first room only)
    for line in open(os.path.join(moddir, 'hctp.txt'), encoding='utf-8', errors='replace'):
        w = line.split()
        if not w or w[0] != 'prop':
            continue
        recs = [int(x) for x in re.search(r'recs=([\d,]*)', line).group(1).split(',') if x]
        door = w[1].startswith('door') and w[3] == 'door'
        for mid, rec in zip([int(x) for x in w[2].split(',')] if door else [], recs):
            src = next((p for r in rooms for p in [os.path.join(unpacked, 'bg', 'stg_00%d' % r, '%05d.yobj' % mid)]
                        if os.path.exists(p)), None)
            J = objs[model_of[rec]]
            n += 1
            if parts_2011(J) != parts_hctp(yobj.read(open(src, 'rb').read())):
                bad.append(f'{w[1]}: parts on other bones than HCTP')
            rest, act = {3040: (12936, 12922), 3050: (12936, 12922), 3020: (12937, 12920), 3030: (12937, 12927)}[mid]
            shut = posed(J, track_turns(bank, rest)[0][1])
            off = max(float(np.abs(P[:, 2]).max()) for P in shut.values())
            if off > 1.3:
                bad.append(f'{w[1]}: shut, a part stands {off:.1f} out of the frame')
            wide = max(track_turns(bank, act), key=lambda t: sum(abs(v) for v in t[1].values()))
            print(f'  {w[1]} shut within {off:.1f}; widest at frame {wide[0]}:',
                  {k: 'x %.1f..%.1f z %.1f..%.1f' % (P[:, 0].min(), P[:, 0].max(), P[:, 2].min(), P[:, 2].max())
                   for k, P in posed(J, wide[1]).items()})
    # the props: by the disc model of the same name
    disc, names = {}, {J.name for J in objs.values()}
    for r in rooms:
        d = os.path.join(unpacked, 'bg', 'stg_00%d' % r, '50101')
        for p in sorted(os.listdir(d)) if os.path.isdir(d) else ():
            if p.endswith('.yobj'):
                M = yobj.read(open(os.path.join(d, p), 'rb').read())
                if M.name[:15] in names:
                    disc.setdefault(M.name[:15], []).append((p, parts_hctp(M)))
    for i, J in sorted(objs.items()):
        c = disc.get(J.name)
        if not c or len(J.nodes) < 2:
            continue
        n += 1
        mine = parts_2011(J)
        if not any(mine == q for _, q in c):
            bad.append(f'model {i} {J.name} ({c[0][0]}): parts on other bones than HCTP')
    return n, bad


if __name__ == '__main__':
    a = sys.argv[1:]
    un = a.pop(a.index('--unpacked') + 1) if '--unpacked' in a else 'D:/Xbox Games Ports/HCTP Extract/_unpacked'
    fail = 0
    for d in [x for x in a if x != '--unpacked']:
        n, bad = check(d, un)
        print(f'{os.path.basename(d)}: {n} moving models, {len(bad)} wrong')
        for b in bad[:12]:
            print('   ', b)
        fail |= bool(bad)
    sys.exit(fail)
