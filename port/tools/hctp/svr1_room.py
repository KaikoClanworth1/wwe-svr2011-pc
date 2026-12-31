"""A backstage room of the first SmackDown vs. Raw (PS2, 2004) -> a SvR2011 backstage row mod (Mods/Backstage/<name>).

    py svr1_room.py unpack <disc image or folder> <unpacked folder>
    py svr1_room.py build <26|25> <unpacked folder> <2011 pac folder> <work folder> <mod folder>

Same family as HCTP (tools/hctp: same archives, models, textures, collision), other places: BG.PAC STG 00NN holds the
room, GM.PAC group "0001" entry 00NN its gimmick pack (0 type table, 1 GMPD, 2 tag table, 3 > 10000 placements, 4 prop
models + collisions, 5 object motions, 6 prop textures), M.PAC MOT GIMM the wrestlers' gimmick acts. Nothing of the
disc is kept in the repo: this works from the player's own disc.
"""
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [TOOLS, HERE, os.path.join(HERE, 'mot')]

import discfs  # noqa: E402
import hctp_unpack as hu  # noqa: E402

# room -> (dx, dz, row name): turned a half turn, as HCTP's rooms, into bg78's parking slot
ROOMS = {26: (125.0, -410.0, 'Parking Lot (SvR)'), 25: (125.0, -410.0, 'Backstage (SvR)')}
# what stays of the room (x0,x1,z0,z1, 2011 space). 26: its walls stand far out, no crop. 25: a closed L (x 70-283, z -478..-378):
# its camera-side wall and what stands behind it go, or the match camera stands behind that wall and sees only bricks
FOOTPRINT = {26: '-400,700,-700,-100', 25: '-400,700,-700,-379'}
# the fight box where the stage log's extents would take it past those walls: centre x, z, half x, z
BOX = {25: (176.5, -428.0, 106.5, 50.0)}
# the acts the room's objects start (its code: hctp_room.cpp's SvR spots)
WRESTLER_ACTS = {26: {12100, 12101, 12112, 12115, 12120, 12125, 12127, 12130, 12131}, 25: {12078, 12100, 12102, 12103, 12104, 12105, 12106, 12108, 12111, 12121, 12132, 12133}}


def unpack(disc_path, out):
    with discfs.open(disc_path) as d:
        for r in ROOMS:
            hu.write_pac(hu.entry(d, 'PAC/BG.PAC', 'STG', '%04d' % r), os.path.join(out, 'bg', 'stg_%04d' % r))
            gimmick_pack(hu.entry(d, 'PAC/GM.PAC', '0001', '%04d' % r), r, out)
            if not os.path.exists(os.path.join(out, 'bg', 'stg_%04d' % r, '50000.txt')):  # (no weapon spots)
                open(os.path.join(out, 'bg', 'stg_%04d' % r, '50000.txt'), 'wb').close()
        os.makedirs(os.path.join(out, 'm'), exist_ok=True)
        open(os.path.join(out, 'm', 'GIMM.bin'), 'wb').write(hu.entry(d, 'PAC/M.PAC', 'MOT', 'GIMM'))


