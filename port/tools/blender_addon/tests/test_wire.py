# python test_wire.py [<port>,<code>]
# The add-on's link code (wire.py), outside Blender. With no argument: against fake_modmaker.py. With <port>,<code>:
# against a running Mod Maker started with SVR2011_TEST_BLENDER_LINK=<port>,<code> (the real listener).
import os
import socket
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fake_modmaker import FakeModMaker, wire

real = sys.argv[1].split(",") if len(sys.argv) > 1 else None
fake = None
if real:
    port, code = int(real[0]), real[1]
else:
    fake = FakeModMaker("ABC234")
    fake.on("job.new", lambda a: {"job": a.get("kind", "") + "_1", "folder": "x"})
    port, code = fake.port, "ABC234"
bad = 0


def check(name, ok, note=""):
    global bad
    bad += not ok
    print("%s %s %s" % ("PASS" if ok else "FAIL", name, note))


def pump_until(link, box, seconds=5):
    end = time.time() + seconds
    while not box and time.time() < end:
        link.pump()
        time.sleep(0.02)


# 1 a browser-style opening gets no answer and no service
s = socket.create_connection((wire.HOST, port), timeout=3)
s.sendall(b"POST / HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 2\r\n\r\n{}")
s.settimeout(12)
try:
    got = s.recv(100)
except OSError:
    got = b""
check("http refused", got == b"", repr(got[:20]))
s.close()

# 2 a request before pairing ends the connection
s = socket.create_connection((wire.HOST, port), timeout=3)
wire._send_frame(s, {"id": 1, "req": "job.new", "args": {"kind": "weapon"}})
s.settimeout(12)
try:
    got = s.recv(100)
except OSError:
    got = b""
check("unpaired request refused", got == b"", repr(got[:20]))
s.close()

# 3 the wrong code
link = wire.Link()
try:
    link.connect("ZZZZZZ", port)
    check("wrong code refused", False)
except wire.LinkError as e:
    check("wrong code refused", not link.connected, str(e))

# 4 the right code (typed in lower case), then a request and its answer
link.connect(code.lower(), port, "test")
check("paired", link.connected)
box = []
link.request("job.new", {"kind": "weapon"}, lambda ok, a: box.append((ok, a)))
pump_until(link, box)
check("job.new answered", bool(box) and box[0][0] and str(box[0][1].get("job", "")).startswith("weapon_"), str(box[:1]))
box = []
link.request("no.such", {}, lambda ok, a: box.append((ok, a)))
pump_until(link, box)
check("unknown request refused", bool(box) and not box[0][0], str(box[:1]))
box = []
link.request("job.new", {"kind": "..\\x"}, lambda ok, a: box.append((ok, a)))
pump_until(link, box)
check("bad job kind refused", bool(box) and (not box[0][0] or fake is not None), str(box[:1]))

# 5 a request from the Mod Maker's side reaches the add-on's table (fake only: the app sends its own from its pages)
if fake:
    seen = []
    link.on("status", lambda a: seen.append(a) or {"heard": True})
    fake.send("status", {"text": "hello"})
    pump_until(link, seen)
    check("request from the Mod Maker handled", seen == [{"text": "hello"}])

# 6 file names stay in the job folder
check("safe_name", wire.safe_name("textures/a.png") and not wire.safe_name("..\\a") and not wire.safe_name("C:\\a") and not wire.safe_name("/a") and not wire.safe_name("a/../../b")
      and not wire.safe_name("CON") and not wire.safe_name("x/nul.txt") and not wire.safe_name("a.fbx:s") and not wire.safe_name("PROGRA~1/a") and not wire.safe_name("com1.obj") and not wire.safe_name("a.fbx."))
here = os.path.dirname(os.path.abspath(__file__))
check("inside", bool(wire.inside(here, "test_wire.py")) and not wire.inside(here, "../start_session.py") and not wire.inside(here, "nul"))
link.close()
print("RESULT", "FAIL" if bad else "PASS", bad)
sys.exit(1 if bad else 0)
