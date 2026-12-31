"""WWE '13 (Xbox 360) entrance -> SvR 2011 entrance; also WWE '12, 2K14, 2K15, 2K16, 2K17 (--game ...).

Used by tools/entrance_port.py (game id wwe13); formats and rules: docs/OTHER_GAMES_ENTRANCES.md
(WWE '13). Standalone:

  (every command takes --game wwe13 | wwe12 | wwe2k14, default wwe13)
  python wwe13_entrance.py list <WWE13 extract> [--svrmod exe]
  python wwe13_entrance.py convert <WWE13 extract> <entrance> <2011 number> <out dir> [--game-pac dir] [--svrmod exe]
  python wwe13_entrance.py validate <WWE13 extract> --game-pac <2011 pac dir> <n> [<n> ...] [--step k]
          (converts n and compares it with 2011's own entrance n: FK joint errors, cameras, events)

Source: pac/evt/Entrance00..08.pac, Entrance_dlc01.pac, xcompressed (0x0FF512ED): decoded with the
Mod Maker's `svrmod xdec` (found next to this script, in out/modmaker, in a 'Mod Maker Tools' folder
of an ancestor, or --svrmod / SVRMOD), then EPK8 groups 'EVP ' (script) and 'EVZ ' (tracks).

WWE '12: pac/evt/Nyujyo0-9,A.pac, plain EPK8 (no xcompress), groups EVP1-5,E-I,K / EVZ1-5,E-I,K; same
records, but the bodies are plain FK (no IK calves: the retarget runs with ik=False); its own event
kinds prop/camera 31/t1 and char 130/t1 are dropped (reported).
WWE 2K14: pac/evt/Entrance00..08.pac, xcompressed, the inside is 'EPAC' with EPK8-style group headers
(kind bit 0: 8-byte names, count field / 4; else 4-byte names, count field / 3); motion leaves carry an
id string ("25000101_A00_def", ignored: the leaf index is the object); 40 EVPs have a new tail
(type-13 records: ignored, the standard tail is written); generic extra 25500 -> 13902.

WWE 2K15: pac/evt/Entrance00-10.pac, xcompressed EPK8 (groups EVP2 / EVZ); 2K16 / 2K17: one pac per scene,
pac/evt/NNNNN.pac (entrances 100-899; xcompressed or not), 'EPAC' with 20-byte entries (4-character names:
the number is the file name's) or 2K17's 'HSPC' (BPE blocks: the EVP, then the tracks as 'SHDC' instead of
PACH). From 2K15 on the EVP's slots are 788 bytes: words 0-50 + 195-196 are 2K14's 212-byte slot, the rest
longer rope / turnbuckle key lists (dropped: 2011 holds 8); evp_788_to_212 converts. 2K16 / 2K17 motion is
YANM v5 (read as v4); mode-4 YANM blocks (boned props only) are skipped. "One-take" entrances (the whole
entrance in segment 0) play as they are; one that never shows its entrant is reported (never_shown).

The EVP is 2011's own layout (same objects, 212-byte slots, ids 25000+n). Rules:
- object count flag bits masked, the 2011 standard tail (music 999, movie 999), +0x44 = 0;
- positions are in cm (10 x 2011): slot words 4-6, 10-12, 16-18, 22-24, 28-30 of characters, the
  same plus 34-36, 40-42, 46-48 of ropes, 4-6 of turnbuckles are divided by 10 (POS_WORDS; checked
  on the shared pairs: thousands of words at ratio 10.0);
- object 0 -> 16102 (preview body; the entrant replaces it; a female entrant would be 18202 in
  Yuke's data, not applied), generic extras 19202 / 10402 / 51200 / 12502 -> 16102 (objects 1..6)
  or 13902, other characters kept when 2011 has the model, else 13902 (reported);
- props 2029 -> 5009; props 2011's evtobj.pac does not have are reported.
The EVZ (PACH: one WWE '13 motion record per object, blocks 'XXXXYYYY' = EVT key x, y) becomes a
2011 YMKs bank (T11, ids 25000 + object), 60 Hz -> 30 Hz (2011 frames = (frames13 - 1) // 2,
event frame f13 -> f13 // 2):
- characters (y0): retargeted (tools/w13_retarget.py) to dense 110-byte 0x7d keys (count 0);
- cameras (y0, y1): 29-byte mode-1 keys: pos = eye x 10 (raw), rotation = euler_zyx(R13 * M),
  M columns (-e1, -e2, e0), fov from the fov track; y20/y21 dropped;
- ropes / turnbuckles: 5-byte keys [count][s16 10*rope.y][s16 10*rope.z] where the value changes;
- props: 2011's most common track for the same prop model (they are 2-key held poses in WWE '13),
  else events only;
- the global (lights / effects) object: the tracks of the stock 2011 entrance whose global object
  has the same slots (else 101's), copied;
- events: YAT2 commands -> 2011 ops by the table EVENTS (from the 150 entrances both games ship);
  unmapped ones are dropped and counted.
"""
import collections
import math
import os
import re
import struct
import subprocess
import sys
import tempfile
import hashlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import numpy as np  # noqa: E402
import svrfmt  # noqa: E402
import ymks  # noqa: E402
import svr08_entrance as S  # noqa: E402
import yanm_decode as Y  # noqa: E402
import w13_retarget as WR  # noqa: E402
import finger_retarget as FR  # noqa: E402  (the entrant's y2 / y3 finger tracks)
import prop_motion as PM  # noqa: E402  (a prop's own motion: its attach frames and joints)
import face_tracks as FACE  # noqa: E402  (y1 face tracks from 2011's own entrances, report a1b6b1)
import w13_face  # noqa: E402  (the source's own face motion)
import scene_face  # noqa: E402  (a scene's faces called by number)

TYPES = {S.TYPE_CHAR: 'char', S.TYPE_PROP: 'prop', (0x10000, 0): 'camera', (1, 0): 'rope',
         (0, 0x01000000): 'turnbuckle', S.TYPE_GLOBAL: 'global'}
GENERIC13 = {19202, 10402, 51200, 12502, 13902, 25500}
GAMES = {'wwe13': dict(name="WWE '13", files=r'(?i)entrance(\d\d|_dlc\d\d)\.pac$', ik=True),
         'wwe12': dict(name="WWE '12", files=r'(?i)nyujyo[0-9a-z]\.pac$', ik=False),
         'wwe2k14': dict(name='WWE 2K14', files=r'(?i)entrance(\d\d|_dlc\d\d)\.pac$', ik=True),
         'wwe2k15': dict(name='WWE 2K15', files=r'(?i)entrance(\d\d|_dlc\d\d[a-z]?)\.pac$', ik=True, slot788=True),
         'wwe2k16': dict(name='WWE 2K16', files=r'^\d{5}(_dlc\d+)?\.pac$', ik=True, slot788=True, per_file=True),
         'wwe2k17': dict(name='WWE 2K17', files=r'^\d{5}\.pac$', ik=True, slot788=True, per_file=True)}
BELTS = set(range(5002, 5011))          # (the title belts people carry: shown by the game, not by the scene)
XMAGIC = b'\x0f\xf5\x12\xed'
# slot words (u32 index in the 212-byte slot) holding positions in cm: 2011 = WWE '13 / 10
POS_WORDS = {'char': [w + j * 6 + d for j in range(5) for d in range(3) for w in (4,)],
             'rope': [4 + j * 6 + d for j in range(8) for d in range(3)],
             'turnbuckle': [4, 5, 6]}


def scale_slot(s, words):
    s = bytearray(s)
    for w in words:
        v = struct.unpack_from('>f', s, 4 * w)[0]
        if v != 0.0 and math.isfinite(v):
            struct.pack_into('>f', s, 4 * w, v / 10.0)
    return bytes(s)
SEGS = (0, 5, 10, 15, 20)
H_EYE, H_TGT, H_FOV, H_ROPE = '#5edfdf5f', '#70d146a5', '#70d304a4', 'rope'
Y.add_names(['rope'])
CAM_M = np.column_stack([[0, -1, 0], [0, 0, -1], [1, 0, 0]]).astype(float)   # (-e1, -e2, e0)


class ToolMissing(Exception):
    """svrmod.exe not found (bad input: exit 2)"""


def log(*a):
    print(*a, file=sys.stderr)


# ============================================================================ source

def find_svrmod(arg=None):
    cands = [arg] if arg else []
    if os.environ.get('SVR2011_SVRMOD'):  # (the Mod Maker's own, handed to every converter)
        cands.append(os.environ['SVR2011_SVRMOD'])
    if os.environ.get('SVRMOD'):
        cands.append(os.environ['SVRMOD'])
    cands += [os.path.join(HERE, 'svrmod.exe'), os.path.join(HERE, '..', 'out', 'modmaker', 'svrmod.exe')]
    for start in (os.getcwd(), HERE):
        p = os.path.abspath(start)
        for _ in range(8):
            cands += [os.path.join(p, 'Mod Maker Tools', 'svrmod.exe'),
                      os.path.join(p, 'Game Files', 'Mod Maker Tools', 'svrmod.exe'), os.path.join(p, 'svrmod.exe')]
            p = os.path.dirname(p)
    for c in cands:
        if c and os.path.isfile(c):
            return os.path.abspath(c)
    if arg:
        raise ToolMissing('--svrmod not found: %s' % arg)
    raise ToolMissing('svrmod.exe (the Mod Maker\'s pac tool, needed to decode WWE \'13 pacs) was not found: '
                      'put it next to this script or give --svrmod')


XDEC_CACHE_MOST = 1536 << 20   # (bytes: one disc's decoded pacs are 3.5 GB and more, and nothing ever cleared them -
#                                 Main, 29 Dec 2026: the folder lies in the player's TEMP)


def _trim_xdec(cache, keep):
    """the decoded-pac cache held to XDEC_CACHE_MOST: the longest unused files go first, never `keep` (just written)"""
    try:
        files = [(os.path.getmtime(p), os.path.getsize(p), p) for p in
                 (os.path.join(cache, n) for n in os.listdir(cache)) if p.endswith('.epk8') and os.path.isfile(p)]
        # (.epk8 only: another converter's .in / .tmp of a decode still running stays, and nothing else that lies there)
    except OSError:
        return
    total = sum(f[1] for f in files)
    for _, size, p in sorted(files):
        if total <= XDEC_CACHE_MOST:
            break
        if os.path.abspath(p) == os.path.abspath(keep):
            continue
        try:
            os.remove(p)
            total -= size
        except OSError:
            pass


