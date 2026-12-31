"""PS2 Yuke's arenas (SYM, JBI, HCTP, SvR 2004 / 2006, PS2 SvR 2007-2011) -> SvR 2011 arena pac.

    py tools/ps2_arena.py list <disc>
    py tools/ps2_arena.py build <disc> <stage 00NN> <2011 game folder> <out arena.pac> [--host N] [--report]

Every PS2 disc keeps its arenas in one DPAC BG.PAC (group STG, one PAC per stage). A stage is the
HCTP room format (docs/HCTP_BACKSTAGE.md): YOBJ models (PS2 VIF strips), entry 200 = RTX3 texture
bank, 999 = HMD collision (2011's format), 50001 = model flags (2011's letters, plus r / y = a
mirrored / turned copy drawn as well).

The arena is built on a 2011 host arena file (RAW, bg01, unless --host): the host's arena dressing
(model ids 0-899) is replaced by the PS2 stage's models, converted to JBOY (hctp/hctp2jboy.py); the
host keeps its ring (951-974, whose ids the game code knows), its crowd, table pictures, lights,
cameras and light zones. The PS2 ring / cage / gimmick objects (900+) are left out. Collision is the
PS2 stage's own (its floor, ramp and stage heights), in both of the host's pairs (995/996, 997/999),
with the index rebuilt. The visibility tree is made flat (one node per model), as for SvR 2007-2009.
"""
import copy
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, 'hctp'))
import discfs  # noqa: E402
import svrfmt  # noqa: E402
import jboy  # noqa: E402
import hpac  # noqa: E402
import yobj  # noqa: E402
import hctp2jboy  # noqa: E402
import hctp_fake56 as hf  # noqa: E402
import svr08_stage as s8  # noqa: E402
import arena_port as ap  # noqa: E402

BG_PATHS = ('PAC/BG/BG.PAC', 'PAC/BG.PAC', 'BG.PAC')
HOST_RING = range(900, 1000)      # host ids kept: the ring and the game's own objects
DRESSING = range(0, 900)          # host ids replaced
ALPHA_BASE = 600                  # PS2 blended parts go to their own models from here (flag s)
MAX_MESHES = 64


def log(*a):
    print(*a, file=sys.stderr, flush=True)


def unp(b):
    return svrfmt.bpe_decode(b) if b[:4] == b'BPE ' else b


def bg_path(disc):
    for p in BG_PATHS:
        if disc.exists(p):
            return p
    raise ValueError('no BG.PAC on this disc')


def stages(disc):
    p = bg_path(disc)
    return p, [(n, o, s) for g, n, o, s in hpac.dpac(disc.read(p, 0, 0x4000)) if g == 'STG']


def read_stage(disc, name):
    p, st = stages(disc)
    for n, o, s in st:
        if n == name:
            d = unp(disc.read(p, o, s))
            ents = hpac.pac(d)
            if ents is None:
                raise ValueError('stage %s is not a PAC' % name)
            return {i: unp(b) for i, b in ents}
    raise ValueError('no stage %s' % name)


def flag_lines(text):
    """PS2 50001 text -> {id: [letters]} (comment / ';' lines skipped)"""
    out = {}
    for ln in text.decode('latin-1').splitlines():
        ln = ln.split('//')[0].strip()
        if not ln or ln[0] in ';/':
            continue
        f = ln.split()
        if f[0].isdigit():
            out[int(f[0])] = f[1:]
    return out


def host_flag_lines(text):
    out = {}
    for ln in text.decode('latin-1').splitlines():
        f = ln.strip().split()
        if f and f[0].isdigit():
            out[int(f[0])] = f[1:]
    return out


def light_of(fl):
    for k in fl:
        m = re.fullmatch(r'l\((\d+)\)', k)
        if m:
            return int(m.group(1))
    return None


OLD_GAMES = ('ps2_jbi', 'ps2_sym', 'ps2_hctp')
TRON_TEX = 'titantron_movie'


def blended_subs(M, old):
    """{(mesh, sub)} drawn blended, from the material flags (u32 at +0x24, as ps2_char.py): JBI / SYM / HCTP 0x07 opaque,
    0x05 blended only in a model that has 0x07 (else 0x05 is its opaque); SvR 2004 on: bit 0x10 (0x115 / 0x117) or
    bit 0x02 (stage glows and logos are 0x07: tekari, pika, sd_logo_wwe; the ring mats 0x05 with alpha ~124 are opaque -
    with only bit 0x10 the mats' 0x07 highlight overlay tekari2 was drawn solid and whited out SvR 2004's floor)"""
    def f(s):
        return struct.unpack_from('<I', s['mat'], 0x24)[0] if len(s.get('mat') or b'') >= 0x28 else 0
    out = set()
    has07 = old and any(f(s) & 0x02 for m in M.meshes for s in m['subs'])
    for mi, m in enumerate(M.meshes):
        for si, s in enumerate(m['subs']):
            v = f(s)
            if (old and has07 and not v & 0x02) or (not old and v & 0x12):
                out.add((mi, si))
    return out


