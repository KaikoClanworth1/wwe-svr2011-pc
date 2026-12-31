# Blender and the Mod Maker: how to

The Mod Maker and Blender can pass models to each other on your PC: check and send a superstar, edit an arena,
replace a weapon's model. It is off until you switch it on, works only between programs on this PC, and sends
nothing to the internet.

Tested with Blender 5.2. Older versions show a warning and may not work.

## 1. Switch it on

In the Mod Maker, press **Blender** at the top right and tick **Let Blender connect**. A code of six characters
appears. It is new every time you switch the link on.

## 2. Connect Blender

The quick way: press **Open Blender** in the same popup. Blender starts already connected; nothing to install, no
code to type. (**Edit in Blender** and **Template to Blender** start it the same way when it is not open.)

Your own Blender, already open: install the add-on once (Blender: Edit > Preferences > Add-ons > Install from Disk,
pick `svr2011_companion.zip`; **Show the add-on** in the popup opens its folder), then in the 3D view open the side
bar (N), the tab **SvR 2011**, type the code and press **Connect**.

## 3. The buttons

**Superstar** (Blender, with your avatar open): click the skeleton, then
- **Check with Mod Maker**: lists what is wrong for the game, what will not work and what to do, in the same words
  as the Mod Maker's own model check.
- **Apply scale and rotation**, **At most 4 bones per vertex**: two safe fixes; Ctrl+Z undoes them.
- **Send to Mod Maker**: the avatar becomes the model on the Superstar page. Go on there as with any FBX.

**Arena** (Mod Maker, Arena page): **Edit in Blender** opens the arena in Blender, sorted into collections (Ring,
Ringside, Entrance and stage, Hall, Other). Move, reshape, repaint; put new things into **New objects**. Then in
Blender press **Send back to Mod Maker**: the changes and the textures come back as your arena project.

**Weapon** (Mod Maker, Weapons page, My own 3D model): **Template to Blender** opens the weapon yours will act like
as a see-through guide. Model yours over it in the collection **SvR weapon (yours)**, then press **Send back to Mod
Maker** in Blender.

## 4. Good to know

- Send back never throws your earlier work away without a copy: what it replaces is kept. The popup of the
  **Blender** button shows how large the kept copies are and where they lie, with a button to delete them.
- One Blender at a time can be connected.
- If Blender says the Mod Maker does not answer: is the Mod Maker open, and is **Let Blender connect** ticked?

## Face movements (shape keys)

The game moves a face with bones. An avatar without the game's face bones can still open its mouth and shut its
eyes if it has shape keys for that. The panel "Face movements" in Blender lists the three movements the game takes
(mouth open, left eye shut, right eye shut) and which shape key of your avatar is taken for each. The keys are found
by their names (VRChat, ARKit and MMD names); pick another one in the list if the wrong one was found. The Mod Maker
turns them into weights on the game's jaw and eyelid bones, so the look is close, not exact. Every other shape key
has no use in the game. An avatar that already has the game's face bones is left as it is.
