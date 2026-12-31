"""HCTP place sounds (stage 2 of re/re_audio.md): any HCTP sound effect (SE number + variant) of a backstage room
-> a WAV, from the player's own disc (SOUND.PAC, Sony HD/BD banks). Never committed.

Which bank [C LIST, L bank]: SE 100-162 = the room's bank B330 + (room - 30) (LIST parts 34-38: {se, variant,
program, ..., note}); SE 1-87 = the backstage fight bank BK2B (LIST part 21: the only generic list with SE 78 and
SE 33's variants 0-9, and BK2B the only bank with SE 33's ten splits). An SE a room's list lacks is silent in HCTP
(e.g. 66 fence: in no generic list) and is left out here too.

A list row's note (12 x (variant + 1) for variants, 60 for the room SEs) picks the program's splits (lo <= note <=
hi); every split that holds it is mixed (layered SEs, e.g. 33/6), each at note + the split's transpose - the sample's
base note, and at its program x split x sample volume [C data]. Almost all come out untransposed.

    py hctp_se.py <disc> <room> <out folder> <se>[.<variant>] ...   -> sounds/r<room>_se<se>_<variant>.wav each

    hctp.txt:  se <room> <se> <variant> <wav>            (audio.cpp PlaySe; 'sound' lines stay for fx.cpp)
               actse <2011 act> <HCTP frame> <se> <variant>   (from the act's op 192 keys: audio.cpp ActSounds)
"""
import array
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
sys.path.insert(0, HERE)

import hctp_echo  # noqa: E402  (the room's echo, written into each sample)
import hctp_sound as HS  # noqa: E402  (its chunk reader, PS-ADPCM decoder and WAV writer)

GENERIC_BANK, GENERIC_LIST = 'BK2B', 21

# Steps and falls by the floor (re_audio.md 14): an act's key plays in the material the man touches (byte 1 of the face's
# attribute, kept in the rooms' collision; the game reads it itself: audio.cpp Material), 1 on a plain floor; the ring
# mat's falls 11..16 are the hard floor's 33. The materials found on the faces of each room, less those without a row:
FLOOR_SE = (1, 2, 3, 33)
FLOOR_MATERIALS = {30: (1, 2, 9), 31: (1, 9), 32: (1,), 33: (1,), 34: (1, 2), 35: (1, 6), 36: (1, 6)}


# The samples the core plays looped: motorbike, forklift, helicopter (rides.cpp, room31.cpp, room33.cpp).
LOOPED = (148, 150, 159)


def act_sounds(room, want):
    """{(se, variant)} an act's keys name -> {(se, variant)} the game asks for in that room: write a sample for each.
    (Variant 0 too: HCTP plays it on a material without a sample of its own, as room 30's 8. Room code's own sounds keep their variant: don't pass them here.)"""
    out = set()
    for se, var in want:
        se = 33 if 11 <= se <= 16 else se
        out |= {(se, m) for m in (0,) + FLOOR_MATERIALS[room]} if se in FLOOR_SE else {(se, var)}
    return out


def _entries(disc):
    h = disc.read('PAC/SOUND.PAC', 0, 0x4000)
    ents, off = {}, 0x808
    while h[off:off + 4] != bytes(4) and off < 0x4000:
        sec, sz = struct.unpack_from('<HH', h, off + 4)
        ents[h[off:off + 4].decode('latin-1').strip()] = (0x4000 + sec * 0x800, sz * 0x100)
        off += 8
    return ents


