# Blender Companion: design

Branch `blender-companion` (from room-maker 0c0514a0). The user's request of 29 Dec 2026: a Blender add-on that
works with the Mod Maker on the same PC, so models go both ways with a button instead of files picked by hand.

Status (29 Dec, evening): written on both sides, in order: the link, weapons, superstar check + send, arena round
trip. Shape keys: only the reading (section 5).
- Proven, 29 Dec, in the built Mod Maker (the Mod Maker chat's common build d5352470, hidden) with a Blender 5.2 in
  background mode: pairing; the weapon round trip (kendo stick template to Blender, a shape sent back, on the Weapons
  page); the superstar check + send (a made block figure: rig found, 19 of 19 bones, the report's lines shown in
  Blender, a shape key picked by hand goes out as `jawOpen` and its name is put back, the model lands on the
  Superstar page); the arena round trip on SmackDown (209 objects) and Bragging Rights (206): opened in about 5 s,
  sorted into the collections, sent back untouched = "0 models changed", one object moved + one new box + one new
  picture = that object named, 1 object and 1 texture added. Tests: `tools/blender_addon/tests/blender_*_test.py`.
  The link code against the stand-in server: `tests/test_wire.py`, all checks pass; against the real Mod Maker the
  Mod Maker chat runs it.
- Found and fixed on the way: an untouched arena came back as "1 models changed" (svrfmt `SameGeometry` rounded
  both sides to a grid; it now matches corners to the mesh's vertices within half a millimetre and compares
  triangle sets).
- Proven later on 29 Dec, hidden, on the common builds ca864510 and 1d1174d3: half a millimetre - untouched = 0
  changed on both arenas, one point of one object moved 2 mm = counted, only that object named; the Superstar
  page's FBX make to its end (58 s, the face step in its report); "Open Blender" - the Mod Maker starts Blender
  itself (test aid `SVR2011_TEST_BLENDER_OPEN`: in background mode, no window), it pairs with the launch secret
  from its environment, the template arrives, the weapon comes back (`run` of `blender_weapon_test.py ... launch`);
  the link switched off - no listener, no Blender started, the status line says "Switch the Blender link on
  first"; `package.ps1 -WithModMaker` as a whole into a folder outside the checkout (imports checked, release guard
  passed, the add-on, `start_session.py` and the install zip in the PC zip, the tests left out).
- Found and fixed by the "off" test: the page wrote "... goes to Blender" over the reason when the send could not
  go (link off, Blender not found). `SendWhenPaired` answers false now and the reason stays.
- Proven on 30 Dec in a Blender WITH a window (5.2.2, on the user's yes; tests/blender_window_test.py, the add-on as one copy in a test profile, its operators called as the buttons call them, the link carried by the add-on's own timer): a wrong code refused in words, Connect, the kendo stick template arriving, the Weapon panel, an empty Send back refused in words, a new object landing in the collection of yours, Send back, the Mod Maker's answer in the panel, Disconnect. Only the weapon route was tried there; no mouse click was made.
Not proven: a real mouse click on the buttons, the superstar and arena routes in a windowed Blender, a real avatar from the user, anything of the faces in a match.
- Changed from the first design: the switch and the code are in the popup of a "Blender" button at the top right
  (the Mod Maker has no settings page); the collections are by the export's own `svr_zone` (Ring, Ringside, Entrance
  and stage, Hall, Other, New objects); the weapon template is an OBJ (the existing object export); Send back imports
  onto the arena as it was exported, the project's edits included, and keeps the project's arena before it as
  `before\arena_before.pac`.
- Added on Main's list (29 Dec): a time limit for the pairing (10 s) and for a half frame (15 s), the frame length
  checked before memory is taken (1 MB), JSON depth 64; a Blender the Mod Maker starts gets a 32-byte random secret
  for one pairing within two minutes, not the six characters; a file name is refused for `..`, a drive, `name:stream`,
  `~` (8.3 names), device names (CON, NUL, COM1 ...), a trailing dot or space, and when its real path (links and
  junctions followed) leaves the job folder; older jobs of a kind are cleared when a new one starts and at start-up,
  their `before` copies stay, and the Blender popup shows the kept copies' size, the folder, and a Delete button.
  Checked in the code: `Mods\.convert` is in no .svrmod (mods are zipped from explicit file lists, and the launcher's
  mod scans skip dot folders); the launcher's Remove junk files looks at the mod kinds' folders, `.incoming` and
  `.compare` only, so it neither lists nor removes a kept copy; Report a problem takes only the newest `report.json`
  and `.log` text from `.convert`.
- Blender versions: tested on 5.2 only (the one installed); older ones get a warning line in the panel, nothing is
  claimed for 4.x.
