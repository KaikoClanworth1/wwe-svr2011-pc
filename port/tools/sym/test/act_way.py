"""act_way.py <game.log or .gz> [act, 12516] - how far that act took each man, from the log's own start and end lines, so also from a player's log. Reads only.
(The user's point 10, log of 28 Dec, exe_m25: with the table in his hands he went 29.8 in the 62 updates; compare with the same act without a weapon.)"""
import gzip
import math
import re
import statistics
import sys

act = sys.argv[2] if len(sys.argv) > 2 else '12516'
at, ways, held = {}, [], {}
with (gzip.open if sys.argv[1].endswith('.gz') else open)(sys.argv[1], 'rt', encoding='utf-8', errors='replace') as f:
    for line in f:
        if m := re.search(r'sym: fighter (\d) \((\w+)\) hits (g\d+)_', line):
            held[m[1]] = m[2] == 'weaponstrike'
        elif m := re.search(r'act %s \(.*?\) on fighter (\d) - (.*?): end .* at \(([-\d.]+) [-\d.]+ ([-\d.]+)\)' % act, line):
            at[m[1]] = (float(m[3]), float(m[4]), m[2], held.pop(m[1], False), line[12:20])
        elif (m := re.search(r'act %s on fighter (\d) (ended|replaced).*? after (\d+) updates.* at \(([-\d.]+) [-\d.]+ ([-\d.]+)\)' % act, line)) and m[1] in at:
            x, z, why, w, t = at.pop(m[1])
            if m[2] == 'ended':
                ways.append((math.hypot(float(m[4]) - x, float(m[5]) - z), t, m[1], why, w, int(m[3])))
for d, t, who, why, w, n in sorted(ways, reverse=True):
    print(f'{d:5.1f} in {n} updates  {t}  fighter {who}  {why[:44]}{"  <- a blow WITH a weapon in his hands" if w else ""}')
bare = [d for d, *_, w, _ in ways if not w]
if bare:
    print(f'without a weapon: {len(bare)} times, {min(bare):.1f} to {max(bare):.1f}, median {statistics.median(bare):.1f}')
