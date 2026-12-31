"""HCTP (PS2) YOBJ -> SvR2011 JBOY (static, world space, one node).

Every HCTP submesh (one texture) becomes one JBOY mesh made from a template
mesh (bg78 park_floor01 mesh 0: yDefault, vertex format 1 = vertex colours),
with its texDiffuse slot pointing at the submesh's texture. HCTP strips (one per
GIF packet, with per-corner uv + colour) are welded on (index, uv, colour) and
joined into one strip with degenerates, each source strip starting on an even
position so its winding is kept. Same units and axes as 2011 (y down).
"""
import copy
import struct
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # (its own folder: the embeddable Python doesn't add it)
import jboy  # noqa: E402

import yobj  # noqa: E402


def sphere_of(P):
    P = np.asarray(P, np.float64)
    lo, hi = P.min(0), P.max(0)
    c = (lo + hi) / 2
    return (float(c[0]), float(c[1]), float(c[2]), float(np.sqrt(((P - c) ** 2).sum(1)).max()) + 0.01)


def argb(c, tone=1.0, alpha=1.0):
    r, g, b, a = (max(0, min(255, int(round(x * 255 * (tone if i < 3 else alpha))))) for i, x in enumerate(c))
    return (a << 24) | (r << 16) | (g << 8) | b


def turn(r):
    """a node's own turn (x, y, z radians) as jboy.py's fields. In the file it stands at +32, +36, +40 - +28 is 0 in every stock
    node (1103 of gm.pac checked) -, while jboy's 'r' is +28..+36 and 'u40' the word after it. Until 23 Dec the three stood
    4 bytes early: of all the props that showed only on the drum cans 1339 (their root is turned 90 degrees about x)"""
    return dict(r=(0.0, float(r[0]), float(r[1])), u40=struct.unpack('>I', struct.pack('>f', float(r[2])))[0])


def bones_in_order(J, wheels=True):
    """A model made with keep_nodes: its bone nodes sorted by bone number. Object motions drive them by that number
    (root, bone01, bone02 ...) and 2011 by node position: the first SvR's limo lists bone01, bone04 .. bone11, bone02,
    bone03, so its wheels' track turned its doors. HCTP's props too: room 32's wall pieces list bone09 before bone01
    (1318) and bone10 before bone09 (1289), the TV stand bone12 before bone08 - their fall drove the wrong pieces.
    (Corrected 22 Dec: 2011 goes by the bones' names, see parents_first. What the sort itself cured is open; it is kept.)
    wheels: the limo's wheel rule below (the first SvR's cars only)."""
    def rank(i):
        n = J.nodes[i]['name']
        if n[:4] == 'bone' and n[4:].isdigit():
            return (1, int(n[4:]))
        return (0, i) if i == 0 or n == 'root' else (2, i)  # (the model's own node and root first; dummies last)
    order = sorted(range(len(J.nodes)), key=rank)
    new = {old: k for k, old in enumerate(order)}
    nodes = []
    for old in order:
        n = dict(J.nodes[old])
        p = n['u48'][0]
        n['u48'] = (new.get(p, p),) + tuple(n['u48'][1:])
        nodes.append(n)
    J.nodes = nodes
    # (the limo's wheels, bones straight under the root: their 35 degree roll swings them off round the car's origin
    # in 2011, for reasons not found - on a round wheel the roll hardly shows, so they stay on the root)
    if not wheels:
        for s in J.meshes:
            s.palette = [new[v] for v in s.palette]
        return
    root = next((k for k, n in enumerate(nodes) if n['name'] == 'root'), None)
    moves = {k for k, n in enumerate(nodes) if n['name'][:4] == 'bone' and n['u48'][0] == root and n['name'] != 'bone01'}
    for s in J.meshes:
        s.palette = [root if new[v] in moves else new[v] for v in s.palette]


