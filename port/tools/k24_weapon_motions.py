#!/usr/bin/env python3
"""A weapon mod's own motions (port/docs/K24_WEAPON_MOTION_DESIGN.md), the Python side.

A match loads motions only for some weapon types (m.pac MOT/WEAP in Extreme Rules, MOT/WEAT in a plain match);
a type they lack - the dumbbell's 58 - plays the steel chair's, 27 cm from the hand. A mod that brings its
motions does not depend on that. Its set is

  base   2011's own keys of the like= weapon's type, from the PLAYER'S m.pac (MOT/WE00, which has every type).
         Game data: read at install on each PC, never put into the mod's files.
  own    the mod's own keys (motions.txt + files in the mod's folder); each replaces the base's key of that id
         and track.

motions.txt, one item a line:
  base like
  motion <id> <y> <frames> <file>

This file reads the base, makes a hold key (the weapon track of the hold 15020: one key, the weapon's place
and turn in the hand), and lists what a mod's set comes to on this PC - the reference for the install step.
Nothing here writes into the game's folder.

  k24_weapon_motions.py types  <game>                  the weapon types each bank has
  k24_weapon_motions.py base   <game> <like id>        the like's type and its keys in WE00
  k24_weapon_motions.py hold   <mod dir> <game> [--place x y z] [--turn x y z]
                                                        write the mod's own hold key (default: the like's)
  k24_weapon_motions.py set    <mod dir> <game>        the mod's whole set on this PC, and its key for online
"""
import argparse
import hashlib
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import svr10_moves as SM   # noqa: E402
import svrfmt              # noqa: E402
import ymks                # noqa: E402

HOLD = 15020
BANKS = (b'WEAP', b'WEAT', b'WEPB', b'WE00')


def _mot(game):
    return SM.read_epac(os.path.join(game, 'pac', 'm.pac'))[1]


def bank_types(game):
    """{bank name: sorted weapon types with a bank of their own}"""
    g = _mot(game)
    out = {}
    for nm in BANKS:
        kids = dict(svrfmt.pach_read(SM.unpack(SM.entry_get(g, b'MOT ', nm))))
        out[nm.decode()] = sorted(k for k in kids if k < 1000)
    return out


MATCH_BANKS = ('WEAP', 'WEAT', 'WEPB')


def base_refusal(game, wtype):
    """Why "base like" can't be written for this type, or ''. A type no match loads (the dumbbell's 58, the bat's
    21, the tire's 41, 37 ...) has a set in WE00 that no match has ever played: the dumbbell's pick-up 15080 there
    walks the man 3.5 units the wrong way (run of 23 Dec). Such a mod brings only the motions it replaces; the rest
    stays the steel chair's, as the game's own weapon of that type plays."""
    types = bank_types(game)
    if any(wtype in types.get(nm, ()) for nm in MATCH_BANKS):
        return ''
    return ('"base like" refused: no match loads motions for type %d, so its set in WE00 is unproven (its pick-up '
            'is known wrong for type 58). Leave the line out: the mod brings only its own motions and the rest '
            'stays the steel chair\'s.' % wtype)


def start_lines(game, wtype):
    """A new motions.txt: with the base only for a type a match loads."""
    return [] if base_refusal(game, wtype) else ['base like']


def weapon_type(game, weapon_id):
    """A stock weapon's type (the x its motions go by): the settings table 0x9C41 in bgEtc.pac STG/WPON."""
    data = open(os.path.join(game, 'pac', 'bg', 'bgEtc.pac'), 'rb').read()
    for typ, ents in svrfmt.epac_read(data)[1]:
        if typ.strip() != b'STG':
            continue
        for nm, blob in ents:
            if nm.split(b'\0')[0] != b'WPON':
                continue
            t = dict(svrfmt.pach_read(blob)).get(0x9C41)
            if t is None:
                continue
            if t[:4] == b'BPE ':
                t = svrfmt.unbpe(t)
            start, size = struct.unpack_from('<II', t, 0x0C)
            count = struct.unpack_from('<I', t, 0x1C)[0]
            for k in range(count):
                model, wtype = struct.unpack_from('<HH', t, start + k * size)
                if model == weapon_id * 10:
                    return wtype
    raise ValueError('weapon %d is not in the settings table' % weapon_id)


