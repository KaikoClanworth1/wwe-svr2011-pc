"""WWE 2K24 arena show sets -> SvR 2011 arena pac (first step: one Main set on a 2011 host arena).

    py tools/k24_arena.py list  <2K24 game folder>                   number | the set's model name | stadium
    py tools/k24_arena.py info  <2K24 game folder> <arena number>
    py tools/k24_arena.py build <2K24 game folder> <arena number> <2011 game folder> <out arena.pac>
                                [--host 1] [--max-texture 512] [--tone 1.0] [--picture out.png] [--placed]
                                [--set-only] [--budget 120000] [--crowd host|none|flat|game] [--far-areas 128] [--host-collision]
                                [--no-seats]

2K24 keeps an arena in parts (docs/K24_SUPPORT_PLAN.md, section 9). This tool takes the show's own set,
Arena/Main/<5 digits>/ (stage, ramp, screens, trusses: one .mdl without bones, one .mtls, Textures/2d),
and builds it the PS2 arenas' way (ps2_arena.py): on a 2011 host arena file, whose dressing (model ids
0-899) is replaced; the host keeps its ring, crowd, lights, cameras and collision.

Measured: 2K24 and 2011 arenas share their axes (up = -Y, the stage on +Z); 2K24 is in cm, 2011 in
10 cm, so the set is scaled by 0.1 and not turned. The vertex colour is white (--tone 1.0): 2011's arena meshes carry
baked light there (0.3 to 0.75 on RAW) over brighter pictures, 2K24's pictures are darker and want their light from the
game; at 0.6 the first game run (28 Dec) had a near-black floor and mat. Guesses, not seen in the game: every texture opaque unless its
alpha is a clear cut-out, the movie screens on 2011's titantron_movie with 2K24's first UV set.

Materials (measured in the .mtls): t_BRDF = a lit surface (colour picture, bump picture; 2K24's bump,
roughness and metal pictures are not carried); t_IlluminationMask = lit by itself (ads, exit signs: drawn at
full brightness; without a colour picture it is a light proxy and left out); t_Translucency = glass and
grilles (the colour picture's alpha kept; soft alpha goes to models of their own with 2011's flag s; a cut-out picture's to models with flag c: 2011 draws by
the model's flag, not by the picture);
T_Movie_Mask = a movie screen. Seats: a stadium's table names a chair model and the .inst layout that places
it; the chairs are built the 2011 arenas' way, as flat rows of a chair picture (front view at the back rest,
view from above at the seat), the pictures made by this tool from 2K24's chair model.

The crowd: 2011 seats its far crowd from a seat list inside the game, the same in every arena (src/crowd_off.cpp),
so an arena file cannot seat it in 2K24's stands. --crowd flat is a still stand-in made from files alone: 2K24's
own audience people (arms lowered, front views, eight in one picture) standing along every seat row.

Both games are read from the player's own folders; nothing of either is kept in the repository.
"""
import io
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, 'hctp'))
import k24_char  # noqa: E402

SCALE = 0.1
GLOW = 't_IlluminationMask'    # lit by itself: ads, exit signs (drawn at full brightness); with no colour
                               # picture of its own it is a light proxy and is left out
SKIP_TECHNIQUES = ('t_Illumination',)          # (the create-an-arena pattern over the banner's screen)
SEE = 't_Translucency'         # glass, grilles: the colour picture's alpha is its opacity
MOVIE = 'T_Movie_Mask'
TRON_TEX = 'titantron_movie'
LOOP_TEX = 'arena_movie'
FLOOR_Z, FLOOR_X = -119.0, 370.0          # (where 2011's arenas' collision ends; main's backstage check wants z >= -152, x < 380)
STAND_LIGHT, STAND_FROM = 108, 300.0     # (2011's light set of the stands; models this far from the ring take it)
STAGE_NEAR = 180.0         # 2011 units: a standing screen this near the ramp's far end is the stage's
TRON_IDS, LOOP_IDS = (803, 806, 808), (801, 807)     # (stock RAW's film models)
TRON_TOP_ID, TRON_TOP = 808, 0.652   # (stock RAW's 808: 803's mesh, its big screen on the film's rows 0..0.652)
# 2K24's pictures of the hall are bright and lit by its lamps; stock RAW's are painted dark. Measured, the mean
# linear brightness of the pictures on the far models (from 300 units out): stock RAW's stands 0.062, this arena's
# 0.207. In an entrance the game lights the hall plainly: stock's stays dark, this one was pale violet all over
# (m25, m31). The far models' vertex colour brings them to stock's level: (0.062 / 0.207) ** (1 / 2.2).
HALL_TONE = (0.275, 0.22, 0.215)   # far hall's vertex colour: stock RAW's far models carry a mean vertex colour of
                           # .49 .39 .38 (warm, against the bluish hall light) on pictures of mean .33 .29 .29; 2K24's
                           # far pictures have a mean of .54, so this gives stock's brightness with stock's warm tilt
NEAR_TONE = (0.80, 0.74, 0.72)     # the hall's near parts: half way to stock's mean vertex colour there (.59 .52 .51)
FLOOR_MAX = 110.0          # the brightest mean a walked floor's picture is drawn at (of 255)
MODEL_VERTS = 7000         # a model stays well under 2011's ~430 KB a stage model
MAX_MODELS = 600           # (ids below 600; ps2_arena keeps 600+ for its see-through parts)


class Bad(Exception):
    pass


class Game:
    """every file of the player's 2K24 folder (of a file in several archives, the biggest)"""
    def __init__(self, game):
        import k24_cak
        if game not in k24_cak.OODLE_DIRS:
            k24_cak.OODLE_DIRS.append(game)      # (the game's own unpacker, used where it lies)
        self.files = {}
        for a in sorted(os.listdir(game)):
            if not a.lower().endswith('.cak'):
                continue
            c = k24_cak.Cak(os.path.join(game, a))
            for e in c.entries:
                k = e.path.replace('\\', '/').lower()
                if k not in self.files or e.size > self.files[k][1].size:
                    self.files[k] = (c, e)
        if not self.files:
            raise Bad('no 2K24 archives in %s' % game)
        self._hash = None

    def get(self, path):
        c, e = self.files[path.lower()]
        return c.read(e)

    def has(self, path):
        return path.lower() in self.files

    def under(self, folder):
        f = folder.lower().rstrip('/') + '/'
        return sorted(k for k in self.files if k.startswith(f))

    def named(self, h):
        """a 64-bit number of 2K24's tables -> the path it names (FNV-1a 64 of the lower-case path; a folder
        with its closing slash), or None"""
        if self._hash is None:
            self._hash = {}
            for k in self.files:
                self._hash[fnv(k)] = k
                parts = k.split('/')
                for i in range(1, len(parts)):
                    d = '/'.join(parts[:i]) + '/'
                    self._hash.setdefault(fnv(d), d)
        return self._hash.get(h)

    def part_files(self, table):
        """the paths a part's .jsfb names, in the file's order (with repeats)"""
        d = self.get(table)
        out = []
        for o in range(0, len(d) - 7, 4):
            n = self.named(struct.unpack_from('<Q', d, o)[0])
            if n:
                out.append(n)
        return out

    def definition(self, number):
        """the parts an arena is made of: the paths Environment/ArenaDefs/ArenaDefinition_<n>.jsfb names"""
        k = 'environment/arenadefs/arenadefinition_%05d.jsfb' % int(number)
        if k not in self.files:
            raise Bad('2K24 has no arena %d' % int(number))
        d = self.get(k)
        out = []
        for o in range(0, len(d) - 7, 4):
            n = self.named(struct.unpack_from('<Q', d, o)[0])
            if n and n not in out:
                out.append(n)
        return out


