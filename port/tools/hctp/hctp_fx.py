"""HCTP room effects -> SvR2011: the room's merged effect pack (its GMGB entry 1, loaded into effect slot 3) and the
hctp.txt 'fx' lines the core plays them from (re/re_effects.md 2.5 (a), 5).

The pack is built on the player's machine from the player's own files: 2011's gm.pac (78PK's pack - what every
converted row carried so far) and HCTP's
own water and steam rows (NATIVE: the fountains, the showers, the valves) written as 2011 effects from the player's
HCTP disc: the numbers from GM.PAC GMMC_GOBJ 101 (ParticleData), the textures from the rooms' banks (re_effects.md 2.6). Each has PRTC-only copies after it for the emitters that run at
once (one running emitter per id: re_effects.md 2.4). A copy has no texture block of its own and its texture names
are unique to its master (stock packs do the same: 78PK's sweat 91-99 after 90). A copy finds its master's textures
through the pack's entry 16000 (share_table): an id it does not list is drawn with no texture at all.

    fx <HCTP row> <slot> <effect id> <x> <y> <z> <yaw> <always 0|1>

one line per placed HCTP emitter that has a 2011 effect (FX below): 2011 world place (as the props: x' = -x + dx,
z' = -z + dz, yaw' = yaw + pi: both games turn +z by +yaw, so the effect takes the drawn props' -a); slot 0 = the match pack /PCGE/GAME (sparks 81-83, fire 210-213), slot 3 = this pack;
always 1 = runs from the room's start (HCTP's fountains; these and the valves' steam 32 / 34 never end: start them
once, stop them when they are off), else the core starts it when the gimmick fires (the row names which: re_effects.md 1.4). The shower's steam waits its 10
updates inside the effect: the core starts 35, 36 and 37 together and lets each run out.

    py hctp_fx.py <2011 pac folder> <HCTP stage folder> [out.bin]    -> the room's pack and its fx lines
"""
import io
import math
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import svrfmt as f  # noqa: E402
import svr08_gimmick as G  # noqa: E402

# the HCTP looks: master id, (GMGB entry, effect id) cloned, {stock texture: (new name, same length), HCTP texture}
# HCTP particle rows written as 2011 effects: row -> (master id, copies, HCTP texture, name in our pack, wait)
NATIVE = {32: (100, 2, 'zyouki', 'Zyouk001', 0),       # arena entrance: the valves' steam jets
          34: (103, 2, 'zyouki', 'Zyouk002', 0),
          0: (110, 4, 'suiteki', 'Hsuit001', 0),        # fountain: the jet (row 1 the same)
          3: (115, 4, 'sibuki', 'Hsibk001', 0),         #           its splash (6)
          4: (120, 4, 'mizukemuri', 'Hmizu001', 0),     #           its mist (7)
          5: (125, 16, 'mizukemuri', 'Hmizu002', 0),    #           the ring's mist
          35: (142, 2, 'shower_tex', 'Hshwr001', 0),    # shower: the water
          36: (145, 2, 'yuge1', 'Hyuge001', 10),        #         steam on the man (GmShowerCheck: 10 updates later)
          37: (148, 2, 'yuge2', 'Hyuge002', 10),        #         steam at the shower
          55: (151, 2, 'kemuri', 'Hkemu001', 0),        # parking lot: smoke of a crushed car (56)
          57: (154, 1, 'kemuri2', 'Hkemu002', 0),       #              forklift exhaust, never ends by itself
          58: (156, 2, 'kemuri2', 'Hkemu003', 0),       #              smoke of a hit car (59)
          42: (159, 1, 'kemuri2', 'Hkemu004', 0),       #              bike exhaust
          15: (161, 2, 'suna', 'Hsuna001', 0),          # stone lions: sand (16)
          60: (164, 2, 'parapara', 'Hpara001', 0),      # training room wall: debris
          61: (167, 1, 'parapara_kemuri', 'Hpara002', 0),   #                 dust
          38: (169, 5, 'glass01', 'Hglas001', 0),       # shop window: glass (keep 4 or more lines of 38 and 39: the core gives each of the four windows its own)
          39: (175, 5, 'smoke02', 'Hsmok001', 0),       #              dust
          45: (181, 1, 'kemuri', 'Hkemu005', 0),        # generator: smoke, three bursts
          46: (183, 1, 'kemuri', 'Hkemu006', 0),
          47: (185, 1, 'kemuri', 'Hkemu007', 0),
          48: (187, 1, 'hibana', 'Hhiba001', 0),        #            sparks (their bounce: BOUNCE, their glow: HALO)
          49: (189, 1, 'hibana', 'Hhiba002', 0),
          50: (191, 1, 'hibana', 'Hhiba003', 0),
          54: (193, 2, 'hibana', 'Hhiba004', 0),        # TV knocked off
          62: (196, 1, 'hibana', 'Hhiba005', 0),        # weapon-hit spot, room 32
          13: (198, 6, 'smoke02', 'Hsmok002', 0),       # taxi explosion
          21: (205, 6, 'smoke02', 'Hsmok003', 0),
          23: (212, 2, 'redspark', 'Hreds001', 0),      # helicopter: sparks, flash
          24: (215, 2, 'bom01', 'Hboma001', 0),
          25: (218, 2, 'redspark', 'Hreds002', 0),      # weapon-hit spot, rooms 33 / 34
          26: (221, 2, 'damage01', 'Hdama001', 0),
          40: (224, 2, 'mist01', 'Hmist001', 0),        # fire extinguisher: low, high
          41: (227, 2, 'mist01', 'Hmist002', 0),
          43: (230, 1, 'tyre_yogore', 'Htyre001', 0),   # bike: the wheel's marks, flat on the ground (FLAT)
          11: (232, 2, 'suiteki', 'Hsuit002', 0)}       # room 36: spray at the first (12: the second) man in the water
