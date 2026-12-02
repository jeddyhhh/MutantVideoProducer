// Launch Kit: the release for a platform: the mix measured and set to its loudness, its outputs, and the render.

const args = mvp.args;
const PLATFORMS = {
    youtube: { name: "YouTube", lufs: -14, peak: -1, target: 1, pack: "youtube" },
    social: { name: "Shorts, Reels and TikTok", lufs: -14, peak: -1, target: 1, pack: "social" },
    podcast: { name: "a podcast", lufs: -16, peak: -1.5, target: 0, pack: "audio" },
    broadcast: { name: "broadcast", lufs: -23, peak: -1, target: 2, pack: "masters" }
};
const go = PLATFORMS[args.platform] || PLATFORMS.youtube;
const size = b => b > 1e9 ? (b / 1e9).toFixed(1) + " GB" : Math.round(b / 1e6) + " MB";
mvp.log("Release for " + go.name);

// 1. The loudness: measured, then a master gain to the target (limited by the true-peak ceiling).
let level = null;
try {
    level = mvp.call("audio_finishing", { action: "analyze", lufs: go.lufs, true_peak: go.peak });
} catch (e) {
    mvp.log("The mix couldn't be measured: " + e.message);
}
if (level && level.audible !== false && typeof level.integrated_lufs === "number" && isFinite(level.integrated_lufs)) {
    mvp.log("The mix: " + level.integrated_lufs.toFixed(1) + " LUFS, peaks at " + level.true_peak_dbtp.toFixed(1) + " dBTP (target "
            + go.lufs + " LUFS, " + go.peak + " dBTP)");
    if (args.loudness && Math.abs(level.integrated_lufs - go.lufs) > 0.5) {
        const applied = mvp.call("audio_finishing", { action: "apply_gain", lufs: go.lufs, true_peak: go.peak });
        const after = mvp.call("audio_finishing", { action: "analyze", lufs: go.lufs, true_peak: go.peak });
        mvp.log("Set it: " + (applied.applied_gain_db >= 0 ? "+" : "") + Number(applied.applied_gain_db).toFixed(1) + " dB of master gain, now "
                + after.integrated_lufs.toFixed(1) + " LUFS" + (after.integrated_lufs < go.lufs - 0.5 ? " (as loud as the peaks allow)" : ""));
    } else if (args.loudness) {
        mvp.log("It's at the target already.");
    }
} else if (level) {
    mvp.log("The mix is silent: nothing to set.");
}

// 2. The outputs: the platform's pack, ticked, and the Deliver tab's checks for it.
mvp.call("deliver", { action: "outputs", pack: go.pack });
const report = mvp.call("deliver", { action: "check", loudness_target: go.target });
const ticked = report.outputs.filter(o => o.ticked);
mvp.log("Outputs: " + ticked.map(o => o.template + (o.trimmed_to ? " (the first " + Math.round(o.trimmed_to) + " s)" : "")).join(", ")
        + " (about " + size(report.total_estimated_bytes) + ") into " + report.folder);
for (const c of report.checks.filter(c => c.status === "look"))
    mvp.log("  ! " + c.text);

// 3. The render, through the Render Queue.
if (args.render) {
    const queued = mvp.call("deliver", { action: "render" });
    mvp.log("Rendering " + queued.queued + " output(s) in the Render Queue" + (queued.refused ? " (" + queued.refused + ")" : ""));
} else {
    mvp.log("Ready to render: tick Render now, or press Render on the Deliver tab.");
}
