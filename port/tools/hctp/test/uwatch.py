"""uwatch.py - watch.py's checks on the core's per-update fighter log (<run>/hctp_updates.log, ulog.py), every update.

The user's own faults (HCTP_FULL_PLAN.md), each a flag kind:
  fall      - from on his feet (stance / idle / walk / run) to down (pose lyingup / lyingdown / down / fall) with no
              partner, no attack mask on him, nobody within 15, and no "note" event in the 30 updates before
  wall      - his feet line between two updates, at knee and chest height, crosses a live wall triangle of the room
  frozen    - one act held 600 updates (10 s) or more while not on his feet (an act started again - its frame goes back -
              counts anew); lying counts only past 900 (15 s) with the down timer (+1760) at 0; an act
              the act player runs (ap=) is judged by its own limit instead ("hit its time limit" notes are faults)
  climb     - a walk-in climb on a run-only byte (E2, E3, DC, DE - core c60eda7a); pose turns to climb with his facing more than 45 deg off the wall's inward normal (n= when he touched
              a wall that update or the one before, else the nearest wall triangle of the HMD)
  mid-air   - on his feet above the ground (y < -3) with no floor triangle under him (checked every 15 updates)
  in-prop   - an HCTP room act (pose roomact / pairdrive / pairdriven, or act 12500-13999) ends and he stands in a live
              prop's box (hctp.txt box=); also every "free place: ... in a wall" note
  teleport  - more than 15 in one update (info: an act's placement, a door)
  standoff  - AI runs only (summary.json mode ai): both fighters on their feet in idle / stance, more than 8 apart and
              not closing in by 3 or more, for over 20 s (1200 updates) - a frozen pair (coordinator, 17 Dec: b3 212)
  sweep     - the core's own "sweep:" notes (a strike or reaction put back in front of a wall: info; a wall crossing
              within 3 updates of one is info too)
Yaw convention: a fighter at yaw y faces (-sin y, -cos y) - measured 17 Dec (r2_calib): walking +x he had yaw
-1.75, walking +z yaw -3.1, and a strike turned him to the opponent at yaw 1.92 = atan2(-dx, -dz).
"""
import math
import re

import numpy as np

import roomdata as R
import ulog

FEET = {'stance', 'idle', 'walk', 'run', 'whiprun'}
DOWN = {'lyingup', 'lyingdown', 'down', 'fall'}
ROOMACT = {'roomact', 'pairdrive', 'pairdriven'}
HCTP_ACTS = range(12500, 14000)


