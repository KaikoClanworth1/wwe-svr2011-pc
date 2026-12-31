#!/usr/bin/env python3
"""Archive reader for the newer WWE 2K games (bakedfile*.cak, "FDIR"): list and extract files, fully decompressed.

Which game an archive is of is its version number (GAMES below). 2K24's (9.2) is measured on a real copy. The others are
written from Bakery's source and checked with archives made for the test (tools/dev/test_k2_cak.py): no real copy was here.

Format knowledge: Nenkai's Bakery / CakeTool (MIT, https://github.com/Nenkai/Bakery) - thank you.
This is our own reader. One thing differs from Bakery: the archive's main key is not derived from the
archive's name (ChaCha20 + SFMT + MetroHash); it is read off the header. The header's cipher chains
on the ciphertext, so only its first u32 (the file count) needs the key, and the file count is also
the file lookup table's size / 12. 8.2 and 8.3 (2K22) use a cipher with a four-byte key: two header fields that are always
0 give it. Each table's CRC-32C then proves the key.

Oodle: the player's own oo2core_*_win64.dll (in the game's folder). We never ship it.

  k24_cak.py list <cak> [filter]
  k24_cak.py get <cak> <path in archive> <out file>      (textures come out as .dds data)
  k24_cak.py find <folder with the .cak files> <filter>   (newest archive last)
"""
import ctypes
import os
import re
import struct
import sys

SECTOR = 0x400
# archive version -> the game. Only TESTED ones were tried with a real copy; the rest is "experimental" wherever it is shown.
GAMES = {(6, 7): 'WWE 2K20', (6, 8): 'WWE 2K20', (8, 2): 'WWE 2K22', (8, 3): 'WWE 2K22', (8, 7): 'WWE 2K23',
         (9, 2): 'WWE 2K24', (9, 3): 'WWE 2K25'}
TESTED = {(9, 2)}
_ZEROS = 68          # (header without its first 8 bytes, v8: two u32 that are 0; four bytes later from v9 on)
TEX = 0x21584554   # 'TEX!'

_CRC = None


def crc32c(data, crc=0):
    global _CRC
    if _CRC is None:
        _CRC = []
        for n in range(256):
            c = n
            for _ in range(8):
                c = (c >> 1) ^ 0x82F63B78 if c & 1 else c >> 1
            _CRC.append(c)
    crc ^= 0xFFFFFFFF
    t = _CRC
    for b in data:
        crc = t[(crc ^ b) & 0xFF] ^ (crc >> 8)
    return crc ^ 0xFFFFFFFF


def xor_chain(data, key):
    """The header / table cipher (v8.7+): 8-byte steps, each u32 xored with the cipher u32 before it."""
    n8 = len(data) // 8
    out = bytearray(len(data))
    if n8:
        try:
            import numpy as np
            c = np.frombuffer(data, dtype='<u4', count=n8 * 2)
            o = np.empty(n8 * 2, dtype='<u4')
            o[1::2] = c[1::2] ^ c[0::2]
            o[2::2] = c[2::2] ^ c[1:-1:2]
            o[0] = c[0] ^ np.uint32(key)
            out[:n8 * 8] = o.tobytes()
            last = int(c[-1])
        except ImportError:
            last = key
            for i in range(n8):
                v1, v2 = struct.unpack_from('<II', data, i * 8)
                struct.pack_into('<II', out, i * 8, v1 ^ last, v2 ^ v1)
                last = v2
    else:
        last = key
    for i in range(n8 * 8, len(data)):
        out[i] = data[i] ^ (last & 0xFF)
        last ^= out[i]
    return bytes(out)


def _bytes(data, make):
    """data through a byte cipher that repeats after 256 bytes: make(i) -> the 256 values of byte i"""
    out = bytearray(data)
    for i in range(min(256, len(out))):
        out[i::256] = out[i::256].translate(_table(make, i))
    return bytes(out)


def _table(make, i):
    return bytes(make(i, c) for c in range(256))


