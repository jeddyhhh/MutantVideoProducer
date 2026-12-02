// Show Director: where the show is: the song, the tempo, the pad that's on, and the running order with its energy.

const s = mvp.call("live_status");
const setlist = mvp.call("live_setlist", {}).songs || [];
// The energy curve in letters: a column a song, four rows high (8 at the top), song numbers underneath.
const energyChart = (levels, current) => {
    const out = [];
    for (let row = 4; row >= 1; --row)
        out.push((row === 4 ? "   8 |" : row === 1 ? "   1 |" : "     |") + levels.map(e => e / 2 >= row - 0.75 ? " ##" : "   ").join(""));
    out.push("     +" + "-".repeat(levels.length * 3));
    out.push("      " + levels.map((e, i) => (i + 1 === current ? ">" : " ") + ("" + (i + 1) + " ").slice(0, 2)).join(""));
    return out;
};
const energyOf = song => {
    const m = /Energy (\d)/.exec(song.notes || "");
    return m ? Number(m[1]) : song.scene || 0;
};
const current = s.current_song;
const pad = s.active_pad ? s.pads[s.active_pad - 1] : null;

mvp.log((s.capturing ? "LIVE" : "Not capturing") + "  ·  " + Math.round(s.bpm) + " BPM" + (s.tempo_locked ? " (locked)" : "")
        + "  ·  " + (pad ? "pad " + pad.pad + " " + (pad.name || "") + " on" : "no pad on")
        + (s.recording ? "  ·  recording" : ""));
if (!setlist.length) {
    mvp.log("");
    mvp.log("No setlist yet: Build the Show makes the pads, the scenes and the setlist from a list of songs.");
} else {
    const now = setlist[current - 1];
    mvp.log(now ? "Now: " + current + "/" + setlist.length + " " + now.name : "Before the first song");
    const next = setlist[current] || null;
    if (next)
        mvp.log("Next: " + next.name + (next.bpm ? " (" + next.bpm + " BPM)" : ""));
    mvp.log("");
    for (const row of energyChart(setlist.map(song => energyOf(song) || 1), current))
        mvp.log(row);
    setlist.forEach((song, i) => mvp.log((i + 1 === current ? "> " : "  ") + (i + 1) + ". " + song.name
                                         + (song.bpm ? " (" + song.bpm + " BPM)" : "") + (song.notes ? "  " + song.notes : "")));
}
mvp.log("");
const named = s.pads.filter(p => p.name);
if (named.length) {
    for (let row = 0; row < 4; ++row)
        mvp.log(s.pads.slice(row * 4, row * 4 + 4).map(p => (p.pad === s.active_pad ? "[" : " ") + p.pad + " " + (p.name || "-")
                                                         + (p.momentary ? "*" : "") + (p.pad === s.active_pad ? "]" : " ")).join("  "));
    mvp.log("(* hold to flash)");
}
mvp.log((s.capturing ? "Live" : "Not capturing") + "; " + (setlist.length ? "song " + current + " of " + setlist.length : "no setlist"));
