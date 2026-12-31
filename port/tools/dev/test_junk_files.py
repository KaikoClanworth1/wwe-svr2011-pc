#!/usr/bin/env python3
"""Remove junk files (docs/JUNK_FILES.md) on a small made-up install, every rule both ways.
  test_junk_files.py <SvR2011 Launcher.exe> <work folder> [--bin | --only-make]
The work folder is made new each time (only one this test made is emptied). --bin: also one thing through the real Recycle
Bin of that drive, taken out of it again."""
import os, shutil, struct, subprocess, sys, time, zlib

exe, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
G = os.path.join(work, "game")
MARK = os.path.join(work, ".junk_test")
VERSION = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "VERSION.txt")).read().strip()
DAY = 86400
now = time.time()
bad = 0


def w(rel, data="x", days=0, root=None):
    p = os.path.join(root or G, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f: f.write(data if isinstance(data, bytes) else data.encode())
    if days: os.utime(p, (now - days * DAY, now - days * DAY))
    return p


def mod(rel, name, version="1.0", author="Ann", on=False, typ="superstar", main="ch.pac", more="", mid=None, files=()):
    d = "Mods\\" + rel
    w(d + "\\manifest.txt", f"type={typ}\nid={mid or rel.split(chr(92))[-1]}\nname={name}\nauthor={author}\nversion={version}\n{more}")
    if main: w(d + "\\" + main)
    if not on: w(d + "\\disabled", "")
    for f in files: w(d + "\\" + f)
    return d


def run(*a, **env):
    # what the launcher is given lies in this test's own work folder, and really there (no link on the way)
    for p in a[1:]:
        q = os.path.realpath(p)
        if not (q + os.sep).lower().startswith(os.path.realpath(work).lower() + os.sep) or not os.path.isfile(MARK):
            sys.exit(f"refused: {p} is not in this test's work folder")
    e = dict(os.environ, SVR2011_TEST_JUNK_BIN="0", SVR2011_TEST_JUNK_WORK=work, SVR2011_TEST_BACKSTAGE_MODS="1", SVR2011_TEST_JUNK_SHIPPED=os.path.join(work, "shipped.txt"))
    for k, v in env.items():
        if v is None: e.pop(k, None)
        else: e[k] = v
    r = subprocess.run([exe, *a], capture_output=True, env=e, timeout=60)
    return r.returncode, r.stdout.decode("utf-8", "replace").replace("\r\n", "\n")


def listed(text):
    out = {}
    for l in text.split("\n"):
        t = l.split("\t")
        if len(t) == 6 and t[0].isdigit(): out[os.path.relpath(t[3], G).lower()] = (int(t[0]), t[1] == "ticked", t[5])
    return out


def check(ok, what):
    global bad
    if not ok: bad += 1
    print(("PASS " if ok else "FAIL ") + what)


def tree(root):
    out = set()
    for dp, dn, fn in os.walk(root):
        for d in list(dn):
            p = os.path.join(dp, d)
            if os.path.isjunction(p): dn.remove(d); out.add(os.path.relpath(p, root).lower() + " ->")
            else: out.add(os.path.relpath(p, root).lower())
        out |= {os.path.relpath(os.path.join(dp, f), root).lower() for f in fn}
    return out


def clear():
    if os.path.isdir(work):
        if os.listdir(work) and not os.path.isfile(MARK): sys.exit(f"{work} isn't this test's: not touched")
        for dp, dn, fn in os.walk(work):
            for d in list(dn):
                if os.path.isjunction(os.path.join(dp, d)): os.rmdir(os.path.join(dp, d)); dn.remove(d)
        shutil.rmtree(work)
    os.makedirs(G)
    open(MARK, "w").close()


want = {}   # path -> (group, ticked); None: must not be listed
clear()
w(".svr2011_test", "")
w("svr2011.exe"); w("svr2011.toml"); w("launcher.ini")
w("release_files.txt", f"SvR2011 release {VERSION}\n1\t00\tsvr2011.exe\n1\t00\tnative_shaders/pack.bin\n1\t00\tSvR2011 Updater.exe\n1\t00\tstill.txt\n")
w("native_shaders\\pack.bin")
os.makedirs(os.path.join(work, "outside"))
w("outside\\ch.pac", root=work); w("outside\\precious.txt", root=work)

# 1 older copies
want[mod("Superstars\\old_off", "Old Star", "1.9", mid="star")] = (1, True)
want[mod("Superstars\\new_on", "Old Star", "1.10", on=True, mid="star")] = None
want[mod("Superstars\\used_old", "Used", "1.0", on=True, mid="used")] = None               # the older one in use stays
want[mod("Superstars\\used_new", "Used", "2.0", mid="used")] = (6, False)
want[mod("Superstars\\twin", "Twin", "1.0", author="Bob", mid="star")] = (6, False)          # another author's: another mod
want[mod("Superstars\\same_a", "Same", "1.0", mid="same")] = (6, False)                     # the same version twice
want[mod("Superstars\\same_b", "Same", "1.0", mid="same", on=True)] = None
want[mod("Superstars\\maker_old", "Mine", "1.0", mid="mine", files=[".mm_project.txt"])] = (6, False)
want[mod("Superstars\\maker_new", "Mine", "2.0", mid="mine", on=True)] = None
want[mod("Superstars\\near_old", "Near", "1.0", mid="near")] = (6, False)                   # the newer one can't be used here
want[mod("Superstars\\near_new", "Near", "2.0", mid="near", on=True, more="needs=99.0.0\n")] = (7, False)
# unknown files, links, no manifest
want[mod("Superstars\\photo_old", "Photo", "1.0", mid="photo", files=["family.jpg"])] = None
want[mod("Superstars\\photo_new", "Photo", "2.0", mid="photo", on=True)] = None
want[mod("Superstars\\named", "Named", files=["face.png"], more="picture=face.png\n")] = (6, False)
want[mod("Superstars\\linked", "Linked", "1.0", mid="link")] = None
subprocess.run(["cmd", "/c", "mklink", "/J", os.path.join(G, "Mods\\Superstars\\linked\\sub"), os.path.join(work, "outside")], capture_output=True, check=True)
subprocess.run(["cmd", "/c", "mklink", "/J", os.path.join(G, "Mods\\Superstars\\jump"), os.path.join(work, "outside")], capture_output=True, check=True)
want["Mods\\Superstars\\jump"] = None
w("Mods\\Superstars\\nomani\\ch.pac"); w("Mods\\Superstars\\nomani\\disabled"); want["Mods\\Superstars\\nomani"] = None
w("Mods\\Superstars\\slots.txt", "old_off\t300\nnew_on\t301\nused_new\t302\n"); want["Mods\\Superstars\\slots.txt"] = None
# match types: never
want[mod("MatchTypes\\cage", "Cage", typ="matchtype", main=None)] = None
w("Mods\\MatchTypes\\lone\\disabled", ""); want["Mods\\MatchTypes\\lone"] = None
# 7 can't be used
want[mod("Arenas\\nopac", "No Pac", typ="arena", main=None, on=True)] = (7, False)
want[mod("Backstage\\oldroom", "Old Room", typ="backstage", main="arena.pac", on=True, more="needs=2.1.0\nhctp=30\n")] = (7, False)
w("Mods\\Backstage\\weapons\\weapon.pac"); want["Mods\\Backstage\\weapons"] = None
# 6 bundled, with a file only its record knows
want[mod("Media\\bund", "Bund", typ="media", main=None, files=["odd.xyz"])] = (6, False)
w("Mods\\.bundled_state", "\ufeff# x\nB\tbund.svrmod\t1.0\tMedia\\bund\ton\nF\tbund.svrmod\todd.xyz\t1\t1\t1\n"); want["Mods\\.bundled_state"] = None
want[mod("Media\\odd", "Odd", typ="media", main=None, files=["odd.xyz"])] = None
# 2 leftovers
w("Mods\\.incoming\\a\\anything.zzz"); want["Mods\\.incoming"] = (2, True)
w("Mods\\.compare\\b.txt"); want["Mods\\.compare"] = (2, True)
for f, t in ((".old\\Superstars-new_on-0", (2, True)), (".old\\Superstars-gone-0", None), (".old\\strange", None)):
    w(f"Mods\\{f}\\manifest.txt", "type=superstar\nid=x\nname=x\n"); w(f"Mods\\{f}\\ch.pac"); want["Mods\\" + f] = t
w("Mods\\Superstars\\.new_on.new\\ch.pac"); want["Mods\\Superstars\\.new_on.new"] = (2, True)
w("Mods\\Superstars\\.new_on.old\\ch.pac"); want["Mods\\Superstars\\.new_on.old"] = (2, True)
w("Mods\\Superstars\\.lost.old\\ch.pac"); want["Mods\\Superstars\\.lost.old"] = None
w("Mods\\Superstars\\.used_old.old\\.mm_project.txt"); want["Mods\\Superstars\\.used_old.old"] = (2, False)
w("Mods\\Superstars\\new_on\\manifest.new"); want["Mods\\Superstars\\new_on\\manifest.new"] = (2, True)
w("Mods\\Signs\\ghost\\disabled", ""); want["Mods\\Signs\\ghost"] = (2, True)
D = "Tools\\.downloads\\"
for f, t in (("discovery_12.part", (2, True)), ("discovery_12.part.tag", (2, True)), ("discovery.svrmod", (2, True)), ("svr2011-setup-1.zip", (2, True)),
             ("svr2011-setup-ffmpeg.zip", (2, True)), ("discovery_x.part", None), ("mine.zip", None),
             ("SvR2011-PC-v2.2.9.zip", (4, True)), (f"SvR2011-PC-v{VERSION}.zip", None), ("SvR2011-PC-v99.0.zip", None),
             ("SvR2011-PC-v2.2.8.zip.part", (4, True)), ("SvR2011-PC-vX.zip", None)):
    w(D + f); want[D + f] = t
w(D + "svr2011-update\\files\\a.exe"); want[D + "svr2011-update"] = (4, True)
w("Reports\\.upload\\match.zip"); want["Reports\\.upload\\match.zip"] = (2, True)
w("Reports\\.upload\\" + "a" * 64 + ".zip"); want["Reports\\.upload\\" + "a" * 64 + ".zip"] = (2, True)
w("Reports\\.upload\\notes.zip"); want["Reports\\.upload\\notes.zip"] = None
w("UserData\\OnlineMods\\Superstars\\guest@1a2b\\ch.pac"); want["UserData\\OnlineMods\\Superstars\\guest@1a2b"] = (2, True)
w("UserData\\cache\\native_pipelines.list.tmp"); want["UserData\\cache\\native_pipelines.list.tmp"] = (2, True)
w("UserData\\cache\\shaders\\shareable\\5451085D.xsh"); w("UserData\\cache\\native_d3d12_pipelines.bin")
w("Mods\\ArenaOverlay\\deep\\x.pac.part"); want["Mods\\ArenaOverlay\\deep\\x.pac.part"] = (2, True)
w("Mods\\ArenaOverlay\\deep\\x.pac")
# 3 shipped
ship = []
def shipped(rel, data, changed=False, version="1.0.0"):
    ship.append(f"{rel}|{len(data)}|{zlib.crc32(data.encode()):08x}|{version}")
    w(rel, data[:-1] + "!" if changed else data)
shipped("old\\gone.txt", "shipped"); want["old\\gone.txt"] = (3, True)
shipped("old2\\changed.txt", "shipped", True); want["old2\\changed.txt"] = None
shipped("still.txt", "current"); want["still.txt"] = None
shipped("Saves\\bad.txt", "never"); want["Saves\\bad.txt"] = None
shipped("..\\outside\\precious.txt", "x"); w("outside\\precious.txt", root=work)
for i in range(7): shipped(f"native_shaders\\{i}.dxil", f"shader {i}")
want["native_shaders"] = (3, True)
open(os.path.join(work, "shipped.txt"), "w").write("\n".join(ship) + "\n")
# 4 programs
w("svr2011.exe.old"); want["svr2011.exe.old"] = (4, True)
w("other.exe.old"); want["other.exe.old"] = None
w("SvR2011 Updater.exe.new"); want["SvR2011 Updater.exe.new"] = None
# 5 logs: an open report sent 60 days ago; 8 old games, one with two parts, one new
for n, days in ((1, 90), (2, 80), (3, 70), (4, 65), (5, 61), (6, 59), (7, 50), (8, 5)): w(f"logs\\svr2011_{n}.log", days=days)
w("logs\\svr2011_1.2.log", days=91); w("logs\\svr2011_8.2.log", days=60)
for n in (1, "1.2", 2, 7): want[f"logs\\svr2011_{n}.log"] = (5, True)
for n in (3, 4, 5, 6, 8, "8.2"): want[f"logs\\svr2011_{n}.log"] = None
w("logs\\updater.log", days=300); want["logs\\updater.log"] = None
w("logs\\matches\\m1\\match.json", days=300); want["logs\\matches"] = None
w("logs\\svr2011_note.log", days=300); want["logs\\svr2011_note.log"] = None
w("logs\\matchbox_1.txt", days=300); want["logs\\matchbox_1.txt"] = None   # (the only one: the newest)
for s, d in (("a", 100), ("b", 99), ("c", 98), ("d", 97), ("e", 45), ("f", 40)):
    w(f"UserData\\crashes\\crash_{s}.dmp", days=d); w(f"UserData\\crashes\\crash_{s}.txt", days=d)
for s, t in (("a", (5, True)), ("b", None), ("c", None), ("d", None), ("e", None), ("f", None)):
    want[f"UserData\\crashes\\crash_{s}.dmp"] = want[f"UserData\\crashes\\crash_{s}.txt"] = t
w("UserData\\reports.json", '[\n{"id":"abc","secret":"s","date":"%s","app":"launcher","problem":"p","what":"w"}\n]\n' % time.strftime("%Y-%m-%d %H:%M", time.localtime(now - 60 * DAY)))
want["UserData\\reports.json"] = None
# 8 backups
w("Mods\\.backup\\Media-bund-20260101-101010\\manifest.txt"); want["Mods\\.backup\\Media-bund-20260101-101010"] = (8, False)
w("Mods\\.backup\\mine\\manifest.txt"); want["Mods\\.backup\\mine"] = None
# the player's
players = []
for p in ("Saves\\save.dat", "Saves\\x.tmp", "SaveBackups\\b\\save.dat", "Music\\song.mp3", "Sounds\\bell.wav", "Custom Movies\\m.bik", "Texture Packs\\t.dds", "Screenshots\\s.png",
          "Mods\\StockLooks\\l.dds", "photo.tmp", "notes.old", "my_mod.svrmod", "Mods\\my_mod.svrmod", "Mods\\Superstars\\my_mod.svrmod",
          "Bundled Mods\\my_mod.svrmod", D + "my_mod.svrmod", "Music\\half.part", "Sounds\\x.tmp", "Music\\x.tmp", "Custom Movies\\m.mp4.part", "UserData\\Saves\\s.tmp",
          "UserData\\0000000000000000\\s.tmp"): w(p, days=400); players.append("game\\" + p.lower())
in_use = [r"mods\superstars\new_on", r"mods\superstars\used_old", r"mods\superstars\same_b", r"mods\superstars\maker_new", r"mods\superstars\photo_new"]

if "--only-make" in sys.argv: sys.exit(0)   # (the folder for a picture: --capture junk)
before = tree(work)
code, text = run("--junk", G)
got = listed(text)
check(code == 0 and tree(work) == before, "--junk changes nothing")
for p, t in want.items():
    g = got.get(p.lower())
    check((g and g[:2]) == t if t else g is None, f"{p}: {'group %d%s' % (t[0], '' if t[1] else ', not ticked') if t else 'not listed'}" + ("" if (g and g[:2]) == t else f"   GOT {g}"))
known = {p.lower() for p, t in want.items() if t}
if "ON 0" in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "src", "backstage_switch.h"), encoding="utf-8").read():
    check("mods\\backstage\\oldroom" not in listed(run("--junk", G, SVR2011_TEST_BACKSTAGE_MODS=None)[1]), "a backstage mod isn't listed while backstage mods are off for everybody")
