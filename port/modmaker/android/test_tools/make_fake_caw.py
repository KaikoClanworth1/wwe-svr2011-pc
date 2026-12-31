"""Test aid: a made-up save for the CAW import tests - no player's data in it.

    python make_fake_caw.py <out folder>

Writes  src/SaveData.dat, src/00CreateSuperStar.cas   a "source save" with one Created Superstar
        dst/SaveData.dat                              an empty-ish "own save" to import into
        pkg/FAKECAW                                   the same .cas inside an Xbox 360 package (STFS "CON ")

Everything is seeded noise with only what launcher/caw_import.c and stfs.c check: the .cas size and its three
header words, SaveData.dat's size and byte-sum checksum, and the package's header fields and block layout
(no hashes: the reader does not check them). The game would not load these; the import code reads them.
"""
import os
import random
import struct
import sys

CAS_SIZE = 1347532
SD_SIZE = 4240352
SD_SUM_FROM, SD_SUM_TO = 0x1C, 0x812DC
TITLE_ID = 0x5451085D


def noise(seed, n, density=64):
    """mostly zeros with a byte of noise now and then (packs well, still tells an offset slip)"""
    r = random.Random(seed)
    b = bytearray(n)
    for i in range(0, n, density):
        b[i + r.randrange(min(density, n - i))] = r.randrange(1, 256)
    return b


REC_BASE, REC_SIZE, MAX_CAW, REC_IN_CAS = 0x13FB8, 0x6BC, 50, 0x1483C4


def save_data(seed, records):
    """records: {slot: bytes} - the Created Superstar table's used slots; the others are empty (all zero)"""
    sd = noise(seed, SD_SIZE)
    sd[REC_BASE:REC_BASE + MAX_CAW * REC_SIZE] = bytes(MAX_CAW * REC_SIZE)
    for slot, rec in records.items():
        sd[REC_BASE + slot * REC_SIZE:REC_BASE + (slot + 1) * REC_SIZE] = rec
    struct.pack_into('>I', sd, 0x18, sum(sd[SD_SUM_FROM:SD_SUM_TO]) & 0xFFFFFFFF)
    return bytes(sd)


def cas(seed):
    c = noise(seed, CAS_SIZE)
    struct.pack_into('>III', c, 0, 0x4B, 0x18, 7)
    c[REC_IN_CAS + 0x20:REC_IN_CAS + 0x22] = b'\0\0'   # it sits in slot 0 of its own save
    return bytes(c)


def record(seed, name, cas_id):
    r = noise(seed, REC_SIZE, 16)
    r[0x22:0x22 + 32] = name.encode('ascii').ljust(32, b'\0')
    r[0x65C:0x660] = cas_id
    return bytes(r)


def data_block(b):
    """stfs.c's data_block for a package with one copy of each hash table (sex 0)"""
    r = (b + 0xAA) // 0xAA + b
    if b < 0xAA:
        return r
    return r + (b + 0x70E4) // 0x70E4


def package(payload, display):
    blocks = (len(payload) + 0xFFF) // 0x1000
    total = blocks + 1                      # + the file table's block
    first = 0xA000                          # header size 0x971A rounded up
    out = bytearray(first + (data_block(total) + 2) * 0x1000)
    out[0:4] = b'CON '
    struct.pack_into('>I', out, 0x340, 0x971A)
    struct.pack_into('>I', out, 0x344, 1)   # saved game
    struct.pack_into('>I', out, 0x360, TITLE_ID)
    out[0x379 + 2] = 1                      # block separation bit 0: one copy of each hash table
    out[0x379 + 3] = 1                      # file table: 1 block ...
    out[0x379 + 5:0x379 + 8] = (0).to_bytes(3, 'little')   # ... at block 0
    struct.pack_into('>I', out, 0x379 + 0x1C, total)
    name = display.encode('utf-16-be')
    out[0x411:0x411 + len(name)] = name
    e = bytearray(0x40)                     # the one file: SaveData.Dat, its blocks in a row from block 1
    fn = b'SaveData.Dat'
    e[0:len(fn)] = fn
    e[0x28] = len(fn) | 0x40
    e[0x29:0x2C] = blocks.to_bytes(3, 'little')
    e[0x2C:0x2F] = blocks.to_bytes(3, 'little')
    e[0x2F:0x32] = (1).to_bytes(3, 'little')
    struct.pack_into('>I', e, 0x34, len(payload))
    at = first + data_block(0) * 0x1000
    out[at:at + 0x40] = e
    for i in range(blocks):
        at = first + data_block(1 + i) * 0x1000
        chunk = payload[i * 0x1000:(i + 1) * 0x1000]
        out[at:at + len(chunk)] = chunk
    return bytes(out)


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    out = argv[1]
    for d in ('src', 'dst', 'pkg'):
        os.makedirs(os.path.join(out, d), exist_ok=True)
    c = cas(11)
    # the source save knows its superstar (slot 0, the .cas's own id); the save imported into has slots 0 and 1 taken
    open(os.path.join(out, 'src', 'SaveData.dat'), 'wb').write(save_data(22, {0: record(44, 'MADE UP', c[12:16])}))
    open(os.path.join(out, 'src', '00CreateSuperStar.cas'), 'wb').write(c)
    open(os.path.join(out, 'dst', 'SaveData.dat'), 'wb').write(save_data(33, {0: record(55, 'TAKEN A', b'\1\2\3\4'), 1: record(66, 'TAKEN B', b'\5\6\7\x08')}))
    open(os.path.join(out, 'pkg', 'FAKECAW'), 'wb').write(package(c, 'Made-up CAW'))
    print('made-up save written to', out)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
