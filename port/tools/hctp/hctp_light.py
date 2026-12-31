"""HCTP's room lighting, baked: what CSkinModel::DrawStageModel and its VU program do to every stage vertex.

    colour = min(1, v * (m0 * sum(max(0, N . Lk) * Ck) + m1 * A))        pixel = texture * colour * 2

v = the vertex colour (0..1), m0 / m1 = the sub mesh's two material colours (+0x00, +0x10; m1 = 1 - m0 / 2 in the
rooms), Lk / Ck / A = the stage's three lights and ambient: M.PAC MOT GAME 7, ids 15000 + 10 * stage + 4..7 (0..3
light the men; 14000 + .. are the same for GamePart != 1, 1 being the match; CStage::__ct SetStageLight, CMotionLight::Action -> g_GameLight +0x80, SetBGLight before every draw).
A key: u8, s16 x3 rotation (65536 = 360 deg; L = Rz Ry Rx (-1, 0, 0)), u16 x3 colour / 4096. The normals of the rooms
point into the surface (a floor's is +y, down), L the way the light travels. No specular, no fog, no filter.

The rooms' lights never move, so they are baked into the vertex colours, and 2011 only has to multiply: its yDefault is
texture * v * (fill + sum(max(0, N . L) * C)) + specular, so light set 100 (what every model without l(..) takes) gets a
flat fill of 2 and black lights (flat_bank), and the specular level 0. HCTP_LIGHT=0: as before (vertex colours raw under
2011's own set 100, a grey 0.82 and three lights of 0.13)."""
import math
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # (its own folder: the embeddable Python doesn't add it)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mot'))

GAIN = 2.0
SET = 100


def on():
    return os.environ.get('HCTP_LIGHT', '1') != '0'


def lights_of(stage, first=4):
    """stage folder (.../_unpacked/bg/stg_00NN) -> ([(L, C)] x3, A), or None (no light bank in the extract).
    first: 4 = the room's own lights, 0 = the men's"""
    stage = os.path.normpath(stage)
    room = int(os.path.basename(stage)[-2:])
    p = os.path.join(os.path.dirname(os.path.dirname(stage)), 'm', 'MOT_GAME', '00007.bin')
    if not 30 <= room <= 36 or not os.path.exists(p):   # (the first SvR's rooms use the same code)
        return None
    return lights_in(open(p, 'rb').read(), room, first)


def lights_in(bank, room, first=4):
    """lights_of from the bank's bytes (MOT GAME 7)"""
    import hbank
    _, ents, data = hbank.read(bank)
    by = {(e[0] >> 16) & 0x3FFF: e for e in ents if not e[0] & 0xFFFF}
    out = []
    for c in range(first, first + 4):
        e = by.get(15000 + 10 * room + c) or by[15000 + c]   # (as SetStageLight: stage 0's without one)
        _, rec = next(hbank.frames(data, e[1]))
        rx, ry, rz = (v * 2 * math.pi / 65536 for v in struct.unpack_from('<3h', rec, 1))
        col = np.array(struct.unpack_from('<3H', rec, 7)) / 4096.0
        v = np.array([-math.cos(ry), 0.0, math.sin(ry)])     # (Rx leaves -x alone)
        v = np.array([v[0] * math.cos(rz), v[0] * math.sin(rz), v[2]])
        out.append((v, col))
    return out[:3], out[3][1]


def men_line(stage):
    """hctp.txt's light on the men in this room: 'light <room> <ambient> <3 x direction, colour>' (the core's
    character light), the directions in 2011's axes (the room turned half round: x and z the other way); or None"""
    g = lights_of(stage, 0)
    if g is None:
        return None
    v = list(g[1])
    for L, C in g[0]:
        v += [-L[0], L[1], -L[2], *C]
    return 'light %d ' % int(os.path.basename(os.path.normpath(stage))[-2:]) + ' '.join('%.4f' % (x + 0.0) for x in v)


# What changes a room's light in play. HCTP writes the new colours over all eight of its lights (0-3 the men's, 4-7 the
# room's; 3 and 7 are the ambients):
#   311 the generator  all at 0.15 for 160 updates, then back at once (CChangeLightColor 0x226560)
#   435 the TV         only the ambients, light motion 3200, till the TV's act ends (EventStart__9gmTVClash 0x2f1930)
#   540 a taxi blows up  the six lights to full white and back, 15600-15607 (ChainExplosion__8GmCarRun 0x1a6dd0)
SHOWS = {31: 311, 32: 435, 33: 540}


