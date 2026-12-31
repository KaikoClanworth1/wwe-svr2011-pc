"""Create A Superstar clothing from a stock part reshaped: a mod folder for Mods/CawParts (docs/CAW_PARTS.md).

  python caw_cloth.py export --game-pac <pac dir> --out <folder> [--category 22] [--template 0] [--body <caw_body.txt>]
                       [--keys <json>]
        -> shape.obj (the part to reshape), colour_<id>.png (its colour textures), cloth.json (what was written),
           cloth_model.json (shape.obj's meshes with the superstar skeleton and weights, for an FBX writer; with
           --body - <game>/Mods/.convert/caw_body.txt, which the maker's own game writes while the template is worn
           in CREATE A SUPERSTAR and the BODY sliders are moved to their ends - each mesh also as it lies on those
           bodies: "shapes", for shape keys to look at (taller, shorter, bigger, smaller). --keys gives the bones'
           moves ready made: {"keys": [{"name", "bones": {body-shape bone: 3x4}}]}. cloth.json says what came of it)
  python caw_cloth.py make --game-pac <pac dir> --out <mod folder> --id <id> [--name <text>] [--category 22] [--template 0]
                     [--obj <reshaped shape.obj> | --model <json>] [--png <file>] [--png-<id> <file>] [--genders m|f|mf] [--thumb <png>]
                     [--made-with <text>]

A clothing part bends with the body: every vertex has weights on the shared skeleton's bones, and some parts (jackets,
singlets, trousers) nodes of their own. This tool keeps all of that as the stock part has it (the template: a record of
the category's MENU list) and changes only where the vertices are, and the textures. So a part made here bends as its
template does.

One part is several models: the "cuts" the game picks between by what else is worn (a T-shirt has ten or five: whole,
without sleeves, shorter hems...), each as a model on the superstar skeleton with the textures of the finished
superstar (20xx), a model on the body-shape skeleton with the part's own textures (21xx) and a list tying the two
(22xx); both have the same places. `export` writes the cuts that are shapes of their own (for a T-shirt one: the whole
shirt) from the 21xx model, whose UVs are the PNGs' (shape.mtl says which, for the look in Blender), one OBJ object
per mesh, named c<cut>_m<mesh>. Reshape them in Blender - MOVE vertices only: the count and order of each object's vertices
stay (import and export the OBJ with the objects kept apart; sculpt, proportional editing and lattices are fine). `make` reads how far each vertex was moved and moves every model of the part the
same way: a vertex at the place of an exported one gets its move, any other the moves of the four exported vertices
nearest to it (the hems of the shorter cuts). Normals are turned as the surface turned.

A shape with vertices added or deleted (or --model, a JSON {"meshes": [{"name", "positions", "normals", "uvs",
"triangles"}]} in the game's axes - y down, the front towards -z - and UVs, as the Mod Maker's FBX reader gives) is built
anew instead: each object, named c<cut>_m<mesh> after the exported mesh whose texture and kind it has, becomes that mesh;
every vertex takes its weights on both skeletons from the three stock vertices nearest to it; its place on the finished
superstar's texture sheet follows from its UVs; the shorter cuts are the shape without the triangles whose nearest
stock vertices those cuts leave out, moved as those cuts move the stock shape (tucked-in hems). A cut that is a shape of its own and not the biggest (the skin under shorts) stays
stock. Not played yet.

The OBJ is in Blender's axes (y up, the front towards +z), in the game's size (10 cm a unit). The PNGs replace the
colour textures (--png: the first; --png-1003 and so on: the others, by the number in export's file names), each made
the template's size and 256 colours. Nothing of the game goes in the mod but what a part must have, read from the
maker's own disc at make time.

Exit 0 done, 2 bad input, 3 failed. stdout: one line of JSON.
"""
import json
import math
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import jboy  # noqa: E402
import svrfmt  # noqa: E402
import caw_part as C  # noqa: E402
from svr11_build import stripify  # noqa: E402

# (categories whose records have models that bend. By what the lists hold: 11 and 21 women's tops, 22 men's tops,
# 24 jackets and coats (both), 25 one-pieces (both), 31 men's legwear (shorts to long trousers), 32 women's legwear
# (skirts, shorts, trousers))
CLOTH = {11, 21, 22, 24, 25, 31, 32}
SAME = 1e-3    # two vertices this near are one place
# (which colour texture a texture name of the shaping model is: by the sizes and the order they come in - not played.
# Only shape.mtl, the look in Blender, goes by it)
PICTURE = {'u_body': 1000, 'l_arm': 1003, 'r_arm': 1004, 'bottoms': 1016, 'jacket': 1019}
OWN = 0.50     # a cut with more than this share of its vertices away from the cuts already taken is a shape of its own


def models(mdl):
    """a part's model entries -> {cut: (editor key, in-game key)} and the unpacked bytes by key"""
    raw = {k: C.unpack(v) for k, v in mdl.items()}
    cuts = {}
    for k in sorted(raw):
        if 2000 <= k < 2100 and raw[k][:4] == b'JBOY' and raw.get(k + 100, b'')[:4] == b'JBOY':
            cuts[k % 100] = (k, k + 100)
    if not cuts:
        raise ValueError('that record has no editor and in-game model pair')
    return cuts, raw


def points(m):
    return np.array([v[:3] for s in m.meshes for v in s.verts], dtype=np.float64)


def away(p, ref):
    """for each of p: the distance to the nearest of ref"""
    out = np.empty(len(p))
    for i in range(0, len(p), 512):
        out[i:i + 512] = np.sqrt(((p[i:i + 512, None, :] - ref[None, :, :]) ** 2).sum(2)).min(1)
    return out


