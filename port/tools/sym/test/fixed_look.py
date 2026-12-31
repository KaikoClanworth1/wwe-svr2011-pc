"""Every fixed camera of some rooms looked through offline (room_view.py), two men in the middle of its area, as the shot starts and
once the lens has settled:   py fixed_look.py <SYM unpacked> <fix_camera_sim.exe> <out folder> <room> [room ...]
Per eye: how much is nothing, how much is closer than 6, whether something stands before the men. One sheet a room.
Cars, doors' leaves and objects are not in it."""
import os
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import room_view  # noqa: E402
import sym_shots  # noqa: E402
import sym_tables as T  # noqa: E402

if __name__ == '__main__':
    unpacked, sim, out, rooms = sys.argv[1], sys.argv[2], sys.argv[3], [int(r) for r in sys.argv[4:]]
    os.makedirs(out, exist_ok=True)
    for room in rooms:
        dx, dz = T.offset(os.path.join(unpacked, 'bg', 'stg_%04d' % room))
        lines = sym_shots.fixed_lines(unpacked, room, dx, dz)
        R = room_view.Room(unpacked, room)
        got = subprocess.run([sim], input='\n'.join(lines), capture_output=True, text=True).stdout.splitlines()
        W, H = 256, 144
        shots = [g.split() for g in got if g.split()[2] in ('1', '600')]
        sheet = Image.new('RGB', (W * 6, (H + 12) * ((len(shots) + 5) // 6)))
        for i, g in enumerate(shots):
            area = [float(v) for v in lines[int(g[0])].split()[1:4]]
            eye, way = np.array([float(v) for v in g[3:6]]), np.array([float(v) for v in g[6:9]])
            pic, dist, _ = R.look(eye, way, high=float(g[9]), size=(W, H), w=True)
            man = np.array([area[0], area[1] - 10, area[2]]) - eye
            r = np.cross(way, (0, -1, 0)); r /= np.linalg.norm(r)
            u = np.cross(r, way)
            th = np.tan(np.radians(float(g[9])) / 2)
            z = man @ way
            x, y = int((man @ r / z / (th * W / H) + 1) / 2 * W), int((1 - man @ u / z / th) / 2 * H)
            hid = 0 <= x < W and 0 <= y < H and dist[y, x] < z - 4
            im = Image.fromarray(pic)
            ImageDraw.Draw(im).ellipse([x - 4, y - 8, x + 4, y + 8], outline=(255, 0, 0) if hid else (0, 255, 0))
            at = (i % 6 * W, i // 6 * (H + 12))
            sheet.paste(im, (at[0], at[1] + 12))
            ImageDraw.Draw(sheet).text((at[0] + 2, at[1]), '%d: area %s eye %s, update %s, %s high' % (room, g[0], g[1], g[2], g[9]), fill=(255, 255, 0))
            print('%d area %s eye %s update %3s: nothing %3.0f %%, near %3.0f %%, %s, %s high, %s' % (
                room, g[0], g[1], g[2], 100 * np.isinf(dist).mean(), 100 * (dist < 6).mean(), 'COVERED' if hid else 'clear', g[9], ' '.join(g[10:])), flush=True)
        sheet.save(os.path.join(out, 'fixed_%d.png' % room))