def tex_kind(img):
    """hctp_fake56.alpha_kind, but a texture whose alpha never drops below 200 is opaque (PS2 2011's floor
    stand_ground0 has two levels 236 / 255: as a cut-out, the 236 texels became holes - black patches)"""
    if int(img[..., 3].min()) >= 200:
        return 'opaque'
    return hf.alpha_kind(img)


# show name -> 2011 arena tile of that show (its slot and its ring's pictures); shows 2011 lacks play on RAW's tile with
# a neutral ring (Breaking Point's "WWE Entertainment" apron)
SHOW_TILES = (('smackdown', 0), ('raw', 1), ('ecw', 2), ('tribute', 3), ('summerslam', 4), ('breaking point', 5),
              ('hell in a cell', 6), ('survivor', 7), ('tlc', 8), ('royal rumble', 9), ('elimination chamber', 10),
              ('wrestlemania', 11), ('backlash', 12), ('judgment day', 13), ('night of champions', 14), ('bash', 15),
              ('extreme rules', 16), ('superstars', 17), ('bragging rights', 18))
NEUTRAL_RING = 5


def show_tile(show):
    s = show.lower()
    if 'heat' in s or 'velocity' in s:   # (WWF New York (Heat), Sunday Night Heat: neither brand's apron)
        return None
    for key, tile in SHOW_TILES:
        if re.search(r'\b%s\b' % re.escape(key), s):
            return tile
    return None


