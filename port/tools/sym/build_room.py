"""A SYM backstage stage -> a SvR 2011 backstage row mod.

    py build_room.py <SYM disc image> <2011 pac folder> <work folder> <mods folder> [room ...]     (120-138; default: the 14 areas)

Writes <mods folder>/sym1NN/ (arena.pac, gimmick.pac, hctp.txt, manifest.txt, vs/), as hctp/build_room.py does for HCTP; the
disc parts are kept in <work folder>/unpacked. Nothing of it belongs in git."""
import json
import math
import os
import shutil
import struct
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import hctp2jboy  # noqa: E402
import hctp_blows  # noqa: E402
import hctp_coll  # noqa: E402
import hctp_fake56 as F  # noqa: E402
import hctp_gimmick  # noqa: E402
import hctp_light  # noqa: E402
import hctp_props  # noqa: E402
import jboy  # noqa: E402
import svr08_gimmick as G  # noqa: E402
import svr08_stage as s8  # noqa: E402
import svrfmt as f  # noqa: E402
import sym_acts  # noqa: E402
import sym_fx  # noqa: E402
import sym_light  # noqa: E402
import sym_gimmicks as K  # noqa: E402
import sym_lines  # noqa: E402
import sym_shadow  # noqa: E402
import sym_shots  # noqa: E402
import sym_stage  # noqa: E402
import sym_steps  # noqa: E402
import sym_tables as T  # noqa: E402
import sym_unpack  # noqa: E402
import sym_weapon_cart as cart  # noqa: E402
import sym_weapon_motions  # noqa: E402
import sym_weapons  # noqa: E402
import sym_words  # noqa: E402
import vs_picture  # noqa: E402
import sym_motion  # noqa: E402
import world_stage  # noqa: E402
sys.path[:0] = [HERE]     # (hctp_blows.py and others put HCTP's folder in front, which has a build_room.py too: ours first again, sym_weapons.py asks for it)
import yobj  # noqa: E402
import numpy as np  # noqa: E402


NEEDS = 'needs=2.3.0'     # (Main, 24 Dec: the game wakes a backstage row only with hctp= above 0 and needs= 2.3.0 or later)


def say(*a):
    print(*a, file=sys.stderr, flush=True)


def deg(a):
    return round(math.degrees(a) % 360, 1)


def tilted(M, rot):
    """a model with the part of rot (x, then y, then z) that is no turn about y laid into it"""
    if abs(rot[0]) > 1e-3 or abs(rot[2]) > 1e-3:
        A = K.turned(np.eye(3), rot) @ np.linalg.inv(np.array(hctp_props.rot_y(rot[1])))
        for s in M.meshes:
            s['pos'], s['nrm'] = s['pos'] @ A, s['nrm'] @ A
    return M


STOREY = 3000.0      # how far a lane's models lie one under the other in one object (gimstack; cars.cpp PutCar moves the wanted one onto the road)
STACK = os.environ.get('SYM_TEST_STACK', '')     # a trial set of one room, stacked as in a world: 'beams' or 'beams bodies' (else see stacked())


def stacked(room, world):
    """what a lane of driving cars keeps in ONE object. A world has 140 at most: its beams always, the bodies in the Plaza too (80_effects.md 3.2)"""
    return STACK.split() if STACK else ['beams'] + ['bodies'] * (room in (122, 134)) if world else []


def with_models(M, paths, storey=0.0):
    """a still model with others built in: drawn at the same place, or each a storey further down (y goes down)"""
    for k, p in enumerate(paths, 1):
        E, n = yobj.read(open(p, 'rb').read()), len(M.textures)
        M.textures = list(M.textures) + list(E.textures)
        for m in M.meshes:
            m['node'] = np.zeros_like(m['node'])
        for m in E.meshes:
            m['node'] = np.zeros_like(m['node'])
            m['pos'] = m['pos'] + [0.0, storey * k, 0.0]
            for q in m['subs']:
                q['tex'] += n
            M.meshes.append(m)
    return M


