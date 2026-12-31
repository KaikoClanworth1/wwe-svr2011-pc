#!/usr/bin/env python3
"""The backstage rooms of WWE SmackDown! Here Comes the Pain, from the player's own disc: the seven rows of the release.

    py convert.py <disc image> <2011 game folder> <set folder> --work <folder> [--check]

tools/backstage_discs.py (the Mod Maker's page) runs it: docs/BACKSTAGE_DISCS.md, docs/hctp_modding/95_svrmod_package.md 10.
The set folder is what Mods/Backstage would hold: a folder for each of ROWS, _hctp_music and _hctp_weapons.
--check: is everything there that the conversion needs, on the disc, in the 2011 folder and of the tools? Writes nothing.
stdout: one JSON object. stderr: `progress <0-100> <text>` and the log. Exit: 0 ok, 2 something is missing or wrong, 3 failed.
"error" and "warnings" are for the player. After a stop the same command goes on behind the last world or room it finished.
The result is converted disc data: never in git, never in a release.
"""
import argparse
import hashlib
import json
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.dirname(HERE), HERE, os.path.join(HERE, 'mot')]
import discfs  # noqa: E402

NAME = 'Here Comes the Pain'
SERIALS = ('SLES_520.36',)          # (PAL: the one disc converted so far; others go through disc_shape.py)
KNOWN = ('SLUS_207.87',)            # (US: the serial of this game, never tried)
BLOWS = '9cf2b9df324dbe4b'   # (blows_of(the PAL disc): new with every change of blow_kinds.py or hctp_blows.py's ALONE. The program isn't in FILES: patched elsewhere it does no harm)
FILES = {                           # (every file of the disc the conversion reads: size, SHA-256)
    'PAC/BG.PAC': (53399552, '6396df72e1f9a72dab92c4e39149f437ec342d189d559f0e156a20a402187f32'),
    'PAC/GM.PAC': (3444736, '509c3b333f1def244e721f00c8ca287faf146229002c7f27d703c9a38b6d5b42'),
    'PAC/M.PAC': (16037888, '09eccc2d405170190a24b6918096f34144f2ba0dc020538f515d31390d7db61b'),
    'PAC/SOUND.PAC': (9078784, 'd513e1ac6bc2ec25f43ed6b7670d72e3237b15d1c3fa49f8ad7fb4a114a6e9da'),
    'PAC/GAME2D.PAC': (321536, '8e5996ec287318df2ba5bead20fe38c9a68f3f62ccacaa0eea14fd2e898b6fb0'),
    'PAC/HALO.PAC': (8947712, 'f29f82a3424540216da8f64a398ccc9493fba8167ea2765789517e3585313374'),
    'PAC/_IRX272.PAC': (280916, '647e734d28d50173a3fb3fcfbf9bdacb19a90525184563b888328a008e19f03b'),
    'BGM/BGM001.AFS': (113993728, 'c04b4b683218cc6608e549113448d2209c24eb9cf06b8c2fabf8bfec0d84dd43'),
    'BGM/BG_ENV.AFS': (20424704, 'eb45170d624cdceabac3b11a58ad92a0606f0c851ac26d1d251343863e2dd92b'),
}
ROWS = ('hctpworld', 'hctpworld31', 'hctpworld32', 'hctpworld33', 'hctpworld34', 'hctpfountain', 'hctp36')
MADE = (('hctpworld', 0, 57), ('hctpfountain', 57, 80), ('hctp36', 80, 97))   # (converted, from % to %; the other rows share hctpworld's files)
# measured 24 Dec 2026 on four cores, other programs running: 219 MB the set, 453 and 498 MB with the work files at most, 823 and 653 s, 1.5 GB of memory
MOD_MB, WORK_MB, MINUTES = 225, 550, 15
SHARED = ('_hctp_music', '_hctp_weapons')
# what a check that fails is about, to a player
WORDS = {'room': 'the rooms', 'places': 'the rooms', 'objects': 'the objects in the rooms', 'acts': 'the backstage moves',
         'weapons': 'the weapons', 'sounds': 'the sounds', 'fountain': 'the sounds', 'echo': 'the sounds', 'room beds': 'the sounds',
         'songs': 'the music', 'mark': 'the title mark', 'blows': 'how much the punches and kicks take',
         'computer': 'how often the computer reverses'}
