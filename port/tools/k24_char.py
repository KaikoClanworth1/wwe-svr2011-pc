#!/usr/bin/env python3
r"""WWE 2K24 character models: reader (step 1 of the character port; no 2011 output yet).

    py k24_char.py info <model.mdl>...                 meshes, bones, skin, per mesh
    py k24_char.py picture <out.png> <model.mdl>...    front + side view, meshes coloured, bones drawn
    py k24_char.py obj <out.obj> <model.mdl>...        the meshes as one .obj (for a look in Blender)
    py k24_char.py build <character folder> <attire folder> <out dir> --template <2011 pac\ch\ch104.pac>
                         [--max-texture 1024] [--fit legs|size] [--hair-joints N] [--hair-chains M] [--sleeves]   -> <out dir>\ch.pac + report.json (K24_GAME = the 2K24 folder)
                         e.g. build 139_John_Cena_2019 139_Default_Attire out --template ...

A character is two models on one skeleton (measured on 139 John Cena, 25 Dec):
  Characters/<id>_<name>/BaseModel/baseModel.mdl      body, head, eyes, teeth, tongue (209 bones)
  Characters/<id>_<name>/<attire>/<id>_Attire.mdl     trunks, pads, boots, hair, cap ... (211 bones: + J_Hair)
Both carry the full bone table; the same names have the same rest pose, so they join by bone NAME.

.mdl "MDL!" chunks: TEXT (strings), BONE, AtPt, MTL!, MBfD (meshes), LODs (triangles), HPL!, END!.
  BONE: f32 2.0, f32 0.5, u32 count, u32; then `count` records of 33 bytes: u16 name, i16 parent,
        3 f32 translation (cm), 3 f32 angles in radians (R = Rz * Ry * Rx), u8 flag (1 on hair bones),
        i32 -1; where that last number is NOT -1 (jiggle bones: 9 here, the header's 4th number) 32 more
        bytes follow before the next record. Record 0 is a dummy called "vector". Up is -Y: the head is near y = -196, the floor y = 0.
  MBfD: u32 meshes; a mesh: u32 name, u32 flags, u16, i32 -1, 6 f32 box, u32 vertices, u32 streams;
        a stream: 12 bytes, u16 semantic, u16 format, u16 type, u16, then the data (aligned to its
        component size; streams start 4-byte aligned). Then the SKIN, 4-byte aligned:
          u16 bone count (highest bone used + 1), u16 P = influences a vertex,
          vertices * P u16 bone numbers (BONE record numbers), 4-byte aligned, vertices * P u8 weights (sum 255),
        then more data we do not read (on the head: 2.9 MB, probably the face shapes: guess), then
        "ENDM", u32 0.
  LODs: u32 levels (4); per level, the finest first: u32 meshes, then each: u16 mesh number, u32 index count, indices (u16, u32 above 65535 vertices),
        4-byte aligned, u32 parts, parts * {u32 material, u32 first index, u32 count}, "ENDM", u32 0.
        (LODs / MTL! layout: found by the Mod Maker chat on props; the same on characters.)
"""
import math
import os
import struct
import sys

_SIZE = lambda f: sum(int(x[1:]) for x in f.split('_')) // 8


class Bad(Exception):
    pass


def chunks(d):
    if d[:4] != b'MDL!':
        raise Bad('not a 2K24 model ("MDL!")')
    o, out = d.find(b'TEXT'), {}
    while 0 <= o and o + 8 <= len(d):
        tag, size = d[o:o + 4], struct.unpack_from('<I', d, o + 4)[0]
        out.setdefault(tag, (o + 8, size))
        o += 8 + size
    return out


def strings(d, ch):
    t = ch[b'TEXT'][0]
    n = struct.unpack_from('<I', d, t)[0]
    base = t + 4 + 4 * n
    return [d[base + x:d.index(b'\0', base + x)].decode('latin1') for x in struct.unpack_from('<%dI' % n, d, t + 4)]


def _rot(rx, ry, rz):
    cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
    # R = Rz * Ry * Rx
    return [[cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx],
            [sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx],
            [-sy, cy * sx, cy * cx]]


def _mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def bones(d, ch=None, strs=None):
    """[{'name', 'parent', 't', 'r' (angles), 'flag', 'world' (x, y, z), 'wrot' (3x3)}], all records"""
    ch = ch or chunks(d)
    strs = strs or strings(d, ch)
    b = ch[b'BONE'][0]
    count = struct.unpack_from('<I', d, b + 8)[0]
    out = []
    p = b + 16
    for i in range(count):
        nm, par = struct.unpack_from('<Hh', d, p)
        f = struct.unpack_from('<6f', d, p + 4)
        r = _rot(*f[3:])
        if 0 <= par < i:
            pw, pr = out[par]['world'], out[par]['wrot']
            w = tuple(pw[k] + sum(pr[k][j] * f[j] for j in range(3)) for k in range(3))
            r = _mul(pr, r)
        else:
            w = tuple(f[:3])
        out.append({'name': strs[nm] if nm < len(strs) else '?%d' % nm, 'parent': par, 't': tuple(f[:3]),
                    'r': tuple(f[3:]), 'flag': d[p + 28], 'world': w, 'wrot': r})
        # (a jiggle bone: its last number is not -1 and 32 more bytes follow, six floats among them)
        p += 33 if struct.unpack_from('<i', d, p + 29)[0] == -1 else 65
    return out


