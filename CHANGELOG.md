# Changelog

What changed in each version of Mutant Video Producer. The newest is first.

## 1.7.2 (2026-12-25)

### Fixed

- **Startup up to 8x quicker with a big profile library** (40 s down to 5 s with about 10,000 files): the Profile
  Media list listed every file in the library and made a picture for each as the program started, though the list
  was hidden, keeping the computer busy and the window waiting. The library is now listed when the list is shown.

## 1.7.1 (2026-12-25)

### Added

- **A loading screen** while the program starts: the logo, name and version over a banner, and a log of what is
  loading, each part ticked off with the time it took, over a bar with how far it has got. In the theme's colours.

### Fixed

- **The preview stopped updating, or the program hung, after a graphics driver error**: the renderer, video decoding
  and renders now start again by themselves when the graphics card resets, and draw on the CPU for up to a minute if it
  keeps happening.
- Hardware-decoded video shared with OpenGL is now under the graphics device's lock: the preview and the background
  pre-render (jumping round the timeline) could use the device at the same moment.

## 1.7.0 (2026-12-21)

### Added

- **200 3D video effects** (from 50): five new folders of wilder ones under Video FX > 3D: **Trippy** (Kaleidoscope
  Tunnel, Möbius Strip, Hypercube, Wormhole, Droste Zoom...), **Chaos** (Tornado, Wrecking Ball, Dice Throw...),
  **Worlds** (Volcano, Space Station, Haunted House, Northern Lights, Sky Dive...), **Shatter** (Explode, Glass Smash,
  Black Hole...) and **Arcade** (Alien Wave, Brick Breaker, Boss Battle, Penalty Kick...), and 50 more in Shapes,
  Moves, Scenes, Breakups and Games.
- **120 3D transitions** (from 30; 172 transitions in all), in four new folders: **3D Classic** (the classics of
  other editors: Cube Spin, Blinds, Flip Clock, Page Roll...), **3D Weird** (Falling Sheep, Blast Off, Paper Ball...),
  **3D Chaos** (Meteor Strike, Wrecking Ball, Train Pass, Knockout Punch, Dynamite...) and **3D Trippy**
  (Kaleidoscope, Droste Zoom, Time Tunnel, Jello, Planet Hop...).
- **HD 3D**: 3D effects, 3D PiPs and 3D transitions have **Console** HD beside PS1 and N64: drawn at the project's
  own resolution with full-size smooth textures and full colour. 3D scenes take style "hd" too.
- **GPU Memory for Hardware Decoding** (Options > Preferences > Rendering and speed): how much graphics memory the
  hardware video decoders may hold, 1-24 GB or No limit (4 GB by default). A big project no longer fills the graphics
  card's memory and stalls the whole desktop.

### Faster

- **3D effects, 3D PiPs and 3D transitions draw on the GPU** from the frame itself: about 7 times faster at 1080p.
- **Audio effects** change their settings without being rebuilt: projects with many audio effects play smoothly.
  Tracks are mixed in parallel.
- **Editing big projects**: tracks are shared between undo steps (copy on write), so drags, edits and undo stay
  quick and use little memory; autosave and Save write on a background thread instead of pausing the program.
- **Starting up** takes about half as long; Remove Background's models load in the background when a project opens.
- **Timeline thumbnails** of generators render on worker threads (zooming out on a big project no longer hangs).
- **Memory**: decoded frames kept for scrubbing share one budget; unused nested sequences free their GPU memory.

### Fixed

- Render queue: rendering again after Stop replaces the waiting job for the same file instead of being refused.
- 3D: a chrome object with a picture showed the sky instead of the picture on the GPU.

## 1.6.0 (2026-12-12)

### Added

- **42 more 3D environments** (61 in all), from the later showcase videos, without their people: clubs, a rooftop,
  the moon, highways, a gas station, a sea bridge, caves, a throne room, a disco, a pool villa, a lemonade stand, a
  bare forest, a living room, a shed, a galaxy, a big city, a zoo, a traffic jam, a night club, a car park, a leisure
  centre, a high street and more. Their own models (cars, a quad bike, props) and textures come with them in
  `models/3d/sets`. A texture path not found as given is now looked for beside the program, like a model's.
- **3D editor shot tools**: **Lens** in mm for the scene's camera; **Frame the picked** Close, Medium and Wide;
  **Over the shoulder of** someone, left or right; **Reference...** fades a picture or video over the view to line a
  shot up; a line under the view shows objects, triangles and size against the limits.
- **Director mode is a preference**: the animation editor's Director (write a scene like a script) is off by default;
  turn it on in **Options > Preferences**.
- **AI**: a quick start page for assistants (`ai-quickstart.md`: recipes for music videos, 3D scenes, cartoons and
  documentaries), and `graphics_overlay` `environments`, `add_environment` and `models` for 3D scenes.
- **Tutorials**: 19, 3D Scenes, and 20, Plugins; Cutting to the Beat adds the tempo map, Find Hits and PiP moves.
- **Clearer wording**: shorter tooltips and hints across the program.
- **Seven more themes**: Deep Ocean and Sandstone (Modern); Plasma Display, Home Micro, Pocket LCD, Line Printer and
  Vector Arcade (Retro).
- **Retro themes**: the last tab has its right-hand line again.
- **Live fits a 1366-wide screen again** in the Sidebar layout (Lock BPM moved under the tempo).
- **3D editor**: the Pose turns sit on their own row, so the Object tab's Model... button isn't cut off.
- **No drawn mouth for lip sync**: `"mouth": false` on one of the bundled people (**Drawn mouth** in the 3D editor)
  leaves out the mouth on its face, so only the lip-sync mouth shows.
- **Pictures to pick from**: **Model...** shows every model that comes with MVP as a picture (by folder, with a
  search), and **Environment** has **Pictures...**.

## 1.5.0 (2026-12-11)

### Added

- **25 more PiP effects** (57 in all), every one timed in beats: Slide In, Drop & Bounce, Door Swing, Unfold, Spiral In,
  Metronome, Heartbeat, Zigzag, Ping-Pong, Jelly, Conveyor, Diagonal Split, Spotlight Grid, Carousel, Cover Flow, Deck
  Shuffle, Beat Echo, Mirror Wall, Fan, Clone Row, Page Turn, Pinwheel, Sliding Puzzle, Tornado and Slice Shift.
- **25 more transitions** (52 in all), on the GPU and the CPU alike: Checkerboard, Spiral Wipe, Fan Blades, Chroma
  Split, Melt, Squeeze, Doors, Spin Zoom, Liquid, Diagonal Stripes, Sunburst, Honeycomb, Halftone Dots, Rain Bars,
  Camera Shutter, Bulge Swap, Tape Rewind, TV Static, Split Slide, Wind, Ink Bleed, Double Exposure, Scan Line, Turning
  Slats and Mirror Fold.
