"""HCTP's echo per backstage room, put into the converted sound files (re/re_audio.md 16).

HCTP sets the PS2 sound chip's echo at each room change [C: 0x1ae2b0, SetEffectMode 0x2e2a70]: a type (one of the sound
library's tables) and a depth. Our player has no echo, so each room's samples are written with it: dry + the echo.

* The tables come from the player's own disc: PAC/_IRX272.PAC part 20 (libsd), 0x44 bytes per type: a mask, then the 32
  chip registers. Nothing of them is in the repo.
* The chip's echo runs at 24 kHz and, its rounding left out, is a linear filter: it is run once on one impulse per side,
  and that response is applied to a sound at the sound's own rate. A sound that loops gets it folded round.
* Depth d is d / 127 of the echo beside the full dry sound [C: sksound 0xbf8, both sides].
* Every sample's own echo switches (last byte, 4 left, 8 right) are on, SE 154's (the glass) on the left only [C data].
* 2011's own sounds (voices, hits) get theirs while they play: the game runs the same loop with the numbers in chip.txt, which
  hctp_music.py writes beside the songs' echoes. The hctp.txt line is the songs': musicecho.
* A mono sample gets what one ear hears of a sound in the middle. (Our player places no sound left or right.)

    py hctp_echo.py <disc>        prints each room's echo: how loud, how long
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE]

STUDIO, HALL = 3, 5
NAMES = {STUDIO: 'echo_studio', HALL: 'echo_hall'}   # (the music's echo files: folders in the music folder)
ROOMS = {30: (STUDIO, 20), 31: (STUDIO, 25), 32: (STUDIO, 20), 33: (STUDIO, 4), 34: (STUDIO, 4), 35: (STUDIO, 4)}
DEFAULT = (HALL, 8)          # (room 36: HCTP's default branch)
ON = os.environ.get('HCTP_ECHO', 'on') != 'off'   # (off: dry files, to compare)
RATE, SECONDS = 24000, 4
TAIL = 10 ** (-60 / 20)      # a sound's file ends where its echo stays under this part of the sound's peak
TYPES, STRIDE = 9, 0x44     # (types 1 to 9; type 0, before them, has both inputs at 0)
INPUTS = b'\x00\x80\x00\x80'  # (the last two registers of each: both inputs at -1)
_irs = {}


def _regs(disc, kind):
    """the 32 registers of an echo type, from the disc's sound library"""
    import hctp_unpack
    import svrfmt
    b = dict(hctp_unpack.pac(disc.read('PAC/_IRX272.PAC')))[20]
    if b[:4] == b'BPE ':
        b = svrfmt.bpe_decode(b)
    at = _tables(b)
    if len(at) != 1:
        raise SystemExit('hctp_echo: the echo table is in this disc\'s sound library %d times, not once (another release?)' % len(at))
    return struct.unpack_from('<32H', b, at[0] + STRIDE * kind + 4)


def chip(disc, kind):
    """an echo type for the game: it gives 2011's own sounds the same echo as they play (audio.cpp ChipEcho); the text of <echo folder>/chip.txt"""
    return ('the PS2 sound chip\'s echo type %d, from the player\'s disc (hctp_echo.py): its 32 registers\nchip=%s\n'
            % (kind, ' '.join('%04X' % v for v in _regs(disc, kind))))


def _tables(b):
    """where the echo types' table (its type 0) can be: found by its form, another release has it at another place"""
    out, p = [], b.find(INPUTS)
    while p >= 0:
        t = p + 4 - 2 * STRIDE                  # (p: the end of type 1)
        if t >= 0 and not any(b[t + STRIDE - 4:t + STRIDE]) and all(b[t + STRIDE * (k + 1) - 4:t + STRIDE * (k + 1)] == INPUTS for k in range(1, TYPES + 1)):
            out.append(t)
        p = b.find(INPUTS, p + 1)
    return out


def _response(regs, left, right):
    """the chip's echo of one sample (left, right) -> (left out, right out), SECONDS long at RATE"""
    s16 = [v - 65536 if v & 0x8000 else v for v in regs]
    d1, d2 = regs[0] * 4, regs[1] * 4           # (addresses count 4 samples)
    iir, c1, c2, c3, c4, wall, a1, a2 = (v / 32768 for v in s16[2:10])
    (mls, mrs, mlc1, mrc1, mlc2, mrc2, dls, drs, mld, mrd, mlc3, mrc3, mlc4, mrc4, dld, drd,
     mla1, mra1, mla2, mra2) = (v * 4 for v in regs[10:30])
    vl, vr = s16[30] / 32768, s16[31] / 32768
    size = max(regs[10:30]) * 4 + 4
    n = RATE * SECONDS
    m = [0.0] * (n + size + 1)                  # (a straight buffer: address a at step t is a + t + 1)
    outl, outr = [0.0] * n, [0.0] * n
    for t in range(n):
        o = t + 1
        li, ri = (left * vl, right * vr) if t == 0 else (0.0, 0.0)
        for at, inp, src in ((mls, li, dls), (mrs, ri, drs), (mld, li, drd), (mrd, ri, dld)):
            p = m[o + at - 1]
            m[o + at] = (inp + m[o + src] * wall - p) * iir + p
        lo = c1 * m[o + mlc1] + c2 * m[o + mlc2] + c3 * m[o + mlc3] + c4 * m[o + mlc4]
        ro = c1 * m[o + mrc1] + c2 * m[o + mrc2] + c3 * m[o + mrc3] + c4 * m[o + mrc4]
        for at, d, a in ((mla1, d1, a1), (mla2, d2, a2)):
            x = m[o + at - d]
            lo -= a * x
            m[o + at] = lo
            lo = lo * a + x
        for at, d, a in ((mra1, d1, a1), (mra2, d2, a2)):
            x = m[o + at - d]
            ro -= a * x
            m[o + at] = ro
            ro = ro * a + x
        outl[t], outr[t] = lo, ro
    return outl, outr


