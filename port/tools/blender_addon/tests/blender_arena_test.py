# blender -b --factory-startup --python blender_arena_test.py -- <work folder> <port>,<code>
# The add-on's arena round trip inside a hidden Blender, against a running Mod Maker started with
# SVR2011_TEST_BLENDER_LINK=<port>,<code> and SVR2011_TEST_BLENDER_SEND=arena:<tile> (it sends arena.open itself).
# Sent back twice: first untouched (the Mod Maker must find nothing changed), then with one object moved, one new
# box and one new picture.
# With a third word "save:<file.svrmod>": only the edited send, then it waits for the Mod Maker's own test save
# (started with --test-edit-save <file.svrmod>, which saves the arena it got back as a mod and quits), so the saved
# arena's untouched textures can be compared with the game's.
import os
import sys
import time

import bpy
import mathutils

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, ".."))
argv = sys.argv[sys.argv.index("--") + 1:]
port, code = argv[1].split(",")
save = argv[2][5:] if len(argv) > 2 and argv[2].startswith("save:") else ""

import svr2011_companion
from svr2011_companion import arena, core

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


def notes():
    print("CHECK note status:", bpy.context.window_manager.svr2011_status)
    print("CHECK note summary:", core.summary[0])
    for level, text, fix in core.issues[:12]:
        print("CHECK note issue %d: %s | %s" % (level, text, fix))
    sys.stdout.flush()


status = lambda: bpy.context.window_manager.svr2011_status
core.link.connect(code, int(port), "test")
check("paired", core.link.connected)
t = time.time()
check("arena arrived", pump_until(lambda: bool(arena.job["name"]), 240), "%s after %d s" % (arena.job["title"], time.time() - t))
root = bpy.data.collections.get(arena.ROOT)
if root is None:
    print("RESULT FAIL", bad)
    sys.stdout.flush()
    os._exit(1)
for c in root.children:
    print("CHECK note collection %s: %d objects" % (c.name, len(c.objects)))
    pts = [ob.matrix_world @ mathutils.Vector(corner) for ob in c.objects if ob.type == 'MESH' for corner in ob.bound_box]
    if pts:
        print("CHECK note   it spans X %.1f..%.1f  Y %.1f..%.1f  Z %.1f..%.1f m" % (min(p.x for p in pts), max(p.x for p in pts), min(p.y for p in pts), max(p.y for p in pts), min(p.z for p in pts), max(p.z for p in pts)))
objs = [o for o in root.all_objects if o.type == 'MESH']
props = sorted({k for o in objs for k in o.keys() if k.startswith("svr_")})
print("CHECK note svr_ properties:", props)
check("every object has an svr_id", all("svr_id" in o.keys() for o in objs), "%d objects" % len(objs))
# the guide strip for the way to the ring (arena.open "stage": only with the project's own arena) - SVR2011_TEST_GUIDE
if os.environ.get("SVR2011_TEST_GUIDE"):
    guide = bpy.data.objects.get(arena.GUIDE_NAME)
    check("guide strip: there, locked, outside the arena's collections", guide is not None and guide.hide_select and guide.name not in root.all_objects,
          "" if guide is None else "Z %s m, Y %.1f..%.1f m" % (sorted({round(v.co.z, 2) for v in guide.data.vertices}), min(v.co.y for v in guide.data.vertices), max(v.co.y for v in guide.data.vertices)))
    if guide is not None:
        try:  # (a picture from the side: the strip in red over the entrance)
            mat = bpy.data.materials.new("guide_red")
            mat.diffuse_color = (1.0, 0.05, 0.05, 1.0)
            guide.data.materials.append(mat)
            guide.hide_render = False
            cam = bpy.data.objects.new("guide_cam", bpy.data.cameras.new("guide_cam"))
            bpy.context.scene.collection.objects.link(cam)
            cam.location = (-38.0, 14.0, 12.0)
            cam.rotation_euler = (1.25, 0.0, -1.5708)
            cam.data.lens = 22
            cam.data.clip_end = 500
            scene = bpy.context.scene
            scene.camera = cam
            scene.render.engine = 'BLENDER_WORKBENCH'
            scene.display.shading.color_type = 'MATERIAL'
            scene.render.resolution_x, scene.render.resolution_y = 960, 540
            scene.render.filepath = os.path.join(argv[0], "guide.png")
            bpy.ops.render.render(write_still=True)
            print("CHECK note picture", scene.render.filepath, os.path.isfile(scene.render.filepath))
        except Exception as e:  # noqa: BLE001 (the picture is an extra)
            print("CHECK note no picture:", e)
        guide.hide_render = True
        guide.data.materials.clear()
    halves = bpy.data.collections.get(arena.MIRRORED)
    n_halves = len(halves.objects) if halves else 0
    print("CHECK note mirrored halves: %d %s" % (n_halves, sorted(o.name for o in halves.objects)[:6] if halves else ""))
    if n_halves:
        check("mirrored halves: locked, outside the arena's collections, on the other side", all(o.hide_select and o.name not in root.all_objects for o in halves.objects) and
              all(abs((o.matrix_world @ mathutils.Vector(o.bound_box[0])).x + (bpy.data.objects[o["copy_of"]].matrix_world @ mathutils.Vector(o.bound_box[0])).x) < 0.01 for o in halves.objects))
        try:  # (a picture: both sides of the ring)
            scene = bpy.context.scene
            cam = scene.camera
            cam.location = (0.0, -17.0, 9.0)   # (from the hard camera's side, looking over the ring to the stage)
            cam.rotation_euler = (1.2, 0.0, 0.0)
            cam.data.lens = 18
            scene.display.shading.color_type = 'TEXTURE'
            scene.render.filepath = os.path.join(argv[0], "mirrored.png")
            bpy.ops.render.render(write_still=True)
            print("CHECK note picture", scene.render.filepath, os.path.isfile(scene.render.filepath))
        except Exception as e:  # noqa: BLE001
            print("CHECK note no picture:", e)
        # the stored half deleted: its copy goes too
        one = halves.objects[0]
        name = one.name
        one["copy_of"] = "a part that was deleted"  # (the arena itself stays whole for the round trip below)
        arena._drop_orphan_copies()
        check("a deleted part's mirrored copy goes too", name not in bpy.data.objects)
