# Options

The **Options** menu has the settings used while editing; **Options > Preferences...** (**Ctrl+,**) has the ones you set
once: speed, autosave, startup, the Live tab's layout and updates. Settings are remembered between sessions.

## Themes

**View > Theme** changes how Mutant Video Producer looks, at once, and remembers it.

| Theme | Look |
|---|---|
| **Modern** | |
| Classic | Neutral dark grey with blue accents (the original look). |
| Neon Grid | Cyberpunk: violet-black with hot magenta and electric cyan. |
| Night City | Cyberpunk: near-black with acid yellow, red and cyan, like a heads-up display. |
| Synthwave Sunset | Deep purple with orange and pink, like an '80s poster. The theme a new install starts with. |
| Arctic | Cool blue-grey with frosty accents: calm and low-contrast for long sessions. |
| Studio Light | A light theme for daytime and bright rooms. |
| Deep Ocean | Dark sea blue with teal accents and warm gold highlights. |
| Sandstone | A warm light theme: sand and cream with terracotta accents. |
| **Retro** | |
| Terminal | Black with green phosphor text and amber highlights; monospaced type, square corners and green outlines everywhere. |
| Amber Monitor | Terminal's amber twin: an amber phosphor screen, white-hot for whatever is on. |
| DOS Blue | A text-mode program: bright blue, a grey menu bar and menus, cyan double-line boxes and yellow for whatever is on. |
| Teletext | Black with the bold primaries of a TV text page: a blue menu bar, cyan outlines and yellow for whatever is on. |
| Plasma Display | An orange gas-plasma screen, like an early portable computer, pale peach for whatever is on. |
| Home Micro | An '80s home computer: lavender type on a blue-violet screen, yellow for whatever is on. |
| Pocket LCD | A handheld game's screen: four shades of green, thick outlines. |
| Line Printer | Green-bar printer paper: black type, dashed green outlines, dark green for whatever is on. |
| Vector Arcade | White vector lines on black, like an old arcade cabinet, magenta for whatever is on. |
| **Old desktops** | |
| Ninety-Five | Like Windows 95: silver grey, raised and sunken 3D edges, navy for what's picked. |
| Luna | Like Windows XP: beige panels, a blue menu bar, rounded buttons that glow orange, green ticks. |
| Platinum | Like Mac OS 9: light grey, rounded buttons with black outlines, violet and lavender for what's picked. |
| Workbench | Like AmigaOS 1.3: blue, white, black and orange, with raised and sunken edges. |
| Workstation | Like NeXTSTEP: greys, a black menu bar, crisp raised edges, white for what's picked. |
| Tracker | Like BeOS: soft greys, with a yellow tab on whatever is open or on. |

A theme colours the window, the timeline (tracks, events, the cursor and playhead, meters), the device chain and
knobs, the Live tab's pads and scenes, and the help window. The retro themes and the old desktops also change the
type and the shape of buttons, tabs, menus, number boxes and tick boxes, with small type so more fits in the window.
The timecode clock takes the theme's colour too, unless you choose one of its own (right-click it). Your footage,
thumbnails and effect previews are never tinted, and tooltips stay black on pale yellow.

**View > Text Size** sets the size of the words everywhere: **The Theme's Own** (small for the retro themes and old
desktops, normal for the rest), **Small** (more fits in the window), **Normal** or **Large**.

## AI and Live

