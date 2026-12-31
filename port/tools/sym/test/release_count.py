"""The release list in docs/sym_modding/90_testing.md: counts the rows that are not PASS and writes the numbers at its top.

    py release_count.py          (run it after every change to the list; --check only says whether the numbers are right)
"""
import collections
import os
import re
import sys

DOC = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'docs', 'sym_modding', '90_testing.md')
STATES = ('PASS', 'aid only', 'FAIL', 'not shown')

s = open(DOC, encoding='utf-8', newline='').read()
a, b = s.index('## Release list'), s.index('## How to play it')
n, open_rows = collections.Counter(), []
for l in s[a:b].splitlines():
    c = [x.strip() for x in l.strip().strip('|').split('|')]
    if not l.startswith('| ') or len(c) != 6 or c[0] == 'no.':
        continue
    if c[3] not in STATES:
        sys.exit('release_count: row %s has the state "%s", not one of %s' % (c[0], c[3], ', '.join(STATES)))
    n[c[3]] += 1
total = sum(n.values())
line = '**Still not PASS: %d of %d** (%s).' % (total - n['PASS'], total, ', '.join('%s %d' % (k, n[k]) for k in STATES))
new = s[:a] + re.sub(r'\*\*Still not PASS:.*', lambda m: line, s[a:b], count=1) + s[b:]
print(line)
if new != s:
    if '--check' in sys.argv:
        sys.exit('release_count: the line in the list is old')
    open(DOC, 'w', encoding='utf-8', newline='').write(new)
