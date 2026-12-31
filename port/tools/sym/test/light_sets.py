"""light_sets.py <iso> <2011 pac folder> <sym work folder> <hctp work folder> [A B C] - TRIAL sets for the choice of the weapons' light, never for release:
rooms 120, 122 and 123 with HCTP's weapons of look A, B and C, into <sym work>/mods_TRIAL_light_a, _b, _c (each says so in TRIAL_ONLY.txt).
HCTP's folders are only read. A has no HCTP room beside its weapons, from which sym_weapon_motions takes the motions and the walk: it gets a folder of
its own with A's weapons and B's room (the looks differ in the models' light, not in the motions). One look after the other, each in a python of its own.
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SYM = os.path.dirname(HERE)
LOOKS = {'A': ('weapons_b51a', 0, 0), 'B': ('mods_b51', 1, 0), 'C': ('mods_b51c', 1, 1)}     # look: (HCTP's set, seen_light, lit_by_code)
ROOMS = ['120', '122', '123']


def made_with(folder):
    with open(os.path.join(folder, '_hctp_weapons', 'made_with.txt')) as f:
        return dict(l.strip().split('=', 1) for l in f if '=' in l)


def one(look, iso, pac11, work, mods, only=''):
    """in the look's own python: the switches as HCTP's set was made, then build_room.py as if started by hand"""
    import runpy
    sys.path[:0] = [SYM, os.path.dirname(SYM), os.path.join(os.path.dirname(SYM), 'hctp')]
    import hctp_weapons as W
    W.LIT_BY_CODE = bool(LOOKS[look][2])
    assert W.SEEN_LIGHT == bool(LOOKS[look][1])
    if only == 'weapons':
        return weapons(work, pac11, mods)
    sys.argv = [os.path.join(SYM, 'build_room.py'), iso, pac11, work, mods] + ROOMS
    runpy.run_path(sys.argv[0], run_name='__main__')
    weapons(work, pac11, mods)


def weapons(work, pac11, mods):
    """the weapons' own folder beside the rooms (build_room.py does not make it), and the song by hard links to mods_11's"""
    import sym_weapons
    sym_weapons.build(os.path.join(work, 'unpacked'), pac11, mods)
    src, to = os.path.join(work, 'mods_11', '_sym_music'), os.path.join(mods, '_sym_music')
    for d, _, files in os.walk(src):
        at = os.path.join(to, os.path.relpath(d, src))
        os.makedirs(at, exist_ok=True)
        for f in files:
            os.link(os.path.join(d, f), os.path.join(at, f))


def main(iso, pac11, work, hctp, looks):
    dry = os.environ.get('DRY') == '1'       # (DRY=1: every check, nothing written, nothing converted)
    if not dry and os.environ.get('MY_TURN') != '1':     # (26 Dec: started for a check, it converted for two minutes without the converter's turn)
        raise SystemExit("light_sets.py converts for some minutes: only with hctp-baseline's word for the converter's turn, then MY_TURN=1")
    sys.path[:0] = [SYM, os.path.dirname(SYM), os.path.join(os.path.dirname(SYM), 'hctp')]
    import hctp_weapon_motions
    if len(hctp_weapon_motions.BUILT) != 7:
        raise SystemExit("HCTP's seven weapon types (74eb7ced) are not in this branch yet: BUILT = %s" % (hctp_weapon_motions.BUILT,))
    for look in looks:
        name, seen, code = LOOKS[look]
        src, m = os.path.join(hctp, name), made_with(os.path.join(hctp, name))
        if (m['seen_light'], m['lit_by_code'], m['mips']) != (str(seen), str(code), '1'):
            raise SystemExit('%s is not look %s: %s' % (src, look, m))
        mods = os.path.join(work, 'mods_TRIAL_light_' + look.lower())
        if os.path.exists(mods):
            raise SystemExit(mods + ' is there already')
        if dry:
            print('look', look, 'could be made from', src, 'into', mods, '- DRY, nothing done')
            continue
        if not os.path.isdir(os.path.join(src, 'hctpworld')):
            at = os.path.join(work, 'light_%s_parts' % look.lower())
            if not os.path.isdir(at):
                shutil.copytree(os.path.join(src, '_hctp_weapons'), os.path.join(at, '_hctp_weapons'))
                shutil.copytree(os.path.join(hctp, LOOKS['B'][0], 'hctpworld'), os.path.join(at, 'hctpworld'))
            src = at
        os.makedirs(mods)
        with open(os.path.join(mods, 'TRIAL_ONLY.txt'), 'w') as f:
            f.write("TRIAL, look %s of the weapons' light (HCTP's %s, seen_light=%d, lit_by_code=%d). Not for release, not for a play folder.\n" % (look, name, seen, code))
        env = dict(os.environ, SYM_HCTP_WEAPONS=os.path.join(src, '_hctp_weapons'), HCTP_WEAPON_SEEN=str(seen), HCTP_WEAPON_MIPS='1')
        print('== look', look, src, flush=True)
        subprocess.run([sys.executable, os.path.abspath(__file__), '--one', look, iso, pac11, work, mods], env=env, check=True)


if __name__ == '__main__':
    if sys.argv[1] == '--one':
        one(*sys.argv[2:8])
    else:
        main(*sys.argv[1:5], sys.argv[5:] or ['A', 'B', 'C'])
