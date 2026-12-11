# Editing on the Timeline

## Tracks and events

The timeline has **video tracks** on top and **audio tracks** below. A video track higher up is
drawn over the ones below it. A file or generated picture placed on a track is an **event**.

The timecode in the top-left corner shows the cursor (or the playhead while playing). Click it for
another font (Standard, 7-Segment, Dot Matrix, Monospace, Typewriter, Condensed); right-click it for
its colour (Neon Green, Amber, LED Red and others, or a custom one).

### Tracks

- **Add** a track: **Insert > Video Track** (**Ctrl+Shift+Q**) or **Insert > Audio Track** (**Ctrl+Q**).
- **M** and **S** in a track header mute and solo it.
- **Level / Vol** and **Pan**: drag the bars in the header. Double-click a bar to reset it.
- **Rename**: double-click the track name.
- **Resize**: drag the bottom edge of the header. **View > Track Height** (Compact, Normal, Tall) sizes them all, and
  **Ctrl + mouse wheel** over the headers makes them all taller or shorter. A compact track shows its name, fx, M
  and S; make it taller for its Level, Pan and Mode bars.
- **Reorder**: drag a header up or down, or right-click > **Move Track Up / Down**.
- **Lock**: right-click a header > **Lock Track**. A padlock shows in the header and the events
  are hatched. They can't be selected, moved, trimmed or dropped onto, Split at the cursor leaves
  them whole, and ripple edits leave them in place. Mute, solo, level and pan still work.
- **Compositing mode** (video tracks): the **Mode** in the header, or right-click > **Compositing
  Mode**, sets how the track mixes with the tracks below it: Normal, Add, Screen, Multiply,
  Overlay, Lighten, Darken or Difference, at the track's level.
- **Track matte** (video tracks): the **Mode** in the header, or right-click > **Track Matte**, makes
  the track a matte for the video track below it. The matte itself isn't shown: the track below
  shows only where the matte is drawn (**Alpha Matte**: video inside the letters of a title, or in a
  shape) or where it is bright (**Luma Matte**: a gradient or black-and-white footage as the mask).
  The **Inverted** mattes are the other way round. Animate the matte (a moving title, keyframed
  Pan/Crop) for reveals. Mute the matte track to turn it off.
- **Track FX**: click a header, or its **fx** button, to show the track's effects in the device
  chain (see [Effects](effects.md)).
- **Meters**: each audio track's header shows its level while playing.

### Selecting

- Click an event to select it. **Ctrl+click** adds an event to the selection or takes it out.
- **Ctrl+drag** a box from empty track space to add every event it touches to the selection (click
  empty space first to start a new selection).
- **Ctrl+A** selects everything.
- The status bar sums up what's selected: how many events, how long they are, and where the selection starts and
  ends.

### Moving and copying

- Drag an event to move it, also onto another track of the same kind.
- **Ctrl+drag** copies it (and its grouped audio). The copies are selected.
- **Alt+Left / Alt+Right** nudge the selection one frame. Hold **Shift** too for 10 frames.
- **Ctrl+X / Ctrl+C / Ctrl+V** cut, copy and paste. Paste goes in at the cursor.
- **Ctrl+D** (Edit > Duplicate) puts a copy of the selected events right after them: one event's copy
  starts where it ends, with its grouped sound or picture. With auto ripple on, what follows moves
  along to make room. The copies are selected, so Ctrl+D again makes the next one.
- **Ctrl+Shift+V** (Edit > Paste Event Attributes) gives the selected events what the copied event
  has: its effects (in place of theirs), Pan/Crop, fades, transitions, opacity or volume, playback
  rate, stabilizing and colour label. A copied picture goes onto pictures and a copied sound onto
  sounds. **Edit > Selectively Paste Event Attributes...** lets you tick which (remembered for next
  time). One undo step.
- **Right-click > Edit > Replace Media...** makes the selected events show another file: the one selected
  in Project Media, or one you choose. They keep their place, trims (as far as the new file goes),
  effects and keyframes, and their grouped sound or picture changes too.

### Trimming and splitting

- Drag an event's **left or right edge** to trim it.
- **S** splits at the cursor.
- **Tools > Split Selected Events at Scene Changes...** cuts the selected video events (and the
  sound grouped with them) where the picture jumps to a new shot, such as a downloaded video's cuts.
  Choose a sensitivity: low finds only clear cuts, high finds subtler changes too. Fast motion and
  camera moves within a shot don't count, and shots are at least half a second. Reversed and
  speed-ramped events are left whole.