def run(run_dir, m, only=None, world_room=None):
    import watch   # (geometry helpers)
    ups, events = ulog.read(run_dir)
    order = sorted(ups)
    notes, flags = [], []
    if not order:
        return None
    gone_at = props_gone_frames(run_dir, events)
    ev_frames = np.array(sorted(u for u, _ in events)) if events else np.zeros(0)

    cache = {}

    def geo(rn):
        if rn not in cache:
            world = len(m.rooms) > 1
            mask = R.room_tris(m, rn if world else None)
            idx = np.nonzero(mask)[0]
            C, N = m.tris[mask], m.normals[mask]
            w = np.abs(N[:, 1]) < 0.5
            props = [p for r in m.rooms if not world or r.get('number') == rn for p in r['props'] if p.get('box') and p['tris']]
            cache[rn] = (C[w], N[w], idx[w], C[~w], props)
        return cache[rn]

    def flag(kind, u, i, d, text, sev='fault'):
        if only is not None and i is not None and i != only:
            return
        pos = d.get('pos') if d else None
        flags.append(dict(kind=kind, sev=sev, clock=u, t=round(u / 60.0, 2), person=i,
                          pos=[round(float(v), 1) for v in pos] if isinstance(pos, tuple) else None, text=text))

    striker = {}   # (fighter -> update of a "not knocked over by what he hit" note: he must not get 12515 / 12516)
    for u, text in events:
        mm = re.match(r'fighter (\d+) not knocked over by what he hit', text)
        if mm:
            striker[int(mm.group(1))] = u
        # (run-only climb bytes, core c60eda7a: E3 basin rim, E2 water, DC / DE through-walls never climb on a walk-in)
        mm = re.match(r'climb: fighter (\d+) walked into it attr (E2|E3|DC|DE)\b', text)
        if mm:
            flag('climb', u, int(mm.group(1)), None, 'a walk-in climbed a run-only wall (attr %s): %s' % (mm.group(2), text))
        # (the core's own climb notes, build 2: "climb: fighter N ... wall normal (nx nz) -> act K, yaw Y (was Y0)":
        # he must then face the wall - yaw = atan2(nx, nz) with forward (-sin y, -cos y))
        mm = re.match(r'climb: fighter (\d+) .*wall normal \(([-\d.]+) ([-\d.]+)\) -> act (\d+), yaw ([-\d.]+)', text)
        if mm:
            nx, nz, yaw = float(mm.group(2)), float(mm.group(3)), float(mm.group(5))
            # (a climb facing the wall: yaw = atan2(nx, nz) - 2011's rule, which the core keeps for climbs (5eb1ced5))
            want = math.atan2(nx, nz)
            off = abs((yaw - want + math.pi) % (2 * math.pi) - math.pi)
            if math.degrees(off) > 45:
                flag('climb', u, int(mm.group(1)), None, 'climb note: yaw %.2f, the wall wants %.2f (%.0f deg off): %s' % (
                    yaw, want, math.degrees(off), text))
    # (the core's sweep, d40f5edf: "sweep: fighter N act A (pose) crossed a wall ... back D to (x z)" - it caught a crossing
    # and put him back: our own crossing flag in the 3 updates around it is that one, so info, and the note is counted)
    swept = {}
    for u, text in events:
        mm = re.match(r'sweep: fighter (\d+) ', text)
        if mm:
            swept.setdefault(int(mm.group(1)), []).append(u)
            flag('sweep', u, int(mm.group(1)), None, text, 'info')
    for u, text in events:   # (the act player's own verdicts)
        if 'hit its time limit' in text:
            flag('frozen', u, None, None, 'act player: ' + text)
        elif 'free place:' in text and 'in a wall' in text:
            flag('in-prop', u, None, None, 'act player: ' + text, 'warn')   # (it then pushes him free)

    state = {}
    for u in order:
        row = ups[u]
        for i, d in row.items():
            p = d.get('pos')
            if not isinstance(p, tuple) or len(p) < 3:
                continue
            p = np.array(p[:3])
            act, pose = d.get('act'), d.get('pose') or 'unknown'
            walls, wn, wid, floors, props = geo(d.get('room', world_room) if len(m.rooms) > 1 else None)
            st = state.setdefault(i, dict(prev=None, act=act, since=u, pose=pose, unsup=0, n=None, n_at=-9))
            if isinstance(d.get('n'), tuple) and d.get('att'):
                st['n'], st['n_at'] = d['n'], u
            others = [np.linalg.norm((np.array(o['pos'][:3]) - p)[[0, 2]]) for j, o in row.items()
                      if j != i and isinstance(o.get('pos'), tuple)]
            near = min(others) if others else 1e9
            prev = st['prev']
            if prev is not None:
                pp, pact = prev
                step = np.linalg.norm((p - pp)[[0, 2]])
                if step > 15:
                    flag('teleport', u, i, d, 'moved %.0f in one update (act %s -> %s)' % (step, pact, act), 'info')
                elif step > 0.01 and len(walls) and d.get('col', 1) and not d.get('nostage') and not d.get('pass'):
                    for h in (8.0, 16.0):
                        hit = watch.seg_tri(pp - (0, h, 0), p - (0, h, 0), walls)
                        if len(hit):
                            t_ = int(wid[hit[0]])
                            op = next((pr for r in m.rooms for pr in r['props'] if t_ in pr['tris']), None)
                            if op and gone_at.get(op['name'], 1 << 30) <= u:
                                break
                            inact = pose in ROOMACT or pose == 'climb' or act in HCTP_ACTS or \
                                any(abs(u - k) <= 3 for k in swept.get(i, ()))
                            flag('wall', u, i, d, 'crossed %s (HMD tri %d) at height %.0f, act %s -> %s, pose %s' % (
                                op['name'] + ' ' + op['kind'] if op else 'a room wall', t_, h, pact, act, pose),
                                'info' if inact else 'fault')
                            break
            # a striker the core spared must not get the hit reaction
            if i in striker and 0 <= u - striker[i] <= 30 and act in (12515, 12516):
                flag('fall', u, i, d, 'got hit reaction %s %d updates after "not knocked over by what he hit"' % (act, u - striker[i]))
                del striker[i]
            # down with no cause
            if pose in DOWN and st['pose'] in FEET:
                partner = d.get('partner', -1)
                recent = len(ev_frames) and ((ev_frames >= u - 30) & (ev_frames <= u)).any()
                if partner in (-1, None) and not d.get('mask') and near > 15 and not recent:
                    flag('fall', u, i, d, 'went down (pose %s -> %s, act %s, prev %s) with no partner, no attack mask, '
                         'nobody within 15 (nearest %.0f), no event in 30 updates' % (st['pose'], pose, act, d.get('prev'), near))
            # climb start: facing against the wall
            if pose == 'climb' and st['pose'] != 'climb' and d.get('yaw') is not None:
                climb_check(flag, u, i, d, p, walls, wn, st['n'] if u - st['n_at'] <= 2 else None)
            # (the same act started again - its frame went back - is a new act: the CPU repeats moves, 7400 x5 in a row)
            restart = act == st['act'] and d.get('t') is not None and st.get('t') is not None and d['t'] < st['t'] - 1
            st['t'] = d.get('t')
            # (lying with the down timer +1760 still counting is 2011 waiting on purpose - a long knock-out - not frozen)
            if pose in DOWN and (d.get('down') or 0) > 0:
                st['since'] = u
            # act changes: frozen, end of a room act inside a prop
            if act != st['act'] or restart:
                held = u - st['since']
                if st['pose'] not in FEET and d.get('ap') in (None, '-'):
                    lim = 900 if st['pose'] in DOWN else 600
                    if held >= lim:
                        flag('frozen', st['since'], i, d, 'held act %s (pose %s) for %d updates (%.1f s)' % (
                            st['act'], st['pose'], held, held / 60))
                if (st['pose'] in ROOMACT or st['act'] in HCTP_ACTS) and pose not in ROOMACT:
                    for pr in props:
                        if gone_at.get(pr['name'], 1 << 30) <= u:
                            continue
                        x0, x1, y0, y1, z0, z1 = pr['box']
                        if x0 + 1 < p[0] < x1 - 1 and z0 + 1 < p[2] < z1 - 1 and p[1] > y0 + 2:
                            flag('in-prop', u, i, d, 'act %s ended inside %s (%s)' % (st['act'], pr['name'], pr['kind']))
                st['act'], st['since'] = act, u
            # mid-air on his feet
            # (sup = +457 bit 0 is "pushed up this frame": never set for a man standing still - 17 Dec run, 3497 idle
            # updates all 0 - so it can't say "supported"; the floor triangles do)
            if pose in FEET and u > 120:
                if p[1] < -3 and len(floors) and u % 15 == 0 and watch.floor_under(p, floors) is None:
                    flag('mid-air', u, i, d, '%.0f up on his feet (pose %s) with no floor triangle under him' % (-p[1], pose), 'warn')
            st['pose'] = pose
            st['prev'] = (p, act)
    standoff(run_dir, ups, order, flag)
    for i, st in state.items():
        held = order[-1] - st['since']
        if st['pose'] not in FEET and held >= (900 if st['pose'] in DOWN else 600):
            flag('frozen', st['since'], i, None, 'held act %s (pose %s) for %d updates until the end' % (st['act'], st['pose'], held))
    return dict(updates=len(order), notes=notes, flags=flags)


