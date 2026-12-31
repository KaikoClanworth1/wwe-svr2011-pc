"""The user's own points of 24 Dec, one short game a room, NO aid: the opponent is free and fights. realmatch.py's t_user plays them (tests user120 .. user136,
folders made by start_rooms.py). Every stop ends in one line:  POINT <no.> <what>: right / wrong / not seen / LOOK <picture> (only the eye can tell)."""
import math
import re

HURT = r'fighter 0 \(\w*run\w*\) hits|fighter 0 runs into'
# (dx, dz): the way he runs; 'numbers' as in the user's lists: 1 to 13, U1.., V..; places from the sets' hctp.txt and the older scripts build4 / build6
ROOMS = {
    120: [('far', '1 no void behind the room'), ('climb', '9 up on the counter', 125, -515, 0, 0, 1), ('take', 'foam hand taken', 'sym_hand'),
          ('gate', 119, '2 legs and camera on the stairs; U4 START in the gate', True), ('look', 'U1, U2 poses and camera as they come into 128')],
    122: [('look', 'V11b papers on the road, lying, not floating; the lamps'), ('take', '11 an HCTP weapon taken and swung', 'hctp_'), ('far', '1 no void behind the room'),
          ('gate', 136, '13 the gate\'s text; U2 the camera after it', False)],
    124: [('look', 'beams not one on the other, papers lying, lamps, light on the men'), ('side', 'V10b our man walks into a car\'s side'), ('cart', 'V12 the cart pushed into a man'), ('far', '1 no void behind the room')],
    125: [('look', 'lamps and the light on the men'), ('climb', '9 up on the stage', 125, -388, 0, 0, -1), ('high', 'camera G, one man up, one below'), ('take', '11 an HCTP weapon taken and swung', 'hctp_'), ('far', '1 no void behind the room'),
          ('gate', 141, '13 the gate\'s text', False)],
    126: [('look', 'V7 the walls: grilles, lettering, nothing cut away'), ('climb', '9, V5 up on car 102', 198, -335, 0, 0, -1),
          ('whip', 'V1, V4 the opponent into car 1105', 223, -291, r'fighter 1 .*hits g26[4-9]|fighter 1 .*hits g27', 0), ('far', '1 no void behind the room'),
          ('gate', 123, 'V6 the camera at the gate', False), ('gate', 124, 'V3 the car stays broken', False)],
    127: [('run', '6 into the boxes at a run', 118, -424, 1, 0), ('run', '6 into the shelf at a run', 170, -394, 1, 0), ('take', '11 an HCTP weapon taken and swung', 'hctp_'),
          ('look', '8 the men\'s shading, lamps, floor whole'), ('gate', 130, '13 the gate\'s text', False)],
    128: [('look', '3 the shine; the glass from this side'), ('run', '6 into 243 at a run', 149, -403, 0, -1), ('run', '6 into 295 at a run', 168, -412, 1, 0),
          ('whip', '12 the opponent into window 247', 111, -377, r'fighter 1 .*hits g24[789]', 0), ('take', '10 the 2011 table taken', '5'),
          ('gate', 126, '13 the gate\'s text; U4 START in the gate', True)],
    129: [('look', '7, 8 the floor cage and the shading, lamps, floor whole'), ('climb', '9 up the ladder', 75, -359.1, 0, -1, 0), ('take', '11 an HCTP weapon taken and swung', 'hctp_'),
          ('far', '1 no void behind the room'), ('gate', 129, '13 the gate\'s text', False)],
    132: [('high', 'camera G, one man up, one below'), ('furn', '4 nobody walks through the furniture'), ('gate', 132, '13 the gate\'s text', False)],
    133: [('take', '5 the kendo stick held and swung', '88'), ('run', '6 into the lockers at a run', 111, -424, 0, -1), ('climb', '9 up on the bench', 159, -405, 0, 0, 1),
          ('whip', 'V8 the opponent into locker 281, and out again', 87, -446, r'fighter 1 .*hits g28[01]', 0), ('take', '10 the 2011 table taken', '5'),
          ('gate', 133, '13 the gate\'s text', False)],
    134: [('look', '1 no void behind the room, mist and snow, a shadow at a wall'), ('take', '11 an HCTP weapon taken and swung', 'hctp_'), ('gate', 120, '13 the gate\'s text', False)],
    136: [('look', 'NB14 the cars\' beams, mist and snow'), ('far', '1 no void behind the room'), ('gate', 125, '13 the gate\'s text', False)],
}


