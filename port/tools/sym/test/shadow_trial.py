"""shadow_trial.py - a trial copy of a built single room with the letter p (men's shadows fall on it), for row E19; the full sets are not touched.

    py shadow_trial.py <mods folder>/<room mod> <trial mods folder> [floor=<numbers>]   e.g. .../mods_10/sym122 .../mods_10p

Only arena.pac's 50001 text changes: p on every solid model of the room (letters without s, k, a, e), as sym_stage.py writes it from 79abab6d on.
Its online value is another one, so it is for a test game only. floor=0,1: only these models get it. --dry (last): writes nothing
"""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), os.path.join(HERE, '..', '..', 'hctp'), os.path.join(HERE, '..', '..')]
import svr08_stage as s8  # noqa: E402
import svrfmt as f  # noqa: E402

src, out = sys.argv[1].rstrip('/\\'), os.path.join(sys.argv[2], os.path.basename(sys.argv[1].rstrip('/\\')))
only = {int(x) for x in sys.argv[3].split('=')[1].split(',')} if len(sys.argv) > 3 and sys.argv[3].startswith('floor=') else None
h, groups, t, (gi, ei), entries = s8.stage(os.path.join(src, 'arena.pac'))
text = s8.unpack(dict(entries)[50001])
# (the room's own lines are one block, its first line is model 0; the stubs of 2011's room stand before and after it, their models are empty)
lines, done, last = text.split(b'\r\n'), [], -1
at = next(i for i, l in enumerate(lines) if re.match(rb'0\s', l))
for i in range(at, len(lines)):
    w = lines[i].split()
    if not w or not w[0].isdigit() or not last < int(w[0]) < 20:
        break
    last = int(w[0])
    if not set(w[1:]) & {b's', b'k', b'a', b'e', b'p'} and (only is None or last in only):
        lines[i] += b' p'
        done.append(lines[i].decode())
new = b'\r\n'.join(lines)
entries = [(i, f.bpe_pack(new) if i == 50001 else b) for i, b in entries]
name = groups[gi][1][ei][0]
groups = [(typ, list(ents)) for typ, ents in groups]
groups[gi][1][ei] = (name, f.pach_write(entries))
data = f.epac_write(h, groups, t)
if os.path.exists(out):
    sys.exit('%s is there already' % out)
if '--dry' not in sys.argv:
    shutil.copytree(src, out)
    for d in ('_hctp_weapons', '_sym_music'):              # (what the game needs beside the room)
        a, b = os.path.join(os.path.dirname(src), d), os.path.join(sys.argv[2], d)
        if os.path.isdir(a) and not os.path.isdir(b):
            shutil.copytree(a, b)
    open(os.path.join(out, 'arena.pac'), 'wb').write(data)
    back = {i: s8.unpack(b) for i, b in s8.stage(os.path.join(out, 'arena.pac'))[4]}
    old = {i: s8.unpack(b) for i, b in s8.stage(os.path.join(src, 'arena.pac'))[4]}
    assert back.pop(50001) == new and old.pop(50001) == text and back == old, 'more than the text changed'
print('letter p on: %s; %d bytes (was %d)' % ('; '.join(done), len(data), os.path.getsize(os.path.join(src, 'arena.pac'))))