def moving_model(path, light, ry, tmpl):
    """a model whose bones a motion moves: SYM's nodes in bone order, the palette counted from 1 (hctp_modding/40 2.7)"""
    M = hctp_light.bake(yobj.read(open(path, 'rb').read()), light, ry)
    J = sym_stage.convert(M, tmpl, keep_nodes=True)
    if len(J.nodes) > 1:
        hctp2jboy.bones_in_order(J, wheels=False)
        hctp2jboy.drop_model_node(J)
        hctp2jboy.parents_first(J)      # (the parked cars: bone01 hangs on bone02)
        for n in J.nodes if not hasattr(hctp2jboy, 'turn') else ():       # (HCTP's since 23 December puts it right itself: twice loses it)
            # (a joint's own turn is at +32 .. +40 of 2011's node, as in the source; hctp2jboy.convert writes it 4 bytes early,
            # at jboy's 'r' (+28): 1103 joints of gm.pac all have 0 at +28. HCTP's objects have no turned joints)
            x, y, z = n['r']
            n['r'], n['u40'] = (0.0, x, y), struct.unpack('>I', struct.pack('>f', z))[0]
    hctp2jboy.palette_from_1(J)
    return J


def balls(unpacked, number):
    """a weapon's balls [(x, y, z, r)] in its model's axes (M.PAC WPON/PROP: model = 10 x number, class, two sounds, balls)"""
    for l in open(os.path.join(unpacked, 'm', 'WPON_PROP.txt'), encoding='cp932', errors='replace'):
        v = [float(x) for x in l.partition('}')[0].translate(str.maketrans('{(),', '    ')).split()] if l.startswith('{') else []
        if v and int(v[0]) == 10 * number:
            return [b for b in (tuple(v[k:k + 4]) for k in range(4, len(v) - 3, 4)) if b[3]]
    return []


# OURS, NOT SYM's data. Main's ruling, 25 Dec, on the user's words ("VIP Room can walk though objects"); the one line OUR_BALLS taken out = as SYM. SYM has two balls of 2.5 in the middle of a coffee table of 15 x 8 and leaves its corners open, a man's leg went up to 3.6
# into the marble; the user named the VIP Room for just that. With these five he gets 1.5 in at most, as at the sofas. In the model's axes, at SYM's height
OUR_BALLS = {164: [(0.0, 0.0, 0.0, 2.8)] + [(x, 0.0, z, 1.25) for x in (-5.5, 5.5) for z in (-2.25, 2.25)]}


def root_turned(got, path):
    """balls as SYM places them: through the model's root bone (0x177620, 0x15a5d0; re_sym_world.md 3.7). The VIP Room's 163, 164 and 165 are the only models
    with balls on the disc whose root bone is turned (90 degrees about x): their balls stood in front of the sofa's seat till 25 Dec, its back was open"""
    root = yobj.read(open(path, 'rb').read()).nodes[0]
    if not np.any(root['r']) and not np.any(root['t']):
        return got
    E = np.array(yobj.euler(root['r']))[:3, :3]
    return [(*(np.array(b[:3]) @ E + root['t']), b[3]) for b in got]


def solid_line(name, got, ry):
    """furniture (50000 letters w t: weapons nobody picks up) is solid by its balls: SYM pushes a man out of them. Offsets from
    the prop's place in the room's axes (read by port/src/sym from the build after exe_s3 on). got: root_turned's"""
    v = []
    for x, y, z, r in got:
        q = np.array([x, y, z]) @ hctp_props.rot_y(ry)
        v += [-q[0], q[1], -q[2], r]
    return 'solid %s ' % name + ' '.join('%g' % (round(x, 2) + 0.0) for x in v)