def text(g, since=0):
    """the game's log and the update log's notes since then"""
    return open(g.log, encoding='utf-8', errors='replace').read()[since:]


def size(g):
    return len(text(g))


def notes(g, frame, pattern):
    return [t for f, t in list(g.notes) if f >= frame and re.search(pattern, t)]


def free(g, sec=12):
    """a moment without him: he lies, or is far off"""
    if math.dist(g.me()['pos'], g.com()['pos']) < 30 and g.feet(1):
        g.beat(sec)
    g.wait(3, lambda: g.feet(0))


def near(g, x, z, sec=20):
    """the opponent comes to our man, who stands before the thing"""
    return g.wait(sec, lambda: g.feet(1) and math.hypot(g.s[1]['pos'][0] - x, g.s[1]['pos'][2] - z) < 45)


def stop(g, how, what, *a):
    """-> ('right' / 'wrong' / 'not seen' / 'LOOK x', why)"""
    pic = re.sub(r'\W+', '_', what.split(' ')[0]) + '_' + how
    if how == 'look':
        g.wait(1.5)
        g.shot(pic)
        return 'LOOK ' + pic, ''
    if how == 'far':                                                # (the two as far apart as they get: the camera goes back)
        q = g.com()['pos']
        x, z = max(((p['pos'][0], p['pos'][2]) for f, i, p in g.hist[-6000:]), key=lambda p: math.hypot(p[0] - q[0], p[1] - q[2]))
        g.beat(10)
        g.goto(x, z, tol=6, sec=12, run=True, quiet=True)
        g.shot(pic)
        d = math.dist(g.me()['pos'], g.com()['pos'])
        return ('LOOK ' + pic if d > 60 else 'not seen'), f'{d:.0f} apart'
    if how == 'high':                                               # (sym-camera's G: both in the picture)
        if not g.wait(15, lambda: abs(g.me()['pos'][1] - g.com()['pos'][1]) > 5 and g.feet(0) and g.feet(1)):
            return 'not seen', 'they never stood at different heights'
        g.shot(pic)
        return 'LOOK ' + pic, f'heights {g.me()["pos"][1]:.0f} and {g.com()["pos"][1]:.0f}'
    if how == 'big':                                                # (sym-camera's H, SYM's fixed camera: the cut comes with a big move and goes again)
        n0 = g.frame
        for k in range(8):
            g.beat(5)
            t = notes(g, n0, r'sym: fixed camera: act')
            if t:
                g.shot(pic)
                over = g.wait(12, lambda: notes(g, n0, r'sym: fixed camera over'))
                return 'right' if over else 'wrong', t[0][:110] + ('; over again' if over else '; NOT over after 12 s')
        return 'not seen', 'no big move in one of the fixed cameras\' areas'
    if how == 'climb':
        x, z, y, dx, dz = a
        for k in range(3):
            free(g)
            if not g.goto(x, z, tol=2.5, sec=15, quiet=True):
                continue
            n0 = g.frame
            g.push(dx, dz, 1.2, 'LB')
            g.wait(3)
            t = notes(g, n0, r'climb end: fighter 0')
            if t:
                g.shot(pic)
                g.wait(1.5)
                fell = notes(g, n0, r'fighter 0.*(over the edge|falls)')
                ok = any('on it at' in l for l in t) and not fell
                return 'right' if ok else 'wrong', (t + fell)[0][:150]
        return 'not seen', 'no climb begun in three tries'
    if how == 'take':
        man = [w for w in g.arms() if w[0].startswith(a[0]) and (a[0] != '5' or w[0] == '5')]
        for k in range(3):
            for name, x, y, z, *_ in man[:3]:
                free(g)
                g.goto(x, z, y, tol=2.5, sec=15, quiet=True)
                g.press('A')
                if g.wait(2, g.held):
                    g.shot(pic)
                    n0 = g.frame
                    g.press('X')
                    g.wait(1.6)
                    act = [v[1] for v in g.acts(n0, 0, 6)]
                    return 'LOOK ' + pic, f'{name} in his hand; swing acts {act}'
            if not man:
                return 'not seen', 'none of that kind lies here'
        return 'not seen', 'not picked up in three tries'
    if how == 'run':
        x, z, dx, dz = a
        for k in range(3):
            free(g)
            if not g.goto(x, z, tol=3, sec=15, quiet=True):
                continue
            n0, l0, p, hp = g.frame, size(g), g.me()['pos'], g.me().get('hp')
            g.push(dx, dz, 1.4, 'LB')
            way = [h for f, i, h in g.hist if i == 0 and f > n0]
            last = [h['pos'] for h in way[-12:]]                    # (right only if the thing itself stopped a running man: he pushes and stays where he is)
            met = len(last) == 12 and math.dist(last[0], last[-1]) < 1 and any('run' in (h.get('pose') or '') for h in way)
            g.wait(0.6)
            q = g.me()['pos']
            if any(i == 1 and h.get('pose') == 'strike' for f, i, h in g.hist if f > n0) or math.hypot(q[0] - p[0], q[2] - p[2]) < 3:
                continue                                            # (the other was at him, or he never ran)
            bad = re.findall(HURT, text(g, l0)) or notes(g, n0, HURT)
            if not bad and not met:
                continue
            return 'wrong' if bad else 'right', f'ran {math.hypot(q[0] - p[0], q[2] - p[2]):.0f}, health {hp} -> {g.me().get("hp")}' + (f'; {bad[0]}' if bad else '')
        return 'not seen', 'no free run that ended at the thing in three tries'
    if how == 'whip':
        x, z, pattern, _ = a
        for k in range(4):
            q = g.com()['pos']
            d = math.hypot(x - q[0], z - q[2])
            if d > 60:                                              # (he is led there first)
                g.goto(x + (q[0] - x) * 25 / d, z + (q[2] - z) * 25 / d, tol=5, sec=12, quiet=True)
                near(g, x, z)
            l0, n0 = size(g), g.frame
            if not g.whip(x, z, 12):
                continue
            g.wait(1.5)
            g.shot(pic)
            if re.search(pattern, text(g, l0)) or notes(g, n0, pattern):
                up = g.wait(12, lambda: g.feet(1))
                wall = notes(g, n0, r'fighter 1.*(STILL|in a wall|THROUGH)')
                return ('LOOK ' + pic if up and not wall else 'wrong'), f'hit; on his feet again {up}' + (f'; {wall[0][:100]}' if wall else '')
        return 'not seen', 'never whipped into it in four tries'
    if how == 'side':
        l0 = size(g)
        g.t_side()
        t = re.findall(r'sym: (.*(?:is touched|pushes fighter 0).*)', text(g, l0))
        return ('right' if t else 'not seen'), (t[0][:120] if t else 'no car met')
    if how == 'cart':
        if not g.take_cart('user'):
            return 'not seen', 'the cart was not taken'
        for k in range(8):
            l0, n0, p, q = size(g), g.frame, g.me()['pos'], g.com()['pos']
            g.push(q[0] - p[0], q[2] - p[2], 0.7)
            if re.search('cart runs into', text(g, l0)) or notes(g, n0, 'cart runs into'):
                g.shot(pic)
                return 'right', 'it ran into him'
        return 'not seen', 'it met nobody'
    if how == 'furn':
        g.t_furn()
        t = [w for f, w in g.said_points if w.startswith('FURNITURE')]
        bad = [w for w in t if 'THROUGH' in w]
        n = sum('nearest' in w for w in t)
        return ('wrong' if bad else 'right' if n >= 6 else 'not seen'), f'{n} of 8 goes; ' + (bad[0][:120] if bad else 'nobody inside a piece')
    raise ValueError(how)


