"""doorcheck.py - checks every door scene of a world run against the door lines (hctp.txt) and the per-update log.

    py doorcheck.py <run folder> [--mod <world item or folder>]

For each "door scene: door A -> B (act K)" note (hctp_updates.log):
  way out    - the one going through: during the scene his body (body=; pos= is held at the gate) moves along the door's way out, (-sin w, -cos w) with w
               the door line's way-out yaw, from the room side of the gate to past it (net move along it > 3 and his
               last place before the switch on the far side of the gate point); the move against it is a fault
  arrival    - the switch is the first update whose room= is B's room; within 5 updates of it every fighter is within
               2 of his spot (B's line: spot i for fighter i) and inside the new room's box (room line x / z range),
               and stays inside it for the next 60 updates
  standing   - nobody in act 0 / 1 from the scene's start to 60 updates after the switch
  landing    - nobody in pose fall / lyingup / lyingdown / down in the 60 updates after the switch (a man flying in)
  in picture - (build 7's camera lines, to come) each human in the picture within 10 updates of the fade-in and for 2 s;
               the leaving man in the picture from the trigger until through
  fade       - the u lines' fade= (builds with 1529d8ff): 1.00 at the switch, 0 again within 100 updates after it (build 4: black 5-60 updates, then the 30-update fade), and
               never black outside a scene
"""
import argparse
import math
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import roomdata as R  # noqa: E402
import ulog  # noqa: E402


CAM = re.compile(r'camera: eye \(([^)]*)\) dir \(([^)]*)\) (?:fov|zoom) ([\d.]+)(?P<flags>[^-]*)- (?P<rest>.*)')
FIG = re.compile(r'fighter (\d+) at \(([-\d.]+), ([-\d.]+)\) (in|out)')


