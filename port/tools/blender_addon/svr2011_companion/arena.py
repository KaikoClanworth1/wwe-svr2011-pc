# Arena: "Edit in Blender" on the Mod Maker's Arena page opens the arena here, sorted into collections. Edit it,
# add objects (inside the "SvR arena" collection), paint or swap textures; "Send back to Mod Maker" exports it with the
# objects' svr_ properties kept and the changed or new pictures saved into the job's textures folder.
import os

import math

import bmesh
import bpy
import mathutils

from . import core, wire

ROOT = "SvR arena"
ZONES = {"ring": "Ring", "ringside": "Ringside", "entrance": "Entrance and stage", "free": "Hall"}
NEW = "New objects"
job = {"name": "", "folder": "", "sent": 0, "title": ""}


def _child(parent, name):
    col = bpy.data.collections.get(name)
    if col is None:
        col = bpy.data.collections.new(name)
    if col.name not in parent.children:
        parent.children.link(col)
    return col


def _opaque(material):
    """The game's colour alpha is a shine level, not see-through: Blender's FBX import wires it to Alpha. Unwired."""
    if not material or not material.use_nodes:
        return
    for node in material.node_tree.nodes:
        if node.type == 'BSDF_PRINCIPLED':
            alpha = node.inputs.get("Alpha")
            for l in list(alpha.links) if alpha else []:
                material.node_tree.links.remove(l)
            if alpha:
                alpha.default_value = 1.0


GUIDE = "SvR guide (not sent)"
GUIDE_NAME = "Where the superstars walk in"


def _walk_guide(stage):
    """The way to the ring as a strip of wires, where the game walks the superstars: on the floor up to the ramp's
    start, rising to the stage's height at its end ("stage": {"flat", "height", "ramp": [z0, z1], "from", "to"} in the
    game's units of 10 cm; a flat arena: on the floor all the way). A guide: in a collection of its own outside the
    arena's, locked, never sent back. The user (30 Dec): "marked where the stage will be ... so if it a flat arena
    then they don't float"."""
    if not isinstance(stage, dict):
        return None
    try:
        flat = bool(stage.get("flat"))
        height = 0.0 if flat else float(stage.get("height", 18.0))
        z0, z1 = [float(v) for v in (stage.get("ramp") or [90.0, 238.0])[:2]]
        start, end = float(stage.get("from", 60.0)), float(stage.get("to", 330.0))
    except (TypeError, ValueError):
        return None
    # (the game: x across, z towards the stage, y down, 10 cm a unit -> Blender: X, Y, Z up, metres)
    line = [(start, 0.0), (z0, 0.0), (z1, height), (end, height)] if not flat and z1 > z0 else [(start, 0.0), (end, 0.0)]
    half = 0.6
    verts, faces = [], []
    for z, h in line:
        verts += [(-half, z * 0.1, h * 0.1), (half, z * 0.1, h * 0.1)]
    for i in range(len(line) - 1):
        faces.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
    old = bpy.data.objects.get(GUIDE_NAME)
    if old is not None:
        bpy.data.objects.remove(old, do_unlink=True)
    me = bpy.data.meshes.new(GUIDE_NAME)
    me.from_pydata(verts, [], faces)
    ob = bpy.data.objects.new(GUIDE_NAME, me)
    core.collection(GUIDE).objects.link(ob)
    ob.display_type = 'WIRE'
    ob.show_in_front = True
    ob.hide_select = True
    ob.hide_render = True
    return ob


RING_BUILT = "SvR ring as the game builds it (not sent)"
# The game builds the ring in code from single pieces lying at the arena's middle: one rope a side (models 960-963) put
# out to its side at three heights, a corner pad (964-967) at three heights, one turnbuckle link (952) at four corners
# and three heights, an apron panel (973 on the x sides, 974 on the z sides) on two sides each. The Mod Maker's 3D view
# does the same (editor.cpp: RoleOf, RopeOffset, RopeY, TurnbuckleAt). Game units of 10 cm, y down.
_MAT_Y, _ROPE_BASE, _ROPE_GAP, _ROPE_OUT, _APRON_OUT, _POST = -12.0, 3.4, 4.2, 28.5, 31.9, -32.0
_SIDE_ROPE = (962, 961, 960, 963)
_NOT_DRAWN = set(range(956, 960)) | {40200, 31000, 32000}   # (the ropes' shadow strips and helper models the game places itself)


def _rope_y(r):
    return _MAT_Y - _ROPE_BASE - r * _ROPE_GAP


def _rope_offset(model):
    return {960: (0.0, 0.0, _ROPE_OUT), 961: (-_ROPE_OUT, 0.0, 0.0), 962: (0.0, 0.0, -_ROPE_OUT)}.get(model, (_ROPE_OUT, 0.0, 0.0))


def _turnbuckle(corner, y):
    d = -math.pi / 4
    ox = _POST - (_POST * math.cos(d) + _POST * math.sin(d))
    oz = _POST - (-_POST * math.sin(d) + _POST * math.cos(d))
    a = corner * math.pi / 2
    return (ox * math.cos(a) + oz * math.sin(a), y, -ox * math.sin(a) + oz * math.cos(a)), a + d