# (row 63, the mist of three HCTP moves, GmCharAction 580: not converted - 2011's men do 2011's moves, whose mist brings its own)
# The bike's rows: HCTP starts them anew in every update they are wanted, for 30 updates; the core starts them once, moves
# them and stops them, so here they birth until they are stopped
HELD = (42, 43)
# Rows whose particle is a flat model on the ground: (half width, half length) of model 1251 at size 1. 2011 draws such
# pictures itself: layer type 2, turned 90 degrees about x (its own 78GM effect 2, layer 'Ground'). The picture's length
# lies along the emitter's z, so the core has to turn it with the bike.
FLAT = {43: (0.952, 1.19)}
SAME_ROW = {1: 0, 6: 3, 7: 4, 56: 55, 59: 58, 16: 15, 12: 11}
TILTS_FROM = {11: (35, 36)}                             # (rooms to read a row's tilt in, when not all of FX's are unpacked)
# Rings on room 36's basin water, row 9's: (master id, copies, HCTP texture the colour comes from, texture name). HCTP
# presses its wave net down under each moving man; the wave runs out at 0.71 of a 5 unit square in 4 updates [C
# 0x29d990]. Ours is a flat ring picture that grows at that speed; its strength, its life and its width are a guess
RIPPLE = (235, 8, 'suimen', 'Hsuim001')
RING_SPEED, RING_LIFE = 5 * 0.7071 / 4, 24
# A press is only 0.03 to 0.06 deep (Drop 0x29c960) on points 5 apart: the mirrored picture shifts by a texel or three, no more
RING_LEVEL = 0.25
# The generator's sparks bounce off the floor (type 14, 0x193740: vx, vz x 0.7, vy x -0.7). 2011's particles know no floor, so
# what is left of them after it is a burst of its own from where they land: row -> master id, two of them side by side, as
# fx rows 100 + row and 200 + row, to be started with the row and never stopped (they end by themselves, BURST updates on)
BOUNCE, BURST = {48: 244, 49: 246, 50: 248}, 40
# HCTP blooms the whole picture while the generator is out (CDrawGlare, 160 updates): only the sparks are bright enough
# (over 237 of 255) to glow. Ours have it in their picture: HALO x as wide, the glow HALO_LEVEL at its middle
HALO, HALO_LEVEL = 8, 0.16
RING = (17, 18)                                         # (particle types that spray a flat ring round their axis)
SHOWER = 420                                            # the showers' placement type: the steam starts at them

