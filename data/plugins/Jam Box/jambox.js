// Jam Box: an analogue video glitch rack drawn on a canvas tab. The Live picture comes in at CAM IN, runs through the
// modules the cables reach, one after another, and out at OUT to the CRT. That chain is put on the Live tab as Live FX
// (after any Live FX that were there already, which are left alone); a knob turns its effect's setting as it moves.

const C = mvp.canvas;

// ---- The modules: an effect each, and the settings its knobs turn
const MODULES = [
    { key: "vhs", name: "VHS DECK", effect: "vhs", hue: "#c0577f", knobs: [["tracking", "TRACK"], ["noise", "NOISE"], ["bleed", "BLEED"]] },
    { key: "tracking", name: "TRACKING", effect: "vhs_tracking", hue: "#4f9fb8", knobs: [["distortion", "WARP"], ["speed", "ROLL"], ["height", "BAND"]] },
    { key: "wobble", name: "SYNC WOBBLE", effect: "signal_jitter", hue: "#c9a83c", knobs: [["amplitude", "WOBBLE"], ["frequency", "WAVES"], ["roll", "ROLL"]] },
    { key: "ntsc", name: "NTSC BLEED", effect: "ntsc", hue: "#c47a3d", knobs: [["bleed", "BLEED"], ["ringing", "RING"], ["strength", "MIX"]] },
    { key: "static", name: "STATIC", effect: "tv_static", hue: "#8c8fb8", knobs: [["amount", "SNOW"], ["bars", "HUM"], ["signalLoss", "LOSS"]] },
    { key: "crt", name: "CRT TUBE", effect: "crt", hue: "#6fa85a", knobs: [["scanlines", "LINES"], ["curvature", "CURVE"], ["maskStrength", "MASK"]] },
    { key: "rgb", name: "RGB SPLIT", effect: "rgb_split", hue: "#bf5a52", knobs: [["jitter", "JITTER"], ["rate", "RATE"], ["redX", "SHIFT"]] },
    { key: "feedback", name: "FEEDBACK", effect: "video_feedback", hue: "#8a6cbf", knobs: [["zoom", "ZOOM"], ["rotation", "SPIN"], ["hueShift", "HUE"]] },
    { key: "timesplit", name: "TIME SPLIT", effect: "time_split", hue: "#4aa58c", knobs: [["delay", "DELAY"]] },
    { key: "slicer", name: "SLICER", effect: "slice_glitch", hue: "#c8963e", knobs: [["amount", "TEAR"], ["maxShift", "SHIFT"], ["rate", "RATE"]] },
    { key: "stutter", name: "STUTTER", effect: "stutter", hue: "#5a86bf", knobs: [["fps", "FPS"], ["freeze", "FREEZE"]] },
    { key: "jpeg", name: "JPEG ROT", effect: "jpeg_glitch", hue: "#b8687e", knobs: [["quality", "QUAL"], ["corruption", "ROT"]] }
];
const TITLES = { vhs: "VHS Deck", tracking: "Tracking", wobble: "Sync Wobble", ntsc: "NTSC Bleed", static: "Static", crt: "CRT Tube",
                 rgb: "RGB Split", feedback: "Feedback", timesplit: "Time Split", slicer: "Slicer", stutter: "Stutter", jpeg: "JPEG Rot" };
const titleOf = def => TITLES[def.key] || def.name;
const CABLE_COLOURS = ["#c25b56", "#4f8fc0", "#c9a440", "#5fa35a", "#8a6cbf", "#47a3a8", "#c77d3f", "#9a9a9a"];