def rotate_crypt(data, key):
    """8.3's cipher, whole; 8.7 and later use it for the first 0x100 bytes of a file. key: u32"""
    kb = struct.pack('<I', key)

    def one(i, c):
        r, l = ((i - 1) ^ 5) & 7, (i + 1) & 7
        c = ((c >> r) | (c << (8 - r))) & 0xFF
        c ^= (i + kb[(i + 1) % 4] - 1) & 0xFF
        return ((c << l) | (c >> (8 - l))) & 0xFF
    return _bytes(data, one)


def add_crypt(data, key):
    """8.2's cipher: xor with the byte's number + the key's byte"""
    kb = struct.pack('<I', key)
    return _bytes(data, lambda i, c: c ^ ((i + kb[i % 4]) & 0xFF))


def _swap(v):
    return struct.unpack('>I', struct.pack('<I', v & 0xFFFFFFFF))[0]


def _fnv_signed(b):
    v = 0xCBF29CE484222325
    for x in b:
        if x >= 0x80:
            x |= 0xFFFFFFFFFFFFFF00      # the game xors the byte sign-extended
        v = (0x100000001B3 * (x ^ v)) & 0xFFFFFFFFFFFFFFFF
    return v


def _crc_raw(crc, data):
    """the processor's crc32 instruction: nothing turned over before or after"""
    return crc32c(data, crc ^ 0xFFFFFFFF) ^ 0xFFFFFFFF


class Entry:
    __slots__ = ('path', 'csize', 'kind', 'offset', 'size', 'flags', 'ends', 'crc')

    @property
    def compressed(self):
        # measured on 2K24: the low byte is 0 on every file; a file is compressed when it has a chunk size
        return self.chunk != 0 and self.size != 0

    @property
    def encrypted(self):
        return (self.flags >> 8) & 1

    @property
    def chunk(self):
        return ((self.flags >> 16) & 0x3FFF) * SECTOR


