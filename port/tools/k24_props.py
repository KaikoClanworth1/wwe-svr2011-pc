#!/usr/bin/env python3
"""Props and movies of WWE 2K24 - and, not tried with a real copy, of 2K20, 2K22, 2K23 and 2K25 - for the Mod Maker, read from the player's own copy of the game - or from raw files.

A prop comes out as a plain model (OBJ + MTL + PNG: shape, texture coordinates and colour pictures) that the Room Maker
and the Weapon page take like any other. Nothing of 2011's files is in it. A movie comes out as the .bk2 it is; the
Mod Maker makes an .mp4 of it with tools/bink2_convert.py.

  k24_props.py detect  --src <anything>                                 (what it is: {"kind", "text", "use"})
  k24_props.py list    --src <source> [--what props | movies | characters]
  k24_props.py convert --src <source> --item <a list row's key> --out <folder> [--what ...] [--max-texture 512]
  k24_props.py try     --src <source>                                   (what of this game can be read: lines for a report)
  k24_props.py all     --src <source> [--out <folder>] [--part 1/4]     (every prop, one line each: a test)

A source is a game's folder, one .cak archive, a folder of unpacked files or one raw file (.mdl, .tex / .dds, .bk2). Files
are known by what is in them, never by the game's name; an archive's version says which game it is of (k24_cak.GAMES), and all
but 2K24 are "experimental" in the answer. What is not read is named for what it is. A raw file needs no --item.

JSON on stdout, "progress <0-100> <text>" lines on stderr. Exit: 0 done, 2 with {"ok": false, "error"}.

The formats (measured on the player's copy, docs/K24_FORMATS.md): .mdl MBfD = u32 meshes, per mesh a 38-byte header, u32
vertices, u32 streams, the streams, the bone weights (u16 bones, u16 a vertex, ...: passed over); LODs = u32 levels, u32 meshes, per mesh u16 its number, u32 count, indices
(u16; u32 above 65535 vertices), 4-byte align,
u32 parts, parts x {u32 material, u32 first, u32 count}, "ENDM", u32 0; MTL! = u32 count, name numbers. .mtls = one MTL!
block a material: shader, technique, parameters (type 4 = a texture's name). Centimetres, y down.
"""
import argparse
import io
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k24_cak  # noqa: E402

_SIZES = {'R32_G32_B32': 12, 'R8_G8_B8_A8': 4, 'R8': 1, 'R32': 4, 'R32_G32': 8, 'R16_G16': 4, 'R16_G16_B16_A16': 8,
          'R32_G32_B32_A32': 16, 'R8_G8': 2, 'R16': 2}
_PARAM = {1: 4, 2: 16, 4: 4, 5: 8}   # a material parameter's value, bytes by type

# the developers' own test pieces, invisible helpers and parts of rings: no use in a room
_HIDE = re.compile(r'reference_cube|shader_ball|alpha_emissive|mirror_plane|floor_plane|standin|collision|target_indicator|'
                   r'_test|dummy|^\d+_*hic_|'
                   # cloth of a kind that is not read yet
                   r'^(2711|2715|2719|2723|2732|2745|2785|2914|2927|2930|6384|6424|9171|9233)_', re.I)
# in-game word -> what the player reads
_WORDS = {'Atache': 'Attache', 'Equipbox': 'Flight case', 'Hitc': 'Hell in a Cell', 'Bg': 'Backstage'}


class Bad(Exception):
    pass


def progress(pct, text):
    print('progress %d %s' % (pct, text), file=sys.stderr, flush=True)


