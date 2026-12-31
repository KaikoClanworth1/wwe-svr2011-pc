"""A SYM stage folder (sym_unpack.py) -> the stand-in "bg56" pac hctp/world_stage.py builds into 2011's bg78 (as
hctp/hctp_fake56.py does for HCTP, whose room-number rules must not touch SYM's rooms)."""
import copy
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot'), HERE]
import arena_tool as at  # noqa: E402
import hctp2jboy  # noqa: E402
import hctp_coll  # noqa: E402
import hctp_fake56 as F  # noqa: E402
import hctp_layers  # noqa: E402
import hctp_light  # noqa: E402
import jboy  # noqa: E402
import svr08_stage as s8  # noqa: E402
import svrfmt as f  # noqa: E402
import sym_gimmicks  # noqa: E402
import sym_lines  # noqa: E402
import sym_motion  # noqa: E402
import sym_tables as T  # noqa: E402
import yobj  # noqa: E402
import numpy as np  # noqa: E402

ALPHA_ID = F.ALPHA_ID
LETTERS = 'nsakzwp'     # (the draw letters 2011 knows)
# collision bytes made plain walls: the ring's (apron, ropes). The climb bytes 0xFE, 0xFB, 0xFD, 0xF7, 0xF4 and the wall's 0xED
# mean what HCTP's do and stay ('climbattr 1', re/re_sym_vs_hctp.md 3.2)
PLAIN = {0xF5, 0xF9}


def lights(unpacked, room, first=4):
    """([(direction, colour)] x 3, ambient): M.PAC MOT 'STG ', ids 15000 + 10 stage + 4..7 (0..3 the men's), as HCTP's
    GAME 7 (SetStageLight 0x13efd0)"""
    return hctp_light.lights_in(open(os.path.join(unpacked, 'm', 'STG.bin'), 'rb').read(), room - 100, first)


def moving_light(unpacked, n):
    """light motion n of M.PAC STG -> its colour at each of 2011's updates, a loop. A record of 13 bytes is u8 time, s16 x 3 turn,
    u16 x 3 colour x 4096: the colour is reached time + 1 frames (30 a second) on, evenly (CMotionLight::ObjColor 0x1365a0);
    event 82 01 00 starts it again"""
    _, ents = sym_motion.entries(open(os.path.join(unpacked, 'm', 'STG.bin'), 'rb').read())
    e = next(q for q in ents if q['id'] == n and not q['x'] and not q['y'])
    total, keys = e['frames'], []
    for t, r in sym_motion.E.records_hw(e['data']):
        if t >= total or r[:2] == b'\x82\x01':
            total = min(total, t)
            break
        if len(r) >= 13:
            keys.append((t + r[0], struct.unpack_from('<3H', r, 7)))
    return hctp_layers.twice(hctp_layers.Keys._line([t for t, _ in keys], [c for _, c in keys], max(1, total)) / 4096)


def no_edge_glow(L, A):
    """2011's skin lights a man's edges for every light that shines from behind him towards the camera, by its direction
    alone, black or not (docs/sym_modding/80_effects.md 2). The rooms' camera stands on SYM's -z side; the core keeps the
    strongest light out of that glow. So such a light is made the strongest if it is level with it, else put out, turned
    straight down, a quarter of it in the ambient."""
    L, A = [(list(d), list(c)) for d, c in L], list(A)
    top = max(range(len(L)), key=lambda i: round(sum(L[i][1]), 4))     # (the first of equal ones, as the core)
    for i, (d, c) in enumerate(L):
        if i == top or d[2] > -0.3:
            continue
        if sum(L[top][1]) - sum(c) < 0.01:
            L[i] = (d, [x + 0.0002 for x in L[top][1]])
        else:
            A = [a + x / 4 for a, x in zip(A, c)]
            L[i] = ([0.0, 1.0, 0.0], [0.0, 0.0, 0.0])
    return L, A


def men_line(unpacked, room):
    L, A = no_edge_glow(*lights(unpacked, room, 0))
    v = list(A)
    for d, c in L:
        v += [-d[0], d[1], -d[2], *c]
    return 'light %d ' % room + ' '.join('%.4f' % (x + 0.0) for x in v)


