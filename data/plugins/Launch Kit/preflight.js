// Launch Kit: a pre-flight checklist from the Deliver tab's checks, its publish pack and the edit itself.

const r = mvp.call("deliver", { action: "check" });
const p = mvp.call("get_project");
const two = n => (n < 10 ? "0" : "") + n;
const clock = s => Math.floor(s / 60) + ":" + two(Math.floor(s % 60));
const size = b => b > 1e9 ? (b / 1e9).toFixed(1) + " GB" : Math.round(b / 1e6) + " MB";
const items = [];
const item = (ok, text) => items.push((ok ? "✓ " : "✗ ") + text) && ok;

mvp.log("Launch pre-flight: " + (p.file ? String(p.file).replace(/^.*[\\/]/, "") : "(not saved yet)") + ", " + clock(r.seconds) + " long");
mvp.log("");

let ready = 0, total = 0;
const check = (ok, text) => {
    total++;
    if (item(ok, text))
        ready++;
};
check(r.seconds > 0, r.seconds > 0 ? "the edit is " + clock(r.seconds) + " long" : "the timeline is empty");
check(r.problems === 0, r.problems ? r.problems + " of the Deliver tab's checks need a look (below)" : "the Deliver tab's checks pass");
check(!!r.title, r.title ? "title: " + r.title : "no title yet (Write the Description suggests one)");
check(!!r.description, r.description ? "a description (" + r.description.length + " characters)" : "no description yet (Write the Description writes one)");
check(!!r.tags, r.tags ? "tags: " + r.tags.split(",").length : "no tags yet");
check(r.thumbnail_time !== undefined, r.thumbnail_time !== undefined ? "thumbnail at " + clock(r.thumbnail_time)
                                                                     : "no thumbnail picked (Find a Thumbnail picks one)");
let chapters = { chapters: "", warnings: [] };
try {
    chapters = mvp.call("youtube_publish", { action: "chapters" });
} catch (e) {}
const chapterLines = String(chapters.chapters || "").split(/\r?\n/).filter(l => l.trim()).length;
check(chapterLines >= 3 && !(chapters.warnings || []).length,
      chapterLines ? chapterLines + " chapters" + ((chapters.warnings || []).length ? " (YouTube won't show them: " + chapters.warnings.join("; ") + ")" : "")
                   : "no chapters (markers or story chapters make them)");
let captions = 0;
for (const t of p.tracks)
    if (/caption|subtitle/i.test(t.name))
        captions += t.events.length;
check(captions > 0, captions ? captions + " captions" : "no captions (Tools > Captions > Auto Captions)");
if (r.loudness)
    check(true, "the mix measures " + r.loudness.integrated_lufs.toFixed(1) + " LUFS, peaks at " + r.loudness.true_peak_dbtp.toFixed(1)
                + " dBTP (target: " + r.loudness_target + ")");
else
    check(false, "the loudness isn't measured yet (Make the Release measures and sets it)");
const ticked = (r.outputs || []).filter(o => o.ticked);
check(ticked.length > 0, ticked.length ? ticked.length + " output(s): " + ticked.map(o => o.template).join(", ") + " (about "
                                         + size(r.total_estimated_bytes) + ")" : "no outputs ticked");
if (r.free_bytes !== undefined && r.total_estimated_bytes > 0)
    check(r.free_bytes > r.total_estimated_bytes * 1.2, size(r.free_bytes) + " free where they go");

for (const line of items)
    mvp.log(line);
const notes = (r.checks || []).filter(c => c.status !== "ok");
if (notes.length) {
    mvp.log("");
    mvp.log("From the Deliver tab:");
    for (const c of notes)
        mvp.log((c.status === "look" ? "  ! " : "  · ") + c.text);
}
mvp.log("");
mvp.log("Ready: " + ready + "/" + total + (ready === total ? ": cleared for launch" : ""));
