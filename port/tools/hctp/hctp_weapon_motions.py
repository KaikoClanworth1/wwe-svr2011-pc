"""HCTP's weapon motions as sets of a 2011 motion bank (re_weapons.md 4.1), from the player's disc and game.

A set is every motion of one 2011 weapon type T under the private x 0xC0 | T:
  base   2011's own keys of type T (m.pac MOT/WE00, x = T) - the player's game data, read at the build
  own    HCTP's keys of the class that goes with T (M.PAC MOT/GAME bank 4, x = class), converted; each replaces the
         base's key of that id and track, and HCTP's acts 2011 doesn't have go in beside them
In an HCTP room the game's motion search tries (id, 0xC0 | T, y) before (id, T, y) for weapon ids (the core's rule).
Nothing of either game is written anywhere but into the bank this is asked to fill (a room's, in the mod folder).

    py hctp_weapon_motions.py list  <disc image> <2011 game folder> [type ...]
    py hctp_weapon_motions.py check <disc image> <2011 game folder> <bank in> <bank out> [type ...]
    py hctp_weapon_motions.py patch <disc image> <2011 game folder> <mod folder> [<mod folder> ...]
    py hctp_weapon_motions.py jumps <2011 game folder> <mod folder> [<mod folder> ...]

  list   what each set comes to: per act and track, base / own, frames
  patch  adds the sets a room build makes (BUILT) to built mods' gimmick.pac in place, as a rebuild would
  jumps  reads finished mods' banks, no disc: every jump to a weapon act in a key of HCTP's names a type that has
         that act, and a throw's chain (15090 / 15100 -> 15160 -> 15170 -> 15000) keeps its type. Exit 1 on a fault
  check  adds the sets to a bank file (a room bank, or the 78PK template), reads every key back with 2011's reader
         and writes the bank (a test file: delete it after)
"""
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE, os.path.join(HERE, 'mot')]
import hctp2ymks  # noqa: E402
import hctp_motion as hmot  # noqa: E402
import hctp_weapon_acts as acts  # noqa: E402
import ymks  # noqa: E402

PRIVATE = 0xC0
# 2011 type -> HCTP class (re_weapons.md 4.2): steps top = TV / box, chair, trash can, sledgehammer, type 5 = the
# locker door's (HCTP's table class), fire extinguisher
SETS = {15: 15, 3: 3, 33: 0, 2: 2, 5: 11, 37: 13, 16: 16}
# (2011 has no weapon type 16, HCTP's tyre: its set's base is the chair's keys, the class next to it in HCTP (the tyre
# is the chair without its specials) - with grip=16 nothing else would answer a motion the set lacks)
BASE = {16: 3}
LOADED = b'WEPB'    # (m.pac MOT/WEPB: the weapon motions of a backstage match, add_set)
# (HCTP's table acts a carried door has no use for: set-up, lean, break, the moves through one. 15251 / 15252 are the
#  table breaking under a man: their table tracks jump to 15700, the broken table, which is left out - so they are
#  left out too and 2011's own 15251 answers, as before the set was on. check_jumps found it, 26 Dec)
SKIP = {5: lambda act: 15240 <= act < 15470 and act != 15250 or act >= 15520}
JUMP_OPS = (49, 50, 51)
WEAPON_IDS = range(14000, 16000)
JUMP_TRACK = 51     # (op 51 is five bytes in both games' weapon acts - id, class, track - though both size tables say 4)


def _five(T):
    T = bytearray(T)
    T[JUMP_TRACK] = 5
    return bytes(T)


def _kind(e, tracks):
    """a track's kind: the man's and a victim's are 'char', the weapon's 'obj' (the last track of the act when it
    has more than one; alone - the weapon lying, flying - track 0 is the weapon's)"""
    k = hmot.track_kind(e['data'], e['y'])
    if k in ('char', 'obj') and e['y'] < 3:
        both = True
        try:
            for _, r in hmot.records(e['data']):
                p = ymks.split_record(r)[1]
                if len(p) > 1 and (hmot.decode_body(p)['trail'] or hmot.decode_obj(p)['trail']):
                    both = False
        except Exception:
            both = False
        if both:
            return 'obj' if e['y'] == max(tracks) and (e['y'] or len(tracks) == 1) else 'char'
    return k


