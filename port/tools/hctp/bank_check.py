"""Every act, effect and sound a built HCTP room can ask for, against what its mod holds.

    py bank_check.py <mod folder> [<mod folder> ...] [--src <port/src/hctp>] [--unpacked <HCTP unpacked folder>]

What the core can start (port/src/hctp, comments stripped): RoomKey(n) -> 12600 + n - 12000, HighKey(n) -> 12800 +
n - 12500, the k... act constants of hctp.h (12000-15999) where a file uses them, and every bank key 12500-12999
written as a number in a table (wall climbs, falls, ...). A room file (room30.cpp ...) counts for its own room
(room35.cpp for 35 and 36), the shared files for every room; a world counts for the rooms it holds (hctp=). From
the mod's hctp.txt: 'key' lines, the p= acts of HCTP 12000-12099 (RoomKey(Param(...))), the fx effect ids (slot 3:
the room's own pack, gimmick.pac entry 1) and the sound files.

A key is there when the room bank (gimmick.pac entry 0 sub 5) has the track the core starts, (x 0, y 0) with
frames > 0 (x = the act's variant, y = the actor); a pair act (StartPair) needs (0, 0) and (0, 1). HCTP plays some
acts only as variants x 110-112: those show as 'HCTP lacks' x 0. For a missing key the HCTP act it comes from is looked up in the player's HCTP
banks (MOT_GAME *.bin and the room's 50102): 'HCTP has it' = the converter left it out (an error); 'HCTP lacks it'
= no data on the disc (a warning: the core must not rely on it).

Exit code: 1 when anything HCTP has is missing (or an fx id / sound file is), else 0.
"""
import glob
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, 'mot'))
import svrfmt as f  # noqa: E402
import svr08_gimmick as G  # noqa: E402

SRC = os.path.normpath(os.path.join(HERE, '..', '..', 'src', 'hctp'))
ROOM_FILE = {'room30.cpp': (30,), 'room31.cpp': (31,), 'room32.cpp': (32,), 'room33.cpp': (33,),
             'room35.cpp': (35, 36), 'room_svr.cpp': ()}   # (room_svr: the first SvR's rooms, not HCTP's)
ALL = (30, 31, 32, 33, 34, 35, 36)


def strip_comments(t):
    t = re.sub(r'/\*.*?\*/', ' ', t, flags=re.S)
    return re.sub(r'//[^\n]*', ' ', t)


def core_keys(src=SRC):
    """-> {bank key: {'rooms': set, 'why': set, 'pair': bool}}"""
    out = {}

    def add(key, rooms, why, pair=False):
        e = out.setdefault(key, {'rooms': set(), 'why': set(), 'pair': False})
        e['rooms'] |= set(rooms)
        e['why'].add(why)
        e['pair'] |= pair

    files = {os.path.basename(p): strip_comments(open(p, encoding='utf-8', errors='replace').read())
             for p in glob.glob(os.path.join(src, '*.cpp')) + glob.glob(os.path.join(src, '*.h'))}
    consts = {}
    for name, val in re.findall(r'\b(k[A-Z]\w*)\s*=\s*(\d{5})\b', files.get('hctp.h', '')):
        if 12000 <= int(val) < 16000 and name not in ('kRoomAct', 'kSvrAct'):
            consts[name] = int(val)
    for fn, t in files.items():
        rooms = ROOM_FILE.get(fn, ALL)
        if not rooms:
            continue
        for stmt in re.split(r';', t):
            pair = 'StartPair' in stmt
            for n in re.findall(r'RoomKey\(\s*(\d{5})', stmt):
                if 12000 <= int(n) < 12100:
                    add(12600 + int(n) - 12000, rooms, f'{fn} RoomKey({n})', pair)
            for n in re.findall(r'HighKey\(\s*(\d{5})', stmt):
                add(12800 + int(n) - 12500, rooms, f'{fn} HighKey({n})', pair)
            for name, v in consts.items():
                if fn != 'hctp.h' and re.search(r'\b%s\b' % name, stmt):
                    add(v, rooms, f'{fn} {name}', pair)
            for n in re.findall(r'(?<![\w.])(12[5-9]\d\d)(?![\w.])', stmt):
                if fn == 'hctp.h' or int(n) % 100 == 0:   # (constants are taken by their uses; x00 = a key base)
                    continue
                if 'RoomKey(' + n not in stmt and 'HighKey(' + n not in stmt and 'SvrAct(' not in stmt:
                    add(int(n), rooms, f'{fn} {n}', pair)
    return out


