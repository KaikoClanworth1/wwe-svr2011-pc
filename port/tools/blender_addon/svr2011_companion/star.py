# Superstar: the avatar open in Blender goes to the Mod Maker, which answers with its import report (what is wrong,
# what will not work, what to do) in its own words. "Send to Mod Maker" makes it the Superstar page's model.
# The fix buttons run only what is written in this file, and Ctrl+Z undoes them.
import os

import re

import bmesh
import bpy
import mathutils
from bpy_extras.io_utils import ImportHelper

from . import core, wire

TEMPLATE = "SvR template (not sent)"
MINE = "SvR superstar (yours)"
# mode: "" (the avatar open here), "template" (Launch in Blender: the game's model to size yours against) or
# "edit" (Send model to Blender: the made model itself). like: whose model the template is. height: the template's.
job = {"name": "", "folder": "", "sent": 0, "model": "", "mode": "", "like": "", "height": 0.0, "closing": False}


def _template_objects():
    col = bpy.data.collections.get(TEMPLATE)
    return set(col.all_objects) if col else set()


def height_of(objects):
    """How tall the meshes stand, in metres (0: none)."""
    zs = [(ob.matrix_world @ mathutils.Vector(c)).z for ob in objects if ob.type == 'MESH' for c in ob.bound_box]
    return max(zs) - min(zs) if zs else 0.0


def my_height():
    try:
        return height_of(avatar_objects()[1])
    except wire.LinkError:
        return 0.0


def _import_fbx(path, collection, locked):
    """An FBX into that collection. Returns its objects."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path)
    new = [ob for ob in bpy.data.objects if ob not in before]
    target = core.collection(collection)
    for ob in new:
        for c in list(ob.users_collection):
            c.objects.unlink(ob)
        target.objects.link(ob)
        ob.select_set(False)
        ob.hide_select = locked  # (a template is a guide: not picked, moved or sent by accident)
        for slot in (ob.material_slots if ob.type == 'MESH' else []):
            _opaque(slot.material)
    return new


def _opaque(material):
    """The game's colour alpha is a shine level, not see-through: Blender's FBX import wires it to Alpha. Unwired
    (the picture file keeps its alpha, so nothing is lost on the way back)."""
    if not material or not material.use_nodes:
        return
    for node in material.node_tree.nodes:
        if node.type == 'BSDF_PRINCIPLED':
            alpha = node.inputs.get("Alpha")
            for l in list(alpha.links) if alpha else []:
                material.node_tree.links.remove(l)
            if alpha:
                alpha.default_value = 1.0


def _picture_of(ob):
    for slot in ob.material_slots:
        mat = slot.material
        if mat and mat.use_nodes:
            for node in mat.node_tree.nodes:
                if node.type == 'TEX_IMAGE' and node.image:
                    return node.image.filepath or node.image.name
    return ""


def _corner_key(point, centre):
    return tuple(round(v * 2000) for v in (point.x, point.y, point.z, centre.x, centre.y, centre.z))  # (half a millimetre)


def _corner_normals(ob, into):
    """Every face corner's normal, in the world, by where the corner and its face are."""
    me, world = ob.data, ob.matrix_world
    turn = world.to_3x3()
    for poly in me.polygons:
        centre = world @ poly.center
        for li in poly.loop_indices:
            into[_corner_key(world @ me.vertices[me.loops[li].vertex_index].co, centre)] = (turn @ me.corner_normals[li].vector).normalized()


def _corner_list(ob, saved):
    """The saved normals as a list, a corner of this mesh each (its own where none was saved)."""
    me, world = ob.data, ob.matrix_world
    back = world.to_3x3().inverted_safe()
    normals = []
    for poly in me.polygons:
        centre = world @ poly.center
        for li in poly.loop_indices:
            n = saved.get(_corner_key(world @ me.vertices[me.loops[li].vertex_index].co, centre))
            normals.append((back @ n).normalized() if n is not None else me.corner_normals[li].vector.copy())
    return normals


