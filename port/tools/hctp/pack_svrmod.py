"""A converted HCTP mod set -> .svrmod packages, each complete in itself (docs/hctp_modding/95_svrmod_package.md).

    py pack_svrmod.py <mod set folder> <output folder> [--rows hctpworld,hctpfountain] [--version 1.0]
                      [--needs <game version>] [--no-music]

A package is a zip of one row's folder (docs/SVRMOD_FORMAT.md) with the two folders the rows share put inside: music/ (the
set's _hctp_music) and weapons/<folder>/ (those of _hctp_weapons the row names). The set is only read. Nothing is uploaded.
The output is converted disc data: never inside a git working tree.
"""
import argparse
import hashlib
import io
import os
import re
import sys
import zipfile

ROWS = 'hctpworld,hctpfountain'
MUSIC, WEAPONS = '_hctp_music', '_hctp_weapons'
SOUNDS = '_hctp_sounds'             # (sounds several rows share, named ../<this>/x.wav; HCTP's sets have none)
SHARED = 'shared_sounds'            # (their folder in a package of one row; the combined one moves it to its root)
MADE_WITH = 'Port tools (HCTP converter)'
LEAVE_OUT = {'report.json', 'disabled', 'actsrc.txt'}
DATE = (2026, 1, 1, 0, 0, 0)        # (the same set gives the same bytes)
BIGGEST = 0xFFFFFFFF                # (the launcher's unzip: no zip64)


def stop(text):
    raise SystemExit('pack_svrmod: ' + text)


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def lines_of(data):
    return data.decode('utf-8').replace('\r\n', '\n').splitlines()


def in_git(path):
    path = os.path.abspath(path)
    while True:
        if os.path.exists(os.path.join(path, '.git')):
            return True
        up = os.path.dirname(path)
        if up == path:
            return False
        path = up


def files_under(folder):
    """{path inside, '/' separated: full path}"""
    out = {}
    for at, _, names in os.walk(folder):
        for n in names:
            p = os.path.join(at, n)
            out[os.path.relpath(p, folder).replace('\\', '/')] = p
    return out


def weapon_names(manifest, hctp):
    """the weapon folders a row names (a stock weapon is a number)"""
    got = set()
    for k, v in manifest:
        if k == 'load_weapons':
            got.update(x.strip() for x in v.split(','))
        elif k == 'weapons' and v != 'none':
            got.update(x.split(',')[0].strip() for x in v.split(';'))
    for l in hctp:
        w = l.split()
        if len(w) > 2 and w[0] == 'weapon':
            got.add(w[2])
        elif len(w) > 1 and w[0] == 'spawn':
            got.add(w[1])
    return sorted(x for x in got if x and not x.isdigit())


def named_files(hctp):
    """the files of the mod that hctp.txt names"""
    for l in hctp:
        w = l.split()
        if len(w) > 2 and w[0] in ('sound', 'amb'):
            yield w[2]
        elif len(w) > 4 and w[0] == 'se':           # (SYM's name several: one of them is played)
            yield from w[4:]


def add_weapons(out, mods, row, names):
    for w in names:
        got = files_under(os.path.join(mods, WEAPONS, w))
        if 'weapon.pac' not in got or 'manifest.txt' not in got:
            stop('%s: its weapon %s is not in %s' % (row, w, WEAPONS))
        out.update({'weapons/%s/%s' % (w, n): read(p) for n, p in got.items() if n != 'disabled'})


