// Project Overview: take the files nothing uses out of Project Media (media remove refuses one that is in use).

const p = mvp.call("get_project");
const used = {};
for (const t of p.tracks)
    for (const e of t.events)
        if (e.media_id !== undefined)
            used[e.media_id] = true;

let removed = 0;
for (const m of p.media) {
    if (used[m.media_id] || (mvp.args.offline && m.online !== false))
        continue;
    mvp.call("media", { action: "remove", media_id: m.media_id });
    mvp.log("Removed " + String(m.path).replace(/^.*[\/]/, ""));
    removed++;
}
mvp.log(removed ? "Removed " + removed + " unused " + (removed === 1 ? "file" : "files") + " (Edit > Undo brings them back)"
                : "Nothing to remove: every file is used");
