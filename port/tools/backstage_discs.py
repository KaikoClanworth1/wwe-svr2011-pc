#!/usr/bin/env python3
"""The backstage rooms of SmackDown! Here Comes the Pain and Shut Your Mouth, from a mod maker's own discs, as one mod.
Only the maker needs the discs: `save` writes the finished mod as a .svrmod, which everybody else installs.
The Mod Maker's page "Rooms from your discs" runs it; docs/BACKSTAGE_DISCS.md is the contract with it and with the two converters.

    py tools/backstage_discs.py check --src <disc> --game <2011 game folder>
    py tools/backstage_discs.py make --game <2011 game folder> --out <new mod folder> --work <folder>
                                     --hctp <disc> [--sym <disc>]
    py tools/backstage_discs.py save --mod <the mod's folder> --out <file.svrmod> [--name <text>] [--author <text>] [--version <text>]

<disc>: an .iso, or a folder with the disc's files; only read. make writes the whole mod (layout 1: hctp_modding/95_svrmod_package.md
9.5) into --out, which exists only when all of it is there. Shut Your Mouth's rooms use Here Comes the Pain's weapons and cart,
so --hctp is always needed. After a stop or a failure --work is kept: the same command goes on from there. After a success it is removed.
stdout: one JSON object. stderr: `progress <0-100> <text>` lines and the log. Exit: 0 ok, 2 something is missing or wrong, 3 failed.
The result is converted disc data: never in git, never in a release.
"""
import argparse
import collections.abc
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

# ids: which game a disc is (whether it can be used is for its converter to say: hctp/convert.py, sym/convert.py). rows: in the menu's order,
# used when the converter's answer has none.
# mod_mb: the finished rooms; work_mb: a converter's other work files, at most: used when its --check doesn't say. share: how much of the
# bar, by the minutes measured on 24 Dec 2026 (14 and 8).
GAMES = {
    'hctp': dict(name='Here Comes the Pain', ids=['SLES_520.36', 'SLUS_207.87'], mod_mb=225, work_mb=460, share=14, args=[],
                 rows=['hctpworld', 'hctpworld31', 'hctpworld32', 'hctpworld33', 'hctpworld34', 'hctpfountain', 'hctp36']),
    'sym': dict(name='Shut Your Mouth', ids=['SLES_512.83', 'SLUS_204.83', 'SLUS_205.12'], mod_mb=200, work_mb=100, share=8,
                args=['--worlds-only'],
                # (the 14 rows sym/convert.py --worlds-only reports, in the menu's order: hctp-effects, 29 Dec 2026)
                rows=['sym133', 'sym129', 'sym120', 'sym128', 'sym126', 'sym122', 'sym138', 'sym123', 'sym127', 'sym124', 'sym132', 'sym125',
                      'sym134', 'sym136']),
}
VERSION, NEEDS = '1.0', '2.3.0'
NEEDS_HCTP = "Shut Your Mouth's rooms also need your Here Comes the Pain disc, for the weapons and the cart."


class Refused(Exception):
    """exit 2: the text is for the player"""


class Failed(Exception):
    """exit 3: the text is for the player"""


def log(*a):
    print(*a, file=sys.stderr, flush=True)


def progress(p, text):
    log('progress %d %s' % (p, text))


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def keys(path):
    """a manifest's lines as a dict (a key given twice: the last one counts, as in the game)"""
    return dict(l.split('=', 1) for l in read(path).decode('utf-8', 'replace').replace('\r', '').split('\n') if '=' in l)


def disc_id(src):
    import discfs
    try:
        with discfs.open(src) as d:
            boot = re.findall(rb'cdrom0:\\*([A-Z]{4}_\d{3}\.\d\d)', d.read('SYSTEM.CNF')) if d.exists('SYSTEM.CNF') else []
    except Exception as e:  # noqa: BLE001 (whatever a broken image does to the reader)
        log('%s: %r' % (src, e))
        raise Refused("This file can't be read as a disc. It has to be a plain .iso image, or a folder with the disc's files.")
    if not boot:
        raise Refused("This isn't a PlayStation 2 game disc.")
    return boot[0].decode()


