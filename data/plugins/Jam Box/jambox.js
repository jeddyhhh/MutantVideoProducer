// Jam Box: an analogue video glitch rack drawn on a canvas tab. The Live picture comes in at CAM IN, runs through the
// modules the cables reach, one after another, and out at OUT to the CRT. That chain is put on the Live tab as Live FX
// (after any Live FX that were there already, which are left alone); a knob turns its effect's setting as it moves.

const C = mvp.canvas;

// ---- The modules: an effect each, and the settings its knobs turn
const MODULES = [
    { key: "vhs", name: "VHS DECK", effect: "vhs", hue: "#ff2bd6", knobs: [["tracking", "TRACK"], ["noise", "NOISE"], ["bleed", "BLEED"]] },
    { key: "tracking", name: "TRACKING", effect: "vhs_tracking", hue: "#00f0ff", knobs: [["distortion", "WARP"], ["speed", "ROLL"], ["height", "BAND"]] },
    { key: "wobble", name: "SYNC WOBBLE", effect: "signal_jitter", hue: "#ffe600", knobs: [["amplitude", "WOBBLE"], ["frequency", "WAVES"], ["roll", "ROLL"]] },
    { key: "ntsc", name: "NTSC BLEED", effect: "ntsc", hue: "#ff6a00", knobs: [["bleed", "BLEED"], ["ringing", "RING"], ["strength", "MIX"]] },
    { key: "static", name: "STATIC", effect: "tv_static", hue: "#b4b4ff", knobs: [["amount", "SNOW"], ["bars", "HUM"], ["signalLoss", "LOSS"]] },
    { key: "crt", name: "CRT TUBE", effect: "crt", hue: "#7cff4f", knobs: [["scanlines", "LINES"], ["curvature", "CURVE"], ["maskStrength", "MASK"]] },
    { key: "rgb", name: "RGB SPLIT", effect: "rgb_split", hue: "#ff3b3b", knobs: [["jitter", "JITTER"], ["rate", "RATE"], ["redX", "SHIFT"]] },
    { key: "feedback", name: "FEEDBACK", effect: "video_feedback", hue: "#b05cff", knobs: [["zoom", "ZOOM"], ["rotation", "SPIN"], ["hueShift", "HUE"]] },
    { key: "timesplit", name: "TIME SPLIT", effect: "time_split", hue: "#00ffb0", knobs: [["delay", "DELAY"]] },
    { key: "slicer", name: "SLICER", effect: "slice_glitch", hue: "#ffb000", knobs: [["amount", "TEAR"], ["maxShift", "SHIFT"], ["rate", "RATE"]] },
    { key: "stutter", name: "STUTTER", effect: "stutter", hue: "#4fa3ff", knobs: [["fps", "FPS"], ["freeze", "FREEZE"]] },
    { key: "jpeg", name: "JPEG ROT", effect: "jpeg_glitch", hue: "#ff5c8a", knobs: [["quality", "QUAL"], ["corruption", "ROT"]] }
];
const CABLE_COLOURS = ["#ff2bd6", "#00f0ff", "#ffe600", "#7cff4f", "#ff6a00", "#b05cff", "#ff3b3b", "#00ffb0"];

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
    cables = [{ from: "in", to: "vhs", colour: "#00f0ff" }, { from: "vhs", to: "wobble", colour: "#ff2bd6" },
              { from: "wobble", to: "out", colour: "#ffe600" }];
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
    status = bypass ? "BYPASS ON: PRESS BYPASS (OR SPACE) TO RUN THE PATCH" : !p.complete ? "NO PATCH TO OUT: THE DRY PICTURE"
           : want.length ? want.length + " MODULE" + (want.length > 1 ? "S" : "") + " IN THE CHAIN" : "CAM STRAIGHT TO OUT";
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
    const top = 64, foot = 34, gap = 14;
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
    L.monitor = { x: mx, y: top, w: mw, h: Math.min(mw * 0.75 + 40, H * 0.55) };
    L.strip = { x: mx, y: L.monitor.y + L.monitor.h + 18, w: mw, h: 120 };
    L.jackIn = { x: L.strip.x + 46, y: L.strip.y + 62 };
    L.jackOut = { x: L.strip.x + L.strip.w - 46, y: L.strip.y + 62 };
    L.buttons = [];
    const names = [["RANDOM", "random"], ["CLEAR", "clear"], [bypass ? "BYPASS ON" : "BYPASS", "bypass"]];
    const by = L.strip.y + L.strip.h + 16, bw = (mw - 2 * 12) / 3;
    names.forEach((n, i) => L.buttons.push({ label: n[0], id: n[1], x: mx + i * (bw + 12), y: by, w: bw, h: 40 }));
}
const jackIn = m => ({ x: m.x + 20, y: m.y + 46 });
const jackOut = m => ({ x: m.x + m.w - 20, y: m.y + 46 });
const knobAt = (m, i) => {
    const n = m.knobs.length, r = Math.min(26, (m.w - 30) / (2 * n) - 4);
    return { x: m.x + m.w * (i + 0.5) / n, y: m.y + m.h - r - 34, r: r };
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
    if (near(L.jackIn, x, y, 16))
        return { kind: "source", key: "in" };
    if (near(L.jackOut, x, y, 16))
        return { kind: "input", key: "out" };
    for (const b of L.buttons)
        if (x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + b.h)
            return { kind: "button", id: b.id };
    for (let i = modules.length - 1; i >= 0; --i) {
        const m = modules[i];
        if (near(jackIn(m), x, y, 15))
            return { kind: "input", key: m.def.key };
        if (near(jackOut(m), x, y, 15))
            return { kind: "source", key: m.def.key };
        for (let k = 0; k < m.knobs.length; ++k)
            if (near(knobAt(m, k), x, y, knobAt(m, k).r + 4))
                return { kind: "knob", module: m, knob: m.knobs[k] };
        if (x >= m.x && x <= m.x + m.w && y >= m.y && y <= m.y + 28)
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

// ---- Time: for the blinking, the scrolling floor and the static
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

// ---- Drawing
function glowText(x, y, words, colour, px, align, bold) {
    for (const d of [[-2, 0], [2, 0], [0, -2], [0, 2], [0, 0]])
        C.text(x + d[0], y + d[1], words, withAlpha(colour, 0.22), px, align, bold);
    C.text(x, y, words, colour, px, align, bold);
}
const horizonY = () => H * 0.58;
function floorStill() { // (the sky, the banded sun, the horizon and the lines to it: in the rack's layer)
    const horizon = horizonY();
    C.rect(0, 0, W, horizon, "#0b0618");
    C.rect(0, horizon, W, H - horizon, "#120624");
    for (let i = 0; i < 18; ++i) {
        const y = horizon - 150 + i * 8.4;
        const r = 150, half = Math.sqrt(Math.max(0, r * r - (horizon - 2 - y) * (horizon - 2 - y)));
        if (i % 3 !== 2)
            C.rect(W * 0.82 - half, y, half * 2, 6, withAlpha(i < 9 ? "#ff3d8b" : "#ff8a3d", 0.18));
    }
    C.line(0, horizon, W, horizon, withAlpha("#ff2bd6", 0.55), 2);
    for (let i = -14; i <= 14; ++i)
        C.line(W / 2 + i * 22, horizon, W / 2 + i * W / 9, H, withAlpha("#00f0ff", 0.12), 1);
}
function floorMoving(below) { // (the floor's lines scrolling towards you, where the floor shows: under the rack)
    const horizon = horizonY(), scroll = (t * 0.35) % 1;
    C.clip(0, below, W, H - below - 34);
    for (let i = 0; i < 16; ++i) {
        const z = (i + scroll) / 16, y = horizon + (H - horizon) * z * z;
        if (y > below)
            C.line(0, y, W, y, withAlpha("#ff2bd6", 0.08 + 0.25 * z), 1);
    }
    C.unclip();
}
function knob(m, i, lit) {
    const k = m.knobs[i], p = knobAt(m, i), hue = m.def.hue;
    const start = 135, sweep = 270;
    C.circle(p.x, p.y + 2, p.r + 3, "#80000000");
    C.circle(p.x, p.y, p.r + 3, "#1a1230", withAlpha(hue, lit ? 0.5 : 0.18), 1);
    C.arc(p.x, p.y, p.r + 7, start, sweep, "#2a2140", 3);
    C.arc(p.x, p.y, p.r + 7, start, sweep * k.value, lit ? hue : withAlpha(hue, 0.45), 3);
    C.circle(p.x, p.y, p.r, "#2c2444", "#4a3e6a", 1.5);
    C.circle(p.x - p.r * 0.25, p.y - p.r * 0.3, p.r * 0.45, "#14ffffff");
    const a = (start + sweep * k.value) * Math.PI / 180;
    C.line(p.x + Math.cos(a) * p.r * 0.25, p.y + Math.sin(a) * p.r * 0.25, p.x + Math.cos(a) * p.r * 0.9, p.y + Math.sin(a) * p.r * 0.9,
           lit ? "#ffffff" : "#b0a8c8", 3);
    const active = (hover && hover.knob === k) || (drag && drag.knob === k);
    C.text(p.x, p.y + p.r + 11, active ? (k.min + (k.max - k.min) * k.value).toFixed(k.max - k.min > 20 ? 0 : 2) : k.label,
           active ? hue : "#9a90b8", 11, "center", active);
}
function jack(p, colour, label, labelSide, taken) {
    C.circle(p.x, p.y, 13, "#0e0a18", "#b9b3c8", 2.5);
    C.circle(p.x, p.y, 7, "#000000", taken ? colour : "#3a3450", 2);
    if (label)
        C.text(p.x + (labelSide < 0 ? -18 : 18), p.y - 7, label, "#c9c0e0", 11, labelSide < 0 ? "right" : "left", true);
}
// A module's panel: everything but its LED and its scope's trace (drawn every frame), kept in the rack's layer.
function module(m, lit) {
    const hue = m.def.hue;
    if (lit)
        for (let g = 3; g >= 1; --g)
            C.rect(m.x - g * 3, m.y - g * 3, m.w + g * 6, m.h + g * 6, "", withAlpha(hue, 0.08 * (4 - g)), 3, 10 + g * 3);
    C.rect(m.x, m.y, m.w, m.h, "#140c26", lit ? hue : "#3b2f5c", lit ? 2 : 1.5, 10);
    C.rect(m.x, m.y, m.w, 28, lit ? withAlpha(hue, 0.25) : "#1d1435", "", 1, 10);
    for (const s of [[8, m.h - 8], [m.w - 8, m.h - 8]]) // (screws)
        C.circle(m.x + s[0], m.y + s[1], 3.2, "#4a4262");
    (lit ? glowText : C.text)(m.x + 18, m.y + 7, m.def.name, lit ? "#ffffff" : "#b9b0d8", 13, "left", true);
    const sc = scope(m);
    C.rect(sc.x, sc.y, sc.w, sc.h, "#07040f", "#2a2140", 1, 4);
    if (!lit)
        C.line(sc.x + 4, sc.y + sc.h / 2, sc.x + sc.w - 4, sc.y + sc.h / 2, "#4a3e6a", 1.5);
    m.knobs.forEach((k, i) => knob(m, i, lit));
    jack(jackIn(m), hue, "IN", 1, cables.some(c => c.to === m.def.key));
    jack(jackOut(m), hue, "OUT", -1, cables.some(c => c.from === m.def.key));
}
const scope = m => ({ x: m.x + 14, y: m.y + 66, w: m.w - 28, h: Math.max(16, m.h - 66 - 2 * knobAt(m, 0).r - 56) });
// What moves on a lit module: its LED blinking, its scope's trace wobbling to its knobs.
function moduleLive(m) {
    const hue = m.def.hue, sc = scope(m);
    const blink = Math.floor(t * (3 + (m.knobs[0] ? m.knobs[0].value : 0.5) * 9)) % 2 === 0;
    C.circle(m.x + m.w - 20, m.y + 14, blink ? 8 : 5, blink ? hue : withAlpha(hue, 0.25));
    const k0 = m.knobs[0] ? m.knobs[0].value : 0.5, k1 = m.knobs[1] ? m.knobs[1].value : 0.5;
    const pts = [];
    for (let i = 0; i <= 24; ++i)
        pts.push(sc.x + 4 + (sc.w - 8) * i / 24,
                 sc.y + sc.h / 2 + Math.sin(i * (0.6 + k1 * 1.6) + t * (2 + k0 * 9)) * sc.h * 0.38 * (0.6 + 0.4 * Math.sin(i * 1.7 + t * 3))
                 + (m.def.key === "static" ? (noise() - 0.5) * sc.h * 0.5 : 0));
    C.polyline(pts, hue, 1.5);
}
function cableShape(a, b) {
    const dist = Math.sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    return { c1x: a.x + (b.x - a.x) * 0.25, c2x: a.x + (b.x - a.x) * 0.75, lo: Math.max(a.y, b.y) + 40 + dist * 0.28 };
}
function cable(a, b, colour) {
    const s = cableShape(a, b);
    C.curve(a.x, a.y + 4, s.c1x, s.lo + 4, s.c2x, s.lo + 4, b.x, b.y + 4, "#60000000", 9);
    C.curve(a.x, a.y, s.c1x, s.lo, s.c2x, s.lo, b.x, b.y, colour, 7);
    C.curve(a.x, a.y - 2, s.c1x, s.lo - 2, s.c2x, s.lo - 2, b.x, b.y - 2, withAlpha("#ffffff", 0.35), 2);
    for (const p of [a, b]) {
        C.circle(p.x, p.y, 10, colour, "#ffffff", 1.5);
        C.circle(p.x, p.y, 4, "#20000000");
    }
}
function signal(a, b, phase) { // (a pulse running down a live cable)
    const s = cableShape(a, b), f = (t * 0.8 + phase) % 1, u = 1 - f;
    const x = u * u * u * a.x + 3 * u * u * f * s.c1x + 3 * u * f * f * s.c2x + f * f * f * b.x;
    const y = u * u * u * a.y + 3 * u * u * f * s.lo + 3 * u * f * f * s.lo + f * f * f * b.y;
    C.circle(x, y, 7, "#40ffffff");
    C.circle(x, y, 3.5, "#ffffff");
}
const screenOf = () => ({ x: L.monitor.x + 22, y: L.monitor.y + 22, w: L.monitor.w - 44, h: L.monitor.h - 44 - 26 });
function bezel() {
    const m = L.monitor, s = screenOf();
    C.rect(m.x, m.y, m.w, m.h, "#1b1626", "#4a3e6a", 2, 26);
    C.rect(m.x + 6, m.y + 6, m.w - 12, m.h - 12, "", withAlpha("#00f0ff", 0.25), 1, 22);
    C.rect(s.x, s.y, s.w, s.h, "#020205", "", 1, 18);
    C.text(m.x + 28, m.y + m.h - 30, "MVP TRINITUBE 3000", "#8a80a8", 12, "left", true);
}
function tube() { // (over the picture: scanlines, glare, the tube's rounded edge)
    const s = screenOf();
    for (let y = s.y; y < s.y + s.h; y += 3)
        C.line(s.x, y, s.x + s.w, y, "#2a000000", 1);
    C.polygon([s.x, s.y, s.x + s.w * 0.45, s.y, s.x + s.w * 0.25, s.y + s.h, s.x, s.y + s.h], "#0affffff");
    C.rect(s.x, s.y, s.w, s.h, "", "#000000", 6, 18);
}
function screen(chainOn) {
    const s = screenOf();
    C.clip(s.x, s.y, s.w, s.h);
    if (!C.video(s.x, s.y, s.w, s.h)) {
        seed = Math.floor(t * 30) + 7;
        for (let i = 0; i < 70; ++i) {
            const g = Math.floor(noise() * 200);
            C.rect(s.x + noise() * s.w, s.y + noise() * s.h, 3 + noise() * 12, 2, "#" + hex2(g) + hex2(g) + hex2(g));
        }
        if (Math.floor(t * 2) % 2 === 0)
            C.text(s.x + s.w / 2, s.y + s.h / 2 - 22, "NO SIGNAL", "#ffffff", 30, "center", true);
        C.text(s.x + s.w / 2, s.y + s.h / 2 + 18, "press Start on the Live tab", "#c0b8d8", 13, "center");
    }
    const clock = Math.floor(t);
    C.text(s.x + 14, s.y + 12, (chainOn ? "PLAY \u25b6" : "STOP \u25a0") + "  CH 03", "#e8ffe8", 15, "left", true);
    C.text(s.x + s.w - 14, s.y + 12, "SP " + Math.floor(clock / 60) + ":" + ((clock % 60) < 10 ? "0" : "") + (clock % 60), "#e8ffe8", 15, "right", true);
    C.unclip();
    C.circle(L.monitor.x + L.monitor.w - 30, L.monitor.y + L.monitor.h - 22, 6, chainOn ? "#ff2b2b" : "#401010");
}

function draw() {
    layout(); // (every frame: a module being dragged moves with the mouse)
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
    // Everything that stays still, as one layer: drawn again only when something on it changes (a cable, a knob, the
    // mouse over a knob or a button). The cable being plugged in is left out of it: it follows the mouse.
    const over = !hover ? "" : hover.kind === "knob" ? hover.module.def.key + "/" + hover.knob.param : hover.id || hover.key || "";
    const version = JSON.stringify([W, H, cables, bypass, status, pressed, over, drag && drag.knob ? drag.knob.param : "",
                                    modules.map(m => [Math.round(m.x), Math.round(m.y)].concat(m.knobs.map(k => Math.round(k.value * 500))))]);
    C.layer("rack", version, () => {
        floorStill();
        glowText(22, 14, "JAM//BOX", "#ff2bd6", 30, "left", true);
        C.text(186, 26, "ANALOG VIDEO GLITCH RIG", "#00f0ff", 13, "left", true);
        C.text(W - 20, 22, status || " ", chainOn ? "#7cff4f" : "#ffb000", 13, "right", true);
        for (const m of modules)
            module(m, !!inChain[m.def.key]);
        const st = L.strip;
        C.rect(st.x, st.y, st.w, st.h, "#140c26", "#3b2f5c", 1.5, 10);
        C.text(st.x + 16, st.y + 12, "PATCH", "#9a90b8", 12, "left", true);
        let flow = "CAM";
        for (const m of p.chain)
            flow += " \u25b8 " + m.def.name;
        flow += p.complete ? " \u25b8 OUT" : " \u2026";
        C.text(st.x + st.w / 2, st.y + 94, flow.length > 64 ? flow.slice(0, 63) + "\u2026" : flow, chainOn ? "#ffffff" : "#8a80a8", 12, "center");
        jack(L.jackIn, "#00f0ff", "CAM IN", 1, cables.some(c => c.from === "in"));
        jack(L.jackOut, "#ff2bd6", "OUT", -1, cables.some(c => c.to === "out"));
        bezel();
        for (const b of L.buttons) {
            const on = (b.id === "bypass" && bypass) || pressed === b.id, hot = hover && hover.id === b.id;
            C.rect(b.x, b.y, b.w, b.h, on ? "#ff2bd6" : hot ? "#2a1b48" : "#1a1130", "#ff2bd6", 1.5, 8);
            C.text(b.x + b.w / 2, b.y + 12, b.id === "bypass" && bypass ? "BYPASS ON" : b.label.replace(" ON", ""), on ? "#120a20" : "#ffd6f5", 14, "center", true);
        }
        C.text(20, H - 24, "DRAG FROM A JACK TO PATCH \u00b7 RIGHT-CLICK A JACK TO PULL ITS CABLE \u00b7 DRAG A KNOB UP OR DOWN (DOUBLE-CLICK: BACK) \u00b7 "
               + "DRAG A MODULE'S TOP TO MOVE IT \u00b7 SPACE: BYPASS", "#6c6290", 11, "left");
        for (const c of cables)
            cable(sourcePoint(c.from), inputPoint(c.to), c.colour);
        for (let y = 0; y < H; y += 4)
            C.line(0, y, W, y, "#12000000", 1);
    });
    // What moves: the floor, the lit modules' LEDs and scopes, the picture, the signal down the live cables
    let bottom = 0;
    for (const m of modules)
        bottom = Math.max(bottom, m.y + m.h);
    floorMoving(Math.max(bottom, L.buttons.length ? L.buttons[0].y + L.buttons[0].h : 0) + 12);
    for (const m of modules)
        if (inChain[m.def.key])
            moduleLive(m);
    screen(chainOn);
    const sc = screenOf();
    C.layer("tube", "", tube, sc.x - 4, sc.y - 4, sc.w + 8, sc.h + 8);
    live.forEach((c, i) => signal(sourcePoint(c.from), inputPoint(c.to), i * 0.37));
    if (drag && drag.kind === "cable") {
        const target = hover && hover.kind === "input" && hover.key !== drag.from ? inputPoint(hover.key) : mouse;
        cable(sourcePoint(drag.from), target, drag.colour);
    }
}

layout();
apply();
