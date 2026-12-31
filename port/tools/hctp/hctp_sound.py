"""HCTP room sounds (SOUND.PAC room banks B330-B334) -> WAV files for the sounds 2011 has no match for
(re/re_effects.md 1.6 / 3). Built on the player's machine from the player's own HCTP disc.

A room bank is a PAC of 3: 0 = Sony HD (IECS chunks Vers, Head, Vagi, Smpl, Sset, Prog), 1 = BD (PS-ADPCM samples),
2 = SQ. Sound effect n plays program n - 100 [C: B330's programs 1, 2, 14-20, 24, 43, 44, 61, 62 are its SEs 101 ..
162]; program -> its first split's sample set -> the set's first sample -> that sample's VAG (BD offset, rate). The
sample is written at its own rate (the split and the sample both sit on note 60, so the SE plays at the sample's
pitch) [L: from B330's data, not the sound driver].

    hctp.txt: sound <HCTP SE> <wav file in the mod>      (the core plays it with HostSoundStart)

    py hctp_sound.py <disc image> <out folder> [room ...]   -> every room's own sounds as se<n>.wav
"""
import os
import struct
import sys
import wave

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

# room -> the SEs it uses that 2011 has no sound for (re_effects.md 3): steam hiss (valves), treadmill, sandbag,
# helicopter rotor. The rest map to 2011's own cues / events (that table is the core's).
OWN = {30: [162], 32: [135, 138], 33: [159]}

_COEF = ((0, 0), (60, 0), (115, -52), (98, -55), (122, -60))


def banks(disc, rooms):
    """{room: (HD bytes, BD bytes)} from SOUND.PAC (its named entries: name4, u16 sector, u16 size / 0x100)"""
    import hctp_unpack
    h = disc.read('PAC/SOUND.PAC', 0, 0x4000)
    ents, off = {}, 0x808
    while h[off:off + 4] != bytes(4) and off < 0x4000:
        sec, sz = struct.unpack_from('<HH', h, off + 4)
        ents[h[off:off + 4].decode('latin-1')] = (0x4000 + sec * 0x800, sz * 0x100)
        off += 8
    out = {}
    for r in rooms:
        name = 'B%d' % (300 + r)
        if name not in ents:
            continue
        o, s = ents[name]
        parts = dict(hctp_unpack.pac(disc.read('PAC/SOUND.PAC', o, s)))
        if 0 in parts and 1 in parts and parts[0][:8] == b'IECSsreV':
            out[r] = (parts[0], parts[1])
    return out


def _chunk(hd, tag):
    i = hd.find(b'IECS' + tag)
    if i < 0:
        raise ValueError('no %s chunk' % tag)
    n = struct.unpack_from('<I', hd, i + 12)[0] + 1
    return i, struct.unpack_from('<%di' % n, hd, i + 16)


def vag_of(hd, se):
    """-> (BD offset, rate, end offset or None) of SE se's sample, or None"""
    p0, prog = _chunk(hd, b'gorP')
    k = se - 100
    if not 0 <= k < len(prog) or prog[k] < 0:
        return None
    po = p0 + prog[k]
    if hd[po + 4] == 0:       # (no split: the program is empty - room 32's treadmill SE 135)
        return None
    split = po + struct.unpack_from('<I', hd, po)[0]
    sset = struct.unpack_from('<H', hd, split)[0]
    s0, sets = _chunk(hd, b'tesS')
    so = s0 + sets[sset]
    sample = struct.unpack_from('<H', hd, so + 4)[0]
    m0, smpl = _chunk(hd, b'lpmS')
    if hd[so + 3] == 0 or sample >= len(smpl) or smpl[sample] < 0:
        return None
    vag = struct.unpack_from('<H', hd, m0 + smpl[sample])[0]
    v0, vagi = _chunk(hd, b'igaV')
    off, rate = struct.unpack_from('<IH', hd, v0 + vagi[vag])
    starts = sorted(struct.unpack_from('<I', hd, v0 + o)[0] for o in vagi if o >= 0)
    end = next((s for s in starts if s > off), None)
    return off, rate, end


def adpcm(bd, off, end=None):
    """PS-ADPCM from off to its end flag (or end) -> 16-bit PCM bytes"""
    out = bytearray()
    s1 = s2 = 0
    p = off
    while p + 16 <= len(bd) and (end is None or p < end):
        pf, flags = bd[p], bd[p + 1]
        shift, filt = pf & 0x0F, min(pf >> 4, 4)
        c1, c2 = _COEF[filt]
        for b in bd[p + 2:p + 16]:
            for nib in (b & 0x0F, b >> 4):
                v = (nib - 16 if nib >= 8 else nib) << 12
                v = (v >> shift) + ((s1 * c1 + s2 * c2) >> 6)
                v = max(-32768, min(32767, v))
                s2, s1 = s1, v
                out += struct.pack('<h', v)
        p += 16
        if flags & 1 and p > off + 16:
            break
    return bytes(out)


def write_wav(path, pcm, rate):
    with wave.open(path, 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm)


def export(hd, bd, ses, out_dir, rel='sounds'):
    """-> hctp.txt 'sound' lines; the WAVs written into out_dir/rel"""
    lines = []
    for se in ses:
        v = vag_of(hd, se)
        if not v:
            print('sound %d: not in the bank' % se, file=sys.stderr)
            continue
        pcm = adpcm(bd, v[0], v[2])
        if not pcm:
            continue
        os.makedirs(os.path.join(out_dir, rel), exist_ok=True)
        write_wav(os.path.join(out_dir, rel, 'se%d.wav' % se), pcm, v[1])
        lines.append('sound %d %s/se%d.wav' % (se, rel, se))
    return lines


if __name__ == '__main__':
    import discfs
    rooms = [int(r) for r in sys.argv[3:]] or sorted(OWN)
    with discfs.open(sys.argv[1]) as d:
        for r, (hd, bd) in banks(d, rooms).items():
            print(r, export(hd, bd, OWN.get(r, []), sys.argv[2]))
