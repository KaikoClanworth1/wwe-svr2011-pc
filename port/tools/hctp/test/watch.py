"""watch.py - flags what goes wrong with the wrestlers in a room.ps1 run.

    py watch.py <run folder> [--mod <item or mod folder>] [--room <n>] [--only <person>] [--json out.json] [--dumps]

When the run has the core's per-update fighter log (<run>/hctp_updates.log, ulog.py), the checks of uwatch.py run on it, every
update (the user's faults: fall with no cause, wall, frozen act, climb facing, mid-air, ending in a prop); --dumps
forces the older state-dump checks below.

Reads the run's state_clock_<n>.json dumps (dbg_state_clock: every few match frames, each person's position,
motion and root - room.ps1 asks for one every -StateEvery frames) and the room's collision (arena.pac HMD 1004) and
props (hctp.txt), and flags:
  fall      - the height drops more than 6 between samples (y is down) outside an HCTP act, or a motion that is
              not standing / walking / running starts while the other wrestler is more than 25 away
  wall      - the line between two samples, at knee and chest height, crosses a wall triangle of the room
  in-prop   - the position is inside a prop's solid box (hctp.txt box=), below its top
  no-floor  - no floor triangle under him (left the room) / outside the manifest's fight box
  frozen    - same motion (not standing / stance) and the same place for 5 s or more
  stuck     - the two within 4 of each other for 6 s or more
  teleport  - more than 15 in one sample (an act's placement or a door: listed, not a fault by itself)
What the dumps lack (a better log needs them, per frame, from the game): the yaw (+276 isn't kept by the backstage
walk), the motion's frame, the touched collision attribute (+455) and triangle, whether he is lying / airborne, the
attacker of a knock-down, and which room of a world is current (here: the log's "now in room" lines by file time).
"""
import argparse
import glob
import json
import os
import re
import sys
from datetime import datetime

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import roomdata as R  # noqa: E402

# (on his feet: stance 1700-1859, walk 70-77 and the backstage walk 20500, run 50/51 - act 0 is LYING face up,
# 20-48 getting up: re_fighter_2011.md section 0)
STANDING = set(range(1700, 1860)) | set(range(70, 78)) | {20500, 50, 51}
HCTP_ACTS = range(12500, 14000)


def is_act(m):
    return m in HCTP_ACTS


def load_states(run):
    files = sorted(glob.glob(os.path.join(run, 'state_clock_*.json')),
                   key=lambda p: int(re.search(r'_(\d+)\.json$', p).group(1)))
    out = []
    for p in files:
        try:
            j = json.load(open(p, encoding='utf-8'))
        except Exception:
            continue
        clock = int(re.search(r'_(\d+)\.json$', p).group(1))
        ppl = {}
        for q in j.get('people', []):
            # (root = the feet, on the floor; position = the body, ~10 up)
            if 'root' in q or 'position' in q:
                ppl[q['index']] = (np.array(q.get('root') or q['position'], float), q.get('motion'), q.get('name'))
        out.append(dict(clock=clock, t=clock / 60.0, mtime=os.path.getmtime(p), people=ppl, fps=j.get('fps')))
    return out


def room_changes(run):
    """[(file time, room)] from game.log's "hctp: now in room N" lines (worlds)"""
    log = os.path.join(run, 'game.log')
    out = []
    if not os.path.exists(log):
        return out
    for line in open(log, encoding='utf-8', errors='replace'):
        m = re.search(r'^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+)\].*hctp: now in room (\d+)', line)
        if m:
            try:
                ts = datetime.strptime(m.group(1)[:26], '%Y-%m-%d %H:%M:%S.%f').timestamp()
            except ValueError:
                continue
            out.append((ts, int(m.group(2))))
    return out


def props_gone(run):
    """{prop name: file time} from game.log's "hctp: <prop>: N collision triangles out" / "<prop> knocked over" /
    "tears <prop> down" lines - its box no longer counts after that"""
    log = os.path.join(run, 'game.log')
    out = {}
    if not os.path.exists(log):
        return out
    for line in open(log, encoding='utf-8', errors='replace'):
        m = re.search(r'^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+)\].*hctp: (?:(\S+): \d+ collision triangles out|(\S+) knocked over|fighter \d+ tears (\S+) down|(\S+) falls)', line)
        if m:
            name = m.group(2) or m.group(3) or m.group(4) or m.group(5)
            try:
                ts = datetime.strptime(m.group(1)[:26], '%Y-%m-%d %H:%M:%S.%f').timestamp()
            except ValueError:
                continue
            out.setdefault(name, ts)
    return out


