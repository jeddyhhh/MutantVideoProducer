// Project Overview: a summary of get_project, one line at a time (the tab shows them all, the status bar the last).

const p = mvp.call("get_project");
const two = n => (n < 10 ? "0" : "") + n;
const clock = s => {
    s = Math.max(0, Math.round(s || 0));
    const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60;
    return (h ? h + ":" + two(m) : m) + ":" + two(s % 60);
};
const fileName = path => String(path || "").replace(/^.*[\/]/, "");

// (not unsaved_changes: while a plugin runs, its undo step is open, so the project always reads as changed)
mvp.log(p.file ? fileName(p.file) : "(not saved yet)");
mvp.log(p.width + " x " + p.height + ", " + p.fps + " fps, " + clock(p.duration) + " long");
mvp.log("");

const uses = {}, effects = {};
let events = 0, generated = 0;
mvp.log("Tracks");
p.tracks.forEach((t, i) => {
    let covered = 0;
    for (const e of t.events) {
        events++;
        covered += e.length || 0;
        if (e.media_id !== undefined)
            uses[e.media_id] = (uses[e.media_id] || 0) + 1;
        else
            generated++;
        for (const fx of e.effects || [])
            effects[fx.name || fx.type] = (effects[fx.name || fx.type] || 0) + 1;
    }
    const flags = [t.muted ? "muted" : "", t.locked ? "locked" : ""].filter(Boolean).join(", ");
    mvp.log("  " + (i + 1) + ". " + t.name + " (" + t.type + "): " + t.events.length + " events, " + clock(covered)
            + (flags ? " (" + flags + ")" : ""));
});
if (!p.tracks.length)
    mvp.log("  (none)");

mvp.log("");
const unused = p.media.filter(m => !uses[m.media_id]);
const offline = p.media.filter(m => m.online === false);
mvp.log("Media: " + p.media.length + " files, " + unused.length + " unused, " + offline.length + " missing");
for (const m of unused.slice(0, 15))
    mvp.log("  unused: " + fileName(m.path));
if (unused.length > 15)
    mvp.log("  ...and " + (unused.length - 15) + " more");
for (const m of offline.slice(0, 15))
    mvp.log("  missing: " + m.path);

const top = Object.keys(effects).sort((a, b) => effects[b] - effects[a]).slice(0, 8);
if (top.length) {
    mvp.log("");
    mvp.log("Effects used most");
    for (const name of top)
        mvp.log("  " + name + ": " + effects[name] + (effects[name] === 1 ? " event" : " events"));
}

const regions = p.markers.filter(m => m.length > 0).length;
mvp.log("");
mvp.log("Markers: " + (p.markers.length - regions) + ", regions: " + regions);
mvp.log("Selected: " + ((p.selected || []).length) + " events; cursor at " + clock(p.cursor));
mvp.log(events + " events (" + generated + " generated) on " + p.tracks.length + " tracks; " + unused.length + " unused files");
