#!/usr/bin/env python3
"""A WWE 2K24 prop (Props/<id>_<name>/) -> a SvR 2011 weapon mod (Mods/Weapons/<folder>/: weapon.pac + manifest.txt).

Everything is read from the player's own games: the 2K24 archives (and its Oodle dll) and SvR 2011's
pac/bg/bgEtc.pac. Nothing of either game is in this repository.

The weapon.pac is built on a stock 2011 weapon's pack (--template, default 87, the drink cup: one node,
one mesh, one texture, shader yDefault): its model file keeps its header, node, shader parameters and
texture NAME (a 2011 weapon's model finds its textures by name), and gets the prop's vertices, texture
coordinates and triangles. Models in WWE '13's layout crash 2011 as weapons, so nothing else is tried.

2K24 -> 2011 (docs/K24_FORMATS.md): centimetres -> 10 cm units (x 0.1); the prop's origin is the hand in
both games and the working end points to -x in both (measured on 2011's baseball bat and the 2K24
microphone). Normals and winding as 2011 stores them (measured 28 Dec on stock weapons 3, 27 and 87, on stock
characters and on stock RAW): the normal points AWAY from the side a face is seen from, and cross(P1 - P0,
P2 - P0) lies along it. 2K24's normals point at the viewer with the triangles wound against them: so the
normals are turned round and the triangles kept. (Until 28 Dec this tool turned the triangles instead, which
left both the wrong way: the microphone was lit from behind.) The turn about the long axis (--roll) is a
guess until it is seen in a hand.

  k24_weapon.py <2K24 folder with the .cak files> <prop folder name, e.g. 0159_WWE_Microphone>
                <SvR 2011 game folder> <out folder> [--like 27] [--template 87] [--name "Microphone"]
                [--max-texture 256] [--roll 0] [--scale 0.1] [--sounds N] [--break-hits N] [--no-center]
"""
import argparse
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import jboy  # noqa: E402
import k24_cak  # noqa: E402
import svrfmt  # noqa: E402

_SIZES = {'R32_G32_B32': 12, 'R8_G8_B8_A8': 4, 'R8': 1, 'R32': 4, 'R32_G32': 8, 'R16_G16': 4,
          'R16_G16_B16_A16': 8, 'R32_G32_B32_A32': 16, 'R8_G8': 2, 'R16': 2}


def read_mdl(d):
    """A 2K24 .mdl ("MDL!") with one mesh buffer: {'positions', 'normals', 'uvs', 'tris', 'names'}.

    Chunks: TEXT (strings), BONE, AtPt, MTL!, MBfD (vertex streams), LODs (u16 triangle list), HPL!, END!.
    MBfD: +0x2A u32 vertices, u32 streams; per stream: (4-byte align, not before the first) 12 bytes of
    hashes, u16 semantic, u16 format, u16 type, u16 0 (string numbers), align to the component size, data.
    """
    if d[:4] != b'MDL!':
        raise ValueError('not a 2K24 model ("MDL!")')
    chunks = {}
    o = struct.unpack_from('<I', d, 4)[0] - 4
    while o + 8 <= len(d):
        tag, size = d[o:o + 4], struct.unpack_from('<I', d, o + 4)[0]
        chunks.setdefault(tag, []).append((o + 8, size))
        o += 8 + size
    t = chunks[b'TEXT'][0][0]
    n = struct.unpack_from('<I', d, t)[0]
    base = t + 4 + 4 * n
    strs = [d[base + x:d.index(b'\0', base + x)].decode('latin1') for x in struct.unpack_from('<%dI' % n, d, t + 4)]
    if len(chunks.get(b'MBfD', ())) != 1 or len(chunks.get(b'LODs', ())) != 1:
        raise ValueError('model with %d mesh buffers (only one is read yet)' % len(chunks.get(b'MBfD', ())))
    o = chunks[b'MBfD'][0][0]
    nv, ns = struct.unpack_from('<II', d, o + 0x2A)
    p = o + 0x32
    out = {'names': strs, 'uvs': None}
    for s in range(ns):
        if s:
            p = (p + 3) & ~3
        sem, fmt, _typ, _z = struct.unpack_from('<4H', d, p + 12)
        p += 20
        comp = int(strs[fmt].split('_')[0][1:]) // 8
        p = (p + comp - 1) // comp * comp
        if strs[sem] == 'POSITION':
            out['positions'] = [struct.unpack_from('<3f', d, p + 12 * i) for i in range(nv)]
        elif strs[sem] == 'NORMAL':
            out['normals'] = [tuple(x / 127.0 for x in struct.unpack_from('<3b', d, p + 4 * i)) for i in range(nv)]
        elif strs[sem] == 'TEXCOORD' and out['uvs'] is None:
            out['uvs'] = [struct.unpack_from('<2f', d, p + 8 * i) for i in range(nv)]
        p += _SIZES[strs[fmt]] * nv
    lo = chunks[b'LODs'][0][0]
    ni = struct.unpack_from('<I', d, lo + 10)[0]
    idx = struct.unpack_from('<%dH' % ni, d, lo + 14)
    out['tris'] = [idx[i:i + 3] for i in range(0, ni - 2, 3)]
    return out


