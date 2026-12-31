"""The pose solver of hctp_armed_walk.py, in plain steps that give the same result on every PC.

armed_walk.ymb counts in the rooms' online value, so two players' builds must be equal byte for byte. The solver
the taunt porter uses (tools/ymbs_retarget.py with numpy, and fk.py) is right, but its sin / cos / acos / atan2 come
from the C library and its matrix products from a BLAS, and both may differ in the last bit between CPUs (seen here:
43 of 5998 library values differ with the CPU's FMA path on and off). The values are rounded to whole numbers before
they are coded, so one last bit on a rounding edge would change the file.

Here everything is made of + - * / and the square root on doubles, in a fixed order: those are the same everywhere
(IEEE 754). The functions below are ymbs_retarget's pose() and solve_frame() and fk.Skel.pose(), line for line, on
lists instead of arrays; `check()` in hctp_armed_walk.py compares the two.

A world transform is (R, p): R a 3x3 list of rows, p a list of 3.
"""
import math

PI = 3.141592653589793
ANG = 2 * PI / 65536.0
_P1 = 1.5707963267341256       # (pi / 2 in two parts, so that a - q * pi / 2 loses nothing)
_P2 = 6.077100506506192e-11
_SIN = [1.0 / 6, 1.0 / 120, 1.0 / 5040, 1.0 / 362880, 1.0 / 39916800, 1.0 / 6227020800, 1.0 / 1307674368000,
        1.0 / 355687428096000]
_COS = [1.0 / 2, 1.0 / 24, 1.0 / 720, 1.0 / 40320, 1.0 / 3628800, 1.0 / 479001600, 1.0 / 87178291200,
        1.0 / 20922789888000, 1.0 / 6402373705728000]

MOT_BONES = ('root koshi mune kubi atama l_sakotsu l_ninoude l_kote l_te r_sakotsu r_ninoude r_kote r_te '
             'l_momo l_sune l_ashi l_tsumasaki r_momo r_sune r_ashi r_tsumasaki').split()
IK_BONES = {6, 7, 10, 11, 13, 14, 17, 18}
YZ_ONLY = {5, 8, 9, 12}
Y_ONLY = {16, 20}
GAME_LIMBS = [('l_ninoude', 'l_kote', 'l_sakotsu', True, 'l_te'), ('r_ninoude', 'r_kote', 'r_sakotsu', True, 'r_te'),
              ('l_momo', 'l_sune', 'root', False, 'l_ashi'), ('r_momo', 'r_sune', 'root', False, 'r_ashi')]


# ---------------------------------------------------------------- the few functions, exact

def sincos(a):
    """(sin a, cos a)"""
    q = math.floor(a / (PI / 2) + 0.5)
    r = (a - q * _P1) - q * _P2
    r2 = r * r
    s = _sin_poly(r, r2)
    c = _cos_poly(r2)
    m = int(q) % 4
    if m == 0:
        return s, c
    if m == 1:
        return c, -s
    if m == 2:
        return -s, -c
    return -c, s


def _sin_poly(r, r2):
    t = 0.0
    for k in range(len(_SIN) - 1, -1, -1):
        t = _SIN[k] - r2 * t
    return r - r * r2 * t


def _cos_poly(r2):
    t = 0.0
    for k in range(len(_COS) - 1, -1, -1):
        t = _COS[k] - r2 * t
    return 1.0 - r2 * t


def atan(x):
    neg = x < 0.0
    if neg:
        x = -x
    inv = x > 1.0
    if inv:
        x = 1.0 / x
    x = x / (1.0 + math.sqrt(1.0 + x * x))
    x = x / (1.0 + math.sqrt(1.0 + x * x))      # (now below tan(pi / 16))
    x2 = x * x
    t = 0.0
    for k in range(14, -1, -1):
        t = 1.0 / (2 * k + 1) - x2 * t
    r = 4.0 * (x * t)
    if inv:
        r = PI / 2 - r
    return -r if neg else r


def atan2(y, x):
    if x > 0.0:
        return atan(y / x)
    if x < 0.0:
        return atan(y / x) + PI if y >= 0.0 else atan(y / x) - PI
    if y > 0.0:
        return PI / 2
    if y < 0.0:
        return -PI / 2
    return 0.0


def asin(v):
    return atan2(v, math.sqrt(max(0.0, 1.0 - v * v)))


def acos(v):
    return atan2(math.sqrt(max(0.0, 1.0 - v * v)), v)


# ---------------------------------------------------------------- 3x3 on lists

def mm(A, B):
    return [[A[i][0] * B[0][j] + A[i][1] * B[1][j] + A[i][2] * B[2][j] for j in range(3)] for i in range(3)]