def build(disc, stage_name, game_dir, out, host=1, report=False, crowd='host', game=None, ring_host=None):
    notes = []
    st = read_stage(disc, stage_name)
    hostp = ap.find_host(game_dir, host)
    hb, gb, tb = svrfmt.epac_read(open(hostp, 'rb').read())
    hst = {i: x for i, x in svrfmt.pach_read(gb[0][1][0][1])}
    hd = {i: unp(x) for i, x in hst.items()}
    # the JBOY template: a vertex-colour mesh (bg78's park floor, as the HCTP rooms)
    _, _, _, _, e78 = s8.stage(ap.find_host(game_dir, 78))
    tmpl = hctp2jboy.template({i: s8.unpack(b) for i, b in e78})

    # textures
    bid = bank_id(st)
    if bid is None:
        raise ValueError('stage %s has no texture bank' % stage_name)
    tb_ps2 = hf.TexBank((n, img) for n, img in yobj.texbank(st[bid]).items() if img is not None)
    bank_all = set(tb_ps2)
    kinds = {n: tex_kind(img) for n, img in tb_ps2.items()}
    # (JBI / SYM / HCTP: blended by the texture's alpha, as SYM RAW was proven in game - their material flags tell
    # opaque from blended only within one model; SvR 2004 on: by the material's blend bit)
    old = game in OLD_GAMES
    # what each texture is drawn as: 'blend' only where a blended material uses it (the PS2's opaque path ignores
    # texture alpha: SvR 2004's ring mats carry alpha ~124 everywhere and came out as a black see-through floor)
    use_blend, use_solid = set(), set()
    fl_all = flag_lines(st.get(50001, b''))
    for i, b in st.items():
        if i in DRESSING and b[:4] == b'YOBJ':
            M = yobj.read(b)
            if {'s', 'a'} & set(fl_all.get(i, [])):   # (a model drawn see-through whole: its textures keep alpha)
                use_blend.update(M.textures)
                continue
            bl = blended_subs(M, old)
            for mi, m in enumerate(M.meshes):
                for si, s in enumerate(m['subs']):
                    t = M.textures[s['tex']] if s['tex'] < len(M.textures) else None
                    (use_blend if (mi, si) in bl else use_solid).add(t)
    demoted = set()
    for t in list(kinds):
        if not old and kinds[t] == 'blend' and t not in use_blend:
            kinds[t] = 'opaque'
            demoted.add(t)

    def see_through(t):
        return kinds.get(t) in ('cut', 'blend')

    def split(M):
        """-> (opaque part, blended part): blended = a blended material on a see-through texture"""
        bl = blended_subs(M, old)
        op, al = copy.copy(M), copy.copy(M)
        op.meshes, al.meshes = [], []
        for mi, m in enumerate(M.meshes):
            so, sa = [], []
            for si, s in enumerate(m['subs']):
                t = M.textures[s['tex']] if s['tex'] < len(M.textures) else None
                blend = kinds.get(t) == 'blend' and (old or (mi, si) in bl)
                (sa if blend else so).append(s)
            if so:
                op.meshes.append(dict(m, subs=so))
            if sa:
                al.meshes.append(dict(m, subs=sa))
        return op, al

    flags = flag_lines(st.get(50001, b''))
    models, mflags, alpha_parts = {}, {}, []
    for i in sorted(k for k, b in st.items() if k in DRESSING and b[:4] == b'YOBJ'):
        fl = flags.get(i, [])
        # additive light beams hung from the roof ('a' + 'w': drawn in matches only): 2011 has no additive arena draw,
        # and plain see-through they laid a grey haze over the stands (SYM RAW 77-80 / 90 / 93) - left out
        # (PS2_ARENA_BEAMS=1 keeps them); the small additive glows stay, faint
        if 'a' in fl and 'w' in fl and os.environ.get('PS2_ARENA_BEAMS') != '1':
            notes.append('light beam %d left out' % i)
            continue
        M = yobj.read(st[i])
        # (submeshes on a texture the stage doesn't hold, other than the titantron's movie: JBI takes its ring mat and
        # apron - n_mat00, epron - from BG.PAC's per-show MAT sets; 2011's ring stays, so they would be grey copies)
        for m in M.meshes:
            m['subs'] = [s for s in m['subs'] if s['tex'] < len(M.textures) and (
                M.textures[s['tex']] in bank_all or 'tit' in M.textures[s['tex']].lower()
                or 'mov' in M.textures[s['tex']].lower())]
        M.meshes = [m for m in M.meshes if m['subs']]
        if not M.meshes:
            continue
        add = 'a' in fl
        parts = []
        for Mi in [M] + [hf.copy_of(M, k) for k in ('r', 'y') if k in fl]:
            if 's' in fl or add:
                op, al = Mi, None
            else:
                op, al = split(Mi)
            J = (hctp2jboy.convert(op, tmpl, name='p2_%d' % i, double_sided=see_through,
                                   alpha=0.25 if add else 1.0, both_below=30.0) if op.meshes else None)
            if J:
                parts.append(J)
            if al is not None and al.meshes:
                alpha_parts.append((i, al))
        if not parts:
            continue
        J = hf.merge_jboy(parts, 'p2_%d' % i) if len(parts) > 1 else parts[0]
        J.name = 'p2_%d' % i
        J.nodes[0]['name'] = J.name
        models[i] = J
        keep = [('s' if k == 'a' else k) for k in fl if k in ('s', 'a', 'k', 'z', 'w', 'n', 'e') or k.startswith('l(')]
        mflags[i] = list(dict.fromkeys(keep))
    # blended parts of opaque models, drawn translucent: one model per flag set, meshes joined by texture
    # (one model each came to 92 models and pushed the arena past 2011's mesh count)
    nid = ALPHA_BASE
    groups = {}
    for i, al in alpha_parts:
        J = hctp2jboy.convert(al, tmpl, name='p2a', double_sided=True)
        if J is None:
            continue
        fl = tuple(['s'] + [k for k in mflags.get(i, []) if k.startswith('l(') or k in ('n', 'w', 'e')])
        groups.setdefault(fl, []).append(J)
    for fl, parts in sorted(groups.items()):
        while nid in models or nid in st:
            nid += 1
        J = hf.merge_jboy(parts, 'p2a_%d' % nid) if len(parts) > 1 else parts[0]
        J.meshes = hctp2jboy.merge_by_texture(J.meshes)
        J.name = 'p2a_%d' % nid
        J.nodes[0]['name'] = J.name
        J.nodes[0]['sphere'] = hctp2jboy.sphere_of([v[:3] for s in J.meshes for v in s.verts])
        models[nid] = J
        mflags[nid] = list(fl)
        nid += 1
    # big models split (a model of more than 64 meshes crashed a room's load)
    for i in sorted(models):
        while len(models[i].meshes) > MAX_MESHES:
            while nid in models:
                nid += 1
            J = models[i]
            rest = copy.copy(J)
            rest.meshes, J.meshes = J.meshes[MAX_MESHES:], J.meshes[:MAX_MESHES]
            for part in (J, rest):
                part.nodes = [dict(n) for n in part.nodes]
                part.nodes[0]['sphere'] = hctp2jboy.sphere_of([v[:3] for s in part.meshes for v in s.verts])
            rest.name = 'p2_%d_%d' % (i, nid)
            rest.nodes[0]['name'] = rest.name
            models[nid], mflags[nid] = rest, list(mflags[i])
            nid += 1
    if nid >= 900:
        raise RuntimeError('too many models for ids below 900')

    # the host's models kept (ring etc.) and the textures they use
    ents = {}
    keep_host = {}
    for i, x in hst.items():
        if hd[i][:4] == b'JBOY':
            if i in DRESSING:
                continue
            keep_host[i] = jboy.read(hd[i])
        ents[i] = x
    host_tex = ap.textures(hd[0x190])
    used_by_host = {}
    for i, u in hd.items():
        if u[:4] == b'JBOY':
            for t in jboy.read(u).textures:
                used_by_host.setdefault(t.lower(), set()).add(i)
    keep_tex = []
    for n, d in host_tex:
        us = used_by_host.get(n.lower())
        if us is None or any(i not in DRESSING for i in us):   # (unused: looked up by name, aud_lightmap)
            keep_tex.append((n, d))
    # the ring's own pictures (apron, mat, posts, turnbuckles) from the 2011 arena of the same show - its apron says the
    # show (RAW's said RAW in a WrestleMania); the ring models and the rest stay the host's
    if ring_host is not None and ring_host != host:
        rh, rg, _ = svrfmt.epac_read(open(ap.find_host(game_dir, ring_host), 'rb').read())
        rtex = dict(ap.textures(unp(dict(svrfmt.pach_read(rg[0][1][0][1]))[0x190])))
        ring_names = {t.lower() for i, m in keep_host.items() for t in m.textures}
        swapped = 0
        for k, (n, d) in enumerate(keep_tex):
            if n.lower() in ring_names and n in rtex and n.startswith('rin_'):
                keep_tex[k] = (n, rtex[n])
                swapped += 1
        if swapped:
            notes.append("ring pictures (apron, mat, posts) from 2011's %s (%d)" % (ap.BASE_NAMES[ring_host], swapped))
    host_names = {n.lower() for n, _ in host_tex}
    rename = {}
    need = []
    # the PS2 titantron's movie texture (2006 raw_tit2, 2009-2011 titan_mov) is not in the stage - the PS2 streamed it:
    # those meshes get 2011's titantron_movie, which the game plays its tron video on (a texture bound by name at run
    # time: 2011's own screens 803 / 806 / 808 name it and no arena file holds it)
    bank_names = set(yobj.texbank(st[bid]))
    tron_meshes = 0
    for m in models.values():
        for k, t in enumerate(m.textures):
            if t not in bank_names and ('tit' in t.lower() or 'mov' in t.lower()):
                m.textures[k] = TRON_TEX
                tron_meshes += 1
                continue
            if t.lower() in host_names:
                rename[t] = ('p2' + t)[:15]
            t2 = rename.get(t, t)
            m.textures[k] = t2
            if t2 not in need:
                need.append(t2)
    if tron_meshes:
        notes.append("titantron screen: 2011's tron video (%d model textures)" % tron_meshes)
    inv = {v: k for k, v in rename.items()}
    def encode(src):
        img = tb_ps2[src]
        kind = kinds.get(src) or hf.alpha_kind(img)
        if src in demoted:
            # (alpha filled: an opaque texture's leftover alpha still reached the draw - SvR 2004's ring mats, alpha ~124
            # on a 'k' model, came out flat white)
            img = img.copy()
            img[..., 3] = 255
        return hf.dds(img, kind)
    add_tex = [(t, encode(inv.get(t, t))) for t in need]
    notes.append('%d PS2 models (%d blended parts), %d PS2 textures; host %s keeps %d models, %d textures'
                 % (len(models), len(alpha_parts), len(add_tex), os.path.basename(hostp), len(keep_host), len(keep_tex)))

    for i, m in models.items():
        ents[i] = ap.bpe(jboy.write(m))

    # flags: host lines for the kept models, PS2 lines for the new ones
    hfl = host_flag_lines(hd[50001])
    lines = {i: fl for i, fl in hfl.items() if i not in DRESSING}
    for i in models:
        lines[i] = mflags.get(i) or ['n']
    ftxt = '\r\n'.join('%d %s' % (i, ' '.join(lines[i]) or 'n') for i in sorted(lines)) + '\r\n'
    ftxt = ftxt.encode() + b'//' + b'-' * 120 + b'\r\n'
    have = ap.light_ids(ap.light_bank(hd[0x7530])) if 0x7530 in hd else []
    if have:
        ftxt, moved = ap.remap_lights(ftxt, have)
        if moved:
            notes.append('PS2 light sets moved to the host\'s: ' + ', '.join('%d -> %d' % kv for kv in sorted(moved.items())))
    ents[0xC351] = ap.bpe(ftxt)

    # collision: the PS2 stage's, in both pairs
    if 999 in st and st[999][:4] == b'HMD ':
        rec = s8.hmd_read(st[999])
        hmd, idx = s8.hmd_write(rec), s8.index_build(rec)
        for a, b in ((995, 996), (997, 999)):
            ents[a], ents[b] = ap.bpe(idx), ap.bpe(hmd)
        notes.append('collision: the PS2 stage\'s %d triangles' % len(rec))

    if crowd == 'none':
        for i in (0x4E20, 0x4E2A):
            if i in ents:
                ents[i] = ap.empty_crowd(ents[i])
        notes.append('no crowd')

    # visibility tree over the new models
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
    budget = max(len(open(hostp, 'rb').read()), ap.ARENA_FILE_ANY) if len(gb) == 1 else len(open(hostp, 'rb').read())
    rnd = 0
    while len(data) > budget:
        rnd += 1
        if rnd > 8:
            raise RuntimeError('cannot fit into %d bytes' % budget)
        # halve the biggest PS2 textures first (upscaled from the PS2's), then the host's
        order = sorted(range(len(texs)), key=lambda k: (k < len(keep_tex), -len(texs[k][1])))
        over, saved = len(data) - budget, 0
        for k in order:
            if saved * 0.67 > over * 1.15:
                break
            sm = ap.drop_top_mip(texs[k][1])
            if sm is None:
                continue
            saved += len(texs[k][1]) - len(sm)
            texs[k] = (texs[k][0], sm)
        data = pack(texs)
        log('round %d: %d / %d' % (rnd, len(data), budget))
    with open(out, 'wb') as f:
        f.write(data)
    notes.append('file %d bytes (host %d)' % (len(data), len(open(hostp, 'rb').read())))
    if report:
        for i in sorted(models):
            m = models[i]
            log('%4d %-14s meshes %3d verts %6d  %s' % (i, m.name, len(m.meshes), sum(len(s.verts) for s in m.meshes),
                                                       ' '.join(lines[i])))
    return notes


