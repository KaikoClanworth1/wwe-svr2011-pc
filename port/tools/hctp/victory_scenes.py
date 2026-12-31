"""HCTP's victory scenes (EVTDORA.PAC) -> a 2011 move pack + the lines that say whose is whose (audit row ALL-50).

    py victory_scenes.py <HCTP PAC folder> <2011 pac folder> <out folder>

out/pack.txt, out/victory/*.bin   every scene as 2011 scene 6800 + (HCTP's number - 6200): 6801 .. 6895 are free in 2011
                                  (its own are 6000 + a superstar's id, 6700 and 6702)
out/victory.txt                   'victory <scene> <NAME>|<NAME>..', 'victory <scene> *man' / '*woman' / '*pair' (who has none)

Who gets which: re_play_rules.md 15.9. HCTP plays one after each backstage match with a winner, in the arena chosen for the
match. Converted as an entrance is (tools/hctp_entrance.py), no ground fix; one segment, one camera with its zoom. Everything
is read from the player's own disc. What stays behind: HCTP's sounds in the scene (event 192).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..'))
sys.path.insert(0, HERE)
import entrance_port as EP  # noqa: E402
import hctp_entrance as H  # noqa: E402
import svr08_entrance as S  # noqa: E402
import ymks as Y  # noqa: E402

FIRST = 6800
GENERIC = 13902   # (2011's own victory scenes: the game puts the winner in)
WHO = {6201: 'THE ROCK', 6203: 'TRIPLE H', 6204: 'UNDERTAKER', 6205: 'ROB VAN DAM', 6206: 'KURT ANGLE', 6207: 'CHRIS JERICHO',
       6209: 'BOOKER T', 6210: 'CHRIS BENOIT|TAZZ', 6211: 'EDGE', 6212: 'CHRISTIAN', 6213: 'MATT HARDY', 6214: 'JEFF HARDY',
       6215: 'LITA', 6216: 'BUBBA RAY DUDLEY', 6218: 'WILLIAM REGAL', 6219: 'LANCE STORM', 6221: 'STEPHANIE MCMAHON',
       6224: 'REY MYSTERIO', 6227: 'BIG SHOW', 6228: 'TRISH STRATUS', 6229: 'TAJIRI', 6230: 'RIKISHI', 6231: 'RIC FLAIR',
       6232: 'STACY KEIBLER', 6233: 'HULK HOGAN', 6235: 'TORRIE WILSON', 6237: 'BILLY GUNN', 6238: 'A-TRAIN', 6239: 'VICTORIA',
       6241: 'THE HURRICANE', 6242: 'JOHN CENA', 6244: 'ERIC BISCHOFF|RICO|CHAVO GUERRERO|SHELTON BENJAMIN|ULTIMATE WARRIOR',
       6245: 'SHAWN MICHAELS', 6246: 'STEVE AUSTIN', 6247: 'GOLDUST',
       6259: 'KANE|D-VON DUDLEY|SCOTT STEINER|VINCE MCMAHON|BRADSHAW|TEST|BROCK LESNAR|GOLDBERG|KEVIN NASH|MOLLY HOLLY|SPIKE DUDLEY',
       6258: '*man', 6260: '*woman', 6295: '*pair'}   # (6258 also has Batista, Orton and the rest: '*man' is the same scene)


def scenes(pac_folder):
    ents = H.dpac(open(os.path.join(pac_folder, 'EVTDORA.PAC'), 'rb').read())
    return dict(banks={int(n): b for g, n, b in ents if g == 'EVDR' and n.isdigit()},
                sevp=next(b for g, n, b in ents if n == 'SEVP'), sydt=None)


def convert(src, scene):
    """-> (script, tracks) of 2011's scene FIRST + scene - 6200"""
    evp, evt, _, _ = H.build(scene, FIRST + scene - 6200, src, 'HCTP victory %d' % scene, ground_fix=False)
    e = S.parse_evp(evp, '2011')
    for o in e['objs']:
        if (o['t0'], o['t1']) == S.TYPE_CHAR:
            o['model'] = GENERIC
    evp = S.build_evp(e)
    S.parse_evp(evp, '2011')
    b = Y.read_bank(evt)
    for t in b.entries:
        if t['data']:
            for _, r in Y.parse_stream(t['data']).records():
                ev, _ = Y.split_record(r)
                if ev and not Y.parse_events(ev, b.T)[1]:
                    raise SystemExit('victory scene %d: an event block 2011 cannot walk (%d, %d, %d)' % (scene, t['id'], t['x'], t['y']))
    return evp, evt


def build(pac_folder, pac11, out):
    """-> the 'victory' lines; the pack in out"""
    EP.hand_library(pac11)
    src = scenes(pac_folder)
    os.makedirs(os.path.join(out, 'victory'), exist_ok=True)
    pack, who = ["# HCTP's victory scenes, converted from the player's own disc"], []
    for scene, names in sorted(WHO.items()):
        n = FIRST + scene - 6200
        for group, data, suf in zip(EP.VICTORY_GROUPS, convert(src, scene), ('evp', 'evt')):
            fn = 'victory/%d_%s.bin' % (n, suf)
            open(os.path.join(out, fn), 'wb').write(data)
            pack.append('pacentry %s %s %d %s' % (EP.VICTORY_PAC, group, n, fn))
        who.append('victory %d %s' % (n, names))
    open(os.path.join(out, 'pack.txt'), 'w', newline='\r\n').write('\n'.join(pack) + '\n')
    open(os.path.join(out, 'victory.txt'), 'w', newline='\r\n').write('\n'.join(who) + '\n')
    return who


if __name__ == '__main__':
    if len(sys.argv) != 4:
        raise SystemExit(__doc__)
    print('%d victory scenes' % len(build(*sys.argv[1:])))
