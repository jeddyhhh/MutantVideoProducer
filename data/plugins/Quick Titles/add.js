// Quick Titles: a title on the Titles track (made on top when there isn't one), then the list again.
const two = n => (n < 10 ? "0" : "") + n;
const clock = s => {
    const whole = Math.floor(Math.max(0, s || 0)), h = Math.floor(whole / 3600), m = Math.floor(whole / 60) % 60;
    return (h ? h + ":" + two(m) : m) + ":" + two(whole % 60);
};
// Every event with words, by time: "0:12  Titles  Chapter one".
function listTitles() {
    const titles = [];
    for (const t of mvp.call("get_project").tracks)
        for (const e of t.events)
            if (e.text !== undefined)
                titles.push({ at: e.start, end: e.end, track: t.name, text: String(e.text).replace(/\s+/g, " ") });
    titles.sort((a, b) => a.at - b.at);
    for (const t of titles)
        mvp.log(clock(t.at) + "-" + clock(t.end) + "  " + t.track + "  " + (t.text || "(empty)"));
    mvp.log(titles.length ? titles.length + (titles.length === 1 ? " title" : " titles") : "No titles yet: add one with Add a Title");
}

const words = mvp.args.text.trim();
if (!words)
    throw new Error("type the words first");
const project = mvp.call("get_project");
let track = project.tracks.findIndex(t => t.name === "Titles" && t.type === "video");
if (track < 0) {
    track = mvp.call("add_track", { type: "video" }).index; // (a new video track goes on top)
    mvp.call("edit_track", { track: track, name: "Titles" });
}
const at = mvp.args.where === "time" ? mvp.args.time : project.cursor;
mvp.call("add_text", { preset: mvp.args.style, text: words, at: at, length: mvp.args.length, track: track,
                       params: { color: mvp.args.color } });
mvp.log("Added \"" + words + "\" at " + clock(at));
mvp.log("");
listTitles();
