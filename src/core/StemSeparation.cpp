#include "core/StemSeparation.h"

#include "core/AiRuntime.h"
#include "core/AudioDecoder.h"
#include "core/Brand.h"
#include "core/MediaInfo.h"
#include "core/TimelineOps.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>

namespace stems {

QString workerPath()
{
    return aiRuntimeWorkerPath(QStringLiteral("stems"), QString());
}

QStringList workerArguments(const QString& program)
{
    return aiRuntimeWorkerArguments(QStringLiteral("stems"), program);
}

bool writeEventWav(const ProjectSnapshot& snap, const Clip& clip, const QString& path, QString* why)
{
    auto fail = [&](const QString& text) {
        if (why)
            *why = text;
        return false;
    };
    const auto it = snap.media.find(clip.mediaId);
    const MediaItem* media = it != snap.media.end() ? it->second.get() : nullptr;
    if (clip.isGenerated() || clip.isSequence() || !media || !media->info.audioStream(clip.streamIndex))
        return fail(QStringLiteral("Choose a sound event from a file."));
    if (clip.speed != 1.0 || clip.reverse || clip.hasRamp() || clip.loops())
        return fail(QStringLiteral("Put the event's speed back to 100% first (or render it to a file and separate that)."));
    constexpr int rate = 44100;
    AudioDecoder dec;
    QString error;
    if (!dec.open(media->path, media->info.audioStream(clip.streamIndex)->index, rate, &error))
        return fail(error);
    const int64_t first = clip.sourceIn * rate / kUsPerSecond, frames = clip.length * rate / kUsPerSecond;
    if (frames <= 0)
        return fail(QStringLiteral("The event is empty."));
    if (frames * 8 > 0xFFFFFFFFll - 36) // (a WAV file's sizes are 32-bit: about 3 hours 20 minutes of this)
        return fail(QStringLiteral("The event is too long to separate at once: split it into parts of under three hours."));
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return fail(QStringLiteral("Can't write %1").arg(path));
    QDataStream st(&f);
    st.setByteOrder(QDataStream::LittleEndian);
    st.setFloatingPointPrecision(QDataStream::SinglePrecision);
    const quint32 bytes = quint32(frames * 8);
    st.writeRawData("RIFF", 4);
    st << quint32(36 + bytes);
    st.writeRawData("WAVEfmt ", 8);
    st << quint32(16) << quint16(3) << quint16(2) << quint32(rate) << quint32(rate * 8) << quint16(8) << quint16(32);
    st.writeRawData("data", 4);
    st << bytes;
    std::vector<float> buf(size_t(rate) * 2);
    for (int64_t done = 0; done < frames;) {
        const int n = int(std::min<int64_t>(rate, frames - done));
        dec.read(first + done, n, buf.data());
        for (int i = 0; i < n * 2; ++i)
            st << buf[size_t(i)];
        done += n;
    }
    return f.commit() || fail(QStringLiteral("Can't write %1").arg(path));
}

std::vector<int> place(Timeline& tl, const MediaMap& media, int clipId, const std::vector<int>& mediaIds, const QStringList& names, QString* why)
{
    int ti = -1;
    Clip* original = tl.findClip(clipId, &ti);
    if (!original || ti < 0 || mediaIds.empty()) {
        if (why)
            *why = QStringLiteral("The event isn't on the timeline any more.");
        return {};
    }
    const Clip source = *original;
    const QString base = tl.tracks[size_t(ti)].name;
    const int group = tl.allocId();
    std::vector<int> made;
    for (size_t k = 0; k < mediaIds.size(); ++k) {
        const int index = ops::addTrack(tl, TrackType::Audio, ti + 1 + int(k));
        Track& track = tl.tracks[size_t(index)];
        track.name = QStringLiteral("%1 - %2").arg(base, k < size_t(names.size()) ? names[int(k)] : QString::number(k + 1));
        Clip c;
        c.id = tl.allocId();
        c.mediaId = mediaIds[k];
        const auto m = media.find(mediaIds[k]);
        c.streamIndex = m != media.end() && m->second && m->second->info.hasAudio() ? m->second->info.audio.front().index : 0;
        c.start = source.start;
        c.length = source.length;
        c.gain = source.gain;
        c.fadeIn = source.fadeIn;
        c.fadeOut = source.fadeOut;
        c.name = track.name;
        c.groupId = group;
        track.clips.push_back(c);
        made.push_back(c.id);
    }
    if (Clip* again = tl.findClip(clipId))
        again->muted = true;
    return made;
}

QString drumStem(const ProjectSnapshot& snap, const Clip& clip, const std::function<bool(double)>& progress, QString* why)
{
    auto fail = [&](const QString& text) {
        if (why)
            *why = text;
        return QString();
    };
    const auto it = snap.media.find(clip.mediaId);
    if (it == snap.media.end() || clip.isGenerated())
        return fail(QStringLiteral("Not a sound event from a file."));
    const QFileInfo source(it->second->path);
    const QByteArray env = qgetenv("MVP_DRUM_STEM_DIR");
    const QString cache = !env.isEmpty() ? QString::fromLocal8Bit(env)
                                         : QDir(brand::storageLocation(QStandardPaths::CacheLocation)).filePath(QStringLiteral("drum-stems"));
    const QString key = QString::fromLatin1(QCryptographicHash::hash(QStringLiteral("%1|%2|%3|%4|%5|%6")
                                                                         .arg(source.absoluteFilePath())
                                                                         .arg(source.size())
                                                                         .arg(source.lastModified().toMSecsSinceEpoch())
                                                                         .arg(clip.streamIndex)
                                                                         .arg(clip.sourceIn)
                                                                         .arg(clip.length)
                                                                         .toUtf8(),
                                                                     QCryptographicHash::Sha1)
                                                .toHex()
                                                .left(20));
    const QString drums = QDir(cache).filePath(key + QStringLiteral(".wav"));
    if (QFileInfo::exists(drums))
        return drums;
    const QString program = workerPath();
    if (program.isEmpty())
        return fail(QStringLiteral("Install the Stem Separation engine first (Tools > AI Components), or turn off Analyse the Drums Alone in Options > Preferences."));
    const QString work = QDir(cache).filePath(key);
    QDir(work).removeRecursively();
    if (!QDir().mkpath(work))
        return fail(QStringLiteral("Could not make the folder %1.").arg(QDir::toNativeSeparators(work)));
    struct Tidy { // (the event's sound and the other stems: only the drums are kept)
        QString dir;
        ~Tidy() { QDir(dir).removeRecursively(); }
    } tidy{work};
    const QString input = QDir(work).filePath(QStringLiteral("event.wav"));
    QString whyNot;
    if (!writeEventWav(snap, clip, input, &whyNot))
        return fail(whyNot);
    const QJsonObject request{{"input", input},
                              {"output", work},
                              {"stems", 4},
                              {"model", "htdemucs"},
                              {"device", "cuda"},
                              {"models", QDir(aiRuntimeRoot()).filePath(QStringLiteral("models/demucs"))}};
    QSaveFile file(QDir(work).filePath(QStringLiteral("request.json")));
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(request).toJson()) < 0 || !file.commit())
        return fail(QStringLiteral("Could not write to %1.").arg(QDir::toNativeSeparators(work)));
    QProcess process;
    process.start(program, workerArguments(program) << QDir(work).filePath(QStringLiteral("request.json")));
    if (!process.waitForStarted(30000))
        return fail(QStringLiteral("The Stem Separation engine could not start (%1). Repair it in Tools > AI Components.").arg(process.errorString()));
    QByteArray pending;
    QString made, error;
    auto read = [&] {
        pending += process.readAllStandardOutput();
        while (pending.contains('\n')) {
            const int end = int(pending.indexOf('\n'));
            const QJsonObject o = QJsonDocument::fromJson(pending.left(end)).object();
            pending.remove(0, end + 1);
            if (o.contains("error"))
                error = o["error"].toString();
            if (o["done"].toBool())
                made = o["stems"].toObject().value(QStringLiteral("drums")).toString();
            if (o.contains("progress") && progress && !progress(std::clamp(o["progress"].toDouble(), 0.0, 1.0)))
                return false;
        }
        return true;
    };
    while (!process.waitForFinished(100)) {
        if (process.state() == QProcess::NotRunning)
            break;
        if (!read() || (progress && !progress(-1))) {
            process.kill();
            process.waitForFinished(3000);
            return fail(QString());
        }
    }
    read();
    if (made.isEmpty() || !QFile::rename(made, drums))
        return fail(!error.isEmpty() ? error
                                     : QStringLiteral("The drums didn't come out: %1").arg(QString::fromUtf8(process.readAllStandardError()).right(800)));
    return drums;
}

