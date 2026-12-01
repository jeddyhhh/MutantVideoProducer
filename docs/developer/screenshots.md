# README screenshot recipe

Run from the repository root after building the Windows application:

```powershell
./scripts/update-readme-screenshots.ps1 -Episodes "<folder of the films made in MVP>"
```

It writes the README's pictures to `docs/screenshots/readme`, working in the ignored
`creative-test/readme-screenshots` folder. The Editor, effects, animation, Mixer, Deliver, plugin, Effect Builder and
theme pictures, and the six frames of the "made in MVP" strip, come from *Below the Tideline*, a ten-minute
documentary made in Mutant Video Producer. The Live picture plays a clip made from the six frames through
`data/examples/live-set.mvp` with its sequence playing. The VST3 picture puts two of the VST3 plugins installed on
the computer on the bundled `data/examples/audio-mixing.mvp` (it is skipped with fewer than two).

The effects gallery at the top (`effects-gallery.jpg`) is older and made separately:
`mvp_selftest fxshowcase <out.png> <columns> "<effect id or node:Name>|<picture>|<label>"...` on frames from the
Snowbank episodes.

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
  (`--trigger "Record Voice-Over"`); `--menu <title>` also saves that menu open as `<shot>_menu.png` (e.g. `--menu Edit`);
  `--grab <name>` also saves one widget or dialog by object or class name
  (`<shot>_<name>.png`).

Review each capture before committing it. The pictures in `docs/screenshots` itself (used by the User Guide) and the
transition and generator reference sheets come from the native self-test commands documented in
[Testing](testing.md).