def _spectra(disc, kind):
    """{(in, out): spectrum of the response}, 1 / SECONDS Hz per step up to 12 kHz"""
    import numpy as np
    if kind not in _irs:
        regs = _regs(disc, kind)
        ll, lr = _response(regs, 1.0, 0.0)
        rl, rr = _response(regs, 0.0, 1.0)
        f = np.arange(RATE * SECONDS // 2 + 1) / SECONDS
        # the chip's 48 -> 24 -> 48 kHz filters take the top away [L: from about 10 kHz]
        top = np.where(f < 10000, 1.0, np.cos(np.clip((f - 10000) / 2000, 0, 1) * np.pi / 2) ** 2)
        _irs[kind] = {k: np.fft.rfft(np.array(v)) * top for k, v in (('ll', ll), ('lr', lr), ('rl', rl), ('rr', rr))}
    return _irs[kind]


def _at_rate(spec, rate):
    """a response at another sample rate, the same at every frequency"""
    import numpy as np
    n = rate * SECONDS
    s = np.zeros(n // 2 + 1, complex)
    k = min(len(s), len(spec))
    s[:k] = spec[:k]
    return np.fft.irfft(s, n)


def _through(x, h, loop):
    import numpy as np
    if loop:                                    # (the same turn for ever: the response folded into one turn)
        turn = np.zeros(-(-len(h) // len(x)) * len(x))
        turn[:len(h)] = h
        return np.fft.irfft(np.fft.rfft(x) * np.fft.rfft(turn.reshape(-1, len(x)).sum(0)), len(x))
    n = 1 << (len(x) + len(h) - 1).bit_length()
    return np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(h, n), n)[:len(x) + len(h) - 1]


def alone(disc, kind, pcm, rate):
    """16-bit stereo PCM -> the echo of type `kind` by itself at full depth (floats, a frame per row), its tail after the end"""
    import numpy as np
    s = _spectra(disc, kind)
    x = np.frombuffer(pcm, '<i2').astype(float).reshape(-1, 2)
    wet = np.stack([sum(_through(x[:, i], _at_rate(s['lr'[i] + o], rate), False) for i in (0, 1)) for o in 'lr'], 1)
    loud = np.nonzero(np.abs(wet).max(1) > max(1.0, np.abs(x).max() * TAIL))[0]
    wet = wet[:max(len(x), loud[-1] + 1 if len(loud) else 0)]
    fade = min(len(wet), rate // 50)
    wet[-fade:] *= np.linspace(1, 0, fade)[:, None]
    return wet


def apply(disc, room, pcm, rate, loop=False, send=3, channels=1):
    """16-bit PCM of a room's sound -> the same with the room's echo. loop: it is played looped (same length back);
    send: 1 left + 2 right, the sample's echo switches (mono); channels 2: a stereo stream, both sent"""
    import numpy as np
    if not ON or not pcm or not send:
        return pcm
    kind, depth = ROOMS.get(room, DEFAULT)
    s, k = _spectra(disc, kind), depth / 127
    x = np.frombuffer(pcm, '<i2').astype(float).reshape(-1, channels)
    if channels == 1:
        h = _at_rate((s['ll'] if send & 1 else 0) + (s['rl'] if send & 2 else 0), rate)
        wet = _through(x[:, 0], h, loop)[:, None]
    else:
        l, r = x[:, 0], x[:, 1]
        wet = np.stack([_through(l, _at_rate(s['l' + o], rate), loop) + _through(r, _at_rate(s['r' + o], rate), loop)
                        for o in 'lr'], 1)
    wet *= k
    if not loop:
        loud = np.nonzero(np.abs(wet).max(1) > max(1.0, np.abs(x).max() * TAIL))[0]
        wet = wet[:max(len(x), loud[-1] + 1 if len(loud) else 0)]
        x = np.vstack([x, np.zeros((len(wet) - len(x), channels))])
        fade = min(len(wet), rate // 50)
        wet[-fade:] *= np.linspace(1, 0, fade)[:, None]
    return np.clip(np.rint(x + wet), -32768, 32767).astype('<i2').tobytes()


def _show(disc):
    import numpy as np
    for room in range(30, 37):
        kind, depth = ROOMS.get(room, DEFAULT)
        s = _spectra(disc, kind)
        h = _at_rate(s['ll'] + s['rl'], RATE) * depth / 127
        e = np.cumsum(h[::-1] ** 2)[::-1]
        print('room %d: type %d depth %3d  echo of a steady noise %.1f dB, first after %.0f ms, down 60 dB after %.2f s' % (
            room, kind, depth, 10 * np.log10(e[0]), 1000 * np.argmax(np.abs(h) > np.abs(h).max() / 20) / RATE,
            np.argmax(e < e[0] * 1e-6) / RATE))


if __name__ == '__main__':
    import discfs
    with discfs.open(sys.argv[1]) as d:
        _show(d)