def xdec(raw, svrmod):
    """WWE '13 / 2K14 xcompressed pac -> EPK8 / EPAC bytes (svrmod xdec), cached in the temp folder"""
    if raw[:4] != XMAGIC:
        return raw
    if not svrmod:
        raise ToolMissing('svrmod.exe (the Mod Maker\'s pac tool, needed to decode xcompressed pacs) was not found: '
                          'put it next to this script or give --svrmod')
    key = hashlib.sha1(raw[:1 << 16] + struct.pack('<Q', len(raw)) + raw[-4096:]).hexdigest()[:20]
    cache = os.path.join(tempfile.gettempdir(), 'svr_wwe13_xdec')
    os.makedirs(cache, exist_ok=True)
    out = os.path.join(cache, key + '.epk8')
    if os.path.exists(out) and os.path.getsize(out) > 0x4000:
        try:
            os.utime(out)   # (used now: the trim below takes the longest unused first)
            return open(out, 'rb').read()
        except OSError:
            pass            # (another converter's trim took it this moment: decoded again below)
    inp = os.path.join(cache, '%s.%d.in' % (key, os.getpid()))   # (this run's own: two converters may decode the same pac at once)
    tmp = '%s.%d.tmp' % (out, os.getpid())
    open(inp, 'wb').write(raw)
    flags = 0
    if os.name == 'nt':
        flags = 0x00000040 | 0x08000000          # IDLE_PRIORITY_CLASS | CREATE_NO_WINDOW
    r = subprocess.run([svrmod, 'xdec', inp, tmp], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       creationflags=flags)
    try:
        os.remove(inp)
    except OSError:
        pass
    if r.returncode != 0 or not os.path.exists(tmp):
        raise RuntimeError('svrmod xdec failed: %s' % (r.stderr or r.stdout).decode('latin-1', 'replace').strip()[:300])
    d = open(tmp, 'rb').read()   # (read before it is put in place: no other converter's trim can take it first)
    os.replace(tmp, out)
    _trim_xdec(cache, out)
    if d[:4] not in (b'EPK8', b'EPAC', b'HSPC'):
        raise RuntimeError('svrmod xdec did not give an EPK8 / EPAC / HSPC pac')
    return d


