"""ulog.py - reads the core's per-update fighter log (src/hctp/log.cpp, core step 2): hctp_updates.log.

The game writes it when SVR2011_TEST_HCTP_LOG is set (room.ps1 points it into the run: <run>/hctp_updates.log).
Lines (svr-fighter, 17 Dec; full list in the header of src/hctp/log.cpp):
  u <frame> i=0 room=30 act=20500.0.0 t=12.50 prev=20500 pos=x,y,z body=x,y,z|- yaw=1.57 att=DF n=nx,ny,nz sup=01
    grd=0 nostage=0 pass=0 nopush=0 col=1 down=0.00 partner=-1 run=0/0 area=1 weapon=-1 pose=walk start=walk
    prevpose=idle moving=1 mask=0 ap=- [ap_t=a/b ap_end=.. ap_coll=.. ap_over=n] fade=0.00 (1529d8ff: the larger of
    the door fade and the lights-out, 0..1)
  class i=0 f=.. vt=..        sphere i=0 at=.. r=4.50 flags=..        coll <frame> i=0 before=.. body=.. after=.. body=..
  note <frame> <free text>    (also in game.log as "hctp: <text>")
<frame> = the match frame counter (0x82E3CD0C). pose: unknown stance idle walk run whiprun hit strike runstrike
weaponstrike pairdrive pairdriven lyingup lyingdown down gettingup fall climb entrance roomact.
"""
import os

NAME = 'hctp_updates.log'


def _val(k, v):
    if v in ('-', ''):
        return None
    if k in ('pos', 'body', 'n'):
        try:
            return tuple(float(p) for p in v.split(','))
        except ValueError:
            return None
    if k in ('att', 'sup'):
        try:
            return int(v, 16)
        except ValueError:
            return None
    if k == 'act':
        a = v.split('.')
        try:
            return int(a[0])
        except ValueError:
            return None
    if k in ('i', 'room', 'prev', 'grd', 'nostage', 'pass', 'nopush', 'col', 'area', 'weapon', 'moving', 'mask', 'ap_over'):
        try:
            return int(v)
        except ValueError:
            try:
                return int(v, 16)
            except ValueError:
                return v
    if k == 'partner':
        try:
            return int(v)
        except ValueError:
            return v            # (hex: not a wrestler)
    if k in ('t', 'yaw', 'down', 'fade'):
        try:
            return float(v)
        except ValueError:
            return None
    return v


def parse_u(line):
    w = line.split()
    if len(w) < 3 or w[0] != 'u':
        return None
    d = {'upd': int(w[1])}
    for kv in w[2:]:
        if '=' in kv:
            k, v = kv.split('=', 1)
            d[k] = _val(k, v)
    d['f'] = d.get('i')
    if d.get('act') is not None:
        d['act_full'] = next((kv.split('=', 1)[1] for kv in w[2:] if kv.startswith('act=')), '')
    return d


def path_of(run_dir):
    p = os.path.join(run_dir, NAME)
    return p if os.path.exists(p) else None


def read(run_dir):
    """-> (updates {frame: {slot: dict}}, events [(frame, text)]) from <run>/hctp_updates.log"""
    ups, events = {}, []
    p = path_of(run_dir)
    if not p:
        return ups, events
    with open(p, encoding='utf-8', errors='replace') as fh:
        for line in fh:
            if line.startswith('u '):
                d = parse_u(line)
                if d and d.get('i') is not None:
                    ups.setdefault(d['upd'], {})[d['i']] = d
            elif line.startswith('note '):
                w = line.rstrip('\n').split(' ', 2)
                try:
                    events.append((int(w[1]), w[2] if len(w) > 2 else ''))
                except ValueError:
                    pass
    return ups, events


def present(run_dir):
    p = path_of(run_dir)
    if not p:
        return False
    with open(p, encoding='utf-8', errors='replace') as fh:
        for k, line in enumerate(fh):
            if line.startswith('u '):
                return True
            if k > 2000:
                break
    return False