def own_cuts(cuts, raw):
    """the cuts to hand out: the one with most vertices, then any that is mostly not at its places"""
    pts = {c: points(jboy.read(raw[k[1]])) for c, k in cuts.items()}
    order = sorted(pts, key=lambda c: (-len(pts[c]), c))
    take, ref = [order[0]], pts[order[0]]
    for c in order[1:]:
        if (away(pts[c], ref) > SAME).mean() > OWN:
            take.append(c)
            ref = np.concatenate([ref, pts[c]])
    return sorted(take)


def texture_of(model, mesh):
    """the name of the texture a mesh of the shaping model is drawn with (u_body, l_arm, r_arm, bottoms, jacket...)"""
    for name, typ, val in mesh.params:
        if name == 'texDiffuse' and typ == 0x0f:
            i = struct.unpack('>i', val[:4])[0]
            return model.textures[i] if 0 <= i < len(model.textures) else ''
    return ''


def ref_cut(cuts, raw, colours):
    """the cut the others are made from: the biggest one drawn with a colour texture of the part's own (trousers: the
    cloth, not the bigger skin under it); the biggest of all where none is"""
    def size(c):
        return (len(points(jboy.read(raw[cuts[c][1]]))), -c)
    def cloth(c):
        g = jboy.read(raw[cuts[c][1]])
        return any(PICTURE.get(texture_of(g, m)) in colours for m in g.meshes)
    return max([c for c in cuts if cloth(c)] or cuts, key=size)


def exported(cuts, raw, colours):
    """the cuts shape.obj holds: the shapes of their own, and the reference cut in any case"""
    return sorted(set(own_cuts(cuts, raw)) | {ref_cut(cuts, raw, colours)})


def tga_png(t, path):
    from PIL import Image
    w, h = struct.unpack_from('<HH', t, 12)
    idl, cl = t[0], struct.unpack_from('<H', t, 5)[0]
    pal = t[18 + idl:18 + idl + cl * 4]
    rows = t[18 + idl + cl * 4:18 + idl + cl * 4 + w * h]
    px = bytearray()
    for i in rows:
        px += bytes((pal[i * 4 + 2], pal[i * 4 + 1], pal[i * 4], pal[i * 4 + 3]))
    im = Image.frombytes('RGBA', (w, h), bytes(px))
    if not t[17] & 0x20:
        im = im.transpose(Image.FLIP_TOP_BOTTOM)
    im.save(path)


def skeleton(pac, gender, entry=2001):
    """the superstar skeleton a part's 20xx models are weighted to: the node table of the first face of that gender
    (category 04, entry 2001; entry 2101 is the body-shape skeleton of the 21xx models) -> [dict(name, parent, t, r)] (r: radians x, y, z; a child is parent * Rz Ry Rx, then t)"""
    for r in range(200):
        try:
            rec = C.menu_record(pac, 4, r)
        except ValueError:
            break
        if rec[23] != gender or struct.unpack_from('<H', rec, 12)[0] == 0xffff:
            continue
        mdl, _ = C.part_entries(pac, 4, rec)
        if entry in mdl:
            # (jboy keeps a node's words as they lie: the rotation is the three floats from +32)
            return [dict(name=n['name'], parent=n['parent'], t=list(n['t']),
                         r=[n['r'][1], n['r'][2], struct.unpack('>f', struct.pack('>I', n['u40']))[0]])
                    for n in jboy.read(C.unpack(mdl[entry])).nodes]
    return []


def posed(positions, bones, weights, mats):
    """vertices with a slider end's bone moves: sum of weight * (the bone's 3x4, in the model's space, rest = identity)
    * [x, y, z, 1]; a bone without a matrix stays"""
    eye = np.array([[1.0, 0, 0, 0], [0, 1.0, 0, 0], [0, 0, 1.0, 0]])
    B = [np.array(mats[b], dtype=float) if b in mats else eye for b in bones]
    return [[round(float(c), 6) for c in sum(w * (B[k] @ np.array(list(p) + [1.0])) for k, w in ws)]
            for p, ws in zip(positions, weights)]


BODY_NAMES = {'tall': 'taller', 'short': 'shorter', 'wide': 'bigger', 'narrow': 'smaller'}
PULL = 1e-3


def list_hash(rows):
    """the game's name for a list in caw_body.txt (port/src/caw_body.cpp): FNV-1a over each row's mesh and vertex"""
    h = 1469598103934665603
    for mesh, vertex in rows:
        for w in (mesh, vertex):
            h = ((h ^ (w & 0xffffffff)) * 1099511628211) & 0xffffffffffffffff
    return h


def list_rows(lst):
    """a 22xx list -> [(mesh, vertex)] a drawn vertex ((-1, -1): none)"""
    n = struct.unpack_from('>I', lst, 4)[0]
    out = []
    for i in range(n):
        mesh, _, vertex = struct.unpack_from('>iII', lst, 16 + 16 * i)
        out.append((-1, -1) if mesh < 0 else (mesh, vertex))
    return out


def read_body(path):
    """caw_body.txt, written by the maker's own game -> {list hash: {shape name: [(x, y, z)] a row}}"""
    out, cur, shape = {}, None, None
    with open(path, encoding='utf-8', errors='replace') as f:
        head = f.readline().split()
        if head[:1] != ['caw_body']:
            raise ValueError('%s is not a caw_body.txt' % path)
        for line in f:
            w = line.split()
            if not w:
                continue
            if w[0] == 'list':
                cur, shape = out.setdefault(int(w[1], 16), {}), None
            elif w[0] == 'shape':
                shape = cur.setdefault(w[1], [])
            elif w[0] == 'end':
                cur = shape = None
            elif shape is not None and len(w) == 3:
                shape.append((float(w[0]), float(w[1]), float(w[2])))
    return {h: {k: v for k, v in shapes.items() if len(v) == len(next(iter(shapes.values())))} for h, shapes in out.items() if shapes}


