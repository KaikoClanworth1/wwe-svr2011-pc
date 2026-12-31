"""Built SYM sets made before 24 Dec: the weapon names in their text files changed to sym_weapons.py's (no conversion again).

    py sym_weapon_sets.py <mods folder>            what would change
    py sym_weapon_sets.py <mods folder> --write    changes manifest.txt and hctp.txt of each sym* mod in place

Only weapons= / load_weapons= and the 'weapon' / 'spawn' lines. Run sym_weapons.py on the folder too (it brings HCTP's mods);
the old sym_* weapon folders no line names any more are listed, not deleted. The shopping cart (sym_cart, hctp_cart) is a prop
since: such a set must be built again (sym_weapon_cart.py)."""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sym_weapons as S  # noqa: E402

OLD = {4: 'sym_chair', 5: 'sym_table', 7: 'sym_bat', 8: 'sym_lid', 9: 'sym_can', 13: 'sym_extinguisher',
       102: 'sym_hammer', 148: 'sym_pipe', 150: 'sym_shinai'}
NEW = {o: S.FOLDER[n] for n, o in OLD.items()}
NAME = re.compile(r'\b(%s)\b' % '|'.join(OLD.values()))


def line(s):
    """a line with today's names; the load list sorted and each once"""
    if not re.match(r'(weapons|load_weapons)=|weapon |spawn ', s):
        return s
    t = NAME.sub(lambda m: NEW[m[1]], s)
    body = t.rstrip('\r\n')
    if body.startswith('load_weapons='):
        t = 'load_weapons=' + ','.join(sorted(set(body[13:].split(',')))) + t[len(body):]
    if t.startswith('weapon ') and t.split()[2].isdigit():
        raise SystemExit('an object cannot leave a stock weapon (objects.cpp DropWeapon): ' + body)
    return t


def named(text):
    out = set()
    for l in text.splitlines():
        if l.startswith('load_weapons='):
            out |= set(l[13:].split(','))
        elif l.startswith('weapons=') and l != 'weapons=none':
            out |= {w.split(',')[0] for w in l[8:].split(';')}
        elif l.startswith('weapon '):
            out.add(l.split()[2])
        elif l.startswith('spawn '):
            out.add(l.split()[1])
    return out


def main(mods, write):
    used = set()
    for mod in sorted(os.listdir(mods)):
        if not mod.startswith('sym') or not os.path.exists(os.path.join(mods, mod, 'hctp.txt')):
            continue
        n, names, loaded = 0, set(), set()
        for f in ('manifest.txt', 'hctp.txt'):
            p = os.path.join(mods, mod, f)
            old = open(p, encoding='utf-8', newline='').read()
            new = ''.join(line(l) for l in old.splitlines(True))
            n += sum(a != b for a, b in zip(old.splitlines(), new.splitlines()))
            names |= named(new)
            loaded |= {w for l in new.splitlines() if l.startswith('load_weapons=') for w in l[13:].split(',')}
            if write and new != old:
                open(p, 'w', encoding='utf-8', newline='').write(new)
        used |= names
        print('%-10s %d lines changed; weapons: %s%s' % (mod, n, ', '.join(sorted(names)), '; NOT LOADED: %s' % (names - loaded) if names - loaded else ''))
    d = os.path.join(mods, '_hctp_weapons')
    have = set(os.listdir(d)) if os.path.isdir(d) else set()
    print('missing from _hctp_weapons:', ', '.join(sorted(w for w in used - have if not w.isdigit())) or 'none')
    print('no longer named:', ', '.join(sorted(have - used)) or 'none')


if __name__ == '__main__':
    main(sys.argv[1], '--write' in sys.argv)
