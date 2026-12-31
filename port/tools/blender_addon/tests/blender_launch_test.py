# blender -b --factory-startup --python blender_launch_test.py -- <work folder> <template.fbx> <my model.fbx> [<port>,<code> template|edit]
# The Superstar page's "Launch in Blender" and "Send model to Blender" inside a hidden Blender.
# With no <port>,<code>: against fake_modmaker.py, which sends star.open itself (<template.fbx>: any FBX the Mod
# Maker exported from a game model; it is not in the repo). With them: against a running Mod Maker started with
# SVR2011_TEST_BLENDER_LINK=<port>,<code> and SVR2011_TEST_BLENDER_SEND=star:template or star:edit
# (the last word edit2: an object added in Blender, and a second trip - with SVR2011_TEST_BLENDER_TRIPS=2).
import os
import shutil
import sys
import time

import bpy

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
sys.path.insert(0, os.environ.get("SVR2011_TEST_ADDON") or os.path.join(here, ".."))  # (the add-on of a packed Mod Maker: its blender_addon folder)
argv = sys.argv[sys.argv.index("--") + 1:]
work, template_fbx, my_fbx = argv[0], argv[1], argv[2]
real = argv[3].split(",") if len(argv) > 3 else None
real_mode = argv[4] if len(argv) > 4 else "template"
made_fbx = os.environ.get("TEST_MADE_FBX", template_fbx)  # (with the stand-in: a made model's export, in pieces)
os.makedirs(work, exist_ok=True)

import svr2011_companion
from svr2011_companion import core, star

svr2011_companion.register()
print("CHECK note add-on from", os.path.dirname(svr2011_companion.__file__))
bad = 0


def check(name, ok, note=""):
    global bad
    bad += not ok
    print("CHECK %s %s %s" % ("PASS" if ok else "FAIL", name, note))


def pump_until(test, seconds=40):
    end = time.time() + seconds
    while not test() and time.time() < end:
        core.link.pump()
        time.sleep(0.05)
    return test()


def press(op, **kw):
    try:
        return next(iter(op(**kw)))
    except RuntimeError as e:
        return "ERROR " + str(e).strip().splitlines()[0]


def status():
    return bpy.context.window_manager.svr2011_status


def send_patiently():
    """Send back; while the Mod Maker says it is busy (fitting entrance gear, a Make), wait and send again."""
    r = ""
    for _ in range(14):
        bpy.context.window_manager.svr2011_status = ""
        r = press(bpy.ops.svr2011.star_send)
        pump_until(lambda: "making your model again" in status() or "busy" in status() or "Superstar page" in status() or bool(core.issues))
        if "busy" not in status():
            break
        print("CHECK note the Mod Maker was busy, said in words: %s" % status())
        time.sleep(5)
    return r


got = []
fake = None
if real:
    core.link.connect(real[1], int(real[0]), "test")
else:
    from fake_modmaker import FakeModMaker
    fake = FakeModMaker("ABC234")

    def take(a):
        got.append(a)
        path = os.path.join(work, a.get("job", ""), a.get("model", ""))
        return {"kept": "", "again": 1 if a.get("job") == "star_2" else 0, "bytes": os.path.getsize(path) if os.path.isfile(path) else 0}
    fake.on("star.send", take)
    fake.on("star.check", lambda a: {"issues": [], "rig": "test", "summary": "checked"})
    core.link.connect("ABC234", fake.port, "test")


def open_job(n, mode):
    job = os.path.join(work, "star_%d" % n)
    shutil.rmtree(job, ignore_errors=True)
    os.makedirs(job)
    name = "template.fbx" if mode == "template" else "model.fbx"
    src = made_fbx if mode == "edit" else template_fbx
    shutil.copy(src, os.path.join(job, name))
    tex = os.path.join(os.path.dirname(src), "textures")
    if os.path.isdir(tex):
        shutil.copytree(tex, os.path.join(job, "textures"))
    fake.send("star.open", {"job": "star_%d" % n, "folder": job, "model": name, "name": "The Rock", "mode": mode})


check("paired", core.link.connected)
# as in a Blender the Mod Maker has just started: its start scene (cube, camera, light) must be gone before the model
os.environ.setdefault("SVR2011_LINK_CODE", "TEST")
start = [o.name for o in bpy.context.scene.objects]