class Sounds:
    """the SE lists and the banks one room needs"""

    def __init__(self, disc, room):
        import hctp_unpack
        self.disc, self.room = disc, room
        ents = _entries(disc)
        o, s = ents['LIST']
        lists = dict(hctp_unpack.pac(disc.read('PAC/SOUND.PAC', o, s)))
        self.rows = {}   # (se, variant) -> (bank name, program, note)
        for part, bank in ((GENERIC_LIST, GENERIC_BANK), (34 + room - 30, 'B%d' % (300 + room))):
            v = lists.get(part, b'')
            for i in range(8, len(v) - 7, 8):
                se, var, prg, _, note, _ = struct.unpack_from('<HBBHBB', v, i)
                if se:
                    self.rows.setdefault((se, var), (bank, prg if bank == GENERIC_BANK else se - 100, note))
        self.banks = {}
        for name in {b for b, _, _ in self.rows.values()}:
            if name in ents:
                o, s = ents[name]
                p = dict(hctp_unpack.pac(disc.read('PAC/SOUND.PAC', o, s)))
                if 0 in p and 1 in p and p[0][:8] == b'IECSsreV':
                    self.banks[name] = (p[0], p[1])

    def row_var(self, se, var):
        """the list row HCTP plays for (se, variant): GetSfxInfo (0x1acb70) scans the list from its end and takes the
        first row of that SE whose variant is the asked one OR 0 (a variant-0 row stands for every material) [C]
        -> the variant of that row, or None (silent in HCTP)"""
        if (se, var) in self.rows:
            return var
        return 0 if (se, 0) in self.rows else None

    def has(self, se, var=0):
        v = self.row_var(se, var)
        return v is not None and self.rows[(se, v)][0] in self.banks

    def pcm(self, se, var=0):
        """-> (16-bit mono PCM bytes, rate) or None: dry; self.send = the sample's echo switches (1 left, 2 right)"""
        self.send = 0
        v = self.row_var(se, var)
        r = self.rows.get((se, v)) if v is not None else None
        if not r or r[0] not in self.banks:
            return None
        hd, bd = self.banks[r[0]]
        p0, prog = HS._chunk(hd, b'gorP')
        s0, sets = HS._chunk(hd, b'tesS')
        m0, smpl = HS._chunk(hd, b'lpmS')
        v0, vagi = HS._chunk(hd, b'igaV')
        k, note = r[1], r[2]
        if not 0 <= k < len(prog) or prog[k] < 0:
            return None
        po = p0 + prog[k]
        n = hd[po + 4]
        starts = sorted(struct.unpack_from('<I', hd, v0 + o)[0] for o in vagi if o >= 0)
        layers = []   # (samples, step per output sample, gain)
        rate = None
        for i in range(n):
            q = po + struct.unpack_from('<I', hd, po)[0] + 20 * i
            st, lo, _, hi = struct.unpack_from('<HBBB', hd, q)   # (set, range low, crossfade, range high)
            if not lo <= note <= hi or st >= len(sets) or sets[st] < 0:
                continue
            so = s0 + sets[st]
            sm = struct.unpack_from('<H', hd, so + 4)[0]
            if hd[so + 3] == 0 or sm >= len(smpl) or smpl[sm] < 0:
                continue
            mo = m0 + smpl[sm]
            off, rt = struct.unpack_from('<IH', hd, v0 + vagi[struct.unpack_from('<H', hd, mo)[0]])
            end = next((x for x in starts if x > off), None)
            pc = array.array('h', HS.adpcm(bd, off, end))
            if not pc:
                continue
            rate = rate or rt
            self.send |= hd[mo + 41] >> 2 & 3
            # the split's transpose against the sample's base note, and the program / split / sample volumes [C data]
            semi = note + struct.unpack_from('<b', hd, q + 18)[0] - hd[mo + 11]
            layers.append((pc, rt / rate * 2 ** (semi / 12), hd[po + 6] * hd[q + 16] * hd[mo + 16] / 127.0 ** 3))
        if not layers:
            return None
        mix = [0.0] * max(int(len(pc) / step) for pc, step, _ in layers)
        for pc, step, gain in layers:
            last = len(pc) - 1
            for k2 in range(int(len(pc) / step)):
                t = k2 * step
                a = int(t)
                b = pc[min(a + 1, last)]
                mix[k2] += (pc[a] + (b - pc[a]) * (t - a)) * gain
        return array.array('h', (max(-32768, min(32767, int(v))) for v in mix)).tobytes(), rate

    def write(self, se, var, out_dir, rel='sounds'):
        """-> the hctp.txt line 'se <room> <se> <variant> <wav>' (audio.cpp) or None. Per room, because the same SE
        number is another sample in each room's bank (a world holds several rooms), and has that room's echo in it."""
        got = self.pcm(se, var)
        if not got:
            return None
        var = self.row_var(se, var)   # (a material with no row of its own plays the variant-0 row: written as that)
        os.makedirs(os.path.join(out_dir, rel), exist_ok=True)
        name = 'r%d_se%d_%d.wav' % (self.room, se, var)
        pcm = hctp_echo.apply(self.disc, self.room, got[0], got[1], se in LOOPED, self.send)
        HS.write_wav(os.path.join(out_dir, rel, name), pcm, got[1])
        return 'se %d %d %d %s/%s' % (self.room, se, var, rel, name)


# HCTP's own weapons (the _hctp_weapons folders): their hit and drop sound (WPON/PROP, re_weapons.md 2). The cart and the
# motorbike are ridden there; the core plays those (rides.cpp).
WEAPON_SE = {'hctp_can': (84, 79), 'hctp_chair': (84, 79), 'hctp_lid': (84, 79), 'hctp_hubcap': (84, 79),
             'hctp_bat': (83, 72), 'hctp_display': (83, 76), 'hctp_extinguisher': (74, 158), 'hctp_tv': (86, 77),
             'hctp_lockerdoor': (127, 128), 'hctp_box': (117, 117), 'hctp_barrel': (116, 116),
             'hctp_hammer': (80, 74), 'hctp_pipe': (80, 78)}
# A man walking with these is heard (classes 3, 11, 16: the armed walk's SE 2, re_audio.md 22); with any other he is not.
WEAPON_STEPS = {'hctp_chair', 'hctp_lid', 'hctp_lockerdoor', 'hctp_hubcap'}


def weapon_lines(disc, rooms, out_dir):
    """-> the hctp.txt lines 'wepse <weapon folder> <hit se> <drop se> [steps]' and the 'se' lines of their samples, for
    every room of the mod that has them (each with its own echo; audio.cpp takes another room's when the room it is in
    has none)."""
    out = ['wepse %s %d %d%s' % (n, h, d, ' steps' * (n in WEAPON_STEPS)) for n, (h, d) in sorted(WEAPON_SE.items())]
    for room in rooms:
        S = Sounds(disc, room)
        out += [l for se in sorted({x for v in WEAPON_SE.values() for x in v}) for l in [S.write(se, 0, out_dir)] if l]
    return out


if __name__ == '__main__':
    import discfs
    with discfs.open(sys.argv[1]) as d:
        s = Sounds(d, int(sys.argv[2]))
        for a in sys.argv[4:]:
            se, _, var = a.partition('.')
            print(s.write(int(se), int(var or 0), sys.argv[3]) or 'sound %s: silent in HCTP (no list row / bank)' % a)
