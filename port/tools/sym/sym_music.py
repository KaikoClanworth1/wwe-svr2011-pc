"""SYM (SmackDown! Shut Your Mouth, PS2) match music -> the files the HCTP core plays (re/re_sym_audio.md 1).

A backstage match has ONE song, picked by chance when the match is set up and looped to its end: BGM005-BGM010, at
10 15 20 20 20 15 % [C: SetBackGroundMusic 0x20e480, table 0x399310]. They become bgm00.mp3 .. bgm05.mp3 in one folder
that all the SYM rooms share (_sym_music: no arena.pac, so the backstage list skips it), with music.txt:

    tracks=6   weights=10 15 20 20 20 15   mode=one-loop   loop<n>=<start> <end> (s)   gain=<dB>

The core of 23 Dec does not read music.txt: it starts one of the first four and goes on to the next song at the end
(requests 1 and 2 in re_sym_audio.md). One gain for all the songs, -24 LUFS on average (as hctp_music.py), and the same
gain for the beds and place sounds (sym_sound.py), so SYM's own balance is kept.

    py sym_music.py <disc image> <shared folder> [--vgmstream exe]
"""
import os
import re
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp')]
import hctp_music as HM  # noqa: E402  (its tool finder and gain reader)

SONGS = (5, 6, 7, 8, 9, 10)
WEIGHTS = (10, 15, 20, 20, 20, 15)
SHARED = '_sym_music'
MUSIC_VOL = 1.0


def song_path(disc, n):
    want = 'bgm%03d.ads' % n   # (ADS/BGM0/BGM005.ADS)
    for p, _ in disc.walk():
        if p.lower().rsplit('/', 1)[-1] == want:
            return p
    raise SystemExit('no BGM%03d.ADS on the disc' % n)


def ads_header(b):
    """'SShd' u32 size, codec (0x10 = PS-ADPCM), rate, channels, interleave, loop start, loop end (samples); 'SSbd' u32 size"""
    if b[:4] != b'SShd':
        raise SystemExit('not an ADS file')
    size, codec, rate, ch, inter, ls, le = struct.unpack_from('<7I', b, 4)
    at = 8 + size
    if b[at:at + 4] != b'SSbd':
        raise SystemExit('ADS: no SSbd')
    return dict(codec=codec, rate=rate, channels=ch, interleave=inter, start=ls, end=le, data=at + 8)


def ready(folder):
    return HM._gain(folder) is not None and all(os.path.exists(os.path.join(folder, 'bgm%02d.mp3' % i)) for i in range(len(SONGS)))


def music(disc, out, vgmstream=None):
    """the six songs + music.txt into out; -> gain (dB). Nothing is done when they are there."""
    if ready(out):
        return HM._gain(out)
    vg, ff, loud = HM._tools(vgmstream)
    os.makedirs(out, exist_ok=True)
    heads, levels, wavs = [], [], []
    with tempfile.TemporaryDirectory(dir=out) as work:
        for i, n in enumerate(SONGS):
            b = disc.read(song_path(disc, n))
            h = ads_header(b)
            src, wav = os.path.join(work, 's%d.ads' % n), os.path.join(work, 's%d.wav' % n)
            open(src, 'wb').write(b)
            r = subprocess.run([vg, '-i', '-o', wav, src], capture_output=True, text=True, errors='replace')
            os.remove(src)
            if r.returncode or not os.path.exists(wav):
                raise SystemExit('vgmstream could not decode BGM%03d: %s' % (n, (r.stderr or r.stdout)[-300:]))
            heads.append(h), wavs.append(wav), levels.append(loud(wav))
        gain = HM.TARGET_LUFS - sum(levels) / len(levels)
        for i, wav in enumerate(wavs):   # (cut at the loop's end: the file as a whole is the loop when it starts at 0)
            h = heads[i]
            cut = 'atrim=end_sample=%d,' % h['end'] if h['end'] else ''
            subprocess.run([ff, '-hide_banner', '-loglevel', 'error', '-y', '-i', wav, '-af', cut + 'volume=%.2fdB' % gain,
                            '-c:a', 'libmp3lame', '-b:a', '192k', os.path.join(out, 'bgm%02d.mp3' % i)], check=True)
            os.remove(wav)
    t = ['SYM backstage match songs (BGM005-010), made from the player\'s disc by sym_music.py', 'tracks=%d' % len(SONGS),
         'weights=' + ' '.join(map(str, WEIGHTS)), 'mode=one-loop']
    t += ['loop%d=%.3f %.3f' % (i, h['start'] / h['rate'], h['end'] / h['rate']) for i, h in enumerate(heads)]
    t += ['gain=%.2f' % gain, 'lufs=' + ' '.join('%.1f' % v for v in levels)]
    open(os.path.join(out, 'music.txt'), 'w', newline='\n').write('\n'.join(t) + '\n')
    return gain


def line(mod, shared):
    return 'music %s vol=%.3f' % (os.path.relpath(shared, mod).replace('\\', '/'), MUSIC_VOL)


if __name__ == '__main__':
    import discfs
    a = sys.argv[1:]
    vg = a[a.index('--vgmstream') + 1] if '--vgmstream' in a else None
    with discfs.open(a[0]) as d:
        print('gain=%.2f' % music(d, a[1], vg))
    print(re.sub(r'^', '  ', open(os.path.join(a[1], 'music.txt')).read(), flags=re.M))