def contents(mods, row, version, needs, music):
    """-> ({name in the package: bytes}, its manifest as {key: value}). A row that starts in a room of another folder's world
    (world=, world_rows.py) has only its manifest, vs/ and weapons here: the caller packs the world beside it"""
    src = os.path.join(mods, row)
    if not os.path.isdir(src):
        stop('%s: not in %s' % (row, mods))
    have = files_under(src)
    if 'manifest.txt' not in have:
        stop('%s has no manifest.txt' % row)
    world = dict(l.split('=', 1) for l in lines_of(read(have['manifest.txt'])) if '=' in l).get('world', '')
    if world and (not re.fullmatch(r'[A-Za-z0-9_]+', world) or world == row):
        stop('%s: world=%s is not the name of a folder beside it' % (row, world))
    data = files_under(os.path.join(mods, world)) if world else have
    for n in ('arena.pac', 'gimmick.pac', 'hctp.txt'):
        if n not in data:
            stop('%s has no %s' % (world or row, n))
        if world and n in have:
            stop('%s has world=%s and a %s of its own' % (row, world, n))
    out = {n: read(p) for n, p in have.items()
           if n not in LEAVE_OUT and not any(part.startswith('.') for part in n.split('/'))}

    man = [tuple(l.split('=', 1)) for l in lines_of(out['manifest.txt']) if '=' in l]
    keys = dict(man)
    if keys.get('type') != 'backstage' or not keys.get('row') or not keys.get('hctp', '').strip('0'):
        stop('%s: its manifest is no HCTP row (type=backstage, row=, hctp=)' % row)
    if not re.fullmatch(r'\d+(\.\d+)*', needs) or tuple(map(int, needs.split('.'))) < (2, 3, 0):
        stop('%s: needs=%s - the game switches an HCTP row on only from 2.3.0 up' % (row, needs))
    if not re.fullmatch(r'[A-Za-z0-9_]+', keys.get('id', '')):
        stop('%s: id=%s would not be the same folder on every platform' % (row, keys.get('id')))
    if not re.fullmatch(r'\w{4}', keys.get('gimmick', '')):
        stop('%s: gimmick= must be 4 characters' % row)
    for k, v in (('version', version), ('needs', needs), ('made_with', MADE_WITH)):
        if v:
            man = [e for e in man if e[0] != k] + [(k, v)]
    out['manifest.txt'] = ''.join('%s=%s\n' % e for e in man).encode()

    if world:
        # (every weapon of the world must be on the row's own list, or one lying in another room is never loaded)
        need, got = weapon_names([], lines_of(read(data['hctp.txt']))), weapon_names(man, [])
        if set(need) - set(got):
            stop('%s: not in its load_weapons=: %s' % (row, ', '.join(sorted(set(need) - set(got)))))
        rooms = [l.split()[1] for l in lines_of(read(data['hctp.txt'])) if l.startswith('room ')]
        if keys['hctp'] not in rooms:
            stop('%s: room %s is not in %s' % (row, keys['hctp'], world))
        add_weapons(out, mods, row, got)
        return out, dict(man)

    hctp, kept = lines_of(out['hctp.txt']), []
    songs = files_under(os.path.join(mods, MUSIC)) if music else {}
    for l in hctp:
        w = l.split()
        if w and w[0] == 'music':
            if len(w) < 2 or w[1] != '../' + MUSIC:
                stop('%s: a music line this script does not know: %s' % (row, l))
            if not music:
                continue
            l = ' '.join(['music', 'music'] + w[2:])
            # (the copies with the rooms' echo lie in folders of their own: only those the row's musicecho lines name)
            echo = {e[2] for e in map(str.split, hctp) if len(e) > 2 and e[0] == 'musicecho'}
            # (each with its chip.txt: the echo's numbers, for the game's own voices and hits)
            songs = {n: p for n, p in songs.items() if (n.lower().endswith('.mp3') and '/' not in n) or
                     (n.split('/')[0] in echo and (n.lower().endswith('.mp3') or n.split('/')[1:] == ['chip.txt']))}
            if not songs:
                stop('%s: no songs in %s' % (row, MUSIC))
            out.update({'music/' + n: read(p) for n, p in songs.items()})
        if w and w[0] == 'musicecho':
            if not music:
                continue
            if len(w) < 3 or not any(n.startswith(w[2] + '/') for n in files_under(os.path.join(mods, MUSIC))):
                stop('%s: the folder of this line is not in %s: %s' % (row, MUSIC, l))
        at = {'sound': 2, 'amb': 2, 'se': 4}.get(w[0]) if w else None
        for f in (w[at:] if w and w[0] == 'se' else w[at:at + 1]) if at else ():
            if not f.startswith('../%s/' % SOUNDS):
                continue
            n = f[len(SOUNDS) + 4:]
            p = os.path.join(mods, SOUNDS, n)
            if '..' in n.split('/') or not os.path.isfile(p):
                stop('%s: hctp.txt names %s, which is not there' % (row, f))
            out['%s/%s' % (SHARED, n)] = read(p)
            l = ' '.join('%s/%s' % (SHARED, n) if x == f else x for x in l.split(' '))
        kept.append(l)
    out['hctp.txt'] = ('\n'.join(kept) + '\n').encode()
    for n in named_files(kept):
        if n not in out:
            stop('%s: hctp.txt names %s, which is not there' % (row, n))
    if any('..' in w.split('/') for l in kept for w in l.split()):
        stop('%s: hctp.txt has a path that leads out of the mod' % row)

    add_weapons(out, mods, row, weapon_names(man, kept))
    return out, dict(man)


