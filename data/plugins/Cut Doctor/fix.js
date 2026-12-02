// Cut Doctor: flash frames out, then small gaps closed (the shot before runs on, or else the shot after starts earlier).

const args = mvp.args;
let p = mvp.call("get_project");
const fps = p.fps || 30, frame = 1 / fps;
const fileName = id => String((p.media.find(m => m.media_id === id) || {}).path || "?").replace(/^.*[\\/]/, "");

let flashes = 0;
if (args.flash > 0) {
    const ids = [];
    for (const t of p.tracks)
        if (t.type === "video" && !t.locked)
            for (const e of t.events)
                if (e.media_id !== undefined && e.length < args.flash * frame - 1e-6) {
                    ids.push(e.event_id);
                    mvp.log("Took out " + Math.max(1, Math.round(e.length * fps)) + " frame(s) of " + fileName(e.media_id) + " on " + t.name);
                }
    if (ids.length)
        mvp.call("delete_events", { event_ids: ids });
    flashes = ids.length;
    p = mvp.call("get_project");
}

let closed = 0, left = 0;
if (args.gap > 0) {
    const media = {};
    for (const m of p.media)
        media[m.media_id] = m;
    const spareAfter = e => {
        const m = media[e.media_id];
        if (e.media_id === undefined || !m || m.still || e.reverse)
            return 1e9;
        return (m.seconds - ((e.source_in || 0) + e.length * (e.speed || 1))) / (e.speed || 1);
    };
    const spareBefore = e => (e.media_id === undefined || e.reverse ? 1e9 : (e.source_in || 0) / (e.speed || 1));
    for (const t of p.tracks) {
        if (t.type !== "video" || t.locked)
            continue;
        const events = t.events.slice().sort((a, b) => a.start - b.start);
        for (let i = 1; i < events.length; ++i) {
            const a = events[i - 1], b = events[i], gap = b.start - a.end;
            if (gap <= frame / 2 || gap >= args.gap)
                continue;
            try {
                if (spareAfter(a) >= gap) {
                    mvp.call("edit_event", { event_id: a.event_id, length: a.length + gap });
                    a.length += gap;
                    a.end = b.start;
                } else if (spareBefore(b) >= gap) {
                    const change = { event_id: b.event_id, start: a.end, length: b.length + gap };
                    if (b.source_in !== undefined)
                        change.source_in = Math.max(0, b.source_in - gap * (b.speed || 1));
                    mvp.call("edit_event", change);
                    b.start = a.end;
                    b.length += gap;
                } else {
                    left++;
                    continue;
                }
                closed++;
            } catch (e) {
                left++;
            }
        }
    }
}
mvp.log((flashes ? "Took out " + flashes + " flash frame(s)" : "No flash frames") + "; "
        + (closed ? "closed " + closed + " gap(s)" : "no gaps closed")
        + (left ? "; " + left + " gap(s) left (no frames to spare either side)" : "")
        + (flashes || closed ? " (Edit > Undo puts it back)" : ""));