def texbank(stage, extra=()):
    """the room's textures: entries 200 and 201 (22, 34, 38 have two banks), and the banks named in extra"""
    t = {}
    for p in [os.path.join(stage, n) for n in ('00200.bin', '00201.bin')] + list(extra):
        if os.path.exists(p):
            for k, v in yobj.texbank(open(p, 'rb').read()).items():
                if v is not None:
                    t.setdefault(k, v)
    for k in list(t):      # (SYM finds a texture whatever its case: the bystanders name SP3D01, the bank has sp3d01)
        t.setdefault(k.upper(), t[k])
        t.setdefault(k.lower(), t[k])
    return F.TexBank(t)


def plain(recs):
    out = []
    for r in recs:
        w, = struct.unpack('<I', struct.pack('<f', r[23]))
        if w & 0xFF in PLAIN:
            r = r.copy()
            r[23], = struct.unpack('<f', struct.pack('<I', w | 0xFF))
        out.append(r)
    return out


def collision(stage, objs=()):
    """-> (records: the room's with thin walls' second faces, then each placed gimmick's; (first, end) of every gimmick's
    in sym_gimmicks.placed() order, then sym_gimmicks.broken's, then sym_lines.collision's; report)"""
    recs = plain(s8.hmd_read(open(os.path.join(stage, '00999.hmd'), 'rb').read()))
    seeds = [(o['pos'][0], o['pos'][2]) for o in objs]
    room, lists, rep = hctp_coll.fix(recs, [plain(q) for q in sym_gimmicks.collision(stage) + sym_lines.collision(stage)], seeds)
    # (SYM's own faces point the right way. fix() takes the room under a raised floor for ground and turned the edge of 123's
    # platform: men on the track walked into it, V15. Its second faces, after the room's own, stay)
    room = list(recs) + list(room[len(recs):])
    # (the broken cars' apart: they lie inside the whole ones, no triangle may be judged by the other's)
    late = [hctp_coll.fix(recs, [plain(q)], seeds)[1][0] for q in sym_gimmicks.broken(stage).values()]
    n = len(sym_gimmicks.placed(stage))
    lists = list(lists[:n]) + late + list(lists[n:])
    room, spans = list(room), []
    for q in lists:
        spans.append((len(room), len(room) + len(q)))
        room += list(q)
    return room, spans, rep


def front_only(sub):
    """a sub mesh drawn from its front only: bit 2 of its first layer's word at +0x24 (CSkinModel::Draw 0x120D90 culls the
    backs of those; all others are seen from both sides). Lettering on a wall: front only; a gate's walls: both"""
    return bool(struct.unpack_from('<I', sub['mat'], 0x24)[0] & 2)


def solid_pass(M, tb, kinds):
    """a model without s, a or k: SYM's solid pass draws no texel of alpha 80 of 128 or less (TEST 0x5050d: DrawOneModel
    0x148f00, Draw 0x149650). Only for textures that lose much by it (a soft edge stays ours): a lamp's glow keeps its core"""
    out = copy.copy(M)
    out.textures, out.meshes = list(M.textures), []
    for m in M.meshes:
        subs = []
        for s in m['subs']:
            t = M.textures[s['tex']]
            img = tb.get(t)
            if img is not None and kinds.get(t) == 'blend':
                a = img[..., 3]
                if ((a > 8) & (a <= 160)).mean() > 0.4:
                    if not (a > 160).any():
                        continue        # (nothing of it is drawn)
                    new = t[:11] + '_cut'
                    pic = img.copy()
                    pic[..., 3][a <= 160] = 0
                    tb[new], kinds[new] = pic, 'blend'
                    if new not in out.textures:
                        out.textures.append(new)
                    s = dict(s, tex=out.textures.index(new))
            subs.append(s)
        if subs:
            out.meshes.append(dict(m, subs=subs))
    return out


def merged(meshes):
    """hctp2jboy.merge_by_texture, meshes of different sides kept apart; in the order they came"""
    side = lambda s: struct.unpack_from('>I', s.raw, 0x88)[0] & 2  # noqa: E731
    for i, s in enumerate(meshes):
        s.place = i
    return sorted((s for w in (0, 2) for s in hctp2jboy.merge_by_texture([q for q in meshes if side(q) == w])), key=lambda s: s.place)


