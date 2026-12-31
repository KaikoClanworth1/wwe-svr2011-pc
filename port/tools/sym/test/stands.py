"""py stands.py <run>   NB42: does a computer man stand still while he is free to walk and away from everybody?
Reads the run's hctp_updates.log(.gz) and game log. FAIL: a man in 20500, 20400 or 1700, more than 25 from every other man of his room, within 4 of one
place for 300 updates, not while somebody goes through a door (an act 12900 to 12930). Prints the way grid's lines too: one number of walls for one room."""
import glob
import gzip
import math
import re
import sys

R, O = 'E:/SvR2011 Work/hctp/runs', 'E:/SvR2011 Work/sym/out'
LINE = re.compile(r'^u (\d+) i=(\d) room=(\d+) act=(\d+).*? pos=(-?[\d.]+),(-?[\d.]+),(-?[\d.]+)')


def text(pattern):
    for f in sorted(glob.glob(pattern)):
        with (gzip.open if f.endswith('.gz') else open)(f, 'rt', encoding='utf-8', errors='replace') as h:
            yield from h


def stands(lines, need=300):
    """-> [(updates, first, last, man, room, x, z, nearest other man, farthest)], the numbers of (update, man) seen, of those far from all"""
    since, out, now, last = {}, [], {}, -1
    seen = far = 0

    def close(i, u):
        s = since.pop(i, None)
        if s and u - s[0] >= need:
            out.append((u - s[0], s[0], u, i, *s[1:]))

    def judge(u):
        nonlocal seen, far
        door = any(12900 <= a <= 12930 for _, a, _, _ in now.values())
        for i, (r, a, x, z) in now.items():
            near = min((math.hypot(x - q[2], z - q[3]) for k, q in now.items() if k != i and q[0] == r), default=999)
            seen += 1
            far += near > 25
            s = since.get(i)
            if door or near <= 25 or a not in (20500, 20400, 1700) or (s and (s[1] != r or math.hypot(x - s[2], z - s[3]) > 4)):
                close(i, u)
                s = None
            if not door and near > 25 and a in (20500, 20400, 1700):
                if s:
                    s[4], s[5] = min(s[4], near), max(s[5], near)
                else:
                    since[i] = [u, r, x, z, near, near]
    for ln in lines:
        m = LINE.match(ln)
        if not m:
            continue
        u, i, r, a = map(int, m.groups()[:4])
        if u != last:
            if now:
                judge(last)
            if u < last:
                for k in list(since):
                    close(k, last)
            now, last = {}, u
        now[i] = (r, a, float(m[5]), float(m[7]))
    if now:
        judge(last)
    for k in list(since):
        close(k, last)
    return sorted(out, reverse=True), seen, far


def main():
    run = sys.argv[1]
    got, seen, far = stands(text(f'{R}/{run}/hctp_updates.log*'))
    log = list(text(f'{O}/{run}.game.log*')) or list(text(f'{R}/{run}/game.log*'))
    grid = [ln[ln.find('way grid'):].strip() for ln in log if 'way grid' in ln]
    print(*grid[:12], sep='\n')
    walls = {}
    for ln in grid:
        m = re.search(r'way grid: room (\d+).*?, (\d+) of (\d+) are wall', ln)
        if m:
            walls.setdefault(m[1], set()).add(m[2])
    bad = {r: w for r, w in walls.items() if len(w) > 1}
    ai = sorted({ln[ln.find('record: person'):].strip()[:90] for ln in log if 'no CPU AI ran for him' in ln})
    print(f'STANDS {run}: {seen} times a man, {far} of them over 25 from everybody ({100 * far / max(seen, 1):.0f} %)')
    for n, a, b, i, r, x, z, lo, hi in got[:12]:
        print(f'  man {i} stood {n} updates ({a} to {b}) in {r} at ({x:.0f} {z:.0f}), the nearest man {lo:.0f} to {hi:.0f} away')
    print(f'==== STANDS {run}: ' + ('NOT VALID, no log' if not seen else f'NOT VALID, a man had no AI: {ai}' if ai else
          'FAIL, no way grid line' if not walls else f'FAIL, the walls of one room change: {bad}' if bad else 'FAIL' if got else 'no stand' + (', but nobody was ever far from the others' if not far else '')))


if __name__ == '__main__':
    main()