def write(path, files):
    """stored entries, manifest.txt first, then read back and compared"""
    total = sum(len(d) + 200 for d in files.values())
    if total >= BIGGEST:
        stop('%s: %d MB, the launcher takes 4 GB at most' % (path, total >> 20))
    part = path + '.part'
    with zipfile.ZipFile(part, 'w', zipfile.ZIP_STORED, allowZip64=False) as z:
        for n in sorted(files, key=lambda n: (n != 'manifest.txt', n)):
            e = zipfile.ZipInfo(n, DATE)
            e.create_system = 0
            z.writestr(e, files[n])
    with zipfile.ZipFile(part) as z:
        if sorted(z.namelist()) != sorted(files) or any(z.read(n) != d for n, d in files.items()):
            stop('%s: does not read back as written' % part)
    os.replace(part, path)


def main(argv):
    ap = argparse.ArgumentParser(prog='pack_svrmod.py')
    ap.add_argument('mods')
    ap.add_argument('out')
    ap.add_argument('--rows', default=ROWS)
    ap.add_argument('--version', default='')
    ap.add_argument('--needs', default='2.3.0')   # (build_room.NEEDS: a game switches no older row on)
    ap.add_argument('--no-music', action='store_true')
    a = ap.parse_args(argv)
    if in_git(a.out):
        stop('%s is inside a git working tree: converted data stays out of it' % a.out)
    os.makedirs(a.out, exist_ok=True)
    rows = [r.strip() for r in a.rows.split(',') if r.strip()]
    gimmicks, report = {}, io.StringIO()
    report.write('from %s%s\n' % (os.path.abspath(a.mods), ' (no music)' if a.no_music else ''))
    for row in rows:
        files, man = contents(a.mods, row, a.version, a.needs, not a.no_music)
        if man.get('world'):
            stop('%s starts in %s, so it needs that folder too: only the combined package can hold it' % (row, man['world']))
        other = gimmicks.setdefault(man['gimmick'], row)
        if other != row:
            stop('%s and %s both use gimmick=%s' % (other, row, man['gimmick']))
        path = os.path.join(a.out, man['id'] + '.svrmod')
        write(path, files)
        sha = hashlib.sha256(read(path)).hexdigest()
        n = sum(1 for f in files if f.startswith('weapons/') and f.endswith('/weapon.pac'))
        report.write('%s  %.1f MB  %d files, %d weapons, %d songs  "%s" version %s needs %s  sha256 %s\n' % (
            os.path.basename(path), os.path.getsize(path) / 1e6, len(files), n,
            sum(f.startswith('music/') for f in files), man['row'], man.get('version'), man.get('needs'), sha))
    with open(os.path.join(a.out, 'PACKAGES.txt'), 'w', encoding='utf-8') as f:
        f.write(report.getvalue())
    print(report.getvalue(), end='')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