def body_keys(pac, gender, path, found):
    """the slider ends as moves of the body-shape bones, from the bodies the game noted for the part's own lists
    (found: [(shaping model, list bytes)]): a vertex of the shaping model lies at sum(weight * M_bone * [place, 1]), so
    with the stock places, the weights and the noted places each M (3x4, the model's space, rest = identity) is a
    least-squares answer, pulled gently to "no move" where a bone has few vertices -> (keys, what was found)"""
    body = read_body(path)
    shape = skeleton(pac, gender, 2101)
    rest, wts, moved = [], [], {}
    for g, lst in found:
        rows = list_rows(lst)
        shapes = body.get(list_hash(rows))
        if not shapes:
            continue
        vw = [C.vertex_weights(m) for m in g.meshes]
        seen = set()
        for i, (mesh, vertex) in enumerate(rows):
            if mesh < 0 or (mesh, vertex) in seen or mesh >= len(g.meshes) or vertex >= len(g.meshes[mesh].verts):
                continue
            seen.add((mesh, vertex))
            rest.append(g.meshes[mesh].verts[vertex][:3])
            wts.append(vw[mesh][vertex])
            for name, at in shapes.items():
                if len(at) == len(rows):
                    moved.setdefault(name, {})[len(rest) - 1] = at[i]
    if not rest:
        return [], 'no body of this part in %s' % os.path.basename(path)
    bones = sorted({b for w in wts for b, _ in w})
    col = {b: i for i, b in enumerate(bones)}
    keys, said = [], []
    for name in ('tall', 'short', 'wide', 'narrow'):
        at = moved.get(name, {})
        if len(at) < 16:
            continue
        idx = sorted(at)
        A = np.zeros((len(idx), len(bones) * 4))
        q = np.array([at[i] for i in idx])
        for r, i in enumerate(idx):
            for b, w in wts[i]:
                A[r, col[b] * 4:col[b] * 4 + 4] = [w * rest[i][0], w * rest[i][1], w * rest[i][2], w]
        far = float(np.abs(q - np.array([rest[i] for i in idx])).max())
        if far < 1e-3:
            continue          # (the stock body: no slider was moved that way)
        n = len(bones) * 4
        M = np.zeros((3, n))
        for a in range(3):
            x0 = np.zeros(n)
            x0[a::4] = 1.0
            M[a] = np.linalg.lstsq(np.vstack([A, PULL * np.eye(n)]), np.concatenate([q[:, a], PULL * x0]), rcond=None)[0]
        miss = float(np.abs(A @ M.T - q).max())
        keys.append(dict(name=BODY_NAMES[name], bones={
            (shape[b - 1]['name'] if 0 < b <= len(shape) else 'root'): [[round(float(v), 6) for v in M[a, col[b] * 4:col[b] * 4 + 4]]
                                                                      for a in range(3)] for b in bones}))
        said.append('%s: %d vertices, moved up to %.3f, fit within %.4f' % (BODY_NAMES[name], len(idx), far, miss))
    return keys, '; '.join(said) or 'the bodies noted are the stock one: no slider was moved'


def model_json(pac, gender, pairs, keys=None):
    """the exported cuts for an FBX writer (pairs: [(cut, 20xx model, 21xx model)]; the meshes and names of shape.obj):
    the shaping model's meshes (their UVs are the PNGs') with the weights of the 20xx model's vertices at the same
    places, on the superstar skeleton. The game's axes (y down, the front towards -z)"""
    nodes = skeleton(pac, gender)
    shape = skeleton(pac, gender, 2101)
    meshes = []
    for ref, e, g in pairs:
        ep = points(e)
        ew = [w for s in e.meshes for w in C.vertex_weights(s)]
        for i, s in enumerate(g.meshes):
            p = np.array([v[:3] for v in s.verts])
            at = nearest(p, ep, 1)[0][:, 0]
            bones = sorted({b for k in at for b, _ in ew[k]})
            slot = {b: n for n, b in enumerate(bones)}
            gw = C.vertex_weights(s)
            gbones = sorted({b for w in gw for b, _ in w})
            gslot = {b: n for n, b in enumerate(gbones)}
            meshes.append(dict(name='c%02d_m%d' % (ref, i), texture=texture_of(g, s),
                               positions=[list(v[:3]) for v in s.verts], normals=[list(v[3:6]) for v in s.verts],
                               uvs=[list(u) for u in s.uvs],
                               triangles=[list(t) for _, idx in s.strips for t in jboy.strip_to_tris(idx)],
                               bones=[nodes[b - 1]['name'] if 0 < b <= len(nodes) else 'root' for b in bones],
                               weights=[[[slot[b], w] for b, w in ew[k]] for k in at],
                               shape_bones=[shape[b - 1]['name'] if 0 < b <= len(shape) else 'root' for b in gbones],
                               shape_weights=[[[gslot[b], w] for b, w in k] for k in gw]))
            # a mesh's shapes: the same vertices on another body (a slider end), one FBX blend shape each
            meshes[-1]['shapes'] = [dict(name=k['name'], positions=posed(meshes[-1]['positions'], meshes[-1]['shape_bones'],
                                                                        meshes[-1]['shape_weights'], k['bones']))
                                    for k in keys or []]
    # version 2: shape_nodes and a mesh's shape_bones / shape_weights are the body-shape skeleton and the 21xx model's
    # own weights (what the editor's body sliders move); keys: the slider ends ([{name, bones: {name: 3x4}}], from
    # --keys, a file read from the maker's own game; empty without one) and each mesh's shapes posed with them
    return dict(version=2, space='SvR 2011: 10 cm a unit, -Y up, -Z front; UVs with v down', nodes=nodes,
                shape_nodes=shape, meshes=meshes, keys=keys or [])


