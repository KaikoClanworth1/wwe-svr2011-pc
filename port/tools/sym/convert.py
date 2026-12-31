"""WWE SmackDown! Shut Your Mouth's backstage -> 2011 backstage mods, from the player's own disc. One command:

    py convert.py <SYM disc image or folder> <2011 game folder> <output folder>

makes all 14 rooms, the three worlds, their weapons and the music in the output folder (what Mods/Backstage holds).
Nothing else is needed than this tools folder and what check() looks for: it says before the start what is missing.

    --no-sound        without music and sounds (then no vgmstream and no ffmpeg are needed)
    --worlds-only     the release's form: the three worlds, Plaza B, and 13 light rows that start in a world's room (sym_rows.py)
    --hctp <folder>   Here Comes the Pain's converted rooms (HCTP's converter's output): the seven weapons both games have and the cart's motions are
                      theirs. Without it they are SYM's own, and the result is another mod
    --work <folder>   the work folder (default: beside the output folder, taken away at the end)

`progress <0-100> <text>` lines go to stderr as the Mod Maker's converters write them; the last line of stdout is JSON.
A stopped or failed run goes on where it was when the same command is given again. Exit: 0 ok, 2 something is missing, 3 failed.
The output is converted disc data: never in git, never in a release.
"""
import argparse
import hashlib
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp')]

ELF = 'SLES_512.83'
FROM_2011 = ('bg/bg78.pac', 'bg/bgEtc.pac', 'gm.pac', 'm.pac', 'menu/MatchHD.pac')
# the player's conversion (--worlds-only), measured 24 December: 196 MB, 65 MB of work folder at its end, 462 seconds of work
NEEDS = {'mod_mb': 200, 'work_mb': 100, 'minutes': 8}
FREE_MB = 400, 900      # (a player's set and its work folder; with all the single rooms about 460 MB and 90)
# what the log's last lines mean for the player
MEANS = [(r'MemoryError|Unable to allocate|bad_alloc|paging file', 'The PC ran out of memory. Close other programs, then give the same command again.'),
         (r'No space left|WinError 112', 'The disk is full. Make room, then give the same command again.'),
         (r'PermissionError|WinError (5|32)\b', 'A file could not be written. Close the game and the Mod Maker, or choose another output folder.'),
         (r'ffmpeg', 'ffmpeg could not convert the music or a sound.'),
         (r'vgmstream', 'vgmstream could not read a sound of the disc.')]


WARNINGS = {'changed': 'This disc differs from the original (a modded or untried version).',
            'untried': "This version of the disc hasn't been tried by us yet."}
# (the same words as HCTP's converter)
CHANGED_2011 = "Your SvR 2011 files are changed or damaged: %s can't be used for the rooms."
WARN_2011 = 'Your SvR 2011 files differ from the ones we have tried: %s. The rooms are made with yours. Online everybody needs the same rooms: this .svrmod, or one made from the same discs, the same SvR 2011 files and the same Mod Maker version.'


ALONE = ("Made without Here Comes the Pain's rooms: seven weapons and the shopping cart are Shut Your Mouth's own. That is a different mod from the one with both "
         "games, so online the two don't go together.")
SEVEN = ('chair', 'bat', 'lid', 'can', 'extinguisher', 'hammer', 'pipe')


class Missing(Exception):
    pass


def progress(p, text):
    print('progress %d %s' % (p, text), file=sys.stderr, flush=True)


def pac_folder(game):
    for p in (os.path.join(game, 'pac'), os.path.join(game, 'Game Files', 'pac'), game):
        if all(os.path.isfile(os.path.join(p, *n.split('/'))) for n in FROM_2011):
            return p
    raise Missing('The SvR 2011 game folder is not complete: its pac folder must hold %s.' % ', '.join(FROM_2011))


def in_git(path):
    path = os.path.abspath(path)
    while not os.path.exists(os.path.join(path, '.git')):
        path, last = os.path.dirname(path), path
        if path == last:
            return False
    return True


def environment():
    """the parts' environment: no setting of ours reaches the result, the Mod Maker's own programs do"""
    env = {k: v for k, v in os.environ.items() if not k.startswith(('SYM_', 'HCTP_'))}
    env.update(PYTHONIOENCODING='utf-8', OPENBLAS_NUM_THREADS='1')                         # (numpy: 480 MB less)
    return env


