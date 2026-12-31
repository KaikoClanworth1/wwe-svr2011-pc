"""cores.py - keeps our own test game on cores 8 to 15 (hctp-baseline, 26 Dec: exe_m7 gives the limit it was started with back to all 16 cores; the
fix, branch affinity-fix, is not in it). watchdog.py calls look() once a second: 10 s after the game is there the limit is set, then read every 5 s and
set again if it has changed, with a line each time. It asks Windows directly (no tasklist, no WMI: those load the PC during the match).
Only a game that began after our own start is touched, and only if there is exactly one.
"""
import ctypes
import os
import time
from ctypes import wintypes as W

MASK, AFTER, EVERY = 0xFF00, 10, 5
K = ctypes.WinDLL('kernel32', use_last_error=True)
K.OpenProcess.restype, K.OpenProcess.argtypes = W.HANDLE, (W.DWORD, W.BOOL, W.DWORD)
K.CloseHandle.argtypes = (W.HANDLE,)
K.K32EnumProcesses.argtypes = (ctypes.POINTER(W.DWORD), W.DWORD, ctypes.POINTER(W.DWORD))
K.QueryFullProcessImageNameW.argtypes = (W.HANDLE, W.DWORD, W.LPWSTR, ctypes.POINTER(W.DWORD))
K.GetProcessTimes.argtypes = (W.HANDLE,) + (ctypes.POINTER(W.FILETIME),) * 4
K.GetProcessAffinityMask.argtypes = (W.HANDLE, ctypes.POINTER(ctypes.c_size_t), ctypes.POINTER(ctypes.c_size_t))
K.SetProcessAffinityMask.argtypes = (W.HANDLE, ctypes.c_size_t)
LOOK, CHANGE = 0x1000, 0x1200                                        # (query limited; with set information)


def games(since, exe='svr2011_dbg.exe'):
    """the PIDs of the test games that began after since"""
    ids, got, out = (W.DWORD * 8192)(), W.DWORD(), []
    K.K32EnumProcesses(ids, ctypes.sizeof(ids), ctypes.byref(got))
    for pid in ids[:got.value // 4]:
        h = K.OpenProcess(LOOK, False, pid) if pid else None
        if not h:
            continue
        name, n, t = ctypes.create_unicode_buffer(1024), W.DWORD(1024), [W.FILETIME() for _ in range(4)]
        if K.QueryFullProcessImageNameW(h, 0, name, ctypes.byref(n)) and os.path.basename(name.value).lower() == exe:
            K.GetProcessTimes(h, *map(ctypes.byref, t))
            if ((t[0].dwHighDateTime << 32) + t[0].dwLowDateTime) / 1e7 - 11644473600 >= since:
                out.append(pid)
        K.CloseHandle(h)
    return out


def mask(pid, new=None):
    """-> the limit now (None: the game is gone); with new it is set first"""
    h = K.OpenProcess(CHANGE if new else LOOK, False, pid)
    if not h:
        return None
    if new:
        K.SetProcessAffinityMask(h, new)
    a, b = ctypes.c_size_t(), ctypes.c_size_t()
    ok = K.GetProcessAffinityMask(h, ctypes.byref(a), ctypes.byref(b))
    K.CloseHandle(h)
    return a.value if ok and a.value else None


class Cores:
    def __init__(self, since, exe='svr2011_dbg.exe', after=AFTER, every=EVERY):
        self.since, self.exe, self.after, self.every, self.pid, self.next, self.began = since, exe, after, every, None, 0, 0
        self.want = MASK

    def look(self, now):
        """-> a line to print, or None"""
        if self.pid is None:
            g = games(self.since, self.exe)
            if len(g) == 1:
                self.pid, self.began, self.next = g[0], now, now + self.after
            return None
        if now < self.next:
            return None
        self.next = now + self.every
        m = mask(self.pid)
        if m == 0xF00:                                                # (beside a compile the starter gives cores 8 to 11: that limit is kept)
            self.want = m
        if m is None or m == self.want:
            return None
        return f'cores: {now - self.began:.0f} s after the start the game {self.pid} was on {m:X}, set to {mask(self.pid, self.want) or 0:X}'


if __name__ == '__main__':                                          # (its own test, no game: a sleeping python)
    import subprocess
    import sys
    t = time.time() - 1
    p = subprocess.Popen([sys._base_executable, '-c', 'import time; time.sleep(9)'])
    exe = os.path.basename(sys._base_executable).lower()
    time.sleep(0.5)
    print('ok ' if p.pid in games(t, exe) else 'BAD', 'found;', 'ok ' if not games(time.time() + 5, exe) else 'BAD', 'an older one is left alone')
    c = Cores(t, exe, 1, 1)
    c.pid, c.next = p.pid, 0
    print('ok ' if 'set to FF00' in (c.look(1) or '') else 'BAD', 'set;', 'ok ' if c.look(3) is None else 'BAD', 'stays')
    mask(p.pid, 0xFFFF)
    print('ok ' if 'was on FFFF, set to FF00' in (c.look(5) or '') else 'BAD', 'given back, set again')
    p.kill(), p.wait()
    print('ok ' if c.look(9) is None else 'BAD', 'gone')