# what a file is, by its first bytes: magic -> (kind, in plain words, what it can be used for now)
_MAGIC = [
    (b'MDL!', 'model', '3D model', 'model'), (b'MTLs', 'materials', 'list of materials', 'with'),
    (b'KB2', 'movie', 'movie (Bink 2)', 'movie'), (b'DDS ', 'picture', 'picture', 'picture'),
    (b'\x89PNG', 'picture', 'picture', 'picture'), (b'FDIR', 'archive', 'game archive', 'list'),
    (b'TEX!', 'picture', 'picture', 'picture'), (b'MINA', 'motions', 'bank of motions', ''), (b'ANIM', 'motions', 'bank of motions', ''), (b'AKPK', 'sounds', 'package of sounds', ''),
    (b'BKHD', 'sounds', 'bank of sounds', ''), (b'JSFB', 'table', 'data table', ''), (b'YWA', 'hair', 'hair', ''),
]
_ARCHIVE = re.compile(r'\.cak$', re.I)
_MOST_FILES = 60000


def head_of(path):
    with open(path, 'rb') as f:
        return f.read(64)


def kind_of(head, path=''):
    """(kind, words, use) of a file"""
    for magic, kind, words, use in _MAGIC:
        if head.startswith(magic):
            return kind, words, use
    if len(head) >= 0x28 and head[0] == 13 and struct.unpack_from('<I', head, 0x18 + 4)[0] in k24_cak.TEX_FORMATS:
        return 'picture', 'picture', 'picture'
    return '', 'file of a kind that is not known here', ''


class Loose:
    """Unpacked files as an archive: read(entry) gives the content, a texture as something Pillow opens."""
    class File:
        __slots__ = ('path', 'real', 'size')

    def __init__(self, root):
        self.entries = []
        root = os.path.abspath(root)
        for folder, _dirs, names in os.walk(root):
            for n in names:
                if len(self.entries) >= _MOST_FILES:
                    raise Bad('There are more than %d files in this folder: pick a smaller part of it.' % _MOST_FILES)
                e = Loose.File()
                e.real = os.path.join(folder, n)
                e.path, e.size = os.path.relpath(e.real, root).replace('\\', '/'), os.path.getsize(e.real)
                self.entries.append(e)

    def read(self, e):
        with open(e.real, 'rb') as f:
            d = f.read()
        return raw_picture(d) if e.path.lower().endswith('.tex') else d


def raw_picture(d):
    """A .tex as it lies in the archive (its header, then the pixels) as a .dds; anything else as it is."""
    if d[:4] == b'TEX!':
        return k24_cak.unpack_tex(d)
    if kind_of(d[:64])[0] != 'picture' or d[:1] != b'\x0d':
        return d
    meta, pix, size = d[:0x28], d[0x28:], struct.unpack_from('<I', d, 0x18)[0]
    if len(pix) < size:
        raise Bad('this .tex is still packed: unpack it with a tool that opens textures')
    return k24_cak.tex_to_dds(meta, pix)


def archives(src):
    if os.path.isdir(src):
        return sorted(os.path.join(src, n) for n in os.listdir(src) if _ARCHIVE.search(n))
    return [src]


def detect(src):
    if not os.path.exists(src):
        raise Bad('It is not there: %s' % src)
    if os.path.isdir(src):
        caks = archives(src)
        if caks:
            c = open_archives(src, True)[0]
            return dict(of(c), kind='game', text='%s, %d archive%s' % (c.game, len(caks), 's' * (len(caks) != 1)), use='list')
        n = {}
        for e in Loose(src).entries:
            k = kind_of(head_of(e.real))
            n[k[1]] = n.get(k[1], 0) + 1
        if not any(k in n for k in ('3D model', 'movie (Bink 2)')):
            raise Bad('There is no game archive (.cak), 3D model (.mdl) or movie (.bk2) in this folder.')
        return {'kind': 'folder', 'text': 'unpacked files: %d models, %d movies' % (n.get('3D model', 0), n.get('movie (Bink 2)', 0)), 'use': 'list'}
    kind, words, use = kind_of(head_of(src))
    if use == 'list':
        c = open_archives(src, True)[0]
        return dict(of(c), kind=kind, text='an archive of %s' % c.game, use=use)
    if use == 'with':
        raise Bad('This is a list of materials: pick the .mdl beside it, it is read along with it.')
    if not use:
        raise Bad("This is a %s: the Mod Maker can't use that yet." % words if kind else 'This is a %s.' % words)
    return {'kind': kind, 'text': 'a ' + words, 'use': use}