def _retype(data, Th, cls, t11, has):
    """HCTP's jumps name a class in their last byte (op 50 / 51: id, class): the set's own type, where the set has
    that act; the class's fallbacks to another class's act (a drum's hold is class 15's) keep the 2011 type of that
    class when it has a set, else the set's own.
    Op 49 (id alone) is HCTP's jump to variant 0 - class 0's act, the can's. In 2011 it ends in weapon type 0, which
    is none of ours (seen 26 Dec, tm8_giv201: a thrown barrel went 15090.33 -> 15160.0 -> 15170.0 and could not be
    taken again). So an op 49 to a weapon act becomes op 50 with a type, by the same rule as a named class 0.
    Jumps to the men's acts (443, 476) stay op 49."""
    back = {v: k for k, v in SETS.items()}
    out = []
    for f, r in hmot.records(data):
        ev, pose = ymks.split_record(r)
        lst, ok = ymks.parse_events(ev, Th)
        ev2 = bytearray()
        for op, b in lst:
            if op in (50, 51) and len(b) >= 4:
                tgt, c = struct.unpack_from('<HB', b, 1)
                if tgt in WEAPON_IDS:
                    b = b[:3] + bytes([t11 if c == cls or tgt in has else back.get(c, t11)]) + b[4:]
            elif op == 49 and len(b) == 3 and Th[50] == 4:
                tgt, = struct.unpack_from('<H', b, 1)
                if tgt in WEAPON_IDS:
                    b = bytes([50]) + b[1:3] + bytes([t11 if cls == 0 or tgt in has else back.get(0, t11)])
            ev2 += b
        out.append((f, ymks.join_record(bytes(ev2), pose) if ev else r))
    return out


def _rebase(data, T, t_base, t11, has):
    """A set whose base is another type's keys (BASE: the tyre's are the chair's): those keys' jumps name the base's
    type, so a man with a tyre would go on in the chair's acts. Named with the set's own type where the set has the
    act. 2011's stream, same length. (core, 26 Dec: 54 such jumps a bank in mods_b51, read from the file)"""
    st, n = ymks.parse_stream(data), 0
    for i, it in enumerate(st.items):
        if it[0] != 'rec':
            continue
        ev, pose = ymks.split_record(it[1])
        lst, ok = ymks.parse_events(ev, T) if ev else ((), False)
        if not ok:
            continue
        ev2 = bytearray()
        for op, b in lst:
            if op in (50, 51) and len(b) >= 4 and b[3] == t_base and struct.unpack_from('<H', b, 1)[0] in has:
                b = b[:3] + bytes([t11]) + b[4:]
                n += 1
            ev2 += b
        st.items[i] = ('rec', ymks.join_record(bytes(ev2), pose)) + tuple(it[2:])
    return (ymks.build_stream(st), n) if n else (data, 0)


def _stream_h(recs, nframes):
    """HCTP records -> an HCTP frame stream again (for conv_track)"""
    out, at = bytearray(), 0
    for f, r in recs:
        gap = f - at
        while gap > 0:
            n = min(gap, 0x5f)
            out.append(n)
            gap -= n
        out += bytes([0x60, len(r)]) + r if len(r) >= 0x9f else bytes([0x60 + len(r)]) + r
        at = f + 1
    gap = nframes - at
    while gap > 0:
        n = min(gap, 0x5f)
        out.append(n)
        gap -= n
    return bytes(out)


