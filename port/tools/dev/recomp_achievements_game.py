"""A hidden test game with a stand-in for RecompLauncher (see recomp_achievements_test.py): prints what the game sends.
    py recomp_achievements_game.py <svrtest arguments...>      e.g. match --exe <dbg exe> --p1 EDGE --p2 KANE --boot --quit 20s
"""
import ctypes, json, os, subprocess, sys, threading, time
from ctypes import wintypes as W

k = ctypes.WinDLL("kernel32", use_last_error=True)
k.CreateNamedPipeW.restype = W.HANDLE
k.CreateNamedPipeW.argtypes = [W.LPCWSTR] + [W.DWORD] * 6 + [W.LPVOID]
k.ConnectNamedPipe.argtypes = [W.HANDLE, W.LPVOID]
k.ReadFile.argtypes = k.WriteFile.argtypes = [W.HANDLE, W.LPVOID, W.DWORD, W.LPVOID, W.LPVOID]
path = r"\\.\pipe\RecompLauncher-game-%d" % os.getpid()
t0 = time.time()

def serve():
    h = k.CreateNamedPipeW(path, 3, 0, 4, 65536, 65536, 0, None)
    k.ConnectNamedPipe(h, None)
    data, n, buf = b"", W.DWORD(), ctypes.create_string_buffer(65536)
    while k.ReadFile(h, buf, 65536, ctypes.byref(n), None) and n.value:
        data += buf.raw[:n.value]
        while b"\n" in data:
            line, data = data.split(b"\n", 1)
            m = json.loads(line)
            if m["t"] == "native_list":
                m = {"t": "native_list", "count": len(m["achievements"]), "first": m["achievements"][0],
                     "no title": sum(not a["title"] for a in m["achievements"])}
            print("%7.1fs  %s" % (time.time() - t0, json.dumps(m, ensure_ascii=False)), flush=True)
            if m["t"] == "hello":
                q = b'{"t":"quiet"}\n'
                k.WriteFile(h, q, len(q), ctypes.byref(n), None)
    print("%7.1fs  the game's end of the pipe closed" % (time.time() - t0), flush=True)

threading.Thread(target=serve, daemon=True).start()
here = os.path.dirname(os.path.abspath(__file__))
env = dict(os.environ, RL_SESSION=path)
p = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", os.path.join(here, "svrtest.ps1")] + sys.argv[1:], env=env)
time.sleep(1)
sys.exit(p.returncode)