def stripify(tris):
    """Triangles -> one strip joined by repeated indices, in jboy.strip_to_tris' convention."""
    out = []
    for a, b, c in tris:
        if out:
            # an even number of indices so far keeps the next triangle on an even position
            out += [out[-1], a] if len(out) % 2 == 0 else [out[-1], out[-1], a]
        out += [a, b, c]
    return out


def sphere(points):
    lo = [min(p[k] for p in points) for k in range(3)]
    hi = [max(p[k] for p in points) for k in range(3)]
    c = [(a + b) / 2 for a, b in zip(lo, hi)]
    return (c[0], c[1], c[2], max(math.dist(c, p) for p in points))


def dds_cut(dds, max_side):
    """A DXT1 / DXT5 .dds without its biggest mips, so that no side is over max_side."""
    h, w, _lin, _d, mips = struct.unpack_from('<5I', dds, 12)
    fourcc = dds[84:88]
    bpb = {b'DXT1': 8, b'DXT5': 16, b'DXT3': 16}[fourcc]
    o = 128
    while max(w, h) > max_side and mips > 1:
        o += max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * bpb
        w, h, mips = max(1, w // 2), max(1, h // 2), mips - 1
    head = bytearray(dds[:128])
    struct.pack_into('<3I', head, 12, h, w, max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * bpb)
    struct.pack_into('<I', head, 28, mips)
    return bytes(head) + dds[o:]


def texture_set(textures):
    """2011's texture set (PACH entry 0xA): u32 count, u32 0x100, u32 0, u32 16; per texture name[16], "dds",
    u32 size, u32 offset, u32 0; then the .dds files."""
    out = bytearray(struct.pack('<4I', len(textures), 0x100, 0, 16))
    o = 16 + 32 * len(textures)
    for name, dds in textures:
        out += name.encode('latin1')[:15].ljust(16, b'\0') + b'dds\0' + struct.pack('<3I', len(dds), o, 0)
        o += len(dds) + (-len(dds) % 16)
    for _name, dds in textures:
        out += dds + bytes(-len(dds) % 16)
    return bytes(out)


def stock_pack(game, pack_id):
    data = open(os.path.join(game, 'pac', 'bg', 'bgEtc.pac'), 'rb').read()
    for typ, ents in svrfmt.epac_read(data)[1]:
        if typ.strip() != b'STG':
            continue
        for nm, blob in ents:
            if nm.split(b'\0')[0] == b'WPON':
                for i, x in svrfmt.pach_read(blob):
                    if i == pack_id:
                        return svrfmt.pach_read(_un(x))
    raise ValueError('weapon pack %d not found in bgEtc.pac' % pack_id)


def _un(b):
    return svrfmt.unbpe(b) if b[:4] == b'BPE ' else b


def build(cak_dir, prop, game, out_dir, like=27, template=87, name=None, max_texture=256, roll=0.0, scale=0.1,
          sounds=None, break_hits=None, center=True):
    k24_cak.OODLE_DIRS.append(cak_dir)
    mdl = tex = None
    want = ('props/%s/' % prop).lower()
    for c in k24_cak.open_folder(cak_dir):          # later archives win
        for e in c.entries:
            p = e.path.lower()
            if not p.startswith(want):
                continue
            if p.endswith('.mdl'):
                mdl = c.read(e)
            elif p.endswith('_color.tex') or (p.endswith('.tex') and tex is None and '_nrm' not in p):
                tex = c.read(e)
        c.close()
    if mdl is None or tex is None:
        raise ValueError('prop %s: %s not found in the archives' % (prop, 'model' if mdl is None else 'colour texture'))
    m = read_mdl(mdl)
    if tex[84:88] not in (b'DXT1', b'DXT5', b'DXT3'):
        raise ValueError('colour texture is %r: only DXT1 / DXT3 / DXT5 are taken yet' % tex[84:88])
    tex = dds_cut(tex, max_texture)

    cr, sr = math.cos(math.radians(roll)), math.sin(math.radians(roll))

    def turn(v, s=1.0):
        x, y, z = v
        return (x * s, (y * cr - z * sr) * s, (y * sr + z * cr) * s)

    src = m['positions']
    if center:
        # the part in the hand (3 cm either side of the origin): its axis goes through the origin
        grip = [p for p in src if abs(p[0]) <= 3.0] or src
        cy = (min(p[1] for p in grip) + max(p[1] for p in grip)) / 2
        cz = (min(p[2] for p in grip) + max(p[2] for p in grip)) / 2
        src = [(p[0], p[1] - cy, p[2] - cz) for p in src]
        moved = (cy, cz)
    else:
        moved = (0.0, 0.0)
    pos = [turn(p, scale) for p in src]
    nrm = [tuple(-c for c in turn(n)) for n in m['normals']]
    kids = stock_pack(game, template)
    model = jboy.read(_un(dict(kids)[0]))
    if len(model.meshes) != 1 or len(model.nodes) != 1 or len(model.textures) != 1:
        raise ValueError('template %d is not a one-mesh, one-node, one-texture weapon' % template)
    mesh = model.meshes[0]
    prim = mesh.strips[0][0]
    mesh.verts = [p + n + (0xFFFFFFFF,) for p, n in zip(pos, nrm)]
    mesh.weights = [[(mesh.weights[0][0][0], 1.0)] * len(pos)]
    mesh.uvs = list(m['uvs'])
    mesh.strips = [(prim, stripify([(a, b, c) for a, b, c in m['tris']]))]
    sp = sphere(pos)
    raw = bytearray(mesh.raw)
    struct.pack_into('>4f', raw, 0xA4, *sp)
    mesh.raw = bytes(raw)
    model.nodes[0]['sphere'] = sp
    jb = jboy.write(model)
    back = jboy.read(jb)
    got = set(tuple(sorted(t)) for t in jboy.strip_to_tris(back.meshes[0].strips[0][1]))
    if got != set(tuple(sorted(t)) for t in m['tris']):
        raise ValueError('strip check failed')
    pac = svrfmt.pach_write([(0, jb), (0xA, texture_set([(model.textures[0], tex)]))])
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, 'weapon.pac'), 'wb') as f:
        f.write(pac)
    lines = ['type=weapon', 'name=%s' % (name or prop.split('_', 1)[-1].replace('_', ' ')), 'like=%d' % like,
             'pool=extreme']
    if sounds is not None:
        lines.append('sounds=%d' % sounds)
    if break_hits is not None:
        lines.append('break_hits=%d' % break_hits)
    with open(os.path.join(out_dir, 'manifest.txt'), 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    lo = [min(p[k] for p in pos) for k in range(3)]
    hi = [max(p[k] for p in pos) for k in range(3)]
    return {'moved_cm': moved, 'vertices': len(pos), 'triangles': len(m['tris']), 'strip': len(mesh.strips[0][1]), 'pack_kb': len(pac) / 1024.0,
            'box': (lo, hi), 'texture': (model.textures[0], struct.unpack_from('<2I', tex, 12), tex[84:88].decode())}


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('cak_dir')
    ap.add_argument('prop')
    ap.add_argument('game')
    ap.add_argument('out')
    ap.add_argument('--like', type=int, default=27)
    ap.add_argument('--template', type=int, default=87)
    ap.add_argument('--name')
    ap.add_argument('--max-texture', type=int, default=256)
    ap.add_argument('--roll', type=float, default=0.0)
    ap.add_argument('--scale', type=float, default=0.1)
    ap.add_argument('--sounds', type=int)
    ap.add_argument('--break-hits', type=int)
    ap.add_argument('--no-center', action='store_true', help="keep the prop's own origin (default: the handle's axis is moved onto it)")
    a = ap.parse_args(argv)
    r = build(a.cak_dir, a.prop, a.game, a.out, a.like, a.template, a.name, a.max_texture, a.roll, a.scale, a.sounds,
              a.break_hits, not a.no_center)
    print('%s: %d vertices, %d triangles (strip of %d), pack %.0f KB' % (a.out, r['vertices'], r['triangles'],
                                                                      r['strip'], r['pack_kb']))
    print('box (10 cm units): %s .. %s' % tuple('(%.2f %.2f %.2f)' % tuple(b) for b in r['box']))
    print('handle moved by y %.2f, z %.2f cm' % r['moved_cm'])
    print('texture %s %dx%d %s' % (r['texture'][0], r['texture'][1][1], r['texture'][1][0], r['texture'][2]))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