def add_set(B, t11, h_T, h_acts, b11, jumpmap=None, log=None, loaded=None):
    """adds type t11's set to the 2011 bank B. h_T / h_acts: HCTP's event sizes and class_acts(); b11: mot11().
    loaded: mot11(pac11, LOADED), the weapon motions a backstage match has anyway. A base key that is there under
    the same type, byte for byte, is left out when HCTP has no track of its act: the core's search answers a whole
    act from the set only if the set has one of its tracks 0-2, else it goes on to the game's own (id, T, y) - so
    the copy would never be read. (Measured 25 Dec: 1040 KB of copies in types 2, 3, 5, 33, 37.)
    -> [(act, y, 'base' | 'own', frames)]"""
    cls, x = SETS[t11], PRIVATE | t11
    rep = collections.Counter()
    out = []
    h_T, T11 = _five(h_T), _five(B.T)
    t_base = BASE.get(t11, t11)
    base = b11.get(t_base)
    skip = SKIP.get(t11, lambda act: False)
    mine = {a: t for a, t in h_acts[cls].items() if not skip(a)}
    there = {}
    if loaded and t_base == t11 and t11 in loaded:      # (the tyre's base is the chair's: nothing answers type 16)
        there = {(e['id'], e['y']): e['data'] for e in loaded[t11].entries if e['x'] == t11}
    if base is not None:
        if any(base.T[op] != B.T[op] for op in range(256) if base.T[op]):
            raise ValueError('type %d: its bank and the target differ in event sizes' % t11)
        has = set(mine) | {e['id'] for e in base.entries if e['x'] == t_base and e['data']}
        for e in base.entries:
            if e['x'] == t_base and e['data']:
                if e['id'] not in mine and there.get((e['id'], e['y'])) == e['data']:
                    rep['base keys left to the game\'s own (loaded in a backstage match)'] += 1
                    continue
                data = e['data']
                if t_base != t11:
                    data, n = _rebase(data, T11, t_base, t11, has)
                    rep['base jumps named type %d, now %d' % (t_base, t11)] += n
                ymks.insert_motion(B, e['id'], x, e['y'], data, e['frames'], e['rt'])
                out.append((e['id'], e['y'], 'base', e['frames']))
    jumps = {**(jumpmap or {}), **{a: a for a in WEAPON_IDS}}
    for act in sorted(mine):
        tracks = mine[act]
        for y in sorted(tracks):
            e = tracks[y]
            if y > 2:      # (track 10: 5-byte keys beside a throw - 2011's own stay where the base has them)
                rep['track %d of %d left to the base' % (y, act)] += 1
                continue
            kind = _kind(e, tracks)
            if kind not in ('char', 'obj', 'events'):
                rep['%d track %d: kind %s, left out' % (act, y, kind)] += 1
                continue
            data = _stream_h(_retype(e['data'], h_T, cls, t11, mine), hctp2ymks.stream_frames(e['data']))
            data = hctp2ymks.conv_track(data, kind, h_T, T11, 'keep', jumps, rep)
            ymks.insert_motion(B, act, x, y, data, e['frames'])
            out = [o for o in out if o[:2] != (act, y)] + [(act, y, 'own', e['frames'])]
    if log:
        for k, n in sorted(rep.items()):
            log('  type %d: %s x%d' % (t11, k, n))
    return sorted(out)


BUILT = (15, 3, 33, 2, 5, 37, 16)   # (the sets a room bank gets: all seven, for room set mods_b51 - Main, 25 Dec.
                    #  15 and 37 were in the m4 test set; 3, 33, 2, 5 and 16 are not played yet. All seven are about
                    #  2390 of heap 11's 4096 KB, re_weapons.md 4.1q)
# (HCTP_WEAPON_SETS overrides it for one build: '' = no set at all - every weapon then is its like= weapon in everything,
# model fitted to that weapon's hold, no damage= / grip= - or a list as '15,3')
if 'HCTP_WEAPON_SETS' in os.environ:
    BUILT = tuple(int(t) for t in os.environ['HCTP_WEAPON_SETS'].replace(' ', '').split(',') if t)
    if set(BUILT) - set(SETS):
        raise ValueError('HCTP_WEAPON_SETS: no set for type(s) %s' % sorted(set(BUILT) - set(SETS)))


