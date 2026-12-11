# Deliver

The **Deliver** tab, next to Editor and Live, gets a finished edit out: it checks the edit, renders
every output you need at once, and makes what goes beside the video when you publish it.

## The header and the strip

The header shows the title, the length, the frame size and rate, and how ready the edit is: **Ready
to deliver**, or how many checks are worth a look; click it to go to the first one. **Render** and
**Open Folder** are under the outputs (below).

The strip under it is the whole edit at a glance: frames along it, the chapters (or the stretches
between markers) under them, markers as small ticks, and stretches with nothing on screen in red.
Hover for the time. **Click** a frame to make it the thumbnail; **double-click** to go there in the
Editor.

## Checks

The checks run each time you open the tab, and again a moment after each edit while it's open.
**Check Again** runs them now. A green tick is fine, an amber mark is worth a look, and a grey *i* is
a note.

- **Unsaved project.** File names and History follow the project's name; **Save** saves it. Outputs, folder and
  details chosen before the first save carry over to the saved project, and the files take its name.
- **Offline media.** Events whose file is missing. **Go There** moves the cursor to the first.
- **Nothing on screen.** A second or more with no picture on any track. **Go There** shows it.
- **Loudness.** The final mix is measured in the background when you open Deliver (as in
  [Audio Finishing](audio-finishing.md)); choose a target, and press **Measure** to measure it again after changes. The meter shows the integrated loudness against the
  target: green when it is within 1 LU, amber when not, red when the true peak is over the ceiling.
  **Fix...** opens Audio Finishing.
- **YouTube chapters.** From the story chapters or the markers. YouTube shows chapters only when
  there are three or more and each is at least 10 seconds; the check names the ones that break that.
- **Length limits.** A ticked output whose platform takes less than the whole edit (YouTube Shorts:
  3 minutes). **Trim** renders that output from the start up to the limit; **Whole Edit** undoes it.
- **Captions.** How many caption events go into the pack and into subtitle tracks: the text events on a track named
  **Captions** (or **Subtitles**), not titles on other tracks.

## Outputs

Each output shows its frame size, rate, codecs and an estimated file size (`~` when it depends on
the picture, for quality-based templates), and the file it writes in **Folder**: the project's name
and the template's short name, such as `Trip - YouTube 1080p.mp4` or `Trip - MP3.mp3`.

- A new project starts with no outputs. **Add Output** adds a pack: YouTube (1080p and Shorts),
  Social (Reels, TikTok, square), Audio (MP3 and WAV), Masters (ProRes HQ and lossless FFV1) or
  Share (a small preview and Discord), or any template, by its group (the ones listed already are greyed).
  **✕** takes an output out.
- **⚙** changes one output without changing its template: **Size** (2160p down to 480p, on the short side, the
  shape kept), **Quality** (higher for a bigger file, lower for a smaller one: a half more or a third less bitrate,
  or 4 steps of CRF) and **Range** (the whole edit or the timeline's region). **Back to the Template** undoes them.
  A changed output's ⚙ is coloured and its details say what changed. These are saved in the project.
- The ticked outputs are rendered one after another through the [Render Queue](rendering.md), with
  the GPU encoder when there is one. Each shows its progress. Stopping the Render Queue part-way leaves the
  rest waiting, and the tab says so (*Stopped: 3 of 5 rendered*); outputs rendered before don't count again.
- Under the list: how many outputs, about how big they'll be together, and the free space where they
  go (in red when they might not fit), then **Open Folder** (the folder they go in) and **Render**, which renders
  every ticked output. While it works, under them: which one, a progress bar and about how long is left, and
  **Render** reads **Stop**. With checks to look at, Render asks once first (**Render Anyway**, or **Look at the
  Checks**).
- A rendered output (this time or before) shows **Play** and **Show in Folder** on its row.

The outputs, the ticks, the folder, the loudness target and the publish pack's title, description and tags are saved in
the project file, so they go with the project to another computer (a folder that isn't there falls back to the
project's own folder). Projects from before 0.8.0 bring them in from this computer's settings the first time Deliver
opens them.
The folder starts as the project's own folder.

## Publish pack

- **Title.** Starts as the project's name. It is drawn on the thumbnail.
- **Thumbnail.** Starts on the middle of the first chapter (or of the edit). Click a frame in the strip, or
  **Use Cursor Frame**: 1280x720 with the title in large outlined type.
- **Tags.** Comma-separated, with YouTube's 500-character count.
- **Description.** With YouTube's 5000-character count. **Insert** puts in placeholders filled in
  when it is copied or saved: `{chapters}` (the YouTube chapter lines), `{tracklist}` (the chosen
  audio track's events as `01. Name - 04:19`, for an album video), `{title}`, `{length}` and `{date}`.
- **Copy Description** puts it on the clipboard, filled in. **Save Pack** writes the title,
  description and tags (`Name - description.txt`), the thumbnail (`Name - thumbnail.jpg`, under
  2 MB) and the captions (`Name.srt`) into the output folder.

## AI control

An AI assistant connected through [AI control](ai-control.md) can do all of this with the `deliver`
tool: read the checks, set up the outputs, render them, and write the title, description and tags
from the story chapters and the script, then save the pack. What it writes appears here to review.

## History

Every render of the project is listed, newest first: from this tab, **Render As**, the Render Queue
and AI control, with each file's length as read from the file (amber when it can't be read or isn't
as long as rendered) and size. **Play** (or a double-click) opens it, **Show in Folder** shows it, and
**Render Again** renders it again with the same template (and the output's ⚙ changes), over the same file.
Until the project has a render, History is one line and the Publish Pack takes the room.
