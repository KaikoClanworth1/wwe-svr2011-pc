"""HCTP's fixed area cameras -> 'areacam' lines of hctp.txt (areacam.cpp has the rule).

    py area_cams.py <HCTP unpacked> <room> [<dx> <dz>]      prints a room's lines

bg/stg_00NN/50005.txt, Shift-JIS, a line an area: centre x y z, radius, then two or three eyes x y z; ';' and '//' start a
comment. A room without the file, or an empty one, has none. Read from the player's disc at build time: nothing of it is kept here.
Ours: turned half round, moved by the room's place in the world (dx - x, y, dz - z).
"""
import os
import sys


def lines(stage, dx=0.0, dz=0.0):
    path = next((p for p in (os.path.join(stage, '50005' + e) for e in ('.txt', '.bin')) if os.path.exists(p)), None)
    if path is None:
        return []
    out = []
    for raw in open(path, 'rb').read().decode('shift_jis', 'replace').splitlines():
        words = raw.split(';')[0].split('//')[0].split()
        try:
            v = [float(w) for w in words]
        except ValueError:
            continue
        if len(v) < 7 or (len(v) - 4) % 3:
            continue
        # (HCTP counts the places whose fourth word isn't 0: those the line gives)
        at = v[:3], *(v[k:k + 3] for k in range(4, len(v), 3))
        ours = ['%.2f %.2f %.2f' % (dx - p[0], p[1], dz - p[2]) for p in at]
        out.append(' '.join(['areacam', ours[0], '%.2f' % v[3]] + ours[1:]))
    return out


if __name__ == '__main__':
    d = [float(v) for v in sys.argv[3:5]] or [0.0, 0.0]
    print('\n'.join(lines(os.path.join(sys.argv[1], 'bg', 'stg_00' + sys.argv[2]), *d)))