check(not set(got) - known, f"nothing else listed {sorted(set(got) - known) or ''}")
check(text.count("\nfile\t") == 7, "the row of loose shaders names its 7 files")
check("DELETED FOR GOOD" in text and "Recycle Bin" in text, "the question says deleted for good, before")
check("Mod Maker" in got.get("mods\\superstars\\maker_old", (0, 0, ""))[2], "the Mod Maker note")
check(got.get("mods\\media\\bund", (0, 0, ""))[2].endswith("comes with the port"), "the bundled mod's note")

# refused without the mark
os.remove(os.path.join(G, ".svr2011_test"))
code, _ = run("--junk-clean", G)
check(code == 2, "--junk-clean refuses a folder without the mark")
w(".svr2011_test", "")
O2 = os.path.join(work, "other"); os.makedirs(O2)   # a second work folder: the first game folder is outside it
open(os.path.join(O2, ".junk_test"), "w").close()
before = tree(work)
check(run("--junk-clean", G, SVR2011_TEST_JUNK_WORK=O2)[0] == 2, "--junk-clean refuses a game folder outside the work folder")
check(run("--junk-clean", G, SVR2011_TEST_JUNK_WORK=None)[0] == 2, "--junk-clean refuses without a work folder")
check(run("--junk-clean", G, SVR2011_TEST_JUNK_WORK=os.path.join(work, "outside"))[0] == 2, "--junk-clean refuses a work folder without the test's mark")
check(tree(work) == before, "a refused run changes nothing")