def convert(M, tmpl_model, name=None, tone=1.0, xform=None, tex_rename=None, max_verts=0xFFFF, merge=True,
            keep_nodes=False, double_sided=False, alpha=1.0, both_below=0.0, keep_mat=False):
    """M: yobj.Model (world space). tmpl_model: jboy.Model whose meshes[0] and
    node are the template. xform(P) -> P for positions (normals rotate with
    xform's linear part if given as (R, t)). double_sided: True, or f(texture name) -> bool: those meshes
    drawn from both sides (render flags +0x88 without 0x2, back-face cull - the PS2 drew everything
    both sides: single-sided fences, signs and props vanished from behind). alpha: vertex alpha scale (an
    additive PS2 layer drawn plain translucent: a faint one). both_below: in a culled mesh, each strip
    smaller than this across gets a reverse-wound copy (the PS2 drew both sides: room 30's flight cases,
    wound inward, vanished; walls stay one-sided, so a camera outside a room still sees in). keep_mat: each
    mesh keeps its source material's two colours as .mat_key (the lights' weight, the ambient's: 3 floats each)
    and meshes of different materials are not joined (hctp_weapons, for a weapon lit by the game). Returns
    jboy.Model."""
    tm = tmpl_model.meshes[0]
    out = copy.copy(tmpl_model)
    out.name = (name or M.name)[:15]
    out.textures = []
    out.meshes = []
    tex_rename = tex_rename or {}
    for mesh in M.meshes:
        P = mesh['pos']
        N = mesh['nrm']
        VN = mesh.get('node')
        if xform is not None:
            R, t = xform
            P = P @ R + t
            N = N @ R
        for sub in mesh['subs']:
            tname = M.textures[sub['tex']] if sub['tex'] < len(M.textures) else None
            culled = not (double_sided is True or (callable(double_sided) and double_sided(tname)))
            verts, uvs, key, vnodes = [], [], {}, []
            strip = []
            for st in sub['strips']:
                if len(st) < 3:
                    continue
                ids = []
                for vi, stq, c in st:
                    vi &= 0xFFFF
                    q = stq[2] or 1.0
                    uv = (stq[0] / q, stq[1] / q)
                    col = argb(c, tone, alpha * sub.get('alpha', 1.0))
                    k = (vi, round(uv[0], 5), round(uv[1], 5), col)
                    if keep_nodes and VN is not None and vi < len(VN):
                        vnodes_key = int(VN[vi])
                    else:
                        vnodes_key = 0
                    if k not in key:
                        key[k] = len(verts)
                        p, n = P[vi], N[vi]
                        verts.append((float(p[0]), float(p[1]), float(p[2]), float(n[0]), float(n[1]), float(n[2]), col))
                        uvs.append(uv)
                        vnodes.append(vnodes_key)
                    ids.append(key[k])
                if strip:
                    strip += [strip[-1], ids[0]]
                    if len(strip) % 2:
                        strip.append(ids[0])
                strip += ids
                if culled and both_below > 0:
                    Q = P[[v[0] & 0xFFFF for v in st]]
                    if float((Q.max(0) - Q.min(0)).max()) < both_below:
                        # (the same strip again, one place further on: every triangle turned over - on copies of
                        # its vertices with the normals turned too, or the back is lit as the front's inside)
                        back = []
                        for i in ids:
                            v = verts[i]
                            back.append(len(verts))
                            verts.append(v[:3] + (-v[3], -v[4], -v[5]) + v[6:])
                            uvs.append(uvs[i])
                            vnodes.append(vnodes[i])
                        strip += [strip[-1], back[0]]
                        if len(strip) % 2 == 0:
                            strip.append(back[0])
                        strip += back
            if not strip:
                continue
            if len(verts) > max_verts:
                raise SystemExit(f'{M.name}: {len(verts)} vertices in one mesh')
            s = copy.copy(tm)
            s.verts = verts
            s.uvs = uvs
            if keep_nodes:
                pal = sorted(set(vnodes))
                if len(pal) > 20:
                    raise SystemExit(f'{M.name}: {len(pal)} nodes in one mesh')
                s.palette = pal
                s.weights = [[((pal.index(v), 0, 0, 0), 1.0) for v in vnodes]]
            else:
                s.weights = [[(tm.weights[0][0][0], 1.0)] * len(verts)]
            s.strips = [(6, strip)]
            s.u04 = 1
            if tname is not None:
                tname = tex_rename.get(tname, tname)
                if tname not in out.textures:
                    out.textures.append(tname)
                slot = out.textures.index(tname)
            else:
                slot = -1
            s.params = [(n, t, struct.pack('>i', slot) + v[4:]) if n == 'texDiffuse' else (n, t, v)
                        for n, t, v in tm.params]
            if any(sub.get('scroll', (0, 0))):
                import hctp_layers
                hctp_layers.scroll_shader(s, sub['scroll'])
            s.sphere = sphere_of([v[:3] for v in verts])
            s.raw = s.raw[:0xA4] + struct.pack('>4f', *s.sphere) + s.raw[0xB4:]
            if keep_mat:
                s.mat_key = struct.unpack_from('<3f', sub['mat'], 0) + struct.unpack_from('<3f', sub['mat'], 16)
            if double_sided is True or (callable(double_sided) and double_sided(tname)):
                fl = struct.unpack_from('>I', s.raw, 0x88)[0] & ~0x2
                s.raw = s.raw[:0x88] + struct.pack('>I', fl) + s.raw[0x8C:]
            out.meshes.append(s)
    if not out.meshes:
        return None
    if merge:
        out.meshes = merge_by_texture(out.meshes)
    if keep_nodes and len(M.nodes) > 1:
        out.nodes = []
        for i, n in enumerate(M.nodes):
            out.nodes.append(dict(name=n['name'][:15], t=tuple(n['t']), **turn(n['r']), parent=0,
                                  u48=((n['parent'] & 0xFFFFFFFF), 0, 0, 0), sphere=tuple(n['sphere'])))
        out.nodes[0]['sphere'] = sphere_of([v[:3] for s in out.meshes for v in s.verts])
        return out
    node = dict(tmpl_model.nodes[0])
    node['name'] = out.name
    node['sphere'] = sphere_of([v[:3] for s in out.meshes for v in s.verts])
    out.nodes = [node]
    return out