def same_weapons(folder):
    """are HCTP's seven the ones these tools make (sym_weapons.outdated: the manifests and the textures' levels)? A weapon's model and its motions change
    together (hctp_weapon_motions.BUILT), and the motions go into SYM's own rooms: with weapons of another version he would hold them wrongly"""
    os.environ['SYM_HCTP_WEAPONS'] = folder    # (read as sym_weapons starts: without it the seven are SYM's own, sym_bat .., and no HCTP folder has those)
    import sym_weapons
    old = sym_weapons.outdated(folder)
    if old:
        print('not what hctp_weapons.py writes today: ' + ', '.join(old), file=sys.stderr)
    # (the seven's hit balls come from the rooms beside them, build_room.throw_lines: asked here, before minutes of work)
    at, balls = os.path.dirname(folder), set()
    for d in os.listdir(at):
        if d.startswith('hctp') and os.path.isfile(os.path.join(at, d, 'hctp.txt')):
            with open(os.path.join(at, d, 'hctp.txt'), encoding='utf-8', errors='replace') as f:
                balls.update(l.split()[1] for l in f if l.startswith('weapon_spheres hctp_'))
    without = sorted({'hctp_' + w for w in SEVEN} - balls)
    if without:
        print('no weapon_spheres line in the rooms beside the weapons: ' + ', '.join(without), file=sys.stderr)
    return not old and not without


def check(a):
    """everything the converter needs, before anything is written -> (2011's pac folder, the environment of the parts)"""
    bad, a.state, a.warnings, a.made_from = [], None, [], ['-', '-']
    env = environment()
    if a.hctp:                  # (HCTP's weapons and cart motions: sym_weapons.py, sym_weapon_cart.py)
        own = os.path.join(os.path.abspath(a.hctp), '_hctp_weapons')
        if all(os.path.isfile(os.path.join(own, 'hctp_' + w, n)) for w in SEVEN for n in ('weapon.pac', 'manifest.txt')) and any(
                os.path.isfile(os.path.join(a.hctp, r, 'gimmick.pac')) for r in ('hctp34', 'hctpworld')):
            env['SYM_HCTP_WEAPONS'] = own
        else:
            bad.append("The folder with Here Comes the Pain's rooms is not complete: %s." % a.hctp)
    elif not a.check:
        a.warnings.append(ALONE)
    libs = [n for n, m in (('numpy', 'numpy'), ('Pillow', 'PIL')) if not importlib.util.find_spec(m)]
    if libs:
        bad.append('Python has no %s: use "Install what\'s missing" in the Mod Maker.' % ' and '.join(libs))
    pac = None
    try:
        pac = pac_folder(a.game)
    except Missing as e:
        bad.append(str(e))
    try:
        import discfs
        with discfs.open(a.disc) as d:
            import sym_shape
            boot = sym_shape.serial(d) or 'not a PlayStation 2 game'
            a.state, wrong = sym_shape.check(d)
            if a.state == 'unreadable':
                bad.append('The disc image (%s) is damaged or not complete: make it again from your disc.' % boot)
                print('unreadable:', *wrong, file=sys.stderr)
            elif not sym_shape.looks_like(d):
                bad.append('This disc (%s) is not WWE SmackDown! Shut Your Mouth.' % boot)
            elif wrong:
                bad.append('This disc (%s) differs too much from the one the converter knows: %s.' % (
                    boot, ', '.join(dict.fromkeys(sym_shape.WORDS[w.split()[0]] for w in wrong))))
                print('checks not passed:', ', '.join(wrong), file=sys.stderr)
            elif a.state in WARNINGS:
                a.warnings.append(WARNINGS[a.state])
            if not a.check and a.state in ('original', *WARNINGS) and not wrong:
                a.made_from[0] = sym_shape.stamp(d, a.state)
    except (OSError, ValueError) as e:
        print('the disc: %s' % e, file=sys.stderr)
        bad.append('The disc cannot be read: it must be a plain .iso image, or a folder with the disc\'s files.')
    if not libs:
        import svrfmt
        if os.path.isfile(svrfmt._CLI):
            env['SVR2011_SVRMOD'] = os.path.abspath(svrfmt._CLI)
        else:
            bad.append('svrmod.exe is missing from the Mod Maker Tools folder.')
        if 'SYM_HCTP_WEAPONS' in env and not same_weapons(env['SYM_HCTP_WEAPONS']):
            bad.append("Here Comes the Pain's rooms in %s were made by another version of the converter: make them again first." % a.hctp)
        if pac and os.path.isfile(svrfmt._CLI):
            import sym_2011
            try:
                own = sym_2011.read(pac)
                a.made_from[1], other = sym_2011.stamp(own), sym_2011.differs(own)
                if other:
                    a.warnings.append(WARN_2011 % ', '.join(other))
            except sym_2011.Missing as e:
                bad.append(CHANGED_2011 % e)
        if not a.no_sound:
            import svr10_superstar
            import wwise
            vg = wwise.find_vgmstream()
            if vg:
                env['SVR2011_VGMSTREAM'] = os.path.abspath(vg)
            else:
                bad.append('vgmstream is missing from the Mod Maker Tools folder.')
            try:
                svr10_superstar.ffmpeg()
            except SystemExit:
                bad.append('ffmpeg is missing: use "Install what\'s missing" in the Mod Maker.')
    if in_git(a.out) or in_git(a.work):
        print('note: the output folder lies in a git working tree; converted disc data must never be committed', file=sys.stderr)
    at = os.path.abspath(a.out)
    while not os.path.isdir(at):
        at = os.path.dirname(at)
    free = shutil.disk_usage(at).free >> 20
    need = FREE_MB[not a.worlds_only]
    if free < need:
        bad.append('Only %d MB are free where the output folder is; %d MB are needed.' % (free, need))
    if bad:
        raise Missing('\n'.join(bad))
    return pac, env