class Cak:
    def __init__(self, path, check=True):
        self.path = path
        self.f = open(path, 'rb')
        head = self.f.read(0x5C)
        if len(head) < 0x5C or head[:4] != b'FDIR':
            raise ValueError('not a FDIR archive: ' + path)
        ver, flags = struct.unpack_from('<HH', head, 4)
        self.version = v = (ver & 0xFF, ver >> 8)
        if v not in GAMES:
            raise ValueError('archive version %d.%d is not read' % v)
        self.game = GAMES[v]
        self.scrambled = flags >> 15 if v >= (8, 7) else flags >> 14 & 1
        self.files_scrambled = flags >> 15 if v < (8, 7) else None      # (from 8.7 on each file says it itself)
        first = 12 if v >= (9, 0) else 8                               # (where the five tables' records start)
        body = head[8:0x5C if v >= (9, 0) else 0x58]
        self.key = 0
        if self.scrambled and v in ((8, 2), (8, 3)):
            z = body[_ZEROS:_ZEROS + 4]
            if v == (8, 2):
                kb = [(z[i] - (_ZEROS + i)) & 0xFF for i in range(4)]
            else:
                kb = [0] * 4
                for i in range(_ZEROS, _ZEROS + 4):
                    r = ((i - 1) ^ 5) & 7
                    c = body[i]
                    kb[(i + 1) % 4] = (((c >> r) | (c << (8 - r))) - i + 1) & 0xFF
            self.key = struct.unpack('>I' if v == (8, 2) else '<I', bytes(kb))[0]
        elif self.scrambled:
            # everything but the first u32 comes out without the key
            plain = xor_chain(body, 0)
            count = struct.unpack_from('<I', plain, first + 12)[0] // 12
            self.key = struct.unpack_from('<I', body, 0)[0] ^ count
        if self.scrambled:
            body = self._table(body)
        nfiles, ndirs = struct.unpack_from('<II', body, 0)
        secs = [struct.unpack_from('<III', body, first + i * 12) for i in range(5)]   # size, crc, offset
        self.nfiles, self.ndirs = nfiles, ndirs
        whole = os.path.getsize(path)
        if secs[1][0] != nfiles * 12 or any(o + n > whole for n, _c, o in secs):
            raise ValueError('the tables of %s are not where they should be' % path)

        def section(i, do_check):
            size, crc, off = secs[i]
            self.f.seek(off)
            d = self.f.read(size)
            if self.scrambled:
                d = self._table(d)
                if do_check and crc32c(d) != crc:
                    raise ValueError('table %d of %s: checksum differs (wrong key?)' % (i, path))
            return d

        # 0 dir lookup, 1 file lookup, 2 file entries, 3 dir entries, 4 strings
        section(0, check)            # the smallest table: proves the key
        ents = section(2, False)
        dirs = section(3, False)
        self._strings = section(4, False)
        dir_names = []
        o = 0
        for _ in range(ndirs):
            _h, so, nsub, _p, nfile, _p2 = struct.unpack_from('<QIHHHH', dirs, o)
            o += 0x14 + 4 * (nsub + nfile)
            dir_names.append(self._str(so))
        self.entries = []
        self.by_path = {}
        o = 0
        for _ in range(nfiles):
            e = Entry()
            e.ends, e.crc = (), None
            if v >= (9, 0):
                so, parent, csize, kind, off, size, nch, fl = struct.unpack_from('<IIIIQIHI', ents, o)
                o += 0x22
                e.ends = struct.unpack_from('<%dI' % nch, ents, o)
                o += 4 * nch
            elif v == (8, 7):
                so, parent, csize, off, kind, size, fl = struct.unpack_from('<IIIQIIB', ents, o)
                o += 0x1D
                fl = 0x100 if fl else 0
            else:
                so, parent, e.crc, csize, off, kind = struct.unpack_from('<IIIIQI', ents, o)
                o += 0x1C
                size, fl = csize, 0x100 if self.files_scrambled else 0
                if v >= (8, 0):
                    size = struct.unpack_from('<I', ents, o)[0]
                    o += 4
            d = dir_names[parent]
            e.path = self._str(so) if v < (8, 0) else (d + '/' if d else '') + self._str(so)     # (before 8: the whole path)
            e.path = e.path.replace('\\', '/')
            e.csize, e.kind, e.offset, e.size, e.flags = csize, kind, off, size, fl
            self.entries.append(e)
            self.by_path[e.path.lower()] = e
        self._tdb = None

    def _table(self, d):
        """The header's or a table's content, from v8.2 / 8.3 / all others' cipher."""
        if self.version == (8, 2):
            return add_crypt(d, _swap(self.key))
        return (rotate_crypt if self.version == (8, 3) else xor_chain)(d, self.key)

    def _str(self, off):
        s = self._strings
        if self.version < (8, 0):
            return s[off:s.index(b'\0', off)].decode('ascii', 'replace')
        n = s[off]
        raw = s[off + 1:off + 1 + n]
        if not self.scrambled:
            return raw.decode('ascii', 'replace')
        if self.version == (8, 3):
            return rotate_crypt(raw, off).decode('ascii', 'replace')
        if self.version == (8, 2):
            off = _swap(off)
        # the key is the string's own offset; the shift count wraps at 32 as in the game
        return bytes((raw[i] ^ (i + (off >> ((8 * i) & 31)))) & 0xFF for i in range(n)).decode('ascii', 'replace')

    def close(self):
        self.f.close()

    def find(self, text):
        t = text.lower()
        return [e for e in self.entries if t in e.path.lower()]

    def _file_key(self, e):
        v, k, m = self.version, self.key, 0xFFFFFFFF
        if v[0] == 6:
            return e.csize ^ k ^ (m if v == (6, 7) else 0)
        if v == (8, 2):
            return _swap(e.crc)
        if v == (9, 2):
            h = _fnv_signed(struct.pack('<IIIIQ', ~e.csize & m, e.csize, ~k & m, k, ~e.offset & 0xFFFFFFFFFFFFFFFF))
            return ((h & m) ^ (~(h >> 32) & m)) & m
        if v == (9, 3):
            mix = ~(e.offset ^ k) & 0xFFFFFFFFFFFFFFFF
            h = _fnv_signed(struct.pack('<IIQIIII', k, ~e.csize & m, mix, e.csize, ~k & m, _crc_raw(mix >> 32, struct.pack('<I', mix & m)),
                                        _crc_raw(~k & m, struct.pack('<I', e.csize))))
            out = 0
            for b in struct.pack('<Q', h):
                out = ((out << 4) + b) & m
                out = (out ^ (out & 0xF0000000) >> 24) & 0x0FFFFFFF
            return ~out & m
        if v == (8, 3):
            h = _fnv_signed(struct.pack('<QQQ', k, e.csize, e.offset))
        else:                                                           # 8.7
            h = _fnv_signed(struct.pack('<IIQII', k, ~k & m, e.offset, e.csize, ~e.csize & m))
        return (h & m) ^ (h >> 32)

    def stored(self, e):
        """The file as stored: descrambled, still compressed."""
        if e.csize == 0:
            return b''
        self.f.seek(e.offset)
        n = e.ends[-1] if e.ends else e.csize
        d = self.f.read(n)
        if e.encrypted:
            v, key = self.version, self._file_key(e)
            if v[0] == 6:
                d = xor_chain(d, key)
            elif v == (8, 2):
                d = add_crypt(d, key)
            elif v == (8, 3):
                d = rotate_crypt(d, key)
            else:
                n = min(e.csize, 0x100)
                d = rotate_crypt(d[:n], key) + d[n:]
            if e.crc is not None and len(d) <= 1 << 18 and crc32c(d) != e.crc:     # (a big one would take seconds)
                raise ValueError('%s: checksum differs' % e.path)
        return d

    def _whole(self, e, d):
        """Before v9 a file is packed in one piece, or lies in a "RES!" box that says how."""
        if d[:4] == b'RES!':
            size, how, full = struct.unpack_from('<III', d, 0x0C)
            d = d[0x18:0x18 + size]
            if how == 0:
                return d
            if struct.pack('<I', how) not in (b'OODL', b'KRK!'):
                raise ValueError('%s: packed in a way that is not read (%08X)' % (e.path, how))
        elif e.size == len(d):
            return d
        else:
            full = e.size
        d = oodle(d, full)
        if d is None:
            raise ValueError('Oodle could not open %s' % e.path)
        return d

    def texture_header(self, e):
        """9.3 on: a texture's file is its pixels alone; what they are is in the archive's _textures.tdb, by the path's hash."""
        if self._tdb is None:
            self._tdb = {}
            t = self.by_path.get('_textures.tdb')
            d = self._chunks(t, self.stored(t)) if t else b''
            if d[:4] in (b'T_DB', b'_TDB'):
                n, step = struct.unpack_from('<II', d, 8)
                for i in range(n):
                    o = 16 + i * step
                    self._tdb[struct.unpack_from('<Q', d, o)[0]] = d[o + 8:o + step]
        h = 0xCBF29CE484222325
        for x in e.path.lower().encode('latin1', 'replace'):
            h = ((h ^ x) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
        return self._tdb.get(h)

    def _chunks(self, e, d, first_cut=0):
        if not e.compressed:
            return d
        out = []
        co = 0
        done = 0
        step = e.chunk
        for i, end in enumerate(e.ends):
            n = end - (e.ends[i - 1] if i else 0)
            if i == 0:
                n -= first_cut
            want = min(done + step, e.size) - done
            c = d[co:co + n]
            if want != n:
                c = oodle(c, want)
                if c is None:
                    raise ValueError('Oodle could not open chunk %d of %s' % (i, e.path))
            out.append(c)
            done += want
            co += n
        if done != e.size:
            raise ValueError('%s: %d bytes of %d' % (e.path, done, e.size))
        return b''.join(out)

    def read(self, e, dds=True):
        """The file's real content. Textures: a .dds file (dds=True) or (40-byte header, pixel data)."""
        if isinstance(e, str):
            e = self.by_path[e.replace('\\', '/').lower()]
        d = self.stored(e)
        if self.version < (9, 0):
            d = self._whole(e, d)
            return unpack_tex(d, dds) if d[:4] == b'TEX!' else d
        if e.kind == TEX and self.version >= (9, 3):
            meta, pix = self.texture_header(e), self._chunks(e, d)
            if meta is None:
                raise ValueError('%s is not in the list of textures' % e.path)
            return tex_to_dds(meta, pix) if dds else (meta, pix)
        if e.kind == TEX and len(d) >= 0x28:
            meta, rest = d[:0x28], d[0x28:]
            pix = self._chunks(e, rest, 0x28) if tex_compressed(meta) else rest
            if dds:
                return tex_to_dds(meta, pix)
            return meta, pix
        return self._chunks(e, d)


_OODLE = None
OODLE_DIRS = []


def oodle_in(folder):
    """The game's own Oodle library in a folder ('' none), the newest: every version of it opens what the older ones packed."""
    try:
        have = [(int(m.group(1)), n) for n in os.listdir(folder) for m in [re.match(r'oo2core_(\d+)_win64\.dll$', n, re.I)] if m]
    except OSError:
        have = []
    return os.path.join(folder, max(have)[1]) if have else ''


def oodle_dll():
    global _OODLE
    if _OODLE is None:
        dirs = list(OODLE_DIRS)
        if os.environ.get('K24_GAME'):
            dirs.append(os.environ['K24_GAME'])
        for d in dirs:
            p = oodle_in(d)
            if p:
                lib = ctypes.WinDLL(p)
                f = lib.OodleLZ_Decompress
                f.restype = ctypes.c_longlong
                f.argtypes = ([ctypes.c_char_p, ctypes.c_longlong, ctypes.c_char_p, ctypes.c_longlong] +
                              [ctypes.c_int] * 3 + [ctypes.c_void_p, ctypes.c_longlong, ctypes.c_void_p,
                                                    ctypes.c_void_p, ctypes.c_void_p, ctypes.c_longlong, ctypes.c_int])
                _OODLE = f
                break
        else:
            raise RuntimeError("oo2core_*_win64.dll not found: set K24_GAME to the game's folder")
    return _OODLE


def oodle(src, size):
    f = oodle_dll()
    out = ctypes.create_string_buffer(size + 64)
    r = f(src, len(src), out, size, 1, 0, 0, None, 0, None, None, None, 0, 3)
    return out.raw[:size] if r == size else None


# Texture header ("TEX!" files, version 13, 0x28 bytes): u8 version, u8 dimension, u16 width, height, depth,
# u64 hash, 4 x u16, u32 full size of the pixel data, u32 format hash, u8 (bit 0 sRGB, type above), u8 mip count,
# 2 x u8, u8 flags (bit 2: the pixel data is compressed), 3 x u8.  (Layout from Bakery's TextureMeta.)
TEX_FORMATS = {0x7FD9CD97: 'BC1', 0x6C893E63: 'BC2', 0x9EE2BD60: 'BC3', 0x4A28D98B: 'BC4', 0xB8435A88: 'BC5',
               0x85121088: 'BC6H', 0x59782A7F: 'BC7', 0x767C77E0: 'RGBA8'}
_FOURCC = {'BC1': b'DXT1', 'BC2': b'DXT3', 'BC3': b'DXT5', 'BC4': b'ATI1', 'BC5': b'ATI2'}
_DXGI = {'BC6H': 95, 'BC7': 98, 'RGBA8': 28}


def tex_info(meta):
    ver, dim, w, h, depth = struct.unpack_from('<BBHHH', meta, 0)
    if ver not in (13, 14):          # (14, 2K25: the same but for 8 bytes more at the end)
        raise ValueError('texture header version %d is not read' % ver)
    size, fmt, bits, mips = struct.unpack_from('<IIBB', meta, 0x18)
    return {'width': w, 'height': h, 'depth': depth, 'dimension': dim, 'size': size,
            'format': TEX_FORMATS.get(fmt, '%08X' % fmt), 'srgb': bits & 1, 'mips': mips, 'flags': meta[0x24]}


def unpack_tex(d, dds=True):
    """A texture file of 2K20 to 2K23 ("TEX!", header 9, 10 or 11, pixels) -> .dds, or (a header as 2K24 has it, pixels)."""
    ver = d[4]
    if d[:4] != b'TEX!' or ver not in (9, 10, 11):
        raise ValueError('texture header version %d is not read' % ver)
    w, h, depth = struct.unpack_from('<HHH', d, 8)
    fmt, _type, srgb = struct.unpack_from('<IIB', d, 24)
    if ver == 9:
        mips, dim = d[33], d[34]
        size, tag = struct.unpack_from('<I4s', d, 36)
        o, full = 44, size
    else:
        mips, dim = d[14], d[15]
        if ver == 10:
            size, tag = struct.unpack_from('<I4s', d, 36)
            o, full = 44, size
        else:
            full, tag = struct.unpack_from('<I', d, 36)[0], b''
            size, o = (struct.unpack_from('<I', d, 40)[0], 44) if d[35] else (full, 40)
    if tag == b'CRN!':
        raise ValueError('this picture is packed with Crunch, which is not read')
    if len(d) - o < size <= len(d) - o + 4:      # (9 and 10: whether the word after the size is a field or the first pixels)
        o = len(d) - size
    pix = d[o:o + size]
    if ver == 11 and d[35]:
        pix = oodle(pix, full)
    if pix is None or len(pix) != full:
        raise ValueError("the picture's pixels are not all there")
    meta = struct.pack('<BBHHHQ4HIIBB2B4B', 13, dim, w, h, depth, 0, 0, 0, 0, 0, full, fmt, srgb & 1, mips, 0, 0, 0, 0, 0, 0)
    return tex_to_dds(meta, pix) if dds else (meta, pix)


def tex_compressed(meta):
    return bool(meta[0x24] & 4)


def tex_to_dds(meta, pix):
    """A .dds file from a texture's header and pixel data (2D textures; mips as stored, largest first)."""
    t = tex_info(meta)
    f = t['format']
    block = f.startswith('BC')
    fourcc = _FOURCC.get(f, b'DX10')
    if not block and f != 'RGBA8':
        raise ValueError('texture format %s is not converted' % f)
    bpb = 8 if f in ('BC1', 'BC4') else 16
    linear = max(1, (t['width'] + 3) // 4) * max(1, (t['height'] + 3) // 4) * bpb if block else t['width'] * t['height'] * 4
    flags = 0x1 | 0x2 | 0x4 | 0x1000 | (0x80000 if block else 0x8) | (0x20000 if t['mips'] > 1 else 0)
    head = struct.pack('<4s7I', b'DDS ', 124, flags, t['height'], t['width'], linear, 0, max(1, t['mips']))
    head += bytes(44)
    if fourcc == b'DX10' and f == 'RGBA8':
        head += struct.pack('<2I4s5I', 32, 0x41, b'', 32, 0xFF, 0xFF00, 0xFF0000, 0xFF000000)
    else:
        head += struct.pack('<2I4s5I', 32, 0x4, fourcc, 0, 0, 0, 0, 0)
    head += struct.pack('<5I', 0x1000 | (0x400008 if t['mips'] > 1 else 0), 0, 0, 0, 0)
    if fourcc == b'DX10' and f != 'RGBA8':
        head += struct.pack('<5I', _DXGI[f] + (1 if t['srgb'] else 0), 3, 0, 1, 0)
    return head + pix


def open_folder(folder):
    """All archives of a folder, oldest first (a later archive's copy of a path is the newer one)."""
    names = sorted(n for n in os.listdir(folder) if n.lower().startswith('bakedfile') and n.lower().endswith('.cak'))
    return [Cak(os.path.join(folder, n)) for n in names]


def main(a):
    if len(a) < 2:
        print(__doc__)
        return 1
    if a[0] == 'find':
        OODLE_DIRS.append(a[1])
        for c in open_folder(a[1]):
            for e in c.find(a[2]):
                print('%s|%s|%d|%d' % (os.path.basename(c.path), e.path, e.size, e.csize))
        return 0
    OODLE_DIRS.append(os.path.dirname(os.path.abspath(a[1])))
    c = Cak(a[1])
    if a[0] == 'list':
        flt = a[2].lower() if len(a) > 2 else ''
        print('# %s v%d.%d key %08X files %d' % (os.path.basename(a[1]), c.version[0], c.version[1], c.key, c.nfiles))
        for e in c.entries:
            if flt in e.path.lower():
                print('%s|%d|%d|%08X' % (e.path, e.size, e.csize, e.flags))
    elif a[0] == 'get':
        d = c.read(a[2])
        os.makedirs(os.path.dirname(os.path.abspath(a[3])), exist_ok=True)
        with open(a[3], 'wb') as f:
            f.write(d)
        print('%s: %d bytes' % (a[3], len(d)))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
