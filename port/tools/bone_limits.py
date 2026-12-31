"""The bones a wrestler may have, in one place, for every builder of characters (svr11_build.py: FBX, WWE 2K24, PS2;
w13_char.py: WWE '13 to 2K17).

The game's replay recorder has room for 512 bones a wrestler - the body and ALL its parts together: the hair, the
eyelash and the three blood parts (59 + 35 + 38 in the stock templates) - and for 240 in the body; a hair chain has
at most 16 nodes, its root included. Above 512 the game writes past its table when a match is set up (Limit Breaking's
reading of the recorder, 28 Dec 2026). Stock's highest is 365. Three 64-byte tables per bone and model also come out
of a small heap (29).

Stock keeps its parts small: a part's table has the root, 24 limb bones (CORE - every stock hair and eyelash has
them, used or not), the bones its meshes use and their parents, and in the hair its chains; the body has no chain
(ch100: hair 30, eyelash 34 of the body's 102; ch117: hair 57 with 7 chains). trim() makes a part so.

The game moves a chain in ONE model: for each line of the hair file (child 0x3C) it looks for the root bone in the
parts in order, in the body only when no part has it, and moves the chain there (Limit Breaking, sub_8216D280 /
sub_8216D3C0; of 233 stock attires with chains 224 have them in parts only, always the hair 0x2710). That part needs
the bone the chain hangs from and the ones above it, by the body's names. Joints are <root>_00, _01 ... without a
gap; the last is only a target. At most 16 chains. In replays body + the parts' bones the body lacks move, up to 240.

Order, for every builder: trim first; then, only when it still doesn't fit, joints out of the longest chains, one at
a time, until it does (shorten()); can't fit: no file, and the reason in words (over())."""
import os

import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))   # (the Mod Maker's own Python does not add a script's folder: Python 3.14 embeddable, its ._pth)
import jboy

ALL, BODY, CHAIN = 512, 240, 16
BLOOD = (0x7530, 0x7531, 0x7532)
NONE = 0xFFFFFFFF
# Is the replay's 240 a reason to take joints out? No (Main, 28 Dec 2026): hair past it only isn't recorded, the 512 is
# what breaks the game - it is a line in the report (replay_note). The switch is for the one picture that has to
# confirm it (hair that stays behind in a replay while the head moves would look torn): SVR2011_BONES_REPLAY=1 builds
# with both limits kept.
REPLAY_SHORTENS = os.environ.get('SVR2011_BONES_REPLAY') == '1'
# (in every stock part, used or not: the legs and the arms)
CORE = ('l_momo', 'l_momo_x', 'l_sune', 'l_ashi', 'l_tsumasaki', 'r_momo', 'r_momo_x', 'r_sune', 'r_ashi', 'r_tsumasaki',
        'r_sakotsu', 'r_ninoude', 'r_ninoude_x', 'r_kote', 'r_kote_x', 'r_kote_x2', 'r_te',
        'l_sakotsu', 'l_ninoude', 'l_ninoude_x', 'l_kote', 'l_kote_x', 'l_kote_x2', 'l_te')


def is_chain(name):
    return name.startswith('kami_b')


def count(kids, skip=()):
    """-> (all, body, new, [(child, bones)]) as the recorder counts an entry's models: the body (the first model) and
    every other model in it; new = the parts' bones the body doesn't have by name (the replay moves body + new, up to
    BODY of them); skip: children that aren't loaded with it"""
    body, rows, main, new = None, [], set(), set()
    for k in sorted(kids):
        d = kids[k]
        if k in skip or d[:4] != b'JBOY':
            continue
        names = [n['name'] for n in jboy.read(d).nodes]
        if body is None:
            body, main = len(names), set(names)
        else:
            rows.append((k, len(names)))
            new |= set(names) - main
    body = body or 0
    return body + sum(n for _, n in rows), body, len(new), rows


def excess(kids, skip=()):
    """how many bones too many (0: it fits)"""
    allb, body, new, _ = count(kids, skip)
    return max(allb - ALL, body + new - BODY if REPLAY_SHORTENS else 0, 0)


def over(kids, name='', skip=()):
    """None, or the sentence saying what is too much"""
    allb, body, new, rows = count(kids, skip)
    if allb <= ALL and (body + new <= BODY or not REPLAY_SHORTENS):
        return None
    parts = ', '.join('%s %d' % (hex(k), n) for k, n in rows)
    if allb > ALL:
        return ('%s%d bones in the body and its parts together (%d in the body; %s) - the game has room for %d and breaks above '
                'that when a match is set up' % (name + ': ' if name else '', allb, body, parts, ALL))
    return ('%s%d bones in the body and %d more in its parts (hair chains) - the game moves %d of them together, the rest would '
            'stand still in replays' % (name + ': ' if name else '', body, new, BODY))


def game_count(kids, skip=()):
    """the bones as the game has them once loaded: where the port puts its own blood overlays on an attire at the load
    (it does for mods), each of the two carries the body's whole skeleton - body x 3 + the other parts, not the
    file's body + parts + 132 (Limit Breaking, 28 Dec 2026)"""
    _, body, _, rows = count(kids, skip)
    return body * 3 + sum(n for k, n in rows if k not in BLOOD)


