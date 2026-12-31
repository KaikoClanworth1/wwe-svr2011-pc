"""Backstage areas from other games -> SvR 2011 backstage mods (Mods/Backstage/<name>).

    py tools/backstage_port.py games
    py tools/backstage_port.py list --game <id> --src <ISO or extract folder>
    py tools/backstage_port.py convert --game <id> --src <...> --item <key> --out <mod folder>
                                       --pac11 <2011 game folder> [--name <row name>] [--id <manifest id>]
    (one room or world. The Mod Maker makes all rows of the release with hctp/convert.py, which calls hctp_convert here)
    (list also takes --pac11 and ignores it; convert's id defaults to the --out folder's name, letters,
    digits and _ - the launcher installs a mod under Mods/<type>/<id>)

stdout is JSON only; logs and `progress <0-100> <text>` lines go to stderr.
Exit codes: 0 ok, 2 bad input, 3 conversion failed.

- wwe12, wwe13, wwe2k14 (Xbox 360): bg78 and bg80, their hall, corridor, locker rooms and car park as one
  backstage with doors, through the Room Maker's builder (room_port.py).
- hctp (WWE SmackDown! Here Comes the Pain, PS2): its seven backstage rooms (BG.PAC STG 0030-0036) with
  their props and interactions - the room code is in the game (src/hctp_room.cpp, manifest hctp=<room>);
  this builds the room into a copy of 2011's bg78 (parking slot), its gimmick package (props, climb spots,
  converted motions) and hctp.txt (tools/hctp/build_room.py; docs/HCTP_BACKSTAGE.md). Each item is its own
  row in the BACKSTAGE list. Needs the player's 2011 pac/bg/bg78.pac and pac/gm.pac (--pac11).
  The worlds (hctpworld, hctpfountain) are several rooms in one row that the wrestlers walk between
  through HCTP's own gates (tools/hctp/build_world.py: HCTP's move points, where they lead and the exit acts).
  hctpworld is the backstage as HCTP has it, rooms 30-34; hctpfountain is HCTP's other one, where Fountain
  Square (35) takes the place of Outside the Arena (34): 35, 31, 30 and 32 (Times Square, 33, is only
  reached from 34). Since 2.1.5 a stage over the game's vertex window is placed elsewhere (src/model_mem.cpp).
"""
import argparse
import json
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, 'hctp'))
import discfs  # noqa: E402

GAMES = [
    {'id': 'hctp', 'name': "WWE SmackDown! Here Comes the Pain", 'platform': 'ps2',
     'disc_hint': 'SLES_520.36', 'disc_hints': ['SLES_520.36'], 'status': 'ready'},
    # (their whole backstage in one stage file: room_port.py)
    {'id': 'wwe12', 'name': "WWE '12", 'platform': 'x360', 'disc_hint': '54510890', 'status': 'ready'},
    {'id': 'wwe13', 'name': "WWE '13", 'platform': 'x360', 'disc_hint': '545108B4', 'status': 'ready'},
    {'id': 'wwe2k14', 'name': 'WWE 2K14', 'platform': 'x360', 'disc_hint': '545408B2', 'status': 'ready'},
]
# HCTP room -> what it is (re_gimmicks.md / re_rooms31_36.md; names as in HCTP's stage menu; 36, not in it, is 35 with water to wade in)
HCTP_ROOMS = {
    30: ('Arena Back Entrance', 'the mini cage: walls to tear down, a roof to fall through, a cart, valves, a crate'),
    31: ('Parking Lot', 'cars to wreck, a forklift to drive, a generator, oil drums, the trailer'),
    32: ('Training Room', 'lockers, showers, a toilet stall, shelves, a TV, a wall to break, a sandbag, treadmills'),
    33: ('Times Square', 'traffic, a helicopter, lamp-post poles, shop windows, the upper levels'),
    34: ('Outside Arena A', 'the street outside (the fire extinguisher is 2011\'s own)'),
    35: ('Outside Arena B', 'lion statues to climb, fountains to throw people into'),
    36: ('Outside Arena B (water)', 'room 35 as HCTP\'s second copy, with water to wade in; HCTP\'s menu doesn\'t offer it'),
}
# world item -> (row name, rooms - the first is where the match starts, about)
HCTP_WORLDS = {
    'hctpworld': ('Arena Back Entrance (HCTP)', (30, 31, 32, 33, 34),
                  'Arena Back Entrance, Parking Lot, Training Room, Outside Arena A and Times Square in one: walk '
                  'to a door and press Y, as in HCTP'),
    'hctpfountain': ('Outside Arena B (HCTP)', (35, 31, 30, 32),
                     'Outside Arena B, Parking Lot, Arena Back Entrance and Training Room in one: walk to a door and '
                     'press Y, as in HCTP'),
}


