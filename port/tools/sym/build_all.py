"""SYM's disc image -> all 14 areas, the three worlds, their weapons, pictures and .svrmod packages.

    py build_all.py <SYM disc image> <2011 pac folder> <work folder> <mods folder> [--jobs 1] [--no-worlds] [--no-pictures] [--no-sound] [--gate <script.ps1>]
                    [--svrmod <folder>] [--resume]

The packages are the worlds and the rooms no world holds (all 14 rooms with --no-worlds).
SYM_HCTP_WEAPONS=<HCTP's _hctp_weapons folder> must be set (sym_weapons.py copies from it). For a player: convert.py.
Unpacks what is missing, then runs the parts, --jobs at a time. Every part's output goes to <work>/out/<part>.txt; ends
with 1 if one failed. All of it is converted disc data: none of the folders may be in git."""
import argparse
import json
import os
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sym_tables as T  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    for n in ('iso', 'pac11', 'work', 'mods'):
        ap.add_argument(n)
    ap.add_argument('--jobs', type=int, default=1)       # (a part takes up to 2 GB)
    ap.add_argument('--gate', help='a PowerShell script asked before each part: it waits until this ends with 0')
    ap.add_argument('--no-worlds', action='store_true')
    ap.add_argument('--rooms', help='only these rooms beside the worlds: 138,120')
    ap.add_argument('--rows', action='store_true', help="the release's 14 rows on the worlds' files (sym_rows.py), with --rooms for those with files of their own")
    ap.add_argument('--no-pictures', action='store_true')
    ap.add_argument('--no-sound', action='store_true')
    ap.add_argument('--svrmod')
    ap.add_argument('--resume', action='store_true', help='leaves out the parts an earlier, stopped build of the same mods folder finished')
    a = ap.parse_args()
    out, unpacked = os.path.join(a.work, 'out'), os.path.join(a.work, 'unpacked')
    os.makedirs(out, exist_ok=True)
    env = dict(os.environ, PYTHONIOENCODING='utf-8')
    bad = []
    done_file = os.path.join(out, os.path.basename(os.path.normpath(a.mods)) + '.done')
    done = set(open(done_file).read().split()) if a.resume and os.path.exists(done_file) else set()
    if not done:
        open(done_file, 'w').close()

    def run(part, script, *args):
        if part in done:
            print(part, 'done before', flush=True)
            return True
        told = ''
        while a.gate:
            r = subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', a.gate], capture_output=True, text=True)
            if r.returncode == 0:
                break
            if r.stdout.strip() != told:
                told = r.stdout.strip()
                print(part, 'waits:', told, flush=True)
            time.sleep(20)
        with open(os.path.join(out, part + '.txt'), 'w', encoding='utf-8') as log:
            ok = subprocess.run([sys.executable, os.path.join(HERE, script), *args], stdout=log, stderr=subprocess.STDOUT,
                                env=env).returncode == 0
        text = open(os.path.join(out, part + '.txt'), encoding='utf-8').read().strip().splitlines()
        print(part, 'ok' if ok else 'FAILED: ' + (text[-1] if text else ''), flush=True)
        if not ok:
            bad.append(part)
        else:
            open(done_file, 'a').write(part + '\n')
        return ok

    def world(w):
        return run(w, 'build_world.py', a.iso, a.pac11, a.work, a.mods, w) and sound(w)

    def sound(mod):
        return a.no_sound or run(mod + '_sound', 'sym_sound.py', a.iso, os.path.join(a.mods, mod), '--unpacked', unpacked)

    def room(r):
        if run('sym%d_build' % r, 'build_room.py', a.iso, a.pac11, a.work, a.mods, str(r)) and sound('sym%d' % r) and not a.no_pictures:
            shots = os.path.join(a.work, 'shots')
            os.makedirs(shots, exist_ok=True)
            run('sym%d_shots' % r, 'shots.py', unpacked, a.mods, shots, str(r))

    import sym_unpack      # (its folders first: discfs is one up)
    import discfs
    with discfs.open(a.iso) as d:          # (once, before the parts share the folder)
        sym_unpack.unpack(d, unpacked, sorted(set(T.ORDER) | {r for w in T.WORLDS.values() for r in w[2]}))
    if not run('weapons', 'sym_weapons.py', unpacked, a.pac11, a.mods):     # (every set names them)
        return 1
    if not a.no_sound:                     # (the songs once, before the parts share them)
        run('music', 'sym_music.py', a.iso, os.path.join(a.mods, '_sym_music'))
    with ThreadPoolExecutor(a.jobs) as pool:      # (the worlds first: they take longest)
        jobs = [] if a.no_worlds else [pool.submit(world, w) for w in T.WORLDS]
        jobs += [pool.submit(room, r) for r in T.ORDER if not a.rooms or str(r) in a.rooms.split(',')]
        for j in jobs:
            j.result()
    if a.rows and not bad:
        run('rows', 'sym_rows.py', unpacked, a.pac11, a.mods)
    if a.svrmod and not bad:
        held = set() if a.no_worlds else {r for w in T.WORLDS.values() for r in w[2]}
        rows = ([] if a.no_worlds else list(T.WORLDS)) + ['sym%d' % r for r in T.ORDER if r not in held]
        run('svrmod', 'sym_pack.py', a.mods, a.svrmod, '--rows', ','.join(rows), *(['--no-music'] if a.no_sound else []))
    print(json.dumps(dict(ok=not bad, failed=bad)))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
