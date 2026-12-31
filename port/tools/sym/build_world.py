"""Several SYM rooms joined by SYM's gates -> one SvR 2011 backstage row mod (as hctp/build_world.py does for HCTP).

    py build_world.py <SYM disc image> <2011 pac folder> <work folder> <mods folder> [symworld|symcity|symwinter ...]

Rooms, names and package names: sym_tables.WORLDS; gates: sym_gates.py. All rooms lie one over the other in 2011's parking lot
(hctp_modding/40_doors_worlds.md 2.3). Writes a check of every gate to <work>/out/<world>.log."""
import json
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import numpy as np  # noqa: E402

import build_room as B  # noqa: E402
import hctp2jboy  # noqa: E402
import hctp_gimmick  # noqa: E402
import hctp_light  # noqa: E402
import svr08_stage as s8  # noqa: E402
import sym_fx  # noqa: E402
import sym_gates  # noqa: E402
import sym_shots  # noqa: E402
import sym_slobber  # noqa: E402
import sym_stage  # noqa: E402
import sym_steps  # noqa: E402
import sym_tables as T  # noqa: E402
import vs_picture  # noqa: E402
import world_stage  # noqa: E402

FIRST_OBJ, MAX_OBJ, BLOCK = 1000, 140, 20
FILE_MAX = 17 << 20


