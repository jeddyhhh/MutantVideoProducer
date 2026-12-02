// Launch Kit: the release for a platform: the mix measured and set to its loudness, its outputs, and the render.

const args = mvp.args;
// (the ceilings are the Deliver tab's targets' own, so its checks agree)
const PLATFORMS = {
    youtube: { name: "YouTube", lufs: -14, peak: -1.5, target: 1, pack: "youtube" },
    social: { name: "Shorts, Reels and TikTok", lufs: -14, peak: -1.5, target: 1, pack: "social" },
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
    // Its peaks would stop it short of the target: a limiter on the master (as a mastering engineer would) lets the gain
    // in front of it bring the mix all the way up, with nothing over the ceiling.
    let room = typeof level.safe_gain_db === "number" ? level.safe_gain_db : go.lufs - level.integrated_lufs;
    const limited = (mvp.call("get_project").audio_master_effects || []).some(fx => fx.type === "a_limiter" && fx.enabled !== false);
    if (args.loudness && !limited && go.lufs - level.integrated_lufs > room + 0.5) {
        mvp.call("add_effect", { target: "audio_master", effect: "a_limiter", params: { ceiling: go.peak - 0.2, release: 80 } });
        mvp.log("Added a limiter on the master (ceiling " + (go.peak - 0.2).toFixed(1) + " dB): "
                + (level.true_peak_dbtp > go.peak ? "its peaks (" + level.true_peak_dbtp.toFixed(1) + " dBTP) were over the ceiling"
                                                  : "its peaks held the mix " + (go.lufs - level.integrated_lufs - room).toFixed(1)
                                                    + " LU short of the target"));
        room = go.lufs - level.integrated_lufs;
    }
    // (only when there's gain to give: a mix as loud as its peaks allow gets no second master gain)
    if (args.loudness && Math.abs(level.integrated_lufs - go.lufs) > 0.5 && Math.abs(room) >= 0.1) {
        const applied = mvp.call("audio_finishing", { action: "apply_gain", lufs: go.lufs, true_peak: go.peak });
        const after = mvp.call("audio_finishing", { action: "analyze", lufs: go.lufs, true_peak: go.peak });
        mvp.log("Set it: " + (applied.applied_gain_db >= 0 ? "+" : "") + Number(applied.applied_gain_db).toFixed(1) + " dB of master gain, now "
                + after.integrated_lufs.toFixed(1) + " LUFS" + (after.integrated_lufs < go.lufs - 0.5 ? " (as loud as the peaks allow)" : ""));
    } else if (args.loudness) {
        mvp.log(Math.abs(level.integrated_lufs - go.lufs) <= 0.5 ? "It's at the target already." : "It's as loud as its peaks allow already.");
    }
} else if (level) {
    mvp.log("The mix is silent: nothing to set.");
}

// 2. The outputs: the platform's pack, ticked, and the Deliver tab's checks for it.
mvp.call("deliver", { action: "outputs", pack: go.pack });
// (measure_loudness: the Deliver tab measures the mix too, for its own checks and the pre-flight)
const report = mvp.call("deliver", { action: "check", loudness_target: go.target, measure_loudness: true });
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
