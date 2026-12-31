"""py through.py <run>   NB43: does anybody get through a car or the bike? Judged from the log, every update, for every man on foot.
Reads hctp_updates.log(.gz): his hips against the DRAWN vehicle's box (sym138's hctp.txt, 'box='; the
hit balls are up to 4 larger at its ends), turned by its yaw as vehicles.cpp does; a driven one is where its driver is (vehicles.cpp 750), men getting on or
off it don't count until they are out of it, nor who is over its roof, nor whom a spinning bike passes over (sym-code: not stopped, on purpose).
Also, within 8 of a vehicle: his largest step in one update and how often he goes to and fro (three turns of more than 0.3 within 12 updates = shaking). The vehicle's place: 'vehicle V at (x z) yaw Y, fighter N' (asked of
sym-code for m21); without those lines only 'free at', 'meets' and the parked places, and the verdict says ROUGH.
FAIL (Main, 27 Dec): his middle more than 2.6 inside it (our stop holds at 2.5; every depth is told with its time), a man or a vehicle in a wall, or he goes in at one side or end and comes out at the opposite one. Also how far each was shoved."""
import glob
import gzip
import math
import re
import sys

R = 'E:/SvR2011 Work/hctp/runs'
BOX = {44: (-4.0, 5.3, -10.7, 15.4), 101: (-11.0, 11.0, -28.8, 27.5), 103: (-11.0, 11.0, -28.8, 27.5)}      # (its side, its length, from its place)
TOP = {44: -9.0, 101: -14.0, 103: -14.0}
DEEP, WALLS = 2.6, (5.0, 245.0, -588.0, 72.0)         # (Plaza B's)
PARKED = {44: (125.0, -267.0, 0.0), 101: (185.0, -267.0, 0.0), 103: (65.0, -267.0, 0.0)}
N = r'(-?[\d.]+)'
MAN = re.compile(rf'^u (\d+) i=(\d) room=138 act=(\d+).*? pos={N},{N},{N} body={N},{N},{N} yaw={N}.*? pose=(\w+)')
AT = re.compile(rf'vehicle (\d+) at \({N} {N}\) yaw {N}, fighter (\d)')
MOVED = re.compile(rf'vehicle (\d+) at \({N} {N}\) yaw {N}, moved')      # (exe_m22 on: whenever it has moved or touches another vehicle)
OFF = re.compile(rf'on its axes, {N} off its outline')
MEETS = re.compile(rf'vehicle (\d+) meets fighter (\d), {N} deep, he at \({N} {N}\), it at \({N} {N}\)')
FREE = re.compile(rf'vehicle (\d+): free at \({N} {N}\)')
TWO = re.compile(rf'vehicle (\d+) (meets|and) vehicle (\d+)[:,].*? at \({N} {N}\) and \({N} {N}\)')      # (one vehicle pushes another: both places, at its begin and end)
SPIN = re.compile(r'vehicle (\d+): (spins|the spin ends)')
STOP = re.compile(r'vehicle (\d+) lets fighter (\d) no further in')
DRIVES = re.compile(r'''vehicle (\d+): (?:test aid, the computer's )?fighter (\d) (?:gets on|drives|is put on it)''')
BY_HIPS = ('fall', 'hit', 'lying', 'lyingup', 'lyingdown', 'gettingup', 'paired')


def lines(run):
    fs = sorted(glob.glob(f'{R}/{run}/hctp_updates.log*'))
    if not fs:
        sys.exit(f'==== THROUGH {run}: NOT VALID, no update log')
    with (gzip.open if fs[0].endswith('.gz') else open)(fs[0], 'rt', encoding='utf-8', errors='replace') as h:
        yield from h


def local(v, x, z):
    """(to its side, along its length) of a place, out of its yaw"""
    dx, dz, c, s = x - v[0], z - v[1], math.cos(v[2]), math.sin(v[2])
    return dx * c - dz * s, dx * s + dz * c