# HCTP row (placement type < 100) -> (slot, effect, always) per room; 'row' = the next free
# copy of HCTP's own row (NATIVE; one per placed emitter). Rows left out: dead data (30 / 31 / 33 in 30, 51-53 in 31, 14 / 17 / 18 / 22
# in 33, 34's 25 / 26 outside the room), 36's tower sand 19 (the tower never falls). 36's water surface 9: its rings (RIPPLE).
FX = {
    30: {32: (3, 'row', 0), 34: (3, 'row', 0)},
    31: {45: (3, 'row', 0), 46: (3, 'row', 0), 47: (3, 'row', 0),   # generator smoke
         48: (3, 'row', 0), 49: (3, 'row', 0), 50: (3, 'row', 0),   # generator sparks
         55: (3, 'row', 0), 56: (3, 'row', 0), 58: (3, 'row', 0), 59: (3, 'row', 0),   # car crush / hit smoke
         57: (3, 'row', 0), 42: (3, 'row', 0), 43: (3, 'row', 0)},  # forklift / bike exhaust, the bike's marks
    32: {35: (3, 'row', 0), 36: (3, 'row', 0), 37: (3, 'row', 0),    # showers: water, steam, steam
         54: (3, 'row', 0), 60: (3, 'row', 0), 61: (3, 'row', 0), 62: (3, 'row', 0)},
    33: {13: (3, 'row', 0), 21: (3, 'row', 0),                      # taxi explosion smoke (the core adds GAME 210)
         23: (3, 'row', 0), 24: (3, 'row', 0), 25: (3, 'row', 0), 26: (3, 'row', 0),   # heli sparks, weapon hit
         38: (3, 'row', 0), 39: (3, 'row', 0)},                     # shop window glass / dust
    34: {40: (3, 'row', 0), 41: (3, 'row', 0)},                     # fire extinguisher
    # (rows 11 / 12, the spray, are parked 40 / 46 under the floor; HCTP moves them to a man in the water, and only room
    # 36 has the object that knows who is, 709: never seen in 35 - re_effects.md 16)
    35: {0: (3, 'row', 1), 1: (3, 'row', 1), 3: (3, 'row', 1), 6: (3, 'row', 1), 5: (3, 'row', 1),
         4: (3, 'row', 1), 7: (3, 'row', 1),
         15: (3, 'row', 0), 16: (3, 'row', 0)},                           # fountains (always), lion sand
}
FX[36] = {**FX[35], 11: (3, 'row', 0), 12: (3, 'row', 0)}


def _entry1(gm11, name):
    """{effect id: stored entry} of a GMGB entry's effect pack (entry 1) in the player's gm.pac"""
    _, _, pk = G.find(gm11, b'GMGB', name.encode())
    e = f.unbpe(dict(f.pach_read(pk))[1])
    return dict(f.pach_read(e))


def _pack(raw):
    try:
        return f.bpe_pack(raw)
    except ValueError:
        return f.bpe_encode(raw, compress=True)


def _texture_block(head, texs):
    n = len(texs)
    body, ents, at = b'', b'', 16 + 32 * n
    for name, dds in texs:
        ents += name.encode('latin-1').ljust(16, b'\0') + b'dds\0' + struct.pack('<III', len(dds), at + len(body), 0)
        body += dds
        body += b'\0' * (-len(body) % 16)
    return struct.pack('<I', n) + head[4:16] + ents + body


def share_table(raw, pairs):
    """a pack's entry 16000 with (copy id, master id) pairs added: u8 count, u8 0, count x 36 bytes {u16 0, u16 2, float id,
    float master, 24 x 0} - the loader (sub_82152F60 / sub_821525B8) gives a listed id its master's textures and
    skips an entry whose first u16 is not 0"""
    d = f.unbpe(raw)
    n = d[0] + len(pairs)
    if n > 255:
        raise SystemExit('too many effect copies')
    d = bytes([n, d[1]]) + d[2:2 + 36 * d[0]] + b''.join(struct.pack('<2H2f24x', 0, 2, a, b) for a, b in pairs)
    return _pack(d)