def fnv(text):
    h = 0xcbf29ce484222325
    for b in text.encode('latin-1'):
        h = ((h ^ b) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h


LEFT_OUT = ('_spm', 'chair')       # (a part's second models: its low copy, the seats laid out by .inst files)


def show_sets(G, parts):
    """the show's own models: those the definition names in Arena/Main, else (most arenas name only the set
    folder's preload table) the models of the Arena/Main folders it names"""
    sets = [p for p in parts if p.startswith('arena/main/') and p.endswith('.mdl')]
    if not sets:
        for f in dict.fromkeys(p.rsplit('/', 1)[0] for p in parts if p.startswith('arena/main/')):
            sets += [k for k in G.under(f) if k.endswith('.mdl') and k.count('/') == f.count('/') + 1
                     and not any(x in k.rsplit('/', 1)[1] for x in LEFT_OUT)]
    return sets


def arena_models(G, number, whole=True):
    """-> ([model paths: the show set first], [parts not taken])"""
    parts = G.definition(number)
    sets = show_sets(G, parts)
    if not sets:
        raise Bad('arena %d has no show set of its own' % int(number))
    out, skipped = list(sets), []
    for p in parts:
        if not p.endswith('.jsfb') or not (p.startswith('arena/stadium/') or p.startswith('arena/commonness/')):
            if p not in sets and not p.startswith('arena/main/'):
                skipped.append(p)
            continue
        if not whole:
            skipped.append(p)
            continue
        folder = p.rsplit('/', 1)[0]
        ms = [k for k in G.under(folder) if k.endswith('.mdl') and k.count('/') == folder.count('/') + 1
              and not any(x in k.rsplit('/', 1)[1] for x in LEFT_OUT)]
        # (and the models its table names in other stadium folders: the banner ring)
        ms += [k for k in G.part_files(p) if k.endswith('.mdl') and k.startswith('arena/stadium/') and k not in ms
               and not any(x in k.rsplit('/', 1)[1] for x in LEFT_OUT)]
        if not ms:
            skipped.append(p)
        out += [m for m in ms if m not in out]
    return out, skipped


def strips_of(tris):
    """triangles (wound as 2011 wants them) -> strips; each strip's first triangle keeps its winding"""
    edge = {}
    for t, (a, b, c) in enumerate(tris):
        edge[(a, b)] = t
        edge[(b, c)] = t
        edge[(c, a)] = t
    used = [False] * len(tris)
    out = []
    for t in range(len(tris)):
        if used[t]:
            continue
        used[t] = True
        s = list(tris[t])
        while True:
            k = len(s) - 2
            u, v = s[-2], s[-1]
            n = edge.get((u, v) if k % 2 == 0 else (v, u))
            if n is None or used[n]:
                break
            x = [i for i in tris[n] if i != u and i != v]
            if len(x) != 1:
                break
            used[n] = True
            s.append(x[0])
        out.append(s)
    return out


class _Model:
    """what hctp2jboy.convert reads of a yobj.Model"""
    def __init__(self, name):
        self.name, self.textures, self.meshes, self.nodes = name, [], [], []


def mtl_texts(d):
    """material name -> the texts of its block (parameter names and texture names, in no fixed order)"""
    if d[:4] != b'MTLs':
        return {}
    size = struct.unpack_from('<I', d, 8)[0]
    names = [x.decode('latin1') for x in d[12:12 + size].split(b'\0') if x]
    out, o = {}, d.find(b'MTL!')
    for name in names:
        if o < 0:
            break
        ts = struct.unpack_from('<I', d, o + 8)[0]
        out[name] = [x.decode('latin1') for x in d[o + 12:o + 12 + ts].split(b'\0') if x]
        o = d.find(b'MTL!', o + 4)
    return out


def read_model(G, path):
    """-> ([{'mesh', 'material', 'technique', 'tex' (the texture's path or None), 'pos', 'nrm', 'uv', 'tris'}], notes)
    one piece a mesh part, equal vertices joined, in 2011's space"""
    c = k24_char.read(G.get(path))
    mt = path[:-4] + '.mtls'
    maps = k24_char.mtls_maps(G.get(mt)) if G.has(mt) else {}
    texts = mtl_texts(G.get(mt)) if G.has(mt) else {}
    folder = path.rsplit('/', 1)[0]
    texs = {k.rsplit('/', 1)[1][:-4]: k for k in G.under(folder) if k.endswith('.tex')}
    pieces, left, raw = [], {}, 0
    for m in c['meshes']:
        if m.get('first_level'):       # (a coarser copy of another mesh)
            continue
        raw += len(m['pos'])
        P = np.asarray(m['pos'], np.float32) * SCALE
        # 2011 stores a surface's normal pointing AWAY from the side it is seen from, and winds its triangles to match
        # (measured 28 Dec on stock RAW: the ground's normals are +y, down; cross(P1 - P0, P2 - P0) along the normal in
        # every mesh). 2K24's normals point at the viewer and its triangles are wound for that: so the normals are
        # turned round here and the triangles kept as 2K24 has them. The first game run had them the other way
        # (normals up, triangles flipped): everything was lit from behind - a black floor, flat grey barricades.
        N = -(np.asarray(m['nrm'], np.float32)[:, :3] / 127.0) if m['nrm'] else np.tile(np.float32([0, 1, 0]), (len(P), 1))
        U = np.asarray(m['uv'], np.float32) if m['uv'] else np.zeros((len(P), 2), np.float32)
        idx = np.asarray(m['indices'], np.int64)
        for mat, first, cnt in m['parts']:
            mp = maps.get(mat) or {}
            tech = mp.get('technique', '')
            cm, glow = mp.get('colorMap'), False
            if tech == GLOW:
                own = [x for x in texts.get(mat, []) if x.lower() in texs]
                if not (cm and cm.lower() in texs):
                    cm = next((x for x in own if x.lower().endswith('_color')), None)
                # (a mask picture of its own: only parts of it glow - drawn as a plain lit surface)
                glow = not any(x.lower().endswith('_emissive') for x in own)
            if tech in SKIP_TECHNIQUES or not cnt or (tech == GLOW and not cm):
                left[mat] = left.get(mat, 0) + cnt // 3
                continue
            ix = idx[first:first + cnt - cnt % 3]
            use = np.unique(ix)
            key = np.concatenate([P[use].round(2), N[use].round(2), U[use].round(4)], 1)
            _, keep, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
            inv = np.asarray(inv).reshape(-1)
            back = np.zeros(len(P), np.int64)
            back[use] = inv
            t = back[ix].reshape(-1, 3)
            t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
            if not len(t):
                continue
            pieces.append({'mesh': m['name'], 'material': mat, 'technique': tech, 'model': path,
                           'tex': texs.get(cm.lower()) if cm else None, 'map': cm, 'glow': glow, 'see': tech == SEE,
                           'pos': P[use][keep], 'nrm': N[use][keep], 'uv': U[use][keep],
                           'tris': t})
    notes = ['%s: %d meshes, %d vertices in 2K24, %d after joining equal ones, %d triangles'
             % (path, len(c['meshes']), raw, sum(len(p['pos']) for p in pieces), sum(len(p['tris']) for p in pieces))]
    if left:
        notes.append('  left out (light proxies, patterns: no colour picture of their own): ' + ', '.join('%s (%d triangles)' % kv for kv in sorted(left.items())))
    return pieces, notes


def read_arena(G, number, whole=True):
    models, skipped = arena_models(G, number, whole)
    pieces, notes = [], []
    for m in models:
        try:
            p, n = read_model(G, m)
        except k24_char.Bad as e:
            notes.append('%s: not read (%s)' % (m, e))
            continue
        pieces += p
        notes += n
    if skipped:
        notes.append('parts not taken: ' + ', '.join(skipped))
    return pieces, notes


BUDGET = 120000            # dressing vertices: about 130,000 have loaded in 2011 (a stock arena has 65,450)
CELL0 = 0.25               # the finest grid of the thinning, in 2011 units (2.5 cm)


def thin_piece(p, k):
    """vertices joined on a grid that grows with the distance from the ring (cell = k * distance, in steps of
    two from CELL0): far ironwork and trusses lose their detail, what stands at the ring keeps it"""
    P = p['pos']
    dist = np.sqrt((P.astype(np.float64) ** 2).sum(1))
    lv = np.ceil(np.log2(np.maximum(k * dist, 1e-9) / CELL0)).clip(0, 12).astype(np.int64)
    cell = CELL0 * (2.0 ** lv)
    q = np.floor(P / cell[:, None]).astype(np.int64)
    # (which way the vertex faces, by its normal's main axis and sign: the two sides of a thin panel are not joined.
    # Joined, one side took the other's normal: after thinning 38% of a barricade's triangles were wound against
    # their normals and would be lit from behind - found 28 Dec against stock RAW, where every triangle agrees)
    Nn = p['nrm']
    side = (np.abs(Nn).argmax(1) * 2 + (Nn[np.arange(len(Nn)), np.abs(Nn).argmax(1)] > 0)).astype(np.int64)
    key = np.concatenate([lv[:, None], q, side[:, None]], 1)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inv = np.asarray(inv).reshape(-1)
    if len(first) == len(P):
        return p
    n = len(first)
    cnt = np.bincount(inv, minlength=n).astype(np.float64)
    mean = np.stack([np.bincount(inv, P[:, i], n) / cnt for i in range(3)], 1).astype(np.float32)
    # (a cell's vertex: at the cell's mean place, with the normal and texture place of the vertex nearest to it)
    d2 = ((P - mean[inv]) ** 2).sum(1)
    order = np.lexsort((d2, inv))
    rep = order[np.concatenate([[0], np.flatnonzero(np.diff(inv[order])) + 1])]
    t = inv[p['tris']]
    t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    if len(t):
        lo = t.argmin(1)
        t = np.stack([t[np.arange(len(t)), (lo + i) % 3] for i in range(3)], 1)
        t = np.unique(t, axis=0)
    use, inv2 = np.unique(t, return_inverse=True) if len(t) else (np.zeros(0, np.int64), np.zeros(0, np.int64))
    out = dict(p)
    T2 = np.asarray(inv2).reshape(-1, 3)
    P2, N2 = mean[use], p['nrm'][rep][use].copy()
    if len(T2):
        # (a joined vertex whose kept normal no longer agrees with its own triangles takes theirs: 2011's rule,
        # cross(P1 - P0, P2 - P0) along the stored normal)
        g = np.cross(P2[T2[:, 1]] - P2[T2[:, 0]], P2[T2[:, 2]] - P2[T2[:, 0]]).astype(np.float64)
        acc = np.zeros((len(P2), 3))
        for i in range(3):
            np.add.at(acc, T2[:, i], g)
        ln = np.linalg.norm(acc, axis=1)
        swap = ((acc * N2).sum(1) < 0) & (ln > 1e-12)
        N2[swap] = (acc[swap] / ln[swap, None]).astype(N2.dtype)
    U2 = p['uv'][rep][use]
    if len(T2):
        # (what still disagrees - a tube flattened to a ribbon shows both of its sides on the same vertices - gets
        # vertices of its own, with those triangles' normal)
        bad = (g * N2[T2].mean(1)).sum(1) < 0
        if bad.any():
            acc = np.zeros((len(P2), 3))
            for i in range(3):
                np.add.at(acc, T2[bad, i], g[bad])
            vs = np.unique(T2[bad])
            ln = np.maximum(np.linalg.norm(acc[vs], axis=1), 1e-12)
            new = np.full(len(P2), -1, np.int64)
            new[vs] = len(P2) + np.arange(len(vs))
            P2 = np.concatenate([P2, P2[vs]])
            N2 = np.concatenate([N2, (acc[vs] / ln[:, None]).astype(N2.dtype)])
            U2 = np.concatenate([U2, U2[vs]])
            T2 = T2.copy()
            T2[bad] = new[T2[bad]]
    out.update(pos=P2, nrm=N2, uv=U2, tris=T2)
    return out


def thin(pieces, budget=BUDGET):
    """-> (pieces, note or None): thinned until the arena has `budget` vertices at most (--budget 0: all of them)"""
    total = sum(len(p['pos']) for p in pieces)
    if budget is None:
        return pieces, None
    if total <= budget:
        return pieces, None
    lo, hi, best = 0.0, 0.25, None
    for _ in range(12):
        k = (lo + hi) / 2
        out = [thin_piece(p, k) for p in pieces]
        n = sum(len(p['pos']) for p in out)
        if n <= budget:
            best, hi = (k, out, n), k
        else:
            lo = k
    if best is None:
        raise Bad('the arena cannot be thinned to %d vertices' % budget)
    k, out, n = best
    out = [p for p in out if len(p['tris'])]
    return out, ('thinned from %d to %d vertices, %d triangles (grid %.1f cm at the ring post, %.0f cm at 50 m)'
                 % (total, n, sum(len(p['tris']) for p in out), max(CELL0, k * 47) * 10, k * 500 * 10))


# 2K24 keeps the 2011 collision format (measured: the same "HMD " file of 96-byte records, the same surface
# kinds), in cm. The kinds no 2011 arena has (27 stock arenas read) are left out: what they do there is not known.
KINDS_2011 = (0x10900, 0x2ED, 0x900, 0xA0000, 0xB0000, 0xC0000, 0xD7, 0xE7, 0xE8, 0xE9, 0xEE, 0xF0, 0xF3, 0xF5,
              0xF800EA, 0xF900EA, 0xFA00EA, 0xFFFFFF)
LENGTHS = (3, 7, 11, 12, 13, 14, 16, 17, 18, 19, 20, 21, 22)


def collision(G, number):
    """-> (records for svr08_stage.hmd_write, note) or (None, note): the show set's collision, in 2011's units"""
    k = 'arena/main/%05d/collision/collision.bdy' % int(number)
    if not G.has(k):
        return None, "collision: the host's (the arena has none of its own)"
    d = G.get(k)
    if d[:4] != b'HMD ' or len(d) < 8 + 96 * struct.unpack_from('<I', d, 4)[0]:
        return None, "collision: the host's (2K24's file is not read)"
    out, left = [], {}
    for i in range(struct.unpack_from('<I', d, 4)[0]):
        kind = struct.unpack_from('<I', d, 8 + 96 * i + 92)[0]
        if kind not in KINDS_2011:
            left[kind] = left.get(kind, 0) + 1
            continue
        r = np.array(struct.unpack_from('<24f', d, 8 + 96 * i), dtype=np.float64)
        for j in LENGTHS:
            r[j] *= SCALE
        out.append(r)
    # 2011's arenas end at z -119 on the hard camera's side; behind that line the backstage rooms stand, and the game
    # refuses every backstage choice in an arena whose collision reaches past z -152 ("the arena's floor reaches to
    # z -177, where the rooms are": the user's log, 28 Dec; the rule is main's backstage_access.h). 2K24's floor
    # runs on under its stands, where no man goes - the barricade is 61 units out. So the collision is cut there:
    # a surface across the line is clipped, not only dropped. x likewise at 2011's hard limit.
    import svr08_stage as s8_
    kept, cut_n, gone_n = [], 0, 0
    for r in out:
        M_ = r[:16].reshape(4, 4)
        poly = [np.asarray(c_, np.float64) for c_ in s8_.tri_corners(r)]
        inside = [c_[2] >= FLOOR_Z and abs(c_[0]) <= FLOOR_X for c_ in poly]
        if all(inside):
            kept.append(r)
            continue
        for axis, lim, sign in ((2, FLOOR_Z, 1.0), (0, FLOOR_X, -1.0), (0, -FLOOR_X, 1.0)):
            nxt = []
            for a_, b_ in zip(poly, poly[1:] + poly[:1]):
                da, db_ = sign * (a_[axis] - lim), sign * (b_[axis] - lim)
                if da >= 0:
                    nxt.append(a_)
                if (da >= 0) != (db_ >= 0):
                    nxt.append(a_ + (b_ - a_) * (da / (da - db_)))
            poly = nxt
            if len(poly) < 3:
                break
        if len(poly) < 3:
            gone_n += 1
            continue
        cut_n += 1
        loc = [c_ @ M_[:3, :3] + M_[3, :3] for c_ in poly]
        for k_ in range(1, len(loc) - 1):
            q_ = r.copy()
            q_[16:22] = [loc[0][0], loc[0][2], loc[k_][0], loc[k_][2], loc[k_ + 1][0], loc[k_ + 1][2]]
            kept.append(q_)
    out = kept
    note = "collision: 2K24's own, %d surfaces" % len(out)
    if cut_n or gone_n:
        note += " (ended at z %d and x +-%d as 2011's arenas: %d surfaces cut at the line, %d behind it left out)" % (FLOOR_Z, FLOOR_X, cut_n, gone_n)
    if left:
        note += '; left out, of kinds 2011 has not: ' + ', '.join('%d of 0x%X' % (v, k_) for k_, v in sorted(left.items()))
    return out, note


def read_inst(d):
    """a .inst layout -> (n, 3, 4) matrices, cm (the place in the fourth column)"""
    if d[:4] != b'INST':
        raise Bad('not a layout file')
    o, ch = 8, {}
    while o + 8 <= len(d):
        tag, sz = d[o:o + 4], struct.unpack_from('<I', d, o + 4)[0]
        ch[tag] = d[o + 8:o + 8 + sz]
        if tag == b'END!':
            break
        o += 8 + sz
    b = ch.get(b'INST')
    if not b:
        raise Bad('a layout without places')
    n = struct.unpack_from('<I', b, 0)[0]
    return np.frombuffer(b, '<f4', n * 12, 4).reshape(n, 3, 4).astype(np.float64)


def seat_layouts(G, number):
    """-> [(chair model, layout)]: in a stadium's table a chair model is followed by the layout that places it"""
    out = []
    for p in G.definition(number):
        if not (p.endswith('.jsfb') and p.startswith(('arena/stadium/', 'arena/commonness/'))):
            continue
        last = None
        for f in G.part_files(p):
            nm = f.rsplit('/', 1)[1]
            if f.endswith('.mdl'):
                last = f if 'chair' in nm else None
            elif f.endswith('.inst') and 'chair' in nm and last and (last, f) not in out:
                out.append((last, f))
    return out


def _fill(rgb, alpha, zbuf, S, depth, UV, tex, shade=1.0, iz=None, holes=True):
    """one textured triangle into the buffers (nearest texel, wrapped; `iz` = 1/z a corner for a view with
    perspective). A tool renderer: the chair pictures and the proof pictures."""
    H, W = zbuf.shape
    x0, x1 = max(int(np.floor(S[:, 0].min())), 0), min(int(np.ceil(S[:, 0].max())), W - 1)
    y0, y1 = max(int(np.floor(S[:, 1].min())), 0), min(int(np.ceil(S[:, 1].max())), H - 1)
    if x1 < x0 or y1 < y0:
        return
    (ax, ay), (bx, by), (cx, cy) = S
    area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
    if abs(area) < 1e-9:
        return
    px = np.arange(x0, x1 + 1) + 0.5
    py = (np.arange(y0, y1 + 1) + 0.5)[:, None]
    w0 = ((bx - px) * (cy - py) - (by - py) * (cx - px)) / area
    w1 = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) / area
    w2 = 1.0 - w0 - w1
    m = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
    if not m.any():
        return
    if iz is not None:
        q = w0 * iz[0] + w1 * iz[1] + w2 * iz[2]
        w0, w1, w2 = w0 * iz[0] / q, w1 * iz[1] / q, w2 * iz[2] / q
    z = w0 * depth[0] + w1 * depth[1] + w2 * depth[2]
    zb = zbuf[y0:y1 + 1, x0:x1 + 1]
    m &= z < zb
    if not m.any():
        return
    if tex is None:
        col = np.float32([150, 150, 150, 255])[None, :]
    else:
        th, tw = tex.shape[:2]
        u = w0[m] * UV[0, 0] + w1[m] * UV[1, 0] + w2[m] * UV[2, 0]
        v = w0[m] * UV[0, 1] + w1[m] * UV[1, 1] + w2[m] * UV[2, 1]
        col = tex[np.floor(v * th).astype(np.int64) % th, np.floor(u * tw).astype(np.int64) % tw].astype(np.float32)
        keep = col[:, 3] >= 128
        if holes and not keep.all():
            mm = np.zeros_like(m)
            mm[m] = keep
            m, col = mm, col[keep]
            if not len(col):
                return
    zb[m] = z[m]
    rgb[y0:y1 + 1, x0:x1 + 1][m] = np.minimum(col[:, :3] * shade, 255)
    if alpha is not None:
        alpha[y0:y1 + 1, x0:x1 + 1][m] = 255


SEAT_TILE = (128, 256)     # a chair's picture: wide, high; its front view over its view from above