# held: one file open without sharing deletes
import ctypes
k = ctypes.WinDLL("kernel32", use_last_error=True)
k.CreateFileW.restype = ctypes.c_void_p
held = k.CreateFileW(os.path.join(G, D + "discovery.svrmod"), 0x80000000, 1, None, 3, 0, None)
before = tree(work)
code, text = run("--junk-clean", G)
k.CloseHandle(ctypes.c_void_p(held))
after = tree(work)
gone = before - after
tick = {p.lower() for p, t in want.items() if t and t[1]}
exp = set()
for p in tick - {(D + "discovery.svrmod").lower()}:
    pre = "game\\" + p
    if p == "native_shaders": exp |= {f"game\\native_shaders\\{i}.dxil" for i in range(7)}
    else: exp |= {x for x in before if x == pre or x.startswith(pre + "\\")}
exp.add("game\\old")   # the release's folder, empty now
check(gone == exp, f"exactly the ticked things are gone  too many {sorted(gone - exp)}  too few {sorted(exp - gone)}")
check(all(p in after for p in players), f"every file of the player's is still there ({len(players)}: saves, music, movies, textures, .svrmod files)")
check(all("game\\" + m + f in after for m in in_use for f in ("", "\\manifest.txt", "\\ch.pac")), "every mod in use is still there, whole")
check(after - before <= {"game\\logs\\updater.log"}, f"nothing new made {sorted(after - before)}")
check("stayed 1 (" in text, "the held file stayed and is said")
check(open(os.path.join(G, "Mods\\Superstars\\slots.txt")).read() == "new_on\t301\nused_new\t302\n", "the removed superstar's number is given back")
check(os.path.isfile(os.path.join(work, "outside\\precious.txt")), "what a link points at is untouched")
check("junk files" in open(os.path.join(G, "logs\\updater.log"), encoding="utf-8", errors="replace").read(), "updater.log says what went")

