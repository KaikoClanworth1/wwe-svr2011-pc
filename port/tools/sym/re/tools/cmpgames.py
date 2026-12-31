"""Compare SYM's program with HCTP's, function by function, by name.

    python cmpgames.py [HCTP_ELF] > <work>/rules/cmp.txt

Each line: ratio, SYM address, HCTP address, sizes (instructions), name. The ratio is the share of equal
instructions after addresses, frame offsets and registers are blanked (difflib on opcode + small constants),
1.00 = the same routine. '-' = the name is only in one of the games.
"""
import difflib, struct, sys
import symdis as S
E = S.E


def load(path):
    E.BASE, E.CODE, syms = E._read_elf(path)
    syms.sort()
    return E.BASE, E.CODE, {n: (a, s) for a, s, n, t in syms if t == 'STT_FUNC' and s >= 8}, {n: (a, s) for a, s, n, t in syms}


def sig(base, code, a, s):
    out = []
    for i in range(a - base, a - base + s, 4):
        w, = struct.unpack_from('<I', code, i)
        op = w >> 26
        if w == 0:
            continue
        if op in (2, 3, 0xf):
            out.append(op)
        elif op in (0, 0x11, 0x12, 0x1c):
            out.append((op, w & 0x7ff if op != 0x12 else w & 0x3f))
        elif op in (4, 5, 6, 7, 0x14, 0x15, 1):
            out.append(op)
        elif op == 9 and (w >> 21) & 31 == 0 or op in (0xa, 0xb, 0xc):
            out.append((op, w & 0xffff))
        else:
            out.append(op)
    return out


if __name__ == '__main__':
    A = load(S.WORK + '/SLES_512.83')
    B = load(sys.argv[1] if len(sys.argv) > 1 else 'D:/Xbox Games Ports/HCTP Extract/SLES_520.36')
    for n, (a, s) in sorted(A[2].items(), key=lambda x: x[1]):
        if n not in B[2]:
            print(f'-    {a:08x} -------- {s // 4:5d}     - {n}')
            continue
        b, t = B[2][n]
        x, y = sig(A[0], A[1], a, s), sig(B[0], B[1], b, t)
        if x == y:
            r = 1.0
        elif abs(len(x) - len(y)) > 3 * min(len(x), len(y)):
            r = 0.0
        else:
            m = difflib.SequenceMatcher(None, x, y, False)
            r = min(m.quick_ratio(), 0.99) if len(x) > 1500 else min(m.ratio(), 0.99)
        print(f'{r:.2f} {a:08x} {b:08x} {s // 4:5d} {t // 4:5d} {n}')
    for n, (b, t) in sorted(B[2].items(), key=lambda x: x[1]):
        if n not in A[2]:
            print(f'+    -------- {b:08x}     - {t // 4:5d} {n}')
