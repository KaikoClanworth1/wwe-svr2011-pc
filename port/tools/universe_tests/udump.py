# Print the Universe block of a SaveData.dat (layout: port/docs/UNIVERSE.md).
#   python udump.py <SaveData.dat> [--entries] [--pairs] [--events] [--all-cards]
import struct, sys
d = open(sys.argv[1], 'rb').read()
opts = set(sys.argv[2:])
P = 0x364B4 + 0x1C            # block A: file = image + 0x1C
TITLES = 0x7CD70 + 0x18       # block B: file = image + 0x18
u16 = lambda o: struct.unpack_from('>H', d, o)[0]
u32 = lambda o: struct.unpack_from('>I', d, o)[0]
DISC = [100,101,102,103,104,107,110,112,115,117,122,123,125,127,131,132,135,137,139,143,145,158,160,161,164,165,169,174,175,176,
        177,178,179,182,201,205,208,218,219,224,234,251,261,262,263,265,267,268,271,272,275,276,277,278,279,281,282,283,284,290,
        291,292,293,294,295,297,305,306]
def place_id(k):
    if k < 70: return k
    return DISC[k - 70] if k - 70 < len(DISC) else None
def name(i):
    if i == 0x200: return '-'
    r = 0x1C + None if False else None
    return str(i)
D = u32(P + 23696)
dow = D % 7
typ = (5 if (D + 1) % 28 == 0 else 0) if dow == 6 else [1, 0, 0, 4, 2, 0, 0][dow]
print('checksum stored %04X computed %04X' % (u16(0x1A), sum(d[0x1C:0x812DC]) & 0xFFFF))
print('day %d: weekday %d week %d month %d year %d -> show type %d' % (D, dow, (D // 7) & 3, (D // 28) % 12, D // 336, typ))
print('month bytes', d[P:P+12].hex(' '), '| RAW/SD/Superstars variants', d[P+12], d[P+13], d[P+14], '| +15', d[P+15])
print('head2 20750..20776:', d[P+20750:P+20776].hex(' '))
print('contenders:', [u16(P + 20776 + 4*i) for i in range(8)], 'second u16:', [u16(P + 20778 + 4*i) for i in range(8)])
print('tail 23688..23712:', d[P+23688:P+23712].hex(' '))
print('titles:', ['%d:%d/%d' % (i, u16(TITLES + 4*i), u16(TITLES + 4*i + 2)) for i in range(14)])
TABLES = [(14942, 16, 4, 'SmackDown'), (16350, 16, 4, 'RAW'), (17758, 12, 3, 'Superstars'), (18814, 6, 0, 'PPV'),
          (19342, 4, 0, 'added SmackDown'), (19694, 4, 0, 'added RAW'), (20046, 4, 0, 'added Superstars'), (20398, 4, 0, 'added PPV')]
for at, n, per, nm in TABLES:
    for i in range(n):
        c = P + at + 88 * i
        if d[c] == 119 and d[c+3] == 0 and '--all-cards' not in opts: continue
        lab = '%s week %d #%d' % (nm, i // per, i % per) if per else '%s #%d' % (nm, i)
        s = '%-22s rule %3d title %3d people %d state %d flags %02X after %d +7 %s' % (lab, d[c], d[c+1], d[c+2], d[c+3], d[c+4],
              struct.unpack_from('b', d, c+6)[0], d[c+7:c+16].hex())
        if d[c] in (20, 21, 22, 23, 24, 86):
            s += ' ids ' + ' '.join(str(u16(c + 16 + 2*k)) for k in range(30) if u16(c + 16 + 2*k) != 0x200) + ' +76 ' + d[c+76:c+81].hex()
        else:
            for k in range(6):
                q = c + 16 + 12 * k
                if u16(q) == 0x200: continue
                s += ' | %d t%d s%d %d %s' % (u16(q), d[q+2], struct.unpack_from('b', d, q+3)[0], struct.unpack_from('b', d, q+4)[0], d[q+5:q+12].hex())
        print(s)
if '--entries' in opts:
    for k in range(150):
        e = P + 16 + 24 * k
        v = [u16(e + 2*i) for i in range(12)]
        if any(v):
            print('place %3d id %s: points w%d t%d m%d f%d | week rank w%d t%d m%d f%d | month rank w%d t%d m%d f%d' % (
                k, place_id(k), v[0], v[2], v[1], v[3], v[4], v[6], v[5], v[7], v[8], v[10], v[9], v[11]))
if '--pairs' in opts:
    for a in range(150):
        for b in range(a + 1, 150):
            i = a * (299 - a) // 2 + b - 1      # sub_825AD850: strict upper triangle
            v = struct.unpack_from('b', d, P + 3616 + i)[0]
            if v: print('pair index %5d places %3d/%3d ids %s/%s: %d' % (i, a, b, place_id(a), place_id(b), v))
    used = {a * (299 - a) // 2 + b - 1 for a in range(150) for b in range(a + 1, 150)}
    stray = [i for i in range(11325) if i not in used and d[P + 3616 + i]]
    print('bytes set outside the triangle:', stray[:20])
if '--events' in opts:
    for i in range(240):
        e = P + 20808 + 12 * i
        if d[e+10] == 0 and u16(e) in (0, 0x200): continue
        print('event %3d kind %3d ids %s +11 %02X' % (i, d[e+10], [u16(e + 2*k) for k in range(5)], d[e+11]))
