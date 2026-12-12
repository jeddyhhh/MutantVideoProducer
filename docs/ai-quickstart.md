# Quick start for AI assistants

Read this first (`user_guide` `page: ai-quickstart.md`). It is what was learned making the 48 example projects: music
videos cut on the beat, 3D music videos and shot-for-shot remakes, cartoons with lip sync, and 10 to 30 minute
documentaries. It gets you working in minutes. [Making a whole video](ai-workflow.md) has the full detail for each step.

## The first five minutes

1. `get_project`: media, tracks (indexes), events (ids), markers. Every id you send comes from here; get it again
   after adding or removing tracks.
2. `save_project` with a `path` before anything big, and after each stage.
3. Pick a recipe below and plan on paper: a shot list with times, before touching the timeline.
4. Build, then **look**: `get_frame` (timeline) or `graphics_overlay` `preview` (one scene, nothing rendered). A
   scene built from numbers is wrong until you've seen it.
5. Leave the final render to the user. Don't `render` unless asked.

## Recipe: a music video from footage

1. `import_media`, `add_media_to_timeline` the song on its own audio track.
2. `tempo_map` (from the music) or `detect_beats`; `hits` finds kicks, snares, hi-hats, crashes and drops.
3. Cut on them: `beat_montage` (`media_ids`, `every` N beats) for a fast first pass, or `add_media_to_timeline` +
   `edit_event` per shot at the beat times for control.
4. React to hits with flashes, flips, inverts, glitches and PiP moves (`list_effects` `search: pip`: they land on the
   beat, set in beats). `follow_audio` keys a setting to the music.
5. **Don't zoom upright or phone footage** (scale punches, crash zooms, shakes needing overscan, Pan/Crop fill): it
   cuts heads out of the frame. Let upright pictures stand at their own size on black, or in panels.
6. A file can have several audio streams: check which one `get_project` used.

## Recipe: a 3D music video or remake

Each shot is an Animation event holding a `scene3d` layer: a PS1 / N64-style world.

1. `graphics_overlay` `create` (`scene: {"version": 2, "layers": []}`, `at`, `length`, `track`).
2. `graphics_overlay` `environments` lists 61 ready worlds; `add_environment` puts one in (a new full-frame layer, or
   `layer_id` to replace). Then `patch` the layer's `camera`, `objects`, `sky`, `fog`, `weather`.
3. Things to place: `graphics_overlay` `models` (`search`) lists the bundled models. An object is
   `{"id", "shape": "model", "model": "models/3d/characters/character-male-e.glb", "animation": "walk", "x", "z", "ry",
   "scale"}`. Other shapes: cube, plane, pyramid, sphere, cylinder, cone, sprite, empty (a pivot to hang things on) and light (a lamp).
4. **People** are `models/3d/characters` (about 1 unit tall at `scale` 1; heads are big). Dance with `animation: -1`
   and a `pose` keyed on the beat (`{"arm-left": {"rz": -70}}`), or play their animations. Hats and props hang on a part
   with `parent` + `bone: "head"`.
5. **Lip sync** in 3D: a small dark box (plus a white one for teeth) as a child on `bone: "head"` in front of the face,
   its `sy` bound to the voice (`{"audio": "voice", "base", "amount"}` after `bind_audio`), and `"mouth": false` on the
   person to hide the mouth drawn on the face. Use separated vocals (`separate_stems`) for a song.
6. **Camera**: `{"target": "<id>", "frame": "close" | "medium" | "wide", "fov": 30, "x", "y", "z"}` frames someone
   from the side `x`, `y`, `z` point to, wherever they move. Lenses: `fov` 40-60 for wide shots, 20-30 for close-ups,
   **12-16 for over-the-shoulder** (wide lenses fill the frame with the near shoulder). Space two people about a unit
   apart for over-the-shoulder shots. Key the camera with `"spline"` curves for smooth moves.
7. **Limits**, per layer: 1024 objects, 65,536 triangles (shadows count twice), 4 MB of scene; only the 8 lights
   nearest the camera light a frame. A layer over a limit is refused: check `graphics_overlay` `validate` or the reply, because a refused layer draws black.
8. Remaking a real clip: match the cut times first (one event per shot), then the framing, using the original as a
   picture-in-picture. Use original designs for people, logos and signs, not the source's characters or brands.

## Recipe: a cartoon with dialogue

`generate_dialogue` (script + cast) → poll `voice_status` → each character has a voice track →
`graphics_overlay` `create`, `add_set`, `add_character`, `bind_audio` (`source_track`, `binding` = name in lower
case) for lip sync → `patch` `$camera` `speaker: {"zoom": 1.7}` cuts to whoever talks → `batch` the moods and moves.
Details: [Making a whole video](ai-workflow.md), steps 2-4.

## Recipe: a documentary or long film

`story_chapters` (a chapter each: script, narration window, listening time) → `generate_voice` → b-roll with
`youtube_clip` (only footage the user may use) or `import_media` → `add_text` lower thirds → `captions` `auto`, then
`export` an SRT → music ducked under the voice (`edit_track` `duck_under`) → loudness (`audio_finishing`) → `deliver`.
Fill gaps: a black frame between events shows in the render.

## Habits that save time

- Send many small changes as one `graphics_overlay` `batch` or `patch` (one round trip, one undo step), not a whole
  scene with `update`.
- Check every cut: `get_frame` the middle of each shot and either side of each cut. Look for black frames, people off
  the edge, faces behind things, cut-off text.
- Keys need unique, sorted times: two keys at the same time refuse the whole scene.
- Times inside a scene are event-local (0 = the event's start); the timeline is in seconds from 0.
- Long jobs (voices, stems, captions, renders) run in the background: poll their status, and don't switch projects
  meanwhile.
- If the tools stop answering, Mutant Video Producer was closed or restarted: ask the user to open it and tick
  Options > Allow AI Control.
- Voice and other AI engines install into the user's own profile: if a voice job says an engine is missing, ask the
  user to install it (Tools > AI Components).

See also: [AI Control](ai-control.md) (every tool), [Animation Scenes](animation-scenes.md) (2D and 3D scene
reference), [PiP effects](pip-effects.md), [Captions](captions.md), [Deliver](deliver.md).