def cmd_export(a):
    cat, tpl = int(a.get('--category', 22)), int(a.get('--template', 0))
    if cat not in CLOTH:
        raise ValueError('category %d: clothing is %s' % (cat, sorted(CLOTH)))
    pac = a['--game-pac']
    rec = C.menu_record(pac, cat, tpl)
    mdl, tx = C.part_entries(pac, cat, rec)
    cuts, raw = models(mdl)
    colours = [k for k in sorted(tx) if 1000 <= k < 1100]
    ref = ref_cut(cuts, raw, colours)
    take = exported(cuts, raw, colours)
    os.makedirs(a['--out'], exist_ok=True)
    objects, base, used = [], 0, set()
    with open(os.path.join(a['--out'], 'shape.obj'), 'w', newline='\n') as f:
        f.write('# caw_cloth.py: category %d, template %d. Move vertices only; keep the objects apart.\nmtllib shape.mtl\n' % (cat, tpl))
        for c in take:
            shaping = jboy.read(raw[cuts[c][1]])
            for i, s in enumerate(shaping.meshes):
                name = 'c%02d_m%d' % (c, i)
                tex = texture_of(shaping, s)
                used.add(tex)
                f.write('o %s\nusemtl %s\n' % (name, tex or 'none'))
                for v in s.verts:
                    f.write('v %.6f %.6f %.6f\n' % (v[0], -v[1], -v[2]))
                for u, v in s.uvs:
                    f.write('vt %.6f %.6f\n' % (u, 1.0 - v))
                for v in s.verts:
                    f.write('vn %.6f %.6f %.6f\n' % (v[3], -v[4], -v[5]))
                f.write('s 1\n')
                for _, idx in s.strips:
                    for t in jboy.strip_to_tris(idx):
                        f.write('f %s\n' % ' '.join('%d/%d/%d' % ((base + k + 1,) * 3) for k in t))
                objects.append(dict(name=name, vertices=len(s.verts), texture=tex))
                base += len(s.verts)
    for k in colours:
        tga_png(C.unpack(tx[k]), os.path.join(a['--out'], 'colour_%d.png' % k))
    with open(os.path.join(a['--out'], 'shape.mtl'), 'w', newline='\n') as f:
        for tex in sorted(t for t in used if t):
            f.write('newmtl %s\n' % tex)
            if PICTURE.get(tex) in colours:
                f.write('map_Kd colour_%d.png\n' % PICTURE[tex])
        f.write('newmtl none\n')
    with open(os.path.join(a['--out'], 'cloth_model.json'), 'w', newline='\n') as f:
        keys, body = None, None
        if a.get('--keys'):
            with open(a['--keys']) as k:
                keys = json.load(k)['keys']
        elif a.get('--body'):
            if os.path.isfile(a['--body']):
                keys, body = body_keys(pac, rec[23], a['--body'], [(jboy.read(raw[cuts[c][1]]), raw[cuts[c][0] + 200])
                                                                   for c in sorted(cuts) if cuts[c][0] + 200 in raw])
            else:
                body = 'no %s: no shape keys' % os.path.basename(a['--body'])
        json.dump(model_json(pac, rec[23], [(c, jboy.read(raw[cuts[c][0]]), jboy.read(raw[cuts[c][1]])) for c in take], keys), f)
    info = dict(category=cat, template=tpl, cuts=sorted(cuts), exported_cuts=take, objects=objects, colour_textures=colours,
                colour_slots=rec[20], gender=rec[23], model='cloth_model.json', reference_cut=ref,
                shape_keys=[k['name'] for k in keys or []], shape_keys_note=body)
    with open(os.path.join(a['--out'], 'cloth.json'), 'w', newline='\n') as f:
        json.dump(info, f, indent=1)
    return dict(ok=True, out=a['--out'], **info)


def read_objects(path):
    """-> {object name: its v lines, in order} (Blender writes each object's vertices after its o line)"""
    out, cur = {}, None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            if line.startswith('o '):
                cur = out.setdefault(line[2:].strip(), [])
            elif line.startswith('v ') and cur is not None:
                w = line.split()
                cur.append((float(w[1]), -float(w[2]), -float(w[3])))   # (back to the game's axes)
    return out


def same_count(path, cuts, raw, take):
    """is the OBJ the exported one with its vertices only moved (each object's count as the template's)?"""
    objs = read_objects(path)
    for c in take:
        for i, s in enumerate(jboy.read(raw[cuts[c][1]]).meshes):
            name = 'c%02d_m%d' % (c, i)
            got = [v for k, v in objs.items() if k == name or k.startswith(name + '.') or k.startswith(name + '_')]
            if not got or len(got[0]) != len(s.verts):
                return False
    return True


def moves_of(path, cuts, raw, take):
    """the reshaped OBJ against the template -> (places, moves): for each exported vertex where it was and how far it went"""
    objs = read_objects(path)
    # (Blender may write "c02_m0" as "c02_m0.001" or "c02_m0_c02_m0": the name's start is the key)
    places, moves = [], []
    for c in take:
        for i, s in enumerate(jboy.read(raw[cuts[c][1]]).meshes):
            name = 'c%02d_m%d' % (c, i)
            got = [v for k, v in objs.items() if k == name or k.startswith(name + '.') or k.startswith(name + '_')]
            if not got:
                raise ValueError('the OBJ has no object %s (keep the objects apart and their names)' % name)
            new = got[0]
            if len(new) != len(s.verts):
                raise ValueError('object %s has %d vertices, the template %d: move vertices only, do not add or delete any'
                                 % (name, len(new), len(s.verts)))
            old = np.array([v[:3] for v in s.verts], dtype=np.float64)
            places.append(old)
            moves.append(np.array(new, dtype=np.float64) - old)
    places, moves = np.concatenate(places), np.concatenate(moves)
    moves[np.abs(moves) < 2e-6] = 0.0     # (the OBJ's six decimals)
    return places, moves