def mv(A, v):
    return [A[i][0] * v[0] + A[i][1] * v[1] + A[i][2] * v[2] for i in range(3)]


def tr(A):
    return [[A[j][i] for j in range(3)] for i in range(3)]


def sub(a, b):
    return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]


def add(a, b):
    return [a[0] + b[0], a[1] + b[1], a[2] + b[2]]


def norm(a):
    return math.sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])


def eye():
    return [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0]]


def euler(r):
    """R = Rz Ry Rx"""
    sx, cx = sincos(r[0])
    sy, cy = sincos(r[1])
    sz, cz = sincos(r[2])
    return [[cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz],
            [cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz],
            [-sy, sx * cy, cx * cy]]


def euler_zyx(R):
    y = asin(max(-1.0, min(1.0, -R[2][0])))
    if abs(R[2][0]) < 0.99999:
        return [atan2(R[2][1], R[2][2]), y, atan2(R[1][0], R[0][0])]
    return [0.0, y, atan2(-R[0][1], R[1][1])]


def _yz(R):
    return [0.0, asin(max(-1.0, min(1.0, -R[2][0]))), atan2(R[1][0], R[0][0])]


def _y(R):
    return [0.0, atan2(R[0][2] - R[2][0], R[0][0] + R[2][2]), 0.0]


def _rx(a):
    return euler([a, 0.0, 0.0])


def _ry(a):
    return euler([0.0, a, 0.0])


def _align(n):
    """the shortest arc +X -> n"""
    axis = [0.0, -n[2], n[1]]
    al = norm(axis)
    ang = acos(max(-1.0, min(1.0, n[0])))
    if al < 1e-6:
        return eye() if n[0] >= 0 else [[-1.0, 0.0, 0.0], [0.0, -1.0, 0.0], [0.0, 0.0, 1.0]]
    k = [axis[0] / al, axis[1] / al, axis[2] / al]
    sn, c = sincos(ang)
    t = 1 - c
    return [[c + k[0] * k[0] * t, k[0] * k[1] * t - k[2] * sn, k[0] * k[2] * t + k[1] * sn],
            [k[1] * k[0] * t + k[2] * sn, c + k[1] * k[1] * t, k[1] * k[2] * t - k[0] * sn],
            [k[2] * k[0] * t - k[1] * sn, k[2] * k[1] * t + k[0] * sn, c + k[2] * k[2] * t]]


def _fk(ns, local):
    W = []
    for i, n in enumerate(ns):
        R, p = local[i]
        if n['parent'] < 0:
            W.append((R, p))
        else:
            PR, pp = W[n['parent']]
            W.append((mm(PR, R), add(mv(PR, p), pp)))
    return W


# ---------------------------------------------------------------- the YMKs pose (fk.Skel.pose, 'bind_motion')

class Body:
    """nodes: [dict(name, t, r, parent)], parents first, r the motion bind on the 21 motion bones"""
    def __init__(self, nodes):
        self.nodes = nodes
        self.bind = [euler(n['r']) for n in nodes]
        self.mot = {i: MOT_BONES.index(n['name']) for i, n in enumerate(nodes) if n['name'] in MOT_BONES}

    def pose(self, root_t, angles):
        """root_t in model units, angles [21][3] in s16 units -> {name: (R, p)} world"""
        local = []
        for i, n in enumerate(self.nodes):
            R = self.bind[i]
            k = self.mot.get(i)
            if k is not None:
                R = mm(R, euler([a * ANG for a in angles[k]]))
            local.append((R, list(root_t) if (n['parent'] < 0 and k == 0) else [float(v) for v in n['t']]))
        return {n['name']: w for n, w in zip(self.nodes, _fk(self.nodes, local))}


def turned(W, yaw):
    """the whole pose turned about y"""
    R = euler([0.0, yaw, 0.0])
    return {nm: (mm(R, r), mv(R, p)) for nm, (r, p) in W.items()}


# ---------------------------------------------------------------- the game's YMBs pose and its inverse

