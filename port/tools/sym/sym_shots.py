"""SYM's own gate cameras -> 'doorpath' lines of hctp.txt (docs/sym_modding/50_camera.md, 12).

    py sym_shots.py <SYM unpacked> <built mod folder>      prints the lines for the mod's 'door' and 'cam' lines

Every exit act (15900-15919) has two to six moving cameras in M/TAG.bin, channels 50 to 56; MakeCam 0x17e7e0 plays one of them at
random. CCamMot 0x16f450 runs it in the axes of the man at the gate: a key = the frames to reach it, eye s16 x 0.01, three
s16 angles (2pi / 65536; RotZYX, after a quarter turn about Y). A key at act frame f with count n runs over 2 (n + 1) updates:
the eye straight, the turn by the shortest way. Op 0x70 at frame 0 sets the zoom to 2. Read from the player's disc at build
time: no key is kept here.

A line: doorpath <gate> <act frame> <eye x y z> <target x y z> <fov field> <camera 0..>. The game picks one camera and goes
straight from one of its lines to the next. Same reader as HCTP's (tools/hctp/door_shots.py), which has one camera a gate."""
import math
import os
import re
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (HERE, os.path.join(HERE, '..', 'hctp'), os.path.join(HERE, '..')):
    sys.path.insert(0, os.path.abspath(p))
import sym_motion  # noqa: E402
import sym_tables as T  # noqa: E402
import yobj  # noqa: E402

FIELD_50 = 0.2156                    # half the picture's height at a distance of 1 that doorscene.cpp's field number calls 50 (kFov50,
                                     # HCTP 4204321b, 25 Dec; before that build 50 was 2011's lens: sets made then are for older programs)
AXIS_LINES, HALF_LINES, SCALE = 32.0, 128.0, 0.54 * 512.0   # (SYM's picture: 256 lines, the axis 32 under the middle)
AHEAD = 40.0                         # the target is a point this far along the view
EYE_ERR, TURN_ERR = 0.15, 0.3        # a line is left out while the straight way stays this near (units, degrees)
_bank = {}


def _slerp(a, b, t):
    d = a.T @ b
    w = math.acos(max(-1.0, min(1.0, (np.trace(d) - 1) / 2)))
    if w < 1e-6:
        return b
    x, y, z = np.array([d[1, 2] - d[2, 1], d[2, 0] - d[0, 2], d[0, 1] - d[1, 0]]) / (2 * math.sin(w))
    k = np.array([[0, z, -y], [-z, 0, x], [y, -x, 0]])
    return a @ (np.eye(3) + math.sin(w * t) * k + (1 - math.cos(w * t)) * k @ k)


def bank(unpacked):
    if unpacked not in _bank:
        _bank[unpacked] = sym_motion.entries(open(os.path.join(unpacked, 'm', 'TAG.bin'), 'rb').read())
    return _bank[unpacked]


def tracks(unpacked, act):
    """SYM exit act -> [(zoom, [(eye, view direction, up)] per act frame)], one a camera, in the gate's axes (y down, z out)"""
    sizes, ents = bank(unpacked)
    out = []
    for e in sorted((e for e in ents if e['id'] == act and e['x'] == 0 and 50 <= e['y'] <= 56), key=lambda e: e['y']):
        keys, zoom = [], 1.0
        for f, r in sym_motion.records(e)[1]:
            ev, pose = sym_motion.E.Y.split_record(r)
            for op, a in (sym_motion.E.Y.parse_events(ev, sizes)[0] if ev else ()):
                if op == 0x70:
                    if f or a[2]:
                        raise SystemExit('exit act %d camera %d: a zoom that moves is not read' % (act, e['y']))
                    zoom = a[1] / 10.0
            if len(pose) == 13:
                v = np.array(struct.unpack('<6h', pose[1:13]), float)
                keys.append((f, pose[0], v[:3] * 0.01, yobj.euler(v[3:] * 2 * math.pi / 65536)))
        pts, pos, turn = [], None, None
        tilt = math.atan(AXIS_LINES / (SCALE * zoom))        # (the picture's middle looks this much over the axis)
        for i, (f, n, p, m) in enumerate(keys):
            p0, m0 = (p, m) if pos is None else (pos, turn)
            for fr in range(f, keys[i + 1][0] if i + 1 < len(keys) else e['frames'] + 1):
                t = 1.0 if i == 0 or n == 0 else min(1.0, (fr - f + 0.5) / (n + 1))
                pos, turn = p0 + (p - p0) * t, _slerp(m0, m, t)
                way, up = -turn[0], -turn[1]
                pts.append((pos, way * math.cos(tilt) + up * math.sin(tilt), up))
        out.append((zoom, pts))
    return out


