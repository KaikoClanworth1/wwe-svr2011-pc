#!/usr/bin/env python3
"""Profile-guided optimisation: gives every generated file the counts of its functions, wherever the counting build had them.

pgo_spread.py <profile folder> <new profile folder> <generated/default folder>
pgo_spread.py --count <new profile folder> <build folder>      after the build: how many functions used their counts

GCC looks a function's counts up only in the profile of the file the function is in. The code generator deals the
functions out to its files anew whenever hooks or functions are added, so after such a change most counts are left out,
without a warning (2.2.4's profile in 2.3.0: 9 of 84 functions with counts in one file). A function's record is found by
an id made from its name, and holds a checksum of its shape (branches), so all the records can stand in one file: every
generated file gets that file (hard links). The port's own files keep theirs as they are. A folder this made is made
again when the profile or the number of generated files is another; ninja doesn't see that (it knows no .gcda files), so
remove the objects then.
"""
import glob
import hashlib
import os
import re
import shutil
import struct
import sys

FUNCTION, ARCS, SUMMARY = 0x01000000, 0x01A10000, 0xA1000000
MARK = 'pgo_spread.txt'


def read(path):
    data = open(path, 'rb').read()
    head, summary, functions, at = data[:16], None, [], 16
    if head[:4] != b'adcg':
        sys.exit('%s: not a .gcda file' % path)
    while at + 8 <= len(data):
        tag, length = struct.unpack('<Ii', data[at:at + 8])
        if not tag:
            break
        size = max(length, 0)  # (below 0: that many bytes, all zero, not stored)
        record = data[at:at + 8 + size]
        at += 8 + size
        if tag == SUMMARY:
            summary = record
        elif tag == FUNCTION:
            functions.append([record])
        elif functions:
            functions[-1].append(record)
    return head, summary, functions


def total(function):
    return sum(sum(struct.unpack('<%dq' % ((len(r) - 8) // 8), r[8:])) for r in function[1:]
               if struct.unpack('<I', r[:4])[0] == ARCS)


def count(profile, build):
    """The .gcno files (-ftest-coverage) name every compiled function's id and shape as the profile does."""
    spread = glob.glob(os.path.join(profile, '**', '*svr2011_recomp.0.gcda'), recursive=True)
    notes = glob.glob(os.path.join(build, 'CMakeFiles', 'svr2011_recomp.dir', '**', '*.gcno'), recursive=True)
    if not spread or not notes:
        sys.exit('pgo: nothing to count (%d profiles, %d .gcno files)' % (len(spread), len(notes)))
    shapes = {}
    for fn in read(spread[0])[2]:
        if total(fn):
            ident, _, shape = struct.unpack('<3I', fn[0][8:20])
            shapes[ident] = shape
    known, used = set(), set()
    for f in notes:
        data, tag, at = open(f, 'rb').read(), struct.pack('<I', FUNCTION), 0
        while (at := data.find(tag, at)) >= 0 and at + 20 <= len(data):
            length, ident, _, shape = struct.unpack('<4I', data[at + 4:at + 20])
            if ident in shapes and length < 4096:
                known.add(ident)
                if shapes[ident] == shape:
                    used.add(ident)
            at += 4
    share = 100 * len(used) // max(len(shapes), 1)
    print('pgo: %d of %d functions with counts used them (%d%%), %d changed their shape, %d not found; %d files' %
          (len(used), len(shapes), share, len(known) - len(used), len(shapes) - len(known), len(notes)))
    if share < 50:
        sys.exit('pgo: LESS THAN HALF of the profile is used')


def main():
    if sys.argv[1] == '--count':
        return count(*sys.argv[2:4])
    old, new, generated = sys.argv[1:4]
    files = sorted(glob.glob(os.path.join(old, '**', '*.gcda'), recursive=True))
    names = sorted(os.path.basename(f)[:-4] for f in glob.glob(os.path.join(generated, 'svr2011_recomp.*.cpp')))
    made = hashlib.sha256(b''.join(open(f, 'rb').read() for f in files) + ' '.join(names).encode()).hexdigest()
    mark = os.path.join(new, MARK)
    if os.path.exists(new):
        if not os.path.isfile(mark):
            sys.exit('%s is there already and not from here: move it away first' % new)
        if open(mark).read() == made:
            print('pgo: the spread profile is up to date')
            return
        shutil.rmtree(new)
    recomp = [f for f in files if 'svr2011_recomp.dir#' in f]
    if not recomp:
        sys.exit('no profile of the generated files in %s' % old)
    head, best, summaries = None, {}, []
    for f in sorted(recomp):
        h, summary, functions = read(f)
        head = head or h
        summaries.append(summary)
        for fn in functions:
            if len(fn[0]) < 20:
                continue
            key = struct.unpack('<I', fn[0][8:12])[0]
            if key not in best or total(fn) > total(best[key]):  # (a header's function is in several files)
                best[key] = fn
    summary = max((s for s in summaries if s), key=lambda s: struct.unpack('<2I', s[8:16]))
    blob = head + summary + b''.join(b''.join(best[k]) for k in sorted(best)) + b'\0\0\0\0'
    for f in files:
        if f not in recomp:
            to = os.path.join(new, os.path.relpath(f, old))
            os.makedirs(os.path.dirname(to), exist_ok=True)
            shutil.copyfile(f, to)
    folder = os.path.join(new, os.path.relpath(os.path.dirname(recomp[0]), old))
    os.makedirs(folder, exist_ok=True)
    pattern = re.sub(r'svr2011_recomp\.\d+\.gcda$', '%s.gcda', os.path.basename(next(f for f in recomp if re.search(r'recomp\.\d+\.gcda$', f))))
    first = None
    for n in names:
        to = os.path.join(folder, pattern % n)
        if first:
            os.link(first, to)
        else:
            open(to, 'wb').write(blob)
            first = to
    open(mark, 'w').write(made)
    print('pgo: %d functions, %d with counts, in each of %d generated files; %d other files copied' %
          (len(best), sum(1 for f in best.values() if total(f)), len(names), len(files) - len(recomp)))


main()
