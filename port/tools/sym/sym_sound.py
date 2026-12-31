"""SYM (SmackDown! Shut Your Mouth, PS2) backstage sound -> the files and hctp.txt lines of a room mod (re/re_sym_audio.md).

    music ../_sym_music vol=1.000                          the match's song (sym_music.py; one folder for all rooms)
    amb <room> audio/bed<se>.wav vol=1.00                  the stage's bed, a seamless loop
    amb <room> audio/env<se>.mp3 vol=1.00                  a street sound every N seconds, as a long loop (a layer)
    amb 0 audio/winner_cheer.wav vol=1.00                  the crowd in the winner's scene after the match, a loop
    se <room> <se> <variant> sounds/<bank>_<n>.wav [...]   place sounds; more files = SYM's random picks (the core takes the first)
    actse <act> <frame> <se> <variant>                     the sound keys of the acts named in actsrc.txt
    wepse <weapon> <hit SE> <drop SE>                      a weapon's sounds (WPON/PROP), by its mod's folder
    doorse=on                                              SYM plays the leaving man's act sounds [C: GameSE 0x1d5420]

SYM's sounds are little sequences (Sony SQ) played on a sample bank (HD + BD): SE.PAC group SND, banks BK0 .. BK18, and the
table BLT: (SE, floor material, place type) -> bank, sequences. All of it is rendered here from the player's disc.

    py sym_sound.py <disc image> <room mod folder> [--rooms 120,133] [--shared <music folder>] [--vgmstream exe] [--cheer]
    from build_room.py:  sym_sound.apply(disc, mod_folder, rooms=[133], unpacked=<folder>)

Run as often as wanted: only the lines above are replaced in hctp.txt. actsrc.txt in the mod (optional, by the room builder):
    <mod act key> <motion bank file, relative to unpacked: m/APP.bin or bg/stg_0133/50102.bin> <SYM act id> <variant x> [<y> [<first frame>]]
(y: 0 for a wrestler's act; in a stage's own bank the number of the object it belongs to; first frame: the disc's frame our clip begins at, for a clip cut at its start:
the keys are counted from there, those before it are left out)
"""
import array
import os
import shutil
import struct
import subprocess
import sys
import wave

os.environ.setdefault('OPENBLAS_NUM_THREADS', '1')   # (numpy reserves 480 MB for its threads otherwise; none are used here)
import numpy as np  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import hctp_sound as HS  # noqa: E402  (its chunk reader and PS-ADPCM decoder)
import hctp_unpack as U  # noqa: E402
import sym_music  # noqa: E402

SE_PAC = 'PAC/SE.PAC'
UPDATES = 60.0              # (SYM's updates a second)
SE_GAIN = 11.9              # (dB: the core plays place sounds at 0.254 for HCTP's mix; SYM has music and sounds equal)
BED_SECONDS = 60.0          # (a bed's loop is repeated to this length: fewer seams)
KINDS = ('music', 'amb', 'se', 'actse', 'doorse=on', 'doorse=off', 'wepse')

# stage -> place type (effectType 0x397560) and the banks a match loads beside 0, 2, 11 (BlockSeqLoad 0x1c45a0) [C]
PLACE = {22: 3, 24: 3, 34: 3, 36: 3, 25: 2, 27: 2, 23: 1, 26: 1, 28: 1, 29: 1}
BANKS = {0: (0, 2, 8, 11)}   # (0: the winner's scene, BlockSeqLoad(5); no room is stage 0)
for _s in (20, 22, 24, 26, 34, 36, 38):
    BANKS[_s] = (0, 2, 11, 14, 4)
BANKS[38] += (17,)
for _s in (25, 27, 30, 31, 32, 33, 37):
    BANKS[_s] = (0, 2, 11, 15, 5)
for _s in (23, 28, 29):
    BANKS[_s] = (0, 2, 11, 16, 6)
# the EnvSE classes [C]: stage -> (bed, ((SE, every N updates), ...))
STREET = ((185, 3600), (186, 1200), (192, 4500))
ENV = {20: (173, ()), 22: (173, STREET), 24: (173, STREET), 34: (173, STREET), 36: (173, STREET), 38: (173, STREET),
       26: (173, ((186, 3600),)), 25: (175, ((197, 2400),)), 30: (175, ()), 31: (175, ()), 37: (175, ()), 32: (175, ()),
       33: (175, ()), 27: (None, ()), 28: (None, ()), 29: (178, ((115, 900),)), 23: (180, ())}
