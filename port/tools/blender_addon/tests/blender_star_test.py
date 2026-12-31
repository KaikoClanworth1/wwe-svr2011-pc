# blender -b --factory-startup --python blender_star_test.py -- <work folder> <port>,<code>
# The add-on's superstar check and send inside a hidden Blender, against a running Mod Maker (started with
# SVR2011_TEST_BLENDER_LINK=<port>,<code>). The avatar is made here: a block figure on a skeleton with the usual
# humanoid bone names, with three shape keys (one of them under a name the Mod Maker does not know, picked by hand).
import os
import sys
import time

import bpy

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, ".."))
argv = sys.argv[sys.argv.index("--") + 1:]
port, code = argv[1].split(",")

import svr2011_companion
from svr2011_companion import core, faces, star

svr2011_companion.register()
bad = 0


def check(name, ok, note=""):
    global bad
    bad += not ok
    print("CHECK %s %s %s" % ("PASS" if ok else "FAIL", name, note))
    sys.stdout.flush()


def pump_until(test, seconds=60):
    end = time.time() + seconds
    while not test() and time.time() < end:
        core.link.pump()
        time.sleep(0.05)
    return test()


# bone: (parent, head, tail) in metres, Z up, facing -Y
B = {"Hips": (None, (0, 0, 1.0), (0, 0, 1.1)), "Spine": ("Hips", (0, 0, 1.1), (0, 0, 1.25)),
     "Chest": ("Spine", (0, 0, 1.25), (0, 0, 1.45)), "Neck": ("Chest", (0, 0, 1.45), (0, 0, 1.55)),
     "Head": ("Neck", (0, 0, 1.55), (0, 0, 1.75))}
for s, x in (("Left", 1), ("Right", -1)):
    B["%sShoulder" % s] = ("Chest", (0.03 * x, 0, 1.42), (0.15 * x, 0, 1.42))
    B["%sUpperArm" % s] = ("%sShoulder" % s, (0.15 * x, 0, 1.42), (0.42 * x, 0, 1.42))
    B["%sLowerArm" % s] = ("%sUpperArm" % s, (0.42 * x, 0, 1.42), (0.66 * x, 0, 1.42))
    B["%sHand" % s] = ("%sLowerArm" % s, (0.66 * x, 0, 1.42), (0.75 * x, 0, 1.42))
    B["%sUpperLeg" % s] = ("Hips", (0.09 * x, 0, 0.98), (0.09 * x, 0, 0.52))
    B["%sLowerLeg" % s] = ("%sUpperLeg" % s, (0.09 * x, 0, 0.52), (0.09 * x, 0, 0.08))
    B["%sFoot" % s] = ("%sLowerLeg" % s, (0.09 * x, 0, 0.08), (0.09 * x, -0.15, 0.0))

arm_data = bpy.data.armatures.new("Armature")
arm = bpy.data.objects.new("Armature", arm_data)
bpy.context.scene.collection.objects.link(arm)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode='EDIT')
for name, (parent, head, tail) in B.items():
    eb = arm_data.edit_bones.new(name)
    eb.head, eb.tail = head, tail
    if parent:
        eb.parent = arm_data.edit_bones[parent]
bpy.ops.object.mode_set(mode='OBJECT')

# the body: one box around each bone, every vertex wholly on that bone
verts, faces_, owner = [], [], []
for name, (parent, head, tail) in B.items():
    r = 0.09 if name in ("Hips", "Spine", "Chest", "Head") else 0.04
    lo = [min(head[i], tail[i]) - r for i in range(3)]
    hi = [max(head[i], tail[i]) + r for i in range(3)]
    n = len(verts)
    verts += [(x, y, z) for z in (lo[2], hi[2]) for y in (lo[1], hi[1]) for x in (lo[0], hi[0])]
    faces_ += [tuple(n + i for i in f) for f in ((0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5))]
    owner += [name] * 8
mesh = bpy.data.meshes.new("Body")
mesh.from_pydata(verts, [], faces_)
mesh.update()
body = bpy.data.objects.new("Body", mesh)
bpy.context.scene.collection.objects.link(body)
for name in B:
    body.vertex_groups.new(name=name)
for i, name in enumerate(owner):
    body.vertex_groups[name].add([i], 1.0, 'REPLACE')
body.parent = arm
body.modifiers.new("Armature", 'ARMATURE').object = arm
mat = bpy.data.materials.new("Skin")
mesh.materials.append(mat)
mesh.uv_layers.new(name="UVMap")

head_v = [i for i, name in enumerate(owner) if name == "Head"]
body.shape_key_add(name="Basis")
for key, pick, dz in (("MyMouth", head_v[:4], -0.03), ("eyeBlinkLeft", head_v[5:6], -0.01), ("eyeBlinkRight", head_v[4:5], -0.01),
                      ("Smile", head_v[6:7], 0.01)):
    k = body.shape_key_add(name=key)
    for i in pick:
        k.data[i].co.z += dz

bpy.context.view_layer.objects.active = arm
check("avatar found", star.avatar_objects()[0] == arm)
got = faces.found(faces.keyed_meshes(), bpy.context.scene)
check("face keys found by name", [g[0] for g in got] == [[], ["eyeBlinkLeft"], ["eyeBlinkRight"]], str(got))
bpy.context.scene.svr2011_face_jaw = "MyMouth"
got = faces.found(faces.keyed_meshes(), bpy.context.scene)
check("hand pick listed", got[0] == (["MyMouth"], True), str(got[0]))

core.link.connect(code, int(port), "test")
check("paired", core.link.connected)

status = lambda: bpy.context.window_manager.svr2011_status
star.check()
check("check answered", pump_until(lambda: status().startswith("Checked") or "could not" in status() or bool(core.issues), 90), status())
print("CHECK note summary:", core.summary[0])
for level, text, fix in core.issues:
    print("CHECK note issue %d: %s | %s" % (level, text, fix))
first = os.path.join(star.job["folder"], "model_1.fbx")
check("fbx in the job folder", os.path.isfile(first) and os.path.getsize(first) > 1000, first)
names = [k.name for k in body.data.shape_keys.key_blocks]
check("shape key names put back", names == ["Basis", "MyMouth", "eyeBlinkLeft", "eyeBlinkRight", "Smile"], str(names))
raw = open(first, "rb").read() if os.path.isfile(first) else b""
check("the pick went out as jawOpen", b"jawOpen" in raw and b"MyMouth" not in raw)

core.issues.clear()
bpy.context.window_manager.svr2011_status = ""
star.send()
check("send answered", pump_until(lambda: bool(status()), 90), status())
check("send taken", "Superstar page" in status(), status())
print("CHECK note summary:", core.summary[0])
for level, text, fix in core.issues:
    print("CHECK note issue %d: %s | %s" % (level, text, fix))
core.link.close()
print("RESULT", "FAIL" if bad else "PASS", bad)
sys.stdout.flush()
os._exit(1 if bad else 0)