def parents_first(J):
    """Every node after its parent, as all 681 stock models of gm / bgEtc / bg78 have them: 2011 multiplies the nodes
    out in list order (sub_826E5450), so a child before its parent takes the parent's place of an update ago - the
    motorbike's front wheel (bone01, on bone05) wasn't drawn. Object tracks are not touched by this: 2011 finds
    track bone k by the name 'bone%02d' (sub_823C1310, table 0x82012F70), not by its place in the list."""
    order, wait = [], list(range(len(J.nodes)))
    while wait:
        k = next(k for k in wait if J.nodes[k]['u48'][0] >= len(J.nodes) or J.nodes[k]['u48'][0] in order)
        order.append(k)
        wait.remove(k)
    new = {old: k for k, old in enumerate(order)}
    nodes = []
    for old in order:
        n = dict(J.nodes[old])
        n['u48'] = (new.get(n['u48'][0], n['u48'][0]),) + tuple(n['u48'][1:])
        nodes.append(n)
    J.nodes = nodes
    for s in J.meshes:
        s.palette = [new[v] for v in s.palette]


def drop_model_node(J):
    """HCTP object tracks number their bones from root: the door leaf 3040's track (15902 y1) turns bone 1 by 25 deg,
    which shuts bone01's leaf (modelled ajar) - track bone k is the yobj's node k + 1, the model's own node 0 has no
    track. 2011 drives node k by track bone k, so the model node goes when 'root' follows it; parents and palettes
    shift by one (a part on the model node goes to root)."""
    if len(J.nodes) < 2 or J.nodes[1]['name'] != 'root':
        return J
    J.nodes = [dict(n) for n in J.nodes[1:]]
    for n in J.nodes:
        p = n['u48'][0]
        n['u48'] = ((p - 1) if 0 < p < 0x80000000 else (0xFFFFFFFF if p == 0 else p),) + tuple(n['u48'][1:])
    for s in J.meshes:
        s.palette = [max(0, v - 1) for v in s.palette]
    return J


def palette_from_1(J):
    """The last step of a prop: 2011's palette entry p is node p - 1 (0 is none). Its own gm.pac objects: 80 meshes
    with one entry lie in node p - 1's sphere, none in node p's only (Trophy: palette [8] = node 7, bone07).
    convert() and the steps above count nodes from 0. Left so (until 22 Dec) every part followed its neighbour:
    the parking door's left leaf stood ajar on root and its right leaf swung round the left one's hinge, room 32's
    door never opened, the training-room door's side panel swung in place of its leaf (re_effects.md, "Bone palettes").
    A one-node model has the template's [1]."""
    for s in J.meshes:
        s.palette = [p + 1 for p in s.palette] if len(J.nodes) > 1 else [1 if p == 0 else p for p in s.palette]
    return J


def no_node0(J):
    """(The first SvR's rooms only, as they were tested: palettes counted from 0 there - see palette_from_1.)
    One node: [1]; more: 0 -> the node named as the model, else node 1."""
    if len(J.nodes) <= 1:
        for s in J.meshes:
            if 0 in s.palette:
                s.palette = [1 if p == 0 else p for p in s.palette]
        return J
    alt = next((k for k, n in enumerate(J.nodes) if k and n['name'] == J.name), 1)
    for s in J.meshes:
        if 0 in s.palette:
            s.palette = [alt if p == 0 else p for p in s.palette]
    return J


def template(bg78_d):
    """bg78 entries dict -> jboy.Model of park_floor01 (id 0)."""
    return jboy.read(bg78_d[0])


def _slot(s):
    return [struct.unpack('>i', v[:4])[0] for n, t, v in s.params if n == 'texDiffuse'][0]


def merge_by_texture(meshes, max_verts=0xFFFF):
    """Meshes with the same texture slot (and scroll) joined into one (strips joined with
    degenerates, each source strip on an even position)."""
    out, by = [], {}
    for s in meshes:
        k = (_slot(s), s.shader, getattr(s, 'mat_key', None)) + tuple(v for n, _, v in s.params if n.startswith('g_fScroll'))
        m = by.get(k)
        pal = sorted(set(m.palette) | set(s.palette)) if m is not None else []
        if m is not None and len(m.verts) + len(s.verts) <= max_verts and len(pal) <= 20:
            base = len(m.verts)
            remap = lambda ws, p: [((pal.index(p[b[0]]) if b[0] < len(p) else b[0], 0, 0, 0), w) for b, w in ws]
            m.weights = [remap(m.weights[0], m.palette) + remap(s.weights[0], s.palette)]
            m.palette = pal
            m.verts = m.verts + s.verts
            m.uvs = m.uvs + s.uvs
            a = list(m.strips[0][1])
            b = [i + base for i in s.strips[0][1]]
            a += [a[-1], b[0]]
            if len(a) % 2:
                a.append(b[0])
            m.strips = [(6, a + b)]
            m.sphere = sphere_of([v[:3] for v in m.verts])
            m.raw = m.raw[:0xA4] + struct.pack('>4f', *m.sphere) + m.raw[0xB4:]
            continue
        s = copy.copy(s)
        by[k] = s
        out.append(s)
    return out
