# Mutant Video Producer

<p align="center">
  <img src="data/mvp-icon.png" alt="Mutant Video Producer icon" width="160">
</p>

<p align="center"><b>A free video editor, a live visuals rig and an effects lab in one program.</b></p>

<p align="center">
  <a href="#download">Download</a> ·
  <a href="docs/README.md">User Guide</a> ·
  <a href="docs/tutorials/README.md">Tutorials</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

![Nine of MVP's effects on frames from Snowbank, a cartoon series made in MVP](docs/screenshots/readme/effects-gallery.jpg)

**Mutant Video Producer** (MVP) is one program for the whole job: cut the film, mix the sound, play it live through
effects, and send it out the door. It runs on **Windows and Linux**, it's **free software** (GPL v3), and there are
no accounts, watermarks or subscriptions. AI tools are optional, and they run on your own computer.

<table>
  <tr>
    <td align="center"><b><a href="#edit">Editor</a></b><br>Cut, grade, animate, caption and mix</td>
    <td align="center"><b><a href="#live">Live</a></b><br>Cameras, screens and clips through effect pads, on the beat</td>
    <td align="center"><b><a href="#deliver">Deliver</a></b><br>Check it, render every version, publish</td>
  </tr>
</table>

![Six frames from Below the Tideline, a ten-minute documentary made in MVP](docs/screenshots/readme/made-in-mvp.jpg)

<p align="center"><sub>Frames from <i>Below the Tideline</i>, a ten-minute ocean documentary edited, animated,
narrated, captioned, mixed and delivered in MVP. Every picture below comes from the same project.</sub></p>

---

## Edit

![The Editor: Below the Tideline's chapters, captions, cameras and montage on the timeline](docs/screenshots/readme/editor.png)

A multitrack timeline that keeps up with you, from the first rough cut to the last frame-accurate trim.

- **Cut fast**: trim, split, slip, slide, roll and ripple; groups, markers, regions and chapters; undo for
  everything and autosave with crash recovery.
- **Cut smart**: **Edit by Transcript** (delete words, the video follows), **Remove Silences**, split at scene
  changes, **Detect Beats** and **Make Beat Montage**, **Auto Reframe for Vertical** and **Director's Dice** for a
  fresh take on a sequence.
- **Any footage**: proxies for heavy 4K, HEVC and 10-bit files, **Create Clip from YouTube**, multicam, speed ramps,
  freeze frames and reverse. Files show as icons, a list, details or tiles, and **Open in Explorer** is a right-click
  away.
- **Keyframe anything**: every setting animates, with a dope sheet and a curve graph (bezier, bounce, elastic...).

### Titles and animation

![The animation Director: a scene written as a script, played on the stage, its beats on a board](docs/screenshots/readme/animation.png)

Titles, lower thirds, kinetic captions, charts, and whole **animation scenes**. In the **Director**, write the scene
like a screenplay (`SET: Mission control`, `GUS walks in and waves.`, `GUS (excited): We have liftoff!`,
`CAMERA: close on Mara`) and it's built for you: characters, sets and props from the library, their moves and faces,
voices with lip sync, and a camera that cuts to whoever is talking. Click a character on the stage for what they can do,
and drag the beats about on the board. The **Expert** mode has every layer, keyframe and setting. See
[Animation Scenes](docs/animation-scenes.md).

### Sound

<table>
  <tr>
    <td><img src="docs/screenshots/readme/mixer.png" alt="The Audio Mixer: four tracks and the master fader" width="420"></td>
    <td><img src="docs/screenshots/readme/vst3.png" alt="Two VST3 plugins on an event, each with Open Plugin Window" width="420"></td>
  </tr>
</table>

- **The Mixer**: faders, pan, mute, solo and meters for every track, a master fader, and **auto ducking** that turns
  the music down under the voices.
- **Effects**: EQ, compressor, true-peak limiter, reverb, delay, pitch, noise reduction and de-reverb, and your own
  **VST3 plugins**, each with an **Open Plugin Window** button. **Separate Stems** pulls a voice out of a song.
- **Voices**: record a voice-over, generate speech on your own computer, convert it with **RVC**, and direct whole
  scripts in the **Narration Studio** with alternate takes.
- **Captions**: **Auto Captions** with Whisper, translation, speakers, SRT and WebVTT in and out, and subtitle tracks
  in the render.
- **Audio Finishing** measures loudness and true peak, then sets a safe level for YouTube, podcasts or broadcast.
- A built-in library of free (CC0) sound effects: whooshes, hits, booms, footsteps and more.

---

## Effects

![An event's effects (a LUT, brightness and contrast, and a glow) with the waveform scope](docs/screenshots/readme/effects.png)

Effects stack in a **device chain** on an event, a track, the whole output or the Live picture: reorder them, switch
them off, save them as presets, and run chains side by side in **racks**. Masks, motion tracking and rotoscoping keep
an effect where you want it, and the scopes (waveform, vectorscope, histogram, parade) tell you the truth.

- **Grade and fix**: curves, wheels, LUTs, colour match, keying, **AI Remove Background**, blur, sharpen,
  stabilisation and 27 transitions.
- **Analog and retro**: VHS, CRT, film, dithering, palettes and libretro screen shaders.
- **Glitch and psychedelic**: pixel sorting, datamosh, feedback, kaleidoscopes, melts and warps.
- **Broken VGS**: 125 ways for 34 games consoles and computers to fail on screen.
- **Analogue Circuit Emu**: 37 effects that turn the picture into a real composite video signal and push it through
  emulated circuits onto an emulated TV that rolls, tears and ghosts like the real thing.

### Build your own

![The Effect Builder: Kaleido Transmission's nodes, the example clip and the live result](docs/screenshots/readme/effect-builder.png)

The **Effect Builder** wires effects together from **266 nodes** (blends, keys, masks, channels, displacement,
feedback, generators, every effect in the program and a full composite-signal toolkit) while the result plays live.
Tick **Show on effect** on any setting to expose it, save it, and it's in every effect menu, on the timeline and on
the Live pads. It all runs on the graphics card. See [Effect Builder](docs/effects.md#effect-builder).

---

## Live

![The Live tab: the isopod clip through the pads, with the pad sequencer playing](docs/screenshots/readme/live.jpg)

**Live** turns MVP into a visuals rig for a gig, a stream or a recording.

- **16 effect pads** on the keyboard or MIDI, with crossfades, momentary pads, launch on the beat, pad sets, scenes
  and setlists.
- **A pad sequencer**: a looping piano roll that plays the pads in time with a tapped tempo, the music's beats,
  MIDI clock or Ableton Link.
- **Sources**: cameras, capture cards, screens, windows and video files, a five-input **switcher**, and four
  **layers** for picture-in-picture, text, titles and graphics, with their own **Cut** and **Auto** buttons.
- **Out**: record with a replay buffer, **Go Live** to Twitch, YouTube or any RTMP server (a lost source shows a test
  pattern while the stream stays up), go full screen on another display, or send it to OBS with Spout or the
  virtual camera.

See [Live](docs/live.md).

---

## Deliver

![The Deliver tab: chapters, checks, two YouTube outputs and the publish pack](docs/screenshots/readme/deliver.png)

**Deliver** looks over the finished edit (missing media, loudness, chapters, captions, length limits), renders every
version you need in one go, and writes the publish pack: title, description with chapters, tags, thumbnail and
captions. **Render As** has templates for YouTube, social video, editing formats, GIFs, image sequences and audio,
with GPU encoding and smart rendering. See [Deliver](docs/deliver.md) and [Rendering](docs/rendering.md).

---

## Plugins and AI

<img src="docs/screenshots/readme/plugin.png" alt="The form of the Music Video in One Click plugin" align="right" width="400">

**Plugins** add your own commands to **Tools > Plugins**: a small form and a script in JavaScript that edits the
project as one undo step. Twenty-one come with MVP, from **Music Video in One Click** and **Lyric Video** to
**Podcast Clean-up** and **Stream Highlights**. A plugin can have a tab of its own beside Editor, Live and Deliver:
**Cut Doctor** checks the edit and moves cuts onto the beat, **Show Director** builds a
whole Live show from a setlist, **Launch Kit** writes the description and picks the thumbnail by looking at the frames, and **Beat Cutter** lays the cuts against the beat, and **Jam Box** is a
cyberpunk patch rack of analogue glitch modules for the Live picture, cables and all. Every plugin starts off: turn the ones you want on in
**Tools > Plugins > Manage Plugins**. They run in a sandbox: they open and write only the files you pick,
and can't go online. See [Plugins](docs/plugins.md).

**AI Control** (Options > Allow AI Control) lets an AI assistant on your computer drive MVP: cut, add effects, build
node effects, write and voice dialogue, caption, mix and render, all visible on screen and all undoable. See
[AI Control](docs/ai-control.md).

<br clear="right">

---

## Make it yours

![Four themes: Terminal, Night City, Arctic and Studio Light](docs/screenshots/readme/themes.png)

Sixteen themes, from **Synthwave Sunset**, **Neon Grid** and **Night City** to the retro **Terminal**, **Amber Monitor**,
**DOS Blue** and **Teletext** and the old desktops of **Ninety-Five**, **Luna**, **Platinum**, **Workbench**, **Workstation**
and **Tracker** (plus **Classic**, **Arctic** and **Studio Light**), a text size of your choice, panel layouts for editing,
colour, sound and animation, your own keyboard shortcuts, profiles with their own home folders, and GPU acceleration for
the preview, effects, Live and renders, with a CPU fallback. See [Options](docs/options.md) and
[GPU acceleration](docs/gpu-acceleration.md).

---

## Download

**[Get the latest release](https://github.com/jeddyhhh/MutantVideoProducer/releases/latest)**

| | |
|---|---|
| **Windows** | `MutantVideoProducer-<version>-win64-setup.exe`: an installer with Start menu shortcuts, `.mvp` files opening in MVP and an uninstaller. A portable ZIP is there too. |
| **Linux** | `MutantVideoProducer-<version>-x86_64.AppImage` with Qt and FFmpeg inside: `chmod +x` it and run it. |

Every download has a SHA-256 checksum next to it (the Windows installer isn't code-signed). The optional AI engines
(speech, voices, captions, stem separation) install from inside the program: **Tools > AI Components**.

## Learn

- **[User Guide](docs/README.md)**, also in **Help > User Guide**.
- **[Tutorials](docs/tutorials/README.md)**: 18 lessons with example projects, from a first edit to a live set, also
  in **Help > Tutorials**.
- **[Keyboard shortcuts](docs/shortcuts.md)**.

## Build it yourself

MVP is C++20 with Qt 6 and FFmpeg. Set up the dependencies in the [build guide](docs/developer/building.md), then run
`build.bat` on Windows or `./build.sh` on Linux. The [architecture](docs/developer/architecture.md),
[testing](docs/developer/testing.md) and [screenshots](docs/developer/screenshots.md) notes and
[Contributing](CONTRIBUTING.md) cover the rest.

## Licence

Mutant Video Producer is free software under the [GNU General Public License, version 3 or later](LICENSE).
Third-party components and their licences are listed in the [build guide](docs/developer/building.md#licences).
