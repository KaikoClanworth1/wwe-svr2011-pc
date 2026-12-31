"""Recomp Achievements (src/recomp_launcher.cpp) against a stand-in for RecompLauncher: no game, no network.

Builds the module, the library and a small driver, then opens the launcher's pipe (Windows) and checks what the
module sends: a normal session, a launcher that comes late, and none at all.
    py recomp_achievements_test.py <empty work folder>
"""
import ctypes, glob, json, os, subprocess, sys, threading, time
from concurrent.futures import ThreadPoolExecutor
from ctypes import wintypes as W

PORT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
LIB = os.path.join(PORT, "third_party", "recomp-achievements")
CLANG = r"C:\Program Files\LLVM\bin\clang.exe"
work = os.path.abspath(sys.argv[1])
os.makedirs(work, exist_ok=True)

DRIVER = r'''
#include "recomp_launcher.h"
#include <chrono>
#include <cstdio>
#include <thread>
using namespace svr2011::recomp_launcher;
static void Wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
int main() {
  Presence("In the menus");
  const auto t0 = std::chrono::steady_clock::now();
  const bool on = Start({{1, "First", "Do it", 10, true}, {2, "Second \"q\"", "Again", 25, false}}, "2.3.0");
  std::printf("started=%d in %d ms\n", on, int(std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - t0).count()));
  Wait(1200);
  SaveLoaded(); Unlocked(2); Casual("infinite_finishers"); Casual("infinite_finishers");
  Presence("In a match");
  Wait(1500);
  std::printf("quiet=%d\n", HidesOurToast());
  Unlocked(39);  // (right before the end: Stop sends it)
  Stop();
  std::printf("end\n");
}
'''

def build():
    drv = os.path.join(work, "driver.cpp")
    open(drv, "w").write(DRIVER)
    inc = ["-I" + p for p in (LIB + "/include", LIB + "/third_party/rcheevos/include", LIB + "/third_party/rcheevos/src",
                              LIB + "/third_party/cjson", PORT + "/src")]
    src = [LIB + "/src/rl_achievements.c", LIB + "/src/rl_ra.c", LIB + "/third_party/cjson/cJSON.c", drv,
           PORT + "/src/recomp_launcher.cpp"] + glob.glob(LIB + "/third_party/rcheevos/src/runtime/*.c") + \
          glob.glob(LIB + "/third_party/rcheevos/src/util/*.c")
    def one(s):
        o = os.path.join(work, os.path.basename(s) + ".obj")
        cmd = [CLANG, "-O1", "-c", s, "-o", o, "-DRC_DISABLE_LUA", "-D_CRT_SECURE_NO_WARNINGS",
               "-DSVR2011_RECOMP_ACHIEVEMENTS=1"] + inc + (["-std=c++20", "-Wall"] if s.endswith("cpp") else [])
        p = subprocess.run(cmd, capture_output=True, text=True)
        if p.returncode or (s.endswith("cpp") and p.stderr):
            print(p.stderr[-2000:])
        return o if not p.returncode else sys.exit("compile failed: " + s)
    with ThreadPoolExecutor(4) as x:
        objs = list(x.map(one, src))
    exe = os.path.join(work, "driver.exe")
    subprocess.run([CLANG, "-o", exe] + objs, check=True)
    return exe

k = ctypes.WinDLL("kernel32", use_last_error=True)
k.CreateNamedPipeW.restype = W.HANDLE
k.CreateNamedPipeW.argtypes = [W.LPCWSTR] + [W.DWORD] * 6 + [W.LPVOID]
for f in (k.ConnectNamedPipe, k.ReadFile, k.WriteFile, k.CloseHandle):
    f.restype = W.BOOL
k.ConnectNamedPipe.argtypes = [W.HANDLE, W.LPVOID]
k.ReadFile.argtypes = k.WriteFile.argtypes = [W.HANDLE, W.LPVOID, W.DWORD, W.LPVOID, W.LPVOID]
k.CloseHandle.argtypes = [W.HANDLE]

def session(exe, name, server_after):
    """server_after: seconds until the launcher's pipe is there; None: never, and no RL_SESSION."""
    got, path = [], r"\\.\pipe\RecompLauncher-test-%d-%s" % (os.getpid(), name)
    def serve():
        time.sleep(server_after)
        h = k.CreateNamedPipeW(path, 3, 0, 4, 65536, 65536, 0, None)
        if not k.ConnectNamedPipe(h, None) and ctypes.get_last_error() != 535:
            return
        data, n, buf = b"", W.DWORD(), ctypes.create_string_buffer(65536)
        while k.ReadFile(h, buf, 65536, ctypes.byref(n), None) and n.value:
            data += buf.raw[:n.value]
            while b"\n" in data:
                line, data = data.split(b"\n", 1)
                got.append(json.loads(line))
                if got[-1]["t"] == "hello":
                    q = b'{"t":"quiet"}\n'
                    k.WriteFile(h, q, len(q), ctypes.byref(n), None)
        k.CloseHandle(h)
    env = {a: b for a, b in os.environ.items() if a not in ("RL_SESSION", "RL_ACH_TEST")}
    t = None
    if server_after is not None:
        env["RL_SESSION"] = path
        t = threading.Thread(target=serve, daemon=True); t.start()
        time.sleep(0.2)
    p = subprocess.run([exe], env=env, capture_output=True, text=True, timeout=30)
    if t:
        t.join(2)
    return p.stdout.split("\n"), got

def main():
    exe = build()
    with ThreadPoolExecutor(3) as x:
        a, b, c = [f.result() for f in (x.submit(session, exe, "now", 0), x.submit(session, exe, "late", 1.5),
                                        x.submit(session, exe, "none", None))]
    bad = 0
    def check(what, ok, seen=""):
        nonlocal bad
        bad += not ok
        print("PASS" if ok else "FAIL", what, "" if ok else seen)
    for label, (out, got) in (("launcher there", a), ("launcher late", b)):
        t = [m["t"] for m in got]
        ids = [(m["id"], m.get("earlier", False)) for m in got if m["t"] == "native"]
        check(label + ": hello first, the port's id and version", t[:1] == ["hello"] and got[0]["game"] == "wwe-svr2011-pc"
              and got[0]["version"] == "2.3.0" and got[0]["console"] == "x360", got[:1])
        check(label + ": the achievement list", any(m["t"] == "native_list" and len(m["achievements"]) == 2
              and m["achievements"][1]["title"] == 'Second "q"' for m in got), t)
        check(label + ": the old one marked earlier, new ones not, the last sent on closing",
              ids == [(1, True), (2, False), (39, False)], ids)
        check(label + ": save loaded before the unlock, casual once", t.count("casual") == 1 and "save_loaded" in t
              and t.index("save_loaded") < next((i for i, m in enumerate(got) if m.get("id") == 2), -1), t)
        check(label + ": now playing ends on the match", [m["text"] for m in got if m["t"] == "presence"][-1:] == ["In a match"], got)
        check(label + ": our own message hidden", "quiet=1" in out, out)
        check(label + ": starting never waits", int(out[0].split()[-2]) < 50, out)
    out, got = c
    check("without RecompLauncher: nothing runs", out[0].startswith("started=0") and "quiet=0" in out and "end" in out, out)
    print("ALL PASS" if not bad else "%d FAILED" % bad)
    return bad != 0

sys.exit(main())
