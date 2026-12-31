"""HCTP's own door cameras -> 'doorpath' lines of hctp.txt (re/re_behind_gates.md).

    py door_shots.py <HCTP unpacked> <built mod folder>      prints the lines for the mod's 'door' lines

An exit act (15900-15919) has a moving camera on the disc: MOT_GAME/00004.bin, channel 50, bank id = act | 0x4000 (the
game masks ids to 14 bits). CCamMot (0x203E40) plays it in the gate's own axes: a key = the frames to reach it, eye
s16 x 0.01, three s16 angles (2pi / 65536; RotZYX, after a quarter turn about Y). A key at act frame f with count n
runs over 2 (n + 1) ticks: the eye straight, the turn by the shortest way. Read from the player's disc at build time:
no key is kept here.

A line: doorpath <gate> <act frame> <eye x y z> <target x y z> <fov field>. The game goes straight from one to the next.
"""
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mot'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hbank  # noqa: E402
import yobj  # noqa: E402

CHANNEL = 50
# op 0x70 at frame 0 sets the zoom to 2: projection 1024 for a half width of 320 on a 4:3 picture = 26.4 degrees high;
# as the field number of doorscene.cpp (50 = the game's own lens, 23 degrees high [L])
FIELD = 56
AHEAD = 40.0                # the target is a point this far along the view
EYE_ERR, TURN_ERR = 0.15, 0.3   # a line is left out while the straight way stays this near (units, degrees)


def _slerp(a, b, t):
    d = a.T @ b
    w = math.acos(max(-1.0, min(1.0, (np.trace(d) - 1) / 2)))
    if w < 1e-6:
        return b
    x, y, z = np.array([d[1, 2] - d[2, 1], d[2, 0] - d[0, 2], d[0, 1] - d[1, 0]]) / (2 * math.sin(w))
    k = np.array([[0, z, -y], [-z, 0, x], [y, -x, 0]])
    return a @ (np.eye(3) + math.sin(w * t) * k + (1 - math.cos(w * t)) * k @ k)


def track(unpacked, act):
    """HCTP exit act -> [(eye, view direction)] per act frame in the gate's axes (x as the act's root, y down, z out),
    or None when it has no camera"""
    _, ents, data = hbank.streams(open(os.path.join(unpacked, 'm', 'MOT_GAME', '00004.bin'), 'rb').read())
    e = next((e for e in ents if e['id'] == (act | 0x4000) and e['x'] == CHANNEL), None)
    if e is None:
        return None
    keys = []
    for f, r in hbank.frames(data, e['off'], e['end']):
        if r and r[0] & 0x80:
            r = r[1 + (r[0] & 0x7F):]
        if len(r) >= 13:
            v = np.frombuffer(bytes(r[1:13]), '<i2').astype(float)
            keys.append((f, r[0], v[:3] * 0.01, yobj.euler(v[3:] * 2 * math.pi / 65536)))
    out, pos, turn = [], None, None
    for i, (f, n, p, m) in enumerate(keys):
        p0, m0 = (p, m) if pos is None else (pos, turn)
        for fr in range(f, keys[i + 1][0] if i + 1 < len(keys) else e['a']):
            t = 1.0 if i == 0 or n == 0 else min(1.0, (fr - f + 0.5) / (n + 1))
            pos, turn = p0 + (p - p0) * t, _slerp(m0, m, t)
            out.append((pos, -turn[0]))   # (the quarter turn about Y: the view is against its x row)
    return out


def lines(unpacked, did, gate, way_out, act, last=200):
    """gate: its place in the world; act: ours (12900 + n) or HCTP's; last: the act frame of black"""
    tr = track(unpacked, act + 3000 if act < 15000 else act)
    if not tr:
        return []
    f = np.array([-math.sin(way_out), 0.0, -math.cos(way_out)])
    s = np.array([f[2], 0.0, -f[0]])
    down = np.array([0.0, 1.0, 0.0])

    def world(v):
        return v[0] * s + v[1] * down + v[2] * f
    pts = [(np.array(gate, float) + world(p), world(d)) for p, d in tr[:last + 1]]

    def fits(a, b):
        for k in range(a + 1, b):
            t = (k - a) / (b - a)
            e = pts[a][0] * (1 - t) + pts[b][0] * t
            g = (pts[a][0] + pts[a][1] * AHEAD) * (1 - t) + (pts[b][0] + pts[b][1] * AHEAD) * t - e
            c = float(g @ pts[k][1]) / np.linalg.norm(g)
            if np.linalg.norm(e - pts[k][0]) > EYE_ERR or math.degrees(math.acos(max(-1.0, min(1.0, c)))) > TURN_ERR:
                return False
        return True
    keep, a = [0], 0
    while a < len(pts) - 1:
        b = a + 1
        while b + 1 < len(pts) and fits(a, b + 1):
            b += 1
        keep.append(b)
        a = b
    return ['doorpath %d %d %.2f %.2f %.2f %.2f %.2f %.2f %d' % (did, k, *pts[k][0], *(pts[k][0] + pts[k][1] * AHEAD), FIELD)
            for k in keep]


if __name__ == '__main__':
    for ln in open(os.path.join(sys.argv[2], 'hctp.txt')).read().splitlines():
        w = ln.split()
        if w and w[0] == 'door' and len(w) > 9:
            print('\n'.join(lines(sys.argv[1], int(w[1]), [float(v) for v in w[3:6]], float(w[7]), int(w[6]))))
