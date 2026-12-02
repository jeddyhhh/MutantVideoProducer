// Launch Kit: what the video is about, from its own words (captions, titles, markers, story chapters): title ideas,
// a description with its chapters and music credits, tags and hashtags, put into the Deliver tab's publish pack.

const args = mvp.args;
const p = mvp.call("get_project");

const STOP = ("a about above after again against all also am an and any are aren't as at be because been before being below between both "
    + "but by can can't cannot could couldn't did didn't do does doesn't doing don't down during each even ever every few for from further "
    + "get gets getting got had hadn't has hasn't have haven't having he he'd he'll he's her here here's hers herself him himself his how "
    + "how's i i'd i'll i'm i've if in into is isn't it it's its itself just let's like made make many may me might more most much must "
    + "mustn't my myself near never no nor not now of off oh ok okay on once one only or other ought our ours ourselves out over own really "
    + "right said same say says see seen shan't she she'd she'll she's should shouldn't so some still such take than that that's the their "
    + "theirs them themselves then there there's these they they'd they'll they're they've thing things this those though through to too "
    + "two under until up upon us very was wasn't way we we'd we'll we're we've well were weren't what what's when when's where where's "
    + "which while who who's whom why why's will with won't would wouldn't yeah yes yet you you'd you'll you're you've your yours yourself "
    + "yourselves gonna wanna gotta actually basically literally kind sort lot lots around back go going goes went come comes came know "
    + "think want need look looks looking first last new old big little").split(" ");
const stop = {};
for (const w of STOP)
    stop[w] = true;

// ---- The words, and how much each source counts
const sources = [];
for (const t of p.tracks)
    for (const e of t.events)
        if (e.text)
            sources.push({ text: String(e.text), weight: /caption|subtitle/i.test(t.name) ? 1 : 3, caption: /caption|subtitle/i.test(t.name), at: e.start });
for (const m of p.markers)
    if (m.name && !/^(beat|bar)\b/i.test(m.name))
        sources.push({ text: m.name.replace(/^chapter:\s*/i, ""), weight: 2 });
try {
    for (const c of mvp.call("story_chapters", { action: "list" }).chapters || [])
        sources.push({ text: (c.name || "") + ". " + (c.script || ""), weight: 2 });
} catch (e) {}
if (!sources.length)
    throw new Error("there are no words in the edit to go by: captions, titles or markers (Tools > Captions > Auto Captions makes captions)");

