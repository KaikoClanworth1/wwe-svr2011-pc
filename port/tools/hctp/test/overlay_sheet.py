"""overlay_sheet.py <label> <mods folder> [<label2> <mods folder2>] - the sheet of overlay_set.sh's runs: per prop the shot
with its collision (yellow) over it; with a second label side by side. -> runs/keep/user/overlay_<labels>.png"""
import glob, math, os, subprocess, sys
from PIL import Image, ImageDraw
R = 'E:/SvR2011 Work/hctp/runs/'
here = os.path.dirname(os.path.abspath(__file__))
sets = list(zip(sys.argv[1::2], sys.argv[2::2]))
props = []
for lab, _ in sets:
    for d in sorted(glob.glob(R + f'ov_{lab}_*')):
        p = os.path.basename(d)[len(f'ov_{lab}_'):]
        if p not in props: props.append(p)
NAMES = {'202': '202_1', '207': '207_8', '220': '220_17', '310': '310_0', '318': '318_7', '320': '320_9', '430': '430_9',
         '435': '435_10', '550': '550_16', '700': '700_0', '705': '705_3', '700b': '700_0', '707': '707_5', '512': ''}
n = len(sets); cols = 4 // n * n; rows = -(-len(props) * n // cols)
W = Image.new('RGB', (cols * 640, rows * 424)); D = ImageDraw.Draw(W)
for i, (p, (lab, mods)) in enumerate((p, s) for p in props for s in sets):
    d = R + f'ov_{lab}_{p}/'; x, y = i % cols * 640, i // cols * 424
    D.text((x + 4, y + 6), f'{p}  {lab}', fill='yellow')
    if not os.path.exists(d + 'view.txt'): D.text((x + 200, y + 200), 'NOT RUN', fill='red'); continue
    room, view = open(d + 'view.txt').read().split()
    v = view.split(',')  # (a 7th number is the lens by the door shots' formula: 50 = the game's own, 17 degrees)
    fov = '17' if len(v) < 7 else str(2 * math.degrees(math.atan(math.tan(math.radians(8.5)) * math.tan(math.radians(float(v[6]) / 2)) / math.tan(math.radians(25)))))
    view = ','.join(v[:6])
    shots = sorted(glob.glob(d + 'shot_*.png'))
    if not shots: D.text((x + 200, y + 200), 'NO SHOT', fill='red'); continue
    out = d + 'overlay.png'
    r = subprocess.run([sys.executable, here + '/overlay.py', shots[len(shots) // 2], f'{mods}/hctp{room}', '--view=' + view, '--fov', fov,
                        '--room-tris', '--props', NAMES.get(p, ''), '--out', out, '--width', '1280'], capture_output=True, text=True)
    print(p, lab, r.stdout.strip()[:200], r.stderr.strip()[-200:])
    if os.path.exists(out): W.paste(Image.open(out).convert('RGB').resize((640, 400)), (x, y + 24))
o = R + 'keep/user/overlay_' + '_'.join(s[0] for s in sets) + '.png'; W.save(o); print(o)
