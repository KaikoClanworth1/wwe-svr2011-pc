"""SYM's placed gimmicks: the particle / trap table (50103) and the placements (50100/10000.bin).

    python gimmicks.py table [id ...]        records of 50103 (id = 200 + index)
    python gimmicks.py room <stage> ...      what a room places, with position, turn and record

Reads the unpacked stages in SYM_WORK/unpacked/bg (never in git).  Layout: re_sym_vs_hctp.md.
"""
import os, struct, sys
W = os.environ.get('SYM_WORK', 'E:/SvR2011 Work/sym')
KIND = {}
for k, n in enumerate('Base Base+ HitLoop HitLoop+ CharaAtack Switch CharaSwet Destination CharaAtack2 CharaAtack2+ Event Event+ '
                      'Water EventVecLimit EventVecLimit+ EventVecLimit2 EventVecLimit2+ EventVecLimit3+ EventVecLimit4 '
                      'EventVecLimit5 - EventVecLimit6+ Noise SliceNoise Screen TripleH TripleH2 - Cinema EventObj '
                      'EventVecLimit2Atr EventVecLimit2Atr+ EventAttr EventAttr+ EventVecLimit5Atr - - - - - Car CharaAtack3 '
                      'CharaAtack3b CharaAtack6 CharaAtack4 CharaAtack5 CharaAtack2m DispWeapon VecLimit CharaAtack7 RedFlush - '
                      'Shutter CharaAtack8 CharaAtack8b CharaAtack8+ GimickControll GimickControll2 GimickControll3 CharaAtackM '
                      'DispWeapon2 CharaHitSnow - SnowFootPrint PoisonMist Extinguisher NewsPaper - - - Switch+'.split()):
    KIND[k] = n


def stage(s):
    return f'{W}/unpacked/bg/stg_01{s:02d}'


def table(s):
    b = open(stage(s) + '/50103.bin', 'rb').read()
    n = struct.unpack_from('<H', b)[0]
    return {200 + i: b[16 + 124 * i:140 + 124 * i] for i in range(n)}


def rec(r):
    h = struct.unpack_from('<8H', r)
    f = struct.unpack_from('<16f', r, 16)
    t = struct.unpack_from('<11i', r, 0x50)
    def g(v):
        return ('%.3f' % v).rstrip('0').rstrip('.') or '0'
    def u(v):
        x = struct.unpack('<f', struct.pack('<i', v))[0]
        return str(v) if v == 0 or abs(v) < 100000 else g(x) if 1e-4 < abs(x) < 1e6 else hex(v & 0xffffffff)
    return f"{KIND.get(h[0], h[0])}({h[0]}) model {h[1]} h {' '.join(map(str, h[2:]))} | {' '.join(map(g, f))} | {' '.join(map(u, t))}"


def places(s):
    b = open(stage(s) + '/50100/10000.bin', 'rb').read()
    for i in range(struct.unpack_from('<I', b)[0]):
        r = b[16 + 32 * i:48 + 32 * i]
        x, y, z, i1, i2, rx, ry, rz, q = struct.unpack('<3f2h3fi', r)
        yield i1 & 0x7fff, i1 >> 15 & 1, i2, (round(x, 1), round(y, 1), round(z, 1)), (round(rx, 2), round(ry, 2), round(rz, 2)), q


if __name__ == '__main__':
    if sys.argv[1] == 'table':
        t = table(33)
        for i in map(int, sys.argv[2:]) if sys.argv[2:] else t:
            print(i, rec(t[i]))
    else:
        for s in map(int, sys.argv[2:]):
            print('== stage', s)
            t = table(s)
            for i, fl, i2, p, r, q in places(s):
                print(i, fl, i2, p, r, q, KIND.get(struct.unpack_from('<H', t[i])[0], '?') if i in t and i > 200 else '')
