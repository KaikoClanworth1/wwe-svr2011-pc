"""world_count.py - how many of its 140 objects a world would have, WITHOUT making it: build_room.props runs as in a conversion, only no model is read,
converted or written (stand-ins). Give it a finished set to hold the count against, for the form that set was made in.

    py world_count.py <unpacked disc parts> [<finished mods folder>]

One line a world of sym_tables.WORLDS and one for the nine-room symworld (20_rooms.md 7.6): the objects of each room, their sum, and how many of them are
stacked beams or car bodies (a set made before those has that many fewer or other ones)."""
import os
import sys
import tempfile
from types import SimpleNamespace

HERE = os.path.dirname(os.path.abspath(__file__))
SYM = os.path.join(HERE, '..')
sys.path[:0] = [SYM, os.path.join(SYM, '..'), os.path.join(SYM, '../hctp'), os.path.join(SYM, '../hctp/mot')]
import build_world as W  # noqa: E402  (first: HCTP has a file of that name too)
import sym_gates  # noqa: E402
import sym_tables as T  # noqa: E402

B = W.B


def stand_ins():
    none = lambda *a, **k: SimpleNamespace(textures=[], nodes=[], meshes=[])  # noqa: E731
    B.sym_stage.convert = B.sym_stage.additive = B.moving_model = B.with_models = B.tilted = B.yobj.read = B.jboy.read = none
    B.hctp_light.bake = lambda M, *a: M
    B.hctp2jboy.palette_from_1 = lambda *a: None
    B.jboy.write = lambda *a: b''
    B.sym_stage.texbank = lambda *a: {}
    B.cart.model = lambda *a: open(a[-1], 'wb').close() or []      # (props reads its file again)
    B.root_turned = lambda got, path: got
    B.sym_shadow.model = lambda unpacked, n: (SimpleNamespace(name='shade_%d' % n, textures=[]), {})


def count(unpacked, rooms, tmp):
    """-> {room: (objects, stacked beams, stacked bodies)}"""
    out = {}
    for k, r in enumerate(rooms):
        dx, dz = T.offset(os.path.join(unpacked, 'bg', 'stg_%04d' % r))
        spec, _, lines, _, _ = B.props(unpacked, r, dx, dz, tmp, None, 100, 'p%d' % k, T.OBJ_ACT[k], sym_gates.of_room(unpacked, r, rooms),
                                       ([], [(0, 0)] * 1000, lambda i: i), None, True)
        own = [l.split()[2] for l in lines if l.startswith('gimstack ')]
        out[r] = len(spec), sum(o.endswith('_beams') for o in own), sum(o.endswith('_bodies') for o in own)
    return out


def finished(mods, world):
    """{room: its objects} of a finished world, from its room lines"""
    p = os.path.join(mods, world, 'hctp.txt')
    if not os.path.isfile(p):
        return {}
    return {int(w[1]): int(w[5]) - int(w[4]) + 1 for w in (l.split() for l in open(p)) if w[:1] == ['room']}


if __name__ == '__main__':
    unpacked, mods = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None
    stand_ins()
    seven = tuple(r for r in T.WORLDS['symworld'][2] if r not in (122, 123))
    todo = {w: v[2] for w, v in T.WORLDS.items()}
    todo.update({'symworld with 7': seven, 'symworld with 9': seven + (122, 123)})
    with tempfile.TemporaryDirectory(prefix='sym_count_') as tmp:
        for name, rooms in todo.items():
            got = count(unpacked, rooms, tmp)
            n = sum(v[0] for v in got.values())
            print('%s: %d of %d objects, %d left; %d stacks of beams, %d of bodies' % (
                name, n, W.MAX_OBJ, W.MAX_OBJ - n, sum(v[1] for v in got.values()), sum(v[2] for v in got.values())))
            old = finished(mods, name.split()[0]) if mods else {}
            print('   ' + ', '.join('%d: %d%s' % (r, v[0], ' (that set: %d)' % old[r] if r in old else '') for r, v in got.items()))
