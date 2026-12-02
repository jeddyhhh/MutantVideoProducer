// Show Director: the next, previous, first or highest-energy song (its scene, tempo and cue come up with it).

const s = mvp.call("live_status");
const setlist = mvp.call("live_setlist", {}).songs || [];
if (!setlist.length)
    throw new Error("there's no setlist yet: Build the Show first");
const energyOf = song => {
    const m = /Energy (\d)/.exec(song.notes || "");
    return m ? Number(m[1]) : song.scene || 0;
};
let n = s.current_song;
if (mvp.args.go === "next")
    n = Math.min(setlist.length, n + 1);
else if (mvp.args.go === "previous")
    n = Math.max(1, n - 1);
else if (mvp.args.go === "first")
    n = 1;
else {
    n = 1;
    setlist.forEach((song, i) => {
        if (energyOf(song) > energyOf(setlist[n - 1]))
            n = i + 1;
    });
}
mvp.call("live_action", { action: "song", number: n });
const song = setlist[n - 1], next = setlist[n];
mvp.log("Now: " + n + "/" + setlist.length + " " + song.name + (song.bpm ? " (" + song.bpm + " BPM)" : ""));
if (song.notes)
    mvp.log(song.notes);
if (next)
    mvp.log("Next: " + next.name);
mvp.log("Song " + n + " of " + setlist.length + ": " + song.name);
