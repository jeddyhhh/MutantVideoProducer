// Marker Board: a marker (or a region) at the cursor or at a time, then the list again.
const two = n => (n < 10 ? "0" : "") + n;
const clock = s => {
    const whole = Math.floor(Math.max(0, s || 0)), h = Math.floor(whole / 3600), m = Math.floor(whole / 60) % 60;
    return (h ? h + ":" + two(m) : m) + ":" + two(whole % 60) + "." + two(Math.floor(((s || 0) % 1) * 100));
};
// Every marker and region, sorted by time, numbered from 1 (Go to a Marker takes that number).
function listMarkers() {
    const markers = mvp.call("get_project").markers.slice().sort((a, b) => a.time - b.time);
    markers.forEach((m, i) => mvp.log((i + 1) + ".  " + clock(m.time) + "  " + (m.name || "(no name)")
                                      + (m.length > 0 ? "  (region, " + m.length.toFixed(1) + " s)" : "")));
    mvp.log(markers.length ? markers.length + (markers.length === 1 ? " marker" : " markers")
                           : "No markers yet: add one with Add a Marker, or press M on the timeline");
    return markers;
}

const at = mvp.args.where === "time" ? mvp.args.time : mvp.call("get_project").cursor;
mvp.call("add_marker", { time: at, name: mvp.args.name.trim(), length: mvp.args.length });
mvp.log("Added \"" + (mvp.args.name.trim() || "(no name)") + "\" at " + clock(at));
mvp.log("");
listMarkers();