def mod_bank(moddir):
    man = dict(l.strip().split('=', 1) for l in open(os.path.join(moddir, 'manifest.txt')) if '=' in l)
    (h, g, t), _, pk = G.find(os.path.join(moddir, 'gimmick.pac'), b'GMGB', man.get('gimmick', '78H3').encode())
    top = dict(f.pach_read(pk))
    sub = {i: G.unpack(b) for i, b in f.pach_read(top[0])}
    _, ents, _ = G.bank_parse(sub[5])
    bank = {}
    for e in ents:
        y, x, key, off, frames = e[:5]   # (entry: actor, variant, key - the core's (key, x, y) = (key, variant, actor))
        bank.setdefault(key, []).append((x, y, frames))
    fx = set()
    if 1 in top:
        try:
            fx = {i for i, _ in f.pach_read(f.unbpe(top[1]))}
        except Exception:
            fx = {i for i, _ in f.pach_read(top[1])}
    return man, bank, fx


def hctp_acts(unpacked, room):
    """{HCTP act id} the disc's banks hold (MOT_GAME and the room's 50102), and {50102 act n}"""
    import hmot
    have, objs = set(), set()
    for p in glob.glob(os.path.join(unpacked, 'm', 'MOT_GAME', '*.bin')):
        try:
            _, ents = hmot.read_bank(open(p, 'rb').read())
        except Exception:
            continue
        have |= {(e['id'], e['x'], e['y']) for e in ents if e['data']}
    p = os.path.join(unpacked, 'bg', 'stg_00%d' % room, '50102.bin')
    if os.path.exists(p):
        _, ents = hmot.read_bank(open(p, 'rb').read())
        objs = {(e['id'], e['x'], e['y']) for e in ents if e['data']}
    return have, objs


def origin(key):
    """bank key -> ('HCTP act', n) / ('object act', n) / ('2011', key)"""
    if 12600 <= key < 12700:
        return 'act', 12000 + key - 12600
    if 12800 <= key < 12900:
        return 'act', 12500 + key - 12800
    if 12900 <= key < 12920:
        return 'act', 15900 + key - 12900
    if 12700 <= key < 12800:
        return 'obj', key - 12700
    if key == 12970:   # (build_room.py FALL_KEY: only variants 110-112)
        return 'act', 683
    return '2011', key


