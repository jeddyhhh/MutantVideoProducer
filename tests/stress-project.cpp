// A gigantic project for trying the editor's speed by hand: every effect, transition, generator, audio effect, preset,
// node effect and 3D environment, on dozens of video and audio tracks, with keyframes, racks, masks, speed changes,
// nested sequences, a multicam, envelopes, ducking, markers, a tempo map and the Live tab filled in.
//   mvp_selftest stress-project <testmedia-dir> <out.mvp> [minutes]   (default 15)
// The media are linked where they are (absolute paths): the project is for this computer.

#include "core/AudioEffects.h"
#include "core/AudioMixer.h"
#include "core/Exporter.h"
#include "core/Hardware.h"
#include "core/FrameRenderer.h"
#include "core/GpuCompositor.h"
#include "core/Segmentation.h"
#include "core/Effects.h"
#include "core/Generators.h"
#include "core/MediaInfo.h"
#include "core/Multicam.h"
#include "core/NodeGraph.h"
#include "core/Presets.h"
#include "core/Project.h"
#include "core/TimelineOps.h"

#include <QCoreApplication>
#include <QOffscreenSurface>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numeric>
#include <random>
#include <cstdlib>
#include <cstdio>
#include <chrono>
#include <atomic>
#include <thread>
#include <exception>
#include <cstdlib>

namespace {
void say(const QString& s)
{
    QTextStream(stdout) << s << Qt::endl;
}
TimeUs S(double s) { return TimeUs(std::llround(s * kUsPerSecond)); }
} // namespace