def worlds_on():
    """The walkable worlds are offered as a beta (HCTP's gates: 2.1.6); SVR2011_HCTP_WORLDS=0 hides them."""
    return os.environ.get('SVR2011_HCTP_WORLDS') != '0'


class BadInput(Exception):
    pass


def log(*a):
    print(*a, file=sys.stderr, flush=True)


def progress(p, text):
    print('progress %d %s' % (p, text), file=sys.stderr, flush=True)


def hctp_check(disc):
    for p in ('PAC/BG.PAC', 'PAC/GM.PAC', 'PAC/M.PAC'):
        if not disc.exists(p):
            raise BadInput('not WWE SmackDown! Here Comes the Pain: no %s' % p)


def hctp_list(disc):
    import hctp_unpack
    hctp_check(disc)
    stg = {name for (g, name) in hctp_unpack.dpac(disc.read('PAC/BG.PAC', 0, 0x4000)) if g == 'STG'}
    return ([{'key': 'hctp%d' % r, 'name': n, 'room': r, 'about': about, 'status': 'ready' if '%04d' % r in stg else 'missing'}
             for r, (n, about) in sorted(HCTP_ROOMS.items())] +
            [{'key': k, 'name': n, 'rooms': list(rs), 'about': 'BETA - ' + about, 'beta': True,
              'status': 'ready' if all('%04d' % r in stg for r in rs) else 'missing'}
             for k, (n, rs, about) in HCTP_WORLDS.items() if worlds_on()])


def pac_folder(pac11):
    """--pac11: the 2011 game folder (or its pac folder) -> the pac folder"""
    for p in (os.path.join(pac11, 'pac'), pac11):
        if os.path.isfile(os.path.join(p, 'bg', 'bg78.pac')) and os.path.isfile(os.path.join(p, 'gm.pac')):
            return p
    raise BadInput('--pac11 %s: no pac/bg/bg78.pac and pac/gm.pac (the 2011 game folder)' % pac11)


def hctp_audio(disc, rooms, out, unpacked):
    """HCTP's music and room ambience from the disc (hctp_music.py, hctp-audio's): the 16 tracks once into
    Mods/Backstage/_hctp_music beside the mod, each room's ambience into the mod; their lines appended to hctp.txt,
    then the bank check again (it checks the files). Disc audio: never committed, never in a release."""
    import hctp_music
    import wwise
    import bank_check
    progress(97, 'music and room sounds')
    vg = wwise.find_vgmstream()
    if not vg:   # (hctp/convert.py looks for all the tools before it starts)
        raise BadInput('vgmstream is missing: without it the rooms would be silent')
    shared = os.path.join(os.path.dirname(os.path.abspath(out)), hctp_music.SHARED)
    lines = hctp_music.room_lines(disc, list(rooms), out, shared, vg)
    import act_se   # (the place sounds: actse keys of the acts the bank carries + the rooms' 'se' samples)
    lines += act_se.lines(disc, out, unpacked)
    with open(os.path.join(out, 'hctp.txt'), 'a', newline='') as fh:
        fh.write(''.join(l + '\n' for l in lines))
    bank_check.gate(out, unpacked)


def hctp_own_weapons(disc, out, pac):
    """HCTP's own weapons the mod names, as weapon mods in Mods/Backstage/_hctp_weapons beside it (hctp_weapons.py)"""
    import hctp_weapons
    progress(96, 'weapons')
    hctp_weapons.build(disc, out, os.path.join(os.path.dirname(os.path.abspath(out)), hctp_weapons.SHARED), pac, log)


def hctp_men_light(rooms, out, unpacked):
    """the men's light in each room, for the core (hctp_light.men_line)"""
    import hctp_light
    if not hctp_light.on():
        return
    stages = [os.path.join(unpacked, 'bg', 'stg_%04d' % r) for r in rooms]
    lines = [hctp_light.men_line(s) for s in stages] + [l for s in stages for l in hctp_light.show_lines(s)]
    with open(os.path.join(out, 'hctp.txt'), 'a', newline='') as fh:
        fh.write(''.join(l + '\n' for l in lines if l))