def chair_bake(G, mdl):
    """a chair model -> (RGBA picture: the front view in the upper half, the view from above in the lower;
    its measures in cm). Flat rows of these pictures stand in for the chairs, the 2011 arenas' way."""
    from PIL import Image
    c = k24_char.read(G.get(mdl))
    ms = [m for m in c['meshes'] if not m.get('first_level')]
    if not ms:
        raise Bad('%s has no mesh' % mdl)
    maps = k24_char.mtls_maps(G.get(mdl[:-4] + '.mtls')) if G.has(mdl[:-4] + '.mtls') else {}
    folder = mdl.rsplit('/', 1)[0]
    texs = {t.rsplit('/', 1)[1][:-4]: t for t in G.under(folder) if t.endswith('.tex')}
    P = np.concatenate([np.asarray(m['pos'], np.float64) for m in ms])
    (x0, y0, z0), (x1, y1, z1) = P.min(0), P.max(0)
    h = y1 - y0
    zb = P[P[:, 1] < y0 + 0.35 * h][:, 2].mean()          # (the back rest: the upper third; up = -Y)
    face = 1.0 if P[:, 2].mean() > zb else -1.0           # (the side the chair looks to)
    front = P[face * (P[:, 2] - zb) > 0.5 * max(face * (z1 - zb), face * (z0 - zb))]
    ys = float(np.median(front[:, 1])) if len(front) else y0 + 0.5 * h
    W, H = SEAT_TILE
    out = np.zeros((2 * H, W, 4), np.uint8)
    for half in (0, 1):
        rgb = np.zeros((H, W, 3), np.float32)
        al = np.zeros((H, W), np.uint8)
        zbuf = np.full((H, W), np.inf)
        for m in ms:
            Pm = np.asarray(m['pos'], np.float64)
            Um = np.asarray(m['uv'], np.float64) if m['uv'] else np.zeros((len(Pm), 2))
            idx = np.asarray(m['indices'], np.int64)
            sx = (Pm[:, 0] - x0) / (x1 - x0) * W
            if half == 0:
                sy, dep = (Pm[:, 1] - y0) / h * H, -face * Pm[:, 2]
            else:
                sy, dep = (Pm[:, 2] - z0) / (z1 - z0) * H, Pm[:, 1]
            S = np.stack([sx, sy], 1)
            for mat, first, cnt in m['parts']:
                cm = (maps.get(mat) or {}).get('colorMap')
                t = texs.get(cm.lower()) if cm else None
                tex = np.array(Image.open(io.BytesIO(G.get(t))).convert('RGBA')) if t else None
                if tex is not None:
                    tex[..., 3] = 255
                for a in range(first, first + cnt - cnt % 3, 3):
                    tri = idx[a:a + 3]
                    _fill(rgb, al, zbuf, S[tri], dep[tri], Um[tri], tex)
        out[half * H:(half + 1) * H, :, :3] = rgb.astype(np.uint8)
        out[half * H:(half + 1) * H, :, 3] = al
    solid = out[..., 3] > 0
    if solid.any():        # (the holes take the chair's mean colour: no dark fringe in the small copies)
        out[~solid, :3] = out[solid][:, :3].mean(0).astype(np.uint8)
    return out, {'x0': x0, 'x1': x1, 'top': y0, 'bottom': y1, 'z0': z0, 'z1': z1, 'back': zb, 'face': face, 'seat': ys}


def seat_rows(M, dm, people=None):
    """chairs (matrices, cm) -> (one piece of flat rows, the rows, the people's piece or None), in 2011's space:
    neighbours side by side are chained, a chain is a strip of the chair's front view (at its back rest) and one
    of its view from above (at its seat), the picture repeated once a chair; a strip bends only where the row
    does. `people` = how many stand in the crowd picture: then a third strip a row, the picture once every
    `people` chairs, each row starting at another of them"""
    n = len(M)
    t, right, up, fwd = M[:, :, 3], M[:, :, 0], M[:, :, 1], M[:, :, 2]
    w = dm['x1'] - dm['x0']
    nxt, gap = np.full(n, -1, np.int64), np.full(n, np.inf)
    for a in range(0, n, 400):
        d = t[None, :, :] - t[a:a + 400, None, :]
        along = (d * right[a:a + 400, None, :]).sum(-1)
        perp2 = (d * d).sum(-1) - along * along
        ok = (along > 0.5 * w) & (along < 1.6 * w) & (perp2 < (0.3 * w) ** 2) & ((right[a:a + 400] @ right.T) > 0.97)
        al = np.where(ok, along, np.inf)
        j = al.argmin(1)
        g = al[np.arange(len(j)), j]
        nxt[a:a + 400] = np.where(np.isfinite(g), j, -1)
        gap[a:a + 400] = g
    prev = np.full(n, -1, np.int64)
    for i in np.argsort(gap):              # (the nearest pair first; a chair has one neighbour before it)
        j = nxt[i]
        if j < 0:
            continue
        if prev[j] >= 0:
            nxt[i] = -1
        else:
            prev[j] = i
    seen, chains = np.zeros(n, bool), []
    for start in list(np.flatnonzero(prev < 0)) + list(range(n)):
        if seen[start]:
            continue
        c, i = [], start
        while i >= 0 and not seen[i]:
            seen[i] = True
            c.append(i)
            i = nxt[i]
        chains.append(c)
    e = 0.5 / (2 * SEAT_TILE[1])
    pos, nrm, uv, tris = [], [], [], []
    cpos, cnrm, cuv, ctris, ccol = [], [], [], [], []
    lines = []       # (for the game's own crowd: each row's line at the people's feet, cut where it bends)
    zf_ = dm['z1'] if dm['face'] > 0 else dm['z0']
    for ci, c in enumerate(chains):
        m = len(c)
        tc = t[c]
        if m == 1:
            b = np.stack([tc[0] - right[c[0]] * w / 2, tc[0] + right[c[0]] * w / 2])
        else:
            mid = (tc[:-1] + tc[1:]) / 2
            b = np.concatenate([[2 * tc[0] - mid[0]], mid, [2 * tc[-1] - mid[-1]]])
        ia = np.concatenate([[0], np.arange(m)])           # (the chairs either side of a border)
        ib = np.concatenate([np.arange(m), [m - 1]])
        f = fwd[c][ia] + fwd[c][ib]
        f /= np.linalg.norm(f, axis=1)[:, None]
        u_ = up[c][ia] + up[c][ib]
        u_ /= np.linalg.norm(u_, axis=1)[:, None]
        keep = [0]
        for k in range(1, m):
            d0, d1 = b[k] - b[keep[-1]], b[k + 1] - b[k]
            cs = (d0 @ d1) / max(np.linalg.norm(d0) * np.linalg.norm(d1), 1e-9)
            if cs < 0.9986:                                 # (3 degrees)
                keep.append(k)
        keep.append(m)
        feet = [b[k] + f[k] * (0.5 * (zf_ + dm['back'])) + u_[k] * dm['bottom'] for k in keep]
        k0 = 0
        for k in range(1, len(keep)):
            last = k == len(keep) - 1
            if not last:
                d0, d1 = feet[k0 + 1] - feet[k0], feet[k + 1] - feet[k]
                if (d0 @ d1) / max(np.linalg.norm(d0) * np.linalg.norm(d1), 1e-9) > 0.94:    # (20 degrees)
                    continue
            look = f[keep[k0]] * dm['face'] + f[keep[k]] * dm['face']
            lines.append((feet[k0], feet[k], look / max(np.linalg.norm(look), 1e-9)))
            k0 = k
        base = len(pos)
        for k in keep:
            back = b[k] + f[k] * dm['back']
            pos += [back + u_[k] * dm['top'], back + u_[k] * dm['bottom'],
                    b[k] + u_[k] * dm['seat'] + f[k] * dm['z0'], b[k] + u_[k] * dm['seat'] + f[k] * dm['z1']]
            nrm += [-f[k] * dm['face'], -f[k] * dm['face'], u_[k], u_[k]]      # (away from the viewer, as 2011 has them)
            uv += [(k, e), (k, 0.5 - e), (k, 0.5 + e), (k, 1.0 - e)]
        for q in range(len(keep) - 1):
            v = base + 4 * q
            tris += [(v, v + 1, v + 4), (v + 4, v + 1, v + 5), (v + 2, v + 3, v + 6), (v + 6, v + 3, v + 7)]
        if people:
            # (the people stand at the seat's front edge, feet on the chair's floor. Two flat pieces a row, each seen
            # from one side only: the front view towards where the chairs look, the back view 5 mm behind it the other
            # way. Each row starts at another person and has a shade of its own, so the eight do not repeat as a
            # pattern over the stand.)
            zf = dm['z1'] if dm['face'] > 0 else dm['z0']
            hsh = (ci * 2654435761 + 12345) & 0xFFFFFFFF
            u0 = (hsh >> 9) % people
            shade = 0.74 + 0.26 * ((hsh >> 16) & 255) / 255.0
            tint = (shade * (0.94 + 0.06 * ((hsh >> 3) & 7) / 7.0), shade, shade * (0.94 + 0.06 * ((hsh >> 6) & 7) / 7.0))
            for side, v0, v1 in ((1.0, 0.002, 0.498), (-1.0, 0.502, 0.998)):
                cb = len(cpos)
                for k in keep:
                    nf = f[k] * dm['face'] * side
                    at = b[k] + f[k] * (0.5 * (zf + dm['back'])) + (nf * 0.5 if side < 0 else 0.0)
                    cpos += [at + u_[k] * (dm['bottom'] - PERSON_HEIGHT), at + u_[k] * dm['bottom']]
                    cnrm += [-nf, -nf]         # (2011's way: the normal away from the side the piece is seen from)
                    cuv += [((u0 + k) / people, v0), ((u0 + k) / people, v1)]
                    ccol += [tint, tint]
                for q in range(len(keep) - 1):
                    v = cb + 2 * q
                    for tri in ((v, v + 1, v + 2), (v + 2, v + 1, v + 3)):
                        # (2011 shows the side its stored normal points away from, with cross(P1 - P0, P2 - P0)
                        # along that normal: stock RAW, every mesh)
                        g_ = np.cross(cpos[tri[1]] - cpos[tri[0]], cpos[tri[2]] - cpos[tri[0]])
                        ctris.append(tri if float(g_ @ cnrm[tri[0]]) > 0 else (tri[0], tri[2], tri[1]))
    crowd = None
    if people and cpos:
        crowd = {'pos': (np.array(cpos) * SCALE).astype(np.float32), 'nrm': np.array(cnrm, np.float32),
                 'uv': np.array(cuv, np.float32), 'tris': np.array(ctris, np.int64),
                 'vcol': np.array(ccol, np.float32), 'one_sided': True}
    return ({'pos': (np.array(pos) * SCALE).astype(np.float32), 'nrm': np.array(nrm, np.float32),
             'uv': np.array(uv, np.float32), 'tris': np.array(tris, np.int64), 'lines': lines}, len(chains), crowd)


# ---- the game's own moving crowd. 2011 seats its far crowd itself, when the arena loads, from flat four-cornered
# areas written as text in the arena file: children 21201 ("; NR", as written) and 21202 ("; R", as written AND
# mirrored in x) of the crowd packs 0x4E20 and 0x4E2A; 21203 / 21204 are the same for some match set-ups (three
# switches of the match, not read further). A line = four corners x y z in metres, z up, y the depth (2011 x = 10 x,
# y = -10 z, z = 10 y): back left, back right, front left, front right - the people look from the back edge to the
# front edge. Proven 28 Dec on stock RAW: all 10,646 seats of the game's list lie in the areas of 21201 + 21202 +
# 21202 mirrored (code: sub_82173280 loads the files, sub_8217DCE8 fills them - about one row a metre of depth, one
# person every 0.88 m, placed with chance - and deals the seats round 20 sections). Every stock arena carries the
# same files, which is why the crowd is the same in all of them and stood in the air over a ported stand. An area
# 0.6 m deep is one row (stock has such). So this tool writes its own areas from 2K24's chair rows and the game
# seats, draws and moves the people itself: no game code. Limits kept: stock's own counts (102 areas, 10,646
# people; the game deals total / 20 people to a section of 768 places and collects at most 12,000).
FAR_AREAS, FAR_PEOPLE = 128, 10600
# (The limits, read from the game's code by the Limit Breaking chat, 28 Dec: 128 LINES for the pair of texts
# together, a mirrored line counting once - a seat keeps its line's number in 7 bits; 396 lines wrote past the list
# and crashed the stage's maker in sub_82178390, 100 load. People: 11,900 with mirrored lines counted once.)
ROW_DEEP = 0.6             # m: one row
AISLE = 2.5                # m: rows in one line this far apart are joined
SIDE_IN = 0.35             # m: an area's ends inside its rows' ends
ROW_SIDE = 0.8             # m: how far a row's end may lie to the side of the row behind it
RINGSIDE = 32.0            # m from the ring: the floor's chairs, written first
MIRROR_FIT = 0.6           # m: an area and its mirror image match corner for corner within this


