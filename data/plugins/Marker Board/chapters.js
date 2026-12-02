// Marker Board: the markers (not regions) as YouTube chapter lines, "0:00 Intro".

const two = n => (n < 10 ? "0" : "") + n;
const clock = s => {
    const whole = Math.floor(Math.max(0, s)), h = Math.floor(whole / 3600), m = Math.floor(whole / 60) % 60;
    return (h ? h + ":" + two(m) : m) + ":" + two(whole % 60);
};
const markers = mvp.call("get_project").markers.filter(m => !(m.length > 0)).sort((a, b) => a.time - b.time);
if (!markers.length)
    throw new Error("there are no markers to save");
if (!/\.txt$/i.test(mvp.args.output))
    throw new Error("save it as a .txt file");
const lines = markers.map((m, i) => clock(m.time) + " " + (m.name || "Chapter " + (i + 1)));
mvp.writeText(mvp.args.output, lines.join("\r\n") + "\r\n");
lines.forEach(l => mvp.log(l));
// YouTube shows chapters only when the first is at 0:00, there are three or more, and each is 10 seconds or longer.
const notes = [];
if (markers[0].time >= 1)
    notes.push("the first isn't at 0:00");
if (markers.length < 3)
    notes.push("there are fewer than three");
for (let i = 1; i < markers.length; ++i)
    if (markers[i].time - markers[i - 1].time < 10) {
        notes.push("some are less than 10 seconds apart");
        break;
    }
mvp.log("");
mvp.log("Saved " + markers.length + " chapters to " + mvp.args.output
        + (notes.length ? " (YouTube won't show them: " + notes.join(", ") + ")" : ""));