def join_pieces(objects, parts=None):
    """The game holds a part of a model as several pieces (Body_0, Body_1 ...: a mesh is cut where the game's vertex
    and bone limits make it). Here the pieces of one part are ONE object again, with one material, and the points
    the cut doubled are one point. parts: a piece's name -> the mesh of the player's own model it was cut from
    ("Body / Kaiko": object and material name), as the Mod Maker says it; pieces it says nothing of go together by
    their name and picture. Returns the objects that are left."""
    groups = {}
    for ob in objects:
        if ob.type == 'MESH':
            piece = ob.name.split(".")[0]
            source = (parts or {}).get(piece)
            if isinstance(source, str) and source:
                groups.setdefault((source, None), []).append(ob)
            else:
                groups.setdefault((re.sub(r"_\d+$", "", piece), _picture_of(ob)), []).append(ob)
    left = [ob for ob in objects if ob.type != 'MESH']
    for (base, picture), pieces in list(groups.items()):
        pieces.sort(key=lambda o: int(re.search(r"_(\d+)$", o.name.split(".")[0]).group(1)) if re.search(r"_\d+$", o.name.split(".")[0]) else -1)
        keep = pieces[0]
        saved = {}
        if len(pieces) > 1:
            for n, ob in enumerate(pieces):
                _corner_normals(ob, saved)
                tag = ob.data.attributes.new("svr_piece", 'INT', 'POINT')  # (which piece a point came from)
                tag.data.foreach_set("value", [n] * len(ob.data.vertices))
            for ob in bpy.context.view_layer.objects:
                ob.select_set(False)
            for ob in pieces:
                ob.select_set(True)
            bpy.context.view_layer.objects.active = keep
            bpy.ops.object.join()
            keep.select_set(False)
        me = keep.data
        if len(me.materials) > 1:  # (every piece brought its own material for the same picture)
            for poly in me.polygons:
                poly.material_index = 0
            while len(me.materials) > 1:
                me.materials.pop(index=len(me.materials) - 1)
        if len(pieces) > 1:
            # every corner's normal as the pieces had it: joining, and welding the doubled points, both change the
            # mesh's own way of keeping them (without this a third of the corners came out turned). Read once the
            # pieces are one mesh and no point has moved yet; welding keeps the faces and their corners in order.
            bpy.context.view_layer.update()
            normals, faces = _corner_list(keep, saved), len(me.polygons)
            # the cut's doubled points become one point again: two points at one place that came from DIFFERENT
            # pieces and face the same way. (Points doubled inside a piece are the model's own - the two sides of a
            # hair card - and stay two.)
            facing = [mathutils.Vector((0.0, 0.0, 0.0)) for _ in me.vertices]
            for loop, n in zip(me.loops, normals):
                facing[loop.vertex_index] += n
            bm = bmesh.new()
            bm.from_mesh(me)
            piece = bm.verts.layers.int.get("svr_piece")
            places, merge = {}, {}
            for v in bm.verts:
                targets = places.setdefault(tuple(round(c, 6) for c in v.co), [])
                to = next((t for t in targets if piece is not None and t[piece] != v[piece] and facing[t.index].dot(facing[v.index]) > 0), None)
                if to is None:
                    targets.append(v)
                else:
                    merge[v] = to
            bmesh.ops.weld_verts(bm, targetmap=merge)
            if piece is not None:
                bm.verts.layers.int.remove(piece)
            bm.to_mesh(me)
            bm.free()
            me.update()
            bpy.context.view_layer.update()
            me.normals_split_custom_set(normals if len(me.polygons) == faces and len(me.loops) == len(normals) else _corner_list(keep, saved))
        # (named by the Mod Maker - picture None - as the player's own mesh "object / material"; else by the pieces' name)
        node, material = (base.partition(" / ")[0], base.partition(" / ")[2]) if picture is None else (base, "")
        keep.name = node
        if me.materials and me.materials[0]:
            me.materials[0].name = material or node
        left.append(keep)
    return left