# -- arena_port.py's PS2 games (ids as superstar_port's) --------------------------------------------------
# status 'ready': one arena of the game seen in a 2011 match; 'research': listed, convert not proven
GAMES = [
    {'id': 'ps2_jbi', 'name': 'WWF SmackDown! Just Bring It', 'platform': 'ps2',
     'disc_hints': ['SLES_504.77', 'SLUS_203.16', 'SLUS_202.69', 'SLUS_201.22'], 'status': 'ready'},
    {'id': 'ps2_sym', 'name': 'WWE SmackDown! Shut Your Mouth', 'platform': 'ps2',
     'disc_hints': ['SLES_512.83', 'SLUS_204.83', 'SLUS_205.12'], 'status': 'ready'},
    {'id': 'ps2_hctp', 'name': 'WWE SmackDown! Here Comes the Pain', 'platform': 'ps2',
     'disc_hints': ['SLES_520.36', 'SLUS_207.87'], 'status': 'ready'},
    {'id': 'ps2_svr04', 'name': 'WWE SmackDown! vs. Raw (PS2)', 'platform': 'ps2',
     'disc_hints': ['SLES_527.81', 'SLUS_210.60', 'SLUS_209.36'], 'status': 'ready'},
    {'id': 'ps2_svr06', 'name': 'WWE SmackDown! vs. Raw 2006 (PS2)', 'platform': 'ps2',
     'disc_hints': ['SLES_536.76', 'SLUS_212.86', 'SLUS_211.34'], 'status': 'ready'},
    {'id': 'ps2_svr07', 'name': 'WWE SmackDown vs. Raw 2007 (PS2)', 'platform': 'ps2',
     'disc_hints': ['SLES_544.89', 'SLUS_214.27'], 'status': 'ready'},
    {'id': 'ps2_svr08', 'name': 'WWE SmackDown vs. Raw 2008 (PS2)', 'platform': 'ps2',
     'disc_hints': ['SLES_548.79', 'SLUS_216.45'], 'status': 'ready'},
    {'id': 'ps2_svr09', 'name': 'WWE SmackDown vs. Raw 2009 (PS2)', 'platform': 'ps2',
     'disc_hints': ['SLES_552.51', 'SLUS_218.10'], 'status': 'ready'},
    {'id': 'ps2_svr10', 'name': 'WWE SmackDown vs. Raw 2010 (PS2)', 'platform': 'ps2',
     'disc_hints': ['SLES_555.45', 'SLUS_219.01'], 'status': 'ready'},
    {'id': 'ps2_svr11', 'name': 'WWE SmackDown vs. Raw 2011 (PS2)', 'platform': 'ps2',
     'disc_hints': ['SLES_556.35', 'SLUS_219.39'], 'status': 'ready'},
]
GAME_IDS = {g['id'] for g in GAMES}
LABEL = {'ps2_jbi': 'JBI', 'ps2_sym': 'SYM', 'ps2_hctp': 'HCTP', 'ps2_svr04': 'SvR 2004', 'ps2_svr06': 'SvR 2006',
         'ps2_svr07': 'PS2 2007', 'ps2_svr08': 'PS2 2008', 'ps2_svr09': 'PS2 2009', 'ps2_svr10': 'PS2 2010',
         'ps2_svr11': 'PS2 2011'}
