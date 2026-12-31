# blender -b --factory-startup --python blender_weapon_test.py -- <work folder> [<port>,<code>]
# The add-on's weapon round trip inside a hidden Blender. With no <port>,<code>: against fake_modmaker.py, which
# writes a small template OBJ and checks the FBX that comes back. With them: against a running Mod Maker (started
# with SVR2011_TEST_BLENDER_LINK=<port>,<code>), which must send weapon.open itself (its test aid).
# With the word "launch" in their place: this Blender was started by the Mod Maker's own "Template to Blender" (its
# test aid SVR2011_TEST_BLENDER_OPEN), after start_session.py; it pairs with the port and code in its environment, as
# a real "Open Blender" does, and writes what it prints to <work folder>\open_test.txt too.
import os
import sys
import time

import bpy

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
sys.path.insert(0, os.path.join(here, ".."))
argv = sys.argv[sys.argv.index("--") + 1:]
work = argv[0]
launch = len(argv) > 1 and argv[1] == "launch"
real = argv[1].split(",") if len(argv) > 1 and not launch else None
os.makedirs(work, exist_ok=True)
if launch:
    class Tee:
        def __init__(self, a, b):
            self.a, self.b = a, b

        def write(self, s):
            self.a.write(s), self.b.write(s), self.b.flush()

        def flush(self):
            self.a.flush()
    sys.stdout = Tee(sys.stdout, open(os.path.join(work, "open_test.txt"), "w", encoding="utf-8"))

import svr2011_companion
from svr2011_companion import core, weapon

if not launch:  # (start_session.py has done it)
    svr2011_companion.register()
bad = 0


def check(name, ok, note=""):
    global bad
    bad += not ok
    print("CHECK %s %s %s" % ("PASS" if ok else "FAIL", name, note))


def pump_until(test, seconds=20):
    end = time.time() + seconds
    while not test() and time.time() < end:
        core.link.pump()
        time.sleep(0.05)
    return test()


got = []
if launch:
    check("started by the Mod Maker: port and code in the environment", os.environ.get("SVR2011_LINK_PORT", "").isdigit() and len(os.environ.get("SVR2011_LINK_CODE", "")) >= 32)
    check("start_session.py loaded the add-on", hasattr(bpy.types, "SVR2011_PT_link") or hasattr(bpy.types.WindowManager, "svr2011_status"))
    svr2011_companion._from_mod_maker()  # (what the add-on's timer does half a second after a windowed start)
    real = ["", ""]
elif real:
    core.link.connect(real[1], int(real[0]), "test")
else:
    from fake_modmaker import FakeModMaker
    fake = FakeModMaker("ABC234")
    job = os.path.join(work, "weapon_1")
    os.makedirs(job, exist_ok=True)
    with open(os.path.join(job, "template.obj"), "w") as f:  # a stick 1.2 m long
        f.write("v -0.02 0 -0.02\nv 0.02 0 -0.02\nv 0.02 0 0.02\nv -0.02 0 0.02\nv -0.02 1.2 -0.02\nv 0.02 1.2 -0.02\nv 0.02 1.2 0.02\nv -0.02 1.2 0.02\n"
                "f 1 2 3 4\nf 5 8 7 6\nf 1 5 6 2\nf 2 6 7 3\nf 3 7 8 4\nf 4 8 5 1\n")

    def take(a):
        got.append(a)
        path = os.path.join(job, a.get("model", ""))
        return {"made": os.path.isfile(path), "summary": "%d bytes" % (os.path.getsize(path) if os.path.isfile(path) else 0),
                "issues": [{"level": 1, "text": "A test warning.", "fix": "Nothing to do."}]}
    fake.on("weapon.return", take)
    core.link.connect("ABC234", fake.port, "test")
    fake.send("weapon.open", {"job": "weapon_1", "folder": job, "model": "template.obj", "name": "Kendo Stick"})
check("paired", core.link.connected)
check("template arrived", pump_until(lambda: bool(weapon.job["name"])), weapon.job["like"])
template = bpy.data.collections.get(weapon.TEMPLATE)
check("template in its collection", template is not None and len(template.objects) >= 1 and all(o.hide_select for o in template.objects))
if template and template.objects:
    dims = [max(o.dimensions) for o in template.objects]
    print("CHECK note template longest side m", round(max(dims), 3))

# nothing of the user's yet: refused in plain words
try:
    weapon.send_back()
    check("empty send refused", False)
except svr2011_companion.wire.LinkError as e:
    check("empty send refused", True, str(e))

# the user's weapon: a cone in "yours"
bpy.ops.mesh.primitive_cone_add(radius1=0.05, depth=1.0, location=(0, 0, 0.5))
cone = bpy.context.object
for c in list(cone.users_collection):
    c.objects.unlink(cone)
core.collection(weapon.MINE).objects.link(cone)
weapon.send_back()
check("answer shown", pump_until(lambda: "Weapons page" in bpy.context.window_manager.svr2011_status or bool(core.issues)), bpy.context.window_manager.svr2011_status)
sent = os.path.join(weapon.job["folder"], "weapon_1.fbx")
check("fbx written in the job folder", os.path.isfile(sent) and os.path.getsize(sent) > 1000, sent)
print("CHECK note summary", core.summary[0], "issues", core.issues)
if not real:
    check("the Mod Maker side got the request", got == [{"job": "weapon_1", "model": "weapon_1.fbx"}], str(got))
    check("template not sent", b"template" not in open(sent, "rb").read())
core.link.close()
print("RESULT", "FAIL" if bad else "PASS", bad)
sys.stdout.flush()
os._exit(1 if bad else 0)
