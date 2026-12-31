"""The manifest's stage= for an arena, measured from its visible floor along the aisle: stage_line.py <arena.pac or mod folder> ...
flat | raised (the game's own 18 and its ramp z 90-238 fit to 15 cm) | <height> <ramp starts z> <ramp ends z> (units of 10 cm).
The same as svrfmt/arena.cpp ArenaStageLine: change both."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import jboy
import svrfmt

ZS, ACROSS = [65 + 5 * i for i in range(52)], (-6, 1, 6)


def models(pac):
    for _, entries in svrfmt.epac_read(pac)[1]:
        for _, b in entries:
            b = svrfmt.unbpe(b)
            if b[:4] != b'PACH':
                continue
            for _, m in svrfmt.pach_read(b):
                m = svrfmt.unbpe(m)
                if m[:4] == b'JBOY':
                    yield jboy.read(m)


def stage_line(pac):
    """the bytes of an arena.pac -> (the value of stage=, the most the floor is off that line)"""
    top = [[-1.0] * 3 for _ in ZS]
    for m in models(pac):
        for me in m.meshes:
            for _, ix in me.strips:
                for tri in jboy.strip_to_tris(ix):
                    p, q, r = (me.verts[k][:3] for k in tri)
                    if not all(-42 < a[1] < .5 for a in (p, q, r)):
                        continue
                    ux, uy, uz = (q[c] - p[c] for c in range(3))
                    vx, vy, vz = (r[c] - p[c] for c in range(3))
                    nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
                    nl = (nx * nx + ny * ny + nz * nz) ** .5
                    if nl < 1e-6 or abs(ny) / nl < .7 or abs(ny) < 1e-6:
                        continue
                    det, z0, z1 = ux * vz - vx * uz, min(p[2], q[2], r[2]), max(p[2], q[2], r[2])
                    for i, z in enumerate(ZS):
                        if not z0 <= z <= z1:
                            continue
                        for k, x in enumerate(ACROSS):
                            b1, b2 = ((x - p[0]) * vz - vx * (z - p[2])) / det, (ux * (z - p[2]) - (x - p[0]) * uz) / det
                            if b1 >= 0 and b2 >= 0 and b1 + b2 <= 1:
                                top[i][k] = max(top[i][k], -(p[1] + b1 * uy + b2 * vy))
    h = [sorted(t)[1] for t in top]
    back = sorted(a for a, z in zip(h, ZS) if z >= 250 and a > -1)
    if len(back) < 5:
        return '', 0.0
    stage = back[len(back) // 2]
    if stage < 3:
        return 'flat', 0.0

    def miss(up, z0, z1):
        return [abs(a - up * min(max((z - z0) / (z1 - z0), 0), 1)) for a, z in zip(h, ZS) if -1 < a <= stage + 3]
    if max(miss(18, 90, 238)) <= 1.5:
        return 'raised', max(miss(18, 90, 238))
    _, z0, z1 = min((sum(miss(stage, a, b)), a, b) for a in range(65, 201, 5) for b in range(a + 10, 301, 5))
    return '%.1f %d %d' % (min(stage, 40), z0, z1), max(miss(stage, z0, z1))


if __name__ == '__main__':
    for f in sys.argv[1:]:
        path = os.path.join(f, 'arena.pac') if os.path.isdir(f) else f
        line, off = stage_line(open(path, 'rb').read())
        print('%s: stage=%s (off by %.1f at most)' % (f, line, off))
