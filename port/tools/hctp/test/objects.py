"""objects.py - HCTP's own object lists for a room against what the converted mod has.

    py objects.py <room 30-36> [--mod <item or folder>] [--md | --compact]

Lists, each with the place in 2011's coordinates (x' = -x + dx, z' = -z + dz):
  stage models  (stg_00NN/*.yobj < 1000 and their 50001 flags) -> which parking model id took them (hctp_fake56) or
                why not (e = events only, w = move camera only, a + l(..) = HCTP's light-motion layers)
  placements    (50100/10000: type < 100 particle emitters, >= 100 gimmick tags with their GMMC_GOBJ class)
                -> the hctp.txt prop that carries the tag, else "not converted"
  props         (50101 models) -> used by a converted prop or not
  50000 points  (weapons 'w', move points / gates 'm', others) -> a manifest weapons= / hctp.txt weapon within 4,
                a door line, or nothing
This is the data side; whether each shows right in the game is a look at the shots (baseline.md).
"""
import argparse
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import roomdata as R  # noqa: E402


def audit(room, mod=None):
    import hctp_fake56
    import hctp_props
    m = R.load_mod(mod or 'hctp%d' % room)
    rr = [r for r in m.rooms if r.get('number') in (None, room)] or m.rooms
    props = [p for r in rr for p in r['props']]
    st = R.stage_dir(room)
    out = dict(room=room, mod=m.item, models=[], placements=[], props=[], points=[])
    # stage models
    fl = R.hctp_flags(room)
    try:
        table = hctp_fake56.room_table(st)
    except SystemExit as e:
        table = {}
    took = {h: fid for fid, (hids, f_) in table.items() for h in hids}
    for i in R.hctp_models(room):
        f_ = fl.get(i, 'n (unlisted)')
        if i >= 100:
            why = 'not a room model (id >= 100: kept by HCTP for events / props)'
        elif i in took:
            why = 'parking model %d' % took[i]
        elif 'e' in f_.split():
            why = 'left out: e (events only)'
        elif 'w' in f_.split():
            why = 'left out: w (move camera only)'
        elif 'a' in f_.split() and 'l(' in f_:
            why = 'left out: a + light motion'
        else:
            why = 'NOT CONVERTED'
        out['models'].append(dict(id=i, flags=f_, to=why))
    wpn = []
    for w in m.manifest.get('weapons', '').split(';'):
        v = w.split(',')
        if len(v) >= 4 and v[0] not in ('', 'none'):
            wpn.append((R.weapon_model(v[0]), float(v[1]), float(v[2]), float(v[3])))
    for r in rr:
        for w in r['weapons']:
            wpn.append((w['model'], *w['pos']))
    # placements
    tags = R.hctp_tags(room)
    for p in R.hctp_placements(room):
        pos, a = R.to_2011(room, *p['pos'], p['ry'])
        kind = tags.get(p['type'], (None, []))[0]
        if p['type'] < 100:
            to = 'NOT PORTED (HCTP particle emitter)'
            mine = [q for q in props if q['kind'] == 'puff' and abs(q['pos'][0] - pos[0]) < 3 and abs(q['pos'][2] - pos[2]) < 3]
            if mine:
                to = 'particle %d: stand-in %s (%d moved models)' % (p['type'], mine[0]['name'], len(mine))
        else:
            hit = [q for q in props if q['hid'] == p['type']]
            wnear = [x for x in wpn if math.hypot(x[1] - pos[0], x[3] - pos[2]) < 4 and abs(x[2] - pos[1]) < 8]
            if hit:
                to = ', '.join('%s %s' % (q['name'], q['kind']) for q in hit)
            elif wnear:
                to = 'weapon model %s (manifest weapons= / hctp.txt weapon)' % wnear[0][0]
            elif kind in hctp_props.KINDS:
                to = 'class known, no prop line (no model / no rest collision: code-only place)'
            else:
                to = 'NOT CONVERTED (class %s)' % kind
        out['placements'].append(dict(index=p['index'], type=p['type'], kind=kind, name=R.KIND_NAMES.get(kind, ''),
                                      pos=[round(v, 1) for v in pos], ry=round(a, 2), to=to))
    # 50101 prop models
    used = set()
    try:
        for pr in hctp_props.props(st, room):
            used.update(pr['models'])
    except Exception as e:
        print('props:', e, file=sys.stderr)
    for mid in R.hctp_prop_models(room):
        users = [t for t, (k, pp) in tags.items() if mid in [int(x) for x in pp]]
        out['props'].append(dict(id=mid, used=mid in used, tags=users[:6]))
    # 50000 points
    doors = [d for r in m.rooms for d in r['doors']]
    for w in R.hctp_weapons(room):
        pos, a = R.to_2011(room, *w['pos'])
        near = [x for x in wpn if math.hypot(x[1] - pos[0], x[3] - pos[2]) < 4]
        dr = [d for d in doors if d['id'] == w['id']]
        if dr:
            to = 'door %d -> %d (worlds)' % (dr[0]['id'], dr[0]['to'])
        elif w['flag'] == 'm':
            to = 'gate (worlds only; single room: none)'
        elif near:
            to = 'weapon model %s' % near[0][0]
        else:
            to = 'nothing at this place'
        out['points'].append(dict(id=w['id'], flag=w['flag'], extra=w['extra'], pos=[round(v, 1) for v in pos], to=to))
    return out