def floor_under(C, x, z, y):
    """the floor of triangles C (n x 3 x 3) nearest to height y at x, z (y points down), or None"""
    best = None
    for t in C:
        (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = t
        d = (z1 - z2) * (x0 - x2) + (x2 - x1) * (z0 - z2)
        if abs(d) < 1e-6:
            continue
        a = ((z1 - z2) * (x - x2) + (x2 - x1) * (z - z2)) / d
        b = ((z2 - z0) * (x - x2) + (x0 - x2) * (z - z2)) / d
        if a < -1e-6 or b < -1e-6 or a + b > 1 + 1e-6:
            continue
        h = a * y0 + b * y1 + (1 - a - b) * y2
        if best is None or abs(h - y) < abs(best - y):
            best = h
    return best


def build(name, unpacked, pac11, work, mod):
    if name in T.WORLDS:
        return build_as(name, T.WORLDS[name], unpacked, pac11, work, mod, MAX_OBJ)
    # (the way backstage's world: world_stage's two limits are HCTP's and the other worlds', so they are put back whatever happens)
    kept = world_stage.STOCK_MODELS, world_stage.ARENA_FILE_MAX
    try:
        world_stage.STOCK_MODELS, world_stage.ARENA_FILE_MAX = range(0, T.TRIP_MODELS), T.TRIP_FILE_MAX
        return build_as(name, T.TRIP_WORLDS[name], unpacked, pac11, work, mod, T.TRIP_OBJECTS, trip=True)
    finally:
        world_stage.STOCK_MODELS, world_stage.ARENA_FILE_MAX = kept


def build_as(name, world, unpacked, pac11, work, mod, max_obj, trip=False):
    row, entry, rooms = world
    out = os.path.join(work, 'out')
    os.makedirs(out, exist_ok=True)
    if os.path.isdir(mod):
        shutil.rmtree(mod)
    os.makedirs(mod)
    bg78 = os.path.join(pac11, 'bg', 'bg78.pac')
    log = open(os.path.join(out, name + '.log'), 'w', encoding='utf-8')
    note = lambda *a: print(*a, file=log)  # noqa: E731
    offs = [T.offset(os.path.join(unpacked, 'bg', 'stg_%04d' % r)) for r in rooms]
    fakes, coll, tris, behind = [], [], [], []
    for r, (dx, dz) in zip(rooms, offs):
        fake = os.path.join(out, 'wfake_%s_%d.pac' % (name, r))
        note('== room %d %s' % (r, T.NAMES[r]))
        recs, spans, w = sym_stage.build(unpacked, r, bg78, fake, upscale=2, log=note)
        behind.append(w)
        coll.append(np.array([s8.tri_corners(s8.hmd_move(q, s8.rot_matrix(180), np.array([dx, 0.0, dz]))) for q in recs]))
        fakes.append(fake)
        tris.append((recs, spans))
    st = world_stage.build(bg78, os.path.join(mod, 'arena.pac'), [(p, o, None) for p, o in zip(fakes, offs)], lit=True)
    if not any('halved 0 (' in ln for ln in st['log']):      # (world_stage.py halves pictures over 17 MiB and only notes it: Main, 27 Dec, never unasked)
        raise SystemExit(f'WARNING: {mod}: pictures made smaller, nothing of this set is to be used: ' + ' | '.join(st['log'][-2:]))
    for p in fakes:
        os.remove(p)
    note('\n'.join(st['log']))
    # (2011's own call that shows and hides stage models, sub_8252FF40, always passes over these two: they would be seen in every room. hctp-core, 27 Dec)
    if stuck := [t for t in st['log'] if '->174 ' in t or '->178 ' in t]:
        raise SystemExit('%s: stage models 174 and 178 must stay empty, put the rooms in another order: %s' % (name, '; '.join(stuck)))
    acts = T.own_acts(rooms, lambda r: B.has_people(unpacked, r) or bool(B.gimmick_keys(os.path.join(unpacked, 'bg', 'stg_%04d' % r), 0)))
    bank, keys, fades, frames = B.bank_of(unpacked, pac11, rooms, acts)
    tmpl = hctp2jboy.template({i: s8.unpack(b) for i, b in s8.stage(bg78)[4]})
    hctp_light.matte_template(tmpl)
    fx = sym_fx.Pack(os.path.join(pac11, 'gm.pac'))
    spec, tex, text, first_weapons, drops, report, doors = [], {}, [], '', set(), [], {}
    for k, r in enumerate(rooms):
        dx, dz = offs[k]
        gates = sym_gates.of_room(unpacked, r, rooms)
        o0 = FIRST_OBJ + len(spec)
        got, t, lines, weapons, notes = B.props(unpacked, r, dx, dz, work, tmpl, 100 + len(spec), 'p%d' % k, acts[k], gates,
                                                 (*tris[k], lambda i, t0=st['starts'][k]: B.final_index(t0 + i)), fx, True)
        spec += got
        tex.update(t)
        note('\n'.join(['== objects of %d: %d' % (r, len(got))] + notes))
        x0, x1, z0, z1 = st['areas'][k]
        if z0 < -590 or z1 > 590:
            note('WARNING collision z %.0f .. %.0f' % (z0, z1))
        t0, t1 = st['starts'][k], (st['starts'][k + 1] if k + 1 < len(rooms) else st['triangles'])
        text.append('room %d %d %d %d %d %d %.1f %.1f %.1f %.1f %d %d 1 0' % (
            r, BLOCK * k, BLOCK * k + BLOCK - 1, o0, FIRST_OBJ + len(spec) - 1, acts[k], x0, x1, z0, z1, B.final_index(t0),
            B.final_index(t1 - 1)))
        text += ['game sym', 'name ' + T.NAMES[r].upper()]
        if behind[k]:     # (docs/sym_modding/50_camera.md 12)
            text.append('behind ' + ' '.join(str(BLOCK * k + i) for i in behind[k]))
        for g in gates:
            leaf = sym_gates.model_of(os.path.join(unpacked, 'bg', 'stg_%04d' % r), g[1]) if g[0] == g[1] else None
            line, spots = sym_gates.lines(g, dx, dz, frames, fades, leaf)
            text.append(line)
            w = line.split()
            text += sym_shots.lines(unpacked, g[0], [float(v) for v in w[3:6]], float(w[7]), int(w[6]), int(w[-1]))
            doors[g[0]] = g[4]
            y = g[2][1]
            flat = not any(floor_under(coll[k], *c, 0) is not None for c in spots)   # (no floor triangles: 2011's own at 0)
            bad = []
            for i, (sx, sz) in enumerate(spots):
                h = 0.0 if flat else floor_under(coll[k], sx, sz, y)
                if h is None or abs(h - y) > 5:
                    bad.append('%d:%s' % (i, 'no floor' if h is None else 'floor %.1f' % h))
            note('gate %d -> %d, act %d, at %.1f %.1f %.1f: %s' % (
                g[0], g[4], g[5], dx - g[2][0], y, dz - g[2][2], 'places ' + ', '.join(bad) if bad else 'all 8 places on the floor'))
            if bad:
                report.append('gate %d: %s' % (g[0], ', '.join(bad)))
        text += lines
        line, spawns = B.weapon_list(weapons)
        if k == 0:
            first_weapons = line
        text += spawns          # (the first room's too: a match can start in another one, sym_rows.py. The game drops those of the room it starts in)
        drops |= {str(w[0]) for w in weapons} | B.extra_weapons(os.path.join(unpacked, 'bg', 'stg_%04d' % r))
        text += [T.cam_line(unpacked, r, dx, dz), sym_stage.men_line(unpacked, r)]
        if r == 123:            # (the train's two camera trips)
            text += sym_shots.train_lines(unpacked, dx, dz)
        text += sym_shots.fixed_lines(unpacked, r, dx, dz)     # (the fixed cameras of big moves)
        if k == 0:              # (one list for all rooms, under a room of ours: the game's code reads it there)
            text += sym_steps.lines(pac11, unpacked)
        report += ['%d %s' % (r, n) for n in notes]
    # (a gate to a missing gate would hang the match: hctp_modding/40 3.2)
    for g, to in doors.items():
        if to not in doors:
            raise SystemExit('gate %d leads to %d, which is not in this world' % (g, to))
    if len(spec) > max_obj:
        raise SystemExit('%s: %d objects, and there are only %d object numbers (from 1000 on). Nothing was written; the world needs fewer rooms or more '
                         'models in one object (build_room.stacked)' % (name, len(spec), max_obj))
    thrown = B.throw_lines(unpacked, pac11, rooms, drops)
    text = [t for s in text for t in [s] + (thrown[int(s.split()[1])] if s.startswith('room ') else [])]
    text = B.blow_lines(unpacked) + ['climbattr 1', 'comrides 0'] + text + keys
    open(os.path.join(mod, 'hctp.txt'), 'w', newline='\n').write('\n'.join(text) + '\n')
    hctp_gimmick.build(os.path.join(pac11, 'gm.pac'), os.path.join(mod, 'gimmick.pac'), entry=entry, props=spec, textures=tex,
                       bank=bank, keep_models=False, first_obj=FIRST_OBJ, last_obj=FIRST_OBJ + max_obj - 1, effects=fx.write())
    B.act_sources(mod, unpacked, rooms, acts)
    B.sym_weapon_motions.write_walk(mod, unpacked, pac11, rooms, B.say)     # (how a man walks with a shared weapon: armed_walk.ymb)
    if fx.left:
        report.append('no effect number left for ' + ', '.join(map(str, fx.left)))
    x0, x1, z0, z1 = st['areas'][0]
    man = ['type=backstage', 'id=%s' % os.path.basename(mod), 'name=' + row, 'author=SYM port', 'version=0.1', B.NEEDS,
           'area=0', 'row=' + row, 'gimmick=' + entry,
           'box=%.1f,%.1f,%.1f,%.1f' % ((x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2),
           'camera_height=45', 'hctp=%d' % rooms[0], 'weapons=' + (first_weapons or 'none'),
           'start=' + B.start_line(unpacked, rooms[0], *offs[0])]
    if trip:                # (no row in the menu: hctp-doors' side of the game reads it)
        man.append('access_only=1')
    if drops:
        man.append('load_weapons=' + ','.join(sorted(drops)))
    open(os.path.join(mod, 'manifest.txt'), 'w', newline='').write('\r\n'.join(man) + '\r\n')
    if set(sym_slobber.COURSE) <= set(rooms) and not trip:       # (Slobber Knocker ANYWHERE: for one player offline, a disc without readable tables gets its rooms all the same)
        try:
            sym_slobber.write(unpacked, mod)
        except SystemExit as e:
            report.append("no slobber.txt: %s" % e)
    bad = B.sym_words.write(unpacked, mod, rooms[0])     # (the words at a match's end: Slobber Knocker, I QUIT)
    if bad:
        report.append(bad)
    B.sym_motion.root_in_pictures()
    vs_picture.CAMERAS[rooms[0]] = B.camera(unpacked, rooms[0], st['areas'][0], T.centre(unpacked, rooms[0])[1])
    vs_picture.add(mod, pac11, rooms[0], B.say)
    size = os.path.getsize(os.path.join(mod, 'arena.pac'))
    return dict(world=name, rooms=list(rooms), objects=len(spec), of=max_obj, gates=len(doors), effects=fx.next - sym_fx.FIRST, triangles=st['triangles'],
                arena_mb=round(size / 1048576, 1), of_mb=round(world_stage.ARENA_FILE_MAX / 1048576, 1), textures=st['log'][-2], notes=report,
                gimmick_mb=round(os.path.getsize(os.path.join(mod, 'gimmick.pac')) / 1048576, 1))


if __name__ == '__main__':
    import discfs
    import sym_unpack
    iso, pac11, work, mods = sys.argv[1:5]
    names = sys.argv[5:] or list(T.WORLDS)
    unpacked = os.path.join(work, 'unpacked')
    with discfs.open(iso) as d:
        sym_unpack.unpack(d, unpacked, sorted({r for n in names for r in {**T.WORLDS, **T.TRIP_WORLDS}[n][2]}))
    for n in names:
        t0 = time.time()
        print(json.dumps(build(n, unpacked, pac11, work, os.path.join(mods, n)), indent=1), '%.0f s' % (time.time() - t0), flush=True)