def convert(M, tmpl, **kw):
    """hctp2jboy.convert with each sub mesh's sides as the disc has them (2011: +0x88 bit 2 = the backs culled)"""
    M = copy.copy(M)
    M.meshes = [dict(m, subs=[s for s in m['subs'] if any(len(q) > 2 for q in s['strips'])]) for m in M.meshes]
    J = hctp2jboy.convert(M, tmpl, merge=False, **kw)
    if J is None:
        return None
    subs = [s for m in M.meshes for s in m['subs']]
    assert len(subs) == len(J.meshes)
    for sub, s in zip(subs, J.meshes):
        fl = struct.unpack_from('>I', s.raw, 0x88)[0]
        s.raw = s.raw[:0x88] + struct.pack('>I', fl | 2 if front_only(sub) else fl & ~2) + s.raw[0x8C:]
    J.meshes = merged(J.meshes)
    return J


def additive(M, tmpl):
    """as hctp_fake56.additive_jboy"""
    J = convert(M, tmpl)
    for s in J.meshes:
        # (no shine: 2011 adds it whatever the texture shows, a solid white patch: HCTP's 0bca46f8, seen in its room 30)
        s.params = [(n, t, bytes(4) if n == 'g_fSpecularLev' else F.AR_SAK_A.get(n, v)) for n, t, v in s.params]
    return J


