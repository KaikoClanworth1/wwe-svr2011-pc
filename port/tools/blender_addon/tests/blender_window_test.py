# blender --addons svr2011_companion --python blender_window_test.py -- <work folder> <port>,<code>
# The add-on in a Blender WITH a window (only ever on the user's word: it opens on their screen), installed as one
# copy in a test profile (BLENDER_USER_SCRIPTS). Against a hidden Mod Maker started with
# SVR2011_TEST_BLENDER_LINK=<port>,<code> and SVR2011_TEST_BLENDER_SEND=weapon:<id>. The panel's own operators are
# called, as its buttons call them, and the add-on's own timer carries the link (no pumping from here). No mouse, no
# keys. Writes <work folder>\window_test.txt and one picture of the Blender window, window_test.png, then ends.
import os
import sys
import time

import bpy

argv = sys.argv[sys.argv.index("--") + 1:]
work = argv[0]
code = argv[1].split(",")[1]  # (the port must be one of the link's own ten: Connect looks for it)
os.makedirs(work, exist_ok=True)
out = open(os.path.join(work, "window_test.txt"), "w", encoding="utf-8")
bad = 0
state = {"step": 0, "t0": time.time(), "mark": 0.0}


def line(text):
    out.write(text + "\n")
    out.flush()


def check(name, ok, note=""):
    global bad
    bad += not ok
    line("CHECK %s %s %s" % ("PASS" if ok else "FAIL", name, note))


def view():
    win = bpy.context.window_manager.windows[0]
    area = next(a for a in win.screen.areas if a.type == 'VIEW_3D')
    region = next(r for r in area.regions if r.type == 'WINDOW')
    return {"window": win, "screen": win.screen, "area": area, "region": region}


def press(idname):
    """The button of that operator: 'FINISHED', 'CANCELLED' or the error it reported."""
    group, name = idname.split(".")
    try:
        with bpy.context.temp_override(**view()):
            return next(iter(getattr(getattr(bpy.ops, group), name)()))
    except RuntimeError as e:
        return "ERROR " + str(e).strip().splitlines()[0]


def end():
    line("RESULT %s %d" % ("FAIL" if bad else "PASS", bad))
    out.close()
    os._exit(1 if bad else 0)  # (no "save changes?" question: nothing here is to be saved)


def step():
    wm = bpy.context.window_manager
    s = state["step"]
    if time.time() - state["t0"] > 100:
        check("finished in time", False, "stopped at step %d, status: %s" % (s, wm.svr2011_status if hasattr(wm, "svr2011_status") else ""))
        end()
    try:
        if s == 0:
            check("a Blender with a window", not bpy.app.background, "%d.%d" % bpy.app.version[:2])
            check("the installed add-on is on", hasattr(bpy.types, "SVR2011_PT_link") and hasattr(wm, "svr2011_code"))
            import svr2011_companion
            check("loaded from the test profile", os.environ.get("BLENDER_USER_SCRIPTS", "?").lower() in svr2011_companion.__file__.lower(), svr2011_companion.__file__)
            v = view()
            v["area"].spaces.active.show_region_ui = True
            try:
                next(r for r in v["area"].regions if r.type == 'UI').active_panel_category = "SvR 2011"
            except Exception as e:  # (the tab can't be picked from a script in this Blender: the picture shows less)
                line("CHECK note tab not picked: %s" % e)
            wm.svr2011_code = "WRONG1"
            r = press("svr2011.connect")
            check("Connect with a wrong code is refused in words", r != "FINISHED" and bool(wm.svr2011_status), "%s | %s" % (r, wm.svr2011_status))
            wm.svr2011_code = code
            r = press("svr2011.connect")
            from svr2011_companion import core
            check("Connect with the Mod Maker's code", r == "FINISHED" and core.link.connected, "%s | %s" % (r, wm.svr2011_status))
        elif s == 1:
            from svr2011_companion import weapon
            if not weapon.job["name"]:
                return 0.25
            t = bpy.data.collections.get(weapon.TEMPLATE)
            check("template arrived by the add-on's own timer", t is not None and len(t.objects) >= 1, weapon.job["like"])
            check("the Weapon panel shows", bpy.types.SVR2011_PT_weapon.poll(bpy.context))
            r = press("svr2011.weapon_send")
            check("Send back with nothing of yours is refused in words", r != "FINISHED", "%s | %s" % (r, wm.svr2011_status))
            with bpy.context.temp_override(**view()):
                bpy.ops.mesh.primitive_cone_add(radius1=0.05, depth=1.0, location=(0, 0, 0.5))
                cone = bpy.context.object
            check("a new object lands in the collection of yours", [c.name for c in cone.users_collection] == [weapon.MINE], str([c.name for c in cone.users_collection]))
            r = press("svr2011.weapon_send")
            check("Send back to Mod Maker", r == "FINISHED", "%s | %s" % (r, wm.svr2011_status))
        elif s == 2:
            from svr2011_companion import core, weapon
            if "Weapons page" not in wm.svr2011_status and not core.issues:
                return 0.25
            check("the Mod Maker's answer in the panel", "Weapons page" in wm.svr2011_status, wm.svr2011_status)
            line("CHECK note summary %s issues %s" % (core.summary[0], core.issues))
            sent = os.path.join(weapon.job["folder"], "weapon_1.fbx")
            check("fbx in the job folder", os.path.isfile(sent) and os.path.getsize(sent) > 1000, sent)
            with bpy.context.temp_override(**view()):
                bpy.ops.view3d.view_all()
            # a script can't pick the side panel's tab in this Blender, so FOR THE PICTURE ONLY (every check above ran
            # with the add-on as installed) its panels move to the tab that is open first
            for name in ("SVR2011_PT_link", "SVR2011_PT_weapon"):
                cls = getattr(bpy.types, name)
                bpy.utils.unregister_class(cls)
                cls.bl_category = "Item"
                bpy.utils.register_class(cls)
            for a in view()["screen"].areas:
                a.tag_redraw()
            state["mark"] = time.time()
        elif s == 3:
            if time.time() - state["mark"] < 2.0:  # (let the window draw the panel before the picture)
                return 0.25
            shot = os.path.join(work, "window_test.png")
            with bpy.context.temp_override(window=view()["window"]):
                bpy.ops.screen.screenshot(filepath=shot)
            check("picture of the window", os.path.isfile(shot), shot)
            r = press("svr2011.disconnect")
            from svr2011_companion import core
            check("Disconnect", r == "FINISHED" and not core.link.connected, wm.svr2011_status)
            end()
    except Exception as e:
        check("step %d ran" % s, False, repr(e))
        end()
    state["step"] = s + 1
    return 0.5


# for the picture only, in the test profile (never saved): no start picture over the window, plain size of the letters
bpy.context.preferences.view.show_splash = False
bpy.context.preferences.view.ui_scale = 1.0
bpy.app.timers.register(step, first_interval=3.0)
