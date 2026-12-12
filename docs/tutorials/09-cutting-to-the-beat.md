# 9. Cutting to the Beat

You learn: Detect Beats, markers and regions, the beat grid, Split at Markers, Beat Montage, looping a section,
a tempo map, Find Hits and PiP moves on the beat.

**Example project:** [cutting-to-the-beat](../../data/examples/cutting-to-the-beat.mvp)

## What's in it

- **Music**: 32 seconds of house music at 120 BPM.
- **Background**: one long plasma event.
- **Project Media**: the sample clip, in a *Clips* folder, rated 4 stars.

## 1. Find the beat

1. Press **Ctrl+B** (**Tools > Detect Beats**).
2. Set **Markers on** to *Every bar (4 beats)* and **Listen to** to *Everything*.
3. Click OK. A marker appears on every bar, numbered from the first beat. Detect Beats also sets
   the beat grid's tempo (120 BPM).

## 2. Markers

1. Press **]** and **[** to jump from marker to marker.
2. Double-click a marker and name it *Drop*.
3. Right-click it > colour, and pick red.
4. Play, and press **M** in time with the music: you drop markers as it plays.
5. Press **Ctrl+Z** to take those away again.

## 3. The beat grid

1. **Options > Grid > Beats**. Beats are drawn on the tracks, bars brighter.
2. Drag an event's edge: it snaps to the beats.

## 4. Cut on the bars

1. Select the plasma event.
2. **Tools > Split Selected Events at Markers**: it is cut on every bar.
3. Drag different effects from the Video FX list onto alternate pieces, for example **Invert** and
   **Kaleidoscope**: the look changes on every bar.

## 5. A beat montage

1. In Project Media, click the sample clip to select it.
2. **Tools > Make Beat Montage...**
3. **Cut**: *Every marker*. **Clips**: *Shuffled*.
4. Click OK. A new video track on top is filled with clips cut on every bar, each from a random part
   of the sample.
5. Run Detect Beats again with *Every beat* and make another montage for faster cuts.

## 6. Loop a section

1. Drag in the thin bar above the ruler from bar 5 to bar 9 to select that time.
2. Press **R**: it becomes a region. Double-click the region later to select it again.
3. Press **Q** and play: the section loops while you work on it.

## 7. A tempo map

A tempo map puts bars and beats on the ruler, even when the music speeds up or slows down.

1. **Options > Grid > Tempo Map > Tempo From the Music...** and click OK. The ruler now counts bars (1, 2, 3...) and
   a tempo lane shows 120 BPM above the tracks.
2. Drag an event's edge: it snaps to the beats of the map.

## 8. Find the hits

1. **Tools > Find Hits**. Kicks (orange), snares (blue), hi-hats (grey) and crashes (yellow) appear along the bottom
   of the ruler; drag the sliders to find more or fewer, then click OK.
2. Press **Shift+]** to jump to the next kick or snare, and **S** to split there: a cut on a hit.

## 9. PiP moves on the beat

1. In the **Effects** tab, open the **PiP** list.
2. Drag **Polaroids** onto one of the montage clips. Play: the pictures drop in on the beat and pile up.
3. In the clip's effects, change **Leave** to *Drop*: it falls away on its last beats.

![Find Hits: kicks (orange), snares (blue) and hi-hats (grey) along the bottom of the ruler](../screenshots/hits.png)

## Next

- [Speed, Slow Motion and Ramps](10-speed-and-ramps.md)
- [Audio](../audio.md#detect-beats), [Find Hits](../audio.md#find-hits), [Editing](../editing.md#markers-and-regions)
  and [PiP Effects](../pip-effects.md) in the guide.