def epk8_entries(d):
    """EPK8 / 2K14 EPAC -> {(group, name): unpacked bytes}; group header {4CC, u16 count field, u16 kind, u32};
    the count field is in words: kind bit 0: 16-byte entries (name[8]), count field / 4; else 12-byte (name[4]),
    count field / 3 (EPK8 too: WWE '13's evtobj_dlc01.pac SOBJ holds 5 props, count field 15 - read as / 4 it gave
    3 and Gangrel's goblet 2723 / 2724 were left out, report 08b661; every 12-byte group of WWE '12-2K14 fits / 3)"""
    out = collections.OrderedDict()
    epac = d[:4] == b'EPAC'
    tsz = struct.unpack_from('<I', d, 4)[0]
    p, end = 0x800, (0x4000 if epac else 0x800 + tsz)
    while p < end and d[p:p + 4].strip(b'\0'):
        typ = d[p:p + 4].decode('latin-1')
        cnt4, kind = struct.unpack_from('<HH', d, p + 4)
        p += 12
        nl = 8 if kind & 1 else 4
        for _ in range(cnt4 // (4 if kind & 1 else 3)):
            nm = d[p:p + nl].decode('latin-1').strip(' \0')
            sec, sz = struct.unpack_from('<II', d, p + nl)
            b = d[0x4000 + sec * 0x800:0x4000 + sec * 0x800 + sz * 0x100]
            out[(typ, nm)] = svrfmt.bpe_decode(b) if b[:4] == b'BPE ' else b
            p += nl + 8
    return out


def epac16_entries(d):
    """2K16 / 2K17 per-entrance EPAC: groups {4CC, u16 count field, u16 kind, u32 0}, 20-byte entries
    {name[4], u32 sector, u32 size / 0x100, u32 size2 / 0x100, u32}: count field / 4"""
    out = {}
    p = 0x800
    while p < 0x4000 and d[p:p + 4].strip(b'\0'):
        typ = d[p:p + 4].decode('latin-1')
        cnt, kind = struct.unpack_from('<HH', d, p + 4)
        p += 12
        for _ in range(cnt // 4):
            nm = d[p:p + 4].decode('latin-1').strip(' \0')
            sec, sz = struct.unpack_from('<II', d, p + 4)
            b = d[0x4000 + sec * 0x800:0x4000 + sec * 0x800 + sz * 0x100]
            out[(typ, nm)] = svrfmt.bpe_decode(b) if b[:4] == b'BPE ' else b
            p += 20
    return out


def shdc_leaves(b):
    """2K17 'SHDC' (PACH's place in HSPC pacs): u32 count at 0x38, table at u32 0x1C of {u32 leaf index,
    u32 offset, u32 size, u32 0} -> [(leaf index, bytes)]"""
    n = struct.unpack_from('<I', b, 0x38)[0]
    t = struct.unpack_from('<I', b, 0x1C)[0]
    out = []
    for i in range(n):
        idx, off, sz, _ = struct.unpack_from('<4I', b, t + 16 * i)
        out.append((idx, b[off:off + sz]))
    return out


def scene_entries(d):
    """2K16 / 2K17 scene pac -> (EVP bytes, track leaves [(index, bytes)]) or None"""
    evp = evz = None
    if d[:4] == b'EPK8':    # (2K16's DLC packages: 00558_dlc20.pac, where the disc has EPAC)
        for (t, n), v in epk8_entries(d).items():
            if t.startswith('EVP'):
                evp = v
            elif t.startswith('EVZ'):
                evz = svrfmt.pach_read(v) if v[:4] == b'PACH' else shdc_leaves(v)
    elif d[:4] == b'EPAC':
        for (t, n), v in epac16_entries(d).items():
            if t.startswith('EVP') or t.startswith('EVE'):
                evp = v
            elif t.startswith('EVZ') or t.startswith('EVL'):
                evz = svrfmt.pach_read(v) if v[:4] == b'PACH' else shdc_leaves(v)
    elif d[:4] == b'HSPC':
        for m in re.finditer(rb'BPE \x00\x01\x00\x00', d):
            b = svrfmt.bpe_decode(d[m.start():])
            if b[:4] == b'0FOP':
                evp = b
            elif b[:4] == b'SHDC':
                evz = shdc_leaves(b)
            elif b[:4] == b'PACH':
                evz = svrfmt.pach_read(b)
    return (evp, list(evz)) if evp and evz is not None else None


def evp_788_to_212(d):
    """2K15+ EVP (788-byte slots) -> 2K14 / 2011 layout (212-byte slots: words 0-50 + 195-196)"""
    n = struct.unpack_from('>I', d, 0x40)[0] & 0xffff
    t = struct.unpack_from('>I', d, 0x48)[0] + 8
    e = dict(num=struct.unpack_from('>H', d, 0x20)[0], name=d[0x22:0x40], f10=S._u32(d, 0x10), f18=S._u32(d, 0x18),
             f44=S._u32(d, 0x44), objs=[], tail=None, game='2011', n_hi=0)
    for i in range(n):
        idx, model, t0, t1, w4, w5, ns, bp = struct.unpack_from('>8I', d, t + 32 * i)
        slots = []
        for k in range(ns >> 16):
            sl = d[bp + 8 + 788 * k:bp + 8 + 788 * (k + 1)]
            slots.append(sl[:51 * 4] + sl[195 * 4:197 * 4])
        e['objs'].append(dict(idx=idx, model=model, t0=t0, t1=t1, w4=w4, w5=w5, nslots=ns >> 16, lo=ns & 0xffff,
                              slots=slots))
    return S.build_evp(e)


def leaves_of(evz):
    """track leaves {object index: motion record} from a PACH (bytes) or a leaf list (2K17 SHDC)"""
    return dict(evz) if isinstance(evz, list) else dict(svrfmt.pach_read(evz))


def read_source(src, svrmod, game='wwe13'):
    """src: object with listdir/read (entrance_port.FolderSource or discfs) -> (evp {n: bytes}, evz {n: bytes});
    svrmod may be None for WWE '12 (plain pacs)"""
    evp, evz = {}, {}
    g_ = GAMES[game]
    pacs = [f for f in src.listdir('pac/evt') if re.match(g_['files'], f)]
    if g_.get('per_file'):
        pacs = [f for f in pacs if 100 <= int(f[:5]) <= 899]
    if not pacs:
        raise FileNotFoundError('no entrance pacs in pac/evt (a %s extract or disc?)' % g_['name'])
    if g_.get('per_file'):
        for f in sorted(pacs):
            r = scene_entries(xdec(src.read('pac/evt/' + f), svrmod))
            if r:
                evp[int(f[:5])] = evp_788_to_212(r[0])
                evz[int(f[:5])] = r[1]
        return evp, evz
    for f in sorted(pacs):
        for d in (src.reads('pac/evt/' + f) if hasattr(src, 'reads') else [src.read('pac/evt/' + f)]):
            for (g, n), b in epk8_entries(xdec(d, svrmod)).items():
                if n.isdigit() and int(n) < 10000:
                    if g.startswith('EVP'):
                        evp[int(n)] = evp_788_to_212(b) if g_.get('slot788') else b
                    elif g.startswith('EVZ'):
                        evz[int(n)] = b
    return evp, evz


def parse_evp13(d):
    d = bytearray(d)
    struct.pack_into('>I', d, 0x40, struct.unpack_from('>I', d, 0x40)[0] & 0xffff)
    struct.pack_into('>I', d, 0x1C, 0)       # (7 WWE '13 tails differ; 2011's standard tail is written)
    return S.parse_evp(bytes(d), '2011')


def evp_name(e):
    return e['name'].split(b'\0')[0].decode('latin-1', 'replace').replace('_', ' ').strip()


def kind(o):
    return TYPES.get((o['t0'], o['t1']), '?')


def blocks(leaf):
    """motion record -> [(x, y, offset)]"""
    if len(leaf) < 0x70:
        return []
    out = []
    for b in Y.parse_header(leaf)['blocks']:
        if leaf[b['offset'] + 9] == 4:          # (mode-4 YANM: boned props in 2K16 / 2K17, not decoded)
            continue
        try:
            out.append((int(b['name'][:4]), int(b['name'][4:]), b['offset']))
        except ValueError:
            pass
    return out


def block_events(leaf, off):
    ysz = struct.unpack_from('>I', leaf, off + 4)[0]
    q = leaf.find(b'YAT2', off + 8 + ysz)
    nxt = [o for _, _, o in blocks(leaf) if o > off]
    if q < 0 or (nxt and q >= min(nxt)):
        return []
    return Y.parse_yat2(leaf, q)['events']


def frames11(m):
    return max(1, (m['frames'] - 1) // 2)


# ============================================================================ 2011 side (stock data)

_stock = {}


def stock_2011(game_pac):
    """{number: (evp dict, evt bank)} of 2011's own entrances, + prop ids of evtobj.pac"""
    if game_pac in _stock:
        return _stock[game_pac]
    ents, props = {}, set()
    if game_pac:
        raw = {}
        for f in sorted(os.listdir(os.path.join(game_pac, 'evt'))):
            if re.match(r'(?i)nyujyo.\.pac$', f):
                for (g, n), b in epk8_entries(open(os.path.join(game_pac, 'evt', f), 'rb').read()).items():
                    if n.isdigit() and int(n) < 10000 and g[:3] in ('EVP', 'EVT'):
                        raw.setdefault(int(n), {})[g[:3]] = b
        for n, r in raw.items():
            if 'EVP' in r and 'EVT' in r:
                try:
                    ents[n] = (S.parse_evp(r['EVP'], '2011'), ymks.read_bank(r['EVT']))
                except Exception:
                    pass
        p = os.path.join(game_pac, 'evt', 'evtobj.pac')
        if os.path.exists(p):
            h, groups, t = svrfmt.epac_read(open(p, 'rb').read())
            for ty, es in groups:
                for nm, b in es:
                    nm = nm.decode('latin-1').strip(' \0')
                    if nm.isdigit():
                        props.add(int(nm))
    _stock[game_pac] = (ents, props)
    return _stock[game_pac]


def prop_donor(stock, model):
    """most common 2011 track (data, frames) of a prop with this model, any entrance / segment"""
    c = collections.Counter()
    keep = {}
    for n, (e, b) in stock.items():
        for i, o in enumerate(e['objs']):
            if kind(o) == 'prop' and o['model'] == model:
                for x in b.entries:
                    if x['id'] == 25000 + i and x['y'] == 0 and x['data']:
                        k = (x['data'], x['frames'])
                        c[k] += 1
                        keep[k] = (n, i)
    if not c:
        return None
    (data, fr), cnt = c.most_common(1)[0]
    return data, fr, keep[(data, fr)], cnt


def global_donor(stock, obj13, prefer=None):
    """(number, object index, entries) of the stock 2011 global object whose slots match obj13's best"""
    sig = [s[:4] + s[8:] for s in obj13['slots']]
    best = None
    for n, (e, b) in sorted(stock.items()):
        for i, o in enumerate(e['objs']):
            if kind(o) != 'global':
                continue
            ss = [s[:4] + s[8:] for s in o['slots']]
            score = sum(1 for a, c in zip(sig, ss) if a == c) + (100 if n == prefer else 0) + (0.5 if n == 101 else 0)
            ents = [x for x in b.entries if x['id'] == 25000 + i and x['data']]
            if ents and (best is None or score > best[0]):
                best = (score, n, i, ents)
    return best


# ---- the global object: an entrance's own lights and effects. In the source each track has a transform (position,
# rotation) and a colour (the second channel's position, 0-1 and over). 2011's record: a u8 hold, 3 f32
# LE position, 3 s16 LE angles, 3 u16 LE colour x 4096. Fitted and checked against the entrances 2K14 and 2011 share:
# position x 100, from y 50 x 10; angles: 2011's zyx = the source's zyx x GLOBAL_AXES; the source's event 87 starts
# a track (no event in 2011), 88 and 256 end it (op 1, 00), 208 is op 137 (as on any object).
GLOBAL_AXES = ((0, 0, 1), (-1, 0, 0), (0, -1, 0))
OWN_GLOBAL_GAMES = {'wwe2k14', 'wwe13', 'wwe12'}  # (the others keep a stock donor until they are played; WWE '13 played
# 14 Nov, Gangrel 53: his own red, dark lights where the donor's left the arena lit - report 08b661. WWE '12, 19 Nov
# (suggestion 2beeff): on the 183 entrances it shares with 2011, positions within 1 cm (90th percentile) on 141, colours
# 1.000 x 2011's at the median - the rest re-timed or re-authored keys, not a scale)


def _key_at(keys, t):
    """linear between (time, values) keys"""
    if t <= keys[0][0]:
        return keys[0][1]
    for (a, va), (b, vb) in zip(keys, keys[1:]):
        if t <= b:
            f = (t - a) / (b - a) if b > a else 0.0
            return tuple(x + (y - x) * f for x, y in zip(va, vb))
    return keys[-1][1]


def _euler_zyx(v):
    """(x, y, z) radians -> matrix Rz Ry Rx"""
    cx, sx, cy, sy, cz, sz = math.cos(v[0]), math.sin(v[0]), math.cos(v[1]), math.sin(v[1]), math.cos(v[2]), math.sin(v[2])
    return ((cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx),
            (sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx),
            (-sy, cy * sx, cy * cx))


def global_pose(pos, rot, colour, y):
    """the 24 bytes of a 2011 global record after its skip byte"""
    M = _euler_zyx(rot)
    R = [[sum(M[i][k] * GLOBAL_AXES[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    b = math.asin(max(-1.0, min(1.0, -R[2][0])))
    x, z = math.atan2(R[2][1], R[2][2]), math.atan2(R[1][0], R[0][0])
    ang = [((int(round(v * 32768 / math.pi)) + 32768) & 0xffff) - 32768 for v in (x, b, z)]
    scale = 10.0 if y >= 50 else 100.0
    col = [max(0, min(0xffff, int(c * 4096 + 0.5))) for c in colour]
    return struct.pack('<3f3h3H', *[float(q) * scale for q in pos], *ang, *col)


def global_track(leaf, off, y):
    """a global object's source block -> (2011 stream bytes, frames) or None if it isn't a transform + colour"""
    m = Y.decode(leaf, y=off, sample=False)
    tr = list(m['tracks'].values())
    if len(tr) < 2 or 'pos' not in tr[0]['parts'] or 'pos' not in tr[1]['parts']:
        return None
    nf = (m['frames'] - 1) // 2 + 1
    pos, colour = tr[0]['parts']['pos'], tr[1]['parts']['pos']
    rot = tr[0]['parts'].get('rot8') or [(0, (0.0, 0.0, 0.0))]
    events = collections.defaultdict(list)
    for e in block_events(leaf, off):
        f = min(e['frame'] // 2, nf - 1)
        for c in e['commands']:
            if c['id'] in (88, 256):
                events[f].append(bytes([1, 0]))
            elif c['id'] == 208:
                events[f].append(bytes([137]) + bytes.fromhex(c['data'])[:4])
    moves = any(len(k) > 1 and any(v != k[0][1] for _, v in k[1:]) for k in (pos, rot, colour))
    keys = list(range(nf)) if moves else sorted(set(range(0, nf, 0x5f)) | {nf - 1} | set(events))
    # a record's first byte: it holds for that many frames, then that many skipped frames (a skip is up to 0x5f)
    items, prev = [], -1
    for f in keys:
        hold = f - prev - 1
        t = f * 2
        pose = bytes([hold]) + global_pose(_key_at(pos, t), _key_at(rot, t), _key_at(colour, t), y)
        r = ymks.join_record(b''.join(events.get(f, [])), pose)
        items.append(('rec', r, len(r) > 0x9f))
        if hold:
            items.append(('skip', hold))
        prev = f
    return ymks.build_stream(ymks.Stream(items)), nf


def own_global(leaf, index):
    """an entrance's own global tracks as bank entries, [] if they can't be read"""
    out = []
    try:
        for x, y, off in blocks(leaf):
            t = global_track(leaf, off, y)
            if t is None:
                return []
            out.append(dict(y=y, x=x, id=25000 + index, frames=t[1], rt=S.RT_2011, data=t[0], share=False, tail_off=None))
    except (ValueError, KeyError, IndexError, struct.error, ZeroDivisionError):
        return []
    return out


# ============================================================================ events

def _vals(d, n):
    """YAT2 command data -> n values (u32 LE each when there is room, else bytes)"""
    if len(d) >= 4 * n:
        return list(struct.unpack_from('<%dI' % n, d, 0))
    return list(d[:n]) + [0] * max(0, n - len(d))


def never_shown(evp13, evz13):
    """a one-take entrance (the entrant's body only in scene 0) whose script hides the entrant and never shows them again.
    Hidden (149, 2011's op 80) lasts until shown (148, op 81) or the next scene: 111 of 2011's own 220 entrances hide the
    entrant at the start and leave it to scene 1 to show them. The one-takes of 2K15 to 2K17 show them inside scene 0"""
    e = evp13 if isinstance(evp13, dict) else parse_evp13(evp13)
    leaves = evz13 if isinstance(evz13, dict) else leaves_of(evz13)
    ent = next((i for i, o in enumerate(e['objs']) if kind(o) == 'char'), None)
    if ent not in leaves:
        return False
    body = [(x, off) for x, y, off in blocks(leaves[ent]) if y == 0]
    if {x for x, _ in body} != {0}:
        return False
    seen = [(ev['frame'], c['id']) for _, off in body for ev in block_events(leaves[ent], off) for c in ev['commands']
            if c['id'] in (148, 149)]
    hidden = [f for f, i in seen if i == 149]
    return bool(hidden) and not any(i == 148 and f >= min(hidden) for f, i in seen)


def map_event(cid, typ, d, okind, frame0, scene=False):
    """-> list of 2011 event byte strings (None = unmapped)"""
    v = _vals(d, 1)[0] if d else 0
    if cid == 254:                                     # end marker
        return []
    if okind in ('char', 'camera', 'prop', 'rope', 'turnbuckle'):
        if cid == 1 and v <= 3:
            return [bytes([100 + v])]
        if cid == 3 and v <= 3:
            return [bytes([96 + v])]
        if cid == 4:
            return [bytes([193]) + d[:2]]
        if cid == 6:
            a, b, c = _vals(d, 3)
            return [bytes([63, a & 0xff, b & 0xff, c & 0xff, (c >> 8) & 0xff])]
        if cid == 8:                               # (a, b, c) -> 2b a (b-50)*2 c 0: 50 -> 0, 100 -> 100
            a, b, c = _vals(d, 3)
            return [bytes([43, a & 0xff, max(0, min(255, (b - 50) * 2)), c & 0xff, 0])]
        if cid == 13:
            return [bytes([62, v & 0xff])]
        if cid == 148:
            return [bytes([81, v & 0xff])]
        if cid == 149:
            return [bytes([80, v & 0xff])]
        if cid == 212:
            return [bytes([162, v & 0xff])]
        if cid == 208:
            return [bytes([137]) + d[:4]]
        if cid == 215:
            return [bytes([171]) + d[:3]]
        if cid == 225:
            return [bytes([108]) + d[:3]]
        if cid == 289:
            return [bytes([44]) + d[:9]]
        if cid == 290:
            return [bytes([45]) + d[:2]]
        if cid in (51, 52) and okind == 'char':
            return []                              # (the parts: layer_commands, op 64)
    if okind == 'camera':
        if cid == 196:
            return [bytes([128, v & 0xff])]
        if cid == 200:
            a, b = _vals(d, 2)
            return [bytes([58, a & 0xff, b & 0xff])]
        if cid == 205:
            return [bytes([174, v & 0xff])]
        if cid == 192:
            a, b = _vals(d, 2)
            return [bytes([113, a & 0xff])] if b == 0 else [bytes([116, a & 0xff, b & 0xff])]
        if cid == 194:
            a, b = _vals(d, 2)
            return [bytes([130, a & 0xff])] if b == 0 else [bytes([131, a & 0xff, b & 0xff])]
        if cid == 209:
            return [bytes([163, v & 0xff])]
        if cid == 203:
            return [bytes([71, v & 0xff])]
        if cid == 204:
            a, b = _vals(d, 2)
            return [bytes([127, a & 0xff, b & 0xff])]
        if cid == 201:
            return [bytes([165, v & 0xff])]
        if cid == 202:
            return [bytes([164, v & 0xff])]
    if okind == 'prop':
        if cid == 165:
            return [bytes([182])]
        if cid == 179:
            return [bytes([180, v & 0xff])]
        # (a prop held by a character: the hand 166 / 167 and the holder 180 v - checked on the shared entrances,
        # the belts of 800-824: 167 + 180 4 -> bc 72 04, 166 -> bb; 164 -> b7 (7 of 7). Unmapped before, a prop
        # only the source has kept no track and never reached the hand: Gangrel's goblet, report 08b661)
        if cid == 164:
            return [bytes([183])]
        if cid == 166:
            return [bytes([187])]
        if cid == 167:
            return [bytes([188])]
        if cid == 180 and typ == 1:
            return [bytes([114, v & 0xff])]
        if (cid, typ) in ((161, 1), (220, 2)) and not scene:   # (on the body part v - 41 of 41 in the shared entrances)
            return [bytes([184, v & 0xff])]
        if cid == 256:
            return [bytes([1, 0])]
    if okind in ('rope', 'turnbuckle'):
        if cid == 114:
            return [bytes([160])]
        if cid == 115:
            return [bytes([161])]
    return None


# Story Designer scenes only (cutscene_port.py): what 2011 has at the same frame of the same track, from the 198 scenes
# WWE '13 and 2011 both ship (15 Dec 2026: 94-100 % of each; the entrances' converter keeps dropping them)
SCENE_EVENTS = {('char', 180, 1): (114, 1), ('char', 217, 1): (120, 1), ('char', 218, 1): (121, 1), ('char', 219, 1): (148, 1),
                ('camera', 193, 3): (129, 2), ('camera', 195, 3): (132, 2), ('camera', 210, 0): (169, 0),
                ('prop', 220, 2): (188, 0), ('prop', 161, 1): (188, 0)}


def scene_event(cid, typ, d, okind):
    """-> [2011 event bytes] or None"""
    if (okind, cid, typ) not in SCENE_EVENTS:
        return None
    op, n = SCENE_EVENTS[okind, cid, typ]
    if okind == 'prop' and cid == 161 and d[:1] == b'\x86':     # (the left hand's grip bone: 5 of 5)
        op = 187
    b = bytes([op]) + bytes(d[:n])
    return [b + bytes(max(0, S.T11[op] - len(b)))]


def layer_state():
    """the five parts of a person before the first command (2011's op 64 as it stands in most of its own tracks)"""
    return [5, 0, 0, 0, 0]


def layer_commands(cmds, state):
    """commands 51 (on) and 52 (off) of one frame -> state changed; True if one of them named a part.
    Each names its part by a number: 90nn part 0, 91nn part 1 ... 94nn part 4. Part 0 on = nn, off = 5; the others on = nn,
    off = 0. A frame may name some parts only: the others stay as they were (30 Dec 2026: 1934 of the 1990 op 64 of the 198
    scenes both games have; the count of the commands in byte 1, as before, was right in 1638). Part 0 in 2011: 1 = the
    hips at the height of the motion, 5 = scaled to the person's size, so a wrong 1 lets small people float"""
    hit = False
    for c in cmds:
        if c['id'] not in (51, 52):
            continue
        d = bytes.fromhex(c['data'])
        n = int.from_bytes(d[1:3] if c['id'] == 51 else d[:2], 'little')
        if not 9000 <= n < 9500:                       # (a motion of its own for the part: 2011's op 64 can't say it)
            continue
        k = n // 100 - 90
        on = n % 100
        if on not in (1, 2, 3, 6):                     # (9, 5: 2K15 to 2K17, in none of 2011's files; meaning not known)
            on = 1 if k else 5
        state[k] = on if c['id'] == 51 else (0 if k else 5)
        hit = True
    return hit


def convert_events(evs, okind, nframes, rep, layers=None):
    """YAT2 events -> {2011 frame: [event bytes]}; layers = layer_state() of the person, kept from track to track"""
    layers = layer_state() if layers is None else layers
    out = collections.defaultdict(list)
    for e in evs:
        f = min(e['frame'] // 2, nframes - 1)
        done40 = not (okind == 'char' and layer_commands(e['commands'], layers))
        for c in e['commands']:
            d = bytes.fromhex(c['data'])
            if c['id'] in (51, 52) and not done40:
                out[f].append(bytes([64] + layers))
                done40 = True
                continue
            r = map_event(c['id'], c['type'], d, okind, e['frame'] == 0, bool(rep.get('scene')))
            if r is None and rep.get('scene'):
                r = scene_event(c['id'], c['type'], d, okind)
            if r is None:
                rep['dropped_events'][(okind, c['id'], c['type'])] += 1
                continue
            for b in r:
                if len(b) != S.T11[b[0]]:
                    rep['dropped_events'][(okind, c['id'], c['type'], 'size')] += 1
                    continue
                out[f].append(b)
    for f in list(out):                             # an event block holds at most 127 bytes
        tot, keep = 0, []
        for b in out[f]:
            if tot + len(b) <= 0x7f:
                keep.append(b)
                tot += len(b)
        out[f] = keep
    return out


# ============================================================================ tracks

def camera_track(m, nframes, events):
    # (tracks by role: 2K16 / 2K17's second camera block names them with another last hash digit -
    # '#5edfdf5c' / '#70d304a7' - and has no target track: the eye's own rotation is used)
    role = {}
    for n in m['tracks']:
        for h in (H_EYE, H_TGT, H_FOV):
            if n == h:
                role[h] = n
            elif n[:-1] == h[:-1]:
                role.setdefault(h, n)
    recs = []
    for f in range(nframes):
        t = min(2 * f, m['frames'] - 1)
        ev = {h: Y.sample_track(m['tracks'][n], t) for h, n in role.items()}
        eye = np.array(ev[H_EYE]['pos'] if ev.get(H_EYE) and ev[H_EYE]['pos'] else (0, 0, 0), float)
        R13 = WR.qmat(ev[H_EYE]['rot']) if ev.get(H_EYE) and ev[H_EYE]['rot'] else None
        if R13 is None:                            # (no rotation track: look at the target, no roll)
            tg = np.array(ev[H_TGT]['pos'], float) if ev.get(H_TGT) and ev[H_TGT]['pos'] else eye + (0, 0, 1)
            fwd = tg - eye
            fwd /= (np.linalg.norm(fwd) or 1.0)
            up = np.array([0, -1.0, 0])
            xr = -fwd
            yr = np.cross(up, xr); yr /= (np.linalg.norm(yr) or 1.0)
            zr = np.cross(xr, yr)
            R11 = np.column_stack([xr, yr, zr])
        else:
            R11 = R13 @ CAM_M
        fov = ev[H_FOV]['pos'][0] if ev.get(H_FOV) and ev[H_FOV]['pos'] else 0.7217
        rot = WR.euler_zyx(R11)
        pose = ymks.encode_camera(dict(mode=1, count=0, raw=(tuple(float(v) * 10.0 for v in eye), rot, float(fov))))
        recs.append((f, ymks.join_record(b''.join(events.get(f, [])), pose)))
    return ymks.build_stream(ymks.make_stream(recs, nframes))


def rope_track(m, nframes, events):
    tr = m['tracks'].get(H_ROPE)
    recs, last = [], None
    for f in range(nframes):
        v = (0, 0)
        if tr is not None:
            s = Y.sample_track(tr, min(2 * f, m['frames'] - 1))
            if s['pos']:
                v = (WR.s16(10 * s['pos'][1]), WR.s16(10 * s['pos'][2]))
        pose = b''
        if v != last:
            pose = bytes([0]) + struct.pack('<2h', *v)
            last = v
        ev = b''.join(events.get(f, []))
        if pose or ev:
            recs.append((f, ymks.join_record(ev, pose)))
    return ymks.build_stream(ymks.make_stream(recs, nframes))


def events_track(nframes, events):
    recs = [(f, ymks.join_record(b''.join(ev), b'')) for f, ev in sorted(events.items()) if ev]
    return ymks.build_stream(ymks.make_stream(recs, nframes))


# ---- a prop with no 2011 track (a model only the source has - WWE '13's Gangrel goblet 2724, report 08b661): its own
# pose, from the source's root channel, as 2011's 0x75 prop records [count 0][3h root][24-bit node mask][3h node 0].
# Held (in a hand: the source's events 164 / 166 / 167 - map_event - with the slot's parent): fitted on the belt
# 3009 the shared entrances 800-824 hold (20 of 20 keys exact): root = 10 x (x, z, -y) of the source's, node 0 = angles (a, b, c) with Rz(c) Ry(b) Rx(a) = M R13, M the
# same (x, y, z) -> (x, z, -y). Not in a hand: as the vehicles' (root x 10, angles by _yxz).
PROP_ROOT = '#0c5879e5'
_M_HELD = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]], dtype=float)


def _qmat(q):
    x, y, z, w = q
    n = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    x, y, z, w = x / n, y / n, z / n, w / n
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def _held_angles(q):
    """source rotation -> (a, b, c): Rz(c) Ry(b) Rx(a) = M R13"""
    R = _M_HELD @ _qmat(q)
    b = math.asin(max(-1.0, min(1.0, -R[2, 0])))
    a = math.atan2(R[2, 1], R[2, 2])
    c = math.atan2(R[1, 0], R[0, 0])
    return a, b, c


def prop_pose_track(m, nf, events, held):
    """the source prop's root channel -> 2011 prop track data (a record where the pose changes), or None"""
    tr = m['tracks'].get(PROP_ROOT)
    if tr is None:
        return None
    last, recs, prev = m['frames'] - 1, [], None
    for f in range(nf):
        r = Y.sample_track(tr, min(2 * f, last))
        p = r['pos'] if r['pos'] is not None else (0.0, 0.0, 0.0)
        q = r['rot'] if r['rot'] is not None else (0.0, 0.0, 0.0, 1.0)
        if held:
            root = (10 * p[0], 10 * p[2], -10 * p[1])
            ang = _held_angles(q)
        else:
            root = tuple(10 * v for v in p)
            ang = _yxz(q)
        root = tuple(max(-32768, min(32767, int(round(float(v))))) for v in root)
        pose = bytes([0x75, 0]) + struct.pack('<3h', *root) + bytes([1, 0, 0]) + struct.pack('<3h', *(_s16a(v) for v in ang))
        if pose == prev:
            pose = b''
        else:
            prev = pose
        ev = b''.join(events.get(f, []))
        if pose or ev:
            recs.append((f, ymks.join_record(ev, pose)))
    return ymks.build_stream(ymks.make_stream(recs, nf))


# Story Designer scenes: the frame of a prop by the source's last attach event, measured on the 139 scenes WWE '13 and
# 2011 both ship (29 Dec 2026; the others of each kind are takes of 2011's own):
#   167 right hand  (x, z, -y)    170 of 197 segments     220 (2011's 188 here)  the right hand's, 642 of 702 keys
#   166 left hand   (x, -z, y)     98 of 105              164 (183), 179, none    as it is, 34 of 34 / 2193 of 2680 keys
#   161 the grip bone of a hand, 0x95 right and 0x86 left: 2011's hand is 45 degrees and 11 cm from it (18 of 18)
_G = math.sqrt(0.5)
SCENE_FRAMES = {'plain': (np.eye(3), (0, 0, 0)), 'right': (_M_HELD, (0, 0, 0)),
                'left': (np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], dtype=float), (0, 0, 0)),
                'grip right': (np.array([[_G, 0, -_G], [-_G, 0, -_G], [0, 1, 0]]), (112, 13, -11)),
                'grip left': (np.array([[_G, 0, -_G], [_G, 0, _G], [0, -1, 0]]), (112, -13, -11))}
SCENE_ATTACH = {164: 'plain', 165: 'plain', 179: 'plain', 166: 'left', 167: 'right', 220: 'right'}


def scene_attaches(events):
    """a segment's attach events [(2011 frame, SCENE_FRAMES key)], in order"""
    out = []
    for e in events:
        for c in e['commands']:
            on = SCENE_ATTACH.get(c['id'])
            if c['id'] == 161:
                on = 'grip left' if c['data'][:2] == '86' else 'grip right'
            if on:
                out.append((e['frame'] // 2, on))
    return out


def scene_prop_track(m, nf, events, marks, before, held):
    """a scene's prop: prop_pose_track's, but where the prop is not in the one frame that has for the whole segment"""
    ons = []
    for f in range(nf):
        on = before or 'plain'
        for at, o in marks:
            if at <= f:
                on = o
        ons.append(on)
    if set(ons) == {'right' if held else 'plain'}:
        return prop_pose_track(m, nf, events, held)
    tr = m['tracks'].get(PROP_ROOT)
    if tr is None:
        return None
    last, recs, prev = m['frames'] - 1, [], None
    for f, on in enumerate(ons):
        M, at = SCENE_FRAMES[on]
        r = Y.sample_track(tr, min(2 * f, last))
        pos = M @ (10 * np.array(r['pos'] if r['pos'] is not None else (0.0, 0.0, 0.0), dtype=float)) + at
        root = tuple(max(-32768, min(32767, int(round(float(v))))) for v in pos)
        pose = bytes([0x75, 0]) + struct.pack('<3h', *root) + bytes([1, 0, 0]) + \
            PM._angles(M @ _qmat(r['rot'] if r['rot'] is not None else (0.0, 0.0, 0.0, 1.0)))
        ev = b''.join(events.get(f, []))
        if pose != prev or ev:
            recs.append((f, ymks.join_record(ev, pose if pose != prev else b'')))
        prev = pose
    return ymks.build_stream(ymks.make_stream(recs, nf))


def is_static(m):
    for tr in m['tracks'].values():
        for k, v in tr['parts'].items():
            if isinstance(v, list) and len(v) > 1 and any(val != v[0][1] for t, val in v[1:]):
                return False
    return True



# (props that keep 2011's own track: the belts round a waist - the game places a champion's -, and the vehicles whose
# joints are not numbered by name: 2540 parked - moving it has vehicle_track -, 2253)
KEEP_DONOR = BELTS | {2540, 2253}


# ---- vehicles: a prop that drives itself (2011's own: 518 / 519 Chuck Palumbo's bike 2540, the jeep, the limos).
# 2011 moves one as a prop with no parent (slot +208 = 9999) on a world track of prop poses: 0x75 [count][3h root]
# [24-bit node mask][3h x/y/z per node]; root = cm x 10 (model units / 0.01, the characters' root); node angles
# s16 (ymks.ANG). The rider is a character on a track of his own, in step. WWE '12-2K15 keep the same bike (2540)
# with its own nodes: their roles below (by behaviour on 2K14 210 / 409: the root channel carries the position and
# the whole bike's turn, two channels spin about x - the wheels -, one turns about y - the steering), 2011's from
# its 518 track: node 0 the body's turn (y heading, small x / z), 1 and 4 the steering (always equal), 2 and 3 the
# wheels (x), 5 and 6 never move. Without a node map a vehicle keeps 2011's parked donor pose (as before).
VEHICLE_NODES = {
    2540: dict(root='#0c5879e5', body=0, wheels={'#fdd95b24': 2, '#fdd95b25': 3}, steer=('#fdd95b27', (1, 4)),
               nodes=7, lights_on=('6c010005', '6c010106', '6c013204'), lights_off=('6c0132ff', '6c0101ff', '6c0100ff')),
}


def _yxz(q):
    """quaternion (x, y, z, w) -> (x, y, z) radians, heading first (Y, then X, then Z)"""
    x, y, z, w = q
    R = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                  [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                  [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
    ry = math.atan2(R[0, 2], R[2, 2])
    rx = math.asin(max(-1.0, min(1.0, -R[1, 2])))
    rz = math.atan2(R[1, 0], R[1, 1])
    return rx, ry, rz


def _s16a(rad):
    v = int(round(rad / ymks.ANG)) & 0xFFFF
    return v - 65536 if v >= 32768 else v


# 2011's bike root y with its wheels on the floor (2K14 210: 1217). 2011's stage and ramp are floor level; 2K14 409
# rides a stage 18 units up and down a ramp: per frame the vehicle and its rider move by what puts the vehicle back
# on the floor (vehicle_ground; under GROUND_MIN raw units they stay). The cameras stay: 409 is 210 shot for another
# arena, and its camera keys are sometimes 210's own, sometimes 12 or 18 units up - no one shift fits them.
VEHICLE_FLOOR, GROUND_MIN = 1217, 100


# 2K14's slope stage (its "... Slope" entrances: 409, 421, 739 - 2011's stage is floor level): 1807 raw units up
# from z 23706 back, a ramp down to the floor at z 8723 (measured on 409's bike). A raised entrance (its entrant's
# stage roots that far above his ringside ones) has its characters moved down by slope_shift of their own z.
SLOPE_TOP_Z, SLOPE_FOOT_Z, SLOPE_HEIGHT = 23706.0, 8723.0, 1807.0


def slope_shift(z):
    """raw y down for a root at raw z on 2K14's slope stage"""
    if z >= SLOPE_TOP_Z:
        return SLOPE_HEIGHT
    if z <= SLOPE_FOOT_Z:
        return 0.0
    return SLOPE_HEIGHT * (z - SLOPE_FOOT_Z) / (SLOPE_TOP_Z - SLOPE_FOOT_Z)


def raised_stage(leaf, RT):
    """the entrant stands on a raised source stage: his stage roots (segment 5) about SLOPE_HEIGHT above his ringside
    ones (segment 15)"""
    med = {}
    for x, y, off in blocks(leaf):
        if y == 0 and x in (5, 15):
            m = Y.decode(leaf, y=off, sample=False)
            med[x] = float(np.median([k[0][1] for k in RT.keys(m, frames11(m))]))
    return 5 in med and 15 in med and med[15] - med[5] > SLOPE_HEIGHT * 0.6


def vehicle_ground(m, nf, model):
    """[raw y shift per 2011 frame] that keeps a vehicle's wheels on 2011's floor, or None (no shift needed)"""
    vm = VEHICLE_NODES.get(model)
    if not vm or vm['root'] not in m['tracks']:
        return None
    out = []
    for f in range(nf):
        r = Y.sample_track(m['tracks'][vm['root']], min(2 * f, m['frames'] - 1))
        d = VEHICLE_FLOOR - float(r['pos'][1]) * 10 if r['pos'] is not None else 0.0
        out.append(d if abs(d) >= GROUND_MIN else 0.0)
    return out if any(out) else None


def vehicle_track(m, nf, model, park_off=False, ground=None):
    """a vehicle's own motion (VEHICLE_NODES) -> 2011 prop track data, or None (no map / no root channel).
    park_off: the lights go off where the vehicle stops for good in this segment (2011's 518 does so as it parks).
    ground: vehicle_ground's shifts."""
    vm = VEHICLE_NODES.get(model)
    if not vm or vm['root'] not in m['tracks']:
        return None
    last = m['frames'] - 1
    tr = m['tracks']
    recs = []
    roots = []
    for f in range(nf):
        sf = min(2 * f, last)
        r = Y.sample_track(tr[vm['root']], sf)
        pos = r['pos'] if r['pos'] is not None else (0.0, 0.0, 0.0)
        dy = ground[f] if ground else 0.0
        root = tuple(max(-32768, min(32767, int(round(float(v) * 10 + (dy if a == 1 else 0))))) for a, v in enumerate(pos))
        roots.append(root)
        nodes = {k: (0, 0, 0) for k in range(vm['nodes'])}
        if r['rot'] is not None:
            rx, ry, rz = _yxz(r['rot'])
            if dy:                       # (moved onto 2011's level ramp: the source ramp's pitch left out)
                rx = 0.0
            nodes[vm['body']] = (_s16a(rx), _s16a(ry), _s16a(rz))
        for name, k in vm['wheels'].items():
            if name in tr:
                w = Y.sample_track(tr[name], sf)['rot']
                if w is not None:
                    nodes[k] = (_s16a(2 * math.atan2(w[0], w[3])), 0, 0)   # (a turn about x only: any angle)
        sname, sks = vm['steer']
        if sname in tr:
            st = Y.sample_track(tr[sname], sf)['rot']
            if st is not None:
                for k in sks:
                    nodes[k] = (0, _s16a(2 * math.atan2(st[1], st[3])), 0)
        mask = sum(1 << k for k in nodes)
        pose = bytes([0x75, 0]) + struct.pack('<3h', *root) + bytes([mask & 0xff, mask >> 8 & 0xff, mask >> 16 & 0xff])
        for k in sorted(nodes):
            pose += struct.pack('<3h', *nodes[k])
        recs.append([f, b'', pose])
    moving = [i for i in range(1, nf) if roots[i] != roots[i - 1]]
    if moving:   # (lights on while it drives - 518's parked segment has none)
        recs[0][1] += b''.join(bytes.fromhex(h) for h in vm['lights_on'])
        if park_off and moving[-1] < nf - 1:
            recs[moving[-1] + 1][1] += b''.join(bytes.fromhex(h) for h in vm['lights_off'])
    return ymks.build_stream(ymks.make_stream([(f, ymks.join_record(ev, pose, False)) for f, ev, pose in recs], nf))

# ============================================================================ convert

def convert(evp13, evz13, number, game_pac=None, name=None, bind='rest', progress=None, game='wwe13', scene=None,
            face_lib=None):
    """-> (evp bytes, evt bytes, report dict). scene: a Story Designer scene, not an entrance (cutscene_port.py) - the
    2011 banks [(number, bank)] its people's faces come from: every person's fingers, the props' own poses, no music
    tail, no entrance lights (2011's own scenes have neither). face_lib: w13_face.library of the source (WWE '13 / 2K14's
    own faces; without it 2011's stand in)"""
    stock, props11 = stock_2011(game_pac)
    rep = dict(notes=[], warnings=[], dropped=[], dropped_events=collections.Counter())
    if scene is not None:
        rep['scene'] = scene
    e, src_num, nm = convert_evp(evp13, number, stock, props11, name, rep)
    if scene is not None:
        e['f18'], e['tail'] = 0, None
    return convert_tracks(e, evz13, src_num, nm, stock, rep, bind, progress, ik=GAMES[game]['ik'], own_lights=game in OWN_GLOBAL_GAMES,
                          game_pac=game_pac, face_lib=face_lib, game=game)


def convert_evp(evp13, number, stock, props11, name, rep):
    """-> (2011 EVP dict, WWE '13 number, name)"""
    e = parse_evp13(evp13)
    src_num = e['num']
    nm = name if name else evp_name(e)
    nb = nm.encode('latin-1', 'replace')[:29]
    e['name'] = nb + bytes(30 - len(nb))
    e['num'] = number
    e['f44'] = 0
    e['f18'] = 0x10000
    e['tail'] = dict(num=number, recs=[(1, 0, 100, [(2, 0, 999), (1, 0, 0), (1, 0, 0)]),
                                       (8, 0, 100, [(3, 0, 999), (3, 0, 0), (3, 0, 0)])])
    e['game'] = '2011'
    chars11 = set()
    for ee, b in stock.values():
        chars11 |= {o['model'] for o in ee['objs'] if kind(o) == 'char'}
    for i, o in enumerate(e['objs']):
        k = kind(o)
        if k in POS_WORDS:
            o['slots'] = [scale_slot(s, POS_WORDS[k]) for s in o['slots']]
        if k == 'char':
            if i == 0:
                o['model'] = S.PREVIEW_CHAR_11
            elif o['model'] in GENERIC13:
                # Yuke's: extras 1..6 next to a preview entrant use the preview body (about 3:1)
                o['model'] = S.PREVIEW_CHAR_11 if 1 <= i <= 6 else S.GENERIC_CHAR_11
            elif stock and o['model'] not in chars11:
                rep['warnings'].append('object %d: character model %d is not in 2011: generic body 13902' % (i, o['model']))
                o['model'] = S.GENERIC_CHAR_11
        elif k == 'prop':
            if o['model'] in S.PROP_MAP:
                rep['notes'].append('object %d: prop %d -> %d' % (i, o['model'], S.PROP_MAP[o['model']]))
                o['model'] = S.PROP_MAP[o['model']]
            if props11 and o['model'] and o['model'] not in props11:   # (model 0: an empty prop object, not a prop)
                rep['warnings'].append('object %d: prop %d is not in 2011\'s evtobj.pac (it will not show)' % (i, o['model']))
        elif k == '?':
            rep['warnings'].append('object %d: unknown object type %08x/%08x kept' % (i, o['t0'], o['t1']))
    return e, src_num, nm


# Characters without a track (the extras 1-6 and the referee, object 8) stand where their slots put them: 2011's
# own entrances give the referee (21, -12, -10.5) in the ring segment - y -12 is the mat. 2K16 / 2K17 leave those
# slots at 0 (their game places them), so the referee stood in the ring at floor height, sunk to his waist
# (user report 22 Oct, 2K17 Finn Balor): such slots take 2011's layout for that object (stock entrance 560).
EXTRAS_DONOR = 560


def place_extras(e, tracked, stock, rep):
    don = stock.get(EXTRAS_DONOR) if stock else None
    dobjs = don[0]['objs'] if don else []
    placed, hidden = [], []
    for i, o in enumerate(e['objs']):
        if i == 0 or i in tracked or kind(o) != 'char':
            continue
        slots, changed = list(o['slots']), False
        if i < len(dobjs) and kind(dobjs[i]) == 'char':
            for j, s in enumerate(slots):
                if j >= len(dobjs[i]['slots']) or any(struct.unpack_from('>6f', s, 12)):
                    continue
                ds = dobjs[i]['slots'][j]
                slots[j] = s[:12] + ds[12:36] + s[36:]
                changed = changed or any(struct.unpack_from('>6f', ds, 12))
            if changed:
                placed.append(i)
        # (and drawn only where 2011's own are: never - their slots are off there. 2K17 105's object 8 had its
        # segment slots on: with no motion it stood in the ring in the bind pose, the entrant's model on it -
        # the T-posed AJ Styles of the arena intro, user report 22 Oct)
        if any(s[2] for s in slots):
            slots = [s[:2] + b'\0' + s[3:] for s in slots]
            changed = True
            hidden.append(i)
        if changed:
            o['slots'] = slots
    if placed:
        rep['notes'].append('objects %s (extras / referee, no track, no place): 2011\'s places (entrance %d)'
                            % (', '.join(map(str, placed)), EXTRAS_DONOR))
    if hidden:
        rep['notes'].append('objects %s (characters without a track): not drawn, as 2011\'s own (a bind pose)'
                            % ', '.join(map(str, hidden)))


def convert_tracks(e, evz13, src_num, nm, stock, rep, bind='rest', progress=None, ik=True, own_lights=False,
                   game_pac=None, face_lib=None, game='wwe13'):
    leaves = leaves_of(evz13)
    RT = WR.Retarget(bind, ik=ik)
    FT = FR.Retarget()
    called = {}                                     # (a scene's faces by number: {(object, segment): its events})
    ents = []
    todo = [(i, leaves[i]) for i in sorted(leaves) if i < len(e['objs']) and blocks(leaves[i])]
    ent = next((i for i, o in enumerate(e['objs']) if kind(o) == 'char'), None)
    scene = rep.get('scene')
    if scene is None and src_num < 800 and never_shown(e, leaves):
        rep['warnings'].append('one-take entrance: its script hides the entrant and never shows them again')
    nwork = sum(len(blocks(l)) for _, l in todo) or 1
    done = 0
    # a vehicle off 2011's floor (a raised source stage): per segment, its shifts for the vehicle, rider and cameras
    ground = {}
    for i, leaf in todo:
        o = e['objs'][i]
        if kind(o) == 'prop' and o['model'] in VEHICLE_NODES and \
                all(struct.unpack_from('>H', sl, 208)[0] == 9999 for sl in o['slots']):
            for x, y, off in blocks(leaf):
                if y == 0 and x not in ground:
                    m = Y.decode(leaf, y=off, sample=False)
                    g = vehicle_ground(m, frames11(m), o['model'])
                    if g:
                        ground[x] = g
                        rep['notes'].append('segment %d: the vehicle rides up to %.1f units off the floor (a raised '
                                            'stage): it and its rider moved onto 2011\'s floor (cameras as they are)' % (x, max(map(abs, g)) / 100))
    # no vehicle to go by: a raised source stage from the entrant's own heights (2K14's slope entrances)
    slope = scene is None and not ground and ent in leaves and raised_stage(leaves[ent], RT)
    if slope:
        rep['notes'].append('raised source stage (its entrant %.1f units up on the stage): the characters moved onto '
                            '2011\'s floor-level stage and ramp by where they stand (cameras as they are)' % (SLOPE_HEIGHT / 100))
    for i, leaf in todo:
        o = e['objs'][i]
        k = kind(o)
        if k == 'global':
            continue
        # (2K15 - 2K17: a person's face is a record of its own beside the body's, y1, on the same bones as WWE '12's)
        y1 = {x: off for x, y, off in blocks(leaf) if y == FACE.FACE_Y} if k == 'char' else {}
        # (a prop: what an earlier segment left it on, {segment: attach event}; and its moving joints, said once)
        before, on, said = {}, None, False
        if k == 'prop':
            for x, y, off in sorted(b for b in blocks(leaf) if b[1] == 0):
                before[x] = on
                on = ([on] + [ev_ for _, ev_ in (PM.attaches if scene is None else scene_attaches)(block_events(leaf, off))])[-1]
        parts = collections.defaultdict(layer_state)   # {y: the parts' state, from segment to segment}
        for x, y, off in sorted(blocks(leaf)):
            done += 1
            if progress:
                progress(done, nwork, k)
            m = Y.decode(leaf, y=off, sample=False)
            nf = frames11(m)
            evs = convert_events(block_events(leaf, off), k, nf, rep, parts[y])
            if scene is not None and k == 'char' and y == 0:
                called[i, x] = block_events(leaf, off)
            if k == 'char':
                if y == FACE.FACE_Y:
                    continue               # (read with its body, below)
                if y != 0:
                    rep['dropped'].append('object %d (%d,%d): character track y%d' % (i, x, y, y))
                    continue
                keys = RT.keys(m, nf)
                g = ground.get(x) if i == ent else None
                if g:
                    keys = [((r[0], r[1] + g[min(f, len(g) - 1)], r[2]), a) for f, (r, a) in enumerate(keys)]
                elif slope:
                    keys = [((r[0], r[1] + slope_shift(r[2]), r[2]), a) for r, a in keys]
                data = WR.body_track(keys, evs)
                try:   # (an extra: without it 2011's own face stands in below)
                    lip, face = w13_face.lip_rest(game_pac), None
                    if x in y1:
                        face = w13_face.segment(Y.decode(leaf, y=y1[x], sample=False), nf, FACE.FIRST_EVENTS, lip)
                    face = face or w13_face.segment(m, nf, FACE.FIRST_EVENTS, lip, leaf, off, face_lib)
                except (ValueError, IndexError, KeyError, TypeError, struct.error) as ex:
                    face = None
                    rep['warnings'].append('object %d (%d,%d): the source\'s face could not be read (%s)' % (i, x, y, ex))
                if face:
                    ents.append(dict(y=FACE.FACE_Y, x=x, id=25000 + i, frames=nf, rt=S.RT_2011, data=face, share=False,
                                     tail_off=None))
                if i == ent or scene is not None:   # (the Biped finger bones -> 2011's y2 / y3 finger tracks: finger_retarget.py)
                    for yy, hd in FR.finger_tracks(m, nf, FT).items():
                        ents.append(dict(y=yy, x=x, id=25000 + i, frames=nf, rt=S.RT_2011, data=hd, share=False,
                                         tail_off=None))
            elif k == 'camera':
                if y not in (0, 1):
                    rep['dropped'].append('object %d (%d,%d): camera track y%d' % (i, x, y, y))
                    continue
                data = camera_track(m, nf, evs)   # (cameras keep their place: 409's match 210's at some keys)
            elif k in ('rope', 'turnbuckle'):
                data = rope_track(m, nf, evs)
            elif k == 'prop' and o['model'] in VEHICLE_NODES and not is_static(m) and \
                    all(struct.unpack_from('>H', sl, 208)[0] == 9999 for sl in o['slots']):
                # (a vehicle on its own world track: its motion, not 2011's parked pose; lights off where it parks)
                data = vehicle_track(m, nf, o['model'], park_off=True, ground=ground.get(x))
                if data is None:
                    rep['warnings'].append('object %d (%d,%d): vehicle %d without its root channel: no track' % (i, x, y, o['model']))
                    continue
                rep['notes'].append('object %d (%d,%d): vehicle %d - its own motion (%d frames: position, turn, wheels, '
                                    'steering)' % (i, x, y, o['model'], nf))
            elif k == 'prop':
                don = prop_donor(stock, o['model'])
                if scene is not None and o['model'] not in BELTS:   # (its own pose first: a chair lies where this scene puts it)
                    held = any(c['id'] in (164, 166, 167) for ev_ in block_events(leaf, off) for c in ev_['commands'])
                    data = scene_prop_track(m, nf, evs, scene_attaches(block_events(leaf, off)), before.get(x), held)
                    if data is not None:
                        ents.append(dict(y=y, x=x, id=25000 + i, frames=nf, rt=S.RT_2011, data=data, share=False, tail_off=None))
                        continue
                own = None
                if scene is None and y == 0 and o['model'] not in KEEP_DONOR:
                    if not PM.is_person(m):
                        own = PM.track(m, nf, evs, PM.attaches(block_events(leaf, off)), before.get(x))
                    elif not don:
                        rep['warnings'].append('object %d (%d,%d): prop %d is a whole person with a motion of their own: '
                                               'not ported (it stands still)' % (i, x, y, o['model']))
                if own is not None:
                    data = own
                    if not said:
                        said = True
                        rep['notes'].append('object %d: prop %d - its own motion, %d moving joints%s' % (
                            i, o['model'], len(PM.joints(m)),
                            ' (%d channels 2011 has no place for)' % PM.left_out(m) if PM.left_out(m) else ''))
                elif don:
                    data, nf = don[0], don[1]
                    if not is_static(m):
                        rep['notes'].append('object %d (%d,%d): animated WWE \'13 prop pose replaced by 2011\'s %d track' % (i, x, y, o['model']))
                else:
                    data = None
                    # (held: in a hand - the source's hand event 164 / 166 / 167 in the segment - the hand's frame; else
                    # the vehicles' frame, a parent or not: Gangrel's goblet set down on the steps is on object 0
                    # with no hand, and stood there only so)
                    held = any(c['id'] in (164, 166, 167) for ev_ in block_events(leaf, off) for c in ev_['commands'])
                    data = prop_pose_track(m, nf, evs, held=held)
                    if data is not None:
                        rep['notes'].append('object %d (%d,%d): prop %d - its own pose (%s)' % (i, x, y, o['model'],
                                            'in a hand' if held else 'not in a hand'))
                    else:
                        data = events_track(nf, evs)
                        rep['notes'].append('object %d (%d,%d): prop %d has no 2011 track: events only (held pose)' % (i, x, y, o['model']))
            else:
                rep['dropped'].append('object %d (%d,%d): %s track' % (i, x, y, k))
                continue
            ents.append(dict(y=y, x=x, id=25000 + i, frames=nf, rt=S.RT_2011, data=data, share=False, tail_off=None))
    # ---- faces (y1): the source's own (w13_face, above); a segment without one would keep the face that played
    # before (report a1b6b1): 2011's own face for the same superstar there, else its General Entrance's
    same = src_num if src_num in stock and evp_name(stock[src_num][0]).lower().replace(' ', '') == \
        (nm or '').lower().replace(' ', '') else None
    banks = scene if scene is not None else [(n, stock[n][1]) for n in (same, FACE.DEFAULT_DONOR) if n in stock]
    for i, o in enumerate(e['objs']):
        segs = {z['x']: z['frames'] for z in ents if z['id'] == 25000 + i and z['y'] == 0}
        if kind(o) != 'char':
            continue
        own = {z['x'] for z in ents if z['id'] == 25000 + i and z['y'] == FACE.FACE_Y}
        if own:
            rep['notes'].append('object %d: face: the source\'s own on %d of %d segment(s)' % (i, len(own), len(segs)))
        if scene is not None and any(scene_face.calls(v, game) for (j, _), v in called.items() if j == i):
            got = scene_face.entries({x: (called.get((i, x), []), f) for x, f in segs.items()}, i, own,
                                     scene_face.library(game_pac), S.RT_2011, rep)
            ents += got
            own |= {z['x'] for z in got}
        segs = {x: f for x, f in segs.items() if x not in own}
        if segs:
            ents += FACE.face_entries(segs, i, banks, rep, label='object %d: ' % i)
    # ---- global objects: a stock donor's tracks
    for i, o in enumerate(e['objs']):
        if kind(o) != 'global' or scene is not None:
            continue
        mine = own_global(leaves[i], i) if own_lights and i in leaves else []
        if mine:
            rep['notes'].append('object %d: the entrance\'s own global object tracks (%d)' % (i, len(mine)))
            ents += mine
            continue
        don = global_donor(stock, o, prefer=src_num if src_num in stock and
                           evp_name(stock[src_num][0]).lower().replace(' ', '') == nm.lower().replace(' ', '') else None)
        if not don:
            rep['warnings'].append('object %d: global (lights/effects) object without tracks (no 2011 pac folder)' % i)
            continue
        score, dn, di, dents = don
        rep['notes'].append('object %d: global object tracks from 2011 entrance %d object %d (%d slots alike)' % (i, dn, di, int(score) % 100))
        if dn != src_num:   # (2011's own take of the same entrance: its lights are the source's - suggestion 2beeff)
            rep['warnings'].append('lights: %s - 2011 entrance %d\'s lights and effects stand in (the colours and dark '
                                   'moments may differ from the source)' % (
                                       'the entrance\'s own could not be read' if own_lights else
                                       'this game\'s own are not converted yet', dn))
        for x in dents:
            ents.append(dict(y=x['y'], x=x['x'], id=25000 + i, frames=x['frames'], rt=S.RT_2011, data=x['data'],
                             share=False, tail_off=None))
    place_extras(e, {z['id'] - 25000 for z in ents}, stock if scene is None else None, rep)
    ents.sort(key=lambda z: ymks.key_of(z['id'], z['x'], z['y']))
    bank = ymks.Bank(b'YMKs' + struct.pack('<I', 0x100) + bytes(8) + S.T11, ents)
    bank.lead = b''
    evt = ymks.write_bank(bank)
    rep['dropped'] += ['events %s: %d' % ('/'.join(str(v) for v in key), n) for key, n in sorted(rep['dropped_events'].items(), key=str)]
    del rep['dropped_events']
    rep.pop('scene', None)
    return S.build_evp(e), evt, rep


def entry_list(evp, evz, game_pac=None, note=None):
    """note(k, n, name): called for each entrance as it is read (the Mod Maker's progress line)"""
    stock, _ = stock_2011(game_pac)
    names11 = {evp_name(ee).lower().replace(' ', ''): n for n, (ee, b) in stock.items()}
    out = []
    for n in sorted(evp):
        if n not in evz:
            continue
        try:
            e = parse_evp13(evp[n])
        except Exception as x:
            log('wwe13 %d: EVP not readable (%s)' % (n, x))
            continue
        nm = evp_name(e)
        if note:
            note(len(out), len(evp), nm)
        frames = {}
        leaves = leaves_of(evz[n])
        ci = next((i for i, o in enumerate(e['objs']) if kind(o) == 'char'), 0)
        if ci in leaves:
            for x, y, off in blocks(leaves[ci]):
                if y == 0 and x in SEGS:
                    try:
                        frames[x // 5] = frames11(Y.decode(leaves[ci], y=off, sample=False))
                    except Exception:
                        pass
        out.append(dict(number=n, name=nm, segments=len(frames), frames=[frames.get(k, 0) for k in range(5)],
                        objects=len(e['objs']), props=[o['model'] for o in e['objs'] if kind(o) == 'prop'],
                        has_pyro=any(kind(o) == 'global' for o in e['objs']), has_movie=False, has_theme=False,
                        in_2011=names11.get(nm.lower().replace(' ', ''))))
    return out


# ============================================================================ validation

def sample11(data, nframes):
    """2011 body track -> per frame (root, [21][3]) as the game blends (key f, count c reached at f+c+1)"""
    ks = []
    for f, r in ymks.parse_stream(data).records():
        ev, pose = ymks.split_record(r)
        if len(pose) <= 1:
            continue
        for s in ymks.decode_body(pose)['subs']:
            if 'bones' in s or s['op'] in (0x7e, 0x7f):
                ks.append((f + s.get('count', 0) + 1, f, s.get('root') if s['op'] != 0x7b else None, s.get('bones', {})))
    chans = collections.defaultdict(list)
    for tgt, f, r, bones in ks:
        if r is not None:
            for i in range(3):
                chans[('r', i)].append((f, tgt, float(r[i])))
        for b, v in bones.items():
            for ai, ax in enumerate('xyz'):
                if ax in v:
                    chans[(b, ai)].append((f, tgt, float(v[ax])))
    cur, idx, state, frames = {}, {c: 0 for c in chans}, {}, []
    for fr in range(nframes):
        for c, lst in chans.items():
            while idx[c] < len(lst) and lst[idx[c]][0] <= fr:
                f, tgt, v = lst[idx[c]]
                if c in state:
                    a0, b0, a1, b1 = state[c]
                    v0 = b0 + (b1 - b0) * (1.0 if a1 <= a0 else min(1.0, (fr - a0) / float(a1 - a0)))
                else:
                    v0 = v
                if c[0] != 'r':
                    v = v0 + ((v - v0 + 32768) % 65536 - 32768)
                state[c] = (f, v0, tgt, v)
                idx[c] += 1
            if c in state:
                f0, v0, f1, v1 = state[c]
                t = 1.0 if f1 <= f0 else min(1.0, (fr - f0) / float(f1 - f0))
                cur[c] = v0 + (v1 - v0) * t
        frames.append(([cur.get(('r', i), 0.0) for i in range(3)], [[cur.get((b, i), 0.0) for i in range(3)] for b in range(21)]))
    return frames


JOINTS = ['root', 'atama', 'l_te', 'r_te', 'l_ashi', 'r_ashi']


def validate(evp13, evz13, number, game_pac, step=1, binds=('rest', 'own'), game='wwe13'):
    """compare the conversion of WWE '13 entrance `number` with 2011's own `number` -> report lines"""
    stock, _ = stock_2011(game_pac)
    if number not in stock:
        return ['2011 has no entrance %d' % number]
    e11, b11 = stock[number]
    e = parse_evp13(evp13)
    leaves = leaves_of(evz13)
    lines = ['== %d %s (2011: %s)' % (number, evp_name(e), evp_name(e11))]
    # EVP: converted slots vs 2011's (position words within 1e-3, everything else equal), per object kind
    rp = dict(notes=[], warnings=[], dropped=[])
    ec, _, _ = convert_evp(evp13, number, stock, stock_2011(game_pac)[1], None, rp)
    st = collections.defaultdict(lambda: [0, 0])
    for o, q in zip(ec['objs'], e11['objs']):
        if kind(o) != kind(q):
            continue
        for s, t in zip(o['slots'], q['slots']):
            a = struct.unpack('>53I', s)
            b = struct.unpack('>53I', t)
            ok = all(a[w] == b[w] or (w in POS_WORDS.get(kind(o), ()) and
                     abs(struct.unpack('>f', s[4 * w:4 * w + 4])[0] - struct.unpack('>f', t[4 * w:4 * w + 4])[0]) < 1e-3)
                     for w in range(53) if w != 1)
            st[kind(o)][0 if ok else 1] += 1
    lines.append('  EVP slots equal to 2011 (positions /10): ' + '  '.join('%s %d/%d' % (k, v[0], v[0] + v[1]) for k, v in sorted(st.items())) +
                 '  objects %d vs %d' % (len(ec['objs']), len(e11['objs'])))
    for bind in binds:
        RT = WR.Retarget(bind, ik=GAMES[game]['ik'])
        Sk = WR.Skel11(bind)
        for x, y, off in blocks(leaves.get(0, b'')):
            if y != 0:
                continue
            g = b11.find(25000, x, 0)
            if not g or not g['data']:
                continue
            m = Y.decode(leaves[0], y=off, sample=False)
            nf = frames11(m)
            gt = sample11(g['data'], g['frames'])
            n = min(nf, g['frames'] - 1)
            err, root = [], []
            for f in range(0, n, step):
                r, a = RT.solve(RT.p13.world(m, min(2 * f, m['frames'] - 1)))
                Jo = Sk.joints(Sk.pose(r, a), JOINTS)
                gr, ga = gt[f + 1]
                Jg = Sk.joints(Sk.pose(gr, ga), JOINTS)
                err.append(np.linalg.norm((Jo - Jo[0]) - (Jg - Jg[0]), axis=1) * 10)
                root.append(np.linalg.norm(Jo[0] - Jg[0]) * 10)
            err = np.array(err)
            same = abs(m['frames'] - 2 * g['frames'] - 1) <= 2
            lines.append('  bind %-4s x%-2d frames %d/%d%s  root path %.1f/%.1f cm  ' % (
                bind, x, nf, g['frames'], '' if same else ' (2011 re-cut)', np.median(root), np.percentile(root, 95)) +
                '  '.join('%s %.1f/%.1f' % (j, np.median(err[:, k]), np.percentile(err[:, k], 95)) for k, j in enumerate(JOINTS) if k))
    # events: ours vs 2011's on the same (object, x, y), matched within +-1 frame
    rr = dict(dropped_events=collections.Counter())
    tot = collections.Counter()
    for i, o in enumerate(e['objs']):
        k = kind(o)
        if i not in leaves or k == 'global':
            continue
        parts = collections.defaultdict(layer_state)
        for x, y, off in sorted(blocks(leaves[i])):
            g = b11.find(25000 + i, x, y)
            m = Y.decode(leaves[i], y=off, sample=False)
            ours = convert_events(block_events(leaves[i], off), k, frames11(m), rr, parts[y])
            theirs = collections.defaultdict(list)
            if g and g['data']:
                for f, r in ymks.parse_stream(g['data']).records():
                    ev, _ = ymks.split_record(r)
                    if ev:
                        theirs[f] += [bb for op, bb in ymks.parse_events(ev, b11.T)[0] if op is not None]
            for f, lst in ours.items():
                for bb in lst:
                    hit = next((ff for ff in (f, f - 1, f + 1) if bb in theirs.get(ff, [])), None)
                    tot[(k, 'equal' if hit is not None else 'differ')] += 1
                    if hit is not None:
                        theirs[hit].remove(bb)
            tot[(k, '2011 only')] += sum(len(v) for v in theirs.values())
    lines.append('  events (ours vs 2011, +-1 frame): ' + '  '.join(
        '%s %d equal / %d differ / %d 2011-only' % (k, tot[(k, 'equal')], tot[(k, 'differ')], tot[(k, '2011 only')])
        for k in sorted({k for k, _ in tot})) + '; unmapped %s' % dict(rr['dropped_events']))
    # cameras
    for i, o in enumerate(e['objs']):
        if kind(o) != 'camera' or i not in leaves:
            continue
        for x, y, off in blocks(leaves[i]):
            g = b11.find(25000 + i, x, y)
            if y not in (0, 1) or not g or not g['data']:
                continue
            m = Y.decode(leaves[i], y=off, sample=False)
            nf = min(frames11(m), g['frames'])
            ours = ymks.parse_stream(camera_track(m, nf, {})).records()
            theirs = dict(ymks.parse_stream(g['data']).records())
            dp, da, df = [], [], []
            for f, r in ours:
                t = theirs.get(f)
                if not t:
                    continue
                a = ymks.decode_camera(ymks.split_record(r)[1])
                b = ymks.decode_camera(ymks.split_record(t)[1])
                if a['mode'] != 1 or b['mode'] != 1:
                    continue
                dp.append(np.linalg.norm(np.array(a['pos']) - np.array(b['pos'])) * 10)
                Ra, Rb = WR.rotm(a['rot']), WR.rotm(b['rot'])
                da.append(math.degrees(math.acos(max(-1, min(1, float(np.dot(Ra[:, 0], Rb[:, 0])))))))
                df.append(math.degrees(abs(a['fov'] - b['fov'])))
            if dp:
                lines.append('  camera obj %d x%-2d y%d keys %d: pos %.2f/%.2f cm  view dir %.3f/%.3f deg  fov %.3f deg (median/95%%)' % (
                    i, x, y, len(dp), np.median(dp), np.percentile(dp, 95), np.median(da), np.percentile(da, 95), np.median(df)))
    return lines


# ============================================================================ CLI

class _Folder:
    def __init__(self, root):
        self.root = root

    def listdir(self, p):
        q = os.path.join(self.root, *p.split('/'))
        return sorted(os.listdir(q)) if os.path.isdir(q) else []

    def read(self, p):
        return open(os.path.join(self.root, *p.split('/')), 'rb').read()


def _opt(a, k, d=None):
    if k in a:
        i = a.index(k)
        v = a[i + 1]
        del a[i:i + 2]
        return v
    return d


def main(argv):
    a = list(argv)
    if not a:
        print(__doc__)
        return 2
    svr = _opt(a, '--svrmod')
    gp = _opt(a, '--game-pac')
    step = int(_opt(a, '--step', '1'))
    game = _opt(a, '--game', 'wwe13')
    if game not in GAMES:
        log('error: --game must be one of %s' % ', '.join(GAMES))
        return 2
    cmd = a.pop(0)
    try:
        sv = find_svrmod(svr)
    except ToolMissing as x:
        sv = None
        if svr:
            log('error: %s' % x)
            return 2
    try:
        evp, evz = read_source(_Folder(a[0]), sv, game)
    except ToolMissing as x:
        log('error: %s' % x)
        return 2
    if cmd == 'list':
        for r in entry_list(evp, evz, gp):
            print('%4d  %-28s %s objects %d props %s in_2011 %s' % (r['number'], r['name'], r['frames'], r['objects'], r['props'], r['in_2011']))
    elif cmd == 'convert':
        n, num, out = int(a[1]), int(a[2]), a[3]
        os.makedirs(out, exist_ok=True)
        p, t, rep = convert(evp[n], evz[n], num, gp, game=game)
        open(os.path.join(out, '%d_evp.bin' % num), 'wb').write(p)
        open(os.path.join(out, '%d_evt.bin' % num), 'wb').write(t)
        for k in ('notes', 'warnings', 'dropped'):
            for l in rep[k]:
                print(k[:-1] if k != 'dropped' else k, l)
    elif cmd == 'validate':
        for n in a[1:]:
            for l in validate(evp[int(n)], evz[int(n)], int(n), gp, step, game=game):
                print(l)
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
