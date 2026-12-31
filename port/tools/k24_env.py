"""WWE 2K24 arena ambient light, read from its environment pictures (for the Mod Maker's lights from a game folder).

    py tools/k24_env.py <2K24 game folder> <arena number> [<arena number> ...] [--json]
    py tools/k24_env.py <2K24 game folder> <arena numbers ...> --check <blender.exe>      (a check of the reader only)

--json: one JSON line an arena: {"arena", "parts" (names of its parts: the nearest thing to a show name),
"hall", "ring" (cube numbers, GUESSES: let the maker switch), "cubes": [{"above": [r, g, b], "below": [r, g, b]}, ...]}.
The numbers it prints are read from the maker's own game: none are kept in this repository.

Measured (29 Dec, docs/K24_SUPPORT_PLAN.md 9.21): Arena/Main/<n>/ibl/Textures/PreFltEnv.tex is a DX10 .dds
of format 95 (BC6H, unsigned HDR), 256 x 256, 9 sizes, holding 5 to 7 cubes of 6 faces one after the other
(87,408 bytes a face; faces +X -X +Y -Y +Z -Z, told from which two differ from the other four). This tool
decodes the 16 x 16 size of every face itself (16 blocks; no Blender, no other program) and prints, for each
cube, the mean LINEAR colour arriving from above and from below: (+Y face + twice the mean of the four
sides' upper halves) / 3, and the same downwards. No exposure is applied: use the colours and their
ratios, not the absolute level. --check compares every decoded pixel with Blender's reading of the same face.
GUESS: which cube stands where. ibl/illumination.gi.jsfb names boxes IBL_01.. with a middle and a size in
cm; the order of the cubes against those names is not proven. The tool calls cube 0 the hall and, for the
ring, the cube with the strongest light from below among those whose light from below is bluer than red
(the lit canvas throws the ring light back); with none such, the strongest from below.
"""
import json
import os
import re
import struct
import subprocess
import sys
import tempfile

FACE, AT16, N16 = 87408, 87040, 256

# ---- BC6H, unsigned (the Khronos / Direct3D 11 block layout), written for this tool -----------------
# a field list a mode: (name, first bit, count) low bit first; 'm' the mode bits, 'd' the shape,
# endpoints r/g/b + w x y z; a count below 0 = that many bits, HIGHEST first
def _L(text):
    out = []
    for t in text.split():
        n, r = t.split('.')
        if '-' in r:
            hi, lo = (int(v) for v in r.split('-'))
            out.append((n, lo, hi - lo + 1) if hi >= lo else (n, lo, -(lo - hi + 1)))
        else:
            out.append((n, int(r), 1))
    return out

