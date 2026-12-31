#!/usr/bin/env python3
"""WWE 2K24 animations: .anims banks ("MINA" -> TBUF v2 -> ANIM v11) and skeletons (skel_*.jsfb).

Own reader, worked out from the game's files (23 Dec 2026). What each part rests on is in
port/docs/K24_FORMATS.md. In short:

bank   "MINA", u32 count, count x u32 block size, count x u64 clip id, count x u16, pad to 8,
       then the blocks.
block  "TBUF", u32 2, u32 size of the ANIM part, u32 (3)  +  "ANIM", u32 11, ...
ANIM   +0x20 u32 id, u16 tracks, u16 frames; +0x34 track records:
         u32 CRC-32C of the bone's name in lower case, u8, u8 has position, u16 record size,
         then per channel (rotation, then position): i32 offset from this field, u32, u16 keys,
         u8 segments, u8 rate level << 4
channel  one 32-byte header per segment: i32 offset of the bits from this header, u16 keys,
         u16 widths, 3 x f32 step, 3 x f32 lowest value.  widths 0 and offset 0 = one fixed value
         (4 x f32 at +16: rotation w x y z; position: one unused, then x y z).
key      bit-packed, lowest bit first: c2, c1, c0 with widths ((w >> 10) & 31) + 1, ((w >> 5) & 31) + 1,
         (w & 31) + 1; value = lowest + step * c.  A rotation key has 2 more bits: which of x y z w
         was left out (it is the positive root of what is missing to length 1).
time     a channel's keys are spread evenly over the clip's frames.
Rotations are each bone's full local rotation (not an offset from the rest pose); positions are an
offset added to the rest pose's translation. Lengths are centimetres.

  k24_anim.py info <bank.anims> [clip]
  k24_anim.py names <bank.anims> <ratanim.adefs> [filter]     index|name|frames|tracks
  k24_anim.py events <ratanim.adefs> <clip name> [...]       frame|event (60 frames a second)
  k24_anim.py sheets <bank.anims> <ratanim.adefs> <skel.jsfb> <out folder> <filter>   body clips only
  k24_anim.py sheet <bank.anims> <clip> <skel.jsfb> <out.png> [frames]
"""
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from k24_cak import crc32c  # noqa: E402


# ---- FlatBuffer (schema-less, just what the skeleton needs)

class FB:
    def __init__(self, d):
        self.d = d

    def u32(self, o):
        return struct.unpack_from('<I', self.d, o)[0]

    def fields(self, t):
        vt = t - struct.unpack_from('<i', self.d, t)[0]
        n = (struct.unpack_from('<H', self.d, vt)[0] - 4) // 2
        return struct.unpack_from('<%dH' % n, self.d, vt + 4)

    def at(self, t, i):
        f = self.fields(t)
        return t + f[i] if i < len(f) and f[i] else None

    def ind(self, o):
        return o + self.u32(o)

    def string(self, o):
        o = self.ind(o)
        return self.d[o + 4:o + 4 + self.u32(o)].decode('latin1')


def fnv64(s):
    h = 0xCBF29CE484222325
    for c in s.encode():
        h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def track_hash(name):
    return crc32c(name.lower().encode())


# ---- quaternions (w, x, y, z)

def qmul(a, b):
    aw, ax, ay, az = a
    bw, bx, by, bz = b
    return (aw * bw - ax * bx - ay * by - az * bz, aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx, aw * bz + ax * by - ay * bx + az * bw)


def qrot(q, v):
    w, x, y, z = q
    vx, vy, vz = v
    tx, ty, tz = 2 * (y * vz - z * vy), 2 * (z * vx - x * vz), 2 * (x * vy - y * vx)
    return (vx + w * tx + y * tz - z * ty, vy + w * ty + z * tx - x * tz, vz + w * tz + x * ty - y * tx)


def qeuler(deg):
    """Rest pose angles x, y, z in degrees, applied x first (checked against the clips' hips, spine, head)."""
    q = (1.0, 0.0, 0.0, 0.0)
    for i in (2, 1, 0):
        h = math.radians(deg[i]) / 2
        a = [math.cos(h), 0.0, 0.0, 0.0]
        a[1 + i] = math.sin(h)
        q = qmul(q, tuple(a))
    return q


def qnlerp(a, b, t):
    d = sum(x * y for x, y in zip(a, b))
    s = -1.0 if d < 0 else 1.0
    q = [x + (s * y - x) * t for x, y in zip(a, b)]
    n = math.sqrt(sum(x * x for x in q)) or 1.0
    return tuple(x / n for x in q)


