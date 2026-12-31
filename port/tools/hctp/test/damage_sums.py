"""What took a man's health in a room match, summed by kind, from the per-update log (SVR2011_TEST_HCTP_LOG; builds with the "damage:" line, m5 on).

    python damage_sums.py <hctp_updates.log> [<another log> ...]

A log may hold several matches: a new one starts where the match's updates count from 0 again. "a hit": one line, so a hold that hurts
four times is four. "one part": how many of the hits took from a single part. Falls and what a man does to himself are not in these lines: only counted.
"""
import re
import sys
from collections import defaultdict

LINE = re.compile(r"note (\d+) damage: fighter (\d)'s (special|act) (\d+): (-?\d+) / (-?\d+) / (-?\d+) / (-?\d+), (-?\d+) for the meter")
FALL = re.compile(r"note (\d+) lying: fighter (\d): his own fall")
WINS = re.compile(r"^u (\d+) i=(\d) ")
HP = re.compile(r" hp=(-?\d+),(-?\d+),(-?\d+),(-?\d+)")
KINDS = ("blows", "stomps", "dives", "grapples", "holds", "specials", "weapons", "objects", "other")


def kind(what, act):
    if what == "special":
        return "specials"
    for lo, hi, name in ((3000, 3499, "blows"), (3500, 3849, "dives"), (3850, 3999, "stomps"), (4000, 7999, "grapples"), (21000, 21499, "holds"),
                         (12000, 14999, "objects"), (15000, 15999, "weapons")):
        if lo <= act <= hi:
            return name
    return "other"


def matches(path):
    """-> [(last update, {(fighter, kind): [four parts, ...]}, falls by fighter, last hp by fighter)]"""
    out, hits, falls, hp, last = [], defaultdict(list), defaultdict(int), {}, 0

    def close():
        if hits or last > 600:
            out.append((last, dict(hits), dict(falls), dict(hp)))

    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if line.startswith("u "):
                m = WINS.match(line)
                if not m:
                    continue
                at = int(m[1])
                if at + 60 < last:   # (a rematch, a new match)
                    close()
                    hits, falls, hp, last = defaultdict(list), defaultdict(int), {}, 0
                last = max(last, at)
                if h := HP.search(line):
                    hp[int(m[2])] = tuple(map(int, h.groups()))
            elif line.startswith("note "):
                if m := LINE.match(line):
                    hits[int(m[2]), kind(m[3], int(m[4]))].append(tuple(map(int, m.groups()[4:8])))
                elif m := FALL.match(line):
                    falls[int(m[2])] += 1
    close()
    return out


def main(paths):
    for path in paths:
        found = matches(path)
        print(f"{path}: {len(found)} match(es)")
        for n, (last, hits, falls, hp) in enumerate(found, 1):
            print(f"  match {n}: {last} updates" + ("" if hits else ", no damage line (a build before m5, or nobody was hit)"))
            for who in sorted({k[0] for k in hits}):
                total = sum(sum(h) for (w, _), hs in hits.items() if w == who for h in hs) or 1
                print(f"    fighter {who} took off others: {total}")
                for name in KINDS:
                    if hs := hits.get((who, name)):
                        s = sorted(sum(h) for h in hs)
                        one = sum(sum(v > 0 for v in h) == 1 for h in hs)
                        parts = " / ".join(str(sum(h[k] for h in hs)) for k in range(4))
                        print(f"      {name:9} {len(hs):3} hits {sum(s):4} ({100 * sum(s) // total:3} %)  a hit {s[0]} to {s[-1]}, middle {s[len(s) // 2]}"
                              f"  one part {one}  head / body / arms / legs {parts}")
            if hp:
                print("    left at the end: " + ", ".join(f"fighter {w} {'/'.join(map(str, v))}" for w, v in sorted(hp.items())))
            if falls:
                print("    his own falls: " + ", ".join(f"fighter {w} {c}" for w, c in sorted(falls.items())))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
