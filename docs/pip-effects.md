# PiP Effects

The **PiP** list (in the **Effects** tab, beside Video FX, Audio FX, Transitions and Generators) holds picture-in-picture
moves timed to the beat: polaroids piling up, a triptych of strips, two screens swinging open like a book, a box turning
on every beat, a picture shattering and flying back together.

- **Add one**: drag it onto a video event, or select events and double-click it. Its settings are in the event's
  effects (the device chain), like any effect's, and every number can be keyframed.
- **On the beat**: the times are in beats from the project's [tempo map](editing.md#tempo-map) (Timeline > Tempo). With no tempo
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

They run on the GPU and the CPU alike.

## Arrive

| Move | What it does |
|---|---|
| Polaroids | Photos drop in from above and pile up, each tilted its own way (one per slot, a beat apart). |
| Fly-by | Crosses the frame on an arc, turning; slots alternate direction. |
| Shrink Away | The full picture shrinks into a corner, turning, uncovering what's below. |
| Spin In | Spins in from nothing, then keeps turning if you like. |
| Zoom Through | Grows out of the middle until it fills the frame and beyond: into the next section. |
| Rain | Drops in on the beat, sits, then falls away; each slot in its own column. |

## Move

| Move | What it does |
|---|---|
| Orbit | Circles the middle; slots share the circle evenly. |
| Bounce | Hops on every beat, squashing as it lands, drifting from side to side. |
| Snake | Slots chase one another round a figure of eight. |
| Shape Glide | A shaped window glides to a new place every bar. |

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

## Copies

| Move | What it does |
|---|---|
| Magnifier | A lens drifts over the picture showing it bigger. |
| Star Iris | The picture seen through a star that opens or closes, turning. |
| Tunnel | The picture inside itself, ring after ring, each turning the other way, pulsing on the beat. |
| Kaleido | The picture four ways (as it is, mirrored, upside down, both), punching in on every bar. |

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