NOTICE = {'original': [], 'untried': ["This version of the disc hasn't been tried by us yet."],
          'changed': ['This disc differs from the original (a modded or untried version).']}
NOTICE_2011 = 'Your SvR 2011 files differ from the ones we have tried: %s. The rooms are made with yours. Online everybody needs the same rooms: this .svrmod, or one made from the same discs, the same SvR 2011 files and the same Mod Maker version.'


class Refused(Exception):
    """exit 2, nothing written: the text is for the player"""


def log(*a):
    print(*a, file=sys.stderr, flush=True)


def need_tools():
    """names everything that is missing at once"""
    import importlib.util
    ff = os.environ.get('SVR2011_FFMPEG')
    if ff and os.path.isfile(ff):   # (the scripts look on PATH)
        os.environ['PATH'] = os.path.dirname(ff) + os.pathsep + os.environ.get('PATH', '')
    setup = [n for n, m in (('numpy', 'numpy'), ('Pillow', 'PIL')) if not importlib.util.find_spec(m)]
    if not shutil.which('ffmpeg') and not os.path.isfile(r'C:\ffmpeg\bin\ffmpeg.exe'):
        setup.append('ffmpeg')
    import svrfmt
    import wwise
    ours = [n for n, there in (('vgmstream', wwise.find_vgmstream()), ('svrmod.exe', os.path.isfile(svrfmt._CLI))) if not there]
    lines = ["Missing: %s. The Setup page of the launcher gets %s." % (', '.join(setup), 'it' if len(setup) == 1 else 'them')] if setup else []
    if ours:
        lines.append('The Mod Maker is not complete: %s is missing. Unpack the Mod Maker again.' % ' and '.join(ours))
    if lines:
        raise Refused(' '.join(lines))


def serial_of(disc):
    return (discfs._cnf_info(disc).get('serial') or '') if disc.exists('SYSTEM.CNF') else ''


def looks_like(disc):
    import hctp_unpack as U
    try:
        return ('GMMC', 'GOBJ') in U.dpac(disc.read('PAC/GM.PAC', 0, 0x4000)) and all(
            ('STG', '%04d' % r) in U.dpac(disc.read('PAC/BG.PAC', 0, 0x4000)) for r in range(30, 37))
    except Exception:  # noqa: BLE001 - (no such file, or something else in it)
        return False