_HEAD = 'rw.9-0 gw.9-0 bw.9-0 '
MODES = {   # mode bits: (regions, deltas?, endpoint bits, (delta bits r g b), fields behind the mode bits)
    0x00: (2, 1, 10, (5, 5, 5), _L('gy.4 by.4 bz.4 ' + _HEAD + 'rx.4-0 gz.4 gy.3-0 gx.4-0 bz.0 gz.3-0 bx.4-0 bz.1 by.3-0 ry.4-0 bz.2 rz.4-0 bz.3 d.4-0')),
    0x01: (2, 1, 7, (6, 6, 6), _L('gy.5 gz.4 gz.5 rw.6-0 bz.0 bz.1 by.4 gw.6-0 by.5 bz.2 gy.4 bw.6-0 bz.3 bz.5 bz.4 rx.5-0 gy.3-0 gx.5-0 gz.3-0 bx.5-0 by.3-0 ry.5-0 rz.5-0 d.4-0')),
    0x02: (2, 1, 11, (5, 4, 4), _L(_HEAD + 'rx.4-0 rw.10 gy.3-0 gx.3-0 gw.10 bz.0 gz.3-0 bx.3-0 bw.10 bz.1 by.3-0 ry.4-0 bz.2 rz.4-0 bz.3 d.4-0')),
    0x06: (2, 1, 11, (4, 5, 4), _L(_HEAD + 'rx.3-0 rw.10 gz.4 gy.3-0 gx.4-0 gw.10 gz.3-0 bx.3-0 bw.10 bz.1 by.3-0 ry.3-0 bz.0 bz.2 rz.3-0 gy.4 bz.3 d.4-0')),
    0x0A: (2, 1, 11, (4, 4, 5), _L(_HEAD + 'rx.3-0 rw.10 by.4 gy.3-0 gx.3-0 gw.10 bz.0 gz.3-0 bx.4-0 bw.10 by.3-0 ry.3-0 bz.1 bz.2 rz.3-0 bz.4 bz.3 d.4-0')),
    0x0E: (2, 1, 9, (5, 5, 5), _L('rw.8-0 by.4 gw.8-0 gy.4 bw.8-0 bz.4 rx.4-0 gz.4 gy.3-0 gx.4-0 bz.0 gz.3-0 bx.4-0 bz.1 by.3-0 ry.4-0 bz.2 rz.4-0 bz.3 d.4-0')),
    0x12: (2, 1, 8, (6, 5, 5), _L('rw.7-0 gz.4 by.4 gw.7-0 bz.2 gy.4 bw.7-0 bz.3 bz.4 rx.5-0 gy.3-0 gx.4-0 bz.0 gz.3-0 bx.4-0 bz.1 by.3-0 ry.5-0 rz.5-0 d.4-0')),
    0x16: (2, 1, 8, (5, 6, 5), _L('rw.7-0 bz.0 by.4 gw.7-0 gy.5 gy.4 bw.7-0 gz.5 bz.4 rx.4-0 gz.4 gy.3-0 gx.5-0 gz.3-0 bx.4-0 bz.1 by.3-0 ry.4-0 bz.2 rz.4-0 bz.3 d.4-0')),
    0x1A: (2, 1, 8, (5, 5, 6), _L('rw.7-0 bz.1 by.4 gw.7-0 by.5 gy.4 bw.7-0 bz.5 bz.4 rx.4-0 gz.4 gy.3-0 gx.4-0 bz.0 gz.3-0 bx.5-0 by.3-0 ry.4-0 bz.2 rz.4-0 bz.3 d.4-0')),
    0x1E: (2, 0, 6, (6, 6, 6), _L('rw.5-0 gz.4 bz.0 bz.1 by.4 gw.5-0 gy.5 by.5 bz.2 gy.4 bw.5-0 gz.5 bz.3 bz.5 bz.4 rx.5-0 gy.3-0 gx.5-0 gz.3-0 bx.5-0 by.3-0 ry.5-0 rz.5-0 d.4-0')),
    0x03: (1, 0, 10, (10, 10, 10), _L(_HEAD + 'rx.9-0 gx.9-0 bx.9-0')),
    0x07: (1, 1, 11, (9, 9, 9), _L(_HEAD + 'rx.8-0 rw.10 gx.8-0 gw.10 bx.8-0 bw.10')),
    0x0B: (1, 1, 12, (8, 8, 8), _L(_HEAD + 'rx.7-0 rw.10-11 gx.7-0 gw.10-11 bx.7-0 bw.10-11')),
    0x0F: (1, 1, 16, (4, 4, 4), _L(_HEAD + 'rx.3-0 rw.10-15 gx.3-0 gw.10-15 bx.3-0 bw.10-15')),
}
SHAPES = [0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80, 0xC800, 0xFFEC, 0xFE80, 0xE800, 0xFFE8, 0xFF00, 0xFFF0, 0xF000,
          0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE, 0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C]   # bit i = pixel i in region 2
ANCHOR = [15] * 16 + [15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2]
W3 = [0, 9, 18, 27, 37, 46, 55, 64]
W4 = [0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64]


def bc6h_block(block, seen=None):
    """16 pixels of (r, g, b) as 16-bit half-float bit patterns, row by row from the top"""
    v = int.from_bytes(block, 'little')
    m = v & 3 if (v & 3) < 2 else v & 31
    if m not in MODES:
        return [(0, 0, 0)] * 16
    if seen is not None:
        seen[m] = seen.get(m, 0) + 1
    regions, deltas, bits, dbits, fields = MODES[m]
    at = 2 if m < 2 else 5
    e = dict.fromkeys(('rw', 'gw', 'bw', 'rx', 'gx', 'bx', 'ry', 'gy', 'by', 'rz', 'gz', 'bz', 'd'), 0)
    for name, first, count in fields:
        if count > 0:
            e[name] |= ((v >> at) & ((1 << count) - 1)) << first
            at += count
        else:
            for k in range(-count):
                e[name] |= ((v >> at) & 1) << (first - k)
                at += 1
    mask = (1 << bits) - 1
    ends = []
    for ci, c in enumerate('rgb'):
        w = e[c + 'w']
        row = [w]
        for k in 'xyz'[:regions * 2 - 1]:
            x = e[c + k]
            if deltas:
                if x >> (dbits[ci] - 1):
                    x -= 1 << dbits[ci]
                x = (w + x) & mask
            row.append(x)
        ends.append([q if bits >= 15 else 0 if q == 0 else 0xFFFF if q == mask else ((q << 16) + 0x8000) >> bits for q in row])
    shape = SHAPES[e['d']] if regions == 2 else 0
    ib, weights = (3, W3) if regions == 2 else (4, W4)
    out = []
    for i in range(16):
        n = ib - 1 if i == 0 or (regions == 2 and i == ANCHOR[e['d']]) else ib
        w = weights[(v >> at) & ((1 << n) - 1)]
        at += n
        r = 2 * ((shape >> i) & 1)
        out.append(tuple((((ends[c][r] * (64 - w) + ends[c][r + 1] * w + 32) >> 6) * 31) >> 6 for c in range(3)))
    return out


