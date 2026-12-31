"""The mark that turns over the title holder's head in HCTP's 10 minute match, as one more object of a package.

HCTP [C code]: CYmpCtrlGame2D::DrawTitleMark 0x2997b0 draws model 1002 of GAME2D.PAC, GA2D / DALL, part 3 (its models 1000-1016;
part 3's entry 0 has their pictures), lit by an even 0.5 (as painted) without the room's light, in the normal blend. Its
place is the man's head + 11 x his height factor up, its turn grows by 0.01 a draw. The origin is under its lower tip.

2011 side: one object for a whole package, far under the floor until the core moves it. hctp.txt, above every room line:
    titlemark <record> <model> <x0> <x1> <y0> <y1> <z0> <z1>      (the model's size, y down)
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE]

PARTS, PICTURES, MODEL = 3, 0, 1002
PARKED = 5000.0


def unpack(disc, out):
    """the model and its pictures from the disc -> out/title_mark.yobj, .bin"""
    import hctp_unpack as U
    sub = dict(U.pac(U.unbpe(dict(U.pac(U.entry(disc, 'PAC/GAME2D.PAC', 'GA2D', 'DALL')))[PARTS])))
    for n, x in ((MODEL, 'yobj'), (PICTURES, 'bin')):
        with open(os.path.join(out, 'title_mark.' + x), 'wb') as f:
            f.write(U.unbpe(sub[n]))


def add(unpacked, tmpl, spec, tex, folder, record):
    """the object at the end of a package's spec, its picture into tex; -> its hctp.txt line, or None (an unpack without it)"""
    import hctp2jboy
    import hctp_fake56
    import hctp_light
    import jboy
    import yobj
    src = os.path.join(unpacked, 'title_mark.')
    if not os.path.exists(src + 'yobj'):
        return None
    M = yobj.read(open(src + 'yobj', 'rb').read())
    bank = yobj.texbank(open(src + 'bin', 'rb').read())
    J = hctp2jboy.convert(hctp_light.bake(M, ([(np.array([0.0, 1.0, 0.0]), np.zeros(3))], np.full(3, 0.5))), tmpl, keep_nodes=False, double_sided=True)
    hctp2jboy.drop_model_node(J)
    hctp2jboy.palette_from_1(J)
    for t in J.textures:
        if t in tex:
            raise SystemExit('the title mark\'s picture %s has a name that is taken' % t)
        tex[t] = hctp_fake56.dds(bank[t], hctp_fake56.alpha_kind(bank[t], t))
    path = os.path.abspath(os.path.join(folder, 'title_mark.jboy'))
    with open(path, 'wb') as f:
        f.write(jboy.write(J))
    spec.append(dict(model=path, pos=(0.0, PARKED, 0.0), ry=0.0, note='title mark', idle=0))
    lo = [min(float(m['pos'][:, k].min()) for m in M.meshes) for k in range(3)]
    hi = [max(float(m['pos'][:, k].max()) for m in M.meshes) for k in range(3)]
    return 'titlemark %d %d %s' % (record, MODEL, ' '.join('%.2f %.2f' % (a, b) for a, b in zip(lo, hi)))
