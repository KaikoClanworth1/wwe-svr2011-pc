"""Short pseudo-code from the PS2 program: expressions folded, one line per store / call / branch.

    python dec.py <name|0xaddr>[,<name>...]      (SYM)      SYM_ELF=<HCTP's elf> python dec.py ...   (HCTP)

A reading aid, not a decompiler: `goto` for every branch, `[a+0x10].w` for memory (b h w q f v: byte, half, word,
double, float, vector), rN = result of call N. Check symdis.py where a detail matters.
"""
import re, struct, sys
import symdis as S
E = S.E
R = S.R
SAVED = {f'{r}' for r in ('s0', 's1', 's2', 's3', 's4', 's5', 's6', 's7', 'fp', 'sp', 'gp')} | {f'f{i}' for i in range(20, 32)}
MEM = {0x20: ('b', 0), 0x21: ('h', 0), 0x23: ('w', 0), 0x24: ('bu', 0), 0x25: ('hu', 0), 0x27: ('w', 0), 0x37: ('q', 0), 0x1e: ('v', 0),
       0x31: ('f', 0), 0x36: ('v', 0), 0x28: ('b', 1), 0x29: ('h', 1), 0x2b: ('w', 1), 0x3f: ('q', 1), 0x1f: ('v', 1), 0x39: ('f', 1),
       0x3e: ('v', 1)}
ALU = {0x20: '+', 0x21: '+', 0x22: '-', 0x23: '-', 0x24: '&', 0x25: '|', 0x26: '^', 0x2c: '+', 0x2d: '+', 0x2e: '-', 0x2f: '-', 0x18: '*',
       0x19: '*', 0x2a: '<', 0x2b: '<u', 0x04: '<<', 0x06: '>>u', 0x07: '>>', 0x14: '<<', 0x16: '>>u', 0x17: '>>'}


def reg(n):
    return R[n]


def imm(w):
    v = w & 0xffff
    return v - 0x10000 if v & 0x8000 else v


def params(n):
    """parameter kinds from a mangled name: list of i / f, 'this' included when it is a method; None if unknown"""
    m = re.match(r'(.*?[^_])__(.*)$', n) or re.match(r'(__\w\w)__(.*)$', n)
    if not m:
        return None
    s, out = m.group(2), []
    if m.group(1).startswith('@'):
        pass
    if s[:1].isdigit() or s[:1] == 'Q':
        out.append('i')
        if s[0] == 'Q':
            k, s = int(s[1]), s[2:]
        else:
            k = 1
        for _ in range(k):
            d = re.match(r'\d+', s)
            s = s[d.end() + int(d.group()):]
    s = s.lstrip('CS')
    if not s.startswith('F'):
        return None
    s = s[1:]
    while s and s[0] != '_':
        ptr = False
        while s and (s[0] in 'PRCUSV' or s[0] == 'A'):
            if s[0] in 'PR':
                ptr = True
            if s[0] == 'A':
                s = s[s.index('_'):]
            s = s[1:]
        if not s:
            break
        if s[0].isdigit():
            d = re.match(r'\d+', s)
            s = s[d.end() + int(d.group()):]
            out.append('i')
        elif s[0] == 'Q':
            k, s = int(s[1]), s[2:]
            for _ in range(k):
                d = re.match(r'\d+', s)
                s = s[d.end() + int(d.group()):]
            out.append('i')
        elif s[0] == 'F':
            return out
        else:
            if s[0] == 'v' and not ptr:
                pass
            elif s[0] == 'e':
                out.append('i')
            else:
                out.append('f' if s[0] == 'f' and not ptr else 'i')
            s = s[1:]
    return out