// The settings as this program has them: a knob turns from its setting's least to its most.
const known = {};
for (const e of mvp.call("list_effects", { kind: "video", details: true }).effects) {
    known[e.id] = {};
    for (const p of e.params || [])
        known[e.id][p.id] = p;
}
const modules = [];
for (const def of MODULES) {
    if (!known[def.effect])
        continue; // (not in this version)
    const knobs = def.knobs.filter(k => known[def.effect][k[0]] && known[def.effect][k[0]].min !== undefined).map(k => {
        const p = known[def.effect][k[0]];
        const start = p.default !== undefined ? (p.default - p.min) / (p.max - p.min) : 0.5;
        return { param: k[0], label: k[1], min: p.min, max: p.max, home: Math.max(0, Math.min(1, start)), value: Math.max(0, Math.min(1, start)) };
    });
    modules.push({ def: def, knobs: knobs, fx: 0, fy: 0, liveId: 0 });
}

// ---- The patch: cables from a source (CAM IN, a module's OUT) to an input (a module's IN, OUT), kept between sessions
let cables = [];      // {from: "in" | module key, to: module key | "out", colour}
let bypass = false;
const saved = mvp.load("patch");
if (saved) {
    cables = (saved.cables || []).filter(c => (c.from === "in" || byKey(c.from)) && (c.to === "out" || byKey(c.to)));
    // (a patch saved by the first version, in neon: its cables take the quieter colours)
    const neon = ["#ff2bd6", "#00f0ff", "#ffe600", "#7cff4f", "#ff6a00", "#b05cff", "#ff3b3b", "#00ffb0"];
    for (const c of cables)
        if (neon.indexOf(c.colour) >= 0)
            c.colour = CABLE_COLOURS[neon.indexOf(c.colour)];
    bypass = !!saved.bypass;
    for (const m of modules) {
        const s = (saved.modules || {})[m.def.key];
        if (!s)
            continue;
        m.fx = s.fx || 0;
        m.fy = s.fy || 0;
        m.knobs.forEach((k, i) => {
            if (s.values && typeof s.values[i] === "number")
                k.value = s.values[i];
        });
    }
}
if (!saved && byKey("vhs") && byKey("wobble")) {
    // The first time: a patch to start from, bypassed, so opening the tab never changes a picture that's live.
    cables = [{ from: "in", to: "vhs", colour: "#4f8fc0" }, { from: "vhs", to: "wobble", colour: "#c25b56" },
              { from: "wobble", to: "out", colour: "#c9a440" }];
    bypass = true;
}
let ownIds = (saved && saved.ownIds) || []; // the Live FX this rack put there
function byKey(key) {
    for (const m of modules)
        if (m.def.key === key)
            return m;
    return null;
}
function save() {
    const ms = {};
    for (const m of modules)
        ms[m.def.key] = { fx: m.fx, fy: m.fy, values: m.knobs.map(k => k.value) };
    mvp.save("patch", { cables: cables, bypass: bypass, modules: ms, ownIds: ownIds });
}

// ---- The signal path: from CAM IN along the cables; complete when it reaches OUT
function path() {
    const chain = [], seen = {};
    let at = "in";
    for (;;) {
        const c = cables.filter(c => c.from === at)[0];
        if (!c)
            return { chain: chain, complete: false };
        if (c.to === "out")
            return { chain: chain, complete: true };
        if (seen[c.to])
            return { chain: chain, complete: false };
        seen[c.to] = true;
        chain.push(byKey(c.to));
        at = c.to;
    }
}
const paramsOf = m => {
    const out = {};
    for (const k of m.knobs)
        out[k.param] = k.min + (k.max - k.min) * k.value;
    return out;
};