def far_areas(lines, clear=(), areas=FAR_AREAS):
    """rows' feet lines (2011 axes, cm) -> (text of the areas, note). Rows one behind the other with the same ends
    are joined to one area"""
    def m_(p):
        return np.array([p[0] * 0.01, p[2] * 0.01, -p[1] * 0.01])
    rows = []
    for a, b, look in lines:
        a, b = m_(a), m_(b)
        fz = np.array([look[0], look[2], 0.0])
        if np.linalg.norm(fz) < 0.3 or np.linalg.norm(b - a) < 0.4:
            continue
        fz /= np.linalg.norm(fz)
        d = b - a
        if d[0] * fz[1] - d[1] * fz[0] > 0:      # (stock: back left to back right turns against the look, seen from above)
            a, b = b, a
        mid = (a + b) / 2
        if any(x0 < mid[0] * 10 < x1 and z0 < mid[1] * 10 < z1 for x0, z0, x1, z1 in clear):
            continue
        rows.append([a, b, fz])
    # (rows in one line with only an aisle between them are one row: stock's areas run across its aisles too)
    joined = True
    while joined:
        joined = False
        A_ = np.array([r[0] for r in rows]) if rows else np.zeros((0, 3))
        gone = set()
        for i in range(len(rows)):
            if i in gone:
                continue
            d = rows[i][1] - rows[i][0]
            d /= np.linalg.norm(d)
            gap = A_ - rows[i][1]
            along = gap @ d
            off = np.linalg.norm(gap - along[:, None] * d, axis=1)
            for j in np.flatnonzero((along > -0.3) & (along < AISLE) & (off < 0.3)):
                j = int(j)
                if j == i or j in gone:
                    continue
                dj = rows[j][1] - rows[j][0]
                if (dj @ d) / np.linalg.norm(dj) < 0.985 or rows[j][2] @ rows[i][2] < 0.9:
                    continue
                rows[i][1] = rows[j][1]
                gone.add(j)
                joined = True
                break
        rows = [r for k, r in enumerate(rows) if k not in gone]
    used, slabs = [False] * len(rows), []
    A = np.array([r[0] for r in rows]) if rows else np.zeros((0, 3))
    B = np.array([r[1] for r in rows]) if rows else np.zeros((0, 3))
    order = sorted(range(len(rows)), key=lambda i: -(rows[i][0][2] + rows[i][1][2]))     # (from the top down)
    for i in order:
        if used[i]:
            continue
        used[i] = True
        back, cur, step, stepb = i, i, None, None
        while True:
            da, db = A - A[cur], B - B[cur]
            la, lb = np.linalg.norm(da, axis=1), np.linalg.norm(db, axis=1)
            # (the next row in front: both ends a row's step on; the ends may run together or apart - a bowl's rows
            # grow - as long as each end keeps its own step)
            # (a stand's rows grow by a chair every few rows: an end may jump sideways by a chair, ROW_SIDE, without
            # ending the area - the step that must hold is the one across the rows, back to front and down. Without
            # this a block of 19 rows broke into six areas and its lower rows fell out of the 128: crowd K, 28 Dec.)
            d_ = rows[cur][1] - rows[cur][0]
            d_ = d_ / max(np.linalg.norm(d_), 1e-9)
            sa, sb = da @ d_, db @ d_
            pa_, pb_ = da - sa[:, None] * d_, db - sb[:, None] * d_
            la, lb = np.linalg.norm(pa_, axis=1), np.linalg.norm(pb_, axis=1)
            ok = (~np.array(used)) & (la > 0.4) & (la < 1.9) & (lb > 0.4) & (lb < 1.9) & ((da @ rows[cur][2]) > 0.3) \
                & ((db @ rows[cur][2]) > 0.3) & (np.abs(sa) < ROW_SIDE) & (np.abs(sb) < ROW_SIDE)
            if step is not None:
                ok &= (np.linalg.norm(pa_ - step, axis=1) < 0.3) & (np.linalg.norm(pb_ - stepb, axis=1) < 0.3)
            if not ok.any():
                break
            j = int(np.flatnonzero(ok)[np.argmin(la[ok])])
            step, stepb, cur = pa_[j], pb_[j], j
            used[j] = True
        fb, ff = rows[back][2] * (ROW_DEEP / 2), rows[cur][2] * (ROW_DEEP / 2)

        def inset(a_, b_):     # (the game seats a person anywhere across an area: the ends stay a seat's half inside,
            d_ = b_ - a_       # or people stand over the stairs and the railing beside a stand - first run, 28 Dec)
            n_ = np.linalg.norm(d_)
            e_ = d_ / n_ * min(SIDE_IN, 0.25 * n_) if n_ > 1e-6 else d_
            return a_ + e_, b_ - e_
        (a0, b0), (a1, b1) = inset(A[back], B[back]), inset(A[cur], B[cur])
        slabs.append((a0 - fb, b0 - fb, a1 + ff, b1 + ff))

    def people(q):
        wide = (np.linalg.norm(q[1] - q[0]) + np.linalg.norm(q[3] - q[2])) / 2
        deep = (np.linalg.norm(q[2] - q[0]) + np.linalg.norm(q[3] - q[1])) / 2
        return (int(deep) + 1) * wide * 1.14
    def worth(q):     # (the floor's chairs at ringside first: they are right behind the wrestlers in every picture)
        c_ = np.mean(q, 0)
        return people(q) * (4.0 if c_[2] < 1.0 and np.hypot(c_[0], c_[1]) < RINGSIDE else 1.0)
    made = len(slabs)
    # (an area with its mirror image on the other side of the hall is written ONCE, into the mirrored text: the game
    # counts such a line once against its 128 and seats both sides. A mirrored quad's corners swap left and right.)
    C_ = np.array([np.mean(q, 0) for q in slabs]) if slabs else np.zeros((0, 3))
    taken, units = [False] * len(slabs), []
    for i, q in enumerate(slabs):
        if taken[i]:
            continue
        taken[i] = True
        twin = None
        if abs(C_[i][0]) > 1.0:
            mq = [c * np.array([-1.0, 1.0, 1.0]) for c in (q[1], q[0], q[3], q[2])]
            near = np.flatnonzero((np.linalg.norm(C_ - np.mean(mq, 0), axis=1) < 1.0) & ~np.array(taken))
            for j in near:
                if max(np.linalg.norm(np.array(slabs[j][k]) - mq[k]) for k in range(4)) < MIRROR_FIT:
                    twin = int(j)
                    break
        if twin is None:
            units.append((worth(q), people(q), q, False))
        else:
            taken[twin] = True
            left = q if C_[i][0] < 0 else slabs[twin]
            units.append((2 * worth(left), 2 * people(left), left, True))
    units.sort(key=lambda u: -u[0])
    keep, total = [], 0.0
    for w_, n_, q, mirrored in units:
        if len(keep) >= min(areas, FAR_AREAS) or total + n_ > FAR_PEOPLE:
            continue
        keep.append((q, mirrored))
        total += n_

    def text(head, which):
        return head + ''.join('    '.join('  '.join('%.4f' % x for x in c) for c in q) + '    \r\n' for q, m_ in keep if m_ == which)
    pairs = sum(1 for q, m_ in keep if m_)
    return (text('; NR \r\n', False), text('; R \r\n', True)), (
        'far crowd: %d chair rows as %d areas; %d lines written (the limit %d lines, %d people), %d of them used on '
        'both sides of the hall: about %d people seated by the game itself'
        % (len(rows), made, len(keep), min(areas, FAR_AREAS), FAR_PEOPLE, pairs, int(total)))


# ---- the ramp and the stage at the host's heights. 2011 plays an entrance for one of two halls: a flat one (the
# man walks at y 0) or stock's raised one, whose motions climb 18 units "with nothing under the entrant"; which,
# it tells from the arena's collision: raised only with a flat floor under y -10 along the aisle (|x| < 40, z 200
# to 320: port/src/arena_mods.cpp StageRaised). 2K24's RAW stage is 9.6 high: counted flat, so the man walked at 0
# through a stage standing 96 cm up, and his legs ended in it (m25, 28 Dec; found by the baseline chat). Neither of
# the game's two heights is 2K24's, so the arena's ramp and stage are brought to the host's: every point over the
# 2K24 ramp is moved up or down by the difference of the two floors there, what stands on the hall's floor beside
# the ramp stays, and the collision is moved the same way.
RAMP_X, RAMP_FADE = 145.0, 175.0      # full across the stage set; none from where the stands begin


def floor_profile(recs):
    """collision records -> (z samples, the walked floor's height at x = 0 for each; 0 where there is none)"""
    import svr08_stage as s8_
    tris = []
    for r in recs:
        if not np.isfinite(r).all():
            continue
        c = np.array(s8_.tri_corners(r))
        n = np.cross(c[1] - c[0], c[2] - c[0])
        if np.isfinite(c).all() and np.linalg.norm(n) > 1e-6 and abs(n[1]) > 0.7 * np.linalg.norm(n) \
                and c[:, 0].min() <= 0.0 <= c[:, 0].max():
            tris.append(c)
    zs = np.arange(40.0, 460.0, 2.0)
    hs = np.zeros(len(zs))
    for k, z in enumerate(zs):
        best = 0.0
        for c in tris:
            if not (c[:, 2].min() <= z <= c[:, 2].max()):
                continue
            d = (c[1, 2] - c[2, 2]) * (c[0, 0] - c[2, 0]) + (c[2, 0] - c[1, 0]) * (c[0, 2] - c[2, 2])
            if abs(d) < 1e-9:
                continue
            l0 = ((c[1, 2] - c[2, 2]) * (0.0 - c[2, 0]) + (c[2, 0] - c[1, 0]) * (z - c[2, 2])) / d
            l1 = ((c[2, 2] - c[0, 2]) * (0.0 - c[2, 0]) + (c[0, 0] - c[2, 0]) * (z - c[2, 2])) / d
            if min(l0, l1, 1 - l0 - l1) >= -1e-6:
                best = min(best, float(l0 * c[0, 1] + l1 * c[1, 1] + (1 - l0 - l1) * c[2, 1]))
        hs[k] = best
    last = np.flatnonzero(hs < -0.05)
    if len(last):
        hs[last[-1]:] = hs[last[-1]]      # (behind the stage's end: as its top)
    return zs, hs


def stage_line(mine):
    """a floor profile -> the manifest line 'stage=<height> <ramp start> <ramp end>', or None where the game's
    limits (height 1 to 40, the ramp inside z 65 to 300 and 10 long or more) do not take it"""
    zs, hs = mine
    top = -float(hs.min())
    up = np.flatnonzero(hs < -0.05)
    if top < 1.0 or top > 40.0 or not len(up):
        return None
    start = float(zs[max(up[0] - 1, 0)])
    end = float(zs[np.argmax(hs < hs.min() + 0.05 * top)])
    start, end = max(start, 65.0), min(end, 300.0)
    if end - start < 10.0:
        return None
    return 'stage=%.1f %.0f %.0f' % (top, start, end)


def ramp_shift(P, mine, host):
    """points (n x 3) -> how far each goes down (y grows downwards) to bring this arena's ramp to the host's"""
    zs, hm = mine
    hh = np.interp(P[:, 2], host[0], host[1])
    m = np.interp(P[:, 2], zs, hm)
    on = m < -0.05
    share = np.where(on, np.clip(P[:, 1] / np.where(on, m, -1.0), 0.0, 1.0), 0.0)     # (the floor beside the ramp: 0)
    side = np.clip((RAMP_FADE - np.abs(P[:, 0])) / (RAMP_FADE - RAMP_X), 0.0, 1.0)
    return (hh - m) * share * side


def kinks(profile):
    """the z values where a floor profile bends (a ramp's foot and top)"""
    zs, hs = profile
    d2 = np.abs(np.diff(hs, 2))
    out = []
    for k in np.flatnonzero(d2 > 0.05):
        z = float(zs[k + 1])
        if not out or z - out[-1] > 6.0:
            out.append(z)
    return out


def cut_tri_z(c, z):
    """a triangle (3 x 3) across the plane at z -> the triangles either side of it, wound as it was"""
    d = c[:, 2] - z
    if (d >= -1e-6).all() or (d <= 1e-6).all():
        return [c]
    out = []
    for side in (1.0, -1.0):
        poly = []
        for a_, b_, da, db_ in zip(c, np.roll(c, -1, 0), d * side, np.roll(d, -1) * side):
            if da >= 0:
                poly.append(a_)
            if (da >= 0) != (db_ >= 0):
                poly.append(a_ + (b_ - a_) * (da / (da - db_)))
        for k in range(1, len(poly) - 1):
            t = np.array([poly[0], poly[k], poly[k + 1]])
            if np.linalg.norm(np.cross(t[1] - t[0], t[2] - t[0])) > 1e-6:
                out.append(t)
    return out


def cut_piece_z(p, z):
    """a piece's triangles across the plane at z get corners on it (place, normal, picture place laid between)"""
    T = p['tris']
    if not len(T):
        return
    d = p['pos'][:, 2].astype(np.float64) - z
    side = d[T]
    cross = ((side > 1e-4).any(1)) & ((side < -1e-4).any(1))
    if not cross.any():
        return
    pos, nrm, uv = [list(map(tuple, p[k].tolist())) for k in ('pos', 'nrm', 'uv')]
    vcol = list(map(tuple, p['vcol'].tolist())) if p.get('vcol') is not None else None
    made, keep, new = {}, T[~cross].tolist(), []

    def mid(a, b):
        key = (min(a, b), max(a, b))
        if key not in made:
            f = d[a] / (d[a] - d[b])
            for arr, src in ((pos, p['pos']), (nrm, p['nrm']), (uv, p['uv'])):
                arr.append(tuple((src[a] + (src[b] - src[a]) * f).tolist()))
            if vcol is not None:
                vcol.append(tuple((p['vcol'][a] + (p['vcol'][b] - p['vcol'][a]) * f).tolist()))
            made[key] = len(pos) - 1
        return made[key]
    for t in T[cross].tolist():
        for sgn in (1.0, -1.0):
            poly = []
            for a, b in zip(t, t[1:] + t[:1]):
                da, db_ = d[a] * sgn, d[b] * sgn
                if da >= 0:
                    poly.append(a)
                if (da > 1e-4 and db_ < -1e-4) or (da < -1e-4 and db_ > 1e-4):
                    poly.append(mid(a, b))
            for k in range(1, len(poly) - 1):
                if len({poly[0], poly[k], poly[k + 1]}) == 3:
                    new.append((poly[0], poly[k], poly[k + 1]))
    p['pos'] = np.array(pos, p['pos'].dtype)
    p['nrm'] = np.array(nrm, p['nrm'].dtype)
    p['uv'] = np.array(uv, p['uv'].dtype)
    if vcol is not None:
        p['vcol'] = np.array(vcol, p['vcol'].dtype)
    p['tris'] = np.array(keep + new, np.int64).reshape(-1, 3)


def tri_record(corners, like):
    """a collision record for a triangle, on the model of `like` (its kind and frame). The record, as read off
    2K24's and 2011's: a 3 x 3 turn and a move with local = world @ turn + move and local y = 0 on the surface; the
    fourth column holds the triangle's least and greatest x; then the three corners' local (a, b), the greatest
    |a| or |b| among them, and the kind."""
    c = np.asarray(corners, np.float64)
    R0 = like[:16].reshape(4, 4)[:3, :3]
    n = np.cross(c[1] - c[0], c[2] - c[0])
    if np.linalg.norm(n) < 1e-9:
        return None
    n /= np.linalg.norm(n)
    if n @ R0[:, 1] < 0:
        n = -n
    e1 = R0[:, 0] - (R0[:, 0] @ n) * n
    if np.linalg.norm(e1) < 1e-6:
        e1 = np.cross(n, R0[:, 2])
    e1 /= np.linalg.norm(e1)
    e2 = np.cross(e1, n)
    R = np.stack([e1, n, e2], 1)
    old = like[16:22].reshape(3, 2).mean(0)
    cen = c.mean(0)
    t = np.array([old[0] - cen @ e1, -(c[0] @ n), old[1] - cen @ e2])
    loc = c @ R + t
    out = like.copy()
    M = np.eye(4)
    M[:3, :3], M[3, :3] = R, t
    M[0, 3], M[1, 3], M[2, 3] = c[:, 0].min(), c[:, 0].max(), 0.0
    out[:16] = M.reshape(-1)
    out[16:22] = loc[:, [0, 2]].reshape(-1)
    out[22] = np.abs(loc[:, [0, 2]]).max()
    return out