def md(a):
    L = ['### Room %d (%s): HCTP\'s lists' % (a['room'], a['mod']), '',
         '| stage model | 50001 flags | converted |', '|---|---|---|']
    L += ['| %05d | %s | %s |' % (x['id'], x['flags'], x['to']) for x in a['models']]
    L += ['', '| 50100 # | type | class | 2011 place (x y z), yaw | converted |', '|---|---|---|---|---|']
    L += ['| %d | %d | %s %s | %s, %.2f | %s |' % (x['index'], x['type'], x['kind'], x['name'], ' '.join('%.0f' % v for v in x['pos']), x['ry'], x['to'])
          for x in a['placements']]
    L += ['', '| 50101 model | used at rest | tags naming it |', '|---|---|---|']
    L += ['| %d | %s | %s |' % (x['id'], 'yes' if x['used'] else 'no', ','.join(map(str, x['tags']))) for x in a['props']]
    L += ['', '| 50000 id | flag | 2011 place | converted |', '|---|---|---|---|']
    L += ['| %d | %s | %s | %s |' % (x['id'], x['flag'], ' '.join('%.0f' % v for v in x['pos']), x['to']) for x in a['points']]
    return '\n'.join(L)


def compact(a):
    """one room, short: the stage models and points in lines, the placements grouped by type / class / result"""
    from collections import OrderedDict
    room = a['room']
    L = ["#### Room %d: HCTP's lists against the mod (`py objects.py %d --md` for every row)" % (room, room), '']
    conv = [m for m in a['models'] if m['to'].startswith('parking')]
    out = [m for m in a['models'] if not m['to'].startswith('parking')]
    L.append('- Stage models (stg_%04d *.yobj < 1000, 50001 flags): %d of %d converted; left out: %s' % (
        room, len(conv), len(a['models']), '; '.join('%05d %s' % (m['id'], m['to'].replace('left out: ', '')) for m in out) or 'none'))
    w = [p for p in a['points'] if p['flag'] != 'm']
    g = [p for p in a['points'] if p['flag'] == 'm']
    L.append('- 50000 points: %d weapon spots (%s); %d gates (%s: doors in the worlds only)' % (
        len(w), '; '.join('%d: %s' % (p['id'], p['to']) for p in w) or '-', len(g), ', '.join('%d' % p['id'] for p in g) or '-'))
    unused = [p for p in a['props'] if not p['used']]
    L.append('- 50101 prop models: %d of %d placed at rest; not placed: %s' % (
        len(a['props']) - len(unused), len(a['props']), ', '.join('%d' % p['id'] for p in unused) or 'none'))
    L += ['', '| 50100 type | class | n | 2011 place (first ones) | converted to |', '|---|---|---|---|---|']
    grp = OrderedDict()
    for p in a['placements']:
        grp.setdefault((p['type'], p['kind'], p['name'], p['to']), []).append(p)
    for (t, k, n, to), ps in grp.items():
        places = '; '.join('%.0f %.0f %.0f' % tuple(p['pos']) for p in ps[:3]) + (' ...' if len(ps) > 3 else '')
        L.append('| %d | %s %s | %d | %s | %s |' % (t, k if k is not None else 'emitter', n, len(ps), places, to))
    return '\n'.join(L) + '\n'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('room', type=int)
    ap.add_argument('--mod')
    ap.add_argument('--md', action='store_true')
    ap.add_argument('--compact', action='store_true', help='grouped, short (baseline.md)')
    a = ap.parse_args()
    r = audit(a.room, a.mod)
    if a.compact:
        print(compact(r))
        return
    if a.md:
        print(md(r))
        return
    for k in ('models', 'placements', 'props', 'points'):
        print('==', k)
        for x in r[k]:
            print('  ', x)


if __name__ == '__main__':
    main()