def signature(a):
    """changes when the disc, the choice or a converter changes: then nothing of an earlier run is kept"""
    h = hashlib.sha256(repr((os.path.abspath(a.disc), os.path.getsize(a.disc) if os.path.isfile(a.disc) else 0,
                             a.no_sound, a.worlds_only, os.path.abspath(a.hctp) if a.hctp else '')).encode())
    if a.hctp:
        for p in [os.path.join('_hctp_weapons', 'hctp_' + w, n) for w in SEVEN for n in ('weapon.pac', 'manifest.txt')] + [
                os.path.join(r, 'gimmick.pac') for r in ('hctp34', 'hctpworld')]:
            if os.path.isfile(os.path.join(a.hctp, p)):
                with open(os.path.join(a.hctp, p), 'rb') as f:
                    h.update(f.read())
    for d in (HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')):
        for n in sorted(os.listdir(d)):
            if n.endswith('.py') and n != 'convert.py':
                with open(os.path.join(d, n), 'rb') as f:
                    h.update(n.encode() + f.read())
    return h.hexdigest()


def rows(a):
    import sym_tables as T
    held = {r for w in T.WORLDS.values() for r in w[2]}
    return list(T.WORLDS), [r for r in T.ORDER if not a.worlds_only or r not in held]


def menu_rows(a):
    """the folders that are rows of the menu, in its order: with --worlds-only the 14 of the release, the worlds then only hold their files"""
    import sym_tables as T
    return ['sym%d' % r for r, _ in T.ROWS] if a.worlds_only else [w for w in T.WORLDS] + ['sym%d' % r for r in T.ORDER]


def convert(a, pac, env, progress=progress):
    """runs build_all.py and tells its parts as steps -> the parts that failed: [(part, last line, log file)]"""
    worlds, rooms = rows(a)
    steps = 1 + (not a.no_sound) + a.worlds_only + (len(worlds) + len(rooms)) * (1 if a.no_sound else 2)
    mark = os.path.join(a.work, 'converting.txt')
    sig, resume = signature(a), []
    if os.path.exists(mark) and open(mark).read() == sig:
        resume = ['--resume']
        progress(1, 'goes on with the conversion begun before')
    elif os.path.isdir(a.work) and os.listdir(a.work):
        if not os.path.exists(mark):
            raise Missing('The work folder %s is not empty and not ours. Choose another with --work.' % a.work)
        shutil.rmtree(a.work)
    os.makedirs(a.work, exist_ok=True)
    os.makedirs(a.out, exist_ok=True)
    with open(mark, 'w') as f:
        f.write(sig)
    progress(2, 'reading the disc')
    cmd = [sys.executable, os.path.join(HERE, 'build_all.py'), a.disc, pac, a.work, a.out, '--no-pictures', *resume,
           *(['--no-sound'] if a.no_sound else []), '--jobs', str(a.jobs), *(['--gate', a.gate] if a.gate else []), *(['--rooms', ','.join(map(str, rooms)), '--rows'] if a.worlds_only else [])]
    failed, done, tail = [], 0, []
    p = subprocess.Popen(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
    for l in p.stdout:
        l = l.rstrip()
        tail = (tail + [l])[-6:]
        m = re.match(r'(\w+) (ok|done before|FAILED: ?)(.*)$', l)
        if m:
            done += 1
            name = m[1].replace('_build', '').replace('_sound', ': sounds')
            progress(2 + 97 * done // steps, '%s (%d of %d)%s' % (name, done, steps, ' FAILED' if m[2][0] == 'F' else ''))
            if m[2][0] == 'F':
                failed.append((m[1], m[3], os.path.join(a.work, 'out', m[1] + '.txt')))
    if p.wait() and not failed:                         # (it stopped before its first part: the disc's own files)
        failed.append(('reading the disc', tail[-1] if tail else 'no message', ''))
    want = worlds + ['sym%d' % r for r in rooms]
    failed += [(r, 'its files are missing', '') for r in want if not failed and
               not all(os.path.isfile(os.path.join(a.out, r, n)) for n in ('manifest.txt', 'arena.pac', 'gimmick.pac', 'hctp.txt'))]
    failed += [(r, 'its manifest is missing', '') for r in menu_rows(a) if not failed and not os.path.isfile(os.path.join(a.out, r, 'manifest.txt'))]
    return failed


def means(why, log):
    """the likely cause of a failed part, one sentence for the player"""
    text = why
    if log and os.path.exists(log):
        with open(log, encoding='utf-8', errors='replace') as f:
            text = f.read()[-3000:]
    return next((m for r, m in MEANS if re.search(r, text)), 'This should not happen with a good disc image. Please report it.')


def explain(failed):
    """the parts that failed: what, the likely cause, the log"""
    return ['%s failed: %s\n  %s%s' % (part, why, means(why, log), '\n  Log: ' + log if log else '') for part, why, log in failed]


def main(argv):
    ap = argparse.ArgumentParser(prog='convert.py')
    for n in ('disc', 'game', 'out'):
        ap.add_argument(n)
    ap.add_argument('--hctp', help="HCTP's converted rooms: its weapons and cart are used")
    ap.add_argument('--no-sound', action='store_true')
    ap.add_argument('--worlds-only', action='store_true')
    ap.add_argument('--work')
    ap.add_argument('--jobs', type=int, default=1)
    ap.add_argument('--gate', help=argparse.SUPPRESS)     # (our own test PC: build_all.py --gate)
    ap.add_argument('--check', action='store_true', help='only says whether everything needed is there')
    a = ap.parse_args(argv)
    a.work = a.work or os.path.normpath(a.out) + ' (converting)'
    t0 = time.time()
    try:
        pac, env = check(a)
        if a.check:
            print(json.dumps({'ok': True, 'state': a.state, 'warnings': a.warnings, **(NEEDS if a.worlds_only else {})}))
            return 0
        failed = convert(a, pac, env)
    except Missing as e:
        print(e, file=sys.stderr)
        print(json.dumps({'ok': False, 'error': str(e)}))
        return 2
    if failed:
        lines = explain(failed)
        lines.append('What is finished is kept: the same command goes on from here.')
        print('\n'.join(lines), file=sys.stderr)
        print(json.dumps({'ok': False, 'error': means(*failed[0][1:]), 'failed': [f[0] for f in failed]}))
        return 3
    with open(os.path.join(a.out, 'made_from.txt'), 'w', newline='\n') as f:      # (pack_combined.py puts it into the rows' manifests)
        f.write('%s %s\n' % tuple(a.made_from))
    shutil.rmtree(a.work, ignore_errors=True)
    progress(100, 'finished in %.0f minutes' % ((time.time() - t0) / 60))
    print(json.dumps({'ok': True, 'state': a.state, 'warnings': a.warnings, 'out': os.path.abspath(a.out), 'rows': menu_rows(a), 'seconds': round(time.time() - t0)}))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
