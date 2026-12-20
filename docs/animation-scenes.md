# Animation scenes

Animation is its own clip type, with a general 2D animation engine; Graphics Overlay keeps to text and graphics. Overlays are version-1 scenes and keep their original renderer and appearance; animations are version 2. Projects from before keep working: an overlay holding a version-2 scene opens as an Animation. Animation, audio analysis and reusable definitions are embedded in the project and use the same renderer in preview, CPU/GPU composition and export.

## Using the composer

Choose **Insert > Animation**, or drag a preset from the Generators / Animation category (**Blank Animation** or an example) onto the timeline. Select it and choose **Compose Animation...** in Properties. The [animated short tutorial](tutorials/17-animated-short.md) builds a talking character from scratch.

The composer has two modes, switched at its top: **Director** (write the scene, the quickest way) and **Expert** (every
layer and setting). It opens in the one you used last.

## Director

Turn it on in **Options > Preferences > Director Mode in the Animation Editor** (off by default); the composer then
has **Director** and **Expert** buttons. Write the scene like a screenplay, one beat a line, and watch it on the stage:

```
SET: Mission control
CAST: Mara is the woman
GUS walks in from the left and waves.
GUS (excited): We have liftoff!
MARA looks surprised.
MARA: Already? It's not even lunch.
GUS points, then shrugs.
GUS holds a mug.
CAMERA: close on Mara
GUS drops the mug.
```

