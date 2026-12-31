"""Pictures of built SYM rooms without the game (hctp/vs_picture.py's renderer: textures, baked light, blending).

    py shots.py <unpacked folder> <mods folder> <out folder> [room ...]     -> <out>/sym1NN.png: four views a room

    py shots.py --best <unpacked> <mods> <out>      -> <out>/sym1NN_<name>.jpg, the one best view of each room, and all_rooms.jpg

The eye stands at the men's start place and looks to -z, +x, -x, +z (2011's axes). Disc data: never in git."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import numpy as np  # noqa: E402
import sym_tables as T  # noqa: E402
import vs_picture  # noqa: E402


BEST = {120: '-z', 122: '-x', 123: '-x', 124: '-x', 125: '-z', 126: '-x', 127: '-z', 128: '+x', 129: '+x', 132: '-z', 133: '+x',
        134: '-z', 136: '-x', 138: '+z'}


def views(cx, cy, cz):
    """Eye height (17 units over the floor; y points down) at the start place, looking to the four sides."""
    eye = (cx, cy - 17, cz)
    return {'-z': (eye, (cx, cy - 12, cz - 50)), '+x': (eye, (cx + 50, cy - 12, cz)),
            '-x': (eye, (cx - 50, cy - 12, cz)), '+z': (eye, (cx, cy - 12, cz + 50))}


def main(unpacked, mods, out, rooms):
    from PIL import Image
    import sym_motion
    sym_motion.root_in_pictures()
    w, h = 640, 360
    for room in rooms:
        mod = os.path.join(mods, 'sym%d' % room)
        dx, dz = T.offset(os.path.join(unpacked, 'bg', 'stg_%04d' % room))
        x, y, z = T.centre(unpacked, room)
        tex, sets = vs_picture.scene(mod, room)
        sheet = Image.new('RGB', (2 * w, 2 * h))
        for k, (eye, at) in enumerate(views(dx - x, y, dz - z).values()):
            im = vs_picture.render(tex, sets, eye, at, 75, w, h)
            sheet.paste(Image.fromarray((np.clip(im, 0, 1) * 255).astype(np.uint8)), (k % 2 * w, k // 2 * h))
        sheet.save(os.path.join(out, 'sym%d.png' % room))
        print(room, flush=True)


def best(unpacked, mods, out):
    from PIL import Image, ImageDraw
    import sym_motion
    sym_motion.root_in_pictures()
    w, h, small = 1280, 720, []
    for room, side in BEST.items():
        dx, dz = T.offset(os.path.join(unpacked, 'bg', 'stg_%04d' % room))
        x, y, z = T.centre(unpacked, room)
        tex, sets = vs_picture.scene(os.path.join(mods, 'sym%d' % room), room)
        eye, at = views(dx - x, y, dz - z)[side]
        im = Image.fromarray((np.clip(vs_picture.render(tex, sets, eye, at, 75, w, h), 0, 1) * 255).astype(np.uint8))
        im.save(os.path.join(out, 'sym%d_%s.jpg' % (room, T.NAMES[room].lower().replace(' ', '_'))), quality=90)
        im = im.resize((480, 270), Image.LANCZOS)
        ImageDraw.Draw(im).text((8, 6), T.NAMES[room], fill='white', stroke_width=2, stroke_fill='black', font_size=20)
        small.append(im)
        print(room, flush=True)
    sheet = Image.new('RGB', (4 * 480, (len(small) + 3) // 4 * 270))
    for k, im in enumerate(small):
        sheet.paste(im, (k % 4 * 480, k // 4 * 270))
    sheet.save(os.path.join(out, 'all_rooms.jpg'), quality=90)


if __name__ == '__main__':
    if sys.argv[1:2] == ['--best']:
        sys.exit(best(*sys.argv[2:5]))
    a = sys.argv[1:]
    main(a[0], a[1], a[2], [int(r) for r in a[3:]] or T.ORDER)