if not real or real_mode == "template":
    # ---- Launch in Blender: the template, my model beside it, the heights, Send back
    if fake:
        open_job(1, "template")
    check("template arrived", pump_until(lambda: star.job["mode"] == "template"), status())
    t = bpy.data.collections.get(star.TEMPLATE)
    tobs = list(t.all_objects) if t else []
    check("template in one collection, rigged, locked", t is not None and any(o.type == 'ARMATURE' for o in tobs) and
          any(o.type == 'MESH' and o.find_armature() is not None for o in tobs) and all(o.hide_select for o in tobs),
          "%d objects" % len(tobs))
    check("the start scene was emptied first", bool(start) and not any(n in bpy.data.objects for n in start), "%s gone" % ", ".join(start))
    check("template's height is a person's", 1.4 < star.job["height"] < 2.3, "%.3f m" % star.job["height"])
    if star.my_height() > 0:  # (the Mod Maker sent the page's own model along: "mine")
        check("my model came in beside the template by itself", "Yours is" in status(), status())
    else:
        r = press(bpy.ops.svr2011.star_send)
        check("Send back with no model of mine is refused in words", r != "FINISHED", status())
        r = press(bpy.ops.svr2011.star_import, filepath=os.path.join(work, "nothing.fbx"))
        check("Import of a missing file is refused in words", r != "FINISHED", status())
        r = press(bpy.ops.svr2011.star_import, filepath=my_fbx)
        check("Import my model", r == "FINISHED", status())
    arm, meshes = star.avatar_objects()
    mine = bpy.data.collections.get(star.MINE)
    check("mine in its own collection, not the template's", all(o.name in mine.all_objects for o in [arm] + meshes) and not (set([arm] + meshes) & set(tobs)),
          "%s + %d meshes" % (arm.name, len(meshes)))
    before = star.my_height()
    keys_before = sum(len(m.data.shape_keys.key_blocks) for m in meshes if m.data.shape_keys)
    print("CHECK note mine before %.3f m, template %.3f m, shape keys %d" % (before, star.job["height"], keys_before))
    r = press(bpy.ops.svr2011.star_match_height)
    after = star.my_height()
    check("Make mine as tall as the template", r == "FINISHED" and abs(after - star.job["height"]) < 0.01, "%.3f -> %.3f m | %s" % (before, after, status()))
    check("scale applied (the Mod Maker reads sizes from the points)", all(abs(v - 1) < 1e-4 for o in [arm] + meshes for v in o.scale))
    keys_after = sum(len(m.data.shape_keys.key_blocks) for m in meshes if m.data.shape_keys)
    check("shape keys kept", keys_after == keys_before, "%d" % keys_after)
    r = press(bpy.ops.svr2011.star_send)
    check("Send back to Mod Maker", r == "FINISHED" and pump_until(lambda: "Superstar page" in status() or "again" in status() or bool(core.issues)), status())
    sent = os.path.join(star.job["folder"], star.job["model"])
    check("fbx in the job folder", os.path.isfile(sent) and os.path.getsize(sent) > 10000, sent)
    pics = [f for f in os.listdir(star.job["folder"]) if f.lower().endswith((".png", ".jpg", ".jpeg", ".tga"))]
    print("CHECK note pictures beside the fbx: %d %s" % (len(pics), pics[:4]))
    if fake:
        check("the Mod Maker side got the request", got and got[-1] == {"job": "star_1", "model": star.job["model"]}, str(got))
    # what was sent, read back: my model at the template's height, and nothing of the template
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    bpy.ops.import_scene.fbx(filepath=sent)
    back = [o for o in bpy.data.objects]
    bpy.context.view_layer.update()
    h = star.height_of(back)
    check("read back: one skeleton, as tall as the template", sum(o.type == 'ARMATURE' for o in back) == 1 and abs(h - star.job["height"]) < 0.02, "%.3f m, %d objects" % (h, len(back)))
    check("read back: shape keys came along", sum(len(o.data.shape_keys.key_blocks) for o in back if o.type == 'MESH' and o.data.shape_keys) == keys_before)

def _picture(ob):
    """The object's colour picture as (width, height, pixels) - None without one."""
    import numpy
    for slot in ob.material_slots:
        mat = slot.material
        for node in (mat.node_tree.nodes if mat and mat.use_nodes else []):
            if node.type == 'TEX_IMAGE' and node.image and node.image.size[0] > 0:
                img = node.image
                return img.size[0], img.size[1], numpy.array(img.pixels[:], dtype=numpy.float32).reshape(img.size[1], img.size[0], -1)
    return None