def carry(p, places, moves):
    """the moves of the vertices p: the mean of the exported vertices at the same place, else of the four nearest, each
    by 1 / distance squared"""
    out = np.zeros_like(p)
    for i in range(0, len(p), 256):
        d = np.sqrt(((p[i:i + 256, None, :] - places[None, :, :]) ** 2).sum(2))
        for j in range(len(d)):
            at = d[j] < SAME
            if at.any():
                out[i + j] = moves[at].mean(0)
            else:
                near = np.argsort(d[j])[:4]
                w = 1.0 / d[j][near] ** 2
                out[i + j] = (moves[near] * w[:, None]).sum(0) / w.sum()
    return out


def surface_normals(m, pts):
    """per vertex, the area-weighted normal of the triangles around its place (vertices at one place share it)"""
    key = {}
    place = np.array([key.setdefault(tuple(np.round(p / SAME).astype(np.int64)), len(key)) for p in points(m)])
    acc = np.zeros((len(key), 3))
    base = 0
    for s in m.meshes:
        for _, idx in s.strips:
            for a, b, c in jboy.strip_to_tris(idx):
                n = np.cross(pts[base + b] - pts[base + a], pts[base + c] - pts[base + a])
                for k in (a, b, c):
                    acc[place[base + k]] += n
        base += len(s.verts)
    length = np.linalg.norm(acc, axis=1)
    length[length == 0] = 1.0
    return (acc / length[:, None])[place]


def turned(n, a, b):
    """n turned by the smallest turn that takes the unit vector a to b"""
    v, c = np.cross(a, b), float(np.dot(a, b))
    s2 = float(np.dot(v, v))
    if s2 < 1e-12:
        return n
    k = (1.0 - c) / s2
    return n * c + np.cross(v, n) + v * (np.dot(v, n) * k)


def reshape(b, places, moves):
    """a model with its vertices moved -> (bytes, how many moved, the farthest move); stock bytes when none did"""
    m = jboy.read(b)
    old = points(m)
    d = carry(old, places, moves)
    far = np.linalg.norm(d, axis=1)
    if not (far > 0).any():
        return b, 0, 0.0
    new = old + d
    n0, n1 = surface_normals(m, old), surface_normals(m, new)
    base = 0
    for s in m.meshes:
        verts = []
        for i, v in enumerate(s.verts):
            n = turned(np.array(v[3:6]), n0[base + i], n1[base + i])
            ln = float(np.linalg.norm(n)) or 1.0
            verts.append(tuple(float(x) for x in new[base + i]) + tuple(float(x) / ln for x in n) + (v[6],))
        c = np.array(s.sphere[:3])
        r = float(np.linalg.norm(new[base:base + len(s.verts)] - c, axis=1).max())
        s.verts = verts
        s.sphere = tuple(s.sphere[:3]) + (max(r, s.sphere[3]),)
        base += len(s.verts)
    return jboy.write(m), int((far > 0).sum()), float(far.max())


# ---- a shape with vertices of its own (any count): weights and sheets from the stock part's nearest points

FAR = 1.5      # a cut's vertex is the reference cut's vertex with the same UV if it is no farther off than this
SHEETS = [((1.0, 0.0), (1.0, 0.0)), ((0.5, 0.5), (0.5, 0.0)), ((0.25, 0.25), (0.5, 0.5)), ((0.25, 0.0), (0.5, 0.5)),
          ((0.5, 0.5), (0.5, 0.5)), ((0.5, 0.0), (0.5, 0.0)), ((0.5, 0.0), (0.5, 0.5))]   # ((u scale, + ), (v scale, + ))


def read_shape_obj(path):
    """an OBJ whole -> [dict(name, positions, normals, uvs, triangles)] in the game's axes and UVs (v down)"""
    pos, uv, nor, objs, cur = [], [], [], [], None
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            w = line.split()
            if not w:
                continue
            if w[0] == 'o':
                cur = dict(name=line[2:].strip(), key={}, positions=[], normals=[], uvs=[], triangles=[])
                objs.append(cur)
            elif w[0] == 'v':
                pos.append((float(w[1]), -float(w[2]), -float(w[3])))
            elif w[0] == 'vt':
                uv.append((float(w[1]), 1.0 - float(w[2])))
            elif w[0] == 'vn':
                nor.append((float(w[1]), -float(w[2]), -float(w[3])))
            elif w[0] == 'f' and cur is not None:
                face = []
                for t in w[1:]:
                    q = (t.split('/') + ['', ''])[:3]
                    k = tuple(int(x) - 1 if x and int(x) > 0 else (len(l) + int(x) if x else -1)
                              for x, l in zip(q, (pos, uv, nor)))
                    if k not in cur['key']:
                        cur['key'][k] = len(cur['positions'])
                        cur['positions'].append(pos[k[0]])
                        cur['uvs'].append(uv[k[1]] if k[1] >= 0 else (0.0, 0.0))
                        cur['normals'].append(nor[k[2]] if k[2] >= 0 else None)
                    face.append(cur['key'][k])
                for i in range(1, len(face) - 1):
                    cur['triangles'].append((face[0], face[i], face[i + 1]))
    return [o for o in objs if o['triangles']]