def props(unpacked, room, dx, dz, work, tmpl, first_rec=100, prefix='', acts=12700, gates=(), coll=None, fx=None, world=False):
    """the stage's 50000 objects, then its door leaves: -> (package spec, textures, hctp.txt lines, weapons lying in the
    room [(what, x, y, z, yaw)], notes). gates: sym_gates.of_room's; acts: the room's first object act key; coll: (its
    triangles, sym_stage.build's spans, triangle -> its number in the stage): then the placed gimmicks too; fx: the mod's sym_fx.Pack"""
    stage = os.path.join(unpacked, 'bg', 'stg_%04d' % room)
    tb = sym_stage.texbank(stage)
    light = sym_stage.lights(unpacked, room)
    folder = os.path.join(work, 'props', '%d%s' % (room, prefix))
    os.makedirs(folder, exist_ok=True)
    spec, tex, lines, weapons, notes, done = [], {}, [], [], [], {}
    leads = {g[1]: g[0] for g in reversed(gates)}   # (SYM's gate -> our door id: a leaf stands at the first)

    def model(mid, ry, moving, gim=False, rot=(0, 0, 0), more=(), path=None, bank=None, made=None, storey=0.0, add=False):
        key = (mid, gim, moving, round(rot[0], 3), round(rot[2], 3), more, path, made and made.name, storey, add)
        if key not in done:
            p = path or os.path.join(stage, *(['50101'] if gim else []), '%05d.yobj' % mid)
            if made:         # (a model of ours, unlit)
                J = sym_stage.convert(made, tmpl)
                hctp2jboy.palette_from_1(J)
            elif moving:
                J = moving_model(p, light, ry, tmpl)
            else:
                M = tilted(with_models(yobj.read(open(p, 'rb').read()), more, storey), rot)
                J = (sym_stage.additive if add else sym_stage.convert)(hctp_light.bake(M, light, ry), tmpl)
                hctp2jboy.palette_from_1(J)
            own = prefix + ('v%d' % mid if bank and not made else '')     # (the two cars' textures have the same names)
            for t in J.textures:
                tex.setdefault((own + t)[:15], ((bank or tb)[t], (bank or tb), t))
            J.textures = [(own + t)[:15] for t in J.textures]
            done[key] = os.path.join(folder, '%d.jboy' % len(done))
            open(done[key], 'wb').write(jboy.write(J))
        return done[key]

    for i, o in enumerate(T.objects(stage)):
        ry = math.radians(o['rot'][1])
        pos, a = hctp_props.to_2011(o['pos'], ry, dx, dz)
        if o['id'] == cart.NUMBER and 'w' in o['flags'] and 't' not in o['flags']:    # (the core drives it: no weapon)
            path = os.path.join(folder, 'cart.jboy')
            for t in cart.model(stage, unpacked, room, tmpl, path):
                tex.setdefault((prefix + t)[:15], (tb[t], tb, t))
            J = jboy.read(open(path, 'rb').read())
            J.textures = [(prefix + t)[:15] for t in J.textures]
            open(path, 'wb').write(jboy.write(J))
            lines.append(cart.line(i, pos, -a, first_rec + len(spec)))
            spec.append(dict(model=path, pos=pos, ry=-a, note='shopping cart', idle=cart.REST))
            continue
        if 'w' in o['flags'] and 't' not in o['flags']:
            w = sym_weapons.FOLDER.get(o['id'])
            if w is None:
                notes.append('weapon %d left out: not in sym_weapons' % o['id'])
            else:
                weapons.append((w, *pos, ry + math.pi, 'h' in o['flags']))
            continue
        mid = 1000 + 10 * o['id']
        if not os.path.exists(os.path.join(stage, '%05d.yobj' % mid)):
            notes.append('object %d (%s): no model' % (o['id'], o['flags']))
            continue
        rec, n = first_rec + len(spec), o['id']
        at = '%.2f %.2f %.2f' % tuple(pos)
        if 115 <= n <= 143:      # a door: its leaf, shut until its gate is used
            rest = 12936 if n in (126, 128) else 12937
            spec.append(dict(model=model(mid, ry, True), pos=pos, ry=-a, note='door %d' % n, idle=rest))
            lines.append('prop door%d %d door 0 %s %.4f recs=%d tris=' % (leads.get(n, n), mid, at, -a, rec))
        elif n in T.PEOPLE:      # a bystander: his pose act, again and again (SYM-only kind: port/src/sym)
            k = acts + o['act'] - 10700
            spec.append(dict(model=model(mid, ry, True), pos=pos, ry=-a, note='person %d' % n, idle=k))
            lines.append('prop person%d_%d %d person 0 %s %.4f recs=%d tris= p=%d,%d,%d' % (
                n, i, n, at, a, rec, k, k + 1, 'h' in o['flags']))
        else:
            spec.append(dict(model=model(mid, ry, False), pos=pos, ry=-a, note=str(n), idle=0))
            lines.append('prop %d_%d %d plain 0 %s %.4f recs=%d tris= still=%d mry=%.4f' % (n, i, n, at, a, rec, rec, -a))
            if 'w' in o['flags'] and 't' in o['flags']:
                got = root_turned(balls(unpacked, n), os.path.join(stage, '%05d.yobj' % mid))
                if got:       # (the pieces slide; the game's check for cut-off ways does not know climbing places: 20_rooms.md, `solid`)
                    got = list(got) + OUR_BALLS.get(n, [])
                    lines.append(solid_line('%d_%d' % (n, i), got, ry))
                else:
                    notes.append('furniture %d: no balls, not solid' % n)
    if coll:
        gimmicks(stage, dx, dz, spec, lines, notes, model, first_rec, gimmick_keys(stage, acts), coll, world)
        extras(stage, room, unpacked, dx, dz, spec, lines, model, first_rec, gimmick_keys(stage, acts), coll)
    if fx:
        lines += fx.room(stage, tb, dx, dz)
    return spec, {n: F.dds(b, F.alpha_kind(b, t)) for n, (b, _, t) in tex.items()}, lines, weapons, notes


