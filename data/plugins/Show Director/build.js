// Show Director: a whole Live show from a setlist. Sixteen pads in four energy tiers, their rates timed to the music
// (a strobe on the eighth notes, a kaleidoscope turning once a bar), eight scenes from calm to peak, and the setlist
// with each song on an energy curve: its scene, tempo and cue notes.

const args = mvp.args;

// ---- The songs: "Name @ 128; Other @ 140" (a song without a tempo is listened for)
const songs = args.songs.split(/[;\n]/).map(s => s.trim()).filter(s => s.length).map((s, i) => {
    const m = /^(.*?)\s*@\s*(\d+(?:\.\d+)?)\s*(?:bpm)?\s*$/i.exec(s);
    return m ? { name: m[1] || "Song " + (i + 1), bpm: Math.max(40, Math.min(240, Number(m[2]))) } : { name: s, bpm: 0 };
});
if (!songs.length)
    throw new Error("write the setlist as name @ BPM, with a ; between songs");
if (songs.length > 99)
    throw new Error("a setlist holds 99 songs at most");
const tempi = songs.filter(s => s.bpm > 0).map(s => s.bpm).sort((a, b) => a - b);
const tempo = tempi.length ? tempi[Math.floor(tempi.length / 2)] : 120;
const beat = tempo / 60; // beats a second

// ---- Random, but the same for the same variation number
let state = (Math.round(args.seed) * 2654435761) >>> 0 || 1;
const random = () => {
    state = (state * 1664525 + 1013904223) >>> 0;
    return state / 4294967296;
};
const shuffled = list => {
    const out = list.slice();
    for (let i = out.length - 1; i > 0; --i) {
        const j = Math.floor(random() * (i + 1)), t = out[i];
        out[i] = out[j];
        out[j] = t;
    }
    return out;
};

// ---- The look: gradients (Thermal / Gradient Map) and colours
const LOOKS = {
    neon: { name: "Neon", gradients: ["Acid", "Infrared"], colors: ["#ff2bd6", "#00f0ff", "#8a2bff"] },
    ice: { name: "Ice", gradients: ["Ice", "Night Vision"], colors: ["#9be7ff", "#ffffff", "#3d7bff"] },
    fire: { name: "Fire", gradients: ["Thermal", "Gold"], colors: ["#ff4a1c", "#ffb000", "#ff0040"] },
    acid: { name: "Acid", gradients: ["Acid", "Night Vision"], colors: ["#b6ff00", "#00ff9c", "#ff00b8"] },
    noir: { name: "Noir", gradients: [], colors: ["#ffffff", "#d0d0d0", "#ffffff"] },
    rainbow: { name: "Rainbow", gradients: ["Rainbow"], colors: ["#ff0055", "#00ff88", "#3355ff"] }
};
const look = LOOKS[args.look] || LOOKS.neon;
const colour = i => look.colors[i % look.colors.length];
const gradient = i => look.gradients.length ? look.gradients[i % look.gradients.length] : null;

// ---- The effects as this program has them: their settings' ranges keep every value in bounds
const known = {};
for (const e of mvp.call("list_effects", { kind: "video", details: true }).effects) {
    known[e.id] = {};
    for (const p of e.params || [])
        known[e.id][p.id] = p;
}
const fx = (type, params) => {
    if (!known[type])
        return null; // (not in this version: the chain goes on without it)
    const out = {};
    for (const id in params || {}) {
        const def = known[type][id], v = params[id];
        if (!def)
            continue;
        if (typeof v === "number" && def.min !== undefined && def.max !== undefined)
            out[id] = Math.max(def.min, Math.min(def.max, v));
        else if (def.choices && def.choices.indexOf(v) < 0)
            continue;
        else
            out[id] = v;
    }
    return { type: type, params: out };
};
const chain = list => list.filter(x => x);
const colourWash = i => gradient(i) ? fx("gradient_map", { palette: gradient(i) }) : fx("black_white", {});

