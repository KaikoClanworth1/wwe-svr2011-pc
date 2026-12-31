"""Disassembly of SYM's program (SLES_512.83) with names, float constants and the PS2-only opcodes.

    python symdis.py sym <regex>          names (address, size, type)
    python symdis.py dis <name|0xaddr> [n]
    python symdis.py xref <name|0xaddr>   callers (needs the full dump)
    python symdis.py all                  write the full dump (all.dis) to the work folder
    python symdis.py words <name|0xaddr> [n]   data as words / floats / names

Uses port/tools/hctp/eedis.py as a library (HCTP's tool; only the program file differs).
Environment: SYM_ELF (default: the work folder's copy), SYM_WORK.
"""
import os, re, struct, sys
WORK = os.environ.get('SYM_WORK', 'E:/SvR2011 Work/sym')
os.environ['HCTP_ELF'] = os.environ.get('SYM_ELF', WORK + '/SLES_512.83')
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../../hctp'))
import eedis as E

R = 'zero at v0 v1 a0 a1 a2 a3 t0 t1 t2 t3 t4 t5 t6 t7 s0 s1 s2 s3 s4 s5 s6 s7 t8 t9 k0 k1 gp sp fp ra'.split()
C1 = {0x18: 'adda.s', 0x19: 'suba.s', 0x1a: 'mula.s', 0x1c: 'madd.s', 0x1d: 'msub.s', 0x1e: 'madda.s',
      0x1f: 'msuba.s', 0x28: 'max.s', 0x29: 'min.s', 0x16: 'rsqrt.s'}


def fl(v):
    return struct.unpack('<f', struct.pack('<I', v & 0xffffffff))[0]


def nice(v):
    f = fl(v)
    return f' ~{f:g}' if v and 1e-5 < abs(f) < 1e7 else ''


GP = None
for _a, _s, _n, _t in E.SYMS:
    if _n in ('_gp', '__gp', '_gp_disp'):
        GP = _a