def games_for(src):
    """the games a disc may be of: one by its id, or both when the id says nothing (a modded or unknown release)"""
    i = disc_id(src)
    return i, [g for g, o in GAMES.items() if i in o['ids']] or list(GAMES)


def tools():
    """everything the converters run, named at once when missing"""
    bad, own = [], []                           # (own: comes with the Mod Maker, Setup can't get it)
    svrmod = os.environ.get('SVR2011_SVRMOD') or os.path.join(HERE, 'svrmod.exe')
    if not os.path.isfile(svrmod):
        own.append('svrmod.exe')
    elif not os.path.isfile(os.path.join(os.path.dirname(svrmod), 'rexmspack.dll')):
        own.append('rexmspack.dll')
    vg = os.environ.get('SVR2011_VGMSTREAM') or os.path.join(HERE, 'vgmstream', 'vgmstream-cli.exe')
    if not os.path.isfile(vg):
        bad.append('vgmstream')
    ff = os.environ.get('SVR2011_FFMPEG') or shutil.which('ffmpeg')
    if not ff or not os.path.isfile(ff):
        bad.append('ffmpeg')
    for name, module in (('numpy', 'numpy'), ('Pillow', 'PIL')):
        try:
            __import__(module)
        except ImportError:
            bad.append(name)
    if own:
        raise Refused('The Mod Maker is not complete: %s is missing. Unpack the Mod Maker again.' % ' and '.join(own))
    if bad:
        raise Refused("Missing: %s. Press Install what's missing in the Mod Maker tools." % ', '.join(bad))
    env = dict(os.environ, SVR2011_SVRMOD=svrmod, SVR2011_VGMSTREAM=vg, SVR2011_FFMPEG=ff, PYTHONIOENCODING='utf-8')
    env['PATH'] = os.path.dirname(ff) + os.pathsep + env.get('PATH', '')
    return env


def converter(g):
    p = os.path.join(HERE, g, 'convert.py')
    if not os.path.isfile(p):
        raise Refused("The rooms of %s aren't in this version of the Mod Maker yet." % GAMES[g]['name'])
    return p