// ---- Four tiers of four pads. Each candidate: a name, what it does at this tempo, and its chain.
const TIERS = [
    { name: "Glow", momentary: [], candidates: [
        ["Wash", "a colour wash", () => chain([colourWash(0), fx("glow", { threshold: 0.3, intensity: 1.2 })])],
        ["Tint", "a soft tint", () => chain([fx("tint", { color: colour(1), amount: 0.35 }), fx("glow", {})])],
        ["Breathe", "colours that turn once every four bars", () => chain([fx("psychedelic", { speed: 360 * beat / 16, saturation: 0.8 }), fx("glow", {})])],
        ["Haze", "a glowing haze", () => chain([fx("glow", { threshold: 0.2, intensity: 1.6 }), fx("vignette", {})])],
        ["Dusk", "the second wash", () => chain([colourWash(1), fx("vignette", {})])]
    ] },
    { name: "Motion", momentary: [], candidates: [
        ["Kaleido", "a kaleidoscope that turns once a bar", () => chain([fx("kaleidoscope", { segments: [4, 6, 8][Math.floor(random() * 3)], spin: 360 * beat / 4 })])],
        ["Mirror", "mirrored, in colour", () => chain([fx("mirror_symmetry", {}), colourWash(0)])],
        ["Waves", "waves that roll every two beats", () => chain([fx("wave_warp", { amplitude: 30, speed: beat / 2 })])],
        ["Trails", "neon trails", () => chain([fx("trails", { decay: 0.9, mode: "Add (neon)" })])],
        ["Tunnel", "an endless tunnel", () => chain([fx("video_feedback", { rotation: 2, hueShift: 10 })])]
    ] },
    { name: "Drive", momentary: [], candidates: [
        ["Split", "colour splits on the eighth notes", () => chain([fx("rgb_split", { jitter: 30, rate: beat * 2 })])],
        ["Slices", "slices that tear on the beat", () => chain([fx("slice_glitch", { amount: 0.5, rate: beat })])],
        ["Shake", "a shake on the eighth notes", () => chain([fx("shake", { amount: 25, speed: beat * 2 })])],
        ["Blocks", "block glitches on the beat", () => chain([fx("block_glitch", { rate: beat })])],
        ["Edges", "neon edges", () => chain([fx("neon_edges", {}), colourWash(1)])]
    ] },
    { name: "Drop", momentary: [13, 14], candidates: [
        ["Strobe", "a strobe on the eighth notes (hold it)", () => chain([fx("strobe", { rate: beat * 2, duty: 0.3, mode: args.look === "rainbow" ? "Rainbow" : "Flash colour", color: colour(0) })])],
        ["Blackout", "black on every beat (hold it)", () => chain([fx("strobe", { rate: beat, duty: 0.5, mode: "Black" })])],
        ["Invert", "inverts on the sixteenths (hold it)", () => chain([fx("strobe", { rate: beat * 4, duty: 0.5, mode: "Invert" })])],
        ["Peak", "everything at once", () => chain([fx("kaleidoscope", { segments: 8, spin: 360 * beat / 2 }), fx("rgb_split", { jitter: 40, rate: beat * 2 }), fx("glow", {})])],
        ["Meltdown", "melting colours", () => chain([fx("melt", {}), fx("psychedelic", { speed: 360 * beat / 4 })])]
    ] }
];
const pads = [];
TIERS.forEach((tier, t) => {
    // (a drop tier: the hold-to-flash ones first, on the momentary pads 13 and 14)
    const pool = t === 3 ? shuffled(tier.candidates.slice(0, 3)).slice(0, 2).concat(shuffled(tier.candidates.slice(3)).slice(0, 2))
                         : shuffled(tier.candidates).slice(0, 4);
    pool.forEach((c, i) => {
        const number = t * 4 + i + 1;
        pads.push({ number: number, name: c[0], what: c[1], tier: tier.name, effects: c[2](), momentary: tier.momentary.indexOf(number) >= 0 });
    });
});
let locked = 0;
const status = mvp.call("live_status");
for (const pad of pads) {
    if ((status.pads[pad.number - 1] || {}).locked) {
        locked++;
        continue;
    }
    mvp.call("set_pad", { pad: pad.number, name: pad.name, effects: pad.effects, momentary: pad.momentary });
}

// ---- Eight scenes from calm to peak: each is one pad on (pressed, saved as the scene, pressed off again)
const scenePads = [1, 2, 5, 6, 9, 10, 15, 16];
let scenes = 0;
if (status.active_pad)
    mvp.call("live_action", { action: "pad", number: status.active_pad }); // (the pad that was on goes off first)