def _colours_of(M):
    return np.array([c[:3] for m in M.meshes for s in m['subs'] for p in s['strips'] for _, _, c in p]).reshape(-1, 3)


def show_lines(stage):
    """hctp.txt's light changes of this room: 'show <room> <object> <update> <room r g b> <ambient r g b> <3 x light r g b>',
    straight lines between them, after the last one the room's own light again. The men's colours are HCTP's own (the
    directions stay). The room's: its light is baked into the vertex colours, so one factor for all of it, the one
    that comes nearest to HCTP's formula over all of the room's vertices"""
    room = int(os.path.basename(os.path.normpath(stage))[-2:])
    if room not in SHOWS:
        return []
    import hbank
    import hctp_fake56
    import hctp_layers
    import yobj
    men, own, keys = lights_of(stage, 0), lights_of(stage), hctp_layers.Keys(stage)
    models = [hctp_layers.expand(yobj.read(open('%s/%05d.yobj' % (stage, h), 'rb').read()), False)[0]
              for hids, fl in hctp_fake56.room_table(stage).values() if 'a' not in fl.split() and 'l(' not in fl for h in hids]
    rest = np.concatenate([_colours_of(bake(M, own)) for M in models])

    def row(update, m, r):   # (m, r: ([3 light colours], ambient) of the men and of the room)
        lit = np.concatenate([_colours_of(bake(M, ([(d, np.asarray(c)) for (d, _), c in zip(own[0], r[0])], np.asarray(r[1]))))
                              for M in models])
        f = (lit * rest).sum(0) / (rest * rest).sum(0)
        return 'show %d %d %d ' % (room, SHOWS[room], update) + ' '.join(
            '%.4f' % x for x in [*f, *m[1], *[x for c in m[0] for x in c]])

    mc, rc = [c for _, c in men[0]], [c for _, c in own[0]]
    if room == 31:
        dark = ([[0.15] * 3] * 3, [0.15] * 3)
        return [row(t, dark, dark) for t in (0, 160)]
    if room == 32:
        k, _ = keys.read(3200)
        amb = [np.array(struct.unpack_from('<3H', r, 7)) / 4096 for _, r in k]
        _, ents, _ = hbank.read(open(stage + '/50102.bin', 'rb').read())
        end = 2 * next(e[2] for e in ents if e[0] >> 16 & 0x7FFF == 80 and not e[0] & 0xFFFF)
        at = [2 * t for t in keys.reached(k)]
        out = [(t, a) for t, a in zip(at, amb) if t < end]
        return [row(t, (mc, a), (rc, a)) for t, a in out + [(end, out[-1][1])]]
    out = []
    for frame in (0, 7, 21):
        c = []
        for i in range(8):
            k, total = keys.read(15600 + i)
            at = np.minimum(keys.reached(k), 21)
            v = [np.array(struct.unpack_from('<3H', r, 7)) / 4096 for _, r in k]
            c.append([np.interp(frame, at, [x[j] for x in v]) for j in range(3)])
        out.append(row(2 * frame, (c[:3], c[3]), (c[4:7], c[7])))
    return out


def seen(L, n=64):
    """the mean of max(0, N.L) over the faces turned to the camera, each by the area it shows, for a light given in
    the camera's space as the men's are (CLight::Update 0x1C4A80 turns each by the transposed world_view before every
    man and weapon is drawn: they turn with the camera). The camera looks along +z; N points into the surface, so a
    face square to it has N = +z. 2/3 for a light straight from the camera, 0 for one straight at it"""
    t, p = np.meshgrid((np.arange(n) + 0.5) * (math.pi / 2) / n, (np.arange(4 * n) + 0.5) * (2 * math.pi) / (4 * n))
    N = np.stack([np.sin(t) * np.cos(p), np.sin(t) * np.sin(p), np.cos(t)], -1)
    w = np.sin(t) * np.cos(t)
    return float((np.clip(N @ np.asarray(L, float), 0, None) * w).sum() / w.sum())