// The Live FX: this rack's effects (and only those) taken out, the chain put in, in order. A chain that's on the
// Live tab already (from before) is kept, and just gets its settings.
let status = "";
function apply() {
    const p = path(), want = p.complete && !bypass ? p.chain : [];
    const live = mvp.call("live_status").live_fx || [];
    const byId = {};
    for (const fx of live)
        byId[fx.effect_id] = fx;
    const mine = ownIds.filter(id => byId[id]);
    const same = mine.length === want.length && want.every((m, i) => byId[mine[i]].type === m.def.effect);
    if (same) {
        want.forEach((m, i) => {
            m.liveId = mine[i];
        });
    } else {
        for (const id of mine)
            try {
                mvp.call("remove_effect", { effect_id: id });
            } catch (e) {}
        ownIds = [];
        for (const m of modules)
            m.liveId = 0;
        for (const m of want) {
            m.liveId = mvp.call("add_effect", { target: "live", effect: m.def.effect, params: paramsOf(m) }).effect_id;
            ownIds.push(m.liveId);
        }
    }
    status = bypass ? "Bypassed: press Bypass (or Space) to run the patch" : !p.complete ? "Nothing patched to Out: the picture goes through as it is"
           : want.length ? want.length + " module" + (want.length > 1 ? "s" : "") + " in the chain" : "Input straight to Out";
    save();
}
function turn(m, k) {
    if (m.liveId)
        try {
            const params = {};
            params[k.param] = k.min + (k.max - k.min) * k.value;
            mvp.call("set_effect", { effect_id: m.liveId, params: params });
        } catch (e) {
            apply(); // (its effect was taken off the Live tab some other way: put the chain back)
        }
}

// ---- Layout: the rack on the left, the CRT and the patch strip on the right
let W = C.width(), H = C.height(), L = {};
function layout() {
    W = C.width();
    H = C.height();
    const top = 52, foot = 30, gap = 10;
    const rackW = Math.max(520, W * 0.64);
    const cols = 4, rows = Math.ceil(modules.length / cols);
    const cw = (rackW - 20 - gap * (cols - 1)) / cols, ch = Math.min(210, (H - top - foot - gap * (rows - 1)) / rows);
    L = { top: top, foot: foot, rackW: rackW, cw: cw, ch: ch, gap: gap, cols: cols };
    modules.forEach((m, i) => {
        const gx = 20 + (i % cols) * (cw + gap), gy = top + Math.floor(i / cols) * (ch + gap);
        m.x = gx + m.fx * W;
        m.y = gy + m.fy * H;
        m.w = cw;
        m.h = ch;
    });
    const mx = rackW + 30, mw = W - mx - 20;
    L.monitor = { x: mx, y: top, w: mw, h: Math.min(mw * 9 / 16 + 56, H * 0.5) };
    L.strip = { x: mx, y: L.monitor.y + L.monitor.h + 10, w: mw, h: 96 };
    L.jackIn = { x: L.strip.x + 30, y: L.strip.y + 46 };
    L.jackOut = { x: L.strip.x + L.strip.w - 30, y: L.strip.y + 46 };
    L.buttons = [];
    const names = [["Random", "random"], ["Clear", "clear"], ["Bypass", "bypass"]];
    const by = L.strip.y + L.strip.h + 12, bw = (mw - 2 * 8) / 3;
    names.forEach((n, i) => L.buttons.push({ label: n[0], id: n[1], x: mx + i * (bw + 8), y: by, w: bw, h: 30 }));
}
const jackIn = m => ({ x: m.x + 18, y: m.y + 42 });
const jackOut = m => ({ x: m.x + m.w - 18, y: m.y + 42 });
const knobAt = (m, i) => {
    const n = m.knobs.length, r = Math.min(20, (m.w - 30) / (2 * n) - 6);
    return { x: m.x + m.w * (i + 0.5) / n, y: m.y + m.h - r - 28, r: r };
};
function sourcePoint(key) {
    return key === "in" ? L.jackIn : jackOut(byKey(key));
}
function inputPoint(key) {
    return key === "out" ? L.jackOut : jackIn(byKey(key));
}

// ---- What's under the mouse
const near = (p, x, y, r) => (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y) <= r * r;
function hit(x, y) {
    if (near(L.jackIn, x, y, 14))
        return { kind: "source", key: "in" };
    if (near(L.jackOut, x, y, 14))
        return { kind: "input", key: "out" };
    for (const b of L.buttons)
        if (x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h)
            return { kind: "button", id: b.id };
    for (let i = modules.length - 1; i >= 0; --i) {
        const m = modules[i];
        if (near(jackIn(m), x, y, 13))
            return { kind: "input", key: m.def.key };
        if (near(jackOut(m), x, y, 13))
            return { kind: "source", key: m.def.key };
        for (let k = 0; k < m.knobs.length; ++k)
            if (near(knobAt(m, k), x, y, knobAt(m, k).r + 4))
                return { kind: "knob", module: m, knob: m.knobs[k] };
        if (x >= m.x && x <= m.x + m.w && y >= m.y && y <= m.y + 24)
            return { kind: "title", module: m };
    }
    return null;
}