# stage -> (show, 2011 base arena) where known (from each stage's own textures)
def _seq(names, start=0):
    return {'%04d' % (start + k): (n, None) for k, n in enumerate(names) if n}


# The disc's own venue names (ELF string tables, in the games' own spelling), by stage number:
# - SYM (SLES_512.83, table at file 0x2991C0): name n = stage n for the 18 arenas (0002 HeAT shares RAW's set)
# - SvR 2004 and HCTP: their ELF name lists are NOT in stage order (checked 22 Nov by each stage's own texture
#   prefixes - sd_ raw_ vc_ ss_ un nm su(rv) arm rr nwo wm bl jd ven bb vg reb ins): the tables below follow the textures.
#   (SvR 2004 0016 / 0017, HCTP 0025 / 0026: copies and chamber sets, not listed)
# - PS2 SvR 2007, 2008, 2010: the same arena numbers as their Xbox 360 twins (arena_port's tables; textures agree);
#   PS2 2009: the 360 table but 16-18 by textures (snme, ons, cs); PS2 2011 = 2011's own, 15 The Bash (bas_)
NAMES = {
    'ps2_sym': {**_seq(['SmackDown', 'Raw', 'HeAT', 'Royal Rumble', 'No Way Out', 'WrestleMania X8', 'Backlash',
                        'Judgment Day', 'King of the Ring', 'Vengeance A', 'Vengeance B', 'SummerSlam', 'Unforgiven',
                        'No Mercy', 'Survivor Series', 'Armageddon', 'Rebellion', 'Insurrextion']),
                '0000': ('SmackDown', 0), '0001': ('Raw', 1), '0003': ('Royal Rumble', 9), '0011': ('SummerSlam', 4),
                '0014': ('Survivor Series', 7), '0007': ('Judgment Day', 13)},
    'ps2_svr04': {'0000': ('SmackDown!', 0), '0001': ('RAW', 1), '0002': ('Velocity', None), '0003': ('RAW B', 1),
                  '0004': ('SummerSlam', 4), '0005': ('Unforgiven', None), '0006': ('No Mercy', None),
                  '0007': ('Survivor Series', 7), '0008': ('Armageddon', None), '0009': ('Royal Rumble', 9),
                  '0010': ('No Way Out', None), '0011': ('WrestleMania XX', None), '0012': ('Backlash', None),
                  '0013': ('Judgment Day', 13), '0014': ('Vengeance', None), '0015': ('Bad Blood', None)},
    'ps2_hctp': {'0000': ('SmackDown! A', 0), '0001': ('SmackDown! B', 0), '0004': ('RAW A', 1), '0005': ('RAW B', 1),
                 '0008': ('Velocity', None), '0009': ('HEAT', None), '0010': ('SummerSlam', 4), '0011': ('Unforgiven', None),
                 '0012': ('No Mercy', None), '0013': ('Survivor Series', 7), '0014': ('Armageddon', None),
                 '0015': ('Royal Rumble', 9), '0016': ('No Way Out', None), '0017': ('WrestleMania XIX', None),
                 '0018': ('Backlash', None), '0019': ('Judgment Day', 13), '0021': ('Vengeance', None),
                 '0022': ('Rebellion', None), '0023': ('Insurrextion', None), '0024': ('Bad Blood', None)},
    # SvR 2006: no stage map on the disc (MISC.PAC has the show names only); each stage's own textures name its show
    # (sd_ raw_ vc_ sum_ un_ nm_ sur_ arm_ roy_ nwo_ wm_ bl_ JUDG ven_ GAB_ nyr_ ecw_ tbt_ chemb). 22-25 and 30-51 are
    # copies, 55 on backstage rooms and interview sets. 03 (raw_41: RAW's second set), 19 (stp_) and 21 (sand / haka):
    # show not told by their textures
    'ps2_svr06': {'00': ('SmackDown!', 0), '01': ('RAW', 1), '02': ('Velocity', None), '03': ('RAW (second set)', 1),
                  '04': ('SummerSlam', 4), '05': ('Unforgiven', None), '06': ('No Mercy', None),
                  '07': ('Survivor Series', 7), '08': ('Armageddon', None), '09': ('Royal Rumble', 9),
                  '10': ('No Way Out', None), '11': ('WrestleMania 21', None), '12': ('Backlash', None),
                  '13': ('Judgment Day', 13), '14': ('Vengeance', None), '15': ('The Great American Bash', 15),
                  '16': ("New Year's Revolution", None), '17': ('ECW One Night Stand', 2), '18': ('Taboo Tuesday', None),
                  '19': ('Stage 19', None), '20': ("New Year's Revolution (Elimination Chamber)", 10), '21': ('Stage 21', None)},
    # JBI (22 Nov, by each stage's own textures): its arenas are ordinary STG stages - 0000 the blue set (New SmackDown!),
    # 0001 WWF New York (Heat), 0002 WrestleMania X-Seven (mania01 / 02 banners), 0020 SmackDown! (WWF logo, fist, arena
    # backdrop); 0003-0010 / 0019 are backstage areas, 0014 / 0015 copies. BG.PAC group BG is the ring (dropped as every
    # ring is), MAT 24 per-show mat / apron sets (not used: 2011's ring is kept)
    'ps2_jbi': {'0000': ('New SmackDown!', 0), '0001': ('WWF New York (Heat)', None), '0002': ('WrestleMania X-Seven', None),
                '0020': ('SmackDown!', 0)},
    'ps2_svr07': {'%04d' % n: v for n, v in ap.SVR2007.items()},
    'ps2_svr08': {'%04d' % n: v for n, v in ap.SVR2008.items()},
    'ps2_svr09': {**{'%04d' % n: v for n, v in ap.SVR2009.items()},
                  '0016': ("Saturday Night's Main Event", None), '0017': ('One Night Stand', None),
                  '0018': ('Cyber Sunday', None)},
    'ps2_svr10': {'%04d' % n: (show, b) for n, (_, show, b) in ap.SVR2010.items()},
    'ps2_svr11': {'%04d' % n: v for n, v in {
        0: ('SmackDown', 0), 1: ('RAW', 1), 2: ('ECW', 2), 3: ('Tribute to the Troops', 3), 4: ('SummerSlam', 4),
        5: ('Breaking Point', 5), 6: ('Hell in a Cell', 6), 7: ('Survivor Series', 7), 8: ('TLC', 8),
        9: ('Royal Rumble', 9), 10: ('Elimination Chamber', 10), 11: ('WrestleMania XXVI', 11),
        13: ('Judgment Day', 13), 14: ('Night of Champions', 14), 15: ('The Bash', 15), 16: ('Extreme Rules', 16),
        18: ('Bragging Rights', 18)}.items()},
}