def base_keys(game, wtype):
    """2011's own keys of one weapon type from MOT/WE00 -> (the bank's event-size table, [entry]); entries as
    ymks.read_bank gives them (id, x, y, frames, data), the end mark left out."""
    kids = dict(svrfmt.pach_read(SM.unpack(SM.entry_get(_mot(game), b'MOT ', b'WE00'))))
    if wtype not in kids:
        raise ValueError('MOT/WE00 has no weapon type %d' % wtype)
    b = ymks.read_bank(SM.unpack(kids[wtype]))
    return b.T, [e for e in b.entries if e['id'] < 16000]


def hold_read(data):
    """The hold key's stream -> (event bytes, place (x, y, z) in 0.01 units, turn (x, y, z) in degrees)."""
    recs = [it for it in ymks.parse_stream(data).items if it[0] == 'rec']
    if len(recs) != 1:
        raise ValueError('a hold key has one record, this has %d' % len(recs))
    ev, pose = ymks.split_record(recs[0][1])
    if len(pose) != 22 or pose[0] != 0 or pose[8] != 0x7f:
        raise ValueError('not the hold key form (bone 0 turn, then a place): %s' % pose.hex())
    turn = tuple(v * 360.0 / 65536 for v in struct.unpack_from('<3h', pose, 2))
    return bytes(ev), struct.unpack_from('<3f', pose, 10), turn


def hold_write(events, place, turn):
    """The hold key as the game has it: one record - the events, bone 0's turn, the place."""
    code = [int(round(a * 65536 / 360.0)) for a in turn]
    pose = bytes([0, 0]) + struct.pack('<3h', *[ymks.s16(c & 0xFFFF) for c in code])
    pose += bytes([0x7f, 0]) + struct.pack('<3f', *place)
    return ymks.build_stream(ymks.make_stream([(0, ymks.join_record(events, pose))], 1))


def manifest(mod_dir):
    out = {}
    for line in open(os.path.join(mod_dir, 'manifest.txt'), encoding='utf-8'):
        if '=' in line:
            k, v = line.strip().split('=', 1)
            out[k.strip()] = v.strip()
    return out


def own_keys(mod_dir):
    """motions.txt -> (base wanted?, {(id, y): (frames, bytes)}, the bytes the online key is made of)."""
    path = os.path.join(mod_dir, 'motions.txt')
    if not os.path.exists(path):
        return False, {}, b''
    base, own, h = False, {}, hashlib.sha1()
    for line in open(path, encoding='utf-8'):
        p = line.split('#')[0].split()
        if not p:
            continue
        if p[0] == 'base' and p[1:] == ['like']:
            base = True
            h.update(b'base like\n')
        elif p[0] == 'motion' and len(p) == 5:
            mid, y, frames = int(p[1]), int(p[2]), int(p[3])
            data = open(os.path.join(mod_dir, p[4]), 'rb').read()
            own[(mid, y)] = (frames, data)
            h.update(('motion %d %d %d ' % (mid, y, frames)).encode() + hashlib.sha1(data).digest())
        else:
            raise ValueError('motions.txt: not understood: ' + line.strip())
    return base, own, h.digest()


def track_refusal(d, frames, T):
    """The game's own check of a mod's track (move_packs.cpp WeaponTrackOk), line by line: '' or why not."""
    if not d or len(d) > 512 * 1024:
        return 'its size (%d bytes)' % len(d)
    if not 1 <= frames <= 3600:
        return 'its length (%d frames)' % frames
    keys, p = 0, 0
    while p < len(d):
        b = d[p]
        if b < 0x60:
            keys += b
            p += 1
            continue
        if b == 0x60:
            if p + 3 > len(d):
                return "a record's size is cut off"
            size = d[p + 1] | d[p + 2] << 8
            p += 3
        else:
            size = b - 0x60
            p += 1
        if not size:
            return 'an empty record'
        if p + size > len(d):
            return "a record runs past the file's end"
        if d[p] & 0x80:
            end = p + 1 + (d[p] & 0x7F)
            if end > p + size:
                return "a key's events run past its record"
            q = p + 1
            while q < end:
                n = T[d[q]]
                if not n or q + n > end:
                    return "an event the game doesn't know (%d)" % d[q]
                q += n
        keys += 1
        p += size
    if keys != frames:
        return 'it has %d keys, motions.txt says %d' % (keys, frames)
    return ''


