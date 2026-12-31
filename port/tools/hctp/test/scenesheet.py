"""scenesheet.py - a contact sheet of the shots taken around a log event (a door scene), by the game log's times.

    py scenesheet.py <run folder> "<log text of the start>" [--before 0.5] [--after 7] [--every 1] [--cols 6] [--out png]

Takes the dbg shots ("SVRDBG: shot shot_<ms>.png" lines) whose log time is from <before> s ahead of the first line
holding the text to <after> s past it; every <every>-th of them. Labels: seconds from the event. For door scenes:
"door scene: door 202".
"""
import argparse
import os
import re
from datetime import datetime

from PIL import Image, ImageDraw


def ts(line):
    m = re.match(r'^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+)\]', line)
    return datetime.strptime(m.group(1)[:26], '%Y-%m-%d %H:%M:%S.%f').timestamp() if m else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('run')
    ap.add_argument('text')
    ap.add_argument('--before', type=float, default=0.5)
    ap.add_argument('--after', type=float, default=7.0)
    ap.add_argument('--every', type=int, default=1)
    ap.add_argument('--cols', type=int, default=6)
    ap.add_argument('--width', type=int, default=360)
    ap.add_argument('--out')
    a = ap.parse_args()
    # (a shot's name is its time from the match's start - the log line comes when it is written, out of order: so
    # the event's time from the match's start, the "replay recorder recording" line, picks the shots by name)
    t0, zero = None, None
    for line in open(os.path.join(a.run, 'game.log'), encoding='utf-8', errors='replace'):
        if zero is None and 'frame rate: replay recorder recording' in line:
            zero = ts(line)
        if t0 is None and a.text in line:
            t0 = ts(line)
    if t0 is None or zero is None:
        raise SystemExit('no "%s" (or no match start) in the log' % a.text)
    ev = t0 - zero
    shots = sorted((int(re.findall(r'\d+', n)[0]) / 1000.0, n) for n in os.listdir(a.run) if re.match(r'shot_\d+\.png$', n))
    pick = [(t - ev, n) for t, n in shots if ev - a.before <= t <= ev + a.after]
    pick = pick[::a.every]
    if not pick:
        raise SystemExit('no shots in that window')
    ims = [Image.open(os.path.join(a.run, n)).convert('RGB') for _, n in pick]
    w = a.width
    h = int(ims[0].height * w / ims[0].width)
    rows = (len(ims) + a.cols - 1) // a.cols
    sheet = Image.new('RGB', (a.cols * w, rows * (h + 16)), (20, 20, 20))
    d = ImageDraw.Draw(sheet)
    for k, ((dt, n), im) in enumerate(zip(pick, ims)):
        x, y = (k % a.cols) * w, (k // a.cols) * (h + 16)
        sheet.paste(im.resize((w, h)), (x, y + 16))
        d.text((x + 3, y + 2), '%+.1f s  %s' % (dt, n), fill=(230, 230, 230))
    out = a.out or os.path.join(a.run, 'scene_%s.png' % re.sub(r'\W+', '_', a.text)[:40])
    sheet.save(out)
    print(out, len(pick), 'shots')


if __name__ == '__main__':
    main()