- **3D in animations, PS1 and N64 style**: a `scene3d` layer (in the composer's layer picker) draws cubes, planes,
  pyramids, spheres, cylinders and cones with a camera, a far light and fog, keyframed like any layer, at a low
  resolution in 15-bit colour. `ps1` wobbles and bends its textures; `n64` is steady and smooth. Limited on purpose:
  512 objects, 8192 triangles, 256 px textures (64 on the N64). Textures can be pictures, video or a checkerboard.
  Objects can be parented (with joints to turn about) to build simple characters; sprites face the camera; empties
  are joints; round shadows on the ground; see-through objects; faceted shading; the camera can watch or follow an
  object; the style can switch part way. New example project: **retro-3d**, a robot walking round a gem.
- **3D lamps, shadows, reflections, sky, weather and biomes**, all done the consoles' way. Up to 8 `light` objects,
  `point` or `spot` (colour, intensity, range; a spot's angle and softness, aimed down or at a `target`), lighting
  corners and blending between them, so floors with more `segments` (planes now go to 32) catch them better.
  `"shadow": "cast"` lays an object's own shape on the ground along the far light (a pixel is darkened by one shadow
  at most). `mirror` on a floor (0 to 1) draws everything above it again upside down under it, the floor see-through
  over its reflection (water, ice, a polished hall). `chrome` maps the sky, or the object's picture, round it by the
  way it faces (the N64's metal look). `sky`: a gradient from `top` to `horizon`, a `sun` or moon where the far light
  comes from, `stars`. `weather`: `rain`, `storm` (with lightning), `snow`, `ash`, `leaves`, `sand` or `spores`, an
  `amount` up to 1024 drops or flakes in a box round the camera, fogged, the same at the same time, not counted as
  objects. `biome`: `plains`, `forest`, `jungle`, `desert`, `badlands`, `savanna`, `snowy`, `taiga`, `swamp`, `ocean`,
  `beach`, `mushroom`, `storm`, `night`, `volcanic` or `void` sets the sky, fog, light, a ground that never ends
  (water mirrors) and the weather at once, each still settable. In **Edit 3D...**: a lamp's kind, strength, reach,
  spot angle and edge and what it aims at; Shadow (none, round, cast), Mirror and Chrome for the picked object; a
  Scene tab with the biome, sky colours, sun or moon, stars, weather, amount and wind, the endless ground, its
  colours, mirror and height, and the shadows' darkness. Lamps show as diamonds, like empties.
- **3D environments**: the 3D editor's Scene tab loads one of 19 ready-made sets (the worlds from the showcase videos:
  space station, forest, castle, suburb, graveyard, pirate cove, desert, ocean, snow, the void, volcano, mushrooms,
  jungle, beach and more), standing still, to animate in. Undo brings the old scene back.
- **3D models included**: 24 animals (Kenney's Cube Pets, animated) and 10 cars (Kenney's Car Kit), made small for 3D
  layers, in `models/3d` next to the program; the 3D editor's **Model...** opens there. CC0, credited in About.
- **Corrupted models** (3D layer, Scene tab): tears holes in the models and pulls a few faces into spikes, the same
  every frame. A janky look on purpose (`corrupt_models`, 0 to 1).
- **Edit 3D on a double-click**: double-click a 3D layer in the animation editor (in the layer list or the picture) to open
  the 3D editor on it. In the 3D editor a setting that follows the music (an audio binding) is marked ♪ and shows its
  resting value; changing it keeps it on the beat instead of replacing it.
- **Edit 3D...** in the animation composer: a 3D editor for a 3D layer. Click objects to pick them and drag them
  over the ground (Shift: up and down, Ctrl: turn), or with the tools' handles: **Move** (W) arrows along x, y and z,
  **Turn** (E) rings round each axis, **Size** (R) handles along each side and a square for all ways. **Snap**, a ground
  **Grid**, **Front**/**Side**/**Top**/**All** views, **Record keyframes**, **◆ Key**, **✕ Key** and jumping to the
  previous or next key; the scene's sky, light and fog. Look round the world, scrub or play the animation (keyed
  settings get a key at that time), add, duplicate and delete shapes, set parents, colours and textures, undo, and put
  the scene's camera where the view is.
- **3D models in 3D layers**: `"shape": "model"` draws a Wavefront `.obj` (with its `.mtl` colours and textures) or a
  glTF 2.0 `.gltf` / `.glb` (meshes, node trees, base colours and textures, both-sided materials, vertex colours,
  skins and animations). Fitted into a unit box like the other shapes; `animation` picks one by number or name, played
  by the layer's time (`anim_speed`, `anim_loop`, or `anim_time` keyed). In the 3D editor: **Add** a `model`,
  **Model...** for the picked object, and an **Animation** list. Models count against the 8192 triangles.
- **10 3D PiP effects** (PiP > 3D, 67 PiPs in all), drawn by the PS1/N64 renderer and timed in beats: 3D Cube, 3D Flip
  Card, 3D Carousel, 3D Globe, 3D TV, 3D Stand Up, 3D Corridor, 3D Showroom, 3D Tumble and 3D Blinds.
- **10 3D transitions** (62 in all), drawn by the same renderer, with the uncovered picture kept sharp: 3D Room Turn,
  3D Door, 3D Fall Back, 3D Page Turn, 3D Shatter, 3D Fly Away, 3D Carousel, 3D Fly Through, 3D Coin Spin and 3D
  Billboard.
- **20 game-style 3D PiPs** (PiP > 3D Games, 87 PiPs in all): Arcade Cabinet, Loot Crate, Medal Spin, Level Select,
  Race Track, Dungeon Crawl, Platformer, Character Select, Power-Up, Slam Down, Star Run, Block Build, Voxel Wave,
  Portal, Replay Cam, Crystal, Bounce Pad, Menu Grid, Sprite World and Note Highway.
- **20 game-style 3D transitions** (82 in all): Warp Tunnel, Blast Doors, Voxel Crumble, Voxel Build, Next Stage, Lift
  Doors, Card Deal, Reels, Drop In, Tile Flip, Barrel Roll, Tip Over, Hyperspace, Domino, Teleport, Menu Slide, Portal,
  Side Scroll, Dice Roll and Stomp.
- **50 3D video effects** (Video FX > 3D: Shapes, Moves, Scenes, Breakups, Games), drawn by the PS1/N64 renderer and
  timed in beats: the picture on a cube, globe, drum, cone, pyramid, prism, folding box, tube ride, ring of screens or
  planetarium dome; tilting, flipping, spinning, waving like a flag, curling, floating, orbited, dolly-zoomed, tumbling,
  bouncing or laid back; on a TV in a room, a cinema screen, a city billboard, gallery paintings, a mirror floor, over
  water, on a phone, a laptop, a table, a panel in space, a stage or in a snow globe; broken into floating tiles,
  bursts, turning strips and slats, a brightness relief, steps, shuffled tiles, an accordion, a spiral or spinning
  blocks; on an arcade screen, a handheld, an endless corridor, roadside billboards, a tiny planet, a dungeon or a
  game menu. **Behind it**: black, or the tracks below.
- **The PS1/N64 3D draws on the GPU** (3D layers, 3D video effects, 3D PiPs and 3D transitions) when rendering with
  the GPU: the same pictures (only triangle edges can differ by a pixel), with far less of the CPU busy. A 3D layer is
  drawn straight into its animation; the effects, PiPs and transitions read back only the small picture.
  `MVP_CPU_3D=1` draws it on the CPU again.
- **Deliver: Render and Open Folder are under the outputs**, beside their total size and free space, with the render's
  progress under them (they were in the header, away from what they render). Open Folder is always there.
- **Live: Auto > Timeline tempo map** switches the pads on the Editor timeline's tempo map as the Editor plays
  (offered when the timeline has one).
- **Deliver: Render turns into Stop** while it renders, and asks once first when there are checks to look at;
  the **"to look at" badge** goes to the first one.
- **Deliver: one Add Output menu** (packs, then every template by group) instead of Add a Pack and a list with Add.
- **Deliver: ⚙ on an output** changes its size, quality or range (the whole edit or the timeline region) without
  changing its template; saved in the project.
- **Deliver: Play and Show in Folder on a rendered output**; History is one line until there's a render; the
  thumbnail starts on the middle of the first chapter.
- **The Effects tab's lists all look alike**: PiP, Generators and Transitions have headings and closed folders like
  Video FX (transitions now sit in folders by kind), and folders you open stay open.
- **YouTube chapters join a chapter under 10 seconds to the one before it**, so the list always works on YouTube;
  Deliver no longer warns about short chapters.
- **The transport bar's switches say Snapping and Tempo Map** (they light up when on); the media panel's tabs are
  narrower, so more of them fit.
- **Faster on the GPU**: proxies are made by the GPU's encoder (NVENC, Quick Sync, AMF; x264 when there's none);
  Stabilize, Motion Track, Split at Scene Changes and Auto Reframe read the video with the GPU's decoder; Stabilize's
  block matching runs on the GPU (the same numbers as the CPU's); exports reframed to another shape (Fit, Fill,
  Stretch, Blurred fit) and 10-bit or 4:2:2 ones (ProRes, DNxHR, 10-bit HEVC) are fitted and colour-converted on the GPU.
  Video decoded by the GPU (D3D11VA) goes to the preview and exports without a trip through system memory, where the
  driver can share textures with OpenGL (about 8 ms a frame saved on 4K HEVC).
  Exports draw the next frame while the last one is encoded (its own thread) and read pictures back from the GPU
  without waiting for it. Compiled GPU shaders are kept on disk, so the preview, exports and Stabilize start sooner.
  Video on 3D screens and in animations is decoded by the GPU (up to 12 at once). Timeline thumbnails are made by
  three workers.
- **Better beat and tempo finding**: Detect Beats and Tempo From the Music listen to the whole song before deciding,
  keep the song's octave (a 70 BPM trap song isn't 140), put bar 1 on the song's 1 and land within a few
  milliseconds of its beats. The other octave shows in the status bar, and **Double the Tempo** / **Halve the Tempo**
  (Options > Grid > Tempo Map) switch to it.
- **Find Hits finds crashes and drops**, tells kicks from bass notes and toms and snares from plucks and hi-hats, times
  every hit to within a few milliseconds, and finds swing (hits go on the swung 16ths). A **sensitivity slider** for
  each band, with the ruler showing the hits as you move it. Follow Audio can punch on crashes and drops.
- **Options > Preferences > Music analysis**: **Analyse the Drums Alone** separates each song's drums (Stem Separation,
  kept in the cache) and finds the beat, the tempo and the hits in them; **Tempo From the Music Follows a Live
  Drummer** puts a tempo point on every bar.
- AI Control: `hits` takes `sensitivity` per band and gives `swing`; `tempo_map` `from_music` takes `per_bar` and
  gives `other_bpm`; with Analyse the Drums Alone on, `detect_beats`, `hits` and `tempo_map` listen to the drums too.
- A benchmark of 7 made-up songs (house, boom bap, trap, dembow, rock, drum & bass, a ballad) scores the tempo, bar 1,
  the beats, every band of hits and the swing (`beatbench`).

### Fixed

- **Tempo From the Music after a quiet intro**: an intro or break without drums could leave the whole song on a wrong
  tempo (46 BPM for a 65/130 BPM song); the song's main tempo now carries through those parts as one point.
- **3D objects hidden with visible 0**: keyframed 0/1 (as well as false/true) now hides and shows a 3D object or a
  graphics layer; 0 used to count as shown.
- **Screen shaders that blacked out the picture** (psp-color, kaizer, pixel_aa_single_pass, fast-bilateral and
  others): a shader can write any alpha (RetroArch ignores it) and MVP kept it, so the picture went
  see-through, and on an adjustment layer everything below went black. A screen shader's picture is opaque now.
- **A generator preset's id as an event's type drew nothing** (plasma_neon, hyperspace, confetti_gold... as list_effects
  names them, written into a project by a script or by hand): it opens as the preset's generator and settings now.
- **Broken VGS effects at Glitch only and Intensity 0 still changed the picture** (PS1 Wobbly Polygons warped every frame
  through its console-snapped grid; rolls, sparkles, freezes and others too), so keying the Intensity to 0 never turned
  them off. They leave the picture as it is now.
- **LCD screen shaders (lcd-shader-gbc-color and the like) were black in the preview** though fine in the render: they
  scale by whole steps, and 240 lines didn't fit twice in a small preview. In a small preview screen shaders now run just
  big enough for the lines fed in to fit twice (never past the project's size), the picture scaled down after.
- **The kaizer screen shader showed black**: a `#pragma parameter` with no space after its name was skipped (its
  setting was 0, and the shader divided by it). Read as RetroArch reads it now.
- **Tempo From the Music put the beats late on a soft kick** (20-40 ms on an 808): the beats' phase is now found on
  the kick's and snare's power a millisecond at a time, not on the onsets' frames, so the grid and the hits on it
  line up (Hits on the Beat no longer finds a swing that isn't there).
- **Media icons of films that open on black** were all black squares: the icon frame moves further in (a tenth, a
  quarter, half way) until there's a picture.
- **A marker at the very start of the timeline** had the first letter of its name covered by the tempo map's "1".
- **Live: Save Replay was greyed out with no reason given**: its tooltip now says to tick Replay in the Output section.
- **Live auto switch every 8 or 16 beats** on Ableton Link or a MIDI clock switched every bar: the beat count went
  back to bar 1 at each 1.
- **Deliver kept the last project's thumbnail** after another project was opened, and Save Pack wrote it there.
- **Heart-shaped PiPs** drawn on the CPU had lines through them where the heart's circles overlap.
- **Animations showing one video file at several times** (3D screens, video layers) rendered slowly: each picture took
  any open decoder of that file and usually had to seek back to a keyframe. It now takes the one just before it, opens
  another when none is near (up to 8 a file) and reuses the one used longest ago after that.
- **3D layers read their texture files on every frame**, and every object with no texture asked an empty image reader
  its size (which tries every image format): textures are now read once (again when the file changes), and video
  textures, shrunk to 256 pixels at most, are scaled the quick way.

## 1.2.7 (2026-12-08)

### Added

- **Find Hits on the right-click menu**: right-click the ruler (Find Hits, Clear Hits) or an audio event (Audio > Find
  Hits).
- **Hits on the Beat** (Tools, or right-click the ruler; on by default): with a tempo map, hits within 35 ms of its 16ths
  or triplets sit exactly on them, on the ruler, for snapping, Shift+[ / Shift+] and Follow Audio; the rest stay where
  they were heard. AI control's `hits` gets `on_beat`.

### Fixed

- **Tools > Find Hits** found the hits and then threw them away, so nothing showed on the ruler (finding them from the
  Follow Audio window or over MCP worked).
- **Hits follow the music**: moving, trimming, cutting or muting the music clears the hits (Find Hits again for the
  new edit), so snapping, Shift+[ / Shift+] and Follow Audio no longer use hits the music has moved away from.
- **Auto Captions** and **Edit by Transcript** now say what went wrong when they fail, instead of closing silently.

## 1.2.6 (2026-12-07)

### Added

- **Find Hits** (Tools > Find Hits): every kick, snare and hi-hat in the music, with how hard it hits. They show along
  the bottom of the ruler, events snap to the kicks and snares, and Shift+[ / Shift+] jump the cursor between them.
  Saved with the project.
- **Follow Audio on the drums**: a setting can punch on each kick, snare or hi-hat and fall back over a time you set,
  harder hits going further. AI control gets `hits` and `follow_audio`.
- **Pan/Crop crop edges**: cut bars, blurred sides or a watermark off an event's picture before it is framed; Fit and
  Fill then frame what is left. Keyframable, and in AI control's `pan_crop`.
- **PiP: Behind it**: a PiP's own picture, blurred and darkened, can fill the frame behind it, so a full-frame
  picture that turns or shrinks never shows black corners.

### Fixed

- **Switching themes is quick again**: the app's style sheet was applied over the old one widget by widget, which took
  seconds with many panels open.

## 1.2.5 (2026-12-06)

### Added

- **A PiP list in the Effects tab**: 32 picture-in-picture moves timed to the beat (Arrive, Move, Layout, Copies, Wild):
  polaroids piling up, a triptych, a book opening, a turning cube, a card flipping, a shatter, a wrecking ball and more.
  Times are in beats from the tempo map; every move lands on a beat. Several events share one layout by their **Slot**,
  and **Already gone** carries a move on from the event before, so a PiP split across shots doesn't arrive again.
- **In beats** (the ♩ button on an effect): the effect's speeds and times are counted in beats of the tempo map instead
  of seconds, so a strobe flashes, a shake hits and a glitch jumps on the beat, and speed up when the tempo does. Echo's
  time and Chorus and Flanger rates follow the tempo too.
- **On the beat** for transitions: the transition steps on each beat inside it instead of moving smoothly.

- **Preferences** (Options > Preferences..., Ctrl+,): the settings you set once (pre-rendering, the graphics card,
  autosave, reopening the last project, the Live tab's layout, update checks) moved out of the Options menu, which keeps
  the ones used while editing.
- **AI Components lists what the engines downloaded**: the speech recognition models, the voices and their model, the
  voice conversion files and imported voices, each with its size, to remove or to download more.
- **Commands that need a selection are greyed out** in the Edit and Tools menus when there is none, saying what to
  select.
- **A speed survey** for developers: `mvp_selftest fxbench <media dir>` times every effect, transition, generator and
  mask on the GPU renderer at 1080p.

- **A tempo map**: the edit on a pulse that can change. The ruler counts bars and beats, the Beats grid and snapping
  follow it, and a tempo lane above the tracks edits it (points held or ramping to the next, dragged, typed). Set it by
  hand, or Tempo From the Music makes it from the music's beat with its bars on the music's. Options > Grid > Tempo
  Map; saved with the project; `tempo_map` for plugins and AI Control.
- **Tempo From This Music**: right-click an audio event (Audio menu) to make the tempo map from it alone.
- **Enable Tempo Map** (Options, and on the transport bar next to Enable Snapping): the switch for a project's tempo
  map. On, it has one (120 BPM from the start until changed) and its tempo lane shows; off, it's kept for next time
  but the ruler shows time, the grid and snapping ignore it, the lane hides and nothing follows it. A beat lamp next to
  it flashes on the tempo map's beats while the timeline plays (orange on the 1 of each bar).
- **A Bar Starts Here**: right-click the marker bar (or a marker) at the music's 1, or Tempo Map > A Bar Starts at the
  Cursor: the bars are counted from that beat (its downbeat), with the beats and the tempo left where they are. Near
  the start it moves bar 1; further on it adds another downbeat (the bar before it cut short), so a song that drops a
  beat can be lined up again. An orange 1 on the marker bar shows each downbeat.
- **A faint line follows the mouse** down the tracks, to aim a click.
- **Tempo From the Music fits the hits**: the beats it hears are fitted to the music's own hits, so a steady song gets one
  steady tempo that stays on its beat to the end (no more points jumping between half and double speed, or drifting a
  beat off over a few minutes); a real change of tempo still gets its own point.
- **Events Follow Tempo Changes**: with it on, a change of tempo keeps every event on its beats (they move, their ends
  with them; no change of speed), and markers, regions and automation follow.

- **Plugin canvases**: a plugin's tab can be drawn by its script (`"canvas"` in plugin.json): shapes, cables, text and
  the Live picture, 30 times a second, with the mouse and keys, values kept between sessions, and the same sandbox.
- **Plugin tabs pop out**: right-click one for Pop Out to a Window; Put Back in a Tab (or closing it) puts it back.
- **Canvases use the theme** (mvp.canvas.theme(), font("ui")): Jam Box and Beat Cutter are drawn in the program's own
  colours and type, flat, in every theme.
- **Beat Cutter**: the edit against the music's beat on a canvas tab: bars and beats, shot thumbnails with each cut
  marked on or off the beat, the music's waveform; click a beat to cut, drag cuts that snap to the beats, snap them
  all, or cut a montage onto a stretch of beats.
- **Canvases draw the project's picture and a track's waveform** (frame(), wave()), and can roll back (mvp.rollback).
- **Jam Box**: an analogue video glitch rack on a canvas tab: patch the Live picture through twelve modules (VHS deck,
  tracking, sync wobble, NTSC bleed, static, CRT, RGB split, feedback, time split, slicer, stutter, JPEG rot) with
  cables, turn their knobs and watch it on a CRT; the patch is the Live tab's Live FX.
- **Three plugins with tabs that do a lot more**: **Cut Doctor** (Editor: a health score, a pace map and every flash
  frame, jump cut, gap, repeat and long hold; moves the cuts onto the beat; takes flash frames out and closes gaps),
  **Show Director** (Live: 16 tempo-timed pads in four energy tiers, 8 scenes from calm to peak and a setlist on an
  energy curve, built from a list of songs, then run from its tab) and **Launch Kit** (Deliver: a pre-flight checklist,
  a title, description and tags written from the video's own words, a thumbnail picked by scoring the frames, and the
  release with its loudness set for the platform).
- **Launch Kit's Make the Release** puts a limiter on the master when the mix's peaks would stop it short of the
  platform's loudness (or are over its ceiling), uses the Deliver tab's own ceilings, measures the mix for the Deliver
  tab's checks too, and adds no second gain to a mix that is already as loud as it can be. **Find a Thumbnail** looks
  at the frames without the captions on them.
- **Plugins can see a frame's pixels**: get_frame and get_live_frame give a script a small grid of the picture.
- **A plugin tab's output is in a fixed-width font**, so a script's maps and tables line up.

- **Tools > Plugins > Manage Plugins**: every plugin with a tick box to turn it on or off (its menu commands and its
  tab come and go at once), Turn All On / Off, and the plugins folder.

### Changed

- **Plainer words throughout**: Render As keeps quality, encoder speed, colour format and the extra encoder and format
  settings behind Show advanced settings; Render Status shows progress, time left and speed, its statistics and log
  behind Show details; Audio Finishing speaks of overall loudness, the loudest moment and a peak ceiling (Measure Mix,
  Set to Target) with LUFS and dBTP explained; and AI Components, Generate Voice, voice conversion, Narration Studio,
  the YouTube downloader, AI Control and the error messages of the voice and stem engines say what they mean.
- **Colour** everywhere, effect and generator names included (Colour Balance, Colour Match, Solid Colour...), and
  "events" for what is on the timeline.
- **A VST3 plugin's window shows the copy that plays**: its meters move and changes are heard at once, instead of a
  second copy that only saved its settings.
- **Still freehand masks are drawn once** and only the part round the shape is sent to the graphics card.

### Fixed

- **A new project's Deliver tab had a YouTube 1080p output that couldn't be removed** (the X did nothing): a new project
  now starts with no outputs.
- **Loading a VST3 plugin no longer freezes the window**: plugins load on the main thread while playback carries on
  with the sound unchanged, one at a time, and a change of settings no longer reloads them on the audio thread.
- **Files couldn't be dragged out of Profile Media** (or Project Media after changing its view): pressing on one
  started a selection box instead. They drag onto the timeline again, in every view.
- **Open Plugin Window** stayed greyed out after a plugin was chosen (until the device was rebuilt some other way).
- **Keyboard Shortcuts** listed "Undo" under the step it would undo (so a key given to it was lost) and Open Recent's
  entries, which are made afresh each time.

- **Batch Effects, Restyle Captions, Marker Board and Quick Titles are gone**: each only did what a menu command or
  a right-click already does.
- **Every plugin starts off**, the ones that come with MVP too: a new install shows no plugin tabs or commands until
  you turn them on in Manage Plugins.
- **Your plugins folder** (Tools > Plugins > Open Plugins Folder) is under Mutant Video Producer's own name in AppData,
  not the old Montage folder (plugins already there still load). **Writing Plugins** left the menu (Help > User Guide > Plugins has it).

## 1.2.4 (2026-12-02)

### Added

- **Plugins can have a tab of their own** beside Editor, Live and Deliver (`"tab"` in plugin.json): each command's form
  with a **Run** button, and what it reports beside them; a command with `"runOnShow"` runs each time the tab is shown.
- **Three plugins that come with tabs**: **Project Overview** (a summary of the project, and taking out unused files),
  **Marker Board** (the markers listed, added, jumped to and saved as YouTube chapters) and **Quick Titles** (the
  titles listed, and a quick title at the cursor on a Titles track).

### Changed

- **A plugin run that changes nothing** (one that only reports) leaves no empty step in Edit > Undo.

### Fixed

- **The animated-scene example showed nothing on the timeline** until its Director scene was applied once; it comes
  built now (and casts Gus as the man).
- **A character the script doesn't CAST took the bear** when it was next in the library, who has no arms, so pointing,
  waving or shrugging failed; they take the next character with arms first.

## 1.2.3 (2026-12-02)

### Added

- **The animation Director** (Compose Animation's new first mode): write the scene like a screenplay (`SET: Mission
  control`, `GUS walks in and waves.`, `GUS (excited): We have liftoff!`), see it on the stage, click a character for
  what they can do, and drag the beats on a board under it. Characters, sets and props come from the library; lines
  show as speech bubbles until **Make voices...** gives them voices and lip sync.

- **View > Track Height** (Compact, Normal, Tall), and Ctrl + mouse wheel over the track headers.
- **View > Layout**: Edit, Colour, Audio and Animation arrangements of the panels, and Reset.
- **The status bar** sums up the selected events (how many, how long, from where to where) and says what each edit
  did and that Ctrl+Z undoes it.
- **Tooltips show keyboard shortcuts**: "Play / Stop (Space)".
- **Deliver measures the loudness by itself** in the background when it opens.
- **Live**: the pads' Transition and mix, Tempo and auto switch, and Sequencer fold away like the setup's sections.
- **Tools > Clean Up Disk Space**: old AI engines, the AI download cache, preview frames, thumbnails, stabilization
  analysis, proxies and crash reports, each with its size, to take away.
- **Director**: `CAMERA:` lines (wide, close on, cut to, two people, follows whoever talks) and putting props down
  (`GUS drops the mug`). An example project, **animated-scene**, has a scene written that way.

### Changed

- **Long instructions** over the effects chain and in the composer are a "?" to point at.
- **The composer's Expert mode** names a character's parts in words and folds groups in the layer list, shows sizes
  and positions in pixels, opacity in % and turns in degrees, and shows only the settings the selected layer has (the
  rest under **More settings**).

### Fixed

- **Installing an AI engine again left the old one on the disk** (a few gigabytes each time): it goes now.
- **Repeater copies turned with Rotation step** were sheared by the repeater's shape; they turn like solid things.
- **Deliver's background loudness measuring** runs at the lowest priority, so it doesn't slow the editing beside it.
- **Turned parts of an animation stay in shape**: a part turned inside a group (an arm pointing, shrugging or waving)
  was sheared by the group's shape, so a pointing arm became a thin sliver and a prop in the hand (a mug, a phone) a
  long stretched line. They now turn like solid things.

## 1.2.2 (2026-12-02)

### Added

- **Nine new themes** (View > Theme), all with small type so more fits in the window. Three more in the style of
  Terminal: **Amber Monitor**, **DOS Blue** and **Teletext**. Six like the desktops of old: **Ninety-Five** (3D grey,
  like Windows 95), **Luna** (blue and beige, like Windows XP), **Platinum** (light grey, like Mac OS 9),
  **Workbench** (blue and orange, like AmigaOS 1.3), **Workstation** (greys, like NeXTSTEP) and **Tracker** (grey with
  yellow tabs, like BeOS). Their menus, number boxes, tick boxes and option buttons match.
- **View > Text Size**: the theme's own, Small, Normal or Large, everywhere.
- **View > Theme** has headings: Modern, Retro and Old desktops.
- **Views for the file tabs**: Project Media, Profile Media, From Live and From YouTube have a **View** button with
  Large, Medium and Small Icons, List, Details (columns for name, type, length, resolution, size and date: click one
  to sort) and Tiles, and **Sort By**. Ctrl + mouse wheel steps between the views; each tab remembers its own.
- **From Live** has a search box.
- **All the tabs** in the Editor's top-left panel are listed by the ▾ button at the end of its tab row.

### Changed

- **Video FX, Audio FX, Transitions and Generators** are one **Effects** tab, picked with the buttons along its top
  (eleven tabs didn't fit the panel).
- **Story**: times are rounded ("46.9 s", not "46.9333 s"), and the panel fits a narrow window without scrolling
  sideways.
- **The timecode clock** takes the theme's colour unless you have chosen one for it (it was always green).

### Fixed

- **Switching to a retro theme** could stall for a long time with many windows open: the theme's type is now set once
  for the whole program instead of on every widget.
- **Chapter names** on the marker bar no longer show twice, half hidden behind the chapter's marker.
- **Menu headings** change colour with the theme (they kept the colour of the theme MVP started with).

## 1.2.1 (2026-12-01)

### Added

- **Open in Explorer**: right-click a file in Project Media or Profile Media, or an event on the timeline, to open a
  new Explorer window on its folder, with the file selected.
- **Live text and graphics as layers**: Layer > **New Text or Graphics...** puts any Media Generators preset (text,
  titles, lower thirds, animated backgrounds...) on a Live layer, with its words, font and colours set in a form with a
  preview; **Edit...** changes it live. Graphics and animations show their words and colours as fields, and
  **Compose Graphics... / Compose Animation...** opens the composer on them. They are saved with the project.
- **Live: the Layers row**: under the picture, a tile for each layer with a source (with its picture), like the
  switcher's: click to cue, **Cut** or **Auto** (a fade) to put it on or off air, double-click to switch at once,
  Learn MIDI on right-click. Scenes and settings keep which layers are on air.

### Changed

- **The Terminal theme** looks the part: monospaced type everywhere, square corners, phosphor-green outlines and amber
  for whatever is on.
- **Project Media** shows an audio file's waveform on its tile.
- **Track numbers** say what they are: V1, V2 for video tracks, A1, A2 for audio, I1 for image tracks.
- **The master volume** on the transport bar's meter is a knob to grab (it looked like a text cursor), and the Audio
  Mixer's Master strip has a fader for it. The Mixer's meters have a dB scale.
- **Properties**: what the event is goes under its name, and its settings take the panel's whole width.
- **VST3 devices**: **Open Plugin Window** and **Change Plugin** buttons on the device itself (the small plug button on
  its title didn't show on some systems). Choosing a plugin opens its window.
- **The event's right-click menu is shorter**: Split, Cut, Copy, Delete and Ripple Delete stay at the top, and the
  rest is in **Edit**, **Effects**, **Audio**, **Transitions & Fades** (audio: **Fades**) and **Speed** submenus.

### Fixed

- **Deliver and Render As took a title for a caption**: only a Captions (or Subtitles) track's text goes into the pack
  and the subtitle tracks now.
- **Interface tidying**: devices' on/off buttons are a drawn power symbol (the old one looked like a smiley face);
  file settings (a VST3 plugin, a LUT) show the file's name, with the whole path as the tooltip; counts read "1 file" and
  "2 files", not "file(s)"; labels with "&" in them ("Download & Install / Repair", "Profiles & Home Folders...")
  show it; Find a Command sorts numbers as numbers and leaves out "(none yet)"; the Keyboard Shortcuts heading and System
  Check's columns fit; Narration Studio's take buttons and the Sounds tab's Play and Add at Cursor wait for something
  to use; Live pads say "(hold)" once; Night City's selected track is less yellow.
- **VST3 plugins that talk between their editor and their sound** (such as DPF ones like Dragonfly Reverb): MVP now
  gives them the messages and output values they ask for, so their editor's changes reach the sound.
- **Live**: a source that stops while streaming (a camera unplugged) no longer ends the stream. A *No sources
  available* test pattern goes out instead, and choosing a source puts it back on air; choosing another source while
  streaming no longer restarts the stream either.

## 1.2.0 (2026-11-29)

### Added

- **Plugins** (Tools > Plugins): a plugin is a folder with a `plugin.json` and JavaScript. Each of its commands gets
  a menu entry and a form (files, folders, a file to save, choices, numbers, tick boxes, text, colours), and its script
  edits the open project through the AI Control commands, as one undo step. Scripts can open only the files and folders
  picked in the form (their own files, the program's and media already in the project too) and write only the file
  named there, and that holds for every command they call. They can't go online or touch network paths, turn on a
  camera, microphone or recording, open or copy out projects, delete presets, or load a DLL; a plugin you added asks
  before it first runs and after it changes. Seventeen come with it: **Lyric Video from LRC**, **Chapters from a List**,
  **Music Video in One Click**, **Fill the Gaps**, **Batch Effects**, **Countdown or Timer**, **Podcast Clean-up**,
  **Vertical Cut-down**, **Brand Kit**, **Scoreboard from CSV**, **Edit List from CSV**, **Restyle Captions**, **Setlist
  from CSV**, **Genre Pads**, **Photo Slideshow**, **Shot List Export** and **Stream Highlights**. See
  [Plugins](docs/plugins.md), and [Plugin Commands](docs/plugin-commands.md) for every command a script can use.
- **VST3 effects load only from the VST3 folders** (Common Files\VST3 and the user's): a path in a project, a plugin
  or an AI Control call can no longer make the program load any other DLL.
- **AI Control**: `live_setlist` lists or replaces the Live tab's setlist, and `get_project` says which events are
  selected on the timeline.

## 1.1.0 (2026-11-24)

### Added

- **Live**: the pad set's **≡** menu has **Replace All Pads with Random Chains** (Low to Insane): every pad gets a new
  random chain, filled or not. Locked pads are left alone; Ctrl+Z puts them back.
- **Live**: the same menu's **Make All Pads Momentary** makes every pad (not locked) play only while held, and
  **Make All Pads Normal** switches them back.
- **Live**: **Blackout** (or Backspace) fades the output, recordings and the stream to black and back. MIDI-learnable.
- **Live**: each pad has a **Mix** (how much of its chain shows, saved with it), and an **All pads** fader sets it for
  every pad at once (MIDI-learnable to a knob or fader).
- **Live**: MIDI **velocity** can set how strongly a pad plays: hit softly, less of its chain shows (tick it in
  Setup > MIDI).
- **Live**: with Auto on Tempo (or off), **Find Tempo Again** puts the tempo heard on the Audio input in the BPM box
  once it holds steady.
- **Live**: **OSC** from phone and tablet apps like TouchOSC (Setup > MIDI > Listen on port): Learn MIDI maps their
  controls, and `/mvp/pad/1`, `/mvp/padmix`, `/mvp/blackout` and more work without learning.
- **Live**: **Ableton Link**: the Link button joins the tempo and bars of Ableton Live and other apps on the network.
- **Live**: pad controllers play the pads without Learn MIDI: notes 36-51 (Akai MPD / MPK, LPD8 and most others) as
  laid out on the controller, and their transport buttons (MMC or CC 115-119) start, stop, record and step pad sets.
  An Akai MPD's faders (CC 1-6) are All pads, layers 1-4's opacity and a master fade to black.

### Changed

- **Live**: Auto's **Audio beats** is now called **Follow music**. **Tempo** keeps its BPM but stays in time with music
  at that tempo on the Audio input, and its beats no longer drift (a period like 689.57 ms was rounded every beat).
- **Live**: Space no longer starts and stops the Live tab: it was too easy to hit while playing the pads. Use **Start**.
- The **effects lists** (Video FX, Audio FX and the Live tab's) are in two parts with a line between: **EFFECTS**, the
  single effects in white, then **CHAINS** in orange: Preset Chains and the Effect Builder's effects. They start
  folded (what you open stays open when the list changes).
- **Live**: pads pressed on the keyboard, MIDI or the mouse switch at once while **Auto** is off. **Launch** (on the
  next beat or bar) only waits for the beat with Auto on; with Auto off it's greyed out.
- The **Effect Builder**'s Example list has a short clip that comes with the program (h264_aac.mp4), in any project.
- The effects you make in the Effect Builder are under **Node Editor**, after its examples (there's no User Created
  menu any more).
- Closing the **Effect Builder** no longer asks to save. Opened on an effect (double-click), what you changed stays in
  that effect, in the project (Ctrl+Z undoes it); **Save as User Created Effect** still saves it as an effect of its own.

### Fixed

- **Live**: switching to a pad no longer holds the picture up while its effects are put up in the device chain (Follow):
  a pad's devices are kept once shown, so going back to it is instant, and a long chain is put up a few devices at a
  time while the picture keeps moving.
- **Effect devices** (Event, Track, Output and Live FX) are only as wide as their controls: they were stretched to share
  the panel's width, leaving empty space on the right of each. An Effect Builder effect's "Double-click this effect"
  line is across its top, its settings under it (it took the first column, the knobs squeezed beside it).
- The **Effect Builder**'s nodes had only the top half of their coloured title bar filled, a small triangle at its
  right end: now the whole bar.

## 1.0.0 (2026-11-16)

### Fixed

- A project or file **double-clicked in Explorer while a window of the program's was open** (a render's progress,
  Director's Dice, Split at Scene Changes...) was opened at once, underneath it: closing Director's Dice then put the
  last project's timeline into the new one. It now opens once that window is closed (or a menu or drag is done).
- **AI control**: a YouTube clip, a Stabilize analysis or a Render in Place finishing while you had a window open (or a
  menu, or a drag under way) was placed underneath it, and could be lost when it closed. The render now waits for it;
  the clip and Stabilize say so and leave it to be done again. Another project opened meanwhile isn't edited either.
- **Director's Dice** put its timeline back on closing even when something else (a voice the AI made, a render
  finishing) had changed the project meanwhile, losing that change. It now leaves the project as it is then, and says
  so.

## 0.9.8 (2026-11-15)

### Added

- **Insert at Cursor** (**,**) and **Overwrite at Cursor** (**.**) on the Edit menu: the files selected in Project
  Media (their Mark In / Out part) at the cursor, either pushing what follows along or covering it, whatever auto
  ripple and auto crossfades are set to.
- **Making-of Replay** (Tools): this session's undo history played back as a video: each step's name, the timeline's
  events sliding into place, popping in and fading out, effects stacking up as dots, and the picture where it changed.
- **Sound from a Picture** (Tools): a picture made into sound that shows the picture in a spectrogram, placed at the
  cursor with its Spectrogram window open.
- Effect devices can show the picture after each effect, at the cursor, in a drawer opened by a thin PICTURE tab down
  the device's left side: the event (or track, or the whole picture for the output's effects) run through the chain up
  to that device, made in the background a moment after the cursor or a setting stops moving, while a drawer is open.
- Pictures of their settings for Gaussian Blur (how far a point spreads, with handles), Sharpen (an edge and its
  overshoot), Glow (which brightnesses glow, with a handle), Vignette and Pixelate (the effect on a test card) and
  Transform (where the picture goes in the frame: drag to move or scale).
- Devices are coloured by family (colour, blur, stylize, keying, dynamics, EQ...): a tinted title and a stripe down the
  side.

- **Paste Event Attributes** (Edit, Ctrl+Shift+V) gives the selected events the copied event's effects, Pan/Crop,
  fades, transitions, level, playback rate, fixes and label; **Selectively Paste Event Attributes...** picks which.
- **Replace Media** (right-click an event): it shows another file, keeping its place, trims, effects and keyframes
  (its grouped sound or picture too).
- **Smart render** (Render As): plain cuts of files already in the template's codec, size and frame rate have their
  video copied, not encoded again (MP4/MOV; cuts after the first on keyframes); otherwise it renders and says why.
- **Separate Stems** (right-click an audio event): voice and background, or vocals, drums, bass and other, each on a
  track under it, with the new **Stem Separation** AI component (Meta's Demucs).
- **De-reverb** (audio effect) takes a room's echo out of a voice, and the **Speech Enhance** preset chain does all
  the voice clean-up at once.
- AI control: paste_attributes, replace_media, separate_stems; render takes smart_render.
- **Pad sequencer** (Live tab, under the pads): a looping piano roll with a row for each pad. Click or drag to put
  blocks on it; set the bars, time signature and snap (down to 1/32 and triplets). It plays in time with the beat
  clock (tempo, taps, beats heard or MIDI clock), switching each block's pad on for its length (a momentary pad's
  block holds it on top); saved with the project.
  Ctrl+drag selects blocks to move together (onto other pads too), copy, cut, paste, duplicate (Ctrl+D) or delete;
  **⧉** pops it out into its own window, and **●** records the pads you press into the loop as it plays.
  Sequences save and load by name (the **≡** menu beside Snap).
- The **Live Set** example has a four-bar sequence ready to play (press Loop).
- Random effects chains (Create Random Effects Chain, Fill Empty Pads) now and then start with a node effect: a
  Node Editor example from Medium up, an Analogue Circuit Emu one too from High.
- The Effect Builder shows on each node whether it runs on the **GPU** (green) or the **CPU** (blue).
- The effect menus have an **Analogue Circuit Emu** menu (under Broken VGS) and a **Node Editor** menu with the
  Effect Builder's examples; **User Created** has only the effects you make. **Broken Video Game Systems** is now
  **Broken VGS**.
- Effect Builder nodes: **Feedback** (the effect's output the frame before, as a source) and **Switch** (one of four
  inputs, keyframable); Composite Signal: **PAL** (Encode and the TV), **Sync Generator**, **RC High Pass**,
  **Clipper**, **Luma/Chroma Split** and **Signal Switcher**. On the GPU the Composite Signal nodes run as shaders
  (about three times as fast: four Analogue Circuit Emu effects stacked on the Live tab in 26 ms a frame, not 83).
- **Composite Signal nodes** (Effect Builder): the picture as an NTSC composite video signal (sync, colour burst,
  subcarrier) through emulated analogue circuits onto a TV: Composite Encode, Sync Separator, Sync Mixer, RC Low
  Pass, Delay Line, RF Noise, an Enhancer (a one-transistor amplifier solved as a circuit) and Composite Decode, a
  TV that locks to the sync it's given, so damaged sync rolls and tears the picture as on a real one. 37 examples
  use them, in **Analogue Circuit Emu**: Composite Circuit wires up the whole chain; Genlock Drift,
  Multipath Ghosts, Hue Wobble, Generation Loss, Feedback Tube, Pattern Sync and the rest push it further.

### Fixed

- Rendering stems: a track whose name had a backslash in it (Left\Right) was written to a folder that doesn't exist, and
  two tracks of the same name wrote over each other's file (the second is "Name 2" now). Names made into file names
  (stems, effects, pad sets, sequences, characters, Deliver's outputs) also no longer end in a dot or use a Windows
  device name (CON, NUL, COM1...). Separating an event's stems named its file just ".wav" for generated media.
- The AI's group tool with action ungroup and no events read past an empty list; it is refused now.
- The AI's detect_beats on a timeline with sound far out could freeze the app for minutes (up to four hours of
  mixing at once): it scans at most 15 minutes a call now and says where it stopped (scanned_to), and the window
  keeps drawing while it listens. So does graphics_overlay's dance (which listened to the whole scene's length), and
  scene_changes while it looks through long footage.
- An edit made while the AI's dance or scene_changes was still scanning (or while Tools > Split at Scene Changes or
  Auto Reframe was, such as separated stems or a generated voice being put on the timeline) was undone when the scan
  finished. The other edit is kept now, and the scan's result is dropped with a message to try again. Renaming a
  marker or a track likewise undid an edit that landed while its name box was open, and a track header's menu
  (envelopes, ducking, compositing mode, track matte, track listing) could act on the track next to it when tracks
  were added or removed above it while the menu was open. Saving a device's preset could crash if the timeline changed
  while its name box was open.
- Separated stems that came in while an event was being dragged (or a menu or a box was open) could vanish again
  when the drag ended. They're put on the timeline once it's over now.
- Renaming a live recording took the name as a path: a / or .. in it moved the clip out of the recordings folder. Its
  thumbnail is renamed with it now too.
- The AI's normalize_audio could crash the app on a silent event whose Gain effect (from a damaged project) had no
  gain setting.
- An AI edit that came in while a menu was open, or while something was being dragged, could crash the app when the
  menu's action ran (the keyframe editor's Go to Keyframe and Pick/Remove All Keyframes, a rack's chain actions), make
  a track menu's action hit another track, or be undone by the drag. The AI's edits wait for the menu or drag now.
- Opening a huge file picked by mistake as a project, a .cube LUT, subtitles or an Effect Builder effect read all of
  it into memory first (minutes, or a crash when it didn't fit): such files are refused at once now.
- Crash reports on Windows: a fatal error inside Qt ended the program without one, and aborts and unhandled C++
  exceptions were reported without the stack.
- The AI's node-effect preview, and the effect editor's framing picture of a generated event, drew pixel-sized
  settings (blur radii, outlines) too big in a very tall project.
- Placing a file at the cursor (double-click in Project Media) put it on the selected track even when that track was
  locked, and a video's sound on a locked audio track; locked tracks are passed by now.
- A very tall or very wide project (e.g. 16 x 8192) made pictures of it far too big: a frame for the AI's get_frame took
  a minute and failed, and the effect editor's, the device drawer's and a template's width-only render sizes ran to
  hundreds of thousands of pixels. They keep to a sensible size now.
- HDR video (phones' HLG, HDR10's PQ) looked grey and washed out: it is now tone-mapped to SDR BT.709 (the colours
  turned into BT.709's, the highlights rolled off), the same on the CPU and the GPU.
- Interlaced video (DV, camcorders, TV recordings, DVDs) showed comb lines on anything moving: it is deinterlaced as
  it is decoded (FFmpeg's bwdif), in the editor and in the Live tab's video files and capture cards. Smart render no
  longer copies HDR or interlaced video as it is.
- Effect devices: knobs could be squeezed so their values were drawn over their dials. A device's columns shared row
  heights (a column of toggles under a row of knobs overflowed the device), and Track Motion and Track Corners were
  added to a full column. Each column is its own stack now, those buttons start a new column when they don't fit, and
  a knob is never shorter than its name, dial and value.
- The speaker camera showed the wide shot for a moment at the start of a scene whose first line begins within its hold
  time, then cut to the speaker; it is on the first speaker from the scene's first frame now.
- A Freeze in the Middle speed ramp on a very short event (a frame or two) became a slow ramp down after the project
  was saved and opened again: its jumps had been squeezed onto one time. A story chapter with no narration window
  had its footage sound's level change the same way.
- A compound sequence made shorter by editing its content (or a chapter's clip shortened with its chapter) kept a
  fade longer than itself, which changed when the project was opened again.
- Multicam: after an angle's event was split (Split with nothing selected, Remove Silences and Insert Time split
  every track), cutting or switching to that angle past the split said "no picture there" and left a gap. An angle is
  now all the pieces of its event; a cut-short stretch's fade is kept within it. Deleting the first piece of a split
  angle (the head of a camera's file, a silence at its start) no longer loses the angle: it passes to the rest.
- Story: ripple edits on all tracks (Ctrl+Del with Ripple All, a ripple drag or trim, a paste that makes room) moved
  the clips and markers but left the chapters where they were, so a chapter was later swapped or deleted at the wrong
  place. Chapters and their regions now move with the edit; one the edit is inside of gets longer or shorter.
  A chapter cut down to nothing by Remove Silences kept its region in the old place when it was swapped or deleted.
  A compound sequence ending inside a chapter, made shorter with ripple, moved the next chapter back over it.
- Story: splitting a chapter's clip (S) left the new piece unassigned, so the chapter couldn't be swapped or deleted
  until it was assigned by hand. Both pieces are the chapter's now.
- Story: a clip dragged out of its chapter was still moved when the chapter was swapped with its neighbour (it could
  end up before the start of the timeline) and deleted with the chapter. It now stays where it was put.
- A hand-edited project's story chapter times are read within a sane range (they could overflow when chapters were
  laid end to end), and a sequence's own markers are checked as the project's are.
- Collect Project: collecting a collected project again could give two of its files the same copy (one showing the
  other's picture) when a file from elsewhere had the same name as one of its numbered copies.
- AI control: starting a render the moment the last one finished could close the program; a Render Selection to New
  Track started through AI control no longer lands in another project opened while it rendered.
- A damaged beat-grid tempo setting could close the program as it started; it now falls back to 120 BPM.
- A device dragged from one effect chain view into another (the Live tab's into the editor's, a Sequence Editor's, or
  a second copy of the program's) moved or copied whatever device sat at the same place in the chain it was dropped
  on; such drops are now refused.
- Media dragged from Project Media in a second copy of the program onto this one's timeline put down whichever of
  this project's media had the same number; such drops are now ignored.
- A screen-shader zip with an entry naming a whole path (C:/... or /...) could write that file outside the shaders
  folder; such entries are now skipped.
- The Render Queue remembered each finished render under the project open when it finished, so a queued project
  file (Add Project File...), or one queued before opening another, showed in the wrong project's Deliver History.
- Auto Captions or Edit by Transcript started through AI control put the words into whatever project was open when
  listening finished; now they go nowhere if another project was opened meanwhile.
- AI control could change the timeline while a dialog was open (Stabilize, a graphics composition, a render's
  progress), from under the event it holds: edits now wait until it is closed (reading is still allowed).
- Racks in racks are read at most 16 deep (deeper ones come in empty), so a project, preset or pad set with
  hundreds can't run the program out of stack drawing or mixing them.
- Saving an Effect Builder effect or an effect preset wrote over the old file as it went: a full disk or a failed
  write left it cut short (and said it saved). It is now written whole, then put in place.
- A node effect file (or a project carrying one) with a chain of thousands of nodes could crash the program; a graph
  now has at most 256 nodes.
- Saving a pad set or sequence whose name makes the same file name as another's ("Beat 1/2" and "Beat 1_2", or
  "Beat" and "beat" on Windows) replaced that one without asking; deleting one could delete the other.
- The Effect Builder showed the end of a long effect name and description, not their start.
- **Alternate Take**: switching a narration line to a shorter take kept fades longer than the event, and a take whose
  file has its sound in another stream played silence.
- **Smart render** copied the video of an event that was switched off (the render shows it as not there), and copied
  it too when the file had to fit a size (the messaging templates, which could then come out over their limit) or was
  asked for in another pixel format, or when the file isn't the project's shape (the render shows it with bars, the
  copy without). Those now render as usual and say why.
- **Ripple delete** of events that overlap (a crossfade) closed the overlap twice, pulling what came after too far
  back, onto the events before. Rippling all tracks left an event that started inside the deleted time where it was,
  with the next one pulled back on top of it.
- **WebVTT captions**: importing one (YouTube's, for example) showed `&amp;`, `&gt;` and the like as they are; exporting
  a caption with `<` or `&` in it (an exported .vtt or a WebM's subtitle track) wrote it bare, so players took it for
  a tag and lost the text.
- **Normalize Audio Events** did nothing on an event whose first effect was a Gain switched off.
- **Undo after Remove from Project** brought events back with no file to play (their media gone, nothing to relink):
  the file now comes back into Project Media with them. Pasting events whose file was removed does the same, and
  importing the file again gives back the same item (not a second copy).
- **Importing subtitles** broke the accents of older Windows .srt files and didn't read UTF-16 ones at all ("No
  subtitles were found").
- **A damaged project with repeated ids** lost its multicam angles when the ids were repaired on loading.
- **Split, trimmed or frozen events lost their place in an animated Pan/Crop** (a Ken Burns move, or Reframe's
  tracking): the right-hand piece started the move over. Multicam cuts started each angle's keyframes over too.
- **Compound sequences** moved a track rack's chain keyframes (a chain's level) out of step with the clips.
- **Captions with a blank line** were cut short at it in exported SRT and WebVTT files.
- **Clicks in a voice with Pitch Shift** (a cast's pitch setting puts it on the voice tracks): on real speech the
  pitch shifter held back a little more sound than it was measured to, so every few blocks a couple of samples of
  silence were played. It now keeps a tenth of a second spare.
- **Playback starting with a moment of silence**: Play now waits (the picture held on the first frame) until the
  sound is mixed, usually a fraction of a second, instead of starting the sound card on silence.
- **A gap in the sound when an event with an FFmpeg effect starts playing** (a loudness normaliser, a de-noiser, the
  pitch shift): the effect's delay was measured right then, taking up to a third of a second. Effects are measured in
  the background when the project changes, in a quarter of the time, so changing a pitch during playback doesn't
  stutter either.
- **Make Multicam** gave the Multicam track's events the same effect ids as the angles they came from (an angle
  with an effect on it then broke the project's ids).
- **Sound output** runs on its own thread, so a busy moment in the window (a repaint, a dialog) can't leave the sound
  card without sound.
- **Pasting a compound sequence** pasted only its sound: its picture (no file of its own) was taken for sound and
  left out. Copied events now remember whether they were picture or sound.
- **Closing the Effect Builder** with a node selected could crash: deleting the node told the closing window that
  the selection changed.
- **Pre-rendered frames** cleared while one was being saved, or cleared by another MVP window (they share the folder),
  were still shown done on the ruler and never made again.

## 0.9.5 (2026-11-04)

The first release built on GitHub again, for Windows and Linux. (0.9.4 was tagged, but its builds failed.)

### Fixed

- **GPU acceleration** on a computer whose OpenGL is older than 3.3 (no graphics driver, a basic display adapter)
  crashed instead of falling back to drawing on the processor.
- **Linux**: builds with the Qt 6.4 that Ubuntu 24.04 ships again (Qt's private headers, the zip reader, a list
  search), and the AppImage no longer crashes at start: the sound library makes its player when you first listen.
  (Listening in the AppImage still needs GStreamer's plugins on the system.)

## 0.9.4 (2026-11-02)

### Added

- **Live tab: Editor timeline source**: the Editor's preview as a Live source (or a layer, or a switcher input).
  Capturing plays the timeline in a loop (the time selection with Loop Playback on); stopping capture stops it.
- **Time selection bar**: right-click > Loop Playback (Play goes round the selection from the playhead inside it
  until stopped) and Clear Time Selection.
- **Multicam** takes generated pictures as angles: an animation scene filmed by several scene cameras is cut like
  cameras of the same moment.
- **AI control**: transport sets the time selection (`select`) and Loop Playback (`loop`); live_status gives the
  latest Live recording's file (`last_recording`).

### Changed

- **Menus**: File, Edit, View, Insert, Options and Help are grouped under headings, as Tools is. Options is sorted into
  Editing, Playback, Rendering and speed, Projects, Program and AI; Insert Time moved to Insert's Time group, and
  Properties next to the other project commands in File.
- The **time selection bar** above the ruler is tinted, says "Drag here to select time" while empty, and "Loop" on
  the selection while looping.

- **AI control**: get_frame draws with the GPU renderer, as the preview and renders do (screen shaders showed as if
  they weren't there). match_colour takes `auto: true` for Auto Colour.

### Fixed

- **Splitting a generated event** (a title, a credits roll, an animation scene) started its picture again in the
  second piece, and sped up the first: both pieces now carry on as the whole one did, lip sync included. Trimming its
  start cuts into it, as with a file.
- **Deliver**: compound sequences were counted as events on offline media.
- **Reopen Last Project on Start** could replace a project that AI control had opened while a startup question (such
  as Recover Work) was still on the screen.
- **Retro Shaders** came out as "Unknown (retro.glsl-shaders-master/...)": Get Screen Shaders unpacked GitHub's folder one
  level too deep (Qt lists the folder's own entry without its slash). Shaders already downloaded that way are found too.
- **Track Corners** followed the shot ending under the event, not the one going on, when the two overlapped at the
  cursor by a moment; and when it can't follow, it says how far each corner got.

- A new install starts with the **Synthwave Sunset** theme and a neon green seven-segment timecode.

### Fixed

- **Live tab**: the setup's scroll bar covered the controls at its right edge (Mirror, Reset...).

### Added

- **J and L cuts**: Alt+drag an edge of a grouped event trims its picture or its sound alone; Ctrl+Alt+Shift+drag a cut
  rolls that track's cut alone. They stay grouped.
- **Ctrl+D** (Edit > Duplicate): a copy of the selected events right after them, starting where they end.
- **Retro Shaders**: RetroArch's screen shaders (libretro's GLSL presets: CRT, handheld LCD, NTSC, VHS, pixel-art
  upscalers; over 600) as video effects on the GPU renderer, their parameters as knobs. Tools > Get Screen Shaders
  downloads them (each under its own licence); "Picture fed in" sets the lines they see (240 to start).
- **Pre-rendering**: while stopped, the heavy parts near the cursor (slower to render than a frame lasts) are rendered in
  the background and the preview plays them from there; green under the ruler when done, orange until then. Edits make
  their own stretch new. Options turn it off and clear its frames.
- **Colour labels** on events (right-click > Colour Label; eight colours; AI control: edit_event label).
- **Spectrogram** of an audio event (right-click, or Tools), as heard or before its effects; a click moves the cursor.
- **De-hum** (notches at 50 / 60 Hz and harmonics) and **De-click** (clicks, pops, crackle; optionally clipping) audio
  effects.
- **Timeline**: faint lines down the tracks at the ruler's marks while the snap grid is off (Options > Grid turns them
  off).
- **Guides over the preview** (View > Guides, or the Guides button): title and action safe areas, the rule of thirds,
  the centre, and 9:16, 4:5 and 1:1 crops. Never rendered.
- **Auto Colour** (Tools, or right-click a video event): black and white points and white balance from the picture, as
  a new **White Balance and Auto Colour** effect, which also has **Auto** and **Pick Neutral** (click something grey or
  white on the preview).
- **Corner Pin** effect (the picture's corners anywhere, in perspective, on the GPU too) and **Track Corners**: its
  corners follow a screen or sign in the shot under the event. AI control: track_motion on a corner_pin.

## 0.9.3 (2026-11-01)

### Changed

- **AI control**: a tool called with an argument it doesn't take is refused, naming the ones it takes. It was ignored,
  so a misspelt or invented argument could quietly do something else than meant.

- **Effect Builder effects run on the GPU**: node by node on the graphics card instead of the CPU. The examples at 720p
  take 3 to 14 ms a frame instead of 45 to 170 ms, so they keep up on the Live tab (and play faster in the editor).
- **Live tab**: the Live FX, the active pad and held pads go through the GPU in one go (one upload, one read back),
  instead of once each.
- **Animated backgrounds and overlays draw on the GPU**: Plasma and Aurora as shaders (12 and 18 ms a 1080p frame down
  to 3 and 4), Starfield / Hyperspace (58 to 8), Retro Grid (31 to 6), Bokeh, Digital Rain, Confetti, Countdown, Progress
  Bar, Letterbox, Shape, Kinetic Text and Color Bars on the GPU's painter.
- **Reduce Noise and Optical Flow** work out the motion between frames on the GPU (no frames read back): Reduce Noise
  15 ms a 1080p frame down to 6.
- **Live tab**: the layer (fitted, with its own effects, blended) and the transition when switching pads run on the GPU
  in the same single trip as the Live FX and pads.
- **Effect Builder**: its preview runs on the GPU (each node's picture too), so heavy graphs play smoothly while you build.

### Fixed

- **Live tab**: animated sources inside a user effect (plasma, starfield, titles...) stood still there.
- Effects on the CPU renderer could crash or tear on the Live tab: the picture they changed was shared with the capture.
- **Generate Dialogue** with a long script froze the program for many minutes once the voices were done: each line's
  file rebuilt the media lists and the profile library again. Importing many files at once had the same cost.
- **Auto Captions**: a caption could stay on screen through a long pause (the music turned down under the voice was
  heard as speech, and a caption could reach into the next line); after a long silence captions could drift seconds
  early; silences came out as "[BLANK_AUDIO]" captions.
- **Beat Montage** takes each file's clips from its Mark In / Out (Project Media), not from anywhere in the file.
- **Animation scenes**: a path drawn on with trim_end lost its fill even once the whole stroke showed.

### Added

- **AI control**: remove_markers takes the markers out of a stretch of time (the beat markers once a montage is cut).
- **Live tab**: four layers instead of one, each with its own source, settings and Layer FX (pick it in the Layer
  section's Layer list; Layer 1-4 FX in the pads' Edit list). A **Size** slider (5-100%) for picture in picture, and
  **No Effects**: the layer is laid over after the Live FX and pads, which leave it as it is. Drag a picture-in-picture
  layer on the big Live picture to put it anywhere.
- **Status bar**: CPU and GPU load, RAM, the GPU's temperature and memory (NVIDIA), once a second.
- **Help > About**: links to jeddyh.fyi and the YouTube channel.
- **Device chain**: pictures of the settings beside the controls, most of them dragged to change them: the Parametric
  EQ's and the Filter's curves, the Compressor's, Noise Gate's and Limiter's transfer curves, the Delay's echoes, the
  Reverb's tail, the Chorus's and Flanger's sweep, the Stereo Tools' field, the colour curves of LUT colour effects,
  the hues before and after of colour-matrix effects, and a centre or position on the picture. Short choices are a row
  of buttons. Knobs show their settings' whole names (wider, then on two or three lines).
- **Device chain > Add**: the Preset Chains, as in the FX tabs. A chain saved with Save Chain is there straight away.
- Effect Builder effects are in the nested sequence editor's Add FX list and in the graphics editor's effect on a layer,
  as soon as they are saved.

## 0.9.2 (2026-10-31)

### Added

- **Effect Builder**: opened from the Live tab, the example is what is live (the big Live picture, before its effects;
  the colour bars when nothing is live). 14 more example patterns to try effects on (SMPTE bars, gradients, a
  checkerboard, plasma, aurora, starfield, hyperspace, retro grid, digital rain, bokeh, a countdown).

### Changed

- **Program icon**: the play symbol in the middle is gone.

### Fixed

- **Live tab**: double-clicking a user effect in a device chain opens it in the Effect Builder (it did nothing).

## 0.9.0 (2026-10-30)

### Added

- **Effect Builder** (Tools > Effect Builder (Node Graph)): make your own video effects by wiring nodes, with the example
  video on the left, the graph in the middle (each node showing its picture) and the result live on the right. 249
  nodes: every video effect, the backgrounds, patterns and text as sources, and nodes to blend, mix, do maths, mask,
  key, split and combine channels, threshold, displace, place and delay. Settings ticked "Show on effect" become the
  effect's (keyframable). Saved, the effect is in the Effects tab under User Created; projects carry its graph.
- AI control: `node_effect` builds, previews and saves Effect Builder graphs, and reads saved ones back.
- AI control covers the rest of the menus: `envelope` (track volume / pan / composite automation and custom speed
  ramps), `group`, `duplicate_events`, `stabilize`, `track_motion`, `beat_montage`, `media` (relink, remove, organize,
  proxies), `presets`, `normalize_audio` and `youtube_clip`; `edit_track` sets pan and the compositing mode, and
  `get_frame` can save the frame to a file.
- Eleven example node effects come with the program (User Created > Examples; Tools > Edit User Effect > Examples
  opens them to see how they're made).
- A user effect's box in the device chain says to double-click it: that opens it in the Effect Builder, and saving
  there updates that event's effect.

- **Track mattes**: a video track can be a matte for the track below it (the header's Mode box, or right-click >
  Track Matte): not shown itself, it decides where that track shows, by where it is drawn (alpha: video inside a
  title's letters) or where it is bright (luma), or the other way round. The same on the CPU and the GPU.
- **Match Colour** (Tools > Match Colour to the Cursor Frame, or right-click an event): gives the selected events the
  colours of the shot under the cursor, as a Color Match effect (red, green and blue curves found by matching the
  two pictures' levels) with an Amount.
- **Reduce Noise** (right-click a video event): Light, Medium or Strong noise reduction for grainy footage, from the
  pixels around each one in its frame and the frames either side, followed along the motion; edges stay sharp.
- AI control: `edit_track` `matte`, `edit_event` `denoise`, and `match_colour`.

## 0.8.5 (2026-10-29)

### Added

- The timeline's timecode fills its corner; click it for another font (7-segment and dot-matrix displays among
  them), right-click it for its colour (neon green, amber, LED red...). Both are remembered.

- **Adjustment layers** (Insert > Adjustment Layer): an event with no picture whose effects change everything below
  it while it lasts, with fades and opacity; the same on the CPU and the GPU.
- **Tools > Render Selection to New Track**: renders the time selection to a ProRes file on a Rendered track on top,
  so heavy stretches play smoothly. Both compositors now start at the topmost track whose picture covers the whole
  frame (an opaque event from a file, no fades, effects or pan/crop), skipping what it hides, which speeds up plain
  stacked footage too.
- **File > Export Stems**: each audio track with sound to its own 24-bit WAV, after its effects, level, pan and
  ducking, before Master FX.
- AI control: `render` takes `in_place` (render from-to onto a Rendered track) and `stems` (a WAV per audio track
  into the folder `path`).

- **Tools > Sync Selected Events by Audio**: lines up a second camera or a separate sound recorder with the first by
  their sound (to the millisecond), and leaves alone a recording that isn't of the same moment.
- **Multicam**: Tools > Multicam > Make Multicam from Selected Events puts the cameras under a Multicam track; press
  1-9 while the edit plays (or click an angle in the Show Angles window) to cut between them, or, stopped, to switch the
  stretch under the cursor.
- AI control: a **multicam** tool (sync by audio, make a multicam, cut and switch angles), and `edit_event` sets
  `frame_blend` and `optical_flow`.
- **Make in-between frames (optical flow)** in Event Properties: slow motion that follows the motion between two frames
  and draws the frames in between, on the CPU and the GPU.

- Live: **Xbox controllers** (XInput on Windows, joystick devices on Linux) are in the MIDI list as Xbox controller 1-4.
  Buttons and the D-pad map to pads, scenes and the other Learn MIDI actions; the triggers and each stick direction
  drive effect settings through Modulate > MIDI, or press an action when pushed past half way.

- Timeline: drag up or down on the time ruler to zoom (around the time you grabbed; a sideways drag still scrubs), and
  drag empty track space to move the timeline left and right. The selection box is now **Ctrl+drag** (it adds to the
  selection); **Shift+drag** still makes a time selection.

- AI control: a `user_guide` tool reads the User Guide and tutorials, and a new page,
  [Making a whole video through AI control](docs/ai-workflow.md), gives an assistant the workflow for an animated
  episode or documentary (sound first, a scene per shot, titles, checks, finishing). The server's instructions point
  to it, so a newly connected assistant starts from the workflow instead of trial and error.

### Changed

- AI control: `edit_event` with `speed` now changes the event's length with it (half speed, twice as long), as its
  description always said; it used to keep the length and show less of the file. `keep_length: true` keeps it.

- The Deliver tab's choices (outputs, ticks, folder, loudness target, and the publish pack's title, description and
  tags) are saved in the project file instead of this computer's settings, so they go with the project. Older projects
  bring theirs in the first time Deliver opens them.

## 0.8.0 (2026-10-25)

### Changed

- Faster renders of animation episodes (Four Score at 320x240: 30 s of picture in 16 s, was 39 s): the audio mix runs on
  its own thread beside the pictures, audio effects pass silent stretches by (a voice track's pitch shift and echo cost
  nothing between its lines), and scenes are drawn with less work (their layer tree built once and kept, poses worked out
  once a moment, only a layer's changing settings evaluated, no readback for a soft layer without effects of its own).
- Animation scenes on the GPU: motion blur, soft layers (blur and depth of field), a layer's own effects and groups seen
  through as one no longer draw CPU pictures when rendering with GPU compositing, and the preview paints scenes on the
  GPU instead of drawing ahead on the CPU. An episode scene with motion blur: 235 ms a frame to 68 ms (export), 80 ms to
  35 ms (preview).

### Added

- **Tools > Record Voice-Over...**: records a microphone while the edit plays from the cursor, and puts each take on a
  **Voice-over** audio track where it started (one undo step; an overlapping take gets its own track). Takes are WAV
  files beside the project.
- **Master volume** on the Editor: a white line across the transport bar's meter. Drag it to turn the whole mix down
  (all the way left is silence), double-click it for 0 dB. It comes after Master FX, is saved with the project, goes into
  exports and can be undone.
- Animation scenes: **fixed** layers ignore the camera (**Ignores the camera** in the composer, `"fixed": true`), so lyrics,
  captions and logos stay put through close-ups, pans and the speaker camera. On a group it holds all its children.
- Character library: **Terry the towel**, a striped bath towel with sleepy eyes (his towel and stripe colours are
  settings).
- **Animation**, a clip type of its own (**Insert > Animation**, the Generators' Animation category): characters, sets,
  props, moves, cameras and the rest of the animation engine, edited in **Compose Animation...**. Graphics Overlay keeps
  to text and graphics, and its composer shows only those tools. Overlays holding an animation in earlier projects open
  as Animation clips. AI control: `graphics_overlay` works on both; a motion preset or version 2 scene makes an Animation.
- The Tools menu is grouped under headings: Editing, Music and beats, Voices and captions, Sequences, Finishing and
  publishing, Proxies and AI.
- Compose Graphics, **Add prop...**: a library of props (phone, megaphone, shovel, lunchbox, mitten, clapperboard, mug,
  sign) held in a character's hand, moving with the arm. AI control: `graphics_overlay` `props`, `add_prop`.
- Moves: walk in, walk out, float, fall, get up, sit and stand.
- Timeline: a scene's expression keys show on its event, and drag along it.
- Speaker camera shots: a reaction of the listener, a two-shot or the wide shot for a while (`camera.speaker.shots`).
- Animation scenes: a scene's `time` plays it backwards, holds it (a freeze) or slows it; a video layer's `source_time`
  picks the moment of its file; `noise` layers (TV static, film grain, fog) and `flash` layers (at times, or on the beat).
- Freeze Frame in place (AI control: `freeze_frame` `in_place`): the held frame covers the following time and nothing
  moves later.
- Sets: their signs are scene variables (`set_banner`, `set_chalk`, `set_menu`...), reworded in the Keys tab.
- AI control, `graphics_overlay` `dance`: characters move on the beat of the music under a scene, in one step.
- Animation scenes: a text layer can show the line being said on a bound voice track (`{"subtitle": binding}`).
- AI control, `edit_event` `loop`: a file repeats so its event can run past its end; a length the file can't fill comes
  back with a warning instead of being shortened silently.
- Generate Dialogue scripts: `(pause 2)` leaves silence before the next line, and `[radio]`, `[phone]`, `[megaphone]`,
  `[echo]`, `[hall]`, `[dream]` or `[backwards]` at the start of a speech gives it that sound.
- AI control, `graphics_overlay` `patch`: change scene properties by path (a sign's words, a layer's effects, the camera)
  without sending the whole scene; and `batch`: many moves, expressions, keys and patches as one undo step.
- Animation scenes hold up to 1024 layers (was 512): about a dozen library characters and a set.
- **Insert > Insert Time at the Cursor...**: empty time on every unlocked track, the opposite of Cut Time; what follows,
  its markers and its story chapters move later, and a region or chapter across it grows. AI control: `cut_time`
  `insert` with `at` and `length`.
- Compose Graphics, Keys tab, **Follow audio**: any property of a layer follows a bound sound (loudness, either
  channel or the beats) with its silent value, how much is added at full volume, attack and release, and **Stop
  following**; a mouth that moves with a voice track no longer needs JSON.
- **Animation: characters** (Generators, Graphics): two cut-out characters whose mouths, arms and bodies follow the
  bindings `voice_a` and `voice_b`, who blink, and whose colours are scene variables.
- **Tools > Captions > Generate Dialogue from a Script...**: `Name: line` lines spoken with a voice, speed and pitch
  per character, each character on their own track named after them, lines in script order, one undo step; voices
  are remembered per name. AI control: `generate_dialogue`.
- **Sounds** tab: a built-in library of 67 short sound effects in every installation (transitions, hits and booms,
  comedy stings, notifications, everyday sounds), searchable, to preview, drag onto the timeline or add at the
  cursor. All CC0, credited in `sfx/CREDITS.md`. AI control: `list_sound_effects`.
- **Options > Audio Sync with Picture...**: for outputs that add their own delay (TV, HDMI or monitor speakers,
  Bluetooth headphones), how long the picture waits for the sound.
- Compose Graphics, **Add character...** and **Save as character...**: a library of cut-out characters (kids, a man, a
  teacher, a woman, a bear) that comes with every installation, plus your own; named, recoloured with scene variables,
  bound to a voice by their name. AI control: `graphics_overlay` `characters`, `add_character`, `save_character`.
- **Mouth shapes**: a character's mouth takes the shape of the words (A, E, O, L, F, M, rest), from each line's text or
  aligned word times; any layer can use `{audio, viseme}`.
- **Lip sync follows edits**: a binding made from a voice track is analysed again whenever the track's lines (or the
  scene) move, in the same undo step.
- Keys tab, **Moves**: hop, jump, shake, nod, wave, spin, walk, pop, squash and blink at the playhead. AI control:
  `graphics_overlay` `move`.
- The look: layer **shading**, **contact shadow**, **blur** and **depth** (with the camera's **depth of field**), and
  scene **motion blur** (Scene tab > Look).
- Compose Graphics, **video** layers: a video file playing inside a layer's box (a TV, a phone, a window), cover or
  contain, with its start, speed and looping.
- Compose Graphics, **Add set...**: a library of 17 ready-made backgrounds (some with a front part drawn in front of the
  characters), one per scene, plus your own. AI control: `graphics_overlay` `sets`, `add_set`.
- Compose Graphics, **Effect on this layer...**: any video effect on one layer or group of a scene only.
- **Camera frames whoever is talking** (Scene tab > Look): the camera cuts to the loudest character by itself.
- **Expressions** (Keys tab): library characters look neutral, angry, sad, surprised or smug from the playhead on; and
  the gestures **point**, **arms up** and **shrug** in Moves. AI control: `graphics_overlay` `expression`.
- Generate Dialogue, **Exact mouth timing**: each word of each line is timed (with a Whisper model) so mouth shapes land
  on the words. AI control: `generate_dialogue` `align`.
- Playing a heavy scene, the preview draws motion blur and layer effects at draft quality; renders are unchanged.

### Fixed

- A move on a character (pop, squash, the dance's squashes) repeated with its breathing: the move's keys went into the
  breathing loop. A move now stops the loop on what it moves. A move on a property the layer didn't have also no longer
  starts from an empty key.
- Closing the program could hang (the window gone, the program still running) after animation scenes with video layers
  had played: their decoders were freed as render threads ended, where FFmpeg's threads can't finish.
- A two-shot or reaction shot from the speaker camera could zoom in and out for a few seconds: the two people it framed
  were chosen again on every frame (the listener swapping between people who had spoken, the speaker dropping out at a
  pause). They are now chosen once for the whole shot.
- Library characters held their arms behind their bodies, hiding their hands and the props in them. Their arms are now in
  front of the body (behind the head).
- Deliver showed another project's title, description and tags: the choices made while a project was unsaved went to
  every project saved after it. They now go only to that project, on its first save.
- The speaker camera cut to the wide shot for a moment at a short pause in a line, or between two lines; it now
  holds the close-up through pauses of up to 2.4 seconds (the speaker camera's `hold`).
- The speaker camera could flick between two people for a frame or two: at a hand-over (it held on whoever was loudest,
  and the end of one line and the start of the next were as loud: it now holds on whoever was heard last), and as a
  reaction shot ended (it went back to the speaker who had just finished). A framing that would last less than half a
  second now gives way to the one after it (the camera's `glimpse`).
- The Limiter let loud high-frequency material (clicks, cymbals, noise) swing past its ceiling between samples (a -3 dB
  ceiling measured -0.9 dBTP); its true-peak estimate now matches the loudness meter's.
- The Limiter caught sample peaks only, so a mix limited at -1.5 dB still measured above -1.5 dBTP; it now holds its ceiling as a true peak (between samples, oversampled four times).
- Lip sync ignored reversed lines: a line played backwards kept the mouth shut and the speaker camera away. Its sound and mouth shapes now play backwards too.
- Audio finishing told a mix already at its loudness target that it needed a limiter for more gain.
- Animation scenes: text animated a word at a time lost the spaces between its words at small sizes ("DIRECTOROF"),
  and centred text sat slightly off centre. Text is now drawn exactly where its layout puts it.
- Playing an animation scene with characters was slow (a few frames a second at full preview quality): every hidden
  mouth shape and expression was still drawn off screen, every outlined shape built an outline nobody used, a whole
  frame was blurred for one small soft layer, and the scene was checked again on every frame. A scene with four
  characters now draws three to five times faster, a soft-lit one ten times faster, and while playing the preview
  draws a scene's next frames ahead on the other cores, with lighter motion blur (renders keep it in full).
- Playing, the timeline redrew every event on every frame just to move the playhead; it now redraws the playhead.
- A layer's effects could paint outside the layer: a CRT on a TV in a scene put black corners on the whole picture,
  and noise covered the whole frame. They now work on the layer's own box.
- With scene motion blur, the speaker camera showed a double picture on the frame where it cut to the next speaker;
  every moment of a frame now frames the same speaker.
- A layer's motion blur drew its overlapping parts added together (too bright where they overlap); its moments are now
  averaged.
- Playing in the editor, the sound could fall behind the picture for the rest of the playback (lip sync looked
  early) whenever the mix started late or hiccupped, as it does the first time an effect such as Pitch Shift is used
  and its delay measured: the silence played meanwhile was counted as played time. The picture now follows the sound
  actually handed to the speakers. Exports were always in sync.
- The editor stopped responding while many files were added at once (a long generated dialogue, then an import) with
  a large profile media library on a slow drive: every file added looked up each library entry on disk, rewrote the
  library, and rebuilt Profile Media, and the profile home folder's watcher (any autosave or voice take) rebuilt it
  again. Library paths are now compared without the disk, each file is looked up once, and only the library file is
  watched, with the editor's own writes ignored.
- Compose Graphics crashed when a starting layout (or an imported template) with fewer layers replaced a scene whose
  last layers were selected: the old layer list was read in the new, shorter scene before it was rebuilt. (#7)
- Compose Graphics looks up layers by their row in one place, which skips a row the scene no longer has (grouping,
  making a reusable object, deleting, setting a key and the canvas did not check); the Go Live dialog's service list
  likewise.

- Installing an AI engine on a drive without room said only "not enough disk space"; it now names the drive, how
  much it needs and has, the folder, that a CUDA already installed doesn't reduce it, and how to install elsewhere
  (**Folder...**, below).
- AI Components shows the engines folder and its free space, and **Folder...** puts the engines on another drive
  (the default, in your app data on C:, can be too small for the 6-12 GB that setup needs); **Default** goes back.

### Testing

- The monkey test uses every dialog it opens (dropdowns, list rows, numbers, text, buttons, canvases) before
  answering it, and opens editors such as Compose Graphics on purpose; three seeds run in the test suite.
- The test suites also run on a Debug build, whose Qt checks every index: a read past the end of a list stops with
  the line instead of passing unnoticed.

## 0.7.0 (2026-10-19)

### Added

- Lip sync from a voice track: a graphics scene can bind its animation to every sound on a track during the scene (each
  character's voice track, under the character's name), so a mouth moves through all of that character's lines. In
  Compose Graphics, Bind audio for animation lists the audio tracks and takes a binding name; for AI control,
  `graphics_overlay` `bind_audio` takes `source_track`.

- Two new tutorials: **An Animated Short with Lip Sync** (voice tracks per character, building characters, lip sync,
  blinking, camera cuts) and **Delivering a Finished Edit** (the Deliver tab end to end).
- The guides now cover crash reports, Director's Dice and the Deliver tab in the README, the timecode format, freeze
  frames on generated pictures, speaker captions, limiter-aware safe gain and the newer AI control settings; the user
  guide's index links Animation Scenes, Graphics through AI Control and GPU Acceleration.

### Fixed (found by the edge-hunt projects)

- Renders that a short range made impossible: a fit-to-size template (Discord, WhatsApp...) over a few seconds asked
  the encoder for gigabits a second, and NVENC refused it; the bitrate now stays under about a bit per pixel.
- 4:2:2, 4:4:4 and RGB templates (H.264 all-intra, editing masters) stay on the software encoder: NVENC's H.264
  failed with "cannot encode pixel format yuv422p".
- A render or a saved project into a folder that doesn't exist yet makes the folder.
- AI control:
  - `edit_event` gives an event's speed, trim and reverse to its grouped sound too, and `split` cuts the sound
    with its picture (they went out of step); starts and lengths are on whole frames (at 29.97 fps the gaps of a
    fraction of a frame between placed events rendered as black flashes); `source_in` stays inside the file
    (past the end it left a zero-length event).
  - Edits that would change a locked track are refused, as the timeline refuses them.
  - Refused: an FFmpeg audio filter chain FFmpeg can't use (it passed the sound through unchanged, silently), an
    unknown Director's Dice style or track type, a frame rate outside 1-240 (0 fps was accepted);
    `cut_time` ranges stop at the end of the edit (removed time was counted past it).
- The FFmpeg Audio Filter's chain box turns red with an explanation when FFmpeg can't use the chain.
- AI control: `add_text` and `edit_event` take `params`, the generator's own settings (a title's font, size and colour, a
  starfield's speed, a plasma's palette), which only the window could change before.

### Fixed (found by the generated-only projects)

- Deliver: outputs, folder and details chosen before a project's first save were lost when it was saved, and its
  files kept the name "Untitled"; they now move to the saved project and take its name.
- Motion graphics: a chart naming a dataset the scene doesn't have, or with more than 128 rows, is refused with a
  reason (it drew nothing, or dropped the rows past 128, silently).
- Auto captions with speaker turns gave each turn as one caption (up to 140 characters on one line, off both sides
  of the picture); turns are now cut on words into captions of the chosen length, each timed by its share.
- Freeze frame on a generated picture said there was no video event there; it now says generated pictures can't be
  frozen.
- Deliver: after the render queue was stopped, the tab kept saying "Rendering 10 of 12" with a time left that grew
  for ever; it now says "Stopped: 9 of 12 rendered", and outputs rendered before don't count again.
- Timecode (burn-in, the timeline, file names) wrote ";" before the frames at every frame rate, which reads as
  drop-frame; whole rates such as 25 and 50 fps now use ":", and ";" stays for 29.97 and 59.94.
- AI control: `add_track` with no index put every new track at the bottom, under the sound; a video or image track now
  goes on top, as its description says. The graphics tool and docs now say that 8-digit colours are #AARRGGBB (alpha
  first), so `#00000088` is clear rather than half-dark.
- Audio finishing: Apply safe gain put its gain after a Limiter in Master FX, so the limiter could never catch the peaks
  and a quiet mix with loud peaks could not be brought up to the target (it even turned it down). The gain now goes in
  front of the limiter and reaches the loudness target (up to +12 dB); the warning says to add a limiter.
- A crash could leave no crash report: a library loaded later could replace the crash handler. It is put back every
  few seconds, and the report names the library that replaced it.

## 0.6.0 (2026-10-18)

### Deliver tab

- A third tab beside Editor and Live gets a finished edit out. A **header** shows how ready the edit
  is and renders every output with one button, with overall progress and time left. A **strip** shows
  the whole edit: frames, chapters, markers and stretches with nothing on screen; click a frame for
  the thumbnail. **Checks**: offline media, gaps, loudness against a chosen target on a meter,
  YouTube chapters, platform length limits (Trim) and captions, each with a button to go there or fix
  it. **Outputs**: templates or one-click packs, each with its size, codecs, estimated file size and
  progress; the total size against the free space. **Publish pack**: title, thumbnail, tags and a
  description with `{chapters}` / `{tracklist}` placeholders and YouTube's character counts, saved
  with the captions in one go. **History**: every render of the project, from anywhere, with its
  length checked and Render Again. See [Deliver](docs/deliver.md).
- AI control: the `deliver` tool reads the checks and readiness, sets up the outputs (templates,
  packs, ticks, trims, folder), renders them, writes the publish pack and reads the history.

### Live: the size stays the size

- On the Live tab, 1080p, 720p, 540p and 360p are fixed 16:9 outputs: a window source of another
  shape no longer changes the frame to its proportions. **Framing** (crop to fill, fit with bars,
  fit on a blurred background) fits it in. **Source size** still follows the source.

### Caption and graphics colours

- On the timeline, captions and text events are gold and graphics overlays and waveforms are violet, in every
  theme. A track holding only captions or only graphics shows that colour in its header too.

### Track lock

- Right-click a track header > **Lock Track** protects its events. They can't be selected, moved,
  trimmed or dropped onto, Split leaves them whole, and ripples leave them in place. The header
  shows a padlock, the events are hatched, and the lock is saved with the project.

### YouTube chapters and thumbnails

- **Tools > YouTube > Chapters for the Description...**: `00:00 Name` lines from the story
  chapters or the markers, with an *Intro* at 00:00 when needed, and a note when YouTube wouldn't
  show them (fewer than 3, or any under 10 s).
- **Tools > YouTube > Thumbnail from the Cursor Frame...**: a 1280x720 JPEG of the frame at the
  cursor with an optional outlined title, kept under 2 MB.

### Split at scene changes

- **Tools > Split Selected Events at Scene Changes...** finds the cuts between shots (colour
  histograms of every frame, compared with the shot's own motion) and splits the selected video
  events and their grouped sound there, with a sensitivity setting.

### Remove silences, edit by transcript

- **Tools > Remove Silences...** cuts the quiet stretches (threshold, minimum length and padding
  are adjustable) out of every unlocked track at once and closes the gaps.
- **Tools > Edit by Transcript...** transcribes the edit word by word with Whisper; strike words in
  the text and they are cut from the timeline, with the pause after them.
- Both work on the time selection or the whole timeline, keep markers in step, and undo in one step.

### Render queue

- **File > Render Queue...**: renders run one after another in the background, each of the project
  as it was when added. **Render As > Add to Render Queue** queues the open project (in any
  template, again and again); **Add Project File...** queues other projects without opening them.

### Auto reframe for vertical

- **Tools > Auto Reframe for Vertical...** crops wide video for 9:16 (offering to switch the
  project to 1080x1920): the subject is found four times a second (a person through the Remove
  Background model, else the movement) and becomes a smooth Pan/Crop path that holds still,
  follows calmly and stays inside the picture.

### Fixed (found by test projects)

- Titles, credits and kinetic text are sized for the widest 16:9 area of the frame, so they no longer run off
  the sides of 4:3 and vertical (9:16) projects.
- 10-bit templates on a GPU encoder (NVENC, Quick Sync, AMF) use P010; HEVC 10-bit with hardware encoding
  failed with "cannot encode pixel format yuv420p10le". H.264 10-bit stays in software.
- Auto Reframe gives reversed and speed-ramped events a still crop centred on the subject instead of
  leaving them letterboxed in a vertical edit.
- The compound-sequence refusal names the event that overlaps the selection (often a crossfade at its edge).
- AI control: freehand mask points (`mask.p0x`...) can be set, a choice can be named without its explanation
  ("Off" for "Off (everywhere)"), `render` / `render_queue` refuse a path whose extension the template doesn't
  write, `add_text` says when a preset has no text, and `new_project` keeps NTSC rates (23.976 was 23.952).
- AI control, from the noughties test projects: a still picture asked onto a video track goes there (it went
  onto a new Image track at the top, moving every track index); `add_text` and `graphics_overlay` return the
  track they used, with a note when a new track was added for them, and `add_text` checks for room with its
  real length; a template is matched to the output's extension first ("MP3" for a .mp3 was the DivX AVI);
  `render` warns when the render is longer than the template's platform allows (as the Render dialog does).
- The Graphics Overlay Composer's canvas takes the project's shape. It was always 16:9, so in 4:3 and vertical
  projects pictures and text previewed at the wrong size.

## 0.5.0 (2026-10-16)

### Timeline wheel: zoom over the ruler, scroll elsewhere

- The mouse wheel zooms only over the time ruler, where the pointer becomes a magnifying glass.
  Anywhere else on the timeline the wheel scrolls the tracks up and down. Ctrl+wheel or
  Shift+wheel scrolls sideways.

### Music uploads to YouTube

- **Audio-Only YouTube (album art, 5 fps)** render template: 1080p H.264 tuned for a still
  picture at 5 fps, with AAC 384 kb/s.
- Right-click an audio track's header > **Track Listing for YouTube...** lists its events as
  `01. Name - 04:19` with names from the file names, editable before copying.

### From YouTube shows this project's downloads

- The **From YouTube** tab lists only the current project's downloads. **Show downloads from
  other projects** lists the rest of the profile's downloads, now with thumbnails (also in
  Profile Media).

## 0.2.7 (2026-10-16)

### Keyframe Editor

- A **Keyframes** tab shows every keyframe of an event (Event FX with racks, Pan/Crop, generated
  media, transitions), a track, the output or the master. The **Dope Sheet** picks keyframes by
  click or box, then moves, copies, stretches, reverses, nudges, copies and pastes them, also into
  another event. The **Graph** drags values and Bezier handles on the real curves.
- New keyframe curves: Ease In, Ease Out, Ease In/Out, Bezier (with handles), Bounce and Elastic,
  also on volume, pan and speed envelopes (no Bezier there). Smooth handles fit Bezier curves
  without overshoot. Projects stay readable by older builds, which show the new curves as Smooth.
- Controls' right-click menus offer every curve and **Edit in Keyframe Editor...**. MCP keyframes
  take `[seconds, value, curve, [x1, y1, x2, y2]]`.
- `mvp_keyframes_test` covers the curves, their file format, speed-ramp spans and every edit.
  `--devices-test` drives the editor.

### Linux AppImage and milestone offline builds

- Linux builds are also packaged as an AppImage (Qt and FFmpeg inside), smoke-tested in CI and
  attached to version releases with the tar.gz.
- The Windows offline edition is built only for milestones: run the release workflow manually
  on the version tag with "offline" ticked. Tag pushes no longer build the frozen AI engines.
- The build guide matches the release builds (Qt 6.8.3, Visual Studio 2022+, FFmpeg and AI
  helper scripts).
- `mvp_adversarial_test` writes to the temp folder by default instead of the current folder;
  `mvp_story_test` says what it needs when started without a video.

### Faster speech on NVIDIA GPUs without RVC

- The CUDA speech engine installs its own cuDNN 9.7, cuBLAS, CUDA runtime and cuFFT (hash-locked),
  so GPU narration no longer requires the 12 GB CUDA RVC engine; it needs 6 GB free to install.
  Measured: 37.7 s of narration in 7.9 s including start-up, with no CUDA Toolkit on the system.
- The voice worker prefers those libraries and falls back to CUDA RVC's.

### Fixed

- Resizing a story chapter keeps every chapter on its own clips. At 24 fps, chapter ends drifted
  1 µs off the frame grid, so later edits failed with "Chapter ranges must not overlap". Projects
  saved with the drift are healed the next time a chapter is resized.

## 0.2.6 (2026-10-14)

### Fixed

- The preview no longer crashes when its GPU renderer is recreated (for example after switching
  GPU Acceleration or Hardware Video Decoding) while titles or other drawn graphics are on the
  timeline. The OpenGL context is now released in a way Qt's per-thread paint engine can follow.

### Tests

- The `gpu` suite recreates the GPU renderer on one thread and checks that a title still draws.
- The monkey test answers menus again with Qt 6.8, where off-screen popups never become the
  active popup; menus opened from a step no longer hang the run.
- The captions check matches its documented fixture ("Welcome to Mutant Video Producer...").

## 0.2.5 (2026-10-10)

### Small Windows installer and optional AI engines

- Standard Windows installer/ZIP excludes the large speech/RVC frameworks and bundled
  model caches, with a hard size budget below 1 GiB. Native editing, rendering, captions
  and background-removal backends remain in the base distribution.
- Tools > AI Components downloads speech and RVC dependencies directly from Astral,
  PyPI and PyTorch. CPU/CUDA choices, verified pinned wheels, visible setup output,
  cancellation and repair are built in. No separate Python installation is required.
- One normal Windows setup EXE embeds the editor payload with disk spanning disabled.
- Windows setup defaults to Mutant Video Producer for its installation and Start menu
  folders, ignoring saved Montage folder names from earlier installations.
- Per-user isolated environments are shared across profiles and projects. Atomic
  activation preserves working engines on failed repairs; bundled full/offline engines
  remain supported. Existing generated media plays without installed AI engines.
- MCP ai_components exposes the same status/install flow. Tests cover invalid catalogs,
  modified interpreters, escaped active pointers, failed repair preservation, lean
  packaging without frozen workers, and real upstream speech generation.

### Cross-platform builds and media paths

- Fixed the graphics composer's Qt 6.4 string/JSON comparison that blocked Linux builds.
- Relative file imports retain absolute paths, so saving into another folder keeps media
  online. Regression checks cover image rendering, recovery and exported audio automation.
- Blank/audio-reactive generator fixtures now test their intended behaviour; headless CI
  explicitly skips unavailable GPU checks while keeping the CPU and composer assertions.
- Windows Actions builds main and publishes an installer/ZIP; Linux Actions publishes an
  Ubuntu 24.04 archive after tests. Packaged Windows AI workers are cached between builds.
- Windows FFmpeg downloads select a completed dated 8.1 build and verify its SHA-256,
  avoiding transient 404s while the publisher replaces the moving latest release.
- Bundled workers are deployed only when an executable for the target platform exists.
- Branch build downloads are stored in draft releases with SHA-256 checksums; large files
  have verified multipart reconstruction. Delivery no longer requires Actions artifact quota.
- Windows CI builds the complete app and its executed tests with bounded parallelism,
  avoiding redundant whole-program links of suites already run on Linux.

### Audio finishing and graphics workflow

- Audio Finishing measures the complete post-master mix: integrated, momentary and
  short-term loudness, loudness range, true peaks, stereo balance/correlation and silence.
  Editable targets, mix warnings, JSON reports and an undoable peak-limited master gain
  are available from Tools, the mixer and MCP.
- The graphics composer adds snapping guides, multi-layer moves, alignment/equal-gap
  distribution, keyboard nudging, saved layer/group locks and reusable font/colour brand kits.
  Layout preserves animation and supports recording keys. MCP exposes layout, lock and brand actions.
- Added regression coverage for intersample peaks, silent/invalid audio, actual mixer
  normalization, transformed/animated layouts, locks and brand styles.

### New project format and icon

- Projects now use `.mvp` and a Mutant Video Producer format identifier with a mandatory
  version. Old `.mtg` projects are unsupported, with no import or conversion path.
- Updated project dialogs, autosaves, collection, MCP, examples, tutorials and installer
  associations to the new format. Unsupported files are omitted from recent-project menus.
- Added a cyberpunk neon green and blue icon to the executable, installer and app windows.

### Product rename

- Renamed the application to Mutant Video Producer, including Windows metadata,
  installer, MCP identity, documentation, tutorials and example narration.
- Source, support and update links now point to `jeddyhhh/MutantVideoProducer`.
- Presets, profile libraries, preferences and default media/model folders are retained;
  isolated tests verify the settings migration. The project format is now superseded above.
- Command-line media imports resolve absolute paths so saving and recovery work
  when the program was started with a relative filename.

### General animation engine

- Version-2 native scenes add curved/morphing paths, arc-length following and orientation,
  parented/nested groups, cameras, masks, gradients, shadows/glow, trails and sampled motion blur.
- Character/word/line typography, reusable objects with variables, data-driven bar/line/donut
  charts, deterministic particles/repeaters and embedded audio/beat animation bindings.
- The graphics composer adds scrub/play preview, a draggable keyframe timeline, record mode,
  path control handles, group/object controls, camera/style settings, chart imports and templates.
- MCP exposes capabilities, validation, keyframe edits, audio bindings and template import/export.
  Existing version-1 graphics retain their rendering. See [Animation scenes](docs/animation-scenes.md).

### Native graphics and waveform tools

- Layer-based graphics overlay composer with broadcast frame, lower-third, information-card,
  history-timeline and blank-canvas presets. Text, shapes, lines and image layers remain editable.
- Real audio waveform generator with embedded peak envelopes, stereo lanes, colours, styles,
  progress markers and scrolling windows; source analysis has cancellable progress.
- `graphics_overlay` and `waveform_graphic` MCP tools create, inspect and edit native graphics.
  Scene/peak data survives project saves, undo and compound sequences, and renders through CPU/GPU.

### Added

- Live tab: a **Screenshot** button saves the picture on the big display as a PNG; it appears in
  the Editor's From Live tab with the recordings, ready to drag onto the timeline (it can be mapped
  to MIDI too).
- Dither / Retro Palette goes much further: 56 palettes (computers, consoles and handhelds, colour
  depths up to 15-bit, pixel-art palettes, screens and print, and adaptive palettes picked from the
  picture) and 28 ways of dithering (Bayer 2x2 to 16x16, clustered dots, halftone, lines and
  crosshatch, blue, white and gradient noise, Knoll pattern dithering, eleven error-diffusion
  kernels and Riemersma's Hilbert curve), with Strength, perceptual (OKLab) colour matching and
  animated noise. On the GPU too, with the same result.

## 0.2.0 (2026-10-10)

Mutant Video Producer is now free software under the GNU General Public License, version 3 or later (see
[LICENSE](LICENSE)). This version is about making it hard to break: it was put through thousands of
damaged files, mangled projects and random edits, and everything that went wrong is fixed.

### Changed

- The installer puts Mutant Video Producer in Program Files for all users by default (it asks for admin rights);
  "Only for me" on its first page still installs without them. Launching Mutant Video Producer at the end of the
  installer starts it as you, not as administrator.
- Sound follows the computer's default output: plugging in headphones or connecting a Bluetooth
  device while Mutant Video Producer is open moves playback there, and unplugging the device in use no longer
  leaves it silent until a restart.
- Hardware video decoding is used for H.264, HEVC, VP9 and AV1 (where it pays); older formats such
  as MPEG-2 decode in software, where a damaged file can't upset the graphics driver.
- Crash reports list where it happened, function by function (release builds keep their symbols
  apart from the download to read them with).

### Fixed

- Rendering over a file the project uses (the source video, say) replaced it; it is now refused
  with a message.
- Undo no longer keeps a full copy of the timeline for every step: on a big project (1,700 events)
  each step took 5.4 MB, so a long session could run out of memory. A step now costs about what it
  changed (0.1 MB there).
- A copy made by Ctrl+dragging an event shared its effects' memory with the original (echo tails,
  glitch history...); it gets its own.
- Trimming or overwriting an event shorter than its fades could leave a negative fade.
- A damaged or hand-edited project file is repaired as it opens: ids used twice, events without
  length, times and sizes out of range, values that aren't numbers.
- A sound that isn't a number (from an effect pushed too far) is silenced at once instead of
  silencing the track for good.
- Detect Beats and Auto Captions stop at the end of the last audio event (an event far out on the
  timeline meant hours of work, and for captions more memory than the computer has).
- Subtitle files with absurd times (more than 99 hours) and `.cube` LUTs with `nan` or `inf` are
  read safely.
- AI control: times and colours far out of range are kept within limits.
- Files sent to a running Mutant Video Producer (a double-click on a project) are limited to a sensible size.

### Tests

- `mvp_selftest harden`: damaged and odd media, thousands of mangled project files, random
  editing with full undo and redo, export edge cases, rendering on six threads at once, memory over
  time, a big project, and mangled LUT and subtitle files.
- `MutantVideoProducer --monkey-test`: thousands of random commands, keys, clicks and drags on the editor or
  (with `--live`) the Live tab, off-screen, checking the project after every step.
- The editor test also calls every AI tool with nonsense arguments, and checks that playback
  carries on when the sound output changes.

## 0.1.5 (2026-10-09)

### Added

- A welcome window, File > New with common shapes (16:9, vertical, square...), Help on This
  (Shift+F1) and Help buttons in dialogs, a system check, and a daily check for new versions.
- A Windows installer: Start menu, `.mvp` files open in Mutant Video Producer, an uninstaller.
- A user guide, 16 tutorials and example projects in the Help menu.
- Themes: View > Theme with Classic, Neon Grid, Night City, Synthwave Sunset, Terminal, Arctic and
  Studio Light.
- Find a Command (Ctrl+K).
- One Mutant Video Producer at a time: a project opened while it runs goes to the open window.
- Crash reports: the next start offers to show it or report it on GitHub.
- A Linux build (built and tested on every push).
- Media bin, History, editable shortcuts; File > Create Clip from YouTube.
- Clicking the timeline while playing jumps there and keeps playing (or, as an option, sets where
  playback starts).

### Fixed

- Thumbnails and waveforms showed another file's after a project was reopened.
- Tooltips were hard to read on Windows.

## 0.1.4 (2026-10-08)

### Added

- Captions: Auto Captions with Whisper (on the GPU where it can), SRT and WebVTT in and out.
- Remove Background (AI, on the GPU with DirectML), freehand masks, audio-reactive effects.
- A switcher and VST3 plugins on the Live tab.
- An offline download with every speech model included.

## 0.1.3 (2026-10-08)

### Added

- Editor: autosave and crash recovery, recent projects, relinking missing media, markers and
  regions, J / K / L and I / O, auto ripple, track reordering and blend modes, slip, slide and roll
  edits, Ctrl+drag copies, looping, a grid, a crossfade switch, a Properties tab with handles on the
  preview.
- Audio: scrubbing, meters and an Audio Mixer, fade curves, auto ducking.
- Picture: Curves, Color Wheels and LUTs, freeze frames, frame export, stabilisation, effect masks
  with motion tracking, proxies, video scopes.
- Beat markers and beat montages; 16 new transitions and 13 new generators.
- Live tab: 4 x 4 effect pads (locked, momentary, in sets, switched automatically), beat detection
  with tempo locking, modulation, MIDI and MIDI clock, a replay buffer, a second layer, video files
  as a source, overlays, scenes, setlists, launching on the beat or bar, streaming, a cue monitor,
  Spout and virtual camera output, portrait and square sizes, pan and zoom, three layouts.
- AI control over MCP (Claude and other assistants can edit).

## 0.1.2 (2026-10-04)

### Added

- The Live tab records desktop audio.

## 0.1.1 (2026-10-04)

The first release.

- A non-linear editor built on FFmpeg and Qt: tracks, events, video and audio effects, transitions,
  keyframes, titles and generated media, Pan/Crop, speed and speed ramps, envelopes.
- GPU rendering (OpenGL) with hardware decoding and encoding.
- An effect chain with racks; 45 glitch, retro and psychedelic effects and 128 "broken video game
  system" effects.
- The Live tab: a camera, screen or window with effects in real time, recorded into the editor.
- About 170 render templates for platforms, devices and discs.
