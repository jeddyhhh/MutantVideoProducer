# Plugins

A plugin adds commands to **Tools > Plugins**. Choose one, fill in its small form, press **OK**, and it does a job
on the open project: lays out lyrics, cuts a music video, cleans up a podcast, exports a shot list. Everything a plugin
does can be undone with one **Ctrl+Z**. A plugin can also have a tab of its own beside Editor, Live and Deliver, with
its commands' forms on it and what they report beside them.

A plugin is just a folder with two small text files: `plugin.json` (its name and its form) and a script in
JavaScript (what it does). The script works through the same commands [AI Control](ai-control.md) gives an assistant,
so a plugin can do almost anything you can do by hand, and nothing more.

- [Using plugins](#using-plugins)
- [The plugins that come with it](#the-plugins-that-come-with-it)
- [Writing a plugin: a first one, step by step](#writing-a-plugin-a-first-one-step-by-step)
- [How the bundled plugins do things](#how-the-bundled-plugins-do-things)
- [Reference](#reference)
- [For AI assistants writing plugins](#for-ai-assistants-writing-plugins)

## Using plugins

![Manage Plugins](screenshots/plugins.png)

- **Every plugin starts off**, the ones that come with MVP too. **Tools > Plugins > Manage Plugins** lists them all:
  tick one to turn it on (its commands go in the menu, and its tab, if it has one, appears at once), untick it to turn
  it off. **Turn All On** and **Turn All Off** do the lot.
- **Tools > Plugins** lists the turned-on plugins' commands. Choose one, fill in its form and press **OK**. The form remembers
  what you entered last time.
- **One Ctrl+Z** takes back everything the command did.
- **Tools > Plugins > Open Plugins Folder** opens the folder for your own plugins. To install one, put its folder in
  there (unzip it so that its `plugin.json` is directly inside its own folder), then turn it on in **Manage Plugins**.
  The menu is read again every time it opens, so there's nothing to restart.
- **A plugin you added asks before it runs** the first time, and again whenever its files change. Run only plugins
  from people you trust: a plugin can change the open project and use the program's commands, within the limits below.
- If a plugin has a mistake in it, the menu shows **Plugins That Didn't Load**, which says what's wrong.

What a plugin can't do:

- **Open files you didn't pick.** It reads, lists and imports only the files and folders you pick in its form (and its
  own files, the program's, and media already in the project). That goes for every command it runs, too.
- **Write anywhere else.** It writes and renders only to the file you name in a "save as" box in its form.
- **Go online**, or reach another computer through a network path (`\\server\share`).
- **Turn on a camera, microphone or recording**, open another project, copy the project out, or reach into your undo
  history. Everything it does is one step that Ctrl+Z takes back.
- **Load a program file (DLL).** Its VST3 effects can only be ones installed in the VST3 folders.
- **Hang the program**: its script is stopped after 20 seconds of running.

## The plugins that come with it

| Plugin | What it does | What you give it |
|---|---|---|
| **Lyric Video from LRC** | Each line of timed lyrics becomes a title on a new Lyrics track, until the next line; can move each line onto the nearest beat. | An `.lrc` file, a style, a font |
| **Chapters from a List** | `00:00 Intro` lines (like a YouTube description) become named markers; Deliver turns them into YouTube chapters. | A `.txt` file |
| **Music Video in One Click** | Finds the song's beats, cuts a montage of your footage on them (a new track on top) and rolls Director's Dice over it. | A song on the timeline, videos in Project Media, a look |
| **Fill the Gaps** | Fills every empty stretch of a video track with random pieces of the videos in Project Media. | Which track |
| **Countdown or Timer** | A countdown (10 ... 1, then "GO!") or a running clock, one title a second, on a new track. | When, how long, a style and colour |
| **Podcast Clean-up** | Evens out the voices, ducks the music under them, can take out long pauses, and sets the loudness for podcasts, YouTube or broadcast. | Which track is the music |
| **Vertical Cut-down** (Social Cut-downs) | Renders part of the edit as a 9:16 video for Shorts, Reels or TikTok (Auto Reframe follows the subject) through the Render Queue, then leaves the edit as it was. | Where and how long, the file to save |
| **Brand Kit** | Your intro at the start (the edit moves along), your outro at the end and your logo in a corner in between. | A logo, an intro, an outro (any of them) |
| **Scoreboard from CSV** | A score that changes through a match: one title per row of `time,home,away,note`. | A `.csv` file, the team names |
| **Edit List from CSV** | Lays out a cut from rows of `file,in,out,name`, one shot after another, at the end of the edit. | A `.csv` file |
| **Setlist from CSV** | The Live tab's setlist for a gig from rows of `song,bpm,scene,notes,pad set`. | A `.csv` file |
| **Genre Pads** | Fills eight Live pads with named effect chains for a style: ambient, techno, punk, retro games or psychedelic. | A style |
| **Photo Slideshow** | Every picture in a folder, slowly zooming and crossfading, at the end of the edit, with a song if you like. | A folder, seconds per picture |
| **Shot List Export** | Writes a CSV of every event (track, times, file, effects) for a cue sheet or a spreadsheet. The edit isn't changed. | The file to save |
| **Stream Highlights** | Cuts the moments of a stream recording where the chat was busiest into a highlight reel. | The recording and its chat log |
| **Project Overview** (the **Overview** tab) | Sums up the project each time you open its tab: tracks and events, files used, unused and missing, the effects used most, markers, the selection. Can take the unused files out of Project Media. | Nothing |
| **Cut Doctor** (the **Cut Doctor** tab) | Looks over the edit like a second editor: a health score, a map of the pace along the whole edit, and every flash frame, jump cut, gap, black hole, repeated shot, long hold and silence with its time. Moves every cut on a track onto the music's beat (only where it's close and the footage has frames to spare), and takes out flash frames and closes small gaps. | Nothing; for the beat: a track, every beat / other beat / bar, how far a cut may move |
| **Show Director** (the **Show** tab) | Builds a whole Live show from a setlist: 16 pads in four energy tiers (glow, motion, drive, and momentary drops) whose strobes, spins and glitches are timed to the music's tempo, 8 scenes from calm to peak, and the setlist with each song on an energy curve (its scene, tempo and cue notes). Then runs it: next, previous, first, or straight to the peak. | Songs as `Name @ BPM; ...`, an energy curve, a look, a variation number |
| **Beat Cutter** (the **Beat Cutter** tab) | The edit against the music's beat, in lanes: bars and beats, the picture with a thumbnail of every shot and every cut green on the beat or red off it (with how many frames), the beats, and the music's waveform. Click a beat to cut there, drag a cut and it snaps from beat to beat (Alt: free), right-click a cut to join it, snap every cut at once, or shift-drag a stretch and cut a montage onto it. Cut on every beat, half bar, bar or two bars. | The beat (found once, kept) |
| **Jam Box** (the **Jam Box** tab) | An analogue video glitch rack for the Live tab, drawn on a canvas: patch the Live picture from CAM IN through VHS DECK, TRACKING, SYNC WOBBLE, NTSC BLEED, STATIC, CRT TUBE, RGB SPLIT, FEEDBACK, TIME SPLIT, SLICER, STUTTER and JPEG ROT with cables to OUT, turn their knobs, and watch it on a CRT. The patch is the Live tab's Live FX (after any that were there). It opens bypassed: press BYPASS (or Space) to run it. | Cables and knobs |
| **Launch Kit** (the **Launch** tab) | A pre-flight checklist; a title, description (hook, chapters, music credits, hashtags) and tags written from the video's own captions, titles and markers; a thumbnail found by scoring frames for colour, contrast, sharpness, exposure and faces; and the release: the loudness set for YouTube, social, a podcast or broadcast, the outputs added and rendered. | A platform; optionally a title |

To try **Lyric Video from LRC**, put a song on the timeline and pick `example.lrc` from its folder (`plugins/Lyric
Video` next to the program).

The CSV plugins take a header row or none, and times as seconds (`75.5`) or with colons (`1:15`, `1:01:15`). For
example, **Scoreboard from CSV**:

```
time,home,away,note
0,0,0
12:30,1,0,Goal!
58:02,1,1,"Penalty, saved... then scored"
```

**Edit List from CSV** looks for files without a folder next to the CSV file: `interview.mp4,12.5,20,Hello`.
**Stream Highlights** reads a text log with a time at the start of each line (`[1:02:03] name: message`), a CSV with
the seconds first, or a Twitch chat JSON file.

## Writing a plugin: a first one, step by step

Here is the whole of **Chapters from a List**, built up from nothing. It reads a text file the user picks and adds a
named marker for each line.

### 1. Make its folder

**Tools > Plugins > Open Plugins Folder**, and make a folder in there called `Chapters from a List`.

### 2. Describe it: plugin.json

`plugin.json` gives the plugin a name and describes each command: its menu entry, its script and the boxes in its
form. Each box is a **field** with an `id`, which is how the script will find what was entered.

```json
{
  "id": "chapters-from-list",
  "name": "Chapters from a List",
  "version": "1.0",
  "author": "Your Name",
  "description": "Turns lines like \"00:00 Intro\" into named markers.",
  "commands": [
    {
      "label": "Chapters from a List...",
      "script": "main.js",
      "fields": [
        { "id": "list", "label": "Chapter list (.txt)", "type": "file", "filter": "Text (*.txt);;All files (*)" },
        { "id": "replace", "label": "Remove the markers already there first", "type": "bool", "default": false }
      ]
    }
  ]
}
```

That makes a form with a file box (and **Browse...**) and a tick box.

### 3. Write what it does: main.js

The script sees one object, `mvp`. `mvp.args` holds what was entered in the form, by field id; `mvp.readText` reads
the file that was picked; `mvp.call` runs one of the program's commands.

```javascript
const timePattern = /\[?(?:(\d+):)?(\d{1,2}):(\d{2}(?:\.\d+)?)\]?/;   // 2:15, 02:15, 1:02:15, [2:15]

const chapters = [];
for (const line of mvp.readText(mvp.args.list).split(/\r?\n/)) {
    const m = timePattern.exec(line);
    if (!m)
        continue;                                   // (a line without a time)
    const seconds = Number(m[1] || 0) * 3600 + Number(m[2]) * 60 + Number(m[3]);
    const name = line.replace(m[0], "").replace(/^[\s\-–—:|]+|[\s\-–—:|]+$/g, "").trim();
    chapters.push({ time: seconds, name: name || "Chapter " + (chapters.length + 1) });
}
if (!chapters.length)
    throw new Error("no lines with a time in " + mvp.args.list);

if (mvp.args.replace)
    mvp.call("remove_markers", {});
for (const c of chapters)
    mvp.call("add_marker", { time: c.time, name: c.name });

mvp.log(chapters.length + " chapter markers");
```

- `mvp.call("add_marker", { time: 15, name: "The middle" })` is the program's **add_marker** command. Every command,
  with its arguments, is on the [Plugin Commands](plugin-commands.md) page.
- `throw new Error("...")` stops the command and shows the message.
- `mvp.log("...")`: the last message shows in the status bar when the command is done.

### 4. Try it

Open **Tools > Plugins > Manage Plugins** (it reads the folder again) and tick your plugin to turn it on. Then open
**Tools > Plugins**, choose **Chapters from a List...**, say yes to running it, pick a text file, press **OK**. If the script has a mistake, a message says which file and line, and what went
wrong (`main.js:12: TypeError: ...`). Fix it, save the file and choose the command again: there's nothing to reload.
**Ctrl+Z** takes back each try.

### 5. Share it

Zip its folder. Whoever gets it unzips it into their plugins folder.

## How the bundled plugins do things

The bundled plugins (`plugins` next to the program, or
[data/plugins](https://github.com/jeddyhhh/MutantVideoProducer/tree/main/data/plugins) in the source) are short and
commented. Here are the ways of working they use; copy from them freely.

### Looking at the project

`mvp.call("get_project")` answers with everything: `duration`, `width`, `height`, `fps`, `cursor`, `media` (each with
`media_id`, `path`, `seconds`, `width`, `height`, `still`, `audio`), `tracks` (each with `index`, `type`, `name`,
`locked` and `events`), `markers` and `selected`. Each event has `event_id`, `start`, `end`, `length`, and either
`media_id` and `source_in` (a file) or `generator` and `text` (a title), plus `effects` (each with `effect_id` and
`type`) and `selected: true` when it's selected on the timeline.

An effect on every selected event:

```javascript
for (const t of mvp.call("get_project").tracks)
    for (const e of t.events)
        if (e.selected && !t.locked)
            mvp.call("add_effect", { target: "event", id: e.event_id, effect: "vhs" });
```

Ids stay the same while the plugin runs, but **ask again after a change**: `get_project` is a snapshot of the moment
it was called.

### Reading files the user picks

A `file` field gives the script a path it may read with `mvp.readText(path)`. **Lyric Video**, **Chapters from a
List**, **Scoreboard from CSV**, **Edit List from CSV** and **Setlist from CSV** all read text this way. The CSV ones
share a small `cells(line)` function that splits a CSV line and keeps `"quoted, cells"` whole; copy it from any of
them. A `files` field gives a list of paths (all readable), and a `folder` field gives a folder whose files may be
listed with `mvp.listFolder(folder, ["*.jpg", "*.png"])` and read. **Photo Slideshow** does:

```javascript
const pictures = mvp.listFolder(mvp.args.folder, ["*.jpg", "*.jpeg", "*.png"]);
const ids = mvp.call("import_media", { paths: pictures }).media_ids;
```

### Writing a file

A `save` field asks for a file name (with the usual "save as" window); that one file, and no other, may be written
with `mvp.writeText(path, text)`. **Shot List Export** writes its CSV that way.

### Adding a track and titles on it

```javascript
const track = mvp.call("add_track", { type: "video" }).index;   // a new video track goes on top: index 0
mvp.call("edit_track", { track: track, name: "Countdown" });
mvp.call("add_text", { preset: "title", text: "3", at: 10, length: 1, track: track, params: { colour: "#ffcc00" } });
```

Text presets include `title`, `kinetic_text`, `lower_third`, `subtitle` and `title_subtitle`; `params` takes the
text's settings, such as `font`, `size` (percent of the picture's height), `color`, `x`, `y` (0 to 1) and `box`
(0 to 1, the box behind it). **Countdown or Timer**, **Scoreboard from CSV** and **Lyric Video** work this way.

**Adding a track moves every track below it down one**, so an index you kept from before is wrong afterwards. Look
tracks up by name when you add more than one, as **Photo Slideshow** does:

```javascript
const trackNamed = name => mvp.call("get_project").tracks.find(t => t.name === name).index;
```

### Placing clips without cutting into others

`add_media_to_timeline` puts a whole file down at a time, and anything already there where it lands is cut. Two safe
ways:

- **At the end of the edit**, nothing is in the way: place it at `get_project().duration`, then trim it with
  `edit_event` (`source_in`, `length`). **Edit List from CSV**, **Stream Highlights**, **Photo Slideshow** and
  **Brand Kit** (its outro) do this.
- **Into a gap**: place it past the end first, trim it there, then move it with `edit_event`'s `start`. **Fill the
  Gaps** has a `placeClip` function that does all of it, and drops the clip's sound when its audio track is busy.

A picture and its sound are grouped: `edit_event` on one moves and trims both. To keep only the picture, ungroup them
(`group` with `action: "ungroup"`) and delete the sound.

### Making room

`cut_time` with `action: "insert"` puts empty time into the whole edit at a point, moving everything after it along
(markers too). **Brand Kit** makes room for the intro that way.

### Borrowing the markers

`detect_beats` puts a marker on every beat, and `beat_montage` cuts on markers. **Music Video in One Click** and
**Lyric Video** keep a list of the markers that were there, use the beat markers, then remove all markers
(`remove_markers` with no times) and put the kept ones back. Regions (markers with a length) are never removed unless
asked for.

### Changing a copy, then putting the edit back

`mvp.rollback()` takes back everything the command has changed so far. **Social Cut-downs** reframes the edit for a
vertical frame, queues the render (the Render Queue keeps its own copy of the project), then rolls back:

```javascript
try {
    mvp.call("auto_reframe", { event_ids: ids, portrait: true });
    mvp.call("render_queue", { action: "add", path: path, from: from, to: to });
} finally {
    mvp.rollback();
    mvp.call("set_project_settings", { width: before.width, height: before.height, fps: before.fps });
}
```

The frame size isn't part of undo, so it is set back by hand.

### Sound

**Podcast Clean-up**: `normalize_audio` evens out events, `edit_track` with `duck_under` turns a track down while
another has sound, `cut_time` with `action: "silences"` takes out pauses, and `audio_finishing` with `action:
"apply_gain"` sets the loudness of the whole mix.

### The Live tab

`set_pad` fills a pad with a named chain of effects (each `{type, params}`); **Genre Pads** has five sets of eight.
`live_setlist` replaces the setlist (**Setlist from CSV**). `live_status` reads it all back.

### A tab of its own

Give `plugin.json` a `"tab": "Launch"` and the plugin gets a tab after **Deliver**: each command's form down the left
with a **Run** button, and what the scripts write with `mvp.log` on the right (an error too). The commands stay in
**Tools > Plugins** as well. A command with `"runOnShow": true` runs each time the tab is shown (its button says
**Refresh**), which suits one that reports: **Project Overview**'s summary, **Cut Doctor**'s check, **Launch Kit**'s
pre-flight. A run that changes nothing leaves no step in **Edit > Undo**. The right side is in a fixed-width font, so a
script can draw with letters: **Cut Doctor**'s pace map, **Launch Kit**'s thumbnail in characters.

```json
{
  "id": "launch-kit", "name": "Launch Kit", "version": "1.0", "tab": "Launch",
  "commands": [
    { "label": "Pre-flight", "script": "preflight.js", "runOnShow": true },
    { "label": "Write the Description...", "script": "describe.js", "fields": [ { "id": "title", "label": "Title", "type": "text" } ] }
  ]
}
```

**Right-click a plugin's tab** and choose **Pop Out to a Window** to give it a window of its own (on another screen,
say); **Put Back in a Tab**, or closing the window, puts it back where it was. A command run from the tab works as from
the menu: the same sandbox, the same question before your own plugin runs the
first time, one undo step. A tab comes and goes as its plugin is turned on and off in **Manage Plugins** (a plugin added
while the program runs is in that list the next time it opens).

### A canvas: a tab the script draws

With `"canvas": "jambox.js"` beside `"tab"`, the tab is the script's to draw (commands can be left out: `"commands": []`).
The script runs when the tab is first shown and stays running: what it sets up at the top stays, and the program calls
its functions as things happen:

| Function | When |
|---|---|
| `draw()` | 30 times a second while the tab is shown, and after every mouse or key event: draw the whole tab with `mvp.canvas` |
| `tick(seconds)` | Before each `draw()`, with the time since the last one (for animation) |
| `onMouseDown(x, y, button, mods)`, `onMouseUp(...)` | A button pressed or let go (`button`: left, right or middle; `mods`: `{shift, ctrl, alt}`) |
| `onMouseMove(x, y, held, mods)` | The mouse moved (`held`: a button is down) |
| `onDoubleClick(x, y, button, mods)`, `onWheel(x, y, steps, mods)` | A double click; the wheel (`steps`: +1 a notch up) |
| `onKey(key, text, mods)` | A key (`key` like `Space`, `R`, `Delete`) |
| `onShow()`, `onHide()`, `onResize(width, height)` | The tab shown, hidden, resized |

`mvp.canvas` draws, with colours as `"#rrggbb"` or `"#aarrggbb"` (alpha first): `width()`, `height()`, `clear(colour)`,
`rect(x, y, w, h, fill, stroke, width, radius)`, `line(x1, y1, x2, y2, colour, width)`, `curve(x1, y1, cx1, cy1, cx2, cy2,
x2, y2, colour, width)` (a cable), `circle(x, y, r, fill, stroke, width)`, `arc(x, y, r, start, span, colour, width)`
(degrees, 0 to the right, clockwise), `polygon([x1, y1, x2, y2, ...], fill, stroke, width)`, `text(x, y, words, colour, size,
align, bold)` (top left; `align` center or right), `textWidth(words, size, bold)`, `video(x, y, w, h)` (the Live output,
fitted; false when Live isn't capturing) and `hasVideo()`, `alpha(0..1)`, `blend("normal" | "add" | "screen" |
"multiply")`, `clip(x, y, w, h)` and `unclip()`, `cursor("default" | "pointer" | "grab" | "grabbing" | "cross" | "move" |
"resize")`, `polyline([x1, y1, ...], colour, width)` (one call for a whole trace), and `layer(name, version, fn, x, y, w, h)`:
what `fn` draws is kept as a picture and drawn again as it is until `version` changes, so a frame costs only what
moves (the box is optional; a smaller layer is cheaper). `frame(time, x, y, w, h, key)` draws the project's picture at
a time, filling the box (a couple are rendered a frame and kept, by time and `key`: false means not yet, so draw
again); `wave(track, from, to, x, y, w, h, colour)` draws a track's sound as a waveform (false while it's still being
read). `theme()` gives the program's theme as colours (`window`, `panel`, `raised`, `line`, `text`, `dim`, `accent`,
`good`, `bad`, `playhead`, `waveform`... and `dark`), so a canvas looks like the rest of the window in every theme;
`font("ui")` writes in the program's own type (the default, `"mono"`, is fixed width). Leave `fill` or `stroke` as `""`
for none.

`mvp.rollback()` takes back what the current call has changed so far (**Beat Cutter** marks the beats with
`detect_beats`, reads them, and rolls the markers back). The script isn't called again while one of its calls is still
running (a command with a progress window, say). `mvp.save(key, value)` and `mvp.load(key)` keep small values (up to 1 MB each, as JSON) between sessions: a patch, a
layout. `mvp.call` works as in a command, in the same sandbox (a canvas has no form, so it opens no files of yours); what
one mouse gesture changes (press to release) is one step in **Edit > Undo**, and a draw or tick that changes nothing
leaves no step. A call that runs over 2 seconds stops the script with a message on the tab (a click starts it again).
While a canvas tab is shown, the Live tab keeps rendering, so `video()` shows it live. **Jam Box** is a full example.

### Random, but the same each time

`Math.random()` can't be given a seed, so **Fill the Gaps** has a few-line `randomFrom(seed)` that gives the same
numbers for the same seed: the user can try another seed for another result, and get the same one back.

## Reference

### plugin.json

| Key | |
|---|---|
| `id` | Required. Lower-case letters, digits, `.`, `-` and `_`. A plugin in your plugins folder with the same id as one that comes with the program replaces it. |
| `name` | Its name (shown when it asks to run). |
| `version`, `author`, `description` | Shown in the menu's tooltip and at the top of its forms. |
| `mvp` | Optional: the oldest version of Mutant Video Producer it works in, e.g. `"1.2"`. |
| `tab` | Optional: a tab of its own after Deliver, with this name (up to 40 characters). See [A tab of its own](#a-tab-of-its-own). |
| `canvas` | Optional, with `tab`: a script that draws the tab and gets its mouse and keys. See [A canvas](#a-canvas-a-tab-the-script-draws). |
| `commands` | Required: one or more. Each has a `label` (its menu entry), a `script` (a `.js` file in the plugin's folder), and optionally a `description` (for its form), `fields`, and `runOnShow` (`true`: on the plugin's tab, it runs each time the tab is shown). |

### Fields

Every field has an `id` (how the script reads it: `mvp.args.<id>`), a `label`, a `type` and usually a `default`.

| type | In the form | `mvp.args.<id>` is | Extra keys |
|---|---|---|---|
| `file` | a file box and **Browse...**; the file may be read | its path | `filter` (as in an open dialog: `"Lyrics (*.lrc);;All files (*)"`), `optional`, `withFolder` |
| `files` | several files; each may be read | a list of paths | `filter`, `optional`, `withFolder` |
| `folder` | a folder; its files may be listed and read | its path | `optional` |
| `save` | a "save as" box; that file may be written | its path | `filter`, `optional` |
| `choice` | a drop-down list | the chosen value | `choices` (the values), `labels` (what the list shows instead) |
| `number` | a number box | a number | `min`, `max`, `decimals` (digits after the point, default 2; 0 for a count or a track number) |
| `bool` | a tick box | `true` or `false` | |
| `text` | a line of text | the text | |
| `color` | a colour button | `"#rrggbb"` | |

A `file`, `files`, `folder` or `save` field must be filled in, unless it has `"optional": true` (then an empty one
gives `""`, or `[]` for `files`). The form checks that a chosen file or folder exists before the script runs.
`"withFolder": true` on a `file` or `files` field also lets the script read and list the files in the chosen file's
folder (an edit list that names clips next to it). A `save` path typed without an extension gets the filter's first.

### The mvp object

| | |
|---|---|
| `mvp.args` | What was entered in the form, by field id. |
| `mvp.call(name, args)` | Runs a command and gives back its answer as an object. Throws an `Error` with the reason when it fails (catch it with `try` / `catch` to carry on). See [Plugin Commands](plugin-commands.md). A picture (`get_frame`, `get_live_frame`) comes back as `{caption, width, height, rgb}`: the picture at most 64 pixels across, `rgb` its red, green and blue values (0-255) row by row, for a script to judge brightness, colour or where things are (**Launch Kit** scores thumbnails this way). |
| `mvp.readText(path)` | A text file's contents (UTF-8): a file chosen in a `file` or `files` field, or one inside a chosen `folder`. Up to 16 MB. |
| `mvp.listFolder(path, patterns)` | The files in a chosen `folder` (full paths, sorted by name), those matching `patterns` such as `["*.jpg"]`. |
| `mvp.writeText(path, text)` | Writes a text file: only the one a `save` field named. |
| `mvp.rollback()` | Takes back everything the command has changed so far. |
| `mvp.log(text)` | A message; the last one shows in the status bar, and all of them with an error. |
| `mvp.tools()` | Every command `mvp.call` takes, with its `description` and its arguments (`inputSchema`). |
| `mvp.plugin` | The plugin's `id`, `version` and `folder`. |

### Rules and limits

- The script runs once, top to bottom, inside the program, while the window waits. The commands it calls take as long
  as they need (a beat scan, a loudness measure), but the script's own JavaScript is stopped after **20 seconds** of
  running, so a loop that never ends can't hang the program.
- **Not available to plugins**: `new_project`, `open_project`, `undo` and `redo` (a plugin works on the open project,
  in one undo step); `youtube_clip` and `ai_components` (they go online); `collect_project`; `set_live_source`,
  `live_action` `start` / `record` / `save_replay` and `live_switcher` `inputs` (cameras, microphones, recordings);
  `render_queue` `project_file`; `deliver` `folder`; `presets` `remove`; and `overwrite: true` except on the save file.
- **Paths given to commands** follow the same rules as `mvp.readText` and `mvp.writeText`. A command may open a file
  chosen in the form (or in a chosen folder), the save file, the plugin's own files (`mvp.plugin.folder`), the
  program's, or media already in Project Media. It may write (`render`, `render_queue`, `save_project`, `get_frame`
  `save_to`, `captions` `export`, `youtube_publish` `thumbnail`, `graphics_overlay` `export_template`) only to the
  file a `save` field named. Anything else is refused with a message that says so. Network paths are always refused.
- A script and `plugin.json` can each be up to 1 MB.
- There's no `require`, `import`, `fetch`, timers or file access other than the `mvp` functions above.

## For AI assistants writing plugins

A checklist, so a plugin works the first time:

1. **Use only commands and arguments that exist.** [Plugin Commands](plugin-commands.md) lists every command with every
   argument and its type; `mvp.tools()` gives the same at run time. Don't guess names: an unknown argument is ignored or
   refused.
2. **Get ids from `get_project`**, and call it again after changing things. Event and media ids stay the same; track
   indexes change when a track is added or deleted (look tracks up by name).
3. **Times are seconds** (numbers), from the start of the timeline; an event's `source_in` is seconds into its file.
4. **Effect, transition and preset ids** come from `list_effects` (`kind`: `video`, `audio`, `transition`,
   `generator`, with `search`) and `presets` (`action: "list"`). An unknown effect id is refused.
5. **Never place a file over other events** unless that's the point: append at `duration`, or park past the end, trim
   and move (see [Placing clips](#placing-clips-without-cutting-into-others)).
6. **An event longer than what's left of its file** needs `loop: true` in `edit_event`, or it is shortened.
7. **Ask for every file in the form.** A path the user didn't pick (one typed into the script, or read from a file)
   is refused by every command, unless it's in a chosen folder or the field has `withFolder`. Output goes to a `save`
   field's file.
8. **Check what the user gave**, and `throw new Error("...")` with a sentence that says what to do: the message is
   shown to them as it is.
9. **The JavaScript is Qt's engine**: modern syntax (`const`, `let`, arrow functions, classes, template strings,
   destructuring, spread, `?.`, `??`, `Set`, `Map`, `includes`, `padStart`, `Math.imul`, `JSON`) works. These **don't**:
   `String.prototype.matchAll` (use a `/g` regex with `exec` in a loop), `Array.prototype.flat`,
   `Object.fromEntries`, `async` / `await`, and named regex groups (`(?<name>...)`). There's no `fetch`, `require`,
   `setTimeout` or `import`; `console.log` writes to the program's debug output.
10. **Keep the user's things**: put back markers you borrow, leave locked tracks alone, and use `mvp.rollback()` when
   a change was only needed for a moment.
11. **Test it**: run it in the program on a small project, press Ctrl+Z, run it again with other choices.

A skeleton to start from:

```json
{
  "id": "my-plugin",
  "name": "My Plugin",
  "version": "1.0",
  "author": "",
  "description": "What it does, in a sentence.",
  "commands": [
    { "label": "My Plugin...", "script": "main.js",
      "fields": [ { "id": "seconds", "label": "How long (seconds)", "type": "number", "default": 5, "min": 0.1, "max": 600 } ] }
  ]
}
```

```javascript
// My Plugin: what it does.
const args = mvp.args;
const project = mvp.call("get_project");
if (project.duration <= 0)
    throw new Error("the timeline is empty: put something on it first");

// ... the work, through mvp.call ...

mvp.log("My Plugin: done");
```
