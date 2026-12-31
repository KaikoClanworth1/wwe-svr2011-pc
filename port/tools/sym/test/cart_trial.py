"""cart_trial.py - symcity of a set as a trial set whose match starts in room 124, by the shopping cart (row V12)

    py cart_trial.py <mods folder> <trial mods folder>        e.g. .../mods_12 .../mods_12d

Every file is a hard link to the set's own, so it takes no room and nothing is converted; only manifest.txt is a new file: the row starts in 124, with that
room's box, start places and weapons as in the room's own mod (sym124's manifest, by build_room.py). Delete the folder afterwards; the set stays.
"""
import os
import re
import sys

src, out = sys.argv[1], sys.argv[2]
if os.path.exists(out):
    sys.exit('%s is there already' % out)
one = open(os.path.join(src, 'sym124', 'manifest.txt'), encoding='utf-8').read()
for mod in ('symcity', '_hctp_weapons', '_sym_music'):
    for at, _, names in os.walk(os.path.join(src, mod)):
        to = os.path.join(out, os.path.relpath(at, src))
        os.makedirs(to)
        for n in names:
            if (mod, n) != ('symcity', 'manifest.txt'):
                os.link(os.path.join(at, n), os.path.join(to, n))
text = open(os.path.join(src, 'symcity', 'manifest.txt'), encoding='utf-8').read()
for key in ('box', 'camera_height', 'hctp', 'weapons', 'start'):
    line = re.search(r'(?m)^%s=.*$' % key, one).group(0)
    text, n = re.subn(r'(?m)^%s=.*$' % key, lambda m: line, text)
    assert n == 1, key
open(os.path.join(out, 'symcity', 'manifest.txt'), 'w', encoding='utf-8', newline='\n').write(text)
keys = [ln.strip() for ln in open(os.path.join(out, 'symcity', 'hctp.txt'), encoding='utf-8', errors='replace') if re.match(r'key 1295[78] ', ln)]
print('starts in 124; the cart\'s two lines: %s (SYM\'s own: 12957 12, 12958 37; HCTP\'s: 15, 41)' % ', '.join(keys))
