// Quick Titles: the titles, listed.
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

listTitles();