def open_model(args):
    """The Mod Maker's request star.open: {job, folder, model, name, mode}."""
    folder = str(args.get("folder", ""))
    path = wire.inside(folder, args.get("model", ""))
    mode = "edit" if args.get("mode") == "edit" else "template"
    if not path or os.path.splitext(path)[1].lower() != ".fbx" or not os.path.isfile(path):
        raise wire.LinkError("The model did not arrive.")
    core.clear_start_scene()
    for name in (TEMPLATE, MINE):  # (a new job: what the last one left in these two collections goes)
        col = bpy.data.collections.get(name)
        for ob in list(col.all_objects) if col else []:
            data = ob.data
            mats = [slot.material for slot in ob.material_slots if slot.material] if ob.type == 'MESH' else []
            bpy.data.objects.remove(ob, do_unlink=True)
            if data is not None and data.users == 0:  # (its mesh and materials too: the next model keeps its plain names)
                if isinstance(data, bpy.types.Mesh):
                    bpy.data.meshes.remove(data)
                elif isinstance(data, bpy.types.Armature):
                    bpy.data.armatures.remove(data)
            for mat in mats:
                if mat.users == 0:
                    bpy.data.materials.remove(mat)
    # (edit mode with "template": a height reference beside the made model - the game's model in the same pose, drawn
    # as wires so the model shows through it; its file is in the job folder too)
    reference, ref_height = None, 0.0
    if mode == "edit" and args.get("template"):
        ref_path = wire.inside(folder, args.get("template"))
        if ref_path and os.path.splitext(ref_path)[1].lower() == ".fbx" and os.path.isfile(ref_path):
            reference = _import_fbx(ref_path, TEMPLATE, True)
            bpy.context.view_layer.update()
            ref_height = height_of(reference)
            for ob in reference:
                if ob.type == 'MESH':
                    ob.display_type = 'WIRE'
    new = _import_fbx(path, TEMPLATE if mode == "template" else MINE, mode == "template")
    if mode == "edit":
        new = join_pieces(new, args.get("parts") if isinstance(args.get("parts"), dict) else None)
    mine = core.collection(MINE)
    layer = bpy.context.view_layer.layer_collection.children.get(mine.name)
    if layer is not None:
        bpy.context.view_layer.active_layer_collection = layer  # (what is imported or added next lands in "yours")
    bpy.context.view_layer.update()
    job.update(name=str(args.get("job", "")), folder=folder, sent=0, model="", mode=mode,
               like=str(args.get("template_name", "")) if reference else str(args.get("name", "")),
               height=height_of(new) if mode == "template" else ref_height, closing=False)
    core.issues.clear()
    core.summary[0] = ""
    if mode == "edit":
        arm = next((ob for ob in new if ob.type == 'ARMATURE'), None)
        if arm is not None:
            bpy.context.view_layer.objects.active = arm
        if reference:
            core.say("Your made model, %.2f m, and the height reference (%s, %.2f m, drawn as wires), both in the game's pose. "
                     "Size yours and its arms and legs, then Send back to Mod Maker: it is made again at that size." % (my_height(), job["like"] or "the game's model", job["height"]))
        else:
            core.say("Your model as the game has it. Change it, then Send back to Mod Maker.")
    else:
        # (the page's own model along with the template - "mine": a file in the job's folder "mine": imported beside it)
        mine_path = wire.inside(os.path.join(folder, "mine"), args.get("mine", "")) if args.get("mine") else ""
        said = ""
        if mine_path and os.path.isfile(mine_path):
            try:
                said = import_mine(mine_path)
            except wire.LinkError as e:
                said = "Your model could not be imported: %s" % e
        if said:
            core.say("Template: %s, %.2f m. %s Make yours as tall (the button below), then Send back to Mod Maker." % (job["like"] or "the game's model", job["height"], said))
        else:
            core.say("Template: %s, %.2f m. Import your model, make it as tall, then Send back to Mod Maker." % (job["like"] or "the game's model", job["height"]))
    return {"objects": len(new), "height": round(job["height"], 3)}


