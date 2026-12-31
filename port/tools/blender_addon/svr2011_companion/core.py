# What every part of the add-on shares: the one link to the Mod Maker, the status line, the last answer's list of
# problems (level 2 must fix, 1 warning, 0 tip: the Mod Maker's own words).
import os

import bpy

from . import wire

link = wire.Link()
issues = []    # [(level, text, fix)]
summary = [""]


def say(text):
    wm = bpy.context.window_manager
    if wm is None:
        return
    wm.svr2011_status = text
    for window in wm.windows:
        for area in window.screen.areas:
            if area.type == 'VIEW_3D':
                area.tag_redraw()


def take_answer(ok, answer, good):
    """An answer from the Mod Maker into the panel: its problems list, and a line for the status."""
    issues[:] = [(int(i.get("level", 0)), str(i.get("text", "")), str(i.get("fix", ""))) for i in answer.get("issues", []) if isinstance(i, dict)]
    summary[0] = str(answer.get("summary", ""))
    say(good if ok else str(answer.get("error") or "The Mod Maker could not take it."))


def wrap(text, width=38):
    lines, line = [], ""
    for word in text.split():
        if line and len(line) + 1 + len(word) > width:
            lines.append(line)
            line = word
        else:
            line = (line + " " + word).strip()
    return lines + ([line] if line else [])


def draw_issues(layout):
    if summary[0]:
        layout.label(text=summary[0])
    for level, text, fix in issues:
        box = layout.box().column(align=True)
        for n, line in enumerate(wrap(text, 34)):
            box.label(text=line, icon=('ERROR' if level >= 2 else 'INFO' if level == 1 else 'DOT') if n == 0 else 'BLANK1')
        for line in wrap(fix, 34):
            box.label(text=line, icon='BLANK1')


def collection(name):
    """The collection of that name in the scene (made when missing)."""
    col = bpy.data.collections.get(name)
    if col is None:
        col = bpy.data.collections.new(name)
    if col.name not in bpy.context.scene.collection.children:
        bpy.context.scene.collection.children.link(col)
    return col


_looked = [False]


def clear_start_scene():
    """A Blender the Mod Maker has just started, with no file open and nothing changed in it yet: what its start
    scene holds (the cube, the camera, the light) goes before the first model is loaded. Looked at once; any other
    Blender, one with a file open, or one the player has already worked in, is left exactly as it is."""
    if _looked[0]:
        return False
    _looked[0] = True
    if not os.environ.get("SVR2011_LINK_CODE") or bpy.data.filepath or bpy.data.is_dirty:
        return False
    scene = bpy.context.scene
    for ob in list(scene.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    for col in list(scene.collection.children):
        if not col.all_objects:
            scene.collection.children.unlink(col)
            if col.users == 0:
                bpy.data.collections.remove(col)
    return True