def _dds(img):
    """an HCTP particle texture (RGBA) -> DXT5 DDS, 64 x 64 at least"""
    from PIL import Image
    im = Image.fromarray(img, 'RGBA')
    k = max(1, 64 // max(im.size))
    if k > 1:
        im = im.resize((im.size[0] * k, im.size[1] * k), Image.BILINEAR)
    b = io.BytesIO()
    im.save(b, 'DDS', pixel_format='DXT5')
    return b.getvalue()


def _cmd(cmd, vals, start=0, end=0xFFFFFFFF, tex=None, extra=0):
    v = (tex.encode() + b'.tga').ljust(16, b'\0') if tex else b''
    v += struct.pack('<%df' % len(vals), *vals)
    return b'cmd_chk\0' + struct.pack('<4I', cmd, start, end, len(v) // 4) + v + struct.pack('<I', extra), extra, len(v)


# work memory a command keeps per particle (bytes; the loader's sums, re_effects.md 2.6)
CMD_MEM = {13: 4, 25: 4, 30: 4, 27: 8, 19: 4}


def write_prtc(blend, pool, cmds, tex, name=b'name[0]', tail=(0, 0, 0, 4, 0, 0, 0, 0, 0, 0), kind=0):
    """a one-layer 2011 particle script: blend 0 normal, 1 additive; cmds: [_cmd(..)]; kind 2: pictures turned in space
    (they need 64 bytes more a particle), 0: turned to the camera"""
    up = lambda n: (n + 15) & ~15   # noqa: E731
    ids = {struct.unpack_from('<I', c[0], 8)[0] for c in cmds}
    mem = sum(up(c[1]) for c in cmds) + sum(up(CMD_MEM.get(i, 0) * pool) for i in ids)
    size = 288 + 336 + 48 * len(cmds) + sum(c[2] for c in cmds) + 144 * pool + mem + 288 + 16 + (64 * pool if kind == 2 else 0)
    head = b'PRTC' + struct.pack('<22I', 0x600, size, 0x10001, 0, 0, 288, 336, 48, 48, 144, 104, 288, 16, 1, 1,
                                 len(cmds), pool, pool, pool, 1, 1, mem)
    root = b'rootchk\0' + struct.pack('<2I', kind, blend) + name.ljust(16, b'\0') + struct.pack('<12H', pool, len(cmds), *tail)
    return (head + root + b''.join(c[0] for c in cmds) + b'texture\0' + struct.pack('<I', 1) +
            b'tex_group'.ljust(20, b'\0') + (tex.encode() + b'.tga').ljust(16, b'\0'))


def particle_row(unpacked, row):
    """HCTP's ParticleData row (GM.PAC GMMC_GOBJ 101, 96 bytes)"""
    d = open(os.path.join(unpacked, 'gm', 'GMMC_GOBJ', '00101.bin'), 'rb').read()
    at = 16 + 96 * row
    return struct.unpack_from('<12h', d, at), struct.unpack_from('<18f', d, at + 24)


def row_tilts(unpacked, row):
    """the x turn (radians) of the row's placed emitters: HCTP sprays along +z, 2011 places an effect by yaw only. One
    value when all are the same, else one for each in their order (which fx_lines hands the copies out in)"""
    rooms = TILTS_FROM.get(row) or [r for r in FX if any(SAME_ROW.get(t, t) == row and FX[r][t][1] == 'row' for t in FX[r])]
    got = []
    for r in rooms:
        path = os.path.join(unpacked, 'bg', 'stg_00%d' % r, '50100', '10000.bin')
        if not os.path.exists(path):
            continue
        d = open(path, 'rb').read()
        for i in range(struct.unpack_from('<I', d, 0)[0]):
            t, _, rx = struct.unpack_from('<2hf', d, 0x10 + 0x20 * i + 12)
            t &= 0x7FFF
            if SAME_ROW.get(t, t) == row:
                got.append(round(rx, 3))
    if len(set(got)) > 1 and len(rooms) > 1 or not got:
        raise SystemExit(f'HCTP effect row {row}: placed at {len(set(got))} tilts')
    return got[:1] if len(set(got)) == 1 else got


def native_script(unpacked, row, a):
    """HCTP's particle row, tilted by a, as a 2011 script (HCTP: CParticleActiveParam InitParam / ActiveParam / FrameActive)"""
    import math
    tex, wait = NATIVE[row][3:]
    h, v = particle_row(unpacked, row)
    kind, _, blend, pool, tries, chance, life, _, _, radius, cone, _ = h
    _, speed, ax, ay, az, size, grow, spin, _, fin, fout, grav, frames = v[:13]
    d = (0.0, -math.sin(a), math.cos(a))
    half = math.radians(cone) / 2               # (GetEmitRandRotY: +- half the row's angle)
    mean = speed * (1 + math.cos(half)) / 2
    vel = [mean * d[0] + ax, mean * d[1] + ay, mean * d[2] + az]     # (the 'acceleration' is a steady drift)
    side = [abs(speed) * math.sin(half) * math.sqrt(max(0.0, 1 - c * c)) for c in d]
    fly = (0, 0, 0, 0)
    if kind in RING:                             # (GetEmitRandRotY of the circle class: 90 degrees off the axis +- half)
        if abs(abs(math.sin(a)) - 1) > 0.02:
            raise SystemExit(f'HCTP effect row {row}: a ring that does not lie flat')
        vel, side, fly = [ax, ay, az], [0.0, abs(speed) * math.sin(half), 0.0], (speed, 0, 360, 2)   # (2: round y)
    rate = tries * chance / 100.0                # births an update; 2011 draws whole ones: 0 +- k gives k / 4
    births = (round(rate), 0) if rate >= 0.75 else (0, max(1, round(rate * 4)))
    pool = min(pool, max(1, math.ceil(rate * life)))
    out = round(life * (1 - fout))
    end = wait + round(frames) if frames > 0 and row not in HELD else 0xFFFFFFFF
    if row in FLAT:                              # (HCTP's model at its size; ours is square: flat_picture)
        r = size * max(FLAT[row])
        return write_prtc(1 if blend else 0, pool, [
            _cmd(0, (births[0], births[1], life, 0, 0, 0, 0, 0), start=wait + 1, end=end),
            _cmd(22, (0,) * 8, tex=tex, extra=0x60),
            _cmd(21, (90, 0, 0, 0, 0, 0, 0, 0)),
            _cmd(13, (r, r, 0, 0, life, 0, 0, 0)),
            _cmd(2, (round(life * fin), out, 0, 0, 0, 0, 0, 0), extra=0x10)], tex, tail=(0, 0, 0, 4, 0, 0, 0, 0, 1, 0), kind=2)
    k = 2.5 * (HALO if row in BOUNCE else 1)     # HCTP's quad is 5 x size across, 2011's 2 x
    cmds = [_cmd(0, (births[0], births[1], life, 0) + fly, start=wait + 1, end=end),
            _cmd(22, (0,) * 8, tex=tex, extra=0x60),
            _cmd(20, vel + side + [0, 0]),
            _cmd(21, (0, 0, 0, 0, 0, 360, 0, 0)),
            _cmd(13, (k * size, k * (size + grow * life), 0, 0, life, 0, 0, 0)),
            _cmd(2, (round(life * fin), out, 0, 0, 0, 0, 0, 0), extra=0x10)]
    if grav:
        cmds.append(_cmd(1, (0, -grav, 0, 1, 0, 0, 0, 0)))
    if radius:
        cmds.append(_cmd(3, (radius, 0, 0, 0)))
    if abs(spin) >= 0.005:
        cmds.append(_cmd(5, (0, 180, 0, math.degrees(spin), 0, 0, 0, 0)))
    return write_prtc(1 if blend else 0, pool, cmds, tex)


def halo_picture(img, n=128):
    """a spark's picture 1 / HALO as wide in the middle of a soft glow in its brightest colour"""
    from PIL import Image
    w = n // HALO
    y, x = np.mgrid[0:n, 0:n] * 2.0 / (n - 1) - 1
    out = np.zeros((n, n, 4), np.uint8)
    out[..., :3] = img[..., :3].reshape(-1, 3)[img[..., 3].argmax()]
    out[..., 3] = np.round(255 * HALO_LEVEL * np.clip(1 - np.hypot(x, y), 0, 1) ** 2)
    s = np.array(Image.fromarray(img, 'RGBA').resize((w, w), Image.BILINEAR))
    at = slice((n - w) // 2, (n - w) // 2 + w)
    keep = s[..., 3] > out[at, at, 3]
    out[at, at][keep] = s[keep]
    return out


def bounce(unpacked, row, height, n=4000):
    """what row's sparks do from height over the floor on (HCTP's own numbers, tilt 0, no drift): -> (share that lands, mean
    update of it, its mean distance along the emitter's z, spread of it, mean velocity after it, its spread, updates left)"""
    import math
    rng = np.random.default_rng(1)
    h, v = particle_row(unpacked, row)
    speed, grav, life = v[1], v[11], int(h[6])
    th = math.radians(h[10]) / 2 * (rng.random(n) * 2 - 1)
    ph = rng.random(n) * 2 * math.pi
    vel = speed * np.stack([np.sin(th) * np.cos(ph), np.sin(th) * np.sin(ph), np.cos(th)], 1)
    t = (-vel[:, 1] - grav / 2 + np.sqrt((vel[:, 1] + grav / 2) ** 2 + 2 * grav * height)) / grav
    ok = t < life
    t, vel = t[ok], vel[ok]
    after = np.stack([0.7 * vel[:, 0], -0.7 * (vel[:, 1] + grav * t), 0.7 * vel[:, 2]], 1)
    return ok.mean(), t.mean(), (vel[:, 2] * t).mean(), np.hypot(vel[:, 0] * t, 0).std(), after.mean(0), after.std(0) * 1.7, (life - t).mean()


def bounce_script(unpacked, row, height, tex):
    h, v = particle_row(unpacked, row)
    share, t, _, wide, vel, side, left = bounce(unpacked, row, height)
    rate, life = h[4] * h[5] / 100.0 * share / 2, max(4, round(left))
    births = (round(rate), 0) if rate >= 0.75 else (0, max(1, round(rate * 4)))
    r = 2.5 * v[5] * HALO
    start = 1 + round(t)
    return write_prtc(1, max(1, math.ceil(rate * life)) + 8, [
        _cmd(0, (births[0], births[1], life, 0, 0, 0, 0, 0), start=start, end=start + BURST),
        _cmd(22, (0,) * 8, tex=tex, extra=0x60),
        _cmd(20, [float(x) for x in (*vel, *side)] + [0, 0]),
        _cmd(21, (0, 0, 0, 0, 0, 360, 0, 0)),
        _cmd(13, (r, r, 0, 0, life, 0, 0, 0)),
        _cmd(2, (0, round(life * v[10]), 0, 0, 0, 0, 0, 0), extra=0x10),
        _cmd(1, (0, -v[11], 0, 1, 0, 0, 0, 0)),
        _cmd(3, (float(wide), 0, 0, 0))], tex)


def flat_picture(img, half):
    """a FLAT row's picture on a square: as wide as the model is against its length, empty at the sides"""
    from PIL import Image
    n = 64
    w = round(n * half[0] / half[1])
    out = np.zeros((n, n, 4), np.uint8)
    out[:, (n - w) // 2:(n - w) // 2 + w] = np.array(Image.fromarray(img, 'RGBA').resize((w, n), Image.BILINEAR))
    return out


def ring_script(tex):
    """RIPPLE: a flat ring a birth, every fourth update or so, until it is stopped"""
    r = 3.0
    return write_prtc(1, RING_LIFE // 4 + 2, [
        _cmd(0, (0, 1, RING_LIFE, 0, 0, 0, 0, 0), start=1),
        _cmd(22, (0,) * 8, tex=tex, extra=0x60),
        _cmd(21, (90, 0, 0, 0, 0, 0, 0, 0)),
        _cmd(13, (r, r + RING_SPEED * RING_LIFE, 0, 0, RING_LIFE, 0, 0, 0)),
        _cmd(2, (2, RING_LIFE - 4, 0, 0, 0, 0, 0, 0), extra=0x10)], tex, tail=(0, 0, 0, 4, 0, 0, 0, 0, 1, 0), kind=2)


def ring_picture(img, n=128):
    """a soft ring in the mean colour of HCTP's water picture, RING_LEVEL as strong as that is itself"""
    a = img.reshape(-1, 4).astype(float)
    y, x = np.mgrid[0:n, 0:n] * 2.0 / (n - 1) - 1
    r = np.hypot(x, y)
    out = np.zeros((n, n, 4), np.uint8)
    out[..., :3] = np.round(a[:, :3].mean(0) * 255 / a[:, :3].mean(0).max())
    out[..., 3] = np.round(RING_LEVEL * a[:, 3].mean() * np.clip(1 - np.abs(r - 0.85) / 0.12, 0, 1) ** 2)
    return out


def picture(row, img):
    return flat_picture(img, FLAT[row]) if row in FLAT else halo_picture(img) if row in BOUNCE else img


def spark_place(unpacked, row):
    """the place of the one emitter of a BOUNCE row, room 31 (y down, the floor at 0)"""
    import hctp_props
    return next(p for _, t, p, _ in hctp_props.placements(os.path.join(unpacked, 'bg', 'stg_0031')) if t == row)


def build_pack(gm11, hctp_tex, unpacked, lines):
    """-> the stored GMGB entry 1 (PACH of BPE effect entries): 78PK's own and, of the NATIVE rows, their bounces and the rings, the ones
    the package's hctp.txt lines name ('fx' lines), each with the master that has its picture. (All of them in every package filled 2011's
    effect heap, 4 MB for all packs of a match: a crash at the load, 24 Dec.) hctp_tex: {HCTP texture name: RGBA array} (the rooms' texture banks); unpacked: hctp_unpack.py's folder"""
    pk = _entry1(gm11, '78PK')
    out = {i: b for i, b in pk.items() if i != 16000}
    pairs = []
    head = dict(f.pach_read(f.unbpe(_entry1(gm11, '78HW')[25])))[1]    # (a stock texture block, for its header)
    for row, (master, copies, hname, name, _) in NATIVE.items():
        if hname not in hctp_tex:
            raise SystemExit(f'HCTP texture {hname} not found')
        tilts = row_tilts(unpacked, row)
        prtc = native_script(unpacked, row, tilts[0])
        out[master] = _pack(f.pach_write([(0, prtc), (1, _texture_block(head, [(name, _dds(picture(row, hctp_tex[hname])))]))]))
        for k in range(1, copies + 1):
            copy = _pack(f.pach_write([(0, native_script(unpacked, row, tilts[(k - 1) % len(tilts)]))]))
            if master + k in out:
                raise SystemExit(f'effect id {master + k} taken')
            out[master + k] = copy
            pairs.append((master + k, master))
        if row in BOUNCE:
            prtc = bounce_script(unpacked, row, -spark_place(unpacked, row)[1], name)
            for k in range(2):
                if BOUNCE[row] + k in out:
                    raise SystemExit(f'effect id {BOUNCE[row] + k} taken')
                out[BOUNCE[row] + k] = _pack(f.pach_write([(0, prtc)]))
                pairs.append((BOUNCE[row] + k, master))
    master, copies, hname, name = RIPPLE
    if hname in hctp_tex:   # (rooms 35 / 36 have the picture)
        if any(master + k in out for k in range(copies + 1)):
            raise SystemExit('the rings\' effect ids are taken')
        prtc = ring_script(name)
        out[master] = _pack(f.pach_write([(0, prtc), (1, _texture_block(head, [(name, _dds(ring_picture(hctp_tex[hname])))]))]))
        for k in range(1, copies + 1):
            out[master + k] = _pack(f.pach_write([(0, prtc)]))
            pairs.append((master + k, master))
    if max(out) >= 255:
        raise SystemExit('effect ids must stay under 255')
    want = {int(w[3]) for w in map(str.split, lines) if w and w[0] == 'fx' and w[2] == '3'}
    if want - set(out):
        raise SystemExit('fx lines name effects that are not made: %s' % sorted(want - set(out)))
    pairs = [p for p in pairs if p[0] in want]
    keep = want | {m for _, m in pairs} | set(pk)
    out = {i: b for i, b in out.items() if i in keep}
    ents = sorted(out.items()) + [(16000, share_table(pk[16000], pairs))]
    return f.pach_write(ents)


def fx_lines(stage, room, dx, dz):
    """the room's 'fx' lines (2011 world places) for its placed HCTP emitters"""
    import math
    import hctp_props
    table = FX.get(room, {})
    nxt = {r: n[0] + 1 for r, n in NATIVE.items()}
    last = {r: n[0] + n[1] for r, n in NATIVE.items()}
    out = []
    placed = hctp_props.placements(stage)
    # (HCTP parks the shower's steam away from the showers and moves it to the shower it starts at: SetYugePos)
    showers = {r: [p for _, t, p, _ in placed if t == SHOWER] for r in (36, 37)}
    for _, t, pos, ry in placed:
        if t >= 100 or t not in table:
            continue
        slot, eff, always = table[t]
        if isinstance(eff, str):
            kind = SAME_ROW.get(t, t)
            if nxt[kind] > last[kind]:
                continue                         # (no copy left: HCTP's pool is bigger than ours)
            eff = nxt[kind]
            nxt[kind] += 1
        if showers.get(t):
            pos = showers[t].pop(0)
        p, a = hctp_props.to_2011(pos, ry, dx, dz)
        a = 0.0 if t in HELD else -a                 # (as the props are drawn: re_effects.md 7.4; the bike's rows get the
        #                                              bike's own turn, SetBikeParticle 0x229c50: written for one facing -z)
        out.append('fx %d %d %d %.2f %.2f %.2f %.4f %d' % (t, slot, eff, p[0], p[1], p[2], a, always))
        if t in BOUNCE:   # (where they land: on along the emitter's z, half to each side)
            _, _, far, wide, _, _, _ = bounce(os.path.dirname(os.path.dirname(os.path.normpath(stage))), t, -pos[1])
            for k, side in enumerate((-0.7 * wide, 0.7 * wide)):
                q = (pos[0] + far * math.sin(ry) + side * math.cos(ry), -0.5, pos[2] + far * math.cos(ry) - side * math.sin(ry))
                p, _ = hctp_props.to_2011(q, ry, dx, dz)
                out.append('fx %d 3 %d %.2f %.2f %.2f %.4f 0' % (100 * (k + 1) + t, BOUNCE[t] + k, p[0], p[1], p[2], a))
    if room == 36:   # (one line a man, by his slot 0-7: the core moves them. x, z: HCTP's surface, 80 each way)
        basins = [hctp_props.to_2011(pos, ry, dx, dz)[0] for _, t, pos, ry in placed if t == 9]
        for k in range(RIPPLE[1]):
            p = basins[k % len(basins)]
            out.append('fx 9 3 %d %.2f %.2f %.2f 0.0000 0' % (RIPPLE[0] + 1 + k, p[0], p[1], p[2]))
    return out


def hctp_textures(stages):
    """{name: RGBA} over the given HCTP stage folders' banks (the particle textures live in the rooms' banks)"""
    import hctp_fake56
    out = {}
    for st in stages:
        for k, v in hctp_fake56.texbank(st).items():
            out.setdefault(k, v)
    return out


if __name__ == '__main__':
    pac11, stage = sys.argv[1], sys.argv[2]
    unp = os.path.dirname(os.path.dirname(os.path.normpath(stage)))
    stages = [os.path.join(unp, 'bg', 'stg_00%d' % r) for r in range(30, 37)]
    room = int(os.path.basename(os.path.normpath(stage))[-2:])
    import build_room
    lines = fx_lines(stage, room, *build_room.ROOMS[room][:2])
    d = build_pack(os.path.join(pac11, 'gm.pac'), hctp_textures(stages), unp, lines)
    print('pack', len(d), 'bytes,', len(f.pach_read(d)), 'entries')
    if len(sys.argv) > 3:
        open(sys.argv[3], 'wb').write(d)
    print('\n'.join(lines))