# another version's file list: group 3 empty
shipped("late.txt", "late"); open(os.path.join(work, "shipped.txt"), "w").write("\n".join(ship) + "\n")
check("late.txt" in listed(run("--junk", G)[1]), "a shipped file is listed")
r = os.path.join(G, "release_files.txt"); keep = open(r).read(); open(r, "w").write(keep.replace(VERSION, "9.9.9"))
check("late.txt" not in listed(run("--junk", G)[1]), "not with another version's release_files.txt")
os.remove(r)
check("late.txt" not in listed(run("--junk", G)[1]), "not without release_files.txt")
open(r, "w").write(keep)

# a second look at the launcher's own folder
L = os.path.join(work, "launcher"); w(D + "SvR2011-PC-v1.0.zip", root=L); w("Mods\\.incoming\\x", root=L)
t = run("--junk", G, L)[1].lower()
check("launcher\\tools\\.downloads\\svr2011-pc-v1.0.zip" in t and "launcher\\mods" not in t, "the launcher's folder: its downloads, not its Mods")

# Mods\.old at a start (mods_tab.c olds_clear)
O = os.path.join(G, "Mods\\.old")
shutil.rmtree(O, ignore_errors=True)
os.makedirs(os.path.join(G, "Bundled Mods"), exist_ok=True)
def old(name, main="ch.pac", man=True, text="old"):
    if man: w(f"Mods\\.old\\{name}\\manifest.txt", f"type=superstar\nid=x\nname={text}\n")
    if main: w(f"Mods\\.old\\{name}\\{main}")