def in_picture(ev, ups, order, u0, sw, goer, humans=(0,)):
    """build 7's camera notes (87d864d9, every 10 frames from the trigger to 120 after the fade-in starts):
    (1) the leaving man "in" on every door-shot note from the trigger to the switch; (2) each human "in" within 10
    updates of the fade-in's start and on every note for 2 s after (humans: fighter 0 - the tests' pad)"""
    cams = []
    for u, t in ev:
        m = CAM.search(t)
        if m:
            cams.append((u, 'door shot' in m.group('flags'), {int(f[0]): f[3] == 'in' for f in FIG.findall(m.group('rest'))}))
    if not cams:
        return ['-     in picture: no "camera:" notes (a build before 87d864d9)']
    res = []
    during = [(u, c[goer]) for u, shot, c in cams if u0 - 1 <= u < (sw or 1 << 30) and goer in c]
    outs = [u for u, ok in during if not ok]
    res.append('%s in picture (scene): fighter %d out on %d of %d camera notes from the trigger to the switch%s' % (
        'FAULT' if outs else 'ok   ', goer, len(outs), len(during), (' (u %s)' % ','.join(map(str, outs[:8]))) if outs else ''))
    if sw:
        fades = [(u, max((d.get('fade') or 0.0) for d in ups[u].values())) for u in order if u > sw]
        fi = next((u for u, f in fades if f < 0.99), None)
        for h in humans:
            if fi is None:
                res.append('-     in picture (arrival): no fade-in seen')
                break
            after = [(u, c.get(h)) for u, shot, c in cams if fi - 1 <= u <= fi + 130 and h in c]
            first_in = next((u for u, ok in after if ok), None)
            late = first_in is None or first_in > fi + 10 + 10   # (notes every 10 frames)
            outs = [u for u, ok in after if first_in is not None and first_in <= u <= first_in + 120 and not ok]
            bad = late or outs
            res.append('%s in picture (arrival): fighter %d first in at u %s (fade-in from u %d), out on %d notes in the 2 s after%s' % (
                'FAULT' if bad else 'ok   ', h, first_in, fi, len(outs), (' (u %s)' % ','.join(map(str, outs[:8]))) if outs else ''))
    return res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('run')
    ap.add_argument('--mod')
    a = ap.parse_args()
    mod = a.mod
    if not mod:
        import json
        mod = json.load(open(os.path.join(a.run, 'summary.json'), encoding='utf-8-sig'))['room']
    m = R.load_mod(mod)
    doors = {d['id']: (r, d) for r in m.rooms for d in r['doors']}
    ups, ev = ulog.read(a.run)
    order = sorted(ups)
    faults = 0
    for u0, text in ev:
        mm = re.match(r'door scene: door (\d+) -> (\d+)', text)
        if not mm:
            continue
        a_id, b_id = int(mm.group(1)), int(mm.group(2))
        ra, da = doors[a_id]
        rb, db = doors[b_id]
        goer = next((int(x.group(1)) for uu, t in ev if u0 - 1 <= uu <= u0 + 1
                     for x in [re.search(r"on fighter (\d+) - the door's exit act", t)] if x), None)
        if goer is None:
            goer = next((int(x.group(1)) for uu, t in ev if uu >= u0 - 1
                         for x in [re.match(r'fighter (\d+) goes through door %d' % a_id, t)] if x), 0)
        sw = next((u for u in order if u > u0 and any(d.get('room') == rb['number'] for d in ups[u].values())), None)
        out = []
        # way out
        w = da.get('wayout')
        if w is not None and sw:
            dirv = np.array([-math.sin(w), -math.cos(w)])
            # (his body= - the physics body, where the act's root motion shows; pos= is held at the gate meanwhile)
            path = [np.array(ups[u][goer].get('body') or ups[u][goer]['pos'])[[0, 2]] for u in order
                    if u0 <= u < sw and goer in ups[u]]
            if path:
                gate = np.array([da['pos'][0], da['pos'][2]])
                along = float((path[-1] - path[0]) @ dirv)
                past = float((path[-1] - gate) @ dirv)
                ok = along > 3 and past > 0
                out.append('%s way out: moved %.1f along (-sin, -cos) of %.2f, ends %.1f past the gate' % (
                    'ok   ' if ok else 'FAULT', along, w, past))
                faults += not ok
        # arrival
        if sw:
            spots = db.get('spots') or []
            box = (rb['x'][0], rb['x'][1], rb['z'][0], rb['z'][1])
            for i in sorted(ups[sw]):
                worst = None
                for u in range(sw, sw + 6):
                    d = ups.get(u, {}).get(i)
                    if d and i < len(spots):
                        dist = math.hypot(d['pos'][0] - spots[i][0], d['pos'][2] - spots[i][1])
                        worst = dist if worst is None else min(worst, dist)
                outside = [u for u in range(sw, sw + 66) if i in ups.get(u, {}) and not (
                    box[0] - 1 <= ups[u][i]['pos'][0] <= box[1] + 1 and box[2] - 1 <= ups[u][i]['pos'][2] <= box[3] + 1)]
                p = ups[sw][i]['pos']
                ok = worst is not None and worst <= 2 and not outside
                out.append('%s arrival fighter %d: at (%.1f %.1f), spot %s, %.1f off; %d of 66 updates outside room %s box' % (
                    'ok   ' if ok else 'FAULT', i, p[0], p[2], spots[i] if i < len(spots) else '-', worst if worst is not None else -1,
                    len(outside), rb['number']))
                faults += not ok
            lying = [(u, i) for u in order if u0 <= u <= sw + 60 for i, d in ups[u].items() if d.get('act') in (0, 1)]
            out.append('%s standing: %d updates with someone in act 0 / 1%s' % (
                'ok   ' if not lying else 'FAULT', len(lying), (' (first u %d fighter %d)' % lying[0]) if lying else ''))
            faults += bool(lying)
            # (coordinator 17 Dec, b6 206 / 209: Kane flew in) - an air, fall or lying pose in the first 60 updates
            # after the switch
            bad = {'fall', 'lyingup', 'lyingdown', 'down'}
            air = [(u, i, d.get('pose'), d.get('act')) for u in order if sw <= u <= sw + 60 for i, d in ups[u].items()
                   if d.get('pose') in bad]
            first = {}
            for u, i, pz, a_ in air:
                first.setdefault(i, (u, pz, a_))
            out.append('%s landing: %s' % ('ok   ' if not air else 'FAULT', '; '.join(
                'fighter %d in pose %s (act %s) from u %d, %d updates' % (i, pz, a_, u, sum(1 for x in air if x[1] == i))
                for i, (u, pz, a_) in sorted(first.items())) or 'nobody in an air, fall or lying pose in 60 updates after the switch'))
            faults += bool(air)
            pic = in_picture(ev, ups, order, u0, sw, goer)
            out.extend(pic)
            faults += sum(1 for x in pic if x.startswith('FAULT'))
        if sw:
            fades = {u: max((d.get('fade') or 0.0) for d in ups[u].values()) for u in order
                     if u0 - 5 <= u <= sw + 120 and any('fade' in d for d in ups[u].values())}
            if fades:
                at_sw = max(fades.get(u, 0.0) for u in range(sw - 2, sw + 3))
                clear = next((u for u in sorted(fades) if u > sw and fades[u] <= 0.01), None)
                ok = at_sw >= 0.99 and clear is not None and clear - sw <= 100  # (build 4: black holds 5-60 updates until the arrival holds, then 30 to clear)
                out.append('%s fade: %.2f at the switch, clear again %s updates after it (max before the scene %.2f)' % (
                    'ok   ' if ok else 'FAULT', at_sw, (clear - sw) if clear else 'never',
                    max([fades[u] for u in fades if u < u0] or [0.0])))
                faults += not ok
            else:
                out.append('-     fade: no fade= in the log (a build before 1529d8ff)')
        print('door %d (room %s) -> %d (room %s): scene at u %d, fighter %d, switch at u %s' % (
            a_id, ra['number'], b_id, rb['number'], u0, goer, sw))
        for line in out:
            print('   ' + line)
    print('%d fault(s)' % faults)


if __name__ == '__main__':
    main()