def film_model(stock, grp, v_top=1.0):
    """the screens of one kind as ONE mesh in the host's own film model (stock RAW's 803 / 801): its header, node,
    shader parameters, vertex layout and its picture named twice are kept, only the mesh is this arena's. Built as an
    ordinary model - another vertex layout, the picture named once - the film ran (the log's bink lines) and did
    not reach the surface: the big screen flat dark grey in the entrance, m25, 28 Dec. -> a jboy model, or None"""
    import struct as st_
    import jboy
    import ps2_arena as pa
    import k24_weapon as kw
    if not stock:
        return None
    raw = pa.unp(stock)
    if raw[:4] != b'JBOY':
        return None
    model = jboy.read(raw)
    if not model.meshes or len(model.nodes) != 1:
        return None
    mesh = model.meshes[0]
    pos, nrm, uv, tris = [], [], [], []
    for q in grp:
        use = np.unique(q['tris'])
        at = {int(v): len(pos) + k for k, v in enumerate(use)}
        pos += [tuple(float(x) for x in q['pos'][v]) for v in use]
        nrm += [tuple(float(x) for x in q['nrm'][v]) for v in use]
        uv += [(float(q['uv'][v][0]), float(q['uv'][v][1]) * v_top) for v in use]
        tris += [tuple(at[int(v)] for v in t) for t in q['tris']]
    if not tris or len(pos) > 0xFFFF:
        return None
    tail = tuple(mesh.uvs[0][2:]) if mesh.uvs and len(mesh.uvs[0]) > 2 else ()
    prim = mesh.strips[0][0]
    mesh.verts = [p_ + n_ + (0xFFFFFFFF,) for p_, n_ in zip(pos, nrm)]
    mesh.weights = [[(mesh.weights[0][0][0], 1.0)] * len(pos)]
    mesh.uvs = [u_ + tail for u_ in uv]
    mesh.strips = [(prim, kw.stripify(tris))]
    sp = kw.sphere(pos)
    raw_ = bytearray(mesh.raw)
    st_.pack_into('>4f', raw_, 0xA4, *sp)
    mesh.raw = bytes(raw_)
    model.meshes = [mesh]
    model.nodes[0]['sphere'] = sp
    back = jboy.read(jboy.write(model))
    if len(back.meshes[0].verts) != len(pos):
        return None
    return model


def seats_off(text):
    """a seat table (21100 / 21101 / 21150: rows in its first { }, then people groups "[n] count" with a person a
    line) with every placed person left out, as the Mod Maker's crowd parts do it: the person's line becomes
    "; off <token>", the group's count 0. The people's MODELS stay - the far crowd is drawn with the same ones
    (first --crowd game kit, 28 Dec: the models emptied, 6,592 seats made by the game and nobody drawn)."""
    import re
    out, block, done = [], False, False
    for ln in text.split(b'\n'):
        end = b'\r' if ln.endswith(b'\r') else b''
        tl = ln.strip()
        if not done:
            if not block and tl.startswith(b'{'):
                block = True
            elif block and tl.startswith(b'}'):
                done = True
            out.append(ln)
            continue
        if tl.startswith(b'['):
            ln = re.sub(rb'^(\s*\[[^\]]*\]\s*)\d+', rb'\g<1>0', ln)
        elif tl and tl[:1] not in (b';', b'{', b'}'):
            tok = re.split(rb'[ \t;]', tl, 1)[0]
            if re.match(rb'^[A-Za-z_]+\d', tok):
                ln = b'; off ' + tok + end
        out.append(ln)
    return b'\n'.join(out)


PLACED_ROWS = 'ABCDEFGHIJKabcdefghijkMNOPpqrsVWXY'   # (the row letters stock RAW's seat tables use: 34)
PLACED_SEATS, PLACED_PITCH = 19, 9.0             # (stock: at most 19 places a row, 9 to 10 units from one to the next)
PLACED_BOX = (140.0, 190.0)                      # (|x|, |z| of stock's placed rows, units)