- **Alt+[** and **Alt+]** trim the selected events' start or end to the cursor.
- **Del** deletes. **Ctrl+Del** ripple-deletes: what follows moves back to fill the gap.
- **Insert > Insert Time at the Cursor...** makes empty time at the cursor (you type how many
  seconds) on every unlocked track at once. Events running across the cursor are split there, and
  everything after it moves later, markers, regions and story chapters included. Ctrl+Z puts it back.
- **Loop past the end**: drag an event's end beyond the end of its file, and the file plays again
  from its start, picture and sound. A notch marks where each pass begins.

### Slip, slide and roll

- **Slip** (**Alt+drag** an event): the event stays where it is but shows an earlier or later part
  of its file, as far as the file goes.
- **Slide** (**Ctrl+Alt+drag** an event): the event moves between its neighbours. The event before
  it ends where it now starts and the event after it starts where it now ends.
- **Roll** (**Ctrl+Alt+drag the cut** between two touching events): one event gets longer and the
  other shorter, their audio with them. Nothing else moves.

### J and L cuts

The sound of a shot starting before its picture (a J cut) or running on after it (an L cut), without
ungrouping them:

- **Alt+drag an edge** of a grouped event: that event alone is trimmed, its picture or its sound,
  and the rest of the group stays where it is. Auto ripple leaves the rest of the edit alone for it.
- **Ctrl+Alt+Shift+drag the cut** between two touching events: a roll on that track alone. Do it on
  the audio track to move where one shot's sound hands over to the next while the pictures still cut
  where they did. (Snapping still works.)

They stay grouped: moving one moves the other, as before. The undo step is called *Split Edit*.

### Fades and level

- Drag the small **handle in a top corner** of an event to fade it in or out.
- Right-click an event > **Transitions & Fades** (audio: **Fades**) > **Fade In Curve** / **Fade Out Curve**: Linear, Smooth (S-curve), Fast,
  Slow, or Constant Power (keeps the loudness even through an audio crossfade). The fade is drawn in
  its shape. Video fades, crossfades and transitions follow the curve too.
- Drag the **line under the title bar** to change the event's level (opacity for video, volume for audio).

### Crossfades

Overlap two events on the same track and the overlap becomes a **crossfade**. Drop a transition on
it to change how it looks (see [Transitions](transitions.md)).

**Options > Automatic Crossfades** is on by default. With it off, an event moved, copied, trimmed
or placed over another **cuts** it instead: it shortens it, splits it around itself, or replaces it.

### Groups

- A video file's picture and sound are placed as a group: they move, trim and split together, and a
  transition on the picture fades the sound with it.
- **U** (right-click > **Edit > Ungroup Video and Audio**) separates them. **G** groups the selected events again.

### Muting and properties

- **Edit > Mute / Unmute Event** mutes the selected events.
- **Event Properties** (**Ctrl+Shift+E**) sets speed, reverse, frame blending and pitch (see
  [Speed and Time](speed.md)).
- Right-click an event > **Media Properties...** shows its file: format, length, picture size,
  frame rate, codecs and sound.
- Right-click a generated event (a title, a background, a graphics overlay) > **Edit > Edit Generated
  Media...** puts its settings up to change them, as selecting it does (see
  [Titles and Generators](titles-and-generators.md)).
- Right-click an audio event > **Effects > Normalize** sets its peak to -0.1 dBFS (it adds a Gain effect).

## Auto ripple

With **auto ripple** on (**Ctrl+L**, or the **Ripple** button on the transport bar), edits push or
pull what comes after them:

- trimming an event's end or start,
- moving an event,
- deleting,
- pasting (which inserts and splits what is under the cursor),
- dropping media or titles into the middle of the timeline.

**Options > Auto Ripple** sets what moves:

- **Affected Tracks**: the later events on the tracks being edited.
- **All Tracks, Markers and Regions**: everything after the edit.

**Ctrl+Del** ripple-deletes even with auto ripple off.

## The time selection and loop region

- Drag in the tinted bar above the ruler (it reads "Drag here to select time" while empty), or **Shift+drag** in
  empty track space, to select a stretch of time.
- Double-click an event to select its span.
- **I** and **O** set the start and end at the cursor, or where playback is.
- **Q** (**Options > Loop Playback**, or right-click the bar > **Loop Playback**) loops playback inside the
  selection until you stop it: Play starts from the playhead when it is inside the selection, else from its start.
  The bar says "Loop" while it is on. Right-click > **Clear Time Selection** removes the selection.