def read(d):
    """-> {'bones': [...], 'materials': [names], 'meshes': [{'name', 'flags', 'pos', 'nrm', 'uv', 'col',
    'per', 'bones': (vertices * per), 'weights': bytes, 'indices', 'parts': [(material, first, count)]}]}"""
    ch = chunks(d)
    for t in (b'TEXT', b'MTL!', b'MBfD', b'LODs'):   # (an arena's set has no BONE part)
        if t not in ch:
            raise Bad('the model has no %s part' % t.decode())
    strs = strings(d, ch)
    o = ch[b'MTL!'][0]
    mats = [strs[i] for i in struct.unpack_from('<%dI' % struct.unpack_from('<I', d, o)[0], d, o + 4)]
    o, size = ch[b'MBfD']
    p, meshes = o + 4, []
    for _ in range(struct.unpack_from('<I', d, o)[0]):
        nm, fl = struct.unpack_from('<II', d, p)
        nv, ns = struct.unpack_from('<II', d, p + 38)
        if nm >= len(strs) or ns > 32 or nv * 12 > size:
            raise Bad('a mesh header cannot be read')
        p += 46
        m = {'name': strs[nm], 'flags': fl, 'pos': None, 'nrm': None, 'uv': None, 'col': None, 'streams': []}
        for s in range(ns):
            if s:
                p += -(p - o) % 4
            sem, fmt, _typ, _z = struct.unpack_from('<4H', d, p + 12)
            p += 20
            f, sm = strs[fmt], strs[sem]
            p += -p % (int(f.split('_')[0][1:]) // 8)
            m['streams'].append((sm, f))
            if sm == 'POSITION' and m['pos'] is None:
                m['pos'] = [struct.unpack_from('<3f', d, p + 12 * i) for i in range(nv)]
            elif sm == 'NORMAL' and m['nrm'] is None and f == 'R8_G8_B8_A8':
                m['nrm'] = [struct.unpack_from('<3b', d, p + 4 * i) for i in range(nv)]
            elif sm == 'TEXCOORD' and m['uv'] is None and f == 'R32_G32':
                m['uv'] = [struct.unpack_from('<2f', d, p + 8 * i) for i in range(nv)]
            elif sm == 'COLOR' and m['col'] is None and f == 'R8_G8_B8_A8':
                m['col'] = d[p:p + 4 * nv]
            p += _SIZE(f) * nv
        p += -(p - o) % 4
        _nb, per = struct.unpack_from('<2H', d, p)
        if per > 16:
            raise Bad("a mesh's skin cannot be read")
        m['per'] = per
        m['bones'] = struct.unpack_from('<%dH' % (nv * per), d, p + 4)
        w = p + 4 + 2 * nv * per
        w += -(w - o) % 4
        m['weights'] = d[w:w + nv * per]
        # (then a number a vertex: the vertex's id before the mesh was cut along its seams; the hidden
        # polygon lists - HPL! - name vertices by it)
        q = w + nv * per
        q += -(q - o) % 4
        m['ids'] = struct.unpack_from('<%dI' % nv, d, q)
        e = d.find(b'ENDM', w + nv * per, o + size)
        if e < 0 or m['pos'] is None:
            raise Bad("a mesh's end cannot be found")
        m['unread'] = e - (w + nv * per)
        m['shape_data'] = d[q + 4 * nv:e]
        m['strings'] = strs
        p = e + 8
        meshes.append(m)
    if p != o + size:
        raise Bad('the meshes do not fill their part (%d bytes off)' % (o + size - p))
    o, size = ch[b'LODs']
    levels, count = struct.unpack_from('<II', d, o)
    p = o + 4
    for lv in range(levels):   # (detail levels, the finest first: u32 meshes, then the meshes it has)
        n_ = struct.unpack_from('<I', d, p)[0]
        p += 4
        for _k in range(n_):
            num, ni = struct.unpack_from('<HI', d, p)
            if num >= len(meshes):
                raise Bad('a detail level names mesh %d' % num)
            m = meshes[num]
            wide = len(m['pos']) > 0xFFFF
            idx = struct.unpack_from('<%d%s' % (ni, 'I' if wide else 'H'), d, p + 6)
            p += 6 + (4 if wide else 2) * ni
            p += -(p - o) % 4
            np_ = struct.unpack_from('<I', d, p)[0]
            p += 4
            parts = []
            for _ in range(np_):
                mat, first, cnt = struct.unpack_from('<3I', d, p)
                p += 12
                if mat >= len(mats) or first + cnt > ni:
                    raise Bad("a mesh's parts cannot be read")
                parts.append((mats[mat], first, cnt))
            if d[p:p + 4] != b'ENDM' or (idx and max(idx) >= len(m['pos'])):
                raise Bad("a mesh's triangles cannot be read")
            p += 8
            m.setdefault('lods', {})[lv] = (idx, parts)
            if lv == 0:
                m['indices'], m['parts'] = idx, parts
    for m in meshes:           # (a prop's coarser copies are meshes of their own, in the later levels only)
        if 'indices' not in m and m.get('lods'):
            m['first_level'] = min(m['lods'])
            m['indices'], m['parts'] = m['lods'][m['first_level']]
    if p != o + size or any('indices' not in m for m in meshes):
        raise Bad('the detail levels cannot be read (%d bytes off)' % (o + size - p))
    hp = ch.get(b'HPL!')
    return {'bones': bones(d, ch, strs) if b'BONE' in ch else [], 'materials': mats, 'meshes': meshes,
            'hidden': hidden_lists(d[hp[0]:hp[0] + hp[1]]) if hp and hp[1] else []}


def info(path):
    c = read(open(path, 'rb').read())
    bn = c['bones']
    print('%s: %d bones, %d meshes, %d vertices, %d triangles' % (
        os.path.basename(path), len(bn), len(c['meshes']), sum(len(m['pos']) for m in c['meshes']),
        sum(len(m['indices']) for m in c['meshes']) // 3))
    for m in c['meshes']:
        tot = {}
        for i, b in enumerate(m['bones']):
            if m['weights'][i]:
                tot[b] = tot.get(b, 0) + m['weights'][i]
        top = sorted(tot, key=lambda b: -tot[b])[:4]
        print('  %-20s %6d vertices %6d triangles, %d bones a vertex, %3d bones used: %s%s' % (
            m['name'], len(m['pos']), len(m['indices']) // 3, m['per'], len(tot),
            ', '.join(bn[b]['name'] for b in top), ('  [%d bytes not read]' % m['unread']) if m['unread'] > 64 else ''))
        for mat, _f, cnt in m['parts']:
            print('      %-28s %d triangles' % (mat, cnt // 3))
    return c


def picture(out, paths, size=900):
    from PIL import Image, ImageDraw
    cs = [read(open(p, 'rb').read()) for p in paths]
    img = Image.new('RGB', (size * 2, size), (24, 24, 28))
    dr = ImageDraw.Draw(img)
    pal = [(230, 120, 90), (120, 200, 120), (110, 150, 240), (240, 200, 90), (200, 120, 220), (110, 220, 220),
           (240, 150, 190), (170, 170, 170), (150, 110, 70), (120, 240, 160), (250, 250, 140), (140, 140, 250)]
    sc = (size - 40) / 215.0

    def pt(v, view):
        return (view * size + size / 2 + (v[0] if view == 0 else v[2]) * sc, size - 20 + v[1] * sc)

    k = 0
    for c in cs:
        for m in c['meshes']:
            col = pal[k % len(pal)]
            k += 1
            ix = m['indices']
            for view in (0, 1):
                pts = [pt(v, view) for v in m['pos']]
                for t in range(0, len(ix) - 2, 3):
                    a, b, cc = pts[ix[t]], pts[ix[t + 1]], pts[ix[t + 2]]
                    dr.line([a, b, cc, a], fill=col)
    for view in (0, 1):
        bn = cs[-1]['bones']
        for b in bn:
            if b['name'].startswith('J_') and 0 <= b['parent'] and bn[b['parent']]['name'].startswith('J_'):
                dr.line([pt(bn[b['parent']]['world'], view), pt(b['world'], view)], fill=(255, 255, 255), width=2)
        for b in bn:
            if b['name'].startswith('J_'):
                x, y = pt(b['world'], view)
                dr.ellipse([x - 2, y - 2, x + 2, y + 2], fill=(255, 40, 40))
    img.save(out)


def obj(out, paths):
    base = 1
    with open(out, 'w') as f:
        for p in paths:
            for m in read(open(p, 'rb').read())['meshes']:
                f.write('o %s\n' % m['name'])
                for v in m['pos']:
                    f.write('v %.4f %.4f %.4f\n' % (v[0], -v[1], -v[2]))
                ix = m['indices']
                for t in range(0, len(ix) - 2, 3):
                    f.write('f %d %d %d\n' % (ix[t] + base, ix[t + 2] + base, ix[t + 1] + base))
                base += len(m['pos'])


# ---- step 2: a 2011 superstar model (through svr11_build.py, the builder the FBX import uses)

# 2K24 bone -> the 2011 bone it becomes (one each). Everything else folds into FOLD's bone or, without an
# entry there, into its nearest ancestor that has a 2011 bone (weights added).
BONE11 = {'J_Hips': 'root', 'J_Spine1': 'koshi', 'J_Chest': 'mune', 'J_Neck': 'kubi', 'H_Neck_tw': 'kubi_x',
          'J_Head': 'atama', 'J_Jaw': 'd_kuchi'}   # (the jaw with the tongue and the lower teeth under it)
FOLD = {'J_Spine2': 'koshi'}
for _s, _S in (('l', 'L'), ('r', 'R')):
    BONE11.update({'J_Clavicle_' + _S: _s + '_sakotsu', 'J_Shoulder_' + _S: _s + '_ninoude',
                   'J_Elbow_' + _S: _s + '_kote', 'J_Wrist_' + _S: _s + '_te',
                   'H_Elbow_%s_tw01' % _S: _s + '_kote_x', 'H_Elbow_%s_tw02' % _S: _s + '_kote_x2',
                   'J_Leg_' + _S: _s + '_momo', 'J_Knee_' + _S: _s + '_sune', 'J_Foot_' + _S: _s + '_ashi',
                   'J_Toe_' + _S: _s + '_tsumasaki', 'J_Eye_' + _S: _s + '_eye'})
    # (2K24 hangs the foot's helper bones off the knee)
    FOLD.update({'H_Foot_' + _S: _s + '_ashi', 'H_Toe_' + _S: _s + '_tsumasaki'})
    for _f, _n in enumerate(('Thumb', 'Index', 'Middle', 'Ring', 'Pinky')):
        for _j in range(3):
            BONE11['J_%sF%d_%s' % (_n, _j + 1, _S)] = '%s_yubi%d%d' % (_s, _f, _j)

# left out: cloth simulation meshes (S_...), the eye's shadow overlay, the hair's second copy (M_Hair_CS: the same
# mesh again, what for is not read). M_Head_Caruncle, the eye's inner corner, is NOT left out any more: without it
# there was a black hole between eyeball and nose (Cena E's entrance, 28 Dec).
SKIP = ('M_transB_eyeshadow', 'M_Hair_CS', 'S_')
# A mesh's flags say when it is worn (read on Asuka and Alexa Bliss, 28 Dec, after "the entrance attire for the
# females are broken"): bit 0 = in the entrance only, bit 1 = in the match only (Asuka's M_Hair, Alexa's M_Brassiere:
# each has an entrance twin, M_Hair_Ent under the mask, M_Brassiere_Ent under the jacket), and bits 8 and 11 mark a
# second choice of an entrance piece (M_Hair_EntNoMask, M_Jacket_withBelt beside M_Jacket). Until then the entrance
# got every piece at once: match hair through the mask, two jackets in each other, two tops.
ENT_ONLY, MATCH_ONLY, ENT_OTHER = 1, 2, (1 << 8) | (1 << 11)


def worn(m, with_gear):
    f = m['flags']
    return not (f & MATCH_ONLY or f & ENT_OTHER) if with_gear else not f & ENT_ONLY
HEADWEAR = ('M_Cap', 'M_Hat', 'M_Beanie', 'M_Helmet', 'M_Hood')   # (entrance gear the hair must not stand through)
# hair: a material with a g_comboMap ("rai": red = root to tip, green = the strands (opacity), blue = strand id).
# 2K24 has no colour texture for it: the colour is the mesh's vertex colour (linear light) times a grey that
# runs from g_rootColor to g_tipColor along red. We bake a texture a colour group of the mesh (hair_groups).
HAIR_CHAINS, CHAIN_JOINTS = 16, 16
HAIR_COLOURS, HAIR_SPLIT, HAIR_SHARE = 3, 0.12, 0.08
# textures the character's own .mtls does not name: 2K24 takes them from its shared folders (guess: set 00000).
# Only then: teeth, tongue and the mouth's inside name the BODY's colour picture, whose top left corner holds the
# teeth and the gums, and their coordinates fit that picture. On the shared teeth picture the same coordinates fell on
# dark red: black jagged patches over the teeth in the open mouth (Cena E and G, 28 Dec).
SHARED = {'M_Teeth': 'CAS/Teeth/00000/Textures/teeth_color.tex',
          'M_Tongue': 'CAS/Face_Type/00000/Textures/mouth_color.tex',
          'M_MouthBag': 'CAS/Face_Type/00000/Textures/mouth_color.tex'}
SPECULAR = 48


_PARAM = {1: 4, 2: 16, 4: 4, 5: 8}   # a material parameter's value, bytes by type (layout: the Mod Maker chat's read_mtls)


def mtls_maps(d):
    """material name -> {parameter: value} of a .mtls: 'colorMap' / 'g_nrmMap' / 'g_comboMap' texture names,
    floats (g_rootColorR ...), 'technique'. A block: "MTL!", u32, u32 text size, the texts; 4-byte aligned, 16
    bytes (the parameter count in them), then per parameter u16 name, u16 type (1 float, 2 four floats,
    4 text, 5 eight bytes), the value."""
    import re
    if d[:4] != b'MTLs':
        return {}
    size = struct.unpack_from('<I', d, 8)[0]
    names = [x.decode('latin1') for x in d[12:12 + size].split(b'\0') if x]
    out, o = {}, d.find(b'MTL!')
    for name in names:
        if o < 0:
            break
        ts = struct.unpack_from('<I', d, o + 8)[0]
        t0 = o + 12
        text = d[t0:t0 + ts]

        def at(i):
            return text[i:text.index(b'\0', i)].decode('latin1')
        vals = {}
        try:
            vals['technique'] = at(text.index(b'\0') + 1)
            q = t0 + ts
            q += -q % 4
            n = struct.unpack_from('<I', d, q + 12 if d[q + 2:q + 4] == b'\xff\xff' else q + 8)[0]
            q += 16
            for _ in range(n):
                nm, typ = struct.unpack_from('<2H', d, q)
                if typ not in _PARAM or nm >= ts:
                    break
                if typ == 1:
                    vals[at(nm)] = struct.unpack_from('<f', d, q + 4)[0]
                elif typ == 4:
                    v = struct.unpack_from('<I', d, q + 4)[0]
                    if v < ts:
                        vals[at(nm)] = at(v)
                q += 4 + _PARAM[typ]
        except (ValueError, struct.error):
            pass
        for key in (b'colorMap', b'g_nrmMap', b'g_comboMap'):   # (a block the list above did not give)
            if key.decode() not in vals:
                f = re.search(rb'\0' + key + rb'\0([^\0]+)\0', text)
                if f and not f.group(1).startswith((b'g_', b'samp')) and b'@' not in f.group(1):
                    vals[key.decode()] = f.group(1).decode('latin1')
        out[name] = vals
        o = d.find(b'MTL!', t0 + ts)
    return out


def shapes(m):
    """a mesh's face shapes {name: (vertex numbers, deltas N x 3 in the model's units)}. After the per-vertex ids:
    u32 shapes, shapes * u16 name, 4-byte aligned, u32 vertices, 3 f32 scale, 3 f32 offset, u32 size of what
    follows; then per shape and per block of 32 vertices {u32 mask, u32 offset in u32 words from the table's
    start} (bit i of the mask, lowest first: vertex block * 32 + i has a delta); a delta is two u32: the first
    packs z in its lowest 10 bits, y in the next 11, x in the top 11 (value * scale + offset; checked: a
    vertex that does not move decodes to 0, the fields are smooth over the mesh), the second is not read
    (probably the normal's change: guess). Names are FACS units: au027_u jaw open, au045_l / _r blink,
    au001 / au002 / au004 brows, au012 lip corner up ...; "a__b" are corrections for two units together."""
    import numpy as np
    x, strs = m['shape_data'], m['strings']
    if len(x) < 44:
        return {}
    n = struct.unpack_from('<I', x, 0)[0]
    if not 0 < n < 4096 or 4 + 2 * n + 36 > len(x):
        return {}
    names = [strs[i] if i < len(strs) else '?' for i in struct.unpack_from('<%dH' % n, x, 4)]
    p = 4 + 2 * n
    p += -p % 4
    nv = struct.unpack_from('<I', x, p)[0]
    sc, of = np.array(struct.unpack_from('<3f', x, p + 4)), np.array(struct.unpack_from('<3f', x, p + 16))
    size = struct.unpack_from('<I', x, p + 28)[0]
    t, nb = p + 32, (nv + 31) // 32
    if nv != len(m['pos']) or t + size > len(x) or 8 * n * nb > size:
        return {}
    tab = np.frombuffer(x, dtype='<u4', count=2 * n * nb, offset=t).reshape(n, nb, 2)
    words = np.frombuffer(x, dtype='<u4', count=size // 4, offset=t)
    out = {}
    for k in range(n):
        idx, at = [], []
        for b in range(nb):
            mask, o = int(tab[k, b, 0]), int(tab[k, b, 1])
            j = 0
            for i in range(32):
                if mask >> i & 1:
                    if b * 32 + i < nv:
                        idx.append(b * 32 + i)
                        at.append(o + 2 * j)
                    j += 1
        v = words[np.array(at, dtype=np.int64)].astype(np.uint64) if at else np.zeros(0, np.uint64)
        xyz = np.stack([(v >> 21) & 0x7FF, (v >> 10) & 0x7FF, v & 0x3FF], 1).astype(float) * sc + of
        out[names[k]] = (np.array(idx, dtype=np.int64), xyz)
    return out


# ---- the face: 2011 moves a face with bones (brows, lids, cheeks, lips, jaw), 2K24 with shapes only (its head
# is skinned to the head bone; J_Jaw moves just the tongue and the lower teeth). The 2K24 head gets 2011's face
# bones like this: how far a vertex follows the JAW comes from 2K24's own jaw-open shape (au027_u), how far it
# follows an eyelid from its blink shapes (au045), and which of 2011's fine bones it takes (lip corners, brows,
# cheeks, nose) from the template's own head, the two faces laid over each other (eyes on eyes, mouth on mouth).
LOWER = ('d_kuchi', 'd_kuchi_00', 'd_kuchi_01', 'l_kuchi', 'r_kuchi')
FACE_MESHES = ('M_Head', 'M_Head_Caruncle', 'M_transB_eyelash', 'M_MouthBag', 'M_Combinations')   # (M_Combinations: beard, brows)


def template_face(template):
    """the template's face skin: (points N x 3, [upper {bone: w}], [lower {bone: w}], lower share N, joints)"""
    import numpy as np
    import w13_char as W
    import ps2_char as P2
    c = W.Conv(template)
    names = [n['name'] for n in c.tnodes]
    a, z = names.index('atama'), names.index('onaka')
    pts, up, low, share = [], [], [], []
    for s in c.body.meshes:
        if s.shader == 'yReflect':
            continue   # (the eyeballs)
        nw, vc = len(s.weights), len(s.verts)
        flat = [x for blk in s.weights for x in blk]
        for v in range(vc):
            u, lo = {}, {}
            for j in range(nw):
                b, w = flat[v * nw + j][0][0], flat[v * nw + j][1]
                if b == 255 or w <= 0 or not a <= s.palette[b] - 1 < z:
                    continue
                n = names[s.palette[b] - 1]
                (lo if n in LOWER else u)[n] = (lo if n in LOWER else u).get(n, 0.0) + w
            tu, tl = sum(u.values()), sum(lo.values())
            if tu + tl < 0.5:
                continue   # (mostly neck)
            pts.append(s.verts[v][:3])
            up.append({k: w / tu for k, w in u.items()} if tu else {})
            low.append({k: w / tl for k, w in lo.items()} if tl else {})
            share.append(tl / (tu + tl))
    return np.array(pts, float), up, low, np.array(share), P2.template_joints(template)


def _mouth(P, share):
    """the lip line's middle: skin that half follows the jaw, near the middle, at the front"""
    import numpy as np
    m = (share > 0.25) & (share < 0.75) & (np.abs(P[:, 0]) < 0.5)
    if m.sum() < 4:
        return None
    Q = P[m]
    Q = Q[Q[:, 2] <= np.median(Q[:, 2])]
    return Q.mean(0)


def jaw_fit(V, delta):
    """the jaw-open shape (delta N x 3, posed) fitted as a turn about a left-right hinge -> (angle, hinge y,
    hinge z), or None"""
    import numpy as np
    mag = np.linalg.norm(delta, axis=1)
    if (mag > 0).sum() < 16:
        return None
    top = mag >= np.percentile(mag[mag > 0], 85)
    y, z, dy, dz = V[top, 1], V[top, 2], delta[top, 1], delta[top, 2]
    # dy = -th * z + a ; dz = th * y + b
    A = np.zeros((2 * top.sum(), 3))
    A[:top.sum(), 0], A[:top.sum(), 1] = -z, 1.0
    A[top.sum():, 0], A[top.sum():, 2] = y, 1.0
    th, a_, b_ = np.linalg.lstsq(A, np.concatenate([dy, dz]), rcond=None)[0]
    if abs(th) < 1e-6:
        return None
    return float(th), float(-b_ / th), float(a_ / th)


def jaw_share(V, delta, fit):
    """how far each vertex follows the jaw, 0..1: its move in the jaw-open shape over what the full turn gives there"""
    import numpy as np
    if fit is None:
        return np.zeros(len(V))
    th, hy, hz = fit
    r = np.sqrt((V[:, 1] - hy) ** 2 + (V[:, 2] - hz) ** 2)
    return np.clip(np.linalg.norm(delta, axis=1) / (abs(th) * np.maximum(r, 0.3)), 0.0, 1.0)


def face_align(V, jaw, eyes, tf):
    """how the 2K24 face is laid over the template's: (scale 3, 2K24 eye middle, template eye middle, depth shift)"""
    import numpy as np
    P, _up, _low, share, tj = tf
    m24, m11 = _mouth(V, jaw), _mouth(P, share)
    if m24 is None or m11 is None or 'l_eye' not in tj:
        return None
    e24, e11 = (eyes[0] + eyes[1]) / 2, (np.array(tj['l_eye']) + np.array(tj['r_eye'])) / 2
    sx = abs(tj['l_eye'][0] - tj['r_eye'][0]) / max(abs(eyes[0][0] - eyes[1][0]), 1e-6)
    sy = abs(m11[1] - e11[1]) / max(abs(m24[1] - e24[1]), 1e-6)
    sc = np.array([sx, sy, (sx + sy) / 2])
    return sc, e24, e11, float(m11[2] - ((m24 - e24) * sc + e11)[2])


def face_weights(V, jaw, lids, align, tf, k=4):
    """V: a 2K24 mesh's posed points; jaw: each vertex's jaw share; lids: {'l_mabuta': share N, 'r_mabuta': ...};
    align: face_align of the HEAD mesh; tf: template_face. -> ([{2011 face bone: weight} a vertex], note)"""
    import numpy as np
    P, up, low, share, tj = tf
    sc, e24, e11, dz = align
    A = (V - e24) * sc + e11
    A[:, 2] += dz   # (depth: lips on lips)
    # where each of the template's own lip bones has its vertices (the jaw itself has no bound): a 2K24 vertex outside
    # that room does not take the bone, its share goes to the jaw. Cena's head had 144 vertices on the lower lip's
    # bone against 64 on stock Cena's, down into the chin: in his entrance the face tore open from the lower lip to
    # the chin when he spoke (the lip's bone moved a strip of chin with it; 28 Dec, first entrance run).
    room = {}
    for b in LOWER:
        if b == 'd_kuchi':
            continue
        pts = np.array([P[n] for n in range(len(P)) if low[n].get(b, 0.0) > 0.3])
        if len(pts) >= 3:
            lo_, hi_ = pts.min(0), pts.max(0)
            pad = 0.15 * (hi_ - lo_) + 0.05
            room[b] = (lo_ - pad, hi_ + pad)
    moved = 0
    out = []
    for i in range(len(A)):
        d = ((P - A[i]) ** 2).sum(1)
        near = np.argpartition(d, k)[:k]
        u, lo = {}, {}
        for n in near:
            w = 1.0 / (d[n] + 1e-4)
            for b, x in up[n].items():
                if b not in lids:
                    u[b] = u.get(b, 0.0) + w * x
            for b, x in low[n].items():
                lo[b] = lo.get(b, 0.0) + w * x
        tu, tl = sum(u.values()), sum(lo.values())
        u = {b: x / tu for b, x in u.items()} if tu else {'atama': 1.0}
        lo = {b: x / tl for b, x in lo.items()} if tl else {'d_kuchi': 1.0}
        for b in [b_ for b_ in lo if b_ in room]:
            if (A[i] < room[b][0]).any() or (A[i] > room[b][1]).any():
                lo['d_kuchi'] = lo.get('d_kuchi', 0.0) + lo.pop(b)
                moved += 1
        lid = {b: float(a_[i]) for b, a_ in lids.items() if a_[i] > 0.02}
        rest = max(0.0, 1.0 - sum(lid.values()))
        j = float(jaw[i])
        ws = {}
        for b, x in lid.items():
            ws[b] = x * (1 - j)
        for b, x in u.items():
            ws[b] = ws.get(b, 0.0) + x * rest * (1 - j)
        for b, x in lo.items():
            ws[b] = ws.get(b, 0.0) + x * j
        t = sum(ws.values()) or 1.0
        out.append({b: x / t for b, x in ws.items()})
    return out, dict(scale=[round(float(x), 3) for x in sc], lip_shares_given_to_the_jaw=moved, jaw_vertices=int((jaw > 0.5).sum()),
                     lid_vertices={b: int((a_ > 0.5).sum()) for b, a_ in lids.items()})


def smooth_rows(rows, m, turns=4, keep=4, fixed=('l_mabuta', 'r_mabuta')):
    """face weights ([{bone: weight} a vertex]) evened out over the mesh and cut to `keep` bones a vertex.
    The builder keeps a vertex's four strongest bones; a lip vertex had lids, cheeks, lips and jaw - more than four -
    and its neighbour lost another one: neighbours alternated between jaw and head, and the mouth's inside stood
    out as shards when it opened (Cena C's entrance, 28 Dec). Vertices cut apart at a seam (same id) are one."""
    import numpy as np
    names = sorted({b for r in rows for b in r})
    col = {b: i for i, b in enumerate(names)}
    ids = np.asarray(m['ids'])
    _, g = np.unique(ids, return_inverse=True)
    g = np.asarray(g).reshape(-1)
    ng = int(g.max()) + 1
    W = np.zeros((ng, len(names)))
    cnt = np.bincount(g, minlength=ng).astype(np.float64)
    for v, r in enumerate(rows):
        for b, x in r.items():
            W[g[v], col[b]] += x
    W /= np.maximum(cnt, 1)[:, None]
    ix = np.asarray(m['lods'][0][0], np.int64)
    T = g[ix[:len(ix) // 3 * 3]].reshape(-1, 3)
    e = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]])
    e = np.unique(np.concatenate([e, e[:, ::-1]]), axis=0)
    deg = np.bincount(e[:, 0], minlength=ng).astype(np.float64)
    fx = [col[b] for b in fixed if b in col]     # (the lids keep their own sharp shares: only the upper lid moves)
    lid = W[:, fx].copy()
    for _ in range(turns):
        acc = np.zeros_like(W)
        np.add.at(acc, e[:, 0], W[e[:, 1]])
        W = np.where(deg[:, None] > 0, 0.5 * W + 0.5 * acc / np.maximum(deg, 1)[:, None], W)
    if fx:
        W[:, fx] = 0.0
        rest = np.maximum(1.0 - lid.sum(1), 0.0)
        W *= (rest / np.maximum(W.sum(1), 1e-9))[:, None]
        W[:, fx] = lid
    out = []
    for v in range(len(rows)):
        w = W[g[v]]
        top = np.argsort(-w)[:keep]
        t = float(w[top].sum()) or 1.0
        out.append({names[i]: float(w[i]) / t for i in top if w[i] > 1e-4})
    return out


def pack_sheets(meshes, work, tag):
    """The builder puts every colour picture of an attire into ONE sheet of 2048 x 1024 as a grid of EQUAL cells.
    Asuka's entrance has 22 pictures: a 5 x 5 grid, 409 x 204 pixels each - her robe, half of all the surface, got 4%
    of the sheet (its pattern "like a texture of 128", m25, 28 Dec), and its fur's cut-out was blurred shut (alpha
    at the fur's vertices: mean 16 in 2K24's picture, 151 in the built sheet: solid cards). So the pictures are
    packed here first, each with a share of the room after the surface it covers: one sheet for the plain parts
    (with their bump pictures laid out the same way) and one for the cut-out parts. The builder then has a few big
    cells instead of many small ones. -> a note"""
    import numpy as np
    from PIL import Image
    notes = []
    for cls in ('plain', 'cut'):
        ms = [m for m in meshes if m.get('kind') == 'skin' and (m.get('textures') or {}).get('color')
              and bool((m.get('material') or {}).get('cutout')) == (cls == 'cut')]
        area = {}
        for m in ms:
            P_, T_ = np.asarray(m['positions'], np.float64), np.asarray(m['triangles'], np.int64).reshape(-1, 3)
            a_ = float(np.linalg.norm(np.cross(P_[T_[:, 1]] - P_[T_[:, 0]], P_[T_[:, 2]] - P_[T_[:, 0]]), axis=1).sum()) if len(T_) else 0.0
            k_ = (m['textures']['color'], m['textures'].get('normal'))
            area[k_] = area.get(k_, 0.0) + a_
        if len(area) < 2:
            continue
        tot = sum(area.values()) or 1.0
        wt = {k_: max(a_ / tot, PACK_LEAST) for k_, a_ in area.items()}

        def split(items, x, y, w, h, out):
            if len(items) == 1:
                out[items[0][0]] = (x, y, w, h)
                return
            items = sorted(items, key=lambda kv: -kv[1])
            half, acc, cut_ = sum(v for _k, v in items) / 2, 0.0, 1
            for i, (_k, v) in enumerate(items[:-1]):
                acc += v
                cut_ = i + 1
                if acc >= half:
                    break
            a_, b_ = items[:cut_], items[cut_:]
            fa = sum(v for _k, v in a_) / sum(v for _k, v in items)
            if w * PACK[0] >= h * PACK[1]:
                split(a_, x, y, w * fa, h, out)
                split(b_, x + w * fa, y, w * (1 - fa), h, out)
            else:
                split(a_, x, y, w, h * fa, out)
                split(b_, x, y + h * fa, w, h * (1 - fa), out)
        rects = {}
        split(list(wt.items()), 0.0, 0.0, 1.0, 1.0, rects)
        col = Image.new('RGBA', PACK, (128, 128, 128, 0 if cls == 'cut' else SPECULAR))
        with_n = cls == 'plain' and any(k_[1] for k_ in area)
        nrm = Image.new('RGBA', PACK, (128, 128, 255, 255)) if with_n else None
        px = {}
        for k_, (x, y, w, h) in rects.items():
            x0, y0 = int(round(x * PACK[0])), int(round(y * PACK[1]))
            x1, y1 = max(x0 + 4, int(round((x + w) * PACK[0]))), max(y0 + 4, int(round((y + h) * PACK[1])))
            # (a rim round every picture, filled with the picture's own edge: the builder lays the sheet out again
            # and the game draws small copies of it, and both mix a picture's edge with its neighbour's - Seth's
            # neck, where the head's picture ends, had a thin light line and a bluish patch, m31, 29 Dec)
            g_ = max(0, min(PACK_RIM, (x1 - x0) // 8, (y1 - y0) // 8))
            px[k_] = (x0 + g_, y0 + g_, x1 - x0 - 2 * g_, y1 - y0 - 2 * g_)
            in_ = (x1 - x0 - 2 * g_, y1 - y0 - 2 * g_)

            def rim(im_):
                return Image.fromarray(np.pad(np.asarray(im_), ((g_, g_), (g_, g_), (0, 0)), mode='edge'))
            im = Image.open(os.path.join(work, k_[0])).convert('RGBA')
            col.paste(rim(Image.merge('RGBA', im.convert('RGB').resize(in_, Image.LANCZOS).split() +
                                      (im.getchannel('A').resize(in_, Image.LANCZOS),))), (x0, y0))
            if with_n and k_[1]:
                nrm.paste(rim(Image.open(os.path.join(work, k_[1])).convert('RGBA').resize(in_, Image.LANCZOS)), (x0, y0))
        fn = 'tex_packed_%s_%s.png' % (tag, cls)
        col.save(os.path.join(work, fn))
        if with_n:
            nrm.save(os.path.join(work, fn[:-4] + '_n.png'))
        for m in ms:
            x0, y0, w_, h_ = px[(m['textures']['color'], m['textures'].get('normal'))]
            m['uvs'] = [[(x0 + min(max(float(u), 0.0), 1.0) * w_) / PACK[0],
                         (y0 + min(max(float(v), 0.0), 1.0) * h_) / PACK[1]] for u, v in m['uvs']]
            m['textures'] = dict(color=fn, **({'normal': fn[:-4] + '_n.png'} if with_n else {}))
        big = max(area, key=area.get)
        notes.append('%s parts: %d pictures in one sheet by their surface (%s: %.0f%% of the surface, %d x %d of %d x %d)'
                     % (cls, len(area), big[0], 100 * area[big] / tot, px[big][2], px[big][3], PACK[0], PACK[1]))
    return notes


def hidden_lists(d):
    """the hidden polygon lists of an attire (.mdl chunk HPL!, body from "LOD!" on): [lod][set] = {mesh name:
    set of vertex ids}. Per detail level two sets: 0 = as worn in the match, 1 = with the entrance gear on
    (meshes whose flags have bit 0: Cena's shirt, cap, towel). The ids are the per-vertex numbers after the skin."""
    out, p = [], 0
    while p + 8 <= len(d):
        tag = d[p:p + 4]
        if tag == b'LOD!':
            out.append([])
            p += 8
        elif tag == b'DATA' and out:
            out[-1].append({})
            p += 8
        elif tag == b'MESH' and out and out[-1]:
            n = struct.unpack_from('<I', d, p + 4)[0]
            name = d[p + 8:p + 8 + n].decode('latin1')
            q = p + 8 + n
            q += -q % 4
            c = struct.unpack_from('<I', d, q)[0]
            out[-1][-1][name] = set(struct.unpack_from('<%dI' % c, d, q + 4))
            p = q + 4 + 4 * c
        else:
            break
    return out


class Source:
    """a character's files, from the player's 2K24 folder (every archive; of a file in several, the biggest)"""
    def __init__(self, game, character):
        import k24_cak
        self.files = {}
        self.caks = []
        pre = 'characters/%s/' % character.lower()
        for a in sorted(os.listdir(game)):
            if not a.lower().endswith('.cak'):
                continue
            c = k24_cak.Cak(os.path.join(game, a))
            self.caks.append(c)
            for e in c.find(pre):
                k = e.path.lower()[len(pre):]
                if k not in self.files or e.size > self.files[k][1].size:
                    self.files[k] = (c, e)
        if not self.files:
            raise Bad('no character "%s" in %s' % (character, game))

    def get(self, rel):
        c, e = self.files[rel.lower()]
        return c.read(e)

    def shared(self, path):
        """a file outside the character's folder (the biggest copy), or None"""
        best = None
        for c in self.caks:
            for e in c.find(path):
                if e.path.lower() == path.lower() and (best is None or e.size > best[1].size):
                    best = (c, e)
        return best[0].read(best[1]) if best else None

    def has(self, rel):
        return rel.lower() in self.files

    def one(self, folder, ending):
        ks = [k for k in self.files if k.startswith(folder.lower() + '/') and k.endswith(ending) and k.count('/') == 1]
        return sorted(ks, key=len)[0] if ks else None


# thinning: 2K24 ships four detail levels a mesh (the game's own, made by its artists). When a model has more
# vertices than wanted, meshes drop to a coarser level in this order until it fits: the mouth's inside, the
# beard, the hair, the mouth again, the clothes, the hair again, the body. The head keeps level 0 (the face).
# (the teeth's coarsest level last: at it the upper teeth stood as separate dark-edged points, "like fangs" - Cena E)
# The clothes' second step after the body's: Asuka's entrance robe at its coarsest level had its hem and sleeves
# pulled into points and flat blades that bent like rubber (m25, 28 Dec); the body under a robe is hardly seen.
ROBE = 6000
PACK, PACK_LEAST = (2048, 2048), 0.03      # (the tool's own sheets; the least share of one a picture gets)
PACK_RIM = 12              # pixels of a picture's own edge round it in a packed sheet
THIN = (('mouth', 1), ('beard', 1), ('hair', 1), ('clothes', 1), ('robe', 1), ('hair', 2), ('body', 1),
        ('beard', 2), ('body', 2), ('clothes', 2), ('hair', 3), ('clothes', 3), ('robe', 2), ('mouth', 2))


def mesh_group(m, c):
    n = m['name']
    if n in ('M_Teeth', 'M_Tongue', 'M_MouthBag'):
        return 'mouth'
    if n == 'M_Combinations':
        return 'beard'
    if n.startswith('M_Hair'):
        return 'hair'
    if n == 'M_Body':
        return 'body'
    if c['folder'] == 'BaseModel':
        return 'head'
    # (one big piece of cloth - a robe, a long coat - is thinned on its own, after the small pieces)
    return 'robe' if len(m['pos']) > ROBE else 'clothes'


FOOT_SQUASH = 0.85         # a shoe is made flatter (or higher) by 15% at most


def fit_legs(bn, D, Q, tj, sole, low, Pn):
    """thighs and shins brought to the template's lengths. 2011's main motions (YMBs: stances, grapples) do not
    turn the leg's bones: they put the ankle on a target and bend a leg of two EQUAL parts, each as long as the
    hip-to-knee distance (ymbs_retarget.pose, the game's own rule; the arms likewise). So thigh and shin must be
    the template's, which are equal (4.35 units), or the foot misses its target by the difference. Then the
    foot is made as high as the template's (ankle to sole), by no more than FOOT_SQUASH, so the sole meets the
    floor. A segment's vertices are drawn along their bone by the same share (D gets the stretch), what hangs
    below moves with the joint. low: the model's vertices near the floor (2011 units, the build's space) with the
    2K24 bone each hangs on most, [(position, bone index)]. D, Q are changed in place. -> note"""
    import numpy as np
    idx = {b['name']: i for i, b in enumerate(bn)}
    kids = {}
    for i, b in enumerate(bn):
        kids.setdefault(b['parent'], []).append(i)

    def subtree(i):
        out, stack = [], [i]
        while stack:
            k = stack.pop()
            out.append(k)
            stack += kids.get(k, [])
        return out
    note = {}
    for s_, S_ in (('l', 'L'), ('r', 'R')):
        names = ('J_Leg_' + S_, 'J_Knee_' + S_, 'J_Foot_' + S_)
        if any(n not in idx for n in names) or not tj or any(k not in tj for k in (s_ + '_momo', s_ + '_sune', s_ + '_ashi')):
            continue
        leg, knee, foot = (idx[n] for n in names)
        for top, end, share in ((leg, knee, '_momo'), (knee, foot, '_sune')):
            v = Q[end] - Q[top]
            ln = float(np.linalg.norm(v))
            if ln < 1e-6:
                continue
            a = v / ln
            ends = (s_ + '_momo', s_ + '_sune') if share == '_momo' else (s_ + '_sune', s_ + '_ashi')
            r = float(np.linalg.norm(np.array(tj[ends[1]]) - np.array(tj[ends[0]]))) / ln
            r = min(max(r, 0.7), 1.3)
            St = np.eye(3) + (r - 1.0) * np.outer(a, a)
            below = set(subtree(end))
            shift = (St - np.eye(3)) @ v
            base = Q[top].copy()
            for k in subtree(top):
                if k in below:
                    Q[k] = Q[k] + shift
                else:
                    Q[k] = base + St @ (Q[k] - base)
                    D[k] = St @ D[k]
            note[s_ + ('_thigh' if share == '_momo' else '_shin')] = round(r, 4)
        # the foot: as high as the template's
        mine = set(subtree(foot))
        ys = [float((Q[b_] + D[b_] @ (p_ - Pn[b_]))[1]) for p_, b_ in low if b_ in mine]
        if ys and sole:
            have, want = max(ys) - Q[foot][1], sole - float(np.array(tj[s_ + '_ashi'])[1])
            if have > 1e-3 and want > 1e-3:
                r = min(max(want / have, FOOT_SQUASH), 1.0 / FOOT_SQUASH)
                St = np.diag([1.0, r, 1.0])
                base = Q[foot].copy()
                for k in mine:
                    Q[k] = base + St @ (Q[k] - base)
                    D[k] = St @ D[k]
                note[s_ + '_foot'] = round(r, 4)
                note[s_ + '_sole_under_floor'] = round(Q[foot][1] + have * r - sole, 3)
    return note


def template_sole(template):
    """how far the template's soles are under its root, in 2011 units (stock: 9.42)"""
    import w13_char as W
    c = W.Conv(template)
    return max(v[1] for s in c.body.meshes for v in s.verts)


def profile(src, character):
    """-> (height cm, weight lb) of a character, or None: Roster/CharProfileTable.roster.jsfb, read without its
    schema (k24_jsfb) - a row's field 2 is the character folder's number, field 6 its height in cm (a float; 190
    is the value of rows left at their default), field 17 its weight in lb. Found 28 Dec: Cena 185 / 251, Seth
    Rollins 185 / 217, Asuka 161 / 137, Alexa Bliss 160 / 119."""
    import k24_jsfb as J
    try:
        d = src.shared('Roster/CharProfileTable.roster.jsfb')
        cid = int(character.split('_')[0])
        fb = J.Fb(d)
        at = fb.table(fb.root)[0][1]
        v = at + struct.unpack_from('<I', d, at)[0]
        for k in range(struct.unpack_from('<I', d, v)[0]):
            p_ = v + 4 + 4 * k
            f = J._fields(fb, p_ + struct.unpack_from('<I', d, p_)[0])
            if 2 in f and 6 in f and struct.unpack_from('<H', d, f[2][0])[0] == cid:
                return (float(struct.unpack_from('<f', d, f[6][0])[0]),
                        int(struct.unpack_from('<H', d, f[17][0])[0]) if 17 in f else 0)
    except Exception:  # noqa: BLE001  (no table, another layout: no size known)
        pass
    return None


SLEEVE_JOINTS, SLEEVE_FROM, SLEEVE_BLEND, SLEEVE_LEAST = 6, 8.0, 10.0, 30.0


def sleeve_chains(c):
    """Cloth that hangs from the forearm (Asuka's robe: sleeves down to 105 cm under the arm) is skinned to the
    forearm's bones in 2K24 and hung by its cloth simulation; 2011 has none, so the sleeves stood out from a
    raised arm as stiff boards (m31, 29 Dec). Each side with such cloth gets a chain of SLEEVE_JOINTS joints from
    the forearm's middle out to the cloth's far edge, as bones of its own in c['bones'] (Sleeve_L, Sleeve_L_00 ..),
    and the hanging vertices of every mesh are tied to it by how far from the arm they are (the first
    SLEEVE_FROM cm stay with the arm, the tie grows over the next SLEEVE_BLEND). -> [(side, [bone numbers])].
    A FIRST TRY: whether 2011's hair movement lets a chain hang from an arm is not seen in a game."""
    import numpy as np
    bn = c['bones']
    ix = {b['name']: i for i, b in enumerate(bn)}
    out = []
    for S in 'LR':
        if 'J_Elbow_' + S not in ix or 'J_Wrist_' + S not in ix:
            continue
        e = np.array(bn[ix['J_Elbow_' + S]]['world'], float)
        ax = np.array(bn[ix['J_Wrist_' + S]]['world'], float) - e
        ln = float(np.linalg.norm(ax))
        ax /= ln
        fam = np.array([('Elbow_' + S) in b['name'] or ('Wrist_' + S) in b['name'] for b in bn])
        hang = []
        for m in c['meshes']:
            per = m['per']
            if not per or m['name'].startswith(SKIP):
                continue
            P = np.array(m['pos'], float)
            B = np.array(list(m['bones'])).reshape(-1, per)
            W = np.array(list(m['weights']), float).reshape(-1, per)
            W /= np.maximum(W.sum(1, keepdims=True), 1e-9)
            wf = (W * fam[B]).sum(1)
            r = P - e
            perp = r - np.outer(r @ ax, ax)
            d = np.linalg.norm(perp, axis=1)
            sel = (wf > 0.3) & (d > SLEEVE_FROM)
            if sel.any():
                hang.append((m, per, B, W, wf, perp, d, sel))
        if not hang:
            continue
        dall = np.concatenate([h[6][h[7]] for h in hang])
        far = float(np.percentile(dall, 99))
        if far < SLEEVE_LEAST or int((dall > SLEEVE_LEAST / 2).sum()) < 100:
            continue
        mean = np.concatenate([h[5][h[7] & (h[6] > SLEEVE_LEAST / 2)] for h in hang]).mean(0)
        u = mean / np.linalg.norm(mean)
        step = far / (SLEEVE_JOINTS - 1)
        root = e + ax * ln * 0.5
        chain = []
        for k in range(SLEEVE_JOINTS):
            bn.append({'name': 'Sleeve_%s' % S if k == 0 else 'Sleeve_%s_%02d' % (S, k - 1),
                       'parent': ix['J_Elbow_' + S] if k == 0 else len(bn) - 1, 'world': [float(x) for x in root + u * step * k]})
            chain.append(len(bn) - 1)
        for m, per, B, W, wf, perp, d, sel in hang:
            along = perp @ u                      # (how far out along the chain)
            nb, nw = list(m['bones']), list(m['weights'])
            for v in np.nonzero(sel)[0]:
                f = min(1.0, (d[v] - SLEEVE_FROM) / SLEEVE_BLEND) * min(1.0, (wf[v] - 0.3) / 0.4)
                q = min(max(along[v], 0.0) / step, SLEEVE_JOINTS - 2 - 1e-6)
                k, fr = int(q), q - int(q)
                order = np.argsort(-W[v])[:per - 2]
                keep = W[v][order] * (1.0 - f) / max(W[v][order].sum(), 1e-9)
                row = [(int(B[v][o]), float(w)) for o, w in zip(order, keep)] + [(chain[k], f * (1.0 - fr)), (chain[min(k + 1, SLEEVE_JOINTS - 2)], f * fr)]
                byt = [int(round(w * 255)) for _, w in row]
                byt[int(np.argmax(byt))] += 255 - sum(byt)
                for j in range(per):
                    nb[v * per + j], nw[v * per + j] = (row[j][0], byt[j]) if j < len(row) else (0, 0)
            m['bones'], m['weights'] = tuple(nb), bytes(nw)
        out.append((S, chain, int(sum(h[7].sum() for h in hang)), far))
    return out


def build(game, character, attire, out_dir, template, max_texture=1024, keep=(), max_vertices=29000, fit='legs', hair_joints=0, hair_chains=0, sleeves=False,
          face_only=False):
    """-> report of svr11_build. Writes out_dir/ch.pac and out_dir/work (model.json, pngs).
    face_only: stops once the head is posed and returns (points, weight rows, bone names, {face unit: its move a vertex}, jaw_fit, face_align,
    template_face's first four) in 2011's rest pose and units - what k24_face fits its table from (None: the head could not be laid over the template)"""
    import io
    import json
    import subprocess
    import numpy as np
    from PIL import Image
    import ps2_char as P2
    src = Source(game, character)
    work = os.path.join(out_dir, 'work')
    os.makedirs(work, exist_ok=True)
    base_mdl = src.one('BaseModel', 'basemodel.mdl')
    att_mdl = src.one(attire, '_attire.mdl')
    if not base_mdl or not att_mdl:
        raise Bad('no base model or no attire "%s" (folders: %s)' % (
            attire, ', '.join(sorted({k.split('/')[0] for k in src.files}))))
    models = []
    for folder, rel in (('BaseModel', base_mdl), (attire, att_mdl)):
        c = read(src.get(rel))
        mt = rel[:-4] + '.mtls'
        c['maps'] = mtls_maps(src.get(mt)) if src.has(mt) else {}
        c['folder'] = folder
        models.append(c)
    # one skeleton: the attire's (it has the base's bones and more). 2011's root is the point between the hip
    # joints, and its motions carry that point at the height of 2011's own legs: J_Hips lies 7 cm higher in the
    # body and 2K24's legs are longer, so a model set on J_Hips at 10 cm a unit stood 14 cm under the floor (27 Dec,
    # Cena in the Mod Maker's stance: only the tops of his shoes showed). The origin is the hip joints' height, and
    # the whole model is sized so its soles (2K24's floor, y 0) are as far under it as the template's: the mod's
    # height= key gives the size back (report: "height").
    bn = models[1]['bones']
    sleeve_ = sleeve_chains(models[1]) if sleeves else []
    hips = np.array(next(b['world'] for b in bn if b['name'] == 'J_Hips'), float)
    legs = [b['world'][1] for b in bn if b['name'] in ('J_Leg_L', 'J_Leg_R')]
    if legs:
        hips[1] = sum(legs) / len(legs)
    sole = template_sole(template)
    # fit 'legs' (the one to use): the body at 2K24's size, thighs, shins and feet brought to the template's
    # (fit_legs). Laid over stock ch104 with the game's own pose rule in five stance and grapple keys (27 Dec):
    # knees and soles within 0.03 units of stock, wrists equal, neck 0.5-0.6 lower. fit 'size' (the first cure,
    # kept for comparison): the whole body sized to the leg; neck 0.9-1.1 lower, knees up to 1.0 off, soles 0.2
    # under the floor, since its thigh and shin stay unequal.
    unit = sole / -hips[1] if sole and hips[1] < -50 and fit == 'size' else 0.1
    nodes = []
    for b in bn:
        M = np.eye(4)
        M[3, :3] = (np.array(b['world']) - hips) * unit if b['name'] != 'J_Hips' else 0.0
        nodes.append({'name': BONE11.get(b['name'], b['name']), 'parent': b['parent'], 'world': M})
    names11 = []
    for i, b in enumerate(bn):
        k, n = i, FOLD.get(b['name'])
        while n is None and k >= 0:
            n = BONE11.get(bn[k]['name']) or FOLD.get(bn[k]['name'])
            k = bn[k]['parent']
        names11.append(n or 'root')
    D, Q = P2.pose(nodes, P2.template_joints(template))
    Pn = [nd['world'][3, :3] for nd in nodes]
    leg_note = None
    if fit == 'legs' and sole:
        low = []
        for c_ in models:
            ix = {b['name']: i for i, b in enumerate(bn)}
            for m_ in c_['meshes']:
                per_ = m_['per']
                if not per_ or m_['name'].startswith(SKIP):
                    continue
                for v_, p_ in enumerate(m_['pos']):
                    if p_[1] > -30.0:
                        ws_ = m_['weights'][v_ * per_:(v_ + 1) * per_]
                        j_ = max(range(per_), key=lambda q_: ws_[q_])
                        low.append(((np.array(p_, float) - hips) * unit, ix.get(c_['bones'][m_['bones'][v_ * per_ + j_]]['name'], 0)))
        leg_note = fit_legs(bn, D, Q, P2.template_joints(template), sole, low, Pn)
    index_of = {b['name']: i for i, b in enumerate(bn)}
    # moving hair: 2K24's chains Hair_bNN, Hair_bNN_00 ... become the builder's kami_bNN chains (2011 moves at
    # most 16 chains of 16 joints; the chains the hair leans on most are kept, the others' weights go to the
    # nearest kept chain, joint for joint)
    import re
    use = {}
    for m in models[1]['meshes']:
        for k, b in enumerate(m['bones']):
            if m['weights'][k]:
                use[b] = use.get(b, 0) + m['weights'][k]
    found = []
    for i, b in enumerate(bn):
        if re.match(r'Hair_b\d+$', b['name']):
            ch_, k = [i], i
            while True:
                nxt = [j for j, c_ in enumerate(bn) if c_['parent'] == k and c_['name'].startswith(b['name'] + '_')]
                if not nxt:
                    break
                k = nxt[0]
                ch_.append(k)
            found.append(ch_)
    found.sort(key=lambda ch_: -sum(use.get(j, 0) for j in ch_))
    kept = [ch_[:CHAIN_JOINTS] for ch_ in found if len(ch_) >= 4 and sum(use.get(j, 0) for j in ch_)][:min(hair_chains, HAIR_CHAINS - len(sleeve_)) if hair_chains else HAIR_CHAINS - len(sleeve_)]
    hair_chains = []
    for n, ch_ in enumerate(kept):
        root = 'kami_b%02d' % n
        # (--hair-joints N, off by default: a chain of more than N joints keeps N of them, evenly along it, first and
        # last always; a joint left out gives its vertices to the kept one before it. Every chain bone costs 64 bytes
        # in each of the wrestler's models: Seth 225 bones, Alexa Bliss 308 with 2K24's own counts, stock 102.)
        # The game's replay recorder has hard limits (Main, 28 Dec): a hair chain at most 16 nodes with its root, the
        # body at most 240 bones, body + all parts of an attire at most 512: past that it damages its memory at the
        # match's set-up. --hair-chains M keeps the M chains that carry most hair; the others' hair follows the
        # nearest kept chain.
        hair_joints = min(hair_joints, 16) if hair_joints else 0
        pick = list(range(len(ch_)))
        if hair_joints and len(ch_) > max(hair_joints, 4):
            n_ = max(hair_joints, 4)
            pick = sorted({int(round(q * (len(ch_) - 1) / (n_ - 1))) for q in range(n_)})
        hair_chains.append({'parent': 'atama', 'joints': [[float(x) for x in Q[ch_[q]]] for q in pick]})
        for k, j in enumerate(ch_):   # (the tip is only a target: its weights go to the node before)
            q = max(i_ for i_, pk in enumerate(pick) if pk <= k)
            k2 = min(q, len(pick) - 2)
            names11[j] = root if k2 == 0 else '%s_%02d' % (root, k2 - 1)
    for S_, ch_, n_, far_ in sleeve_:      # (after the hair's chains: the builder numbers the chains in this order)
        root = 'kami_b%02d' % len(hair_chains)
        hair_chains.append({'parent': BONE11['J_Elbow_' + S_], 'joints': [[float(x) for x in Q[j]] for j in ch_]})
        for k, j in enumerate(ch_):
            k2 = min(k, len(ch_) - 2)
            names11[j] = root if k2 == 0 else '%s_%02d' % (root, k2 - 1)
    for ch_ in found:
        if ch_[:CHAIN_JOINTS] in kept or not kept:
            continue
        near = min(range(len(kept)), key=lambda n: float(np.linalg.norm(Q[kept[n][0]] - Q[ch_[0]])))
        for k, j in enumerate(ch_):
            names11[j] = names11[kept[near][min(k, len(kept[near]) - 1)]]
    left_out, pngs = [], {}

    def png(folder, tex, cut=False, shared=None):
        key = (folder, tex, cut, shared)
        if key not in pngs:
            rel = '%s/textures/%s.tex' % (folder.lower(), tex.lower())
            data = src.shared(shared) if shared else src.get(rel) if src.has(rel) else None
            if data is None:
                pngs[key] = None
            else:
                im = Image.open(io.BytesIO(data)).convert('RGBA')
                if max(im.size) > max_texture:
                    f = max_texture / max(im.size)
                    size = (max(1, int(im.size[0] * f)), max(1, int(im.size[1] * f)))
                    # (colour and alpha apart: Pillow mixes them on a resize)
                    im = Image.merge('RGBA', im.convert('RGB').resize(size, Image.LANCZOS).split() +
                                     (im.getchannel('A').resize(size, Image.LANCZOS),))
                a = np.array(im)
                if not cut:
                    a[..., 3] = SPECULAR      # (2011's skin shader reads the colour alpha as the shine level)
                fn = 'tex_%s_%s%s.png' % (''.join(ch if ch.isalnum() else '_' for ch in folder.lower()), tex.lower(),
                                          '_cut' if cut else '')
                Image.fromarray(a, 'RGBA').save(os.path.join(work, fn))
                pngs[key] = fn
        return pngs[key]

    def nrm_png(folder, tex):
        """2K24's bump picture as 2011 wants it. Measured (Cena's body_nrm / head_nrm, BC7): red and green are the
        normal's x and y about 127; blue is NOT its z (mean 133 on the body, 170 on the head: something else, not
        read), so z is worked out from x and y. Without it a 2K24 body is flat under 2011's light: 2K24 keeps its
        muscles in this picture, 2011's own skins have them painted into the colour as well (first game run, 28 Dec:
        Cena's back flat beside Kane's). GUESS until seen: green the same way up as 2011's."""
        key = (folder, tex, 'nrm')
        if key not in pngs:
            rel = '%s/textures/%s.tex' % (folder.lower(), tex.lower())
            if not src.has(rel):
                pngs[key] = None
            else:
                im = Image.open(io.BytesIO(src.get(rel))).convert('RGB')
                if max(im.size) > max_texture:
                    f = max_texture / max(im.size)
                    im = im.resize((max(1, int(im.size[0] * f)), max(1, int(im.size[1] * f))), Image.LANCZOS)
                a = np.array(im).astype(np.float32) / 127.5 - 1.0
                x, y = a[..., 0], a[..., 1]
                z = np.sqrt(np.clip(1.0 - x * x - y * y, 0.0, 1.0))
                out_ = np.stack([x, y, z], -1)
                out_ = ((out_ * 0.5 + 0.5) * 255.0 + 0.5).clip(0, 255).astype(np.uint8)
                fn = 'tex_%s_%s_n.png' % (''.join(ch if ch.isalnum() else '_' for ch in folder.lower()), tex.lower())
                Image.fromarray(out_, 'RGB').save(os.path.join(work, fn))
                pngs[key] = fn
        return pngs[key]

    def rai_of(folder, rai):
        rel = '%s/textures/%s.tex' % (folder.lower(), rai.lower())
        if not src.has(rel):
            return None
        if rel not in rai_cache:
            im = Image.open(io.BytesIO(src.get(rel))).convert('RGB')
            if max(im.size) > max_texture:
                f = max_texture / max(im.size)
                im = im.resize((max(1, int(im.size[0] * f)), max(1, int(im.size[1] * f))), Image.LANCZOS)
            rai_cache[rel] = np.array(im).astype(float) / 255.0
        return rai_cache[rel]

    def hair_groups(folder, rai, m):
        """a hair mesh's colours: (label a vertex, [(root colour, change to the tip)] a group). The vertex colours
        are fitted as a line over the map's red (root 0 .. tip 1), so dark roots and light tips stay. Hair of two
        or three colours side by side (a blond half, a dyed streak) is split: vertices go to the line they fit
        best, the lines are fitted again, a few rounds; a split is kept only when the groups look different
        (HAIR_SPLIT apart as shown on screen, half way along the strand) and each holds HAIR_SHARE of the hair."""
        if id(m) in groups:
            return groups[id(m)]
        nv = len(m['pos'])
        a = rai_of(folder, rai)
        label, lines = np.zeros(nv, int), [(np.array([0.05, 0.035, 0.02]), np.zeros(3))]
        if a is not None and m['col'] and m['uv']:
            h, w = a.shape[:2]
            col = np.frombuffer(m['col'], dtype=np.uint8).reshape(-1, 4)[:, :3].astype(float) / 255.0
            uv = np.array(m['uv'])
            px = a[(np.floor(uv[:, 1] * h).astype(int)) % h, (np.floor(uv[:, 0] * w).astype(int)) % w]
            on = px[:, 1] > 0.2   # (vertices that sit on a strand)
            if on.sum() < 16:
                on = np.ones(nv, bool)
            r = px[:, 0]

            def fit(sel):
                A = np.stack([np.ones(sel.sum()), r[sel]], 1)
                sol = np.linalg.lstsq(A, col[sel], rcond=None)[0]
                return sol[0], sol[1]

            def shown(line):   # (the colour half way along, as a picture shows it)
                return np.clip(line[0] + 0.5 * line[1], 0, 1) ** (1 / 2.2)
            lines = [fit(on)]
            while len(lines) < HAIR_COLOURS:
                # split the group that fits its line worst: above / below the line by brightness, then refit
                err = [np.abs(col - (c0 + np.outer(r, c1))).sum(1) for c0, c1 in lines]
                worst = max(range(len(lines)), key=lambda k: float(err[k][on & (label == k)].mean()) if (on & (label == k)).any() else 0.0)
                c0, c1 = lines[worst]
                above = (col - (c0 + np.outer(r, c1))).sum(1) > 0
                sel = label == worst
                if (sel & on & above).sum() < 16 or (sel & on & ~above).sum() < 16:
                    break
                trial, tl = list(lines), label.copy()
                trial[worst] = fit(sel & on & ~above)
                trial.append(fit(sel & on & above))
                for _ in range(6):
                    e = np.stack([np.abs(col - (q0 + np.outer(r, q1))).sum(1) for q0, q1 in trial], 1)
                    tl = e.argmin(1)
                    if any((on & (tl == k)).sum() < 16 for k in range(len(trial))):
                        break
                    trial = [fit(on & (tl == k)) for k in range(len(trial))]
                share = [float((on & (tl == k)).sum()) / max(1, on.sum()) for k in range(len(trial))]
                new_k = len(trial) - 1
                apart = min(float(np.abs(shown(trial[new_k]) - shown(trial[k])).max()) for k in range(new_k))
                if min(share) < HAIR_SHARE or apart < HAIR_SPLIT:
                    break
                lines, label = trial, tl
        groups[id(m)] = (label, lines)
        hair_note.append(dict(mesh=m['name'], colours=[dict(root=[round(float(x), 3) for x in c0],
                                                           tip=[round(float(x), 3) for x in c0 + c1],
                                                           share=round(float((label == k).mean()), 2))
                                                      for k, (c0, c1) in enumerate(lines)]))
        return groups[id(m)]

    def hair_png(folder, rai, maps, line):
        """the baked hair texture for one colour group (see HAIR above), or None"""
        a = rai_of(folder, rai)
        if a is None:
            return None
        c0, c1 = line
        key = (folder, rai, tuple(int(x * 1000) for x in np.concatenate([c0, c1])))
        if key not in pngs:
            root = np.array([maps.get('g_rootColor' + x, 0.6) for x in 'RGB'])
            tip = np.array([maps.get('g_tipColor' + x, 0.8) for x in 'RGB'])
            r = a[..., 0:1]
            lin = np.clip(c0 + c1 * r, 0, 1) * (root + (tip - root) * r) * maps.get('g_hairIntensity', 1.0)
            out = np.dstack([np.clip(lin, 0, 1) ** (1 / 2.2), a[..., 1:2]])   # (linear light -> picture)
            fn = 'tex_%s_%s_%d.png' % (''.join(ch if ch.isalnum() else '_' for ch in folder.lower()), rai.lower(), len(pngs))
            Image.fromarray((out * 255 + 0.5).astype(np.uint8), 'RGBA').save(os.path.join(work, fn))
            pngs[key] = fn
        return pngs[key]

    groups = {}
    rai_cache, hair_note = {}, []
    tface = template_face(template)
    jaw_bones = set()
    for i, b in enumerate(bn):
        k = i
        while k >= 0 and bn[k]['name'] != 'J_Jaw':
            k = bn[k]['parent']
        if k >= 0:
            jaw_bones.add(i)
    eyes = tuple(Q[index_of['J_Eye_' + x]] for x in 'LR') if 'J_Eye_L' in index_of and 'J_Eye_R' in index_of else None
    face_note, face = {}, {}

    has_gear = any(m['flags'] & 1 and not m['name'].startswith(SKIP) for m in models[1]['meshes'])
    posed = {}

    def pose_mesh(c, m):
        """a mesh in the 2011 rest pose -> (positions, normals, weights by 2011 bone, bone names)"""
        if id(m) in posed:
            return posed[id(m)]
        remap = [index_of.get(b['name'], 0) for b in c['bones']]
        nv, per = len(m['pos']), m['per']
        pos = (np.array(m['pos'], float) - hips) * unit
        nrm = np.array(m['nrm'], float) / 127.0 if m['nrm'] else np.tile([0.0, 0.0, -1.0], (nv, 1))
        V, N = np.zeros((nv, 3)), np.zeros((nv, 3))
        wts, bones, bidx = [], [], {}
        for v in range(nv):
            ws = {}
            for j in range(per):
                w = m['weights'][v * per + j]
                if not w:
                    continue
                n = remap[m['bones'][v * per + j]]
                w /= 255.0
                V[v] += w * (Q[n] + D[n] @ (pos[v] - Pn[n]))
                N[v] += w * (D[n] @ nrm[v])            # (fit_legs' stretch is under a tenth: the normal's turn is not corrected)
                ws[names11[n]] = ws.get(names11[n], 0.0) + w
            if not ws:
                V[v], N[v], ws = pos[v], nrm[v], {'root': 1.0}
            row = []
            for b, w in ws.items():
                if b not in bidx:
                    bidx[b] = len(bones)
                    bones.append(b)
                row.append([bidx[b], round(w, 5)])
            wts.append(row)
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)
        if m['name'] in FACE_MESHES and eyes is not None:
            sh = shapes(m)
            Dh = D[index_of['J_Head']]

            def field(name):
                f = np.zeros((nv, 3))
                if name in sh and len(sh[name][0]):
                    f[sh[name][0]] = (sh[name][1] * unit) @ Dh.T
                return f
            if m['name'] == 'M_Head':   # (the head sets the jaw's hinge and how the faces lie over each other)
                face['fit'] = jaw_fit(V, field('au027_u'))
                face['align'] = face_align(V, jaw_share(V, field('au027_u'), face['fit']), eyes, tface)
            jaw = jaw_share(V, field('au027_u'), face.get('fit'))
            lids = {}
            for bone, name in (('l_mabuta', 'au045_l'), ('r_mabuta', 'au045_r')):
                fl_ = field(name)
                mag = np.linalg.norm(fl_, axis=1)
                mag[fl_[:, 1] <= 0] = 0.0      # (2011's lid bone is the UPPER lid, which comes down: y grows downwards)
                lids[bone] = np.clip(mag / np.percentile(mag[mag > 0], 98), 0, 1) if (mag > 0).sum() > 8 else np.zeros(nv)
                edge_ = lids[bone] > 0.85
                if edge_.any():    # (nothing under the lid's own edge: the skin below the eye stays with the head)
                    lids[bone][V[:, 1] > V[edge_, 1].max() + 0.01] = 0.0
            if face.get('align') is None:
                face_note[m['name']] = 'face not laid over the template: it stays still (%d shapes)' % len(sh)
            else:
                fw = face_weights(V, jaw, lids, face['align'], tface)
                face_note[m['name']] = dict(fw[1], shapes=len(sh))
                if m['name'] == 'M_MouthBag':
                    # (the mouth's inside follows the jaw or the head, by 2K24's own jaw-open shape: no lip bones)
                    frows = [{'atama': 1.0 - float(jaw[v]), 'd_kuchi': float(jaw[v])} for v in range(nv)]
                    frows = smooth_rows(frows, m, turns=2)
                else:
                    frows = smooth_rows(fw[0], m)
                for v in range(nv):
                    ws = {}
                    for b_, w in wts[v]:
                        n = bones[b_]
                        for n2, x in (frows[v] if n == 'atama' else {n: 1.0}).items():
                            ws[n2] = ws.get(n2, 0.0) + w * x
                    row = []
                    for b_, w in ws.items():
                        if w < 1e-4:
                            continue
                        if b_ not in bidx:
                            bidx[b_] = len(bones)
                            bones.append(b_)
                        row.append([bidx[b_], round(w, 5)])
                    wts[v] = row
                if m['name'] == 'M_Head':
                    face['src'] = (V, wts, bones, {n_: field(n_) for n_ in sh if '__' not in n_ and len(sh[n_][0])},
                                   face.get('fit'), face.get('align'), tface[:4])
        posed[id(m)] = (V, N, wts, bones)
        return posed[id(m)]

    for c in models:   # (the head first: the other face meshes use its fit)
        for m in c['meshes']:
            if m['name'] == 'M_Head':
                pose_mesh(c, m)
    if face_only:
        return face.get('src')

    thinned, packed = {}, {}

    def make(with_gear):
        meshes = []
        wanted = [(c, m) for c in models for m in c['meshes']
                  if not (m['name'].startswith(SKIP) and m['name'] not in keep) and worn(m, with_gear)]
        for c in models:
            for m in c['meshes']:
                if m['name'].startswith(SKIP) and m['name'] not in keep and m['name'] not in left_out:
                    left_out.append(m['name'])
        level = {}

        def count():
            return sum(len(set(m['lods'].get(level.get(mesh_group(m, c), 0), m['lods'][0])[0])) for c, m in wanted)
        steps = []
        for grp, lv in THIN:
            if not max_vertices or count() <= max_vertices:
                break
            if any(mesh_group(m, c) == grp and lv in m['lods'] for c, m in wanted) and level.get(grp, 0) < lv:
                level[grp] = lv
                steps.append('%s to level %d' % (grp, lv))
        thinned['gear' if with_gear else 'match'] = dict(steps=steps, vertices_before_hiding=count())
        # (a cap or hat worn in the entrance: the hair above its rim is left out. 2K24's hidden lists name the body
        # only; how it keeps hair out of a cap is not read. Cena's short hair stood through his cap all over its front
        # and top in the first entrance run, 28 Dec. The rim = the headwear's lowest point, 2K24's own space, cm.)
        rim = None
        if with_gear:
            hats = [m_ for _c, m_ in wanted if m_['name'] in HEADWEAR and m_['flags'] & 1]
            if hats:
                rim = max(float(p_[1]) for m_ in hats for p_ in m_['pos'])
        for c, m in wanted:
                lv = level.get(mesh_group(m, c), 0)
                lod_idx, lod_parts = m['lods'].get(lv, m['lods'][0])
                hid_lv = models[1]['hidden'][min(lv, len(models[1]['hidden']) - 1)] if models[1]['hidden'] else []
                hid = hid_lv[1 if with_gear and len(hid_lv) > 1 else 0] if hid_lv else {}
                V, N, wts, bones = pose_mesh(c, m)
                gone, ids = hid.get(m['name'], ()), m['ids']
                jawv = None
                if m['name'] == 'M_Teeth' and 'd_kuchi' in bones:
                    # (a tooth is the jaw's or the head's, whole: its coarser levels join upper and lower teeth with
                    # a few triangles, which opened into a black fan with the mouth - Cena E's entrance, 28 Dec)
                    jb_ = bones.index('d_kuchi')
                    jawv = [sum(w_ for b_, w_ in r_ if b_ == jb_) > 0.5 for r_ in wts]
                    wts = [[[jb_, 1.0]] if jawv[v_] else ([[max((x_ for x_ in r_ if x_[0] != jb_), key=lambda x_: x_[1])[0], 1.0]]
                                                           if any(x_[0] != jb_ for x_ in r_) else r_)
                           for v_, r_ in enumerate(wts)]
                for mat, first, cnt in lod_parts:
                    ix = lod_idx[first:first + cnt]
                    if jawv is not None:
                        ix = [x for t in range(0, len(ix) - 2, 3) for x in ix[t:t + 3]
                              if jawv[ix[t]] == jawv[ix[t + 1]] == jawv[ix[t + 2]]]
                    if gone:   # (a triangle whose three vertices are all on the list: the clothes cover it)
                        ix = [x for t in range(0, len(ix) - 2, 3) for x in ix[t:t + 3]
                              if not (ids[ix[t]] in gone and ids[ix[t + 1]] in gone and ids[ix[t + 2]] in gone)]
                    if mat.split(':')[0] == 'lambert1':
                        continue   # (the modelling program's default material: helper faces, no texture)
                    maps = c['maps'].get(mat.split(':')[0], {})
                    hair = 'Hair' in maps.get('technique', '') and bool(maps.get('g_comboMap'))   # (not FurShader:
                    # fur has a real colour map and is drawn solid here)
                    if hair and rim is not None and m['name'] not in HEADWEAR:
                        py_ = m['pos']
                        ix = [x for t in range(0, len(ix) - 2, 3) for x in ix[t:t + 3]
                              if not (py_[ix[t]][1] < rim + 0.5 and py_[ix[t + 1]][1] < rim + 0.5 and py_[ix[t + 2]][1] < rim + 0.5)]
                    pieces = [(ix, None)]
                    if hair:
                        label, lines = hair_groups(c['folder'], maps['g_comboMap'], m)
                        if len(lines) > 1:   # (a triangle goes with most of its corners)
                            pieces = [([], ln) for ln in lines]
                            for t in range(0, len(ix) - 2, 3):
                                ls = [int(label[ix[t + k]]) for k in range(3)]
                                pieces[max(set(ls), key=ls.count)][0].extend(ix[t:t + 3])
                        else:
                            pieces = [(ix, lines[0])]
                    for gi, (ix, line) in enumerate(pieces):
                        used = sorted(set(ix))
                        new = {o: k for k, o in enumerate(used)}
                        tris = [[new[ix[t]], new[ix[t + 1]], new[ix[t + 2]]] for t in range(0, len(ix) - 2, 3)]
                        tris = [t for t in tris if t[0] != t[1] and t[1] != t[2] and t[0] != t[2]]
                        if not tris:
                            continue
                        lash = m['name'] == 'M_transB_eyelash'
                        # (the name's ending in either case: Asuka's robe has "jacket_alpha", its fur's cards were
                        # drawn solid, standing out like shards - m25, 28 Dec)
                        # (cloth with holes: its own alpha. Fur and feathers too: Seth's jacket has its feathers in a
                        # FurShader part whose colour picture is a fifth holes; left solid they were black square
                        # cards - m25, 28 Dec)
                        cut = not hair and mat.split(':')[0].upper().endswith('_ALPHA')
                        out = dict(name='%s_%s%s' % (m['name'], mat.split(':')[0], '_c%d' % gi if gi else ''),
                                   kind='eye' if m['name'] == 'M_EYE' else 'lash' if lash else 'hair' if hair else 'skin',
                                   positions=[[float(x) for x in V[o]] for o in used],
                                   # (2011's characters store the normal pointing INTO the body: stock Cena's trunk
                                   # -0.74 against the body's axis, cross(P1 - P0, P2 - P0) along it; with 2K24's,
                                   # which point out, the first Cena was lit from behind - dark flat skin, 28 Dec)
                                   normals=[[-float(x) for x in N[o]] for o in used],
                                   uvs=[[float(x) for x in (m['uv'][o] if m['uv'] else (0.0, 0.0))] for o in used],
                                   bones=bones, weights=[wts[o] for o in used], triangles=tris)
                        if m['name'] in SHARED and not maps.get('colorMap'):
                            fn = png('shared', os.path.basename(SHARED[m['name']])[:-4], shared=SHARED[m['name']])
                        elif lash:
                            fn = png(c['folder'], 'eyelash_color', cut=True)
                        elif hair:
                            fn = hair_png(c['folder'], maps['g_comboMap'], maps, line)
                        else:
                            fn = png(c['folder'], maps['colorMap'], cut=cut) if maps.get('colorMap') else None
                        if fn:
                            out['textures'] = {'color': fn}
                            if not (hair or lash or cut or m['name'] in SHARED) and maps.get('g_nrmMap'):
                                fnn = nrm_png(c['folder'], maps['g_nrmMap'])
                                if fnn:
                                    out['textures']['normal'] = fnn
                            out['material'] = ({'cutout': True, 'double_sided': True} if hair or cut else
                                               {'cutout': True} if lash else {'specular_alpha': 'texture'})
                        meshes.append(out)
        P2.wrap_textures(meshes, work)
        packed['gear' if with_gear else 'match'] = pack_sheets(meshes, work, 'gear' if with_gear else 'match')
        return meshes

    meshes = make(False)
    gear = make(True) if has_gear else None
    joints = {}
    for i, nd in enumerate(nodes):
        # (the jaw's hinge: the template's. The eyes too: 2011's lids, brows and eyes hang under the head each at its
        # own place, and the builder moves them TOGETHER onto the model's eyeballs. With 2K24's eye joints given here
        # the eyes sat 3 cm in front of the lids' pivot: the lid swung out as a flap when it closed and the eye opened
        # to a stare - Cena C's entrance, and a blink tried on the files beside stock Cena's, 28 Dec.)
        if nd['name'] in P2.B11 and nd['name'] not in joints and nd['name'] not in ('d_kuchi', 'l_eye', 'r_eye'):
            joints[nd['name']] = [float(x) for x in Q[i]]
    attire_ = {'meshes': meshes}
    if hair_chains:
        attire_['hair_chains'] = hair_chains
    if gear:
        attire_['entrance_gear'] = {'meshes': gear}
        if hair_chains:
            attire_['entrance_gear']['hair_chains'] = hair_chains
    model = {'version': 1, 'template': os.path.abspath(template), 'joints': joints, 'attires': [attire_]}
    mj = os.path.join(work, 'model.json')
    json.dump(model, open(mj, 'w'))
    rep = os.path.join(out_dir, 'report.json')
    r = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'svr11_build.py'),
                        mj, os.path.join(out_dir, 'ch.pac'), rep], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    try:
        report = json.load(open(rep))
    except Exception:
        report = {'ok': False, 'error': (r.stderr or r.stdout).decode('utf8', 'replace')[-600:]}
    report['left_out'] = left_out
    report['fit'] = fit
    if leg_note:
        report['legs'] = leg_note
    report['size'] = round(unit / 0.1, 4)          # (the model against 2K24's own size)
    report['height'] = round(0.1 / unit, 2)        # (the mod's height= key that gives 2K24's size back)
    # 2K24's files hold every wrestler at one standard size (the head joint 177.6 cm up in Cena, Asuka and Alexa
    # Bliss alike); the wrestler's own height is in the roster table and 2K24 sizes him when it loads him. So the
    # model is built at the standard size and the real size is for the mod's height= key. "to_real" is the real
    # height over the built body's own (head's top to the sole): what 2011's scale would be against a base at 1.0.
    # height= is a factor on the BASE's own scale, so whoever writes the manifest divides by the base's.
    prof = profile(src, character)
    body_ = [m for m in meshes if 'air' not in m['name'] and 'Cap' not in m['name'] and 'Hat' not in m['name']]
    head_ = [m for m in meshes if m['name'].startswith('M_Head')]
    if prof and head_ and body_:
        tall = (max(p_[1] for m in body_ for p_ in m['positions']) - min(p_[1] for m in head_ for p_ in m['positions'])) * 10.0
        report['k24'] = {'height_cm': round(prof[0], 1), 'weight_lb': prof[1], 'built_cm': round(tall, 1),
                         'to_real': round(prof[0] / tall, 3)}
    report['thinned'] = thinned
    report['packed'] = packed
    report['hair'] = hair_note
    report['face'] = face_note
    report['sleeve_chains'] = [{'side': S_, 'vertices': n_, 'reach_cm': round(far_, 1)} for S_, ch_, n_, far_ in sleeve_]
    report['hair_chains_2k24'] = len(found)
    report['hair_chains_kept'] = len(kept)
    report['vertices'] = sum(len(m['positions']) for m in meshes)
    report['gear_vertices'] = sum(len(m['positions']) for m in gear) if gear else 0
    # (the file is svr11_build's own until here: what this tool adds - fit, legs, size, height ... - goes into it too;
    # the Mod Maker's row reads "height" from the file, and found none there: 27 Dec)
    try:
        with open(rep, 'w') as f:
            json.dump(report, f, indent=1)
    except OSError as e:
        report.setdefault('warnings', []).append('report.json not written: %s' % e)
    return report


def main(argv):
    try:
        if len(argv) >= 3 and argv[1] == 'info':
            for p in argv[2:]:
                info(p)
            return 0
        if len(argv) >= 4 and argv[1] == 'picture':
            picture(argv[2], argv[3:])
            return 0
        if len(argv) >= 4 and argv[1] == 'obj':
            obj(argv[2], argv[3:])
            return 0
        if len(argv) >= 5 and argv[1] == 'build':
            import json
            opt = lambda k, d=None: argv[argv.index(k) + 1] if k in argv else d
            if not opt('--template') or not os.environ.get('K24_GAME'):
                print('build needs --template <2011 pac\\ch\\ch104.pac> and K24_GAME')
                return 2
            rep = build(os.environ['K24_GAME'], argv[2], argv[3], argv[4], opt('--template'),
                        int(opt('--max-texture', '1024')), max_vertices=int(opt('--max-vertices', '29000')), fit=opt('--fit', 'legs'), hair_joints=int(opt('--hair-joints', '0')), hair_chains=int(opt('--hair-chains', '0')), sleeves='--sleeves' in argv)
            print(json.dumps(rep, indent=1)[:3000])
            return 0 if rep.get('ok') else 3
    except Bad as e:
        print('FAILED: %s' % e)
        return 1
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
