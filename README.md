# Mutant Video Producer

<p align="center">
  <img src="data/mvp-icon.png" alt="Mutant Video Producer icon" width="140">
</p>

<p align="center"><b>Edit it, play it live, ship it. A free video editor with a live visuals rig and an effects lab built in.</b></p>

<p align="center">
  <a href="https://github.com/jeddyhhh/MutantVideoProducer/releases/latest"><b>Download</b></a> ·
  <a href="docs/README.md">User Guide</a> ·
  <a href="docs/tutorials/README.md">Tutorials</a> ·
  <a href="CHANGELOG.md">What's new</a>
</p>

![Nine of MVP's effects: VHS, Kaleidoscope, Pixel Sort, N64 Polygon Explosion, Psychedelic, Hologram, Neon Edges, CRT and Thermal Uplink](docs/screenshots/readme/gallery.jpg)

Mutant Video Producer (MVP) does the whole job in one program: cut the film, time it to the music, mix the sound,
play it live through effects and send it out. It runs on **Windows and Linux**. It's **free software** (GPL v3) with
no accounts, watermarks or subscriptions. The AI tools are optional and run on your own computer.

| [**Editor**](#edit-to-the-beat) | [**Live**](#live) | [**Deliver**](#deliver) |
|---|---|---|
| Cut, time to the beat, grade, animate, caption and mix | Cameras, screens and clips through effect pads, in time | Check it, render every version, write the publish pack |

![Six frames of the demo edit: polaroids, a 2x2 swap, a triptych, an orbit, a tile storm and a shatter](docs/screenshots/readme/made-in-mvp.jpg)

<p align="center"><sub>Frames from a one-minute demo cut in MVP: Blender open movies on a polka at 145 BPM, with
every move landing on the beat. Most pictures below come from the same project.</sub></p>

---

## Edit to the beat

![The Editor: the PiP list, the tempo lane at 145 BPM, bars on the ruler and four PiP tracks over the main track](docs/screenshots/readme/editor.png)

A multitrack timeline for everything from the rough cut to the last frame-accurate trim.

- **A tempo map**: bars and beats on the ruler, a beat grid that snapping follows, and a tempo lane where the tempo
  can change or ramp. **Tempo From the Music** finds it for you and fits it to the song's own hits. With **Events
  Follow Tempo Changes** on, a tempo change keeps every event, marker and keyframe on its beat.
- **Cut fast**: trim, split, slip, slide, roll and ripple, with groups, markers, regions and chapters. Everything
  can be undone, and autosave recovers your work after a crash.
- **Cut smart**: **Edit by Transcript** (delete the words and the video follows), **Remove Silences**, split at scene
  changes, **Make Beat Montage**, **Auto Reframe for Vertical** and **Director's Dice**.
- **Any footage**: proxies for heavy 4K, HEVC and 10-bit files, **Create Clip from YouTube**, multicam, speed ramps,
  freeze frames and reverse.
- **Keyframe anything**: every setting animates, with a dope sheet and a curve graph.

### Picture in picture, on the beat

![The PiP list and an event's Swap move with its Slot, Already gone and Leave settings](docs/screenshots/readme/pip.png)

The **PiP** list has 32 picture-in-picture moves: polaroids piling up, a triptych, panels swinging open, a box
turning a face on every beat, a card flipping, a shatter, a wrecking ball, a slot machine and more. They count in
beats from the tempo map, so every turn, flip, swap and arrival **lands on the beat** and speeds up when the song
does. Events on tracks above one another share a layout by **Slot**. **Already gone** carries a move on across a
cut.

Any effect can count in beats too. Press **♩** on it and a strobe flashes, a shake hits and a glitch jumps in time.
A transition set **On the beat** steps on each beat instead of sliding. See [PiP effects](docs/pip-effects.md) and
[In beats](docs/effects.md#in-beats).

### Titles and animation

![The animation Director: a scene written as a script, played on the stage, its beats on a board](docs/screenshots/readme/animation.png)

Titles, lower thirds, kinetic captions, charts and whole **animation scenes**. In the **Director** you write the scene
like a screenplay (`SET: Mission control`, `GUS walks in and waves.`, `GUS (excited): We have liftoff!`), and MVP
builds it. It adds characters, sets and props from the library, their moves and faces, voices with lip sync, and a
camera that cuts to whoever is talking. The **Expert** mode has every layer and keyframe. See
[Animation Scenes](docs/animation-scenes.md).

### Sound

<table>
  <tr>
    <td><img src="docs/screenshots/readme/mixer.png" alt="The Audio Mixer: Narration ducking the Music, and the master fader" width="380"></td>
    <td><img src="docs/screenshots/readme/vst3.png" alt="Two VST3 plugins on an event, each with Open Plugin Window" width="460"></td>
  </tr>
</table>

- **The Mixer**: faders, pan, mute, solo and meters for every track, a master fader, and **auto ducking** that turns
  the music down under the voices.
- **Effects**: EQ, compressor, true-peak limiter, reverb, delay, pitch, noise reduction and de-reverb, plus your own
  **VST3 plugins** with their own windows. **Separate Stems** pulls the voice out of a song.
- **Voices**: record a voice-over, generate speech on your own computer, convert it with **RVC**, and direct whole
  scripts in the **Narration Studio**.
- **Captions**: **Auto Captions** with Whisper, translation, speakers, SRT and WebVTT in and out.
- **Audio Finishing** measures the loudness and sets a safe level for YouTube, podcasts or broadcast.
- A library of free (CC0) sound effects.

---

## Effects

![A shot's effects: Transform and a Strobe counting in beats, with the waveform scope](docs/screenshots/readme/effects.png)

Effects stack in a **device chain** on an event, a track, the whole output or the Live picture. You can reorder them,
switch them off, save them as presets, and run chains side by side in **racks**. Masks, motion tracking and
rotoscoping keep an effect where you want it. The waveform, vectorscope, histogram and parade scopes show the real
levels.

- **Grade and fix**: curves, wheels, LUTs, colour match, keying, **AI Remove Background**, blur, sharpen,
  stabilisation and 27 transitions.
- **Analogue and retro**: VHS, CRT, film, dithering, palettes and libretro screen shaders.
- **Glitch and psychedelic**: pixel sorting, datamosh, feedback, kaleidoscopes, melts and warps.
- **Broken VGS**: over 120 ways for 34 games consoles and computers to fail on screen.
- **Analogue Circuit Emu**: 37 effects that turn the picture into a real composite video signal and push it through
  emulated circuits onto a TV that rolls, tears and ghosts.

### Build your own

![The Effect Builder: Kaleido Transmission's nodes, the example clip and the live result](docs/screenshots/readme/effect-builder.png)

The **Effect Builder** wires effects together from **298 nodes**: blends, keys, masks, channels, displacement,
feedback, generators, every effect in the program and a composite-signal toolkit. The result plays live as you
work. Tick **Show on effect** to expose a setting, save the effect, and it appears in every effect list, on the
timeline and on the Live pads. It all runs on the graphics card. See [Effect Builder](docs/effects.md#effect-builder).

---

## Live

![The Live tab: the demo clip through the pads, with the pad sequencer playing](docs/screenshots/readme/live.jpg)

**Live** turns MVP into a visuals rig for a gig, a stream or a recording.

- **16 effect pads** on the keyboard or MIDI, with crossfades, momentary pads, launch on the beat, pad sets, scenes
  and setlists.
- **A pad sequencer**: a looping piano roll that plays the pads in time with a tapped tempo, the music's beats,
  MIDI clock or **Ableton Link**. OSC and MIDI controllers work too.
- **Sources**: cameras, capture cards, screens, windows and video files, a five-input **switcher**, and four
  **layers** for picture-in-picture, text and graphics.
- **Out**: record with a replay buffer, **Go Live** to Twitch, YouTube or any RTMP server, go full screen on another
  display, or send it to OBS with Spout or the virtual camera.

See [Live](docs/live.md).

---

## Deliver

![The Deliver tab: the demo's checks, two outputs and its publish pack](docs/screenshots/readme/deliver.png)

**Deliver** checks the finished edit for missing media, loudness, chapters, captions and length limits. It renders
every version you need in one go and writes the publish pack: title, description with chapters, tags, thumbnail and
captions. **Render As** has templates for YouTube, social video, editing formats, GIFs, image sequences and audio,
with GPU encoding and smart rendering. See [Deliver](docs/deliver.md) and [Rendering](docs/rendering.md).

---

## Plugins and AI

<table>
  <tr>
    <td><img src="docs/screenshots/readme/beat-cutter.png" alt="Beat Cutter: the demo's cuts laid against the song's waveform and beats" width="420"></td>
    <td><img src="docs/screenshots/readme/jam-box.png" alt="Jam Box: a patch rack of analogue glitch modules, cabled together" width="420"></td>
  </tr>
</table>

**Plugins** are small JavaScript tools that add commands to **Tools > Plugins**. Each change a plugin makes is one
undo step. 21 come with MVP, from **Music Video in One Click** and **Lyric Video** to **Podcast Clean-up** and
**Stream Highlights**. A plugin can also have its own tab next to Editor, Live and Deliver, drawn by its script:

- **Beat Cutter** lays the cuts against the beat.
- **Cut Doctor** checks the edit and moves cuts onto the beat.
- **Show Director** builds a whole Live show from a setlist.
- **Launch Kit** writes the description and picks the thumbnail.
- **Jam Box** is a patch rack of analogue glitch modules for the Live picture.

Plugins start off: turn on the ones you want in **Tools > Plugins > Manage Plugins**. They run in a sandbox: they can
open and write only the files you pick, and can't go online. See [Plugins](docs/plugins.md).

**AI Control** (Options > Allow AI Control) lets an AI assistant on your computer drive MVP: cut, add effects, build
node effects, write and voice dialogue, caption, mix and render. You see every step on screen, and each one can be
undone. See [AI Control](docs/ai-control.md).

---

## Make it yours

![Four themes: Ninety-Five, Teletext, Terminal and Studio Light](docs/screenshots/readme/themes.png)

Sixteen themes, from **Synthwave Sunset**, **Neon Grid** and **Night City** to the retro **Terminal**,
**Amber Monitor**, **DOS Blue** and **Teletext**, and the old desktops of **Ninety-Five**, **Luna**, **Platinum**,
**Workbench**, **Workstation** and **Tracker**. You also get a text size of your choice, panel layouts for editing,
colour, sound and animation, your own keyboard shortcuts, and profiles with their own home folders. The preview,
effects, Live and renders run on the graphics card, with a CPU fallback. See [Options](docs/options.md) and
[GPU acceleration](docs/gpu-acceleration.md).

---

## Download

**[Get the latest release](https://github.com/jeddyhhh/MutantVideoProducer/releases/latest)**

| | |
|---|---|
| **Windows** | `MutantVideoProducer-<version>-win64-setup.exe`: an installer with Start menu shortcuts, `.mvp` files that open in MVP, and an uninstaller. A portable ZIP is there too. |
| **Linux** | `MutantVideoProducer-<version>-x86_64.AppImage` with Qt and FFmpeg inside: `chmod +x` it and run it. A `.tar.gz` is there too. |

Every download has a SHA-256 checksum next to it. The Windows installer isn't code-signed. The optional AI engines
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

The pictures on this page use frames from the Blender Foundation's open movies *Sprite Fright*, *Spring*, *Wing It!*,
*Big Buck Bunny*, *Cosmos Laundromat* and *Charge* ([CC BY](https://creativecommons.org/licenses/by/4.0/),
[studio.blender.org](https://studio.blender.org/)). The demo's music is *Pixel Peeker Polka (faster)* by Kevin MacLeod
([incompetech.com](https://incompetech.com/), CC BY 4.0).