def dis(a, size):
    """list of (address, text)"""
    out, regs = [], {}
    end = a + size
    branch = set()
    for ad in range(a, end, 4):
        w = E.u32(ad)
        op = w >> 26
        if op in (1, 4, 5, 6, 7, 0x14, 0x15, 0x16, 0x17) or (op == 0x11 and (w >> 21) & 31 == 8):
            i = w & 0xffff
            i = i - 0x10000 if i & 0x8000 else i
            branch.add(ad + 4 + 4 * i)
        elif op == 2:
            branch.add((w & 0x3ffffff) << 2)
    for ad in range(a, end, 4):
        w = E.u32(ad)
        if ad in branch:
            regs = {}
            out.append((ad, f'L{ad:x}:'))
        if w == 0:
            continue
        op, rs, rt, rd, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, w & 0xffff
        simm = imm - 0x10000 if imm & 0x8000 else imm
        note = ''
        mem = {0x20: 'lb', 0x21: 'lh', 0x23: 'lw', 0x24: 'lbu', 0x25: 'lhu', 0x28: 'sb', 0x29: 'sh', 0x2b: 'sw',
               0x37: 'ld', 0x3f: 'sd', 0x1e: 'lq', 0x1f: 'sq', 0x31: 'lwc1', 0x39: 'swc1', 0x36: 'lqc2', 0x3e: 'sqc2',
               0x27: 'lwu', 0x22: 'lwl', 0x26: 'lwr', 0x2a: 'swl', 0x2e: 'swr', 0x1a: 'ldl', 0x1b: 'ldr',
               0x2c: 'sdl', 0x2d: 'sdr'}.get(op)
        if mem:
            r = ('f%d' if op in (0x31, 0x39) else 'vf%d') % rt if op in (0x31, 0x39, 0x36, 0x3e) else R[rt]
            t = f'{mem} {r}, {simm:#x}({R[rs]})'
            if rs in regs:
                v = (regs[rs] + simm) & 0xffffffff
                note = f'[{v:#x}] {E.name_of(v) or ""}'
                if mem in ('lwc1', 'lw') and E.BASE <= v < E.BASE + len(E.CODE) - 3 and not E.func_at(v):
                    note += nice(E.u32(v))
            elif rs == 28 and GP:
                v = GP + simm
                note = f'[{v:#x}] {E.name_of(v) or ""}'
                if E.BASE <= v < E.BASE + len(E.CODE) - 3:
                    note += nice(E.u32(v))
            if mem[0] == 'l' and op not in (0x31, 0x36):
                regs.pop(rt, None)
        elif op == 0xf:
            v = imm << 16
            regs[rt] = v
            t, note = f'lui {R[rt]}, {imm:#x}', nice(v)
        elif op in (9, 0x19, 0xd):
            k = {9: 'addiu', 0x19: 'daddiu', 0xd: 'ori'}[op]
            if rs == 0:
                t = f'li {R[rt]}, {simm if op != 0xd else imm}'
                if abs(simm) > 9:
                    t += f' ({imm:#x})'
                regs.pop(rt, None)
            else:
                t = f'{k} {R[rt]}, {R[rs]}, {simm if op != 0xd else imm:#x}'
                base = regs.get(rs, GP if rs == 28 else None)
                if base is not None:
                    v = (base | imm if op == 0xd else base + simm) & 0xffffffff
                    note = f'= {v:#x} {E.name_of(v) or nice(v)}'
                    regs[rt] = v
                else:
                    regs.pop(rt, None)
        elif op in (2, 3):
            v = (w & 0x3ffffff) << 2
            n = E.name_of(v) if op == 3 or not a <= v < end else f'L{v:x}'
            t = ('jal ' if op == 3 else 'j ') + str(n)
        elif op == 0x1c:
            t = f'mmi{w & 63:#x}.{(w >> 6) & 31:#x} {R[rd]}, {R[rs]}, {R[rt]}'
            if w & 63 == 0x18: t = f'mult1 {R[rd]}, {R[rs]}, {R[rt]}'
            if w & 63 in (0x10, 0x12): t = ('mfhi1 ' if w & 63 == 0x10 else 'mflo1 ') + R[rd]
            if w & 63 == 9 and (w >> 6) & 31 == 0x12: t = f'pand {R[rd]}, {R[rs]}, {R[rt]}'
            regs.pop(rd, None)
        elif op == 0x12:
            t = f'vu0 {w:08x}'
        elif op == 0x11 and rs == 0x10 and (w & 63) in C1:
            t = f'{C1[w & 63]} f{(w >> 6) & 31}, f{rd}, f{rt}'
        elif op == 0 and (w & 63) == 0x18 and rd:
            t = f'mult {R[rd]}, {R[rs]}, {R[rt]}'
        elif op == 0 and (w & 63) in (0x2d, 0x25, 0x21) and (rt == 0 or rs == 0):
            s = rs if rt == 0 else rt
            t = f'move {R[rd]}, {R[s]}' if s else f'li {R[rd]}, 0'
            regs[rd] = regs[s] if s in regs else None
            if regs[rd] is None:
                del regs[rd]
        else:
            ins = list(E._md.disasm(struct.pack('<I', w), ad))
            if ins:
                t = (ins[0].mnemonic + ' ' + ins[0].op_str).replace('$', '')
                t = re.sub(r', 0x([0-9a-f]{6})$', r', L\1', t)
                if op in (0,):
                    regs.pop(rd, None)
                elif op in (0xa, 0xb, 0xc, 0xe):
                    regs.pop(rt, None)
            else:
                t = f'.word {w:08x}'
        if op == 3 or (op == 0 and w & 63 == 9):
            pend = True
        else:
            pend = False
        out.append((ad, f'{ad & 0xffffff:06x}: {t}' + (f'   ; {note.strip()}' if note.strip() else '')))
        if pend:                                       # a call: caller-saved registers are gone after the delay slot
            regs = {k: v for k, v in regs.items() if 16 <= k <= 23 or k in (28, 30, 4, 5, 6, 7)}
    return out


def run(x, n=None):
    a, sz = E.resolve(x)
    if n:
        sz = n * 4
    return [f'## {E.name_of(a)} @{a:#x} size {sz:#x}'] + [t for _, t in dis(a, sz)]


def words(x, n=None):
    a, sz = E.resolve(x)
    n = n or max(1, sz // 4)
    for i in range(n):
        v = E.u32(a + 4 * i)
        nm = E.name_of(v) if v >= 0x100000 else ''
        print(f'{a + 4 * i:08x} +{4 * i:#05x} {v:08x} {v if v < 1 << 31 else v - (1 << 32)} {nice(v)} {nm or ""}')


if __name__ == '__main__':
    c = sys.argv[1]
    if c == 'sym':
        r = re.compile(sys.argv[2])
        for a, sz, n, t in E.SYMS:
            if r.search(n):
                print(f'{a:08x} {sz:6x} {t[4:8]} {n}')
    elif c == 'dis':
        for x in sys.argv[2].split(','):
            print('\n'.join(run(x, int(sys.argv[3], 0) if len(sys.argv) > 3 else None)))
    elif c == 'words':
        words(sys.argv[2], int(sys.argv[3], 0) if len(sys.argv) > 3 else None)
    elif c == 'xref':
        a, _ = E.resolve(sys.argv[2])
        for h in E.callers(a):
            f = E.func_at(h)
            print(f'{h:08x} in {f[2] if f else "?"}')
    elif c == 'all':
        os.makedirs(WORK + '/rules', exist_ok=True)
        with open(WORK + '/rules/all.dis', 'w') as f:
            for a, sz, n in E.FUNCS:
                if sz >= 4 and E.BASE <= a < E.BASE + len(E.CODE) - sz:
                    f.write('\n'.join(run(hex(a), sz // 4)) + '\n')
