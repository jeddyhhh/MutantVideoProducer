// Cut Doctor: the edit's health, its pace over time and its problems, from get_project alone (it changes nothing).

const p = mvp.call("get_project");
const fps = p.fps || 30, frame = 1 / fps, end = p.duration || 0;
const two = n => (n < 10 ? "0" : "") + n;
const clock = s => {
    s = Math.max(0, s);
    return Math.floor(s / 60) + ":" + two(Math.floor(s % 60)) + "." + Math.floor((s % 1) * 10);
};
const media = {};
for (const m of p.media)
    media[m.media_id] = m;
const fileName = id => String((media[id] || {}).path || "?").replace(/^.*[\\/]/, "");
const sourceEnd = e => (e.source_in || 0) + e.length * (e.speed || 1);

// Shots: events that show a file on the video tracks that are on (titles and other made pictures aren't shots).
const shots = [], byTrack = [];
p.tracks.forEach((t, i) => {
    if (t.type !== "video" || t.muted)
        return;
    const events = t.events.filter(e => !e.muted).slice().sort((a, b) => a.start - b.start);
    // (gaps and jump cuts matter on picture tracks; captions and labels come and go between their lines)
    byTrack.push({ name: t.name, index: i, events: events, picture: events.some(e => e.media_id !== undefined) });
    for (const e of events)
        if (e.media_id !== undefined)
            shots.push(Object.assign({ trackName: t.name }, e));
});
if (!shots.length) {
    mvp.log("No shots on the video tracks yet: put some footage on the timeline and look again.");
} else {
    const problems = [];
    const problem = (at, kind, text) => problems.push({ at: at, kind: kind, text: text });

    // Flash frames: shots too short to see.
    for (const s of shots)
        if (s.length < 3 * frame - 1e-6)
            problem(s.start, "flash", "a flash frame: " + Math.max(1, Math.round(s.length * fps)) + " frame(s) of " + fileName(s.media_id)
                                       + " on " + s.trackName);

    // Along each track: jump cuts (the same shot, skipping a little ahead), cuts that change nothing, and small gaps.
    for (const t of byTrack.filter(t => t.picture))
        for (let i = 1; i < t.events.length; ++i) {
            const a = t.events[i - 1], b = t.events[i], gap = b.start - a.end;
            if (Math.abs(gap) < frame / 2 && a.media_id !== undefined && a.media_id === b.media_id && !a.reverse && !b.reverse) {
                const skip = (b.source_in || 0) - sourceEnd(a);
                if (Math.abs(skip) < frame / 2)
                    problem(b.start, "same", "a cut that changes nothing: " + fileName(b.media_id) + " just carries on (on " + t.name + ")");
                else if (skip > 0 && skip < 3)
                    problem(b.start, "jump", "a jump cut: " + fileName(b.media_id) + " skips " + skip.toFixed(1) + " s ahead in the same shot (on "
                                             + t.name + ")");
            } else if (gap > frame / 2 && gap < 1) {
                problem(a.end, "gap", "a gap of " + Math.round(gap * fps) + " frame(s) on " + t.name + " (black, or the track below, shows through)");
            }
        }

    // Black: where no video track shows anything at all.
    const spans = [];
    for (const t of byTrack)
        for (const e of t.events)
            spans.push([e.start, e.end]);
    spans.sort((a, b) => a[0] - b[0]);
    let covered = 0;
    for (const [from, to] of spans) {
        if (from - covered > frame)
            problem(covered, "black", "black for " + (from - covered).toFixed(1) + " s, until " + clock(from));
        covered = Math.max(covered, to);
    }

    // The same footage used twice.
    const uses = {};
    for (const s of shots) {
        if ((media[s.media_id] || {}).still)
            continue;
        const list = uses[s.media_id] = uses[s.media_id] || [];
        for (const o of list) {
            const overlap = Math.min(sourceEnd(o), sourceEnd(s)) - Math.max(o.source_in || 0, s.source_in || 0);
            if (overlap > 1 && Math.abs(o.start - s.start) > 1) {
                problem(s.start, "repeat", "the same " + overlap.toFixed(1) + " s of " + fileName(s.media_id) + " is used again (first at "
                                           + clock(o.start) + ")");
                break;
            }
        }
        list.push(s);
    }

    // Long holds against the edit's own rhythm.
    const lengths = shots.map(s => s.length).sort((a, b) => a - b);
    const median = lengths[Math.floor(lengths.length / 2)];
    for (const s of shots)
        if (s.length > Math.max(10, 4 * median))
            problem(s.start, "hold", "a long hold: " + s.length.toFixed(1) + " s of " + fileName(s.media_id) + " (most shots are about "
                                     + median.toFixed(1) + " s)");

    // Sound: where it stops before the picture does, and long silences in between.
    const sound = [];
    for (const t of p.tracks)
        if (t.type === "audio" && !t.muted)
            for (const e of t.events)
                if (!e.muted)
                    sound.push([e.start, e.end]);
    sound.sort((a, b) => a[0] - b[0]);
    if (sound.length) {
        let heard = 0;
        for (const [from, to] of sound) {
            if (from - heard > 2)
                problem(heard, "silence", "silence for " + (from - heard).toFixed(1) + " s");
            heard = Math.max(heard, to);
        }
        if (end - heard > 1)
            problem(heard, "silence", "the sound stops " + (end - heard).toFixed(1) + " s before the picture does");
    }

    // A score out of 100: what each kind of problem costs, up to a limit for each kind.
    const cost = { flash: 6, jump: 4, same: 1, gap: 3, black: 8, repeat: 2, hold: 2, silence: 4 };
    const most = { flash: 24, jump: 16, same: 5, gap: 15, black: 24, repeat: 8, hold: 8, silence: 12 };
    const kinds = {};
    for (const pr of problems)
        kinds[pr.kind] = (kinds[pr.kind] || 0) + 1;
    let score = 100;
    for (const k in kinds)
        score -= Math.min(most[k] || 5, kinds[k] * (cost[k] || 1));
    score = Math.max(0, Math.round(score));

    // The pace map: cuts a minute along the edit, as a bar for each stretch of it.
    const columns = Math.max(8, Math.min(60, Math.round(end / 5)));
    const width = end / columns, counts = new Array(columns).fill(0);
    for (const s of shots)
        if (s.start > frame)
            counts[Math.min(columns - 1, Math.floor(s.start / width))]++;
    const perMinute = counts.map(c => c / width * 60);
    const peak = Math.max.apply(null, perMinute.concat([1]));
    const rows = 5, chart = [];
    for (let r = rows; r >= 1; --r)
        chart.push(perMinute.map(v => v / peak * rows >= r - 0.5 ? "#" : r === 1 && v > 0 ? "." : " ").join(""));
    const average = (shots.length - 1) / Math.max(1, end) * 60;
    let busiest = 0;
    for (let i = 1; i < columns; ++i)
        if (perMinute[i] > perMinute[busiest])
            busiest = i;

    const verdict = score >= 90 ? "clean" : score >= 70 ? "a few things to look at" : score >= 40 ? "needs a pass" : "rough";
    mvp.log("Cut health: " + score + "/100 (" + verdict + ")");
    mvp.log(shots.length + " shots over " + clock(end) + "; most about " + median.toFixed(1) + " s, the shortest " + lengths[0].toFixed(2)
            + " s, the longest " + lengths[lengths.length - 1].toFixed(1) + " s");
    mvp.log("");
    mvp.log("Pace (cuts a minute, " + average.toFixed(0) + " on average: " + (average > 30 ? "fast" : average > 12 ? "steady" : "slow")
            + "; busiest around " + clock(busiest * width) + ", " + perMinute[busiest].toFixed(0) + " a minute)");
    chart.forEach((row, r) => mvp.log(("    " + (r === 0 ? String(Math.round(peak)) : "")).slice(-4) + " |" + row));
    mvp.log("     +" + "-".repeat(columns));
    mvp.log("      0:00" + " ".repeat(Math.max(1, columns - 8)) + clock(end).replace(/\.\d$/, ""));
    mvp.log("");
    problems.sort((a, b) => a.at - b.at);
    if (!problems.length)
        mvp.log("Nothing to fix: no flash frames, jump cuts, gaps, black, repeats, long holds or silences.");
    for (const pr of problems.slice(0, 60))
        mvp.log(clock(pr.at) + "  " + pr.text);
    if (problems.length > 60)
        mvp.log("...and " + (problems.length - 60) + " more");
    mvp.log("");
    mvp.log(problems.length + (problems.length === 1 ? " thing" : " things") + " to look at; cut health " + score + "/100");
}