def uses_defs(w):
    op, rs, rt, rd = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
    sa = (w >> 6) & 31
    u, d = set(), set()
    if w == 0:
        return u, d
    if op in MEM or op in (0x22, 0x26, 0x2a, 0x2e, 0x1a, 0x1b, 0x2c, 0x2d):
        u.add(R[rs])
        kind, st = MEM.get(op, ('w', op >= 0x2a))
        x = f'f{rt}' if op in (0x31, 0x39) else f'vf{rt}' if op in (0x36, 0x3e) else R[rt]
        (u if st else d).add(x)
    elif op in (8, 9, 0x18, 0x19, 0xa, 0xb, 0xc, 0xd, 0xe):
        u.add(R[rs]); d.add(R[rt])
    elif op == 0xf:
        d.add(R[rt])
    elif op == 0:
        f = w & 63
        if f in (8, 9):
            u.add(R[rs])
        elif f == 0x10: u.add('hi'); d.add(R[rd])
        elif f == 0x12: u.add('lo'); d.add(R[rd])
        elif f in (0x18, 0x19, 0x1a, 0x1b):
            u |= {R[rs], R[rt]}; d |= {'hi', 'lo'}
            if f < 0x1a and rd: d.add(R[rd])
        else:
            if f not in (0, 2, 3, 0x38, 0x3a, 0x3b, 0x3c, 0x3e, 0x3f): u.add(R[rs])
            u.add(R[rt]); d.add(R[rd])
            if f in (0xa, 0xb): u.add(R[rd])
    elif op in (4, 5, 0x14, 0x15): u |= {R[rs], R[rt]}
    elif op in (1, 6, 7, 0x16, 0x17): u.add(R[rs])
    elif op == 0x11:
        if rs == 4: u.add(R[rt]); d.add(f'f{rd}')
        elif rs == 0: u.add(f'f{rd}'); d.add(R[rt])
        elif rs == 8: u.add('cc')
        elif rs == 0x14: u.add(f'f{rd}'); d.add(f'f{sa}')
        elif rs == 0x10:
            f = w & 63
            u.add(f'f{rd}')
            if f in (0, 1, 2, 3, 0x18, 0x19, 0x1a, 0x1c, 0x1d, 0x1e, 0x1f, 0x28, 0x29, 0x16) or f >= 0x30: u.add(f'f{rt}')
            if f in (4,): u = {f'f{rt}'}
            if f in (0x1c, 0x1d, 0x1e, 0x1f): u.add('acc')
            if f >= 0x30: d.add('cc')
            elif f in (0x18, 0x19, 0x1a, 0x1e, 0x1f): d.add('acc')
            else: d.add(f'f{sa}')
    elif op == 0x1c:
        u |= {R[rs], R[rt]}; d.add(R[rd])
    elif op == 0x12:
        if rs in (1,): d.add(R[rt])
        elif rs == 5: u.add(R[rt])
    u.discard('zero'); d.discard('zero')
    return u, d


def isbr(w):
    op = w >> 26
    return op in (1, 2, 4, 5, 6, 7, 0x14, 0x15, 0x16, 0x17) or (op == 0x11 and (w >> 21) & 31 == 8) or (op == 0 and w & 63 == 8)


def likely(w):
    op = w >> 26
    return op in (0x14, 0x15, 0x16, 0x17) or (op == 0x11 and (w >> 21) & 31 == 8 and (w >> 16) & 2) or (op == 1 and (w >> 16) & 31 in (2, 3))


def table(a, ad):
    for k in range(ad - 4, max(a, ad - 80), -4):
        w = E.u32(k)
        if w >> 26 == 9:
            for j in range(k - 4, max(a, k - 60), -4):
                v = E.u32(j)
                if v >> 26 == 0xf and (v >> 16) & 31 == (w >> 21) & 31:
                    return ((v & 0xffff) << 16) + imm(w)
    return None


