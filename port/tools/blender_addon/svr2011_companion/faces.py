# Face movements: the 2011 game moves a face with bones only. A model without those bones can still open its mouth
# and shut its eyes when it has shape keys for that: the Mod Maker turns three of them into weights on the game's
# jaw and eyelid bones. This panel lists those three, shows which shape key of the avatar is taken for each, and
# lets the user pick another one. Every other shape key has no use in the game (said so, not hidden).
import bpy

from . import core, star, wire

# (label, the name the Mod Maker knows for certain, the property holding a hand pick)
MOVES = (("Mouth open", "jawOpen", "svr2011_face_jaw"),
         ("Left eye shut", "eyeBlinkLeft", "svr2011_face_blink_l"),
         ("Right eye shut", "eyeBlinkRight", "svr2011_face_blink_r"))


def role(name):
    """0 mouth open, 1 left eye shut, 2 right eye shut, 3 both eyes, -1 none.
    The same rule as FaceShapeRole in the Mod Maker (svrfmt/char_fbx.cpp): keep the two in step."""
    n = "".join(c.lower() for c in name if ord(c) >= 0x80 or (c.isascii() and c.isalnum()))
    has = lambda s: s in n
    ends = n.endswith
    if has("\u30a6\u30a3\u30f3\u30af"):                 # MMD wink (left); "wink right"
        return 2 if has("\u53f3") else 1
    if n == "\u307e\u3070\u305f\u304d":                 # MMD blink
        return 3
    if has("blink") or has("eyeclose") or has("eyesclose") or has("wink") or has("au045"):
        if has("happy") or has("smile") or has("joy"):
            return -1
        left, right = has("left") or ends("l"), has("right") or ends("r")
        return 1 if left and not right else 2 if right and not left else 3
    if (n in ("\u3042", "a", "aa", "openmouth") or ends("jawopen") or ends("mouthopen") or ends("vaa")
            or ends("visemeaa") or ends("mouthaa") or has("au027")):
        return 0
    return -1


def keyed_meshes():
    try:
        _, meshes = star.avatar_objects()
    except wire.LinkError:
        return []
    return [m for m in meshes if m.data.shape_keys is not None and len(m.data.shape_keys.key_blocks) > 1]


def keys_of(mesh):
    return list(mesh.data.shape_keys.key_blocks)[1:]  # (without the basis)


def found(meshes, scene):
    """For each of the three movements: the shape key names taken for it, and whether the user picked them."""
    out = []
    for i, (_, _, prop) in enumerate(MOVES):
        pick = getattr(scene, prop, "")
        if pick and any(k.name == pick for m in meshes for k in keys_of(m)):
            out.append(([pick], True))
            continue
        names = []
        for m in meshes:
            for k in keys_of(m):
                r = role(k.name)
                if (r == i or (r == 3 and i in (1, 2))) and k.name not in names:
                    names.append(k.name)
        out.append((names, False))
    return out


class Picked:
    """While the model is written out, the user's picks carry the names the Mod Maker knows for certain and the keys
    it would have taken by name instead carry neutral ones. Every name is put back afterwards."""

    def __init__(self, scene):
        self.scene, self.back = scene, []

    def __enter__(self):
        meshes = keyed_meshes()
        picks = {i: getattr(self.scene, prop, "") for i, (_, _, prop) in enumerate(MOVES)}
        picks = {i: p for i, p in picks.items() if p and any(k.name == p for m in meshes for k in keys_of(m))}
        if not picks:
            return self
        todo = []
        for m in meshes:
            for k in keys_of(m):
                mine = {i for i, p in picks.items() if p == k.name}
                r = role(k.name)
                auto = {r} if r in (0, 1, 2) else {1, 2} if r == 3 else set()
                want = mine if mine else auto - set(picks)   # (a movement picked by hand is taken from that key only)
                if 0 in want and len(want) > 1:
                    want = {0}
                if want == auto:
                    continue
                todo.append((k, "eyesClosed" if want == {1, 2} else MOVES[min(want)][1] if want else ""))
        # (all aside first, then the new names: Blender adds ".001" to a name that is still taken)
        for n, (k, new) in enumerate(todo):
            self.back.append((k, k.name))
            k.name = "svr_unused_%d" % n
        for k, new in todo:
            if new:
                k.name = new
        return self

    def __exit__(self, *a):
        for n, (k, name) in enumerate(self.back):
            k.name = "svr_back_%d" % n
        for k, name in self.back:
            k.name = name
        return False


class SVR2011_OT_face_auto(bpy.types.Operator):
    bl_idname = "svr2011.face_auto"
    bl_label = "Pick by name again"
    bl_description = "Forget the shape keys picked by hand: the ones found by their names are taken"

    def execute(self, context):
        for _, _, prop in MOVES:
            setattr(context.scene, prop, "")
        return {'FINISHED'}


class SVR2011_PT_faces(bpy.types.Panel):
    bl_idname = "SVR2011_PT_faces"
    bl_label = "Face movements"
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = "SvR 2011"
    bl_options = {'DEFAULT_CLOSED'}

    def draw(self, context):
        col = self.layout.column()
        meshes = keyed_meshes()
        if not meshes:
            for line in core.wrap("This avatar has no shape keys (or no skeleton is picked). Its face moves in the game "
                                  "only if the model has the game's own face bones."):
                col.label(text=line)
            return
        face = max(meshes, key=lambda m: len(m.data.shape_keys.key_blocks))
        got = found(meshes, context.scene)
        for (label, _, prop), (names, picked) in zip(MOVES, got):
            box = col.box()
            box.label(text=label, icon='CHECKMARK' if names else 'X')
            if names:
                box.label(text=("Picked: " if picked else "Found: ") + ", ".join(names[:3]) + (" ..." if len(names) > 3 else ""))
            else:
                box.label(text="No shape key found for this.")
            box.prop_search(context.scene, prop, face.data.shape_keys, "key_blocks", text="")
        if any(p for _, p in got):
            col.operator("svr2011.face_auto")
        used = {n for names, _ in got for n in names}
        rest = sum(1 for m in meshes for k in keys_of(m) if k.name not in used)
        col.separator()
        for line in core.wrap("The game takes these three only: mouth open and each eye shut. They are turned into "
                              "weights on its jaw and eyelid bones, so the look is close, not exact. The other %d "
                              "shape key(s) of this avatar have no use in the game." % rest):
            col.label(text=line)
        for line in core.wrap("Seen on a made-up test head only so far, not yet in a match."):
            col.label(text=line)


classes = (SVR2011_OT_face_auto, SVR2011_PT_faces)


def register():
    for label, _, prop in MOVES:
        setattr(bpy.types.Scene, prop, bpy.props.StringProperty(
            name=label, description="The shape key to take for \"%s\" (empty: found by its name)" % label))


def unregister():
    for _, _, prop in MOVES:
        delattr(bpy.types.Scene, prop)