pics = len([i for i in bpy.data.images if i.size[0] > 0])
print("CHECK note pictures loaded:", pics, "vertices:", sum(len(o.data.vertices) for o in objs))

# 1: untouched
t = time.time()
if not save:
    arena.send_back()
check("untouched: answered", save or pump_until(lambda: "back in the Mod Maker" in status() or "could not" in status() or bool(core.issues), 240), "after %d s" % (time.time() - t))
check("untouched: taken", save or "back in the Mod Maker" in status(), status())
check("untouched: nothing changed", save or core.summary[0].startswith("0 models changed, 0 objects added, textures: 0 replaced, 0 added"), core.summary[0])
notes()

# 2: one object moved 1 m, one new box with a new picture
core.issues.clear()
bpy.context.window_manager.svr2011_status = ""
moved = max(objs, key=lambda o: len(o.data.vertices))
moved.location.x += 1.0
bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0, 0, 3.0))
box = bpy.context.object
for c in list(box.users_collection):
    c.objects.unlink(box)
bpy.data.collections[arena.NEW].objects.link(box)
img = bpy.data.images.new("test_new_picture", 16, 16)
img.pixels = [1.0, 0.2, 0.2, 1.0] * 256
mat = bpy.data.materials.new("TestNew")
mat.use_nodes = True
tex = mat.node_tree.nodes.new('ShaderNodeTexImage')
tex.image = img
bsdf = next(n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
box.data.materials.append(mat)
print("CHECK note moved:", moved.name, moved.get("svr_id"))
t = time.time()
arena.send_back()
check("edited: answered", pump_until(lambda: "back in the Mod Maker" in status() or "could not" in status() or bool(core.issues), 240), "after %d s" % (time.time() - t))
check("edited: taken", "back in the Mod Maker" in status(), status())
check("edited: the moved object named, no other", core.summary[0].endswith("Changed: " + moved.name), core.summary[0])
check("new picture saved in the job", os.path.isfile(os.path.join(arena.job["folder"], "textures", "test_new_picture.png")))
notes()

if save:
    end = time.time() + 150
    while not os.path.isfile(save + ".log") and time.time() < end:
        time.sleep(1)
    check("the Mod Maker saved the arena as a mod", os.path.isfile(save) and os.path.getsize(save) > 100000, "%s %d bytes" % (save, os.path.getsize(save) if os.path.isfile(save) else 0))
    print("RESULT", "FAIL" if bad else "PASS", bad)
    sys.stdout.flush()
    os._exit(1 if bad else 0)

# 3: the smallest change a person makes: one point of another object 2 mm aside, nothing else. It must count.
core.issues.clear()
bpy.context.window_manager.svr2011_status = ""
moved.location.x -= 1.0
bpy.data.objects.remove(box)
small = sorted((o for o in objs if o is not moved), key=lambda o: len(o.data.vertices))[len(objs) // 2]
local = small.matrix_world.inverted().to_3x3() @ __import__("mathutils").Vector((0.002, 0.0, 0.0))
small.data.vertices[0].co += local
small.data.update()
print("CHECK note one point moved 2 mm on:", small.name)
arena.send_back()
check("small move: answered", pump_until(lambda: "back in the Mod Maker" in status() or "could not" in status() or bool(core.issues), 240))
check("small move: counted as changed, and only that object", core.summary[0].endswith("Changed: " + small.name), core.summary[0])
core.link.close()
print("RESULT", "FAIL" if bad else "PASS", bad)
sys.stdout.flush()
os._exit(1 if bad else 0)