def vehicle_balls(unpacked):
    """'symballs <weapon> <x y z r> ..': the bike's and the two cars' hit balls, all of them in the disc's order (a car's fourth is its first again), in the
    model's own axes, y down; the game code turns them (sym-code, 26 Dec). They tell where the bike's spin hits a man, and what the vehicle meets the walls with"""
    out = []
    for w in sorted(sym_lines.VEHICLES):
        got = balls(unpacked, w)
        if not got:
            raise SystemExit('vehicle %d has no balls in WPON_PROP.txt' % w)
        out.append('symballs %d %s' % (w, ' '.join('%g' % v for b in got for v in b)))
    return out


def extras(stage, room, unpacked, dx, dz, spec, lines, model, first_rec, keys, coll):
    """the train, Plaza B's vehicles, foot prints and the lines SYM's room code reads (sym_lines.py)"""
    for name, path, banks, moving, at, ry, rest, drawn, more in sym_lines.props(stage, room, unpacked, keys):
        pos, a = hctp_props.to_2011(at, ry, dx, dz)
        n, rec = int(name.split('_')[1].lstrip('w')), first_rec + len(spec)
        pos = (pos[0], pos[1] + (0 if drawn else K.HIDE), pos[2])
        bank = sym_stage.texbank(os.path.dirname(banks[0]), banks) if banks else None
        made = None
        if path is None:
            made, bank = sym_shadow.model(unpacked, n) if name.startswith('shade') else sym_lines.lamp(n)
        spec.append(dict(model=model(n, ry, moving, True, more=tuple(more), path=path, bank=bank, made=made), pos=pos, ry=-a, note=name, idle=rest if drawn else 0))
        s = 'prop %s %d %s 0 %.2f %.2f %.2f %.4f recs=%d tris=' % (name, n, 'sym' if drawn else 'symoff', *pos, a, rec)
        if name == 'train_%d' % sym_lines.TRAIN_BODY[0]:
            lo, hi = coll[1][-1]
            s += ','.join(str(coll[2](i)) for i in range(lo, hi))
        if name.startswith('veh'):
            s += sym_lines.model_box([path], at, ry, dx, dz)
        lines.append(s + ('' if rest and drawn else ' still=%d' % rec) + ' mry=%.4f' % -a + (' m=%d blend=%d:%d' % (n, n, 0 if name.startswith('shade') else 1) if made else ''))
    lines += sym_lines.lines(stage, room, dx, dz)
    if room == sym_lines.VEHICLE_ROOM:
        lines += vehicle_balls(unpacked)
    lines += sym_light.lines(unpacked, room, dx, dz)


def gimmick_keys(stage, acts):
    """the room's 50102 motions on its object act keys, beside its bystanders' (act 107xx -> acts + xx)"""
    people = {acts + o['act'] - 10700 + k for o in T.objects(stage) if o['id'] in T.PEOPLE for k in (0, 1)}
    return K.motions(stage, acts, people)