def check(moddir, unpacked, keys):
    man, bank, fx = mod_bank(moddir)
    rooms = {int(man.get('hctp', 0))}
    txt = open(os.path.join(moddir, 'hctp.txt')).read().splitlines()
    for l in txt:    # (a world: its rooms)
        p = l.split()
        if p and p[0] == 'room' and len(p) > 1 and p[1].isdigit():
            rooms.add(int(p[1]))
    need = {k: dict(v, why=set(v['why'])) for k, v in keys.items() if v['rooms'] & rooms}
    for l in txt:
        p = l.split()
        if not p:
            continue
        if p[0] == 'key' and len(p) > 1:
            need.setdefault(int(p[1]), {'rooms': rooms, 'why': set(), 'pair': False})['why'].add('hctp.txt key')
        if p[0] == 'prop':
            for q in p:
                if q.startswith('p='):
                    for v in q[2:].split(','):
                        try:
                            n = float(v)
                        except ValueError:
                            continue
                        if n == int(n) and 12000 <= n < 12100:
                            need.setdefault(12600 + int(n) - 12000, {'rooms': rooms, 'why': set(), 'pair': False})[
                                'why'].add(f'hctp.txt {p[1]} p=')
    errors, warns, ok = [], [], 0
    hav = {r: hctp_acts(unpacked, r) for r in rooms if r} if unpacked else {}
    for key in sorted(need):
        e = need[key]
        tr = bank.get(key, [])
        if 12920 <= key < 12940 and not any(l.startswith('prop door') for l in txt):
            continue   # (door leaf keys: rooms with door leaves)
        good = {(t[0], t[1]) for t in tr if t[2] > 0}
        want = {(0, 0), (0, 1)} if e['pair'] else {(0, 0)}
        if want <= good:
            ok += 1
            continue
        what = 'no track' if not tr else 'no (x, y) %s (has %s)' % (sorted(want - good), sorted(good))
        kind, n = origin(key)
        src = ''
        if unpacked and kind != '2011':
            has = all(any(((n,) + xy in hav[r][0]) if kind == 'act' else ((n,) + xy in hav[r][1]) for r in hav)
                      for xy in want - good)
            src = ('HCTP has %s %d' if has else 'HCTP lacks %s %d') % ('act' if kind == 'act' else 'object act', n)
            line = f'  {key}: {what} - {src} - asked by {"; ".join(sorted(e["why"]))}'
            (errors if has else warns).append(line)
        else:
            warns.append(f'  {key}: {what} - {"2011 bank key" if kind == "2011" else "?"} - asked by {"; ".join(sorted(e["why"]))}')
    for l in txt:
        p = l.split()
        if p and p[0] == 'fx' and len(p) > 3 and p[2] == '3' and int(p[3]) not in fx:
            errors.append(f'  fx row {p[1]}: effect {p[3]} not in the room pack')
        if p and p[0] == 'sound' and len(p) > 2 and not os.path.exists(os.path.join(moddir, p[2])):
            errors.append(f'  sound {p[1]}: {p[2]} missing')
        if p and p[0] == 'se' and len(p) > 4 and not os.path.exists(os.path.join(moddir, p[4])):
            errors.append(f'  se {p[1]} {p[2]}.{p[3]}: {p[4]} missing')
        if p and p[0] == 'amb' and len(p) > 2 and not os.path.exists(os.path.join(moddir, p[2])):
            errors.append(f'  amb {p[1]}: {p[2]} missing')
        if p and p[0] == 'music' and len(p) > 1:
            md = os.path.normpath(os.path.join(moddir, p[1]))
            miss = [n for n in ['music.txt'] + ['bgm%02d.mp3' % k for k in range(16)] if not os.path.exists(os.path.join(md, n))]
            if miss:
                errors.append(f'  music {p[1]}: {", ".join(miss[:4])}{" ..." if len(miss) > 4 else ""} missing')
    # (an actse key whose (room, se, variant) has no 'se' line is silent in HCTP too: info, not a fault)
    have = {(int(p[1]), int(p[2]), int(p[3])) for p in (l.split() for l in txt) if p and p[0] == 'se' and len(p) > 4}
    hv = {(se, v) for _, se, v in have}
    silent = sorted(k for k in {(int(p[3]), int(p[4])) for p in (l.split() for l in txt) if p and p[0] == 'actse'
                                and len(p) > 4} if k not in hv and (k[0], 0) not in hv)   # (HCTP: variant or 0)
    if silent:
        print('bank check info: actse keys with no sample (silent in HCTP): %s' % ' '.join('%d.%d' % s for s in silent),
              file=sys.stderr)
    return ok, errors, warns


def gate(moddir, unpacked):
    """the converter's last step (build_room / build_world): print the check, fail on anything missing that HCTP
    has. Without the core's sources (a player's install) only hctp.txt's own keys, fx and sounds are checked."""
    keys = core_keys() if os.path.isdir(SRC) else {}
    ok, errors, warns = check(moddir, unpacked, keys)
    for l in warns:
        print('bank check warn' + l, file=sys.stderr)
    if errors:
        raise SystemExit('bank check: %d missing that HCTP has:\n%s' % (len(errors), '\n'.join(errors)))
    print(f'bank check: {ok} keys there, {len(warns)} HCTP lacks', file=sys.stderr)


def main():
    a = sys.argv[1:]
    src = a[a.index('--src') + 1] if '--src' in a else SRC
    unp = a[a.index('--unpacked') + 1] if '--unpacked' in a else os.environ.get('HCTP_UNPACKED', '')
    mods = [x for i, x in enumerate(a) if not x.startswith('--') and (i == 0 or a[i - 1] not in ('--src', '--unpacked'))]
    keys = core_keys(src)
    bad = 0
    for m in mods:
        ok, errors, warns = check(m, unp, keys)
        print(f'{os.path.basename(os.path.normpath(m))}: {ok} keys there, {len(errors)} missing that HCTP has, '
              f'{len(warns)} HCTP lacks')
        for l in errors:
            print('ERROR' + l)
        for l in warns:
            print('warn ' + l)
        bad += len(errors)
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