# sounds the stage's own code starts and stops [C]: the train, the sprinkler and the alarm; cars and bikes are objects
CODE_SE = {23: (188, 189, 190, 191), 27: (194, 195, 99), 
           **{_s: (106, 107, 162, 167, 203) for _s in (22, 24, 26, 34, 36, 38)}}
CEILING = 32767 / 0.625     # (a sound leaves SYM's driver at 0x2800 / 0x3fff: louder sums are cut off there by the PS2 too [L])
CHEER = 56                  # (the winner's scene: DoramockEventView::FirstProcess 0x351188 plays it once as the scene starts; bank 8, a loop [C])
SNOW = (34, 36)             # (a plain floor is material 10 there: GameSE 0x1d5420)
FLOORS = {27: (2,), 28: (2,), 29: (2, 9)}   # (materials on the stages' faces beside the plain floor, 1 [D])
FOOT_SE = (1, 2, 3, 33)
EXIT_SE = (46, 101, 102)   # (the exit acts' other keys: the start of the walk, the door opening and shutting [D])
CART = 10                   # (driven by the core, no weapon there: its line says 'cart'; older builds skip it and play 32)
SE_OP = 192
PIECE = 1 << 17             # (samples worked on at a time)


# ------------------------------------------------------------------------------------------------ sequences

def parse_sq(q):
    """a Sony SQ -> (ticks per quarter, [(tick, kind, channel, data)]); kind 8-14 as MIDI, 'tempo'"""
    i = q.find(b'IECSidiM')
    p = i + 0x1A
    ppq = struct.unpack_from('<H', q, p - 2)[0]
    out, t, st, nodelta = [], 0, 0, False
    while p < len(q):
        if not nodelta:
            v = 0
            while p < len(q):
                b = q[p]
                p += 1
                v = v << 7 | b & 127
                if b < 128:
                    break
            t += v
        nodelta = False
        if p >= len(q):
            break
        if q[p] & 0x80:
            st = q[p]
            p += 1
        if st == 0xFF:
            if p + 1 >= len(q) or q[p] == 0x2F:
                break
            ty, n = q[p], q[p + 1]
            if ty == 0x51:
                out.append((t, 'tempo', 0, int.from_bytes(q[p + 2:p + 2 + n], 'big')))
            p += 2 + n
            continue
        n = {8: 1, 9: 2, 10: 2, 11: 2, 12: 1, 13: 1, 14: 2}.get(st >> 4)
        a = list(q[p:p + n]) if n else []
        if not n or len(a) < n:
            break
        p += n
        if a[-1] & 0x80:   # (the next event follows at once: no delta byte)
            nodelta = True
            a[-1] &= 0x7F
        out.append((t, st >> 4, st & 15, a))
    return ppq, out


def timeline(q, turns=4):
    """-> (events with times in seconds, the loop's turns laid out one after the other; (start, length) of a turn or None)"""
    ppq, ev = parse_sq(q)
    first = last = None
    for i, (t, k, ch, a) in enumerate(ev):   # (CC 99 = 0: loop start; CC 99 = 1: loop end)
        if k == 11 and a[0] == 99:
            if a[1] == 0 and first is None:
                first = i
            elif a[1] == 1:
                last = i
    if first is None or last is None or last <= first or ev[last][0] <= ev[first][0]:
        seq, loop = ev, None
    else:
        t0, n = ev[first][0], ev[last][0] - ev[first][0]
        body = [e for e in ev[first:last + 1]]
        seq = ev[:first] + [(t + n * k, a, b, c) for k in range(turns) for t, a, b, c in body]
        loop = (t0, n)
    out, sec, tick, us = [], 0.0, 0, 500000
    marks = {}
    for t, k, ch, a in seq:
        if loop:
            for m in range(turns + 1):
                x = loop[0] + m * loop[1]
                if tick <= x <= t and m not in marks:
                    marks[m] = sec + (x - tick) * us / 1e6 / ppq
        sec += (t - tick) * us / 1e6 / ppq
        tick = t
        if k == 'tempo':
            us = a
        else:
            out.append((sec, k, ch, a))
    return out, ((marks[turns - 1], marks[turns] - marks[turns - 1]) if loop else None), sec


