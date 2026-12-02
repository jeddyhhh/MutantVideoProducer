// Beat Cutter: the edit against the music's beat, drawn as lanes on a canvas tab. Top to bottom: the ruler (bars and
// beats, click to move the cursor, shift-drag to pick a stretch), the picture (a thumbnail for each shot, each cut
// green on the beat or red off it), the beats (click one to cut there) and the music's waveform.

const C = mvp.canvas;
const FONT = 12;

// ---- What's in the project
let project = mvp.call("get_project");
let fps = project.fps || 30, frame = 1 / fps;
let musicChoice = -1, pictureChoice = -1; // (-1: found by themselves)
let music = -1, picture = -1;
let edits = 0; // (counts the project's changes: thumbnails and the drawing follow it)
const fileName = id => {
    const m = project.media.filter(m => m.media_id === id)[0];
    return m ? String(m.path).replace(/^.*[\\/]/, "") : "";
};
function findTracks() {
    // The music: the audio track chosen, else one named for music, else the one with the most sound on it.
    music = -1;
    let most = 0;
    project.tracks.forEach((t, i) => {
        if (t.type !== "audio" || !t.events.length)
            return;
        const length = t.events.reduce((s, e) => s + e.length, 0) * (/music|song|score|beat/i.test(t.name) ? 100 : 1);
        if (length > most) {
            most = length;
            music = i;
        }
    });
    if (musicChoice >= 0 && project.tracks[musicChoice] && project.tracks[musicChoice].type === "audio")
        music = musicChoice;
    // The picture: the video track chosen, else the top one with footage on it.
    picture = -1;
    project.tracks.forEach((t, i) => {
        if (picture < 0 && t.type === "video" && t.events.some(e => e.media_id !== undefined))
            picture = i;
    });
    if (pictureChoice >= 0 && project.tracks[pictureChoice] && project.tracks[pictureChoice].type === "video")
        picture = pictureChoice;
}
function refresh() {
    project = mvp.call("get_project");
    fps = project.fps || 30;
    frame = 1 / fps;
    findTracks();
    edits++;
}
findTracks();

// ---- The beat: found once for the music as it lies on the timeline, and kept (until the music moves)
let beats = [], bpm = 0;
const musicSignature = () => music < 0 ? "" : JSON.stringify(project.tracks[music].events.map(e => [e.media_id, e.start, e.source_in, e.length]));
const keptBeats = mvp.load("beats");
if (keptBeats && keptBeats.signature === musicSignature()) {
    beats = keptBeats.beats;
    bpm = keptBeats.bpm;
}
let message = beats.length ? "" : "PRESS ANALYSE BEATS: THE MUSIC'S BEAT IS FOUND ONCE AND KEPT";
function analyse() {
    if (music < 0) {
        message = "NO MUSIC: PUT A SONG ON AN AUDIO TRACK FIRST";
        return;
    }
    // detect_beats marks every beat; the marks are read, and mvp.rollback() takes them away again.
    const seen = {};
    for (const m of project.markers)
        seen[m.time.toFixed(4) + "|" + (m.name || "")] = true;
    const end = project.duration;
    let from = 0, found = null;
    for (let i = 0; i < 12 && from < end - 1; ++i) {
        found = mvp.call("detect_beats", { every: 1, from: from, to: end });
        if (!found.scanned_to || found.scanned_to >= end - 0.5)
            break;
        from = found.scanned_to;
    }
    beats = mvp.call("get_project").markers.filter(m => !seen[m.time.toFixed(4) + "|" + (m.name || "")]).map(m => m.time).sort((a, b) => a - b);
    mvp.rollback();
    bpm = found ? found.bpm : 0;
    mvp.save("beats", { signature: musicSignature(), beats: beats, bpm: bpm });
    message = beats.length + " BEATS AT " + Math.round(bpm) + " BPM";
}