PICTURES = (".png", ".jpg", ".jpeg", ".tga", ".bmp")


def _has_picture(material):
    return bool(material and material.use_nodes and any(n.type == 'TEX_IMAGE' and n.image for n in material.node_tree.nodes))


def take_pictures(meshes, folder):
    """A material that came in with no picture gets the one lying beside the model file: the one named after the
    material or the mesh, else the only picture there is. Returns the file names taken (it goes with Send back)."""
    try:
        beside = sorted(f for f in os.listdir(folder) if f.lower().endswith(PICTURES))
    except OSError:
        return []
    taken = []
    for ob in meshes:
        if not ob.material_slots:
            ob.data.materials.append(bpy.data.materials.new(ob.name))
        for slot in ob.material_slots:
            mat = slot.material
            if mat is None or _has_picture(mat):
                continue
            names = [n.lower() for n in (mat.name.split(".")[0], ob.name.split(".")[0]) if len(n) > 2]
            pick = next((f for f in beside if any(n in f.lower() for n in names)), beside[0] if len(beside) == 1 else None)
            if pick is None:
                continue
            mat.use_nodes = True
            tree = mat.node_tree
            bsdf = next((n for n in tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
            if bsdf is None:
                continue
            tex = tree.nodes.new('ShaderNodeTexImage')
            tex.image = bpy.data.images.load(os.path.join(folder, pick), check_existing=True)
            tex.location = (bsdf.location.x - 320, bsdf.location.y)
            tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
            if pick not in taken:
                taken.append(pick)
    return taken


def import_mine(path):
    """Import my model: the player's own FBX, into the collection of theirs."""
    if not os.path.isfile(path) or os.path.splitext(path)[1].lower() != ".fbx":
        raise wire.LinkError("Pick an .fbx file.")
    new = _import_fbx(path, MINE, False)
    arm = next((ob for ob in new if ob.type == 'ARMATURE'), None)
    if arm is None:
        raise wire.LinkError("That file has no skeleton: a superstar needs a model with an armature and skin weights.")
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.context.view_layer.update()
    h = my_height()
    taken = take_pictures([ob for ob in new if ob.type == 'MESH'], os.path.dirname(path))
    return "Yours is %.2f m tall%s.%s" % (h, ", the template %.2f m" % job["height"] if job["height"] else "",
                                         " Picture from beside the file: %s." % ", ".join(taken) if taken else "")


def match_height():
    """Yours scaled (about the floor's middle) to stand as tall as the template, the scale applied."""
    arm, meshes = avatar_objects()
    mine, want = height_of(meshes), job["height"]
    if mine <= 0 or want <= 0:
        raise wire.LinkError("There is no template to measure against: in the Mod Maker press Launch in Blender.")
    k = want / mine
    for ob in {arm} | {m for m in meshes if m.parent is None}:
        ob.scale = [v * k for v in ob.scale]
        ob.location = [v * k for v in ob.location]
    bpy.context.view_layer.update()
    fix_transforms()
    bpy.context.view_layer.update()
    return "Yours was %.2f m: now %.2f m, as tall as the template." % (mine, my_height())


def avatar_objects():
    """The armature to send (the active one, the selected meshes' one, or the only one) and its visible meshes.
    Never the template."""
    view = bpy.context.view_layer
    template = _template_objects()
    arms = [o for o in view.objects if o.type == 'ARMATURE' and o.visible_get() and o not in template]
    arm = None
    active = view.objects.active
    if active in template:
        active = None
    if active is not None and active.type == 'ARMATURE':
        arm = active
    elif active is not None and active.find_armature() is not None:
        arm = active.find_armature()
    elif len(arms) == 1:
        arm = arms[0]
    if arm is None:
        raise wire.LinkError("Click the avatar's skeleton (armature) first." if arms else
                             "No skeleton here: a superstar needs a model with an armature and skin weights.")
    meshes = [o for o in view.objects if o.type == 'MESH' and o.visible_get() and o.find_armature() == arm and o not in template]
    if not meshes:
        raise wire.LinkError("No visible mesh is skinned to \"%s\"." % arm.name)
    return arm, meshes


def export(folder):
    arm, meshes = avatar_objects()
    job["sent"] += 1
    name = "model_%d.fbx" % job["sent"]
    if bpy.context.object is not None and bpy.context.object.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')
    for ob in bpy.context.view_layer.objects:
        ob.select_set(False)
    for ob in [arm] + meshes:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = arm
    from . import faces  # (here: faces reads this module)
    with faces.Picked(bpy.context.scene):
        bpy.ops.export_scene.fbx(filepath=os.path.join(folder, name), use_selection=True, object_types={'ARMATURE', 'MESH'},
                                 add_leaf_bones=False, bake_anim=False, use_mesh_modifiers=False, mesh_smooth_type='FACE',
                                 path_mode='COPY', embed_textures=False)
    job["model"] = name
    return name


def with_job(then):
    """then() once there is a job folder (asked from the Mod Maker the first time)."""
    if not core.link.connected:
        raise wire.LinkError("Not connected to the Mod Maker.")
    avatar_objects()  # (say what is missing before anything is asked)
    if job["name"] and os.path.isdir(job["folder"]):
        return then()
    job.update(mode="", like="", height=0.0)

    def got(ok, a):
        if not ok or not os.path.isdir(str(a.get("folder", ""))):
            return core.say(str(a.get("error") or "The Mod Maker gave no folder to work in."))
        job.update(name=str(a.get("job", "")), folder=a["folder"], sent=0)
        try:
            then()
        except wire.LinkError as e:
            core.say(str(e))
    core.link.request("job.new", {"kind": "star"}, got)


def check():
    def go():
        name = export(job["folder"])
        core.say("The Mod Maker is checking the model...")
        core.link.request("star.check", {"job": job["name"], "model": name},
                          lambda ok, a: core.take_answer(ok, a, "Checked. Rig: %s." % a.get("rig", "unknown")))
    with_job(go)


def send():
    def go():
        name = export(job["folder"])
        core.link.request("star.send", {"job": job["name"], "model": name}, _sent)
    with_job(go)


def _sent(ok, a):
    core.take_answer(ok, a, "The Mod Maker is making your model again." if a.get("again") else "The model is on the Mod Maker's Superstar page.")
    # a Blender the Mod Maker opened for this (Launch in Blender / Send model to Blender), with no file of the
    # player's own open in it, has done its work: it closes. Any other Blender stays as it is.
    if ok and job["mode"] and os.environ.get("SVR2011_LINK_CODE") and not bpy.data.filepath:
        job["closing"] = True
        core.say(bpy.context.window_manager.svr2011_status + " Blender closes now.")
        if not bpy.app.background:
            bpy.app.timers.register(_close, first_interval=2.5)


def _close():
    bpy.ops.wm.quit_blender()
    return None


def fix_transforms():
    arm, meshes = avatar_objects()
    for ob in bpy.context.view_layer.objects:
        ob.select_set(False)
    for ob in [arm] + meshes:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    return "Scale and rotation applied to the skeleton and %d mesh(es)." % len(meshes)


def fix_weights():
    arm, meshes = avatar_objects()
    changed = 0
    for ob in meshes:
        if not ob.vertex_groups:
            continue
        over = sum(1 for v in ob.data.vertices if sum(1 for g in v.groups if g.weight > 0) > 4)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.object.vertex_group_limit_total(group_select_mode='ALL', limit=4)
        bpy.ops.object.vertex_group_normalize_all(group_select_mode='ALL', lock_active=False)
        changed += over
    bpy.context.view_layer.objects.active = arm
    return "%d vertices had more than 4 bones: cut to the 4 strongest. All weights add up to 1 now." % changed


def _op(idname, label, tip, fn, undo=False):
    def execute(self, context):
        try:
            text = fn()
            if text:
                core.say(text)
        except wire.LinkError as e:
            core.say(str(e))
            self.report({'ERROR'}, str(e))
            return {'CANCELLED'}
        return {'FINISHED'}
    return type("SVR2011_OT_" + idname, (bpy.types.Operator,),
                {"bl_idname": "svr2011." + idname, "bl_label": label, "bl_description": tip,
                 "bl_options": {'REGISTER', 'UNDO'} if undo else {'REGISTER'}, "execute": execute})


OT_match = _op("star_match_height", "Make mine as tall as the template", "Scale your model so it stands as tall as the game's (Ctrl+Z undoes it)", match_height, True)


_FBX_ONLY = bpy.props.StringProperty(default="*.fbx", options={'HIDDEN'})  # (built here: a tools check reads text inside an annotation as names)


class SVR2011_OT_star_import(bpy.types.Operator, ImportHelper):
    bl_idname = "svr2011.star_import"
    bl_label = "Import my model"
    bl_description = "Bring your own model (an .fbx with a skeleton) in beside the template"
    bl_options = {'REGISTER', 'UNDO'}
    filename_ext = ".fbx"
    filter_glob: _FBX_ONLY

    def execute(self, context):
        try:
            core.say(import_mine(self.filepath))
        except wire.LinkError as e:
            core.say(str(e))
            self.report({'ERROR'}, str(e))
            return {'CANCELLED'}
        return {'FINISHED'}


OT_check = _op("star_check", "Check with Mod Maker", "Send the avatar to the Mod Maker and list what is wrong with it for the game", check)
OT_send = _op("star_send", "Send to Mod Maker", "Make this avatar the model on the Mod Maker's Superstar page", send)
OT_fix_t = _op("star_fix_transforms", "Apply scale and rotation", "The skeleton and its meshes keep their look; their scale becomes 1 (Ctrl+Z undoes it)", fix_transforms, True)
OT_fix_w = _op("star_fix_weights", "At most 4 bones per vertex", "The game moves a vertex with 4 bones at most: keep the 4 strongest and make them add up to 1 (Ctrl+Z undoes it)", fix_weights, True)


class SVR2011_PT_star(bpy.types.Panel):
    bl_idname = "SVR2011_PT_star"
    bl_label = "Superstar"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "SvR 2011"

    @classmethod
    def poll(cls, context):
        return core.link.connected

    def draw(self, context):
        col = self.layout.column()
        if job["mode"] == "template" or job["height"] > 0:  # (a template, or the made model with a height reference)
            mine = my_height()
            col.label(text="%s: %s" % ("Template" if job["mode"] == "template" else "Height reference", job["like"] or "the game's model"))
            col.label(text="Its height: %.2f m" % job["height"])
            if job["mode"] == "template":
                col.operator("svr2011.star_import", icon='IMPORT')
            col.label(text="Yours: %.2f m" % mine if mine else "Yours: not imported yet")
            row = col.row()
            row.enabled = mine > 0 and abs(mine - job["height"]) > 0.005
            row.operator("svr2011.star_match_height")
            col.separator()
        elif job["mode"] == "edit":
            col.label(text="Your made model (%.2f m)" % my_height())
            col.separator()
        col.operator("svr2011.star_check", icon='VIEWZOOM')
        col.operator("svr2011.star_send", icon='EXPORT', text="Send back to Mod Maker" if job["mode"] else "Send to Mod Maker")
        col.separator()
        col.label(text="Safe fixes:")
        col.operator("svr2011.star_fix_transforms")
        col.operator("svr2011.star_fix_weights")
        if job["model"]:
            core.draw_issues(col)


classes = (OT_check, OT_send, OT_fix_t, OT_fix_w, OT_match, SVR2011_OT_star_import, SVR2011_PT_star)


def register():
    core.link.on("star.open", open_model)
