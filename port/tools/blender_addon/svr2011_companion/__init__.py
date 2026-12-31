# SvR 2011 Mod Maker Companion: the Blender half of the link (docs/BLENDER_COMPANION.md).
# A side panel "SvR 2011" in the 3D view. It talks only to the SvR2011 Mod Maker on this PC (127.0.0.1), after the
# code the Mod Maker shows has been typed here (or handed over by the Mod Maker when it starts Blender itself).
bl_info = {
    "name": "SvR 2011 Mod Maker Companion",
    "author": "Kaiko's Ports",
    "version": (0, 1, 0),
    "blender": (4, 2, 0),
    "location": "3D View > Sidebar > SvR 2011",
    "description": "Pass models between Blender and the SvR2011 Mod Maker on this PC",
    "category": "Import-Export",
}

import os

import bpy

from . import arena, core, faces, star, weapon, wire
from .core import link, say

_registered = False
TESTED = (5, 2)  # the Blender the add-on was tried in; older ones get a warning line, nothing is claimed for them


def connect(code, port=0):
    link.connect(code, port, "%d.%d" % bpy.app.version[:2])
    say("Connected to the Mod Maker.")


def _pump():
    if link.connected and link.pump():
        say("The Mod Maker closed the connection.")
    return 0.1 if _registered else None


def _from_mod_maker():
    # started by the Mod Maker: it gave this process the port and the code
    port, code = os.environ.get("SVR2011_LINK_PORT", ""), os.environ.get("SVR2011_LINK_CODE", "")
    if port.isdigit() and code and not link.connected:
        try:
            connect(code, int(port))
        except wire.LinkError as e:
            say(str(e))
    return None


class SVR2011_OT_connect(bpy.types.Operator):
    bl_idname = "svr2011.connect"
    bl_label = "Connect"
    bl_description = "Connect to the SvR2011 Mod Maker on this PC with the code it shows"

    def execute(self, context):
        try:
            connect(context.window_manager.svr2011_code)
        except wire.LinkError as e:
            say(str(e))
            self.report({'ERROR'}, str(e))
            return {'CANCELLED'}
        return {'FINISHED'}


class SVR2011_OT_disconnect(bpy.types.Operator):
    bl_idname = "svr2011.disconnect"
    bl_label = "Disconnect"
    bl_description = "End the connection to the Mod Maker"

    def execute(self, context):
        link.close()
        say("Not connected.")
        return {'FINISHED'}


class SVR2011_PT_link(bpy.types.Panel):
    bl_idname = "SVR2011_PT_link"
    bl_label = "Mod Maker"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "SvR 2011"

    def draw(self, context):
        wm = context.window_manager
        col = self.layout.column()
        if bpy.app.version < TESTED:
            col.label(text="Tested on Blender %d.%d only." % TESTED, icon='ERROR')
            col.label(text="This is %d.%d: it may not work." % bpy.app.version[:2], icon='BLANK1')
        if link.connected:
            col.label(text="Connected", icon='LINKED')
            col.operator("svr2011.disconnect")
        else:
            col.label(text="In the Mod Maker: Blender (top right),")
            col.label(text="Let Blender connect. Type its code:")
            col.prop(wm, "svr2011_code", text="Code")
            col.operator("svr2011.connect", icon='LINKED')
        if wm.svr2011_status:
            col.separator()
            for line in core.wrap(wm.svr2011_status):
                col.label(text=line)


classes = (SVR2011_OT_connect, SVR2011_OT_disconnect, SVR2011_PT_link) + star.classes + faces.classes + arena.classes + weapon.classes


def register():
    global _registered
    for c in classes:
        bpy.utils.register_class(c)
    bpy.types.WindowManager.svr2011_code = bpy.props.StringProperty(name="Code", description="The six characters the Mod Maker shows", maxlen=12)
    bpy.types.WindowManager.svr2011_status = bpy.props.StringProperty(name="Status")
    weapon.register()
    star.register()
    arena.register()
    faces.register()
    _registered = True
    bpy.app.timers.register(_pump, first_interval=0.1, persistent=True)
    bpy.app.timers.register(_from_mod_maker, first_interval=0.5)


def unregister():
    global _registered
    _registered = False
    link.close()
    del bpy.types.WindowManager.svr2011_code
    del bpy.types.WindowManager.svr2011_status
    faces.unregister()
    arena.unregister()
    for c in reversed(classes):
        bpy.utils.unregister_class(c)
