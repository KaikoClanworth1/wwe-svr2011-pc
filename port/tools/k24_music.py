#!/usr/bin/env python3
r"""WWE 2K24 songs: the game's own song list, and one song decoded to an .mp3 (or .wav).

    py k24_music.py list [filter]                      -> number | owner | title | kind, one per line
    py k24_music.py get <number or text> <out.mp3|.wav> [--vgmstream <exe>] [--lufs -24]

The 2K24 folder: K24_GAME (as for the other k24_* tools). Nothing is written there.

Where the songs are (measured on the files, 25 Dec):
- The list: Audio/MusicList.jsfb in bakedfile01.cak. A FlatBuffers table with one vector of 562 records:
  field 0 = the song's number, 2 = owner (a superstar, a show, "Showcase BGM" ...), 3 = title,
  4 = a kind byte (4: 275 songs, 2: 181, 3: 48, 1: 46, 5: 12; what each kind means is NOT read),
  5 = a float (unknown, perhaps a start time), 6 = a small number (unknown).
- The sound: loose Wwise packages in <game>\sound. music.pck holds one sound bank (version 145, HIRC only);
  music_1.pck .. music_8.pck hold 521 streams ("AKPK", little-endian, entries {id, block, size, start
  block, language}).
- The link: the event is named Play_MUS_ID_<number> (also ..._LOOP; both point at the same stream for every
  song checked); the event's id is the FNV-1 hash of the lower-case name. Event (type 4) -> action (type 3:
  u16 type at +4, play = 0x04xx, target id at +6) -> sound (type 2: stream id at +9).
  548 of the 562 listed songs resolve this way; 14 have no event in this bank (their sound is elsewhere
  or absent: not looked for). 32 streams and 80 events carry no name from this list.

Decoding: the streams are Wwise Vorbis; the port's vgmstream-cli decodes them (wwise.find_vgmstream).
-i: the song once through, no repeat of its loop part. The .mp3 is levelled like the other converters' themes.
"""
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def fnv(s):
    h = 2166136261
    for c in s.lower().encode():
        h = ((h * 16777619) & 0xffffffff) ^ c
    return h


def game_dir():
    g = os.environ.get('K24_GAME')
    if not g or not os.path.isdir(os.path.join(g, 'sound')):
        raise RuntimeError('set K24_GAME to the WWE 2K24 folder (the one with bakedfile01.cak and sound\\)')
    return g