int cmdStressProject(const QString& mediaDir, const QString& outPath, int minutes)
{
    const TimeUs L = S(std::max(1, minutes) * 60.0);
    Project p;
    Timeline tl = p.timeline();
    tl.tracks.clear();
    QStringList unknown;

    // ---- Media: every file of the test media, the examples' and the sound effects ----
    std::vector<int> videos, stills, sounds, sfx;
    auto addFile = [&](const QString& path, const QString& folder, std::vector<int>* forceInto = nullptr) {
        const MediaInfo info = probeMedia(path);
        if (info.video.empty() && info.audio.empty())
            return;
        const int id = p.addMedia(info);
        const double secs = double(info.duration) / kUsPerSecond;
        p.setMediaDetails(id, folder, int(id % 6), 0, 0);
        if (forceInto)
            forceInto->push_back(id);
        else if (!info.video.empty() && secs >= 1.5)
            videos.push_back(id);
        else if (!info.video.empty())
            stills.push_back(id);
        else if (secs >= 1)
            sounds.push_back(id);
    };
    for (const QFileInfo& f : QDir(mediaDir).entryInfoList(QDir::Files, QDir::Name))
        addFile(f.absoluteFilePath(), QStringLiteral("Test media/") + f.suffix().toUpper());
    const QDir bin(QCoreApplication::applicationDirPath());
    for (const QString& f : {QStringLiteral("sample.mp4"), QStringLiteral("music.m4a"), QStringLiteral("narration.m4a")})
        addFile(QDir(QDir(mediaDir).filePath(QStringLiteral("../data/examples/media"))).absoluteFilePath(f), QStringLiteral("Examples"));
    for (QDirIterator it(bin.filePath(QStringLiteral("sfx")), {QStringLiteral("*.ogg"), QStringLiteral("*.wav")}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
        addFile(it.next(), QStringLiteral("Sound effects"), &sfx);
    const int music = [&] {
        for (const auto& [id, m] : p.snapshot()->media)
            if (QFileInfo(m->path).fileName() == QLatin1String("music.m4a"))
                return id;
        return sounds.empty() ? 0 : sounds.front();
    }();
    const int narration = [&] {
        for (const auto& [id, m] : p.snapshot()->media)
            if (QFileInfo(m->path).fileName() == QLatin1String("narration.m4a"))
                return id;
        return music;
    }();
    say(QStringLiteral("INFO  media: %1 videos, %2 stills, %3 sounds, %4 sound effects").arg(videos.size()).arg(stills.size()).arg(sounds.size()).arg(sfx.size()));
    if (videos.empty() || sounds.empty()) {
        say(QStringLiteral("FAIL  no video or sound in %1").arg(mediaDir));
        return 1;
    }

    // ---- Building blocks ----
    auto track = [&](TrackType type, const QString& name) {
        Track t;
        t.id = tl.allocId();
        t.type = type;
        t.name = name;
        tl.tracks.push_back(t);
        return int(tl.tracks.size()) - 1;
    };
    // A file on a track: its picture or sound, from a place in it; looping when the event outlasts the file.
    auto put = [&](int ti, int mediaId, TimeUs at, TimeUs len, int n) -> Clip& {
        const auto m = p.mediaItem(mediaId);
        Clip c;
        c.id = tl.allocId();
        c.mediaId = mediaId;
        const bool video = tl.tracks[size_t(ti)].type == TrackType::Video;
        c.streamIndex = video && !m->info.video.empty() ? m->info.video.front().index : !m->info.audio.empty() ? m->info.audio.front().index : -1;
        c.start = at;
        c.length = len;
        const TimeUs dur = std::max<TimeUs>(m->info.duration, S(0.04));
        if (dur > len + S(0.1))
            c.sourceIn = TimeUs((n * 7919LL * kUsPerSecond / 10) % (dur - len));
        else if (m->info.duration > S(0.5))
            c.loopLength = dur;
        c.label = n % (kClipLabels + 1);
        c.fadeInCurve = n % kFadeCurves;
        c.fadeOutCurve = (n + 2) % kFadeCurves;
        tl.tracks[size_t(ti)].clips.push_back(c);
        return tl.tracks[size_t(ti)].clips.back();
    };
    auto gen = [&](int ti, const GeneratorPreset& preset, TimeUs at, TimeUs len) -> Clip& {
        Clip c;
        c.id = tl.allocId();
        c.start = at;
        c.length = len;
        c.generator = makeGenerator(preset);
        tl.tracks[size_t(ti)].clips.push_back(c);
        return tl.tracks[size_t(ti)].clips.back();
    };
    // An effect with its first number setting keyframed over `len` (event time) and every other one left as it is.
    auto effect = [&](const QString& type, TimeUs len, int n) {
        EffectInstance e = makeEffectOfType(type, tl.allocId());
        const auto meta = effectMeta(type);
        if (!meta) {
            unknown << type;
            return e;
        }
        for (const ParamDef& d : *meta->params)
            if (d.type == ParamType::Number && !d.hidden && d.max > d.min) {
                ParamValue& v = e.params[d.id];
                v.addKey(0, d.def);
                v.addKey(len / 2, d.min + (d.max - d.min) * (0.3 + 0.4 * ((n % 5) / 4.0)));
                v.addKey(len, d.def);
                v.keys.front().interp = Keyframe::Interp(n % kKeyInterps);
                break;
            }
        return e;
    };
    auto mask = [&](EffectInstance& e, int n) { // (an ellipse or box over part of the picture, moving)
        e.params[QStringLiteral("mask.shape")].value = 1 + n % 2;
        e.params[QStringLiteral("mask.x")].addKey(0, 0.3);
        e.params[QStringLiteral("mask.x")].addKey(S(3), 0.7);
        e.params[QStringLiteral("mask.y")].value = 0.5;
        e.params[QStringLiteral("mask.w")].value = 0.4;
        e.params[QStringLiteral("mask.h")].value = 0.5;
        e.params[QStringLiteral("mask.feather")].value = 3;
    };
    std::vector<const EffectDef*> plainFx, pipFx, fx3d;
    for (const EffectDef& d : videoEffects())
        (d.id.startsWith(QLatin1String("fx3d_")) || d.id.startsWith(QLatin1String("pip_3d_")) ? fx3d
         : d.id.startsWith(QLatin1String("pip_"))                                             ? pipFx
                                                                                              : plainFx)
            .push_back(&d);
    nodes::loadUserEffects();
    std::vector<const EffectDef*> nodeFx = nodes::userEffects();
    std::vector<Preset> videoPresets, audioPresets;
    for (const Preset& pr : factoryPresets())
        if (pr.isChain() && !pr.chain.empty())
            (pr.chain.front().type.startsWith(QLatin1String("a_")) ? audioPresets : videoPresets).push_back(pr);
    std::vector<const GeneratorPreset*> titles, backgrounds, scenes;
    std::map<QString, int> categories;
    for (const GeneratorPreset& g : generatorPresets()) {
        ++categories[g.category];
        const QString c = g.category.toLower();
        (c.contains(QLatin1String("anim")) || c.contains(QLatin1String("graphic")) || c.contains(QLatin1String("scene")) ? scenes
         : c.contains(QLatin1String("text")) || c.contains(QLatin1String("title")) || c.contains(QLatin1String("overlay"))
                 || c.contains(QLatin1String("shape")) || c.contains(QLatin1String("lower"))
             ? titles
             : backgrounds)
            .push_back(&g);
    }
    QStringList cats;
    for (const auto& [c, n] : categories)
        cats << QStringLiteral("%1 %2").arg(c).arg(n);
    say(QStringLiteral("INFO  generator presets: %1 titles/overlays, %2 backgrounds, %3 scenes (%4)")
            .arg(titles.size()).arg(backgrounds.size()).arg(scenes.size()).arg(cats.join(QStringLiteral(", "))));

    // ---- Video tracks, top to bottom ----
    // Titles and overlays.
    for (int k = 0; k < 4; ++k) {
        const int ti = track(TrackType::Video, QStringLiteral("Titles %1").arg(k + 1));
        int n = k;
        for (TimeUs at = S(k * 0.7); at < L && !titles.empty(); at += S(6), n += 4) {
            Clip& c = gen(ti, *titles[size_t(n) % titles.size()], at, S(4.5));
            c.fadeIn = c.fadeOut = S(0.4);
            if (n % 3 == 0)
                c.effects.push_back(effect(QStringLiteral("glow"), c.length, n));
        }
    }
    // Adjustment layers, each with a video preset chain.
    if (const GeneratorPreset* adj = findGeneratorPreset(QStringLiteral("adjustment")))
        for (int k = 0; k < 2; ++k) {
            const int ti = track(TrackType::Video, QStringLiteral("Adjustment %1").arg(k + 1));
            int n = k;
            for (TimeUs at = S(5 + k * 13); at < L; at += S(26), ++n) {
                Clip& c = gen(ti, *adj, at, S(8));
                if (!videoPresets.empty())
                    c.effects = instantiatePreset(videoPresets[size_t(n) % videoPresets.size()], [&] { return tl.allocId(); });
                c.gain = 0.7f;
            }
        }
    // The PiP effects (some timed in beats), over a picture each.
    for (int k = 0; k < 6; ++k) {
        const int ti = track(TrackType::Video, QStringLiteral("PiP %1").arg(k + 1));
        int n = k;
        for (TimeUs at = S(k * 1.3); at < L; at += S(9), n += 6) {
            Clip& c = put(ti, videos[size_t(n) % videos.size()], at, S(6), n);
            EffectInstance e = effect(pipFx[size_t(n) % pipFx.size()]->id, c.length, n);
            e.beats = n % 2;
            c.effects.push_back(e);
        }
    }
    // The 3D: effects, 3D PiPs, the ready-made environments and the animation presets.
    {
        std::vector<QJsonObject> worlds;
        for (const QFileInfo& f : QDir(bin.filePath(QStringLiteral("models/3d/environments"))).entryInfoList({QStringLiteral("*.json")}, QDir::Files, QDir::Name))
            if (QFile in(f.absoluteFilePath()); in.open(QIODevice::ReadOnly))
                if (QJsonObject layer = QJsonDocument::fromJson(in.readAll()).object().value(QStringLiteral("layer")).toObject(); !layer.isEmpty())
                    worlds.push_back(layer);
        const GeneratorPreset* blank = findGeneratorPreset(QStringLiteral("animation_blank"));
        if (!blank)
            unknown << QStringLiteral("animation_blank");
        for (int k = 0; k < 4; ++k) {
            const int ti = track(TrackType::Video, QStringLiteral("3D %1").arg(k + 1));
            int n = k;
            for (TimeUs at = S(k * 2.1); at < L; at += S(10), n += 4) {
                if (k < 2) { // effects and 3D PiPs on pictures
                    Clip& c = put(ti, videos[size_t(n) % videos.size()], at, S(7), n);
                    c.effects.push_back(effect(fx3d[size_t(n / 4 * 2 + k) % fx3d.size()]->id, c.length, n));
                } else if (k == 2 && blank && !worlds.empty()) { // a world
                    Clip& c = gen(ti, *blank, at, S(7));
                    QJsonObject world = worlds[size_t(n / 4) % worlds.size()];
                    world[QStringLiteral("id")] = QStringLiteral("world");
                    world[QStringLiteral("type")] = QStringLiteral("scene3d");
                    for (const char* key : {"x", "y"})
                        world[QLatin1String(key)] = 0;
                    world[QStringLiteral("width")] = world[QStringLiteral("height")] = 1;
                    QJsonArray layers = c.generator.data.value(QStringLiteral("layers")).toArray();
                    layers.insert(0, world);
                    c.generator.data[QStringLiteral("layers")] = layers;
                    c.generator.data[QStringLiteral("version")] = 2;
                    tl.tracks[size_t(ti)].level = 0.8f;
                } else if (!scenes.empty()) { // an animation preset
                    gen(ti, *scenes[size_t(n / 4) % scenes.size()], at, S(7));
                }
            }
        }
    }
    // Every other video effect and the node effects, keyframed, some masked, some in racks, on tracks blended together.
    std::vector<const EffectDef*> allFx = plainFx;
    allFx.insert(allFx.end(), nodeFx.begin(), nodeFx.end());
    const int fxTracks = 24;
    for (int k = 0; k < fxTracks; ++k) {
        const int ti = track(TrackType::Video, QStringLiteral("Effects %1").arg(k + 1));
        Track& t = tl.tracks[size_t(ti)];
        t.blend = k % 8;
        t.level = 0.6f + 0.4f * float(k % 3) / 2;
        int n = k;
        for (TimeUs at = S(k * 0.37); at < L; at += S(4.5), n += fxTracks) {
            const bool still = n % 11 == 0 && !stills.empty();
            Clip& c = put(ti, still ? stills[size_t(n) % stills.size()] : videos[size_t(n) % videos.size()], at, S(4), n);
            c.fadeIn = c.fadeOut = S(0.3);
            EffectInstance e = effect(allFx[size_t(n) % allFx.size()]->id, c.length, n);
            if (n % 7 == 0)
                mask(e, n);
            if (n % 13 == 0) { // in a rack, beside a second chain
                EffectInstance rack = makeRack(tl.allocId());
                rack.chains.push_back(makeRackChain(false, QStringLiteral("A"), {e}));
                RackChain b = makeRackChain(false, QStringLiteral("B"), {effect(allFx[size_t(n + 1) % allFx.size()]->id, c.length, n + 1)});
                b.params[QStringLiteral("blend")].value = double(BlendMode::Screen);
                rack.chains.push_back(b);
                c.effects.push_back(rack);
            } else {
                c.effects.push_back(e);
            }
            if (n % 5 == 0) { // Pan/Crop, keyframed
                c.panCrop[QStringLiteral("zoom")].addKey(0, 1.0);
                c.panCrop[QStringLiteral("zoom")].addKey(c.length, 1.4);
            }
            c.muted = n % 97 == 0;
        }
        t.effects.push_back(effect(plainFx[size_t(k * 17) % plainFx.size()]->id, L, k)); // track FX, keyed over the whole edit
        t.composite.active = k % 4 == 0;
        t.composite.points = {{0, 1.0}, {L / 2, 0.5, Keyframe::Interp::Smooth}, {L, 1.0}};
    }
    // Every transition, between pictures that overlap by a second.
    for (int k = 0; k < 2; ++k) {
        const int ti = track(TrackType::Video, QStringLiteral("Transitions %1").arg(k + 1));
        const auto& all = transitions();
        int n = k;
        for (TimeUs at = S(k * 2.5); at < L; at += S(4), ++n) {
            Clip& c = put(ti, videos[size_t(n) % videos.size()], at, S(5), n);
            if (at > S(k * 2.5))
                c.transitionIn = makeTransition(all[size_t(n * 2 + k) % all.size()]);
        }
    }
    // Speed: faster, slower, backwards, ramps, frame blending, optical flow, steadying, noise reduction.
    for (int k = 0; k < 4; ++k) {
        const int ti = track(TrackType::Video, QStringLiteral("Speed %1").arg(k + 1));
        int n = k;
        for (TimeUs at = S(k * 1.1); at < L; at += S(7), n += 4) {
            Clip& c = put(ti, videos[size_t(n) % videos.size()], at, S(5), n);
            c.loopLength = std::max<TimeUs>(p.mediaItem(c.mediaId)->info.duration, S(0.5));
            c.sourceIn = 0;
            switch (n % 8) {
            case 0: c.speed = 2.0; break;
            case 1: c.speed = 0.5; c.frameBlend = true; break;
            case 2: c.reverse = true; break;
            case 3: c.velocity = {true, 1.0, {{0, 0.5, Keyframe::Interp::Smooth}, {S(2.5), 3.0, Keyframe::Interp::Smooth}, {S(5), 0.5}}}; break;
            case 4: c.speed = 0.4; c.opticalFlow = true; break;
            case 5: c.stabilize = 1.0; break;
            case 6: c.denoise = 0.6; break;
            default: c.speed = 1.5; c.reverse = true; break;
            }
        }
        tl.tracks[size_t(ti)].level = 0.75f;
    }
    // Nested sequences: a small edit of its own (three tracks, effects, a title) used as one event, again and again.
    {
        Timeline inner;
        for (int k = 0; k < 3; ++k) {
            Track t;
            t.id = inner.allocId();
            t.type = TrackType::Video;
            t.name = QStringLiteral("Inner %1").arg(k + 1);
            for (int i = 0; i < 4; ++i) {
                Clip c;
                c.id = inner.allocId();
                c.mediaId = videos[size_t(k * 4 + i) % videos.size()];
                const auto m = p.mediaItem(c.mediaId);
                c.streamIndex = m->info.video.front().index;
                c.start = S(i * 2.5);
                c.length = S(3);
                c.loopLength = std::max<TimeUs>(m->info.duration, S(0.5));
                c.effects.push_back(makeEffectOfType(plainFx[size_t(k * 31 + i * 7) % plainFx.size()]->id, inner.allocId()));
                t.clips.push_back(c);
            }
            t.blend = k;
            inner.tracks.push_back(t);
        }
        Track a;
        a.id = inner.allocId();
        a.type = TrackType::Audio;
        inner.tracks.push_back(a);
        auto shared = std::make_shared<const Timeline>(inner);
        const int ti = track(TrackType::Video, QStringLiteral("Nested"));
        tl.nextId = std::max(tl.nextId, inner.nextId + 1);
        for (TimeUs at = S(3); at < L; at += S(15)) {
            Clip c;
            c.id = tl.allocId();
            c.start = at;
            c.length = S(10);
            c.sequence.value = shared;
            c.name = QStringLiteral("Nested edit");
            c.effects.push_back(effect(QStringLiteral("vignette"), c.length, int(at / kUsPerSecond)));
            tl.tracks[size_t(ti)].clips.push_back(c);
        }
        tl.tracks[size_t(ti)].level = 0.7f;
    }
    // A multicam: three angles over the whole edit, cut every few seconds.
    std::vector<int> angleTracks;
    {
        std::vector<int> ids;
        for (int k = 0; k < 3; ++k) {
            const int ti = track(TrackType::Video, QStringLiteral("Camera %1").arg(k + 1));
            angleTracks.push_back(ti);
            Clip& c = put(ti, videos[size_t(k + 3) % videos.size()], 0, L, k);
            c.loopLength = std::max<TimeUs>(p.mediaItem(c.mediaId)->info.duration, S(0.5));
            c.sourceIn = 0;
            ids.push_back(c.id);
        }
    }
    // Backgrounds at the bottom, and a matte track over one of them.
    {
        const int matte = track(TrackType::Video, QStringLiteral("Matte"));
        tl.tracks[size_t(matte)].matte = 1;
        if (const GeneratorPreset* shape = findGeneratorPreset(QStringLiteral("shape_heart")))
            for (TimeUs at = 0; at < L; at += S(20)) {
                Clip& c = gen(matte, *shape, at, S(15));
                c.generator.params[QStringLiteral("x")].addKey(0, 0.2);
                c.generator.params[QStringLiteral("x")].addKey(S(15), 0.8);
            }
        for (int k = 0; k < 3; ++k) {
            const int ti = track(TrackType::Video, QStringLiteral("Backgrounds %1").arg(k + 1));
            int n = k;
            for (TimeUs at = 0; at < L && !backgrounds.empty(); at += S(8), n += 3)
                gen(ti, *backgrounds[size_t(n) % backgrounds.size()], at, S(9)); // (1 s crossfades)
        }
    }

    // ---- Audio tracks ----
    std::vector<int> audioTracks;
    const int musicTrack = track(TrackType::Audio, QStringLiteral("Music"));
    {
        Clip& c = put(musicTrack, music, 0, L, 0);
        c.loopLength = p.mediaItem(music)->info.duration;
        c.sourceIn = 0;
        c.fadeIn = S(2);
        c.fadeOut = S(4);
        Track& t = tl.tracks[size_t(musicTrack)];
        t.volume = {true, 1.0, {{0, 0.0, Keyframe::Interp::Smooth}, {S(3), 0.8}, {L - S(5), 0.8, Keyframe::Interp::Smooth}, {L, 0.0}}};
        t.duckAmount = -14;
    }
    const int voice = track(TrackType::Audio, QStringLiteral("Narration"));
    for (TimeUs at = S(10); at < L; at += S(45))
        put(voice, narration, at, std::min<TimeUs>(p.mediaItem(narration)->info.duration, S(20)), int(at / kUsPerSecond));
    tl.tracks[size_t(musicTrack)].duckUnder = tl.tracks[size_t(voice)].id;
    if (!audioPresets.empty())
        tl.tracks[size_t(voice)].effects = instantiatePreset(audioPresets.front(), [&] { return tl.allocId(); });
    for (int k = 0; k < 6; ++k) {
        const int ti = track(TrackType::Audio, QStringLiteral("Sound effects %1").arg(k + 1));
        Track& t = tl.tracks[size_t(ti)];
        t.pan = float(k - 2.5) / 3;
        t.panEnvelope = {k % 2 == 0, 0.0, {{0, -0.8}, {L / 2, 0.8, Keyframe::Interp::Smooth}, {L, -0.8}}};
        int n = k;
        for (TimeUs at = S(k * 0.9); at < L && !sfx.empty(); at += S(3.3), n += 6)
            put(ti, sfx[size_t(n) % sfx.size()], at, std::min<TimeUs>(p.mediaItem(sfx[size_t(n) % sfx.size()])->info.duration, S(3)), n);
    }
    // Every audio effect (keyframed) and every audio preset chain, on sounds.
    const auto& afx = audioEffects();
    for (int k = 0; k < 12; ++k) {
        const int ti = track(TrackType::Audio, QStringLiteral("Audio FX %1").arg(k + 1));
        audioTracks.push_back(ti);
        Track& t = tl.tracks[size_t(ti)];
        t.level = 0.5f;
        int n = k;
        for (TimeUs at = S(k * 0.5); at < L; at += S(6), n += 12) {
            Clip& c = put(ti, sounds[size_t(n) % sounds.size()], at, S(5), n);
            c.fadeIn = c.fadeOut = S(0.2);
            c.speed = n % 9 == 0 ? 1.25 : 1.0;
            c.preservePitch = n % 2;
            if (n % 10 == 9 && !audioPresets.empty())
                c.effects = instantiatePreset(audioPresets[size_t(n) % audioPresets.size()], [&] { return tl.allocId(); });
            else
                c.effects.push_back(effect(afx[size_t(n) % afx.size()].id, c.length, n));
        }
        t.effects.push_back(effect(afx[size_t(k * 5 + 3) % afx.size()].id, L, k));
    }
    // The pictures' own sound, grouped with them: one video track's events get a twin on an audio track.
    {
        const int ti = track(TrackType::Audio, QStringLiteral("Picture sound"));
        int pipTrack = -1;
        for (size_t i = 0; i < tl.tracks.size() && pipTrack < 0; ++i)
            if (tl.tracks[i].name == QLatin1String("PiP 1"))
                pipTrack = int(i);
        if (pipTrack >= 0)
            for (Clip& v : tl.tracks[size_t(pipTrack)].clips)
                if (const auto m = p.mediaItem(v.mediaId); m && !m->info.audio.empty()) {
                    const int group = tl.allocId();
                    v.groupId = group;
                    Clip a = v;
                    a.id = tl.allocId();
                    a.streamIndex = m->info.audio.front().index;
                    a.effects.clear();
                    tl.tracks[size_t(ti)].clips.push_back(a);
                }
    }
    tl.audioMasterEffects = {effect(QStringLiteral("a_compressor"), L, 0), makeEffectOfType(QStringLiteral("a_limiter"), tl.allocId())};
    tl.audioMasterLevel = 0.9f;
    tl.outputEffects = {makeEffectOfType(QStringLiteral("vignette"), tl.allocId()), effect(QStringLiteral("noise"), L, 1)};
    tl.sortClips();

    // The multicam (after the sort: it needs the events in order).
    {
        std::vector<int> ids;
        for (int ti : angleTracks)
            if (!tl.tracks[size_t(ti)].clips.empty())
                ids.push_back(tl.tracks[size_t(ti)].clips.front().id);
        QString err;
        if (multicam::create(tl, p.snapshot()->media, ids, &err)) {
            int angle = 2;
            for (TimeUs at = S(4); at < L; at += S(4.5), angle = angle % 3 + 1)
                multicam::cut(tl, p.snapshot()->media, angle, at, &err);
        } else {
            unknown << QStringLiteral("multicam: ") + err;
        }
    }

    // ---- Markers, regions, the tempo ----
    for (TimeUs at = 0, i = 0; at < L; at += S(5), ++i) {
        Marker m;
        m.id = tl.allocId();
        m.time = at;
        m.length = i % 12 == 0 ? S(30) : 0;
        m.name = m.length ? QStringLiteral("Section %1").arg(i / 12 + 1) : (i % 3 ? QString() : QStringLiteral("Beat %1").arg(i));
        m.color = int(i % kMarkerColors);
        tl.markers.push_back(m);
    }
    tl.sortMarkers();
    tl.tempo.points = {{0, 120, false, true}, {L / 3, 120, true, true}, {L / 2, 140, false, true}, {L * 3 / 4, 90, false, true}};

    // ---- The Live tab ----
    {
        int n = 0;
        for (LivePad& pad : tl.livePads) {
            pad.name = QStringLiteral("Pad %1").arg(++n);
            if (!videoPresets.empty())
                pad.effects = instantiatePreset(videoPresets[size_t(n * 3) % videoPresets.size()], [&] { return tl.allocId(); });
            pad.momentary = n % 4 == 0;
            pad.mix = 0.5 + 0.5 * (n % 2);
        }
        tl.liveEffects = {makeEffectOfType(QStringLiteral("hsl"), tl.allocId()), makeEffectOfType(plainFx[7 % plainFx.size()]->id, tl.allocId())};
        for (int k = 0; k < kLiveLayers; ++k)
            tl.liveLayerEffects[size_t(k)] = {makeEffectOfType(plainFx[size_t(k * 11) % plainFx.size()]->id, tl.allocId())};
        for (int k = 0; k < 7; ++k) {
            LiveOverlay o;
            o.kind = LiveOverlay::Kind(k);
            o.text = QStringLiteral("Stress test");
            o.anchor = k;
            o.pulse = k % 2;
            tl.liveOverlays.push_back(o);
        }
        for (int k = 0; k < kLiveScenes; ++k) {
            LiveScene& s = tl.liveScenes[size_t(k)];
            s.name = QStringLiteral("Scene %1").arg(k + 1);
            s.liveEffects = {makeEffectOfType(plainFx[size_t(k * 13 + 5) % plainFx.size()]->id, tl.allocId())};
            s.pad = k;
            s.overlays = {tl.liveOverlays[size_t(k) % tl.liveOverlays.size()]};
            s.used = true;
        }
        for (int k = 0; k < 12; ++k)
            tl.liveSetlist.push_back({QStringLiteral("Song %1").arg(k + 1), QString(), 90.0 + k * 5, k % 2 == 0, k % kLiveScenes, QStringLiteral("Notes for song %1").arg(k + 1)});
    }

    // ---- Save, read back, report ----
    p.applyEdit(tl, QStringLiteral("stress project"));
    QElapsedTimer t;
    t.start();
    QString err;
    QDir().mkpath(QFileInfo(outPath).absolutePath());
    const bool saved = p.save(outPath, &err);
    const qint64 saveMs = t.elapsed();
    Project loaded;
    QStringList missing;
    t.restart();
    const bool ok = saved && loaded.load(outPath, &err, &missing);
    const qint64 loadMs = t.elapsed();
    size_t events = 0, effects = 0, keys = 0, video = 0, audio = 0;
    std::function<void(const EffectChain&)> countFx = [&](const EffectChain& chain) {
        for (const EffectInstance& e : chain) {
            ++effects;
            for (const auto& [id, v] : e.params)
                keys += v.keys.size();
            for (const RackChain& rc : e.chains)
                countFx(rc.effects);
        }
    };
    for (const Track& tr : loaded.timeline().tracks) {
        (tr.type == TrackType::Audio ? audio : video)++;
        countFx(tr.effects);
        for (const Clip& c : tr.clips) {
            ++events;
            countFx(c.effects);
        }
    }
    if (!unknown.isEmpty())
        say(QStringLiteral("WARN  left out: %1").arg(unknown.join(QStringLiteral("; "))));
    say(QStringLiteral("%1  %2: %3 min, %4 video + %5 audio tracks, %6 events, %7 effects, %8 keyframes, %9 markers, %10 media; "
                       "%11 MB, saved in %12 ms, read back in %13 ms %14")
            .arg(ok && missing.isEmpty() ? QStringLiteral("PASS") : QStringLiteral("FAIL"), QDir::toNativeSeparators(outPath))
            .arg(minutes).arg(video).arg(audio).arg(events).arg(effects).arg(keys).arg(loaded.timeline().markers.size())
            .arg(loaded.snapshot()->media.size())
            .arg(double(QFileInfo(outPath).size()) / 1e6, 0, 'f', 1).arg(saveMs).arg(loadMs).arg(err + missing.join(QLatin1Char(' '))));
    return ok && missing.isEmpty() ? 0 : 1;
}

// Rendering while the preview jumps about (the decoders of both share the one GPU device and decode on several threads
// each): neither may wait on the other forever. A watchdog fails it when nothing moves for a minute.
static int renderWhileJumping(const ProjectSnapshot& base, FrameRenderer& r, QSize size, double from, double to)
{
    const FrameRate fps = base.settings.fps;
    const auto& presets = exportPresets();
    const auto preset = std::find_if(presets.begin(), presets.end(), [](const ExportPreset& x) { return x.name == QLatin1String("YouTube 1080p"); });
    ExportSettings s = withGpuEncoder(settingsFromPreset(*preset, base.settings), nullptr);
    s.path = QDir::temp().filePath(QStringLiteral("mvp-profile-together.mp4"));
    s.rangeStart = S(from);
    s.rangeEnd = S(to);
    std::atomic<bool> finished{false};
    std::atomic<int> rendered{0}, jumps{0};
    std::thread watchdog([&] { // (stuck: neither moved for a minute; slow is fine)
        int still = 0, lastFrames = -1, lastJumps = -1;
        for (int i = 1; !finished; ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            if (i % 30 == 0)
                say(QStringLiteral("INFO  %1 s: %2 frames rendered, %3 jumps").arg(i).arg(rendered.load()).arg(jumps.load()));
            const bool moved = rendered != lastFrames || jumps != lastJumps;
            lastFrames = rendered;
            lastJumps = jumps;
            still = moved ? 0 : still + 1;
            if (still >= 60 && !finished) {
                say(QStringLiteral("FAIL  rendering while the preview jumps: nothing moved for a minute (stuck at %1 frames, %2 jumps)")
                        .arg(lastFrames).arg(lastJumps));
                std::fflush(stdout);
                std::_Exit(3);
            }
        }
    });
    auto exportSurface = createGpuSurface();
    bool ok = false;
    QString error;
    std::thread render([&] {
        Exporter exporter;
        ok = exporter.run(base, s, {}, exportSurface.get(), [&](const ExportStatus& st) { rendered = int(st.frames); });
        error = exporter.error();
    });
    std::mt19937 rng(9);
    const TimeUs end = std::max<TimeUs>(S(1), base.timeline.duration() - S(1));
    QElapsedTimer e;
    e.start();
    while (jumps < 40) {
        r.render(base, fps.timeOf(fps.frameAt(TimeUs(std::uniform_real_distribution<double>(0, double(end))(rng)))), size);
        ++jumps;
    }
    const double jumpSecs = e.nsecsElapsed() / 1e9;
    render.join();
    finished = true;
    watchdog.join();
    QFile::remove(s.path);
    if (!ok) {
        say(QStringLiteral("FAIL  render while jumping: %1").arg(error));
        return 1;
    }
    say(QStringLiteral("PASS  rendered %1-%2 s while the preview jumped %3 times (%4 ms a jump), neither stuck")
            .arg(from).arg(to).arg(jumps).arg(jumpSecs * 1000 / jumps, 0, 'f', 0));
    return 0;
}

// Where the preview's time goes in a project: every frame from `from` to `to` (seconds) drawn as the preview draws them
// (the GPU renderer, preview quality, a half-size picture), then, at the slowest moment, the time each track and each
// event's effects add (drawn with it left out), and the sound's mixing against the clock.
//   mvp_selftest profile-project <file.mvp> [from] [to]
// flags: --no-proxies (the footage itself, as with proxies off), --export (also renders from..to as YouTube 1080p), --together (renders
// from..to while the preview jumps about: fails if either gets stuck).
int cmdProfileProject(const QString& path, double from, double to, const QStringList& flags)
{
    const bool proxies = !flags.contains(QStringLiteral("--no-proxies"));
    Project p;
    QString err;
    QStringList missing;
    QElapsedTimer t;
    t.start();
    if (!p.load(path, &err, &missing)) {
        say(QStringLiteral("FAIL  %1: %2").arg(path, err));
        return 1;
    }
    say(QStringLiteral("INFO  opened in %1 ms (%2 missing)").arg(t.elapsed()).arg(missing.size()));
    warmSegmentation(p.timeline(), QSize(p.settings().width, p.settings().height)); // (as opening it in the editor)
    const ProjectSnapshot base = *p.snapshot();
    const FrameRate fps = base.settings.fps;
    const QSize size(base.settings.width / 2, base.settings.height / 2);
    auto surface = createGpuSurface();
    auto r = createFrameRenderer(false, surface.get(), &err);
    r->setUseProxies(proxies);
    say(QStringLiteral("INFO  renderer: %1, %2x%3, %4").arg(r->name()).arg(size.width()).arg(size.height()).arg(proxies ? QStringLiteral("proxies") : QStringLiteral("no proxies")));
    if (flags.contains(QStringLiteral("--together-only")))
        return renderWhileJumping(base, *r, size, from, to);
    auto ms = [&](const ProjectSnapshot& s, int64_t frame, int count) { // (frames in a row, as playing)
        QElapsedTimer e;
        e.start();
        for (int i = 0; i < count; ++i)
            r->render(s, fps.timeOf(frame + i), size);
        return e.nsecsElapsed() / 1e6 / count;
    };

    // Along the stretch, frame by frame.
    const int64_t f0 = fps.frameAt(S(from)), f1 = fps.frameAt(S(to));
    r->render(base, fps.timeOf(f0), size);
    int64_t worst = f0;
    double worstMs = 0, sum = 0;
    QString line;
    for (int64_t f = f0; f < f1; ++f) {
        const double m = ms(base, f, 1);
        sum += m;
        if (m > worstMs)
            worstMs = m, worst = f;
        if ((f - f0) % 15 == 14) {
            line += QStringLiteral(" %1").arg(sum / 15, 0, 'f', 0);
            sum = 0;
        }
    }
    say(QStringLiteral("INFO  ms a frame, each half second from %1 s:%2 (the preview needs %3)").arg(from).arg(line).arg(1000.0 / fps.toDouble(), 0, 'f', 1));
    say(QStringLiteral("INFO  slowest frame %1 ms at %2 s").arg(worstMs, 0, 'f', 1).arg(double(fps.timeOf(worst)) / kUsPerSecond, 0, 'f', 2));

    // Where each frame's time goes: the stretch again, each track's drawing timed (its decoding, effects and
    // compositing, the GPU waited for). (Switching things off to compare misleads: an event without its effect
    // can hide every track under it.)
    struct Cost { double ms; QString what; };
    auto top = [&](std::vector<Cost>& list, const QString& title) {
        std::sort(list.begin(), list.end(), [](const Cost& a, const Cost& b) { return a.ms > b.ms; });
        QStringList out;
        for (size_t i = 0; i < std::min<size_t>(15, list.size()); ++i)
            out << QStringLiteral("%1 %2").arg(list[i].ms, 0, 'f', 1).arg(list[i].what);
        say(QStringLiteral("INFO  %1:\n        %2").arg(title, out.join(QStringLiteral("\n        "))));
    };
    if (auto* g = dynamic_cast<GpuCompositor*>(r.get())) {
        std::map<QString, double> times;
        const int before = g->cpuFallbacks();
        g->setTrackTiming(&times);
        for (int64_t f = f0; f < f1; ++f)
            r->render(base, fps.timeOf(f), size);
        g->setTrackTiming(nullptr);
        std::vector<Cost> tracks;
        double total = 0;
        for (const auto& [name, t] : times) {
            tracks.push_back({t / double(std::max<int64_t>(1, f1 - f0)), name});
            total += tracks.back().ms;
        }
        top(tracks, QStringLiteral("video tracks, ms a frame (%1 in all; %2 effects drawn by the CPU)").arg(total, 0, 'f', 1).arg(g->cpuFallbacks() - before));
    }

    // Jumping: the frame at random places (a click on the ruler, a marker, J/K/L), each from wherever the last was;
    // then dragging the playhead (a frame every 50 ms of timeline, as fast as they come).
    {
        std::mt19937 rng(7);
        const TimeUs end = std::max<TimeUs>(S(1), base.timeline.duration() - S(1));
        std::vector<double> jumps;
        std::map<QString, double> jumpTimes; // (by track: where a jump's time goes)
        auto* gpu = dynamic_cast<GpuCompositor*>(r.get());
        if (gpu)
            gpu->setTrackTiming(&jumpTimes);
        for (int i = 0; i < 30; ++i) {
            const TimeUs at = TimeUs(std::uniform_real_distribution<double>(0, double(end))(rng));
            QElapsedTimer e;
            e.start();
            r->render(base, fps.timeOf(fps.frameAt(at)), size);
            jumps.push_back(e.nsecsElapsed() / 1e6);
        }
        if (gpu)
            gpu->setTrackTiming(nullptr);
        std::vector<double> sorted = jumps;
        std::sort(sorted.begin(), sorted.end());
        std::vector<double> drag;
        const TimeUs d0 = S(from);
        for (int i = 0; i < 60; ++i) {
            QElapsedTimer e;
            e.start();
            r->render(base, fps.timeOf(fps.frameAt(d0 + S(0.05 * i))), size);
            drag.push_back(e.nsecsElapsed() / 1e6);
        }
        std::sort(drag.begin(), drag.end());
        say(QStringLiteral("INFO  jumping to 30 random places: median %1 ms, slowest %2 ms; dragging the playhead from %3 s: median %4 ms, slowest %5 ms a frame")
                .arg(sorted[sorted.size() / 2], 0, 'f', 0).arg(sorted.back(), 0, 'f', 0).arg(from)
                .arg(drag[drag.size() / 2], 0, 'f', 0).arg(drag.back(), 0, 'f', 0));
        std::vector<Cost> byTrack;
        double inTracks = 0;
        for (const auto& [name, ms] : jumpTimes) {
            byTrack.push_back({ms / jumps.size(), name});
            inTracks += ms / jumps.size();
        }
        top(byTrack, QStringLiteral("video tracks when jumping, ms a jump (%1 of the %2 in the tracks)")
                         .arg(inTracks, 0, 'f', 0).arg(std::accumulate(jumps.begin(), jumps.end(), 0.0) / jumps.size(), 0, 'f', 0));
    }

    // The sound: mixing each second of it, in the preview's chunks.
    {
        AudioMixer mixer(base.settings.sampleRate);
        const int rate = base.settings.sampleRate, chunk = 1024;
        std::vector<float> buf(size_t(chunk) * 2);
        QString secs;
        for (int s = int(from); s < int(std::ceil(to)); ++s) {
            QElapsedTimer e;
            e.start();
            for (int64_t pos = int64_t(s) * rate; pos < int64_t(s + 1) * rate; pos += chunk)
                mixer.mix(base, pos, chunk, buf.data());
            secs += QStringLiteral(" %1").arg(e.elapsed());
        }
        say(QStringLiteral("INFO  sound: ms to mix each second from %1 s:%2 (over 1000: it can't keep up)").arg(int(from)).arg(secs));
    }
    // The sound in its slowest second: each audio track left out, then each event's effects (a fresh mixer each time,
    // playing from two seconds before).
    {
        const int rate = base.settings.sampleRate, chunk = 1024;
        int slowSec = int(from);
        {
            AudioMixer mixer(rate);
            std::vector<float> buf(size_t(chunk) * 2);
            qint64 worstMs = -1;
            for (int s = int(from); s < int(std::ceil(to)); ++s) {
                QElapsedTimer e;
                e.start();
                for (int64_t pos = int64_t(s) * rate; pos < int64_t(s + 1) * rate; pos += chunk)
                    mixer.mix(base, pos, chunk, buf.data());
                if (e.elapsed() > worstMs)
                    worstMs = e.elapsed(), slowSec = s;
            }
        }
        auto mixMs = [&](const ProjectSnapshot& s) {
            AudioMixer mixer(rate);
            std::vector<float> buf(size_t(chunk) * 2);
            QElapsedTimer e;
            for (int64_t pos = int64_t(std::max<double>(from, slowSec - 2)) * rate; pos < int64_t(slowSec + 1) * rate; pos += chunk) {
                if (pos >= int64_t(slowSec) * rate && !e.isValid())
                    e.start(); // (played up to here first: what builds up while playing counts)
                mixer.mix(s, pos, chunk, buf.data());
            }
            return e.nsecsElapsed() / 1e6;
        };
        const double all = mixMs(base);
        say(QStringLiteral("INFO  sound from %1 s: %2 ms to mix that second").arg(slowSec).arg(all, 0, 'f', 0));
        const TimeUs ta = S(slowSec), tb = S(slowSec + 1);
        std::vector<Cost> tracksA, fxA;
        for (size_t i = 0; i < base.timeline.tracks.size(); ++i) {
            const Track& tr = base.timeline.tracks[i];
            if (tr.type != TrackType::Audio || tr.muted)
                continue;
            ProjectSnapshot s = base;
            s.timeline.tracks[i].muted = true;
            tracksA.push_back({all - mixMs(s), tr.name});
            for (size_t k = 0; k < tr.clips.size(); ++k) {
                const Clip& c = tr.clips[k];
                if (c.effects.empty() || c.start >= tb || c.end() <= ta - S(2))
                    continue;
                ProjectSnapshot e = base;
                for (EffectInstance& x : e.timeline.tracks[i].clips[k].effects)
                    x.enabled = false;
                QStringList types;
                for (const EffectInstance& x : c.effects)
                    types << x.type;
                fxA.push_back({all - mixMs(e), QStringLiteral("%1 on %2").arg(types.join(QLatin1Char('+')), tr.name)});
            }
        }
        top(tracksA, QStringLiteral("audio tracks (ms a second)"));
        top(fxA, QStringLiteral("audio events' effects (ms a second)"));
    }

    // Editing: what dragging an event, letting go, undo, redo and the autosave cost (the timeline's own work, not
    // the window's drawing).
    {
        auto took = [](auto&& f) {
            QElapsedTimer e;
            e.start();
            f();
            return e.nsecsElapsed() / 1e6;
        };
        const Timeline before = p.timeline();
        size_t ti = 0;
        while (ti < before.tracks.size() && before.tracks[ti].clips.size() < 2)
            ++ti;
        double copy = took([&] { Timeline c = p.timeline(); (void)c; });
        double same = took([&] { (void)(p.timeline() == before); });
        double drag = 0, snap = 0;
        const int steps = 30;
        for (int i = 1; i <= steps; ++i) {
            drag += took([&] { // (as the timeline's drags do: from the state before, moved in)
                Timeline t = before;
                t.tracks[ti].clips[0].start += S(0.02 * i);
                p.setTimelineLive(std::move(t));
            });
            snap += took([&] { p.snapshot(); }); // (the preview takes one after each change)
        }
        const double commit = took([&] { p.commitEdit(before, QStringLiteral("move")); });
        const double undo = took([&] { p.undoStack()->undo(); p.snapshot(); });
        const double redo = took([&] { p.undoStack()->redo(); p.snapshot(); });
        const QString backup = QDir::temp().filePath(QStringLiteral("mvp-profile-autosave.mvp"));
        std::function<bool(QString*)> writer;
        const double autosave = took([&] { writer = p.backupWriter(backup); }); // (the window's part)
        const double written = took([&] { writer(&err); });                      // (the autosave thread's)
        QFile::remove(backup);
        say(QStringLiteral("INFO  editing: copy the timeline %1 ms, compare %2 ms; a drag step %3 ms + its snapshot %4 ms; "
                           "letting go %5 ms; undo %6 ms; redo %7 ms; autosave %8 ms on the window's thread + %9 ms writing")
                .arg(copy, 0, 'f', 1).arg(same, 0, 'f', 1).arg(drag / steps, 0, 'f', 1).arg(snap / steps, 0, 'f', 1)
                .arg(commit, 0, 'f', 1).arg(undo, 0, 'f', 1).arg(redo, 0, 'f', 1).arg(autosave, 0, 'f', 0).arg(written, 0, 'f', 0));
    }

    // Rendering it: from..to as YouTube 1080p, the encoder the Deliver tab would pick, and where the time went.
    if (flags.contains(QStringLiteral("--export"))) {
        const auto& presets = exportPresets();
        const auto preset = std::find_if(presets.begin(), presets.end(), [](const ExportPreset& x) { return x.name == QLatin1String("YouTube 1080p"); });
        if (preset == presets.end()) {
            say(QStringLiteral("FAIL  no YouTube 1080p preset"));
            return 1;
        }
        QString encoder;
        ExportSettings s = withGpuEncoder(settingsFromPreset(*preset, base.settings), &encoder);
        s.path = QDir::temp().filePath(QStringLiteral("mvp-profile-export.mp4"));
        s.rangeStart = S(from);
        s.rangeEnd = S(to);
        ExportStatus last;
        QElapsedTimer e;
        e.start();
        Exporter exporter;
        const bool ok = exporter.run(base, s, {}, surface.get(), [&](const ExportStatus& st) { last = st; });
        const double secs = e.nsecsElapsed() / 1e9;
        QFile::remove(s.path);
        if (!ok) {
            say(QStringLiteral("FAIL  render: %1").arg(exporter.error()));
            return 1;
        }
        say(QStringLiteral("INFO  render %1-%2 s as YouTube 1080p (%3, %4): %5 s for %6 frames = %7 frames a second (%8x real time); "
                           "drawing %9 s, colour %10 s, sound %11 s, encoding %12 s")
                .arg(from).arg(to).arg(exporter.rendererName(), encoder.isEmpty() ? s.videoEncoder : encoder).arg(secs, 0, 'f', 1)
                .arg(last.frames).arg(last.frames / std::max(0.001, secs), 0, 'f', 1).arg((to - from) / std::max(0.001, secs), 0, 'f', 2)
                .arg(last.renderingSeconds, 0, 'f', 1).arg(last.conversionSeconds, 0, 'f', 1).arg(last.audioSeconds, 0, 'f', 1)
                .arg(last.encodingSeconds, 0, 'f', 1));
    }

    if (flags.contains(QStringLiteral("--together")))
        return renderWhileJumping(base, *r, size, from, to);
    return 0;
}