# stages that are not arenas: backstage rooms (tools/backstage_port.py has them) and cutscene sets
NOT_ARENAS = {
    'ps2_hctp': {'%04d' % n for n in range(30, 37)},
    'ps2_svr04': {'0025', '0026'} | {'%04d' % n for n in range(30, 44)},
}


def bank_id(ents):
    """the texture bank's entry: 200 (SYM on), 0 (JBI: u32 count, 0x100, 0, 0x10, 32-byte 'txc' records) or None"""
    if 200 in ents and ents[200][:4] not in (b'TIM2', b'YOBJ'):
        return 200
    b = ents.get(0, b'')
    if len(b) >= 48 and b[4:8] == b'\0\x01\0\0' and b[32:35] == b'txc':
        return 0
    return None


def is_arena(ents):
    """a stage with models, a texture bank and collision (not a cutscene set or a gimmick pack); flags (50001) are
    optional - JBI has none"""
    return (bank_id(ents) is not None and 999 in ents and ents[999][:4] == b'HMD '
            and sum(1 for i, b in ents.items() if 0 < i < 900 and b[:4] in (b'YOBJ', b'BPE ')) >= 20)


def list_items(disc, game):
    p, st = stages(disc)
    names = NAMES.get(game, {})
    items = []
    for n, o, s in st:
        if not n.isdigit() or n in NOT_ARENAS.get(game, ()):
            continue
        if names and n not in names:   # (past the disc's venue table: backstage rooms, story copies)
            continue
        try:
            d = unp(disc.read(p, o, s))
            ents = hpac.pac(d)
        except Exception:  # noqa: BLE001 - not a stage
            continue
        if not ents:
            continue
        e = {i: (unp(b) if b[:4] == b'BPE ' and i in (0, 200, 999, 50001) else b) for i, b in ents}
        if not is_arena(e):
            continue
        show, in11 = names.get(n, ('Stage %s' % n, None))
        items.append({'key': n, 'name': show, 'arena': int(n), 'size': s, 'in_2011': in11})
    return items