def hctp_top_lines(disc, out):
    """at the top of hctp.txt, once for all rooms of it, HCTP's own numbers from the disc: what a punch, kick or dive takes (hctp_blows.py) and how likely
    the computer man reverses (hctp_comreverse.py; only when WRITTEN there)"""
    import hctp_blows
    import hctp_comreverse
    top = hctp_blows.lines(disc) + (hctp_comreverse.lines(disc) if hctp_comreverse.WRITTEN else [])
    path = os.path.join(out, 'hctp.txt')
    with open(path, newline='') as fh:
        text = fh.read()
    end = '\r\n' if '\r\n' in text else '\n'
    with open(path, 'w', newline='') as fh:
        fh.write(''.join(l + end for l in top) + text)


def hctp_slobber_file(disc, out):
    """slobber.txt beside a world's hctp.txt: Slobber Knocker ANYWHERE's men, places, cameras and best times (hctp_slobber.py). It is for one player
    offline and decides nothing in the rooms: a disc without readable tables gets its rooms all the same (convert.py tells the maker)"""
    import hctp_slobber
    try:
        hctp_slobber.write(disc, out)
    except SystemExit as e:
        print('no slobber.txt: %s' % e, file=sys.stderr)


_walk = {}


def hctp_walk(out, unpacked, pac):
    """armed_walk.ymb beside gimmick.pac: how the men stand and walk with HCTP's weapons (hctp_armed_walk.py), the same for every room"""
    import hctp_armed_walk
    import hctp_motion
    import hctp_weapon_acts
    import hctp_weapon_motions
    if not hctp_weapon_motions.BUILT:
        return
    if pac not in _walk:
        with open(os.path.join(unpacked, 'm', 'MOT_GAME', '00004.bin'), 'rb') as f:
            _, ents = hctp_motion.read_bank(f.read())
        _walk[pac] = hctp_armed_walk.build(None, pac, log=None, h_acts=hctp_weapon_acts.class_acts(ents))
    with open(os.path.join(out, hctp_armed_walk.FILE), 'wb') as f:
        f.write(_walk[pac])


_stances = {}


def hctp_stances_file(out, pac):
    """stances.ymb beside gimmick.pac: the men's own stances (2011's 1700, 1705, 1775) as clips the backstage stand can play (hctp_stances.py), from the
    player's 2011 game alone, the same for every room. HCTP's rooms only; the file goes into no repo and no release zip (Main, 26 Dec)"""
    import hctp_stances
    if pac not in _stances:
        _stances[pac] = hctp_stances.build(pac, log=None)
    with open(os.path.join(out, hctp_stances.FILE), 'wb') as f:
        f.write(_stances[pac])


def hctp_convert(disc, item, out, pac11, name, mod_id=None):
    import hctp_unpack
    import build_room
    hctp_check(disc)
    if item.lower() in HCTP_WORLDS and worlds_on():
        return hctp_world(disc, item.lower(), out, pac11, name, mod_id)
    try:
        room = int(item.lower().replace('hctp', ''))
    except ValueError:
        room = -1
    if room not in HCTP_ROOMS:
        raise BadInput('unknown item %r (hctp30 .. hctp36, %s)' % (item, ', '.join(HCTP_WORLDS)))
    pac = pac_folder(pac11)
    work = tempfile.mkdtemp(prefix='backstage_port_')
    try:
        progress(2, 'reading the disc')
        unpacked = os.path.join(work, 'unpacked')
        hctp_unpack.unpack(disc, unpacked, [room])
        os.makedirs(out, exist_ok=True)
        # (a world's row has the room's plain name: world_rows.py. 36 is in no world)
        rep = build_room.build(room, unpacked, pac, work, out, name or HCTP_ROOMS[room][0] + (' (HCTP)' if room == 36 else ' (HCTP, room only)'),
                               progress=lambda p, t: progress(5 + p * 0.95, t), mod_id=mod_id)
        hctp_men_light([room], out, unpacked)
        hctp_own_weapons(disc, out, pac)
        hctp_top_lines(disc, out)
        hctp_walk(out, unpacked, pac)
        hctp_stances_file(out, pac)
        hctp_audio(disc, [room], out, unpacked)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return {'ok': True, 'out': out, 'opens': 'backstage', 'name': rep['name'], 'room': room, 'id': rep['id'],
            'files': rep['files'], 'warnings': [], 'dropped': [],
            'notes': ['installs as Mods/Backstage/%s; plays from its own row in BACKSTAGE' % os.path.basename(out.rstrip('/\\')),
                      HCTP_ROOMS[room][1]]}