def gimmicks(stage, dx, dz, spec, lines, notes, model, first_rec, keys, coll, world=False):
    """the placed gimmicks (sym_gimmicks.py) added to spec and lines"""
    recs, spans, number = coll
    for (_, x, y), k in sorted(keys.items(), key=lambda q: q[1]):
        lines.append('gcar %d %d %d' % (x, y, k) if _ == 0 else '%s %d %d' % ('tkey' if _ == 20 else 'gkey', y, k))
    gs, pack = K.placed(stage), stacked(int(os.path.basename(stage)[4:]), world)
    late = {k: spans[len(gs) + j] for j, k in enumerate(K.broken(stage))}     # (in the stage beside the whole car's: off=1 takes
    #                                                                   them out at the start, gimmicks.cpp ShowModelOf swaps the two)
    for i, (g, (lo, hi)) in enumerate(zip(gs, spans)):
        name, ry = 'g%d_%d' % (g['id'], g['n']), g['rot'][1]
        pos, a = hctp_props.to_2011(g['pos'], ry, dx, dz)
        shown, later = K.models(g)
        moving, rest = K.moves(g, keys), K.rest_motion(g, keys)
        stacks = []
        for mid in [shown] + later:
            if not mid or g['type'] == 40 and 'bodies' in pack:
                continue
            if not os.path.exists(os.path.join(stage, '50101', '%05d.yobj' % mid)):
                notes.append('gimmick %s: model %d is not in the room' % (name, mid))
                continue
            first, rec = mid == shown, first_rec + len(spec)
            at = (pos[0], pos[1] + (0 if first else K.HIDE), pos[2])
            idle = rest if first else 0
            spec.append(dict(model=model(mid, ry, moving, True, g['rot']), pos=at, ry=-a, note=name, idle=idle))
            s = 'prop %s %d %s 0 %.2f %.2f %.2f %.4f recs=%d tris=' % (
                name if first else '%s_m%d' % (name, mid), mid, 'sym' if first else 'symoff', *at, a, rec)
            if first and hi > lo:
                P = np.array([c for r in recs[lo:hi] for c in s8.tri_corners(r)]) * [-1.0, 1.0, -1.0] + [dx, 0.0, dz]
                l, h = P.min(0), P.max(0)
                s += ','.join(str(number(i)) for i in range(lo, hi))
                s += ' box=%.1f,%.1f,%.1f,%.1f,%.1f,%.1f' % (l[0], h[0], l[1], h[1], l[2], h[2])
            if (i, mid) in late:
                s += ','.join(str(number(k)) for k in range(*late[i, mid])) + ' off=1'
            lines.append(s + ('' if idle else ' still=%d' % rec) + ' mry=%.4f' % -a)
        # a driving car's headlight beams, added to the picture and without depth (blend=<n>:1): SYM draws them after everything solid. In the body, up to
        # mods_10, a beam cut what stood behind it. One prop a beam (<car>_m<n>, moved like a body), or a lane's in one object: gimstack
        there = lambda ms: [m for m in ms if os.path.exists(os.path.join(stage, '50101', '%05d.yobj' % m))]      # noqa: E731
        for what, ms in (('bodies', there(later) if g['type'] == 40 else []), ('beams', there(dict.fromkeys(K.beams(g).values())))):
            apart = [] if what in pack else ms if what == 'beams' else []
            for group in ([ms] if what in pack and ms else [[m] for m in apart]):
                at, rec = (pos[0], pos[1] + K.HIDE, pos[2]), first_rec + len(spec)
                more = tuple(os.path.join(stage, '50101', '%05d.yobj' % m) for m in group[1:])
                spec.append(dict(model=model(group[0], ry, False, True, g['rot'], more, storey=STOREY, add=what == 'beams'), pos=at, ry=-a, note=name, idle=0))
                own = '%s_%s' % (name, what) if what in pack else '%s_m%d' % (name, group[0])
                lines.append('prop %s %d symoff 0 %.2f %.2f %.2f %.4f recs=%d tris= still=%d mry=%.4f' % (own, group[0], *at, a, rec, rec, -a)
                             + (' m=%d blend=%d:1' % (group[0], group[0]) if what == 'beams' else ''))
                if what in pack:
                    stacks.append('gimstack %s %s %s' % (name, own, ' '.join('%d:%.0f' % (m, STOREY * k) for k, m in enumerate(group))))
        lines += [K.line(stage, name, g, dx, dz)] + stacks


def has_people(unpacked, room):
    return any(o['id'] in T.PEOPLE for o in T.objects(os.path.join(unpacked, 'bg', 'stg_%04d' % room)))


def bank_of(unpacked, pac11, rooms, acts):
    """2011's own bank + SYM's exit and backstage acts and door leaves + each room's bystanders -> (bank, 'key' lines, fades)"""
    import sym_gates
    bank, frames, fades = sym_gates.bank_with(unpacked, base_bank(pac11))
    bank, more = sym_acts.add(bank, unpacked)
    frames.update(more)
    if cart.in_rooms(unpacked, rooms):
        bank, more = cart.add(bank, unpacked)
        frames.update(more)
    # (the microphone, the foam hands and the snowball, in every room: I QUIT's microphone is in all of them. The core finds the set by itself)
    bank, _ = sym_weapon_motions.add(bank, unpacked, pac11)
    bank = sym_weapon_motions.add_shared(bank, unpacked, pac11, rooms)     # (HCTP's seven and the sheet: none until HM.BUILT has their types)
    for room, first in zip(rooms, acts):
        if has_people(unpacked, room):
            raw = open(os.path.join(unpacked, 'm', 'APP.bin'), 'rb').read()
            bank, more, _ = sym_motion.add(
                bank, raw, lambda i, x, y, f=first: (f + i - 10700, 0, 0) if 10700 <= i <= 10761 and x == y == 0 else None,
                objects=True)
            frames.update(more)
        stage = os.path.join(unpacked, 'bg', 'stg_%04d' % room)
        mine = gimmick_keys(stage, first)
        if mine:
            bank, more, _ = sym_motion.add(bank, open(os.path.join(stage, '50102.bin'), 'rb').read(),
                                           lambda i, x, y: (mine[i, x, y], 0, 0) if (i, x, y) in mine else None, objects=True)
            frames.update(more)
    if game := sorted(T.GAME_ACTS & set(frames)):
        raise SystemExit("rooms %s: motions %s are the game's own, it would play those (sym_tables.GAME_ACTS)" % (rooms, game))
    return bank, ['key %d %d' % kv for kv in sorted(frames.items())], fades, frames


