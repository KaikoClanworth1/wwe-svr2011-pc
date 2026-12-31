"""HCTP backstage music and room ambience (re/re_audio.md) -> files the HCTP core plays with HostSoundStart.
Built on the player's machine from the player's own HCTP disc (image or extracted folder, through discfs);
nothing from the disc goes into the repo.

* Music: HCTP's match playlist = BGM/BGM001.AFS entries 0-15 (CRI ADX, 48 kHz stereo). Each becomes
  bgm00.mp3 .. bgm15.mp3 in ONE shared folder (Mods/Backstage/_hctp_music: no arena.pac, so the backstage
  list skips it), with music.txt: the shuffle groups HCTP keeps apart (0-3, 4-15) and the gain used.
* Ambience: BG_ENV.AFS entry 10 + (room - 30) for rooms 30-35, entry 1 for room 36 (HCTP's default branch)
  [C: StartBG_Env 0x1adf90]. Written as the loop region only (header loop start .. loop end), 24 kHz stereo
  16-bit WAV, looped whole by the core.
* Level: the tracks to -24 LUFS on average (ps2_media's level for mod themes) with ONE gain for all of them,
  and the ambience gets that same gain, so HCTP's own music / ambience balance is kept. HCTP plays the music
  at 112/128 in rooms 30-35 (0x80 in 36): that is the music line's vol=.

* The music's echo: a song goes on through the doors while the rooms' echoes differ, so it can't be in the song's file. Each
  song's echo alone, at full depth, is a second file of the same name in echo_studio/ or echo_hall/ in the music folder
  (hctp_echo.py); the core plays it along with the song at the room's depth (d / 127).
  chip.txt there: that echo's numbers, for 2011's own sounds (audio.cpp).
  It has the song's sample rate on purpose: an MP3 decoder's delay is a number of samples, so both are late by the same time.

* A modded disc: an entry that is empty, missing or no song is replaced by the next one that plays, first in its own shuffle
  group and the least used first, so there are always 16. music.txt then has a from= line (the entry behind each bgmNN); replaced(folder) tells it.

    hctp.txt:  music <folder relative to the mod> vol=<v>      amb <room> <wav in the mod> vol=<v>
               musicecho <room> <folder in the music folder> vol=<d / 127>

    py hctp_music.py <disc> music <shared folder> [--vgmstream exe]
    py hctp_music.py <disc> amb <room> <mod folder> [--music <shared folder>] [--vgmstream exe]
    py hctp_music.py <disc> cheer <mod folder> --music <shared folder>
       (the winner's scene's cheer alone, for a finished mod: writes the file, adds its line to the mod's hctp.txt if it isn't there)
       (HCTP_ROOM36_BED=fountain: room 36 also writes amb36_fountain.wav, and its amb line names that one)
       (prints the hctp.txt line(s); amb reads the gain from <shared folder>/music.txt, else measures it)
"""
import os
import re
import struct
import subprocess
import sys
import tempfile
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
sys.path.insert(0, HERE)

MUSIC_AFS, ENV_AFS = 'BGM/BGM001.AFS', 'BGM/BG_ENV.AFS'
TRACKS = 16
GROUPS = '0-3 4-15'          # (bgm_oder_mix 0x1ae5b0: slots 0-3 and 4-15 are shuffled apart)
TARGET_LUFS = -24.0
MUSIC_VOL = {r: 0.875 for r in range(30, 36)}   # (0x70 / 0x80 in stages 30-35, 0x80 elsewhere)
# HCTP's mix, its options at full [C]: music -6.5 dB (s_BGMVolLV -2 dB, x 0x70/0x80 on CRI's scale: 0x1597e0), the bed
# 0 dB (s_DefaultVolLV, 0x80), sequenced sounds 85/127 = -3.5 dB (s_VolLV). Against the music at x 0.875 that would be
# bed 1.85, water 1.24 - but a voice's level stops at 1 (music.cpp SetVolume), so the bed was only ever heard at 1.0 and
# the water, cut less, stood 1.8 dB too high over it. The bed stays as heard; the water goes 85/127 under it, as HCTP.
AMB_VOL, WATER_VOL = 1.0, 0.67
SHARED = '_hctp_music'
WINNER_ENTRY = 3             # (SE 0x12F: 0x12C-0x130 are BG_ENV entries 0-4)


