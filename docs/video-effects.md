# Video Effects

Every video effect in the **Video FX** list (in the **Effects** tab), by folder. For how to add, keyframe, mask and save
effects, see [Effects](effects.md). The picture-in-picture moves timed to the beat have their own list: [PiP Effects](pip-effects.md). Every number can be keyframed, and every effect can be
limited to part of the picture with a [mask](effects.md#masks).

## Colour

| Effect | What it does |
|---|---|
| Brightness and Contrast | Raises or lowers brightness, and stretches or flattens contrast. |
| Levels | Remaps the input black and white points and gamma to an output range. |
| Hue, Saturation and Lightness | Rotates hues, boosts or reduces saturation, lightens or darkens. |
| Colour Balance | Shifts red, green and blue separately in the shadows, midtones and highlights. |
| Curves | Raises or lowers the shadows, darks, midtones, lights and highlights (a smooth curve through them), then shapes red, green and blue separately. An S-curve adds contrast; lifting the shadows gives a faded film look. |
| Colour Wheels (Lift / Gamma / Gain) | Grading in three ranges: Lift moves the shadows, Gamma the midtones, Gain the highlights. Each has a brightness and a colour push (a direction on the wheel and how far). |
| LUT (.cube) | Applies a 3D (or 1D) lookup table from a `.cube` file: DaVinci Resolve, Premiere, LUT packs, or a camera's log-to-Rec.709 LUT. **Browse** picks the file; **Strength** mixes it with the original. |
| Black and White | Greyscale. |
| Sepia | Old-photo brown toning. |
| Colour Tint | Colours the picture with one tint. |
| Invert | Photographic negative. |
| Posterize | Reduces each channel to a few levels. |
| White Balance and Auto Colour | Each channel's black and white points, then a neutral colour made grey. Set by **Auto Colour** (right-click a video event > **Effects**, or **Tools > Auto Colour**), its **Auto** button, or **Pick Neutral**: then click something on the preview that should be grey or white. **Amount** tones it down. |

**Grading presets**: *S-Curve Contrast*, *Faded Film*, *Cross Process*, *Bright and Airy* (Curves);
*Teal and Orange*, *Warm Sunset*, *Cool Moonlight*, *Matrix Green* (Colour Wheels); and the chains
*Blockbuster Grade* and *Vintage Film*. Curves, Colour Wheels and LUT give the same result on the
GPU and the CPU.

## Blur & Sharpen

| Effect | What it does |
|---|---|
| Gaussian Blur | Smooth blur; horizontal and vertical can differ. |
| Sharpen | Unsharp mask: more local contrast around edges. |
| Glow | Bright areas bloom outwards. |

## Stylize

| Effect | What it does |
|---|---|
| Vignette | Darkens (or lightens) the edges of the frame. |
| Pixelate | A mosaic of large square blocks. |
| Film Grain | Random grain, optionally changing every frame. |
| ASCII Art | The picture as text characters, in colour or terminal green / amber. |
| Halftone | Printed dot screens: one ink, CMYK colour print, or RGB screen dots. |
| Neon Edges | Glowing outlines, in the picture's colours, a rainbow, or one colour. |
| Emboss | A raised relief from the picture's edges. |

## Keying & Compositing

| Effect | What it does |
|---|---|
| Chroma Keyer | Makes a colour (green or blue screen) transparent so lower tracks show through. Key colour, tolerance, softness, spill suppression, and *Show mask only* to check the key. |
| Transform (Picture in Picture) | Scales, moves, rotates and crops the picture, with an optional border. Keyframe it for animated picture-in-picture. |
| Mirror / Flip | Flips the picture horizontally and / or vertically. |
| Corner Pin | Puts the picture's four corners anywhere, in perspective: a video onto a phone, a TV or a sign. Drag the corners on its picture in the device chain. **Track Corners** follows them on the shot under the event (see [Effects](effects.md#track-corners)). |
| Remove Background (AI) | See below. |

### Remove Background (AI)

Finds the people in the picture and removes, blurs or recolours everything else, without a green
screen. It works on events, tracks and the Live tab.

- **Model**:
  - **Fast** (MediaPipe selfie segmentation): a quick person mask. **Threshold** and **Edge
    softness** shape its edge.
  - **Quality (video matting)** (RobustVideoMatting): a finer matte that follows hair and fine edges
    and stays steady on video by itself. Slower.
- **Background**: Transparent (tracks below show through), Blurred (**Background blur**), Colour
  (**Background colour**), or Show mask.
- **Steady (less flicker)**: smooths the mask over time.
- **Remove the person instead**: keeps the background and removes the people.

Both models run on the graphics card through DirectML (any DirectX 12 card), or on the CPU without
one. The blending runs in shaders on the GPU renderer.

## Advanced

**FFmpeg Filter (advanced)** runs any [FFmpeg filter chain](https://ffmpeg.org/ffmpeg-filters.html)
on the picture. Examples: `hqdn3d=4:3:6:4` (denoise), `eq=gamma=1.2:saturation=1.3`, `edgedetect`,
`unsharp=5:5:1.0`, `lenscorrection=k1=-0.2`. It always runs on the CPU.

## Glitch

Every glitch effect has a **Mix**, and an **Apply to** setting:

- **Everything**,
- **Inside box** or **Outside box** (position, size and softness can be keyframed),
- **Bright areas** or **Dark areas** (above or below the **Mask threshold**).

| Effect | What it does |
|---|---|
| Chromatic Aberration | Red and blue split apart like a cheap lens (radial, around any centre, with a falloff curve) or a misaligned signal (linear). Green can shift too; *Wobble* makes it breathe. |
| RGB Split | Shifts the red, green and blue channels independently. *Jitter* throws them around at random; edges stretch, wrap, mirror or go black. |
| Pixel Sort | Sorts runs of pixels whose brightness (or hue, or saturation) is between two thresholds, along rows or columns, by brightness, hue, saturation, R, G or B. Max run length and random breaks chop them into streaks. |
| Datamosh | Fakes deleted keyframes: the picture is pushed around by the footage's own motion, so images melt into each other. *Bloom* repeats the same motion, *Motion* pushes further, *Auto clean* restarts from a clean frame every few seconds. |
| Digital Corruption (Blocks) | Random blocks jump around, change colour or turn to static, like a corrupt stream. |
| Slice Displacement | Slices tear sideways (or up and down), with RGB fringes and colour glitches. |
| Compression Artifacts | Real DCT macroblocks of 8, 16 or 32 px: blocking, ringing and smeared colour. Corrupts any coefficient, only block colours (DC), or only detail. |
| Databend | Edits the raw colour bytes like audio: echo, reversed chunks, rotated bits, XOR, a byte shift, a wrong line length (stride), repeated chunks. |
| Bitcrush / Overflow | Fewer bits per colour (or separate R / G / B); bright colours wrap round to dark, or fold back. |
| Pixel Stretch | Smears one row or column towards the edge. Length, a sweeping line and per-line jitter. |
| Channel Swap | Rearranges the red, green and blue channels, and inverts any of them. |
| RGB Time Split | One channel shows now and the others lag a few frames behind: moving things leave colour ghosts. |
| Frame Rate Stutter | Plays at a lower frame rate; *Freeze* makes random frames stick. |
| Strobe | Flashes a colour (fixed, random or rainbow), inverts, blacks out, goes black and white, or hides the picture, with opacity and random skips. |

About 30 presets sit under the effects, for example Pixel Sort *Melting Highlights* and Databend
*Wrong Stride*. **Preset Chains > Glitch** has *Broken Stream*, *Datamosh Trip*, *Panic Attack*
and *Corrupted Tape*.

## Broken VGS

Broken Video Game Systems: a folder for each of 34 consoles and computers, with 128 glitches
modelled on how that machine's picture really breaks. Below it, **Analogue Circuit Emu** has 37
effects made in the Effect Builder that send the picture down an emulated composite video cable,
through analogue circuits, onto an old TV (see [Effect Builder](effects.md#effect-builder)). For
example:

- **NES**: dirty cartridge, blinking lockout, scroll-split errors, sprite overflow flicker.
- **Game Boy**: vertical line death, Glitch City.
- **SNES**: Mode 7 meltdown, HDMA waves.
- **PlayStation**: wobbly polygons, cracks, exploding vertices.
- **Nintendo 64**: cartridge tilt.
- **Genesis**: jailbars, CRAM dots.
- **ZX Spectrum**: attribute clash, tape loading.
- **Commodore 64**: VIC-II sparkle. **Amiga**: Guru Meditation.
- **Xbox 360**: red-ring artifacts. **PS3**: YLOD checkerboards. **Vectrex**: collapsed deflection.

The consoles: Atari 2600, Atari Jaguar, Atari Lynx, ColecoVision, Commodore 64, Commodore Amiga,
IBM PC (CGA), 3DO, Microsoft Xbox, Xbox 360, NEC TurboGrafx-16, Nintendo NES, SNES, Nintendo 64,
GameCube, Wii, Switch, Game Boy, Game Boy Color, Game Boy Advance, Nintendo DS, Virtual Boy, SNK
Neo Geo, Sega Master System, Genesis, Game Gear, Saturn, Dreamcast, Sinclair ZX Spectrum, Sony
PlayStation, PlayStation 2, PlayStation 3, PSP and Vectrex.

Each effect redraws the picture at the console's resolution, with its colours (real palettes or
bit depths, console dithering) and screen (CRT scanlines or an LCD grid).

- **Console Look**: keep the console's whole look, or leave out its resolution, or leave out both
  its resolution and its colours, to keep just the glitch.
- **Intensity**, **Speed** and **Seed** tune the damage.

## Analog & Retro

| Effect | What it does |
|---|---|
| VHS | Soft picture, colour bleeding sideways, wobble, tape noise, dropouts and head-switching noise. |
| VHS Tracking Error | A band of torn, noisy picture rolling through the frame. |
| CRT Monitor | Curved glass, scanlines, a phosphor mask and dark corners. |
| NTSC Composite | Dot crawl, rainbow fringes on fine detail and blurred colour, from a real NTSC encode and decode. |
| TV Static | Snow, rolling hum bars and bands of lost signal. |
| Sync Wobble / Rolling | Lines wobble sideways and the picture rolls vertically. |
| Interlacing | Combing on motion, shifted fields or doubled lines. |
| Old Film | Scratches, dust, flicker, gate weave, grain, sepia and vignetting. |
| Ghosting | Faint repeated copies to the side, like multipath reception. |
| Dither / Retro Palette | The picture in a limited palette (56: computers, consoles, pixel art, colour depths, or colours picked from the picture) with one of 28 ways of dithering. See below. |

### Dither / Retro Palette

Reduces the picture to a palette, the way old computers, consoles and printers had to, and hides
the steps with a pattern of dots.

- **Palette**:
  - *PC*: CGA (each of its four-colour modes), EGA (16, and all 64), Windows (16 and 20),
    Macintosh II, RISC OS.
  - *Home computers*: Commodore 64 (three versions of its colours), ZX Spectrum, Amstrad CPC (27),
    MSX / ColecoVision, Apple II (hi-res), Amiga Workbench 1.3 and 2.0, Teletext / BBC.
  - *Consoles and handhelds*: NES, Game Boy (original, Pocket, and four popular tints), Virtual Boy,
    Nokia 3310, PICO-8, Sweetie 16 (TIC-80).
  - *Colour depths*: Web-safe (216), 9-bit (512: Atari ST, Mega Drive), 12-bit (4,096: Amiga, Game
    Gear), 15-bit (32,768: SNES, Game Boy Advance).
  - *Pixel art*: DawnBringer 16 and 32, Endesga 32, Vaporwave.
  - *Screens, print and moods*: black & white, 4, 8 or 16 greys, sepia, green and amber monitor
    screens, Risograph, CMYK print, Neon night.
  - *Adaptive*: 2, 4, 8, 16, 32 or 64 colours picked from the picture itself (each frame).
- **Dithering**:
  - *None*: each pixel the nearest colour (flat areas, banding).
  - *Ordered*: Bayer 2x2, 4x4, 8x8 and 16x16 (the classic cross-hatched look); clustered dots 4x4
    and 8x8 and a 45° halftone (like newspaper print); horizontal, vertical and diagonal lines and
    crosshatch (engraving-like).
  - *Noise*: blue noise (even, with no visible pattern: the most natural look), white noise (grainy)
    and interleaved gradient noise.
  - *Pattern (Knoll)*: mixes several palette colours in a fixed pattern; good with small palettes.
  - *Error diffusion*: Floyd-Steinberg, false Floyd-Steinberg, Jarvis-Judice-Ninke, Stucki,
    Burkes, Sierra, Sierra two-row, Sierra Lite, Atkinson (the original Macintosh look: higher
    contrast), Shiau-Fan and Shiau-Fan 2. Each passes what one pixel gets wrong to the pixels after
    it, so details and gradients come through.
  - *Riemersma*: error diffusion along a Hilbert curve, so no direction shows (this one is worked
    out on the CPU even with GPU rendering on).
- **Pixel size**: how big each dot is.
- **Strength**: how much dithering (0 = none, 1 = normal, 2 = double).
- **Match colours**: by weighted RGB (the classic way), or *perceptually* (OKLab), which keeps
  hues truer with odd palettes. (Error diffusion always matches by RGB.)
- **Animate noise**: the noise patterns move every frame, for a living, film-like grain.

## Psychedelic & Distort

| Effect | What it does |
|---|---|
| Kaleidoscope | Mirrored wedges around a centre; *Spin* animates it. |
| Mirror Symmetry | Reflects one half (or quarter) onto the other. |
| Wave Warp | Sine-wave distortion that can flow over time. |
| Twirl | Swirls the picture round a centre. |
| Ripple | Circular ripples from a point, like a drop in water. |
| Lens Distortion / Fisheye | Barrel (fisheye) or pincushion distortion. |
| Polar Coordinates | Wraps the picture into a circle, or unwraps a circle into a strip. |
| Tile / Repeat | Repeats the picture in a grid, optionally mirrored and scrolling. |
| Zoom / Spin Blur | Blurs towards or round a centre. |
| Melt | Bright parts drip and run in waves. |
| Camera Shake | Smooth random handheld shake, with a little zoom to hide the edges. |
| Trails / Echo | Each frame leaves a fading trail: light painting, motion echo, neon or dark trails. |
| Video Feedback | The previous output, zoomed, rotated and hue-shifted, under the picture: infinite tunnels. |
| Slit Scan / Time Displacement | Each line comes from a different moment: moving things stretch through time. |
| Psychedelic Colours | Cycling rainbow hues that shift with brightness and position. |
| Thermal / Gradient Map | Maps brightness to a gradient: thermal camera, night vision, infrared, acid. |
| Solarize | Inverts the tones above a threshold. |

Animated effects are seeded from the frame number, so every render is identical. The effects that
build on earlier frames (trails, feedback, datamosh, slit scan) start over after a jump in time.

## 3D

**Video FX > 3D**: 200 effects that put the picture into a small 3D scene drawn by the
[3D renderer](animation-scenes.md#3d-ps1-and-n64-style): on shapes, on cards that move, in little rooms and game
worlds, or broken into tiles and strips, plus wilder ones: mind-benders (Trippy), things hitting it (Chaos), whole
little worlds round it (Worlds), ways of smashing it up (Shatter) and little arcade games (Arcade). Each has **Console** (PS1: wobbling textures, no depth buffer; N64: steady and
smooth; HD: the project's own resolution, full-size smooth textures and full colour), **Lines** (the PS1 and N64 3D's
resolution, 96-480; HD doesn't use it) and **Behind it** (black, or what's on the tracks below). Their moves are timed
in beats from the [tempo map](editing.md#tempo-map) (120 BPM without one), so they land on the beat. The GPU renderer
draws them on the GPU.

### Shapes

| Effect | What it does |
|---|---|
| 3D Spinning Cube | The picture on every side of a turning box. |
| 3D Globe Wrap | The picture wrapped round a turning ball. |
| 3D Drum | The picture wrapped round a turning drum. |
| 3D Cone | The picture wrapped round a spinning cone. |
| 3D Pyramid | The picture on the sides of a turning pyramid. |
| 3D Prism | The picture on the three sides of a prism that turns a side on the beat. |
| 3D Unfold | The picture on an open box whose sides fold up and flatten out again with the beat. |
| 3D Tube Ride | Flying down a spinning tube lined with the picture. |
| 3D Ring of Screens | Copies of the picture on screens all round you, turning past. |
| 3D Planetarium | The picture on the inside of a dome over you; the view turns slowly round it. |
| 3D Diamond | The picture on a turning diamond: two pyramids base to base. |
| 3D Hex Prism | The picture wrapped round a turning six-sided column. |
| 3D Box Stack | The picture in three stacked boxes that each turn a quarter on the beat, one after another. |
| 3D Twin Globes | Two balls wrapped in the picture circle each other, turning. |
| 3D Ringed Planet | The picture wrapped round a planet with a tilted ring of rocks going round it. |
| 3D Hand Fan | The picture in strips fanned out like a hand fan that snaps open and shut on the beat. |
| 3D Spinning Top | The picture on a spinning top that wobbles round as it spins. |
| 3D Crystal Cluster | The picture on a cluster of tall crystals that turns slowly and glints on the beat. |
| 3D Cube Cluster | A block of 27 little cubes wrapped in the picture that bursts apart on the beat and pulls back together. |
| 3D Open Book | The picture across the two pages of an open book; a page flips over on the beat. |

### Moves

| Effect | What it does |
|---|---|
| 3D Tilt Sway | The picture tilts and sways gently in 3D. |
| 3D Flip on the Beat | The picture flips over on the beat. |
| 3D Spin | The picture spins round and round. |
| 3D Flag Wave | The picture ripples like a flag on a pole. |
| 3D Page Curl | The picture curls up from the bottom like a page lifting, and lies flat again. |
| 3D Float | The picture floats and drifts over the ground, its shadow under it. |
| 3D Orbit | The camera circles round the picture. |
| 3D Dolly Zoom | The picture stays the same size while the camera rushes in and the world behind it stretches. |
| 3D Slow Tumble | The picture tumbles slowly round every way. |
| 3D Beat Bounce | The picture jumps out towards you on the beat and settles back. |
| 3D Lay Back | The picture leans back into the distance, as if lying on the floor ahead. |
| 3D Pendulum | The picture hangs on a rod from above and swings like a pendulum, a swing to each side every few beats. |
| 3D Jelly | The picture squashes and stretches on the beat and wobbles like jelly. |
| 3D Coin Toss | The picture is tossed up spinning like a coin and lands back in place on the beat. |
| 3D Beat Push | The picture punches out towards you on every beat, tipping one way then the other. |
| 3D Earthquake | The view shakes and the picture rattles in 3D on every beat. |
| 3D Drift Away | The picture floats off into the distance and comes back, turning gently, once every few bars. |
| 3D Seesaw | The picture tips left and right on a seesaw, landing on each beat. |
| 3D Boomerang | The picture is thrown out on a curve, spinning, and comes back to land on the beat. |
| 3D Corkscrew | The picture corkscrews away from you and back again, spinning as it goes. |
| 3D Rollercoaster | The view rides a rollercoaster track round the picture, dipping and banking. |

### Scenes

| Effect | What it does |
|---|---|
| 3D TV Room | The picture on a TV in a little room, the camera drifting. |
| 3D Cinema | The picture on a big screen seen from the back of a dark cinema, over rows of seats. |
| 3D City Billboard | The picture on a big billboard over a low-poly city street; the camera glides by. |
| 3D Gallery | Copies of the picture hang framed on a gallery wall; the camera walks past them. |
| 3D Mirror Floor | The picture standing on a dark shiny floor, reflected in it. |
| 3D Water Reflection | The picture over still water, its reflection rippling below. |
| 3D Phone | The middle of the picture on an upright phone screen, turning gently. |
| 3D Laptop | The picture on the screen of a laptop that turns slowly on the desk. |
| 3D On the Table | The picture as a photo lying on a table, the camera circling over it. |
| 3D Space Screen | The picture on a panel drifting in space, a planet and stars behind. |
| 3D Stage | The picture on a screen at the back of a stage, coloured spotlights sweeping in time. |
| 3D Snow Globe | The picture inside a snow globe, snow swirling round it and shaken up on the beat. |
| 3D Drive-in | The picture on the screen of a drive-in cinema at night, over rows of parked cars under the stars. |
| 3D Aquarium | The picture is the back of a fish tank: little fish swim past and bubbles rise. |
| 3D Stadium Screen | The picture on a giant screen over a stadium crowd that jumps on the beat. |
| 3D TV Shop | The picture on a row of TVs in a shop window, the camera walking past. |
| 3D Easel | The picture as a painting on a wooden easel in a studio, the camera circling slowly. |
| 3D Train Window | The picture rushes past outside the windows of a moving train carriage. |
| 3D Disco | The picture on the wall of a disco: a mirror ball spins and the dance floor lights up on the beat. |
| 3D Polaroids | Instant photos of the picture drop onto a table one by one on the beat and pile up. |
| 3D Control Room | The picture on a wall of monitors in a control room; a desk of buttons blinks on the beat. |
| 3D Hall of Mirrors | Inside a six-sided room with the picture on every wall; the view turns round it. |

### Breakups

| Effect | What it does |
|---|---|
| 3D Floating Tiles | The picture in tiles that drift gently back and forth in depth. |
| 3D Burst on the Beat | The picture bursts into tiles on the beat that fly back together. |
| 3D Turning Strips | The picture in upright strips that each turn right round in a wave, landing on the beat. |
| 3D Turning Slats | The picture in level slats that roll right over one after another, landing on the beat. |
| 3D Brightness Relief | The picture as a wall of blocks, the bright parts standing out further, pulsing on the beat. |
| 3D Steps | The picture in level bands set back one behind another like steps, seen from the side. |
| 3D Shuffle | The picture in tiles that hop to new places on the beat, then hop home. |
| 3D Accordion | The picture folds up like a paper fan in upright pleats, then opens out again. |
| 3D Spiral | The picture in upright strips wound round a turning spiral. |
| 3D Spinning Blocks | The picture as blocks that each spin a quarter turn in a wave, landing on the beat. |
| 3D Ripple Tiles | Ripples run out from the middle through the picture's tiles on every beat. |
| 3D Wave Strips | The picture in level strips that roll in and out of depth like a wave. |
| 3D Tile Rain | Tiles of the picture keep falling out and dropping back into place from above. |
| 3D Cube Wave | The picture on a grid of cubes that roll over a quarter turn in a wave from corner to corner. |
| 3D Checker Flip | Every other tile flips over on one beat, the rest on the next, like a chequerboard. |
| 3D Parallax Layers | Copies of the picture at three depths sway past each other, the far ones darker. |
| 3D Depth Mosaic | The picture's tiles sit at different depths and breathe in and out with the beat. |
| 3D Sliding Puzzle | The picture as a sliding tile puzzle with one gap: a tile slides into it on every beat. |
| 3D Bead Curtain | The picture in hanging strips like a bead curtain that something brushes through every bar. |
| 3D Pop-out Blocks | On every beat a few blocks of the picture pop out towards you and sink back. |

### Games

| Effect | What it does |
|---|---|
| 3D Arcade Screen | The picture on the screen of an arcade cabinet that sways; its joystick and buttons go on the beat. |
| 3D Handheld | The picture on the screen of a chunky handheld games console, its buttons pressed on the beat. |
| 3D Endless Corridor | The picture on the walls, floor and ceiling of a corridor rushing towards you. |
| 3D Roadside | Driving down a race track past copies of the picture on billboards. |
| 3D Tiny Planet | The picture wrapped round a little low-poly planet with a ring and a moon going round. |
| 3D Dungeon | A step a beat down a torch-lit stone corridor hung with paintings of the picture. |
| 3D Game Menu | The picture on a tilted panel beside a game menu whose highlight moves down a line on the beat. |
| 3D Maze Walk | The view walks down maze corridors whose walls are the picture, turning at each corner. |
| 3D Platformer | The picture as the far backdrop of a side-scrolling platform game: blocks scroll by and a little hero hops on the beat. |
| 3D Bowling | The picture above the end of a bowling lane; a ball rolls down and knocks the pins flying every few beats. |
| 3D Character Select | Copies of the picture stand round a turning podium; the next one comes to the front on the beat. |
| 3D Arena | The picture on a giant screen over a chequered arena ringed with pillars; the view circles. |
| 3D Mine Cart | A mine cart ride down a tunnel, rattling along the rails towards the picture at the far end. |
| 3D Star Flight | Flying through a field of stars towards the picture hanging in space, banking on the beat. |
| 3D Loading Screen | The picture on a cube spinning over a progress bar that fills up every few bars. |
| 3D Pinball Table | The picture is the playfield of a tilted pinball table: the ball races about and the flippers flick on the beat. |
| 3D Race Track | The picture on a big screen beside a race track as little cars race round past the view. |

### Trippy

| Effect | What it does |
|---|---|
| 3D Kaleidoscope Tunnel | You fly down a six-sided tunnel lined with the picture, each ring turned a little further than the last. |
| 3D Droste Zoom | The picture holds a smaller copy of itself, which holds another: the view zooms in for ever, turning. |
| 3D Hypno Spiral | Copies of the picture stream out along a turning spiral, growing as they go. |
| 3D Chrome Ball | A mirror ball of chrome reflects the picture, swelling on the beat over a polished floor. |
| 3D Melt | The picture melts: its strips sag and drip down, then it snaps back whole. |
| 3D Wormhole | You ride a bending eight-sided tube lined with the picture, its rings shifting colour. |
| 3D Fractal Cubes | A cube of the picture with smaller cubes at its corners, and smaller ones at theirs, breathing on the beat. |
| 3D Lava Lamp | Blobs of the picture rise and sink slowly in a glowing lava lamp. |
| 3D Double Helix | Copies of the picture climb two twisting strands joined by glowing rungs, like DNA. |
| 3D Hypercube | A four-dimensional cube turning through itself: its corners are the picture, its edges glow. |
| 3D Ghost Trail | The picture loops round in 3D trailing fading ghosts of itself. |
| 3D Gravity Well | The picture is a rubber sheet: a well pulls its middle down on every beat and lets it spring back. |
| 3D Synthwave | A neon grid rolls towards you under purple mountains, the picture as a striped sun on the horizon. |
| 3D Möbius Strip | The picture runs round a twisted loop with only one side, turning slowly. |
| 3D Donut | The picture wrapped all the way round a turning ring doughnut. |
| 3D Endless Stairs | Steps of the picture wind down a spiral well for ever, the view looking down as they turn. |
| 3D Eyeballs | Two big eyeballs with the picture as their irises dart about, looking somewhere new on every beat. |
| 3D Atom | The picture is the nucleus of an atom: copies of it whizz round on three tilted orbits. |
| 3D Zoetrope | The picture round the inside of a spinning drum, glimpsed through its slits like an old moving-picture toy. |
| 3D Infinity Mirror | The picture between two mirrors: copies of it run back for ever inside a ring of coloured lights. |

### Chaos

| Effect | What it does |
|---|---|
| 3D Tornado | The picture spins in the eye of a tornado while torn-off copies of it whirl up the funnel. |
| 3D Ricochet | The picture bounces off the walls, floor and ceiling of a box, flipping each time it hits. |
| 3D Slam | The picture drops from the sky and slams down on the beat, squashing flat as the view shakes and dust flies. |
| 3D Rotor | Four copies of the picture are the blades of a rotor that spins up and lifts off. |
| 3D Washing Machine | The picture tumbles round and round behind the round glass door of a washing machine. |
| 3D Card Flurry | On every beat a burst of copies of the picture flies out in all directions, spinning, and falls away. |
| 3D Rocket | The picture is painted on a rocket that loops the loop through the stars, flames roaring. |
| 3D Yo-yo | The picture on both sides of a yo-yo that spins down its string and climbs back up on the beat. |
| 3D Gyroscope | The picture spins at the heart of a gyroscope whose three golden rings turn every which way. |
| 3D Dice Throw | The picture on a die thrown across a table: it bounces, tumbles and lands on the beat. |
| 3D Wrecking Ball | A wrecking ball swings in and smacks the picture, which spins away and comes back for more. |
| 3D Trampoline | The picture bounces on a trampoline, higher each beat, flipping over at the top. |
| 3D Clone Army | Rows and rows of copies of the picture march towards you, bobbing on every beat. |
| 3D Vortex Drain | Copies of the picture swirl faster and faster round a plughole and down it. |
| 3D Jackhammer | The picture rattles like a jackhammer, hardest on the beat, its shudders leaving ghosts. |
| 3D Barrel Roll | The picture flies across the sky doing barrel rolls, leaving a sparkling trail. |
| 3D Slingshot | The picture is pulled back in a slingshot, let go to fly past you, then glides back into place. |
| 3D Juggle | Three copies of the picture are juggled in arcs above a pair of hands, spinning as they fly. |
| 3D Spin Cycle | The picture spins faster and faster, a blur of ghosts, and stops dead on the beat. |
| 3D Teleport Glitch | On each beat the picture glitches out and teleports somewhere new in 3D, sliced and shifted for a moment. |

### Worlds

| Effect | What it does |
|---|---|
| 3D Stormy Sea | The picture on a sign lashed to a raft, pitching on a mirror-black sea in a lightning storm. |
| 3D Blizzard | The picture on a wooden sign in a snowy waste, snow blowing sideways past it. |
| 3D Volcano | The picture on a screen at the foot of an erupting volcano that throws out glowing rocks on every beat. |
| 3D Desert Mirage | The picture shimmers in the heat above the desert sand, mirrored in the haze below it. |
| 3D Deep Sea | The picture glows on a screen sunk on the sea floor, light rays shafting down and specks drifting up. |
| 3D Space Station | The picture on the hub of a ring-shaped space station turning slowly above a blue planet. |
| 3D Jungle Temple | The picture in the doorway at the top of a stepped temple in a rainy jungle, torches flickering. |
| 3D Neon City | You fly low down a street of dark towers with glowing windows towards the picture on a giant screen. |
| 3D Haunted House | The picture in the window of a haunted house on a foggy night: ghosts drift round it and lightning flashes on the beat. |
| 3D Rave Lasers | The picture on the big screen of a rave: lasers sweep over a crowd that jumps on every beat. |
| 3D Campfire | The picture on the side of a tent by a crackling campfire at night, sparks rising. |
| 3D Northern Lights | The picture is the northern lights: a ribbon of it ripples across a starry arctic sky. |
| 3D Moon Landing | On the grey moon, by a lander, a flag of the picture ripples while the Earth hangs in the black sky. |
| 3D Rainy Window | The picture is out in the rain, seen from a warm room through a streaming window. |
| 3D Lighthouse | A lighthouse's beam sweeps the night sea; the picture is the sail of a ship going by. |
| 3D Cave Painting | The picture painted on a cave wall, lit by a flickering torch as the view creeps closer. |
| 3D Sunset Beach | The picture is the sun, sinking into a mirror-calm sea between two palm trees and rising again. |
| 3D Forest Path | You walk down a forest path under falling leaves towards the picture hung between the trees. |
| 3D Swamp | The picture stands on a raft in a misty swamp, reflected in the black water, fireflies drifting. |
| 3D Sky Dive | You fall through the clouds beside the picture, which tumbles and flaps in the wind high above the fields. |

### Shatter

| Effect | What it does |
|---|---|
| 3D Explode | The picture blows apart into spinning tiles on the beat and pulls itself back together. |
| 3D Glass Smash | The picture shatters like glass on the beat: the pieces drop and tumble away, and it's whole again for the next hit. |
| 3D Tile Vortex | The tiles of the picture swirl round its middle like water down a drain, the middle turning most, then unwind. |
| 3D Magnet | An invisible magnet circles the picture, dragging its tiles after it, hardest on the beat. |
| 3D Domino Wall | The picture in tall strips that topple back one after another like dominoes, then stand up again. |
| 3D Sand Blow | The picture turns to sand and blows away to the right in a swirl, then blows back together. |
| 3D Piano Keys | The picture in strips that press down like piano keys as the beat plays them. |
| 3D Spin Rings | The picture in square rings, one inside another, that each turn round on the beat, some one way, some the other. |
| 3D Unfold Box | The picture cut out like a box's net folds itself up into a box that turns round, then lays itself flat again. |
| 3D Zigzag Fold | The picture folds up in a zigzag like a paper fan on the beat and opens out again. |
| 3D Equalizer Wall | The picture in tiles whose columns jump out like the bars of a graphic equalizer to the beat. |
| 3D Jigsaw Scatter | The picture's pieces lie scattered round the room and fly in one by one to put it together, then scatter again. |
| 3D Tile Swap | Neighbouring tiles of the picture leapfrog over each other on every beat and back on the next. |
| 3D Orbiting Tiles | The picture's tiles lift off and go into orbit round its middle, the outer ones slowest, then settle back. |
| 3D Waterfall | The picture pours down in columns like a waterfall, each column falling at its own speed and spilling over the edge. |
| 3D Tumble Blocks | The picture on blocks that roll over a quarter turn in a wave across it on every beat. |
| 3D Exploded View | The picture's tiles spread out in depth like an exploded diagram as the view swings round them. |
| 3D Staircase | The picture's strips step back into a staircase you look down, then fall flat again. |
| 3D Spin Tiles | Every tile of the picture flips round on its own in a rolling wave, the picture on both sides. |
| 3D Black Hole | A black hole opens in the middle of the picture and sucks its tiles in, spiralling, then spits them back out. |

### Arcade

| Effect | What it does |
|---|---|
| 3D Alien Wave | Rows of blocky aliens step across the picture on the beat while a little ship below zaps them. |
| 3D Brick Breaker | The picture is a wall of bricks: a ball bounces about knocking them out one by one, and the wall comes back. |
| 3D Endless Runner | A blocky runner races down a corridor paved with the picture, jumping the obstacles on the beat. |
| 3D Shooting Gallery | Targets of the picture slide past in rows and get knocked flat on the beat, then pop back up. |
| 3D Versus Fight | Two blocky fighters trade punches on the beat in front of the picture, their health bars draining. |
| 3D Falling Blocks | Blocks of four cubes wrapped in the picture fall into a well and stack up, a new one every bar. |
| 3D Claw Machine | In a glass arcade cabinet a claw drops onto a pile of picture cubes, grabs one and lifts it out. |
| 3D Whack-a-Mole | Moles with the picture for a face pop up out of holes on the beat and a mallet comes down on them. |
| 3D Dogfight | Two little planes chase each other in loops round the picture, tracer fire flying. |
| 3D Boss Battle | The picture is the face of a giant boss block that bobs and fires at you, its health bar dropping with every beat. |
| 3D Tower Climb | The view spirals up round a tall tower hung with the picture, past platforms jutting out of it. |
| 3D Snake | A snake of cubes slithers across the picture laid out like a game board and gulps an apple on the beat. |
| 3D Paddle Ball | The picture is the table of a 3D bat-and-ball game: the ball flies end to end on the beat between two bats. |
| 3D Plinko | Balls drop through a board of pegs over the picture, bouncing left and right down into the slots. |
| 3D Half Pipe | A blocky skater rides back and forth in a half pipe lined with the picture, flipping at the top of each side. |
| 3D Mini Golf | A golf ball rolls a curving path across the picture laid out as a green and drops into the hole on the beat. |
| 3D Level Up | The picture spins up as a gauge fills beside it, and bursts out in stars at the top of every bar. |
| 3D Treasure Chest | A treasure chest bursts open on the beat and the picture rises out of it spinning, with gold coins flying. |
| 3D Bullet Hell | The picture is the boss at the top, spraying spirals of glowing bullets at a little ship that weaves through them. |
| 3D Penalty Kick | A ball is booted at a goal whose net is the picture; the keeper dives the wrong way and it hits the back of the net on the beat. |

## Retro Shaders (screen shaders)

The screen shaders RetroArch uses (libretro's GLSL collection): CRT screens with curvature, scanlines
and shadow masks, arcade and consumer TVs, handheld LCDs (Game Boy, GBA, DS, PSP), NTSC and VHS
signal looks, and the pixel-art upscalers (xBR, ScaleFX, HQx...), over 600 presets in all.

- **Tools > Get Screen Shaders (RetroArch's)...** downloads them from GitHub (about 30 MB) into the
  app data folder. They are not part of Mutant Video Producer: each is under its own licence (GPL,
  MIT, public domain...), written at the top of its file. Run it again to get the newest ones.
- Then they are effects under **Video FX > Retro Shaders**, in the same folders as RetroArch's
  (crt, handheld, ntsc, vhs, xbr...), and in the device chain's **Add > Retro Shaders**. A preset's
  settings (its *#pragma parameter*s) are knobs, starting at the preset's values.
- **Picture fed in**: the shaders draw a scanline, a pixel or a phosphor per line of the picture they
  get, as from an old console. It starts at **240 lines**; **144** and **160** suit the handheld ones
  (Game Boy, GBA), **As it is** gives the project's own lines.
- They run on the **GPU renderer** (the preview, renders, the Live tab), each pass as RetroArch runs it:
  sizes by source, viewport or pixels, float and sRGB passes, the frames before, lookup textures,
  aliases. The CPU renderer leaves the picture as it is.
- The picture is put on black first, so transparent parts come out black.

## Video scopes

The **Scopes** button over the preview (**Ctrl+Alt+S**) shows a scope beside the preview, live
while playing:

- **Waveform**: the brightness of each column, 0-100%.
- **RGB Parade**: the same for red, green and blue side by side.
- **Vectorscope**: hue and saturation, with the 75% colour-bar targets and the skin tone line.
- **Histogram**.

Use the *Colour bars (SMPTE)* generator to check them: each bar lands on its vectorscope target.

## Try it

- [Colour Grading and Scopes](tutorials/05-colour-grading.md)
- [Glitch and Retro Looks](tutorials/06-glitch-and-retro.md)
- [Masks, Stabilising and Removing Backgrounds](tutorials/12-masks-stabilize-background.md)