def act_sources(mod, unpacked, rooms, acts):
    names = ['stg_%04d' % r for r in rooms]
    sym_acts.write_sources(os.path.join(mod, 'actsrc.txt'),
                           [(n, gimmick_keys(os.path.join(unpacked, 'bg', n), a)) for n, a in zip(names, acts)])
    if cart.in_rooms(unpacked, rooms):
        open(os.path.join(mod, 'actsrc.txt'), 'a', newline='\n').write('\n'.join(cart.sources()) + '\n')
    # (foam hand 161's own stand, not with SYM_HAND_STANDS=0: the clip begins at the disc's frame 8, sym_sound.py 022a7cd0; sym-weapons)
    if sym_weapon_motions.HAND_STANDS and sym_weapon_motions.in_rooms(unpacked, rooms, {161}):
        open(os.path.join(mod, 'actsrc.txt'), 'a', newline='\n').write('20424 m/TAG.bin 15020 1 212 8\n')


def weapon_list(weapons):
    """manifest weapons= / hctp.txt spawn lines of a room's weapons (letter h: not made with six men or more; only a spawn line can
    say it, so only in a world)"""
    return (';'.join('%s,%.1f,%.1f,%.1f,%.0f' % (w, x, y, z, deg(a)) for w, x, y, z, a, _ in weapons),
            ['spawn %s %.1f %.1f %.1f %.4f' % (w, x, y, z, (a + math.pi) % (2 * math.pi) - math.pi) + ' h' * h for w, x, y, z, a, h in weapons])


def final_index(k):
    """collision triangle k -> its number after stage_wrap's fillers (none may end in 0xFF)"""
    return k + k // 255


def extra_weapons(stage):
    """the weapon mods the room's gimmicks leave or give, for load_weapons="""
    return {sym_weapons.FOLDER[n] for n in K.weapons(stage) if n in sym_weapons.FOLDER}


def throw_lines(unpacked, pac11, rooms, names):
    """{room: its hctp.txt lines for a thrown weapon}: whom its hit balls touch (weapon_spheres) and the body part it hurts (weapon_slots). names = the weapon
    folders of the whole row. The game keeps the balls BY ROOM (hctp.h Room::weapon_balls) and a man may carry a weapon through a gate, so every room gets them all"""
    # (a weapon whose model is HCTP's has HCTP's balls, letter for letter from that set's own rooms. They also decide how it rests on the floor (core ec59e51d) and count
    # online, so a set without them - made before 25 Dec, or its rooms not beside the weapons - stops the making; sym-weapons)
    theirs = {}
    if not sym_weapons.OWN_SEVEN:
        at = os.path.dirname(os.path.abspath(os.environ['SYM_HCTP_WEAPONS']))
        for d in sorted(os.listdir(at)):
            if d.startswith('hctp') and os.path.isfile(os.path.join(at, d, 'hctp.txt')):
                with open(os.path.join(at, d, 'hctp.txt'), encoding='utf-8', errors='replace') as f:
                    for l in f:
                        if l.startswith('weapon_spheres hctp_') and theirs.setdefault(l.split()[1], l.strip()) != l.strip():
                            raise SystemExit('two lines for one weapon in HCTP\'s set: ' + l.strip())
        for f in sorted(set(sym_weapons.HCTP.values()) & set(names) - set(theirs)):
            raise SystemExit("HCTP's set has no hit balls for %s: its rooms (hctp*/hctp.txt) must stand beside %s" % (f, os.environ['SYM_HCTP_WEAPONS']))
    own = [n for n, f in sym_weapons.FOLDER.items() if f in names and f not in theirs]
    balls = [theirs[f] for f in sorted(theirs) if f in names] + (sym_weapons.spheres_lines(unpacked, pac11, own) if own else [])
    balls += sym_weapon_motions.stand_way_lines(unpacked, names)      # (none while HAND_STANDS is off; for every room, as the balls)
    slots = {r: sym_weapons.slots_line(os.path.join(unpacked, 'bg', 'stg_%04d' % r)) for r in rooms}
    return {r: ([slots[r]] if slots[r] else []) + balls for r in rooms}