def seg_tri(p0, p1, C):
    """does segment p0->p1 cross any triangle of C (n x 3 x 3)? -> indices"""
    d = p1 - p0
    e1 = C[:, 1] - C[:, 0]
    e2 = C[:, 2] - C[:, 0]
    h = np.cross(np.broadcast_to(d, e2.shape), e2)
    a = np.einsum('ij,ij->i', e1, h)
    ok = np.abs(a) > 1e-9
    f = np.zeros_like(a)
    f[ok] = 1.0 / a[ok]
    s = p0 - C[:, 0]
    u = f * np.einsum('ij,ij->i', s, h)
    q = np.cross(s, e1)
    v = f * np.einsum('j,ij->i', d, q)
    t = f * np.einsum('ij,ij->i', e2, q)
    hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 0) & (t < 1)
    return np.nonzero(hit)[0]


def floor_under(p, F):
    """a floor triangle under p (y down: the floor's y >= p.y - 3)?"""
    x, y, z = p
    A, B, Cc = F[:, 0], F[:, 1], F[:, 2]
    # barycentric in xz
    v0 = Cc[:, [0, 2]] - A[:, [0, 2]]
    v1 = B[:, [0, 2]] - A[:, [0, 2]]
    v2 = np.array([x, z]) - A[:, [0, 2]]
    d00 = (v0 * v0).sum(1); d01 = (v0 * v1).sum(1); d11 = (v1 * v1).sum(1)
    d02 = (v0 * v2).sum(1); d12 = (v1 * v2).sum(1)
    den = d00 * d11 - d01 * d01
    den[den == 0] = 1e-12
    u = (d11 * d02 - d01 * d12) / den
    v = (d00 * d12 - d01 * d02) / den
    inside = (u >= -1e-4) & (v >= -1e-4) & (u + v <= 1 + 1e-4)
    if not inside.any():
        return None
    fy = A[:, 1] + u * (Cc[:, 1] - A[:, 1]) + v * (B[:, 1] - A[:, 1])
    below = inside & (fy >= y - 3)
    return float(fy[below].min()) if below.any() else None


