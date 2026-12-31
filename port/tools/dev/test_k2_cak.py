#!/usr/bin/env python3
"""tools/k24_cak.py against archives of every version it knows, without a copy of the games.

  py test_k2_cak.py <Bakery.CLI.exe> <an empty work folder> [<a .mdl> ...]

Bakery (Nenkai, MIT, https://github.com/Nenkai/Bakery) packs a small folder as each version. This script then locks the archive as
the games do (Bakery can't), with the key Bakery itself works out from the archive's name. Bakery must unpack the locked
archive right - so the lock is the real one - and our reader, which finds the key without the name, must give the same files.
What this can't show: whether a real game's files hold what 2K24's do.
"""
import ctypes
import os
import re
import shutil
import struct
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import k24_cak as K  # noqa: E402


def rotate_lock(data, key):
    kb = struct.pack('<I', key)

    def one(i, c):
        r, l = ((i - 1) ^ 5) & 7, (i + 1) & 7
        c = ((c >> l) | (c << (8 - l))) & 0xFF
        c ^= (i + kb[(i + 1) % 4] - 1) & 0xFF
        return ((c << r) | (c >> (8 - r))) & 0xFF
    return K._bytes(data, one)


def chain_lock(data, key):
    out, last = bytearray(data), key
    for o in range(0, len(data) // 8 * 8, 8):
        a, b = struct.unpack_from('<II', data, o)
        c = a ^ last
        last = b ^ c
        struct.pack_into('<II', out, o, c, last)
    for o in range(len(data) // 8 * 8, len(data)):
        out[o] = data[o] ^ (last & 0xFF)
        last ^= data[o]
    return bytes(out)


def mend(path):
    """A 9.9 archive of Bakery 2.0.1 -> 9.3: the same but for one byte more a chunk in the list of files. (Its own 9.2 and 9.3 archives
    have that byte too, and names written over the first file: not even Bakery opens them. 9.2 = 2K24 is tried on the real game.)"""
    d = bytearray(open(path, 'rb').read())
    d[5] = 3
    n, at = struct.unpack_from('<I', d, 8)[0], 8 + 12 + 2 * 12
    size, _crc, o = struct.unpack_from('<III', d, at)
    out, i = b'', o
    for _ in range(n):
        chunks = struct.unpack_from('<H', d, i + 0x1C)[0]
        out += d[i:i + 0x22 + 4 * chunks]
        i += 0x22 + 5 * chunks
    assert i - o == size
    d[o:o + size] = out + bytes(size - len(out))
    struct.pack_into('<I', d, at, len(out))
    open(path, 'wb').write(d)


def lock(src, dst, key):
    d = bytearray(open(src, 'rb').read())
    c = K.Cak(src)
    v, c.key = c.version, key
    table = (lambda t, k: K.add_crypt(t, K._swap(k))) if v == (8, 2) else rotate_lock if v == (8, 3) else chain_lock
    flags = struct.unpack_from('<H', d, 6)[0] | (0x8000 if v >= (8, 7) else 0xC000)
    struct.pack_into('<H', d, 6, flags)
    n9 = v >= (9, 0)
    first, end = (12, 0x5C) if n9 else (8, 0x58)
    secs = [struct.unpack_from('<III', d, 8 + first + i * 12) for i in range(5)]
    o = secs[2][2]
    for e in c.entries:
        size = (0x22 + 4 * len(e.ends)) if n9 else 0x1D if v == (8, 7) else 0x20 if v[0] == 8 else 0x1C
        raw = bytes(d[e.offset:e.offset + e.csize])
        if v < (8, 7):
            e.crc = K.crc32c(raw)
            struct.pack_into('<I', d, o + 8, e.crc)
        elif v == (8, 7):
            d[o + 0x1C] = 1
        else:
            struct.pack_into('<I', d, o + 0x1E, struct.unpack_from('<I', d, o + 0x1E)[0] | 0x100)
        k = c._file_key(e)
        if v[0] == 6:
            raw = chain_lock(raw, k)
        elif v == (8, 2):
            raw = K.add_crypt(raw, k)
        elif v == (8, 3):
            raw = rotate_lock(raw, k)
        else:
            raw = rotate_lock(raw[:0x100], k) + raw[0x100:]
        d[e.offset:e.offset + e.csize] = raw
        o += size
    if v[0] >= 8:                                   # the names
        o, stop = secs[4][2], secs[4][2] + secs[4][0]
        while o < stop:
            n, at = d[o], o - secs[4][2]
            s = bytes(d[o + 1:o + 1 + n])
            if v == (8, 3):
                s = rotate_lock(s, at)
            else:
                a = K._swap(at) if v == (8, 2) else at
                s = bytes(s[i] ^ ((i + (a >> ((8 * i) & 31))) & 0xFF) for i in range(n))
            d[o + 1:o + 1 + n] = s
            o += n + 2
    for i, (size, _crc, off) in enumerate(secs):
        t = bytes(d[off:off + size])
        struct.pack_into('<I', d, 8 + first + i * 12 + 4, K.crc32c(t))
        d[off:off + size] = table(t, key)
    d[8:end] = table(bytes(d[8:end]), key)
    open(dst, 'wb').write(d)
    c.close()


def pack(data):
    """data through the Oodle library beside Bakery, as the games pack it (Kraken)"""
    K.oodle_dll()
    f = ctypes.WinDLL(K.oodle_in(K.OODLE_DIRS[-1])).OodleLZ_Compress
    f.restype = ctypes.c_longlong
    f.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_longlong, ctypes.c_char_p, ctypes.c_int] + [ctypes.c_void_p] * 4 + [ctypes.c_longlong]
    out = ctypes.create_string_buffer(len(data) + 65536)
    n = f(8, data, len(data), out, 4, None, None, None, None, 0)
    return out.raw[:n]


def main(bakery, work, models):
    K.OODLE_DIRS.append(os.path.dirname(os.path.abspath(bakery)))
    say = lambda *a: subprocess.run([bakery, *a], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=work).stdout.decode('utf8', 'replace')  # noqa: E731
    files = {'Props/0001_Test/a_long_file_name_0123456789_abcdefghijklmnopqrstuvwxyz.bin': bytes((i * i >> 3) & 0xFF for i in range(5000)),
             'Props/0001_Test/small.bin': b'0123456789', 'readme.txt': b'words and words and words ' * 400,
             'Sound/deep/er/big.jsfb': bytes((i >> 5) & 0xFF for i in range(90001))}
    for m in models:
        files['Props/0001_Test/' + os.path.basename(m)] = open(m, 'rb').read()
    px = bytes((i * 7) & 0xFF for i in range(64 * 32 // 2))
    dds = K.tex_to_dds(struct.pack('<BBHHHQ4HIIBB2B4B', 13, 2, 64, 32, 1, 0, 0, 0, 0, 0, len(px), 0x7FD9CD97, 0, 1, 0, 0, 0, 0, 0, 0), px)
    bad = 0
    for v in sorted(set(K.GAMES) - K.TESTED):
        name, tree = 'bakedfile%d%d' % v, os.path.join(work, 'in%d%d' % v)
        shutil.rmtree(tree, ignore_errors=True)
        if v >= (9, 0):
            mine, want = dict(files), {n.lower(): d for n, d in files.items()}
        else:       # (Bakery packs nothing for these: what is packed is put in here. 6: the names are whole paths, Bakery writes the last part)
            mine, want = {}, {}
            for i, (n, d) in enumerate(files.items()):
                n, z = re.sub(r'\.\w+$', '.bin', n) if not n.endswith('.mdl') else n + '.bin', pack(d)
                box = [b'RES!' + struct.pack('<IIIII', 1, 0, len(z), 0x4C444F4F, len(d)) + z, b'RES!' + struct.pack('<IIIII', 1, 0, len(d), 0, len(d)) + d]
                mine[n] = d if v[0] == 8 and i % 4 == 0 else z if v[0] == 8 and i % 4 == 1 and len(z) < len(d) else box[i % 2]
                want[(n if v[0] > 6 else n.rsplit('/', 1)[-1]).lower()] = d
        if v >= (9, 0):
            mine['Props/0001_Test/Textures/pic_color.dds'] = dds
            want['props/0001_test/textures/pic_color.tex'] = px
        for n, d in mine.items():
            p = os.path.join(tree, n)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'wb').write(d)
        plain, locked = os.path.join(work, 'plain', name + '.cak'), os.path.join(work, 'locked', name + '.cak')
        for p in (plain, locked):
            os.makedirs(os.path.dirname(p), exist_ok=True)
        log = say('bake', '-i', tree, '-v', '9.9' if v == (9, 3) else '%d.%d' % v, '-o', plain)
        if not os.path.exists(plain):
            print('%d.%d  not packed by Bakery: %s' % (*v, log.strip()[-200:]))
            bad += 1
            continue
        if v[0] == 9:
            mend(plain)
        if v[0] == 8:       # (the full size of those packed without a box)
            c, d = K.Cak(plain), bytearray(open(plain, 'rb').read())
            o = struct.unpack_from('<I', d, 8 + 8 + 2 * 12 + 8)[0]
            for e in c.entries:
                if c.stored(e)[:4] != b'RES!':
                    struct.pack_into('<I', d, o + (0x18 if v == (8, 7) else 0x1C), len(want[e.path.lower()]))
                o += 0x1D if v == (8, 7) else 0x20
            c.close()
            open(plain, 'wb').write(d)
        d = bytearray(open(plain, 'rb').read())
        struct.pack_into('<H', d, 6, struct.unpack_from('<H', d, 6)[0] | (0x8000 if v >= (8, 7) else 0xC000))
        open(locked, 'wb').write(d)
        key = re.search(r'Crypto Key: ([0-9A-Fa-f]{8})', say('list-files', '-i', locked))
        if not key:
            print('%d.%d  Bakery names no key' % v)
            bad += 1
            continue
        key = int(key.group(1), 16)
        lock(plain, locked, key)
        said = []
        for p in (plain, locked):
            c = K.Cak(p)
            got = {q: c.read(e) if e.kind != K.TEX else c.read(e, dds=False)[1] for q, e in c.by_path.items() if q != '_textures.tdb'}
            pic = [c.read(e) == dds for e in c.entries if e.kind == K.TEX]
            said.append(got == want and all(pic) and c.key == (key if p == locked else 0))
            c.close()
        out = os.path.join(work, 'out%d%d' % v)
        shutil.rmtree(out, ignore_errors=True)
        log = say('unpack-cak', '-i', locked, '-o', out)
        theirs = {os.path.relpath(os.path.join(a, n), out).replace('\\', '/').lower(): open(os.path.join(a, n), 'rb').read() for a, _d, f in os.walk(out) for n in f}
        same = all(theirs.get(n) == d for n, d in want.items() if not n.endswith('.tex'))
        bad += not (all(said) and same)
        print('%d.%d %s  files %d  plain %s  locked %s  Bakery opens the locked one %s' % (*v, K.GAMES[v], len(want), *said, same))
        if not same:
            print(sorted(theirs)[:9], log.strip()[-500:])
    print('FAILED: %d' % bad if bad else 'all right')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1], os.path.abspath(sys.argv[2]), sys.argv[3:]))