def bake(M, lights, ry=0.0, soft=False):
    """yobj.Model -> a copy with its strips' colours lit; ry: the turn the model is placed at (props). soft: for what is
    carried about (weapons): 1/4 + N.L/4 for max(0, N.L) - the same light on average all round, no black side.
    soft='seen': seen(L) + N.L/4 - on average what HCTP shows on the faces turned to the camera (the men's lights are
    given in the camera's space)"""
    import copy
    if lights is None:
        return M
    L, A = lights
    c, s = math.cos(ry), math.sin(ry)
    R = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])   # (row vectors, as hctp_props.rot_y)
    out = copy.copy(M)
    out.meshes = []
    for m in M.meshes:
        N = np.asarray(m['nrm'], float)[:, :3] @ R
        sun = sum(((seen(v) if soft == 'seen' else 0.25) + 0.25 * N @ v if soft else np.clip(N @ v, 0, None))[:, None] * col
                  for v, col in L)
        subs = []
        for sub in m['subs']:
            m0, m1 = (np.array(struct.unpack_from('<3f', sub['mat'], o)) for o in (0, 16))
            f = sun * m0 + A * m1
            strips = []
            for st in sub['strips']:
                n = []
                for vi, stq, col in st:
                    k = f[min(vi & 0xFFFF, len(f) - 1)]
                    n.append((vi, stq, tuple(min(1.0, col[j] * k[j]) for j in range(3)) + (col[3],)))
                strips.append(n)
            subs.append(dict(sub, strips=strips))
        out.meshes.append(dict(m, subs=subs))
    return out


def matte(params):
    """a mesh's parameters without specular"""
    return [(n, t, struct.pack('>f', 0.0) + v[4:]) if n == 'g_fSpecularLev' else (n, t, v) for n, t, v in params]


def matte_template(J):
    J.meshes[0].params = matte(J.meshes[0].params)


def _colours(b, sid=None):
    """[(set, element, position of the 3 x u16 colour)] of every frame of entry 30000's light tracks (element 0 / 1 =
    the sky / ground fill, 10-13 = the lights). A track is YMKs frames: a byte < 0x60 waits, 0x60 + n is an n byte
    record (0x60 itself: u16 n), an event first when its byte has bit 7. A light's record: u8 count, s16 x3 turn,
    3 x f32 place, u16 x3 colour / 4096."""
    n = struct.unpack_from('<I', b, 0x110)[0]
    base, out = 0x114 + 16 * n, []
    for i in range(n):
        y, _, s, off, frames, _ = struct.unpack_from('<BBHIII', b, 0x114 + 16 * i)
        if sid is not None and s != sid:
            continue
        p, nf = base + off, 0
        while nf < frames and p < len(b):
            c = b[p]
            if c < 0x60:
                p, nf = p + 1, nf + c
                continue
            size, h = (struct.unpack_from('<H', b, p + 1)[0], 3) if c == 0x60 else (c - 0x60, 1)
            q, end = p + h, p + h + size
            if size and b[q] & 0x80:
                q += 1 + (b[q] & 0x7F)
            if end - q == 25:
                out.append((s, y, q + 19))
            p, nf = end, nf + 1
    return out


def colours(b, sid=SET):
    """{element: [(r, g, b) of each frame]} of a light set"""
    out = {}
    for _, y, p in _colours(b, sid):
        out.setdefault(y, []).append(tuple(v / 4096 for v in struct.unpack_from('<3H', b, p)))
    return out


def flat_bank(b, gain=GAIN, sid=SET):
    """entry 30000 (2011's light sets) with set `sid` a flat fill of `gain` and no lights; the size stays"""
    b = bytearray(b)
    mine = [(y, p) for _, y, p in _colours(b, sid) if y <= 1 or 10 <= y <= 13]
    if {p for _, p in mine} & {p for s, _, p in _colours(b) if s != sid}:
        raise SystemExit('light set %d shares a track' % sid)
    if not {0, 1} <= {y for y, _ in mine}:
        raise SystemExit('no light set %d' % sid)
    for y, p in mine:
        struct.pack_into('<3H', b, p, *[round(gain * 4096) if y <= 1 else 0] * 3)
    got = colours(b, sid)
    assert all(c == (gain,) * 3 for y in (0, 1) for c in got[y]) and not any(any(c) for y in got if y >= 10 for c in got[y])
    return bytes(b)


if __name__ == '__main__':
    for st in sys.argv[1:]:
        L, A = lights_of(st)
        print(os.path.basename(os.path.normpath(st)), 'ambient', A.round(2).tolist())
        for v, col in L:
            print('   light', v.round(2).tolist(), col.round(2).tolist())
