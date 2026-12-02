// Launch Kit: frames from across the edit, each scored the way a thumbnail is judged at a glance (get_frame gives a
// plugin a small grid of the picture's pixels). The best becomes the publish pack's thumbnail.

const args = mvp.args;
const p = mvp.call("get_project");
const end = p.duration || 0;
if (end <= 1)
    throw new Error("the edit is too short to pick a frame from");
const two = n => (n < 10 ? "0" : "") + n;
const clock = s => Math.floor(s / 60) + ":" + two(Math.floor(s % 60)) + "." + Math.floor((s % 1) * 10);

// The cuts: a frame right on one is often half of each shot (a dissolve, a blur), so a sample moves off them.
const shots = [];
for (const t of p.tracks)
    if (t.type === "video" && !t.muted)
        for (const e of t.events)
            if (e.media_id !== undefined)
                shots.push([e.start, e.end]);
const settle = t => {
    for (const [a, b] of shots)
        if (t >= a && t < b && b - a > 1)
            return Math.max(a + 0.4, Math.min(b - 0.4, t));
    return t;
};

const score = (f) => {
    const w = f.width, h = f.height, px = f.rgb, n = w * h;
    const lum = new Array(n);
    let sum = 0, sum2 = 0, rgSum = 0, ybSum = 0, rg2 = 0, yb2 = 0, clipped = 0, skin = 0, skinArea = 0;
    for (let i = 0; i < n; ++i) {
        const r = px[i * 3], g = px[i * 3 + 1], b = px[i * 3 + 2];
        const l = (0.299 * r + 0.587 * g + 0.114 * b) / 255;
        lum[i] = l;
        sum += l;
        sum2 += l * l;
        const rg = r - g, yb = 0.5 * (r + g) - b;
        rgSum += rg;
        ybSum += yb;
        rg2 += rg * rg;
        yb2 += yb * yb;
        if (l < 0.03 || l > 0.97)
            clipped++;
        const x = i % w, y = Math.floor(i / w);
        if (x > w / 6 && x < w * 5 / 6 && y > h / 8 && y < h * 7 / 8) {
            skinArea++;
            // (a skin tone, by the classic RGB rule)
            if (r > 95 && g > 40 && b > 20 && r > g && r > b && r - g > 15 && Math.max(r, g, b) - Math.min(r, g, b) > 15)
                skin++;
        }
    }
    const mean = sum / n, contrast = Math.sqrt(Math.max(0, sum2 / n - mean * mean));
    const mrg = rgSum / n, myb = ybSum / n;
    const colourful = Math.sqrt(Math.max(0, rg2 / n - mrg * mrg) + Math.max(0, yb2 / n - myb * myb)) + 0.3 * Math.sqrt(mrg * mrg + myb * myb);
    let edges = 0;
    for (let y = 0; y < h - 1; ++y)
        for (let x = 0; x < w - 1; ++x) {
            const i = y * w + x;
            edges += Math.abs(lum[i + 1] - lum[i]) + Math.abs(lum[i + w] - lum[i]);
        }
    const sharp = edges / ((w - 1) * (h - 1));
    // Something in the middle: the centre third busier than the picture as a whole.
    let cs = 0, cs2 = 0, cn = 0;
    for (let y = Math.floor(h / 3); y < Math.ceil(h * 2 / 3); ++y)
        for (let x = Math.floor(w / 3); x < Math.ceil(w * 2 / 3); ++x) {
            cs += lum[y * w + x];
            cs2 += lum[y * w + x] * lum[y * w + x];
            cn++;
        }
    const centre = Math.sqrt(Math.max(0, cs2 / cn - (cs / cn) * (cs / cn)));
    const skinShare = skin / Math.max(1, skinArea);
    const face = skinShare > 0.03 && skinShare < 0.45;
    const parts = {
        colour: Math.min(1, colourful / 90),
        contrast: Math.min(1, contrast * 4),
        sharp: Math.min(1, sharp * 9),
        exposure: Math.max(0, 1 - Math.abs(mean - 0.5) * 2.2),
        subject: Math.min(1, centre / Math.max(0.02, contrast))
    };
    let total = 28 * parts.colour + 22 * parts.contrast + 20 * parts.sharp + 18 * parts.exposure + 12 * parts.subject
                - 40 * (clipped / n > 0.35 ? clipped / n : 0);
    if (args.faces && face)
        total += 12;
    return { total: Math.max(0, Math.min(100, total)), parts: parts, face: face, mean: mean };
};
const words = s => {
    const out = [];
    if (s.parts.colour > 0.6) out.push("vivid");
    if (s.parts.contrast > 0.7) out.push("contrasty");
    if (s.parts.sharp > 0.6) out.push("sharp");
    if (s.parts.subject > 0.9) out.push("something in the middle");
    if (s.face) out.push("a face?");
    if (s.mean < 0.18) out.push("dark");
    if (s.mean > 0.82) out.push("bright");
    if (s.parts.colour < 0.2) out.push("dull");
    return out.join(", ") || "plain";
};