def faces(game, number, seen=None):
    """the arena's cube faces at 16 x 16: arrays (16, 16, 3) of linear floats, row 0 the top"""
    import numpy as np
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import k24_arena
    G = game if hasattr(game, 'get') else k24_arena.Game(game)
    d = G.get('arena/main/%05d/ibl/textures/prefltenv.tex' % int(number))
    if d[:4] != b'DDS ' or struct.unpack_from('<I', d, 128)[0] != 95 or (len(d) - 148) % FACE:
        raise ValueError('arena %s: not the BC6H cube set this tool knows' % number)
    out = []
    for i in range((len(d) - 148) // FACE):
        o = 148 + i * FACE + AT16
        img = np.zeros((16, 16, 3), np.uint16)
        for b in range(16):
            px = bc6h_block(d[o + b * 16:o + b * 16 + 16], seen)
            for k in range(16):
                img[(b // 4) * 4 + k // 4, (b % 4) * 4 + k % 4] = px[k]
        out.append(img.view(np.float16).astype(np.float64))
    return G, out


def cubes_of(F):
    import numpy as np
    cubes = []
    for c in range(len(F) // 6):
        f = F[c * 6:c * 6 + 6]
        up = f[2].mean((0, 1)) / 3 + 2 / 3 * np.mean([f[k][:8].mean((0, 1)) for k in (0, 1, 4, 5)], 0)
        dn = f[3].mean((0, 1)) / 3 + 2 / 3 * np.mean([f[k][8:].mean((0, 1)) for k in (0, 1, 4, 5)], 0)
        cubes.append({'above': [round(float(v), 5) for v in up], 'below': [round(float(v), 5) for v in dn]})
    return cubes


def pick(cubes):
    lum = lambda c: 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]
    blue = [i for i, c in enumerate(cubes) if c['below'][2] > c['below'][0]]
    return 0, max(blue or range(len(cubes)), key=lambda i: lum(cubes[i]['below']))


def parts_of(G, number):
    names = []
    try:
        for q in G.definition(int(number)):
            m = re.search(r'(titantron|ceiling_lighting|stadium)/([^/]+)/', q.lower())
            if m and m.group(2) not in names:
                names.append(m.group(2))
    except Exception:
        pass
    return names


def blender_faces(folder):                # runs inside Blender (--check only): the same faces, read by Blender
    import glob
    import bpy
    import numpy as np
    for f in sorted(glob.glob(os.path.join(folder, '*.dds'))):
        im = bpy.data.images.load(f)
        w, h = im.size
        p = np.array(im.pixels[:], dtype=np.float64).reshape(h, w, 4)[::-1, :, :3]     # Blender's row 0 is the bottom
        np.save(f[:-4] + '.npy', p)
        bpy.data.images.remove(im)


def check(game, blender, numbers):
    import glob
    import numpy as np
    seen, worst, n = {}, 0.0, 0
    with tempfile.TemporaryDirectory() as t:
        G = game
        mine = {}
        for num in numbers:
            G, F = faces(G, num, seen)
            d = G.get('arena/main/%05d/ibl/textures/prefltenv.tex' % int(num))
            for i, f in enumerate(F):
                h = bytearray(d[:148])
                struct.pack_into('<II', h, 12, 16, 16)
                struct.pack_into('<I', h, 20, N16)
                struct.pack_into('<I', h, 28, 1)
                o = 148 + i * FACE + AT16
                name = '%05d_%02d' % (int(num), i)
                mine[name] = f
                with open(os.path.join(t, name + '.dds'), 'wb') as fh:
                    fh.write(bytes(h) + d[o:o + N16])
        subprocess.run([blender, '-b', '--factory-startup', '--python', os.path.abspath(__file__), '--', '--blender-faces', t], capture_output=True)
        for f in sorted(glob.glob(os.path.join(t, '*.npy'))):
            theirs = np.load(f)
            diff = np.abs(theirs - mine[os.path.basename(f)[:-4]])
            worst = max(worst, float((diff / np.maximum(theirs, 1e-4)).max()))
            n += 1
    print('%d faces against Blender: greatest difference %.5f of the value; blocks by mode %s' % (n, worst, {hex(k): c for k, c in sorted(seen.items())}))
    return 0 if n and worst < 0.002 else 1


def main(a):
    if '--check' in a:
        return check(a[0], a[a.index('--check') + 1], [x for x in a[1:a.index('--check')]])
    js = '--json' in a
    a = [x for x in a if x != '--json']
    if len(a) < 2:
        print(__doc__)
        return 2
    G = a[0]
    for num in a[1:]:
        try:
            G, F = faces(G, num)
        except (ValueError, KeyError) as x:
            print('arena %s: %s' % (num, x), file=sys.stderr)
            continue
        cubes = cubes_of(F)
        hall, ring = pick(cubes)
        if js:
            print(json.dumps({'arena': int(num), 'parts': parts_of(G, num), 'hall': hall, 'ring': ring, 'cubes': cubes}))
        else:
            for c, q in enumerate(cubes):
                print('arena %05d cube %d%s | above %.4f %.4f %.4f | below %.4f %.4f %.4f' % (int(num), c, ' (hall?)' if c == hall else ' (ring?)' if c == ring else '', *q['above'], *q['below']))
    return 0


if __name__ == '__main__':
    if '--blender-faces' in sys.argv:
        blender_faces(sys.argv[sys.argv.index('--blender-faces') + 1])
    else:
        sys.exit(main(sys.argv[1:]))
