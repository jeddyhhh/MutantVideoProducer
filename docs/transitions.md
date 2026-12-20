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
| 3D Orbit | The first picture loops up and over to the back as the next one swings round from below to the front. |
| 3D Gallery Walk | The pictures hang framed on a gallery wall: the view steps back from the first and walks along to the next. |
| 3D Picture Wall | The view pulls back to show the picture is one of a wall of pictures, glides across and goes into the next one. |
| 3D TV Wall | The view pulls back to a wall of TVs all showing the picture; they turn round to the next one and the view goes into the middle one. |
| 3D Ripple Flip | A ripple runs out from the middle through the picture's tiles; each lifts and flips over to the next picture as it passes. |
| 3D Newspaper Spin | The next picture spins in from far away like a headline in an old film, landing over the first. |
| 3D Shredder | The picture is cut into strips that come apart and flutter down, showing the next one. |
| 3D Vortex | The picture breaks into tiles that are sucked out of the frame in a swirl towards you, showing the next one. |
| 3D Origami | The picture folds in half, then in half again like a sheet of paper, and the little folded square flies away. |
| 3D Paper Plane | The picture folds up into a paper plane and glides away into the distance, showing the next one. |
| 3D Paper Ball | The picture is screwed up into a ball, which bounces away out of the frame, showing the next one. |
| 3D Ferris Wheel | The pictures ride in the cars of a big wheel: it turns and brings the next one round in front. |
| 3D Conveyor Belt | The pictures stand on a conveyor belt: the view lifts as the belt carries the first away and brings the next one in. |
| 3D Theatre Curtains | Heavy curtains close across the first picture, then open on the next one. |
| 3D Blown Away | A gust blows the picture away in little pieces that flutter off sideways, showing the next one. |
| 3D Falling Sheep | A flock of sheep tumbles down from the sky across the picture, leaving the next picture where they've fallen. |
| 3D Pop-up Book | The first picture falls back flat like a page and the next one pops up off it like a pop-up book. |
| 3D Blast Off | The picture shakes, lights its rockets and blasts off out of the top of the frame in a cloud of smoke, showing the next one. |
| 3D Hinge Drop | The picture loses a hinge: it swings down from one top corner, hangs, then drops away, showing the next one. |
| 3D Squash | The next picture drops on the first like a heavy slab and squashes it flat, then bounces into place. |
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
| 3D Meteor Strike | A flaming meteor streaks down out of the sky and smashes the picture to pieces, showing the next one. |
| 3D Bulldozer | A little yellow bulldozer drives across and shoves the picture off the side in a heap, showing the next one. |
| 3D Wrecking Ball | A wrecking ball swings in on its chain and knocks the picture flying in bits, showing the next one. |
| 3D Twister | A tornado tears the picture up tile by tile and whirls the pieces up into the sky, showing the next one. |
| 3D Kaboom | The picture blows up in a white flash: its pieces fly at you in every direction and the next one is behind. |
| 3D Implode | The picture's tiles are sucked into a point in the middle and vanish, then the next one bursts back out of it. |
| 3D Avalanche | The picture gives way at the bottom and slides down in a tumbling avalanche of tiles, showing the next one. |
| 3D Earthquake | The ground shakes, the picture cracks into slabs and they drop away into a chasm, showing the next one. |
| 3D Smash Through | The next picture rushes up from far behind and smashes straight through the first, sending its pieces at you. |
| 3D Cannonball | A cannon rolls in and fires: the ball punches a hole in the picture that blows wide open on the next one. |
| 3D Trapdoor | The picture splits down the middle and both halves swing away like trapdoors, wobbling, showing the next one. |
| 3D Stampede | A herd of blocky animals thunders across the frame, and the next picture is left behind them. |
| 3D Tsunami | A great wave rolls across the frame and carries the picture away in pieces, leaving the next one. |
| 3D Lightning Strike | A bolt of lightning cracks down the middle of the picture in a flash and splits it into two halves that fall away. |
| 3D Lift Off | The picture rumbles, its rockets fire, and it blasts off up out of the frame on a column of smoke, leaving the next one. |
| 3D Hydraulic Press | A steel press comes down and squashes the picture flat, then rises to show the next one. |
| 3D Piñata | The picture becomes a piñata box on a rope: a stick whacks it and it bursts in a shower of sweets, showing the next one. |
| 3D Strike | A bowling ball rolls into the picture, standing like ten pins in strips, and knocks it flying, showing the next one. |
| 3D Card Topple | The picture is a wall of playing cards: a row at a time from the top they topple forwards and flutter down. |
| 3D Bullet Time | The picture shatters, the shards freeze in mid-air while the view swings round them, then they fly on to show the next one. |
| 3D Blender | The picture's tiles are whizzed round in a blender, and when it stops they've settled into the next picture. |
| 3D Coin Shower | Gold coins pour down in a jackpot and pile up over the picture, then melt away on the next one. |
| 3D Knockout Punch | A giant red boxing glove punches the picture right out of the frame, spinning, showing the next one. |
| 3D Train Pass | A train thunders across right in front of you, and when the last carriage has gone the next picture is there. |
| 3D Chomp | A huge blocky mouth full of teeth snaps shut on the picture, chews, and opens on the next one. |
| 3D Spin Out | The picture spins out like a car on ice, sliding off the side of the frame, leaving the next one. |
| 3D Black Hole | A black hole opens in the middle, swallows the picture in a spiral and the whole frame, then shrinks away off the next one. |
| 3D Dynamite | A bundle of dynamite fizzes on its fuse in front of the picture, and blows it to blocks, showing the next one. |
| 3D Sand Storm | A sand storm blows in: the picture crumbles to sand from the right and is swept away, showing the next one. |
| 3D Bounce Away | The picture curls into a rubber ball and bounces off out of the frame, squashing on every bounce, leaving the next one. |
| 3D Kaleidoscope | The picture splits into a spinning kaleidoscope of copies that turns into copies of the next one and closes back into it. |
| 3D Möbius Twist | The picture is cut into strips that twist over in a ribbon-like wave, bowing towards you, with the next picture on their backs. |
| 3D Time Tunnel | You fly through the picture into a swirling tunnel of its pieces and out the far end into the next one. |
| 3D Melt Down | The picture melts and drips down in long runs, every strip at its own speed, uncovering the next one. |
| 3D Droste Zoom | The next picture appears small inside the first, turning, and the view dives into it in a spiral until it fills the frame. |
| 3D Infinity Mirror | The picture repeats into the distance in glowing frames, and the view flies down the tunnel to the next one at the end. |
| 3D Box Inside | The picture opens like the lid of a box, and the view dives in to the next picture lying at the bottom. |
| 3D Cube in a Cube | The picture is a glass box that spins and shrinks away while a box of the next picture grows out of its middle. |
| 3D Swirl | The picture swirls round its middle like paint being stirred, and unswirls into the next one. |
| 3D Globe Morph | The picture shrinks into a spinning globe that turns into a globe of the next picture, which opens back out to fill the frame. |
| 3D Cylinder Roll | The picture curls up into a turning cylinder, which unrolls again as the next picture. |
| 3D Ribbons | The picture peels away in long ribbons that curl and stream off to the right one after another, showing the next one. |
| 3D Hologram | The picture breaks into flickering cyan scan lines that drift apart, and the next picture beams in the same way. |
| 3D Dream Float | The picture comes apart into tiles that float gently up and away like bubbles, swaying, showing the next one. |
| 3D Fan Out | The picture fans out like a hand of cards and the fan closes up again as the next picture. |
| 3D Water Drop | A drop falls into the middle of the picture: ripples spread out across it and the next picture spreads with them. |
| 3D Towel Twist | The picture twists like a towel being wrung, its bands turning over one after another to the next picture on their backs. |
| 3D Rubber Band | The picture is stretched out like a rubber band and snaps away, and the next one snaps in after it, wobbling. |
| 3D Spiral Staircase | The picture's bands swing out into a spiral staircase that winds away down into the dark, showing the next one. |
| 3D Domino Spiral | The picture's tiles fall over backwards like dominoes in a spiral from the middle out, showing the next one. |
| 3D Parallax Layers | The picture splits into bands that slide apart in depth like layers of scenery as the view glides through to the next one. |
| 3D Head Over Heels | The view rolls right over as the picture falls away above you and the next one comes up from below and settles. |
| 3D Lens Bulge | The middle of the picture bulges out at you as if through a fish-eye, and sinks back as the next picture. |
| 3D Jello | The next picture drops in on the first like a slab of jelly and wobbles and jiggles until it settles. |
| 3D Spaghetti | The picture is cut into thin noodles that wiggle and are slurped up out of the frame one by one, showing the next one. |
| 3D Prism Roll | The picture is one side of a long three-sided prism that rolls over forwards, bouncing, to the next picture on the next side. |
| 3D Flag Wave | The picture starts to ripple like a flag in a rising wind, and blows away off the top of the frame, showing the next one. |
| 3D Starburst | A burst of spinning stars explodes out of the middle, blasting the picture apart, and the next one is left in the glow. |
| 3D Pixel Rain | The next picture rains down out of the sky in little blocks, column by column, and builds itself over the first. |
| 3D Planet Hop | The picture rolls up into a planet that drifts off into space, and the view flies to another planet, the next picture, which opens out to fill the frame. |

The **3D** ones are drawn by the [3D renderer](animation-scenes.md#3d-ps1-and-n64-style) (**Console**, **Lines**).
PS1 and N64 draw them like those consoles: the moving parts are low resolution and small-textured on purpose, while
the picture being uncovered stays sharp. **HD** draws them at the project's own resolution with full-size smooth
textures and full colour (Lines isn't used). The first and last moments ease from and to the real pictures. They're
in six folders: 3D, 3D Games, 3D Classic (the classics of other editors and vision mixers: Cube Spin, Blinds, Flip
Clock, Page Roll...), 3D Weird (Falling Sheep, Blast Off, Paper Ball...), 3D Chaos (Meteor Strike, Wrecking Ball,
Train Pass...) and 3D Trippy (Kaleidoscope, Droste Zoom, Time Tunnel...).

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