def env_entry(room):
    return 10 + room - 30 if 30 <= room <= 35 else 1


# Room 36: HCTP gives it the generic bed (entry 1: a crowd bed by its spectrum, re_audio.md 1.3) [C].
# ROOM36_BED picks the one the amb line names ('hctp' = entry 1, 'fountain' = room 35's entry 15 plus 35's
# water layer SE 319 - not HCTP's; the default until 23 Dec).
ROOM36_BED = os.environ.get('HCTP_ROOM36_BED', 'hctp')  # (23 Dec, the user's rule: HCTP's own behaviour where it is known)


# The door scene's sounds: on = the exit act's push, steps and shutting door, at gates with a leaf (our choice: the scene
# shows the leaf up close); off = silent, as HCTP is during every room change [C]. One line in hctp.txt.
DOOR_SE = os.environ.get('HCTP_DOOR_SE', 'on')


def music_vol(room):
    # (HCTP has 36 4.5 dB louder, as its arenas; with our fountain bed there it keeps 35's level)
    return MUSIC_VOL.get(room, 0.875 if ROOM36_BED == 'fountain' else 1.47)


def _tools(vgmstream=None):
    import wwise
    import svr10_superstar as S
    vg = wwise.find_vgmstream(vgmstream)
    if not vg:
        raise SystemExit('no vgmstream-cli (give --vgmstream or SVR2011_VGMSTREAM)')
    return vg, S.ffmpeg(), S.loudness


def _afs(disc, rel):
    import ps2_media
    try:
        return ps2_media.Afs(disc, rel)
    except Exception:   # noqa: BLE001 - (lower-case names on some extracts)
        return ps2_media.Afs(disc, rel.lower())


def _decode(vg, adx_bytes, work, stem):
    """ADX bytes -> (wav path of the whole stream, loop start, loop end or None)"""
    src, wav = os.path.join(work, stem + '.adx'), os.path.join(work, stem + '.wav')
    open(src, 'wb').write(adx_bytes)
    meta = subprocess.run([vg, '-m', src], capture_output=True, text=True).stdout
    r = subprocess.run([vg, '-i', '-o', wav, src], capture_output=True)
    os.remove(src)
    if r.returncode or not os.path.exists(wav):
        raise SystemExit('vgmstream could not decode %s' % stem)
    ls = re.search(r'loop start:\s*(\d+)', meta)
    le = re.search(r'loop end:\s*(\d+)', meta)
    return wav, int(ls.group(1)) if ls else 0, int(le.group(1)) if le else None


def _gain(folder):
    try:
        m = re.search(r'^gain=(-?[0-9.]+)', open(os.path.join(folder, 'music.txt')).read(), re.M)
        return float(m.group(1)) if m else None
    except OSError:
        return None


SONG_SECONDS, SONG_LUFS = 5, -60.0   # (shorter or quieter than this: a placeholder, not a song)


def _song(a, n, vg, work, stem):
    """entry n of the song archive -> its 16-bit stereo WAV (a mono song on both sides); ValueError(why) when it is no song.
    A disc that can't be read (OSError) is not that: it stops the conversion"""
    if n >= len(a.ents) or not a.ents[n][1]:
        raise ValueError('empty or missing')
    try:
        wav, _, _ = _decode(vg, a.get(n), work, stem)
    except SystemExit:
        raise ValueError('not a song vgmstream can play')
    with wave.open(wav, 'rb') as w:
        ch, width, rate, count = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        pcm = w.readframes(count) if ch == 1 and width == 2 else None
    why = ('%d channels, %d bit' % (ch, 8 * width) if width != 2 or ch > 2 else
           'only %.1f s long' % (count / rate) if count < SONG_SECONDS * rate else None)
    if why:
        os.remove(wav)
        raise ValueError(why)
    if pcm is not None:
        import numpy as np
        with wave.open(wav, 'wb') as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(rate)
            w.writeframes(np.repeat(np.frombuffer(pcm, '<i2'), 2).tobytes())
    return wav


