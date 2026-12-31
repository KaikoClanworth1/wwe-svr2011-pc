"""SYM's weapons beside 2011's: which kind each is, and which motions a backstage match has for it (docs/sym_modding/70_weapons.md).

    py sym_weapon_table.py <disc image> <2011 game folder>

  SYM   M.PAC WPON/PROP {model = weapon x 10, class, hit sound, drop sound, hit balls}; MOT/GAME's 15xxx acts a class
  2011  bgEtc.pac STG/WPON 0x9C41: model, type, hits to break, weight, damage; m.pac MOT/WEPB: what a backstage match loads
Prints only; nothing of either game is written."""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import hctp_weapon_acts as A  # noqa: E402
import hctp_weapons as W  # noqa: E402
import svrfmt  # noqa: E402


def records11(pac11):
    """2011's settings: {weapon id: (type, hits to break, weight, damage)}"""
    d = open(os.path.join(pac11, 'bg', 'bgEtc.pac'), 'rb').read()
    out = {}
    for t, en in svrfmt.epac_read(d)[1]:
        for n, b in en:
            if t != b'STG ' or n != b'WPON':
                continue
            for k, x in svrfmt.pach_read(W._unpack(b)):
                x = W._unpack(x) if k == 0x9C41 else x
                if k == 0x9C41:
                    size, count = struct.unpack_from('<I', x, 16)[0], struct.unpack_from('<I', x, 0x1C)[0]
                    base = 0x40
                    for i in range(count):
                        r = x[base + i * size:base + (i + 1) * size]
                        m, ty, br, we, dm = struct.unpack_from('<4Hf', r)
                        if m:
                            out[m] = (ty, br, we, round(dm, 2))
    return out


def main(iso, game):
    pac = os.path.join(game, 'pac') if os.path.isdir(os.path.join(game, 'pac')) else game
    raw, disc = A.open_disc(iso)
    with raw:
        print('SYM: model class sounds balls note')
        for r in A.prop(disc):
            print(' ', *r)
    print('2011: model (type, hits to break, weight, damage)')
    for m, v in sorted(records11(pac).items()):
        print('  %d %s' % (m, v))
    for name in (b'WEPB', b'WE00'):
        for t, b in sorted(A.mot11(pac, name).items()):
            acts = sorted({e['id'] for e in b.entries})
            print('%s type %d: %d acts, %s' % (name.decode(), t, len(acts), acts if t in (2, 3, 5, 14, 30) else acts[:4]))


if __name__ == '__main__':
    main(*sys.argv[1:3])