def with_normals(o):
    """normals where the file gave none: the area-weighted normal of the triangles at the place"""
    if all(n is not None for n in o['normals']):
        return
    p = np.array(o['positions'])
    key = {}
    place = [key.setdefault(tuple(np.round(q / SAME).astype(np.int64)), len(key)) for q in p]
    acc = np.zeros((len(key), 3))
    for a, b, c in o['triangles']:
        n = np.cross(p[b] - p[a], p[c] - p[a])
        for k in (a, b, c):
            acc[place[k]] += n
    for i, n in enumerate(o['normals']):
        if n is None:
            v = acc[place[i]]
            o['normals'][i] = tuple(v / (np.linalg.norm(v) or 1.0))


def nearest(p, ref, k):
    """for each of p: the indices and distances of its k nearest of ref"""
    k = min(k, len(ref))
    idx, dist = np.empty((len(p), k), dtype=np.int64), np.empty((len(p), k))
    for i in range(0, len(p), 256):
        d = np.sqrt(((p[i:i + 256, None, :] - ref[None, :, :]) ** 2).sum(2))
        o = np.argsort(d, axis=1)[:, :k]
        idx[i:i + 256], dist[i:i + 256] = o, np.take_along_axis(d, o, 1)
    return idx, dist


def mesh_key(model, mesh):
    return texture_of(model, mesh), mesh.vfmt


def cut_of(r21, x21):
    """what a shorter cut does to the reference cut, vertex by vertex: (is it in the cut, how far the cut moves it). A
    reference vertex is in the cut when the cut has a vertex of the same texture and kind with its UV (tucked-in hems
    move, UVs stay), or at its place, or with nearly its UV (the sleeves' differ by a hair). Where a cut has a mesh of
    its own for a tucked-in hem, the reference's there is left out: that cut ends a little higher than the stock one"""
    rp, n = points(r21), sum(len(s.verts) for s in r21.meshes)
    inside, move = np.zeros(n, bool), np.zeros((n, 3))
    xs = {}
    for s in x21.meshes:
        xs.setdefault(mesh_key(x21, s), []).append((np.array([v[:3] for v in s.verts]), np.array(s.uvs)))
    base = 0
    for s in r21.meshes:
        for xp, xu in xs.get(mesh_key(r21, s), []):
            for i, u in enumerate(s.uvs):
                if inside[base + i]:
                    continue
                d = np.linalg.norm(xp - rp[base + i], axis=1)
                du = np.abs(xu - u).max(1)
                du[d >= FAR] = 9.0
                k = int(np.argmin(np.where(du < 1e-3, d, 9e9)))
                if du[k] >= 1e-3:
                    k = int(np.argmin(d))
                    if d[k] >= SAME:
                        k = int(np.argmin(du))
                        if du[k] >= 1e-2:
                            continue
                inside[base + i], move[base + i] = True, xp[k] - rp[base + i]
        base += len(s.verts)
    move[np.linalg.norm(move, axis=1) < SAME] = 0.0
    return inside, move


def blended(stock, own, near, dist):
    """weights for a new vertex from stock vertices' (near: their indices, dist: how far): the vertex at the place alone,
    else each by 1 / distance squared; the most of them the mesh keeps, made to add up to 1"""
    nw = len(stock.weights)
    if dist[0] < SAME:
        near, dist = near[:1], dist[:1]
    acc = {}
    for i, d in zip(near, dist):
        for bone, w in own[i]:
            acc[bone] = acc.get(bone, 0.0) + w / max(d, SAME) ** 2
    top = sorted(acc.items(), key=lambda x: -x[1])[:nw]
    tot = sum(w for _, w in top) or 1.0
    return [(b, w / tot) for b, w in top]


def fill(mesh, verts, uvs, tris, per):
    """a stock mesh with a shape and weights of ours (per: [(bone of the skeleton, weight)] per vertex)"""
    nw, vc = len(mesh.weights), len(verts)
    slot = {b: i for i, b in enumerate(mesh.palette)}
    flat = []
    for ws in per:
        flat += [((slot[b], 0, 0, 0), w) for b, w in ws] + [((255, 0, 0, 0), 0.0)] * (nw - len(ws))
    mesh.weights = [flat[j * vc:(j + 1) * vc] for j in range(nw)]     # (vertex after vertex; jboy's cut into blocks)
    mesh.verts, mesh.uvs, mesh.vc2 = verts, uvs, vc
    mesh.strips = [(mesh.strips[0][0], stripify(tris))]
    mesh.u04 = 1
    p = np.array([v[:3] for v in verts])
    c = (p.min(0) + p.max(0)) / 2
    mesh.sphere = tuple(float(x) for x in c) + (float(np.linalg.norm(p - c, axis=1).max()),)


def sheet_of(g, gm, e):
    """how a shaping mesh's UVs lie on the finished superstar's sheet: the stock vertices at one place say (the best of the
    known quarters and the plain fit)"""
    gp, gu = np.array([v[:3] for v in gm.verts]), np.array(gm.uvs)
    ep, eu = points(e), np.array([u for s in e.meshes for u in s.uvs])
    pairs = [(i, j) for i in range(len(gp)) for j in np.nonzero(np.abs(ep - gp[i]).max(1) < SAME)[0]]
    if not pairs:
        return SHEETS[0], 0.0
    a, b = gu[[i for i, _ in pairs]], eu[[j for _, j in pairs]]
    best, hits = SHEETS[0], -1
    # (a part's own sheet is not laid out by one rule: the plain fit keeps a new shape inside the stock one's room)
    fit = [np.polyfit(a[:, k], b[:, k], 1) for k in (0, 1)] if len(set(a[:, 0])) > 1 and len(set(a[:, 1])) > 1 else None
    for sh in SHEETS + ([tuple((float(f[0]), float(f[1])) for f in fit)] if fit else []):
        r = np.abs(a * [sh[0][0], sh[1][0]] + [sh[0][1], sh[1][1]] - b).max(1)
        n = len({i for (i, _), ok in zip(pairs, r < 3e-3) if ok})
        if n > hits:
            best, hits = sh, n
    return best, hits / len(gp)