const counts = {}, firstSeen = {};
let order = 0;
const count = (key, weight) => {
    counts[key] = (counts[key] || 0) + weight;
    if (firstSeen[key] === undefined)
        firstSeen[key] = order++;
};
for (const s of sources)
    for (const sentence of s.text.toLowerCase().split(/[.!?;:\n,()"“”]+/)) {
        const words = sentence.split(/[^a-z0-9'À-ɏ-]+/).map(w => w.replace(/^['-]+|['-]+$/g, "")).filter(w => w.length);
        words.forEach((w, i) => {
            if (!stop[w] && w.length > 3 && !/^\d+$/.test(w))
                count(w, s.weight);
            const n = words[i + 1];
            if (n && !stop[w] && !stop[n] && w.length > 2 && n.length > 2 && !/^\d+$/.test(w + n))
                count(w + " " + n, s.weight * 1.6);
        });
    }
const ranked = Object.keys(counts).filter(k => counts[k] >= (k.indexOf(" ") > 0 ? 2 : 1.5))
    .sort((a, b) => counts[b] - counts[a] || firstSeen[a] - firstSeen[b]);
// (a word inside a chosen phrase doesn't count again)
const phrases = [];
for (const k of ranked) {
    if (phrases.some(q => q.indexOf(k) >= 0 || (k.indexOf(" ") > 0 && k.indexOf(q) >= 0 && q.indexOf(" ") < 0)))
        continue;
    phrases.push(k);
    if (phrases.length >= 15)
        break;
}
const titleCase = s => s.replace(/\b([a-z])/g, (m, c) => c.toUpperCase()).replace(/\b(And|Of|The|In|On|At|To|A|An|For)\b(?!$)/g, w => w.toLowerCase())
    .replace(/^./, c => c.toUpperCase());

// ---- Titles
const ideas = [];
const fromFile = String(p.file || "").replace(/^.*[\\/]/, "").replace(/\.mvp$/i, "").replace(/^\d+[\s._-]+/, "").replace(/[_]+/g, " ").trim();
if (fromFile && !/^untitled/i.test(fromFile))
    ideas.push(fromFile);
if (phrases.length >= 2)
    ideas.push(titleCase(phrases[0]) + " and " + titleCase(phrases[1]));
const titled = sources.filter(s => s.weight === 3).sort((a, b) => (a.at || 0) - (b.at || 0));
if (titled.length && titled[0].text.length <= 70)
    ideas.push(titled[0].text.replace(/\s+/g, " ").trim());
if (phrases.length)
    ideas.push("The Truth About " + titleCase(phrases[0]));
const title = (args.title || "").trim() || ideas[0] || "Untitled";

// ---- The description
const spoken = sources.filter(s => s.caption).sort((a, b) => a.at - b.at).map(s => s.text.replace(/\s+/g, " ").trim()).join(" ");
let hook = "";
for (const sentence of spoken.match(/[^.!?]+[.!?]+/g) || []) {
    if ((hook + sentence).length > 220)
        break;
    hook += sentence;
}
hook = hook.trim() || (titled.length ? titled[0].text : "");
const lines = [];
if (hook)
    lines.push(hook, "");
if (phrases.length >= 3)
    lines.push("In this video: " + phrases.slice(0, 5).join(", ") + ".", "");
let chapters = "";
try {
    const c = mvp.call("youtube_publish", { action: "chapters" });
    if (String(c.chapters || "").trim() && !(c.warnings || []).length)
        chapters = "{chapters}";
} catch (e) {}
if (chapters)
    lines.push("Chapters:", chapters, "");
if (args.credit) {
    // The music: the audio track named for it, or else the one with the most that isn't voices or effects.
    let best = -1, most = 0;
    p.tracks.forEach((t, i) => {
        if (t.type !== "audio" || /narrat|voice|dialog|vo\b|sfx|effects|foley/i.test(t.name))
            return;
        const length = t.events.reduce((sum, e) => sum + e.length, 0) * (/music|song|score|soundtrack/i.test(t.name) ? 10 : 1);
        if (length > most) {
            most = length;
            best = i;
        }
    });
    if (best >= 0) {
        try {
            const listing = String(mvp.call("youtube_publish", { action: "track_listing", track: best }).listing || "").trim();
            if (listing)
                lines.push("Music:", listing, "");
        } catch (e) {}
    }
}
const hashtags = phrases.slice(0, Math.round(args.hashtags)).map(k => "#" + k.split(/[\s-]+/).map(w => w[0].toUpperCase() + w.slice(1)).join("")
    .replace(/[^A-Za-z0-9À-ɏ]/g, ""));
if (hashtags.length)
    lines.push(hashtags.join(" "), "");
lines.push("Edited with Mutant Video Producer.");
const description = lines.join("\n");

let tags = "";
for (const k of phrases.concat(ranked.filter(k => k.indexOf(" ") < 0).slice(0, 20))) {
    // (not a word already in a tag, or its plural there: "pool" beside "rock pools")
    if (tags.split(", ").some(t => t === k || (" " + t + " ").indexOf(" " + k + " ") >= 0 || (" " + t + " ").indexOf(" " + k + "s ") >= 0)
        || (tags + ", " + k).length > 480)
        continue;
    tags = tags ? tags + ", " + k : k;
}

mvp.call("deliver", { action: "pack", title: title, description: description, tags: tags });

mvp.log("Title: " + title);
if (ideas.length > 1 || args.title)
    mvp.log("Other ideas: " + ideas.filter(t => t !== title).join("  |  "));
mvp.log("");
mvp.log("What it's about: " + phrases.slice(0, 10).map(k => k + " (" + Math.round(counts[k]) + ")").join(", "));
mvp.log("");
for (const l of lines)
    mvp.log(l || " ");
mvp.log("");
mvp.log("Tags: " + tags);
mvp.log("Written into the Deliver tab's publish pack: the title, a " + description.length + "-character description and "
        + (tags ? tags.split(", ").length : 0) + " tags");
