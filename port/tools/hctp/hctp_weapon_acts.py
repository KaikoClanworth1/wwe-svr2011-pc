"""HCTP's weapon classes and their acts, listed from the player's disc (nothing of the disc is written but the list).

    py hctp_weapon_acts.py <disc image> [--pac11 <2011 game folder>] [--class n,...] [--events]

  prop    M.PAC WPON/PROP: {model, class, sound, sound, hit spheres (x, y, z, r)} - model = weapon id x 10 (+ variant)
  acts    M.PAC MOT/GAME bank 4, ids 15000-15999, key = act << 16 | class << 8 | track
          (track 0 the man, 1 the weapon - in an act with a victim 1 the victim and 2 the weapon)
  --pac11 beside each class, what 2011's own bank of the matching type has (m.pac MOT/WE00, key = id, x = type, y)
  --events the event ops of each track (op: how many), to compare the two games' hit windows

With HCTP_DISC_CACHE=<folder> the disc parts read are kept there (disc_cache.py).
re_weapons.md has what the classes are and which 2011 type each goes with (TYPE11 below).
"""
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE]
import discfs  # noqa: E402
import hctp_motion as hmot  # noqa: E402
import hctp_unpack  # noqa: E402
import svrfmt  # noqa: E402
import ymks  # noqa: E402

# HCTP class -> the 2011 weapon type with the same code family (re_weapons.md 3)
TYPE11 = {0: 33, 2: 2, 3: 3, 11: 5, 13: 37, 15: 15, 16: 3, 1: 14, 4: 44}
BANK = 4


def open_disc(path):
    d = discfs.open(path)
    folder = os.environ.get('HCTP_DISC_CACHE')
    if folder:
        import disc_cache
        return d, disc_cache.Cached(d, folder)
    return d, d


def prop(disc):
    """WPON/PROP rows: [(model, class, se1, se2, [(x, y, z, r)], note)]"""
    text = hctp_unpack.unbpe(hctp_unpack.pac(hctp_unpack.entry(disc, 'PAC/M.PAC', 'WPON', 'PROP'))[0][1]).decode('cp932', 'replace')
    out = []
    for line in text.splitlines():
        if not line.startswith('{'):
            continue
        body, _, note = line.partition('}')
        nums = [float(v) for v in body.replace('{', ' ').replace('(', ' ').replace(')', ' ').replace(',', ' ').split()]
        sp = [tuple(nums[4 + 4 * k:8 + 4 * k]) for k in range((len(nums) - 4) // 4)]
        out.append((int(nums[0]), int(nums[1]), int(nums[2]), int(nums[3]), [s for s in sp if s[3]], note.strip('/ ')))
    return out


def game_bank_raw(disc, n=BANK):
    """MOT/GAME bank n's bytes"""
    raw = hctp_unpack.entry(disc, 'PAC/M.PAC', 'MOT', 'GAME')
    return hctp_unpack.unbpe(dict(hctp_unpack.pac(raw))[n])


def game_bank(disc, n=BANK):
    """-> (event sizes T, entries) of MOT/GAME bank n"""
    return hmot.read_bank(game_bank_raw(disc, n))


def class_acts(entries):
    """{class: {act: {track: entry}}} of the weapon acts"""
    out = collections.defaultdict(lambda: collections.defaultdict(dict))
    for e in entries:
        if 15000 <= e['id'] < 16000:
            out[e['x']][e['id']][e['y']] = e
    return out


def _unpack(b):
    for _ in range(3):
        if b[:3] == b'BPE':
            b = svrfmt.unbpe(b)
    return b


def mot11(pac11, name=b'WE00'):
    """{type: 2011 bank} of m.pac MOT/<name>"""
    return {i: ymks.read_bank(b) for i, b in raw11(pac11, name).items()}


def raw11(pac11, name=b'WE00'):
    """{type: its bank's bytes, unpacked} (read by m.pac's directory: the file is 300 MB)"""
    path = os.path.join(pac11, 'pac', 'm.pac')        # (the game folder, or its pac folder as the room tools take it)
    with open(path if os.path.exists(path) else os.path.join(pac11, 'm.pac'), 'rb') as f:
        h = f.read(0x4000)
        p = 0x800
        while p < 0x4000 and h[p:p + 4] != bytes(4):
            typ = h[p:p + 4]
            cnt = (struct.unpack_from('<I', h, p + 4)[0] & 0xFFFF) // 3
            p += 12
            for _ in range(cnt):
                sec, sz = struct.unpack_from('<II', h, p + 4)
                if typ == b'MOT ' and h[p:p + 4] == name:
                    f.seek(0x4000 + sec * 0x800)
                    raw = _unpack(f.read(sz * 0x100))
                    return {i: _unpack(b) for i, b in svrfmt.pach_read(raw) if i < 1000}
                p += 12
    raise ValueError('no MOT/%s in m.pac' % name.decode())


def ops_h(data, T):
    c = collections.Counter()
    for _, r in hmot.records(data):
        ev = ymks.split_record(r)[0]
        for op, _a in ymks.parse_events(ev, T)[0]:
            c[op] += 1
    return dict(sorted(c.items(), key=str))


def ops_11(data, T):
    c = collections.Counter()
    for it in ymks.parse_stream(data).items:
        if it[0] != 'rec':
            continue
        ev = ymks.split_record(it[1])[0]
        for op, _a in ymks.parse_events(ev, T)[0]:
            c[op] += 1
    return dict(sorted(c.items(), key=str))


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    pac11 = a[a.index('--pac11') + 1] if '--pac11' in a else None
    want = [int(v) for v in a[a.index('--class') + 1].split(',')] if '--class' in a else None
    events = '--events' in a
    raw, disc = open_disc(a[0])
    with raw:
        rows = prop(disc)
        T, ents = game_bank(disc)
    print('| model | class | sounds | spheres x, y, z, r | note |\n|---|---|---|---|---|')
    for m, c, s1, s2, sp, note in rows:
        print('| %d | %d | %d, %d | %s | %s |' % (m, c, s1, s2, ' '.join('(%g, %g, %g, %g)' % s for s in sp), note))
    acts = class_acts(ents)
    b11 = mot11(pac11) if pac11 else {}
    for c in sorted(acts):
        if want and c not in want:
            continue
        t11 = TYPE11.get(c)
        own = {}
        if t11 in b11:
            for e in b11[t11].entries:
                if e['x'] == t11:
                    own.setdefault(e['id'], {})[e['y']] = e
        print('\n### class %d%s\n' % (c, ' (2011 type %d)' % t11 if t11 in b11 else ''))
        print('| act | HCTP tracks: frames | 2011 tracks: frames |' + (' HCTP events | 2011 events |' if events else ''))
        print('|---|---|---|' + ('---|---|' if events else ''))
        for act in sorted(set(acts[c]) | set(own)):
            h = acts[c].get(act, {})
            s = own.get(act, {})
            line = '| %d | %s | %s |' % (act, ' '.join('%d:%d' % (y, h[y]['frames']) for y in sorted(h)) or '-',
                                         ' '.join('%d:%d' % (y, s[y]['frames']) for y in sorted(s)) or '-')
            if events:
                line += ' %s | %s |' % (ops_h(h[0]['data'], T) if 0 in h else '', ops_11(s[0]['data'], b11[t11].T) if 0 in s else '')
            print(line)


if __name__ == '__main__':
    main()