// ---- The mouse: patch, turn, move
let drag = null, mouse = { x: 0, y: 0 }, hover = null, pressed = "";
function wouldLoop(from, to) {
    // (a cable into a module whose own output already leads back here would go round for ever)
    let at = to;
    for (let i = 0; i < 64 && at && at !== "out"; ++i) {
        if (at === from)
            return true;
        const c = cables.filter(c => c.from === at)[0];
        at = c ? c.to : null;
    }
    return false;
}
function onMouseDown(x, y, button) {
    const h = hit(x, y);
    if (!h)
        return;
    if (button === "right") {
        if (h.kind === "source" || h.kind === "input") {
            cables = cables.filter(c => (h.kind === "source" ? c.from : c.to) !== h.key);
            apply();
        }
        return;
    }
    if (h.kind === "source") {
        const old = cables.filter(c => c.from === h.key)[0];
        cables = cables.filter(c => c.from !== h.key);
        drag = { kind: "cable", from: h.key, colour: old ? old.colour : CABLE_COLOURS[Math.floor(Math.random() * CABLE_COLOURS.length)], moved: !!old };
    } else if (h.kind === "input") {
        const old = cables.filter(c => c.to === h.key)[0];
        if (old) { // (pick up the cable that's in it, to plug it in somewhere else)
            cables = cables.filter(c => c !== old);
            drag = { kind: "cable", from: old.from, colour: old.colour, moved: true };
        }
    } else if (h.kind === "knob") {
        drag = { kind: "knob", module: h.module, knob: h.knob, y: y, value: h.knob.value };
    } else if (h.kind === "title") {
        drag = { kind: "move", module: h.module, dx: x - h.module.x, dy: y - h.module.y, fx: h.module.fx, fy: h.module.fy, x0: h.module.x, y0: h.module.y };
    } else if (h.kind === "button") {
        pressed = h.id;
        if (h.id === "random") {
            const pool = modules.slice();
            for (let i = pool.length - 1; i > 0; --i) {
                const j = Math.floor(Math.random() * (i + 1)), t = pool[i];
                pool[i] = pool[j];
                pool[j] = t;
            }
            const picked = pool.slice(0, 2 + Math.floor(Math.random() * 3));
            cables = [];
            let from = "in";
            for (const m of picked) {
                cables.push({ from: from, to: m.def.key, colour: CABLE_COLOURS[cables.length % CABLE_COLOURS.length] });
                from = m.def.key;
                for (const k of m.knobs)
                    k.value = 0.25 + Math.random() * 0.6;
            }
            cables.push({ from: from, to: "out", colour: CABLE_COLOURS[cables.length % CABLE_COLOURS.length] });
        } else if (h.id === "clear") {
            cables = [];
        } else {
            bypass = !bypass;
        }
        apply();
    }
}
function onMouseMove(x, y) {
    mouse = { x: x, y: y };
    hover = hit(x, y);
    if (drag && drag.kind === "knob") {
        const v = Math.max(0, Math.min(1, drag.value + (drag.y - y) / 160));
        if (Math.abs(v - drag.knob.value) > 0.002) {
            drag.knob.value = v;
            turn(drag.module, drag.knob);
        }
    } else if (drag && drag.kind === "move") {
        drag.module.fx = drag.fx + (x - drag.dx - drag.x0) / W;
        drag.module.fy = drag.fy + (y - drag.dy - drag.y0) / H;
    }
    C.cursor(drag && drag.kind === "cable" ? "grabbing" : drag && drag.kind === "move" ? "move" : drag && drag.kind === "knob" ? "resize"
             : !hover ? "default" : hover.kind === "knob" ? "resize" : hover.kind === "title" ? "move" : "pointer");
}
function onMouseUp(x, y) {
    pressed = "";
    if (!drag)
        return;
    if (drag.kind === "cable") {
        const h = hit(x, y);
        if (h && h.kind === "input" && h.key !== drag.from && !wouldLoop(drag.from, h.key)) {
            cables = cables.filter(c => c.to !== h.key);
            cables.push({ from: drag.from, to: h.key, colour: drag.colour });
            apply();
        } else if (drag.moved) {
            apply(); // (a cable picked up and dropped nowhere: it's out)
        }
    } else {
        save();
    }
    drag = null;
}
function onDoubleClick(x, y) {
    const h = hit(x, y);
    if (h && h.kind === "knob") {
        h.knob.value = h.knob.home;
        turn(h.module, h.knob);
        save();
    }
}
function onWheel(x, y, steps) {
    const h = hit(x, y);
    if (h && h.kind === "knob") {
        h.knob.value = Math.max(0, Math.min(1, h.knob.value + steps * 0.03));
        turn(h.module, h.knob);
        save();
    }
}
function onKey(key) {
    if (key === "Space") {
        bypass = !bypass;
        apply();
    }
}
function onShow() {
    apply(); // (the project may have changed since: its Live FX are looked at again)
}
function onResize() {
    layout();
}

