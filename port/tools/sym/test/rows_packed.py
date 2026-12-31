"""rows_packed.py - SYM's 14 rows in the form the release delivers, one folder a row for our own tests.

    py rows_packed.py <finished set> <its light rows (sym_rows.py)> <new folder> [--thin]

The worlds, sym138, the weapons and the songs of the set and the 13 light rows are put together from hard links, the release's own packer (tools/hctp/pack_combined.py)
makes backstage_classics.svrmod of them, and that is unpacked once. Then <new folder>/sym<room>/ for every row: the WHOLE package from hard links, so the game sees all
14 rows and their shared files, and at its top the files our tools read to know which row to choose and where he starts (row=, start= .. in the manifest, hctp.txt with that room
first, arena.pac). The game takes none of these: a rows= mod has only its rows. So a test 'room sym132' plays the VIP Room's single set in mods_11 and the menu row here.
--thin: stubs for the sounds and songs, to try this script; not for a game. Nothing is converted.
"""
import os
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
SYM = os.path.dirname(HERE)
sys.path[:0] = [HERE, SYM]
import rows_trial as R  # noqa: E402
import sym_tables as T  # noqa: E402


def room_first(text, room):
    """hctp.txt's lines with that room's part before the others"""
    at = [i for i, l in enumerate(text) if l.startswith('room ')]
    if not at:                                  # (a single room, sym138: no parts)
        return text
    k = [int(text[i].split()[1]) for i in at].index(room)
    last = next((i for i in range(at[-1], len(text)) if text[i].startswith('key ')), len(text))
    end = at[k + 1] if k + 1 < len(at) else last
    return text[:at[0]] + text[at[k]:end] + text[at[0]:at[k]] + text[end:]


def main(src, rows, out, *more):
    if os.path.exists(out):
        sys.exit('%s is there already' % out)
    tmp, pack = os.path.join(out, '_set'), os.path.join(out, '_pack')
    names = ['sym%d' % r for r, _ in T.ROWS]
    worlds = sorted({w for _, w in T.ROWS if w})
    for d in worlds + ['sym%d' % r for r, w in T.ROWS if not w] + ['_hctp_weapons', '_sym_music']:
        R.link(os.path.join(src, d), os.path.join(tmp, d), ('actsrc.txt', 'made_from.txt'))
    for r, w in T.ROWS:
        if w:
            R.link(os.path.join(rows, 'sym%d' % r), os.path.join(tmp, 'sym%d' % r))
    if '--thin' in more:
        for d, _, files in os.walk(tmp):
            for n in files:
                if n.endswith(('.wav', '.mp3')):
                    p = os.path.join(d, n)
                    os.remove(p)                # (the link, never the set's file)
                    with open(p, 'w') as f:
                        f.write(os.path.relpath(p, tmp))
    subprocess.run([sys.executable, os.path.join(SYM, '..', 'hctp', 'pack_combined.py'), '-', tmp, out, '--rows', ','.join(names), '--version', '0.1'], check=True)
    with zipfile.ZipFile(os.path.join(out, 'backstage_classics.svrmod')) as z:
        z.extractall(pack)
    top = R.keys(os.path.join(pack, 'manifest.txt'))
    for r, w in T.ROWS:
        row, files = os.path.join(out, 'sym%d' % r), os.path.join(tmp, w or 'sym%d' % r)
        R.link(pack, row)
        os.remove(os.path.join(row, 'manifest.txt'))        # (a link to the package's own)
        own = R.keys(os.path.join(tmp, 'sym%d' % r, 'manifest.txt'))
        R.write(os.path.join(row, 'manifest.txt'), {**{k: v for k, v in own.items() if k != 'world'}, **top})
        with open(os.path.join(files, 'hctp.txt'), encoding='utf-8') as f:
            text = f.read().split('\n')
        with open(os.path.join(row, 'hctp.txt'), 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(room_first(text, r)))
        os.link(os.path.join(files, 'arena.pac'), os.path.join(row, 'arena.pac'))
    os.remove(os.path.join(out, 'backstage_classics.svrmod'))
    shutil.rmtree(tmp)
    shutil.rmtree(pack)
    print('%s: %d rows: %s' % (out, len(names), ', '.join(names)))


if __name__ == '__main__':
    main(*sys.argv[1:])