def run(g, args, env, low=0, high=0):
    """a converter -> its JSON; its progress goes from low to high, its other lines to the log"""
    p = subprocess.Popen([sys.executable, '-X', 'utf8', converter(g), *args], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                         encoding='utf-8', errors='replace', stdin=subprocess.DEVNULL, creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))
    import threading
    out = []
    t = threading.Thread(target=lambda: out.append(p.stdout.read()))
    t.start()
    for l in p.stderr:
        m = re.match(r'progress (\d+) ?(.*)', l.rstrip())
        if m and high:
            progress(low + (high - low) * min(int(m[1]), 100) // 100, '%s: %s' % (GAMES[g]['name'], m[2]))
        elif not m:
            log(l.rstrip())
    code = p.wait()
    t.join()
    try:
        j = json.loads(out[0].strip().split('\n')[-1])
    except (ValueError, IndexError):
        j = {}
    if code or not j.get('ok'):
        text = '\n'.join(l for l in str(j.get('error') or '').split('\n') if l.strip() and not l.strip().startswith('Log:'))
        raise (Refused if code == 2 else Failed)(text if GAMES[g]['name'] in text else '%s: %s' % (GAMES[g]['name'], text) if text else "The rooms of %s couldn't be made." % GAMES[g]['name'])
    return j


def stamp(g, src):
    """changes with the disc and with the converters: then nothing of an earlier run is used"""
    s = os.stat(src)
    h = hashlib.sha256(repr((os.path.abspath(src), s.st_size, s.st_mtime_ns, GAMES[g]['args'])).encode())
    for d in (HERE, os.path.join(HERE, 'hctp'), os.path.join(HERE, 'hctp', 'mot'), os.path.join(HERE, 'sym')):
        for n in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if n.endswith('.py'):
                h.update(n.encode() + read(os.path.join(d, n)))
    return h.hexdigest()


def is_set(folder, rows):
    """every row there, with its arena.pac or that of the folder its world= names (which `rows` doesn't have)"""
    def whole(r):
        man = os.path.join(folder, r, 'manifest.txt')
        return os.path.isfile(man) and os.path.isfile(os.path.join(folder, keys(man).get('world', '').strip() or r, 'arena.pac'))
    return bool(rows) and all(map(whole, rows))


def look(g, src, game, work, env, low=0, high=0):
    """the converter's own check of a disc -> its answer"""
    return run(g, [src, game, os.path.join(work, g + '_set'), '--work', os.path.join(work, g + '_work'), *GAMES[g]['args'], '--check'], env, low, high)


def convert(discs, game, work, env, warnings):
    """each disc -> its set in work/<game>_set (what Mods/Backstage holds), and the rows made in the menu's order"""
    sets, all_rows, total, at = {}, [], sum(GAMES[g]['share'] for g in discs), 0
    jobs = []
    for g, src in discs.items():
        out, w, mark = (os.path.join(work, g + x) for x in ('_set', '_work', '.txt'))
        jobs.append((g, out, mark, stamp(g, src), [src, game, out, '--work', w, *GAMES[g]['args']]))
    for n, (g, out, mark, sig, args) in enumerate(jobs):          # (every disc in full before anything is written)
        progress(n, 'Checking your disc: ' + GAMES[g]['name'])
        warnings += ['%s: %s' % (GAMES[g]['name'], w) for w in look(g, args[0], game, work, env).get('warnings') or []]
    os.makedirs(work, exist_ok=True)
    for g, out, mark, sig, args in jobs:
        low, at = 2 + 90 * at // total, at + GAMES[g]['share']
        have = read(mark).decode() if os.path.isfile(mark) else ''
        if not have.startswith(sig):
            for d in (out, os.path.join(work, g + '_work')):
                shutil.rmtree(d, ignore_errors=True)
            with open(mark, 'w') as f:
                f.write(sig)
        rows = have[len(sig) + 6:].split(',') if have.startswith(sig + ' done ') else []
        if not is_set(out, rows):
            j = run(g, args + (['--hctp', sets['hctp']] if g == 'sym' and 'hctp' in sets else []), env, low, 2 + 90 * at // total)
            rows = [str(r) for r in j.get('rows') or GAMES[g]['rows']]
            if not is_set(out, rows):
                raise Failed('The rooms of %s came out incomplete.' % GAMES[g]['name'])
            with open(mark, 'w') as f:
                f.write(sig + ' done ' + ','.join(rows))
        sets[g] = out
        all_rows += rows
    return sets, all_rows


def with_keys(manifest, new):
    """a manifest's bytes with these keys set: each in its old place, one that isn't there at the end"""
    lines, new = [l for l in manifest.decode('utf-8', 'replace').replace('\r', '').split('\n') if l], dict(new)
    out = []
    for l in lines:
        k = l.split('=', 1)[0]
        if '=' in l and k in new:
            if new[k] is not None:
                out.append('%s=%s' % (k, new[k]))
            new[k] = None
        else:
            out.append(l)
    return ('\n'.join(out + ['%s=%s' % (k, v) for k, v in new.items() if v is not None]) + '\n').encode()


def pack(sets, rows):
    """the sets -> {name in the mod: bytes}. hctp/pack_combined.py: the rules of layout 1 and its checks"""
    sys.path[:0] = [os.path.join(HERE, 'hctp'), os.path.join(HERE, 'sym')]
    import pack_combined
    try:
        files, told = pack_combined.combine(sets, rows, VERSION, NEEDS)
    except SystemExit as e:
        log(e)
        raise Failed("The rooms were made but don't fit together. Please report this.")
    log('\n'.join(told))
    return files


def ours(folder):
    """may this folder be cleared? Not there, empty, or a mod this command wrote (manifest.txt is written first)"""
    if not os.path.lexists(folder):
        return True
    if not os.path.isdir(folder):
        return False
    m = os.path.join(folder, 'manifest.txt')
    return keys(m).get('id') == 'backstage_classics' if os.path.isfile(m) else not os.listdir(folder)


def write(files, out):
    """the whole mod into <out>.part, then renamed"""
    part = out + '.part'
    shutil.rmtree(part, ignore_errors=True)
    for n, d in sorted(files.items(), key=lambda f: f[0] != 'manifest.txt'):    # (first: a stopped run's rest is known as ours)
        p = os.path.join(part, *n.split('/'))
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'wb') as f:
            f.write(d)
    os.replace(part, out)


def make(a):
    discs = {g: getattr(a, g) for g in GAMES if getattr(a, g)}
    if not discs:
        raise Refused('Pick a disc first.')
    if 'hctp' not in discs:
        raise Refused(NEEDS_HCTP)
    env = tools()
    for g, src in discs.items():
        i, games = games_for(src)
        if g not in games:
            raise Refused("That isn't a %s disc." % GAMES[g]['name'])
        converter(g)
    for d in (a.out, a.out + '.part'):                            # (what a stopped run left; anything else stays, and the run stops)
        if not ours(d):
            raise Refused('There is something else in the folder the rooms should go to. Nothing was changed.')
    for d in (a.out, a.out + '.part'):
        shutil.rmtree(d, ignore_errors=True)
    warnings = []
    sets, rows = convert(discs, a.game, a.work, env, warnings)
    progress(93, 'Putting the rooms together')
    files = pack(sets, rows)
    progress(96, 'Writing the mod')
    write(files, a.out)
    shutil.rmtree(a.work, ignore_errors=True)
    progress(100, 'Done')
    return dict(ok=True, out=a.out, rows=rows, warnings=warnings)


class Files(collections.abc.Mapping):
    """{name: bytes} read from the disk when asked for: a mod is 400 MB and more"""
    def __init__(self, paths):
        self.paths = paths

    def __getitem__(self, n):
        return read(self.paths[n])

    def __iter__(self):
        return iter(self.paths)

    def __len__(self):
        return len(self.paths)


def one_line(text, most):
    return ' '.join((text or '').split())[:most].strip()


def save(a):
    """a finished mod folder as one .svrmod, read back and compared before it gets its name"""
    root = a.mod
    if not os.path.isfile(os.path.join(root, 'manifest.txt')):
        raise Refused('The rooms are gone. Make them again.')
    files = {}
    progress(0, 'Reading the rooms')
    for d, dirs, names in os.walk(root):
        dirs[:] = [x for x in dirs if not x.startswith('.')]
        for n in names:
            p = os.path.join(d, n)
            rel = os.path.relpath(p, root).replace(os.sep, '/')
            if rel != 'disabled' and not n.startswith('.'):         # (switched off here isn't switched off for everybody)
                files[rel] = p
    man = keys(files['manifest.txt'])
    rows = [r.strip() for r in man.get('rows', '').split(',') if r.strip()]
    world = lambda r: keys(files['rows/%s/manifest.txt' % r]).get('world', '').strip() or r  # noqa: E731
    if man.get('type') != 'backstage' or not rows or 'match.txt' not in files or any(
            'rows/%s/manifest.txt' % r not in files or 'rows/%s/arena.pac' % world(r) not in files for r in rows):
        raise Refused("The rooms aren't complete. Make them again.")
    sys.path[:0] = [os.path.join(HERE, 'hctp')]
    import match_file
    data = Files(files)
    if match_file.make(data) != data['match.txt']:                 # (they couldn't be played online: the game works the same values out)
        raise Refused('These rooms were changed, or made with an older Mod Maker. Make them again, then save them.')
    new = {k: one_line(getattr(a, k), n) for k, n in (('name', 60), ('author', 40), ('version', 20))}
    top = with_keys(data['manifest.txt'], {k: v for k, v in new.items() if v})
    want = lambda n: top if n == 'manifest.txt' else data[n]  # noqa: E731
    part = a.out + '.part'
    total, done, said = sum(map(os.path.getsize, files.values())) or 1, 0, -1
    order = sorted(files, key=lambda n: (n != 'manifest.txt', n))
    try:
        with zipfile.ZipFile(part, 'w', zipfile.ZIP_DEFLATED, allowZip64=False, compresslevel=6) as z:
            for n in order:
                i = zipfile.ZipInfo(n, (2026, 1, 1, 0, 0, 0))      # (a fixed date: the same rooms give the same file)
                i.compress_type = zipfile.ZIP_DEFLATED
                d = want(n)
                z.writestr(i, d)
                done += len(d)
                if 5 + 80 * done // total != said:
                    said = min(5 + 80 * done // total, 85)
                    progress(said, 'Packing')
        progress(86, 'Checking the file')
        with zipfile.ZipFile(part) as z:
            if z.namelist() != order or any(z.read(n) != want(n) for n in order):
                raise Failed("The file didn't come out right. Save it again.")
        size = os.path.getsize(part)
        os.replace(part, a.out)
    except zipfile.LargeZipFile:
        raise Refused('The rooms are too big for one file.')
    except PermissionError:
        raise Refused("The file can't be written there. Pick another folder.")
    finally:
        if os.path.exists(part):
            os.remove(part)
    progress(100, 'Done')
    return dict(ok=True, out=a.out, bytes=size, files=len(order), rows=rows)


def check(src, game):
    """which game a picked disc is of and whether its converter takes it"""
    env = tools()
    i, games = games_for(src)
    work = os.path.join(game, 'Mods', '.convert', 'backstage_discs')
    why = []
    for g in games:
        try:
            j = look(g, src, game, work, env, 0, 100)
        except Refused as e:
            why.append(e)
            continue
        o = GAMES[g]
        return dict({'minutes': j['minutes']} if j.get('minutes') else {}, ok=True, game=g, serial=i, name=o['name'], mod_mb=j.get('mod_mb') or o['mod_mb'], work_mb=j.get('work_mb') or o['work_mb'],
                    warnings=j.get('warnings') or [])
    raise why[0] if len(why) == 1 else Refused("This disc (%s) isn't Here Comes the Pain or Shut Your Mouth." % i)


def main(argv):
    ap = argparse.ArgumentParser(prog='backstage_discs.py')
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('check')
    p.add_argument('--src', required=True)
    p.add_argument('--game', required=True)
    p = sub.add_parser('make')
    for n in ('--game', '--out', '--work'):
        p.add_argument(n, required=True)
    for n in ('--hctp', '--sym'):
        p.add_argument(n)
    p = sub.add_parser('save')
    for n in ('--mod', '--out'):
        p.add_argument(n, required=True)
    for n in ('--name', '--author', '--version'):
        p.add_argument(n, default='')
    a = ap.parse_args(argv)
    try:
        if a.cmd == 'check':
            r = check(a.src, a.game)
        elif a.cmd == 'make':
            r = make(a)
        else:
            r = save(a)
    except (Refused, Failed) as e:
        print(json.dumps({'ok': False, 'error': str(e)}))
        return 2 if isinstance(e, Refused) else 3
    except Exception as e:  # noqa: BLE001 (the player gets a sentence, the log the rest)
        import traceback
        log(traceback.format_exc())
        full = isinstance(e, OSError) and (e.errno == 28 or getattr(e, 'winerror', 0) == 112)
        print(json.dumps({'ok': False, 'error': 'The disk is full. Make some space, then try again.' if full else
                          'The PC ran out of memory. Close other programs, then try again.' if isinstance(e, MemoryError) else
                          "The file couldn't be saved. The log below says more." if a.cmd == 'save' else
                          "The rooms couldn't be made. The log below says more."}))
        return 3
    print(json.dumps(r))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