def of(c):
    return {'game': c.game, 'version': '%d.%d' % c.version, 'experimental': c.version not in k24_cak.TESTED}


def open_archives(src, look=False):
    """The archives, the newest last. look: only try that they can be read."""
    folder = src if os.path.isdir(src) else os.path.dirname(os.path.abspath(src))
    k24_cak.OODLE_DIRS.append(folder)
    if not k24_cak.oodle_in(folder) and not os.environ.get('K24_GAME'):
        raise Bad("The game's oo2core_..._win64.dll is not beside the archives. It belongs to the game: pick the game's own folder, or let Steam "
                  "verify the game's files.")
    out, files = [], archives(src)
    for i, f in enumerate(files[:1] if look else files):
        progress(i * 25 // len(files), 'Looking through the game')
        h = head_of(f)
        if h[:4] != b'FDIR':
            raise Bad('%s is not an archive of this kind.' % os.path.basename(f))
        if (h[4], h[5]) not in k24_cak.GAMES:
            raise Bad('%s its archives another way (version %d.%d). Unpack them with a tool that opens this game, like Bakery, then drop the '
                      'unpacked folder or files here.' % ('WWE 2K26 locks' if (h[4], h[5]) == (9, 9) else 'This game packs', h[4], h[5]))
        try:
            out.append(k24_cak.Cak(f))
        except (ValueError, struct.error, IndexError):
            raise Bad("%s can't be opened: this game locks its archives another way. Unpack its files with a tool that opens this game, "
                      "then drop the unpacked folder or files here." % os.path.basename(f))
    return out


def entries(src):
    """lower-case path -> (archive, entry); a later archive's copy wins."""
    if os.path.isdir(src) and not archives(src):
        arch = [Loose(src)]
    elif os.path.isfile(src) and head_of(src)[:4] != b'FDIR':
        arch = [Loose(os.path.dirname(os.path.abspath(src)))]
    else:
        arch = open_archives(src)
    return {e.path.lower(): (c, e) for c in arch for e in c.entries}


def pretty(folder):
    n = re.sub(r'^[\d_]+', '', folder).replace('_', ' ').strip() or folder
    words = [_WORDS.get(w.capitalize(), w if w.isupper() and len(w) < 5 else w.capitalize() if w.islower() else w) for w in n.split()]
    return ' '.join(words)


def size_of(e):
    return e.size or getattr(e, 'csize', 0)   # (a file stored as it is has no unpacked size)


def props_of(ents):
    """key (what the player's list shows it by) -> the model's path. A game: Props/<folder>, its biggest model; else every model."""
    out = {}
    if ents and isinstance(next(iter(ents.values()))[0], Loose):
        return {e.path: p for p, (_c, e) in ents.items() if e.size > 4 and head_of(e.real)[:4] == b'MDL!'}
    for p, (_c, e) in ents.items():
        q = e.path.split('/')
        if q[0].lower() == 'props' and len(q) == 3 and p.endswith('.mdl') and size_of(e) > 0 and not _HIDE.search(q[1]):
            if q[1] not in out or size_of(e) > size_of(ents[out[q[1]]][1]):
                out[q[1]] = p
    return out


def chunks(d):
    if d[:4] != b'MDL!':
        raise Bad('its model is of a kind that is not read')
    o, out = d.find(b'TEXT'), {}
    while 0 <= o and o + 8 <= len(d):
        tag, size = d[o:o + 4], struct.unpack_from('<I', d, o + 4)[0]
        out.setdefault(tag, (o + 8, size))
        o += 8 + size
    for t in (b'TEXT', b'MBfD', b'LODs', b'MTL!'):
        if t not in out:
            raise Bad('its model has no %s part' % t.decode())
    return out


def read_mdl(d):
    """[{'pos', 'nrm', 'uv', 'parts': [(material name, [indices])]}]"""
    ch = chunks(d)
    t = ch[b'TEXT'][0]
    n = struct.unpack_from('<I', d, t)[0]
    base = t + 4 + 4 * n
    strs = [d[base + x:d.index(b'\0', base + x)].decode('latin1') for x in struct.unpack_from('<%dI' % n, d, t + 4)]
    o = ch[b'MTL!'][0]
    mats = [strs[i] for i in struct.unpack_from('<%dI' % struct.unpack_from('<I', d, o)[0], d, o + 4)]
    meshes = []
    o, size = ch[b'MBfD']
    count, p = struct.unpack_from('<I', d, o)[0], o + 4
    for k in range(count):
        if k:   # (the bones' weights of the one before: over them, to the next header)
            while True:
                p = d.find(b'\0\0\xff\xff\xff\xff', p, o + size)
                if p < 0:
                    raise Bad("its model's meshes can't be told apart")
                nm, _fl = struct.unpack_from('<II', d, p - 8)
                nv, ns = struct.unpack_from('<II', d, p + 30)
                if nm < n and 0 < ns < 32 and 0 < nv * 12 < size:
                    sem, fmt = struct.unpack_from('<2H', d, p + 38 + 12)
                    if sem < n and fmt < n and strs[sem] == 'POSITION':
                        break
                p += 1
            p -= 8
        nv, ns = struct.unpack_from('<II', d, p + 38)
        if ns > 32 or nv * 12 > size:
            raise Bad("its model's meshes can't be read")
        p += 46
        m = {'pos': None, 'nrm': None, 'uv': None, 'parts': []}
        for s in range(ns):
            if s:
                p += -(p - o) % 4
            sem, fmt, _typ, _z = struct.unpack_from('<4H', d, p + 12)
            p += 20
            comp = int(strs[fmt].split('_')[0][1:]) // 8
            p += -(p) % comp
            if strs[sem] == 'POSITION' and m['pos'] is None:
                m['pos'] = [struct.unpack_from('<3f', d, p + 12 * i) for i in range(nv)]
            elif strs[sem] == 'NORMAL' and m['nrm'] is None and strs[fmt] == 'R8_G8_B8_A8':
                m['nrm'] = [struct.unpack_from('<3b', d, p + 4 * i) for i in range(nv)]
            elif strs[sem] == 'TEXCOORD' and m['uv'] is None and strs[fmt] == 'R32_G32':
                m['uv'] = [struct.unpack_from('<2f', d, p + 8 * i) for i in range(nv)]
            p += _SIZES[strs[fmt]] * nv
        p += -(p - o) % 4
        _bones, per = struct.unpack_from('<2H', d, p)
        p += 4 + nv * (4 + 3 * per) if k + 1 < count else 0
        meshes.append(m)
    o, size = ch[b'LODs']
    _levels, count = struct.unpack_from('<II', d, o)
    if count != len(meshes):
        raise Bad('its model lists %d meshes and holds %d' % (count, len(meshes)))
    p = o + 8
    for m in meshes:
        ni = struct.unpack_from('<I', d, p + 2)[0]
        wide = len(m['pos'] or ()) > 0xFFFF
        idx = struct.unpack_from('<%d%s' % (ni, 'I' if wide else 'H'), d, p + 6)
        p += 6 + (4 if wide else 2) * ni
        p += -(p - o) % 4
        np = struct.unpack_from('<I', d, p)[0]
        p += 4
        for _ in range(np):
            mat, first, cnt = struct.unpack_from('<3I', d, p)
            p += 12
            if mat >= len(mats) or first + cnt > ni:
                raise Bad("its model's parts can't be read")
            m['parts'].append((mats[mat], idx[first:first + cnt]))
        if d[p:p + 4] != b'ENDM':
            raise Bad("its model's list of triangles can't be read")
        p += 8
        if m['pos'] is None or (idx and max(idx) >= len(m['pos'])):
            raise Bad("its model's points can't be read")
    return meshes


def read_mtls(d):
    """material name -> (technique, {parameter: texture name})"""
    if d[:4] != b'MTLs':
        return {}
    size = struct.unpack_from('<I', d, 8)[0]
    names = [x.decode('latin1') for x in d[12:12 + size].split(b'\0') if x]
    out, o = {}, d.find(b'MTL!')
    for name in names:
        if o < 0:
            break
        size = struct.unpack_from('<I', d, o + 8)[0]
        s = o + 12
        text = d[s:s + size]
        def at(i):
            return text[i:text.index(b'\0', i)].decode('latin1')
        tech = at(text.index(b'\0') + 1)
        # (a parameter: u16 name, u16 type, the value; the list starts 16 bytes after the texts, 4-byte aligned)
        q = s + size
        q += -q % 4
        vals, n = {}, struct.unpack_from('<I', d, q + 12 if d[q + 2:q + 4] == b'\xff\xff' else q + 8)[0]
        q += 16
        for _ in range(n):
            if q + 4 > len(d):
                break
            nm, typ = struct.unpack_from('<2H', d, q)
            if typ not in _PARAM or nm >= size:
                break
            if typ == 4:
                v = struct.unpack_from('<I', d, q + 4)[0]
                if v < size:
                    vals[at(nm)] = at(v)
            q += 4 + _PARAM[typ]
        if 'colorMap' not in vals:
            m = re.search(rb'(?:^|\0)colorMap\0([^\0]+)\0', text)
            if m and not re.match(rb'colorMap@|g_|samp', m.group(1)):
                vals['colorMap'] = m.group(1).decode('latin1')
        out[name] = (tech, vals)
        o = d.find(b'MTL!', s + size)
    return out


def picture(dds, see_through, most):
    from PIL import Image
    im = Image.open(io.BytesIO(dds)).convert('RGBA')
    im.thumbnail((most, most))
    if not see_through:   # (the picture's alpha is something else then)
        im = im.convert('RGB')
    elif im.getextrema()[3][0] >= 250:
        im = im.convert('RGB')
    b = io.BytesIO()
    im.save(b, 'PNG')
    return b.getvalue()


def prop(ents, by_name, key, path, out, most):
    """-> {'file', 'triangles', 'size' (m), 'missing'}"""
    c, e = ents[path]
    d = c.read(e)
    try:
        meshes = read_mdl(d)
    except (struct.error, IndexError, KeyError, ValueError):
        raise Bad("its model is laid out in a way that is not read yet")
    looks, folder = {}, path.rsplit('/', 1)[0] + '/' if '/' in path else ''
    near = [p for p in ents if p.startswith(folder) and p.endswith('.mtls') and '/' not in p[len(folder):]]
    for p in sorted(near, key=lambda p: p == path[:-4] + '.mtls'):   # (the model's own file last: it wins)
        looks.update(read_mtls(ents[p][0].read(ents[p][1])))
    name = re.sub(r'[^A-Za-z0-9_-]+', '_', re.sub(r'\.mdl$', '', key.split('/')[-1], flags=re.I))
    if out:
        os.makedirs(out, exist_ok=True)
    pics, missing, mtl, obj, base, tris = {}, [], [], ['mtllib %s.mtl' % name], 1, 0
    lo, hi = [1e9] * 3, [-1e9] * 3
    for k, m in enumerate(meshes):
        parts = []
        for mat, idx in m['parts']:
            mat = mat.split(':')[0]
            tech, vals = looks.get(mat, ('', {}))
            tex = vals.get('colorMap', '')
            if not looks and mat.lower() + '_color' in by_name:   # (no list of materials: by its name)
                tex = mat + '_color'
            if re.search(r'shadow', mat, re.I) and 'ransluc' in tech:   # (a dark blot painted under the thing)
                continue
            clear = 'ransluc' in tech or tech in ('NewHair_ColorChanging', 'FurShader', 'NPC')
            key = (tex, clear)
            if tex and key not in pics:
                pics[key] = None
                near = [folder + sub + tex.lower() + ext for sub in ('textures/', '') for ext in ('.tex', '.dds', '.png', '.tga')]
                where = next((p for p in near if p in ents), None) or by_name.get(tex.lower())
                if where:
                    try:
                        data = picture(ents[where][0].read(ents[where][1]), clear, most)
                    except (ValueError, OSError, NotImplementedError) as ex:   # (a kind of picture that is not read: the part stays plain)
                        print('%s: %s' % (where, ex), file=sys.stderr)
                        data = None
                        missing.append(tex)
                    pics[key] = '%s_%d.png' % (name, sum(1 for v in pics.values() if v)) if data else None
                    if out and data:
                        with open(os.path.join(out, pics[key]), 'wb') as f:
                            f.write(data)
                else:
                    missing.append(tex)
            parts.append((mat, pics.get(key), idx))
        if not parts:
            continue
        obj.append('o mesh%d' % k)
        for x, y, z in m['pos']:
            obj.append('v %.5g %.5g %.5g' % (x / 100, -y / 100, -z / 100))
        for u in m['uv'] or [(0, 0)] * len(m['pos']):
            obj.append('vt %.6g %.6g' % (u[0], 1 - u[1]))
        for a in m['nrm'] or [(0, -127, 0)] * len(m['pos']):
            obj.append('vn %.3g %.3g %.3g' % (a[0] / 127, -a[1] / 127, -a[2] / 127))
        for mat, pic, idx in parts:
            look = '%s_%d' % (re.sub(r'\W+', '_', mat), len(mtl))
            mtl.append('newmtl %s\nKd 1 1 1\n%s' % (look, 'map_Kd %s\n' % pic if pic else ''))
            obj.append('usemtl %s' % look)
            for i in range(0, len(idx) - 2, 3):
                t = [idx[i], idx[i + 1], idx[i + 2]]
                if len(set(t)) < 3:
                    continue
                tris += 1
                obj.append('f ' + ' '.join('%d/%d/%d' % ((base + v,) * 3) for v in t))
                for v in t:
                    for a in range(3):
                        lo[a], hi[a] = min(lo[a], m['pos'][v][a]), max(hi[a], m['pos'][v][a])
        base += len(m['pos'])
    if not tris:
        raise Bad('it has nothing to show')
    if out:
        with open(os.path.join(out, name + '.mtl'), 'w', newline='\n') as f:
            f.write('\n'.join(mtl))
        with open(os.path.join(out, name + '.obj'), 'w', newline='\n') as f:
            f.write('\n'.join(obj) + '\n')
    return {'file': os.path.join(out or '', name + '.obj'), 'triangles': tris, 'size': [round((h - l) / 100, 2) for l, h in zip(lo, hi)],
            'missing': missing}


def movies_of(ents):
    return [e.path for p, (_c, e) in ents.items() if p.endswith('.bk2') and size_of(e) > 0]


def attempt(src, ents):
    """What of this game can be read, a line each. Nothing is written, and no file's content is in it."""
    out, first = [], next(iter(ents.values()))[0]
    if not isinstance(first, Loose):
        out.append('%s, archive version %d.%d' % (first.game, *first.version))
    out.append('%d files' % len(ents))

    def why(ex):
        return str(ex) or type(ex).__name__
    by_name = {}
    for p in ents:
        if p.endswith(('.tex', '.dds', '.png', '.tga')):
            by_name.setdefault(p.rsplit('/', 1)[-1][:-4], p)
    props = props_of(ents)
    keys = sorted(props)[::max(1, len(props) // 12)][:12]
    good, plain, bad = 0, 0, []
    for i, k in enumerate(keys):
        progress(30 + 40 * i // len(keys), 'Trying the props')
        try:
            r = prop(ents, by_name, k, props[k], '', 64)
            good, plain = good + 1, plain + bool(r['missing'])
        except Exception as ex:   # noqa: BLE001 (that is what is asked)
            bad.append('%s: %s' % (k, why(ex)))
    out.append('Props: %d, %d of %d tried can be read%s' % (len(props), good, len(keys), ', %d without all their pictures' % plain if plain else ''))
    out += ['  ' + b for b in bad[:4]]
    movies = movies_of(ents)
    if movies:
        c, e = ents[min(movies, key=lambda p: size_of(ents[p.lower()][1])).lower()]
        try:
            out.append('Movies: %d, %s' % (len(movies), 'readable' if c.read(e)[:3] == b'KB2' else 'not Bink 2'))
        except Exception as ex:   # noqa: BLE001
            out.append('Movies: %d, not read: %s' % (len(movies), why(ex)))
    else:
        out.append('Movies: none found')
    import k24_anim
    for what, end in (('Weapon animations', '/weapons.anims'), ('Move animations', '.anims')):
        progress(80, 'Trying the animations')
        banks = sorted(p for p in ents if p.endswith(end) and (what[0] == 'W' or '/motionarea_' in p) and size_of(ents[p][1]) > 0)
        if not banks:
            out.append('%s: not found where WWE 2K24 has them' % what)
            continue
        try:
            c, e = ents[sorted(banks, key=lambda p: size_of(ents[p][1]))[len(banks) // 2]]   # (the smallest are empty)
            b = k24_anim.Bank(c.read(e))
            n = len(b.ids)
            for i in range(0, n, max(1, n // 8)):
                b.clip(i)
            out.append('%s: readable, %d clips in the bank tried' % (what, n))
        except Exception as ex:   # noqa: BLE001
            out.append('%s: found, not read: %s' % (what, why(ex)))
    return out


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd', choices=['detect', 'list', 'convert', 'try', 'all'])
    ap.add_argument('--src', required=True)
    ap.add_argument('--what', default='props', choices=['props', 'movies', 'characters'])
    ap.add_argument('--item')
    ap.add_argument('--out')
    ap.add_argument('--max-texture', type=int, default=512)
    ap.add_argument('--part', default='1/1')
    a = ap.parse_args(argv)
    found = detect(a.src)
    if a.cmd == 'detect':
        return dict(found, ok=True)
    if a.cmd == 'convert' and not a.out:
        raise Bad('--out is needed')
    lone = found['use'] in ('model', 'movie', 'picture')
    if a.cmd == 'convert' and found['use'] == 'picture':
        with open(a.src, 'rb') as f:
            d = f.read()
        os.makedirs(a.out, exist_ok=True)
        out = os.path.join(a.out, os.path.splitext(os.path.basename(a.src))[0] + '.png')
        with open(out, 'wb') as f:
            f.write(picture(raw_picture(d), True, 1024))
        return {'ok': True, 'kind': 'picture', 'file': out}
    if a.cmd == 'convert' and found['use'] == 'movie':
        return {'ok': True, 'kind': 'movie', 'file': os.path.abspath(a.src)}
    ents = entries(a.src)
    if a.cmd == 'try':
        return {'ok': True, 'lines': attempt(a.src, ents)}
    if a.cmd == 'list' and a.what == 'movies':
        who, rows = {}, []   # (a titantron is named by its superstar's number, the game's character folders have the names)
        for _c, e in ents.values():
            m = re.match(r'characters/0*(\d+)_([^/]+)/', e.path, re.I)
            if m:
                who.setdefault(int(m.group(1)), pretty(m.group(2)))
        for p in sorted(movies_of(ents), key=lambda p: ('/titantron/ent_' not in p.lower(), p.lower())):
            q = p.split('/')
            name, m = q[-1][:-4].replace('_', ' '), re.match(r'ent_0*(\d+)_', q[-1], re.I)
            if m and int(m.group(1)) in who:
                name = '%s (%s)' % (who[int(m.group(1))], name)
            rows.append({'key': p, 'name': name, 'group': '/'.join(q[1:-1]) or 'Movies',
                         'mb': round(size_of(ents[p.lower()][1]) / 1048576, 1)})
        return {'ok': True, 'items': rows}
    if a.cmd == 'list' and a.what == 'characters':
        # (a row a character's attire: key "<character folder>|<attire folder>", the two names tools/k24_char.py build takes.
        # A character is Characters/<n>_<name>/BaseModel/baseModel.mdl and <attire>/<n>_Attire.mdl)
        base, rows = set(), []
        for p in ents:
            q = p.split('/')
            if len(q) == 4 and q[0] == 'characters' and q[2] == 'basemodel' and q[3] == 'basemodel.mdl':
                base.add(q[1])
        for p, (_c, e) in sorted(ents.items()):
            q = e.path.split('/')
            if len(q) == 4 and q[0].lower() == 'characters' and q[1].lower() in base and q[3].lower().endswith('_attire.mdl') and size_of(e) > 0:
                rows.append({'key': q[1] + '|' + q[2], 'name': pretty(q[2]), 'group': pretty(q[1])})
        return {'ok': True, 'items': rows}
    props = props_of(ents)
    if a.cmd == 'list':
        def shown(k):
            return pretty(re.sub(r'\.mdl$', '', k.split('/')[-1], flags=re.I))
        rows, seen = [], {}
        for k in sorted(props, key=lambda k: (shown(k).lower(), k)):
            seen[shown(k)] = seen.get(shown(k), 0) + 1
            rows.append({'key': k, 'name': shown(k)})
        for r in rows:   # (two of the same name: their numbers tell them apart)
            if seen[r['name']] > 1:
                r['name'] += ' (%s)' % (re.match(r'\d*', r['key']).group(0) or r['key'])
        return {'ok': True, 'items': rows}
    by_name = {}
    for p in ents:
        if p.endswith(('.tex', '.dds', '.png', '.tga')):
            by_name.setdefault(p.rsplit('/', 1)[-1][:-4], p)
    if a.cmd == 'all':
        good, bad, (i, n) = 0, [], map(int, a.part.split('/'))
        for k in sorted(props)[i - 1::n]:
            try:
                r = prop(ents, by_name, k, props[k], a.out and os.path.join(a.out, re.sub(r'\W+', '_', k)), a.max_texture)
                good += 1
                print('%s|%d|%s|%s' % (k, r['triangles'], 'x'.join(map(str, r['size'])), ','.join(r['missing'])), file=sys.stderr)
            except Exception as ex:
                bad.append('%s: %s: %s' % (k, type(ex).__name__, ex))
        return {'ok': True, 'read': good, 'bad': bad}
    if a.what == 'movies':
        hit = ents.get((a.item or '').lower())
        if not hit:
            raise Bad('There is no movie called %s here.' % a.item)
        progress(40, 'Reading %s' % os.path.basename(a.item))
        os.makedirs(a.out, exist_ok=True)
        f = os.path.join(a.out, os.path.basename(a.item))
        data = hit[0].read(hit[1])
        if data[:3] != b'KB2':
            raise Bad('this movie is not a Bink 2 file')
        with open(f, 'wb') as h:
            h.write(data)
        return {'ok': True, 'kind': 'movie', 'file': f}
    key = os.path.basename(a.src) if lone else a.item
    if key not in props:
        raise Bad('There is no prop called %s here.' % key)
    progress(40, 'Reading %s' % pretty(key))
    r = prop(ents, by_name, key, props[key], a.out, a.max_texture)
    r.update(ok=True, kind='model', name=pretty(re.sub(r'\.mdl$', '', key.split('/')[-1], flags=re.I)))
    return r


if __name__ == '__main__':
    try:
        print(json.dumps(main(sys.argv[1:])))
    except (Bad, OSError, ValueError, RuntimeError, struct.error, ImportError, LookupError) as ex:
        print(json.dumps({'ok': False, 'error': str(ex) if isinstance(ex, Bad) else "it can't be read (%s: %s)" % (type(ex).__name__, ex)}))
        sys.exit(2)