def _from(folder):
    """the archive entry behind each bgmNN of a music folder"""
    try:
        m = re.search(r'^from=([0-9 ]+)', open(os.path.join(folder, 'music.txt')).read(), re.M)
    except OSError:
        m = None
    return [int(v) for v in m.group(1).split()] if m else list(range(TRACKS))


def replaced(folder):
    """-> [(song slot, the entry played there instead)] of a music folder; [] when the disc had all 16"""
    return [(i, n) for i, n in enumerate(_from(folder)) if i != n]


def _sources(good):
    """the archive entry for each of the 16 slots: its own if it plays; else the next good one of its shuffle group (of all, if
    the group has none), the least used first, so several gaps don't all get the same song"""
    src = [i if i in good else None for i in range(TRACKS)]
    for i in range(TRACKS):
        if src[i] is None:
            lo, hi = next(g for g in (tuple(map(int, x.split('-'))) for x in GROUPS.split()) if g[0] <= i <= g[1])
            near = [n for n in good if lo <= n <= hi] or list(good)
            src[i] = min(near, key=lambda n: (src.count(n), (n - i) % TRACKS))
    return src


def music(disc, out, vgmstream=None):
    """the 16 tracks -> out/bgm00.mp3 .. bgm15.mp3 + music.txt; -> gain (dB). Skipped when already there."""
    if _gain(out) is not None and all(os.path.exists(os.path.join(out, 'bgm%02d.mp3' % i)) for i in range(TRACKS)):
        return _gain(out)
    vg, ff, loud = _tools(vgmstream)
    a = _afs(disc, MUSIC_AFS)
    os.makedirs(out, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as work:
        good = {}                              # (entry: its WAV, its level)
        for i in range(TRACKS):
            try:
                wav = _song(a, i, vg, work, 'bgm%02d' % i)
                level = loud(wav)
                if not level > SONG_LUFS:
                    os.remove(wav)
                    raise ValueError('silent')
                good[i] = wav, level
            except ValueError as e:
                print('music: song %d of the disc is left out: %s' % (i, e), file=sys.stderr)
        if not good:
            raise SystemExit('hctp_music: none of the %d songs in %s can be played' % (TRACKS, MUSIC_AFS))
        src = _sources(good)
        levels = [good[n][1] for n in src]
        gain = TARGET_LUFS - sum(levels) / len(levels)
        for i, n in enumerate(src):
            subprocess.run([ff, '-hide_banner', '-loglevel', 'error', '-y', '-i', good[n][0], '-af', 'volume=%.2fdB' % gain,
                            '-c:a', 'libmp3lame', '-b:a', '192k', os.path.join(out, 'bgm%02d.mp3' % i)], check=True)
    open(os.path.join(out, 'music.txt'), 'w').write(
        'HCTP match playlist (BGM001.AFS 0-15), made from the player\'s disc by hctp_music.py\n'
        'tracks=%d\ngroups=%s\ngain=%.2f\nlufs=%s\n' % (TRACKS, GROUPS, gain, ' '.join('%.1f' % v for v in levels)) +
        ('' if src == list(range(TRACKS)) else 'from=%s\n' % ' '.join(map(str, src))))
    for i, n in replaced(out):
        print('music: song %d is played in place of song %d' % (n, i), file=sys.stderr)
    print('music: %d tracks, gain %+.2f dB -> %s' % (TRACKS, gain, out), file=sys.stderr)
    return gain


def music_echo(disc, rooms, out, vgmstream=None):
    """the songs' echoes these rooms need -> out/<echo folder>/bgmNN.mp3 (made once); -> the hctp.txt lines"""
    import numpy as np
    import hctp_echo
    if not hctp_echo.ON:
        return []
    of = {r: hctp_echo.ROOMS.get(r, hctp_echo.DEFAULT) for r in rooms}
    for k in sorted({k for k, _ in of.values()}):       # (the same echo for 2011's own sounds, made as they play)
        folder = os.path.join(out, hctp_echo.NAMES[k])
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, 'chip.txt'), 'w', newline='\n') as f:
            f.write(hctp_echo.chip(disc, k))
    missing = [(k, i) for k in sorted({k for k, _ in of.values()}) for i in range(TRACKS)
               if not os.path.exists(os.path.join(out, hctp_echo.NAMES[k], 'bgm%02d.mp3' % i))]
    if missing:
        vg, ff, _ = _tools(vgmstream)
        a, gain, src = _afs(disc, MUSIC_AFS), 10 ** (_gain(out) / 20), _from(out)
        with tempfile.TemporaryDirectory(dir=out) as work:
            for i in sorted({i for _, i in missing}):
                wav = _song(a, src[i], vg, work, 'bgm%02d' % i)   # (the entry bgmNN.mp3 was made from)
                with wave.open(wav, 'rb') as w:
                    rate, pcm = w.getframerate(), w.readframes(w.getnframes())
                os.remove(wav)
                for k in [k for k, j in missing if j == i]:
                    wet = hctp_echo.alone(disc, k, pcm, rate) * gain
                    folder = os.path.join(out, hctp_echo.NAMES[k])
                    os.makedirs(folder, exist_ok=True)
                    part = os.path.join(work, 'part.mp3')
                    subprocess.run([ff, '-hide_banner', '-loglevel', 'error', '-y', '-f', 'f32le', '-ar', str(rate), '-ac', '2',
                                    '-i', '-', '-c:a', 'libmp3lame', '-b:a', '80k', part],
                                   input=(wet / 32768).astype(np.float32).tobytes(), check=True)
                    os.replace(part, os.path.join(folder, 'bgm%02d.mp3' % i))
                    print('music echo: %s bgm%02d, peak %.2f' % (hctp_echo.NAMES[k], i, np.abs(wet).max() / 32768),
                          file=sys.stderr)
    return ['musicecho %d %s vol=%.4f' % (r, hctp_echo.NAMES[k], d / 127) for r, (k, d) in of.items()]