- [Render As](rendering.md) can render just the selection.

## Markers and regions

- **M** drops a numbered marker at the cursor, or where playback is. Tap it in time with the music
  while it plays.
- **R** turns the time selection into a **region**.
- Markers and regions live in the marker bar above the ruler:
  - Click one to go there. Drag it to move it. Drag a region's edges to resize it.
  - Double-click a marker to name it. Double-click a region to select its time (to loop or render it).
  - Right-click for colour, rename and delete.
- **[** and **]** jump to the previous and next marker.
- Events snap to markers.
- Markers are saved with the project and are undoable.
- [Detect Beats](audio.md#detect-beats) puts a marker on every beat or bar.

## Adjustment layers

**Insert > Adjustment Layer** puts an event with no picture of its own on the timeline. Its effects
change everything on the tracks below it, for as long as it lasts:

- Put it on a track above the events it should change (titles on a track above it stay as they are).
- Add effects to it like any event (the Effects tab opens on it): a grade, black and white, a blur,
  VHS, a glitch.
- Trim and move it to choose the stretch; its fades fade the effects in and out, and its level
  (opacity) mixes them with the untouched picture. Keyframes work as on any event.

## Sync by audio and multicam

**Tools > Sync Selected Events by Audio** lines up recordings of the same moment: a second camera,
or a separate sound recorder, with the first.

1. Put each recording on its own track, roughly where it goes.
2. Select an event from each (their grouped sound comes too).
3. Choose **Sync Selected Events by Audio**. The event on the topmost track stays where it is, and
   each of the others moves (with its group) so its sound lines up with it, to the millisecond. A
   recording that isn't of the same moment (or is too quiet, or not at 100% speed) is left alone,
   and the status bar says so. It is one undo step.

**Multicam** cuts between cameras as the edit plays:

1. Line the cameras up (Sync by Audio), then select each camera's video event.
2. **Tools > Multicam > Make Multicam from Selected Events**: a **Multicam** track goes on top,
   showing angle 1, and the cameras' own tracks are muted (their pictures are the Multicam track's
   now). The sound is left as it is: keep the best recording playing.
3. **Tools > Multicam > Show Angles** opens a window with every angle at the playhead; the one
   showing is outlined.
4. Play, and press **1** to **9** (on the timeline or in the angles window), or click an angle: the
   Multicam track cuts to it from there on. Stopped, a number switches the stretch under the cursor
   to that angle instead.

The Multicam track's events are ordinary events named **Angle 1**, **Angle 2**...: roll an edit
(**Ctrl+Alt+drag** the cut) to move a cut, and add transitions between them as usual.

A camera's event can be split or cut after the multicam is made (Split, Remove Silences, Insert
Time): the angle is all of that file's pieces on its track, each where it now sits.

Animation scenes can be angles too: copies of one scene, each with its own scene camera (a wide shot, a close-up of
each character), cut as if three cameras had filmed it. Set the cameras before making the multicam: its events are
copies of the angles as they were then.

## Remove silences and edit by transcript

Both cut time out of the whole edit: every unlocked track is cut at the same points and closes up,
so picture and sound stay in sync, and markers after a cut move back with it. They work on the
time selection, or on the whole timeline when there is none. **Ctrl+Z** undoes either in one step.

- **Tools > Remove Silences...** listens to the mix and removes the pauses that are quieter than
  **Silent below** (-40 dB) for at least **At least** (0.7 s). **Keep either side** (0.15 s) is
  left before and after each cut so words don't start or stop abruptly. Raise the level for a
  noisy room; lengthen the minimum to keep natural pauses.
