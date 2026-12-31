"""py train_land.py <run>   the Station (room 123): does a thrown man stay where the move carried him (faa24e39), and do two in a hold keep together at a round post (3a2f0d92)?
Reads the run's hctp_updates.log(.gz). A throw = a man out of a pair until he stands again. FAULT 1: his hips jump over 4 sideways in one update there. "carried" = how far his hips
end from where the move began; 'to the start': FAULT when the hips jump back to within 3 of the start. FAULT 2: hips deeper than 1.5 inside a post, or the two of a pair part or
close by more than 3 in one update beside it. The pictures and the ear (his last fall sound) decide the rest."""
import math
import sys

import train_moves as T

POSTS = ((91.4, -339.3, 5.0),)
flat = lambda a, b: math.hypot(a[0] - b[0], a[2] - b[2])  # noqa: E731


def main(run):
    last, start, thrown, gap, land, faults, held = {}, {}, {}, {}, [], [], 0
    for u, i, act, pos, body, partner in T.read(run):
        was = last.get(i)
        last[i] = (u, pos, body, act)
        if partner >= 0:
            start.setdefault(i, (u, act, body))
            thrown.pop(i, None)
        elif i in start:
            thrown[i] = start.pop(i)
        if i in start or i in thrown:
            if was and u - was[0] == 1 and flat(body, was[2]) > 4:
                back = flat(body, (start.get(i) or thrown[i])[2])
                faults.append(f'{u} fighter {i} act {was[3]} -> {act}: hips jump {flat(body, was[2]):.1f}, {was[2]} -> {body}{", BACK TO THE START" if back < 3 else ""}')
        if i in thrown and (act in (20500, 20400) or 1700 <= act < 1710):
            u0, a0, b0 = thrown.pop(i)
            land.append(f'{u0} to {u} fighter {i} act {a0} {"in the train" if T.inside(b0) else "outside"}: carried {flat(body, b0):.1f}')
        for x, z, r in POSTS:
            d = math.hypot(body[0] - x, body[2] - z)
            if partner >= 0 and d < r + 6:
                held += 1
                if d < r - 1.5:
                    faults.append(f'{u} fighter {i} act {act}: hips {r - d:.1f} deep in the post')
                o = last.get(partner)
                if o and o[0] == u:
                    g = flat(body, o[2])
                    if (w := gap.get(i)) and u - w[0] == 1 and abs(g - w[1]) > 3:
                        faults.append(f'{u} fighters {i} and {partner} act {act}: {w[1]:.1f} apart, then {g:.1f}, beside the post')
                    gap[i] = (u, g)
    inside = sum('in the train' in t for t in land)
    print(f'LANDINGS {run}: {len(land)} ({inside} in the train), {held} updates of a pair beside the post, {len(faults)} faults')
    for t in land[:30] + faults[:25]:
        print('  ' + t)
    print('==== ' + ('FAULT' if faults else 'NOT VALID, no throw in the train' if not inside else 'stays where he was carried' + ('' if held else '; NOTHING SHOWN about the post')))


if __name__ == '__main__':
    main(sys.argv[1])