old("Superstars-new_on-0"); old("Superstars-lost-0", text="first"); old("Superstars-lost-1", text="second"); old("Superstars-half-0", main=None)
old("Superstars-removed-0", man=False); old("Superstars-nomani-0")
run("--bundled", G)
lost = os.path.join(G, "Mods\\Superstars\\lost\\manifest.txt")
check(os.path.isfile(lost) and "second" in open(lost).read(), ".old: the only copy is back in its place, the newest")
check(sorted(os.listdir(O)) == ["Superstars-half-0", "Superstars-nomani-0"] if os.path.isdir(O) else False, f".old: only what couldn't go back stays {os.listdir(O) if os.path.isdir(O) else ''}")
check("new_on" not in open(os.path.join(G, "Mods\\.install.log"), encoding="utf-8", errors="replace").read(), ".old: a replaced copy goes without a word")

# the launcher's own start: only its replaced programs' .old go (launcher.ini beside a copy of it names the folder)
S = os.path.join(work, "start"); w("SvR2011 Launcher.exe", open(exe, "rb").read(), root=S)
w("launcher.ini", "[Launcher]\r\nGameFolder=" + os.path.join(S, "g") + "\r\n", root=S)
for f in ("svr2011.exe", "svr2011.exe.old", "rexruntime.dll", "rexruntime.dll.old", "lost.exe.old", "notes.old", "save.dat.old", "save.dat", "x.old"):
    w("g\\" + f, root=S)