def placed_rows(lines, clear=()):
    """The LIT people at the ring. 2011 has two crowds: the far crowd (seating areas, 9.19), lit little in an
    entrance, and the placed people of the seat tables 21100 / 21101 / 21150 - stock RAW's stand at its barricade
    and are lit as the men are. With them switched off this arena's people at the barricade were nearly black in
    every entrance (m25, m31). A seat table's first { } lists rows, "L (x, z, dx, dz); n": n places from (x, z),
    one every (dx, dz), in units; the groups after it name a person by row letter and place, "C00(b03)".
    Chosen here: 2K24's chair rows on the floor nearest the ring, as many as stock has row letters.
    -> (rows [(letter, x, z, dx, dz, n)], the indices of the lines they take, a note)"""
    cand = []
    for k, (a, b, look) in enumerate(lines):
        a, b = np.float64(a) * 0.1, np.float64(b) * 0.1          # (cm -> units, 2011 axes)
        if abs(a[1]) > 3.0 or abs(b[1]) > 3.0:
            continue
        mid = (a + b) / 2
        if abs(mid[0]) > PLACED_BOX[0] or abs(mid[2]) > PLACED_BOX[1]:
            continue
        if any(x0 < mid[0] < x1 and z0 < mid[2] < z1 for x0, z0, x1, z1 in clear):
            continue
        ln = float(np.hypot(b[0] - a[0], b[2] - a[2]))
        if ln < 2 * PLACED_PITCH:
            continue
        cand.append((float(np.hypot(mid[0], mid[2])), k, a, b, ln))
    cand.sort(key=lambda c: c[0])
    rows, took = [], []
    for letter, (_d, k, a, b, ln) in zip(PLACED_ROWS, cand):
        n = min(PLACED_SEATS, int(ln // PLACED_PITCH) + 1)
        d = (b - a) / ln * PLACED_PITCH
        off = (ln - (n - 1) * PLACED_PITCH) / 2 / PLACED_PITCH    # (centred on the row)
        rows.append((letter, float(a[0] + d[0] * off), float(a[2] + d[2] * off), float(d[0]), float(d[2]), n))
        took.append(k)
    note = ('placed people: %d of 2K24\'s floor rows nearest the ring as the seat tables\' rows (%d places), from %.0f to %.0f units out'
            % (len(rows), sum(r[5] for r in rows), cand[0][0], cand[len(rows) - 1][0])) if rows else 'placed people: no floor rows near the ring'
    return rows, took, note


def seats_placed(text, rows):
    """a seat table with this arena's rows in its first { } and its people dealt onto them in the table's own
    order: every person keeps the group and body (bNN) the table gives, only the place is new; people for whom
    no place is left are switched off as seats_off does it"""
    import re
    import random
    places = [(r[0], k) for r in rows for k in range(r[5])]
    random.Random(2024).shuffle(places)
    out, block, done, cnt_at, n_in, n_on = [], False, False, None, 0, 0
    for ln in text.split(b'\n'):
        end = b'\r' if ln.endswith(b'\r') else b''
        tl = ln.strip()
        if not done:
            if not block and tl.startswith(b'{'):
                block = True
                out.append(ln)
                for L_, x, z, dx, dz, n in rows:
                    out.append(('%s (%.1f, %.1f, %.2f, %.2f); %d' % (L_, x, z, dx, dz, n)).encode('ascii') + end)
            elif block and tl.startswith(b'}'):
                done = True
                out.append(ln)
            elif not block:
                out.append(ln)
            continue
        if tl.startswith(b'['):
            if cnt_at is not None:
                out[cnt_at] = re.sub(rb'^(\s*\[[^\]]*\]\s*)\d+', lambda m_: m_.group(1) + str(n_in).encode(), out[cnt_at])
            cnt_at, n_in = len(out), 0
        elif tl and tl[:1] not in (b';', b'{', b'}'):
            m = re.match(rb'^(\s*)([A-Za-z]\d\d)(.*)$', ln.rstrip(b'\r'))
            if m:
                if places:
                    L_, k = places.pop()
                    ln = m.group(1) + ('%s%02d' % (L_, k)).encode('ascii') + m.group(3) + end
                    n_in += 1
                    n_on += 1
                else:
                    ln = b'; off ' + m.group(2) + end
        out.append(ln)
    if cnt_at is not None:
        out[cnt_at] = re.sub(rb'^(\s*\[[^\]]*\]\s*)\d+', lambda m_: m_.group(1) + str(n_in).encode(), out[cnt_at])
    return b'\n'.join(out), n_on


def far_pack(pack, txt, placed=None):
    """a crowd pack (0x4E20 / 0x4E2A) with this arena's own seating areas"""
    import arena_port as ap
    import ps2_arena as pa
    import svrfmt
    subs = dict(svrfmt.pach_read(pa.unp(pack)))
    for i in (21100, 21101, 21150):
        if i in subs:
            subs[i] = seats_placed(pa.unp(subs[i]), placed)[0] if placed else seats_off(pa.unp(subs[i]))
    for i in (21201, 21203):
        subs[i] = txt[0].encode('ascii')
    for i in (21202, 21204):
        subs[i] = txt[1].encode('ascii')
    return ap.bpe(svrfmt.pach_write(sorted(subs.items())))


PERSON_HEIGHT = 178.0      # cm: a standing person of the crowd picture
PEOPLE = ('man_00/m_00', 'female_01/f_01', 'man_02/m_02', 'female_00/f_00', 'man_04/m_04', 'child_01/c_01',
          'man_01/m_01', 'female_03/f_03', 'man_03/m_03', 'female_02/f_02', 'man_05/m_05', 'man_06/m_06',
          'child_00/c_00', 'child_02/c_02')
PEOPLE_MAX = 8
# (2K24 colours its crowd's clothes at run time, from tables; the pictures are white. Tool colours: shirt, legs)
CLOTHES = (((170, 30, 30), (40, 60, 110)), ((30, 30, 34), (60, 60, 64)), ((40, 70, 150), (30, 30, 34)),
           ((200, 200, 200), (50, 70, 120)), ((40, 110, 60), (90, 80, 60)), ((220, 170, 40), (40, 60, 110)),
           ((110, 40, 130), (30, 30, 34)), ((90, 90, 95), (45, 65, 115)))
PERSON_TILE = (128, 512)     # a person: 60 cm wide, 2 m high (eight side by side: 1024 x 512)


def cloth_colours(tex, P, U, idx, waist, ankle, colours):
    """a crowd body's picture with its cloth coloured: 2K24 colours the crowd's clothes at run time from tables and
    the pictures are white. Cloth = a white or grey texel (skin, hair and prints have colour of their own); which
    cloth it is comes from where on the body the texel lies: the body's triangles are drawn into the picture's own
    space with their kind, so the shirt is the whole shirt - shoulders, sleeves and hem - and the legs the trousers. Nothing is coloured that the body does not cover."""
    th, tw = tex.shape[:2]
    code = np.zeros((th, tw, 3), np.float32)
    cover = np.zeros((th, tw), np.uint8)
    zb = np.full((th, tw), np.inf)
    ramp = np.zeros((256, 1, 4), np.uint8)
    ramp[:, 0, 0] = np.arange(256)
    ramp[:, 0, 3] = 255
    lo, hi = float(P[:, 1].min()), float(P[:, 1].max())
    # (some audience models' pelvis bone is not where the body's is: then the belt at two fifths down the body,
    # the ankle 10 cm over the floor)
    if not (lo + 0.3 * (hi - lo) < waist < lo + 0.55 * (hi - lo)):
        waist = lo + 0.41 * (hi - lo)
    if not (hi - 25.0 < ankle < hi - 3.0):
        ankle = hi - 10.0
    # which cloth a triangle is: by the piece of the body's surface it belongs to (pieces = triangles joined through
    # shared vertices: a shirt worn over the trousers is one piece down to its hem), a piece that is all of the body
    # by each vertex's own height. Codes in the ramp: 10 shirt, 120 legs, 250 neither (shoes, feet).
    T = np.asarray(idx, np.int64).reshape(-1, 3)
    parent = np.arange(len(P))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a
    for a, b, c_ in T:
        ra, rb, rc = find(a), find(b), find(c_)
        parent[rb] = ra
        parent[rc] = ra
    root = np.array([find(v) for v in range(len(P))])
    by_h = np.where(P[:, 1] < waist, 10.0, np.where(P[:, 1] < ankle, 120.0, 250.0))
    cls = by_h.copy()
    used = np.unique(T)
    for r in np.unique(root[used]):
        vs = used[root[used] == r]
        y0, y1 = float(P[vs, 1].min()), float(P[vs, 1].max())
        if y1 - y0 > 0.6 * (hi - lo):
            continue                       # (one skin from neck to foot: by height)
        mid = float(np.median(P[vs, 1]))
        cls[vs] = 10.0 if mid < waist else 120.0 if mid < ankle else 250.0
    hn = (cls / 256.0).clip(0, 0.999)
    S = np.stack([U[:, 0] * tw, U[:, 1] * th], 1)
    for a_ in range(0, len(idx) - 2, 3):
        tri = idx[a_:a_ + 3]
        _fill(code, cover, zb, S[tri], np.zeros(3), np.stack([np.full(3, 0.5), hn[tri]], 1), ramp)
    h = code[..., 0]
    for _ in range(4):                 # (the islands' borders: a texel just outside takes its neighbour's kind)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            nb, nc = np.roll(h, (dy, dx), (0, 1)), np.roll(cover, (dy, dx), (0, 1))
            take = (cover == 0) & (nc > 0)
            h[take], cover[take] = nb[take], 255
    rgb = tex[..., :3].astype(np.float32)
    mx, mn = rgb.max(2), rgb.min(2)
    cloth = (cover > 0) & (mx - mn < 0.12 * np.maximum(mx, 1)) & (mx > 70)
    out = tex.copy()
    for colour, sel in ((colours[0], h < 65), (colours[1], (h >= 65) & (h < 185))):
        k = cloth & sel
        out[k, :3] = ((mx[k] / 255.0)[:, None] * np.float32(colour)).astype(np.uint8)
    return out


def crowd_bake(G):
    """2K24's audience people -> (RGBA picture: PEOPLE side by side, arms lowered, their front views in the upper
    half and their backs in the lower; how many). The backs are for the side of the arena the camera stands on: seen
    from behind, the one flat picture showed the people's faces turned away from the match (first game run, 28 Dec).
    A still stand-in: 2011 seats its own moving crowd from a seat list in the game, the same in every arena."""
    from PIL import Image
    W, H = PERSON_TILE
    out = np.zeros((2 * H, W * PEOPLE_MAX, 4), np.uint8)
    done = 0
    for name in PEOPLE:
        if done == PEOPLE_MAX:
            break
        mdl = 'audience/%s.mdl' % name
        if not G.has(mdl):
            continue
        c = k24_char.read(G.get(mdl))
        maps = k24_char.mtls_maps(G.get(mdl[:-4] + '.mtls')) if G.has(mdl[:-4] + '.mtls') else {}
        folder = mdl.rsplit('/', 1)[0]
        texs = {t.rsplit('/', 1)[1][:-4]: t for t in G.under(folder) if t.endswith('.tex')}
        bones = c['bones']
        arm = {}                    # bone -> (shoulder joint, +1 / -1): the arm's bones, to lower it
        for i, bn in enumerate(bones):
            j, top = i, None
            while j >= 0:
                if 'UpperArm' in bones[j]['name']:
                    top = j
                j = bones[j]['parent']
            if top is not None:
                arm[i] = (np.float64(bones[top]['world']), 1.0 if bones[top]['world'][0] > 0 else -1.0)
        ms = [m for m in c['meshes'] if m['name'].startswith('L0_') and (m['name'].endswith('_b0') or m['name'].endswith('_h0'))]
        if not ms:
            continue
        by = {bn['name']: bn['world'] for bn in bones}
        waist = float(by['Bip Pelvis'][1]) - 4.0 if 'Bip Pelvis' in by else -100.0     # (cm, up = -Y: the belt line)
        ankle = float(by['Bip L Foot'][1]) - 3.0 if 'Bip L Foot' in by else -12.0      # (below it: the shoes, left as they are)
        if any(texs.get(((maps.get(mat.split(':')[0]) or {}).get('colorMap') or '').lower()) is None
               for m in ms for mat, _f, _c in m['parts']):
            continue
        rgb = np.zeros((H, W, 3), np.float32)
        al = np.zeros((H, W), np.uint8)
        zbuf = np.full((H, W), np.inf)
        rgb2 = np.zeros((H, W, 3), np.float32)      # (the back: the same picture space, the far side drawn - it is
        al2 = np.zeros((H, W), np.uint8)            # looked at from behind through the same flat piece)
        zbuf2 = np.full((H, W), np.inf)
        posed_ = []
        for m in ms:
            P = np.asarray(m['pos'], np.float64).copy()
            per = m.get('per') or 0
            if per and arm:
                ids = np.asarray(m['bones'], np.int64).reshape(-1, per)
                wt = np.frombuffer(m['weights'], np.uint8).reshape(-1, per) / 255.0
                for side in (1.0, -1.0):
                    w = np.zeros(len(P))
                    joint = None
                    for i, (jt, sd) in arm.items():
                        if sd == side:
                            w += (wt * (ids == i)).sum(1)
                            joint = jt
                    if joint is None:
                        continue
                    # (where the arm really is, from its own vertices: some audience models' bones are not where
                    # the body is, and their arms stayed out and were cut off at the tile's sides. The shoulder =
                    # the arm's vertices nearest the body, the hand = those farthest from it; the arm is turned
                    # to hang 5 degrees off straight down. up = -Y)
                    A_ = P[w > 0.5]
                    if len(A_) >= 20:
                        near = A_[np.argsort(np.abs(A_[:, 0]))[:max(4, len(A_) // 20)]]
                        joint = np.array([np.median(near[:, 0]), near[:, 1].min(), np.median(near[:, 2])])
                        far = A_[np.argsort(-np.linalg.norm(A_ - joint, axis=1))[:max(4, len(A_) // 20)]].mean(0)
                        out_ = np.degrees(np.arctan2(abs(far[0] - joint[0]), max(far[1] - joint[1], 1e-6)))
                    else:
                        out_ = 45.0
                    a = np.radians(max(out_ - 5.0, 0.0)) * side
                    d = P - joint
                    rx = d[:, 0] * np.cos(a) - d[:, 1] * np.sin(a)
                    ry = d[:, 0] * np.sin(a) + d[:, 1] * np.cos(a)
                    R = np.stack([rx, ry, d[:, 2]], 1) + joint
                    P += (R - P) * w.clip(0, 1)[:, None]
            posed_.append(P)
        # (the whole person inside the tile's width, arms included: a wide one is made a little smaller, feet on the floor)
        wide = max(float(np.abs(P_[:, 0]).max()) for P_ in posed_) * 2.0
        fit = min(1.0, 57.0 / max(wide, 1e-6))
        for m, P in zip(ms, posed_):
            U = np.asarray(m['uv'], np.float64)
            idx = np.asarray(m['indices'], np.int64)
            # (half of the fit in the height: a wide man comes out a little smaller and a little slimmer, not a child)
            S = np.stack([(P[:, 0] * fit / 60.0 + 0.5) * W, ((P[:, 1] * (1.0 + fit) / 2.0) + 200.0) / 200.0 * H], 1)
            dep = P[:, 2]             # (the face looks to -Z: measured on the head's meshes)
            for mat, first, cnt in m['parts']:
                cm = (maps.get(mat.split(':')[0]) or {}).get('colorMap')
                t = texs.get(cm.lower()) if cm else None
                tex = np.array(Image.open(io.BytesIO(G.get(t))).convert('RGBA').resize((512, 512))) if t else None
                if tex is not None:
                    tex[..., 3] = 255
                    if m['name'].endswith('_b0'):
                        tex = cloth_colours(tex, np.asarray(m['pos'], np.float64), U, idx[first:first + cnt - cnt % 3],
                                            waist, ankle, CLOTHES[done % len(CLOTHES)])
                for a_ in range(first, first + cnt - cnt % 3, 3):
                    tri = idx[a_:a_ + 3]
                    _fill(rgb, al, zbuf, S[tri], dep[tri], U[tri], tex)
                    _fill(rgb2, al2, zbuf2, S[tri], -dep[tri], U[tri], tex)
        out[:H, done * W:(done + 1) * W, :3] = rgb.astype(np.uint8)
        out[:H, done * W:(done + 1) * W, 3] = al
        out[H:, done * W:(done + 1) * W, :3] = rgb2.astype(np.uint8)
        out[H:, done * W:(done + 1) * W, 3] = al2
        done += 1
    if not done:
        raise Bad('2K24 audience models not found')
    out = out[:, :done * W]
    solid = out[..., 3] > 0
    out[~solid, :3] = out[solid][:, :3].mean(0).astype(np.uint8)
    return out, done


def seats(G, number, crowd=False, clear=()):
    """-> (pieces, notes): the stadium's chairs as flat rows (and, with `crowd`, still people along them).
    clear: boxes (x0, z0, x1, z1) in 2011 units where no chair and nobody stands (2011's announce desk)"""
    pieces, notes, lines = [], [], []
    cimg, people = crowd_bake(G) if crowd else (None, 0)
    for mdl, lay in seat_layouts(G, number):
        try:
            img, dm = chair_bake(G, mdl)
            M = read_inst(G.get(lay))
        except (Bad, k24_char.Bad) as ex:
            notes.append('seats: %s not built (%s)' % (lay.rsplit('/', 1)[1], ex))
            continue
        for x0, z0, x1, z1 in clear:
            t_ = M[:, :, 3] * SCALE
            out_ = ~((t_[:, 0] > x0) & (t_[:, 0] < x1) & (t_[:, 2] > z0) & (t_[:, 2] < z1))
            if not out_.all():
                notes.append("seats: %d chairs of %s left out, where 2011's announce desk stands"
                             % (int((~out_).sum()), lay.rsplit('/', 1)[1]))
                M = M[out_]
        if not len(M):
            continue
        p, rows, cp = seat_rows(M, dm, people)
        lines += p.pop('lines')
        p.update(mesh='seats', material='seats', technique='seats', model=lay, tex='seats:' + mdl, map=None,
                 glow=False, see=False, image=img)
        pieces.append(p)
        notes.append('seats: %s, %d chairs (%s) as %d flat rows, %d vertices'
                     % (lay.rsplit('/', 1)[1], len(M), mdl.rsplit('/', 1)[1], rows, len(p['pos'])))
        if cp:
            cp.update(mesh='crowd', material='crowd', technique='seats', model=lay, tex='crowd:flat', map=None,
                      glow=False, see=False, image=cimg)
            pieces.append(cp)
            notes.append('crowd: still people along %s, %d vertices' % (lay.rsplit('/', 1)[1], len(cp['pos'])))
    return pieces, notes, lines


def cut(piece, limit=MODEL_VERTS):
    """a piece of more than `limit` vertices -> several"""
    if len(piece['pos']) <= limit:
        return [piece]
    out, t = [], piece['tris']
    step = max(1, limit // 3)
    # (triangles in their file order: neighbours stay together)
    for a in range(0, len(t), step):
        tt = t[a:a + step]
        use, inv = np.unique(tt, return_inverse=True)
        q = dict(piece)
        q.update(pos=piece['pos'][use], nrm=piece['nrm'][use], uv=piece['uv'][use],
                 tris=np.asarray(inv).reshape(-1, 3))
        if 'vcol' in piece:
            q['vcol'] = piece['vcol'][use]
        out.append(q)
    return out


def info(game, number):
    G = Game(game)
    pieces, notes = read_arena(G, number)
    for n in notes:
        print(n)
    for mdl in dict.fromkeys(p['model'] for p in pieces):
        P = np.concatenate([p['pos'] for p in pieces if p['model'] == mdl])
        print('%s in 2011 units (10 cm): x %.0f..%.0f, height %.0f..%.0f, z %.0f..%.0f'
              % (mdl.rsplit('/', 1)[1], P[:, 0].min(), P[:, 0].max(), -P[:, 1].max(), -P[:, 1].min(), P[:, 2].min(), P[:, 2].max()))
        by = {}
        for p in pieces:
            if p['model'] != mdl:
                continue
            b = by.setdefault(p['material'], [0, 0, p['technique'], p['map'], p['tex']])
            b[0] += len(p['pos'])
            b[1] += len(p['tris'])
        for k, (v, t, tech, cm, tex) in sorted(by.items(), key=lambda kv: -kv[1][0]):
            print('  %-28s %6d vertices %6d triangles  %-16s %s%s' % (k, v, t, tech, cm, '' if tex or not cm else '  (texture not found)'))
    print('all: %d vertices, %d triangles' % (sum(len(p['pos']) for p in pieces), sum(len(p['tris']) for p in pieces)))
    return pieces


VIEWS = {'': ((90, -70, -230), (0, -45, 300)),           # behind the ring, 7 m up, looking at the stage
         '_seats': ((-60, -40, 120), (300, -90, -160)),   # from the ramp side, looking at the floor chairs and the stands
         '_floor': ((40, -55, -70), (-20, 0, -260)),      # from over the ring, the floor chairs behind it
         '_ring': ((110, -120, -150), (-40, -10, 60)),    # from above a ring corner, across the ring to the stands
         '_crowd': ((45, -20, -150), (0, -12, -240))}     # close to the floor chairs


def picture(path, pieces, images, tone=1.0, size=(1280, 720), view=''):
    """a textured tool picture (not the game's: no lights of the game, one flat brightness)"""
    from PIL import Image
    W, H = size[0] * 2, size[1] * 2
    eye, tgt = (np.float64(v) for v in VIEWS[view])
    f = tgt - eye
    f /= np.linalg.norm(f)
    r = np.cross(f, np.float64([0, -1, 0]))
    r /= np.linalg.norm(r)
    u = np.cross(r, f)
    fl = 0.9 * W
    rgb = np.zeros((H, W, 3), np.float32)
    rgb[:] = (10, 10, 14)
    zbuf = np.full((H, W), np.inf)
    for p in pieces:
        if p['technique'] == MOVIE:
            tex = np.zeros((4, 4, 4), np.uint8)
            tex[:] = (40, 70, 160, 255)
        else:
            tex = images.get(p['tex'])
        holes = bool(p.get('holes', True))     # (as the game: only a model flagged c or s has holes)
        Q = p['pos'].astype(np.float64) - eye
        x, y, z = Q @ r, Q @ u, Q @ f
        T = p['tris']
        cross = T[(z[T] > 1.0).any(1) & ~(z[T] > 1.0).all(1)]
        if len(cross) and len(cross) < 4000:          # (the arena floor: two triangles of 80 m)
            V = np.stack([x, y, z], 1)
            Uv = p['uv'].astype(np.float64)
            for tri in cross:
                poly = []
                for a_ in range(3):
                    i0, i1 = tri[a_], tri[(a_ + 1) % 3]
                    if z[i0] > 1.0:
                        poly.append((V[i0], Uv[i0]))
                    if (z[i0] > 1.0) != (z[i1] > 1.0):
                        tt = (1.0 - z[i0]) / (z[i1] - z[i0])
                        poly.append((V[i0] + (V[i1] - V[i0]) * tt, Uv[i0] + (Uv[i1] - Uv[i0]) * tt))
                for a_ in range(1, len(poly) - 1):
                    q3 = np.array([poly[0][0], poly[a_][0], poly[a_ + 1][0]])
                    uv3 = np.array([poly[0][1], poly[a_][1], poly[a_ + 1][1]])
                    S3 = np.stack([W / 2 + fl * q3[:, 0] / q3[:, 2], H / 2 - fl * q3[:, 1] / q3[:, 2]], 1)
                    sh = (1.0 if (p.get('glow') or p['technique'] == MOVIE) else tone) * 0.9
                    _fill(rgb, None, zbuf, S3, q3[:, 2], uv3, tex, shade=sh, iz=1.0 / q3[:, 2], holes=holes)
        T = T[(z[T] > 1.0).all(1)]
        if not len(T):
            continue
        zs = np.maximum(z, 1e-3)
        S = np.stack([W / 2 + fl * x / zs, H / 2 - fl * y / zs], 1)
        St = S[T]
        lo, hi = St.min(1), St.max(1)
        T = T[(hi[:, 0] >= 0) & (lo[:, 0] < W) & (hi[:, 1] >= 0) & (lo[:, 1] < H)]
        A, B, D = (p['pos'][T[:, i]].astype(np.float64) for i in range(3))
        nn = np.cross(B - A, D - A)
        ln = np.linalg.norm(nn, axis=1)
        ln[ln == 0] = 1
        shade = (1.0 if (p.get('glow') or p['technique'] == MOVIE) else tone) * (0.55 + 0.45 * np.abs((nn / ln[:, None]) @ np.float64([0.3, -0.8, -0.5]))) / 0.8
        iz = 1.0 / zs
        for i in range(len(T)):
            tri = T[i]
            _fill(rgb, None, zbuf, S[tri], z[tri], p['uv'][tri].astype(np.float64), tex, shade=shade[i], iz=iz[tri], holes=holes)
    img = Image.fromarray(rgb.clip(0, 255).astype(np.uint8)).resize(size, Image.LANCZOS)
    img.save(path)


def build(game, number, game11, out, host=1, max_texture=512, tone=1.0, picture_path=None, whole=True, budget=BUDGET, crowd=None, own_collision=True, with_seats=None, far_areas_max=FAR_AREAS, placed=False, own_stage=False):
    from PIL import Image
    import arena_port as ap
    import ps2_arena as pa
    import hctp2jboy
    import hctp_fake56 as hf
    import jboy
    import svrfmt
    import svr08_stage as s8

    G = Game(game)
    pieces, notes = read_arena(G, number, whole)
    # (where 2011 puts its announce desk: by the host's commentary chairs, model ji_chair - a desk's room around them)
    clear = []
    try:
        _hb, _gb, _tb = svrfmt.epac_read(open(ap.find_host(game11, host), 'rb').read())
        for _i, _x in svrfmt.pach_read(_gb[0][1][0][1]):
            _r = pa.unp(_x)
            if _i < 900 and _r[:4] == b'JBOY':
                _j = jboy.read(_r)
                if _j.name.lower().startswith('ji_chair') and _j.meshes:
                    _v = np.array([v[:3] for s_ in _j.meshes for v in s_.verts])
                    clear.append((float(_v[:, 0].min()) - 22.0, float(_v[:, 2].min()) - 18.0,
                                  float(_v[:, 0].max()) + 22.0, float(_v[:, 2].max()) + 22.0))
    except Exception:  # noqa: BLE001  (no such model: nothing kept clear)
        clear = []
    rows, snotes, feet = (seats(G, number, crowd == 'flat', clear) if (whole if with_seats is None else with_seats)
                          else ([], [], []))
    # (a movie screen that lies flat is a lit floor - RAW's ramp is one, 2K24 plays a film on it. On 2011's tron
    # picture it was pure white through a whole match, and a camera over the ramp gave an all-white screen: first
    # runs, 28 Dec. So a flat screen is a floor panel switched off: its own picture, dark. Standing screens stay on
    # the tron's video.)
    led, more = 0, []
    for p in pieces:
        if p['technique'] != MOVIE or not len(p['tris']):
            continue
        # (by the triangle: one material can hold the ramp's floor and standing screens)
        A_, B_, C_ = (p['pos'][p['tris'][:, i]].astype(np.float64) for i in range(3))
        fn = np.cross(B_ - A_, C_ - A_)
        flat = np.abs(fn[:, 1]) > 0.8 * np.maximum(np.linalg.norm(fn, axis=1), 1e-12)
        if not flat.any():
            continue
        led += 1
        if flat.all():
            p['technique'], p['glow'], p['dark'] = 'floor screen', False, 0.22
            continue
        q = dict(p)
        q.update(tris=p['tris'][flat], technique='floor screen', glow=False, dark=0.22)
        p['tris'] = p['tris'][~flat]
        more.append(q)
    pieces += more
    if led:
        notes.append('floor screens: %d flat movie screens (the ramp) drawn as dark floor panels, not on the tron video' % led)
    rec, cnote = collision(G, number) if own_collision else (None, "collision: the host's")
    # (the host's own collision, read here: the host arena is opened further down)
    host996 = None
    try:
        _hb2, _gb2, _tb2 = svrfmt.epac_read(open(ap.find_host(game11, host), 'rb').read())
        host996 = dict(svrfmt.pach_read(_gb2[0][1][0][1])).get(996)
    except Exception:  # noqa: BLE001  (no host floor to go by: the ramp stays as 2K24 has it)
        host996 = None
    if rec and host996:
        import svr08_stage as s8r
        mine_, host_ = floor_profile(rec), floor_profile(s8r.hmd_read(pa.unp(host996)))
        line_ = stage_line(mine_) if own_stage else None
        if own_stage and not line_:
            notes.append("--own-stage: this arena's ramp does not fit the manifest line (height 1 to 40, ramp inside "
                         "z 65 to 300, 10 long or more): brought to the host's heights instead")
        if line_:
            # (the game goes by the manifest line from 2.3.0 on - port/docs/SVRMOD_FORMAT.md, stage= - so the stage
            # keeps 2K24's own height and nothing is stretched; in the match people stand on the collision, which
            # already has this height)
            notes.append("ramp and stage: left at 2K24's own heights (--own-stage; by the collision %s); the "
                         "manifest's stage= line tells the game" % line_)
        elif mine_[1].min() < -0.5 and host_[1].min() < -0.5:
            bends = kinks(host_)      # (where the host's ramp begins and ends: surfaces across get corners there)
            for p in pieces + rows:
                if len(p['pos']):
                    if float(np.abs(p['pos'][:, 0]).min()) < RAMP_FADE:
                        for z_ in bends:
                            cut_piece_z(p, z_)
                    p['pos'] = p['pos'].copy()
                    p['pos'][:, 1] += ramp_shift(p['pos'].astype(np.float64), mine_, host_).astype(p['pos'].dtype)
            moved, new = 0, []
            for r in rec:
                c0 = np.array(s8r.tri_corners(r))
                if np.abs(ramp_shift(c0, mine_, host_)).max() < 1e-4 and not any(
                        c0[:, 2].min() < z_ < c0[:, 2].max() and np.abs(c0[:, 0]).min() < RAMP_FADE for z_ in bends):
                    new.append(r)
                    continue
                parts = [c0]
                for z_ in bends:
                    parts = [t_ for c_ in parts for t_ in cut_tri_z(c_, z_)]
                for c in parts:
                    c = c.copy()
                    c[:, 1] += ramp_shift(c, mine_, host_)
                    q = tri_record(c, r)
                    if q is not None:
                        new.append(q)
                moved += 1
            rec = new
            notes.append("ramp and stage: brought to the host's heights (this arena's stage %.1f up, the host's %.1f; "
                         "the ramp's top from z %.0f to z %.0f) - %d collision surfaces moved with them"
                         % (-mine_[1].min(), -host_[1].min(), mine_[0][np.argmax(mine_[1] < mine_[1].min() + 0.3)],
                            host_[0][np.argmax(host_[1] < host_[1].min() + 0.3)], moved))
    # (the seat rows are as lean as they get: the rest is thinned to what they leave)
    pieces, note = thin(pieces, None if not budget else budget - sum(len(p['pos']) for p in rows))
    if note:
        notes.append(note)
    pieces += rows
    notes += snotes

    # the host arena, as ps2_arena opens it
    hostp = ap.find_host(game11, host)
    hb, gb, tb = svrfmt.epac_read(open(hostp, 'rb').read())
    hst = {i: x for i, x in svrfmt.pach_read(gb[0][1][0][1])}
    hd = {i: pa.unp(x) for i, x in hst.items()}
    _, _, _, _, e78 = s8.stage(ap.find_host(game11, 78))
    tmpl = hctp2jboy.template({i: s8.unpack(b) for i, b in e78})

    # textures: 2K24's colour maps, cut to max_texture, under short names of their own
    host_tex = ap.textures(hd[0x190])
    taken = {n.lower() for n, _ in host_tex}
    tex_name, add_tex, images, kinds = {}, [], {}, {}
    see_tex = {p['tex'] for p in pieces if p.get('see')}
    for p in pieces:
        t = p['tex']
        if p['technique'] == MOVIE or t is None or t in tex_name:
            continue
        im = Image.fromarray(p['image']) if 'image' in p else Image.open(io.BytesIO(G.get(t))).convert('RGBA')
        own = 'image' in p        # (a picture this tool made - chairs, the crowd: at its own size, a clean cut-out)
        if max(im.size) > max_texture and not own:
            f = max_texture / max(im.size)
            size = (max(4, int(im.size[0] * f) // 4 * 4), max(4, int(im.size[1] * f) // 4 * 4))
            im = Image.merge('RGBA', im.convert('RGB').resize(size, Image.LANCZOS).split() +
                             (im.getchannel('A').resize(size, Image.LANCZOS),))
        a = np.array(im)
        kind = hf.alpha_kind(a)
        if own:
            a[..., 3] = np.where(a[..., 3] >= 128, 255, 0)
            kind = 'cut'
        elif kind != 'cut' and t not in see_tex:   # (2K24's colour alpha is opacity only in its see-through materials)
            a[..., 3] = 255
            kind = 'opaque'
        k = 0
        while ('k24_%03d' % (len(add_tex) + k)).lower() in taken:
            k += 1
        nm = 'k24_%03d' % (len(add_tex) + k)
        taken.add(nm.lower())
        tex_name[t], kinds[t] = nm, kind
        images[t] = a
        add_tex.append((nm, hf.dds(a, kind)))

    # models: pieces packed in their order, a model of MODEL_VERTS vertices at most
    # 2011 draws a model by its flags (0xC351), not by its pictures: without one it is opaque whatever the alpha,
    # "c" cuts it out, "s" blends it (the Mod Maker's 3D view follows the same rule: the first picture crowd came out
    # as filled rectangles, 27 Dec). So cut-out pictures (seat rows, the crowd, grilles) and see-through ones
    # (a see-through material on a picture with soft alpha) go into models of their own.
    # 2011 plays its films on arena MODELS 800-899, not on a picture's name: stock RAW has 803 / 806 / 808 with the
    # one texture "titantron_movie" (the entrance film) and 801 / 807 with "arena_movie" (the show's loop). The
    # first kits had the screens as meshes inside ordinary models: black in an entrance, dark in a match (m24
    # runs, 28 Dec). So the standing screens are models of their own at stock's ids: the big ones (a third of the
    # biggest's area and up) the entrance film, the small panels the loop.
    def area_(q):
        A_, B_, C_ = (q['pos'][q['tris'][:, i]].astype(np.float64) for i in range(3))
        return float(np.linalg.norm(np.cross(B_ - A_, C_ - A_), axis=1).sum()) / 2
    big_ = max([area_(q) for q in pieces if q['technique'] == MOVIE and len(q['tris'])] or [0.0])

    def soft(q):
        if q['technique'] == MOVIE:
            return 4 if q.get('film', 'tron') == 'tron' else 5
        k_ = kinds.get(q['tex'])
        if q.get('see') and k_ == 'blend':
            return 2
        if k_ == 'cut':
            return 1
        # (a floor the men walk on - flat, at the ground, near the ring: 2011's own ground, mat and ramp floor have
        # flag p, and without it no shadow fell on this floor in the first game run, 28 Dec)
        P_ = q['pos']
        if len(P_) and float(np.abs(P_[:, 1]).max()) < 3.0 and float(np.abs(q['nrm'][:, 1]).mean()) > 0.7:   # (ground, mat, the ramp's plate; not cables)
            return 3
        return 0
    # (which screens are the stage's: those standing at the far end of the ramp - the ramp is the floor screen.
    # By size alone the ribbon round the whole hall was "the biggest" and took the entrance film.)
    ramp_ = [p['pos'][np.unique(p['tris'])] for p in pieces if p['technique'] == 'floor screen' and len(p['tris'])]
    stage_ = None
    if ramp_:
        rp_ = np.concatenate(ramp_)
        stage_ = rp_[np.argmax(rp_[:, 0] ** 2 + rp_[:, 2] ** 2)][[0, 2]].astype(np.float64)
    for p in pieces:
        if p['technique'] == MOVIE and len(p['tris']):
            if stage_ is None:
                p['film'] = 'tron' if area_(p) >= big_ / 3 else 'loop'
            else:
                c_ = p['pos'][np.unique(p['tris'])].mean(0)
                p['film'] = 'tron' if float(np.hypot(c_[0] - stage_[0], c_[2] - stage_[1])) < STAGE_NEAR else 'loop'
    # (the rows of small lamps along the ramp are screen parts too: not the stage's film)
    big_tron = max([area_(q) for q in pieces if q.get('film') == 'tron'] or [0.0])
    for p in pieces:
        if p.get('film') == 'tron' and area_(p) < 0.05 * big_tron:
            p['film'] = 'loop'
    for p in pieces:
        if p.get('film') == 'tron':
            # (2K24 lays several films side by side on one picture, so a screen's own coordinates run far outside
            # 0..1 - the big screen's from -1.2 to 1.2 - and 2011's one film fell beside it: the big screen stayed
            # dark in the first run with film models, the small panels showed pieces. Each of the stage's screens
            # gets the whole film across its own width and height, the right way round for whoever stands before it.)
            use_ = np.unique(p['tris'])
            Q_ = p['pos'][use_].astype(np.float64)
            look_ = p['nrm'][use_].astype(np.float64).mean(0)        # (stored normals point away from the viewer)
            look_[1] = 0.0
            laid_ = False
            if np.linalg.norm(look_) > 0.2:
                look_ /= np.linalg.norm(look_)
                right_ = np.array([look_[2], 0.0, -look_[0]])        # (look x up, up = -y)
                right_ = np.cross(look_, np.array([0.0, -1.0, 0.0]))
                h_ = Q_ @ right_
                if np.ptp(h_) > 1e-6 and np.ptp(Q_[:, 1]) > 1e-6:
                    uv_ = p['uv'].copy()
                    uv_[use_, 0] = (h_ - h_.min()) / np.ptp(h_)
                    uv_[use_, 1] = (Q_[:, 1] - Q_[:, 1].min()) / np.ptp(Q_[:, 1])
                    p['uv'] = uv_
                    laid_ = True
            if not laid_:
                # (a screen part that faces no one way - the round lamps on the stage: it takes one point of the
                # film, its middle, and so glows in the film's colour)
                uv_ = p['uv'].copy()
                uv_[use_] = (0.5, 0.5)
                p['uv'] = uv_
        p['holes'] = soft(p) in (1, 2)
    parts = [q for p in pieces for q in cut(p)]
    groups, see_groups, cut_groups = [], set(), set()
    first_of = {}
    for want in (0, 1, 2, 3, 4, 5):
        first_of[want] = len(groups)
        cur, cur_v = [], 0
        for q in parts:
            if soft(q) != want:
                continue
            if cur and cur_v + len(q['pos']) > MODEL_VERTS:
                groups.append(cur)
                cur, cur_v = [], 0
            cur.append(q)
            cur_v += len(q['pos'])
        if cur:
            groups.append(cur)
    cut_groups = set(range(first_of[1], first_of[2]))
    see_groups = set(range(first_of[2], first_of[3]))
    floor_groups = set(range(first_of[3], first_of[4]))
    # (the screens' models: stock's own ids, as many as there are; what is left over joins the last of its kind)
    def fold(lo, hi, ids):
        g = list(range(lo, hi))
        if not g:
            return {}
        for extra in g[len(ids):]:
            groups[g[len(ids) - 1]] += groups[extra]
            groups[extra] = []
        return dict(zip(g, ids))
    screen_id = fold(first_of[4], first_of[5], TRON_IDS)
    screen_id.update(fold(first_of[5], len(groups), LOOP_IDS))
    if first_of[4] > MAX_MODELS:
        raise Bad('%d models: more than the %d ids there are' % (first_of[4], MAX_MODELS))
    col, bright = tuple(tone * v for v in NEAR_TONE) + (1.0,), (1.0, 1.0, 1.0, 1.0)
    hall, hall_n = tuple(tone * v for v in HALL_TONE) + (1.0,), 0
    floor_ids, floor_n = {screen_id.get(g_, g_) for g_ in floor_groups}, 0
    models, tron, glows, far_ = {}, 0, 0, {}
    for i, grp in enumerate(groups):
        if not grp:
            continue
        i = screen_id.get(i, i)
        M = _Model('k24_%d' % i)
        cuts = set()
        pv0_ = np.concatenate([q_['pos'] for q_ in grp])
        far_grp = i < 800 and float(np.median(np.hypot(pv0_[:, 0], pv0_[:, 2]))) > STAND_FROM
        hall_n += far_grp
        in_floor = i in floor_ids
        for q in grp:
            if q['technique'] == MOVIE:
                tn = TRON_TEX if q.get('film', 'tron') == 'tron' else LOOP_TEX
                tron += 1
            else:
                tn = tex_name.get(q['tex'])
                if kinds.get(q['tex']) in ('cut', 'blend') and not q.get('one_sided'):
                    cuts.add(tn)
            if tn is None:
                ti = len(M.textures) + 1000      # (no texture: slot -1 in hctp2jboy)
            else:
                if tn not in M.textures:
                    M.textures.append(tn)
                ti = M.textures.index(tn)
            uv = q['uv']
            vc = bright if q.get('glow') else hall if far_grp else col
            if in_floor and q.get('tex') in images and not q.get('glow'):
                # (a floor the men walk on: stock RAW's ground, mat and ramp pictures have a mean of 49 to 111 of
                # 255; 2K24's plate at the ramp's foot, 207, was a plain white patch in a match, m31, 29 Dec)
                mean_ = float(images[q['tex']][..., :3].mean())
                if mean_ > FLOOR_MAX:
                    f_ = tone * FLOOR_MAX / mean_
                    vc = (f_, f_, f_, 1.0)
                    floor_n += 1
            if q.get('dark'):
                vc = (tone * q['dark'], tone * q['dark'], tone * q['dark'], 1.0)
            glows += bool(q.get('glow'))
            vcs = q.get('vcol')
            if vcs is not None:        # (a colour a vertex: the crowd's rows, each its own shade)
                strips = [[(v, (float(uv[v][0]), float(uv[v][1]), 1.0),
                            (float(vcs[v][0]) * tone, float(vcs[v][1]) * tone, float(vcs[v][2]) * tone, 1.0)) for v in s]
                          for s in strips_of([tuple(int(x) for x in t) for t in q['tris']])]
            else:
                strips = None
            strips = strips or [[(v, (float(uv[v][0]), float(uv[v][1]), 1.0), vc) for v in s]
                      for s in strips_of([tuple(int(x) for x in t) for t in q['tris']])]
            M.meshes.append({'pos': q['pos'].astype(np.float64), 'nrm': q['nrm'].astype(np.float64),
                             'subs': [{'tex': ti, 'strips': strips}]})
        J = film_model(hd.get(i), grp) if i >= 800 else None
        if J is not None and i == TRON_IDS[0]:
            # (a superstar's film has the big screen's picture in its top rows and a strip for the stage below
            # them: for such a film the game draws 808, stock RAW's copy of 803 with the picture's top only, and
            # for a film that is one picture 803. A kit with 803 alone: the film ran - the log, 884 frames - and
            # the big screen stayed blank in every entrance, m25 and m31.)
            J8 = film_model(hd.get(TRON_TOP_ID), grp, TRON_TOP)
            if J8 is not None:
                models[TRON_TOP_ID] = J8
                notes.append("movie screens: the stage's screens also as model %d, with the top %.0f%% of the film (a superstar's film)" % (TRON_TOP_ID, 100 * TRON_TOP))
        if i >= 800 and J is None:
            notes.append('movie screens: the host has no film model %d of its own: built as an ordinary model' % i)
        J = J or hctp2jboy.convert(M, tmpl, name=M.name, double_sided=lambda t, c=cuts: t in c)
        if J:
            models[i] = J
            pv_ = np.concatenate([q_['pos'] for q_ in grp])
            far_[i] = float(np.median(np.hypot(pv_[:, 0], pv_[:, 2])))
    if tron:
        if floor_n:
            notes.append('floors: %d bright floor parts brought down to a mean of %d of 255, as stock RAW\'s floors' % (floor_n, FLOOR_MAX))
        if hall_n:
            notes.append('hall: %d far models (from %d units out) at %.2f %.2f %.2f of their colour, the near parts at %.2f %.2f %.2f: stock RAW\'s brightness and warm tilt' % ((hall_n, STAND_FROM) + HALL_TONE + NEAR_TONE))
        notes.append("movie screens: %d parts as 2011's film models (%s: the entrance film; %s: the show's loop; 2K24's "
                     "first UV set: a guess)" % (tron, ', '.join(str(screen_id[g]) for g in sorted(screen_id) if screen_id[g] in TRON_IDS and groups[g]) or 'none',
                                                 ', '.join(str(screen_id[g]) for g in sorted(screen_id) if screen_id[g] in LOOP_IDS and groups[g]) or 'none'))
    if glows:
        notes.append('glowing parts (ads, signs): %d, at full brightness' % glows)
    if floor_groups:
        notes.append('floors: %d models take shadows (flag p): %s'
                     % (len(floor_groups), ', '.join(sorted({q['material'] for g in floor_groups for q in groups[g]}))))
    if cut_groups:
        notes.append('cut-out parts: %d models drawn with holes (flag c): %s'
                     % (len(cut_groups), ', '.join(sorted({q['material'] for g in cut_groups for q in groups[g]}))))
    if see_groups:
        notes.append('see-through parts: %d models drawn translucent (flag s): %s'
                     % (len(see_groups), ', '.join(sorted({q['material'] for g in see_groups for q in groups[g]}))))

    # the host's entries: everything but its dressing models; its textures the kept models use
    ents, used_by_host = {}, {}
    for i, x in hst.items():
        if hd[i][:4] == b'JBOY':
            for t in jboy.read(hd[i]).textures:
                used_by_host.setdefault(t.lower(), set()).add(i)
            if i in pa.DRESSING:
                continue
        ents[i] = x
    keep_tex = [(n, d) for n, d in host_tex
                if used_by_host.get(n.lower()) is None or any(i not in pa.DRESSING for i in used_by_host[n.lower()])]
    for i, m in models.items():
        ents[i] = ap.bpe(jboy.write(m))
    big = max(len(jboy.write(m)) for m in models.values())

    lines = {i: fl for i, fl in pa.host_flag_lines(hd[50001]).items() if i not in pa.DRESSING}
    for i in models:
        if i >= 800:       # (stock's film models have no line of their own)
            continue
        # (stock RAW's stands, the models from about 330 units out, are lit by light set 108: the one that turns the
        # crowd's side of the hall red and purple in a match. Without a set a model is lit plainly: no colour on the
        # stands in a match, m24 runs, 28 Dec.)
        stand_ = ['l(%d)' % STAND_LIGHT] if far_.get(i, 0.0) > STAND_FROM and i not in floor_groups else []
        lines[i] = stand_ + ['s', 'n'] if i in see_groups else stand_ + ['c', 'n'] if i in cut_groups else stand_ + ['n'] if stand_ else \
            ['s', 'n'] if i in see_groups else ['c', 'n'] if i in cut_groups else ['p'] if i in floor_groups else ['n']
    ftxt = '\r\n'.join('%d %s' % (i, ' '.join(lines[i]) or 'n') for i in sorted(lines)) + '\r\n'
    ents[0xC351] = ap.bpe(ftxt.encode() + b'//' + b'-' * 120 + b'\r\n')
    note = cnote
    if rec:
        hmd, idx = s8.hmd_write(rec), s8.index_build(rec)
        for a_, b_ in ((995, 996), (997, 999)):
            if a_ in ents and b_ in ents:
                ents[a_], ents[b_] = ap.bpe(idx), ap.bpe(hmd)
    notes.append(note)
    if crowd is None:
        crowd = 'none' if whole else 'host'
    if crowd == 'flat':
        notes.append("crowd: still pictures of 2K24's people on the seat rows; the host's own people emptied. The "
                     "game's far crowd must be off for this arena (manifest crowd=0 and crowd.far=0)")
    if crowd == 'game':
        prow = None
        if placed:
            prow, took_, pnote = placed_rows(feet, clear)
            feet = [f_ for k_, f_ in enumerate(feet) if k_ not in set(took_)]
            notes.append(pnote)
        txt, note = far_areas(feet, clear, far_areas_max)
        notes.append(note)
    if crowd in ('none', 'flat'):
        # (the host's crowd stands where its own stands were)
        for i in (0x4E20, 0x4E2A):
            if i in ents:
                ents[i] = ap.empty_crowd(ents[i])
        if crowd == 'none':
            notes.append("no crowd (the host's stood where the host's own stands were)")
    if crowd == 'game':
        for i in (0x4E20, 0x4E2A):
            if i in ents:
                ents[i] = far_pack(ents[i], txt, prow)
        notes.append("crowd: the game's own moving people, seated in this arena's stands (its seating areas written "
                     "into the arena file); the host's placed people left out of its seat tables, their models kept. The far crowd must stay ON for this arena")
        notes.append('manifest: crowd=0')
        notes.append('manifest: crowd.far=1')
    if crowd in ('none', 'flat'):
        # (for whoever makes the mod: lines to put into its manifest, one each, always in this form)
        notes.append('manifest: crowd=0')
        notes.append('manifest: crowd.far=0')
    tree = ap.vis_tree({i: ents[i] for i in ents if i < 0x190})
    if tree:
        ents[0xC364] = ap.bpe(tree)
    head = hd[0x190][:16]

    def pack(texs):
        e = dict(ents)
        e[0x190] = ap.bpe(ap.texture_set_write(texs, head))
        g = [(gb[0][0], [(gb[0][1][0][0], svrfmt.pach_write(sorted(e.items())))])] + list(gb[1:])
        return svrfmt.epac_write(hb, g, tb)

    texs = keep_tex + add_tex
    data = pack(texs)
    host_size = len(open(hostp, 'rb').read())
    budget = max(host_size, ap.ARENA_FILE_ANY) if len(gb) == 1 else host_size
    rnd = 0
    while len(data) > budget:
        rnd += 1
        if rnd > 8:
            raise Bad('the arena cannot be fitted into %d bytes' % budget)
        order = sorted(range(len(keep_tex), len(texs)), key=lambda k: -len(texs[k][1]))
        for k in order[:max(1, len(order) // 2)]:
            sm = ap.drop_top_mip(texs[k][1])
            if sm is not None:
                texs[k] = (texs[k][0], sm)
        data = pack(texs)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'wb') as f:
        f.write(data)

    nm = sum(len(m.meshes) for m in models.values())
    nv = sum(len(s.verts) for m in models.values() for s in m.meshes)
    kept = [jboy.read(hd[i]) for i in hd if hd[i][:4] == b'JBOY' and i not in pa.DRESSING]
    notes.append('%d models, %d meshes, %d vertices, %d textures from 2K24 (biggest model %d bytes); '
                 'host %s keeps %d models (%d meshes) and %d textures'
                 % (len(models), nm, nv, len(add_tex), big, os.path.basename(hostp), len(kept),
                    sum(len(m.meshes) for m in kept), len(keep_tex)))
    notes.append("against 2011: %d meshes in all (a stock arena %d, every device plays %d); %d dressing vertices (stock %d); "
                 "file %d bytes (host %d, every device plays %d)"
                 % (nm + sum(len(m.meshes) for m in kept), ap.STOCK_MESHES, ap.MAX_MESHES, nv, ap.STOCK_VERTS,
                    len(data), host_size, ap.ARENA_FILE_MAX))
    big = ap.big_warning(nv + sum(len(s.verts) for m in kept for s in m.meshes), nm + sum(len(m.meshes) for m in kept), len(data))
    if big:
        notes.append('WARNING: ' + big)
    # (the entrance stage's height and ramp for the manifest, measured from the file just written the way the Mod
    # Maker's Arena page measures on saving - tools/stage_line.py; the game reads the line for everybody from 2.3.0.
    # An arena brought to the host's heights measures as the host does; one built with --own-stage as 2K24 has it)
    line_ = ap.stage_line_of(out, notes).strip()
    if line_:
        notes.append('manifest: ' + line_)
    elif own_stage and own_collision:
        notes.append("--own-stage: NO sure stage= line for this arena - build it without --own-stage, or the entrant "
                     "walks at the wrong height")
    if picture_path:
        for v in VIEWS:
            picture(picture_path[:-4] + v + picture_path[-4:], pieces, images, tone, view=v)
    return notes


def main(a):
    def opt(name, default, kind=str):
        if name in a:
            i = a.index(name)
            v = kind(a[i + 1])
            del a[i:i + 2]
            return v
        return default
    try:
        if len(a) == 2 and a[0] == 'list':
            # (2K24's files hold no show names by number: the nearest is what its makers called the set's model)
            G = Game(a[1])
            for k in G.under('environment/arenadefs'):
                if not k.endswith('.jsfb') or 'arenadefinition_' not in k:
                    continue
                n = int(k[-10:-5])
                parts = G.definition(n)
                sets = show_sets(G, parts)
                stad = sorted({p.split('/')[2] for p in parts if p.startswith('arena/stadium/')})
                if sets:
                    print('%d | %s | %s' % (n, sets[0].rsplit('/', 1)[1][:-4], ', '.join(stad) or '-'))
            return 0
        if len(a) == 3 and a[0] == 'info':
            info(a[1], a[2])
            return 0
        if len(a) >= 5 and a[0] == 'build':
            host = opt('--host', 1, int)
            mt = opt('--max-texture', 512, int)
            tone = opt('--tone', 1.0, float)
            pic = opt('--picture', None)
            budget = opt('--budget', BUDGET, int)
            crowd = opt('--crowd', None)
            whole = '--set-only' not in a
            own = '--host-collision' not in a
            seats_on = False if '--no-seats' in a else None
            placed = '--placed' in a
            own_stage = '--own-stage' in a
            if own_stage:
                a.remove('--own-stage')
            if placed:
                a.remove('--placed')
            if '--no-seats' in a:
                a.remove('--no-seats')
            if not own:
                a.remove('--host-collision')
            if not whole:
                a.remove('--set-only')
            for n in build(a[1], a[2], a[3], a[4], host=host, max_texture=mt, tone=tone, picture_path=pic, whole=whole, budget=budget, crowd=crowd, far_areas_max=int(opt('--far-areas', str(FAR_AREAS))), own_collision=own, with_seats=seats_on, placed=placed, own_stage=own_stage):
                print(n)
            return 0
    except (Bad, k24_char.Bad) as e:
        print('error: %s' % e)
        return 1
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