// ---- The grid: a cut every beat, every other, every bar or every two
let grid = 1;
const gridBeats = () => beats.filter((t, i) => i % grid === 0);
function nearestBeat(t, list) {
    let best = null;
    for (const b of list || gridBeats())
        if (best === null || Math.abs(b - t) < Math.abs(best - t))
            best = b;
    return best;
}

// ---- The picture track's shots and cuts
function shots() {
    return picture < 0 ? [] : project.tracks[picture].events.slice().sort((a, b) => a.start - b.start);
}
function cuts() {
    const out = [], list = shots();
    for (let i = 1; i < list.length; ++i)
        if (Math.abs(list[i - 1].end - list[i].start) < frame / 2)
            out.push({ time: list[i].start, left: list[i - 1], right: list[i] });
    return out;
}
const media = id => project.media.filter(m => m.media_id === id)[0];
const spareAfter = e => {
    const m = media(e.media_id);
    return e.media_id === undefined || !m || m.still || e.reverse ? 1e9 : (m.seconds - ((e.source_in || 0) + e.length * (e.speed || 1))) / (e.speed || 1);
};
const spareBefore = e => (e.media_id === undefined || e.reverse ? 1e9 : (e.source_in || 0) / (e.speed || 1));
const startAt = (e, to) => {
    const shift = to - e.start, change = { event_id: e.event_id, start: to, length: e.length - shift };
    if (e.source_in !== undefined)
        change.source_in = Math.max(0, e.source_in + shift * (e.speed || 1));
    return change;
};
// Moves a cut: the shot before runs on (or stops sooner), the shot after starts later (or sooner) in its file.
function moveCut(cut, to) {
    to = Math.round(to * fps) / fps;
    const shift = to - cut.time, a = cut.left, b = cut.right;
    if (Math.abs(shift) < frame / 2)
        return true;
    if (shift > 0 ? spareAfter(a) < shift || b.length - shift < 2 * frame : spareBefore(b) < -shift || a.length + shift < 2 * frame)
        return false;
    if (shift > 0) {
        mvp.call("edit_event", startAt(b, to));
        mvp.call("edit_event", { event_id: a.event_id, length: a.length + shift });
    } else {
        mvp.call("edit_event", { event_id: a.event_id, length: a.length + shift });
        mvp.call("edit_event", startAt(b, to));
    }
    return true;
}
function cutAt(t) {
    const e = shots().filter(e => e.start + 2 * frame < t && e.end - 2 * frame > t)[0];
    if (!e) {
        message = "NO SHOT THERE TO CUT";
        return;
    }
    mvp.call("split", { event_ids: [e.event_id], time: t });
    message = "CUT AT " + clock(t);
}
function joinCut(cut) {
    const a = cut.left, b = cut.right;
    const continuous = a.media_id !== undefined && a.media_id === b.media_id && !a.reverse && !b.reverse
                       && Math.abs((b.source_in || 0) - ((a.source_in || 0) + a.length * (a.speed || 1))) < frame;
    if (!continuous) {
        message = "TWO DIFFERENT SHOTS: DRAG THE CUT INSTEAD";
        return;
    }
    mvp.call("delete_events", { event_ids: [b.event_id] });
    mvp.call("edit_event", { event_id: a.event_id, length: a.length + b.length });
    message = "JOINED";
}
function snapAll(from, to) {
    let moved = 0, stuck = 0;
    for (const c of cuts()) {
        if (c.time < from || c.time > to)
            continue;
        const b = nearestBeat(c.time);
        if (b === null || Math.abs(b - c.time) < frame / 2 || Math.abs(b - c.time) > 60 / Math.max(bpm, 30) * grid / 2 + frame)
            continue;
        refresh();
        const fresh = cuts().filter(x => Math.abs(x.time - c.time) < frame / 2)[0];
        if (fresh && moveCut(fresh, b))
            moved++;
        else
            stuck++;
    }
    message = "SNAPPED " + moved + " CUT" + (moved === 1 ? "" : "S") + (stuck ? "; " + stuck + " HAD NO FRAMES TO SPARE" : "");
}
function montage(from, to) {
    // beat_montage cuts to markers: markers on the grid's beats go in for it, and come out again after (any of the
    // project's own markers in the stretch are put back as they were).
    const own = project.markers.filter(m => m.time >= from - 1e-6 && m.time <= to + 1e-6);
    const marks = gridBeats().filter(b => b >= from - 1e-6 && b <= to + 1e-6);
    if (marks.length < 2) {
        message = "PICK A STRETCH OF AT LEAST TWO CUTS";
        return;
    }
    for (const b of marks)
        mvp.call("add_marker", { time: b, name: "beat" });
    const videos = project.media.filter(m => !m.still && m.width && m.seconds > 1).map(m => m.media_id);
    mvp.call("beat_montage", { every: 1, from: from, to: to, media_ids: videos, seed: Math.floor(Math.random() * 1000) + 1 });
    mvp.call("remove_markers", { from: from - 0.001, to: to + 0.001 });
    for (const m of own)
        mvp.call("add_marker", { time: m.time, name: m.name || "", length: m.length || 0 });
    pictureChoice = -1;
    message = "MONTAGE: " + (marks.length - 1) + " SHOTS ON A NEW TRACK, " + clock(from) + " TO " + clock(to);
}

