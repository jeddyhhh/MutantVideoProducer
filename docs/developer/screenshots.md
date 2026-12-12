# README screenshot recipe

Run from the repository root after building the Windows application:

```powershell
./scripts/update-readme-screenshots.ps1 -Demo "<the demo project>.mvp"
```

It writes the README's pictures to `docs/screenshots/readme`, working in the ignored
`creative-test/readme-screenshots` folder. The demo is a one-minute edit: the Blender Foundation's open movies (CC BY)
cut to Kevin MacLeod's *Pixel Peeker Polka (faster)* (CC BY 4.0) on a 145 BPM tempo map, with a PiP move on every
section (polaroids, a 2x2 swap, a card flip, a triptych, a kaleidoscope, an orbit, a tile storm, a shatter), effects
counting in beats and transitions on the beat. The recipe expects its event ids: 160 (the first Swap piece on PiP 1)
and 150 (the strobing shot under it). The Editor, PiP, effects, Deliver, plugin tab, Effect Builder and theme
pictures and the six frames of the strip come from it. The Live picture plays a clip made from the six frames through
`data/examples/live-set.mvp` with its sequence playing. The animation picture is `data/examples/animated-scene.mvp`,
the Mixer `data/examples/audio-mixing.mvp`, and the VST3 picture puts two of the VST3 plugins installed on the
computer on that example (it is skipped with fewer than two).

The effects gallery at the top (`gallery.jpg`) is made separately, on frames from the same open movies cropped to 16:9:
`mvp_selftest fxshowcase <out.png> <columns> "<effect id or node:Name>|<picture>|<label>"...`.

Screenshots come from the real application's isolated `--screenshot` mode: fresh settings instead of the user's,
the window kept off the screen, and with `--live-video` only that video as a source (never the computer's screens or
cameras). Its options:

- `--seek <s>`, `--theme <id>`, `--delay <ms>` (before the grab), `--tab <n>` (the media / FX browser tab),
  `--browse <folder>`, `--mode <n>` (0 Editor, 1 Live, 2 Deliver).
- `--fx-editor` shows an event's effects (`--event <id>`, else the first event); `--keyframes` / `--keyframes-graph`
  the Keyframes tab; `--mixer` the Audio Mixer (saved as `<shot>_mixer.png`); `--export-dialog[=search]` Render As
  (`<shot>_export.png`).
- `--trigger effectBuilder --effect-file <file.mvpfx>` opens the Effect Builder on that effect (add
  `--grab NodeEffectEditor` to save its window; `--graph-zoom <z>` shows the graph at that zoom, centred).
- `--trigger <name>` clicks a button or runs an action by object name, or runs a menu command by its words
  (`--trigger "Record Voice-Over"`) or picks a tab by its words (`--trigger Scene`); `--menu <title>` also saves that menu open as `<shot>_menu.png` (e.g. `--menu Edit`);
  `--grab <name>` also saves one widget or dialog by object or class name
  (`<shot>_<name>.png`).

Review each capture before committing it. The pictures in `docs/screenshots` itself (used by the User Guide) and the
transition and generator reference sheets come from the native self-test commands documented in
[Testing](testing.md).
