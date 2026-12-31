"""WWE 2K24 .jsfb tables read without their schema (a research aid).

    py tools/k24_jsfb.py <2K24 game folder> <path in the archives> [--depth 6] [--schema]

A .jsfb is a FlatBuffers file: u32 offset of the root table, a 4-letter tag; a table starts with an i32
back to its vtable (u16 vtable size, u16 table size, then a u16 offset a field, 0 = left at its default).
The schema (field names and kinds) is not in the file, so a field's kind is told from its size (the gap to
the next field) and from what a 4-byte value points at: another table, a vector (u32 count first) or a
text. Guesses are marked: `?` after a kind means "fits, not proven".
"""
import struct
import sys

import numpy as np


class Fb:
    def __init__(self, d):
        self.d = d
        self.root = struct.unpack_from('<I', d, 0)[0]
        self.tag = d[4:8].decode('latin1')

    def is_table(self, o):
        d = self.d
        if o < 8 or o + 4 > len(d) or o % 4:
            return False
        vt = o - struct.unpack_from('<i', d, o)[0]
        if vt < 4 or vt + 4 > len(d) or vt % 2:
            return False
        vs, ts = struct.unpack_from('<HH', d, vt)
        if vs < 4 or vs % 2 or vs > 1024 or ts < 4 or ts > 4096 or vt + vs > len(d) or o + ts > len(d):
            return False
        offs = struct.unpack_from('<%dH' % ((vs - 4) // 2), d, vt + 4)
        return all(x == 0 or 4 <= x < ts for x in offs)

    def table(self, o):
        """-> [(field number, offset in the file, size)] of the fields present"""
        d = self.d
        vt = o - struct.unpack_from('<i', d, o)[0]
        vs, ts = struct.unpack_from('<HH', d, vt)
        offs = struct.unpack_from('<%dH' % ((vs - 4) // 2), d, vt + 4)
        have = sorted((x, i) for i, x in enumerate(offs) if x)
        out = []
        for k, (x, i) in enumerate(have):
            end = have[k + 1][0] if k + 1 < len(have) else ts
            out.append((i, o + x, end - x))
        return sorted(out)

    def kind(self, at):
        """what the 4 bytes at `at` are, as an offset: ('table', o) / ('text', s) / ('vector', o, n) / None"""
        d = self.d
        v = struct.unpack_from('<I', d, at)[0]
        t = at + v
        if v < 4 or t + 4 > len(d) or v > len(d):
            return None
        if self.is_table(t):
            return ('table', t)
        n = struct.unpack_from('<I', d, t)[0]
        if t % 4 == 0 and n * 1 + t + 4 <= len(d) and n < (1 << 20):
            s = d[t + 4:t + 4 + n]
            if n and t + 4 + n < len(d) and d[t + 4 + n] == 0 and all(32 <= c < 127 for c in s):
                return ('text', s.decode('latin1'))
            return ('vector', t + 4, n)
        return None

    def vector(self, o, n):
        """a vector's elements, by what fits: tables, texts, floats, ints or bytes"""
        d = self.d
        if n == 0:
            return 'empty', []
        if o + 4 * n <= len(d):
            ks = [self.kind(o + 4 * i) for i in range(n)]
            if all(k and k[0] == 'table' for k in ks):
                return 'tables', [k[1] for k in ks]
            if all(k and k[0] == 'text' for k in ks):
                return 'texts', [k[1] for k in ks]
            f = np.frombuffer(d, '<f4', n, o)
            i = np.frombuffer(d, '<i4', n, o)
            if np.all(np.isfinite(f)) and np.all((np.abs(f) > 1e-6) | (i == 0)) and np.all(np.abs(f) < 1e7) and np.any(i != 0):
                return 'floats?', [round(float(x), 4) for x in f]
            if np.all(np.abs(i) < (1 << 24)):
                return 'ints?', [int(x) for x in i]
        return 'bytes?', list(d[o:o + min(n, 64)])

    def scalar(self, at, size):
        d = self.d
        if size >= 8 and size % 4 == 0 and size <= 64:      # (a struct of floats or ints, or one 8-byte value)
            f = np.frombuffer(d, '<f4', size // 4, at)
            i = np.frombuffer(d, '<i4', size // 4, at)
            if np.all(np.isfinite(f)) and np.all((np.abs(f) > 1e-6) | (i == 0)) and np.all(np.abs(f) < 1e7):
                return 'floats? ' + str([round(float(x), 4) for x in f])
            return 'ints? ' + str([int(x) for x in i]) + ' / 0x%X' % int.from_bytes(d[at:at + 8], 'little')
        if size >= 4:
            i = struct.unpack_from('<i', d, at)[0]
            f = struct.unpack_from('<f', d, at)[0]
            if i and 1e-6 < abs(f) < 1e7:
                return 'float? %.5g (int %d)' % (f, i)
            return 'int %d' % i
        if size >= 2:
            return 'u16 %d' % struct.unpack_from('<H', d, at)[0]
        return 'u8 %d' % d[at]

    def dump(self, o=None, depth=6, ind=0, out=None, seen=None):
        out = [] if out is None else out
        seen = set() if seen is None else seen
        o = self.root if o is None else o
        pad = '  ' * ind
        if o in seen:
            out.append(pad + '(table at 0x%X, shown above)' % o)
            return out
        seen.add(o)
        for num, at, size in self.table(o):
            k = self.kind(at) if size >= 4 else None
            if k and k[0] == 'table':
                out.append('%s%d: table' % (pad, num))
                if depth > 0:
                    self.dump(k[1], depth - 1, ind + 1, out, seen)
            elif k and k[0] == 'text':
                out.append('%s%d: text %r' % (pad, num, k[1]))
            elif k and k[0] == 'vector':
                what, items = self.vector(k[1], k[2])
                if what == 'tables':
                    out.append('%s%d: %d tables' % (pad, num, len(items)))
                    if depth > 0:
                        for j, t in enumerate(items[:400]):
                            out.append('%s [%d]' % (pad, j))
                            self.dump(t, depth - 1, ind + 2, out, seen)
                else:
                    out.append('%s%d: vector of %d %s %s' % (pad, num, k[2], what, str(items[:24])))
            else:
                out.append('%s%d: %s' % (pad, num, self.scalar(at, size)))
        return out


def _fields(fb, o):
    return {n: (at, size) for n, at, size in fb.table(o)}


def schema(fb):
    """the file's layout told from all its tables at once: a field is an offset only where it is one in
    (nearly) every table of its kind (a multiple of 4 that lands on a table, a vector or a text): a lone
    table cannot tell the number 12 from an offset of 12. -> [(path, how many have it, of how many, kind,
    values seen)]"""
    import collections
    d = fb.d
    # level by level: path -> list of table offsets
    level={'R':[fb.root]}
    out=[]
    for depth in range(9):
        nxt=collections.defaultdict(list)
        for path,tabs in level.items():
            inst=collections.defaultdict(list)
            for t in tabs:
                for n,(at,size) in _fields(fb, t).items(): inst[n].append((at,size))
            for n in sorted(inst):
                L=inst[n]; pth='%s.%d'%(path,n)
                sizes=collections.Counter(s for _,s in L)
                raw=[struct.unpack_from('<I',d,at)[0] if s>=4 else None for at,s in L]
                isoff=False
                if all(s>=4 for _,s in L):
                    ks=[fb.kind(at) if (r%4==0 and r>=4) else None for (at,s),r in zip(L,raw)]
                    if sum(k is not None for k in ks)>=0.98*len(L) and len(L)>0:
                        isoff=True
                if isoff:
                    kinds=collections.Counter()
                    tabs2=[]; vs=collections.Counter(); lens=collections.Counter()
                    for k in ks:
                        if k is None: continue
                        if k[0]=='table': kinds['table']+=1; tabs2.append(k[1])
                        elif k[0]=='text': kinds['text']+=1; vs[k[1]]+=1
                        else:
                            what,its=fb.vector(k[1],k[2]); kinds['vector of '+what]+=1; lens[k[2]]+=1
                            if what=='tables': tabs2+=its
                            else: vs[str(its[:8])]+=1
                    out.append((pth,len(L),len(tabs),'-> '+', '.join('%s x%d'%kv for kv in kinds.most_common(3)), ('lengths '+str(sorted(lens.items())[:10]) if lens else '')+' '+'; '.join('%s x%d'%kv for kv in vs.most_common(6))))
                    if tabs2:
                        key=pth+('[]' if any(k.startswith('vector') for k in kinds) else '')
                        nxt[key]+=tabs2
                else:
                    vals=collections.Counter()
                    for (at,s) in L:
                        if s>=8:
                            f=np.frombuffer(d,'<f4',min(s,16)//4,at); i=np.frombuffer(d,'<i4',min(s,16)//4,at)
                            vals[str([round(float(x),3) if (j and 1e-5<abs(x)<1e7) else int(j) for x,j in zip(f,i)])]+=1
                        elif s>=4:
                            i=struct.unpack_from('<i',d,at)[0]; f=struct.unpack_from('<f',d,at)[0]
                            vals[('%.4gf'%f) if (abs(i)>100000 and 1e-5<abs(f)<1e7) else str(i)]+=1
                        elif s>=2: vals[str(struct.unpack_from('<H',d,at)[0])]+=1
                        else: vals[str(d[at])]+=1
                    out.append((pth,len(L),len(tabs),'%s'%'/'.join('%dB'%s for s in sorted(sizes)), '%d distinct: '%len(vals)+'; '.join('%s x%d'%kv for kv in vals.most_common(12))))
        level=nxt
        if not level: break
    return sorted(out)


def main(a):
    if len(a) < 2:
        print(__doc__)
        return 2
    import k24_arena
    depth = int(a[a.index('--depth') + 1]) if '--depth' in a else 6
    G = k24_arena.Game(a[0])
    fb = Fb(G.get(a[1]))
    print('%s: %d bytes, tag %r' % (a[1], len(fb.d), fb.tag))
    if '--schema' in a:
        for pth, n, of, kind, info in schema(fb):
            print('%-26s %5d of %5d  %-34s %s' % (pth, n, of, kind[:34], info[:210]))
        return 0
    for ln in fb.dump(depth=depth):
        print(ln)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
