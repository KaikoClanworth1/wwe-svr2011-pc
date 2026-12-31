"""The words SYM shows at the end of a match (LoopResult 0x138ab0, sym-rules 29 Dec), from the player's own disc: words/<name>.png beside
hctp.txt, with their transparency, in the disc's size. They are for the Slobber Knocker and I QUIT in SYM's rooms (port/src/sym) and decide nothing;
place, size on the screen and time are the code's. A folder without all of them shows none.

The background isn't quite see-through in all of them (pin 10, fall 6 of 255), as on the disc. The pack of TIM2 pictures is part 0 of entry 50200 of every stage, the same in all of them.

    py sym_words.py <unpacked disc parts> <folder>"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if __name__ == '__main__':
    sys.path[:0] = [HERE, os.path.dirname(HERE)]

# name: (its place in the pack, width, height)
WORDS = {'pin': (50, 64, 32), 'fall': (28, 128, 32), 'ko': (29, 64, 32), 'draw': (30, 128, 32), 'give': (31, 64, 32), 'up': (32, 64, 32),
         'time': (36, 64, 32), 'out': (37, 64, 32), 'iquit': (49, 128, 32), 'dq': (33, 64, 32), 'ring': (34, 128, 32)}     # (dq, ring: nothing asks for them yet)


def pictures(unpacked, room=120):
    """{name: RGBA}; SystemExit says what is wrong"""
    import ps2_char
    out = {}
    for name, (n, w, h) in WORDS.items():
        p = os.path.join(unpacked, 'bg', 'stg_%04d' % room, '50200', '00000', '%05d.bin' % n)
        try:
            pic = ps2_char.tim2(open(p, 'rb').read())
        except (OSError, ps2_char.BadInput) as e:
            raise SystemExit('the word %s: %s' % (name, e))
        if pic.shape != (h, w, 4) or pic[0, 0, 3] > 32 or pic[..., 3].max() < 200:
            raise SystemExit('the word %s is not the picture we know: %s' % (name, pic.shape))
        out[name] = pic
    return out


def write(unpacked, mod, room=120):
    """-> what went wrong, '' if nothing (a room is whole without them)"""
    from PIL import Image
    try:
        pics = pictures(unpacked, room)         # (first: all or none)
    except SystemExit as e:
        return 'no words/: %s' % e
    os.makedirs(os.path.join(mod, 'words'), exist_ok=True)
    for name, pic in pics.items():
        Image.fromarray(pic, 'RGBA').save(os.path.join(mod, 'words', name + '.png'))
    return ''


if __name__ == '__main__':
    print(write(*sys.argv[1:3]) or 'words/: %d pictures' % len(WORDS))