def _placements(model, per_rope):
    """Where the game puts copies of that ring model: [((x, y, z), yaw about the vertical)] in the game's units."""
    if 960 <= model <= 963:
        return [] if per_rope else [(tuple(a + b for a, b in zip(_rope_offset(model), (0.0, _rope_y(r), 0.0))), 0.0) for r in range(3)]
    if 900 <= model <= 911:
        off = _rope_offset(_SIDE_ROPE[(model - 900) % 4])
        return [((off[0], _rope_y((model - 900) // 4), off[2]), 0.0)]
    if 964 <= model <= 967:
        return [((0.0, _rope_y(r), 0.0), 0.0) for r in range(3)]
    if model == 952:
        return [_turnbuckle(c, _rope_y(r)) for c in range(4) for r in range(3)]
    if model in (973, 974):
        out = []
        for side in range(2):
            yaw = (0.0 if model == 974 else math.pi / 2) + side * math.pi
            out.append(((-_APRON_OUT * math.sin(yaw), 0.0, -_APRON_OUT * math.cos(yaw)), yaw))
        return out
    return []


def _ring_as_built(objects):
    """The ring as the game shows it: copies of its ropes, pads, turnbuckles and apron panels where the game puts them
    (they share the pieces' meshes and pictures: paint a piece and every copy shows it). Copies only: in a collection
    of their own outside the arena's, locked, never sent back. The pieces themselves stay where the file has them, at
    the ring's middle, inside it. The helper models the game never draws are hidden. -> how many copies."""
    by_id = {}
    for ob in objects:
        if ob.type == 'MESH' and "svr_id" in ob.keys():
            by_id[int(ob["svr_id"])] = ob
    per_rope = any(900 <= i <= 911 for i in by_id)
    made = 0
    for model, ob in by_id.items():
        if model in _NOT_DRAWN:
            ob.hide_set(True)
            continue
        for (x, y, z), yaw in _placements(model, per_rope):
            # (the game: x across, y down, z to the stage; a turn about the vertical -> Blender: about Z, the other way)
            move = mathutils.Matrix.Translation((x * 0.1, z * 0.1, -y * 0.1)) @ mathutils.Matrix.Rotation(-yaw, 4, 'Z')
            copy = ob.copy()   # (the same mesh and materials)
            copy.name = "%s (as built)" % ob.name.split("__")[0]
            for key in list(copy.keys()):
                if key.startswith("svr_"):
                    del copy[key]
            core.collection(RING_BUILT).objects.link(copy)
            copy.matrix_world = move @ ob.matrix_world
            copy.hide_select = True
            copy["copy_of"] = ob.name
            made += 1
    return made


MIRRORED = "SvR mirrored halves (not sent)"


def _mirrored_halves(objects, ids):
    """The game draws some models twice, the second time mirrored across the arena's middle (half the fences, stands
    and truss are stored once; the Mod Maker names them in arena.open "mirrored"). Here: a locked copy of each,
    mirrored in X, sharing its mesh and pictures, in a collection of its own that is never sent back. -> how many."""
    try:
        wanted = {int(i) for i in ids or []}
    except (TypeError, ValueError):
        return 0
    flip = mathutils.Matrix.Scale(-1.0, 4, (1.0, 0.0, 0.0))
    made = 0
    for ob in objects:
        if ob.type != 'MESH' or "svr_id" not in ob.keys() or int(ob["svr_id"]) not in wanted:
            continue
        copy = ob.copy()
        copy.name = "%s (mirrored)" % ob.name.split("__")[0]
        for key in list(copy.keys()):
            if key.startswith("svr_"):
                del copy[key]
        core.collection(MIRRORED).objects.link(copy)
        copy.matrix_world = flip @ ob.matrix_world
        copy.hide_select = True
        copy["copy_of"] = ob.name
        made += 1
    return made


def _drop_orphan_copies():
    """A copy whose piece was deleted goes too (the ring's copies and the mirrored halves). Looked at once a second."""
    for name in (RING_BUILT, MIRRORED):
        col = bpy.data.collections.get(name)
        for copy in list(col.objects) if col else []:
            source = bpy.data.objects.get(str(copy.get("copy_of", "")))
            if source is None or not source.users_scene:
                bpy.data.objects.remove(copy, do_unlink=True)
    return 1.0


def _show_pictures():
    """The 3D views show the arena with its pictures (solid shading, coloured by texture): quick with hundreds of
    pictures. Material Preview, at the 3D view's top right, shows it lit."""
    wm = bpy.context.window_manager
    for window in (wm.windows if wm else []):
        for area in window.screen.areas:
            if area.type == 'VIEW_3D':
                for space in area.spaces:
                    if space.type == 'VIEW_3D':
                        try:
                            space.shading.type = 'SOLID'
                            space.shading.color_type = 'TEXTURE'
                        except (TypeError, AttributeError):
                            pass


def open_arena(args):
    """The Mod Maker's request arena.open: {job, folder, model, name}."""
    folder = str(args.get("folder", ""))
    path = wire.inside(folder, args.get("model", ""))
    if not path or not path.lower().endswith(".fbx") or not os.path.isfile(path):
        raise wire.LinkError("The arena did not arrive.")
    old = bpy.data.collections.get(ROOT)
    if old is not None and len(old.all_objects):
        raise wire.LinkError("An arena from the Mod Maker is open in this Blender already. Open a new file (File > New) and press Edit in Blender again.")
    core.clear_start_scene()
    try:
        glow_ids = {str(int(i)) for i in args.get("glows") or []}
    except (TypeError, ValueError):
        glow_ids = set()
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path, use_custom_props=True)
    root = core.collection(ROOT)
    counts = {}
    for ob in set(bpy.data.objects) - before:
        ob.select_set(False)   # (the importer leaves everything selected: "Make it fit" works on what the creator selects)
        ob["svr_job"] = str(args.get("job", ""))   # (it came from the Mod Maker with THIS job: see second_copies)
        name = ZONES.get(str(ob.get("svr_zone", "")), "Other")
        for c in list(ob.users_collection):
            c.objects.unlink(ob)
        _child(root, name).objects.link(ob)
        counts[name] = counts.get(name, 0) + 1
        for slot in ob.material_slots:
            _opaque(slot.material)
    new = _child(root, NEW)
    layer = bpy.context.view_layer.layer_collection.children.get(root.name)
    layer = layer.children.get(new.name) if layer else None
    if layer is not None:
        bpy.context.view_layer.active_layer_collection = layer  # what the user adds lands in "New objects"
    game_points()   # (counted once now, for the panel)
    walk = _walk_guide(args.get("stage"))
    glows = 0
    for ob in set(bpy.data.objects) - before:
        # (light glows and beams: the game adds them to the picture as light; solid, they hang over the ring as white
        # sheets and hide it. Drawn as wires - still there, still sent back. By name, or by the Mod Maker's "glows" ids.)
        low = ob.name.lower()
        if ob.type == 'MESH' and (any(k in low for k in ("glow", "beam", "flare")) or str(ob.get("svr_id", "")) in glow_ids):
            ob.display_type = 'WIRE'
            glows += 1
    ring = _ring_as_built(set(bpy.data.objects) - before)
    halves = _mirrored_halves(set(bpy.data.objects) - before, args.get("mirrored"))
    _show_pictures()
    job.update(name=str(args.get("job", "")), folder=folder, sent=0, title=str(args.get("name", "")))
    core.issues.clear()
    core.summary[0] = ""
    core.say("%s is open: %s. 1 Blender unit = 1 metre.%s" % (job["title"] or "The arena", ", ".join("%s %d" % kv for kv in sorted(counts.items())),
                                                           (" The ring's ropes, pads, turnbuckles and apron are shown where the game puts them (%d copies, not sent back)." % ring if ring else "") +
                                                           (" %d light glows are drawn as wires so they don't hide the arena." % glows if glows else "") +
                                                           (" %d parts the game draws a second time, mirrored, are shown as locked copies: change the part itself and its copy follows." % halves if halves else "") +
                                                           (" The strip \"%s\" shows the way to the ring: build the stage and the ramp under it (it is not sent back; its height is set in the Mod Maker)." % GUIDE_NAME if walk else "")))
    return {"objects": sum(counts.values())}


def save_pictures(objects, tex_dir):
    """Painted pictures saved where they are; pictures from elsewhere (new ones) copied into the job's textures
    folder as PNG, so the Mod Maker finds every picture beside the FBX. -> (changed, added)"""
    changed = added = 0
    seen = set()
    for ob in objects:
        for slot in ob.material_slots:
            mat = slot.material
            if not mat or not mat.use_nodes:
                continue
            for node in mat.node_tree.nodes:
                img = getattr(node, "image", None) if node.type == 'TEX_IMAGE' else None
                if img is None or img.name in seen or img.size[0] == 0:
                    continue
                seen.add(img.name)
                path = os.path.normcase(os.path.abspath(bpy.path.abspath(img.filepath))) if img.filepath else ""
                inside = path.startswith(os.path.normcase(os.path.abspath(tex_dir)) + os.sep)
                if inside:
                    if img.is_dirty:
                        img.save()
                        changed += 1
                    continue
                stem = os.path.splitext(os.path.basename(img.filepath) or img.name)[0]
                stem = "".join(c if c.isalnum() or c in "_-" else "_" for c in stem)[:40] or "picture"
                img.filepath_raw = os.path.join(tex_dir, stem + ".png")
                img.file_format = 'PNG'
                img.save()
                added += 1
    return changed, added


def _float_vectors(objects):
    """Blender's FBX exporter stops with an AssertionError on a custom property that is a list of three whole numbers
    (it writes every 3-list as a vector of floats and checks the type). An object, mesh or material brought in from
    another file or another add-on can carry one (the user, 30 Dec: a pasted terrain; Send back died with a page of
    traceback). Such lists are made floats for the export and put back after. -> [(owner, key, the list as it was)]"""
    owners, seen = [], set()
    for ob in objects:
        for idb in [ob, ob.data] + [slot.material for slot in ob.material_slots if slot.material]:
            if idb is not None and idb.as_pointer() not in seen:
                seen.add(idb.as_pointer())
                owners.append(idb)
    was = []
    for idb in owners:
        for key in list(idb.keys()):
            try:
                val = idb[key]
                lst = val.to_list() if hasattr(val, "to_list") else list(val) if isinstance(val, (list, tuple)) else None
            except (TypeError, AttributeError, KeyError):
                continue
            if lst and len(lst) == 3 and all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in lst) and any(isinstance(x, int) for x in lst):
                try:
                    idb[key] = [float(x) for x in lst]
                    was.append((idb, key, lst))
                except (TypeError, AttributeError, KeyError):
                    pass
    return was


def send_back():
    if not core.link.connected:
        raise wire.LinkError("Not connected to the Mod Maker.")
    root = bpy.data.collections.get(ROOT)
    if not job["name"] or root is None or not os.path.isdir(job["folder"]):
        raise wire.LinkError("No arena from the Mod Maker is open here: on its Arena page press Edit in Blender.")
    left_out = set(second_copies())
    objects = [ob for ob in root.all_objects if ob.type == 'MESH' and ob not in left_out and len(ob.data.polygons) > 0]   # (and nothing empty)
    if not objects:
        raise wire.LinkError("The \"%s\" collection is empty." % ROOT)
    if bpy.context.object is not None and bpy.context.object.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')  # (a paint or edit session's changes are written first)
    tex_dir = os.path.join(job["folder"], "textures")
    os.makedirs(tex_dir, exist_ok=True)
    changed, added = save_pictures(objects, tex_dir)
    # (what the creator had selected is selected again afterwards: the export needs everything selected, and left so,
    # the next Make it fit - which works on what is selected - thinned the whole arena: 183 of its own models changed)
    chosen = [ob for ob in bpy.context.view_layer.objects if ob.select_get()]
    for ob in bpy.context.view_layer.objects:
        ob.select_set(False)
    hidden = [ob for ob in objects if ob.hide_get()]
    for ob in objects:
        ob.hide_set(False)
        ob.select_set(True)
    job["sent"] += 1
    name = "arena_edit_%d.fbx" % job["sent"]
    was = _float_vectors(objects)
    try:
        try:
            bpy.ops.export_scene.fbx(filepath=os.path.join(job["folder"], name), use_selection=True, object_types={'MESH'},
                                     use_custom_props=True, path_mode='RELATIVE', bake_anim=False)
        except RuntimeError as e:
            # (said in a line, not as Blender's page of traceback: the last line of it names the cause)
            raise wire.LinkError("Blender could not write the arena for the Mod Maker: %s" % ([l.strip() for l in str(e).splitlines() if l.strip() and not l.strip().startswith("Location:")] or ["unknown error"])[-1][:160])
    finally:
        for idb, key, lst in was:
            try:
                idb[key] = lst
            except (TypeError, AttributeError, KeyError):
                pass
        for ob in objects:
            ob.select_set(False)
        for ob in chosen:
            try:
                ob.select_set(True)
            except (RuntimeError, ReferenceError):
                pass
        for ob in hidden:
            ob.hide_set(True)
    core.say("Sent (%d pictures changed, %d new). The Mod Maker is taking the arena..." % (changed, added))
    core.link.request("arena.return", {"job": job["name"], "model": name},
                      lambda ok, a: core.take_answer(ok, a, "The arena is back in the Mod Maker."))


# ---- how big it is, and "Make it fit" (the user's whole stage pasted in, 30 Dec: one object, 610,962 points, 450
# materials, 1.55 km across, 127 pictures). The game's old limits are unlocked, the Mod Maker warns over them.
# What fits (the Limit Breaking chat's numbers, 30 Dec; the Mod Maker has them as svrfmt/arena.h kPcArena...): points,
# triangle corners, meshes. The file's size (62 MB on PC, 21 MB on every device) and its memory are known only once
# the Mod Maker has packed it: it says so after Send back.
FITS_PC, FITS_EVERY = (1150000, 2400000, 4000), (350000, 590000, 900)
LIMIT_PICTURE_MB, RING_WIDE = 15.0, 6.0
KEPT = "SvR originals of Make it fit (not sent)"


def _pic_key(img):
    """One picture, however many times the importer made it (it makes one for every material that uses a file)."""
    path = bpy.path.abspath(img.filepath) if img.filepath else ""
    return os.path.normcase(os.path.normpath(path)) if path else "name:" + img.name.split(".")[0]


def _images_of(objects):
    out = {}
    for ob in objects:
        for slot in ob.material_slots:
            mat = slot.material
            for node in (mat.node_tree.nodes if mat and mat.use_nodes else []):
                if node.type == 'TEX_IMAGE' and node.image and node.image.size[0] > 0:
                    out[_pic_key(node.image)] = node.image
    return out


def _picture_mb(images):
    """About what the pictures weigh in the game (packed, a byte a pixel, with their smaller copies)."""
    return sum(img.size[0] * img.size[1] for img in images) * 1.33 / 1048576.0


def numbers(objects=None):
    """Points, meshes (a material on an object is one mesh in the game) and the pictures' MB of the arena here."""
    root = bpy.data.collections.get(ROOT)
    if objects is None:
        objects = [ob for ob in (root.all_objects if root else []) if ob.type == 'MESH']
    return (sum(len(ob.data.vertices) for ob in objects), sum(max(1, len(ob.material_slots)) for ob in objects), _picture_mb(_images_of(objects).values()))


_game_points = {}   # (mesh name, points, corners) -> its points in the game


def game_points(objects=None, count=True):
    """Points as the GAME has them: a point is one for every different normal or UV it carries (the user's stage:
    610,962 points here, 1,143,987 in the game). Counted once a mesh (a few seconds for a big one) and kept; with
    count False only what is already known is added up, and None says some of it is not known yet."""
    root = bpy.data.collections.get(ROOT)
    if objects is None:
        objects = [ob for ob in (root.all_objects if root else []) if ob.type == 'MESH']
    total = 0
    for ob in objects:
        me = ob.data
        key = (me.name, len(me.vertices), len(me.loops))
        if key not in _game_points:
            if not count:
                return None
            n = len(me.loops)
            if n == 0:
                _game_points[key] = 0
                continue
            import numpy
            vi = numpy.empty(n, dtype=numpy.int32)
            me.loops.foreach_get("vertex_index", vi)
            nr = numpy.empty(n * 3, dtype=numpy.float32)
            me.corner_normals.foreach_get("vector", nr)
            cols = [vi.astype(numpy.int64)] + [c for c in numpy.round(nr.reshape(n, 3) * 100).astype(numpy.int64).T]
            layer = me.uv_layers.active
            if layer is not None:
                uv = numpy.empty(n * 2, dtype=numpy.float32)
                layer.data.foreach_get("uv", uv)
                cols += [c for c in numpy.round(uv.reshape(n, 2) * 4096).astype(numpy.int64).T]
            _game_points[key] = int(len(numpy.unique(numpy.column_stack(cols), axis=0)))
        total += _game_points[key]
    return total


def corners(objects=None):
    """Triangle corners, as the game counts them: three a triangle (a face of n corners is n - 2 triangles)."""
    root = bpy.data.collections.get(ROOT)
    if objects is None:
        objects = [ob for ob in (root.all_objects if root else []) if ob.type == 'MESH']
    return sum(3 * (len(ob.data.loops) - 2 * len(ob.data.polygons)) for ob in objects)


def second_copies():
    """Meshes in the arena's collections that are NOT sent: second copies of the game's own pieces (they carry a
    piece's number but did not come from the Mod Maker with this job - pasted in from the file of an earlier job, the
    ring a second time) and the kept originals of Make it fit pasted in with them. Sent, the Mod Maker refused the
    whole arena over them (the user, 30 Dec: Send back refused three times)."""
    root = bpy.data.collections.get(ROOT)
    out = []
    meshes = [ob for ob in (root.all_objects if root else []) if ob.type == 'MESH']
    # (only a piece that is here twice is a second copy. One that is here once goes, whatever file it came from: with an
    # older .blend opened while a job is on, no piece carries this job's mark - all left out, the Mod Maker would take
    # the whole arena for deleted)
    have = {str(ob["svr_id"]) for ob in meshes if "svr_id" in ob.keys() and str(ob.get("svr_job", "")) == job["name"]}
    for ob in meshes:
        if ob.name.split(".")[0].endswith("(original)"):
            out.append(ob)
        elif "svr_id" in ob.keys() and str(ob.get("svr_job", "")) != job["name"]:
            if str(ob["svr_id"]) in have:
                out.append(ob)
            else:
                have.add(str(ob["svr_id"]))
    return out


def new_objects():
    """What the creator brought in: the meshes in the arena's collections that did not come from the Mod Maker."""
    root = bpy.data.collections.get(ROOT)
    skip = set(second_copies())
    return [ob for ob in (root.all_objects if root else []) if ob.type == 'MESH' and "svr_id" not in ob.keys() and ob not in skip]


def too_big():
    """A part brought in that is far larger than the arena's hall: (name, metres across) - or None."""
    worst = None
    root = bpy.data.collections.get(ROOT)
    for ob in [o for o in (root.all_objects if root else []) if o.type == 'MESH']:
        across = max(ob.dimensions)
        if across > 400.0 and (worst is None or across > worst[1]):
            worst = (ob.name, across)
    return worst


def _image_into(node, socket, depth=0):
    """The picture that feeds that input of a node (through a normal map node, a mix ...): its Image Texture node."""
    inp = node.inputs.get(socket) if node is not None else None
    for link in (inp.links if inp is not None else []):
        src = link.from_node
        if src.type == 'TEX_IMAGE':
            return src if src.image else None
        if depth < 3:
            for name in [i.name for i in src.inputs]:
                found = _image_into(src, name, depth + 1)
                if found is not None:
                    return found
    return None


def _look_of(mat):
    """What a material shows: its colour picture and every other picture it uses, each with the way it lies on the
    faces - None for a material with no colour picture. (A material carries several pictures - colour, normal map,
    shine - and the first one found is not the colour: joined by that, faces took another material's colour.)"""
    if not mat or not mat.use_nodes:
        return None
    bsdf = next((n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
    colour = _image_into(bsdf, "Base Color")
    if colour is None:
        return None
    look = []
    for inp in bsdf.inputs:
        node = _image_into(bsdf, inp.name)
        if node is not None:
            how = [node.extension, node.projection]
            for link in node.inputs[0].links:   # (a Mapping node: the picture's repeat, shift and turn; a UV Map node: which UVs)
                src = link.from_node
                if src.type == 'MAPPING':
                    how.append(tuple(round(v, 5) for i2 in src.inputs[1:4] for v in i2.default_value))
                    for l2 in src.inputs[0].links:
                        how.append(getattr(l2.from_node, "uv_map", l2.from_node.type))
                else:
                    how.append(getattr(src, "uv_map", src.type))
            look.append((inp.name, _pic_key(node.image), tuple(str(h) for h in how)))
        elif inp.name == "Base Color":
            look.append(("Base Color", tuple(round(v, 3) for v in inp.default_value[:3])))
    return tuple(sorted(look, key=str))


def _one_material_a_picture(ob):
    """Materials of an object that show the same picture become one (each material is a mesh of its own in the game)."""
    me = ob.data
    first, remap, keep = {}, [], []
    for i, mat in enumerate(me.materials):
        look = _look_of(mat)
        key = look if look is not None else "material %d" % i   # (no colour picture: it stays its own)
        if key not in first:
            first[key] = len(keep)
            keep.append(mat)
        remap.append(first[key])
    if len(keep) == len(me.materials):
        return 0
    idx = [0] * len(me.polygons)
    me.polygons.foreach_get("material_index", idx)
    gone = len(me.materials) - len(keep)
    me.materials.clear()
    for mat in keep:
        me.materials.append(mat)
    # (the faces' numbers are set AFTER the list is rebuilt: emptying the list resets them)
    me.polygons.foreach_set("material_index", [remap[i] if i < len(remap) else 0 for i in idx])
    me.update()
    return gone


STEPS = ("join", "reach", "normals", "flat", "thin", "pictures")


def make_it_fit(points, reach, pictures_mb=LIMIT_PICTURE_MB, steps=STEPS):
    """Make it fit: a lighter COPY of what the creator brought in takes its place in the arena; the originals are
    kept in this .blend, hidden, in a collection that is never sent. On the copy: materials that show one picture
    joined, what lies further from the ring than the camera's reach left out, the rest thinned to about `points`
    points, and its pictures made smaller (1024, then 512, then 256) until they weigh `pictures_mb` or less.
    -> one line with before and after."""
    root = bpy.data.collections.get(ROOT)
    # what is selected in the arena, else everything you brought in - but never the ring's own pieces (the game builds
    # the ring from them: thinned or replaced, the arena is refused) and never a second copy of a piece
    skip = set(second_copies())
    picked = [ob for ob in bpy.context.view_layer.objects if ob.type == 'MESH' and ob.select_get() and root and ob.name in root.all_objects and
              ob not in skip and str(ob.get("svr_zone", "")) != "ring"]
    mine = picked or new_objects()
    if not mine:
        raise wire.LinkError("Make it fit works on what you brought in, or on what you select: nothing here is new and nothing is selected.")
    before = numbers(mine)
    before_game = game_points(mine)
    kept = core.collection(KEPT)
    layer = bpy.context.view_layer.layer_collection.children.get(kept.name)
    copies = []
    for ob in mine:
        copy = ob.copy()
        copy.data = ob.data.copy()
        for i, mat in enumerate(copy.data.materials):
            if mat:
                copy.data.materials[i] = mat.copy()   # (the copy's pictures change, the original's must not)
        for c in ob.users_collection:
            c.objects.link(copy)
        for c in list(ob.users_collection):
            c.objects.unlink(ob)
        kept.objects.link(ob)
        name = ob.name
        ob.name = name + " (original)"   # (first: two objects can't have one name)
        copy.name = name
        copies.append(copy)
    if layer is not None:
        layer.hide_viewport = True
    joined = 0
    # beyond the camera's reach: faces with every corner further from the ring's middle than that
    cut = 0
    for ob in (copies if "reach" in steps else []):
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        world = ob.matrix_world
        far = set(v.index for v in bm.verts if (world @ v.co).xy.length > reach)
        out = [f for f in bm.faces if all(v.index in far for v in f.verts)]
        if out:
            cut += len(out)
            bmesh.ops.delete(bm, geom=out, context='FACES')
            bm.to_mesh(ob.data)
            ob.data.update()
        bm.free()
    # thinned: every copy by the same share
    # points that differ only in the way they are lit become one: the pasted model's own corner normals go, faces are
    # smooth where they meet at under 35 degrees and sharp where more (a wall and a roof stay two) - in the game a
    # point is one for every normal it carries, and this stage had about two a point
    # (when it fits as it is, nothing of its shape or shading is touched)
    corner_room = FITS_EVERY[1] if points <= FITS_EVERY[0] else FITS_PC[1]
    rest = [ob for ob in (root.all_objects if root else []) if ob.type == 'MESH' and ob not in copies and ob not in skip]
    corner_room = max(1000, corner_room - corners(rest))   # (the arena's own pieces have theirs already)
    fits = game_points(copies) <= points and corners(copies) <= corner_room
    for ob in (copies if "normals" in steps and not fits else []):
        me = ob.data
        if "custom_normal" in me.attributes:
            me.attributes.remove(me.attributes["custom_normal"])
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
        me.set_sharp_from_angle(angle=math.radians(35.0))
        me.update()
    # (triangle corners count too: no more than fit on every device - on PC, when more points than that are asked for)
    # first what costs nothing to look at: flat faces that are cut into many become one (walls, floors, roofs), without
    # crossing a picture's seam or a material's edge. Only then points are given up.
    if "flat" in steps and (game_points(copies) > points * 1.1 or corners(copies) > corner_room * 1.05):
        for ob in copies:
            if len(ob.data.vertices) < 16:
                continue
            mod = ob.modifiers.new("Make it fit (flat)", 'DECIMATE')
            mod.decimate_type = 'DISSOLVE'
            mod.angle_limit = 0.035   # (2 degrees)
            mod.delimit = {'UV', 'MATERIAL'}
            with bpy.context.temp_override(object=ob, active_object=ob, selected_objects=[ob]):
                bpy.ops.object.modifier_apply(modifier=mod.name)
    for _ in range(5 if "thin" in steps else 0):   # (seams between materials and pictures hold points back: again until it is near)
        now, now_corners = game_points(copies), corners(copies)   # (the game's points: what the limit counts)
        if points <= 0 or (now <= points * 1.1 and now_corners <= corner_room):
            break
        ratio = max(0.001, min(1.0, points / float(now), corner_room / float(max(1, now_corners))))
        for ob in copies:
            if len(ob.data.vertices) < 16:
                continue
            # near the ring little is given up, far away more (players stand near): a weight a point, by how far it is
            group = ob.vertex_groups.get("Make it fit: far") or ob.vertex_groups.new(name="Make it fit: far")
            world = ob.matrix_world
            near, far = {}, {}
            for v in ob.data.vertices:
                d = (world @ v.co).xy.length
                w = 0.1 if d < 100.0 else 1.0 if d > 300.0 else 0.1 + 0.9 * (d - 100.0) / 200.0
                near.setdefault(round(w, 1), []).append(v.index)
            for w, idx in near.items():
                group.add(idx, w, 'REPLACE')
            mod = ob.modifiers.new("Make it fit", 'DECIMATE')
            mod.vertex_group = group.name
            mod.vertex_group_factor = 4.0
            mod.ratio = ratio
            with bpy.context.temp_override(object=ob, active_object=ob, selected_objects=[ob]):
                bpy.ops.object.modifier_apply(modifier=mod.name)
    # pictures: smaller until they fit
    # materials that show one picture the same way become one - AFTER the thinning: while they are apart their edges
    # hold the thinning back from dragging a picture across its seam (joined first, the street came out pale and a
    # tower striped: seen by rendering each step alone, 30 Dec)
    joined = sum(_one_material_a_picture(ob) for ob in copies) if "join" in steps else 0
    images = _images_of(copies)
    for size in ((1024, 512, 256) if "pictures" in steps else ()):
        if _picture_mb(images.values()) <= pictures_mb:
            break
        for name, img in list(images.items()):
            if max(img.size) > size:
                if not img.get("svr_fit_copy"):   # (a copy of the picture: the original's file and pixels stay)
                    small = img.copy()
                    small["svr_fit_copy"] = 1
                    for ob in copies:
                        for slot in ob.material_slots:
                            for node in (slot.material.node_tree.nodes if slot.material and slot.material.use_nodes else []):
                                if node.type == 'TEX_IMAGE' and node.image and _pic_key(node.image) == name:
                                    node.image = small
                    img = small
                    images[name] = small
                k = size / float(max(img.size))
                img.scale(max(1, int(img.size[0] * k)), max(1, int(img.size[1] * k)))
    after = numbers(copies)
    return ("Made to fit, on a copy (the originals are kept, hidden, in \"%s\"): %s points in the game -> %s (here %s -> %s), %d meshes -> %d, pictures %.0f MB -> %.0f MB. "
            "%s triangle corners now. %d materials joined, %d faces beyond %d m left out." % (KEPT, format(before_game, ","), format(game_points(copies), ","), format(before[0], ","), format(after[0], ","), before[1], after[1], before[2], after[2],
                                                                                                    format(corners(copies), ","), joined, cut, int(reach)))


class SVR2011_OT_arena_fit(bpy.types.Operator):
    bl_idname = "svr2011.arena_fit"
    bl_label = "Make it fit"
    bl_description = ("A lighter copy of what you brought in takes its place: fewer points, smaller pictures, nothing beyond the camera's reach. "
                      "Your originals stay in this file, hidden")
    bl_options = {'REGISTER', 'UNDO'}

    def execute(self, context):
        wm = context.window_manager
        try:
            core.say(make_it_fit(wm.svr2011_fit_points, wm.svr2011_fit_reach, wm.svr2011_fit_pictures))
        except wire.LinkError as e:
            core.say(str(e))
            self.report({'ERROR'}, str(e))
            return {'CANCELLED'}
        return {'FINISHED'}


class SVR2011_OT_arena_send(bpy.types.Operator):
    bl_idname = "svr2011.arena_send"
    bl_label = "Send back to Mod Maker"
    bl_description = "Send the arena, with your changes and textures, back to the Mod Maker's Arena page"

    def execute(self, context):
        try:
            send_back()
        except wire.LinkError as e:
            core.say(str(e))
            self.report({'ERROR'}, str(e))
            return {'CANCELLED'}
        return {'FINISHED'}


class SVR2011_PT_arena(bpy.types.Panel):
    bl_idname = "SVR2011_PT_arena"
    bl_label = "Arena"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "SvR 2011"

    @classmethod
    def poll(cls, context):
        return bool(job["name"])

    def draw(self, context):
        col = self.layout.column()
        col.label(text=job["title"] or "Arena")
        col.label(text="New things go in \"%s\"." % NEW)
        # how big it is, against what the game was made for
        points, meshes, mb = numbers()
        in_game = game_points(count=False)   # (counted when the arena opens and by Make it fit: never while drawing)
        have = (in_game if in_game is not None else points * 2, corners(), meshes)
        box = col.box().column(align=True)
        box.label(text="Points in the game: %s%s" % ("" if in_game is not None else "about ", format(have[0], ",")))
        box.label(text="(here %s: one for every normal or UV)" % format(points, ","))
        box.label(text="Triangle corners: %s" % format(have[1], ","))
        box.label(text="Meshes: %s    Pictures: about %d MB" % (format(have[2], ","), int(mb)))
        for label, limit in (("Fits on PC", FITS_PC), ("Fits on every device", FITS_EVERY)):
            over = [n for n, h, m in zip(("points", "corners", "meshes"), have, limit) if h > m]
            box.label(text=label if not over else "%s: no (%s)" % (label, ", ".join(over)), icon='ERROR' if over else 'CHECKMARK')
        for line in core.wrap("Up to %s points, %s corners, %s meshes on every device; %s / %s / %s on PC. The file's size is checked by the Mod Maker after Send back." % (
                tuple(format(v, ",") for v in FITS_EVERY) + tuple(format(v, ",") for v in FITS_PC)), 36):
            box.label(text=line)
        big = too_big()
        if big:
            for line in core.wrap("%s is %s m across; the ring is %d m wide. Is the scale right?" % (big[0], format(int(big[1]), ","), int(RING_WIDE)), 34):
                col.label(text=line, icon='QUESTION' if line.startswith(big[0]) else 'BLANK1')
        twice = len(second_copies())
        if twice:
            for n, line in enumerate(core.wrap("%d object%s second cop%s of the game's own pieces or kept originals (pasted in from another file): not sent." % (
                    twice, " is a" if twice == 1 else "s are", "y" if twice == 1 else "ies"), 34)):
                col.label(text=line, icon='INFO' if n == 0 else 'BLANK1')
        if new_objects() or big:
            wm = context.window_manager
            fit = col.box().column(align=True)
            fit.prop(wm, "svr2011_fit_points")
            fit.prop(wm, "svr2011_fit_reach")
            fit.prop(wm, "svr2011_fit_pictures")
            fit.operator("svr2011.arena_fit", icon='MOD_DECIM')
        col.operator("svr2011.arena_send", icon='EXPORT')
        core.draw_issues(col)


classes = (SVR2011_OT_arena_fit, SVR2011_OT_arena_send, SVR2011_PT_arena)


def register():
    core.link.on("arena.open", open_arena)
    bpy.types.WindowManager.svr2011_fit_points = bpy.props.IntProperty(
        name="Points to keep", description="About how many points what you brought in may have after Make it fit", default=250000, min=1000, max=2000000)
    bpy.types.WindowManager.svr2011_fit_reach = bpy.props.FloatProperty(
        name="Reach (m)", description="What lies further from the ring's middle than this is left out by Make it fit. The Mod Maker's own views draw to 500 m",
        default=500.0, min=10.0, soft_max=500.0, max=5000.0)
    if not bpy.app.timers.is_registered(_drop_orphan_copies):
        bpy.app.timers.register(_drop_orphan_copies, first_interval=1.0, persistent=True)


    # (the Limit Breaking chat's rule leaves room for about 40 MB of pictures on PC beside a thinned stage; every
    # device has 21 MB for the whole file, so about 15 MB of pictures. Its final numbers go into svrfmt/arena.h.)
    bpy.types.WindowManager.svr2011_fit_pictures = bpy.props.FloatProperty(
        name="Pictures (MB)", description="Pictures are made smaller until they weigh about this much. 40 is on the safe side for PC; every device needs about 15",
        default=40.0, min=2.0, max=400.0)


def unregister():
    if bpy.app.timers.is_registered(_drop_orphan_copies):
        bpy.app.timers.unregister(_drop_orphan_copies)
    for name in ("svr2011_fit_points", "svr2011_fit_reach", "svr2011_fit_pictures"):
        if hasattr(bpy.types.WindowManager, name):
            delattr(bpy.types.WindowManager, name)