def amb(disc, room, mod, gain, vgmstream=None, rel='audio'):
    """room's ambience loop -> mod/rel/amb<room>.wav (room 36 with ROOM36_BED fountain: also amb36_fountain.wav); -> the hctp.txt line"""
    line = 'amb %d %s/amb%d.wav vol=%.2f' % (room, rel, room, AMB_VOL)
    _amb_file(disc, env_entry(room), os.path.join(mod, rel), 'amb%d.wav' % room, gain, vgmstream, room)
    if room == 36 and ROOM36_BED == 'fountain':
        _amb_file(disc, env_entry(35), os.path.join(mod, rel), 'amb36_fountain.wav', gain, vgmstream, room)
        line = 'amb 36 %s/amb36_fountain.wav vol=%.2f' % (rel, AMB_VOL)
    return line


def cheer(disc, mod, gain, vgmstream=None, rel='audio'):
    """the winner's scene after a match (ALL-51): cheer 0x12F, which CSD5EnvironmentSounds::Play (0x1ae450) plays as BG_ENV entry 3,
    looped, at the beds' level [C]. The scene is in an arena: its echo is the generic one (room 36's). One file a mod, whatever its
    rooms; no room has the number 0, so nothing but the scene plays it. -> the hctp.txt line"""
    _amb_file(disc, WINNER_ENTRY, os.path.join(mod, rel), 'winner_cheer.wav', gain, vgmstream, 36)
    return 'amb 0 %s/winner_cheer.wav vol=%.2f' % (rel, AMB_VOL)