def run_watch(run, mod=None, room=None, only=None):
    summ = {}
    sp = os.path.join(run, 'summary.json')
    if os.path.exists(sp):
        summ = json.load(open(sp, encoding='utf-8-sig'))
    mod = mod or summ.get('room')
    m = R.load_mod(mod)
    S = load_states(run)
    changes = room_changes(run)
    gone = props_gone(run)
    world = len(m.rooms) > 1
    flags = []

    def flag(kind, s, i, text, sev='fault'):
        if only is not None and i is not None and i != only:
            return
        pos = S[s]['people'][i][0] if i is not None and i in S[s]['people'] else None
        flags.append(dict(kind=kind, sev=sev, clock=S[s]['clock'], t=round(S[s]['t'], 1), person=i,
                          pos=None if pos is None else [round(float(v), 1) for v in pos], text=text))

    cache = {}

    def geo(rn):
        if rn not in cache:
            mask = R.room_tris(m, rn if world else None)
            C, N = m.tris[mask], m.normals[mask]
            idx = np.nonzero(mask)[0]
            wsel = np.abs(N[:, 1]) < 0.5
            walls = C[wsel]
            wall_ids = idx[wsel]
            floors = C[np.abs(N[:, 1]) >= 0.5]
            props = [p for r in m.rooms if not world or r.get('number') == rn for p in r['props'] if p.get('box') and p['tris']]
            box = m.box
            if world:
                rr = next((r for r in m.rooms if r.get('number') == rn), None)
                if rr:
                    box = (rr['x'][0], rr['x'][1], rr['z'][0], rr['z'][1])
            cache[rn] = (walls, floors, props, box, wall_ids)
        return cache[rn]

    def room_at(s):
        if not world:
            return None
        cur = m.rooms[0]['number']
        for ts, rn in changes:
            if ts <= S[s]['mtime']:
                cur = rn
        return cur

    run_since = {}   # person -> (start sample, motion, pos)
    near_since = None
    last_no_floor = {}
    for s in range(len(S)):
        rn = room_at(s)
        walls, floors, props, box, wall_ids = geo(rn)
        P = S[s]['people']
        for i, (p, mo, nm) in P.items():
            # in a prop / no floor / outside the box
            for pr in props:
                if pr['name'] in gone and gone[pr['name']] <= S[s]['mtime']:
                    continue
                x0, x1, y0, y1, z0, z1 = pr['box']
                if x0 + 1.5 < p[0] < x1 - 1.5 and z0 + 1.5 < p[2] < z1 - 1.5 and p[1] > y0 + 2 and p[1] < y1 + 3 and not is_act(mo):
                    flag('in-prop', s, i, '%s inside %s (%s) box x %.0f..%.0f z %.0f..%.0f top %.1f, motion %s' %
                         (nm, pr['name'], pr['kind'], x0, x1, z0, z1, y0, mo))
            fy = floor_under(p, floors) if len(floors) else None
            # (the ground at y 0 has no triangles in these HMDs - the room's lower floor is the game's plane: only
            # a wrestler above it (y < -2) needs a floor triangle under him)
            if fy is None and p[1] < -3 and not is_act(mo) and s - last_no_floor.get(i, -99) > 10:
                flag('no-floor', s, i, '%s is %.0f up with no floor under him (motion %s)' % (nm, -p[1], mo))
                last_no_floor[i] = s
            elif not (box[0] - 2 <= p[0] <= box[1] + 2 and box[2] - 2 <= p[2] <= box[3] + 2) and s - last_no_floor.get(i, -99) > 10:
                flag('no-floor', s, i, '%s outside the fight box x %.0f..%.0f z %.0f..%.0f' % (nm, *box), sev='warn')
                last_no_floor[i] = s
            if s == 0 or i not in S[s - 1]['people']:
                run_since[i] = (s, mo, p)
                continue
            p0, mo0, _ = S[s - 1]['people'][i]
            step = np.linalg.norm((p - p0)[[0, 2]])
            if step > 15:
                flag('teleport', s, i, '%s moved %.0f in one sample (motion %s -> %s)' % (nm, step, mo0, mo),
                     sev='info')
            elif step > 0.05:
                for h in (8.0, 16.0):   # (knee and chest above the feet)
                    a = p0 - (0, h, 0)
                    b = p - (0, h, 0)
                    hit = seg_tri(a, b, walls) if len(walls) else []
                    if len(hit):
                        t_ = int(wall_ids[hit[0]])
                        op = next((pr for r in m.rooms for pr in r['props'] if t_ in pr['tris']), None)
                        owner = op['name'] + ' ' + op['kind'] if op else 'room'
                        if op and op['name'] in gone and gone[op['name']] <= S[s]['mtime']:
                            continue   # (its collision was taken out: knocked over, torn down)
                        c_ = m.tris[t_].mean(0)
                        flag('wall', s, i, '%s crossed a wall at height %.0f: HMD tri %d of %s, centre (%.0f %.0f %.0f) (motion %s -> %s, act %s)' %
                             (nm, h, t_, owner, c_[0], c_[1], c_[2], mo0, mo, is_act(mo) or is_act(mo0)),
                             sev='info' if is_act(mo) or is_act(mo0) else 'fault')
                        break
            if p[1] - p0[1] > 6 and step <= 15 and not is_act(mo) and not is_act(mo0):   # (not across a door / placement)
                flag('fall', s, i, '%s dropped %.1f (y %.1f -> %.1f, motion %s -> %s)' % (nm, p[1] - p0[1], p0[1], p[1], mo0, mo))
            if mo != mo0 and mo not in STANDING and not is_act(mo):
                others = [np.linalg.norm((q - p)[[0, 2]]) for j, (q, _, _) in P.items() if j != i]
                if others and min(others) > 25:
                    flag('fall', s, i, '%s motion %s -> %s with nobody within 25 (nearest %.0f)' % (nm, mo0, mo, min(others)),
                         sev='warn')
            # frozen
            s0, m0, q0 = run_since.get(i, (s, mo, p))
            if mo != m0 or np.linalg.norm(p - q0) > 0.5:
                if S[s - 1]['t'] - S[s0]['t'] >= 5 and m0 not in (0, 20):
                    flag('frozen', s - 1, i, '%s held motion %s at one place for %.1f s (from %.1f s)' %
                         (nm, m0, S[s - 1]['t'] - S[s0]['t'], S[s0]['t']))
                run_since[i] = (s, mo, p)
        # stuck together
        if len(P) >= 2:
            ks = sorted(P)
            dd = np.linalg.norm((P[ks[0]][0] - P[ks[1]][0])[[0, 2]])
            if dd < 4:
                near_since = s if near_since is None else near_since
            else:
                if near_since is not None and S[s]['t'] - S[near_since]['t'] >= 6:
                    flag('stuck', near_since, None, 'the two within 4 of each other for %.1f s' % (S[s]['t'] - S[near_since]['t']))
                near_since = None
    # (the end of the run: open frozen runs)
    if S:
        for i, (s0, m0, q0) in run_since.items():
            if S[-1]['t'] - S[s0]['t'] >= 5 and m0 not in (0, 20):
                flag('frozen', len(S) - 1, i, 'held motion %s at one place for %.1f s until the end (from %.1f s)' %
                     (m0, S[-1]['t'] - S[s0]['t'], S[s0]['t']))
        if near_since is not None and S[-1]['t'] - S[near_since]['t'] >= 6:
            flag('stuck', near_since, None, 'the two within 4 of each other for %.1f s until the end' % (S[-1]['t'] - S[near_since]['t']))
    # per person: where he went
    paths = {}
    for i in sorted({i for s in S for i in s['people']}):
        pts = np.array([s['people'][i][0] for s in S if i in s['people']])
        mots = [s['people'][i][1] for s in S if i in s['people']]
        if len(pts):
            paths[i] = dict(name=next(s['people'][i][2] for s in S if i in s['people']),
                            x=[round(float(pts[:, 0].min()), 1), round(float(pts[:, 0].max()), 1)],
                            z=[round(float(pts[:, 2].min()), 1), round(float(pts[:, 2].max()), 1)],
                            y=[round(float(pts[:, 1].min()), 1), round(float(pts[:, 1].max()), 1)],
                            walked=round(float(np.linalg.norm(np.diff(pts[:, [0, 2]], axis=0), axis=1).sum()), 1),
                            motions=sorted({int(x) for x in mots if x is not None})[:60])
    fps = [s['fps'] for s in S if s.get('fps')]
    return dict(run=run, mod=m.item, samples=len(S), secs=round(S[-1]['t'], 1) if S else 0,
                fps_median=float(np.median(fps)) if fps else None, fps_min=min(fps) if fps else None,
                paths=paths, flags=flags)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('run')
    ap.add_argument('--mod')
    ap.add_argument('--room', type=int)
    ap.add_argument('--json')
    ap.add_argument('--only', type=int, help='flag this person only (walk runs: 0 - person 2 is pinned by -Park)')
    ap.add_argument('--dumps', action='store_true', help='the state dumps even when the per-update log is there')
    a = ap.parse_args()
    import ulog
    if not a.dumps and ulog.present(a.run):
        import uwatch
        summ = {}
        sp = os.path.join(a.run, 'summary.json')
        if os.path.exists(sp):
            summ = json.load(open(sp, encoding='utf-8-sig'))
        m = R.load_mod(a.mod or summ.get('room'))
        u = uwatch.run(a.run, m, a.only, a.room)
        r = dict(run=a.run, mod=m.item, source='update log', samples=u['updates'], secs=round(u['updates'] / 60.0, 1),
                 fps_median=summ.get('fps_median'), fps_min=summ.get('fps_min'), paths={}, notes=u['notes'], flags=u['flags'])
    else:
        r = run_watch(a.run, a.mod, a.room, a.only)
        r['source'] = 'state dumps'
    out = a.json or os.path.join(a.run, 'watch.json')
    json.dump(r, open(out, 'w'), indent=1)
    print('%s (%s): %d samples, %.0f s, fps median %s min %s' % (r['mod'], r['source'], r['samples'], r['secs'], r['fps_median'], r['fps_min']))
    for n in r.get('notes', []):
        print('  note:', n)
    for i, p in r['paths'].items():
        print('  person %s %s: x %s z %s y %s, walked %s, motions %s' % (i, p['name'], p['x'], p['z'], p['y'], p['walked'], p['motions']))
    kinds = {}
    for f in r['flags']:
        kinds.setdefault((f['kind'], f['sev']), []).append(f)
    for (k, sev), fl in sorted(kinds.items()):
        print('%s [%s]: %d' % (k, sev, len(fl)))
        for f in fl[:12]:
            print('   t %6.1f clock %6d p%s at %s: %s' % (f['t'], f['clock'], f['person'], f['pos'], f['text']))
    print('->', out)


if __name__ == '__main__':
    main()
