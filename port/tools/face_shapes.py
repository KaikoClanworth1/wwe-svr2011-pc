"""Shape keys -> 2011's face bones (the Blender Companion, docs/BLENDER_COMPANION.md section 5, way A).

2011 moves a face with bones only (32 under atama). An avatar whose face moves by shape keys has no such bones: its
head is weighted to the head bone and stays still. Here the head's weights are shared out to the game's face bones,
so the game's own face animation moves it:
  - the jaw (d_kuchi and the lower lip's bones): by the avatar's jaw-open shape, fitted as a turn about a hinge;
  - the upper lids (l_mabuta / r_mabuta): by its blink shapes;
  - the fine bones (lips, brows, cheeks, nose): from the template's own head laid over the avatar's.
The method and its functions are the WWE 2K24 converter's (k24_char.py: template_face, jaw_fit, jaw_share,
face_align, face_weights, smooth_rows); nothing is copied, they are called.

model.json: a mesh may carry "shapes": {"jaw_open": [[vertex, dx, dy, dz], ...], "blink_l": [...], "blink_r": [...]}
(2011 space, the mesh's own vertex numbers; the Mod Maker's FBX reader writes them). svr11_build.py calls
apply(spec, model_dir) before it builds. -> a list of notes (one a mesh); the spec's weights are changed in place.
An approximation: a bone moves its vertices rigidly, and the game has expressions, not speech sounds.
"""
import os

import numpy as np

ROLES = ('jaw_open', 'blink_l', 'blink_r')


def _is_face_bone(name):
    """2011's face bones that move skin (not the eyeballs, which an avatar's eye bones map to)"""
    return any(k in name for k in ('kuchi', 'mabuta', 'mayu', 'hoho', 'meziri', 'miken', 'hana'))


def _field(mesh, role, nv):
    f = np.zeros((nv, 3))
    for row in (mesh.get('shapes') or {}).get(role) or []:
        if 0 <= int(row[0]) < nv:
            f[int(row[0])] = row[1:4]
    return f


def _eyes(spec, head, V):
    """the two eyes' places (l, r): the model's eye joints, else the middle of what each blink shape moves"""
    j = spec.get('joints') or {}
    if 'l_eye' in j and 'r_eye' in j:
        return np.array(j['l_eye'], float), np.array(j['r_eye'], float)
    out = []
    for role in ('blink_l', 'blink_r'):
        f = np.linalg.norm(_field(head, role, len(V)), axis=1)
        if (f > 0).sum() < 4:
            return None
        out.append(V[f >= np.percentile(f[f > 0], 50)].mean(0))
    return out[0], out[1]


def apply(spec, model_dir='.', only=None):
    """only: None every part, or a set out of {'jaw', 'lids', 'fine'} (the small proof: jaw and lids)"""
    import k24_char as K
    notes = []
    template = spec.get('template')
    if not template:
        return notes
    tp = template if os.path.isabs(template) else os.path.join(model_dir, template)
    tf = None
    for attire in spec.get('attires') or []:
        meshes = [m for m in attire.get('meshes') or [] if any((m.get('shapes') or {}).get(r) for r in ROLES)]
        # a model with face bones of its own (a jaw, lids, lips that hold weights) keeps them: nothing is changed
        own = sorted({m['bones'][int(bi)] for m in attire.get('meshes') or [] for vw in m['weights'] for bi, w in vw
                      if w > 0.05 and _is_face_bone(m['bones'][int(bi)])})
        if meshes and own:
            notes.append(dict(left_alone='the model has its own face bones', bones=own[:8]))
            continue
        if not meshes:
            continue
        tf = tf or K.template_face(tp)
        # the head: the mesh the jaw-open shape moves most
        def moved(m):
            return float(np.abs(_field(m, 'jaw_open', len(m['positions']))).sum())
        head = max(meshes, key=moved)
        Vh = np.array(head['positions'], float)
        fit = K.jaw_fit(Vh, _field(head, 'jaw_open', len(Vh))) if moved(head) > 0 else None
        eyes = _eyes(spec, head, Vh)
        align = None
        if fit is not None and eyes is not None:
            align = K.face_align(Vh, K.jaw_share(Vh, _field(head, 'jaw_open', len(Vh)), fit), eyes, tf)
        for m in meshes:
            V = np.array(m['positions'], float)
            nv = len(V)
            jaw = K.jaw_share(V, _field(m, 'jaw_open', nv), fit)
            if only is not None and 'jaw' not in only:
                jaw = np.zeros(nv)
            lids = {}
            for bone, role in (('l_mabuta', 'blink_l'), ('r_mabuta', 'blink_r')):
                f = _field(m, role, nv)
                mag = np.linalg.norm(f, axis=1)
                mag[f[:, 1] <= 0] = 0.0      # (2011's lid bone is the UPPER lid, which comes down: y grows downwards)
                lids[bone] = np.clip(mag / np.percentile(mag[mag > 0], 98), 0, 1) if (mag > 0).sum() > 8 else np.zeros(nv)
                edge = lids[bone] > 0.85
                if edge.any():               # (nothing under the lid's own edge: the skin below the eye stays with the head)
                    lids[bone][V[:, 1] > V[edge, 1].max() + 0.01] = 0.0
                if only is not None and 'lids' not in only:
                    lids[bone] = np.zeros(nv)
            fine = align is not None and (only is None or 'fine' in only)
            if fine:
                rows, note = K.face_weights(V, jaw, lids, align, tf)
            else:   # jaw and lids only: the rest of the head stays on the head bone
                rows = []
                for v in range(nv):
                    lid = {b: float(a[v]) for b, a in lids.items() if a[v] > 0.02}
                    j = float(jaw[v])
                    ws = {b: x * (1 - j) for b, x in lid.items()}
                    ws['atama'] = max(0.0, 1.0 - sum(lid.values())) * (1 - j)
                    ws['d_kuchi'] = j
                    t = sum(ws.values()) or 1.0
                    rows.append({b: x / t for b, x in ws.items() if x > 0})
                note = dict(jaw_vertices=int((jaw > 0.5).sum()), lid_vertices={b: int((a > 0.5).sum()) for b, a in lids.items()})
            # seam copies of one point are one vertex for the smoothing
            _, ids = np.unique(np.round(V, 4), axis=0, return_inverse=True)
            tris = [int(x) for t in m['triangles'] for x in t]
            rows = K.smooth_rows(rows, dict(ids=np.asarray(ids).reshape(-1), lods={0: (tris, None)}))
            # the head bone's share of each vertex goes to the face bones by its row
            bones = list(m['bones'])
            bidx = {b: i for i, b in enumerate(bones)}
            new = []
            for v, vw in enumerate(m['weights']):
                ws = {}
                for bi, w in vw:
                    name = bones[int(bi)]
                    for n2, x in (rows[v] if name == 'atama' else {name: 1.0}).items():
                        ws[n2] = ws.get(n2, 0.0) + float(w) * float(x)
                row = []
                for b, w in ws.items():
                    if w < 1e-4:
                        continue
                    if b not in bidx:
                        bidx[b] = len(bones)
                        bones.append(b)
                    row.append([bidx[b], round(w, 5)])
                new.append(row or [[bidx.get('atama', 0), 1.0]])
            m['bones'], m['weights'] = bones, new
            notes.append(dict(mesh=m.get('name', ''), fine_bones=bool(fine), jaw_fit=[round(float(x), 4) for x in fit] if fit else None, **note))
    return notes
