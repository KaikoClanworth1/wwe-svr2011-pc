"""The ring announcer's calls of a superstar in another game's sound files (WWE '12 - 2K17: Wwise dialogue events).

    py ra_calls.py list --game <id> --src <disc image | folder> --id <superstar number> [--name <their name>] --work <dir>
                        [--svrmod <exe>]
    py ra_calls.py list --tables <file>... --events <pck> [--streams <pck>] --id <superstar number> [--work <dir>]
    py ra_calls.py get  ... --clip <n> --out <file.mp3 | .wav>

2011 names its calls (RA.pck Play_RA_JR_SSN_<NAME>_0); the later games don't. Their RA package holds dialogue events:
decision trees whose branches are FNV-1 hashes of names the game never stores as text (THE_ROCK_97, SWAGGER_09 ...).
The game's own table says which hash is whose: pac/sound.pac (inside: zlib blobs) has 8-byte records
{u32 superstar number, u32 hash}, little endian. So: the superstar's hashes from the tables, every tree leaf under a
branch with one of them, the leaf's sound, its stream. Which call a clip is (the name alone, "and his opponent ...",
the winner's) is not written anywhere found: the list gives each clip's length and the mod maker picks by ear.
Found 30 Dec 2026 on WWE 2K17 (ra_e_s.pck + ra_m.pck); the same on 2K16 and on WWE '13 (RA.pck, where the tree's depth
is not where the newer banks have it: depth_of works it out). WWE '12 is 2011's way: named events (named(), by
--name), and there the list says what each clip is. Not looked at: 2K14 and 2K15 (no RA package of their own on the
disc)."""
import json
import os
import re
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import wwise  # noqa: E402


# game -> (the table file, the events package, the streams package: None = the same one)
FILES = {'wwe12': ('pac/sound.pac', 'sound/RA.pck', None), 'wwe13': ('pac/sound.pac', 'sound/RA.pck', None),
         'wwe2k16': ('pac/sound.pac', 'sound/ra_e_s.pck', 'sound/ra_m.pck'),
         'wwe2k17': ('pac/sound.pac', 'sound/ra_e_s.pck', 'sound/ra_m.pck')}
XCOMPRESS = b'\x0f\xf5\x12\xed'


def fetch(a):
    """--game --src [--svrmod] --work: the game's files into <work>/<game>, a['tables'] / ['events'] / ['streams'] set"""
    import discfs
    d = discfs.open(a['src'])
    cache = os.path.join(a['work'], a['game'])
    os.makedirs(cache, exist_ok=True)
    got = []
    for rel in FILES[a['game']]:
        if rel is None:
            got.append(None)
            continue
        f = os.path.join(cache, os.path.basename(rel))
        if not os.path.exists(f):
            data = d.read(rel)
            if data[:4] == XCOMPRESS:   # (2K16 / 2K17 pacs: svrmod xdec)
                raw = f + '.x'
                open(raw, 'wb').write(data)
                if not a.get('svrmod') or subprocess.run([a['svrmod'], 'xdec', raw, f + '.tmp'], stdout=subprocess.PIPE,
                                                         stderr=subprocess.PIPE).returncode or not os.path.exists(f + '.tmp'):
                    raise ValueError('svrmod xdec is needed for %s' % rel)
                os.remove(raw)
                os.replace(f + '.tmp', f)
            else:
                open(f + '.tmp', 'wb').write(data)
                os.replace(f + '.tmp', f)
        got.append(f)
    a['tables'], a['events'] = [got[0]], got[1]
    if got[2]:
        a['streams'] = got[2]
    a['work'] = os.path.join(cache, 'clips')


def blobs(data):
    """the data itself and every zlib stream in it"""
    yield data
    for m in re.finditer(rb'\x78[\x9c\xda\x01]', data):
        try:
            yield zlib.decompress(data[m.start():])
        except zlib.error:
            pass