def gimmick_pack(pack, room, out):
    """The room's gimmick pack -> the files HCTP's rooms have (hctp_props.py, build_props.py read these): 50100/10000
    placements, 50101 prop models + collisions, 50102 object motions, prop_textures.bin, gm/GMMC_GOBJ/000nn tags.
    Class kinds + 100: they are numbered apart from HCTP's (hctp_props.KINDS)."""
    g = {i: hu.unbpe(x) for i, x in hu.pac(pack)}
    stage = os.path.join(out, 'bg', 'stg_%04d' % room)
    os.makedirs(os.path.join(stage, '50100'), exist_ok=True)
    os.makedirs(os.path.join(stage, '50101'), exist_ok=True)
    for i, x in hu.pac(g[3]):
        open(os.path.join(stage, '50100', '%05d.bin' % i), 'wb').write(hu.unbpe(x))
    for i, x in hu.pac(g[4]):
        x = hu.unbpe(x)
        ext = 'yobj' if x[:4] == b'YOBJ' else 'hmd' if x[:4] == b'HMD ' else 'bin'
        open(os.path.join(stage, '50101', '%05d.%s' % (i, ext)), 'wb').write(x)
    open(os.path.join(stage, '50102.bin'), 'wb').write(g[5])
    open(os.path.join(stage, 'prop_textures.bin'), 'wb').write(g[6])
    # (tags: 8-byte head, then {tag, kind, count, first float}; the group's numbering by room - 29 as gobj_tags asks)
    tb = bytearray(g[0][8:])
    ntag = len(tb) // 8
    for i in range(ntag):
        kind = struct.unpack_from('<h', tb, 8 * i + 2)[0]
        struct.pack_into('<h', tb, 8 * i + 2, kind + 100)
    s = room - 29
    gobj = os.path.join(out, 'gm', 'GMMC_GOBJ')
    os.makedirs(gobj, exist_ok=True)
    open(os.path.join(gobj, '%05d.bin' % (10 + s)), 'wb').write(struct.pack('<III', 0, ntag, len(g[2]) // 4))
    open(os.path.join(gobj, '%05d.bin' % (20 + s)), 'wb').write(bytes(tb))
    open(os.path.join(gobj, '%05d.bin' % (30 + s)), 'wb').write(g[2])


def py(args, env=None, out=None, cwd=None):
    r = subprocess.run([sys.executable] + [str(a) for a in args], env={**os.environ, 'HCTP_CLIMB_ATTR': '0', 'HCTP_BLEND': '0', 'PYTHONIOENCODING': 'utf-8', **(env or {})}, capture_output=True, encoding='utf-8', errors='replace', cwd=cwd)
    if out:
        open(out, 'w', encoding='utf-8').write(r.stdout + r.stderr)
    if r.returncode:
        raise RuntimeError('%s failed: %s' % (os.path.basename(str(args[0])), (r.stderr or r.stdout)[-800:]))
    return r.stdout


def build(room, unpacked, pac11, work, mod):
    import svrfmt as f
    import svr08_stage as s8
    dx, dz, name = ROOMS[room]
    stg = os.path.join(unpacked, 'bg', 'stg_%04d' % room)
    bg78 = os.path.join(pac11, 'bg', 'bg78.pac')
    out = os.path.join(work, 'out')
    os.makedirs(out, exist_ok=True)
    os.makedirs(mod, exist_ok=True)
    fake = os.path.join(out, 'fake_%d.pac' % room)
    py([os.path.join(HERE, 'hctp_fake56.py'), stg, bg78, fake, '--report', '--climb-df'], env={'HCTP_UNPACKED': unpacked, 'HCTP_SKIP_IDS': '5', **({'HCTP_BOTH_BELOW': '100000'} if room == 26 else {})},  # (a closed room: its walls one-sided, a camera outside sees in)
       out=os.path.join(out, 'fake_%d.log' % room))
    wrapped = os.path.join(out, 'bg78_%d.pac' % room)
    stage_log = os.path.join(out, 'bg78_%d.log' % room)
    py([os.path.join(HERE, 'stage_wrap.py'), fake, bg78, wrapped, '--rotate', '180', '--offset', '%g,%g' % (dx, dz),
        '--drop-2011-cars', '--footprint', FOOTPRINT[room], '--report'], out=stage_log)  # (its walls stand far out: no crop)
    h, g, t = f.epac_read(open(wrapped, 'rb').read())
    ty, e = g[0]
    _, _, _, _, e78 = s8.stage(bg78)
    d78 = dict(e78)
    k = [i for i, (n, b) in enumerate(e) if n == b'0078'][0]
    ents = f.pach_read(e[k][1])
    have = {i for i, b in ents}
    ents += [(i, f.bpe_pack(s8.stub_model(s8.unpack(d78[i])))) for i in range(20) if i not in have and i in d78]
    ents.sort(key=lambda x: x[0])
    e[k] = (b'0078', f.pach_write(ents))
    open(os.path.join(mod, 'arena.pac'), 'wb').write(f.epac_write(h, [(ty, e)], t))
    print(open(stage_log, encoding='utf-8').read()[-600:])
    # the motion bank: 2011's 78PK (the common backstage motions) + the room's object motions n as 12700 + n
    import build_room as br
    mot = os.path.join(out, 'mot')
    os.makedirs(mot, exist_ok=True)
    br.bank_78pk(pac11, os.path.join(mot, '78PK_bank.bin'))
    bank = os.path.join(mot, 'bank_%d.bin' % room)
    objs = os.path.join(stg, '50102.bin')
    conv = os.path.join(HERE, 'mot', 'hctp2ymks.py')
    wr = os.path.join(mot, 'wrestlers_%d.bin' % room)
    # (the wrestlers' gimmick acts, M.PAC MOT GIMM: 12000 + n as 13000 + n, which hctp_room plays)
    gimm = os.path.join(unpacked, 'm', 'GIMM.bin')
    py([conv, gimm, br.acts(gimm, 1000, lambda k: k in WRESTLER_ACTS[room]), '--into', os.path.join(mot, '78PK_bank.bin'), '--out', wr, '--jumpmap', br.JUMPMAP])
    py([conv, objs, br.acts(objs, 12700, lambda k: True), '--objects', '--into', wr, '--out', bank])
    if room == 26:  # (rest poses the disc has no act for: the first frame of the wagon's act, of the limo glass's)
        import bank_rekey
        d = open(bank, 'rb').read()
        d = bank_rekey.copy_track(d, (12728, 0, 0), (12790, 0, 0), frames=1)
        d = bank_rekey.copy_track(d, (12750, 0, 0), (12791, 0, 0), frames=1)
        open(bank, 'wb').write(d)
    if room == 25:  # (rest poses: the first frame of the amp's, the TV's, the lights' acts)
        import bank_rekey
        d = open(bank, 'rb').read()
        for src, dst in ((12712, 12792), (12724, 12793), (12725, 12794)):
            d = bank_rekey.copy_track(d, (src, 0, 0), (dst, 0, 0), frames=1)
        open(bank, 'wb').write(d)
    py([os.path.join(HERE, 'build_props.py')],
       env={'HCTP_BANK': bank, 'HCTP_ROOM': str(room), 'HCTP_DX': str(dx), 'HCTP_DZ': str(dz), 'HCTP_OUT': mod,
            'HCTP_UNPACKED': unpacked, 'SVR11_PAC': pac11, 'HCTP_ENTRY': '78S%d' % (room - 20)},
       out=os.path.join(out, 'props_%d.log' % room), cwd=work)  # (its out/props: never in the repo)
    print(open(os.path.join(out, 'props_%d.log' % room), encoding='utf-8').read()[-800:])
    import re
    m = re.search(r'x (-?[\d.]+)\.\.(-?[\d.]+), z (-?[\d.]+)\.\.(-?[\d.]+)\)', open(stage_log, encoding='utf-8').read())
    x0, x1, z0, z1 = map(float, m.groups())
    wfile = os.path.join(mod, 'weapons.txt')
    weapons = open(wfile).read().strip() if os.path.exists(wfile) else 'none'
    if os.path.exists(wfile):
        os.remove(wfile)
    lines = ['type=backstage', 'id=svr1_room_%d' % room, 'name=%s' % name, 'author=SvR port', 'version=1.0', 'area=0', 'row=%s' % name,
             'gimmick=78S%d' % (room - 20), 'box=%.1f,%.1f,%.1f,%.1f' % BOX.get(room, ((x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2)),
             'camera_height=45', 'hctp=%d' % room, 'weapons=%s' % weapons]
    open(os.path.join(mod, 'manifest.txt'), 'w', newline='').write('\r\n'.join(lines) + '\r\n')
    return out


if __name__ == '__main__':
    sys.stdout.reconfigure(errors='replace')  # (the disc's Japanese names in the logs)
    a = sys.argv[1:]
    if a[0] == 'unpack':
        unpack(a[1], a[2])
    else:
        build(int(a[1]), a[2], a[3], a[4], a[5])