def through(g, n, what, pause):
    """gate n: the text before it, START in the middle of it (pause), the men as they stand on the other side"""
    import pathcheck
    doors = pathcheck.doors(g.mod)[0]
    if n not in doors or doors[n][0] != g.me().get('room'):
        return 'not seen', f'no gate {n} in room {g.me().get("room")}'
    (x, y, z), at = doors[n][2:4]
    d = math.hypot(x - at[0], z - at[1]) or 1
    dx, dz = (x - at[0]) / d, (z - at[1]) / d
    free(g)
    if g.goto(x - 9 * dx, z - 9 * dz, tol=3, sec=25, run=True, quiet=True):
        g.wait(0.5)
        g.shot(f'gate{n}_text')
    l0, was = size(g), g.me()['room']
    if pause or 'camera' in what:                                   # (START in the act: he presses it as soon as the log says he goes)
        import threading
        import time

        def start():
            t0 = time.time()
            while time.time() - t0 < 75 and 'fighter 0 goes through door' not in text(g, l0):
                time.sleep(0.05)
            with open(g.inp, 'a', newline='\n') as f:
                f.write(('shot gate%d_a\npress START 120\nwait 300\nshot gate%d_b\nwait 300\nshot gate%d_c\n' if pause else
                         'wait 250\nshot gate%d_a\nwait 900\nshot gate%d_b\nwait 900\nshot gate%d_c\n') % (n, n, n))      # (start, middle, end: camera A, D)
        threading.Thread(target=start, daemon=True).start()
    ok = g.gate(x, z, dx, dz, 70)
    now = g.me().get('room')
    g.shot(f'gate{n}_there')
    if not ok and now == was:
        return 'not seen', 'the gate was not taken'
    if pause:
        f0 = g.frame
        g.wait(1.5)
        if g.frame <= f0 + 20:
            return 'wrong', 'the match clock stands after START in the gate'
    return f'LOOK gate{n}_*', f'room {was} -> {now}, both there: {g.com().get("room") == now}'