def mod_set(mod_dir, game):
    """What the mod's motions come to on this PC: (like's type, [(id, y, frames, bytes, 'base' | 'own')], online
    key hex). The key is made of the mod's own files and the base's NAME, not of the base's bytes: two players
    whose m.pac differ (a move pack merged in) have the same key for the same weapon."""
    wtype = weapon_type(game, int(manifest(mod_dir)['like']))
    base, own, key = own_keys(mod_dir)
    if base and base_refusal(game, wtype):
        raise ValueError(base_refusal(game, wtype))
    keys = {}
    if base:
        try:
            for e in base_keys(game, wtype)[1]:
                if e['x'] == wtype:           # (the type's bank also has keys with x 0: the game's, not the weapon's)
                    keys[(e['id'], e['y'])] = (e['frames'], bytes(e['data']), 'base')
        except (OSError, ValueError, KeyError) as ex:
            print('base not read (%s): the mod keeps what the match has for type %d' % (ex, wtype))
    for k, (frames, data) in own.items():
        keys[k] = (frames, data, 'own')
    return wtype, [(i, y) + keys[(i, y)] for i, y in sorted(keys)], key.hex()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    s = sub.add_parser('types'); s.add_argument('game')
    s = sub.add_parser('base'); s.add_argument('game'); s.add_argument('like', type=int)
    s = sub.add_parser('hold'); s.add_argument('mod'); s.add_argument('game')
    s.add_argument('--place', type=float, nargs=3); s.add_argument('--turn', type=float, nargs=3)
    s = sub.add_parser('set'); s.add_argument('mod'); s.add_argument('game')
    a = ap.parse_args()
    if a.cmd == 'types':
        for nm, types in bank_types(a.game).items():
            print(nm, ' '.join(map(str, types)))
    elif a.cmd == 'base':
        t = weapon_type(a.game, a.like)
        T, ents = base_keys(a.game, t)
        print('weapon %d is type %d; MOT/WE00 has %d keys for it:' % (a.like, t, len(ents)))
        for e in ents:
            print('  %5d x %2d y %d  %3d frames  %5d bytes' % (e['id'], e['x'], e['y'], e['frames'], len(e['data'])))
        for nm, types in bank_types(a.game).items():
            print('in %s: %s' % (nm, 'yes' if t in types else 'no'))
    elif a.cmd == 'hold':
        t = weapon_type(a.game, int(manifest(a.mod)['like']))
        e = next(e for e in base_keys(a.game, t)[1] if e['id'] == HOLD and e['y'] == 1)
        ev, place, turn = hold_read(e['data'])
        print('the like\'s hold (type %d): place %s turn %s' % (t, [round(v, 2) for v in place], [round(v, 1) for v in turn]))
        place = tuple(a.place) if a.place else place
        turn = tuple(a.turn) if a.turn else turn
        data = hold_write(ev, place, turn)
        open(os.path.join(a.mod, 'hold.bin'), 'wb').write(data)
        path = os.path.join(a.mod, 'motions.txt')
        lines = [l.rstrip('\n') for l in open(path, encoding='utf-8')] if os.path.exists(path) else start_lines(a.game, t)
        if 'base like' in [' '.join(l.split()) for l in lines] and base_refusal(a.game, t):
            sys.exit(base_refusal(a.game, t))
        lines = [l for l in lines if l.split()[:3] != ['motion', str(HOLD), '1']]
        lines.append('motion %d 1 %d hold.bin' % (HOLD, e['frames']))
        open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
        print('own hold: place %s turn %s -> hold.bin (%d bytes), motions.txt' % (list(place), list(turn), len(data)))
    elif a.cmd == 'set':
        try:
            t, keys, key = mod_set(a.mod, a.game)
        except ValueError as ex:
            sys.exit(str(ex))
        print('type %d, %d keys, online key %s' % (t, len(keys), key or '(no motions)'))
        T, ents = base_keys(a.game, t)
        has = {(e['id'], e['y']) for e in ents if e['x'] == t}
        bad = 0
        for i, y, frames, data, src in keys:
            why = ''
            if src == 'own':
                why = track_refusal(data, frames, T) or ('' if (i, y) in has else 'the like has no such motion track')
            bad += bool(why)
            print('  %5d y %d  %3d frames  %5d bytes  %s%s' % (i, y, frames, len(data), src,
                                                             '  REFUSED by the game: ' + why if why else ''))
        for i in sorted({i for i, y, *_ in keys if _[-1] == 'own'}):
            lack = sorted(y for (j, y) in has if j == i and not any(k[0] == i and k[1] == y for k in keys))
            if lack:
                bad += 1
                print('  %5d: not whole, the like also has track(s) %s - without a base the game leaves it out' % (i, lack))
        if bad:
            sys.exit(1)


if __name__ == '__main__':
    main()