def _amb_file(disc, n, folder, name, gain, vgmstream, room):
    vg, ff, _ = _tools(vgmstream)
    os.makedirs(folder, exist_ok=True)
    out = os.path.join(folder, name)
    with tempfile.TemporaryDirectory(dir=folder) as work:
        wav, ls, le = _decode(vg, _afs(disc, ENV_AFS).get(n), work, 'env%d' % n)
        trim = 'atrim=start_sample=%d%s,asetpts=N/SR/TB,' % (ls, ':end_sample=%d' % le if le else '')
        subprocess.run([ff, '-hide_banner', '-loglevel', 'error', '-y', '-i', wav,
                        '-af', trim + 'volume=%.2fdB' % gain, '-c:a', 'pcm_s16le', out], check=True)
        os.remove(wav)
    # HCTP's streams go through the room's echo too [C: re_audio.md 16]: folded round the loop. (The music's is
    # music_echo's; not room 35's water layer, 29 dB under.)
    import hctp_echo
    with wave.open(out, 'rb') as w:
        par, pcm = w.getparams(), w.readframes(w.getnframes())
    pcm = hctp_echo.apply(disc, room, pcm, par.framerate, loop=True, channels=par.nchannels)
    with wave.open(out, 'wb') as w:
        w.setparams(par)
        w.writeframes(pcm)
    print('amb: BG_ENV %d, loop %d..%s -> %s' % (n, ls, le, out), file=sys.stderr)


def music_line(room, mod, shared):
    return 'music %s vol=%.3f' % (os.path.relpath(shared, mod).replace('\\', '/'), music_vol(room))