class Fn:
    def __init__(s, x):
        s.a, s.sz = E.resolve(x)
        s.end = s.a + s.sz
        s.out = []
        s.ncall = 0
        s.cfg()
        s.live()
        s.consts()
        s.emit()

    def cfg(s):
        starts, s.sw = {s.a}, {}
        ad = s.a
        while ad < s.end:
            w = E.u32(ad)
            if isbr(w):
                starts.add(ad + 8)
                op = w >> 26
                if op == 2:
                    starts.add((w & 0x3ffffff) << 2)
                elif op == 0:
                    if (w >> 21) & 31 != 31:
                        t = table(s.a, ad)
                        tg = []
                        if t:
                            while E.BASE <= t < E.BASE + len(E.CODE) - 4 and s.a <= E.u32(t) < s.end and len(tg) < 600:
                                tg.append(E.u32(t)); t += 4
                                if t in E.BY_ADDR: break
                        s.sw[ad] = tg
                        starts |= set(tg)
                else:
                    starts.add(ad + 4 + 4 * imm(w))
                ad += 8
            else:
                ad += 4
        st = sorted(x for x in starts if s.a <= x < s.end)
        s.blocks = {}
        for i, b in enumerate(st):
            e = st[i + 1] if i + 1 < len(st) else s.end
            ins = list(range(b, e, 4))
            succ, br = [e] if e < s.end else [], None
            for ad in ins:
                w = E.u32(ad)
                if isbr(w):
                    br = ad
                    op = w >> 26
                    if op == 2:
                        t = (w & 0x3ffffff) << 2
                        succ = [t] if s.a <= t < s.end else []
                    elif op == 0:
                        succ = sorted(set(s.sw.get(ad, [])))
                    else:
                        t = ad + 4 + 4 * imm(w)
                        succ = ([t] if op in (4, 0x14) and (w >> 16) & 0x3ff == 0 or (op == 1 and False) else succ + [t])
                    break
            s.blocks[b] = [ins, br, succ]
        s.order = st

    def live(s):
        gen, kill = {}, {}
        for b, (ins, br, succ) in s.blocks.items():
            g, k = set(), set()
            for ad in ins:
                w = E.u32(ad)
                if w >> 26 == 3 or (w >> 26 == 0 and w & 63 == 9):
                    ds = E.u32(ad + 4)
                    u, d = uses_defs(ds)
                    if w >> 26 == 0: g |= {R[(w >> 21) & 31]} - k
                    g |= u - k; k |= d
                    t = (w & 0x3ffffff) << 2
                    p = params(E.name_of(t) or '') if w >> 26 == 3 else None
                    if p is None: a = {'a0', 'a1', 'a2', 'a3', 'f12'}
                    else:
                        ii = ['a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3'][:p.count('i')]
                        a = set(ii) | {f'f{12 + j}' for j in range(p.count('f'))}
                    g |= a - k
                    k |= {'v0', 'v1', 'a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3', 't4', 't5', 't6', 't7', 't8', 't9', 'at', 'cc', 'hi', 'lo', 'acc'} | {f'f{i}' for i in range(20)}
                    continue
                if ad - 4 >= ins[0] and (E.u32(ad - 4) >> 26 == 3 or (E.u32(ad - 4) >> 26 == 0 and E.u32(ad - 4) & 63 == 9)):
                    continue
                u, d = uses_defs(w)
                g |= u - k; k |= d
                if w >> 26 == 0 and w & 63 == 8 and (w >> 21) & 31 == 31: g |= {'v0', 'f0'} - k
            gen[b], kill[b] = g, k
        s.li = {b: set() for b in s.blocks}
        s.lo = {b: set() for b in s.blocks}
        ch = True
        while ch:
            ch = False
            for b in reversed(s.order):
                lo = set().union(*[s.li.get(x, set()) for x in s.blocks[b][2]]) if s.blocks[b][2] else {'v0', 'f0'}
                li = gen[b] | (lo - kill[b])
                if li != s.li[b] or lo != s.lo[b]:
                    s.li[b], s.lo[b], ch = li, lo, True

    def consts(s):
        s.cin = {b: None for b in s.order}
        s.cin[s.a] = {}
        work = [s.a]
        n = 0
        while work and n < 20000:
            n += 1
            b = work.pop()
            st = dict(s.cin[b])
            ins, br, succ = s.blocks[b]
            call = None
            for ad in ins:
                w = E.u32(ad)
                s.cstep(st, w)
                if call:
                    for r in list(st):
                        if r not in SAVED: del st[r]
                    call = None
                if w >> 26 == 3 or (w >> 26 == 0 and w & 63 == 9): call = True
            for x in succ:
                o = s.cin.get(x)
                nw = st if o is None else {k: v for k, v in o.items() if st.get(k) == v}
                if o is None or nw != o:
                    s.cin[x] = dict(nw); work.append(x)
        for b in s.order:
            if s.cin[b] is None: s.cin[b] = {}

    @staticmethod
    def cstep(st, w):
        op, rs, rt, rd = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
        g = lambda r: 0 if r == 0 else (S.GP if r == 28 else st.get(R[r]))
        v = None
        if op == 0xf: v = (w & 0xffff) << 16
        elif op in (9, 0x19) and g(rs) is not None: v = (g(rs) + imm(w)) & 0xffffffff
        elif op == 0xd and g(rs) is not None: v = g(rs) | (w & 0xffff)
        elif op == 0 and w & 63 in (0x2d, 0x25, 0x21) and (rs == 0 or rt == 0): v = g(rs or rt)
        elif op == 0x11 and rs == 4: v = g(rt)
        elif op == 0x11 and rs == 0x10 and w & 63 == 6: v = st.get(f'f{rd}')
        _, d = uses_defs(w)
        for r in d: st.pop(r, None)
        if v is not None:
            for r in d: st[r] = v

    # ---- printing
    def k(s, v, f=False):
        v &= 0xffffffff
        if f:
            x = S.fl(v)
            return f'{x:.7g}'
        n = E.name_of(v) if v >= 0x100000 else None
        if n:
            if E.BASE <= v < E.BASE + len(E.CODE) - 1 and n.startswith('@'):
                o = v - E.BASE
                e = E.CODE.find(b'\0', o, o + 80)
                if e > o and all(32 <= c < 127 or c in (10, 13) for c in E.CODE[o:e]):
                    return repr(E.CODE[o:e].decode())
            return '&' + n.replace('__13GameVariables', '')
        if v >= 0x3a000000 and v < 0x50000000 or v >= 0xba000000 and v < 0xd0000000:
            x = S.fl(v)
            return f'{x:.6g}f'
        if v >= 0x80000000: v -= 1 << 32
        return str(v) if abs(v) < 1000 else f'{v}' if v < 0 else f'{v}' if v < 65536 else hex(v)

    def get(s, r):
        if r == 'zero': return '0'
        v = s.st.get(r, r)
        if isinstance(v, int): return s.k(v, r[0] == 'f' and r != 'fp')
        return v

    def val(s, r):
        v = s.st.get(r, r)
        return v if isinstance(v, int) else (0 if r == 'zero' else S.GP if r == 'gp' else None)

    def p(s, t):
        s.out.append('  ' + t)

    def put(s, r, v):
        if r == 'zero': return
        if isinstance(v, str) and len(v) > 110:
            s.nt += 1
            s.p(f't_{s.nt} = {v}')
            v = f't_{s.nt}'
        s.st[r] = v
        s.ch.add(r)

    def addr(s, w):
        rs = (w >> 21) & 31
        b = s.val(R[rs])
        i = imm(w)
        if b is not None:
            v = (b + i) & 0xffffffff
            return s.k(v).lstrip('&') if v >= 0x100000 else hex(v), v
        return (f'{s.get(R[rs])}+{i:#x}' if i >= 0 else f'{s.get(R[rs])}-{-i:#x}') if i else s.get(R[rs]), None

    def step(s, w):
        op, rs, rt, rd, sa = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31
        if w == 0: return
        I = imm(w)
        c0 = {}
        if op in MEM:
            kd, st = MEM[op]
            x = f'f{rt}' if op in (0x31, 0x39) else f'vf{rt}' if op in (0x36, 0x3e) else R[rt]
            a, v = s.addr(w)
            t = f'{a}.{kd}' if v is not None and v >= 0x100000 else f'[{a}].{kd}'
            if st:
                if R[rs] == 'sp' and op in (0x3f, 0x1f, 0x39) and (x in SAVED or x == 'ra') and s.st.get(x, x) == x: return
                for r, e in list(s.st.items()):
                    if isinstance(e, str) and t[:-1] in e and r != x:
                        s.nt += 1; s.p(f't_{s.nt} = {e}'); s.st[r] = f't_{s.nt}'
                if kd in 'bh': kd2 = kd
                s.p(f'{t} = {s.get(x) if x != "vf0" else "(0,0,0,1)"}')
            else:
                if R[rs] == 'sp' and (x in SAVED or x == 'ra') and s.epi: return
                if v is not None and E.BASE <= v < E.BASE + len(E.CODE) - 3 and not E.func_at(v) and kd in ('w', 'f', 'b', 'bu', 'h', 'hu'):
                    n = E.name_of(v) or ''
                    if n.startswith('@') or kd == 'f':
                        t += f'<{s.k(E.u32(v), kd == "f")}>'
                s.put(x, t)
            return
        if op in (8, 9, 0x18, 0x19) and rs == rt == 29:
            return
        if op in (8, 9, 0x18, 0x19):
            v = s.val(R[rs])
            if v is not None: s.put(R[rt], (v + I) & 0xffffffff)
            elif rs == 29: s.put(R[rt], f'&sp{I:x}')
            else: s.put(R[rt], f'({s.get(R[rs])}{"+" if I >= 0 else "-"}{abs(I) if abs(I) < 10 else hex(abs(I))})' if I else s.get(R[rs]))
        elif op == 0xf: s.put(R[rt], (w & 0xffff) << 16)
        elif op in (0xa, 0xb): s.put(R[rt], f'({s.get(R[rs])} < {I})')
        elif op in (0xc, 0xd, 0xe):
            v = s.val(R[rs]); u = w & 0xffff
            if v is not None: s.put(R[rt], {0xc: v & u, 0xd: v | u, 0xe: v ^ u}[op])
            elif op == 0xe and u == 1 and '<' in s.get(R[rs]): s.put(R[rt], f'!{s.get(R[rs])}')
            else: s.put(R[rt], f'({s.get(R[rs])} {"&|^"[op - 0xc]} {u if u < 10 else hex(u)})')
        elif op == 0:
            f = w & 63
            if f in (0, 2, 3, 0x38, 0x3a, 0x3b, 0x3c, 0x3e, 0x3f):
                sh = sa + (32 if f >= 0x3c else 0)
                x = s.get(R[rt])
                if sh == 0: s.put(R[rd], x if s.val(R[rt]) is None else s.val(R[rt]))
                elif f in (0, 0x38, 0x3c): s.put(R[rd], f'{x}*{1 << sh}' if sh < 13 else f'({x}<<{sh})')
                else: s.put(R[rd], f'({x}>>{sh})')
            elif f == 0x10: s.put(R[rd], s.get('hi'))
            elif f == 0x12: s.put(R[rd], s.get('lo'))
            elif f in (0x18, 0x19):
                e = f'({s.get(R[rs])} * {s.get(R[rt])})'
                s.put('lo', e); s.put('hi', f'hi{e}')
                if rd: s.put(R[rd], e)
            elif f in (0x1a, 0x1b):
                s.put('lo', f'({s.get(R[rs])} / {s.get(R[rt])})'); s.put('hi', f'({s.get(R[rs])} % {s.get(R[rt])})')
            elif f in (0xa, 0xb):
                s.put(R[rd], f'({s.get(R[rt])} {"==" if f == 0xa else "!="} 0 ? {s.get(R[rs])} : {s.get(R[rd])})')
            elif f in ALU:
                if f in (0x2d, 0x25, 0x21) and (rs == 0 or rt == 0):
                    r = R[rs or rt]; v = s.val(r)
                    s.put(R[rd], v if v is not None else s.get(r))
                elif f in (4, 6, 7, 0x14, 0x16, 0x17): s.put(R[rd], f'({s.get(R[rt])} {ALU[f]} {s.get(R[rs])})')
                elif rs == 0 and ALU[f] == '-': s.put(R[rd], f'-{s.get(R[rt])}')
                else: s.put(R[rd], f'({s.get(R[rs])} {ALU[f]} {s.get(R[rt])})')
            elif f == 0x27: s.put(R[rd], f'~({s.get(R[rs])} | {s.get(R[rt])})')
            elif f != 0xf: s.p(f'?? {w:08x}')
        elif op == 0x11:
            F = lambda n: s.get(f'f{n}')
            if rs == 4:
                v = s.val(R[rt]); s.put(f'f{rd}', v if v is not None else f'asfloat({s.get(R[rt])})')
            elif rs == 0:
                v = s.val(f'f{rd}'); s.put(R[rt], v if v is not None else s.get(f'f{rd}').removeprefix('(int)') if s.get(f'f{rd}').startswith('(int)') else f'bits({s.get(f"f{rd}")})')
            elif rs == 0x14:
                e = s.st.get(f'f{rd}')
                if isinstance(e, int): s.put(f'f{sa}', f'{e if e < 1 << 31 else e - (1 << 32)}.0')
                else: s.put(f'f{sa}', f'(float){s.get(f"f{rd}").replace("asfloat", "")}')
            elif rs == 0x10:
                f = w & 63
                o = {0: '+', 1: '-', 2: '*', 3: '/'}.get(f)
                if o: s.put(f'f{sa}', f'({F(rd)} {o} {F(rt)})')
                elif f == 4: s.put(f'f{sa}', f'sqrt({F(rt)})')
                elif f == 5: s.put(f'f{sa}', f'abs({F(rd)})')
                elif f == 6:
                    v = s.val(f'f{rd}'); s.put(f'f{sa}', v if v is not None else F(rd))
                elif f == 7: s.put(f'f{sa}', f'-{F(rd)}')
                elif f == 0x24: s.put(f'f{sa}', f'(int)int({F(rd)})')
                elif f in (0x1a, 0x18, 0x19): s.put('acc', f'({F(rd)} {"+-*"[{0x18: 0, 0x19: 1, 0x1a: 2}[f]]} {F(rt)})')
                elif f in (0x1e, 0x1f): s.put('acc', f'({s.get("acc")} {"+-"[f - 0x1e]} {F(rd)}*{F(rt)})')
                elif f in (0x1c, 0x1d): s.put(f'f{sa}', f'({s.get("acc")} {"+-"[f - 0x1c]} {F(rd)}*{F(rt)})')
                elif f in (0x28, 0x29): s.put(f'f{sa}', f'{"max" if f == 0x28 else "min"}({F(rd)}, {F(rt)})')
                elif f == 0x16: s.put(f'f{sa}', f'({F(rd)} / sqrt({F(rt)}))')
                elif f >= 0x30: s.put('cc', f'{F(rd)} {({2: "==", 4: "<", 6: "<="}).get(f & 7, "?")} {F(rt)}')
                else: s.p(f'?? fp {w:08x}')
            elif rs == 8: pass
        elif op == 0x1c:
            f = w & 63
            if f == 0x18: s.put(R[rd], f'({s.get(R[rs])} * {s.get(R[rt])})')
            else: s.put(R[rd], f'mmi{f:x}_{sa:x}({s.get(R[rs])}, {s.get(R[rt])})')
        elif op == 0x12:
            n = {0x4be821bc: 'vf12 = MATRIX(vf4..7) * vf8', 0x4be828bd: '', 0x4be830be: '', 0x4be83b0b: ''}.get(w)
            if w == 0x4be821bc:
                s.p(f'vf12 = [{s.get("vf4")}] x ({s.get("vf8")})'); s.st['vf12'] = 'vf12'
            elif n is None:
                if rs == 1: s.put(R[rt], f'qmfc2(vf{rd})')
                else: s.p(f'vu {w:08x}')
        else:
            ins = list(E._md.disasm(struct.pack('<I', w), 0))
            s.p(f'?? {ins[0].mnemonic + " " + ins[0].op_str if ins else hex(w)}')

    def call(s, w, ds):
        op = w >> 26
        fnreg = s.get(R[(w >> 21) & 31]) if op == 0 else None
        s.step(ds)
        for r, e in list(s.st.items()):
            if r in SAVED and isinstance(e, str) and '[' in e or (r in SAVED and isinstance(e, str) and re.search(r'\b(v[01]|a[0-3]|t\d|f1?\d)\b', e)):
                s.nt += 1; s.p(f't_{s.nt} = {e}'); s.st[r] = f't_{s.nt}'
        if op == 3:
            t = (w & 0x3ffffff) << 2
            n = E.name_of(t) or hex(t)
            if n == '.text': n = f'sub_{t:x}'
            pr = params(n)
        else:
            n, pr = f'(*{fnreg})', None
        if pr is None:
            rr = [r for r in ('a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3', 'f12', 'f13') if r in s.ch]
        else:
            rr, i, f = [], 0, 0
            ir = ['a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3']
            for q in pr:
                if q == 'i':
                    rr.append(ir[i] if i < 8 else 'stk'); i += 1
                else:
                    rr.append(f'f{12 + f}'); f += 1
        s.ncall += 1
        a = ', '.join(s.get(r) for r in rr)
        s.p(f'r{s.ncall} = {n}({a})')
        for r in list(s.st):
            if r not in SAVED: del s.st[r]
        s.ch = {r for r in s.ch if r in SAVED}
        s.st['v0'] = f'r{s.ncall}'
        s.st['f0'] = f'r{s.ncall}'
        s.ch |= {'v0', 'f0'}

    def emit(s):
        s.nt = 0
        s.out.append(f'## {E.name_of(s.a)} @{s.a:#x} size {s.sz:#x}')
        tg = set()
        for b in s.order:
            ins, br, succ = s.blocks[b]
            i = s.order.index(b)
            for x in succ:
                if br and (E.u32(br) >> 26 in (2, 0) or x != (s.order[i + 1] if i + 1 < len(s.order) else 0)): tg.add(x)
                elif br and E.u32(br) >> 26 not in (2, 0) and x == br + 4 + 4 * imm(E.u32(br)): tg.add(x)
        reach = set()
        wk = [s.a]
        while wk:
            b = wk.pop()
            if b in reach: continue
            reach.add(b); wk += [x for x in s.blocks[b][2] if x in s.blocks]
        for b in s.order:
            if b not in reach: continue
            ins, br, succ = s.blocks[b]
            if b in tg: s.out.append(f'{b & 0xffffff:x}:')
            s.st = dict(s.cin[b]); s.ch = set()
            s.epi = not succ
            i, cond, tail = 0, None, None
            while i < len(ins):
                w = E.u32(ins[i]); op = w >> 26
                if op == 3 or (op == 0 and w & 63 == 9):
                    s.call(w, E.u32(ins[i] + 4)); i += 2; continue
                if isbr(w):
                    rs, rt = R[(w >> 21) & 31], R[(w >> 16) & 31]
                    t = ins[i] + 4 + 4 * imm(w)
                    if op == 2:
                        t = (w & 0x3ffffff) << 2
                        tail = f'goto {t & 0xffffff:x}' if s.a <= t < s.end else f'tail {E.name_of(t)}({s.get("a0")}, {s.get("a1")})'
                    elif op == 0: tail = None if (w >> 21) & 31 == 31 else f'switch {s.get(rs)}: ' + ' '.join(f'{j}:{x & 0xffffff:x}' for j, x in enumerate(s.sw[ins[i]]))
                    else:
                        if op == 0x11: c = s.get('cc'); c = c if (w >> 16) & 1 else f'!({c})'
                        elif op in (4, 0x14): c = f'{s.get(rs)} == {s.get(rt)}'
                        elif op in (5, 0x15): c = f'{s.get(rs)} != {s.get(rt)}'
                        elif op in (6, 0x16): c = f'{s.get(rs)} <= 0'
                        elif op in (7, 0x17): c = f'{s.get(rs)} > 0'
                        else: c = f'{s.get(rs)} {"<" if not (w >> 16) & 1 else ">="} 0'
                        tail = f'goto {t & 0xffffff:x}' if op in (4, 0x14) and (w >> 16) & 0x3ff == 0 else f'if {c} goto {t & 0xffffff:x}'
                    dsw = E.u32(ins[i] + 4) if ins[i] + 4 < s.end else 0
                    if likely(w) and dsw:
                        tail = tail.replace(' goto', ' {only then: ' + ' '.join(S.dis(ins[i] + 4, 4)[-1][1].split()[1:]) + '} goto')
                    else:
                        s.step(dsw)
                    if op == 0 and (w >> 21) & 31 == 31:
                        v = s.st.get('v0', 'v0'); f = s.st.get('f0', 'f0')
                        tail = 'return' + (f' {s.get("v0")}' if 'v0' in s.ch or 'v0' in s.li[b] else '') + (f' / {s.get("f0")}' if f != v and ('f0' in s.ch) else '')
                    break
                s.step(w); i += 1
            pend = []
            if not (br and E.u32(br) >> 26 == 0 and (E.u32(br) >> 21) & 31 == 31):
                for r in sorted(s.ch & s.lo[b]):
                    v = s.st.get(r, r)
                    if v == r or r == 'ra': continue
                    if r == 'f0' and v == s.st.get('v0'): continue
                    if isinstance(v, int) and all(s.cin.get(x, {}).get(r) == v for x in succ): continue
                    pend.append((r, s.get(r)))
            # order the writes so none reads a register already overwritten; otherwise say it is parallel
            names = {r for r, _ in pend}
            par = any(re.search(rf'\b{q}\b', e) for r, e in pend for q in names if q != r)
            if pend:
                s.p((' || ' if par else '; ').join(f'{r} = {e}' for r, e in pend))
            if tail: s.p(tail)


def _one(f):
    try:
        return '\n'.join(Fn(hex(f[0])).out)
    except Exception as e:
        return f'## {f[2]} @{f[0]:#x} FAILED {e!r}'


def everything(path):
    from concurrent.futures import ProcessPoolExecutor
    fs = [f for f in E.FUNCS if f[1] >= 8 and E.BASE <= f[0] < E.BASE + len(E.CODE) - f[1]]
    with ProcessPoolExecutor(6) as p, open(path, 'w', encoding='utf-8') as o:
        for t in p.map(_one, fs, chunksize=100):
            o.write(t + '\n')


if __name__ == '__main__' and sys.argv[1] == 'all':
    everything(sys.argv[2])
elif __name__ == '__main__':
    for x in sys.argv[1].split(','):
        print('\n'.join(Fn(x).out))
