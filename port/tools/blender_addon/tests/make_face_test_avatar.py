# blender -b --factory-startup --python make_head.py -- <stock.fbx> <out.fbx>
# The face test avatar: a stock superstar whose face bones are gone (their weights folded into the head bone) and
# whose mouth and lids move by shape keys instead (jawOpen, eyeBlinkLeft, eyeBlinkRight), made by turning the stock
# jaw and lid bones before they are removed. What a VRChat-style avatar looks like to the Mod Maker.
import math, os, sys
import bpy
from mathutils import Matrix, Vector

src, out = sys.argv[sys.argv.index("--") + 1:][:2]
for o in list(bpy.data.objects):
    bpy.data.objects.remove(o)
bpy.ops.import_scene.fbx(filepath=src)
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
meshes = [o for o in bpy.data.objects if o.type == 'MESH']
FACE = ("kuchi", "mabuta", "mayu", "hoho", "meziri", "miken", "hana")
face_bones = [b.name for b in arm.data.bones if any(s in b.name.lower() for s in FACE)]
print("NOTE face bones", len(face_bones))
side = (arm.matrix_world.inverted().to_3x3() @ Vector((1, 0, 0))).normalized()  # left-right, in the skeleton's space
up_w = Vector((0, 0, 1))


def positions():
    dg = bpy.context.evaluated_depsgraph_get()
    return {o.name: [v.co.copy() for v in o.evaluated_get(dg).data.vertices] for o in meshes}


def turn(bone, angle):
    pb = arm.pose.bones[bone]
    head = pb.bone.head_local
    pb.matrix = Matrix.Translation(head) @ Matrix.Rotation(angle, 4, side) @ Matrix.Translation(-head) @ pb.bone.matrix_local
    bpy.context.view_layer.update()


def rest_pose():
    for pb in arm.pose.bones:
        pb.matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()


def moved_down(base, now):
    """Mean world height change of the vertices that moved."""
    tot = n = 0
    for o in meshes:
        for a, b in zip(base[o.name], now[o.name]):
            if (a - b).length > 1e-5:
                tot += ((o.matrix_world @ b) - (o.matrix_world @ a)).dot(up_w)
                n += 1
    return tot / max(n, 1), n


base = positions()
shapes = {}
for key, bone, angle in (("jawOpen", "d_kuchi", 0.30), ("eyeBlinkLeft", "l_mabuta", 0.55), ("eyeBlinkRight", "r_mabuta", 0.55)):
    turn(bone, angle)
    now = positions()
    dz, n = moved_down(base, now)
    if dz > 0:  # (went up: the other way round)
        rest_pose()
        turn(bone, -angle)
        now = positions()
        dz, n = moved_down(base, now)
    print("NOTE %s: %d vertices moved, mean height change %.2f mm" % (key, n, dz * 1000))
    shapes[key] = now
    rest_pose()

for o in meshes:
    use = {k: p[o.name] for k, p in shapes.items() if any((a - b).length > 1e-5 for a, b in zip(base[o.name], p[o.name]))}
    if use:
        o.shape_key_add(name="Basis")
        for k, pos in use.items():
            sk = o.shape_key_add(name=k)
            for i, p in enumerate(pos):
                sk.data[i].co = p
    # the face bones' weights go to the head bone
    head = o.vertex_groups.get("atama")
    groups = [g for g in o.vertex_groups if g.name in face_bones]
    if groups:
        if head is None:
            head = o.vertex_groups.new(name="atama")
        idx = {g.index for g in groups}
        for v in o.data.vertices:
            w = sum(g.weight for g in v.groups if g.group in idx)
            if w > 0:
                head.add([v.index], w, 'ADD')
        for g in groups:
            o.vertex_groups.remove(g)
    print("NOTE mesh %s: shape keys %s, face groups folded %d" % (o.name, sorted(use), len(groups)))

bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode='EDIT')
for name in face_bones:
    arm.data.edit_bones.remove(arm.data.edit_bones[name])
bpy.ops.object.mode_set(mode='OBJECT')
print("NOTE bones left", len(arm.data.bones))
for o in bpy.data.objects:
    o.select_set(o == arm or o in meshes)
os.makedirs(os.path.dirname(out), exist_ok=True)
bpy.ops.export_scene.fbx(filepath=out, use_selection=True, object_types={'ARMATURE', 'MESH'}, add_leaf_bones=False, bake_anim=False,
                         use_mesh_modifiers=False, mesh_smooth_type='FACE', path_mode='COPY', embed_textures=False)
print("NOTE written", os.path.getsize(out))
sys.stdout.flush()
os._exit(0)