- **SET:** puts a set from the library behind everything (by its name, or a word of it: `SET: classroom`).
- **CAST: Name is the ...** picks who plays a character from the [character library](#characters) (`CAST: Mara is
  the woman`, `CAST: Bo is the bear`). Anyone else named in the script is cast from the library too, one after
  another, and spread along the floor. A character already in the scene keeps their look.
- **NAME: words** is a line of dialogue. **NAME (mood): words** also changes their face for it: angry (cross, mad),
  sad (upset, worried), surprised (shocked, excited, scared), smug (proud, pleased) or neutral (calm, happy).
- **NAME does something.** is a move: walks in (from the left / right), walks out, walks to the left / right / middle,
  waves, points, shrugs, cheers, jumps, hops, nods, shakes, spins, sits down, stands up, falls over, gets up, floats,
  blinks, pops up. **looks angry** (or sad, surprised, smug, neutral), **frowns**, **gasps** and **smirks** change the
  face; **holds a mug** puts a prop in their hand. Join moves with *and*, *then* or a comma (`GUS walks in and waves`),
  and make them slower, bigger or smaller with *slowly*, *quickly*, *a lot* or *a little*. **Words it knows** lists
  them and puts one in.
- **CAMERA:** moves the camera: **wide**, **close on Gus**, **cut to Mara** (at once), **on Gus and Mara** (both in
  the shot), or **follows whoever talks** (it frames each speaker in turn, for the whole scene).
- **GUS drops the mug** (or **puts the mug down**) takes a prop out of their hand again.
- A line it doesn't understand is underlined, with what it can do instead under the script.

**The stage.** Click a character for what they can do: a move, a look, a line to say, a prop to hold, or someone else
to play them. Click the stage itself for the set or another character. Each choice becomes a line in the script, after
the beat at the playhead.

**The beat board** under it has a row for each character and a block for each beat. They play one after another;
drag a block to move it (the beats after it follow), drag its right edge to make it longer, and click one to change it:
how big a move is (**Bigger**; negative goes the other way), its length, a line's words or a face. **Back in line**
forgets where it was dragged to.

**Voices.** Until a character has a voice, their lines show as speech bubbles. **Make voices...** opens
[Generate Dialogue](captions.md#generate-dialogue-from-a-script) with the script's lines (with pauses where the
characters act) from the scene's start; after it, every character's mouth follows their own track and their lines are
timed by it (hatched on the board: move those on the timeline). **Use voice tracks** does the same with tracks you made
yourself, named after the characters.

The example project `animated-scene` has a scene written this way. The script is kept with the scene, so it opens as you left it. Changes made in Expert mode (a colour, a new layer,
a moved prop) are kept when you come back to Director: the script's moves are made again on top of them.

## Expert

The layer list names a character's parts in words (Gus, then Right arm, Left shoe...) and folds groups: click a
group's arrow to open it. **Layout** shows the settings of the selected kind of layer in plain units (pixels, %,
degrees); **More settings** has the rest, and **Animate this...** opens the Keys.

- **Layout** edits text, colour and geometry. Select several layers to group them. Parent groups move, rotate and scale their children; their anchors can serve as pivots for articulated objects. **Make reusable object** turns a layer/group into a definition with editable instances.
- **Motion** edits parent groups, path following, scale/anchors, path reveal, typography, masks, gradients, shadows, glow, trails, motion blur, particles/repeaters, charts and the scene camera. Add a Path, enable **Edit curve points on canvas**, then drag endpoints/control handles. The path buttons append, curve and close segments.
- **Keys** selects a layer property, camera property or scene variable. Scrub to a time, enter a value and choose **Set key at playhead**. Drag diamonds on the timeline to retime keys. Keys can hold numbers, colours, text or compatible path geometry. Easing belongs to the outgoing segment. **Record keyframes** records changes made in the other controls, while editing an already animated property preserves its animation.
- **Scene** imports chart JSON/CSV and binds real audio envelopes and beats. Advanced scene/layer data exposes the complete schema, including reusable definitions and audio mappings. Apply data to preview before continuing layout work; Apply also validates pending data drafts.
- **Play preview** and the scrubber show event-local animation. The composer previews a 16:9 canvas; export uses the project's actual canvas.
- **Open/Save template** exchanges native JSON compositions. The default template folder is your profile's `Media/Graphics Templates`. Image references are retained, not copied; embedded shapes, definitions and audio envelopes need no external artwork.

Presets: curved route with reusable scene objects, animated typography, data chart, revealed route, deterministic confetti, morphing shapes, audio-reactive shapes/bars, reusable information cards, and two cut-out **characters** whose mouths, arms and bodies follow the audio bindings `voice_a` and `voice_b` (bind each character's voice track under those names; their hat, band, jacket, mitten and skin colours are the scene variables `a_hat`, `b_jacket` and so on). These are editable starting points.

## Characters

**Add character...** (under the layer list) puts a ready-made cut-out character into the scene: kids (with a pompom
hat, long hair, ear flaps or a hood), a man with a cap and beard, a teacher, a woman, a bear and Terry the towel. Give them a name, such
as `Gus`:

- Their layers' ids start with their name (`gus`, `gus_head`, `gus_mouth_O`...), so several can share a scene; a
  second Gus becomes `gus_2`.
- Their colours are scene variables (`gus_jacket`, `gus_hat`, `gus_skin`...): change them in **Keys** with **Scene
  variables**, or in Scene data.
- Their voice binding is their name in lower case. Bind their voice track under it (**Scene > Bind audio for
  animation...**, the track, binding name `gus`) and they talk: the mouth opens with the voice, the arms gesture and the
  body bobs.
- **Mouth shapes**: the mouth takes the shape of the words (open A, wide E, round O, small L, teeth-on-lip F, closed M
  for m/b/p, and a resting mouth when quiet). The shapes come from each line's words: a generated voice's text (Generate
  Voice, Generate Dialogue), spread over the sound of the line, or its word times when the take was aligned.

**Save as character...** saves the selected group (a character you made or changed) to your library, in your profile's
`Media/Graphics Templates/Characters`; it then appears in Add character in every project. Its fill colours become its
settings and its most used audio binding becomes its voice.

Make your own talking mouth with layers whose opacity is `{"audio": "gus", "viseme": "O"}`: it is 1 while Gus is
saying an O, and 0 otherwise. The shapes are `A`, `E`, `O`, `L`, `F`, `M` and `rest`.

**Expressions on the timeline.** A scene's expression keys show on its event in the timeline as small coloured marks
(a character's initial: red angry, blue sad, yellow surprised, purple smug, grey neutral). Drag one along the event to
move that change of face.

**Expressions.** Library characters have five faces: **neutral**, **angry**, **sad**, **surprised** and **smug**
(brows and eyelids). On the Keys tab, select the character's own group, choose one in the **Expression** box and press
**Set expression**: the face changes at the playhead and stays until the next one. The expression is the scene variable
`gus_mood`, so it can also be keyed with **Scene variables**.

**Subtitles.** A text layer whose `text` is `{"subtitle": "gus"}` shows the words of whichever line is playing on Gus's
bound voice track, and nothing between lines (`"upper": true` for capitals, `"hold"` for how long the words stay after
the line, 0.3 s by default). It suits backwards speech, a foreign line, or a karaoke card.

**Lip sync follows edits.** A binding made from a track remembers the track. Move, trim, replace or delete a line on it
(or move the scene) and the mouth's analysis is redone as part of the same edit, so it never drifts from the voice; one
undo puts both back.

## Moves

The **Moves** box on the Keys tab adds a ready-made move to the selected layer at the playhead, landing back on its own
animation: **hop**, **jump**, **shake**, **nod**, **wave** (on an arm's group, which turns at its anchor), **spin**,
**walk** (to the x you give, with a bob in each step), **pop** (scales in), **squash** and **blink** (on an eyes group).
**Length** 0 uses the move's natural length; **Amount** makes it bigger or smaller (negative: the other way).

Gestures go on a library character's own group and turn its arms, then bring them back: **point** (the right arm),
**arms up** (both, for a cheer or a panic) and **shrug**.

More moves, on a character's group (or any layer): **walk in** (from off the left of the frame to where it stands, or to
the x you give; a negative amount comes in from the right; it is off the frame until then), **walk out** (off the frame,
and it stays off), **float** (weightless, drifting and tilting, back where it was at the end), **fall** (over sideways and
it stays down; negative amount: the other way) and **get up**, **sit** (shorter and lower, and stays) and **stand**. For
slow motion, give any move a longer **Length**.

**Props.** **Add prop...** (under the layer list) puts a prop from the library in the selected character's hand: a phone,
a megaphone, a shovel, a lunchbox, a mitten, a clapperboard, a mug or a sign. It hangs from the arm, so it rises when
they point or throw their arms up, and it keeps its own size in anyone's hand. Your own props go in your profile's
`Media/Graphics Templates/Props` (a group `root` of layers, with `width`, `height` and `grip`: the point the hand holds).

## Sets

**Add set...** (under the layer list) puts a ready-made background behind everything in the scene: a classroom, a
bedroom, a cottage kitchen, a snowy street, woods with a cave, a western main street, mission control, the inside of
a rocket, outer space and more. Some sets have a front part (a
desk, a counter, a window frame) drawn in front of the characters. A scene has one set: adding another replaces it.
The set's layers are grouped as `set` (and `set_front`), with a depth of 1, so **Depth of field** softens them in a
close-up. A set's signs (the town hall banner, the classroom board, the cafeteria menu, the shop fronts) are scene
variables named `set_banner`, `set_chalk`, `set_menu` and so on: reword them in the Keys tab's Scene variables (or with a
`patch` of `$variables`). Your own sets go in your profile's `Media/Graphics Templates/Sets`, as JSON files with `name`, `layers` and an
optional `front` list of layers.

## Video in a scene

Choose **video** in the layer picker and press **Add layer**, then **Choose file...** on the Layout tab: the video plays
inside the layer's box, so it can be a TV, a phone, a window or a porthole, moved, scaled, turned and animated like any
layer. In Layer data, `fit` is `cover` (fills the box, cropped; the default) or `contain` (all of it, letterboxed),
`source_in` is where in the file it starts (seconds), `speed` its playback speed and `loop` whether it starts again at
its end. The picture only: put its sound on an audio track.

## Effects on one layer

**Effect on this layer...** (under the layer list) applies a video effect to the selected layer (or group) only: a glow
on a sign, a blur or tint on the background, an old-film look on a TV screen. The layer's `effects` list in Layer data
holds them, each `{"type": effect id, "params": {setting: value}}` with the settings of the effect of that id (see
`list_effects`); choose **(remove this layer's effects)** to clear them.

## The look

On the Layout tab, every shape has:

- **shading**, 0 to 1: soft light from the top left (`shading_angle` in degrees changes where it comes from: 225 is the
  top left, 270 above), a highlight fading into a shadow across the shape.
- **contact shadow**, 0 to 1: a soft shadow on the ground under the layer's box.
- **blur**: softens the layer (a fraction of the picture's height).
- **depth**, 0 to 1: how far back the layer is. With **Depth of field** on the Scene tab, far layers blur as the camera
  zooms in (a close-up softens the background); 0 is the subject's plane.

The Scene tab's **Look** box also turns on **Motion blur**: the whole picture, camera included, is averaged over the
shutter time, so crash zooms, whip pans and fast hits smear. It draws each frame five times; the preview while playing draws fewer (draft quality: motion
blur, layer motion blur and layer effects are lighter), and renders always draw them in full.

**Camera frames whoever is talking** (Look box) cuts the camera to the character who is talking: the one whose voice
binding has been loudest over the last half second, framed head and shoulders at the **Close-up zoom**. A character is a
layer (their group) whose id is their binding's name, as added by Add character. A pause, in a line or between lines,
of up to `hold` seconds keeps the shot on whoever was heard last; nobody talking for longer, the camera does what it is
keyed to do. A framing that would last less than `glimpse` seconds gives way to the one after it, so the camera never
flicks to someone for a frame or two. In Scene data it is the camera's `speaker`:
`{"zoom": 1.7, "window": 0.5, "quiet": 0.06, "hold": 2.4, "glimpse": 0.5}` (`hold` 0 cuts wide at every pause). Its `shots`
change that for a while: `[[from, to, "listener"], [from, to, "two"], [from, to, "wide"]]` (event-local seconds) give a
reaction shot of whoever spoke last before the speaker, a two-shot of both, or the keyed wide shot.

**The scene's own time.** A scene's `time` (Scene data), keyed against the event's time, plays it at another time:
`{"keyframes": [[0, 4], [4, 0]]}` plays four seconds backwards, `[[2, 2], [5, 2]]` holds the moment at two seconds
for three seconds (a freeze inside a scene), and slower keys are slow motion. Its voices' mouths follow the picture.

**Video in a scene** can also take a `source_time` (seconds of the file, keyed): the moment it shows, instead of
`source_in` and `speed`, so a TV in a scene can slow down, rewind or pause.

**Textures and flashes.** A `noise` layer fills its box with `style` `static` (TV snow), `grain` (film grain over what is
under it) or `fog` (soft drifting fog in its `fill` colour), new every frame (`rate` a second) and the same every time for
its `seed`; `amount`, `grain` (speck size), `scale` and `speed` (fog) tune it. A `flash` layer flashes its `fill` (white)
over its box at each of its `times` (event-local seconds), and on each beat of a binding with `beats`, fading over
`decay` seconds (0.25) at `strength` 1: camera flashes, lightning, a strobe. Both are in the layer picker.

## 3D (PS1 and N64 style)

A `scene3d` layer draws a small 3D world in its box, the way the first 3D consoles did: low resolution, few
triangles, small textures, 15-bit colour. It is limited on purpose. Choose **scene3d** in the layer picker for a
turning box on a checked floor, then pick it and press **Edit 3D...** (or change it in Layer data).

![The 3D editor: the objects, the view with its tools, the Scene tab's lens and framing buttons, and the limits line](screenshots/edit-3d.png)

**The 3D editor** (**Edit 3D...** under the layer list, with a 3D layer picked) shows the world from a view of its
own, with the objects listed on the left and the picked one's settings on the right:

- Click an object to pick it (an `empty` shows as a diamond). Its handles depend on the tool (red x, green y, blue z):
  - **Move** (W): three arrows. Drag the red one to move it along x, the green one up and down, the blue one along z.
  - **Turn** (E): three rings, one round each axis it turns about. Drag a ring round the object.
  - **Size** (R): a handle along each of its own sides (pull one out its own length again to double that side) and a
    square in the middle that sizes it all ways.

  Or drag the object itself to move it over the ground; Shift+drag moves it up and down, Ctrl+drag turns it. A child
  is moved in its parent's space, so it stays on its parent. **Snap** moves in steps of 0.25, turns in 15° and sizes
  in 0.1.
- Right-drag looks round, Shift+right-drag or middle-drag slides the view, the wheel goes closer; F looks at the
  picked object, Home (or **All**) fits everything in; **Front**, **Side** and **Top** look straight at the world.
  **Grid** shows a line every unit on the ground (red along x, blue along z). **Look through the scene's camera**
  shows what the animation will show; **Use this view for the scene's camera** puts the camera where the view is
  (from the object it follows or watches, if it does).
- Shots, on the Scene tab: **Lens** is the scene camera's lens in mm, as on a 35 mm camera (18-24 wide, 35-50
  normal, 85-135 for faces and over-the-shoulder shots); it sets `fov`. **Frame the picked: Close, Medium, Wide**
  puts the camera in front of the picked object (a little to its right), head and shoulders, from the waist or all of
  it, by the lens. **Over the shoulder of** (someone) **Left** / **Right** puts it behind them looking at the picked
  one, their shoulder at that edge of the picture; long lenses (85 mm and up) work best, with the two about a unit
  apart. Each sets the camera at this time (a key if it has keys).
- **Reference...** fades a picture or a video over the view, to line a shot up with one you're copying (a video
  follows the time bar); the slider beside it sets how much shows, ✕ takes it away. Nothing of it is kept.
- The line under the view shows how much of the limits the scene uses: objects, triangles drawn and its size,
  yellow, orange then red as it nears each.
- The time bar (and **Play**) shows the animation at any moment. A setting with keys is marked ◆: changing it, by
  dragging or in its field, sets the key at that moment; a setting without keys just changes, unless **Record
  keyframes** is on: then it gets keys, what it was at 0 s and the change at this moment. **◆ Key** keys the picked
  object's place, turns and sizes at this moment, **✕ Key** removes its keys there, and **◀◆** / **◆▶** go to its
  key before or after (with nothing picked, any object's). The curve box beside them is the curve the keys set there
  get, from that key to the next: **spline** goes through a run of keys without stopping at each (a smooth camera
  move), **smooth** and **ease in and out** slow into every key.
- **Bone** (on a child of a model): the model's part it hangs on, so it moves with that part in the animation.
- **Pose** (on a model): pick one of its parts and turn it about X, Y and Z on top of the animation; with Record
  keyframes on, each turn is keyed at the time, so a part can be animated by hand.
- The **Scene** box has the console, the lines, the sky colour, the light all round, and the fog's colour and
  distances; **Camera roll** tips the scene's camera; **Focus on**, **Focus distance**, **Sharp depth** and **Blur**
  are the depth of field (seen when looking through the scene's camera).
- **Add** a shape (where the view is looking), **Duplicate**, **Delete** (it and everything hung from it), **Undo**
  (Ctrl+Z). A new parent keeps the object where it is. The editor won't go past the limits below.
- **Apply** keeps the changes; Cancel drops them. Everything in it can be keyframed like any layer
(`"ry": {"keyframes": [[0, 0], [4, 360]], "loop": 4}` turns an object for ever), and the layer takes masks, blur and
its own effects like any other.

```json
{"type": "scene3d", "id": "world", "x": 0, "y": 0, "width": 1, "height": 1,
 "style": "ps1", "resolution": 240, "background": "#00000000",
 "camera": {"x": 0, "y": 1.6, "z": 4.5, "look_x": 0, "look_y": 0.4, "look_z": 0, "fov": 60},
 "light": {"x": -0.4, "y": -1, "z": -0.6, "color": "#ffffff", "ambient": 0.35},
 "fog": {"color": "#101826", "near": 6, "far": 18},
 "objects": [
   {"shape": "plane", "id": "floor", "scale": 20, "segments": 8, "texture": "checker", "color2": "#3b4a6b"},
   {"shape": "cube", "id": "box", "y": 0.6, "color": "#e8643c", "ry": {"keyframes": [[0, 0], [4, 360]], "loop": 4}}
 ]}
```

- **style**: `ps1` (the default), `n64` or `hd`. The PS1 look: no fractions of a pixel (corners wobble as things move),
  textures that bend because they aren't corrected for perspective, no depth buffer (triangles are drawn far to near, so
  close ones can poke through), sharp texels. The N64 look: steady corners, textures corrected for perspective and
  smoothed (blurry up close), a depth buffer. `hd`: no console's limits: drawn at the picture's own resolution, with
  full-size smooth textures corrected for perspective, full colour and a depth buffer.
- **resolution**: lines over the whole picture's height, 96 to 480 (240). The 3D is drawn that small and scaled up in
  blocks (not for `hd`).
- **background**: clear by default, so the 3D sits over the layers under it; any colour fills it.
- **camera**: where it is (`x`, `y`, `z`; y is up), the point it looks at (`look_x`, `look_y`, `look_z`) and `fov`,
  the height of its view in degrees (10 to 150). `target`: an object's id to watch (the look point is then that far
  from it); `follow`: an object's id to go with (its `x`, `y`, `z` are then from that object: a chase camera).
  `roll`: degrees the camera is tipped sideways (a tilted shot, a handheld sway when keyed).
  `frame` (with a `target`): `close` (head and shoulders), `medium` (from the waist), `wide` (all of it, room round
  it) or how many units high to show. The camera keeps its direction from the target (its `x`, `y`, `z` set only the
  side it looks from) and stands back as far as its `fov` needs, so `{"x": -1, "y": 1, "z": 3, "target": "tommy",
  "frame": "close", "fov": 40}` is a close-up of Tommy from the front left wherever he is. Keyable.
- **focus**: depth of field, `{"distance": 5, "range": 1, "blur": 3, "target": "hero"}`. Things `distance` from the
  camera (or as far as the object `target`) are sharp, and so is `range` round them; nearer and further things blur, up
  to `blur` pixels of the layer's lines (0 to 8; 0 is off) by twice that distance. Drawn after the triangles, on the
  small picture.
- **style** can be keyed, `{"keyframes": [[0, "ps1"], [9, "n64"]]}`, to switch consoles part way.
- **light**: the way the far light shines (`x`, `y`, `z`; the default comes from above, front left), its `color`, and
  `ambient`, the light everywhere (0 to 1). Lamps are objects (below).
- **sky**: `top` and `horizon` colours, a gradient from overhead down to the horizon (and that colour below it);
  `sun`, a colour, draws a sun or moon where the far light comes from (`sun_size` degrees across, 6); `stars`, how
  many (up to 400). Behind everything; give the fog the horizon's colour and the world fades into it.
- **weather**: `rain`, `storm` (rain in a wind, with lightning flashing the sky and the light), `snow`, `ash`, `leaves`,
  `sand` or `spores` (glowing motes that rise), or `{"type": ..., "amount": 0.5, "wind": ..., "color": ...}`. `amount`
  1 is 1024 drops or flakes in a box round the camera (they don't count as objects); rain and sand are streaks a
  pixel wide, the rest small squares that drift. They're fogged with distance, hidden by solid things on an N64, and
  the same at the same time. `wind` is how fast they blow along x (units a second).
- **biome**: one name sets the sky, fog, far light, ambient, a ground and the weather together, like a game world's
  biomes: `plains`, `forest` (falling leaves), `jungle` (rain, close fog), `desert`, `badlands` (blowing sand),
  `savanna`, `snowy` (snow), `taiga` (light snow), `swamp` (murky water that mirrors, drizzle), `ocean` (water that
  mirrors), `beach`, `mushroom` (spores), `storm` (lightning), `night` (stars, a moon, fireflies), `volcanic` (red fog,
  ash) or `void` (dark, stars, violet motes). Anything the layer sets itself wins (a `fog` with just `far` changes only
  that; `"weather": "none"` stops it). The biome's ground is a checked plane 144 across in `ground_color` and
  `ground_color2`, at the layer's `ground` height, that follows the camera so it never ends (the fog hides its edge);
  `ground_mirror` (0 to 1) makes it reflect; `"ground_plane": false` leaves it out, `true` adds it without a biome. It
  costs 1152 triangles.
- **ground**: the height shadows lie at and the biome's ground is drawn at (0).
- **corrupt_models** (0 to 1, off by default): tears holes in every model (the same triangles every frame, so they
  don't flicker) and pulls a few faces out into spikes, the look of a badly shrunk model. The 3D editor's Scene tab
  has it as Corrupted models.
- **fog**: fades to `color` from `near` to `far` (distances from the camera).
- **dither**: true (the default) dithers the 15-bit colour as the consoles did; false bands it.
- **objects**, drawn in order, up to 1024:
  - `shape`: `cube`, `plane` (flat, facing up), `pyramid`, `sphere`, `cylinder` or `cone`, each 1 across, round its
    middle; `sprite`, a flat card that always faces the camera (`upright` true: it only turns about y, like a tree);
    or `empty`, which draws nothing: a joint or a handle to move other objects by. `segments` (3 to 16; cube 1 to 4,
    plane 1 to 32) is how finely it's cut: rounder, or a floor that bends its texture less on a PS1 and catches lamps'
    light better. Or `model`: a 3D model from a file (below). Or `light`: a lamp (below).
  - `id`, and `parent`: the id of another object in the layer. A child moves and turns with its parent (its `x`, `y`,
    `z` and turns are from the parent's place), and hides with it; the parent's size doesn't stretch it. Up to 16 deep.
  - `bone`: on a child of a `model`, the name of one of the model's parts (its glTF nodes: a skeleton's bones, or the
    parts of a model made of pieces, like the animals' `body`). Place the child against the model as it stands made;
    it then moves and turns as that part does in the animation: a hat on a head, a sword in a hand. The 3D editor lists
    the parts under Bone.
  - `pose` (on a `model`): parts turned on top of its animation, `{"arm-left": {"rz": 120}, "head": {"rx": -15}}`,
    degrees about each part's own axes (`rx`, `ry`, `rz`, each keyable), so a model can do more than its own
    animations: wave, clap, nod on the beat, dance. A part takes what hangs on it along (a raised arm lifts the hand),
    and so do the children with a `bone` on it. With `animation` -1 the pose is all there is. Keyed with `"loop"`
    (and `"ping_pong"`), a few keys of a gesture repeat for the whole scene instead of being keyed again and again.
  - `recolor` (on a `model`): areas of its own texture painted another colour, its shading kept:
    `[{"area": [left, top, right, bottom], "color": "#16120e"}]`, the area in fractions of the texture (0 to 1, top
    left 0, 0). The characters' textures (models/3d/characters) are a grid of 16 colour cells across and 4 down; cell
    column c, row r is `[c/16, r/4, (c+1)/16, (r+1)/4]`. Skin, then hair: male-a (3, 2) and (7, 3); male-d (5, 2)
    and (1, 2); male-e (5, 2) and (3, 2); male-f (1, 2) and (7, 3). Paint skin white and give the skin colour as
    `color`. Up to 64 areas.
  - `mouth` (on a `model`, true unless set): false leaves out the mouth drawn on the face of the people that come
    with MVP (models/3d/characters, all but the knight), for a mouth of your own that opens with the voice (lip sync);
    in the editor, **Drawn mouth** on the Object tab. Other models keep theirs.
  - `x`, `y`, `z`; `rx`, `ry`, `rz` (degrees: turned about y, then x, then z); `scale` and `sx`, `sy`, `sz`.
  - `pivot_x`, `pivot_y`, `pivot_z`: the point of the shape it turns about, in its own size (-0.5 to 0.5; 0 is its
    middle). An arm with `pivot_y` 0.5 hangs from its top, so `rx` swings it from the shoulder.
  - `color` (light grey, or white with a texture); `flat` true lights each face evenly (faceted); `unlit` true for a
    sky or a glowing thing (sprites are unlit unless set false); `double_sided` true to see its back faces;
    `opacity` below 1 sees through it (glass, ghosts); `visible` false hides it and its children.
  - `shadow` true (or `"blob"`): a round shadow on the ground under it (`shadow_size` across, its width by default;
    the layer's `ground` height, 0, and `shadow_opacity`, 0.5). Give a character's empty root the shadow. `"cast"`:
    its own shape flattened on the ground along the far light (it moves and animates with it; it costs its triangles
    again). Shadows lie only on the `ground` height, and a pixel is darkened by one shadow however many overlap.
  - `mirror` (0 to 1), on a floor: everything above it (not floors) is drawn again upside down under it, and the floor
    over that, see-through by the amount: water, ice, a polished hall. One mirror in a layer (the first); keep it under
    what it reflects and as wide as where the reflections fall.
  - `chrome` true: the object reflects its `texture` or video (or, without one, the sky over a dark ground), looked
    up by the way each corner faces the camera: the N64's metal look.
  - `floor` true: on a PS1, drawn first, under everything (a floor, the sky), so it never covers what stands on it
    or their shadows. (The PS1 has no depth buffer: everything else is drawn far to near.)
  - `texture`: an image file, or `checker` (a checkerboard of white and `color2`, `checks` squares across); `video`: a
    video file (`video_in`, `speed`, `loop`) playing on it; `tile` repeats it. Textures are made small: 256 px at most
    on a PS1 (a texture page), 64 on an N64. See-through texels cut holes (leaves, fences).

**Lamps.** An object with `"shape": "light"` lights the others and draws nothing (in the editor: a diamond, like an
empty; parent it to carry it, a car's headlight, a torch in a hand). Any number in a layer; the 8 nearest the camera
light each frame (as the consoles could), so a room of lamps lights round wherever the camera is.

- `kind`: `point` (the default) shines all round, fading to nothing at `range` (6); `spot` shines only within `angle`
  degrees of its aim (30), its edge as soft as `softness` (0 to 1, 0.3), aimed straight down unless turned (`rx`,
  `rz`) or at `target`, an object's id.
- `color` and `intensity` (1; up to 16).
- As on the consoles, light is worked out at the corners and blended across each triangle: a big floor of few
  triangles hardly shows a small lamp, so cut floors finer (`segments` up to 32) where lamps shine. Hidden lamps
  (`visible` false) are off.

**3D models.** An object with `"shape": "model"` and `"model"`: the path of a Wavefront `.obj` or a glTF 2.0 `.gltf`
or `.glb` file draws that model (in the editor: **Add** with `model` picked, or **Model...** for the picked object).
MVP comes with 54 ready to use, by Kenney (CC0): 24 animals (`models/3d/animals`, each with walk, run, idle and other
animations), 10 cars (`models/3d/cars`) and 20 people (`models/3d/characters`, Kenney's Mini Characters: men, women, a
knight, a robot, a zombie and others, each with 32 animations such as idle, walk, sprint, sit, drive, emote-yes and
attack-kick-right, and a `head` part to hang hats and glasses on with `bone`), next to the program; **Model...** shows
pictures of every model there (by folder, with a search box) and keeps the one picked as `models/3d/...`, so the
project works wherever MVP is installed; **Other file...** opens any model file.

![Environment pictures](screenshots/environments.png)

**Environments.** The 3D editor's Scene tab has **Environment** (and **Pictures...** to pick from pictures of them): 61 ready-made sets to start from and animate in,
the worlds from the showcase videos, standing still and without their people: Space station, Forest and Castle and
Suburb (by day and at night), Graveyard, Pirate cove, Night street, Storm road, Desert, Ocean island, Snowy clearing,
The void, Volcanic graveyard, Mushroom forest, Jungle temple, Sunset beach, Void orb, Neon street, Spectrum city,
Tunnel, Night ocean, Volcano, Club queue, Club inside, Rooftop, The moon, Morning street, Highway, Gas station, Sea
bridge, Campsite, Cave, Mine shaft, Throne room, DJ stage, Oil field, Disco, Pool villa, Lemonade stand, Lemon street,
Star field, Bare forest, Living room, Country road, Shed, Campfire, Galaxy, Big city, Zoo, Traffic jam, Rock garden,
Night club, Car park, Leisure centre, Sports field, High street, Crossing from above and Hatchback inside. One
replaces the scene's objects, sky, light, fog, weather and camera (the layer keeps its place on the picture; Undo
brings the old scene back). Their pieces are Kenney's kits (CC0), in `models/3d/kits` next to the program, and the
models and textures made for the videos (cars, a quad bike, a lemonade stand's things, brick, glass, signs and
more), in `models/3d/sets`; **Model...** opens there too. A model or texture path that isn't found as given is
looked for beside the program (`models/3d/...`), so the presets work wherever MVP is installed. The presets are JSON files in
`models/3d/environments` (`{"version":1,"name":...,"layer":{...}}`, the layer without its id and box).
From an OBJ it takes the triangles (polygons are cut into fans), texture places, normals, vertex colours and its
`.mtl` materials' colours (`Kd`) and textures (`map_Kd`). From glTF it takes every mesh in the scene with its node
tree, the materials' base colours and base colour textures (in the file or next to it), `doubleSided`, vertex
colours, skins (bones) and animations.

- It is fitted into a box 1 across round its middle, like the other shapes, so `scale`, `sx`, `sy` and `sz` size it;
  `"fit": false` keeps the file's own units instead.
- Its own colours and textures show, times `color` (white). A `texture` or `video` on the object covers all of it
  instead.
- `animation`: which of its animations plays, by number (0, the first, is the default) or name; -1 stands it still.
  It plays by the layer's time (`anim_speed` times it, 1) and loops (`anim_loop` false holds the end); `anim_time`
  keyed sets the moment yourself. The editor lists the animations by name.
- Models count against the 65536 triangles like any shape (a big one: make it simpler in a 3D program first,
  Blender's Decimate). A model over the limit, or a file that can't be read, is
  refused with the reason; a model file that is missing later isn't drawn.
- Not read: glTF morph targets, sparse accessors, a second set of texture places, and lights and cameras in the file.

A simple character: an `empty` root that walks (with the `shadow`), hips under it, a body on the hips, a head on
the body, and arms and legs on joints (`pivot_y` 0.5) with `rx` keyed back and forth, `"loop"` and `"ping_pong"`
so they swing for ever. The example project [retro-3d](../data/examples/retro-3d.mvp) has a robot made that way
walking round a gem among trees, PS1 style for 9 seconds and then N64.

Lip sync in 3D: a mouth object's `sy` (or `y`, `rx`) bound to a voice, `{"audio": "tommy", "base": 0.01, "amount":
0.1}`, opens with the sound (bind the voice track with `bind_audio` `source_track`, below), with no keys to make.

The same renderer draws the [3D PiPs](pip-effects.md#3d) and the 3D transitions ([Transitions](transitions.md)).

**Limits**: 1024 objects and 65536 triangles in a layer (a scene over that is refused; the triangles each shape makes are
its faces, so a 16-sided sphere is 224, a round shadow 12, a cast shadow its object's again and a biome's ground 1152;
reflections, the sky and the weather aren't counted), 8 lamps lighting a frame, one mirror, 1024 drops of weather, 480 lines, 256 or
64 px textures, 15-bit colour. Light is worked out at corners, not each pixel, and shadows lie only on the ground height.

## Layout and brand workflow

The composer toolbar provides **Snap**, **Arrange**, **Lock**, **Unlock** and **Brand kit...**.

- Select several layers in the list, or Shift-click on the canvas. Moves keep the selection together. Snap uses canvas edges/centre, 5% safe margins and other visible layer edges/centres; orange guides show the match. Hold Alt to bypass snapping. Focus the canvas and use arrow keys to nudge, or Shift+arrows for ten preview pixels.
- Arrange against **Canvas**, **Safe margins** or **Selection**. Align left/right/top/bottom or either centre; distribute three or more layers with equal gaps. Selection distribution retains the outside bounds. Transformed parents and the scene camera are accounted for. Select a group or its children, not both.
- Layout operations offset animated positions while retaining their curves. With **Record keyframes** enabled, canvas moves and arranging instead record positions at the playhead.
- Locks are saved in the scene and protect canvas manipulation, property controls and layout operations. Locking a group also protects descendants. Locked layers remain selectable in the list for unlocking. Full advanced scene replacement remains an explicit way to change any scene data.
- Assign a **Brand colour** role in Layout, then apply a kit's primary, secondary, accent, background or foreground colour. A kit also supplies static text fonts. Animated styles and locked layers are preserved. Shared symbol definitions used by locked instances are preserved too.
- Open/save kits as JSON under your profile's `Media/Graphics Templates/Brands` folder. Ordinary scene templates retain the chosen kit, role tags, animation and locks, so layouts can be reused across projects.

MCP `graphics_overlay` adds `layout`, `lock` and `brand` actions. `get` returns stable addressable layer IDs, including prepared legacy layouts. Layout takes `layer_ids`, `operation` (`left`, `hcenter`, `right`, `top`, `vcenter`, `bottom`, `distribute_h`, `distribute_v`), `reference` (`canvas`, `safe`, `selection`) and event-local `time`. Lock takes `layer_ids` and boolean `locked`. Brand takes `brand` with `version:1`, `name`, `font` and the five colour-role values. Each is one undoable project edit. Keyframe edits respect layer/group locks.

## Scene schema

```json
{
  "version": 2,
  "variables": {"headline":"A NEW CHAPTER"},
  "datasets": {"results":[{"label":"A","value":64},{"label":"B","value":88}]},
  "symbols": {},
  "audio": {},
  "camera": {"x":0.5,"y":0.5,"zoom":1,"rotation":0},
  "layers": [
    {"type":"rect","id":"panel","x":0.05,"y":0.12,"width":0.90,"height":0.72,"fill":"#12243b"},
    {"type":"text","id":"heading","x":0.08,"y":0.16,"width":0.84,"height":0.12,
     "text":"{{headline}}","font":"Segoe UI","font_size":0.055,"bold":true,"fill":"#ffffff",
     "text_animation":{"unit":"word","style":"rise","stagger":0.1,"duration":0.5}}
  ]
}
```

Layers are bottom-to-top. Types: `rect`, `ellipse`, `line`, `text`, `image`, `video`, `path`, `group`, `instance`, `repeater`, `particles`, `chart`, `noise`, `flash`, `scene3d`. Stable IDs identify parents, paths, masks and camera targets. IDs beginning with `$` are reserved for MCP editing targets. A child uses fractions of its group's bounds; roots use canvas fractions. Font size and stroke width use canvas height. Version-2 rounded-corner radius uses the layer's height. Rotation is degrees. `anchor_x/anchor_y` default to 0.5; `scale_x/scale_y` default to 1. `in/out` control event-local visibility, `opacity` is 0–1. Optional `blend` is `add`, `screen` or `multiply`.

`"fixed": true` keeps a layer still on the picture when the camera zooms, pans, follows or cuts to a speaker: lyrics, captions, a logo or a score in a scene stay where they are through close-ups. On a group it holds all its children. In the composer it is **Ignores the camera** under Visible.

Groups can contain `children`, or children can identify a flat `parent` group. The composer presents nested groups as parented layers. A group's opacity applies to its composed children once, including overlaps.

## Keyframes and bindings

```json
{"x":{"keyframes":[[0,0.1,"ease_in_out"],[3,0.8]],"loop":3,"ping_pong":true}}
```

Time is event-local seconds. Each key is `[seconds,value,easing?]`; keys have strictly increasing, unique times. The first key's curve controls the segment to the next key; an animation-level `easing` is the fallback. Curves: `linear`, `hold`, `ease_in`, `ease_out`, `ease_in_out`, `smooth`, `spline` (through the keys without stopping at each: a camera move over several keys; numbers only), `bounce`, `elastic`, or cubic Bezier `[x1,y1,x2,y2]`. Bezier time controls must be 0–1; value controls can overshoot. `loop` is a forward duration, and `ping_pong` adds a reverse leg of that duration.

Colours are `#RRGGBB`, colour names, or `#AARRGGBB` with the alpha first (`#80000000` is half-transparent black; `#00000080` is fully clear). For see-through shapes, `opacity` is simpler. Numbers interpolate, colours interpolate RGBA, and text/fonts/booleans change on their key. Compatible arrays and objects interpolate recursively. Animate geometry, styling, camera settings, path progress, text, chart values, mask dimensions, effect settings and procedural parameters. Structural IDs, type, parent links, symbol identity and child structure are not keyframe properties.

`{"variable":"name"}` binds a property to a scene variable; an optional numeric `offset` shifts a numeric binding. Text substitutes `{{name}}`. Symbol defaults and instance overrides supply reusable variables; repeaters also supply `index`.

## Paths, morphing and following

Paths use normalized coordinates within their layer box:

```json
{"type":"path","id":"route","x":0.1,"y":0.2,"width":0.8,"height":0.6,
 "commands":[["M",0,0.8],["C",0.25,0,0.7,1,1,0.2]],
 "fill":"#00000000","stroke":"#53e3d0","stroke_width":0.01,
 "stroke_dash":[5,3],"trim_end":{"keyframes":[[0,0],[5,1]]}}
```

Commands: `M x y`, `L x y`, `Q cx cy x y`, `C c1x c1y c2x c2y x y`, `Z`. Morph `commands` with keyframes whose command types and point counts match. `trim_start/trim_end` reveal a stroke by its actual length. Dash lengths are multiples of pen width; `dash_offset` animates their offset.

```json
{"type":"instance","id":"car","symbol":"car_design","width":0.06,"height":0.05,
 "follow":{"path":"route","progress":{"keyframes":[[0,0,"linear"],[8,1]],"loop":8},
           "orient":true,"loop":true,"angle_offset":0}}
```

Following uses arc length, not Bezier parameter speed. Progress keys control acceleration/braking. `orient` rotates to the tangent; `angle_offset` adjusts the object's nose direction. `offset_x/offset_y` move relative to the path in the follower's parent coordinate space. Path references work across transformed groups in the same composition. Camera `follow` accepts any layer ID, with optional offsets; camera x/y, zoom and rotation are animatable.

## Masks, styling and motion

`mask` can name another shape/path layer, or be `{type:rect|ellipse|path,x,y,width,height,commands?,invert?}` relative to the masked layer's box. Masks also clip grouped contents. Animate mask geometry for wipes/reveals.

`gradient` supports `linear` or `radial`, with `stops:[[position,colour],...]`, normalized `x1/y1/x2/y2`, and radial `radius`. `shadow` and `glow` have `color`, `opacity`, `blur`, `x`, `y`; blur and offsets use canvas fractions. They follow the painted silhouette, including stroked paths.

`trail:{samples:8,duration:0.3,opacity:0.3}` draws fading past positions. `motion_blur:{samples:5,shutter:0.03}` averages samples around the frame time without reducing a stationary object's opacity. Effects are derived from time, so seeking and export match.

Text animation: `unit:character|word|line`, `style:fade|rise|typewriter|scale`, `delay`, `stagger`, `duration`, `easing`, optional `distance` and `loop`. Character animation respects Unicode grapheme boundaries. Normal text wraps within its box, with `align`, `font`, `font_size`, `bold`, `tracking` and `line_spacing`.

## Reusable objects, data and procedural graphics

`symbols:{name:{layers:[...],variables:{...}}}` stores reusable local compositions. `instance` supplies `symbol` and optional variable overrides. Definition IDs are local to their composition. Recursive symbol/parent/path dependencies are rejected.

`repeater` repeats its `children` or `symbol`, with `count`, `columns`, `spacing_x/spacing_y`, `rotation_step`, and `stagger` (a child-animation time offset per copy). Copies share a definition and receive a zero-based `index` variable.

`chart` takes `data:[{label,value,color?},...]` or a `dataset` name from scene `datasets`. Styles are `bar`, `line`, `donut`; `progress`, `maximum`, `font_size`, `text_color` and values can animate. JSON import accepts an array or `{data:[...]}`. CSV columns are label, value and optional colour; a header is optional, and quoted fields are supported. Chart values are nonnegative in the renderer.

`particles` uses deterministic `seed`, `count`, `lifetime`, `speed`, `gravity`, `direction`, `spread`, `size`, `spin`, `shape:rect|ellipse`, and `colors`. Continuous emission is the default; `emission:burst` and `delay` emit once. Speed, gravity and size use normalized units. Particle layout is reproducible without replaying earlier frames.

## Audio animation

Bind an imported audio/video source through the composer or MCP. Mutant Video Producer decodes actual stereo peak envelopes and runs its native beat tracker, storing `left/right`, duration, detected beats, BPM and confidence in scene `audio`. Detection quality depends on the source; it is not a manual transcription of musical beats. Analysis uses source audio before timeline effects and does not add an audio event.

```json
{"scale_y":{"audio":"source","base":0.8,"amount":0.6,"channel":"peak","attack":0.03,"release":0.12}}
```

Channels are `peak`, `left`, `right`, `beat`; numeric base and amount control response. Attack/release use seconds. Beat response decays from stored beat times. A binding's `rate/offset` maps local scene time to source-envelope time; source-event binding accounts for straight playback speed. Reverse, loops and speed ramps require a rendered source. Envelopes are snapshots; source changes require rebinding. Missing bindings use the base value. No audio file is reopened when drawing an embedded envelope.

## MCP actions

- `graphics_overlay {action:"capabilities"}` returns features and limits.
- `presets`, `create`, `get`, `update` support both scene versions. Updates replace the full scene.
- `validate` checks a supplied scene without changing the timeline; `preview` (`scene`, `time`, `width`) draws it at
  that time and returns the picture, adding nothing.
- A scene that is refused draws nothing. `open_project` lists them (`refused_scenes`: event, track, start and why), and
  `get_frame` names any playing at its time under the picture.
- Keys out of order, or two at the same time, are put in order when a project opens or a scene is sent (the later of
  two keys at one time is kept).
- `keyframe` takes event ID, layer ID (or `$camera`/`$variables`), property path, event-local time, value and easing. It retains the original static value at time zero when adding a later first key.
- `bind_audio` takes event ID, optional binding name (default `source`), media/source-event ID, source range and bins. Alternatively reuse `waveform_event_id`; existing waveforms may not contain detected beats.
- Lip sync: `source_track` (a track index) binds every file-backed audio event on that track during the scene, each at its
  place on the timeline, so one binding per character's voice track drives that character's mouth across all their lines
  (e.g. bind `bolt` to Bolt's voice track and give the mouth `scale_y: {audio: "bolt", base: 0.1, amount: 1.2}`). Track
  envelopes have no beats. In Compose Graphics, Bind audio for animation lists the audio tracks too.
- `characters`, `add_character` (`character`, `name`, `x`, `ground`, `colours`) and `save_character` (`layer_id`,
  `name`) use the character library; `expression` (`layer_id`, `mood`, `time`) changes a character's face from `time`.
- `move` adds a ready-made move or gesture (`move`, `layer_id`, `time`, `duration`, `amount`, `to`).
- `sets` lists the set library; `add_set` (`event_id`, `set`: a name or file) puts one behind the scene.
- 3D: `environments` lists the ready-made worlds; `add_environment` (`event_id`, `environment`, optional `layer_id` of a
  `scene3d` layer to replace) puts one in, as a new full-frame layer at the bottom when there's no `layer_id`. `models`
  (`search`) lists the models that come with the program, as `models/3d/...` paths for a `model` object.
- `patch` (`event_id`, `operations`: `[{layer_id, property, value}]`, or `remove: true` instead of a value) changes
  properties without sending the whole scene: `property` is a dotted path (`shadow.blur`), and `layer_id` can be a layer,
  `$camera`, `$variables` or `$scene` (the scene's own keys, such as `motion_blur`). Locked layers are refused.
- `props` lists the prop library; `add_prop` (`event_id`, `layer_id`: a character, `prop`, `hand`: `R` or `L`) puts one in
  their hand.
- `dance` (`event_id`, `dancers`: layer IDs, optional `moves`, `every`, `from`, `to`, `amount`) finds the beat of the music
  under the scene and keys a move on each beat for every dancer, the moves in turn (default hop, spin, jump, squash, arms
  up, shake), as one undo step.
- `batch` (`event_id`, `operations`: `[{action, ...}]`) runs `move`, `expression`, `keyframe` and `patch` steps in order as
  one undo step; if any step fails, nothing changes and the reply names the step. Both answer briefly instead of with the
  scene.
- `export_template` takes event ID, path and explicit `overwrite` when replacing a file.
- `import_template` validates a JSON file and inserts a new editable event, with optional at/length/track.

## Limits and scope

Scenes: 4 MB, 1024 stored layers including definitions (about a dozen library characters and a set), depth 16, 256 keys per property, 512 commands per path and 4096 expanded reusable layers. Repeaters: 128 copies. Particles: 2048 per layer. Charts: 128 rows. Audio: one-hour analysis ranges, 64–8192 bins, at most 8192 detected beat times. Rendering has a bounded 32,768 drawing-operation budget; keep very large nested particle/text/effect compositions below it. Text animation processes up to 2048 units and text layout up to 256 lines.

This is a 2D scene graph with articulated parenting and a deliberately small PS1/N64-style 3D layer, not a full 3D renderer or an IK/character-rigging suite. The scene format and renderer are separated so additional animation systems can be added later.