def add_sets(bank, game4, pac11, types=BUILT, jumpmap='', log=None):
    """A room bank's bytes with these types' sets added (build_room.weapon_keys). game4: HCTP's MOT/GAME bank 4
    (the unpacked disc's m/MOT_GAME/00004.bin); jumpmap: build_room.JUMPMAP ('hctp act=2011 act,...') for the
    victims' jumps to HCTP's standing and lying states. No types: the bank as it came. A set already there is
    made again (its keys replaced)."""
    if not types:
        return bank
    h_T, ents = hmot.read_bank(game4)
    h_acts = acts.class_acts(ents)
    b11, loaded = acts.mot11(pac11), acts.mot11(pac11, LOADED)
    jm = dict(tuple(map(int, v.split('='))) for v in jumpmap.split(',') if v)
    B = ymks.read_bank(bank)
    for t in types:
        rows = add_set(B, t, h_T, h_acts, b11, jm, log, loaded)
        n, bad = read_back(B, t, rows)
        if bad:
            raise ValueError('weapon set of type %d: keys 2011 cannot read: %s' % (t, bad[:6]))
        if log:
            log('weapon motions: type %d (HCTP class %d), %d keys under x %d' % (t, SETS[t], len(rows), PRIVATE | t))
    bad = check_jumps(B, b11, loaded)[1]
    if bad:
        raise ValueError('weapon sets: jumps 2011 would not follow as HCTP does: %s' % bad[:8])
    return ymks.write_bank(B)


def _open(gimmick):
    """a built mod's gimmick.pac -> its parts and its bank (the GMGB entry's part 5), unpacked"""
    import svrfmt as f
    head, groups, tail = f.epac_read(open(gimmick, 'rb').read())
    (typ, ((name, pkg),)), = groups
    top = f.pach_read(pkg)
    subs = f.pach_read(dict(top)[0])
    bank = dict(subs)[5]
    for _ in range(3):
        if bank[:3] == b'BPE':
            bank = f.unbpe(bank)
    return f, head, typ, name, top, subs, tail, bank


def _jumps(data, T):
    """a key's jumps to weapon acts: [(op, act, type or None for op 49)]"""
    out = []
    for _, r in ymks.parse_stream(data).records():
        ev, _pose = ymks.split_record(r)
        for op, b in (ymks.parse_events(ev, T)[0] if ev else ()):
            if op in JUMP_OPS and len(b) >= 3 and struct.unpack_from('<H', b, 1)[0] in WEAPON_IDS:
                out.append((op, struct.unpack_from('<H', b, 1)[0], b[3] if op != 49 and len(b) > 3 else None))
    return out


THROWS, CHAIN = (15090, 15100), (15160, 15170, 15000)


