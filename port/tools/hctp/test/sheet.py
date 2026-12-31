"""sheet.py - a contact sheet of a run's shots (shot_<ms>.png, or any pngs given).

    py sheet.py <run folder> [--cols 4] [--width 480] [--out <png>] [--pattern shot_*.png]

Each tile is labelled with its file name (the match time in ms for dbg shots). Writes <run>/sheet.png.
"""
import argparse
import glob
import os
import re

from PIL import Image, ImageDraw


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('run')
    ap.add_argument('--cols', type=int, default=4)
    ap.add_argument('--width', type=int, default=480)
    ap.add_argument('--out')
    ap.add_argument('--pattern', default='shot_*.png')
    a = ap.parse_args()
    files = sorted(glob.glob(os.path.join(a.run, a.pattern)),
                   key=lambda p: int((re.findall(r'(\d+)', os.path.basename(p)) or ['0'])[-1]))
    if not files:
        raise SystemExit('no %s in %s' % (a.pattern, a.run))
    ims = [Image.open(p).convert('RGB') for p in files]
    w = a.width
    h = int(ims[0].height * w / ims[0].width)
    rows = (len(ims) + a.cols - 1) // a.cols
    sheet = Image.new('RGB', (a.cols * w, rows * (h + 18)), (24, 24, 24))
    d = ImageDraw.Draw(sheet)
    for k, (p, im) in enumerate(zip(files, ims)):
        x, y = (k % a.cols) * w, (k // a.cols) * (h + 18)
        sheet.paste(im.resize((w, h)), (x, y + 18))
        name = os.path.basename(p)
        ms = re.findall(r'(\d+)', name)
        label = '%s  (%.1f s)' % (name, int(ms[-1]) / 1000) if ms and name.startswith('shot_') else name
        d.text((x + 4, y + 3), label, fill=(230, 230, 230))
    out = a.out or os.path.join(a.run, 'sheet.png')
    sheet.save(out)
    print(out, len(ims), 'shots')


if __name__ == '__main__':
    main()