def out_of(v, at):
    lo, hi, back, front = BOX[v]
    return math.hypot(max(lo - at[0], 0, at[0] - hi), max(back - at[1], 0, at[1] - front))


def main():
    run = sys.argv[1]
    at, driven, exact, seen = {k: list(p) for k, p in PARKED.items()}, {}, 0, 0
    pushed, blind = {}, {}                            # (between those two lines the pushed one's place isn't in the log: not judged, but told)
    was, start = {}, {k: tuple(p) for k, p in PARKED.items()}
    worst, cross, inside, touch, leaving = {}, [], {}, {}, set()
    walled, began, outs = {}, {}, []
    game = {}                                         # (the game's own word, from the vehicle's place: how far off its outline, the least)
    spins, stops, prev, step, turns, shakes = set(), {}, {}, {}, {}, {}
    u = 0
    for ln in lines(run):
        if ln.startswith('u '):
            m = MAN.match(ln)
            if not m or m[3] == '0':
                continue
            u, i = int(m[1]), int(m[2])
            hips = m[11] in BY_HIPS
            x, z = float(m[7]), float(m[9])          # (his hips always, as our stop does: his place is set anew only at the end of a throw or a room act)
            seen += 1
            q, bx, bz = prev.get(i), float(m[7]), float(m[9])      # (his body: his place is set anew at an act's end)
            if q and u - q[0] == 1:
                dx, dz = bx - q[1], bz - q[2]
                near = [v for v, p in at.items() if v not in driven and math.dist(p[:2], (x, z)) < 40 and out_of(v, local(p, x, z)) < 8]
                if near:
                    step[i] = max(step.get(i, (0, 0, 0)), (math.hypot(dx, dz), u, near[0]))
                    if dx * q[3] + dz * q[4] < 0 and min(math.hypot(dx, dz), math.hypot(q[3], q[4])) > 0.3:
                        turns[i] = [n for n in turns.get(i, []) if u - n <= 12] + [u]
                        if len(turns[i]) >= 3:
                            shakes.setdefault(i, []).append(u)
                prev[i] = (u, bx, bz, dx, dz)
            else:
                prev[i] = (u, bx, bz, 0, 0)
            if not (WALLS[0] - 0.5 < x < WALLS[1] + 0.5 and WALLS[2] - 0.5 < z < WALLS[3] + 0.5) and (x or z):
                walled.setdefault(f'fighter {i}', []).append(u)
            for v, p in at.items():
                if driven.get(v) == i:
                    p[:] = [float(m[4]), float(m[6]), float(m[10])]
                    was.pop((v, i), None)
                    continue
                if v in pushed:
                    if math.dist(p[:2], (x, z)) < 60:
                        blind.setdefault((v, i), []).append(u)
                    was.pop((v, i), None)
                    continue
                side, along = local(p, x, z)
                lo, hi, back, front = BOX[v]
                deep = min(side - lo, hi - side, along - back, front - along)
                if deep < 0:                          # (outside: the way to the box)
                    deep = -math.hypot(max(lo - side, 0, side - hi), max(back - along, 0, along - front))
                if v in spins or (hips and float(m[8]) + 3 <= TOP[v] + 1) or (not hips and float(m[5]) <= TOP[v] + 1):
                    was.pop((v, i), None)
                    continue
                # (Main, 27 Dec: who stands in it without having come from outside - got off or knocked off it, landed on it, passed over by its spin - is let
                # out by the soft push alone. No FAIL number: how long it takes and where he comes out)
                if (v, i) in leaving or (deep > 0 and (v, i) not in was):
                    leaving.discard((v, i))
                    q = began.setdefault((v, i), [u, m[3], m[11], 0, 0.0, 0])
                    q[3] += 12900 <= int(m[3]) < 14000
                    q[4], q[5] = max((q[4], q[5]), (deep, u))
                    if deep > 0:
                        continue
                if (v, i) in began:
                    q = began.pop((v, i))
                    if u > q[0]:
                        where = [w for w, on in (('one side', side <= lo), ('the other side', side >= hi), ('its -z end', along <= back), ('its +z end', along >= front)) if on]
                        outs.append((v, i, *q, u, ' and '.join(where), x, z))
                if deep > worst.get((v, i), (-99,))[0]:
                    worst[v, i] = (deep, u, m[3], m[11])
                if deep > 0:
                    touch.setdefault((v, i), []).append(u)
                if deep > DEEP:
                    inside.setdefault((v, i), []).append(u)
                if deep <= 0:                         # (the last place outside; back outside on the opposite side or end = through)
                    old = was.get((v, i))
                    if old and not old[2]:            # (outside before and now: did the way between lead through it? then he was put there)
                        way = [(old[0] + (side - old[0]) * k / 20, old[1] + (along - old[1]) * k / 20) for k in range(1, 20)]
                        if math.dist(old[:2], (side, along)) < 60 and any(lo + 1 < a < hi - 1 and back + 1 < b < front - 1 for a, b in way):
                            cross.append((v, i, u, along - (back + front) / 2))
                    if old and old[2]:
                        mid = (back + front) / 2
                        far = (old[0] <= lo and side >= hi) or (old[0] >= hi and side <= lo) or (old[1] <= back and along >= front) or (old[1] >= front and along <= back)
                        if far:
                            cross.append((v, i, u, along - mid))
                    was[v, i] = (side, along, False)
                elif (v, i) in was:
                    was[v, i] = (*was[v, i][:2], True)
        elif 'vehicle' in ln:
            if m := AT.search(ln):
                at[int(m[1])] = [float(m[2]), float(m[3]), float(m[4])]
                pushed.pop(int(m[1]), None)           # (its own place line again)
                exact += 1
                lo, hi, back, front = BOX[int(m[1])]
                c, s_, (px, pz, _) = math.cos(float(m[4])), math.sin(float(m[4])), at[int(m[1])]
                over = max(max(WALLS[0] - x_, x_ - WALLS[1], WALLS[2] - z_, z_ - WALLS[3]) for a in (lo, hi) for b in (back, front)
                           for x_, z_ in ((px + a * c + b * s_, pz - a * s_ + b * c),))
                if over > 3:                          # (its walls hold its place, a turned one's corners come nearer)
                    walled.setdefault(f'vehicle {m[1]}', []).append(u)
                if (g := OFF.search(ln)) and int(m[1]) not in spins:
                    game[int(m[1]), int(m[5])] = min(game.get((int(m[1]), int(m[5])), (99, 0)), (float(g[1]), u))
            elif m := MOVED.search(ln):
                at[int(m[1])] = [float(m[2]), float(m[3]), float(m[4])]
                pushed.pop(int(m[1]), None)
                exact += 1
            elif m := TWO.search(ln):
                a, b = int(m[1]), int(m[3])
                at[a][:2], at[b][:2] = [float(m[4]), float(m[5])], [float(m[6]), float(m[7])]
                for v in (a, b):
                    if m[2] == 'meets':
                        pushed[v] = u
                    else:
                        pushed.pop(v, None)
            elif m := MEETS.search(ln):
                at.setdefault(int(m[1]), [0, 0, 0])[:2] = [float(m[6]), float(m[7])]
            elif m := FREE.search(ln):
                v = int(m[1])
                print(f'  vehicle {v}: was shoved {math.dist(at[v][:2], start[v][:2]):.1f} since it was parked at ({start[v][0]:.0f} {start[v][1]:.0f})' if v not in driven else
                      f'  vehicle {v}: left at ({m[2]} {m[3]}), update {u}')
                at[v][:2] = [float(m[2]), float(m[3])]
                start[v] = tuple(at[v])
                if v in driven:
                    leaving.add((v, driven.pop(v)))
            elif m := SPIN.search(ln):
                (spins.add if m[2] == 'spins' else spins.discard)(int(m[1]))
            elif m := STOP.search(ln):
                stops[int(m[1]), int(m[2])] = stops.get((int(m[1]), int(m[2])), 0) + 1
            elif m := DRIVES.search(ln):
                driven[int(m[1])] = int(m[2])
    for v in at:
        print(f'  vehicle {v}: at the end ({at[v][0]:.1f} {at[v][1]:.1f}), shoved {math.dist(at[v][:2], start[v][:2]):.1f} since ({start[v][0]:.0f} {start[v][1]:.0f})')
    for (v, i), (deep, n, act, pose) in sorted(worst.items()):
        if deep > -30:
            k, t = inside.get((v, i), []), touch.get((v, i), [])
            runs = []                                 # (each time inside at all: first and last update)
            for n_ in t:
                if runs and n_ - runs[-1][1] <= 2:
                    runs[-1][1] = n_
                else:
                    runs.append([n_, n_])
            long = max(runs, key=lambda q: q[1] - q[0], default=None)
            print(f'  vehicle {v}, fighter {i}: his middle {"%.1f inside" % deep if deep > 0 else "%.1f off" % -deep} the outline at most, update {n}, act {act} {pose}'
                  + (f'; inside at all in {len(t)} updates, {len(runs)} times, the longest {long[1] - long[0] + 1} from {long[0]}' if t else '')
                  + (f'; over {DEEP} inside in {len(k)} updates, {k[0]} to {k[-1]}' if k else ''))
    for (v, i), n in sorted(blind.items()):
        print(f'  vehicle {v}, fighter {i}: NOT JUDGED in {len(n)} updates within 60 of it, {n[0]} to {n[-1]}: another vehicle pushes it, its place is not in the log')
    for v, i, n, where in cross:
        print(f'  THROUGH: fighter {i} goes through vehicle {v}, out at update {n}, {where:.1f} from its middle along its length')
    for i, (d, n, v) in sorted(step.items()):
        print(f'  fighter {i} beside a vehicle: largest step {d:.2f} at update {n}, vehicle {v}' + (f'; SHAKES, {len(shakes[i])} updates from {shakes[i][0]}' if i in shakes else '; no shaking'))
    for (v, i), (g, n) in sorted(game.items()):
        print(f'  vehicle {v}, fighter {i}: by the game\'s own line {g:.1f} off its outline at least, update {n}')
    for (v, i), n in sorted(stops.items()):
        print(f'  vehicle {v} let fighter {i} no further in, {n} times')
    for v, i, u0, act, pose, busy, d, at_, u1, where, x, z in outs:
        print(f'  LET OUT: vehicle {v}, fighter {i}, inside from update {u0} (act {act} {pose}) to {u1}: {u1 - u0} updates, {busy} of them getting off; {d:.1f} deep at most ({at_}); '
              f'comes out at {where or "a corner"}, ({x:.0f} {z:.0f})')
    for (v, i), q in began.items():
        print(f'  STILL IN IT: vehicle {v}, fighter {i}, from update {q[0]} (act {q[1]} {q[2]}) to the last one, {u}: {u - q[0]} updates, {q[4]:.1f} deep at most')
    for who, n in walled.items():
        print(f'  IN A WALL: {who}, {len(n)} updates from {n[0]}')
    rough = '' if exact else ' (ROUGH: the log has no line with the vehicle\'s place each update)'
    print(f'==== THROUGH {run}: ' + ('NOT VALID, no man in 138' if not seen else 'FAIL, SOMEBODY GOT THROUGH' if cross else
          f'FAIL, a middle over {DEEP} inside the drawn vehicle' if inside else 'FAIL, something is in a wall' if walled else 'nobody got through') + rough)


if __name__ == '__main__':
    main()
