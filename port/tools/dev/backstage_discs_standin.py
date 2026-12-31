#!/usr/bin/env python3
"""A stand-in for tools/backstage_discs.py's check, make and save, to work on the Mod Maker's page "Rooms from your
discs" without the converters. It reads no disc (a file's name
with "pain" or "mouth" in it is that game) and makes no room: the mod it writes has the right folders, rows and
numbers around empty files, and must never be started in the game or packaged.
    SVR2011_TEST_BACKSTAGE_DISCS=dev/backstage_discs_standin.py   the Mod Maker runs it
    STANDIN_SECONDS=8   how long a game takes      STANDIN_FAIL=<message>   stops half way with it      STANDIN_WARN=<message>   the disc's warning
"""
import argparse, json, os, shutil, sys, time, zipfile

ROWS = {'hctp': [('hctpworld', 30), ('hctpfountain', 35)], 'sym': [('symworld', 120), ('symcity', 126)]}
INFO = {'hctp': dict(name='Here Comes the Pain', serial='SLES_520.36', mod_mb=230, work_mb=900, minutes=12),
        'sym': dict(name='Shut Your Mouth', serial='SLES_512.83', mod_mb=200, work_mb=900, minutes=12)}

WARN = os.environ.get('STANDIN_WARN', '')


def answer(ok, **k):
    print(json.dumps(dict(ok=ok, **k)))
    sys.exit(0 if ok else 1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('command', choices=['check', 'make', 'save'])
    for a in ('--src', '--hctp', '--sym', '--game', '--out', '--work', '--mod', '--name', '--author', '--version'):
        ap.add_argument(a)
    a = ap.parse_args()
    if a.command == 'check':
        n = os.path.basename(a.src).lower()
        g = 'hctp' if 'pain' in n else 'sym' if 'mouth' in n else None
        if not g:
            answer(False, error="This version of the disc is different from the one we have tried (disc id SLUS_207.87). Not as expected: the objects in the rooms, the backstage moves, the sounds.")
        answer(True, game=g, warnings=[WARN] if WARN else [], **INFO[g])
    if a.command == 'save':
        for i in range(10):
            print('progress %d Packing' % (10 * i), file=sys.stderr, flush=True)
            time.sleep(float(os.environ.get('STANDIN_SECONDS', '8')) / 10)
        with zipfile.ZipFile(a.out, 'w', zipfile.ZIP_DEFLATED) as z:
            for d, _, names in os.walk(a.mod):
                for n in names:
                    if n != 'disabled':
                        z.write(os.path.join(d, n), os.path.relpath(os.path.join(d, n), a.mod))
        answer(True, out=a.out, bytes=int(float(os.environ.get('STANDIN_MB', '190')) * (1 << 20)), files=1, rows=[])
    if not a.hctp:
        answer(False, error="Shut Your Mouth's rooms also need your Here Comes the Pain disc, for the weapons and the cart.")
    games = [g for g in ROWS if getattr(a, g)]
    shutil.rmtree(a.out, ignore_errors=True)
    steps = 20 * len(games)
    for i in range(steps):
        print('progress %d %s: room %d of 5' % (100 * i // steps, INFO[games[i // 20]]['name'], i % 20 // 4 + 1), file=sys.stderr, flush=True)
        time.sleep(float(os.environ.get('STANDIN_SECONDS', '8')) / 20)
        if os.environ.get('STANDIN_FAIL') and i == steps // 2:
            answer(False, error=os.environ['STANDIN_FAIL'])
    part, rows = a.out + '.part', []
    shutil.rmtree(part, ignore_errors=True)
    for g in ROWS:
        for name, room in ROWS[g]:
            d = os.path.join(part, 'rows', name)
            if g in games:
                os.makedirs(d)
                with open(os.path.join(d, 'manifest.txt'), 'w', newline='\n') as f:
                    f.write('type=backstage\nid=%s\nname=%s\nrow=%s\narea=0\nhctp=%d\nneeds=2.3.0\n' % (name, name, name, room))
                open(os.path.join(d, 'arena.pac'), 'wb').close()
            else:
                continue
            rows.append(dict(id=name, name=name, game=g))
    with open(os.path.join(part, 'manifest.txt'), 'w', newline='\n') as f:
        f.write('type=backstage\nid=backstage_classics\nname=Backstage: STAND-IN, not playable\nversion=0\nneeds=2.3.0\nlayout=1\nrows=%s\n' % ','.join(r['id'] for r in rows))
    os.replace(part, a.out)
    print('progress 100 done', file=sys.stderr, flush=True)
    answer(True, out=a.out, rows=rows, warnings=['Shut Your Mouth (disc id SLES_512.83): ' + WARN] if WARN else [])


if __name__ == '__main__':
    main()