def check_jumps(B, b11, loaded, log=None):
    """A finished bank's sets, read without the disc. A key of HCTP's is one the player's game does not have under
    that type byte for byte (the base's keys are 2011's own and stay as they are). Faults:
      - a jump of such a key to a weapon act by op 49 (2011: weapon type 0), or naming a type that has no such act
        (in its set in this bank, or in the game's own motions when the set has no track of the act)
      - a throw's chain 15090 / 15100 -> 15160 -> 15170 -> 15000 that leaves the set's type, or lacks one of the three
    -> (types found, faults)"""
    T = _five(B.T)
    sets = collections.defaultdict(dict)
    for e in B.entries:
        if e['x'] & PRIVATE == PRIVATE and e['x'] & 0x3F in SETS and e['id'] in WEAPON_IDS and e['data']:
            sets[e['x'] & 0x3F][(e['id'], e['y'])] = e['data']
    game = collections.defaultdict(dict)        # (2011's own keys: type -> (act, y) -> data)
    for src in (b11, loaded):
        for t, bank in (src or {}).items():
            for e in bank.entries:
                if e['x'] == t and e['data']:
                    game[t].setdefault((e['id'], e['y']), e['data'])

    def tracks(act, t):
        """the keys that answer (act, type): the set's when it has one of the act's tracks 0-2, else the game's"""
        own = {y: d for (a, y), d in sets.get(t, {}).items() if a == act}
        if any(y <= 2 for y in own):
            return own, 'set'
        return {y: d for (a, y), d in game.get(t, {}).items() if a == act}, 'game'

    bad = []
    for t in sorted(sets):
        base = game.get(BASE.get(t, t), {})
        for (act, y), d in sorted(sets[t].items()):
            is_base = base.get((act, y)) == d
            if is_base and t not in BASE:
                continue
            for op, tgt, typ in _jumps(d, T):
                if typ is not None and typ != t and typ == BASE.get(t) and tracks(tgt, t)[1] == 'set':
                    bad.append('type %d: %d y%d jumps to %d.%d, its base\'s type, though the set has the act'
                               % (t, act, y, tgt, typ))
                elif is_base:
                    continue
                elif typ is None:
                    bad.append('type %d: %d y%d jumps to %d by op 49' % (t, act, y, tgt))
                elif not tracks(tgt, typ)[0]:
                    bad.append('type %d: %d y%d jumps to %d.%d, which nothing answers' % (t, act, y, tgt, typ))
        for start in THROWS:
            if not tracks(start, t)[0]:
                continue
            seen, todo, line = set(), [start], []
            while todo:
                act = todo.pop(0)
                if act in seen:
                    continue
                seen.add(act)
                keys, where = tracks(act, t)
                line.append('%d (%s)' % (act, where if keys else 'no key'))
                for y, d in sorted(keys.items()):
                    for op, tgt, typ in _jumps(d, T):
                        if tgt not in CHAIN:
                            continue
                        if typ != t:
                            bad.append('type %d: the throw %d leaves the type at %d y%d: op %d to %d.%s (%s key)'
                                       % (t, start, act, y, op, tgt, 0 if typ is None else typ, where))
                        else:
                            todo.append(tgt)
            # (15160 -> 15170 -> 15000 goes on by the game's code where no event jumps: each must be answered)
            for act in CHAIN:
                keys, where = tracks(act, t)
                if not keys:
                    bad.append('type %d: the throw %d has no %d under this type' % (t, start, act))
                elif act not in seen:
                    line.append('%d (%s, by code)' % (act, where))
            if log:
                log('  type %d, throw %d: %s' % (t, start, ' -> '.join(line)))
    return sorted(sets), bad


def patch(gimmick, game4, pac11, types=BUILT, jumpmap='', log=None):
    """adds the sets to a built mod's gimmick.pac (its GMGB entry's bank, part 5), in place: what a rebuild of the
    mod would give. -> (bank bytes before, after)"""
    f, head, typ, name, top, subs, tail, bank = _open(gimmick)
    new = add_sets(bank, game4, pac11, types, jumpmap, log)
    try:
        stored = f.bpe_pack(new)
    except ValueError:
        stored = new
    subs = [(k, stored if k == 5 else v) for k, v in subs]
    top = [(k, f.pach_write(subs) if k == 0 else v) for k, v in top]
    open(gimmick, 'wb').write(f.epac_write(head, [(typ, [(name, f.pach_write(top))])], tail))
    return len(bank), len(new)


def read_back(B, t11, rows):
    """every key of HCTP's in the set parses as 2011's reader takes it: -> (keys, faults)"""
    x, bad, n = PRIVATE | t11, [], 0
    own = {r[:2] for r in rows if r[2] == 'own'}
    T = _five(B.T)
    for e in B.entries:
        if e['x'] != x or (e['id'], e['y']) not in own:
            continue
        n += 1
        try:
            for _, r in ymks.parse_stream(e['data']).records():
                ev, _pose = ymks.split_record(r)
                lst, ok = ymks.parse_events(ev, T) if ev else ((), True)
                if not ok:
                    bad.append((e['id'], e['y'], 'events'))
                    break
                # (no key of HCTP's may jump to a weapon act by op 49: 2011 takes that as type 0, _retype)
                if any(op == 49 and len(b) >= 3 and struct.unpack_from('<H', b, 1)[0] in WEAPON_IDS for op, b in lst):
                    bad.append((e['id'], e['y'], 'op 49 to a weapon act'))
                    break
        except ValueError as ex:
            bad.append((e['id'], e['y'], str(ex)))
    return n, bad