// ---- The view: which stretch of the timeline the lanes show
let view = { from: 0, span: 20 };
let selection = null; // {from, to}
let playing = false;
const two = n => (n < 10 ? "0" : "") + n;
const clock = s => Math.floor(Math.max(0, s) / 60) + ":" + two(Math.floor(Math.max(0, s) % 60)) + "." + Math.floor((Math.max(0, s) % 1) * 10);
let W = 0, H = 0, L = {};
function layout() {
    W = C.width();
    H = C.height();
    const lx = 118, top = 104;
    const free = H - top - 40;
    L = { lx: lx, lw: W - lx - 20, ruler: { y: top, h: 30 } };
    L.picture = { y: top + 36, h: Math.max(60, free * 0.42) };
    L.beats = { y: L.picture.y + L.picture.h + 8, h: 54 };
    L.wave = { y: L.beats.y + L.beats.h + 8, h: Math.max(40, H - 40 - (L.beats.y + L.beats.h + 8)) };
    const names = [["ANALYSE BEATS", "analyse"], ["SNAP CUTS", "snap"], ["MONTAGE", "montage"]];
    L.buttons = [];
    let x = W - 20;
    for (let i = names.length - 1; i >= 0; --i) {
        const w = C.textWidth(names[i][0], 13, true) + 30;
        x -= w;
        L.buttons.unshift({ label: names[i][0], id: names[i][1], x: x, y: 18, w: w, h: 34 });
        x -= 10;
    }
    L.grid = [];
    let gx = L.lx;
    for (const g of [[1, "BEAT"], [2, "½ BAR"], [4, "BAR"], [8, "2 BARS"]]) {
        const w = C.textWidth(g[1], FONT, true) + 22;
        L.grid.push({ value: g[0], label: g[1], x: gx, y: 66, w: w, h: 26 });
        gx += w + 6;
    }
    L.tracks = [{ id: "picture", x: gx + 24, y: 66, w: 210, h: 26 }, { id: "music", x: gx + 244, y: 66, w: 210, h: 26 }];
}
const tx = t => L.lx + (t - view.from) / view.span * L.lw;
const xt = x => view.from + (x - L.lx) / L.lw * view.span;
const inside = (r, x, y) => x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;