def play(g):
    g.real()
    room, lines = g.me().get('room') or int(g.plan[4:]), []
    stops, r = list(ROOMS[int(g.plan[4:])]), 0
    for l in open(g.mod + '/hctp.txt', encoding='utf-8'):
        r = int(l.split()[1]) if l.startswith('room ') else r
        if l.startswith('fixcam ') and (r or room) == room:         # (before the first gate: afterwards he is in another room)
            stops.insert(next((k for k, s in enumerate(stops) if s[0] == 'gate'), len(stops)), ('big', 'camera H, a big move\'s fixed camera'))
            break
    for s in stops:
        if g.ended():
            verdict, why, what = 'not seen', 'the match was over', s[2] if s[0] == 'gate' else s[1]
        else:
            what = s[2] if s[0] == 'gate' else s[1]
            verdict, why = through(g, s[1], what, s[3]) if s[0] == 'gate' else stop(g, *s)
        lines.append(f'POINT {what} (room {room}): {verdict}' + (f' - {why}' if why else ''))
        print(f'{g.frame} {lines[-1]}', flush=True)
    n = lambda w: sum(re.search(r'\): ' + w, l) is not None for l in lines)  # noqa: E731
    print(f'POINTS room {room}: {n("right")} right, {n("wrong")} wrong, {n("LOOK")} to look at, {n("not seen")} not seen', flush=True)