def field(zoom):
    """doorscene.cpp's field number for SYM's zoom"""
    return math.degrees(2 * math.atan(math.tan(math.radians(25.0)) * HALF_LINES / (SCALE * zoom) / FIELD_50))


def lines(unpacked, did, gate, way_out, act, last=10**6):
    """gate: its place in the world; act: ours (12900 + n) or SYM's; last: the act frame of black"""
    f = np.array([-math.sin(way_out), 0.0, -math.cos(way_out)])
    s = np.array([f[2], 0.0, -f[0]])
    down = np.array([0.0, 1.0, 0.0])
    out = []
    for cam, (zoom, tr) in enumerate(tracks(unpacked, act + 3000 if act < 15000 else act)):
        pts = [(np.array(gate, float) + p[0] * s + p[1] * down + p[2] * f, d[0] * s + d[1] * down + d[2] * f)
               for p, d, _ in tr[:last + 1]]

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
        out += ['doorpath %d %d %.2f %.2f %.2f %.2f %.2f %.2f %.1f %d' % (
            did, k, *pts[k][0], *(pts[k][0] + pts[k][1] * AHEAD), field(zoom), cam) for k in keep]
    return out


TRAIN_OUT, TRAIN_IN = 15921, 15920      # CTrainCamMot 0x16fc60: leaving the Station on the train, coming into it


def train_lines(unpacked, dx, dz):
    """the train's two camera trips (one camera each, 654 updates), in the lines' own form with the act in the gate's place. Their axes
    are the stage's; dx, dz: the room's zero point in our places ('zero=' of its cam line)"""
    return [ln for act in (TRAIN_OUT, TRAIN_IN) for ln in lines(unpacked, act, [dx, 0.0, dz], 0.0, act)]



def fixed_lines(unpacked, room, dx, dz):
    """the room's fixed cameras (50005; CFixCamera 0x1729b0) as 'fixcam <area x y z> <radius> <eye x y z> x 1..3', in the text's order.
    A line of the text: area, radius, then the eyes, ';' and '//' start a remark; an eye at 0, 0, 0 counts as none"""
    out = []
    for ln in T.text(os.path.join(unpacked, 'bg', 'stg_%04d' % room), 50005).splitlines():
        v = [float(x) for x in re.findall(r'-?\d+(?:\.\d+)?', ln.split(';')[0].split('//')[0])]
        eyes = [v[k:k + 3] for k in range(4, min(len(v) - 2, 13), 3) if any(v[k:k + 3])]
        if eyes:
            at = [dx - v[0], v[1], dz - v[2], v[3]] + [q for e in eyes for q in (dx - e[0], e[1], dz - e[2])]
            out.append('fixcam ' + ' '.join('%.1f' % q for q in at))
    return out


if __name__ == '__main__':
    for ln in open(os.path.join(sys.argv[2], 'hctp.txt'), encoding='utf8').read().splitlines():
        w = ln.split()
        if w and w[0] == 'door' and len(w) > 9:
            black = int(w[-1]) if w[-1].isdigit() else 10**6
            print('\n'.join(lines(sys.argv[1], int(w[1]), [float(v) for v in w[3:6]], float(w[7]), int(w[6]), black)))
        if w[:1] == ['cam'] and 'zero=' in ln:
            at = [float(v) for v in re.search(r'zero=(\S+)', ln)[1].split(',')]
            print('\n'.join((train_lines(sys.argv[1], *at) if w[1] == '123' else []) + fixed_lines(sys.argv[1], int(w[1]), *at)))