// ---- What's under the mouse
function hit(x, y) {
    for (const b of L.buttons)
        if (inside(b, x, y))
            return { kind: "button", id: b.id };
    for (const g of L.grid)
        if (inside(g, x, y))
            return { kind: "grid", value: g.value };
    for (const t of L.tracks)
        if (inside(t, x, y))
            return { kind: "track", id: t.id };
    if (x < L.lx || x > L.lx + L.lw)
        return null;
    if (y >= L.ruler.y && y <= L.ruler.y + L.ruler.h)
        return { kind: "ruler" };
    if (y >= L.picture.y && y <= L.picture.y + L.picture.h) {
        for (const c of cuts())
            if (Math.abs(tx(c.time) - x) <= 6)
                return { kind: "cut", cut: c };
        return { kind: "picture" };
    }
    if (y >= L.beats.y && y <= L.beats.y + L.beats.h) {
        const b = nearestBeat(xt(x));
        if (b !== null && Math.abs(tx(b) - x) <= 10)
            return { kind: "beat", time: b };
        return { kind: "beats" };
    }
    return null;
}

// ---- The mouse and keys
let drag = null, hover = null, mouse = { x: 0, y: 0 };
function onMouseDown(x, y, button, mods) {
    const h = hit(x, y);
    if (!h)
        return;
    if (button === "right") {
        if (h.kind === "cut") {
            joinCut(h.cut);
            refresh();
        } else {
            selection = null;
        }
        return;
    }
    if (h.kind === "button") {
        if (h.id === "analyse")
            analyse();
        else if (!beats.length)
            message = "ANALYSE THE BEATS FIRST";
        else if (h.id === "snap")
            selection ? snapAll(selection.from, selection.to) : snapAll(view.from, view.from + view.span);
        else if (!selection)
            message = "SHIFT-DRAG ALONG THE RULER OR THE BEATS TO PICK A STRETCH FOR THE MONTAGE";
        else
            montage(selection.from, selection.to);
        refresh();
    } else if (h.kind === "grid") {
        grid = h.value;
    } else if (h.kind === "track") {
        // (the next track of that kind, round and round)
        const kind = h.id === "picture" ? "video" : "audio", now = h.id === "picture" ? picture : music;
        const list = [];
        project.tracks.forEach((t, i) => {
            if (t.type === kind && t.events.length)
                list.push(i);
        });
        if (list.length) {
            const next = list[(list.indexOf(now) + 1) % list.length];
            if (h.id === "picture")
                pictureChoice = next;
            else
                musicChoice = next;
            findTracks();
            edits++;
            if (h.id === "music") {
                beats = [];
                message = "NEW MUSIC TRACK: ANALYSE ITS BEATS";
            }
        }
    } else if (mods && mods.shift && (h.kind === "ruler" || h.kind === "beats" || h.kind === "beat")) {
        const b = nearestBeat(xt(x));
        drag = { kind: "select", from: b !== null ? b : xt(x) };
        selection = { from: drag.from, to: drag.from };
    } else if (h.kind === "ruler") {
        drag = { kind: "seek" };
        seek(xt(x));
    } else if (h.kind === "cut") {
        drag = { kind: "cut", cut: h.cut, to: h.cut.time };
    } else if (h.kind === "beat") {
        cutAt(h.time);
        refresh();
    }
}
function onMouseMove(x, y, held, mods) {
    mouse = { x: x, y: y };
    hover = hit(x, y);
    if (drag && drag.kind === "seek")
        seek(xt(x));
    else if (drag && drag.kind === "select") {
        const b = nearestBeat(xt(x));
        const t = b !== null ? b : xt(x);
        selection = { from: Math.min(drag.from, t), to: Math.max(drag.from, t) };
    } else if (drag && drag.kind === "cut") {
        const b = nearestBeat(xt(x));
        drag.to = mods && mods.alt || b === null ? Math.round(xt(x) * fps) / fps : b; // (alt: free, frame by frame)
    }
    C.cursor(drag && drag.kind === "cut" ? "grabbing" : !hover ? "default" : hover.kind === "cut" ? "grab"
             : hover.kind === "beat" ? "cross" : hover.kind === "ruler" ? "pointer" : hover.kind === "button" || hover.kind === "grid" || hover.kind === "track" ? "pointer" : "default");
}
function onMouseUp() {
    if (drag && drag.kind === "cut") {
        if (Math.abs(drag.to - drag.cut.time) >= frame / 2) {
            message = moveCut(drag.cut, drag.to) ? "CUT MOVED TO " + clock(drag.to) : "NO FRAMES TO SPARE TO MOVE IT THAT FAR";
            refresh();
        }
    } else if (drag && drag.kind === "select" && selection && selection.to - selection.from < frame) {
        selection = null;
    }
    drag = null;
}
function onWheel(x, y, steps, mods) {
    if (mods && mods.ctrl) { // (zoom about the mouse)
        const at = xt(x), span = Math.max(2, Math.min(600, view.span * Math.pow(0.8, steps)));
        view.from = Math.max(0, at - (x - L.lx) / L.lw * span);
        view.span = span;
    } else {
        view.from = Math.max(0, view.from - steps * view.span * 0.15);
    }
}
function seek(t) {
    mvp.call("transport", { action: "seek", time: Math.max(0, t) });
    project.cursor = Math.max(0, t);
}
function onKey(key) {
    if (key === "Space") {
        playing = !playing;
        mvp.call("transport", { action: playing ? "play" : "stop" });
    } else if (key === "C" && beats.length) {
        cutAt(nearestBeat(project.cursor));
        refresh();
    } else if ((key === "Left" || key === "Right") && beats.length) {
        const list = gridBeats(), now = project.cursor;
        const next = key === "Right" ? list.filter(b => b > now + 1e-3)[0] : list.filter(b => b < now - 1e-3).pop();
        if (next !== undefined)
            seek(next);
    } else if (key === "A") {
        analyse();
        refresh();
    } else if (key === "S" && beats.length) {
        selection ? snapAll(selection.from, selection.to) : snapAll(view.from, view.from + view.span);
        refresh();
    } else if (key === "1" || key === "2" || key === "4" || key === "8") {
        grid = Number(key);
    }
}
function onShow() {
    refresh();
}

