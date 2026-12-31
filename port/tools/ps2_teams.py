"""The PS2 games' tag team and trio entrances (entrance_port's `team` rows).

Which ones they are comes from the game's own CREATE A SUPERSTAR lists - their numbers say nothing (2011 and the 360
games have number ranges for teams, these don't):
- Here Comes the Pain: PAC/MOVES.PAC MOVE/LIST sub-entry 3 (tag, 6) and 4 (trio, 2): u16 count, {u16 number, name[30]};
  the arena-floor versions of the same entrances sit at + 200 (31xx -> 33xx) / + 100 (34xx -> 35xx) and aren't named;
- Shut Your Mouth: LIST sub-entry 7 (tag, 14) and 8 (trio, 8): u32 count, {u16 number, u16 0, u32, name[24]};
- Just Bring It: the ELF's two lists (jbi_entrance.elf_names);
- SvR 2006: numbers 4200-4249 tag, 4250-4299 trio (its scripts have the partners on 2011's objects already).
SvR (2004) has no team entrances (its partner characters are valets).

The partners are the script's characters 1 and 2, where 2011 wants them on objects 4 and 5 (a team's members are 0, 4
and 5): members() moves them, with their tracks and what hangs on them. The rest of 1-6 (the other side) and 8 (the
referee) are the people who are already out when the entrant walks in, never seen in a preview: every 2011 script,
singles too, says where they wait (y points down: 0 the floor, -12 the mat), and with no place they stand at 0, 0, 0 -
to the waist in the ring's middle."""
import struct

import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))   # (the Mod Maker's own Python does not add a script's folder: Python 3.14 embeddable, its ._pth)
import hctp_entrance as EH
import svr08_entrance as E08
import svrfmt
import ymks

LISTS = {'hctp': {'tag': 3, 'trio': 4}, 'sym': {'tag': 7, 'trio': 8}}
CHAR = (0x1000000, 0)


def _lists(src, game):
    """{sub-entry: bytes} of MOVES.PAC's LIST"""
    if not src.exists('PAC/MOVES.PAC'):       # (a lone entrance file)
        return {}
    if game == 'sym':
        import sym_entrance
        entries = sym_entrance.dpac(src.read('PAC/MOVES.PAC'))
    else:
        entries = EH.dpac(src.read('PAC/MOVES.PAC'))
    for g, n, b in entries:
        if n == 'LIST':
            return {i: svrfmt.bpe_decode(s) if s[:4] == b'BPE ' else s for i, s in EH.pac(b)}
    return {}


def teams(src, game):
    """-> {entrance number: ('tag' / 'trio', its name)}"""
    out = {}
    if game in LISTS:
        subs = _lists(src, game)
        for kind, i in LISTS[game].items():
            b = subs.get(i, b'\0\0')
            head, name_at = (4, 8) if game == 'sym' else (2, 2)
            for k in range(struct.unpack_from('<H', b, 0)[0]):
                r = b[head + 32 * k:head + 32 * (k + 1)]
                if len(r) < 32:
                    break
                name = r[name_at:].split(b'\0')[0].decode('latin-1').strip()
                if name in ('Normal', 'Superstars') or name.startswith('Original'):   # (generic ones: say which kind)
                    name = '%s: %s' % ('Tag team' if kind == 'tag' else 'Trio', name)
                out[struct.unpack_from('<H', r, 0)[0]] = (kind, name)
        if game == 'hctp':
            for n, (kind, name) in list(out.items()):
                out[n + (200 if n < 3400 else 100)] = (kind, name + ' (arena floor version)')
    elif game == 'jbi':
        import jbi_entrance
        out = jbi_entrance.team_kinds(src)
    return out


# 2011's own entrances whose waiting places are used (0 a singles entrance, 1 tag, 2 trio): ones with the plain places
# (most of its scripts have the same; a few, the Hardyz' 701 among them, nudge them)
WAITING = {0: 112, 1: 702, 2: 770}
PLACES = (1, 2, 3, 4, 5, 6, 8)


def members(evp, evt, count, stock):
    """a PS2 script's objects where 2011 has them -> (evp, evt): the first `count` partner characters (objects 1, 2) on
    objects 4 and 5; the waiting people of 2011's own script (stock: {number: EVP bytes}) on the rest of 1-6 and on 8,
    the referee; everything else in its order on 7 and from 9 on. A singles entrance (count 0): a character with a
    track of its own (a valet) on object 1 or 2 stays there."""
    e = E08.parse_evp(evp, '2011')
    objs = e['objs']
    b = ymks.read_bank(evt)
    tracked = {x['id'] - E08.ID_SHIFT for x in b.entries if x.get('data')}
    chars = [i for i in range(1, len(objs)) if (objs[i]['t0'], objs[i]['t1']) == CHAR]
    partners = [i for i in (1, 2) if i in chars][:count]
    if len(partners) < count:
        return evp, evt
    place = dict(zip((4, 5), partners)) if count else {i: i for i in (1, 2) if i in chars and i in tracked}
    held = {struct.unpack_from('>H', s, E08.SLOT - 4)[0] for o in objs for s in o['slots']}    # (something hangs on them)
    empty = [i for i in chars if i not in tracked and i not in held]          # (no track, no place: the donor's instead)
    rest = [i for i in range(1, len(objs)) if i not in place.values() and i not in empty]
    if not rest:
        return evp, evt
    order = [0]                                                               # (None: a waiting one)
    while rest or len(order) <= max(PLACES):
        i = len(order)
        order.append(place[i] if i in place else None if i in PLACES or not rest else rest.pop(0))
    at = {old: new for new, old in enumerate(order) if old is not None}
    nslots = objs[0]['nslots']
    waiting = E08.parse_evp(stock[WAITING[count]], '2011')['objs']
    assert nslots == waiting[1]['nslots'], 'a script of %d slots, not 2011\'s %d' % (nslots, waiting[1]['nslots'])
    out = []
    for new, old in enumerate(order):
        if old is None:
            out.append(waiting[new])
            continue
        o = dict(objs[old], idx=new)
        o['slots'] = []
        for s in objs[old]['slots']:
            s = bytearray(s)
            struct.pack_into('>I', s, 4, E08.ID_SHIFT + new)
            parent, = struct.unpack_from('>H', s, E08.SLOT - 4)
            if parent != E08.NONE16 and parent in at:           # (a prop on a member's hand, a member on a cart)
                struct.pack_into('>H', s, E08.SLOT - 4, at[parent])
            o['slots'].append(bytes(s))
        out.append(o)
    e['objs'] = out
    for i, x in enumerate(b.entries):
        if x.get('share') and i:           # (its data is the entry's before it: they may part in the new order)
            x.update(data=b.entries[i - 1]['data'], share=False)
        x['id'] = E08.ID_SHIFT + at.get(x['id'] - E08.ID_SHIFT, x['id'] - E08.ID_SHIFT)
    b.entries.sort(key=lambda x: ymks.key_of(x['id'], x['x'], x['y']))
    return E08.build_evp(e, '2011'), ymks.write_bank(b)
