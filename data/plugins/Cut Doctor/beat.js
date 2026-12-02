// Cut Doctor: every cut on a track slides to the nearest beat, if one is near and the footage has the frames.
// detect_beats marks the beats; their times are read, then mvp.rollback() takes the markers away again before editing.

const args = mvp.args;
const before = mvp.call("get_project");
const fps = before.fps || 30, frame = 1 / fps;
const seen = {};
for (const m of before.markers)
    seen[m.time.toFixed(4) + "|" + (m.name || "")] = true;
let found;
try {
    found = mvp.call("detect_beats", { every: 1 });
} catch (e) {
    throw new Error("no beat to cut to: " + e.message);
}
let beats = mvp.call("get_project").markers.filter(m => !seen[m.time.toFixed(4) + "|" + (m.name || "")]).map(m => m.time);
mvp.rollback(); // (the beat markers go again: only their times were wanted)
beats.sort((a, b) => a - b);
const step = { beat: 1, half: 2, bar: 4 }[args.grid] || 1;
beats = beats.filter((t, i) => i % step === 0);
if (beats.length < 2)
    throw new Error("found too few beats to cut to");

const p = mvp.call("get_project");
const track = p.tracks[Math.round(args.track) - 1];
if (!track || track.type !== "video")
    throw new Error("track " + Math.round(args.track) + " isn't a video track (the top one is 1)");
const media = {};
for (const m of p.media)
    media[m.media_id] = m;
const reach = Math.round(args.window) * frame;
const nearest = t => {
    let lo = 0, hi = beats.length - 1;
    while (hi - lo > 1) {
        const mid = (lo + hi) >> 1;
        if (beats[mid] < t)
            lo = mid;
        else
            hi = mid;
    }
    return Math.abs(beats[lo] - t) <= Math.abs(beats[hi] - t) ? beats[lo] : beats[hi];
};
// How far an event's footage can run on past its end, and back before its start (made pictures and stills: any).
const spareAfter = e => {
    const m = media[e.media_id];
    if (e.media_id === undefined || !m || m.still || e.reverse)
        return 1e9;
    return (m.seconds - ((e.source_in || 0) + e.length * (e.speed || 1))) / (e.speed || 1);
};
const spareBefore = e => (e.media_id === undefined || e.reverse ? 1e9 : (e.source_in || 0) / (e.speed || 1));
const edit = (e, change) => mvp.call("edit_event", Object.assign({ event_id: e.event_id }, change));
const startAt = (e, to) => { // (the event starts at `to`, its end staying put)
    const shift = to - e.start, change = { start: to, length: e.length - shift };
    if (e.source_in !== undefined)
        change.source_in = Math.max(0, e.source_in + shift * (e.speed || 1));
    return change;
};

const events = track.events.slice().sort((a, b) => a.start - b.start);
let moved = 0, total = 0, far = 0, tight = 0, onBeat = 0;
for (let i = 1; i < events.length; ++i) {
    const a = events[i - 1], b = events[i], cut = b.start;
    if (Math.abs(a.end - cut) > frame / 2)
        continue; // (not a cut: a gap or an overlap)
    const to = Math.round(nearest(cut) * fps) / fps, shift = to - cut;
    if (Math.abs(shift) < frame / 2) {
        onBeat++;
        continue;
    }
    if (Math.abs(shift) > reach + 1e-6) {
        far++;
        continue;
    }
    const roomy = shift > 0 ? spareAfter(a) >= shift && b.length - shift >= 2 * frame
                            : spareBefore(b) >= -shift && a.length + shift >= 2 * frame;
    if (!roomy) {
        tight++;
        continue;
    }
    // Make room first, then fill it: later, the next shot starts later and this one runs on; earlier, the other way.
    const aBefore = { length: a.length }, bBefore = startAt(b, b.start);
    try {
        if (shift > 0) {
            edit(b, startAt(b, to));
            edit(a, { length: a.length + shift });
        } else {
            edit(a, { length: a.length + shift });
            edit(b, startAt(b, to));
        }
    } catch (e) {
        try { edit(a, aBefore); edit(b, bBefore); } catch (ignored) {}
        tight++;
        continue;
    }
    const s = startAt(b, to);
    a.length += shift;
    a.end = to;
    b.start = to;
    b.length = s.length;
    if (s.source_in !== undefined)
        b.source_in = s.source_in;
    moved++;
    total += Math.abs(shift);
}
mvp.log("The music: " + Math.round(found.bpm) + " BPM; cutting on " + { beat: "every beat", half: "every other beat", bar: "every bar" }[args.grid]
        + " (" + beats.length + " places)");
if (onBeat)
    mvp.log(onBeat + " cut(s) were on the beat already");
if (far)
    mvp.log(far + " cut(s) were more than " + Math.round(args.window) + " frames from a beat: left where they are");
if (tight)
    mvp.log(tight + " cut(s) had no frames to spare in the footage: left where they are");
mvp.log(moved ? "Moved " + moved + " cut(s) onto the beat on " + track.name + ", by " + (total / moved * fps).toFixed(1)
                + " frames on average (Edit > Undo puts them back)"
              : "No cut needed moving on " + track.name);