def rebuilt(raw, cuts, ref, x, objs, incut):
    """cut x's two models and its list, made from the maker's objects (named after the reference cut's shaping meshes)"""
    r21 = jboy.read(raw[cuts[ref][1]])
    e, g = jboy.read(raw[cuts[x][0]]), jboy.read(raw[cuts[x][1]])
    lst = raw[cuts[x][0] + 200]
    rp = points(r21)
    keys = [mesh_key(r21, s) for s in r21.meshes]
    # which finished-model mesh each shaping mesh of this cut goes with: where the stock list sends most of its vertices
    emesh = [i for i, s in enumerate(e.meshes) for _ in s.verts]
    votes = {}
    for i in range(struct.unpack_from('>I', lst, 4)[0]):
        gm, _, _ = struct.unpack_from('>3I', lst, 16 + 16 * i)
        votes.setdefault(gm, {}).setdefault(emesh[i], 0)
        votes[gm][emesh[i]] += 1
    goes = {gm: max(v, key=v.get) for gm, v in votes.items()}
    colour = e.meshes[0].verts[0][6]
    taken, new_g, new_e, rows, sheets = set(), [], {i: [[], [], [], []] for i in range(len(e.meshes))}, [], {}
    for gi, gs in enumerate(g.meshes):
        key = mesh_key(g, gs)
        own_g = C.vertex_weights(gs)
        sp = np.array([v[:3] for v in gs.verts])
        verts, uvs, tris, src = [], [], [], []
        if key not in taken and key in keys:
            taken.add(key)
            for o in objs.get(keys.index(key), []):
                p = np.array(o['positions'])
                ok = np.ones(len(p), bool)
                if incut is not None:    # (the cut: without what it leaves out, moved as it moves the stock shape)
                    mi = keys.index(key)
                    lo = sum(len(s.verts) for s in r21.meshes[:mi])
                    near, dist = nearest(p, rp[lo:lo + len(r21.meshes[mi].verts)], 3)
                    inside, move = incut
                    ok = inside[lo + near[:, 0]]
                    w = inside[lo + near] / np.maximum(dist, SAME) ** 2
                    w[dist[:, 0] < SAME, 1:] = 0.0
                    p = p + (move[lo + near] * w[:, :, None]).sum(1) / np.maximum(w.sum(1), 1e-12)[:, None]
                remap = {}
                for t in o['triangles']:
                    if all(ok[k] for k in t):
                        for k in t:
                            if k not in remap:
                                remap[k] = len(verts)
                                verts.append(tuple(float(c) for c in p[k]) + tuple(o['normals'][k]) + (colour,))
                                uvs.append(tuple(o['uvs'][k]))
                        tris.append(tuple(remap[k] for k in t))
        if not tris:   # (the game goes through the meshes it knows: one triangle no one sees)
            a = gs.verts[0]
            verts = [a, (a[0] + 1e-4,) + tuple(a[1:]), (a[0], a[1] + 1e-4) + tuple(a[2:])]
            uvs, tris = [gs.uvs[0]] * 3, [(0, 1, 2)]
        p = np.array([v[:3] for v in verts])
        near, dist = nearest(p, sp, 3)
        ei = goes.get(gi, 0)
        sheet, share = sheet_of(g, gs, e)
        sheets[gi] = (sheet, round(share, 2))
        es = e.meshes[ei]
        own_e = C.vertex_weights(es)
        ep = np.array([v[:3] for v in es.verts])
        near_e, dist_e = nearest(p, ep, 3)
        acc = new_e[ei]
        for i in range(len(verts)):
            rows.append((ei, len(acc[0]), gi, i))
            acc[0].append(verts[i])
            acc[1].append((uvs[i][0] * sheet[0][0] + sheet[0][1], uvs[i][1] * sheet[1][0] + sheet[1][1]))
            acc[3].append(blended(es, own_e, near_e[i], dist_e[i]))
        acc[2] += [tuple(len(acc[0]) - len(verts) + k for k in t) for t in tris]
        fill(gs, verts, uvs, tris, [blended(gs, own_g, near[i], dist[i]) for i in range(len(verts))])
    for ei, es in enumerate(e.meshes):
        v, u, t, w = new_e[ei]
        if not t:
            a = es.verts[0]
            v, u, t = [a, (a[0] + 1e-4,) + tuple(a[1:]), (a[0], a[1] + 1e-4) + tuple(a[2:])], [es.uvs[0]] * 3, [(0, 1, 2)]
            w = [C.vertex_weights(es)[0]] * 3
            # (its list rows: the shaping model's first vertex)
            rows += [(ei, k, 0, 0) for k in range(3)]
        fill(es, v, u, t, w)
    rows.sort()
    out = bytearray(lst[:16])
    struct.pack_into('>II', out, 4, len(rows), len(g.meshes))
    for _, _, gi, i in rows:
        out += struct.pack('>3I', gi, 0, i) + b'\xcc\xcc\xcc\xcc'
    return jboy.write(e), jboy.write(g), bytes(out), sheets