def state_of(disc, serial, tell):
    """-> (state, problems): 'original' (every file the conversion reads is as on the disc we have converted), 'changed' (its serial, other
    files), 'untried' (another release), 'unreadable'. problems: what the conversion needs and doesn't find, [] = go on.
    Another file by itself does not matter: a disc with other wrestlers in it still has the rooms"""
    import disc_shape
    disc = disc_shape.Whole(disc)
    try:
        state = 'original' if serial in SERIALS else 'untried'
        for i, (p, (size, sha)) in enumerate(FILES.items() if state == 'original' else ()):
            tell(100 * i // len(FILES), 'checking the disc')
            h = hashlib.sha256()
            same = disc.exists(p) and disc.size(p) == size
            for at in range(0, size if same else 0, 1 << 22):
                h.update(disc.read(p, at, min(1 << 22, size - at)))
            if not same or h.hexdigest() != sha:
                state = 'changed'
                break
        return state, [] if state == 'original' else disc_shape.differs(disc)
    except disc_shape.Unreadable as e:
        return 'unreadable', [str(e)]


def blows_of(disc):
    """a hash of the amounts the rooms take from the disc's program (hctp_blows.py), None if they can't be read"""
    import hctp_blows
    try:
        return hashlib.sha256('\n'.join(hctp_blows.lines(disc)).encode()).hexdigest()[:16]
    except (Exception, SystemExit) as e:  # noqa: BLE001 - (no such file, no such table, an act missing)
        log(e)
        return None


def open_disc(path):
    try:
        return discfs.open(path)
    except Exception as e:  # noqa: BLE001 - (whatever a broken image does to the reader)
        log('%s: %r' % (path, e))
        raise Refused("This file can't be read as a disc image.")


def identify(disc, tell=lambda p, t: None):
    """-> (serial, state) of a disc the rooms can be made from"""
    serial = serial_of(disc)
    shown = 'disc id %s' % (serial or 'none')
    if serial not in SERIALS + KNOWN and not looks_like(disc):
        raise Refused("This disc isn't %s (%s)." % (NAME, shown))
    state, bad = state_of(disc, serial, tell)
    blows = blows_of(disc)
    if state == 'original' and blows != BLOWS:
        state = 'changed'
    if not blows and state != 'unreadable':
        bad = bad + ['blows']
    log('%s, %s: %s' % (NAME, shown, state))
    if bad:
        log('not as the conversion needs it: ' + '; '.join(bad))
        if state == 'unreadable':
            raise Refused("The disc image is damaged: a part of it can't be read (%s)." % shown)
        what = ', '.join(dict.fromkeys(WORDS.get(b, WORDS.get(b.split()[0], b)) for b in bad))
        raise Refused(("This disc isn't an original copy, or it's damaged (%s). Not as expected: %s." if state == 'changed' else
                       'This version of the disc is different from the one we have tried (%s). Not as expected: %s.') % (shown, what))
    return serial, state


def own_files(pac):
    """what the rooms take from the player's 2011 files -> (its stamp, the lines for the player)"""
    import own_2011
    try:
        got = own_2011.read(pac)
    except own_2011.Missing as e:
        raise Refused("Your SvR 2011 files are changed or damaged: %s can't be used for the rooms." % e)
    bad = own_2011.differs(got)
    log('SvR 2011: ' + ('as tried' if not bad else 'differs: ' + ', '.join(bad)))
    return own_2011.stamp(got), [NOTICE_2011 % ', '.join(bad)] if bad else []


def disc_stamp(disc, state):
    """one short value of the disc's files the rooms are made from, for match.txt"""
    h = hashlib.sha256()
    for p, (size, sha) in FILES.items():
        if state != 'original':
            f = hashlib.sha256()
            size = disc.size(p) if disc.exists(p) else 0
            for at in range(0, size, 1 << 22):
                f.update(disc.read(p, at, min(1 << 22, size - at)))
            sha = f.hexdigest()
        h.update(('%s %s ' % (p, sha)).encode())
    h.update(('blows %s ' % blows_of(disc)).encode())
    return h.hexdigest()[:16]


def songs_replaced(out):
    """the line for the player when songs of the disc can't be played"""
    import hctp_music
    n = len(hctp_music.replaced(os.path.join(out, hctp_music.SHARED)))
    return ["%d of the %d songs on this disc can't be played. Others play in their place." % (n, hctp_music.TRACKS)] if n else []


def shared_files(out):
    return {os.path.relpath(os.path.join(at, n), out).replace('\\', '/'): os.path.getsize(os.path.join(at, n))
            for s in SHARED for at, _, names in os.walk(os.path.join(out, s)) for n in names}


def finished(out, work, item):
    """is this one done by an earlier run? What the run was in the middle of goes: it may be half a file"""
    try:
        with open(os.path.join(work, item + '.done')) as f:
            had = json.load(f)
    except (OSError, ValueError):
        return False
    now = shared_files(out)
    return all(now.get(n) == size for n, size in had.items()) and os.path.isfile(os.path.join(out, item, 'manifest.txt'))


def build(disc, pac11, out, work, tell):
    import backstage_port as P
    import world_rows
    os.makedirs(out, exist_ok=True)
    os.makedirs(work, exist_ok=True)
    done = []
    for item, _, _ in MADE:   # (in order: what comes behind an unfinished one is not looked at)
        if not finished(out, work, item):
            break
        done.append(item)
    keep = {}
    if done:
        with open(os.path.join(work, done[-1] + '.done')) as f:
            keep = json.load(f)
    for n in shared_files(out):
        if n not in keep:
            os.remove(os.path.join(out, n))
    tmp = os.path.join(work, 'tmp')
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    was, tempfile.tempdir = tempfile.tempdir, tmp
    try:
        for item, lo, hi in MADE:
            if item in done:
                log('%s is there from an earlier run' % item)
                continue
            for p in (os.path.join(out, item), os.path.join(work, item + '.done')):
                shutil.rmtree(p) if os.path.isdir(p) else os.path.exists(p) and os.remove(p)
            P.progress = lambda p, t: tell(lo + (hi - lo) * p / 100, t)   # noqa: B023 - used at once
            P.hctp_convert(disc, item, os.path.join(out, item), pac11, None)
            os.path.exists(os.path.join(out, item, 'report.json')) and os.remove(os.path.join(out, item, 'report.json'))
            with open(os.path.join(work, item + '.part'), 'w') as f:
                json.dump(shared_files(out), f)
            os.replace(os.path.join(work, item + '.part'), os.path.join(work, item + '.done'))
    finally:
        tempfile.tempdir = was
        shutil.rmtree(tmp, ignore_errors=True)
    tell(97, 'the other start rooms')
    world_rows.write(out, P.pac_folder(pac11), log=log)
    lost = [r for r in ROWS if not os.path.isfile(os.path.join(out, r, 'manifest.txt'))]
    if lost:
        raise RuntimeError('not made: ' + ', '.join(lost))


def main(argv):
    for k in [k for k in os.environ if k.startswith('HCTP_') and k != 'HCTP_DISC_CACHE']:   # (the switches of our own tests: a player's rooms are made without)
        del os.environ[k]
    ap = argparse.ArgumentParser(prog='convert.py')
    ap.add_argument('disc')
    ap.add_argument('game')
    ap.add_argument('out')
    ap.add_argument('--work', required=True)
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args(argv)
    at = [0]

    def tell(p, text):   # (never back)
        at[0] = max(at[0], min(99, int(p)))
        log('progress %d %s' % (at[0], text[:110]))
    try:
        import backstage_port as P
        need_tools()
        try:
            pac = P.pac_folder(a.game)
        except P.BadInput as e:
            log(e)
            raise Refused('The SvR 2011 game files are not complete: bg78.pac or gm.pac is missing.')
        with open_disc(a.disc) as disc:
            serial, state = identify(disc, (lambda p, t: tell(p, t)) if a.check else (lambda p, t: tell(0, t)))
            own, notes = own_files(pac)
            if not a.check:
                build(disc, a.game, a.out, a.work, tell)
                notes += songs_replaced(a.out)
                if not all(os.path.isfile(os.path.join(a.out, w, 'slobber.txt')) for w in P.HCTP_WORLDS):
                    notes.append("This disc's Slobber Knocker lists couldn't be read: that match is left out. The rooms are complete.")
                # (pack_combined.py puts it into the rows' manifests)
                with open(os.path.join(a.out, 'made_from.txt'), 'w', newline='\n') as f:
                    f.write('%s %s\n' % (disc_stamp(disc, state), own))
    except Refused as e:
        print(json.dumps({'ok': False, 'error': str(e)}))
        return 2
    except (Exception, SystemExit) as e:  # noqa: BLE001 - (the scripts stop with SystemExit; the player gets a sentence, the log the rest)
        import traceback
        log(traceback.format_exc())
        full = isinstance(e, OSError) and (e.errno == 28 or getattr(e, 'winerror', 0) == 112)
        print(json.dumps({'ok': False, 'error': 'The disk is full. Make some space, then try again.' if full else
                          "The rooms couldn't be made. The log says where it stopped."}))
        return 3
    log('progress 100 done')
    print(json.dumps({'ok': True, 'game': 'hctp', 'serial': serial, 'state': state, 'warnings': NOTICE[state] + notes,
                      'mod_mb': MOD_MB, 'work_mb': WORK_MB, 'minutes': MINUTES, 'rows': [] if a.check else list(ROWS)}))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