def blow_lines(unpacked):
    """hctp.txt's first lines: what a punch, kick, stomp or dive takes in SYM, 'blow <act> <head> <body> <arms> <legs>' (hctp_modding/package-contract.md
    12.1), read from the disc's own program. No set may lack them: the reader stops when the table or an act is missing"""
    return hctp_blows.lines(sym_unpack.Unpacked(unpacked), 'sym')


def base_bank(pac11):
    """2011's own parking bank (78PK), whole"""
    pk = G.find(os.path.join(pac11, 'gm.pac'), b'GMGB', b'78PK')[2]
    return {i: G.unpack(b) for i, b in f.pach_read(dict(f.pach_read(pk))[0])}[5]


def floor_at(unpacked, room):
    """-> f(x, y, z): the floor a man at that place of the disc stands on: the nearest at his height or below (y counts down; one up to 1
    above counts as his), else the game's own ground at 0"""
    tris = []
    for r in s8.hmd_read(open(os.path.join(unpacked, 'bg', 'stg_%04d' % room, '00999.hmd'), 'rb').read()):
        n = hctp_coll.front(np.asarray(r))
        if n[1] < -0.5:
            tris.append((np.array(s8.tri_corners(np.asarray(r))), n))

    def at(x, y, z):
        best = None
        for c, n in tris:
            side = [(c[(i + 1) % 3][0] - c[i][0]) * (z - c[i][2]) - (c[(i + 1) % 3][2] - c[i][2]) * (x - c[i][0]) for i in range(3)]
            if min(side) < -1e-6 and max(side) > 1e-6:
                continue
            h = float(c[0][1] - ((x - c[0][0]) * n[0] + (z - c[0][2]) * n[2]) / n[1])
            if h >= y - 1 and (best is None or h < best):
                best = h
        return 0.0 if best is None else best
    return at


def start_line(unpacked, room, dx, dz):
    out, places, floor = [], T.starts(unpacked, room), floor_at(unpacked, room)
    if room in T.TWO_MEN:
        places = places[:2]     # (SYM refuses the room with 3 or more: the core then leaves its row out of those matches)
    for x, y, z, a in places:
        y = floor(x, y, z)      # (SYM's own: re/re_sym_world.md 3.2; in The World some stand past the platform's edge)
        s = '%.1f,%.1f,%g' % (dx - x, dz - z, deg(a + math.pi))   # (faces (-sin, -cos) of his yaw in both games)
        out.append(s + (',%.1f' % y if abs(y) > 0.5 else ''))
    return ';'.join(out)


def camera(unpacked, room, area, floor):
    """a place for the set-up picture: a corner of the room, looking at where the men start"""
    x, y, z = T.centre(unpacked, room)
    dx, dz = T.offset(os.path.join(unpacked, 'bg', 'stg_%04d' % room))
    cx, cz = dx - x, dz - z
    ex = area[0] + 12 if cx - area[0] > area[1] - cx else area[1] - 12
    ez = min(area[3] - 8, cz + 90)
    ex = max(cx - 90, min(cx + 90, ex))
    return (ex, floor - 38, ez), (cx, floor - 16, cz - 10), 58