// ---- Time: the cursor followed while playing
let t = 0, poll = 0;
function tick(dt) {
    t += dt;
    if (playing && (poll += dt) > 0.2) {
        poll = 0;
        project.cursor = mvp.call("get_project").cursor;
        if (project.cursor > view.from + view.span * 0.9)
            view.from = project.cursor - view.span * 0.1;
    }
}

// ---- Drawing
const hex2 = n => {
    const s = Math.max(0, Math.min(255, Math.round(n))).toString(16);
    return s.length < 2 ? "0" + s : s;
};
const withAlpha = (colour, a) => "#" + hex2(a * 255) + colour.slice(1);
function glowText(x, y, words, colour, px) {
    for (const d of [[-2, 0], [2, 0], [0, -2], [0, 2]])
        C.text(x + d[0], y + d[1], words, withAlpha(colour, 0.22), px, "left", true);
    C.text(x, y, words, colour, px, "left", true);
}
function lane(r, label, colour) {
    C.rect(L.lx, r.y, L.lw, r.h, "#120c22", "#2c2148", 1, 6);
    C.text(L.lx - 12, r.y + r.h / 2 - 7, label, colour, FONT, "right", true);
}
let pending = 0; // (thumbnails or a waveform not ready yet: the lanes are drawn again until they are)
function lanes() {
    let waiting = false;
    const v0 = view.from, v1 = view.from + view.span;
    lane(L.ruler, "BARS", "#00f0ff");
    lane(L.picture, picture >= 0 ? "PICTURE" : "NO PICTURE", "#ff2bd6");
    lane(L.beats, "BEATS", "#ffe600");
    lane(L.wave, music >= 0 ? "MUSIC" : "NO MUSIC", "#7cff4f");
    // The section picked
    if (selection) {
        const x0 = Math.max(L.lx, tx(selection.from)), x1 = Math.min(L.lx + L.lw, tx(selection.to));
        if (x1 > x0)
            C.rect(x0, L.ruler.y, x1 - x0, L.wave.y + L.wave.h - L.ruler.y, "#28ff2bd6", "#ff2bd6", 1);
    }
    // Bars and beats across every lane, numbered in the ruler
    C.clip(L.lx, L.ruler.y, L.lw, L.wave.y + L.wave.h - L.ruler.y);
    beats.forEach((b, i) => {
        if (b < v0 - 1 || b > v1 + 1)
            return;
        const x = tx(b), bar = i % 4 === 0, on = i % grid === 0;
        C.line(x, L.ruler.y + (bar ? 0 : 18), x, L.wave.y + L.wave.h, bar ? "#5000f0ff" : on ? "#2800f0ff" : "#14ffffff", bar ? 1.5 : 1);
        if (bar && view.span / L.lw * 40 < 60 / Math.max(bpm, 30) * 4)
            C.text(x + 4, L.ruler.y + 4, String(i / 4 + 1), "#00f0ff", 11, "left", true);
        const r = on ? (bar ? 7 : 5) : 2.5, cy = L.beats.y + L.beats.h / 2;
        C.circle(x, cy, r, on ? (bar ? "#ffe600" : "#b8a400") : "#5a5030");
    });
    if (!beats.length)
        C.text(L.lx + L.lw / 2, L.beats.y + L.beats.h / 2 - 7, message || " ", "#ffe600", FONT, "center", true);
    // Seconds along the ruler's foot
    const step = view.span > 120 ? 30 : view.span > 40 ? 10 : view.span > 12 ? 2 : 1;
    for (let s = Math.ceil(v0 / step) * step; s <= v1; s += step)
        C.text(tx(s) + 3, L.ruler.y + 17, clock(s).replace(/\.\d$/, ""), "#6c6290", 10, "left");
    // The shots: a thumbnail each (where there's room), the file's name, and the cuts
    const list = shots(), ph = L.picture.h - 10;
    for (const e of list) {
        if (e.end < v0 || e.start > v1)
            continue;
        const x0 = tx(e.start), x1 = tx(e.end), y = L.picture.y + 5;
        C.rect(x0 + 1, y, Math.max(1, x1 - x0 - 2), ph, "#241a40", "#4a3e6a", 1, 4);
        if (x1 - x0 > 26) {
            const thumbW = Math.min(x1 - x0 - 4, ph * 16 / 9);
            // (the shot's middle frame, tiled along it: one picture a shot, kept while the shot stays as it is)
            const mid = (e.start + e.end) / 2, key = e.media_id + "/" + e.source_in + "/" + e.start + "/" + e.length;
            for (let tx0 = x0 + 2; tx0 < Math.min(x1 - 2, L.lx + L.lw); tx0 += thumbW) {
                if (tx0 + thumbW < L.lx)
                    continue;
                if (!C.frame(mid, tx0, y + 1, Math.min(thumbW, x1 - 2 - tx0), ph - 2, key))
                    waiting = true;
            }
            C.rect(x0 + 2, y + ph - 20, Math.max(1, x1 - x0 - 4), 18, "#a0120a20");
            C.text(x0 + 6, y + ph - 18, e.media_id !== undefined ? fileName(e.media_id) : e.text || e.generator || "title", "#e0d8f0", 11, "left");
        }
    }
    for (const c of cuts()) {
        if (c.time < v0 || c.time > v1)
            continue;
        const b = beats.length ? nearestBeat(c.time) : null, off = b === null ? 0 : Math.round((c.time - b) * fps);
        const good = b !== null && off === 0, colour = !beats.length ? "#ffffff" : good ? "#7cff4f" : "#ff3b3b";
        const x = tx(c.time);
        C.line(x, L.picture.y + 2, x, L.picture.y + L.picture.h - 2, colour, hover && hover.cut && hover.cut.time === c.time ? 4 : 2.5);
        C.polygon([x - 6, L.picture.y, x + 6, L.picture.y, x, L.picture.y + 8], colour);
        if (beats.length && !good)
            C.text(x + 4, L.picture.y + 8, (off > 0 ? "+" : "") + off + "f", colour, 11, "left", true);
    }
    // The music
    if (music >= 0 && !C.wave(music, v0, v1, L.lx, L.wave.y + 4, L.lw, L.wave.h - 8, "#7cff4f"))
        waiting = true;
    C.unclip();
    return waiting;
}
function draw() {
    layout();
    C.clear("#0b0814");
    // The header: name, tempo, the grid and the tracks
    const version = JSON.stringify([W, H, view, grid, selection, edits, beats.length, bpm, message, picture, music,
                                    hover && hover.kind === "cut" ? hover.cut.time : -1, hover ? hover.id || hover.value || hover.kind : "", pending]);
    let waiting = false;
    C.layer("lanes", version, () => {
        glowText(20, 16, "BEAT//CUTTER", "#00f0ff", 28);
        C.text(240, 28, bpm ? Math.round(bpm) + " BPM" : "--- BPM", "#ffe600", 18, "left", true);
        for (const b of L.buttons) {
            const hot = hover && hover.id === b.id;
            C.rect(b.x, b.y, b.w, b.h, hot ? "#2a1b48" : "#1a1130", b.id === "montage" && selection ? "#ff2bd6" : "#00f0ff", 1.5, 8);
            C.text(b.x + b.w / 2, b.y + 10, b.label, "#d6f8ff", 13, "center", true);
        }
        C.text(L.lx - 12, 72, "CUT ON", "#9a90b8", FONT, "right", true);
        for (const g of L.grid) {
            const on = g.value === grid;
            C.rect(g.x, g.y, g.w, g.h, on ? "#ffe600" : "#1a1130", "#ffe600", 1, 6);
            C.text(g.x + g.w / 2, g.y + 6, g.label, on ? "#120a20" : "#ffe600", FONT, "center", true);
        }
        const pName = picture >= 0 ? (picture + 1) + " " + project.tracks[picture].name : "none";
        const mName = music >= 0 ? (music + 1) + " " + project.tracks[music].name : "none";
        for (const tr of L.tracks) {
            C.rect(tr.x, tr.y, tr.w, tr.h, "#1a1130", tr.id === "picture" ? "#ff2bd6" : "#7cff4f", 1, 6);
            const words = (tr.id === "picture" ? "PICTURE: " + pName : "MUSIC: " + mName) + " ▾";
            C.text(tr.x + 10, tr.y + 6, words.length > 28 ? words.slice(0, 27) + "…" : words, tr.id === "picture" ? "#ffb8f0" : "#c8ffb0", FONT, "left");
        }
        if (beats.length || message)
            C.text(W - 20, 72, message || " ", "#ffe600", FONT, "right", true);
        waiting = lanes();
        C.text(20, H - 26, "CLICK A BEAT: CUT THERE · DRAG A CUT: IT SNAPS TO THE BEATS (ALT: FREE) · RIGHT-CLICK A CUT: JOIN · "
               + "SHIFT-DRAG THE RULER: PICK A STRETCH · WHEEL: SCROLL, CTRL+WHEEL: ZOOM · SPACE: PLAY · ← →: BEAT · C: CUT HERE · A: ANALYSE · S: SNAP", "#6c6290", 11, "left");
    });
    if (waiting)
        pending++; // (drawn again next frame, with what has come in since)
    // What moves over the lanes: the cut being dragged, the playhead
    if (drag && drag.kind === "cut") {
        const x = tx(drag.to);
        C.line(x, L.picture.y - 4, x, L.wave.y + L.wave.h, "#ffffff", 2);
        C.text(x + 6, L.picture.y + L.picture.h - 36, clock(drag.to), "#ffffff", 12, "left", true);
    }
    const px = tx(project.cursor || 0);
    if (px >= L.lx && px <= L.lx + L.lw) {
        C.line(px, L.ruler.y, px, L.wave.y + L.wave.h, "#ff2bd6", 2);
        C.polygon([px - 7, L.ruler.y, px + 7, L.ruler.y, px, L.ruler.y + 10], "#ff2bd6");
    }
}