bool analyseDrumsAlone()
{
    return QSettings().value(QStringLiteral("analysis/drumStem"), false).toBool();
}

std::shared_ptr<const ProjectSnapshot> analysisSnapshot(std::shared_ptr<const ProjectSnapshot> snap, TimeUs from, TimeUs to,
                                                        const std::set<int>& only, const std::function<bool(double)>& progress,
                                                        QStringList* skipped)
{
    if (!analyseDrumsAlone())
        return snap;
    std::vector<std::pair<size_t, size_t>> events; // (track index, clip index)
    for (size_t ti = 0; ti < snap->timeline.tracks.size(); ++ti) {
        const Track& t = snap->timeline.tracks[ti];
        if (t.type != TrackType::Audio || t.muted)
            continue;
        for (size_t ci = 0; ci < t.clips.size(); ++ci) {
            const Clip& c = t.clips[ci];
            if (!c.muted && c.start < to && c.end() > from && (only.empty() || only.count(c.id)) && !c.isGenerated())
                events.emplace_back(ti, ci);
        }
    }
    if (events.empty())
        return snap;
    auto edited = std::make_shared<ProjectSnapshot>(*snap);
    int nextId = edited->media.empty() ? 1 : edited->media.rbegin()->first + 1;
    for (size_t i = 0; i < events.size(); ++i) {
        Clip& c = edited->timeline.tracks[events[i].first].clips[events[i].second];
        QString why;
        bool stopped = false;
        const QString path = drumStem(*snap, c, [&](double p) {
            stopped = progress && !progress(p < 0 ? p : (double(i) + p) / double(events.size()));
            return !stopped;
        }, &why);
        if (stopped)
            return nullptr;
        const MediaInfo info = path.isEmpty() ? MediaInfo() : probeMedia(path);
        if (!info.ok() || info.audio.empty()) {
            if (skipped) {
                const auto media = snap->media.find(c.mediaId);
                *skipped << QStringLiteral("%1: %2").arg(media != snap->media.end() ? media->second->displayName() : QStringLiteral("an event"),
                                                         why.isEmpty() ? QStringLiteral("the drums didn't come out") : why);
            }
            continue;
        }
        auto item = std::make_shared<MediaItem>();
        item->id = nextId++;
        item->path = path;
        item->info = info;
        edited->media[item->id] = item;
        c.mediaId = item->id;
        c.streamIndex = info.audio.front().index;
        c.sourceIn = 0;
    }
    return edited;
}

} // namespace stems
