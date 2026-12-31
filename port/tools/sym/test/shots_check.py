"""Do SYM's gate cameras (sym_shots.py) see the man who leaves?  py shots_check.py <SYM unpacked>
Per exit act and camera: how long his hips are in the picture before the fade, how far off its middle, the camera's roll."""
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import sym_gates  # noqa: E402
import sym_motion as M  # noqa: E402
import sym_shots as S  # noqa: E402


def path(unpacked, act):
    e = next(e for e in S.bank(unpacked)[1] if e['id'] == act and e['x'] == 0 and e['y'] == 0)
    fr, at = [], []
    for f, r in M.records(e)[1]:
        pose = M.E.Y.split_record(r)[1]
        if len(pose) > 1:
            for s in M.E.H.decode_body(pose, M.E.H.H_TYPES_WIDE)['subs']:
                if s.get('root') is not None:
                    fr.append(f), at.append(np.array(s['root'], float) * 0.01)
    return lambda f: np.array([np.interp(f, fr, [a[k] for a in at]) for k in range(3)])


if __name__ == '__main__':
    U = sys.argv[1]
    fade = sym_gates.fades(open(os.path.join(U, 'm', 'TAG.bin'), 'rb').read())
    for act in range(15900, 15920):
        for cam, (zoom, pts) in enumerate(S.tracks(U, act)):
            man, seen, off, roll, dist = path(U, act), 0, [], [], []
            n = min(len(pts), fade.get(act, 10**6) + 1)
            half_v = math.atan(S.HALF_LINES / (S.SCALE * zoom))
            for f in range(n):
                eye, way, up = pts[f]
                right = np.cross(way, up); right /= np.linalg.norm(right)
                top = np.cross(right, way); v = man(f) - eye
                w = float(v @ way)
                x, y = float(v @ right) / w, float(v @ top) / w
                inside = w > 0 and abs(y) < math.tan(half_v) and abs(x) < math.tan(half_v) * 16 / 9
                seen += inside
                off.append(math.degrees(math.acos(np.clip(w / np.linalg.norm(v), -1, 1)))), dist.append(np.linalg.norm(v))
                level = np.cross(way, (0, -1.0, 0)); level /= np.linalg.norm(level)
                roll.append(math.degrees(math.asin(np.clip(float(right @ (0, 1.0, 0)), -1, 1))))
            print('%d camera %d: %3d of %3d frames before the fade in the picture, off its middle %3.0f..%3.0f deg, %3.0f..%3.0f away, '
                  'roll %5.1f..%5.1f' % (act, cam, seen, n, min(off), max(off), min(dist), max(dist), min(roll), max(roll)))