| Option | What it does |
|---|---|
| Allow AI Control (MCP) | Lets an AI assistant on this computer edit (see [AI Control](ai-control.md)). Off by default. |
| AI Control Setup... | The lines to paste into Claude Code, Claude Desktop or another MCP client. |
| Live Tab Layout (Preferences) | Sidebar, Stage or Compact (see [Live](live.md#the-layout)). |

## Editing

| Option | Default | What it does |
|---|---|---|
| Enable Snapping (F8) | On | Events, edges and the cursor snap to edges, markers, the cursor and the grid. Hold **Shift** while dragging to bypass it. |
| Enable Tempo Map | Off | A tempo map for this project: bars and beats on the ruler, the tempo lane, and a beat grid and snapping that follow it (120 BPM from the start until you change it). Off, the map is kept but not used (see [Tempo map](editing.md#tempo-map)). |
| Keyboard Shortcuts... | | Every command and its key (see [Keyboard Shortcuts](shortcuts.md)). |
| Automatic Crossfades | On | Overlapping events crossfade. Off: an event moved, copied, trimmed or placed over another cuts it. |
| Grid | Off | Frames, Half Seconds, Seconds or Beats; **Tempo Map** puts the edit on a tempo that can change (bars and beats on the ruler, a tempo lane: see [Tempo map](editing.md#tempo-map)); **Beat Grid Tempo (Without a Tempo Map)...** sets one steady tempo and a beat. |
| Loop Playback (Q) | Off | Plays the time selection over and over. |
| Click While Playing Jumps There | On | A click on the timeline while it plays jumps there and carries on. Off: playback carries on and the click sets where Space stops and starts next. |
| Auto Ripple (Ctrl+L) | Off | Off, Affected Tracks, or All Tracks, Markers and Regions (see [Auto ripple](editing.md#auto-ripple)). |
| Autosave (Preferences) | Every 2 minutes | Off, or every 1, 2, 5 or 10 minutes (see [Autosave](media.md#autosave-and-recovery)). |
| Audio Scrubbing | On | Hear the sound under the cursor while dragging it or stepping frames. |
| Reopen Last Project on Start (Preferences) | On | Opens the last project when Mutant Video Producer starts. |
| Director Mode in the Animation Editor (Preferences) | Off | Adds the **Director** mode to the animation editor: write a scene like a script (see [Director](animation-scenes.md#director)). |
| Check for Updates on Start (Preferences) | On | Once a day, asks GitHub whether a newer Mutant Video Producer is out (see [Updates](getting-started.md#updates)). |

## Performance

In **Options > Preferences...**, under Rendering and speed, with **Pre-render Heavy Parts in the Background** and
**Clear Pre-rendered Frames** (see [Speed](speed.md)).

| Option | Default | What it does |
|---|---|---|
| GPU Acceleration (use the graphics card) | On | The preview and renders are drawn with OpenGL 3.3: colour conversion, scaling, Pan/Crop, blending, effects and transitions run as shaders. The FFmpeg Filter effect and text drawing run on the CPU. The result is the same either way. |
| Hardware Video Decoding | On | Decodes on the graphics card: D3D11VA on Windows, VAAPI or CUDA on Linux, for H.264, HEVC (and 10-bit), VP9, AV1 and others the card supports. Anything else decodes on the CPU. |

The status bar shows what is in use, for example
`Render: GPU (NVIDIA GeForce RTX 5070) Decode: D3D11VA`.

Hardware encoders (NVIDIA NVENC, AMD AMF, Intel Quick Sync) show up as templates in
[Render As](rendering.md) when this computer can use them.

## Elsewhere

- **Help > System Check...**: what this computer can do (see [Checking your computer](getting-started.md#checking-your-computer)).
- The welcome window: **Show this window when Mutant Video Producer starts** (see [The welcome window](getting-started.md#the-welcome-window)).
- **Tools > Proxy Size** and **Tools > Make Proxies on Import**: see [Proxies](media.md#proxies).
- **File > Properties** (**Alt+Enter**): the project's frame size, frame rate and sample rate.

## Clean up disk space

**Tools > Clean Up Disk Space...** lists what Mutant Video Producer keeps on the disk, each with its size: AI engine
installs nothing uses any more (an engine installed again used to leave its last one, a few gigabytes each), the AI
engines' download cache, pre-rendered preview frames, thumbnails, stabilization analysis, proxies and crash reports.
Tick what to take away and press **Clean Up**. Nothing in your projects is touched, and everything is made again when
it's needed (proxies only when you make them again, so they start unticked).