real, exe = exe, os.path.join(S, "SvR2011 Launcher.exe")
run("--junk", os.path.join(S, "g"))
exe = real
check(sorted(x for x in os.listdir(os.path.join(S, "g")) if x != "UserData") == sorted(["svr2011.exe", "rexruntime.dll", "lost.exe.old", "notes.old", "save.dat.old", "save.dat", "x.old"]),
      f"a start deletes only replaced programs' .old {sorted(os.listdir(os.path.join(S, 'g')))}")

if "--bin" in sys.argv:   # one small thing through the real bin, and out of it again
    B = os.path.join(work, "bin_game"); w(".svr2011_test", "", root=B); w(D + "discovery_77.part", "bin test", root=B)
    code, text = run("--junk-clean", B, SVR2011_TEST_JUNK_BIN=None)
    check("They go to the Recycle Bin" in text and "gone 1, stayed 0" in text, "the question says Recycle Bin")
    src = os.path.join(B, D + "discovery_77.part").lower(); hit = []
    rb = os.path.splitdrive(work)[0] + "\\$Recycle.Bin"
    for sid in os.listdir(rb):
        try: names = os.listdir(os.path.join(rb, sid))
        except OSError: continue
        for n in names:
            if n.startswith("$I"):
                b = open(os.path.join(rb, sid, n), "rb").read()
                if b[28:].decode("utf-16-le", "replace").rstrip("\0").lower() == src: hit.append(os.path.join(rb, sid, n))
    check(len(hit) == 1, "it is in the Recycle Bin, with the place it came from")
    for i in hit:
        r = os.path.join(os.path.dirname(i), "$R" + os.path.basename(i)[2:])
        check(open(r, "rb").read() == b"bin test", "its content is whole"); os.remove(r); os.remove(i)

print(f"{'FAILED ' + str(bad) if bad else 'ALL PASSED'}")
sys.exit(bad != 0)
