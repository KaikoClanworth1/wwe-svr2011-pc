"""trim_run.py <list file> [--go] <run> ...: makes finished runs of ours small once their row is written (Main and SYM Main, 26 Dec).
The automatic pictures (shot_[0-8]*, one every 5 s) go; the errand's own (shot_9*) become JPG, but for runs named png:<run>; the logs are packed (.log.gz, nothing lost).
A run that holds an open FAIL is not given here: it stays whole. Only runs whose result lies in sym/out (so: ours). Without --go it only writes the list with the sizes.
Every file is named on its own in the list; stops as soon as a game, a lock or the quiet mark is there."""
import gzip, os, re, shutil, sys
H = 'E:/SvR2011 Work/hctp'
RUNS, OUT = H + '/runs', 'E:/SvR2011 Work/sym/out'
# runs of an open FAIL or an unexplained row: they stay whole. Take a name out only when its row is closed (m15_bikespin was trimmed by mistake, 27 Dec:
# 7 timed pictures gone, 188 pictures JPG now, the logs whole)
KEEP = {'m15_bikespin', 'm15_cargrapple', 'm15_bikehurt', 'm12_cargrapple', 'm10_slidegap', 'm16p_bikeoff', 'm33_trainsheet', 'm34_trainsheet', 'm34_trainthrow'}


def busy():
    return [f for f in ('GAME.lock', 'QUIET.flag', 'FROZEN.flag') if os.path.exists(f'{H}/{f}')]


PACK = {'m12_cargrapple', 'm15_cargrapple', 'm15_bikehurt', 'm16p_bikeoff'}   # (Main's yes, 27 Dec, for these four by name, with 'pack:' only: every picture stays, as JPG)


def jobs(run, png, pack=False):
    at = f'{RUNS}/{run}'
    assert run in PACK if pack else run not in KEEP, 'this run stays whole (KEEP): ' + run
    assert not pack or os.path.exists(f'{at}/how_to_repeat.txt'), 'no how_to_repeat.txt in ' + run
    assert re.fullmatch(r'[a-z0-9_]+', run) and os.path.isdir(at) and os.path.exists(f'{OUT}/{run}.result.txt'), 'not a run of ours: ' + run
    files = [f'{at}/{f}' for f in sorted(os.listdir(at))] + [f'{RUNS}/{f}' for f in sorted(os.listdir(RUNS)) if f.startswith(run + '.')]
    for f in files:
        n = os.path.basename(f)
        if pack and re.fullmatch(r'shot_\d+\.png', n):
            yield 'jpg', f
        elif re.fullmatch(r'shot_[0-8]\d*\.png', n):
            yield 'delete', f
        elif re.fullmatch(r'shot_9\d*\.png', n) and not png:
            yield 'jpg', f
        elif n.endswith('.log') and os.path.getsize(f) > 200000:
            yield 'gz', f


def main():
    lst, go, runs = sys.argv[1], '--go' in sys.argv, [a for a in sys.argv[2:] if a != '--go']
    todo = [(k, f, os.path.getsize(f)) for r in runs for k, f in jobs(r.split(':')[-1], r.startswith('png:'), r.startswith('pack:'))]
    with open(lst, 'a', encoding='utf-8') as o:
        o.writelines(f'{k}\t{z}\t{f}\n' for k, f, z in todo)
    for kind in ('delete', 'jpg', 'gz'):
        print(kind, sum(k == kind for k, _, _ in todo), 'files,', sum(z for k, _, z in todo if k == kind) >> 20, 'MB')
    won = 0
    for k, f, z in todo if go else ():
        if busy():
            print('stopped:', busy())
            break
        if k == 'jpg':
            from PIL import Image
            new = f[:-4] + '.jpg'
            Image.open(f).convert('RGB').save(new, quality=92)
            with Image.open(new) as i:
                i.load()
            won -= os.path.getsize(new)
        elif k == 'gz':
            new = f + '.gz'
            with open(f, 'rb') as a, gzip.open(new, 'wb', 6) as b:
                shutil.copyfileobj(a, b)
            with gzip.open(new, 'rb') as a, open(f, 'rb') as b:   # (read back whole and compared with the log before it goes)
                while True:
                    c, d = a.read(1 << 20), b.read(1 << 20)
                    assert c == d, 'NOT THE SAME, the log stays: ' + new
                    if not c:
                        break
            won -= os.path.getsize(new)
        os.remove(f)
        won += z
    print('freed', won >> 20, 'MB')


main()