def build(room, unpacked, pac11, work, mod):
    dx, dz = T.offset(os.path.join(unpacked, 'bg', 'stg_%04d' % room))
    os.makedirs(os.path.join(work, 'out'), exist_ok=True)
    if os.path.isdir(mod):
        shutil.rmtree(mod)
    os.makedirs(mod)
    bg78 = os.path.join(pac11, 'bg', 'bg78.pac')
    log = open(os.path.join(work, 'out', 'sym%d.log' % room), 'w', encoding='utf-8')
    note = lambda *a: print(*a, file=log)  # noqa: E731
    fake = os.path.join(work, 'out', 'fake_%d.pac' % room)
    recs, spans, behind = sym_stage.build(unpacked, room, bg78, fake, log=note)
    st = world_stage.build(bg78, os.path.join(mod, 'arena.pac'), [(fake, (dx, dz), None)], lit=True)
    if not any('halved 0 (' in ln for ln in st['log']):      # (world_stage.py halves pictures over 17 MiB and only notes it: Main, 27 Dec, never unasked)
        raise SystemExit(f'WARNING: {mod}: pictures made smaller, nothing of this set is to be used: ' + ' | '.join(st['log'][-2:]))
    os.remove(fake)
    note('\n'.join(st['log']))
    x0, x1, z0, z1 = st['areas'][0]
    if z0 < -590 or z1 > 590:
        say('warning: collision z %.0f .. %.0f' % (z0, z1))
    tmpl = hctp2jboy.template({i: s8.unpack(b) for i, b in s8.stage(bg78)[4]})
    hctp_light.matte_template(tmpl)
    fx = sym_fx.Pack(os.path.join(pac11, 'gm.pac'))
    spec, tex, lines, weapons, notes = props(unpacked, room, dx, dz, work, tmpl, coll=(recs, spans, final_index), fx=fx)
    note('\n'.join(notes))
    bank, keys, _, _ = bank_of(unpacked, pac11, [room], [12700])
    hctp_gimmick.build(os.path.join(pac11, 'gm.pac'), os.path.join(mod, 'gimmick.pac'), entry=T.gimmick_entry(room),
                       props=spec, textures=tex, bank=bank, keep_models=False, last_obj=1139, effects=fx.write())
    # (game sym: the room's own code is port/src/sym's; a core without it runs the room plain)
    lines = blow_lines(unpacked) + ['game sym', 'name ' + T.NAMES.get(room, str(room)).upper(), 'climbattr 1', 'comrides 0'] + (['behind ' + ' '.join(map(str, behind))] if behind else []) + lines + keys + [T.cam_line(unpacked, room, dx, dz), sym_stage.men_line(unpacked, room)]
    if room == 123:
        lines += sym_shots.train_lines(unpacked, dx, dz)
    lines += sym_shots.fixed_lines(unpacked, room, dx, dz) + sym_steps.lines(pac11, unpacked)
    names = {w[0] for w in weapons} | extra_weapons(os.path.join(unpacked, 'bg', 'stg_%04d' % room))
    lines += throw_lines(unpacked, pac11, [room], names)[room]
    open(os.path.join(mod, 'hctp.txt'), 'w', newline='\n').write('\n'.join(lines) + '\n')
    act_sources(mod, unpacked, [room], [12700])
    sym_weapon_motions.write_walk(mod, unpacked, pac11, [room], say)
    name = '%s (SYM)' % T.NAMES.get(room, 'Stage %d' % (room - 100))
    man = ['type=backstage', 'id=%s' % os.path.basename(mod), 'name=' + name, 'author=SYM port', 'version=0.1', NEEDS,
           'area=0', 'row=' + name, 'gimmick=' + T.gimmick_entry(room),
           'box=%.1f,%.1f,%.1f,%.1f' % ((x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2),
           'camera_height=45', 'hctp=%d' % room, 'weapons=' + (weapon_list(weapons)[0] or 'none'),
           'start=' + start_line(unpacked, room, dx, dz)]
    if names:
        man.append('load_weapons=' + ','.join(sorted(names)))
    open(os.path.join(mod, 'manifest.txt'), 'w', newline='').write('\r\n'.join(man) + '\r\n')
    note(sym_words.write(unpacked, mod, room) or "words/ written")
    sym_motion.root_in_pictures()
    vs_picture.CAMERAS[room] = camera(unpacked, room, st['areas'][0], T.centre(unpacked, room)[1])
    vs_picture.add(mod, pac11, room, say)
    return dict(room=room, name=name, objects=len(spec), weapons=len(weapons), offset=(dx, dz), notes=notes,
                files={n: os.path.getsize(os.path.join(mod, n)) for n in os.listdir(mod) if n.endswith('.pac')})


if __name__ == '__main__':
    sys.modules['build_room'] = sys.modules['__main__']     # (sym_weapons asks for it by name: else it got HCTP's file of that name)
    import discfs
    import sym_unpack
    iso, pac11, work, mods = sys.argv[1:5]
    rooms = [int(r) for r in sys.argv[5:]] or T.ORDER
    unpacked = os.path.join(work, 'unpacked')
    with discfs.open(iso) as d:
        sym_unpack.unpack(d, unpacked, rooms)
    for r in rooms:
        t0 = time.time()
        rep = build(r, unpacked, pac11, work, os.path.join(mods, 'sym%d' % r))
        print(json.dumps(rep), '%.0f s' % (time.time() - t0), flush=True)