# ---- skeleton

class Bone:
    __slots__ = ('name', 'parent', 't', 'q', 'hash')


def load_skeleton(data):
    """Bones in file order; .parent is an index or -1. Rest pose: .t translation, .q rotation."""
    if data[4:8] != b'Skel':
        raise ValueError('not a skeleton (.jsfb "Skel")')
    f = FB(data)
    root = f.u32(0)
    v = f.ind(f.at(root, 4))
    n = f.u32(v)
    bones = []
    phash = []

    def xyz(t):
        o = [0.0, 0.0, 0.0]
        for i, x in enumerate(f.fields(t)[:3]):
            if x:
                o[i] = struct.unpack_from('<f', data, t + x)[0]
        return o

    for k in range(n):
        t = f.ind(v + 4 + 4 * k)
        b = Bone()
        b.name = f.string(f.at(t, 0))
        p = f.at(t, 1)
        phash.append(struct.unpack_from('<Q', data, p)[0] if p else None)
        b.t = tuple(xyz(f.ind(f.at(t, 2))))
        b.q = qeuler(xyz(f.ind(f.at(t, 3))))
        b.hash = track_hash(b.name)
        bones.append(b)
    by = {fnv64(b.name): i for i, b in enumerate(bones)}
    for i, b in enumerate(bones):
        if phash[i] is not None:
            b.parent = by.get(phash[i], -1)
        else:
            # the first bones (base, vector, J_Root) name no parent: a chain, by reading
            b.parent = i - 1 if 0 < i < 3 else -1
    return bones


def mdl_bones(data):
    """The bone table of a 2K24 model (.mdl chunk "BONE"): [(name, parent index or -1, (x, y, z), q)].
    Chunk: f32 2.0, f32 0.5, u32 count, u32; then 33 bytes a bone: u16 name (TEXT string number), i16 parent,
    3 x f32 translation, 3 x f32 angles in RADIANS (R = Rz * Ry * Rx), u8 flag (1: a hair bone), i32 -1 - or, a jiggle
    bone, another number and 32 more bytes. This is the skin's rest pose: arms out, elbows
    20 degrees bent, fingers curled - NOT the pose of skel_*.jsfb, which differs at the arm bones."""
    if data[:4] != b'MDL!':
        raise ValueError('not a 2K24 model ("MDL!")')
    o = struct.unpack_from('<I', data, 4)[0] - 4
    text = bone = None
    while o + 8 <= len(data):
        tag, size = data[o:o + 4], struct.unpack_from('<I', data, o + 4)[0]
        if tag == b'TEXT':
            text = o + 8
        elif tag == b'BONE':
            bone = o + 8
        o += 8 + size
    if text is None or bone is None:
        return []
    n = struct.unpack_from('<I', data, text)[0]
    base = text + 4 + 4 * n
    strs = [data[base + x:data.index(b'\0', base + x)].decode('latin1')
            for x in struct.unpack_from('<%dI' % n, data, text + 4)]
    count = struct.unpack_from('<I', data, bone + 8)[0]
    out = []
    p = bone + 16
    for _ in range(count):
        nm, par = struct.unpack_from('<Hh', data, p)
        if p + 33 > len(data) or nm >= len(strs):
            break
        f = struct.unpack_from('<6f', data, p + 4)
        out.append((strs[nm], par, tuple(f[:3]), qeuler([math.degrees(x) for x in f[3:]])))
        # (a jiggle bone - its last number is not -1 - has 32 more bytes before the next record; a character model has
        # some (9 on a base model), and reading on in 33s stopped there: 118 of its 209 bones. Hair bones have the
        # flag byte 1 and are bones too. The 2K24 chat's finding, 26 Dec; k24_char.bones reads the same way.)
        p += 33 if struct.unpack_from('<i', data, p + 29)[0] == -1 else 65
    return out


# ---- bank

class Bank:
    def __init__(self, data):
        if data[:4] != b'MINA':
            raise ValueError('not an animation bank ("MINA")')
        self.d = data
        n = struct.unpack_from('<I', data, 4)[0]
        self.count = n
        sizes = struct.unpack_from('<%dI' % n, data, 8)
        # the id table starts on an 8-byte boundary (4 bytes of padding when the count is odd:
        # measured on MotionArea_00160_00162, 17 clips)
        o = (8 + 4 * n + 7) & ~7
        self.ids = struct.unpack_from('<%dQ' % n, data, o)
        self.extra = struct.unpack_from('<%dH' % n, data, o + 8 * n)
        # the blocks run to the file's end; the padding after the tables differs between banks
        o = len(data) - sum(sizes)
        if not 0 <= o - (8 + 14 * n) < 16:
            raise ValueError('bank: tables end at %d, blocks start at %d' % (8 + 14 * n, o))
        self.offsets = []
        for s in sizes:
            self.offsets.append(o)
            o += s

    def clip(self, i):
        return Clip(self.d, self.offsets[i])


