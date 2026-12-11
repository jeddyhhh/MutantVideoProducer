# Transitions

![Transitions caught mid-way](screenshots/transitions.png)

![Glitch, Ripple, Swirl, Card Flip and Cube Spin, from the transitions example project](animations/transitions.gif)

## Adding a transition

- **Between two events**: overlap them on the same track. The overlap is a crossfade. Drag a
  transition from the **Transitions** list (in the **Effects** tab) onto the overlap to change it.
- **At an event's start or end**: drop a transition on the start or end of an event to go from (or
  to) the tracks below. A 1-second fade is made if there isn't one.
- Right-click an event > **Transitions & Fades > Transition In** / **Transition Out**. These menus also show the current one.
- Every transition shows its name on the event. Click the name to open its settings in the
  **Properties** tab.
- Transitions follow the event's [fade curve](editing.md#fades-and-level).
- A transition on a video file's picture fades its grouped sound too.

## Removing a transition

Any of these removes one:

- the **×** on its label (audio fades have one too),
- **None (hard cut)** in the Transition In / Out menus,
- **Remove Transitions (both ends)** in the event's right-click menu (**Transitions & Fades**),
- **Remove Transition** in its Properties.

Then:

- A **fade** simply goes.
- A **crossfade** between overlapping events becomes a cut where the later event starts. The earlier
  event, and its grouped sound, is trimmed there.
- For an event wholly inside a longer one, the longer one is cut before and after it.

## The transitions

