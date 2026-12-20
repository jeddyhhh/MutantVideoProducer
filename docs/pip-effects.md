# PiP Effects

The **PiP** list (in the **Effects** tab, beside Video FX, Audio FX, Transitions and Generators) holds picture-in-picture
moves timed to the beat: polaroids piling up, a triptych of strips, two screens swinging open like a book, a box turning
on every beat, a picture shattering and flying back together.

- **Add one**: drag it onto a video event, or select events and double-click it. Its settings are in the event's
  effects (the device chain), like any effect's, and every number can be keyframed.
- **On the beat**: the times are in beats from the project's [tempo map](editing.md#tempo-map) (Options > Grid > Tempo Map). With no tempo
  map, **Tempo without a tempo map** sets the beat. A move starts when its event starts, and every move lands on a beat:
  a turn, flip, swap or glide happens just before the beat and is done on it; an arrival lands on the beat nearest its
  own length (a 2-beat slide that starts on a beat lands two beats later). To land something on a bar, start its event
  that much earlier.
- **Already gone**: carries a move on from an event before it. Split a PiP into one event a shot, and set each later
  piece's **Already gone** to the beats since the first one started: the move goes on where it was, without arriving again.
- **Slots**: some moves show several events together (a triptych's three strips, a wall's tiles, an orbit's
  circlers). Put the events on tracks above one another and give each a different **Slot**; adding a PiP to several
  selected events at once numbers them for you, in time order. **Wait per slot** starts each slot that much later
  (strips sliding in on beats 1, 2 and 3).
- **Picture**: *Fill the frame* first cuts a picture of another shape (4:3, upright phone video) to the frame's shape;
  *As it is* keeps it whole.
- **Leave**: how it goes over the event's last beats: stay, fade, shrink, drop or fly up.
- **Behind it**: *Blurred copy filling the frame* puts the PiP's own picture behind it, blurred and darkened
  (**Darken behind**), so a full-frame picture that turns, shrinks or swings never shows black corners or the tracks
  below. To fill the frame with a picture of another shape *before* any effect, use the event's **Pan/Crop**
  (Ctrl+Shift+P): **Framing: Fill**, then **Zoom** and **Center** to choose the part kept (and **Crop** to cut away
  bars or blurred sides first).
- **Shape**, **Border**, **Size** and **Position** where they make sense; sizes are shares of the frame (1: as big as fits).