def adefs_words(data):
    """Every word in an .adefs file (AnimSystem/ratanim.adefs), lower case. The file is "_rev", u32 6,
    "czis", u32 packed size, "uzis", u32 full size, then zlib."""
    import re
    import zlib
    if data[:4] == b'_rev' and data[8:12] == b'czis':
        data = zlib.decompress(data[24:])
    return set(m.group().decode().lower() for m in re.finditer(rb'[A-Za-z0-9_]{4,}', data))


def adefs_open(data):
    """An .adefs file's content, unpacked."""
    import zlib
    if data[:4] == b'_rev' and data[8:12] == b'czis':
        return zlib.decompress(data[24:])
    return data


def triggers(node, by):
    """a clip node's triggers [(frame, event name or None, [argument numbers])]. A trigger is: the event's name (FNV-1a 64
    of its text), a few bytes, "girt", u32, u64, f32 frame, "sgra", u32 count, count x u16 - numbers into the file's
    argument table (arguments()). The NAME STANDS BEFORE ITS "girt" (checked on the arguments: the one after
    "PlayFace" carries Expression / Frames / CustomAnimation, the one after "AudioSFX" an SFX); until 29 Dec 2026 the
    name after a trigger was read as its own, which named every trigger as the next one."""
    import re
    gs = [g.start() for g in re.finditer(rb'girt', node)]
    out, name = [], None
    if gs:
        name = next((by[v] for i in range(gs[0] - 8, -1, -1) for v in [struct.unpack_from('<Q', node, i)[0]] if v in by), None)
    for k, o in enumerate(gs):
        if o + 28 > len(node) or node[o + 20:o + 24] != b'sgra':
            name = None
            continue
        frame = struct.unpack_from('<f', node, o + 16)[0]
        n = struct.unpack_from('<I', node, o + 24)[0]
        end = o + 28 + 2 * n
        if end > len(node) or n > 4096:
            name = None
            continue
        out.append((frame, name, list(struct.unpack_from('<%dH' % n, node, o + 28))))
        name = by.get(struct.unpack_from('<Q', node, end)[0]) if end + 8 <= len(node) else None
    return out


def arguments(adefs):
    """the file's argument table [(argument's name hash, value)]: the first "sgra" of the file, u32 count, then per
    entry u64 name, u8 kind and the value: 1 a byte, 2 an i32, 3 an f32, 4 a text (u32 length), 5 a u64 text hash"""
    o = adefs.find(b'sgra')
    if o < 0:
        return []
    n = struct.unpack_from('<I', adefs, o + 4)[0]
    p, out = o + 8, []
    for _ in range(n):
        h, t = struct.unpack_from('<QB', adefs, p)
        p += 9
        if t == 4:
            ln = struct.unpack_from('<I', adefs, p)[0]
            v = adefs[p + 4:p + 4 + ln].rstrip(b'\0').decode('latin1')
            p += 4 + ln
        elif t == 2:
            v = struct.unpack_from('<i', adefs, p)[0]
            p += 4
        elif t == 3:
            v = struct.unpack_from('<f', adefs, p)[0]
            p += 4
        elif t == 1:
            v = adefs[p]
            p += 1
        elif t == 5:
            v = struct.unpack_from('<Q', adefs, p)[0]
            p += 8
        else:
            raise ValueError('argument table: kind %d' % t)
        out.append((h, v))
    return out


def clip_events(adefs, name, words=None):
    """[(clip frame, event name)] of a clip, from the unpacked .adefs (adefs_open): triggers() of the clip's node (from
    its name to the next "edon"). Frames count at 60 a second.
    The hit of a two-person clip is the victim clip's "Attack"; "Breakout" is where the person can act again."""
    import re
    m = re.search(re.escape(name.encode()) + rb'\x00', adefs)
    if not m:
        return []
    end = adefs.find(b'edon', m.end())
    node = adefs[m.start():end if end > 0 else m.start() + 20000]
    if words is None:
        words = set(x.group().decode() for x in re.finditer(rb'[A-Za-z0-9_]{3,}', adefs))
    by = {fnv64(w): w for w in words}
    return [(f, ev) for f, ev, _a in triggers(node, by) if ev]


