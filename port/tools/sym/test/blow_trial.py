"""blow_trial.py - one room set of a set as a trial set with the 'blow' lines of SYM's disc (row NB11; HCTP's package-contract.md 12.1)

    py blow_trial.py <disc image> <mods folder> <trial mods folder> <set>        e.g. ... .../mods_10 .../mods_10e symcity

Every file is a hard link to the set's own, so it takes no room and nothing is converted; only hctp.txt is a new file: the lines at its top, above the first
room line, one for each act of 2011's list (hctp_blows.py), the amounts read from the disc. It stays outside the repo: the numbers are the disc's.
"""
import hashlib
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), os.path.join(HERE, '..', '..', 'hctp'), os.path.join(HERE, '..', '..')]
import discfs  # noqa: E402
import hctp_blows  # noqa: E402

iso, src, out, name = sys.argv[1:5]
if os.path.exists(out):
    sys.exit('%s is there already' % out)
with discfs.open(iso) as disc:
    blows = hctp_blows.lines(disc, 'sym')
acts = [int(ln.split()[1]) for ln in blows]
# as the game reads them (room_data.cpp, BlowLineRead)
assert all(re.fullmatch(r'blow (3\d{3}|660)( ([0-9]|[12][0-9]|3[01])){4}', ln) and any(int(v) for v in ln.split()[2:]) for ln in blows)
assert len(set(acts)) == len(acts)
text = open(os.path.join(src, name, 'hctp.txt'), 'rb').read()
if re.search(rb'(?m)^blow ', text):
    sys.exit('%s has blow lines already' % name)
end = b'\r\n' if b'\r\n' in text else b'\n'
for mod in (name, '_hctp_weapons', '_sym_music'):
    for at, _, names in os.walk(os.path.join(src, mod)):
        to = os.path.join(out, os.path.relpath(at, src))
        os.makedirs(to)
        for n in names:
            if not (at == os.path.join(src, mod) and mod == name and n == 'hctp.txt'):
                os.link(os.path.join(at, n), os.path.join(to, n))
with open(os.path.join(out, name, 'hctp.txt'), 'wb') as f:
    f.write(b''.join(ln.encode('ascii') + end for ln in blows) + text)
print('%d blow lines, hash %s' % (len(blows), hashlib.sha256('\n'.join(blows).encode()).hexdigest()[:16]))