They run on the GPU and the CPU alike (the 3D ones are drawn in software by the [3D renderer](animation-scenes.md#3d-ps1-and-n64-style)).

## Arrive

| Move | What it does |
|---|---|
| Polaroids | Photos drop in from above and pile up, each tilted its own way (one per slot, a beat apart). |
| Fly-by | Crosses the frame on an arc, turning; slots alternate direction. |
| Shrink Away | The full picture shrinks into a corner, turning, uncovering what's below. |
| Spin In | Spins in from nothing, then keeps turning if you like. |
| Zoom Through | Grows out of the middle until it fills the frame and beyond: into the next section. |
| Rain | Drops in on the beat, sits, then falls away; each slot in its own column. |
| Slide In | Slides in from a side and lands on the beat with a little overshoot. |
| Drop & Bounce | Falls in from above, hits its place on the beat and bounces to rest. |
| Door Swing | Swings shut onto the frame on a hinge, in perspective, flat on the beat. |
| Unfold | Opens out of a line: first across, then up and down, open on the beat. |
| Spiral In | Spirals in from outside the frame to its place, growing as it comes. |

## Move

| Move | What it does |
|---|---|
| Orbit | Circles the middle; slots share the circle evenly. |
| Bounce | Hops on every beat, squashing as it lands, drifting from side to side. |
| Snake | Slots chase one another round a figure of eight. |
| Shape Glide | A shaped window glides to a new place every bar. |
| Metronome | Rocks from side to side about its bottom edge, ticking over on every beat. |
| Heartbeat | Thumps on every beat: a big beat and a small one just after, like a heart. |
| Zigzag | Jumps from side to side on every beat, working its way down the frame. |
| Ping-Pong | Bounces round the frame off its edges, hitting an edge on the beat. |
| Jelly | Wobbles like jelly on every beat: squashed on the hit, springing back. |
| Conveyor | Slots march round the edge of the frame, a step on every beat. |

## Layout

| Move | What it does |
|---|---|
| Triptych | Upright strips of the frame, one per slot, sliding in from above and below. |
| Sliding Strips | Level bands slide in from the sides, one after another. |
| Panels | Two screens in perspective swing in like an open book: slot 1 left, slot 2 right. |
| Filmstrip | Frames scroll along a row, one per slot. |
| Wall | A grid of tiles (2x2 to 4x4), one per slot, popping in one after another. |
| Cascade | A stack builds down the screen, each slot sliding in on the half beat. |
| Swap | A 2x2 wall whose tiles change places round the square on every beat. |
| Mirror | The picture and its mirror image side by side (or one above the other), punching in. |
| Diagonal Split | Two pictures share the frame, split by a slanted line that swings over every bar: slot 1 on the left, slot 2 on the right. |
| Spotlight Grid | A grid of tiles, one per slot; on every beat the light moves on and that tile pops forward. |
| Carousel | Slots ride a turning ring, the front one biggest, a step round on every beat. |
| Cover Flow | Slots in a row in perspective, the middle one facing you; the row steps along on every beat. |
| Deck Shuffle | A pile of copies: on every beat the top one slides out and tucks in at the back. |

## Copies

| Move | What it does |
|---|---|
| Magnifier | A lens drifts over the picture showing it bigger. |
| Star Iris | The picture seen through a star that opens or closes, turning. |
| Tunnel | The picture inside itself, ring after ring, each turning the other way, pulsing on the beat. |
| Kaleido | The picture four ways (as it is, mirrored, upside down, both), punching in on every bar. |
| Beat Echo | On every beat a copy bursts out from behind it and fades, like a ring of sound. |
| Mirror Wall | The frame tiled with mirrored copies that slide along a tile every bar. |
| Fan | Copies fan out like a hand of cards, opening on the beat and fluttering on every one after. |
| Clone Row | Copies pop into a row one beat after another, then all hop on every beat. |

## Wild

| Move | What it does |
|---|---|
| Shatter | Breaks into jagged shards that burst out on the beat, spin, and fly back together. |
| Cube | The picture on the sides of a turning box: a quarter turn on every beat (or rolling up). |
| Vortex | Copies spiral into the middle like water down a drain. |
| Infinite Zoom | The picture inside itself again and again, zooming in for ever. |
| Slot Machine | Upright reels of the picture spin and land one after another with a clunk. |
| Tile Storm | Comes in as a grid of tiles flipping over one by one; again every few bars if you like. |
| Card Flip | Flips over like a card every few beats, its back the mirror image. |
| Wrecking Ball | Hangs on a rope from the top and swings in, kicked again every bar. |
| Accordion | Folds up into upright pleats and opens out again in time. |
| Echo Trail | Loops through the frame with a trail of fading echoes, each a little behind. |
| Page Turn | The right half turns over like a book's page every few beats, in perspective. |
| Pinwheel | Cut into four triangles from the middle that spin out on the beat and fly back together. |
| Sliding Puzzle | Cut into tiles with one missing; on every beat a tile slides into the gap. |
| Tornado | Copies whirl up round a funnel in perspective, widening as they rise. |
| Slice Shift | Level slices jump sideways on the beat and slide back into line. |

## 3D

These put the picture in a small 3D scene drawn like a PS1 or N64 game: low resolution (**Lines**), a small texture,
15-bit colour, the PS1's wobbling textures or the N64's smooth ones (**Console**). **Console** HD draws the scene at the
project's own resolution instead, with full-size smooth textures and full colour. They have no Shape or Border.

| PiP | What it does |
|---|---|
| 3D Cube | The picture on every side of a box that turns a quarter on the beat (sideways, over, or both in turn). |
| 3D Flip Card | A card with the picture on both sides that flips over on the beat. |
| 3D Carousel | Copies of the picture round a turning carousel that moves on one place each beat. |
| 3D Globe | The picture wrapped round a turning ball. |
| 3D TV | The picture on the screen of an old TV set that hops on the beat and sways. |
| 3D Stand Up | The picture lies flat, then stands up on its bottom edge, landing on the beat. |
| 3D Corridor | The picture on the walls, floor and ceiling of a corridor rushing towards you. |
| 3D Showroom | The picture standing on a turning checked floor, as if on show. |
| 3D Tumble | A box with the picture on it rolls in over the ground a quarter turn a beat and stops upright. |
| 3D Blinds | The picture cut into upright strips that each spin round, one after another, landing on the beat. |

### 3D Games

The same, made like bits of video games (**PiP > 3D Games**). Race Track, Dungeon Crawl, Sprite World and Note
Highway fill the frame; Replay Cam and Sprite World move their own camera.

| PiP | What it does |
|---|---|
| 3D Arcade Cabinet | The picture on the screen of an arcade cabinet that sways; its joystick and buttons go on the beat. |
| 3D Loot Crate | A wooden crate with the picture on every side hops and turns a quarter on the beat, sparkling. |
| 3D Medal Spin | The picture on a gold medal that spins round and bobs like a pickup, popping on the beat. |
| 3D Level Select | Copies of the picture stand at the stops of a winding map path; a marker hops on to the next stop on the beat. |
| 3D Race Track | Driving down a race track: copies of the picture on billboards rush past either side as the car sways. |
| 3D Dungeon Crawl | A step a beat down a torch-lit stone corridor hung with paintings of the picture. |
| 3D Platformer | A box with the picture on it jumps from block to block on the beat, past spinning coins. |
| 3D Character Select | The picture turning on a lit pedestal, with arrows either side that nudge out on the beat. |
| 3D Power-Up | The picture turning gently with gems circling round it, pulsing on the beat. |
| 3D Slam Down | The picture drops from above and slams down on the beat, squashing, throwing up dust and shaking. |
| 3D Star Run | The picture flies through space past rushing stars, dodging to a new place on the beat and banking. |
| 3D Block Build | The picture builds itself block by block, each dropping into place in time with the beat. |
| 3D Voxel Wave | The picture made of blocks; on the beat a ripple runs out from the middle, pushing them out and back. |
| 3D Portal | The picture in a round portal ringed by spinning blocks that flash and pulse on the beat. |
| 3D Replay Cam | The picture standing on a checked floor while the camera circles round it, like an action replay. |
| 3D Crystal | The picture on the faces of a floating crystal that turns and bobs over a glowing ring. |
| 3D Bounce Pad | The picture bounces on a springy pad, landing on every beat with a squash. |
| 3D Menu Grid | Nine copies of the picture on a tilted menu; the highlight moves on to the next on the beat and it pops forward. |
| 3D Sprite World | Copies of the picture stand as flat sprites in a little low-poly field with trees; the camera circles round. |
| 3D Note Highway | The picture on a big screen over a rhythm-game note highway: gems slide down the lanes and hit the line on the beat. |