- **Tools > Edit by Transcript...** writes down what is said (with the speech model from
  [Auto Captions](captions.md#auto-captions)) and shows it as text. Select words and press
  **Delete** (or **Cut Words**) to strike them, or **Backspace** (or **Keep Words**) to keep struck
  ones; the window shows how much time will go. **Cut from the Edit** removes each struck run up to
  the next kept word, so the gap after it goes too.

## Colour labels

Right-click an event > **Edit > Colour Label** gives it (and its group) one of eight colours on the timeline,
to sort an edit by eye: interviews red, B-roll blue, music green... **None** takes it off. It is
only for the timeline (renders don't change) and it is saved with the project. AI control sets it
with `edit_event` `label`.

## Snapping and the grid

- **F8** (**Options > Enable Snapping**) turns snapping on and off. Hold **Shift** while dragging to
  bypass it.
- Events snap to other events' edges, markers, the cursor and the grid.
- **Options > Grid**: Off, Frames, Half Seconds, Seconds, or **Beats** (bars brighter). The grid is
  drawn on the tracks; events, edges and the cursor snap to it.
- With the grid **Off**, faint lines run down the tracks at the ruler's marks (stronger at the
  labelled ones), following the zoom. **Options > Grid > Faint Lines at the Ruler Marks** turns them off.
- A faint line follows the mouse down all the tracks, to aim a click at the same moment on every track.
- **Options > Grid > Beat Grid Tempo (Without a Tempo Map)...** sets one steady tempo and where a beat falls.
  **Tools > Detect Beats** sets them from the music. A [tempo map](#tempo-map) does more.

## Tempo map

A tempo map puts the edit on a pulse: the ruler counts **bars and beats** instead of time, the Beats grid lies on its
beats (bars brighter) and events snap to them, and the tempo can change over the edit: held, jumping, or **ramping**
from one tempo to the next. It's saved with the project.

- **Options > Grid > Tempo Map > Set Tempo...**: the tempo, the beats in a bar, and where bar 1 starts (**At the
  Cursor** puts it there). The grid goes to Beats and the tempo lane shows.
- **Tempo From the Music...** listens to the music on the timeline (or the time selection) and makes the map from its
  beat: bar 1 on its first beat, and a new tempo point only where the music really speeds up or slows down, so the
  bars stay on the music's. The tempo is fitted to the music's hits (its drums), so a steady song gets one tempo that
  stays on the beat to the end. Bar 1 is the song's 1 (found from where the kicks, snares and changes fall), even when
  the music starts on another beat. The status bar also shows the tempo counted the other way (half or double time);
  **Double the Tempo** and **Halve the Tempo** switch to it without moving anything. Or right-click an audio event >
  **Audio > Tempo From This Music**: the same, from that event alone.
- **Options > Preferences > Music analysis > Tempo From the Music Follows a Live Drummer** puts a tempo point on every
  bar, so the map follows music played without a click as it drifts; off (the default), as few points as the music
  needs. [Analyse the Drums Alone](audio.md#analyse-the-drums-alone) is there too.
- **The tempo lane** (shown while the map is on) sits above the tracks, lined up with them: the tempo as a line, each point a
  square. **Double-click** it to add a point (it keeps the tempo there; double-click a point to type its tempo),
  **drag** a point up or down to change its tempo (Shift: whole BPM) and along to move it, and **right-click** a point
  for **Ramp to the Next Point**, **Set Tempo...** and **Delete Point**. Each change is one Ctrl+Z.
- **Options > Enable Tempo Map** (also the **Tempo Map** button on the transport bar, next to **Snapping**) is the switch: on, the project has
  a tempo map (120 BPM from the start if it had none yet) and its tempo lane shows; off, the map is kept for next time
  but not used: the ruler shows time, the Beats grid and snapping use the plain beat grid, the lane hides and events
  don't follow it. Saved with the project, and undoable. The **beat lamp** next to it flashes on each beat of the map
  while the timeline plays (orange on the 1 of each bar), to check the map against the music by ear.
- **A Bar Starts Here**: when the beats are right but the bars start on the wrong beat, right-click the marker bar at
  the music's 1 (or on a marker you dropped there) > **A Bar Starts Here (Its Downbeat)**, or put the cursor there and
  use **Options > Grid > Tempo Map > A Bar Starts at the Cursor**. The beat nearest becomes the 1 of a bar; every beat
  and the tempo stay where they are. One Ctrl+Z. Near the start (within a bar of bar 1) it moves bar 1; further on it
  adds a downbeat of its own, for music that drops or adds a beat somewhere: the bar before it is cut short and the bars
  count again from it. Within a bar of a downbeat already set, that one moves instead. An orange **1** on the marker bar
  shows each downbeat; delete one by deleting its point in the tempo lane.
- **Ruler in Bars and Beats** turns the bar numbers off (timecode again) without losing the map; **Clear Tempo Changes**
  keeps only the first tempo; **Remove the Tempo Map** takes it away.

**Events Follow Tempo Changes** (Options > Grid > Tempo Map, saved with the project) puts the edit on the beat as well:
when the tempo changes on the lane, by Set Tempo or by Clear Tempo Changes, every event keeps the beats its start and
end were on. Events move, and grow or shrink at their ends (their files play on, or stop sooner: nothing speeds up or
changes pitch; an event whose file runs out ends there). Grouped picture and sound stay together; markers, regions,
track automation and track and output effect keyframes follow too; locked tracks stay where they are. Moving where bar
1 starts, Tempo From the Music and Remove the Tempo Map never move anything (they describe the music, they don't change
it). Off, events stay where they are in time and only the grid moves. Plugins and AI Control read and set the map with
the `tempo_map` command (`follow` and `enabled` too).

Effects and transitions can follow the map too: an effect's **♩** button times it in beats
([Effects](effects.md#in-beats)), and a transition's **On the beat** box makes it move in steps on the beats
([Transitions](transitions.md#on-the-beat)).

## Envelopes

Envelopes change a track's volume, pan or video level over time.

- Select a track and press **V** for volume (on a video track: the composite level) or **P** for pan.
  Or right-click the track header.
- Double-click the line to add a point. Drag points (they snap), or drag a segment up or down.
- Right-click a point > **Curve to Next Point** for the shape of the line from it to the next
  point: **Linear**, **Hold** (a step), **Smooth**, **Ease In**, **Ease Out**, **Ease In/Out**,
  **Bounce** or **Elastic**. **Delete Point** removes it.
- Right-click the line > **Reset Envelope** removes all its points; **Hide Envelope** hides it.
- Envelopes follow timeline time. They multiply the track's own Level / Vol; pan is added to the Pan slider.
- **Shift+V** puts a speed ramp on the selected events (see [Speed and Time](speed.md#speed-ramps)).

## Pre-rendering

Some parts of an edit are too slow to play smoothly: background removal, noise reduction, heavy
Effect Builder effects, many layers. While the timeline is stopped, Mutant Video Producer renders
those parts near the cursor (from 5 seconds before it to 90 seconds after) in the background, and
the preview then plays them from there.

- It measures each stretch between events' edges, and pre-renders only those slower to make than a
  frame lasts.
- Under the ruler, **green** is pre-rendered and **orange** is heavy and not done yet.
- An edit makes its stretch new (renders always follow the project as it is now). Other stretches
  are kept.
- It stops while playing, and starts again a moment after the last edit.
- The frames go in the app's cache folder (4 GB at most; the oldest go first). **Options > Clear
  Pre-rendered Frames** throws them away; **Options > Preferences > Pre-render Heavy Parts in the Background**
  turns it off.

Renders (Render As, the queue) don't use these frames: they always render at full quality.

## Playback and moving around

| Key | What it does |
|---|---|
| Space | Play / stop. Stopping goes back to where you started. |
| Enter | Play / pause where you are. |
| Shift+Space | Play from the start. |
| J / K / L | Shuttle backwards / stop / forwards. Press J or L again for 2x, 4x, 8x. |
| ← / → | Previous / next frame. |
| Ctrl+← / Ctrl+→ | Previous / next edit point. |
| Home / End | Start / end. |
| [ / ] | Previous / next marker. |
| Shift+[ / Shift+] | Previous / next hit (kick or snare; Tools > Find Hits). |
| ↑ / ↓, the mouse wheel over the time ruler, or drag up / down on it | Zoom in / out. |
| Mouse wheel | Scroll the tracks up and down. |
| Ctrl+0 | Zoom to fit. |
| Ctrl+wheel or Shift+wheel | Scroll sideways. |
| Drag empty track space | Move the timeline sideways. |

- Shuttling faster than 1x, or backwards, has no sound.
- **Clicking the timeline while it plays** jumps there and keeps playing. With **Options > Click
  While Playing Jumps There** off, playback carries on and the click only sets the new start point:
  press **Space** to stop there, and Space again to play from it.
- **Audio scrubbing**: dragging the cursor on the ruler or stepping frames plays a snippet of the
  sound there (**Options > Audio Scrubbing**).
- **Sound behind the picture while playing** (voices after the mouths move, hits after the impact)? Some outputs
  delay the sound after the program hands it over: TV, HDMI and monitor speakers by about 100 ms, Bluetooth
  headphones by 200 ms or more. **Options > Audio Sync with Picture...** makes the picture wait that long; change it
  while playing until they line up. Exported videos are always in sync and don't change.

## Undo and History

- **Ctrl+Z** undoes and **Ctrl+Y** redoes.
- The **History** tab (beside From Live) lists every step. Click one to go back, or forward, to it.
