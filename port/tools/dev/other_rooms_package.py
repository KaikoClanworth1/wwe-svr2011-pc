"""A copy of an unpacked backstage package that is whole and valid, but whose rooms decide a match otherwise (one weapon of
one world is turned a little, match.txt made anew) - for the LAN row "the same room, but the players' files differ".

    py -B other_rooms_package.py <unpacked package> <new folder> [<the world's folder, default hctpworld>]
"""
import os
import shutil
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'hctp'))
import match_file  # noqa: E402


def rooms(folder):
    return [l for l in match_file.make(match_file.package(folder)).decode().split('\n') if l.startswith('room ')]


def main(src, dst, world='hctpworld'):
    if os.path.exists(dst):
        sys.exit('%s is there already' % dst)
    shutil.copytree(src, dst)
    p = os.path.join(dst, 'rows', world, 'hctp.txt')
    with open(p, 'rb') as f:
        t = f.read()
    at = t.index(b'\nspawn ') + 1
    end = t.index(b'\n', at)
    w = t[at:end].split()
    w[-1] = b'%g' % (float(w[-1]) + 1)
    with open(p, 'wb') as f:
        f.write(t[:at] + b' '.join(w) + t[end:])
    with open(os.path.join(dst, match_file.NAME), 'wb') as f:
        f.write(match_file.make({n: d for n, d in match_file.package(dst).items() if n != match_file.NAME}))
    print('\n'.join(['was:'] + rooms(src) + ['now:'] + rooms(dst)))


if __name__ == '__main__':
    main(*sys.argv[1:])
