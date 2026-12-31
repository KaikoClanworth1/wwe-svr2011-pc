"""camcheck.py <run folder> [pivot x z] - what the camera and the player did, out of a run's hctp_updates.log.

Prints: how far the heading went round, its largest step between two logged views (one in 20), the eye against the men
(outside = farther from the pivot than they are), and in how many moving updates the player went the way he faced on screen.
"""
import math
import re
import sys

run = sys.argv[1]
px, pz = (float(v) for v in sys.argv[2:4]) if len(sys.argv) > 3 else (125.0, -391.1)
cam = re.compile(r'camera \(frame (\d+)\): eye \(([-\d.]+), ([-\d.]+), ([-\d.]+)\) target \(([-\d.]+), ([-\d.]+), ([-\d.]+)\).*?heading ([-\d.]+) deg.*, (eased|snapped)$')
man = re.compile(r'^u (\d+) i=0 room=(\d+) act=(\d+)\S* .*?pos=([-\d.]+),([-\d.]+),([-\d.]+)')
views, men = [], []
for l in open(run + '/hctp_updates.log', encoding='utf-8', errors='replace'):
    m = cam.search(l.rstrip())
    if m:
        views.append([float(v) for v in m.groups()[:8]] + [m.group(9), men[-1][1] if men else 0])
        continue
    m = man.match(l)
    if m:
        men.append((int(m.group(1)), int(m.group(2)), float(m.group(4)), float(m.group(6))))
print('%d views, %d updates of the player' % (len(views), len(men)))
turn = total = 0.0
worst, inside = (0, 0), []
last = None
for v in views:
    f, ex, ey, ez, tx, ty, tz, h, how, room = v
    if last and last[9] == room and room == 120:
        d = math.remainder(h - last[7], 360)
        turn += d
        total += abs(d)
        if abs(d) > abs(worst[0]) and how == 'eased':
            worst = (d, f)
    if room == 120 and math.hypot(ex - px, ez - pz) < math.hypot(tx - px, tz - pz):
        inside.append((int(f), round(ex), round(ez)))
    last = v
print('heading: %.0f degrees net, %.0f in all; largest step between two views %.1f at frame %d' % (turn, total, *worst))
print('eye nearer the pivot than the men in %d views %s' % (len(inside), inside[:8]))
for v in views[::max(1, len(views) // 30)]:
    print('  frame %5d room %d heading %7.1f eye (%6.1f %6.1f) aim (%6.1f %6.1f) %s' % (v[0], v[9], v[7], v[1], v[3], v[4], v[6], v[8]))