# The arena pictures a disc has (22 Nov: only PS2 2008's - MENU.PAC GMFG / HOFM, texture bank 7001, TIM2 128 x 128 in a
# white frame; the other discs' menus hold no picture per arena): game -> (pac, group, entry, bank id, {stage: name})
PICTURES = {
    'ps2_svr08': ('PAC/MENU/MENU.PAC', 'GMFG', 'HOFM', 7001,
                  {'0002': 'arena_ecw', '0004': 'arena_summer', '0009': 'arena_rumble', '0011': 'arena_WM23',
                   '0014': 'arena_ven'}),
}


def disc_picture(disc, game, key):
    """the disc's own picture of this arena (PIL RGBA, inside its frame) or None"""
    spec = PICTURES.get(game)
    if not spec or key not in spec[4] or not disc.exists(spec[0]):
        return None
    import ps2_char
    from PIL import Image
    path, grp, entry, bank, names = spec
    ents = {(g, n): (o, s) for g, n, o, s in hpac.dpac(disc.read(path, 0, 0x4000))}
    o, s = ents[(grp, entry)]
    x = unp(dict(hpac.pac(unp(disc.read(path, o, s))))[bank])
    for k in range(struct.unpack_from('<I', x, 0)[0]):
        r = x[16 + 32 * k:48 + 32 * k]
        if r[:16].split(b'\0')[0].decode('latin-1') == names[key]:
            size, off = struct.unpack_from('<II', r, 20)
            im = Image.fromarray(ps2_char.tim2(x[off:off + size]), 'RGBA')
            m = max(1, im.width * 5 // 128)   # (inside its white frame)
            return im.crop((m, m, im.width - m, im.height - m))
    return None


def convert(disc, game, key, out, pac11, base=None, name=None, crowd='host', progress=None):
    """-> arena_port report: a mod folder <out>/<id> + <id>.svrmod"""
    prog = progress or (lambda p, t: None)
    if not pac11:
        raise ValueError('PS2 arenas need --pac11 <SvR 2011 game folder> (host arena, ring, crowd)')
    show, in11 = NAMES.get(game, {}).get(key, ('Stage %s' % key, None))
    tile = in11 if in11 is not None else show_tile(show)
    if base is None:
        # (SmackDown's slot 0: a PS2 arena there hung the game before its main menu, 2 of 2 test runs on 22 Nov -
        # SmackDown shows play on RAW's slot with SmackDown's ring pictures)
        base = tile if tile not in (None, 0) else 1
    ring_host = tile if tile is not None else NEUTRAL_RING
    label = LABEL.get(game, game)
    name = name or '%s (%s)' % (show, label)
    mod_id = game + '_' + ''.join(c if c.isalnum() else '_' for c in show.lower()).strip('_')
    mod = os.path.join(out, mod_id)
    os.makedirs(mod, exist_ok=True)
    prog(5, 'converting stage %s' % key)
    old_out = sys.stdout
    sys.stdout = sys.stderr   # (stdout is arena_port's JSON: the HCTP readers print notes, e.g. a texture not in the bank)
    try:
        notes = build(disc, key, pac11, os.path.join(mod, 'arena.pac'), host=1, crowd=crowd, game=game,
                      ring_host=ring_host)
    finally:
        sys.stdout = old_out
    prog(85, 'pictures')
    photo = None
    try:
        photo = disc_picture(disc, game, key)
    except Exception as e:  # noqa: BLE001 - the base banner instead
        notes.append('arena picture not read (%s)' % e)
    if photo is not None:   # (the disc's own arena picture: banner and loading picture)
        with open(os.path.join(mod, 'banner.dds'), 'wb') as f:
            f.write(ap.dds_dxt5(ap.fit(photo, 256, 128)))
        with open(os.path.join(mod, 'load.dds'), 'wb') as f:
            f.write(ap.dds_dxt5(ap.fit(photo, 1024, 512)))
        notes.append("banner and loading picture: the disc's own arena picture")
    else:
        banner = ap.host_banner(pac11, base)
        if banner is not None:
            with open(os.path.join(mod, 'banner.dds'), 'wb') as f:
                f.write(ap.dds_dxt5(ap.fit(banner, 256, 128)))
            notes.append("banner: 2011's %s banner (the disc has no picture of this arena)" % ap.BASE_NAMES[base])
    host_len = os.path.getsize(ap.find_host(pac11, 1))
    with open(os.path.join(mod, 'manifest.txt'), 'w', newline='\n') as f:
        f.write('type=arena\nid=%s\nname=%s\nauthor=%s stage %s, ported by port tools\nversion=1.0\nbase=%s\n'
                % (mod_id, name, label, key, ap.BASE_NAMES[base])
                + ap.needs_line(open(os.path.join(mod, 'arena.pac'), 'rb').read(), host_len, notes)
                + ('crowd=0\n' if crowd == 'none' else '')
                + 'crowd_source=%s\n' % ('none' if crowd == 'none' else 'host'))
    prog(92, 'packing the mod')
    import wwe13_pack
    svrmod = os.path.join(out, mod_id + '.svrmod')
    old = sys.stdout
    sys.stdout = sys.stderr
    try:
        wwe13_pack.pack(mod, svrmod, 'Port tools (%s)' % label)
    finally:
        sys.stdout = old
    prog(100, 'done')
    return {'ok': True, 'out': svrmod, 'folder': mod, 'opens': 'arena', 'warnings': [], 'dropped': [], 'notes': notes}


def main(a):
    if a[0] == 'list':
        with discfs.open(a[1]) as d:
            p, st = stages(d)
            for n, o, s in st:
                print(n, s)
        return 0
    if a[0] == 'build':
        host = int(a[a.index('--host') + 1]) if '--host' in a else 1
        crowd = a[a.index('--crowd') + 1] if '--crowd' in a else 'host'
        with discfs.open(a[1]) as d:
            for n in build(d, a[2], a[3], a[4], host=host, report='--report' in a, crowd=crowd):
                print(n)
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
