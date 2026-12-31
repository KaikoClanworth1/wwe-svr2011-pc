"""Every gate camera of a built world looked through offline (room_view.py), at the start, the middle and the fade:
    py shots_look.py <SYM unpacked> <built mod folder> <out folder> [old] [gate ...]
Per picture: how much is nothing, how much is closer than 6 (the eye against or in something), whether the leaver is covered.
Writes one sheet a room. The doors' own leaves, cars and objects are not in it."""
import collections
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import room_view  # noqa: E402
import shots_check  # noqa: E402


def read(mod):
    room, doors, path = None, {}, collections.defaultdict(list)
    for ln in open(os.path.join(mod, 'hctp.txt'), encoding='utf8'):
        w = ln.split()
        if w[:1] == ['room']:
            room = int(w[1])
        elif w[:1] == ['door']:
            doors[int(w[1])] = (room, w)
        elif w[:1] == ['doorpath']:
            path[int(w[1]), int(w[10])].append([float(v) for v in w[2:10]])
    return doors, path


if __name__ == '__main__':
    U, mod, out = sys.argv[1:4]
    old, only = 'old' in sys.argv, [int(v) for v in sys.argv[4:] if v.isdigit()]
    doors, path = read(mod)
    rooms, sheets = {}, collections.defaultdict(list)
    for (did, cam), keys in sorted(path.items(), key=lambda k: (doors[k[0][0]][0], k[0])):
        if only and did not in only:
            continue
        room, w = doors[did]
        if room not in rooms:
            rooms.clear()
            rooms[room] = room_view.Room(U, room, old)
        R, keys = rooms[room], np.array(keys)
        gate, a = np.array([float(v) for v in w[3:6]]), float(w[7])
        f = np.array([-np.sin(a), 0, -np.cos(a)]); s = np.array([f[2], 0, -f[0]])
        man, fade = shots_check.path(U, int(w[6]) + 3000), int(w[-3])
        for fr in (0, fade // 2, fade):
            k = [np.interp(fr, keys[:, 0], keys[:, j]) for j in range(1, 7)]
            eye, way = np.array(k[:3]), np.array(k[3:]) - k[:3]
            pic, d, who = R.look(eye, way, high=26.1, size=(160, 90), w=True)
            m = man(fr); p = gate + m[0] * s + m[1] * np.array([0, 1, 0]) + m[2] * f + (0, -5, 0) - eye
            way = way / np.linalg.norm(way); r = np.cross(way, (0, -1, 0)); r /= np.linalg.norm(r); u = np.cross(r, way)
            z, t = p @ way, np.tan(np.radians(26.1) / 2)
            x, y = (p @ r / z / (t * 16 / 9) + 1) * 80, (1 - p @ u / z / t) * 45
            seen = z > 0 and 0 <= x < 160 and 0 <= y < 90
            cover = seen and d[int(y), int(x)] < z - 2
            near = (d < 6).mean()
            print('%d gate %4d camera %d frame %3d: nothing %3.0f%%, against the eye %3.0f%% %s, man %s' % (
                room, did, cam, fr, 100 * (who < 0).mean(), 100 * near,
                [int(q) for q, _ in collections.Counter(who[d < 6].tolist()).most_common(3)],
                'COVERED by %d' % who[int(y), int(x)] if cover else 'seen' if seen else 'out of the picture'), flush=True)
            im = Image.fromarray(pic); D = ImageDraw.Draw(im)
            if seen:
                D.ellipse([x - 3, y - 3, x + 3, y + 3], outline='red' if cover else 'lime')
            D.text((2, 1), '%d c%d f%d' % (did, cam, fr), fill='yellow')
            sheets[room].append(im)
    os.makedirs(out, exist_ok=True)
    for room, ims in sheets.items():
        c = 6
        sh = Image.new('RGB', (160 * c, 90 * -(-len(ims) // c)))
        for i, im in enumerate(ims):
            sh.paste(im, (i % c * 160, i // c * 90))
        sh.save(os.path.join(out, '%d%s.png' % (room, '_old' if old else '')))