// ---- Time: for the LEDs, the meters and the signal running down the cables
let t = 0;
function tick(dt) {
    t += dt;
}
let seed = 1;
const noise = () => {
    seed = (seed * 16807) % 2147483647;
    return seed / 2147483647;
};
const hex2 = n => {
    const s = Math.max(0, Math.min(255, Math.round(n))).toString(16);
    return s.length < 2 ? "0" + s : s;
};
const withAlpha = (colour, a) => "#" + hex2(a * 255) + colour.slice(1); // "#rrggbb" -> "#aarrggbb"

// ---- Drawing: flat panels in the program's own theme colours
C.font("ui");
let T = C.theme();
function knob(m, i, lit) {
    const k = m.knobs[i], p = knobAt(m, i), hue = lit ? m.def.hue : T.dim;
    const start = 135, sweep = 270;
    C.arc(p.x, p.y, p.r + 5, start, sweep, T.line, 3);
    C.arc(p.x, p.y, p.r + 5, start, sweep * k.value, hue, 3);
    C.circle(p.x, p.y, p.r, T.raised, T.line, 1);
    const a = (start + sweep * k.value) * Math.PI / 180;
    C.line(p.x + Math.cos(a) * p.r * 0.2, p.y + Math.sin(a) * p.r * 0.2, p.x + Math.cos(a) * p.r * 0.85, p.y + Math.sin(a) * p.r * 0.85, T.text, 2);
    const active = (hover && hover.knob === k) || (drag && drag.knob === k);
    C.text(p.x, p.y + p.r + 8, active ? (k.min + (k.max - k.min) * k.value).toFixed(k.max - k.min > 20 ? 0 : 2) : k.label,
           active ? T.bright : T.dim, 10, "center", active);
}
function jack(p, label, labelSide, taken) {
    C.circle(p.x, p.y, 9, T.deep, T.dim, 1.5);
    C.circle(p.x, p.y, 4, taken ? T.accent : T.window);
    if (label)
        C.text(p.x + (labelSide < 0 ? -15 : 15), p.y - 7, label, T.dim, 10, labelSide < 0 ? "right" : "left", true);
}
// A module's panel: everything but its LED and its level meter (drawn every frame), kept in the rack's layer.
function module(m, lit) {
    C.rect(m.x, m.y, m.w, m.h, T.panel, lit ? m.def.hue : T.line, 1, 2);
    C.rect(m.x + 1, m.y + 1, m.w - 2, 23, T.raised);
    if (lit)
        C.rect(m.x + 1, m.y + 1, 3, 23, m.def.hue);
    C.text(m.x + 12, m.y + 5, titleOf(m.def), lit ? T.bright : T.text, 12, "left", true);
    const sc = scope(m);
    C.rect(sc.x, sc.y, sc.w, sc.h, T.deep, T.line, 1);
    m.knobs.forEach((k, i) => knob(m, i, lit));
    jack(jackIn(m), "In", 1, cables.some(c => c.to === m.def.key));
    jack(jackOut(m), "Out", -1, cables.some(c => c.from === m.def.key));
}
const scope = m => ({ x: m.x + 12, y: m.y + 60, w: m.w - 24, h: Math.max(10, m.h - 60 - 2 * knobAt(m, 0).r - 50) });
// What moves on a module in the chain: its LED, and a small level trace following its first two knobs.
function moduleLive(m) {
    const sc = scope(m);
    C.circle(m.x + m.w - 14, m.y + 12, 3.5, Math.floor(t * (2 + (m.knobs[0] ? m.knobs[0].value : 0.5) * 6)) % 2 ? m.def.hue : T.faint);
    const k0 = m.knobs[0] ? m.knobs[0].value : 0.5, k1 = m.knobs[1] ? m.knobs[1].value : 0.5;
    const pts = [];
    for (let i = 0; i <= 32; ++i)
        pts.push(sc.x + 2 + (sc.w - 4) * i / 32,
                 sc.y + sc.h / 2 + Math.sin(i * (0.4 + k1 * 1.2) + t * (2 + k0 * 6)) * sc.h * 0.35 * (0.7 + 0.3 * Math.sin(i * 1.3 + t * 2))
                 + (m.def.key === "static" ? (noise() - 0.5) * sc.h * 0.3 : 0));
    C.polyline(pts, m.def.hue, 1);
}
function cableShape(a, b) {
    const dist = Math.sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    return { c1x: a.x + (b.x - a.x) * 0.25, c2x: a.x + (b.x - a.x) * 0.75, lo: Math.max(a.y, b.y) + 30 + dist * 0.22 };
}
function cable(a, b, colour) {
    const s = cableShape(a, b);
    C.curve(a.x, a.y, s.c1x, s.lo, s.c2x, s.lo, b.x, b.y, withAlpha("#000000", T.dark ? 0.5 : 0.25), 6);
    C.curve(a.x, a.y, s.c1x, s.lo, s.c2x, s.lo, b.x, b.y, colour, 4);
    for (const p of [a, b])
        C.circle(p.x, p.y, 6, colour, withAlpha("#000000", 0.4), 1);
}
function signal(a, b, phase) { // (the signal moving down a cable in the chain)
    const s = cableShape(a, b), f = (t * 0.6 + phase) % 1, u = 1 - f;
    const x = u * u * u * a.x + 3 * u * u * f * s.c1x + 3 * u * f * f * s.c2x + f * f * f * b.x;
    const y = u * u * u * a.y + 3 * u * u * f * s.lo + 3 * u * f * f * s.lo + f * f * f * b.y;
    C.circle(x, y, 2.5, T.bright);
}
const screenOf = () => ({ x: L.monitor.x + 1, y: L.monitor.y + 25, w: L.monitor.w - 2, h: L.monitor.h - 26 });
function monitorFrame() {
    const m = L.monitor;
    C.rect(m.x, m.y, m.w, m.h, T.panel, T.line, 1, 2);
    C.rect(m.x + 1, m.y + 1, m.w - 2, 23, T.raised);
    C.text(m.x + 10, m.y + 5, "Output", T.text, 12, "left", true);
    C.rect(screenOf().x, screenOf().y, screenOf().w, screenOf().h, "#000000");
}
function screen(chainOn) {
    const s = screenOf(), m = L.monitor;
    C.clip(s.x, s.y, s.w, s.h);
    if (!C.video(s.x, s.y, s.w, s.h)) {
        C.text(s.x + s.w / 2, s.y + s.h / 2 - 16, "No signal", "#d0d0d0", 16, "center", true);
        C.text(s.x + s.w / 2, s.y + s.h / 2 + 6, "Press Start on the Live tab", "#909090", 11, "center");
    }
    C.unclip();
    C.circle(m.x + m.w - 14, m.y + 12, 4, chainOn ? T.bad : T.faint);
    C.text(m.x + m.w - 24, m.y + 5, chainOn ? "Live FX on" : bypass ? "Bypassed" : "Dry", T.dim, 11, "right");
}