# ------------------------------------------------------------------------------------------------ the sample player

class Bank:
    """HD (programs, splits, samples) + BD (PS-ADPCM)"""

    def __init__(self, hd, bd, sq):
        self.hd, self.bd, self.sq = hd, bd, dict(U.pac(sq))
        self.p0, self.prog = HS._chunk(hd, b'gorP')
        self.s0, self.sets = HS._chunk(hd, b'tesS')
        self.m0, self.smpl = HS._chunk(hd, b'lpmS')
        self.v0, self.vagi = HS._chunk(hd, b'igaV')
        self.starts = sorted(struct.unpack_from('<I', hd, self.v0 + x)[0] for x in self.vagi if x >= 0)
        self.cache = {}

    def sample(self, vag):
        """-> (PCM, rate, loop start in samples or None)"""
        if vag not in self.cache:
            off, rate = struct.unpack_from('<IH', self.hd, self.v0 + self.vagi[vag])
            end = next((x for x in self.starts if x > off), len(self.bd))
            pcm = np.array(array.array('h', HS.adpcm(self.bd, off, end)), float)
            loop, b = None, off
            while b + 16 <= end:
                if self.bd[b + 1] & 4 and loop is None:
                    loop = (b - off) // 16 * 28
                if self.bd[b + 1] & 1 and b > off:
                    if not self.bd[b + 1] & 2:
                        loop = None
                    break
                b += 16
            self.cache[vag] = (pcm, rate, loop)
        return self.cache[vag]

    def voices(self, prog, note, vel):
        """[(PCM, samples a second, loop, gain left, gain right, attack s, release s)] of a key"""
        if not 0 <= prog < len(self.prog) or self.prog[prog] < 0:
            return []
        hd, po, out = self.hd, self.p0 + self.prog[prog], []
        for i in range(hd[po + 4]):
            q = po + struct.unpack_from('<I', hd, po)[0] + hd[po + 5] * i
            st, lo, _, hi = struct.unpack_from('<HBBB', hd, q)
            if not lo <= note <= hi or st >= len(self.sets) or self.sets[st] < 0:
                continue
            so = self.s0 + self.sets[st]
            for z in range(hd[so + 3]):
                sm = struct.unpack_from('<H', hd, so + 4 + 2 * z)[0]
                if sm >= len(self.smpl) or self.smpl[sm] < 0:
                    continue
                mo = self.m0 + self.smpl[sm]
                if not hd[mo + 2] <= vel <= hd[mo + 4]:
                    continue
                pcm, rate, loop = self.sample(struct.unpack_from('<H', hd, mo)[0])
                tr = [struct.unpack_from('<b', hd, x)[0] for x in (po + 8, q + 18)]
                cents = [struct.unpack_from('<b', hd, x)[0] for x in (po + 9, q + 19, mo + 12)]
                semi = note + sum(tr) - hd[mo + 11] + sum(cents) / 128.0
                g = hd[po + 6] * hd[q + 16] * hd[mo + 16] / 127.0 ** 3 * vel / 127.0
                pan = sum(hd[x] - 64 for x in (po + 7, q + 17, mo + 13))
                a1, a2 = struct.unpack_from('<HH', hd, mo + 18)
                if a1 & 15 != 15 or a2 >> 6 & 0x7F != 0x7F:
                    print('note: a sample with a decay or sustain slope (%04x %04x): played flat' % (a1, a2), file=sys.stderr)
                out.append((pcm, rate * 2 ** (semi / 12), loop, g, pan, attack(a1), release(a2)))
        return out


def attack(a1):
    r = a1 >> 8 & 0x7F
    s, step = r >> 2, 7 - (r & 3)
    t = 32768.0 / (step << max(0, 11 - s)) * (1 << max(0, s - 11)) / 48000
    return t * 1.75 if a1 & 0x8000 else t


def release(a2):
    s = a2 & 31
    return 32768.0 / (8 << max(0, 11 - s)) * (1 << max(0, s - 11)) / 48000