def clip_names(bank, words):
    """{clip index: name}: a bank id is FNV-1a 64 of the clip's lower-case name."""
    by = {x: i for i, x in enumerate(bank.ids)}
    out = {}
    for w in words:
        i = by.get(fnv64(w))
        if i is not None:
            out[i] = w
    return out


class Channel:
    __slots__ = ('keys', 'segments', 'level', 'data', 'values')


class Track:
    __slots__ = ('hash', 'rot', 'pos')


class Clip:
    def __init__(self, d, base):
        magic, ver, size, _n = struct.unpack_from('<4sIII', d, base)
        if magic != b'TBUF' or ver != 2 or d[base + 16:base + 20] != b'ANIM':
            raise ValueError('not a TBUF v2 / ANIM block')
        a = base + 16
        self.version = struct.unpack_from('<I', d, a + 4)[0]
        if self.version != 11:
            raise ValueError('ANIM version %d (only 11 = WWE 2K24 is read)' % self.version)
        self.id, ntracks, self.frames = struct.unpack_from('<IHH', d, a + 0x20)
        self.tracks = []
        o = a + 0x34
        for _ in range(ntracks):
            h, _one, _haspos, rs = struct.unpack_from('<IBBH', d, o)
            t = Track()
            t.hash, t.rot, t.pos = h, None, None
            for k in range((rs - 8) // 12):
                po = o + 8 + k * 12
                rel, _x, nk, segs, lvl = struct.unpack_from('<iIHBB', d, po)
                c = Channel()
                c.keys, c.segments, c.level = nk, segs, lvl >> 4
                c.values = _decode(d, po + rel, max(segs, 1), k == 0)
                if len(c.values) != nk:
                    raise ValueError('channel: %d values for %d keys' % (len(c.values), nk))
                if k == 0:
                    t.rot = c
                else:
                    t.pos = c
            self.tracks.append(t)
            o += rs

    def sample(self, ch, frame):
        """A channel's value at a frame (0 .. frames-1)."""
        v = ch.values
        if len(v) == 1 or self.frames < 2:
            return v[0]
        x = frame * (len(v) - 1) / (self.frames - 1)
        i = min(int(x), len(v) - 2)
        t = x - i
        if len(v[0]) == 4:
            return qnlerp(v[i], v[i + 1], t)
        return tuple(a + (b - a) * t for a, b in zip(v[i], v[i + 1]))


def _decode(d, o, segs, rot):
    out = []
    for s in range(segs):
        h = o + 32 * s
        off, n, w = struct.unpack_from('<iHH', d, h)
        if w == 0 and off == 0:
            f = struct.unpack_from('<4f', d, h + 16)
            out += [tuple(f) if rot else tuple(f[1:])] * n      # position: x y z are the last three
            continue
        step = struct.unpack_from('<3f', d, h + 8)
        low = struct.unpack_from('<3f', d, h + 20)
        w0, w1, w2 = (w & 31) + 1, ((w >> 5) & 31) + 1, ((w >> 10) & 31) + 1
        bits = w0 + w1 + w2 + (2 if rot else 0)
        stream = int.from_bytes(d[h + off:h + off + (n * bits + 7) // 8], 'little')
        m0, m1, m2 = (1 << w0) - 1, (1 << w1) - 1, (1 << w2) - 1
        for i in range(n):
            k = stream >> (i * bits)
            z = low[2] + step[2] * (k & m2)
            k >>= w2
            y = low[1] + step[1] * (k & m1)
            k >>= w1
            x = low[0] + step[0] * (k & m0)
            if not rot:
                out.append((x, y, z))
                continue
            left = (k >> w0) & 3
            v = [x, y, z]
            v.insert(left, math.sqrt(max(0.0, 1.0 - x * x - y * y - z * z)))
            out.append((v[3], v[0], v[1], v[2]))
    return out


# ---- pose

VECTOR = track_hash('vector')
ORIGIN = track_hash('J_anim_origin')


def pose(bones, clip, frame):
    """World position and rotation of every bone at a frame: [(x, y, z)], [q].
    "vector" is left out: it holds J_Root's turn and height a second time (measured on moves: with both, a lifted
    person was at twice the height)."""
    by = {t.hash: t for t in clip.tracks if t.hash != VECTOR}
    pos, rot = [], []
    for b in bones:
        t = by.get(b.hash)
        q = clip.sample(t.rot, frame) if t and t.rot else b.q
        p = b.t
        if t and t.pos:
            dp = clip.sample(t.pos, frame)
            p = (p[0] + dp[0], p[1] + dp[1], p[2] + dp[2])
        if b.parent >= 0:
            pq = rot[b.parent]
            pp = pos[b.parent]
            r = qrot(pq, p)
            pos.append((pp[0] + r[0], pp[1] + r[1], pp[2] + r[2]))
            rot.append(qmul(pq, q))
        else:
            pos.append(p)
            rot.append(q)
    return pos, rot


def sheet(bank_path, index, skel_path, out, frames=8, title=None):
    """A contact sheet of stick figures: top row seen from the front, bottom row from the side."""
    from PIL import Image, ImageDraw
    bones = load_skeleton(open(skel_path, 'rb').read())
    clip = Bank(open(bank_path, 'rb').read()).clip(index)
    fr = [round(i * (clip.frames - 1) / (frames - 1)) for i in range(frames)]
    cw, chh, sc = 200, 260, 1.0          # cell size in pixels, pixels per cm
    img = Image.new('RGB', (cw * frames, chh * 2 + 16), 'white')
    dr = ImageDraw.Draw(img)
    dr.text((4, 2), '%s clip %d %s  %d frames (%.2f s at 60)  %d tracks' % (
        os.path.basename(bank_path), index, title or '%08X' % clip.id, clip.frames, clip.frames / 60.0,
        len(clip.tracks)), fill='black')
    root = next(i for i, b in enumerate(bones) if b.name == 'J_Root')
    for j, f in enumerate(fr):
        p = pose(bones, clip, f)[0]
        for row, hx in enumerate((0, 2)):       # up is -y
            ox, oy = cw * j + cw // 2, 16 + chh * row + chh - 20
            cx = p[root][hx]
            dr.line([(cw * j + 4, oy), (cw * j + cw - 4, oy)], fill=(190, 190, 190))
            dr.text((cw * j + 4, 18 + chh * row), '%s f%d' % (('front', 'side')[row], f), fill=(90, 90, 90))
            for i, b in enumerate(bones):
                pa = bones[b.parent].name if b.parent >= 0 else ''
                if not (b.name.startswith('J_') and pa.startswith('J_')) or pa in ('J_Root', 'J_anim_origin'):
                    continue
                dr.line([(ox + (p[i][hx] - cx) * sc, oy + p[i][1] * sc),
                         (ox + (p[b.parent][hx] - cx) * sc, oy + p[b.parent][1] * sc)], fill='black', width=2)
    img.save(out)
    return clip


def main(a):
    if len(a) < 2:
        print(__doc__)
        return 1
    if a[0] == 'info':
        b = Bank(open(a[1], 'rb').read())
        print('%d clips' % b.count)
        for i in ([int(a[2])] if len(a) > 2 else range(b.count)):
            c = b.clip(i)
            print('%4d id %08X bank id %016X frames %4d tracks %3d' % (i, c.id, b.ids[i], c.frames, len(c.tracks)))
    elif a[0] in ('names', 'sheets'):
        b = Bank(open(a[1], 'rb').read())
        names = clip_names(b, adefs_words(open(a[2], 'rb').read()))
        flt = (a[3] if a[0] == 'names' and len(a) > 3 else a[5] if a[0] == 'sheets' else '').lower()
        print('# %d of %d clips named' % (len(names), b.count))
        for i in sorted(names):
            if flt not in names[i]:
                continue
            c = b.clip(i)
            print('%d|%s|%d|%d' % (i, names[i], c.frames, len(c.tracks)))
            if a[0] == 'sheets' and len(c.tracks) > 40:
                os.makedirs(a[4], exist_ok=True)
                sheet(a[1], i, a[3], os.path.join(a[4], names[i] + '.png'), 8, names[i])
    elif a[0] == 'events':
        import re
        ad = adefs_open(open(a[1], 'rb').read())
        words = set(x.group().decode() for x in re.finditer(rb'[A-Za-z0-9_]{3,}', ad))
        for nm in a[2:]:
            print('# ' + nm)
            for fr, ev in clip_events(ad, nm, words):
                print('%g|%s' % (fr, ev))
    elif a[0] == 'sheet':
        sheet(a[1], int(a[2]), a[3], a[4], int(a[5]) if len(a) > 5 else 8)
        print(a[4])
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