def snapshot():
    """Every point of my model as it arrived: where it is, the colour its first UV reads from its picture (the UVs
    themselves move with the sheet's layout, the colour must not), its weights by bone name."""
    out = []
    for ob in star.avatar_objects()[1]:
        me = ob.data
        uv = me.uv_layers.active.data if me.uv_layers.active else None
        pic = _picture(ob)
        first = {}
        for loop in me.loops:
            first.setdefault(loop.vertex_index, loop.index)
        names = [g.name for g in ob.vertex_groups]
        for v in me.vertices:
            li = first.get(v.index)
            colour = (0.0, 0.0, 0.0)
            if pic and uv and li is not None:
                w, h, px = pic
                x, y = min(w - 1, max(0, int(uv[li].uv[0] * w))), min(h - 1, max(0, int(uv[li].uv[1] * h)))
                colour = tuple(float(c) for c in px[y, x, :3])
            out.append((ob.matrix_world @ v.co, colour, {names[g.group]: g.weight for g in v.groups if g.weight > 0.001}))
    return out


def drift(a, b, label):
    """How far b's points are from a's: each point of a against the nearest of b."""
    from mathutils import kdtree
    tree = kdtree.KDTree(len(b))
    for i, (co, _, _) in enumerate(b):
        tree.insert(co, i)
    tree.balance()
    far = uv_off = w_off = 0
    worst = worst_uv = worst_w = total = 0.0
    bones = {}
    for co, uv, w in a:
        _, i, d = tree.find(co)
        worst, total = max(worst, d), total + d
        far += d > 0.001
        # (several points share a place along a UV seam: the nearest of them in UV is the one to compare with)
        near = [b[j] for _, j, dd in tree.find_range(co, max(d, 1e-6) + 1e-5)]
        du = min(max(abs(uv[k] - n[1][k]) for k in range(3)) for n in near)
        best = min(near, key=lambda n: max([abs(w.get(k, 0.0) - n[2].get(k, 0.0)) for k in set(w) | set(n[2])] or [0.0]))
        dw = max([abs(w.get(k, 0.0) - best[2].get(k, 0.0)) for k in set(w) | set(best[2])] or [0.0])
        worst_uv, worst_w = max(worst_uv, du), max(worst_w, dw)
        uv_off += du > 0.08
        w_off += dw > 0.02
        if dw > 0.02:
            for k in set(w) | set(best[2]):
                if abs(w.get(k, 0.0) - best[2].get(k, 0.0)) > 0.02:
                    bones[k] = bones.get(k, 0) + 1
    print("CHECK note %s: %d points then, %d now; places: worst %.2f mm, mean %.3f mm, over 1 mm: %d; colour read from the picture: worst %.3f, over 0.08: %d; weights: worst %.3f, over 0.02: %d%s" % (
        label, len(a), len(b), worst * 1000, total / max(1, len(a)) * 1000, far, worst_uv, uv_off, worst_w, w_off,
        " (bones: %s)" % ", ".join("%s %d" % kv for kv in sorted(bones.items(), key=lambda kv: -kv[1])[:8]) if bones else ""))
    return far, uv_off, w_off