def resample(x, step, n):
    """n samples of x read at step: x made 4 times finer by its spectrum, then straight lines"""
    if abs(step - 1) < 1e-4:
        return np.concatenate([x[:n], np.zeros(max(0, n - len(x)))])
    size = 1 << int(np.ceil(np.log2(len(x) + 64)))
    s = np.fft.rfft(x, size)
    if step > 1:
        s[int(len(s) / step):] = 0
    fine = np.fft.irfft(np.concatenate([s, np.zeros(2 * size + 1 - len(s))]), 4 * size) * 4
    del s
    fine, out = fine[:4 * len(x)], np.zeros(n)
    for i in range(0, n, PIECE):   # (in pieces: memory)
        at = np.arange(i, min(i + PIECE, n)) * step * 4
        a, b = int(at[0]), min(int(at[-1]) + 2, len(fine))
        if a < b:
            out[i:i + len(at)] = np.interp(at, np.arange(a, b), fine[a:b], right=0.0)
    return out


def render(bank, q):
    """a sequence -> (samples n x 2, rate, looped?): a looped one is one steady turn of its loop"""
    ev, loop, end = timeline(q)
    ch = [dict(prog=0, vol=127, exp=127, pan=64, bend=0, on={}) for _ in range(16)]
    notes = []      # [start, end, channel, voices, curve]
    for t, k, c, a in ev:
        C = ch[c]
        if k == 12:
            C['prog'] = a[0]
        elif k == 9 and a[1]:
            v = bank.voices(C['prog'], a[0], a[1])
            old = C['on'].pop(a[0], None)
            if old:
                old[1] = t
            n = [t, None, c, v]
            notes.append(n)
            C['on'][a[0]] = n
        elif k == 8 or k == 9:
            n = C['on'].pop(a[0], None)
            if n:
                n[1] = t
    top = max([v[1] for n in notes for v in n[3]] or [22050])
    rate = 22050 if top <= 22100 else 32000 if top <= 32100 else 44100
    stop = loop[0] + loop[1] if loop else end
    tail = 0 if loop else 8.0     # (a one-shot rings to its end; silence is cut below)
    size = int((stop + tail) * rate) + 2
    curves = {}
    for c in range(16):           # (each channel's volume x expression and pan over time)
        g, p = [(0.0, 1.0)], [(0.0, 0.0)]
        vol = ex = 127
        for t, k, cc, a in ev:
            if cc == c and k == 11 and a[0] in (7, 11):
                vol, ex = (a[1], ex) if a[0] == 7 else (vol, a[1])
                g.append((t, vol * ex / 127.0 ** 2))
            elif cc == c and k == 11 and a[0] == 10:
                p.append((t, a[1] - 64.0))
        curves[c] = (np.array(g), np.array(p))
    out = np.zeros((size, 2))
    for t, e, c, vs in notes:
        for pcm, rt, lp, g, pan, at, rel in vs:
            i0 = int(round(t * rate))
            if i0 >= size or not len(pcm):
                continue
            n = size - i0
            if e is not None and lp is not None:
                n = min(n, int((e - t + rel) * rate) + 1)
            step = rt / rate
            need = int(n * step) + 2
            x = pcm
            if lp is not None and need > len(pcm):
                body = pcm[lp:]
                x = np.concatenate([pcm] + [body] * ((need - len(pcm)) // len(body) + 1))[:need]
            else:
                n = min(n, int(len(pcm) / step) + 1)
            y = resample(x, step, n)
            tt = np.arange(len(y)) / rate
            env = np.minimum(1.0, tt / max(at, 1e-6)) if at > 1.0 / rate else np.ones(len(y))
            if e is not None:
                env = env * np.clip(1.0 - (tt - (e - t)) / max(rel, 1e-6), 0.0, 1.0)
            gc, pc = curves[c]
            tm = t + tt
            y = y * env * g * gc[np.searchsorted(gc[:, 0], tm, 'right') - 1, 1]
            pp = np.clip(pan + pc[np.searchsorted(pc[:, 0], tm, 'right') - 1, 1], -64, 63)
            out[i0:i0 + len(y), 0] += y * np.where(pp > 0, 1 - pp / 63.0, 1.0)
            out[i0:i0 + len(y), 1] += y * np.where(pp < 0, 1 + pp / 64.0, 1.0)
    if loop:
        a = int(round(loop[0] * rate))
        return out[a:a + int(round(loop[1] * rate))], rate, True
    live = np.nonzero(np.abs(out).max(axis=1) > 2.0)[0]
    return out[:live[-1] + 1 if len(live) else 0], rate, False


# ------------------------------------------------------------------------------------------------ the disc's tables

class Sounds:
    def __init__(self, disc):
        self.disc = disc
        self.ents = U.dpac(disc.read(SE_PAC, 0, 0x4000) + bytes(64))
        b = U.pac(self._get('BLT '))[0][1]
        self.rows = [struct.unpack_from('<HHhH2I16H', b, 48 * i) for i in range(len(b) // 48)]
        self.banks, self.done, self.made = {}, {}, {}   # (made: files of this run, copied for the next room)

    def _get(self, name):
        o, s = self.ents[('SND', name)]
        return self.disc.read(SE_PAC, o, s)

    def bank(self, n):
        if n not in self.banks:
            p = dict(U.pac(self._get(('BK%d' % n).ljust(4))))
            self.banks[n] = Bank(p[0], p[1], p[2])
        return self.banks[n]

    def find(self, stage, se, material):
        """GetBankDef 0x1d5720 + GetSearchSE 0x1d5900 -> (bank, [sequence, ...: the random picks]) or None (silent)"""
        if material and 11 <= se <= 16:   # (ChangeSE 0x1d5c00)
            se = 33
        if material and se in (22, 24):
            se = 0
        r = next((r for r in self.rows if r[0] == se and r[2] in BANKS.get(stage, (0, 2, 11))), None)
        if not r:
            return None
        cells, var = r[4] | r[5] << 32, r[6:]
        if not r[3] >> material & 1:
            if not r[3] & 1:
                return None
            material = 0
        place = PLACE.get(stage, 0)
        if not cells >> (4 * material + place) & 1:
            if not cells >> (4 * material) & 1:
                return None
            place = 0
        n = r[1]
        for m in range(16):
            for p in range(4):
                have = var[m] >> (4 * p) & 15 if r[3] >> m & 1 and cells >> (4 * m + p) & 1 else 0
                count = bin(have).count('1')
                if (m, p) == (material, place):
                    return (r[2], [n + i for i in range(max(count, 1))])
                n += count
        return None

    def pcm(self, bank, seq):
        if (bank, seq) not in self.done:
            B = self.bank(bank)
            x, rate, loop = render(B, B.sq[seq]) if seq in B.sq else (np.zeros((0, 2)), 22050, False)
            self.done.clear()      # (only the last one is kept: memory; files are copied from room to room)
            self.done[bank, seq] = (np.clip(x, -CEILING, CEILING), rate, loop)
        return self.done[bank, seq]


# ------------------------------------------------------------------------------------------------ files

def write_wav(path, parts, rate, gain_db):
    """parts: arrays n x 2, or a number of silent samples. Mono when both sides are the same; a sound over full scale is
    written lower, so that it fits"""
    k, top, two = 10 ** (gain_db / 20), 0.0, False
    pieces = lambda: (x[i:i + PIECE] * k for x in parts if not isinstance(x, int) for i in range(0, len(x), PIECE))  # noqa: E731
    for x in pieces():
        top, two = max(top, float(np.abs(x).max())), two or np.abs(x[:, 0] - x[:, 1]).max() > 1.0
    peak = top / 32767
    if peak > 1:
        print('note: %s lowered by %.1f dB to fit' % (os.path.basename(path), 20 * np.log10(peak)), file=sys.stderr)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, 'wb') as w:
        w.setnchannels(2 if two else 1)
        w.setsampwidth(2)
        w.setframerate(rate)
        for x in parts:
            if isinstance(x, int):
                w.writeframes(bytes(x * (4 if two else 2)))
                continue
            for i in range(0, len(x), PIECE):
                y = x[i:i + PIECE] * k
                y = y / peak if peak > 1 else y
                w.writeframes(np.clip(np.rint(y if two else y[:, :1]), -32768, 32767).astype('<i2').tobytes())


def file(S, mod, rel, make):
    """mod/rel: there already, copied from a room made earlier in this run, or made"""
    path = os.path.join(mod, rel)
    if os.path.exists(path):
        return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if os.path.exists(S.made.get(rel, '')):
        shutil.copyfile(S.made[rel], path)
    else:
        make(path)
    S.made[rel] = path


def bed(S, room, mod, gain):
    stage = room - 100
    se, timed = ENV.get(stage, (None, ()))
    lines = []
    if se:
        b, seqs = S.find(stage, se, 0)
        rel = 'audio/bed%d.wav' % se

        def make(path):
            x, rate, loop = S.pcm(b, seqs[0])
            if not loop:
                raise SystemExit('bed %d has no loop' % se)
            write_wav(path, [x] * max(1, int(np.ceil(BED_SECONDS * rate / len(x)))), rate, gain)
        file(S, mod, rel, make)
        lines.append('amb %d %s vol=1.00' % (room, rel))
    for se, every in timed:
        got = S.find(stage, se, 0)
        if not got:
            print('room %d: timed sound %d is silent in SYM' % (room, se), file=sys.stderr)
            continue
        rel = 'audio/env%d_%d.mp3' % (se, every)
        file(S, mod, rel, lambda p: layer(S, got, every / UPDATES, p, gain))
        lines.append('amb %d %s vol=1.00' % (room, rel))
    return lines


def layer(S, got, period, path, gain):
    """one period a pick, the sound at each period's end (SYM: at N updates, 2N ... from the stage's set-up)"""
    parts, rates = [], set()
    for q in got[1]:
        x, rate, _ = S.pcm(got[0], q)
        n = int(period * rate)
        x = x[-n:]
        parts += [n - len(x), x]
        rates.add(rate)
    if len(rates) > 1:
        raise SystemExit('the picks of a timed sound have different rates')
    wav = path[:-4] + '.wav'
    write_wav(wav, parts, rate, gain)
    import svr10_superstar
    subprocess.run([svr10_superstar.ffmpeg(), '-hide_banner', '-loglevel', 'error', '-y', '-i', wav, '-c:a', 'libmp3lame', '-b:a', '64k',
                    path], check=True)
    os.remove(wav)


def cheer(S, mod, gain):
    """the winner's scene is an arena's, after a match backstage too (DispWinPose 0x13c164), with banks 0, 2, 8 and 11 (SetupSound mode 7)"""
    b, seqs = S.find(0, CHEER, 0)

    def make(path):
        x, rate, loop = S.pcm(b, seqs[0])
        if not loop:
            raise SystemExit("the winner's cheer has no loop")
        write_wav(path, [x], rate, gain)
    file(S, mod, 'audio/winner_cheer.wav', make)
    return ['amb 0 audio/winner_cheer.wav vol=1.00']


def records(d, n):
    """SYM's motion track: a byte under 128 skips that many frames, else a record of 2 x (byte & 127) bytes"""
    p = f = 0
    while p < len(d) and f < n:
        b = d[p]
        p += 1
        if b < 128:
            f += b
            continue
        z = 2 * (b & 127)
        yield f, d[p:p + z]
        p += z
        f += 1


def act_keys(path, ids=None):
    """{(act id, x, y): [(frame, SE)]} of a motion bank's sound keys (op 192); y = actor, or a stage bank's object"""
    import hmot
    import ymks as Y
    if not os.path.exists(path):
        return {}
    T, ents = hmot.read_bank(open(path, 'rb').read())
    out = {}
    for e in ents:
        act = e['id'] & 0x3FFF   # (some banks keep 0x4000 set)
        if not e['data'] or (ids is not None and act not in ids):
            continue
        for f, r in records(e['data'], e['frames']):
            ev = Y.split_record(r)[0]
            for op, b in (Y.parse_events(ev, T)[0] if ev else ()):
                if op == SE_OP and b is not None and len(b) >= 2:
                    out.setdefault((act, e['x'], e['y']), set()).add((f, b[1]))
    return {k: sorted(v) for k, v in out.items()}


def acts(mod, unpacked):
    """actsrc.txt -> (actse lines, {SE of wrestler acts}, {SE of object acts})"""
    lines, men, objs, banks, src = [], set(), set(), {}, {}
    if not unpacked:
        return lines, men, objs
    if os.path.exists(os.path.join(mod, 'gimmick.pac')):   # (the exit acts keep the core's keys: 12900 + n = 15900 + n)
        import bank_check
        src = {k: ('m/TAG.bin', k + 3000, 0, 0, 0) for k in bank_check.mod_bank(mod)[1] if 12900 <= k < 12920}
    p = os.path.join(mod, 'actsrc.txt')
    for l in open(p) if os.path.exists(p) else ():
        w = l.split('#')[0].split()
        if len(w) >= 3:
            src[int(w[0])] = (w[1], int(w[2])) + tuple(([int(v) for v in w[3:6]] + [0, 0, 0])[:3])
    for key, (bank, act, x, y, first) in sorted(src.items()):
        if bank not in banks:
            path = os.path.join(unpacked, *bank.split('/'))
            if not os.path.exists(path):
                raise SystemExit('actsrc: no ' + path)
            banks[bank] = act_keys(path)
        for f, se in banks[bank].get((act, x, y), ()):
            if f < first:
                continue
            lines.append('actse %d %d %d 0' % (key, f - first, se))
            (objs if bank.startswith('bg/') else men).add(se)
    return lines, men, objs


def weapons(disc):
    """-> (the 'wepse' lines, the same for every room and player; {SE} of all of them). WPON/PROP: weapon x 10, class, hit, drop.
    The hit sounds with the damage (SetDamage 0x1632e0), the drop as it comes down (CWeapon::ExAction 0x176e80) [C]"""
    import hctp_weapon_acts
    import sym_weapons
    row = {r[0]: r for r in hctp_weapon_acts.prop(disc)}
    lines, ses = ['wepse cart %d %d' % row[CART * 10][2:4]], set(row[CART * 10][2:4])
    for n, name in sorted(sym_weapons.FOLDER.items()):
        if n in sym_weapons.STOCK:   # (2011's own table and kendo stick keep 2011's sounds: the user, 24 Dec)
            continue
        lines.append('wepse %s %d %d' % (name, *row[n * 10][2:4]))
        ses |= set(row[n * 10][2:4])
    return lines, ses


def places(S, room, mod, gain, men=(), objs=()):
    """the 'se' lines: what the stage's code plays, its own object acts' keys, and the wanted acts' keys by floor"""
    stage, lines = room - 100, []
    want = {(se, 0) for se in set(CODE_SE.get(stage, ())) | set(EXIT_SE) | set(objs)}
    for se in set(men) | set(FOOT_SE):
        want |= {(se, m) for m in (0, 1) + FLOORS.get(stage, ())}
    silent = []
    for se, m in sorted(want):
        got = S.find(stage, se, 10 if m == 1 and stage in SNOW else m)
        if not got:
            silent.append('%d.%d' % (se, m))
            continue
        files = []
        for q in got[1]:
            rel = 'sounds/b%d_%d.wav' % (got[0], q)
            if not os.path.exists(S.made.get(rel, '')):
                x, rate, loop = S.pcm(got[0], q)
                if not len(x):
                    continue
            file(S, mod, rel, lambda p: write_wav(p, [x], rate, gain + SE_GAIN))
            files.append(rel)
        if files:
            lines.append('se %d %d %d %s' % (room, se, m, ' '.join(files)))
        else:
            silent.append('%d.%d' % (se, m))
    if silent:
        print('room %d: silent in SYM: %s' % (room, ' '.join(silent)), file=sys.stderr)
    return lines


def apply(disc, mod, rooms=None, shared=None, unpacked=None, vgmstream=None, sounds=None):
    """write the sound of a finished room (or world) mod: files + hctp.txt lines; -> the lines"""
    rooms = rooms or mod_rooms(mod)
    shared = shared or os.path.join(os.path.dirname(os.path.abspath(mod)), sym_music.SHARED)
    gain = sym_music.music(disc, shared, vgmstream)
    S = sounds or Sounds(disc)
    for d in ('audio', 'sounds'):   # (ours alone: made again from nothing)
        for f in os.listdir(os.path.join(mod, d)) if os.path.isdir(os.path.join(mod, d)) else ():
            if f.startswith(('bed', 'env', 'b', 'winner_cheer')) and f.endswith(('.wav', '.mp3')):
                os.remove(os.path.join(mod, d, f))
    lines = [sym_music.line(mod, shared)]
    alines, men, objs = acts(mod, unpacked)
    for r in rooms:
        lines += bed(S, r, mod, gain)
    lines += cheer(S, mod, gain)
    wlines, wses = weapons(disc)
    lines += ['doorse=on'] + alines + wlines
    for r in rooms:
        own = set()
        if unpacked:
            own = {se for v in act_keys(os.path.join(unpacked, 'bg', 'stg_%04d' % r, '50102.bin')).values() for _, se in v}
        lines += places(S, r, mod, gain, men, own | objs | wses)
    p = os.path.join(mod, 'hctp.txt')
    old = open(p).read().splitlines() if os.path.exists(p) else []
    keep = [l for l in old if l.split()[:1] and l.split()[0] not in KINDS]
    open(p, 'w', newline='\n').write('\n'.join(keep + lines) + '\n')
    return lines


def mod_rooms(mod):
    man = dict(l.strip().split('=', 1) for l in open(os.path.join(mod, 'manifest.txt'), encoding='utf-8') if '=' in l)
    rooms = [int(l.split()[1]) for l in open(os.path.join(mod, 'hctp.txt')) if l.startswith('room ')]
    return rooms or [int(man['hctp'])]


def check(mod):
    """the sound half of the bank check (hctp/bank_check.py asks for HCTP's 16 songs): -> [errors]"""
    bad, have, asked = [], set(), set()
    for l in open(os.path.join(mod, 'hctp.txt')):
        w = l.split()
        if not w:
            continue
        files = {'se': w[4:], 'amb': w[2:3]}.get(w[0], [])
        for f in files:
            p = os.path.join(mod, f)
            if not os.path.exists(p) or os.path.getsize(p) < 200:
                bad.append('%s: %s missing or empty' % (' '.join(w[:4]), f))
            elif f.endswith('.wav'):
                with wave.open(p) as h:
                    v = np.frombuffer(h.readframes(h.getnframes()), '<i2')
                if not len(v) or np.abs(v.astype(int)).max() < 50:
                    bad.append('%s: %s is silent' % (' '.join(w[:4]), f))
        if w[0] == 'music':
            d = os.path.normpath(os.path.join(mod, w[1]))
            if not sym_music.ready(d):
                bad.append('music: songs missing in ' + d)
        if w[0] == 'se':
            have.add((int(w[2]), int(w[3])))
        if w[0] == 'actse':
            asked.add(int(w[3]))
    left = sorted(a for a in asked if not any(s == a for s, _ in have))
    if left:
        print('%s: act sounds with no sample (silent in SYM): %s' % (os.path.basename(mod), left), file=sys.stderr)
    return bad


if __name__ == '__main__':
    import argparse
    import discfs
    ap = argparse.ArgumentParser()
    ap.add_argument('disc')
    ap.add_argument('mods', nargs='+')
    ap.add_argument('--rooms')
    ap.add_argument('--shared')
    ap.add_argument('--unpacked', help="sym_unpack.py's folder (the objects' act sounds)")
    ap.add_argument('--vgmstream')
    ap.add_argument('--cheer', action='store_true', help="only the winner's cheer: its file and line, all else in the mod stays")
    o = ap.parse_args()
    fail = 0
    with discfs.open(o.disc) as d:
        S = Sounds(d)
        for m in o.mods:
            m = os.path.abspath(m)
            if o.cheer:
                p = os.path.join(m, 'hctp.txt')
                old = open(p).read().splitlines()
                line = cheer(S, m, sym_music.music(d, o.shared or os.path.join(os.path.dirname(m), sym_music.SHARED), o.vgmstream))
                open(p, 'w', newline='\n').write('\n'.join([l for l in old if l.split()[:2] != ['amb', '0']] + line) + '\n')
                print('%s: %s' % (os.path.basename(m), line[0]))
                continue
            ls = apply(d, m, [int(r) for r in o.rooms.split(',')] if o.rooms else None, o.shared, o.unpacked, o.vgmstream, S)
            e = check(m)
            fail += len(e)
            print('%s: %d lines, sound check: %s' % (os.path.basename(m), len(ls), '; '.join(e) or 'passed'))
    sys.exit(1 if fail else 0)