def hctp_world(disc, item, out, pac11, name, mod_id=None):
    import hctp_unpack
    import build_world
    row, rooms, about = HCTP_WORLDS[item]
    pac = pac_folder(pac11)
    work = tempfile.mkdtemp(prefix='backstage_port_')
    try:
        progress(2, 'reading the disc')
        unpacked = os.path.join(work, 'unpacked')
        hctp_unpack.unpack(disc, unpacked, list(rooms))
        os.makedirs(out, exist_ok=True)
        rep = build_world.build(unpacked, pac, work, out, rooms, name=name or row, mod_id=mod_id,
                                progress=lambda p, t: progress(5 + p * 0.95, t))
        hctp_men_light(rooms, out, unpacked)
        hctp_own_weapons(disc, out, pac)
        hctp_top_lines(disc, out)
        hctp_walk(out, unpacked, pac)
        hctp_stances_file(out, pac)
        hctp_slobber_file(disc, out)
        hctp_audio(disc, rooms, out, unpacked)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return {'ok': True, 'out': out, 'opens': 'backstage', 'name': name or row, 'rooms': list(rooms), 'id': rep['id'],
            'files': rep['files'], 'warnings': [], 'dropped': [],
            'notes': ['installs as Mods/Backstage/%s; plays from its own row in BACKSTAGE' % os.path.basename(out.rstrip('/\\')),
                      about]}


def main(argv):
    ap = argparse.ArgumentParser(prog='backstage_port.py')
    sub = ap.add_subparsers(dest='cmd', required=True)
    sub.add_parser('games')
    p = sub.add_parser('list')
    p.add_argument('--game', required=True)
    p.add_argument('--src', required=True)
    p.add_argument('--pac11')  # (accepted, not needed to list)
    p = sub.add_parser('convert')
    p.add_argument('--game', required=True)
    p.add_argument('--src', required=True)
    p.add_argument('--item', required=True)
    p.add_argument('--out', required=True)
    p.add_argument('--pac11', required=True)
    p.add_argument('--name')
    p.add_argument('--id')  # (the manifest id; default: the --out folder's name)
    try:
        a = ap.parse_args(argv)
    except SystemExit:
        print(json.dumps({'ok': False, 'error': 'bad arguments'}))
        return 2
    if a.cmd == 'games':
        print(json.dumps([g for g in GAMES if g['id'] != 'hctp']))   # (HCTP's rooms: the page Rooms from your discs)
        return 0
    try:
        if not any(g['id'] == a.game for g in GAMES):
            raise BadInput('unknown game %r' % a.game)
        if not os.path.exists(a.src):
            raise BadInput('--src %s: not found' % a.src)
        with discfs.open(a.src) as disc:
            if a.game != 'hctp':
                import room_port
                if a.cmd == 'list':
                    print(json.dumps(room_port.items(disc)))
                    return 0
                rep = room_port.convert(disc, a.game, a.item, a.out, pac_folder(a.pac11), a.name, a.id, progress)
                print(json.dumps(rep))
                return 0
            if a.cmd == 'list':
                print(json.dumps(hctp_list(disc)))
                return 0
            import disc_cache   # (our own rebuilds: HCTP_DISC_CACHE; else the disc as it is)
            disc = disc_cache.wrap(disc)
            rep = hctp_convert(disc, a.item, a.out, a.pac11, a.name, a.id)
            if hasattr(disc, 'report'):
                log(disc.report())
            with open(os.path.join(a.out, 'report.json'), 'w') as f:
                json.dump(rep, f, indent=1)
            print(json.dumps(rep))
            return 0
    except BadInput as e:
        print(json.dumps({'ok': False, 'error': str(e)}))
        return 2
    except (Exception, SystemExit) as e:  # noqa: BLE001 - reported to the Mod Maker (the scripts stop with SystemExit)
        log('failed: %r' % e)
        print(json.dumps({'ok': False, 'error': str(e), 'out': None, 'opens': 'backstage', 'warnings': [],
                          'dropped': [], 'notes': []}))
        return 3


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