| Transition | What it does |
|---|---|
| Crossfade | A smooth blend (the default). |
| Dip to Colour | Fades out to a colour (black by default), then in. |
| Linear Wipe | A straight edge sweeps across at any angle. |
| Slide | The next picture slides in over the current one. |
| Push | The next picture pushes the current one out. |
| Iris | A growing shape reveals the next picture. |
| Clock Wipe | A sweeping hand reveals the next picture. |
| Barn Door | Opens from the middle like two doors. |
| Venetian Blinds | Many strips wipe at once. |
| Pixel Dissolve | Random blocks switch over. |
| Cross Zoom | Zooms into the current picture while the next one zooms out into place. |
| Glitch | Bands tear sideways, colours split and blocks flicker over to the next picture. |
| Ripple | Rings spread from a point (drag it on the preview), carrying the next picture. |
| Swirl | The picture twists into a whirlpool and untwists as the next one. |
| Card Flip | Flips over in 3D like a card, from any side. |
| Cube Spin | Both pictures are faces of a turning cube, from any side. |
| Film Burn | The picture burns away in a glowing, ragged edge. |
| Luma Fade | The brightest (or darkest) parts change first. |
| Shape Reveal | A growing star, heart, hexagon, triangle or cross, with a border. |
| Mosaic | Breaks into ever bigger blocks, then sharpens as the next picture. |
| Zoom Blur | Rushes into the picture with a radial blur and out of the next one. |
| Tiles | Tile by tile: diagonal, random, from the centre, or left to right. |
| Light Leak | Warm light flares across the lens while the pictures change. |
| Flash | A burst of light (white by default) hides the cut. |
| Wave Wipe | A wipe with a wavy, moving edge. |
| Slices | Strips of the next picture slide in from alternate sides. |
| Kaleidoscope | Folds into a turning kaleidoscope and unfolds as the next one. |
| Checkerboard | Half the squares of a checkerboard grow into the next picture, then the other half. |
| Spiral Wipe | The next picture winds in along a spiral from the middle. |
| Fan Blades | Blades sweep round a point like a fan, each uncovering its slice of the next picture. |
| Chroma Split | The red, green and blue fly apart and come back together as the next picture. |
| Melt | The picture melts down the frame in drips, uncovering the next one. |
| Squeeze | The picture is squashed out of the frame as the next one stretches in. |
| Doors | The picture opens like two doors swinging towards you onto the next one. |
| Spin Zoom | Spins and rushes into the picture and out of the next one. |
| Liquid | The picture turns to rippling liquid and settles as the next one. |
| Diagonal Stripes | Slanted stripes wipe across in turn, each the other way. |
| Sunburst | Rays burst out from a point, every other one a little behind. |
| Honeycomb | The next picture appears hexagon by hexagon. |
| Halftone Dots | Dots of the next picture grow across the frame until they meet. |
| Rain Bars | Columns of the next picture fall in from above, each in its own time. |
| Camera Shutter | A turning many-sided opening like a camera's blades. |
| Bulge Swap | The picture swells towards you like a lens, and the next one settles back. |
| Tape Rewind | Rolls, tears and hisses like a rewinding tape, then plays on as the next picture. |
| TV Static | A burst of TV static between the pictures. |
| Split Slide | The picture splits in two and the halves slide apart. |
| Wind | Rows of the picture blow away in gusts. |
| Ink Bleed | The next picture spreads like ink from a point, with a dark ragged edge. |
| Double Exposure | Both pictures at once, brightened like a double exposure, then the next alone. |
| Scan Line | A glowing line sweeps over, the next picture behind it. |
| Turning Slats | Upright slats turn over one after another, the next picture on their backs. |
| Mirror Fold | The right half folds over onto the left like a page, the next picture underneath. |
| 3D Room Turn | Inside a room with a picture on each wall: the view turns to the next wall. |
| 3D Door | The picture swings open away from you like a door on its hinge, showing the next one behind it. |
| 3D Fall Back | The picture topples over backwards onto the floor, bounces, and lies there: the next one was behind it. |
| 3D Page Turn | Half the picture turns over like a book's page, the next picture printed on its back. |
| 3D Shatter | The picture breaks into tiles that tumble towards you and fall away, showing the next one behind. |
| 3D Fly Away | The picture flies off into the distance, spinning, uncovering the next one. |
| 3D Carousel | The pictures swap places round a turning carousel: one goes round to the back as the other comes forward. |
| 3D Fly Through | The picture opens down the middle and you fly through it to the next one, waiting further on. |
| 3D Coin Spin | The picture spins like a tossed coin, going away and coming back as the next picture on its other side. |
| 3D Billboard | Like a turning-prism billboard: upright strips turn one after another to show the next picture. |
| 3D Warp Tunnel | The picture breaks open and you rush down a spinning tunnel lined with it to the next picture at the far end. |
| 3D Blast Doors | The picture is on two heavy metal doors that jolt, then slide apart to show the next one. |
| 3D Voxel Crumble | The picture turns to blocks that crumble and fall away from the bottom up, showing the next one. |
| 3D Voxel Build | The next picture's blocks fly in from below and spin into place over the first. |
| 3D Next Stage | The picture falls back flat onto a checked floor and the camera sweeps over it to the next one standing ahead. |
| 3D Lift Doors | Lift doors slide shut over the picture, the lift shudders, and they open on the next one. |
| 3D Card Deal | The next picture is dealt in like a playing card, spinning onto the first and landing flat. |
| 3D Reels | The picture is cut into reels that spin down and stop one after another on the next picture. |
| 3D Drop In | The next picture drops from above onto the first, lands with a bounce, shakes the view and throws up dust. |
| 3D Tile Flip | The picture is a board of tiles that flip over in a wave, each with the next picture on its back. |
| 3D Barrel Roll | The picture barrel-rolls away to one side as the next one swoops in rolling from the other. |
| 3D Tip Over | The picture is the front of a box that tips over backwards; the next picture was on its underside. |
| 3D Hyperspace | Stars streak past as the picture shoots off into the distance and the next one rushes in. |
| 3D Domino | The picture is cut into upright strips that topple backwards one after another like dominoes. |
| 3D Teleport | The picture beams up in thin slices through a column of light; the next one beams down in its place. |
| 3D Menu Slide | Like moving along a console menu: the picture slides back into a row of tiles and the next one comes forward. |
| 3D Portal | The picture spins down into a glowing portal ringed by blocks; the next one spins out of it. |
| 3D Side Scroll | The camera scrolls sideways through a little platform level, from the picture to the next one. |
| 3D Dice Roll | The picture is the face of a die that's tossed: it tumbles away and lands with the next picture face up. |
| 3D Stomp | A great stone block slams down and squashes the picture flat, then lifts to show the next one. |

The **3D** ones are drawn by the [3D renderer](animation-scenes.md#3d-ps1-and-n64-style) like a PS1 or N64 game
(**Console**, **Lines**): the moving parts are low resolution and small-textured on purpose, while the picture being
uncovered stays sharp, and the first and last moments ease from and to the real pictures.

## Settings and handles

Each transition's settings (direction, colour, softness, shape...) are in the **Properties** tab and
can be keyframed. While Properties shows, you can drag on the preview:

- an iris's or ripple's centre,
- the dot on the line to turn a wipe's or clock wipe's angle.

## On the beat

**On the beat** (under the transition's type in Properties) makes it move in steps, one on each beat of the
[tempo map](editing.md#tempo-map) that falls inside it. Over four beats, a wipe jumps a fifth of the way on every
beat and finishes at the end. A transition with no beat inside it moves smoothly. It works for a plain crossfade or fade
too. Snap its fade or overlap to the beat grid so that it also starts and ends on beats.

## Titles over a picture

A title or other generated event dropped (or inserted) wholly inside an event goes on the video track
above it (a free one there, or a new one), so it shows over the picture instead of crossfading.

## On the Live tab

Live pads switch with the same transitions (see [Live](live.md#pads)).

## Try it

The [Transitions](tutorials/03-transitions.md) tutorial's example project plays every transition, named.