def water35(disc, mod, gain, rel='audio', seconds=96):
    """room 35's second loop: StartBG_Env's PlayEnvInGame(0x13F) = SE 319, LIST 189 -> B8B5 sequence 8 [C]: program 95,
    two looped noise samples. The sequence [C]: volume 127, expression 80, note 82 at velocity 60 and note 65 at 40,
    held 30 s, again and again. Each layer: note + the split's transpose - the sample's root, at program x split x
    sample volume x velocity x expression (velocity and expression taken as linear [G]).
    The samples' loops last 0.51 and 0.93 s and are heard as a pulse, so each layer is laid from pieces of its loop at
    random places, crossfaded (OUR choice: the same noise without the pulse). Wraps round without a step.
    -> the hctp.txt line"""
    import array
    import numpy as np
    import hctp_sound as HS
    import hctp_unpack
    import hctp_se
    o, s = hctp_se._entries(disc)['B8B5']
    p = dict(hctp_unpack.pac(disc.read('PAC/SOUND.PAC', o, s)))
    hd, bd = p[0], p[1]
    p0, prog = HS._chunk(hd, b'gorP')
    s0, sets = HS._chunk(hd, b'tesS')
    m0, smpl = HS._chunk(hd, b'lpmS')
    v0, vagi = HS._chunk(hd, b'igaV')
    starts = sorted(struct.unpack_from('<I', hd, v0 + x)[0] for x in vagi if x >= 0)
    po = p0 + prog[95]
    out_rate = 32000
    grain = out_rate // 5                      # (pieces of 0.4 s, shorter than either loop, a new one every 0.2 s)
    count = seconds * out_rate // grain
    n_out = count * grain
    fade = np.sin(np.pi * (np.arange(2 * grain) + 0.5) / (2 * grain))   # (equal power: sin^2 + cos^2)
    rng = np.random.default_rng(319)           # (the same file every time)
    mix = np.zeros(n_out)
    for note, vel in ((82, 60), (65, 40)):
        for i in range(hd[po + 4]):
            q = po + struct.unpack_from('<I', hd, po)[0] + 20 * i
            st, lo, _, hi = struct.unpack_from('<HBBB', hd, q)   # (set, range low, crossfade, range high)
            if not lo <= note <= hi:
                continue
            mo = m0 + smpl[struct.unpack_from('<H', hd, s0 + sets[st] + 4)[0]]
            off, rate = struct.unpack_from('<IH', hd, v0 + vagi[struct.unpack_from('<H', hd, mo)[0]])
            end = next((x for x in starts if x > off), None)
            pcm = np.array(array.array('h', HS.adpcm(bd, off, end)), float)
            # the loop region: from the block flagged loop-start (flag 4/6) to the end
            b = off
            while b < (end or len(bd)) and not bd[b + 1] & 4:
                b += 16
            loop = pcm[(b - off) // 16 * 28:]
            if not len(loop):
                loop = pcm
            # one turn of the loop at the note's pitch, resampled by its spectrum (nothing folds back)
            semi = note + struct.unpack_from('<b', hd, q + 18)[0] - hd[mo + 11]
            turn = int(round(len(loop) * out_rate / (rate * 2 ** (semi / 12))))
            spec = np.fft.rfft(loop)
            new = np.zeros(turn // 2 + 1, complex)
            k = min(len(spec), len(new))
            new[:k] = spec[:k]
            one = np.fft.irfft(new, turn) * turn / len(loop)
            g = hd[po + 6] * hd[q + 16] * hd[mo + 16] / 127.0 ** 3 * vel / 127.0 * 80 / 127.0
            for j in range(count):
                at = (np.arange(2 * grain) + rng.integers(turn)) % turn
                np.add.at(mix, (np.arange(2 * grain) + j * grain) % n_out, one[at] * fade * g)
    data = np.clip(np.rint(mix * 10 ** (gain / 20)), -32768, 32767).astype('<i2')
    os.makedirs(os.path.join(mod, rel), exist_ok=True)
    HS.write_wav(os.path.join(mod, rel, 'amb35_water.wav'), data.tobytes(), out_rate)
    print('amb 35 water: SE 319 (B8B5 program 95, notes 82 / 65) %d s' % seconds, file=sys.stderr)
    return 'amb 35 %s/amb35_water.wav vol=%.2f' % (rel, WATER_VOL)


def room_lines(disc, rooms, mod, shared, vgmstream=None):
    """everything one mod needs: the shared music (made once) + each room's ambience -> hctp.txt lines
    (a world: one amb per room; the music line once, with the first room's vol; room 35 a second amb, its water)"""
    gain = music(disc, shared, vgmstream)
    lines = [music_line(rooms[0], mod, shared)] + music_echo(disc, rooms, shared, vgmstream) + [amb(disc, r, mod, gain, vgmstream) for r in rooms]
    lines.append('doorse=' + DOOR_SE)
    if 35 in rooms or (36 in rooms and ROOM36_BED == 'fountain'):
        line = water35(disc, mod, gain)
        if 35 in rooms:
            lines.append(line)
        if 36 in rooms and ROOM36_BED == 'fountain':   # (OUR choice, not HCTP's: 36 has the jet; HCTP plays 319 in 35 only)
            lines.append(line.replace('amb 35 ', 'amb 36 ', 1))
    lines.append(cheer(disc, mod, gain, vgmstream))
    return lines


if __name__ == '__main__':
    import argparse
    import discfs
    ap = argparse.ArgumentParser()
    ap.add_argument('disc')
    ap.add_argument('what', choices=('music', 'amb', 'cheer'))
    ap.add_argument('args', nargs='+')
    ap.add_argument('--music', help='the shared music folder (amb: its gain)')
    ap.add_argument('--vgmstream')
    o = ap.parse_args()
    with discfs.open(o.disc) as d:
        if o.what == 'music':
            print('gain=%.2f' % music(d, o.args[0], o.vgmstream))
        elif o.what == 'cheer':
            g = _gain(o.music) if o.music else None
            if g is None:
                raise SystemExit('cheer: --music <the shared music folder> is needed (its music.txt has the level)')
            line = cheer(d, o.args[0], g, o.vgmstream)
            print(line)
            text = os.path.join(o.args[0], 'hctp.txt')
            if os.path.isfile(text):
                with open(text, encoding='utf-8', newline='') as f:
                    old = f.read()
                if not re.search(r'^amb 0 ', old, re.M):
                    nl = '\r\n' if '\r\n' in old else '\n'
                    with open(text, 'a', encoding='utf-8', newline='') as f:
                        f.write(('' if old.endswith('\n') or not old else nl) + line + nl)
        else:
            room, mod = int(o.args[0]), o.args[1]
            g = _gain(o.music) if o.music else None
            if g is None:
                g = music(d, o.music or os.path.join(os.path.dirname(os.path.abspath(mod)), SHARED), o.vgmstream)
            if o.music:
                print(music_line(room, mod, o.music))
                print('\n'.join(music_echo(d, [room], o.music, o.vgmstream)))
            print(amb(d, room, mod, g, o.vgmstream))