function draw() {
    layout(); // (every frame: a module being dragged moves with the mouse)
    T = C.theme();
    const p = path(), chainOn = p.complete && !bypass;
    const inChain = {};
    if (chainOn)
        for (const m of p.chain)
            inChain[m.def.key] = true;
    const live = [];
    if (chainOn) {
        let at = "in";
        for (let i = 0; i < 64; ++i) {
            const c = cables.filter(c => c.from === at)[0];
            if (!c)
                break;
            live.push(c);
            if (c.to === "out")
                break;
            at = c.to;
        }
    }
    // Everything that stays still, as one layer: drawn again only when something on it changes.
    const over = !hover ? "" : hover.kind === "knob" ? hover.module.def.key + "/" + hover.knob.param : hover.id || hover.key || "";
    const version = JSON.stringify([W, H, T.window, T.accent, cables, bypass, status, pressed, over, drag && drag.knob ? drag.knob.param : "",
                                    modules.map(m => [Math.round(m.x), Math.round(m.y)].concat(m.knobs.map(k => Math.round(k.value * 500))))]);
    C.layer("rack", version, () => {
        C.clear(T.window);
        C.text(20, 15, "Jam Box", T.bright, 18, "left", true);
        C.text(20 + C.textWidth("Jam Box", 18, true) + 12, 20, "Analogue video glitch rack for the Live picture", T.dim, 12, "left");
        C.text(W - 20, 20, status || " ", chainOn ? T.good : T.dim, 12, "right");
        for (const m of modules)
            module(m, !!inChain[m.def.key]);
        const st = L.strip;
        C.rect(st.x, st.y, st.w, st.h, T.panel, T.line, 1, 2);
        C.rect(st.x + 1, st.y + 1, st.w - 2, 23, T.raised);
        C.text(st.x + 10, st.y + 5, "Patch", T.text, 12, "left", true);
        let flow = "Input";
        for (const m of p.chain)
            flow += "  ›  " + titleOf(m.def);
        flow += p.complete ? "  ›  Out" : "  …";
        C.text(st.x + st.w / 2, st.y + 72, flow.length > 70 ? flow.slice(0, 69) + "…" : flow, chainOn ? T.text : T.dim, 11, "center");
        jack(L.jackIn, "Input", 1, cables.some(c => c.from === "in"));
        jack(L.jackOut, "Out", -1, cables.some(c => c.to === "out"));
        monitorFrame();
        for (const b of L.buttons) {
            const on = (b.id === "bypass" && bypass) || pressed === b.id, hot = hover && hover.id === b.id;
            C.rect(b.x, b.y, b.w, b.h, on ? T.accent : hot ? T.hover : T.raised, T.line, 1, 2);
            C.text(b.x + b.w / 2, b.y + 8, b.label, on ? T.onAccent : T.text, 12, "center", on);
        }
        C.text(20, H - 22, "Drag from a jack to patch  ·  right-click a jack to pull its cable  ·  drag a knob up or down (double-click: back)  ·  "
               + "drag a module by its title to move it  ·  Space: bypass", T.faint, 11, "left");
        for (const c of cables)
            cable(sourcePoint(c.from), inputPoint(c.to), c.colour);
    });
    for (const m of modules)
        if (inChain[m.def.key])
            moduleLive(m);
    screen(chainOn);
    live.forEach((c, i) => signal(sourcePoint(c.from), inputPoint(c.to), i * 0.37));
    if (drag && drag.kind === "cable") {
        const target = hover && hover.kind === "input" && hover.key !== drag.from ? inputPoint(hover.key) : mouse;
        cable(sourcePoint(drag.from), target, drag.colour);
    }
}

layout();
apply();