def version_note(kids, name='', skip=()):
    """None, or the report's line when the game's own number is over the old room: from 2.3.0 the port makes the
    recorder's tables as large as a person needs, an older version breaks (Main: joints are NOT taken out for it)"""
    g = game_count(kids, skip)
    if g <= ALL:
        return None
    return ('%s%d bones in the file, %d in the game with the blood overlays it adds: more than the %d older versions have room '
            'for - needs version 2.3.0 or newer.' % (name + ': ' if name else '', count(kids, skip)[0], g, ALL))


NEEDS_VERSION = '2.3.0'   # (the first version whose recorder tables are as large as a person needs)


def needs(path):
    """NEEDS_VERSION when an attire of the ch.pac at path has more bones in the game than older versions have room for
    (game_count over ALL), else None - for the manifest's needs= line, which the launcher of an older version reads"""
    import ch_tool
    import svrfmt
    try:
        _, groups = ch_tool.epk8_read(open(path, 'rb').read())[:2]
        for typ, es in groups:
            for name, blob in es:
                if typ[:3] != b'EMD' or not name.rstrip(b'\0 ').endswith(b'2'):
                    continue
                kids = {i: ch_tool.unpack(x) for i, x in svrfmt.pach_read(ch_tool.unpack(blob))}
                if game_count(kids) > ALL:
                    return NEEDS_VERSION
    except Exception:   # noqa: BLE001
        return None
    return None


def replay_note(kids, name='', skip=()):
    """None, or the report's line about hair a replay doesn't move"""
    _, body, new, _ = count(kids, skip)
    if body + new <= BODY:
        return None
    return ('%s%d bones in the body and %d more in its parts (hair chains): a replay moves %d of them, so %d of the hair\'s '
            'joints may stand still in replays. The match itself is not affected.' % (
                name + ': ' if name else '', body, new, BODY, body + new - BODY))


def trim(nodes, meshes, nt, part, chains):
    """the node table of ONE model, from a table that is the template's nt bones followed by appended ones (hair /
    cloth chains: kami_bNN..., real parent in u48[0]; a gear's extra bones):
    - the body (part False) keeps the template's bones, all of them and in their places (motions, props and
      attachments address them by name or number), and of a gear's extra bones only those its meshes use;
    - a part keeps the root, CORE, the bones its meshes use and all their parents;
    - chains True: every chain is in this model, whole. chains False: none is - the game moves a chain in ONE model
      only, the first part that has its root (sub_8216D280 / sub_8216D3C0, Limit Breaking), so a mesh here that is
      weighted to a chain's bone follows the bone the chain hangs from instead.
    The meshes' palettes follow (palette entry = node + 1). Nothing to leave out: `nodes` itself, the same object."""
    chain = lambda j: j >= nt and is_chain(nodes[j]['name'])   # noqa: E731
    hang = {}
    for j in range(nt, len(nodes)):
        if chain(j) and not chains:
            k = nodes[j]['u48'][0]
            hang[j] = hang.get(k, k)
    used = {hang.get(b - 1, b - 1) for s in meshes for b in s.palette if b > 0}
    if part:
        keep = {0} | {j for j in range(min(nt, len(nodes))) if nodes[j]['name'] in CORE}
    else:
        keep = set(range(min(nt, len(nodes))))
    keep |= used
    if chains:
        keep |= {j for j in range(nt, len(nodes)) if chain(j)}
    for j in sorted(keep):          # (every kept one's parents, up to the root)
        j = nodes[j]['u48'][0]
        while j != NONE and j not in keep:
            keep.add(j)
            j = nodes[j]['u48'][0]
    if len(keep) == len(nodes):
        return nodes
    order = sorted(keep)
    at = {old: new for new, old in enumerate(order)}
    out = []
    for old in order:
        n = dict(nodes[old])
        par = n['u48'][0]
        if par != NONE:
            if n['parent'] == par:      # (the template's and a gear's bones say it twice; a chain's node only in u48)
                n['parent'] = at[par]
            n['u48'] = (at[par],) + tuple(n['u48'][1:])
        out.append(n)
    for s in meshes:
        s.palette = [at[hang.get(b - 1, b - 1)] + 1 if b > 0 else b for b in s.palette]
    return out


def shorten(lengths, drop, least=4):
    """chains of these many joints with `drop` joints fewer in all, and none longer than CHAIN: one joint at a time
    from the longest chain, never under `least`; the joints that go are inner ones, evenly placed - the first and the
    last stay -> ([the joints that stay, a chain], joints gone, chains touched); fewer gone than asked: no more can go"""
    want = [min(n, CHAIN) for n in lengths]
    gone = sum(lengths) - sum(want)
    left = drop
    while left > 0:
        i = max(range(len(want)), key=lambda q: want[q], default=None)
        if i is None or want[i] <= least:
            break
        want[i] -= 1
        left -= 1
    picks = []
    for n, m in zip(lengths, want):
        picks.append(list(range(n)) if m >= n else sorted({round(i * (n - 1) / (m - 1)) for i in range(m)}) if m > 1 else [0])
    return picks, gone + drop - left, sum(1 for n, m in zip(lengths, want) if m < n)


def chain_name(root, k):
    """joint k of chain number `root`: kami_bNN, kami_bNN_00, kami_bNN_01 ..."""
    return 'kami_b%02d' % root if k == 0 else 'kami_b%02d_%02d' % (root, k - 1)
