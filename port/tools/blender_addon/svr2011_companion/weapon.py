# Weapons: the Mod Maker sends the weapon yours will act like as a template ("Template to Blender" on its Weapons
# page); you model yours over it; "Send back to Mod Maker" exports your meshes (not the template) to the job folder
# and the Weapons page takes them as its 3D model, through its normal import.
import os

import bpy

from . import core, wire

TEMPLATE = "SvR template (not sent)"
MINE = "SvR weapon (yours)"
job = {"name": "", "folder": "", "sent": 0, "like": ""}


def open_template(args):
    """The Mod Maker's request weapon.open: {job, folder, model, name}."""
    folder = str(args.get("folder", ""))
    path = wire.inside(folder, args.get("model", ""))
    if not path or os.path.splitext(path)[1].lower() != ".obj":
        raise wire.LinkError("The template did not arrive.")
    if not os.path.isfile(path):
        raise wire.LinkError("The template did not arrive.")
    core.clear_start_scene()
    before = set(bpy.data.objects)
    bpy.ops.wm.obj_import(filepath=path)  # (the Mod Maker writes metres, Y up: Blender's importer's own defaults)
    template, mine = core.collection(TEMPLATE), core.collection(MINE)
    for ob in set(bpy.data.objects) - before:
        for c in list(ob.users_collection):
            c.objects.unlink(ob)
        template.objects.link(ob)
        ob.display_type = 'WIRE'      # a guide: seen through, not picked by accident
        ob.hide_select = True
        ob.select_set(False)
    job.update(name=str(args.get("job", "")), folder=folder, sent=0, like=str(args.get("name", "")))
    layer = bpy.context.view_layer.layer_collection.children.get(mine.name)
    if layer is not None:
        bpy.context.view_layer.active_layer_collection = layer  # new objects land in "yours"
    core.issues.clear()
    core.summary[0] = ""
    core.say("Template: the %s. Model your weapon over it, in the collection \"%s\"." % (job["like"] or "weapon", MINE))
    return {"objects": len(template.objects)}


def meshes_to_send():
    mine = bpy.data.collections.get(MINE)
    return [ob for ob in (mine.all_objects if mine else []) if ob.type == 'MESH']


def send_back():
    if not core.link.connected:
        raise wire.LinkError("Not connected to the Mod Maker.")
    if not job["name"] or not os.path.isdir(job["folder"]):
        raise wire.LinkError("No template yet: in the Mod Maker's Weapons page press Template to Blender.")
    meshes = meshes_to_send()
    if not meshes:
        raise wire.LinkError("Nothing to send: put your weapon's meshes in the collection \"%s\"." % MINE)
    job["sent"] += 1
    name = "weapon_%d.fbx" % job["sent"]  # (a new name each time: the Mod Maker sees a new file)
    if bpy.context.object is not None and bpy.context.object.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')
    for ob in bpy.context.view_layer.objects:
        ob.select_set(False)
    for ob in meshes:
        ob.hide_set(False)
        ob.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.export_scene.fbx(filepath=os.path.join(job["folder"], name), use_selection=True, object_types={'MESH'},
                             apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS', use_mesh_modifiers=True,
                             mesh_smooth_type='FACE', path_mode='COPY', embed_textures=False, bake_anim=False,
                             axis_forward='-Z', axis_up='Y')
    core.say("Sent. The Mod Maker is making the weapon...")
    core.link.request("weapon.return", {"job": job["name"], "model": name},
                      lambda ok, a: core.take_answer(ok, a, "The weapon is on the Mod Maker's Weapons page." if a.get("made") else
                                                     "The Mod Maker has the model but can't make the weapon yet:"))


class SVR2011_OT_weapon_send(bpy.types.Operator):
    bl_idname = "svr2011.weapon_send"
    bl_label = "Send back to Mod Maker"
    bl_description = "Send the meshes in the collection of your weapon to the Mod Maker's Weapons page"

    def execute(self, context):
        try:
            send_back()
        except wire.LinkError as e:
            core.say(str(e))
            self.report({'ERROR'}, str(e))
            return {'CANCELLED'}
        return {'FINISHED'}


class SVR2011_PT_weapon(bpy.types.Panel):
    bl_idname = "SVR2011_PT_weapon"
    bl_label = "Weapon"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "SvR 2011"

    @classmethod
    def poll(cls, context):
        return bool(job["name"])

    def draw(self, context):
        col = self.layout.column()
        col.label(text="Template: " + (job["like"] or "weapon"))
        col.label(text="Yours: %d mesh(es)" % len(meshes_to_send()))
        col.operator("svr2011.weapon_send", icon='EXPORT')
        core.draw_issues(col)


classes = (SVR2011_OT_weapon_send, SVR2011_PT_weapon)


def register():
    core.link.on("weapon.open", open_template)
