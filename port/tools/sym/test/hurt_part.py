"""NB67: a badly hurt leg or arm is held as he stands again (act 511, the arm 512; ff109166).
  play(g)                       realmatch.py's t_hurtpart (tests hurtpart, hurtpartoff)
  py hurt_part.py <run folder>  the judge: what set it off, each play, how it ended, what he did then"""
import gzip
import math
import os
import re
import sys

LEG, ARM = {441, 444, 471, 474}, {442, 445, 472, 475}
WAYS = ((0, 32767), (32767, 0), (0, -32768), (-32768, 0))        # (the right stick's four holds on a lying man: which one ends in which act is written down)


def raw(path):
    p = path if os.path.exists(path) else path + '.gz'
    return (gzip.open if p.endswith('.gz') else open)(p, 'rt', encoding='utf-8', errors='replace')


def limb(g, key):
    """where his feet or hands lie, from the update log's last line of him (None: not in it)"""
    with open(g.ulog, 'rb') as f:
        f.seek(0, 2)
        f.seek(max(0, f.tell() - 60000))
        t = f.read().decode('utf-8', 'replace')
    at = [re.findall(r'^u \d+ i=1 .*?\b%s%s=(-?[\d.]+),(-?[\d.]+),(-?[\d.]+)' % (s, key), t, re.M) for s in 'lr']
    return [tuple(map(float, a[-1])) for a in at] if all(at) else None


def play(g):
    g.real()
    done, t = {'leg': 0, 'arm': 0}, 0
    for part, key, acts, goes in (('leg', 'foot', LEG, 14), ('arm', 'hand', ARM, 14)):
        if part == 'arm':                                        # (an arm's blow while the leg's mark stands takes it away: over 1200 updates wait)
            g.wait(24)
        for k in range(goes):
            if g.ended() or done[part] >= 3:
                break
            if not g.beat(20):
                continue
            q = g.com()['pos']
            at = limb(g, key) or [q, q]
            x, z = sum(p[0] for p in at) / 2, sum(p[2] for p in at) / 2
            d = math.hypot(x - q[0], z - q[2]) or 1
            g.goto(x + 4 * (x - q[0]) / d, z + 4 * (z - q[2]) / d, tol=2.5, sec=3, quiet=True)
            if not g.downed(1):
                continue
            g.face(q[0], q[2])
            n0, w = g.frame, WAYS[t % 4]
            t += 1
            g.send(f'stick R {w[0]} {w[1]} 90', 'wait 250')
            g.wait(6, lambda: any(i == 1 and f > n0 and h.get('act') in acts for f, i, h in g.hist[-400:]))
            hit = [h['act'] for f, i, h in g.hist if f > n0 and i == 1 and h.get('act') in LEG | ARM]
            print(f'{g.frame} HURT {part} go {k}: stick {w}, he lay in {sorted(set(hit)) or "none of the acts"}, health {g.com().get("hp")}', flush=True)
            if not hit or hit[-1] not in acts:
                continue
            done[part] += 1
            if g.wait(15, lambda: g.com().get('act') in (511, 512)):
                g.shot(f'{part}{done[part]}')
                if done[part] == 2:                              # (once: a blow while he holds it)
                    p, q = g.me()['pos'], g.com()['pos']
                    g.stick(q[0] - p[0], q[2] - p[2], 90, 'X')
                else:
                    g.wait(3)
            if done[part] == 1 and g.beat(25):                   # (down again by an ordinary hold: it must play once more)
                g.wait(12, lambda: g.com().get('act') in (511, 512))
    print(f'HURT: legs {done["leg"]}, arms {done["arm"]} (3 wanted of each)', flush=True)


def judge(run):
    men, notes, bad = {}, [], 0
    for ln in raw(run + '/hctp_updates.log'):
        m = re.match(r'u (\d+) i=(\d) .*?\bact=(\d+)', ln)
        if m:
            n, i, a = map(int, m.groups())
            pose = re.search(r'\bpose=(\w+)', ln)
            hp = re.search(r'\bhp=(\S+)', ln)
            v = men.setdefault(i, [])
            if not v or v[-1][1] != a:
                v.append([n, a, pose and pose[1], hp and hp[1]])
        elif 'hurt part' in ln:
            notes.append(ln.strip()[:170])
    said = [l.strip()[-200:] for l in raw(run + '/game.log') if re.search(r"sym: .*hurt part", l)]
    print(*notes, *said, sep='\n')
    for i, v in men.items():
        for k, (n, a, pose, hp) in enumerate(v):
            if a in LEG | ARM:
                print(f'{n} man {i} lies in {a} ({"leg" if a in LEG else "arm"}), health {hp}')
            if a not in (511, 512) or k + 1 >= len(v):
                continue
            to, back = v[k + 1], next((w for w in reversed(v[:k]) if w[1] in (0, 1, 2) or w[1] in LEG | ARM or w[1] in (511, 512)), None)
            again = back is not None and back[1] in (511, 512)
            rest = [w[1] for w in v[k + 1:k + 7]]
            print(f'{n} man {i} HOLDS his {"leg" if a == 511 else "arm"}, {to[0] - n} updates, then acts {rest}' + ('  AGAIN WITHOUT HAVING LAIN' if again else ''))
            bad += again or to[0] - n > 200
    bad += sum('NOT THERE' in l or "didn't end" in l for l in said)
    print(f'HURT PART: {sum(w[1] in (511, 512) for v in men.values() for w in v)} plays, {bad} faults by the log; the walk after it and the blow in it: look')
    return bad > 0


if __name__ == '__main__':
    sys.exit(judge(sys.argv[1]))
