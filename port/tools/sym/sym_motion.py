"""SYM's motion banks (<unpacked>/m/*.bin, <stage>/50102.bin) -> HCTP's bank layout, so hctp/mot/hctp2ymks.py converts them.

Three differences (re/re_sym_world.md 6, sym_entrance.py): the frame stream (a byte under 0x80 skips frames, else a record of
(byte & 0x7f) * 2 bytes, padded to an even size), ids kept with 0x4000 set in some banks, and the wide bone types in every
bank. Directory and event sizes are HCTP's.

    py sym_motion.py <bank> [id ...]      list a bank's motions (id, variant, track, frames, kind)"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import sym_entrance as E  # noqa: E402


def entries(d):
    """-> (event sizes T, [dict(id, x, y, frames, data = SYM's stream)])"""
    n, = struct.unpack_from('<I', d, 0x100)
    raw = [struct.unpack_from('<IIII', d, 0x104 + 16 * i) for i in range(n)]
    data = d[0x104 + 16 * n:]
    ends = sorted({r[1] for r in raw} | {len(data)})
    nxt = dict(zip(ends, ends[1:]))
    return d[:0x100], [dict(id=(k >> 16) & 0x3FFF if k >> 16 != 0x7FFF else 0x7FFF, x=k >> 8 & 255, y=k & 255, frames=fr,
                            data=data[o:nxt.get(o, o)]) for k, o, fr, _ in raw]


def kinds(e, objects):
    if objects:
        return 'prop',
    return ('camera', 'char') if e['y'] >= 50 else ('char', 'prop')


def records(e, objects=False):
    """-> (kind, [(frame, record without the pad byte)]); the first kind every record of the track reads as"""
    recs, err = E.records_hw(e['data']), None
    for kind in kinds(e, objects):
        try:
            out = [(f, E.strip_pad(kind, r)) for f, r in recs]
            for _, r in out:
                pose = E.Y.split_record(r)[1]
                if kind == 'camera':
                    assert len(pose) in (0, 1, 13), 'camera key of %d bytes' % len(pose)
                elif len(pose) > 1:
                    d = E.H.decode_body(pose, E.H.H_TYPES_WIDE) if kind == 'char' else E.H.decode_obj(pose)
                    assert not d['trail'], 'bytes left over'
            return kind, out
        except Exception as x:  # noqa: BLE001
            err = x
    raise ValueError('motion %d x%d y%d does not read: %s' % (e['id'], e['x'], e['y'], err))


def to_hctp(d, pick, objects=False, change=None):
    """a SYM bank (bytes) -> an HCTP bank (bytes) of the tracks pick(id, variant, track) gives a new (id, x, y) for;
    change(entry, records) -> the records to use"""
    T, ents = entries(d)
    tracks = {}
    for e in ents:
        to = pick(e['id'], e['x'], e['y'])
        if to:
            recs = records(e, objects)[1]
            tracks[to] = (E.frame_hctp(change(e, recs) if change else recs, e['frames']), e['frames'])
    return E.build_bank(T, tracks)


def root_in_pictures():
    """hctp/vs_picture.py's poses with the root a 0x7A key carries (hctp/mot/objpose.states takes it from 0x7E and 0x7D
    only): SYM's bystanders are lifted by it, feet to the floor"""
    import objpose
    if getattr(objpose, 'sym_root', None):
        return
    objpose.sym_root, plain = True, objpose.states

    def states(data, decode=objpose.hmot.decode_obj):
        out, seen = plain(data, decode), {}
        for f, r in objpose.hmot.records(data) if decode is objpose.hmot.decode_obj else objpose.Y.parse_stream(data).records():
            p = objpose.Y.split_record(r)[1]
            for s in decode(p)['subs'] if len(p) > 1 else ():
                if 'root' in s:
                    seen[f] = s['root']
        root, new = (0, 0, 0), []
        for f, rot, tr, _ in out:
            root = seen.get(f, root)
            new.append((f, rot, tr, root))
        return new
    objpose.states = states


def add(bank, d, pick, objects=False, jumps=None, change=None):
    """a 2011 bank (bytes) + SYM's tracks pick() names, converted; jumps: {SYM act a
    motion goes on to at its end: 2011's}; -> (bank, {key: frames of its track 0}, report)"""
    import tempfile

    import hctp2ymks
    import ymks
    T, ents = entries(d)
    keys = {to[0]: e['frames'] for e in ents for to in [pick(e['id'], e['x'], e['y'])] if to and to[2] == 0}
    with tempfile.TemporaryDirectory() as tmp:
        h, b = os.path.join(tmp, 'h.bin'), os.path.join(tmp, 'b.bin')
        open(h, 'wb').write(to_hctp(d, pick, objects, change))
        open(b, 'wb').write(bank)
        # (the converter reads HCTP's narrow foot, toe, neck and hand turns; SYM's are 16 bits each: a man's full pose is 99 bytes.
        # Unread, it went over as it was, and 2011 took everything after the left foot from the wrong bytes: the right leg)
        types, narrow = E.H.H_TYPES, list(E.H.H_TYPES)
        types[:] = E.H.H_TYPES_WIDE
        try:
            B, _, rep = hctp2ymks.convert(h, [(k, k) for k in sorted(keys)], into=b, objects=objects, jumpmap=jumps)
        finally:
            types[:] = narrow
        raw = [r for r in rep if 'unknown layout' in r]
        if raw:
            raise ValueError('not converted: ' + '; '.join(raw))
    return ymks.write_bank(B), keys, rep


if __name__ == '__main__':
    want = {int(a) for a in sys.argv[2:]}
    for e in entries(open(sys.argv[1], 'rb').read())[1]:
        if want and e['id'] not in want:
            continue
        try:
            k, r = records(e)
        except Exception as x:  # noqa: BLE001
            k, r = 'BAD ' + str(x)[-60:], []
        print(e['id'], 'x%d y%d' % (e['x'], e['y']), e['frames'], 'frames', k, len(r), 'keys')