- Faces, written 29 Dec (way A): the FBX reader carries three shape keys by name (`FaceShapeRole`: jaw open, left
  blink, right blink; VRChat `vrc.v_aa`, ARKit `jawOpen` / `eyeBlinkLeft`, MMD, `Mouth_Open`, `Blink` ...) into the
  build input as per-vertex moves; `tools/face_shapes.py` turns them into weights on the game's face bones with the
  2K24 converter's functions, before `svr11_build.py` builds. Proven: on a made-up head (a sphere with a jaw-turn
  shape of 0.3 rad and two blink shapes) against a stock template, the step finds the hinge and the 0.3 rad, gives
  the jaw and the lids their vertices, and with the fine bones on spreads lips, brows, cheeks and nose, 4 bones a
  vertex at most. Proven 29 Dec on a test avatar (`tests/make_face_test_avatar.py`: a stock superstar with its 29
  face bones removed and jawOpen / eyeBlinkLeft / eyeBlinkRight shape keys made from the jaw and lid bones' turns):
  the reader carries the keys into build.json (13 meshes), the step finds the jaw turn (0.2955 rad for 0.30 made).
  Byte for byte: the same avatar without shape keys builds the same file as with the step off, and a model that has
  the game's face bones builds the same file with or without shape keys. Not proven: anything in the game (three
  short games asked for: the avatar with the step, without it, and the stock model as the reference).
  Test aid `SVR2011_TEST_FACE_ONLY=jaw,lids` (the small proof) / `none` (the same avatar as today).
The user, 29 Dec: "Yes this goes into 2.3.0". Nothing merges to main without the lead chat.

## 1. The two halves

- **Add-on**: one folder `port/tools/blender_addon/svr2011_companion/` (zipped for install), pure Python, no
  packages beyond Blender's own. A side panel "SvR 2011" in the 3D view. Target Blender 4.2 LTS and newer; the only
  Blender on the build PC is 5.2, so that is the version tested until another is allowed to be downloaded.
- **Mod Maker side**: `modmaker/blender_link.cpp/.h` (the listener, the pairing, the request table) plus one small
  hook per page. Everything a request does goes through code the pages already have.

## 2. The link

- **Transport**: TCP on `127.0.0.1` only (bound to loopback, never `0.0.0.0`). The Mod Maker listens; Blender
  connects. Port 47611, the next free one up to 47620 if taken. No internet, no other host, nothing sent anywhere.
- **Off by default**: `Settings.blender_link` (settings.txt `blender_link=1`). Off = no socket is opened at all.
  (Opening a listening socket on loopback does not raise a firewall question; binding to all addresses would.)
- **Pairing**: when the link is switched on the Mod Maker makes a new 6-character code (shown in the popup of the
  "Blender" button at the top right, where the switch is) and forgets it when the link goes off or the app closes. The add-on asks for the code once per
  Blender session. When the Mod Maker itself starts Blender ("Edit in Blender"), it hands port and code to that one
  process in its environment, so nothing is typed.
- **Proof of the code**: the code never crosses the wire. Mod Maker sends a random nonce; Blender answers
  `HMAC-SHA256(code, nonce + its own nonce)`; Mod Maker answers the same over Blender's nonce (both sides prove
  it). Three wrong answers close the listener for 30 s. Every later frame carries the session id from the handshake.
- **Not HTTP on purpose**: frames are `SVRL` + 4-byte length + UTF-8 JSON. A web page in a browser can only send
  HTTP or WebSocket openings to a local port; those fail the first four bytes and the connection is dropped before
  anything is read. A request without a paired session is refused.
- **Named requests only**: a frame is `{"id": n, "req": "<name>", "args": {...}}` or `{"id": n, "ok": bool, ...}`.
  The names are a fixed table (below). No frame carries code, a script, a command line or a path to run. Fix
  buttons run functions that are part of the add-on, chosen by a fixed id.
