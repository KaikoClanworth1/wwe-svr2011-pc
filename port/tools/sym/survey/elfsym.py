import struct, sys
e = open('SLES_512.83', 'rb').read()
shoff, = struct.unpack_from('<I', e, 0x20); shentsize, shnum, shstrndx = struct.unpack_from('<HHH', e, 0x2E)
secs = [struct.unpack_from('<10I', e, shoff + i * shentsize) for i in range(shnum)]
phoff, = struct.unpack_from('<I', e, 0x1C); phnum, = struct.unpack_from('<H', e, 0x2C)
segs = [struct.unpack_from('<8I', e, phoff + i * 32) for i in range(phnum)]
def v2o(a):
    for t, off, va, pa, fs, ms, fl, al in segs:
        if t == 1 and va <= a < va + fs: return off + a - va
syms = {}
for s in secs:
    if s[1] == 2:
        stro = secs[s[6]][4]
        for i in range(s[5] // 16):
            n, val, size, info, other, shndx = struct.unpack_from('<IIIBBH', e, s[4] + 16 * i)
            name = e[stro + n:e.index(b'\0', stro + n)].decode('latin-1')
            if name: syms[name] = (val, size, info)
if __name__ == '__main__':
    with open('syms.txt', 'w') as f:
        for k, (v, s, i) in sorted(syms.items(), key=lambda x: x[1][0]):
            f.write('%08x %6x %02x %s\n' % (v, s, i, k))
    print(len(syms), [hex(x[2]) for x in segs if x[0] == 1])