def music_list(game=None):
    """-> [{number, owner, title, kind}] from Audio/MusicList.jsfb"""
    import k24_cak
    game = game or game_dir()
    cak = k24_cak.Cak(os.path.join(game, 'bakedfile01.cak'))
    d = cak.read('Audio/MusicList.jsfb')
    u32 = lambda o: struct.unpack_from('<I', d, o)[0]
    i32 = lambda o: struct.unpack_from('<i', d, o)[0]
    u16 = lambda o: struct.unpack_from('<H', d, o)[0]

    def text(o):
        o += u32(o)
        return d[o + 4:o + 4 + u32(o)].decode('utf8', 'replace')

    root = u32(0)
    vt = root - i32(root)
    v = root + u16(vt + 4)
    v += u32(v)
    out = []
    for i in range(u32(v)):
        e = v + 4 + 4 * i
        t = e + u32(e)
        vt = t - i32(t)
        f = [u16(vt + 4 + 2 * k) for k in range((u16(vt) - 4) // 2)] + [0] * 8
        out.append({'number': u32(t + f[0]) if f[0] else 0,
                    'owner': text(t + f[2]) if f[2] else '',
                    'title': text(t + f[3]) if f[3] else '',
                    'kind': d[t + f[4]] if f[4] else 0})
    return out


def _pck(path):
    """-> (banks, streams): {id: (offset, size)} each"""
    with open(path, 'rb') as f:
        magic, hs, ver, lm, bk, sn = struct.unpack('<4s5I', f.read(24))
        if magic != b'AKPK':
            raise RuntimeError('%s: not a Wwise package' % path)
        f.seek(8)
        d = f.read(hs)
    o = 20 + lm
    out = []
    for sz in (bk, sn):
        t = d[o:o + sz]
        o += sz
        tab = {}
        for i in range(struct.unpack_from('<I', t, 0)[0] if sz >= 4 else 0):
            i_, blk, size, start, _lang = struct.unpack_from('<5I', t, 4 + 20 * i)
            tab[i_] = (start * blk, size)
        out.append(tab)
    return out


class Music:
    def __init__(self, game=None):
        self.game = game or game_dir()
        snd = os.path.join(self.game, 'sound')
        banks, _ = _pck(os.path.join(snd, 'music.pck'))
        self.streams = {}           # stream id -> (package, offset, size)
        for n in sorted(os.listdir(snd)):
            if n.lower().startswith('music_') and n.lower().endswith('.pck'):
                p = os.path.join(snd, n)
                for i, (off, size) in _pck(p)[1].items():
                    self.streams[i] = (p, off, size)
        self.events = {}            # event id -> [stream id]
        for off, size in banks.values():
            with open(os.path.join(snd, 'music.pck'), 'rb') as f:
                f.seek(off)
                self._bank(f.read(size))

    def _bank(self, b):
        o = 0
        hirc = None
        while o + 8 <= len(b):
            tag, sz = struct.unpack_from('<4sI', b, o)
            if tag == b'HIRC':
                hirc = o + 8
            o += 8 + sz
        if hirc is None:
            return
        ev, ac, sn = {}, {}, {}
        o = hirc + 4
        for _ in range(struct.unpack_from('<I', b, hirc)[0]):
            t = b[o]
            ln = struct.unpack_from('<I', b, o + 1)[0]
            body = b[o + 5:o + 5 + ln]
            i = struct.unpack_from('<I', body, 0)[0]
            if t == 4:
                ev[i] = [struct.unpack_from('<I', body, 5 + 4 * k)[0] for k in range(body[4])]
            elif t == 3:
                ac[i] = struct.unpack_from('<HI', body, 4)
            elif t == 2 and len(body) >= 13:
                sn[i] = struct.unpack_from('<I', body, 9)[0]
            o += 5 + ln
        for e, acts in ev.items():
            for a in acts:
                typ, tgt = ac.get(a, (0, 0))
                if typ >> 8 == 4 and sn.get(tgt) in self.streams:
                    self.events.setdefault(e, []).append(sn[tgt])

    def stream_of(self, number):
        for name in ('Play_MUS_ID_%d' % number, 'Play_MUS_ID_%d_LOOP' % number):
            s = self.events.get(fnv(name))
            if s:
                return s[0]
        return None

    def wem(self, stream_id):
        p, off, size = self.streams[stream_id]
        with open(p, 'rb') as f:
            f.seek(off)
            return f.read(size)


def export(number, out, vgmstream=None, lufs=-24.0, music=None):
    """song `number` -> out (.mp3 levelled to `lufs`, or .wav as decoded). -> (ok, note)"""
    import wwise
    m = music or Music()
    sid = m.stream_of(number)
    if sid is None:
        return False, 'song %d has no sound in music.pck' % number
    vg = wwise.find_vgmstream(vgmstream)
    if not vg:
        return False, 'no vgmstream-cli to decode Wwise Vorbis (--vgmstream <exe>)'
    out = os.path.abspath(out)
    base = os.path.splitext(out)[0]
    wem, wav = base + '.k24tmp.wem', (out if out.lower().endswith('.wav') else base + '.k24tmp.wav')
    try:
        open(wem, 'wb').write(m.wem(sid))
        r = subprocess.run([vg, '-i', '-o', wav, wem], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if r.returncode or not os.path.exists(wav):
            return False, 'vgmstream could not decode stream %d' % sid
        if wav != out:
            import svr10_superstar as S
            gain, src = S.level_gain(wav, lufs)
            subprocess.run([S.ffmpeg(), '-hide_banner', '-loglevel', 'error', '-y', '-i', wav, '-af',
                            'volume=%.2fdB' % gain, '-c:a', 'libmp3lame', '-b:a', '256k', out],
                           check=True, stdout=subprocess.DEVNULL)
    finally:
        for f in (wem, wav if wav != out else None):
            if f and os.path.exists(f):
                os.remove(f)
    return True, 'stream %d' % sid


def find(songs, what):
    if what.isdigit():
        return [s for s in songs if s['number'] == int(what)]
    w = what.lower()
    return [s for s in songs if w in s['owner'].lower() or w in s['title'].lower()]


def main(argv):
    opt = lambda k, d=None: argv[argv.index(k) + 1] if k in argv else d
    if len(argv) >= 2 and argv[1] == 'list':
        songs = music_list()
        m = Music()
        flt = argv[2] if len(argv) > 2 else ''
        for s in (find(songs, flt) if flt else songs):
            print('%d | %s | %s | kind %d%s' % (s['number'], s['owner'], s['title'], s['kind'],
                                               '' if m.stream_of(s['number']) is not None else ' | NO SOUND'))
        return 0
    if len(argv) >= 4 and argv[1] == 'get':
        hits = find(music_list(), argv[2])
        if len(hits) != 1:
            print('%d songs match "%s"%s' % (len(hits), argv[2], ': use the number' if hits else ''))
            for s in hits[:20]:
                print('  %d | %s | %s' % (s['number'], s['owner'], s['title']))
            return 1
        ok, note = export(hits[0]['number'], argv[3], opt('--vgmstream'), float(opt('--lufs', '-24')))
        print('%s: %s - %s (%s)' % ('OK' if ok else 'FAILED', hits[0]['owner'], hits[0]['title'], note))
        return 0 if ok else 1
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