scenePads.forEach((n, i) => {
    try {
        mvp.call("live_action", { action: "pad", number: n });
        mvp.call("save_scene", { scene: i + 1, name: "Energy " + (i + 1) + ": " + pads[n - 1].name });
        mvp.call("live_action", { action: "pad", number: n });
        scenes++;
    } catch (e) {
        mvp.log("Scene " + (i + 1) + " wasn't saved: " + e.message);
    }
});

// ---- Each song on the energy curve: 1 (calm) to 8 (peak), nudged up for faster songs
const curve = x => args.arc === "build" ? 1 + 7 * x
                 : args.arc === "peak" ? 2 + 6 * Math.sin(Math.PI * x)
                 : args.arc === "waves" ? 4.5 - 3.5 * Math.cos(3 * Math.PI * x)
                                        : 5;
// The energy curve in letters: a column a song, four rows high (8 at the top), song numbers underneath.
const energyChart = (levels, current) => {
    const out = [];
    for (let row = 4; row >= 1; --row)
        out.push((row === 4 ? "   8 |" : row === 1 ? "   1 |" : "     |") + levels.map(e => e / 2 >= row - 0.75 ? " ##" : "   ").join(""));
    out.push("     +" + "-".repeat(levels.length * 3));
    out.push("      " + levels.map((e, i) => (i + 1 === current ? ">" : " ") + ("" + (i + 1) + " ").slice(0, 2)).join(""));
    return out;
};
const list = songs.map((s, i) => {
    const x = songs.length > 1 ? i / (songs.length - 1) : 0.5;
    const energy = Math.max(1, Math.min(8, Math.round(curve(x) + (s.bpm ? (s.bpm - tempo) / 25 : 0))));
    const cues = [];
    if (energy <= 3)
        cues.push("stay on the glow pads 1-4");
    else if (energy <= 5)
        cues.push("move between pads 5-8 on the phrases");
    else
        cues.push("pads 9-12 drive it, hold 13 (" + pads[12].name + ") on the drops");
    if (energy >= 7)
        cues.push("14 (" + pads[13].name + ") on the last bar");
    if (s.bpm && Math.abs(s.bpm - tempo) > 12)
        cues.push("pads are timed to " + Math.round(tempo) + " BPM: tap the tempo in");
    return { name: s.name, bpm: s.bpm, lock_bpm: s.bpm > 0, scene: scenes ? energy : 0, pad_set: "",
             notes: "Energy " + energy + "/8 · scene " + energy + " (" + pads[scenePads[energy - 1] - 1].name + ") · " + cues.join("; ") };
});
mvp.call("live_setlist", { songs: list });
if (songs[0].bpm)
    mvp.call("set_tempo", { bpm: songs[0].bpm, lock: true });

// ---- The plan
const arcName = { build: "builds to the end", peak: "peaks in the middle", waves: "rises and falls", steady: "steady" }[args.arc];
mvp.log((/^[AEIOU]/.test(look.name) ? "An " : "A ") + look.name + " show, " + songs.length + " songs, " + arcName + "; the pads are timed to " + Math.round(tempo) + " BPM");
for (const row of energyChart(list.map(s => Number(/Energy (\d)/.exec(s.notes)[1])), 0))
    mvp.log(row);
mvp.log("");
list.forEach((s, i) => mvp.log((i + 1) + ". " + s.name + (s.bpm ? " (" + s.bpm + " BPM)" : " (tempo: listened for)") + "  " + s.notes));
mvp.log("");
TIERS.forEach((tier, t) => mvp.log(tier.name + ": " + pads.slice(t * 4, t * 4 + 4)
    .map(p => p.number + " " + p.name + (p.momentary ? " (hold)" : "")).join(" · ")));
for (const p of pads)
    mvp.log("  pad " + p.number + ": " + p.what + (p.effects.length ? "" : " (none of its effects are in this version)"));
mvp.log("");
mvp.log("Built " + (pads.length - locked) + " pads" + (locked ? " (" + locked + " locked ones kept)" : "") + ", " + scenes + " scenes and a "
        + songs.length + "-song setlist: Run the Show (or Page Down on the Live tab) goes through it");