class Solver:
    """ns: the 2011 body as the game poses YMBs (ymbs_retarget.nodes11(): the node table's own r)"""
    def __init__(self, ns):
        self.ns = [dict(name=n['name'], t=[float(v) for v in n['t']], r=[float(v) for v in n['r']], parent=n['parent'])
                   for n in ns]
        self.idx = {n['name']: i for i, n in enumerate(self.ns)}
        self.rest = [euler(n['r']) for n in self.ns]

    def pose(self, vals, limbs=True):
        ns, idx = self.ns, self.idx
        local = [(self.rest[i], n['t']) for i, n in enumerate(ns)]
        for c, name in enumerate(MOT_BONES):
            if name in idx and c not in IK_BONES and vals['rot_has'][c]:
                i = idx[name]
                e = list(vals['rot'][c])
                if c in YZ_ONLY:
                    e[0] = 0.0
                if c in Y_ONLY:
                    e[0] = e[2] = 0.0
                local[i] = (euler(e), ns[i]['t'])
        local[idx['root']] = (local[idx['root']][0], list(vals['root_t']))
        for side in ('l', 'r'):
            roll = vals['rot'][MOT_BONES.index(side + '_kote')][0]
            two = (side + '_kote_x2') in idx
            for nm in (side + '_kote_x', side + '_kote_x2'):
                if nm in idx:
                    local[idx[nm]] = (_rx(roll * 0.5 if two else roll), local[idx[nm]][1])
        W = _fk(ns, local)
        if not limbs:
            return W
        root_p = W[idx['root']][1]
        for l, (up, lo, par, arm, end) in enumerate(GAME_LIMBS):
            iu, il, ip = idx[up], idx[lo], idx[par]
            su = ns[iu]['parent']
            Pr, Pp = W[ip]
            PrT = tr(Pr)
            S = mv(PrT, sub(W[iu][1], Pp))
            v = sub(mv(PrT, sub(add(root_p, vals['ik'][l]), Pp)), S)
            L = 2 * norm(sub(W[il][1], W[iu][1]))
            d = norm(v)
            if L <= 1e-4 or d <= 1e-5:
                continue
            lim = (0.99 if arm else 0.99999) * L
            if d >= lim:
                d = lim if arm else lim + (d - lim) * 0.3
            bend = 0.0 if d >= L else 2 * acos(min(d / L, 0.99999))
            if not arm:
                bend = -bend
            pole = vals['twist'][l] - (PI if arm else 0.0)
            nv = norm(v)
            R = mm(mm(_align([v[0] / nv, v[1] / nv, v[2] / nv]), _rx(pole)), _ry(-bend * 0.5))
            local[iu] = (mm(tr(W[su][0]), mm(Pr, R)), local[iu][1])
            local[il] = (_ry(bend), local[il][1])
        return _fk(ns, local)

    def solve_frame(self, target, rot=True):
        """target: {name: (R, p)} world -> the channel values (radians / model units), ymbs_retarget's form"""
        ns, idx = self.ns, self.idx
        root_p = target['root'][1]
        vals = {'root_t': list(root_p), 'ik': [], 'twist': [0.0] * 4,
                'rot': [[0.0, 0.0, 0.0] for _ in MOT_BONES], 'rot_has': [True] * len(MOT_BONES)}
        for up, lo, par, arm, end in GAME_LIMBS:
            vals['ik'].append(sub(target[end][1], root_p))
        if not rot:
            return vals

        def solve_pole(l):
            up, lo, par, arm, end = GAME_LIMBS[l]
            W = self.pose(vals, limbs=False)
            Pr, Pp = W[idx[par]]
            PrT = tr(Pr)
            S = mv(PrT, sub(W[idx[up]][1], Pp))
            v = sub(mv(PrT, sub(target[end][1], Pp)), S)
            w = sub(mv(PrT, sub(target[lo][1], Pp)), S)
            nv = norm(v)
            if nv < 1e-6:
                return
            n = [v[0] / nv, v[1] / nv, v[2] / nv]
            dot = w[0] * n[0] + w[1] * n[1] + w[2] * n[2]
            q = mv(tr(_align(n)), [w[0] - dot * n[0], w[1] - dot * n[1], w[2] - dot * n[2]])
            if math.sqrt(q[1] * q[1] + q[2] * q[2]) < 1e-6:
                return
            sgn = 1.0 if arm else -1.0
            vals['twist'][l] = atan2(-q[1] * sgn, q[2] * sgn) + (PI if arm else 0.0)

        for c, name in enumerate(MOT_BONES):
            if name not in idx:
                continue
            if c in IK_BONES:
                if c in (6, 10, 13, 17):
                    solve_pole({6: 0, 10: 1, 13: 2, 17: 3}[c])
                continue
            W = self.pose(vals)
            i = idx[name]
            par = ns[i]['parent']
            Rl = target[name][0] if par < 0 else mm(tr(W[par][0]), target[name][0])
            vals['rot'][c] = _yz(Rl) if c in YZ_ONLY else _y(Rl) if c in Y_ONLY else euler_zyx(Rl)
            if name.endswith('_te'):
                ck = MOT_BONES.index(name[:2] + 'kote')
                for _ in range(4):
                    W = self.pose(vals)
                    x = euler_zyx(mm(tr(W[par][0]), target[name][0]))[0]
                    if abs(x) < 1e-4:
                        break
                    vals['rot'][ck][0] += x
                W = self.pose(vals)
                vals['rot'][c] = _yz(mm(tr(W[par][0]), target[name][0]))
        return vals
