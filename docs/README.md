# Mutant Video Producer User Guide

Mutant Video Producer is a video editor with three workspaces: the **Editor**, where you cut, add effects, mix
sound and render, **Live**, where you play effects on a camera, a screen or video files in
real time and record or stream the result, and **Deliver**, where a finished edit is checked, rendered
to every output at once and packed for publishing. In Mutant Video Producer, choose **Help > User Guide** to open this
guide, and **Help > Tutorials** to open the step-by-step tutorials and their example projects.

![The editor](screenshots/editor.png)

## Start here

- [Getting Started](getting-started.md): the window, a first edit from import to render.
- [Project Format and Settings](rename.md): `.mvp` projects, profiles, settings and MCP clients.
- [Tutorials](tutorials/README.md): twenty step-by-step lessons, most with an example project to open.
- [Keyboard Shortcuts](shortcuts.md): every key, and how to change them.

## The Editor

- [Story, Narration and Sequences](story.md): documentary chapters, local narration takes, compound clips and Director's Dice.

- [Profiles and Home Folders](profiles.md): separate projects and downloads, with media bins shared across projects.
- [Media](media.md): importing, Project Media (folders, ratings, search, in / out marks), Create
  Clip from YouTube, proxies, missing media, autosave and recovery.
- [Editing on the Timeline](editing.md): events and tracks, trimming, splitting, moving, auto ripple,
  slip, slide and roll, groups, fades, markers and regions, the grid, envelopes, playback, undo and History.
- [Speed and Time](speed.md): playback speed, reverse, slow motion, speed ramps and freeze frames.
- [Effects](effects.md): the device chain, keyframes, presets, racks, masks and freehand masks, motion
  tracking, Follow Audio, Pan/Crop and stabilisation.
- [Video Effects](video-effects.md): every video effect: colour and grading, stylise, keying and
  Remove Background (AI), glitch, Broken VGS (Broken Video Game Systems), analog and retro, psychedelic and
  distort; and the video scopes.
- [PiP Effects](pip-effects.md): 32 picture-in-picture moves timed to the beat: polaroids, triptychs, panels,
  filmstrips, walls, orbits, a turning cube, shatter, vortex, infinite zoom and more.
- [Transitions](transitions.md): crossfades, fades and the 82 transitions (30 in 3D).
- [Titles and Generators](titles-and-generators.md): text, titles, kinetic text, credits, animated
  backgrounds, overlays, shapes and test patterns.
- [Animation Scenes](animation-scenes.md): the graphics composer's 2D animation: layers, groups, paths, keyframes,
  cameras, particles, charts, reusable objects, and audio bindings for lip sync from a voice track.
- [Graphics through AI Control](graphics-mcp.md): building and changing graphics scenes with an assistant.
- [Audio](audio.md): the built-in sound effects library, audio effects and presets, VST3 plugins, the Audio Mixer, auto ducking, meters,
  scrubbing and beat detection.
- [Audio finishing](audio-finishing.md): integrated loudness, true peaks, mix checks and safe master gain.
- [Captions and Subtitles](captions.md): Auto Captions with Whisper, translation, speakers, SRT and
  WebVTT, subtitle tracks in renders, local AI voice generation and RVC conversion.
- [Optional AI Components](ai-components.md): install speech and RVC engines after installing the small Windows editor.
- [Rendering](rendering.md): Render As, the templates, size limits, framing, GPU encoders, frames as images.
- [Deliver](deliver.md): the Deliver tab's checks, several outputs at once, the publish pack and render history.

## Live

- [Live](live.md): sources, the switcher, layers, pads, scenes, the setlist, tempo and beat detection,
  modulation, MIDI, overlays, recording, the replay buffer, streaming, Spout and the virtual camera.

## Everything else

- [Options](options.md): every setting in the Options menu.
- [GPU Acceleration](gpu-acceleration.md): which parts of preview, effects and rendering use the graphics card.
- [AI Control (MCP)](ai-control.md): letting an AI assistant on your computer edit with you.
- [Quick start for AI assistants](ai-quickstart.md): recipes for music videos, 3D scenes, cartoons and documentaries.
- [Making a whole video through AI control](ai-workflow.md): the workflow an assistant follows for an animated episode or a documentary.
- [Plugins](plugins.md): the twenty-one that come with it (Tools > Plugins; turn them on in Manage Plugins), and how to write your own in JavaScript;
  [Plugin Commands](plugin-commands.md) lists every command a plugin can use.

## For developers

- [Building Mutant Video Producer](developer/building.md)
- [Architecture](developer/architecture.md)
- [Testing](developer/testing.md)
