"""A weapon mod with sounds of its own, for the tests own_sounds_*.test: the game's own chair, read from the player's files, tones made here, and two bad entries.

    python port/tools/dev/make_own_sounds_mod.py <.../pac/bg/bgEtc.pac> <folder to make it in>

Writes <folder>/own_sounds_test (0.4 MB; it has a model of the game in it: never into the repo). It is held, thrown and broken as the chair (like=4), and breaks at its second hit.
The log should say: hit 2, drop 1, break 1, one "is left out" for ../out.wav and one for missing.wav."""
import math
import os
import struct
import sys

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [TOOLS, os.path.join(TOOLS, 'hctp')]
import hctp_weapons  # noqa: E402
import svrfmt  # noqa: E402


def tone(path, hz, seconds, rate):
    n = int(rate * seconds)
    pcm = b''.join(struct.pack('<h', int(16000 * math.sin(2 * math.pi * hz * i / rate) * (1 - i / n))) for i in range(n))
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(pcm)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, rate, rate * 2, 2, 16) + b'data' + struct.pack('<I', len(pcm)) + pcm)


def chair(pac):
    for kind, entries in svrfmt.epac_read(open(pac, 'rb').read())[1]:
        for name, data in entries:
            if kind == b'STG ' and name == b'WPON':
                for number, pack in svrfmt.pach_read(hctp_weapons._unpack(data)):
                    if number == 4:
                        return pack
    raise SystemExit('no weapon 4 in ' + pac)


def main(source, weapons):
    out = os.path.join(weapons, 'own_sounds_test')
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'weapon.pac'), 'wb') as f:
        f.write(chair(source))
    tone(os.path.join(out, 'hit1.wav'), 440, 0.3, 48000)
    tone(os.path.join(out, 'hit2.wav'), 660, 0.3, 44100)
    tone(os.path.join(out, 'drop.wav'), 220, 0.4, 22050)
    tone(os.path.join(out, 'break.wav'), 880, 0.8, 48000)
    with open(os.path.join(out, 'manifest.txt'), 'w', newline='\n') as f:
        f.write('type=weapon\nid=own_sounds_test\nname=Own Sounds Test\nlike=4\nbreak_hits=2\npool=extreme,backstage\n'
                'sound_hit=hit1.wav, hit2.wav, ../out.wav\nsound_drop=drop.wav\nsound_break=break.wav,missing.wav\n')
    print(out)


if __name__ == '__main__':
    main(*sys.argv[1:3])