// The captions are hidden while it looks (a thumbnail doesn't carry them), and come back with mvp.rollback().
let hidden = 0;
p.tracks.forEach((t, i) => {
    if (t.type === "video" && !t.muted && /caption|subtitle/i.test(t.name)) {
        mvp.call("edit_track", { track: i, muted: true });
        hidden++;
    }
});
const count = Math.round(args.frames), picks = [];
try {
    for (let i = 0; i < count; ++i) {
        const t = settle(end * (0.03 + 0.94 * (i + 0.5) / count));
        const f = mvp.call("get_frame", { time: t, width: 320 });
        if (!f || !f.rgb)
            throw new Error("this version can't show a plugin the frames' pixels");
        const s = score(f);
        s.time = t;
        s.frame = f;
        picks.push(s);
    }
} finally {
    if (hidden)
        mvp.rollback();
}
picks.sort((a, b) => b.total - a.total);
const best = [];
for (const s of picks) // (the best few, a couple of seconds apart: not five frames of one shot)
    if (best.length < 5 && !best.some(b => Math.abs(b.time - s.time) < 2))
        best.push(s);

mvp.call("deliver", { action: "pack", thumbnail_time: best[0].time });
mvp.call("transport", { action: "seek", time: best[0].time });

// The winner, drawn in letters (its brightness, a character a cell).
const f = best[0].frame, ramp = " .:-=+*#%@";
mvp.log("The best of " + count + " frames, at " + clock(best[0].time) + ":");
for (let y = 0; y + 1 < f.height; y += 2) {
    let row = "";
    for (let x = 0; x < f.width; ++x) {
        let l = 0;
        for (const yy of [y, y + 1]) {
            const i = (yy * f.width + x) * 3;
            l += (0.299 * f.rgb[i] + 0.587 * f.rgb[i + 1] + 0.114 * f.rgb[i + 2]) / 255 / 2;
        }
        row += ramp[Math.min(ramp.length - 1, Math.floor(l * ramp.length))];
    }
    mvp.log(row);
}
mvp.log("");
best.forEach((s, i) => mvp.log((i + 1) + ". " + clock(s.time) + "  " + Math.round(s.total) + "/100  " + words(s)
                               + "  (colour " + Math.round(s.parts.colour * 100) + ", contrast " + Math.round(s.parts.contrast * 100)
                               + ", sharp " + Math.round(s.parts.sharp * 100) + ", exposure " + Math.round(s.parts.exposure * 100) + ")"));
mvp.log("");
mvp.log("Thumbnail: the frame at " + clock(best[0].time) + " (" + Math.round(best[0].total) + "/100); the cursor is on it. Another? "
        + "Deliver > Publish Pack > Use Cursor Frame on any of the others.");