many = int(real_mode[4:]) if real and real_mode.startswith("edit") and real_mode[4:].isdigit() and int(real_mode[4:]) > 2 else 0
if not real or real_mode in ("edit", "edit2") or many:
    # ---- Send model to Blender: the made model itself, changed, sent back
    if fake:
        open_job(2, "edit")
    check("made model arrived", pump_until(lambda: star.job["mode"] == "edit"), status())
    t = bpy.data.collections.get(star.TEMPLATE)
    if os.environ.get("SVR2011_TEST_BLENDER_REF"):  # (the made model with a height reference beside it)
        refs = list(t.all_objects) if t else []
        check("height reference beside it: locked, drawn as wires, a person's height", bool(refs) and all(o.hide_select for o in refs) and
              all(o.display_type == 'WIRE' for o in refs if o.type == 'MESH') and 1.4 < star.job["height"] < 2.3, "%d objects, %.3f m | %s" % (len(refs), star.job["height"], status()))
        was = star.my_height()
        arm0 = star.avatar_objects()[0]
        arm0.scale = [v * 0.9 for v in arm0.scale]  # (mine made smaller first, so there is something to match)
        bpy.context.view_layer.update()
        r = press(bpy.ops.svr2011.star_match_height)
        check("Make mine as tall as the reference", r == "FINISHED" and abs(star.my_height() - star.job["height"]) < 0.01, "%.3f m -> %.3f m | %s" % (was, star.my_height(), status()))
    else:
        check("no template with it", t is None or len(t.all_objects) == 0)
    arm, meshes = star.avatar_objects()
    pieces = [m.name for m in meshes if m.name.rsplit("_", 1)[-1].isdigit()]
    slots = [len(m.material_slots) for m in meshes]
    check("no pieces: one object a part, one material each", not pieces and all(n <= 1 for n in slots), "%d objects: %s" % (len(meshes), ", ".join(sorted(m.name for m in meshes))[:150]))
    print("CHECK note parts as they arrived: %s" % ", ".join(sorted("%s [%s]" % (m.name, m.material_slots[0].material.name if m.material_slots and m.material_slots[0].material else "-") for m in meshes))[:300])
    check("the start scene is not in the way", not any(n in bpy.data.objects for n in start))
    check("it can be picked and changed", not arm.hide_select and all(not m.hide_select for m in meshes), "%s + %d meshes" % (arm.name, len(meshes)))
    body = max(meshes, key=lambda m: len(m.data.vertices))
    # (a change that shows: the biggest part a little wider. It moves the skin off its bones - the fingers splay when
    # they curl - so a run that compares pictures of the model before and after sets SVR2011_TEST_NO_RESHAPE)
    if not os.environ.get("SVR2011_TEST_NO_RESHAPE"):
        for v in body.data.vertices:
            v.co.x *= 1.05
    if real_mode == "edit2":  # (an object of my own on the model: a small box at the head, skinned to the armature)
        bpy.ops.mesh.primitive_cube_add(size=0.12, location=(0.0, 0.0, 2.15))
        box = bpy.context.object
        box.name = "MyHat"
        group = box.vertex_groups.new(name=body.vertex_groups[0].name)
        group.add(range(len(box.data.vertices)), 1.0, 'REPLACE')
        box.modifiers.new("Armature", 'ARMATURE').object = arm
        box.parent = arm
        bpy.context.view_layer.objects.active = arm
        check("my own object counts as part of the model", box in star.avatar_objects()[1])
    shots = [snapshot()] if many else []
    r = send_patiently()
    check("Send back to Mod Maker", r == "FINISHED" and "making your model again" in status(), status())
    for trip in range(2, many + 1):
        # ---- trip after trip with nothing changed in Blender: what moves by itself?
        before_job = star.job["name"]
        if not pump_until(lambda: star.job["name"] != before_job and star.job["mode"] == "edit", 170):
            check("trip %d: the model made again arrived" % trip, False, status())
            break
        shots.append(snapshot())
        drift(shots[0], shots[-1], "after %d trips against the first arrival" % (trip - 1))
        r = send_patiently()
        check("trip %d: Send back to Mod Maker" % trip, r == "FINISHED" and "making your model again" in status(), status())
    if len(shots) > 1:
        far, uv_off, w_off = drift(shots[0], shots[-1], "LAST against FIRST")
        check("nothing wandered over %d trips" % (len(shots) - 1), far == 0 and uv_off == 0 and w_off == 0, "%d places, %d colours, %d weights off" % (far, uv_off, w_off))
    if real_mode == "edit2":
        # ---- the second trip in a row: the Mod Maker makes the model again and sends the made model once more
        first = star.job["name"]
        check("second trip: the model made again arrived", pump_until(lambda: star.job["name"] != first and star.job["mode"] == "edit", 170), star.job["name"])
        arm, meshes = star.avatar_objects()
        print("CHECK note second trip: %d meshes, %d vertices" % (len(meshes), sum(len(m.data.vertices) for m in meshes)))
        m2 = max(meshes, key=lambda m: len(m.data.vertices))
        m2.data.vertices[0].co.x += 0.002
        r = send_patiently()
        check("second trip: Send back to Mod Maker", r == "FINISHED" and "making your model again" in status(), status())
    if fake:
        check("the Mod Maker side got the request", got and got[-1].get("job") == "star_2", str(got[-1:]))
    print("CHECK note closing %s" % star.job["closing"])

core.link.close()
print("RESULT", "FAIL" if bad else "PASS", bad)
sys.stdout.flush()
os._exit(1 if bad else 0)