def trees(pk):
    """dialogue events -> {event: (depth, nodes)}; a node: (key, first child, children, leaf's audio object)"""
    out = {}
    for k, (t, d) in pk.objs().items():
        if t != 15 or len(d) < 24:
            continue
        for off in range(4, 24):
            size = struct.unpack_from('>I', d, off)[0]
            if not size or size % 12 or size > len(d):
                continue
            done = False
            for base in range(off + 4, min(off + 48, len(d) - size + 1)):
                key, idx, cnt = struct.unpack_from('>IHH', d, base)
                if key == 0 and idx == 1 and 0 < cnt <= size // 12:
                    nodes = [struct.unpack_from('>IHH', d, base + 12 * i) + (struct.unpack_from('>I', d, base + 12 * i + 4)[0],)
                             for i in range(size // 12)]
                    out[k] = (depth_of(nodes), nodes)
                    done = True
                    break
            if done:
                break
    return out


def depth_of(nodes):
    """how many levels lie under the root (the header's own byte sits elsewhere in the older banks): a level's nodes
    are branches while their children follow one another without a gap, right after the level"""
    level, end, depth = [0], 1, 0
    while True:
        at, nxt = end, []
        for i in level:
            _, idx, cnt, _ = nodes[i]
            if idx != at or cnt == 0 or idx + cnt > len(nodes):
                return depth
            nxt += range(idx, idx + cnt)
            at = idx + cnt
        level, end, depth = nxt, at, depth + 1
        if end >= len(nodes):
            return depth


def hashes_of(tables, cid, keys):
    """the superstar's branch hashes: {number, hash} records whose hash is a branch of some tree"""
    got = []
    for f in tables:
        for b in blobs(open(f, 'rb').read()):
            for fmt in ('<II', '>II'):
                pat = struct.pack(fmt[0] + 'I', cid)
                p = b.find(pat)
                while p >= 0:
                    if p + 8 <= len(b):
                        h = struct.unpack_from(fmt, b, p)[1]
                        if h and h in keys and h not in got:
                            got.append(h)
                    p = b.find(pat, p + 1)
    return got


def clips(pk, sp, tr, want):
    """[(event, branch hash, stream)] for every leaf under a branch in `want`, in the events' and the trees' order"""
    objs = pk.objs()
    out, seen = [], set()

    def stream_of(a):
        o = objs.get(a)
        if not o or o[0] != 2:
            return None
        for q in (20, 16, 12, 8, 24, 5):
            if q + 4 <= len(o[1]) and struct.unpack_from('>I', o[1], q)[0] in sp.streams:
                return struct.unpack_from('>I', o[1], q)[0]
        return None

    for ev in sorted(tr):
        depth, nodes = tr[ev]

        def walk(i, lvl, under):
            key, idx, cnt, audio = nodes[i]
            under = under or (key if key in want else None)
            if lvl == depth:
                if under:
                    s = stream_of(audio)
                    if s is not None and s not in seen:
                        seen.add(s)
                        out.append((ev, under, s))
                return
            if idx + cnt > len(nodes) or lvl > 8:
                return
            for j in range(idx, idx + cnt):
                walk(j, lvl + 1, under)
        walk(0, 0, None)
    return out


WHO = {'JR': 'Justin Roberts', 'TC': 'Tony Chimel'}
KIND = {'SSN': 'the name', 'SSP': 'a long introduction', 'WITHSSN': '"accompanied by ..."'}


def named(pk, sp, name):
    """WWE '12 (and 2011): Play_RA_<announcer>_<kind>_<NAME>_<n> events -> [(event, what it is, stream)]. NAME: the
    superstar's name without spaces, the first form that has a call (svr10_superstar.ra_candidates' forms)."""
    objs = pk.objs()
    s = re.sub(r'[^A-Z0-9 \-]', '', name.upper())
    w = [x for x in s.replace('-', ' ').split() if x not in ('THE', 'MR', 'JR')]
    cands = []
    for c in (''.join(s.split()), ''.join(s.replace('-', '').split()), ''.join(w), w[-1] if w else '', w[0] if w else ''):
        if c and c not in cands:
            cands.append(c)
    out, seen = [], set()
    for c in cands:
        for who in ('JR', 'TC'):
            for kind in ('SSN', 'SSP', 'WITHSSN'):
                for v in range(12):
                    ev = 'Play_RA_%s_%s_%s_%d' % (who, kind, c, v)
                    if wwise.fnv(ev) not in objs:
                        continue
                    for sid in (pk.event_streams(ev, sp.streams) or [])[:1]:
                        if sid not in seen:
                            seen.add(sid)
                            out.append((ev, '%s, %s' % (WHO[who], KIND[kind]), sid))
        if out:
            break
    return out


def wav_of(sp, sid, work):
    vg = wwise.find_vgmstream(None)
    if not vg:
        raise SystemExit(json.dumps({'ok': False, 'error': 'no vgmstream-cli to decode the game\'s sound (the Mod Maker tools)'}))
    os.makedirs(work, exist_ok=True)
    wem, wav = os.path.join(work, '%d.wem' % sid), os.path.join(work, '%d.wav' % sid)
    if not os.path.exists(wav):
        open(wem, 'wb').write(sp.stream(sid))
        subprocess.run([vg, '-o', wav, wem], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            os.remove(wem)
        except OSError:
            pass
    return wav if os.path.exists(wav) else None


def seconds(wav):
    import wave
    try:
        with wave.open(wav, 'rb') as w:
            return round(w.getnframes() / float(w.getframerate() or 1), 2)
    except (wave.Error, OSError, EOFError):
        return 0.0


def main(argv):
    if len(argv) < 2 or argv[1] not in ('list', 'get'):
        print(json.dumps({'ok': False, 'error': 'usage: list | get --tables <file>... --events <pck> [--streams <pck>] --id <n> [--work <dir>] [--clip <n> --out <file>]'}))
        return 2
    a, i = {'tables': []}, 2
    while i < len(argv):
        k = argv[i][2:]
        if k == 'tables':
            i += 1
            while i < len(argv) and not argv[i].startswith('--'):
                a['tables'].append(argv[i])
                i += 1
            continue
        a[k] = argv[i + 1]
        i += 2
    if a.get('game'):   # (a disc image or folder: the three files copied once into the work folder)
        if a['game'] not in FILES:
            print(json.dumps({'ok': False, 'error': 'the announcer calls of %s can\'t be read yet (WWE \'12, \'13, 2K16 and 2K17 can)' % a['game']}))
            return 1
        try:
            fetch(a)
        except (OSError, KeyError, ValueError) as e:
            print(json.dumps({'ok': False, 'error': 'the game\'s sound files could not be read: %s' % str(e)[:160]}))
            return 1
    pk = wwise.Pck(a['events'])
    sp = wwise.Pck(a['streams']) if a.get('streams') else pk
    tr = trees(pk)
    keys = {n[0] for _, nodes in tr.values() for n in nodes}
    want = hashes_of(a['tables'], int(a['id']), keys) if tr else []
    got = clips(pk, sp, tr, set(want))
    work = a.get('work') or os.path.join(os.path.dirname(os.path.abspath(a['events'])), 'ra_calls_work')
    rows = []
    for n, (ev, h, sid) in enumerate(got):
        wav = wav_of(sp, sid, work)
        rows.append({'clip': n, 'event': '%08x' % ev, 'branch': '%08x' % h, 'stream': sid, 'seconds': seconds(wav) if wav else 0.0, 'wav': wav or ''})
    if not tr and a.get('name'):   # (WWE '12: named events, as 2011)
        for ev, what, sid in named(pk, sp, a['name']):
            wav = wav_of(sp, sid, work)
            rows.append({'clip': len(rows), 'event': ev, 'what': what, 'stream': sid, 'seconds': seconds(wav) if wav else 0.0, 'wav': wav or ''})
    if argv[1] == 'list':
        print(json.dumps({'ok': True, 'dialogue_events': len(tr), 'hashes': ['%08x' % h for h in want], 'clips': rows}, indent=1))
        return 0
    n = int(a.get('clip', 0))
    if not 0 <= n < len(rows) or not rows[n]['wav']:
        print(json.dumps({'ok': False, 'error': 'no such clip'}))
        return 1
    out = a['out']
    if out.lower().endswith('.wav'):
        import shutil
        shutil.copyfile(rows[n]['wav'], out)
    else:
        import svr10_superstar as S
        subprocess.run([S.ffmpeg(), '-hide_banner', '-loglevel', 'error', '-y', '-i', rows[n]['wav'], '-c:a', 'libmp3lame', '-b:a', '192k', out],
                       check=True, stdout=subprocess.DEVNULL)
    print(json.dumps({'ok': True, 'out': out, 'seconds': rows[n]['seconds']}))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