- **Files**: both programs are on one PC, so files do not travel through the socket. Each job gets a folder
  `<game>\Mods\.convert\blender_link\<job>\`; a request names files **inside that folder** by relative name. Either
  side refuses a name with `..`, a drive or a root. The Mod Maker reads what comes back only through its normal
  importers (ufbx FBX reader, PNG reader), never as anything executable.
- **Send back keeps a copy**: before an arena / weapon / superstar model in a project is replaced, the old one is
  kept as `<job>\before\...` and the status line says where.
- **One connection**, one job at a time; a second Blender is told the link is busy.

### Requests

| Name | From | Does |
|---|---|---|
| `hello`, `auth` | Blender | the handshake: `hello {nonce}` -> `{nonce}`; `auth {proof = HMAC(code, "blender:" + theirs + ":" + mine)}` -> `{proof = HMAC(code, "modmaker:" + blender's + ":" + its own), session}` |
| `job.new` | Blender | a job folder for something Blender starts (superstar send) |
| `star.check` | Blender | `model.fbx` in the job folder -> the import report (level, text, fix, fix id) |
| `star.send` | Blender | the same FBX becomes the Superstar page's model (as "Model (.fbx)..." does) |
| `shapes.list` | Blender | the game's face movements and the face bones behind each |
| `shapes.map` | Blender | the avatar's shape-key names -> the proposed mapping, and which have none |
| `arena.open` | Mod Maker | job folder with `arena.fbx`, `textures\`, `scene.json` (collections) |
| `arena.return` | Blender | the edited `arena.fbx` + changed textures -> the Arena page's import |
| `star.open` | Mod Maker | job folder with a superstar FBX: `mode` "template" (Launch in Blender: the fighting style's model, to size yours against; never sent back) or "edit" (Send model to Blender: the made model itself) |
| `weapon.open` | Mod Maker | job folder with the template weapon FBX + its picture |
| `weapon.return` | Blender | the replaced mesh + picture -> the Weapons page's model import |
| `status` | either | a line for the other side's status bar |

## 3. What each button does

### Superstar (add-on panel)
- **Check with Mod Maker**: exports the visible armature + meshes to the job folder (Blender's FBX exporter,
  fixed options), sends `star.check`. The answer is `FbxInspect`'s list plus the rig map's result (`DetectRig`,
  unmapped main bones), shown in the panel as must fix / warning / tip, in the Mod Maker's own words.
- **Fix buttons**, only where the fix is safe and can be undone with Ctrl+Z: apply scale and rotation; limit
  weights to 4 per vertex and normalise; triangulate nothing (the importer does); remove not-a-number points; unhide
  /leave out hidden parts; rest pose to A-pose is NOT a button (not safe). Everything else stays advice.
- **Send to Mod Maker**: `star.send`; the Mod Maker comes to the front on the Superstar page at the import steps
  with the model loaded. The rest (attires, materials, Make) is the existing page.

### Arena
- **Launch in Blender** (30 Dec, the user's words; Superstar page, Look, step 1 Model, under the FBX picker): the page
  exports the fighting style's superstar into a new job folder and sends `star.open` (mode "template"); Blender is
  started if none is paired. The add-on puts it in the collection "SvR template (not sent)" (locked), and its
  Superstar panel shows the template's height, **Import my model** (an FBX, into "SvR superstar (yours)"), your
  model's height, **Make mine as tall as the template** (scales it and applies the scale; Ctrl+Z undoes it) and
  **Send back to Mod Maker** (`star.send`: your skeleton and meshes only, pictures copied beside the FBX). The
  Mod Maker's importer scales every model to the game's legs and sets Height to bring it back, within 0.8-1.25: a
  model made as tall as the template comes in at Height 1.
- **Send model to Blender** (top right of the step-by-step Superstar page, greyed until a model is made): the made
  model goes the same way with mode "edit" and lands in "SvR superstar (yours)". When it comes back the page makes
  it again at once, at the Height it had.
- A Blender the Mod Maker started for one of these two, with no .blend file of the player's open, closes itself
  after a good Send back. Any other Blender stays open.
- A job folder that still holds the Superstar page's FBX is not cleared when newer jobs come.
- Import my model: a material that came in with no picture gets the one lying beside the model file (named after
  the material or the mesh, else the only picture there), and it travels with Send back.
- Seen on 30 Dec, hidden (my own build of 6ce34fe12 + the next commit, a background Blender, a copy of the user's
  KaikoOptimized.fbx): the blender.exe check (not Blender refused twice, 5.2 taken and saved); Launch in Blender
  (template BIG SHOW 1.91 m, the model 1.30 m made 1.91 m, 164 shape keys kept, sent, the page's FBX); that model
  through Make: scaled x1.027, Height 0.97, its picture found (x1.561 when not sized first); Send model to Blender
  with that made model: 69 meshes to Blender, changed, back, made again by itself, scale x1.000. Pictures of the
  Settings section and of both buttons on the page. NOT seen: a click on the buttons in the Mod Maker's window, the
  windowed Blender closing by itself, an older Blender refused (none on this PC), what the Materials step's settings
  look like after the trip (the model is built again from its colour pictures), anything in a match.
- The edit trip keeps the Materials step's settings (30 Dec, Main's three points): the parts of a made model are
  named tooth_12 ..., not as the settings were saved, so each part coming back is matched to the mesh of the build
  before it by where its points are (the build's input, build.json), and a part reshaped all over by the name it
  left for Blender with (the job's model.fbx). It takes that mesh's material and kind; the status line after Make
  says how many were carried over, what could not be matched, and which parts are new (normal settings).
  NOT carried: edits made on the finished model in the Materials tab (another list, by the model's own mesh ids).
- The FBX reader joins a point's normals within 5 degrees into one vertex (all FBX imports): Blender hands corner
  normals back a hair apart (613 of 614 under 0.1 degrees in a measured file), which split 3 % more vertices a trip.
- Make keeps the Height only for the one Make that follows a model coming back (a parameter, no flag left behind).
- Seen hidden on 30 Dec (the user's model, a shine of 0.8 set by hand on its one mesh): 21600 vertices out, 21600
  back, the made model 22382 before and after; 70 of 70 parts matched (one of them reshaped all over), the builder
  got the shine on all 70. Not seen: a second trip in a row, an object added in Blender, a normal map picked by hand.
- After the user's first try (30 Dec, their three faults) and Main's next three points:
  - **Empty scene**: a Blender the Mod Maker has just started (its code in the environment), with no file open and
    nothing changed in it yet, loses its start scene (cube, camera, light) before the first model, template or
    arena loads. Any other Blender is left exactly as it is.
  - **One object a part**: the game holds a part as several pieces (Body_0, Body_1 ...). On "Send model to Blender"
    the add-on joins the pieces of one part with one picture into ONE object with ONE material, welds the points
    the cut doubled (only points from different pieces that face the same way) and puts every corner's normal back
    as it was. So it also comes back as one mesh: one row in the Materials step.
  - **Way back**: a joined part is matched to the mesh before by its points, else by its pieces' common name; the
    Materials TAB's edits (by the finished model's part numbers) go onto the parts of the model made again - a part
    takes an edit when half its points or more lie in edited pieces, or when it was reshaped all over and every
    piece of its part had one. An edit on one small piece among plain ones has no part to sit on any more: the
    status line counts it as not carried, and the button's tooltip and the status line say so BEFORE the trip.
  - **Swinging hair and cloth**: the made model's chain bones are named kami_bNN..., which no name rule knows; they
    came back stiff (6 cloth chains and 8 capsules gone). They are cloth chain bones again, each chain's last bone
    left out because the builder adds a tip anew (else a joint more every trip).
  - Seen hidden (the user's model, shine 0.8 in the Materials step, a tint on all 70 pieces in the Materials tab,
    a box added in Blender, two trips in a row): 70 pieces -> 1 object; back: 1 mesh matched + "1 new part ...
    MyHat"; shine in the builder's input; tab edits 70 of 70, then 8 of 8; 6 cloth chains and 8 capsules after each
    Make; 132 bones each time; vertices 18727 -> 18870 (+ the box) -> 18932. Hard edges on a plain import: a box 24
    of 24, 12 sides 72 of 72, 36 sides 216 of 216, flat icosphere 60 of 60; 3-degree facets joined (720 -> 482).
  - Known: 258 of 84249 corner normals differ by over 1 degree after the join, all on near-empty triangles. The
    vertex count still creeps (under 1 % a trip). Not seen: any of it in a Blender with a window, or in a match.
- 30 Dec afternoon:
  - **The player's own parts, by their own names**: "Send model to Blender" tells Blender which mesh of the model's
    own FBX each piece was cut from (`star.open` field `parts`: piece -> "Body / Kaiko", worked out from the
    build's input by where the points are). The add-on joins a mesh's pieces and names the object and its material
    so: a model of five parts arrives as Body [Kaiko], Hard12, ... and comes back under the names the Materials
    step's settings were saved under. Without `parts` (a model not made in this project) pieces go together by
    their name and picture, as before. A part that had no material comes back as "Name / Name".
  - **Parts ticked "Only in the entrance"** (the Mod Maker chat's 98c13c2a) stay out of the trip - only the body
    goes. Keeping them over the trip is the Mod Maker chat's part (g_star.gear_fbx / gear_parts, ModelForBlender);
    a version of mine written at the same time was taken out again.
  - **Height reference** (the user, 30 Dec: "Launch in blender with hight ref", then: "it should be importing the
    already made model, since the referance would be in the same pose"). The button is in Check and make (the Mod
    Maker chat's). No model made yet: the template launch with the page's FBX copied into the job's `mine` folder
    (`star.open` `mine`, the Mod Maker chat's b97aa112). A model made: `ToBlender(true, true)` - `star.open` in edit
    mode with `template` (the fighting style's model in the job's `template` folder) and `template_name`: the made
    model in "yours", the reference locked and drawn as wires, both in the game's pose, both heights, "Make mine as
    tall". What comes back from that trip is made at the size it has in Blender (the Height it had is not put
    back). Seen hidden: made model 2.00 m beside BIG SHOW 1.91 m, matched, back: x1.046 to the legs, Height 0.95.
  - A job folder that holds a model Blender sent back (model_<n>.fbx) is never cleared by itself: another Mod Maker
    window, or a project not opened yet, may still use it (two test runs in one game folder lost one that way).
    The Blender button's popup shows what is kept and deletes it on the player's word.
  - While the Mod Maker is busy (a Make, the gear being fitted) a Send back is refused in words and Blender stays
    open; sending again when it has finished works.
  - Seen hidden (the user's model + four more parts + a box ticked "Only in the entrance", two trips, an object
    added in Blender): parts arrive under their own names; settings 5 of 5 after each trip (6 of 6 with a sixth part); 6 cloth chains and 8 capsules throughout. Not seen: the gear on the model in a
    picture, a windowed Blender, a match.
- **Pictures do not carry over the trip** (the user, 30 Dec: the model "apeared with brown textures"). The mesh that
  comes back has the made model's UVs, which point into the made model's own sheet; a picture picked on the page for
  the first FBX lies in that FBX's UVs. Since the parts keep their names, the page's pick was laid on the returned
  mesh. CarryThenMake now drops the page's pick for the returned names (the FBX links the sheet Blender sent back),
  points a hand-picked normal map at the made model's normal sheet (textures\normal.png beside the model that went)
  and turns a hand-picked shine picture into "the sheet's own alpha". Seen hidden with a picture picked by hand: the
  log says the pick is not laid on, the builder's sheet is the made one, the model shows in its colours. Not seen:
  the brown itself on a build before the fix; a hand-picked normal map or shine picture over the trip.
- **Trip after trip, measured** (Main, 30 Dec: "if something moves a little with every trip, five trips will show
  it"). tests/blender_launch_test.py mode `edit<N>` makes N trips with nothing changed and compares every arrival
  with the first: places, the colour each point reads from its picture, weights by bone. Found and fixed:
  - **The picture shrank with every Make.** The FBX reader packed a made model's whole 2048 x 1024 sheet again into a
    square sheet, which svr11_build squeezes to 2048 x 1024: the user's picture filled 595 x 290 pixels, then
    551 x 136, then 511 x 64. Now only the part of a picture its meshes use goes into the sheet (not for tiling
    pictures), and the sheet is twice as wide as high, as the game's is. Every FBX import packs this way now. Seen:
    595 x 580 after the first Make, 519 x 514 after one trip and the same after five more.
  - **The face stood still after one trip.** The first Make shares the head's skin out to the game's face bones
    (tools/face_shapes.py); the bone matching knows only head, jaw and eyes, so the lids', brows', lips' and cheeks'
    skin fell back onto the head (3224 points of the user's model). Each face bone of the returned model maps to
    itself now (fbx_map, CarryThenMake). Seen: 0 points with other weights over six trips.
  - Places: worst 0.03 mm over six trips. Colours: 1 to 6 of 18525 points read another palette cell (points on a
    cell's border). The bright dot after two trips in an earlier picture was the test's own added box.
  - Pictures: shots\six_trips_side_by_side.png (before, after three, after six, same view), first_make_old_new.png
    (the first Make with the reader as it was and as it is), a model with many pictures through the new reader.
- **A shape changed in Blender** leaves the skin off its bones (they stay where the game has them): a body made 5 %
  wider had its fingers splay when they curl. Said in plain words, no bones are moved (Main, 30 Dec): when under half
  of a returned part's points sit where any were, the status line and the list under Make say "You changed the shape
  of <part> in Blender ... fingers, elbows, knees ... may bend oddly: look at it moving ... Making the whole model
  bigger or smaller evenly is fine." Seen: said after the 5 % wider body, not said after the height reference trip.
- **Arena: the way to the ring as a guide** (the user, 30 Dec: "marked where the stage will be ... so if it a flat
  arena then they don't float"). `arena.open` takes an optional `stage`: {"flat": bool, "height": h, "ramp":
  [z0, z1], "from": 60, "to": 330} in the game's units of 10 cm (defaults: the game's own 18 / 90 / 238). The add-on
  draws the strip "Where the superstars walk in" (1.2 m wide, wires): on the floor to the ramp's start, rising to the
  stage's height at its end; flat: on the floor all the way. It is in a collection of its own outside the arena's,
  locked, never sent back. Editing the line stays in the Mod Maker. Seen: the strip made by the function in a
  background Blender (Y 6..33 m, Z 0 and 1.8 m; an arena's stage lies towards +Y there); then with the Mod
  Maker chat's half (f6d867af3: sent for the project's own arena only) on SmackDown opened as a project: the strip
  runs from the stage down the ramp to the ring (shots\arena_guide.png, drawn red for the picture).
- An arena that is the project's own came back from an untouched trip as "209 models changed": the count took every
  model already marked changed by earlier edits. Only what the import itself changed is counted and named now
  (svrfmt/arena_import.cpp). Seen: 0 changed untouched, the moved object and the 2 mm move named, on a project's own
  arena and on a stock one.
- **The ring as the game builds it** (the user's first arena in Blender, 30 Dec: "this is what i see. we need it all
  to be setup correctly" - a canvas on bare posts, no ropes, turnbuckles or apron). The game builds the ring in code
  from single pieces lying at the arena's middle, and the export holds them as they lie. On `arena.open` the add-on
  now puts copies where the game puts them (one rope a side at three heights, the corner pads at three heights, the
  turnbuckle link at four corners and three heights, the apron panels on two sides each; the Mod Maker's own
  placements, editor.cpp), in a collection of their own, "SvR ring as the game builds it (not sent)", locked; they
  share the pieces' meshes and pictures. The helper models the game never draws are hidden. The 3D views are set to
  show the pictures (solid shading, coloured by texture). Send back had also died in Blender's FBX exporter on a
  custom property holding whole numbers (the Mod Maker chat's fix, b4a3cdebe). Seen: the user's own job folder
  opened read only in a background Blender and rendered - shots\ring_as_built.png. Not seen: a windowed Blender (the
  3D views' shading is set only there).
- **The other half of the arena** (the user, 30 Dec: "Looks better we still missing half the arena tho"). The game
  stores some models once and draws them a second time mirrored across the arena's middle. `arena.open` `mirrored`:
  [model ids] (the Mod Maker chat's 1c24000f, for the project's own arena): the add-on shows a locked copy of each,
  mirrored in X, sharing mesh and pictures, in "SvR mirrored halves (not sent)". A copy whose part is deleted goes
  too (looked at once a second; the ring's copies as well). Light glows (by name: glow, beam, flare; or `glows`:
  [model ids], which the Mod Maker does not send yet) are drawn as wires: solid, they hang over the ring as white
  sheets. Seen on SmackDown as a project's own arena: 51 mirrored copies, on the other side, the round trip still
  0 changed / 0 removed untouched; shots\arena_mirrored.png. Not seen: a windowed Blender. Known: some light cones
  have no telling name (sd_801 ...) and still show solid until the Mod Maker names them.
- **A large arena** (the user pasted a whole stage in, 30 Dec: one object, 610,962 points, 450 materials, 1.55 km
  across; the game's arena limits are unlocked, the Mod Maker warns over the old ones). The Arena panel shows the
  arena's points, meshes (a material on an object is a mesh in the game) and pictures in MB against the old limits
  (65,450 / 446 / about 15 MB) and, over them, "weaker devices may not load it" with the most ever run (327,000
  points); asks "is the scale right?" for a part over 400 m across (the ring is 6 m wide); and has **Make it fit**
  with two numbers the creator sets (points to keep, reach in metres). It works on a COPY: the originals stay in
  the .blend, hidden, in "SvR originals of Make it fit (not sent)". On the copy: materials that show one picture
  joined, faces wholly beyond the reach left out, the rest thinned (Decimate, up to five passes), pictures made
  smaller (copies: 1024, 512, 256) until they weigh about 15 MB. It takes what is selected in the arena, else
  everything that did not come from the Mod Maker. Seen on the user's own job (read only, background Blender,
  11 s): 610,962 points -> 73,017, 450 meshes -> 127, pictures 110 MB -> 18 MB, 253,363 faces beyond 150 m left
  out. Not seen: the result in a picture, sent to the Mod Maker, or in the game; the panel in a window.
  THEN the limits changed (the Limit Breaking chat, same evening; they replace the old ones above): on PC up to
  1,150,000 points, 2,400,000 triangle corners, 4,000 meshes; on every device 350,000 / 590,000 / 900 (the file's
  size, 62 and 21 MB, and its memory are the Mod Maker's to check after Send back). The panel shows points, corners
  and meshes with two lines, "Fits on PC" and "Fits on every device"; Make it fit keeps 300,000 points by default and
  thins by triangle corners too, in the limits' own proportion. Seen on the same job: 610,962 points -> 146,201,
  505,713 corners, 127 meshes: fits on every device by all three numbers.
  THEN, by picture (Main: the user's stage, original beside the copy): from far the two are alike; from near the
  copy is damaged - the street a pale blur, a tower striped, some fronts smeared (shots\make_it_fit_before_after.png,
  250,000 points asked, 196,175 kept, 589,389 corners). Not the smaller pictures (the same without them). Changed
  since: flat faces cut into many are joined first, without crossing a picture's seam or a material's edge, and only
  then points are given up; triangle corners are held to what fits on every device (590,000), not to a share of the
  points; materials are joined only where the picture ALSO lies the same way (repeat, shift, turn, colour) - two
  materials can share a picture and repeat it differently. That last change is NOT SEEN on the user's stage: its
  file was cleared from the job folder by the next job before the run. Make it fit starts at 250,000 points and
  500 m (Main).
  THEN (the Limit Breaking chat ran the user's file through the import): the game has a point for every different
  normal or UV a point carries - 610,962 points in Blender were 1,143,987 in the game - and 82 % of them lie within
  200 m of the ring, so the reach gains little. The panel now shows "Points in the game" (counted from the corners'
  normals and UVs when the arena opens and by Make it fit, never while drawing; "about" twice the points until
  then) and compares THOSE with the limits; Make it fit first lets points that differ only in how they are lit become
  one (the pasted model's own corner normals go; smooth under 35 degrees, sharp over) and thins by the game's
  points. Seen: an arena of the game's own counts 49,365 here and 49,369 in the game; a made-up town of 4,000 flat
  blocks 32,000 here and 96,000 in the game, made to fit to 15,166. Not seen on the user's stage (its file is gone).
  THE DAMAGE FOUND (a copy of the stage kept by the Limit Breaking chat, read only; each step rendered alone, then
  in pairs): every step alone was right; thinning with joining was not. The joining was at fault twice over: a
  material carries several pictures (colour, normal map, shine) and it took the first one found, not the colour, as
  "the picture"; and it set the faces' material numbers before emptying the material list, which resets them. On
  the stage 147,686 of 151,218 faces took another material's picture. Now a material's look is its colour picture
  and every other picture it uses, each with the way it lies on the faces, and the faces' numbers are set after the
  list is rebuilt: 0 faces change. Materials are joined after the thinning, and near the ring little is given up,
  far away more (a weight a point, 100 to 300 m). shots\make_it_fit_before_after4.png: the street and the fronts
  are right from near; the round tower is a little lighter and the pictures softer (256 pixels).
  Also: the newest arena job that holds an arena Blender sent back (arena_edit_<n>.fbx) is no longer emptied when
  the next arena job begins (modmaker/blender_link.cpp, syntax checked, not run).
  THE USER'S SEND BACK WAS REFUSED THREE TIMES (30 Dec 20:06, "ar_ring__03b9.001: no static mesh to copy a material
  from"): they had pasted their scene from the file of an earlier job into the new one - the ring a second time, and
  the kept originals of Make it fit with it - and an early Make it fit had worked on the ring's own pieces (the
  importer leaves everything selected). Now: every object that comes with a job is marked with it (`svr_job`); a
  mesh that carries a piece's number but not this job's mark, or is a kept "(original)", is a second copy - never
  sent, never made to fit, and the panel says how many there are; Make it fit never works on the ring's own pieces;
  nothing empty is sent; a model that already fits is not touched; the corners' room leaves out what the arena's own
  pieces use. Replayed with the user's own files (copies on F:): 885 objects pasted in, 458 of them second copies
  or kept originals left out, 445 meshes to send, no piece's number twice, no "(original)"; the first stage made to
  fit with the whole arena inside every device's numbers (589,371 corners of 590,000). Not seen: the Send back
  itself into the Mod Maker (its side now leaves such a copy out with a note, arena-large3).
- **Settings > Blender integration**: the same switch as the Blender button's, and the blender.exe to use (picked
  by the player, kept only when it is Blender 5.2 or newer by its own version information; else the newest found).
- **Mod Maker, Arena page: "Edit in Blender"** beside "Export to Blender...": exports with the existing
  `svrfmt::ExportArena` into the job folder (no folder question), writes `scene.json`, starts Blender (existing
  `BlenderExe()`) with the add-on loaded for that session and the link's port/code. Blender imports the FBX and
  sorts objects into collections: Ring, Ramp and stage, Crowd, Hall, Lights, Screens (video surfaces), Other, by
  the `svr_name` / `svr_id` properties the export already writes. It also applies the known alpha fix (colour
  alpha is shine, not see-through).
- **Add-on: "Send back to Mod Maker"**: exports the FBX with the names and `svr_id` properties kept, saves edited
  and new images into `textures\`, sends `arena.return`. The Mod Maker runs the existing `ImportFbx` (changed
  models, new objects, replaced/new textures) and opens the result as an arena project, with the import report's
  warnings shown in Blender too.
- If Blender is already open and paired, "Edit in Blender" sends `arena.open` to it instead of starting another.

### Weapons
- **Mod Maker, Weapons page: "Template to Blender"**: the "acts like" stock weapon as FBX + picture in the job
  folder, opened in Blender with its size box and hand point shown as empties (not exported).
- **Add-on: "Send back to Mod Maker"**: the user's mesh + picture -> `weapon.return` -> the page's existing
  "Model (.fbx, .obj)..." path (keeps the bones of the weapon it acts like, fit to size as now).

### Shape keys (see 5)
- **Add-on: "Face movements"**: lists the game's face movements; beside each, the avatar shape key that would
  drive it (guessed from names: VRChat visemes `vrc.v_aa` ..., ARKit `jawOpen`, `eyeBlinkLeft` ..., MMD, plain
  `Mouth_Open`, `Blink`), changeable by hand; shape keys with no use are listed as such.

## 4. Size

| Part | Size | Needs game code |
|---|---|---|
| Link (listener, pairing, frames, add-on shell, settings row, doc) | middle | no |
| Weapons template + return | small | no |
| Superstar check + fix buttons + send | middle | no |
| Arena Edit in Blender + collections + Send back | middle (export/import exist) | no |
| Shape keys: list + name mapping | small | no |
| Shape keys: bake onto the game's face bones (5, way A) | large, result uncertain | no |
| Shape keys: real morph targets in game (5, way B) | very large | yes: renderer + animation, all platforms |

## 5. Faces: what the code says

- A 2011 superstar's face is **bones only**: 32 under `atama` (8 brow `mayu`, `miken`, 2 eyelids `mabuta`, 2 eyes,
  2 `meziri`, 6 cheek `hoho`, nose `hana`, 9 mouth `kuchi`). Motions drive them with their own track (y1 in
  entrances; move event op 68 picks one of 18 faces). The tools and the Mod Maker have no shape-key path, and I
  found none in the game. Still to read: the y1 track's layout and the 18 faces' bone values (asked the 2K24 chat
  what is already known).
- The FBX import today maps only eyes and jaw; an avatar without face bones gets a still face.
- **Way A, no game code**: turn shape keys into face-bone skin weights. For each game face bone, the mapped shape
  key says which vertices move and how far; those vertices get weight on that bone in proportion, so the game's
  own face animation moves the avatar's mouth, lids and brows. Honest limits: a bone moves its vertices rigidly, so
  a shape that curls or puckers becomes an approximation; the game has expressions (open mouth, blink, anger, pain),
  not speech sounds, so AA / EE / OH all end on the same few mouth bones; how good it looks is unknown until one
  model is seen in a match.
- **Way B, game code**: per-vertex offsets in the renderer, driven from the face bones' values. Exact shapes, but
  it is new game code on PC, Android and Switch, and a new model format field. Not started without the lead chat.
- **Way A already exists for one source** (2K24 chat, 29 Dec): WWE 2K24 heads have shapes only (FACS units, no face
  bones), and `tools/k24_char.py` on branch wwe2k24 turns them into 2011 face-bone weights at build time: the jaw's
  share fitted from the jaw-open shape as a turn about a hinge (`jaw_fit`, `jaw_share`), the lids' from the blink
  shape, the fine bones (lips, brows, cheeks, nose) from the template's head laid over the new one (`template_face`,
  `face_align`, `face_weights`), then smoothed to 4 bones a vertex. Seen in game on three superstars, faces whole;
  nobody has judged the expressions closely. One fault met: too many vertices on the lower lip's bone tore the lip.
  So for avatars the work is to feed that same step from Blender shape keys (jaw open, blink left / right, and the
  template overlay for the rest), not to invent it. The y1 face track and op 68's 18 faces are decoded by nobody; the
  game plays them itself. No per-vertex offset path is known in the 2011 renderer.
- Proposal: list + mapping first, then way A against the user's test model, decide on B only after seeing A.

## 6. Tests

Hidden Blender of my own: `blender -b --factory-startup` with `BLENDER_USER_CONFIG` / `BLENDER_USER_SCRIPTS`
pointed into `F:\SvR2011 Work\blender_companion\`, never the user's Blender or its add-on folder. Hidden Mod Maker
with private settings (`SVR2011_MM_SETTINGS`) and the test game folder `F:\SvR2011 2K24\mmgame`. Test aids:
`--blender-link <port>,<code>` (fixed code for a run) and a headless add-on entry that runs one button and exits.
Builds and hidden runs only with a slot from hctp-baseline.

## 7. Build order

Link, weapons, superstar check + send, arena round trip, shape keys (list, mapping, then way A with the test model).
