"""The game's log rolls over at 5 MB: game.log becomes game.1.log, that one game.2.log, and a new game.log begins. Who remembers his place in game.log
goes blind then (hctp-baseline, 27 Dec). open() here gives a run's game.log together with its older parts, oldest first; logsize() its length in that text."""
import builtins
import glob
import io
import os
import re

_old = {}           # (an older part never changes any more: (time, size) -> its text)


def _parts(log):
    n = lambda p: int(re.search(r'\.(\d+)\.log$', p)[1])  # noqa: E731
    return sorted((p for p in glob.glob(glob.escape(log[:-4]) + '.*.log') if re.search(r'\.\d+\.log$', p)), key=n, reverse=True)


def whole(log):
    for _ in range(20):
        parts, out = _parts(log), []
        try:
            for p in parts:
                s = os.stat(p)
                k = (s.st_mtime_ns, s.st_size)
                if k not in _old:
                    with builtins.open(p, encoding='utf-8', errors='replace') as f:
                        _old[k] = f.read()
                out.append(_old[k])
            with builtins.open(log, encoding='utf-8', errors='replace') as f:
                out.append(f.read())
        except (FileNotFoundError, PermissionError):
            if not parts and not os.path.exists(log):
                raise
            continue                                            # (just being renamed)
        if _parts(log) == parts and (not parts or (os.stat(parts[-1]).st_mtime_ns, os.stat(parts[-1]).st_size) == k):
            return ''.join(out)
    return ''.join(out)


def open(file, mode='r', *a, **k):  # noqa: A001
    if mode == 'r' and str(file).replace('\\', '/').endswith('/game.log') and _parts(str(file)):
        return io.StringIO(whole(str(file)))
    return builtins.open(file, mode, *a, **k)


def logsize(log):
    return len(whole(log)) if os.path.exists(log) else 0