def standoff(run_dir, ups, order, flag, secs=20.0):
    import json
    import os
    try:
        mode = json.load(open(os.path.join(run_dir, 'summary.json'), encoding='utf-8-sig')).get('mode')
    except (OSError, ValueError):
        mode = None
    if mode != 'ai':
        return
    start = None

    def close(u_end):
        if start and u_end - start[0] > secs * 60:
            u0, d0, p0, p1 = start
            flag('standoff', u0, None, None, 'both on their feet, idle, %.0f apart and not closing in for %.1f s (u %d-%d): '
                 'fighter 0 at (%.1f %.1f %.1f), fighter 1 at (%.1f %.1f %.1f)' % (
                     d0, (u_end - u0) / 60, u0, u_end, *p0, *p1))

    for u in order:
        a, b = ups[u].get(0), ups[u].get(1)
        if not a or not b or a.get('pos') is None or b.get('pos') is None:
            continue
        pa, pb = a['pos'], b['pos']
        dist = math.hypot(pa[0] - pb[0], pa[2] - pb[2])
        idle = a.get('pose') in ('idle', 'stance') and b.get('pose') in ('idle', 'stance') and dist > 8
        if idle and start is not None and dist > start[1] - 3:
            continue
        close(u)
        start = (u, dist, tuple(pa), tuple(pb)) if idle else None
    close(order[-1])


def climb_check(flag, u, i, d, p, walls, wn, touched):
    yaw = float(d['yaw'])
    # (climbs use the game's own facing (core 5eb1ced5): yaw y faces (-sin y, -cos y), into the wall = atan2(nx, nz))
    face = np.array([-math.sin(yaw), 0.0, -math.cos(yaw)])
    if touched is not None and (abs(touched[0]) + abs(touched[2])) > 0.1:
        nn, src = np.array(touched[:3]), 'touched n'
    elif len(walls):
        cen = walls.mean(1)
        k = int(np.argmin(np.linalg.norm((cen - p)[:, [0, 2]], axis=1)))
        nn, src = wn[k], 'nearest wall'
    else:
        return
    inward = -np.array([nn[0], 0.0, nn[2]])
    if np.linalg.norm(inward) < 1e-6:
        return
    inward /= np.linalg.norm(inward)
    ang = math.degrees(math.acos(max(-1.0, min(1.0, float(face @ inward)))))
    if ang > 45:
        flag('climb', u, i, d, 'climb (act %s) starts facing %.0f deg off the wall (%s)' % (d.get('act'), ang, src))


def props_gone_frames(run_dir, events):
    """{prop name: update} when its collision went (knocked over, torn down, triangles out). Those lines are only in
    game.log (no frame there): each gets the frame of the last note before it that game.log also has"""
    import os
    import re
    note_frame = {}
    for u, t in events:
        note_frame.setdefault(t.strip(), u)
    out, cur = {}, 0
    log = os.path.join(run_dir, 'game.log')
    if not os.path.exists(log):
        return out
    for line in open(log, encoding='utf-8', errors='replace'):
        if '] hctp: ' not in line:
            continue
        t = line.split('] hctp: ', 1)[1].strip()
        if t in note_frame:
            cur = note_frame[t]
            continue
        m = re.match(r'(\S+): \d+ collision triangles out|(\S+) knocked over|fighter \d+ tears (\S+) down|(\S+) falls$', t)
        if m:
            out.setdefault(next(g for g in m.groups() if g), cur)
    return out