def main():
    a = sys.argv[1:]
    if len(a) >= 3 and a[0] == 'jumps':
        b11, loaded = acts.mot11(a[1]), acts.mot11(a[1], LOADED)
        faults = 0
        for mod in a[2:]:
            types, bad = check_jumps(ymks.read_bank(_open(os.path.join(mod, 'gimmick.pac'))[-1]), b11, loaded, print)
            print('%s: sets %s, faults %d' % (mod, types, len(bad)))
            for b in bad:
                print('  FAULT ' + b)
            faults += len(bad)
        sys.exit(1 if faults else 0)
    if len(a) < 3 or a[0] not in ('list', 'check', 'patch'):
        sys.exit(__doc__)
    cmd, disc_path, pac11 = a[:3]
    rest = a[3:]
    if cmd == 'patch':
        import build_room
        raw, disc = acts.open_disc(disc_path)
        with raw:
            game4 = acts.game_bank_raw(disc)
        for mod in rest:
            before, after = patch(os.path.join(mod, 'gimmick.pac'), game4, pac11, jumpmap=build_room.JUMPMAP, log=print)
            print('%s: bank %d -> %d KB' % (mod, before // 1024, after // 1024))
        return
    bank_in = bank_out = None
    if cmd == 'check':
        bank_in, bank_out, rest = rest[0], rest[1], rest[2:]
    types = [int(v) for v in rest] or sorted(SETS)
    raw, disc = acts.open_disc(disc_path)
    with raw:
        h_T, ents = acts.game_bank(disc)
    h_acts = acts.class_acts(ents)
    b11, loaded = acts.mot11(pac11), acts.mot11(pac11, LOADED)
    if bank_in:
        B = ymks.read_bank(open(bank_in, 'rb').read())
    else:               # (list: 2011's backstage bank 78PK from the player's game, in memory only)
        import svr08_gimmick as G
        import svrfmt
        gm = os.path.join(pac11, 'pac', 'gm.pac')
        pk = G.find(gm if os.path.exists(gm) else os.path.join(pac11, 'gm.pac'), b'GMGB', b'78PK')[2]
        B = ymks.read_bank(G.unpack(dict(svrfmt.pach_read(dict(svrfmt.pach_read(pk))[0]))[5]))
    size0 = len(ymks.write_bank(B))
    for t in types:
        rows = add_set(B, t, h_T, h_acts, b11, log=print, loaded=loaded)
        n, bad = read_back(B, t, rows)
        own = sum(1 for r in rows if r[2] == 'own')
        print('type %d (HCTP class %d): %d keys under x %d, %d HCTP\'s, %d 2011\'s; read back %d, faults %d %s'
              % (t, SETS[t], len(rows), PRIVATE | t, own, len(rows) - own, n, len(bad), bad[:6]))
        # (an act must be one game's on tracks 0-2: HCTP's man with 2011's weapon track would not fit)
        src = collections.defaultdict(set)
        for act, y, s_, _fr in rows:
            if y <= 2:
                src[act].add(s_)
        mixed = sorted(a_ for a_, v in src.items() if len(v) > 1)
        print('  acts with tracks of both games: %s' % (mixed or 'none'))
        high = sorted({e['id'] for e in b11[t].entries if e['id'] & 0x8000}) if t in b11 else []
        print('  base keys with id | 0x8000: %s' % (high or 'none'))
        if cmd == 'list':
            by = collections.defaultdict(list)
            for act, y, src, fr in rows:
                by[act].append('%d %s %d' % (y, src, fr))
            for act in sorted(by):
                print('  %d: %s' % (act, '; '.join(by[act])))
    out = ymks.write_bank(B)
    print('bank: %d -> %d KB' % (size0 // 1024, len(out) // 1024))
    if bank_out:
        open(bank_out, 'wb').write(out)


if __name__ == '__main__':
    main()
