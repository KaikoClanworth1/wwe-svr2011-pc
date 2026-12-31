"""Attributes of a room's collision: walls.py <unpacked room folder> [folder...]
For 00999.hmd and every 50101/2xxx.hmd: per attribute word the number of triangles and the box they fill.
HMD: 'HMD ', u32 n, n x 96 bytes; rows 0-3 a 4x4 frame, words 16..21 the corners in the plane, word 23 the attribute."""
import collections, glob, os, struct, sys
def tris(d):
    n = struct.unpack_from('<I', d, 4)[0]
    for i in range(n):
        o = 8 + 96*i
        if o + 96 > len(d): o = len(d) - 96*(n-i)
        yield struct.unpack_from('<23fI', d, o)
def corners(t):
    # the frame turns world into the plane (row vectors): world = (local - t) x R transposed; column 1 of R = the normal
    m = [t[4*k:4*k+3] for k in range(4)]
    for k in range(3):
        v = (t[16+2*k] - m[3][0], -m[3][1], t[17+2*k] - m[3][2])
        yield tuple(sum(v[i]*m[j][i] for i in range(3)) for j in range(3)), [m[j][1] for j in range(3)]
def report(path, skip=()):
    d = open(path, 'rb').read(); g = collections.defaultdict(list)
    for t in tris(d):
        c = list(corners(t)); g[t[23] & 0xffffffff].append(c)
    for a in sorted(g):
        ps = [p for c in g[a] for p, _ in c]
        lo = [min(p[j] for p in ps) for j in range(3)]; hi = [max(p[j] for p in ps) for j in range(3)]
        up = sum(1 for c in g[a] if abs(c[0][1][1]) > .7)
        print('  %-12s %08x n=%-4d floor=%-4d x %.0f..%.0f y %.1f..%.1f z %.0f..%.0f' % (
            os.path.basename(path), a, len(g[a]), up, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]))
if __name__ == '__main__':
    for f in sys.argv[1:]:
        print('==', os.path.basename(f.rstrip('/\\')))
        for p in sorted(glob.glob(f + '/00999.hmd')) + sorted(glob.glob(f + '/50101/02*.hmd')): report(p)