def rebuild_part(raw, cuts, shape, colours):
    """every cut that is the reference cut with parts left out, made from the maker's shape -> ({key: bytes}, notes)"""
    own = own_cuts(cuts, raw)
    ref = ref_cut(cuts, raw, colours)
    r21 = jboy.read(raw[cuts[ref][1]])
    objs = {}
    for o in shape:
        name = o['name']
        hit = [i for i in range(len(r21.meshes)) if name == 'c%02d_m%d' % (ref, i) or name.startswith('c%02d_m%d.' % (ref, i))
               or name.startswith('c%02d_m%d_' % (ref, i))]
        if hit:
            with_normals(o)
            objs.setdefault(hit[0], []).append(o)
    if not objs:
        raise ValueError('no object named c%02d_m<n>: the names say which of the part\'s textures a mesh has' % ref)
    if sum(len(o['positions']) for v in objs.values() for o in v) > 60000:
        raise ValueError('more than 60000 vertices')
    rp = points(r21)
    out, notes = {}, dict(reference=ref, made=[], kept=[])
    for x in sorted(cuts):
        if x != ref and x in own:
            notes['kept'].append(x)      # (a shape of its own - the skin under shorts, say: as stock)
            continue
        incut = None if x == ref else cut_of(r21, jboy.read(raw[cuts[x][1]]))
        e, g, lst, sheets = rebuilt(raw, cuts, ref, x, objs, incut)
        out[cuts[x][0]], out[cuts[x][1]], out[cuts[x][0] + 200] = e, g, lst
        notes['made'].append(x)
        if x == ref:
            notes['sheets'] = {str(k): v for k, v in sheets.items()}
    return out, notes


def cmd_make(a):
    cat, tpl = int(a.get('--category', 22)), int(a.get('--template', 0))
    if cat not in CLOTH:
        raise ValueError('category %d: clothing is %s' % (cat, sorted(CLOTH)))
    pngs = {k: v for k, v in a.items() if k == '--png' or k.startswith('--png-')}
    if '--obj' not in a and '--model' not in a and not pngs:
        raise ValueError('nothing to make: give --obj, --model or --png')
    pac = a['--game-pac']
    rec = C.menu_record(pac, cat, tpl)
    mdl, tx = C.part_entries(pac, cat, rec)
    genders = a.get('--genders', 'm' if rec[23] == 1 else 'f')
    cuts, raw = models(mdl)
    moved, far = 0, 0.0
    colours = [k for k in sorted(tx) if 1000 <= k < 1100]
    take = exported(cuts, raw, colours)
    ent = dict(mdl)
    notes = None
    shape = None
    if '--model' in a:
        with open(a['--model'], encoding='utf-8') as f:
            shape = [dict(name=m['name'], positions=[tuple(p) for p in m['positions']],
                          normals=[tuple(n) for n in m['normals']] if m.get('normals') else [None] * len(m['positions']),
                          uvs=[tuple(u) for u in m['uvs']], triangles=[tuple(t) for t in m['triangles']])
                     for m in json.load(f)['meshes']]
    elif '--obj' in a and not same_count(a['--obj'], cuts, raw, take):
        shape = read_shape_obj(a['--obj'])
    if shape is not None:
        made, notes = rebuild_part(raw, cuts, shape, colours)
        for k, b in made.items():
            ent[k] = C.pack(b)
        moved = sum(len(o['positions']) for o in shape)
    elif '--obj' in a:
        places, moves = moves_of(a['--obj'], cuts, raw, take)
        if not (moves != 0).any():
            raise ValueError('the OBJ is the template as exported: no vertex was moved')
        for c, pair in cuts.items():
            for k in pair:
                b, n, f = reshape(raw[k], places, moves)
                if n:
                    ent[k] = C.pack(b)
                    moved, far = moved + n, max(far, f)
    tex = dict(tx)
    for opt, path in pngs.items():
        k = colours[0] if opt == '--png' else int(opt[6:])
        if k not in colours:
            raise ValueError('%s: the template has the colour textures %s' % (opt, colours))
        tex[k] = C.pack(C.colour_texture(path, C.unpack(tx[k])))
    thumb = C.make_thumb(a['--thumb']) if '--thumb' in a else C.thumb_of(pac, cat, tpl)
    C.write_mod(a['--out'], a['--id'], a.get('--name', a['--id']), cat, genders, rec,
                svrfmt.pach_write(sorted(ent.items())), svrfmt.pach_write(sorted(tex.items())), thumb, a.get('--made-with', ''))
    return dict(ok=True, out=a['--out'], category=cat, template=tpl, genders=genders, cuts=sorted(cuts),
                vertices_moved=moved, farthest=round(far, 4), rebuilt=notes, textures=sorted(int(k[6:]) if k != '--png' else colours[0] for k in pngs))


def main(argv):
    if len(argv) < 2 or argv[1] not in ('make', 'export'):
        print(__doc__, file=sys.stderr)
        return 2
    a, i = {}, 2
    while i < len(argv):
        if i + 1 >= len(argv):
            print(json.dumps(dict(ok=False, error='%s needs a value' % argv[i])))
            return 2
        a[argv[i]] = argv[i + 1]
        i += 2
    need = ('--game-pac', '--out', '--id') if argv[1] == 'make' else ('--game-pac', '--out')
    miss = [k for k in need if k not in a]
    if miss:
        print(json.dumps(dict(ok=False, error='missing ' + ' '.join(miss))))
        return 2
    try:
        print(json.dumps(cmd_make(a) if argv[1] == 'make' else cmd_export(a)))
    except (ValueError, OSError, KeyError, struct.error) as x:
        print(json.dumps(dict(ok=False, error=str(x))))
        return 3 if isinstance(x, (struct.error, KeyError)) else 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