def build(unpacked, room, p78, out, upscale=None, log=print):
    """-> (collision triangles, their spans, the numbers of the models with letter w: hidden in play, shown by a gate's moving camera)"""
    stage = os.path.join(unpacked, 'bg', 'stg_%04d' % room)
    d78 = {i: s8.unpack(b) for i, b in s8.stage(p78)[4]}
    tmpl = hctp2jboy.template(d78)
    light = lights(unpacked, room)
    hctp_light.matte_template(tmpl)
    tb = texbank(stage)
    kinds = {n: F.alpha_kind(img, n) for n, img in tb.items()}
    flags, motion = T.model_flags(stage)
    groups, sets, alpha, left = {}, {}, {False: [], True: []}, []     # (alpha: apart for letter w, the shared model is always drawn)
    for i in sorted(int(n[:5]) for n in os.listdir(stage) if n.endswith('.yobj') and int(n[:5]) < 100):
        fl = flags.get(i, {'n'})
        # ('e' only in scenes; an additive layer whose place moves: its motion is not converted, and still it would be a
        # solid square - hctp_modding/10_rooms.md 2.2)
        lamp = [int(x) for x in re.findall(r'l\((\d+)\)', ' '.join(motion.get(i, [])))] if 'a' in fl else []
        if 'e' in fl or ('a' in fl and len(motion.get(i, [])) > len(lamp)):
            left.append('%d(%s)' % (i, ' '.join(sorted(fl) + motion.get(i, []))))
            continue
        M = yobj.read(open(os.path.join(stage, '%05d.yobj' % i), 'rb').read())
        for Mi in [M] + [F.copy_of(M, k) for k in 'ry' if k in fl]:
            if lamp:           # (the light motion is its ambient, 2011's own way: hctp_layers.py; the room's three lights stay,
                #                in a still copy. The number is the room's own: a world holds several rooms)
                n = (room - 100) * 100 + lamp[0] % 100
                sets[n] = moving_light(unpacked, lamp[0]) * hctp_light.GAIN
                still = ' '.join(k for k in LETTERS if k in fl | {'z'})
                for lit, key in ((([(np.zeros(3), np.zeros(3))], np.ones(3)), still + ' l(%d)' % n), ((light[0], np.zeros(3)), still)):
                    G = hctp_layers.glow(hctp_light.bake(Mi, lit), tb, kinds)
                    if max((max(c[:3]) for m in G.meshes for s in m['subs'] for p in s['strips'] for _, _, c in p), default=0) > 0.02:
                        groups.setdefault(key, []).append(additive(G, tmpl))
                continue
            Mi = hctp_light.bake(Mi, light)
            if 'a' in fl:      # (added to the picture, no depth: docs/sym_modding/80_effects.md 3)
                G = hctp_layers.glow(Mi, tb, kinds)
                if G.meshes:
                    groups.setdefault(' '.join(k for k in LETTERS if k in fl | {'z'}), []).append(additive(G, tmpl))
                continue
            if not fl & {'s', 'k'}:
                Mi = solid_pass(Mi, tb, kinds)
            op, al = (Mi, None) if 's' in fl else F.split_alpha(Mi, kinds)
            if op.meshes:
                J = convert(op, tmpl)
                # (p: men's shadows fall on it, 2011's own letter, SYM's text has none; every room's floor is solid: 80_effects.md 4.7)
                key = ' '.join(k for k in LETTERS if k in (fl if fl & {'s', 'k'} else fl | {'n', 'p'}))
                if J:
                    groups.setdefault(key, []).append(J)
            if al is not None and al.meshes:
                alpha['w' in fl].append(convert(al, tmpl))
    models, letters = {}, {}

    def put(key, J, fid=None):
        while J is not None:
            if fid is None:
                fid = next((i for i in F.FREE_IDS if i not in models), None)
                if fid is None:
                    raise SystemExit('room %d: no model number left' % room)
            rest = None
            if len(J.meshes) > F.MAX_MESHES:
                rest = copy.copy(J)
                rest.meshes, J.meshes = J.meshes[F.MAX_MESHES:], J.meshes[:F.MAX_MESHES]
                rest.nodes = [dict(n) for n in J.nodes]
            J.nodes[0]['sphere'] = hctp2jboy.sphere_of([v[:3] for s in J.meshes for v in s.verts])
            models[fid], letters[fid] = J, key
            J, fid = rest, None
    # 2011 most likely draws the models by their numbers, and a see-through one hides what comes later behind it (80_effects.md 3). The Corridor's floor is
    # see-through: it comes before the layers that lie on it (16: a shadow under each bystander, 0.4 over it), as in SYM. Before, each of those
    # was a hole in the floor (NB51)
    over = [k for k in groups if room == 120 and set(k.split()) & {'s', 'a'}]

    def put_groups(keys):
        for key in keys:
            parts = groups[key]
            J = F.merge_jboy(parts, parts[0].name) if len(parts) > 1 else parts[0]
            if 's' not in key and 'k' not in key:      # (blended layers keep their order)
                J.meshes = merged(J.meshes)
            put(key, J)

    put_groups([k for k in groups if k not in over])
    # (the Corridor's floor is see-through, the room mirrored below it: without p its men have no shadow. 2011 has p on such models too, bg01's 206)
    for w, name, key in ((False, 'sym_alpha', 'n s p' if room == 120 else 'n s'), (True, 'sym_alpha_w', 'n s w')):
        parts = [a for a in alpha[w] if a]
        if parts:
            put(key, F.merge_jboy(parts, name), None if w or over else ALPHA_ID)
    put_groups(over)
    used = sorted({t for m in models.values() for t in m.textures})
    F.UPSCALE = upscale or (4 if len(used) <= 75 else 2)
    bundle = at.tex_bundle_write([(t + '.dds', F.dds(tb[t], kinds.get(t) or F.alpha_kind(tb[t], t))) for t in used])
    recs, spans, rep = collision(stage, T.objects(stage))
    text = ('\r\n'.join('%d %s' % (i, letters[i]) for i in sorted(letters)) + '\r\n//' + '-' * 120 + '\r\n').encode()
    entries = [(i, f.bpe_pack(jboy.write(m))) for i, m in sorted(models.items())]
    if sets:
        entries += [(hctp_layers.EXTRA, f.bpe_pack(hctp_layers.pack_extra(sets, {})))]
    entries += [(200, f.bpe_pack(bundle)), (996, f.bpe_pack(s8.hmd_write(recs))), (50001, f.bpe_pack(text))]
    open(out, 'wb').write(f.epac_write(open(p78, 'rb').read()[:0x800], [(b'STG ', [(b'0056', f.pach_write(entries))])]))
    for i, m in sorted(models.items()):
        log('model %2d %-14s meshes %3d vertices %6d textures %3d letters %s' % (
            i, m.name, len(m.meshes), sum(len(s.verts) for s in m.meshes), len(m.textures), letters[i]))
    log('left out: %s' % (', '.join(left) or 'none'))
    log('textures %d, bundle %d bytes; collision %d triangles' % (len(used), len(bundle), len(recs)))
    for r in rep:
        log('  ' + r)
    return recs, spans, sorted(i for i, k in letters.items() if 'w' in k.split())
