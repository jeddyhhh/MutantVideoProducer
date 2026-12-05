// The editor test's plugin part (MutantVideoProducer --editor-test): every bundled plugin runs on a small project
// made for it, through the same path as Tools > Plugins (without its form), and what it made is checked; then the
// sandbox: what a script may and may not read, list and write, the watchdog, rollback and the refused commands.
#include "core/Vst3Host.h"
#include "core/Project.h"
#include "ui/MainWindow.h"
#include "engine/PlaybackEngine.h"
#include "ui/McpServer.h"
#include "ui/Plugins.h"
#include "ui/TimelineWidget.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QLabel>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSettings>
#include <QTabWidget>
#include <QUndoStack>

#include <algorithm>
#include <cmath>

void MainWindow::runPluginsTest(const std::function<void(bool, const QString&)>& check, const QDir& work, const QString& clip)
{
    auto call = [this](const QString& tool, const QJsonObject& args = {}) {
        const QJsonObject response = m_mcp->handle({{QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                                                     {QStringLiteral("id"), 1},
                                                     {QStringLiteral("method"), QStringLiteral("tools/call")},
                                                     {QStringLiteral("params"), QJsonObject{{QStringLiteral("name"), tool}, {QStringLiteral("arguments"), args}}}});
        const QJsonObject result = response[QStringLiteral("result")].toObject();
        QString text;
        for (const QJsonValue c : result[QStringLiteral("content")].toArray())
            text += c[QStringLiteral("text")].toString();
        QJsonObject out = QJsonDocument::fromJson(text.toUtf8()).object();
        if (result[QStringLiteral("isError")].toBool())
            out[QStringLiteral("error")] = text;
        return out;
    };
    auto write = [&](const QString& name, const QByteArray& text) {
        const QString path = work.filePath(name);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.write(text);
        return path;
    };
    const QString media = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("examples/media"));
    const QString music = media + QStringLiteral("/music.m4a"), sample = media + QStringLiteral("/sample.mp4"); // 40 s and 12 s
    auto tracks = [&] { return call(QStringLiteral("get_project"))[QStringLiteral("tracks")].toArray(); };
    auto track = [&](const QString& name) {
        for (const QJsonValue t : tracks())
            if (t[QStringLiteral("name")].toString() == name)
                return t.toObject();
        return QJsonObject();
    };
    auto events = [&](const QString& name) { return track(name)[QStringLiteral("events")].toArray(); };
    // A fresh project: the test clip (4 s) at 0, the 12 s sample at 10 (a gap between), the 40 s song from 0.
    int clipEvent = -1, musicTrack = -1;
    auto fresh = [&] {
        call(QStringLiteral("new_project"), {{QStringLiteral("discard"), true}});
        const QJsonArray ids =
            call(QStringLiteral("import_media"), {{QStringLiteral("paths"), QJsonArray{clip, sample, music}}})[QStringLiteral("media_ids")].toArray();
        clipEvent = call(QStringLiteral("add_media_to_timeline"), {{QStringLiteral("media_id"), ids.at(0)}, {QStringLiteral("at"), 0}})
                        [QStringLiteral("event_ids")].toArray().at(0).toInt(-1);
        call(QStringLiteral("add_media_to_timeline"), {{QStringLiteral("media_id"), ids.at(1)}, {QStringLiteral("at"), 10}});
        const int own = call(QStringLiteral("add_track"), {{QStringLiteral("type"), QStringLiteral("audio")}})[QStringLiteral("index")].toInt();
        const QJsonArray song = call(QStringLiteral("add_media_to_timeline"),
                                     {{QStringLiteral("media_id"), ids.at(2)}, {QStringLiteral("at"), 0}, {QStringLiteral("track"), own}})[QStringLiteral("event_ids")].toArray();
        musicTrack = -1;
        for (const QJsonValue t : tracks())
            for (const QJsonValue e : t[QStringLiteral("events")].toArray())
                if (song.contains(e[QStringLiteral("event_id")]))
                    musicTrack = t[QStringLiteral("index")].toInt();
        m_project->undoStack()->clear();
    };
    auto run = [&](const QString& id, const QJsonObject& args, const plugins::Access& access, QString* log = nullptr) {
        QStringList lines;
        const QString error = runPluginForTests(id, 0, args, access, &lines);
        if (log)
            *log = lines.join(QStringLiteral(" | "));
        return error;
    };
    auto ok = [](const QString& error) { return error.isEmpty() ? QStringLiteral("ok") : error; };

    QStringList problems;
    const auto bundled = plugins::load(&problems);
    check(problems.isEmpty() && bundled.size() >= 19,
          QStringLiteral("the bundled plugins load (%1, problems: %2)").arg(bundled.size()).arg(problems.join(QStringLiteral("; "))));

    {   // Lyric Video, onto the beat of the song.
        fresh();
        const QString lrc = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("plugins/Lyric Video/example.lrc"));
        const QString error = run(QStringLiteral("lyric-video"),
                                  {{QStringLiteral("lrc"), lrc}, {QStringLiteral("style"), QStringLiteral("kinetic_text")}, {QStringLiteral("font"), QString()},
                                   {QStringLiteral("snap"), true}, {QStringLiteral("offset"), 0}},
                                  {{lrc}, {}, {}});
        const int markers = call(QStringLiteral("get_project"))[QStringLiteral("markers")].toArray().size();
        check(error.isEmpty() && events(QStringLiteral("Lyrics")).size() == 9 && markers == 0,
              QStringLiteral("Lyric Video on the beat: 9 lines (%1, %2), and the beat markers taken away again (%3 left)")
                  .arg(events(QStringLiteral("Lyrics")).size()).arg(ok(error)).arg(markers));
    }
    {   // Chapters from a List.
        fresh();
        const QString list = write(QStringLiteral("plugins/chapters.txt"), "0:00 Intro\nThe middle - 0:15\n[0:30] The end\nno time on this line\n");
        QString log;
        const QString error = run(QStringLiteral("chapters-from-list"), {{QStringLiteral("list"), list}, {QStringLiteral("replace"), false}}, {{list}, {}, {}}, &log);
        const QJsonArray markers = call(QStringLiteral("get_project"))[QStringLiteral("markers")].toArray();
        check(error.isEmpty() && markers.size() == 3 && markers.at(1)[QStringLiteral("name")].toString() == QLatin1String("The middle")
                  && markers.at(1)[QStringLiteral("time")].toDouble() == 15,
              QStringLiteral("Chapters from a List: 3 named markers from 4 lines (%1, %2: %3)").arg(markers.size()).arg(ok(error), log));
    }
    {   // Music Video in One Click.
        fresh();
        const int before = int(tracks().size());
        QString log;
        const QString error = run(QStringLiteral("music-video"),
                                  {{QStringLiteral("style"), QStringLiteral("riot")}, {QStringLiteral("every"), QStringLiteral("2")}, {QStringLiteral("from"), 0},
                                   {QStringLiteral("to"), 0}, {QStringLiteral("intensity"), 0.6}, {QStringLiteral("seed"), 3}},
                                  {}, &log);
        const QJsonArray top = tracks().at(0)[QStringLiteral("events")].toArray();
        const int markers = call(QStringLiteral("get_project"))[QStringLiteral("markers")].toArray().size();
        check(error.isEmpty() && int(tracks().size()) == before + 1 && top.size() >= 8 && markers == 0,
              QStringLiteral("Music Video in One Click: a montage track of %1 cuts, no markers left (%2) (%3: %4)")
                  .arg(top.size()).arg(markers).arg(ok(error), log));
        const int steps = m_project->undoStack()->index();
        m_project->undoStack()->undo();
        check(steps == 1 && int(tracks().size()) == before, QStringLiteral("one Ctrl+Z takes the whole music video away (%1 step)").arg(steps));
    }
    {   // Fill the Gaps, on the top video track (the clip at 0-4 and the sample at 10-22, the edit to 40).
        fresh();
        QString log;
        const QString error = run(QStringLiteral("fill-gaps"),
                                  {{QStringLiteral("track"), 1}, {QStringLiteral("shortest"), 0.5}, {QStringLiteral("longest"), 4},
                                   {QStringLiteral("sound"), false}, {QStringLiteral("seed"), 2}},
                                  {}, &log);
        QJsonObject video;
        for (const QJsonValue t : tracks())
            if (t[QStringLiteral("type")].toString() == QLatin1String("video")) {
                video = t.toObject();
                break;
            }
        double at = 0, longestGap = 0;
        std::vector<std::pair<double, double>> spans;
        for (const QJsonValue e : video[QStringLiteral("events")].toArray())
            spans.emplace_back(e[QStringLiteral("start")].toDouble(), e[QStringLiteral("end")].toDouble());
        std::sort(spans.begin(), spans.end());
        bool overlap = false;
        for (const auto& [s, e] : spans) {
            longestGap = std::max(longestGap, s - at);
            overlap |= s < at - 0.01;
            at = std::max(at, e);
        }
        const double end = call(QStringLiteral("get_project"))[QStringLiteral("duration")].toDouble();
        longestGap = std::max(longestGap, end - at);
        check(error.isEmpty() && longestGap < 0.05 && !overlap && spans.size() > 3,
              QStringLiteral("Fill the Gaps: the track is covered to the end (longest gap %1 s, %2 events, overlap %3) (%4: %5)")
                  .arg(longestGap, 0, 'f', 2).arg(spans.size()).arg(overlap ? "yes" : "no").arg(ok(error), log));
    }
    {   // Countdown and Timer.
        fresh();
        const QString error = run(QStringLiteral("countdown-timer"),
                                  {{QStringLiteral("mode"), QStringLiteral("countdown")}, {QStringLiteral("at"), 1}, {QStringLiteral("seconds"), 5},
                                   {QStringLiteral("last"), QStringLiteral("GO!")}, {QStringLiteral("style"), QStringLiteral("title")},
                                   {QStringLiteral("color"), QStringLiteral("#ffcc00")}},
                                  {});
        const QJsonArray count = events(QStringLiteral("Countdown"));
        const QString timer = run(QStringLiteral("countdown-timer"),
                                  {{QStringLiteral("mode"), QStringLiteral("timer")}, {QStringLiteral("at"), 0}, {QStringLiteral("seconds"), 65},
                                   {QStringLiteral("last"), QString()}, {QStringLiteral("style"), QStringLiteral("subtitle")},
                                   {QStringLiteral("color"), QStringLiteral("#ffffff")}},
                                  {});
        const QJsonArray clock = events(QStringLiteral("Timer"));
        check(error.isEmpty() && count.size() == 6 && count.at(0)[QStringLiteral("text")].toString() == QLatin1String("5") && timer.isEmpty()
                  && clock.size() == 65 && clock.at(64)[QStringLiteral("text")].toString() == QLatin1String("01:04"),
              QStringLiteral("Countdown and Timer: 5 to 1 and GO! (%1 titles, %2), a clock to 01:04 (%3 titles, %4)")
                  .arg(count.size()).arg(ok(error)).arg(clock.size()).arg(ok(timer)));
    }
    {   // Podcast Clean-up: the clip's sound is the voice, the song the music.
        fresh();
        QString log;
        const QString error = run(QStringLiteral("podcast-cleanup"),
                                  {{QStringLiteral("music"), musicTrack + 1}, {QStringLiteral("duck"), -12}, {QStringLiteral("silences"), false},
                                   {QStringLiteral("pause"), 1.0}, {QStringLiteral("target"), QStringLiteral("-16")}},
                                  {}, &log);
        int gains = 0;
        for (const QJsonValue t : tracks())
            if (t[QStringLiteral("type")].toString() == QLatin1String("audio") && t[QStringLiteral("index")].toInt() != musicTrack)
                for (const QJsonValue e : t[QStringLiteral("events")].toArray())
                    gains += e[QStringLiteral("effects")].toArray().size();
        check(error.isEmpty() && gains >= 1 && log.contains(QStringLiteral("master gain")),
              QStringLiteral("Podcast Clean-up: voices normalised (%1 gain effects), loudness set (%2: %3)").arg(gains).arg(ok(error), log));
    }
    {   // Social Cut-downs: queued (not started), and the edit left as it was.
        fresh();
        const QJsonObject before = call(QStringLiteral("get_project"));
        const QString out = work.filePath(QStringLiteral("plugins/vertical.mp4"));
        const QString error = run(QStringLiteral("social-cutdowns"),
                                  {{QStringLiteral("start"), 0}, {QStringLiteral("seconds"), QStringLiteral("15")}, {QStringLiteral("output"), out},
                                   {QStringLiteral("template"), QStringLiteral("MP4 H.264")}, {QStringLiteral("now"), false}},
                                  {{}, {}, {out}});
        const QJsonObject after = call(QStringLiteral("get_project"));
        bool queued = false;
        for (const QJsonValue j : call(QStringLiteral("render_queue"), {{QStringLiteral("action"), QStringLiteral("status")}})[QStringLiteral("jobs")].toArray())
            queued |= QFileInfo(j[QStringLiteral("path")].toString()) == QFileInfo(out);
        check(error.isEmpty() && queued && after[QStringLiteral("width")] == before[QStringLiteral("width")]
                  && after[QStringLiteral("height")] == before[QStringLiteral("height")] && after[QStringLiteral("tracks")] == before[QStringLiteral("tracks")],
              QStringLiteral("Social Cut-downs: the vertical render is queued (%1) and the edit is as it was, frame %2x%3 (%4)")
                  .arg(queued ? "yes" : "no").arg(after[QStringLiteral("width")].toInt()).arg(after[QStringLiteral("height")].toInt()).arg(ok(error)));
    }
    {   // Brand Kit: the sample as the intro, the clip as the outro, a made-up logo.
        fresh();
        QImage logo(200, 100, QImage::Format_ARGB32);
        logo.fill(QColor(255, 40, 120, 200));
        const QString logoPath = work.filePath(QStringLiteral("plugins/logo.png"));
        logo.save(logoPath);
        const double before = call(QStringLiteral("get_project"))[QStringLiteral("duration")].toDouble();
        const QString error = run(QStringLiteral("brand-kit"),
                                  {{QStringLiteral("logo"), logoPath}, {QStringLiteral("corner"), QStringLiteral("top-right")}, {QStringLiteral("size"), 12},
                                   {QStringLiteral("opacity"), 0.85}, {QStringLiteral("intro"), sample}, {QStringLiteral("outro"), clip}},
                                  {{logoPath, sample, clip}, {}, {}});
        const QJsonObject p = call(QStringLiteral("get_project"));
        const QJsonArray logoEvents = events(QStringLiteral("Logo"));
        const bool transformed = !logoEvents.isEmpty()
                                 && logoEvents.at(0)[QStringLiteral("effects")].toArray().at(0)[QStringLiteral("type")].toString() == QLatin1String("transform");
        check(error.isEmpty() && std::abs(p[QStringLiteral("duration")].toDouble() - (before + 12 + 4)) < 0.1 && logoEvents.size() == 1 && transformed
                  && std::abs(logoEvents.at(0)[QStringLiteral("start")].toDouble() - 12) < 0.05,
              QStringLiteral("Brand Kit: intro and outro make the edit %1 s (from %2), the logo on its own track from the intro's end with a "
                             "Transform (%3) (%4)")
                  .arg(p[QStringLiteral("duration")].toDouble(), 0, 'f', 2).arg(before, 0, 'f', 2).arg(transformed ? "yes" : "no").arg(ok(error)));
    }
    {   // Scoreboard from CSV.
        fresh();
        const QString csv = write(QStringLiteral("plugins/scores.csv"), "time,home,away,note\n0,0,0\n0:02,1,0,\"Goal, a header\"\n5,1,1\n");
        const QString error = run(QStringLiteral("scoreboard-csv"),
                                  {{QStringLiteral("csv"), csv}, {QStringLiteral("home"), QStringLiteral("CITY")}, {QStringLiteral("away"), QStringLiteral("ROVERS")},
                                   {QStringLiteral("position"), QStringLiteral("top")}, {QStringLiteral("color"), QStringLiteral("#ffffff")}},
                                  {{csv}, {}, {}});
        const QJsonArray scores = events(QStringLiteral("Scoreboard"));
        check(error.isEmpty() && scores.size() == 3 && scores.at(1)[QStringLiteral("text")].toString().contains(QStringLiteral("Goal, a header")),
              QStringLiteral("Scoreboard from CSV: 3 scores from a CSV with a header and a quoted comma (%1, %2)").arg(scores.size()).arg(ok(error)));
    }
    {   // Edit List from CSV: the clip copied next to the CSV, named without a folder.
        fresh();
        QFile::remove(work.filePath(QStringLiteral("plugins/shot.mp4")));
        QFile::copy(clip, work.filePath(QStringLiteral("plugins/shot.mp4")));
        const QString csv = write(QStringLiteral("plugins/edit.csv"), "file,in,out,name\nshot.mp4,0.5,2,First\nshot.mp4,0:01,3.5\n");
        const double before = call(QStringLiteral("get_project"))[QStringLiteral("duration")].toDouble();
        const QString error = run(QStringLiteral("edit-list-csv"), {{QStringLiteral("csv"), csv}, {QStringLiteral("gap"), 0}}, {{csv}, {}, {}});
        QStringList placed;
        for (const QJsonValue t : tracks())
            if (t[QStringLiteral("type")].toString() == QLatin1String("video"))
                for (const QJsonValue e : t[QStringLiteral("events")].toArray())
                    if (e[QStringLiteral("start")].toDouble() >= before - 0.01)
                        placed << QStringLiteral("%1@%2+%3").arg(e[QStringLiteral("name")].toString()).arg(e[QStringLiteral("start")].toDouble() - before, 0, 'f', 1)
                                      .arg(e[QStringLiteral("length")].toDouble(), 0, 'f', 1);
        placed.sort();
        check(error.isEmpty() && placed.size() == 2 && placed.contains(QStringLiteral("First@0.0+1.5")),
              QStringLiteral("Edit List from CSV: two shots after the edit, trimmed and named (%1) (%2)").arg(placed.join(QStringLiteral(", ")), ok(error)));
    }
    {   // Setlist from CSV (through live_setlist).
        fresh();
        const QString csv = write(QStringLiteral("plugins/setlist.csv"), "song,bpm,scene,notes\nOpener,128,1,Big start\nBallad,0,0\n");
        const QString error = run(QStringLiteral("setlist-csv"), {{QStringLiteral("csv"), csv}, {QStringLiteral("lock"), true}}, {{csv}, {}, {}});
        const QJsonArray songs = call(QStringLiteral("live_setlist"))[QStringLiteral("songs")].toArray();
        const QJsonObject bad = call(QStringLiteral("live_setlist"), {{QStringLiteral("songs"), QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("x")},
                                                                                                                   {QStringLiteral("scene"), 9}}}}});
        check(error.isEmpty() && songs.size() == 2 && songs.at(0)[QStringLiteral("bpm")].toDouble() == 128 && songs.at(0)[QStringLiteral("scene")].toInt() == 1
                  && bad.contains(QStringLiteral("error")) && call(QStringLiteral("live_setlist"))[QStringLiteral("songs")].toArray().size() == 2,
              QStringLiteral("Setlist from CSV: 2 songs, the first at 128 BPM with scene 1 (%1, %2); live_setlist refuses scene 9 and keeps the list")
                  .arg(songs.size()).arg(ok(error)));
    }
    {   // Genre Pads: every style's chains are real effects.
        fresh();
        QStringList failed;
        for (const QString& genre : {QStringLiteral("ambient"), QStringLiteral("techno"), QStringLiteral("punk"), QStringLiteral("retro"), QStringLiteral("psychedelic")}) {
            const QString error = run(QStringLiteral("genre-pads"),
                                      {{QStringLiteral("genre"), genre}, {QStringLiteral("first"), QStringLiteral("9")}, {QStringLiteral("momentary"), false}}, {});
            if (!error.isEmpty())
                failed << genre + QStringLiteral(": ") + error;
        }
        QStringList names;
        for (const QJsonValue pad : call(QStringLiteral("live_status"))[QStringLiteral("pads")].toArray())
            names << pad[QStringLiteral("name")].toString();
        check(failed.isEmpty() && names.contains(QStringLiteral("Kaleido")) && names.contains(QStringLiteral("Thermal")),
              QStringLiteral("Genre Pads: all five styles fill pads 9-16 (%1)").arg(failed.isEmpty() ? names.join(QStringLiteral(", ")) : failed.join(QStringLiteral("; "))));
    }
    {   // Photo Slideshow: three pictures in a folder (and a text file, left out).
        fresh();
        QDir().mkpath(work.filePath(QStringLiteral("plugins/photos")));
        for (int i = 0; i < 3; ++i) {
            QImage picture(320, 180, QImage::Format_RGB32);
            picture.fill(QColor::fromHsv(i * 100, 200, 220));
            picture.save(work.filePath(QStringLiteral("plugins/photos/p%1.png").arg(i)));
        }
        write(QStringLiteral("plugins/photos/notes.txt"), "not a picture");
        const QString folder = work.filePath(QStringLiteral("plugins/photos"));
        const QString error = run(QStringLiteral("photo-slideshow"),
                                  {{QStringLiteral("folder"), folder}, {QStringLiteral("seconds"), 3}, {QStringLiteral("fade"), 1}, {QStringLiteral("zoom"), true},
                                   {QStringLiteral("music"), QString()}},
                                  {{}, {folder}, {}});
        const int a = events(QStringLiteral("Slideshow A")).size(), b = events(QStringLiteral("Slideshow B")).size();
        const bool fades = a == 1 && events(QStringLiteral("Slideshow A")).at(0)[QStringLiteral("fade_in")].toDouble() == 1;
        check(error.isEmpty() && a + b == 3 && fades, QStringLiteral("Photo Slideshow: 3 pictures over two tracks, crossfading (%1 + %2, %3)").arg(a).arg(b).arg(ok(error)));
    }
    {   // Shot List Export.
        fresh();
        const QString out = work.filePath(QStringLiteral("plugins/shots.csv"));
        QFile::remove(out);
        const QString error = run(QStringLiteral("shot-list"),
                                  {{QStringLiteral("output"), out}, {QStringLiteral("kind"), QStringLiteral("all")}, {QStringLiteral("timecode"), true}},
                                  {{}, {}, {out}});
        QFile f(out);
        f.open(QIODevice::ReadOnly);
        const QStringList lines = QString::fromUtf8(f.readAll()).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts);
        int count = 0;
        for (const QJsonValue t : tracks())
            count += t[QStringLiteral("events")].toArray().size();
        check(error.isEmpty() && lines.size() == count + 1 && lines.value(0).startsWith(QStringLiteral("track,kind,start")),
              QStringLiteral("Shot List Export: a header and a row for each of the %1 events (%2 lines, %3)").arg(count).arg(lines.size()).arg(ok(error)));
    }
    {   // Stream Highlights: the chat busiest near 3 s and 9 s of the 12 s sample.
        fresh();
        QByteArray chat = "[0:00:01] a: hi\n";
        for (int i = 0; i < 12; ++i)
            chat += "[0:00:03] fan: wow\n";
        for (int i = 0; i < 8; ++i)
            chat += "0:00:09 fan: again\n";
        const QString log = write(QStringLiteral("plugins/chat.txt"), chat);
        const double before = call(QStringLiteral("get_project"))[QStringLiteral("duration")].toDouble();
        const QString error = run(QStringLiteral("stream-highlights"),
                                  {{QStringLiteral("recording"), sample}, {QStringLiteral("chat"), log}, {QStringLiteral("count"), 2},
                                   {QStringLiteral("seconds"), 3}, {QStringLiteral("lead"), 1}, {QStringLiteral("offset"), 0}},
                                  {{sample, log}, {}, {}});
        QStringList cuts;
        for (const QJsonValue t : tracks())
            if (t[QStringLiteral("type")].toString() == QLatin1String("video"))
                for (const QJsonValue e : t[QStringLiteral("events")].toArray())
                    if (e[QStringLiteral("name")].toString().startsWith(QStringLiteral("Highlight")) && e[QStringLiteral("start")].toDouble() >= before - 0.01)
                        cuts << QString::number(e[QStringLiteral("source_in")].toDouble(), 'f', 1);
        cuts.sort();
        check(error.isEmpty() && cuts.size() == 2, QStringLiteral("Stream Highlights: 2 clips from the busiest chat (from %1 s) (%2)").arg(cuts.join(QStringLiteral(", ")), ok(error)));
    }
    {   // The plugins with a tab of their own (Overview, Cut Doctor, Show, Launch), after Deliver.
        fresh();
        // Every plugin off (as on a new install): no commands in the menu, no tabs.
        for (const plugins::Plugin& p : bundled)
            plugins::setEnabled(p.id, false);
        refreshPluginTabs();
        QMenu menu;
        fillPluginsMenu(&menu);
        int commandsShown = 0;
        for (QAction* a : menu.actions())
            commandsShown += a->objectName().startsWith(QLatin1String("plugin:"));
        const int tabsWhenOff = m_modes->count() - 3;
        const QStringList tabbed{QStringLiteral("project-overview"), QStringLiteral("cut-doctor"), QStringLiteral("show-director"),
                                 QStringLiteral("launch-kit")};
        for (const QString& id : tabbed)
            plugins::setEnabled(id, true);
        refreshPluginTabs();
        fillPluginsMenu(&menu);
        int commandsOn = 0;
        for (QAction* a : menu.actions())
            commandsOn += a->objectName().startsWith(QLatin1String("plugin:"));
        QStringList tabs;
        for (int i = 3; i < m_modes->count(); ++i)
            tabs << m_modes->tabText(i);
        check(commandsShown == 0 && tabsWhenOff == 0 && commandsOn == 12 && menu.findChild<QAction*>(QStringLiteral("managePlugins"))
                  && tabs.size() == 4,
              QStringLiteral("plugins start off (%1 commands, %2 tabs); four turned on give their 12 commands (%3) and tabs (%4)")
                  .arg(commandsShown).arg(tabsWhenOff).arg(commandsOn).arg(tabs.join(QStringLiteral(", "))));
        QString log;
        QStringList lines;
        auto runCommand = [&](const QString& id, int command, const QJsonObject& args, const plugins::Access& access = {}) {
            lines.clear();
            const QString error = runPluginForTests(id, command, args, access, &lines);
            log = lines.join(QStringLiteral(" | "));
            return error;
        };
        auto videoEvents = [&] {
            QJsonArray out;
            for (const QJsonValue t : tracks())
                if (t[QStringLiteral("type")].toString() == QLatin1String("video"))
                    for (const QJsonValue e : t[QStringLiteral("events")].toArray())
                        out.append(e);
            return out;
        };

        // Cut Doctor: a flash frame and a jump cut are found; the flash goes and its gap closes; cuts move onto the beat.
        const double fps = call(QStringLiteral("get_project"))[QStringLiteral("fps")].toDouble(30);
        call(QStringLiteral("split"), {{QStringLiteral("event_ids"), QJsonArray{clipEvent}}, {QStringLiteral("time"), 2.0}});
        call(QStringLiteral("split"), {{QStringLiteral("time"), 2.0 + 1.0 / fps}});
        call(QStringLiteral("split"), {{QStringLiteral("time"), 3.13}});
        const QString checked = runCommand(QStringLiteral("cut-doctor"), 0, {});
        const QString checkLog = log;
        const QString fixed = runCommand(QStringLiteral("cut-doctor"), 2, {{QStringLiteral("flash"), 3}, {QStringLiteral("gap"), 1}});
        const QString fixLog = log;
        bool flashLeft = false;
        for (const QJsonValue e : videoEvents())
            flashLeft = flashLeft || e[QStringLiteral("length")].toDouble() < 2.5 / fps;
        const int markersBefore = int(call(QStringLiteral("get_project"))[QStringLiteral("markers")].toArray().size());
        const QString beat = runCommand(QStringLiteral("cut-doctor"), 1,
                                        {{QStringLiteral("track"), 1}, {QStringLiteral("grid"), QStringLiteral("beat")}, {QStringLiteral("window"), 30}});
        const QString beatLog = log;
        const int markersAfter = int(call(QStringLiteral("get_project"))[QStringLiteral("markers")].toArray().size());
        check(checked.isEmpty() && checkLog.contains(QStringLiteral("Cut health")) && checkLog.contains(QStringLiteral("flash frame"))
                  && fixed.isEmpty() && !flashLeft && fixLog.contains(QStringLiteral("Took out 1 flash"))
                  && (beat.isEmpty() || beat.contains(QStringLiteral("beat"))) && markersAfter == markersBefore,
              QStringLiteral("Cut Doctor: the check finds the flash frame (%1), the fix takes it out (%2), the beat pass leaves no markers "
                             "(%3 -> %4: %5)")
                  .arg(ok(checked) + QStringLiteral(": ") + checkLog.left(160), ok(fixed) + QStringLiteral(": ") + fixLog.right(140))
                  .arg(markersBefore).arg(markersAfter).arg(beat.isEmpty() ? beatLog.right(160) : beat));

        // Show Director: sixteen pads, a three-song setlist on the curve, then the next song.
        const QString built = runCommand(QStringLiteral("show-director"), 1,
                                         {{QStringLiteral("songs"), QStringLiteral("Opener @ 100; Peak @ 128; Closer @ 140")},
                                          {QStringLiteral("arc"), QStringLiteral("peak")}, {QStringLiteral("look"), QStringLiteral("ice")},
                                          {QStringLiteral("seed"), 7}});
        const QString builtLog = log;
        const QJsonObject live = call(QStringLiteral("live_status"));
        int named = 0, momentary = 0;
        for (const QJsonValue pad : live[QStringLiteral("pads")].toArray()) {
            named += !pad[QStringLiteral("name")].toString().isEmpty() && !pad[QStringLiteral("effects")].toArray().isEmpty();
            momentary += pad[QStringLiteral("momentary")].toBool();
        }
        const QJsonArray setlist = call(QStringLiteral("live_setlist"), {})[QStringLiteral("songs")].toArray();
        const QString ran = runCommand(QStringLiteral("show-director"), 2, {{QStringLiteral("go"), QStringLiteral("peak")}});
        const int current = call(QStringLiteral("live_status"))[QStringLiteral("current_song")].toInt();
        check(built.isEmpty() && named == 16 && momentary == 2 && setlist.size() == 3
                  && setlist.at(1)[QStringLiteral("notes")].toString().startsWith(QStringLiteral("Energy 8")) && ran.isEmpty() && current == 2,
              QStringLiteral("Show Director: 16 pads (%1, %2 momentary), 3 songs peaking in the middle (%3), the peak song cued (%4) (%5: %6)")
                  .arg(named).arg(momentary).arg(setlist.size() > 1 ? setlist.at(1)[QStringLiteral("notes")].toString() : QString())
                  .arg(current).arg(ok(built + ran), builtLog.right(200)));

        // Launch Kit: the description from the captions' words, a thumbnail from the frames, the release set up, and the pre-flight.
        const QString srt = write(QStringLiteral("plugins/launch.srt"),
                                  "1\n00:00:00,500 --> 00:00:02,000\nTide pools are full of life.\n\n"
                                  "2\n00:00:02,500 --> 00:00:04,000\nEvery tide pool hides crabs and anemones.\n\n"
                                  "3\n00:00:04,500 --> 00:00:06,000\nThe tide pools empty twice a day.\n");
        call(QStringLiteral("captions"), {{QStringLiteral("action"), QStringLiteral("import")}, {QStringLiteral("path"), srt}});
        const QString described = runCommand(QStringLiteral("launch-kit"), 1,
                                             {{QStringLiteral("title"), QString()}, {QStringLiteral("hashtags"), 2}, {QStringLiteral("credit"), true}});
        const QString describeLog = log;
        const QString thumb = runCommand(QStringLiteral("launch-kit"), 2, {{QStringLiteral("frames"), 8}, {QStringLiteral("faces"), true}});
        const QString thumbLog = log;
        const QString release = runCommand(QStringLiteral("launch-kit"), 3,
                                           {{QStringLiteral("platform"), QStringLiteral("podcast")}, {QStringLiteral("loudness"), true},
                                            {QStringLiteral("render"), false}});
        const QString releaseLog = log;
        const QString preflight = runCommand(QStringLiteral("launch-kit"), 0, {});
        const QJsonObject pack = call(QStringLiteral("deliver"), {{QStringLiteral("action"), QStringLiteral("check")}});
        check(described.isEmpty() && pack[QStringLiteral("tags")].toString().contains(QStringLiteral("tide pools"))
                  && pack[QStringLiteral("description")].toString().contains(QStringLiteral("#TidePools"))
                  && thumb.isEmpty() && pack.contains(QStringLiteral("thumbnail_time")) && thumbLog.contains(QStringLiteral("/100"))
                  && release.isEmpty() && releaseLog.contains(QStringLiteral("Outputs:"))
                  && preflight.isEmpty() && log.contains(QStringLiteral("Ready: ")),
              QStringLiteral("Launch Kit: tags and hashtags from the captions (%1; %2), a thumbnail (%3), the release (%4), the pre-flight (%5)")
                  .arg(ok(described), pack[QStringLiteral("tags")].toString().left(80), ok(thumb) + QStringLiteral(": ") + thumbLog.right(120),
                       ok(release) + QStringLiteral(": ") + releaseLog.left(200), ok(preflight) + QStringLiteral(": ") + log.right(60)));

        // A command that only reports leaves nothing in Edit > Undo; its tab runs it when the tab is shown.
        const int steps = m_project->undoStack()->count();
        const QString summary = runCommand(QStringLiteral("project-overview"), 0, {});
        const int after = m_project->undoStack()->count();
        QPlainTextEdit* shown = findChild<QPlainTextEdit*>(QStringLiteral("pluginOutput:cut-doctor"));
        QWidget* page = findChild<QWidget*>(QStringLiteral("pluginTab:cut-doctor"));
        if (page)
            m_modes->setCurrentWidget(page);
        QElapsedTimer wait;
        wait.start();
        while (shown && !shown->toPlainText().contains(QStringLiteral("Cut health")) && wait.elapsed() < 10000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        m_modes->setCurrentIndex(0);
        for (const QString& id : tabbed)
            plugins::setEnabled(id, false);
        refreshPluginTabs();
        check(summary.isEmpty() && steps == after && log.contains(QStringLiteral("Tracks")) && shown && shown->toPlainText().contains(QStringLiteral("Cut health")),
              QStringLiteral("a summary leaves no undo step (%1 -> %2); Cut Doctor's tab checks the cut when shown (%3; %4)")
                  .arg(steps).arg(after).arg(shown ? shown->toPlainText().left(60) : QStringLiteral("no tab"), ok(summary)));
    }

    {   // A canvas tab: Jam Box's script starts and draws (the Live FX untouched until something is patched), and a canvas
        // script that never comes back is stopped.
        fresh();
        auto waitFor = [](int ms) {
            QElapsedTimer w;
            w.start();
            while (w.elapsed() < ms)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        };
        const int fxBefore = int(call(QStringLiteral("live_status"))[QStringLiteral("live_fx")].toArray().size());
        plugins::setEnabled(QStringLiteral("jam-box"), true);
        const QString loopFolder = QDir(plugins::userFolder()).filePath(QStringLiteral("canvas-loop"));
        QDir(loopFolder).removeRecursively();
        QDir().mkpath(loopFolder);
        for (const auto& [name, text] : {std::pair{"plugin.json", R"({"id": "canvas-loop", "name": "Loop", "tab": "Loop", "canvas": "loop.js", "commands": []})"},
                                         std::pair{"loop.js", "function draw() { for (;;) {} }"}}) {
            QFile f(QDir(loopFolder).filePath(QString::fromLatin1(name)));
            f.open(QIODevice::WriteOnly | QIODevice::Truncate);
            f.write(text);
        }
        for (const plugins::Plugin& p : plugins::load())
            if (p.id == QLatin1String("canvas-loop")) // (trusted already: no question in a test)
                QSettings().setValue(QStringLiteral("plugins/trusted/canvas-loop"), plugins::fingerprint(p));
        plugins::setEnabled(QStringLiteral("canvas-loop"), true);
        refreshPluginTabs();
        QWidget* jam = findChild<QWidget*>(QStringLiteral("pluginTab:jam-box"));
        if (jam)
            m_modes->setCurrentWidget(jam);
        waitFor(1500);
        const QString jamError = jam ? jam->property("canvasError").toString() : QStringLiteral("no Jam Box tab");
        const double jamMs = jam ? jam->property("frameMs").toDouble() : 0;
        const int fxAfter = int(call(QStringLiteral("live_status"))[QStringLiteral("live_fx")].toArray().size());
        // Space takes the starting patch (CAM, VHS DECK, SYNC WOBBLE, OUT) off bypass: its two effects go on the Live tab.
        if (jam) {
            QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
            QCoreApplication::sendEvent(jam, &space);
        }
        QStringList patched;
        for (const QJsonValue fx : call(QStringLiteral("live_status"))[QStringLiteral("live_fx")].toArray())
            patched << fx[QStringLiteral("type")].toString();
        if (jam) {
            QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
            QCoreApplication::sendEvent(jam, &space);
        }
        const int fxBypassed = int(call(QStringLiteral("live_status"))[QStringLiteral("live_fx")].toArray().size());
        QWidget* loop = findChild<QWidget*>(QStringLiteral("pluginTab:canvas-loop"));
        if (loop)
            m_modes->setCurrentWidget(loop);
        waitFor(3500);
        const QString loopError = loop ? loop->property("canvasError").toString() : QStringLiteral("no Loop tab");
        // A plugin's tab pops out into a window, and goes back into its place.
        const int jamIndex = jam ? m_modes->indexOf(jam) : -1;
        if (jam)
            popOutPluginTab(jam);
        waitFor(300);
        QWidget* jamWindow = findChild<QWidget*>(QStringLiteral("pluginWindow:jam-box"));
        const bool outInWindow = jamWindow && jamWindow->isVisible() && m_modes->indexOf(jam) < 0 && jam->window() == jamWindow;
        if (jam)
            putBackPluginTab(jam);
        waitFor(300);
        const bool backInPlace = jam && m_modes->indexOf(jam) == jamIndex && !findChild<QWidget*>(QStringLiteral("pluginWindow:jam-box"));
        check(outInWindow && backInPlace, QStringLiteral("a plugin's tab pops out into a window (%1) and goes back into its place (%2)")
                                              .arg(outInWindow ? "yes" : "no", backInPlace ? "yes" : "no"));
        // Beat Cutter: A finds the beat (and leaves no markers), C cuts the picture at the beat nearest the cursor.
        plugins::setEnabled(QStringLiteral("beat-cutter"), true);
        refreshPluginTabs();
        QWidget* cutter = findChild<QWidget*>(QStringLiteral("pluginTab:beat-cutter"));
        if (cutter)
            m_modes->setCurrentWidget(cutter);
        waitFor(800);
        auto key = [&](Qt::Key k, const QString& text) {
            QKeyEvent e(QEvent::KeyPress, k, Qt::NoModifier, text);
            if (cutter)
                QCoreApplication::sendEvent(cutter, &e);
        };
        const int markersBefore = int(call(QStringLiteral("get_project"))[QStringLiteral("markers")].toArray().size());
        key(Qt::Key_A, QStringLiteral("a"));
        const int markersAfter = int(call(QStringLiteral("get_project"))[QStringLiteral("markers")].toArray().size());
        auto pictureEvents = [&] {
            for (const QJsonValue t : tracks())
                if (t[QStringLiteral("type")].toString() == QLatin1String("video"))
                    return int(t[QStringLiteral("events")].toArray().size());
            return 0;
        };
        const int before = pictureEvents();
        call(QStringLiteral("transport"), {{QStringLiteral("action"), QStringLiteral("seek")}, {QStringLiteral("time"), 2.2}});
        key(Qt::Key_C, QStringLiteral("c"));
        waitFor(600);
        const int after = pictureEvents();
        if (cutter) // (a picture of it, to look at)
            cutter->grab().save(work.filePath(QStringLiteral("plugins/beat-cutter.png")));
        const QString cutterError = cutter ? cutter->property("canvasError").toString() : QStringLiteral("no Beat Cutter tab");
        const double cutterMs = cutter ? cutter->property("frameMs").toDouble() : 0;
        plugins::setEnabled(QStringLiteral("beat-cutter"), false);
        check(cutter && cutterError.isEmpty() && markersAfter == markersBefore && after == before + 1,
              QStringLiteral("Beat Cutter: the beat found with no markers left (%1 -> %2), a cut at the beat by the cursor (%3 -> %4 shots), "
                             "%5 ms a frame (%6)")
                  .arg(markersBefore).arg(markersAfter).arg(before).arg(after).arg(cutterMs, 0, 'f', 1)
                  .arg(cutterError.isEmpty() ? QStringLiteral("ok") : cutterError));
        m_modes->setCurrentIndex(0);
        plugins::setEnabled(QStringLiteral("jam-box"), false);
        plugins::setEnabled(QStringLiteral("canvas-loop"), false);
        refreshPluginTabs();
        QDir(loopFolder).removeRecursively();
        check(jam && jamError.isEmpty() && fxAfter == fxBefore && patched.join(QLatin1Char(',')).endsWith(QStringLiteral("vhs,signal_jitter"))
                  && fxBypassed == fxBefore && loop && loopError.contains(QStringLiteral("ran over")),
              QStringLiteral("canvas tabs: Jam Box runs and draws (%1, %7 ms a frame; Live FX %2 -> %3), Space runs its patch (%4) and bypasses it again "
                             "(%5 left); a script stuck in draw() is stopped (%6)")
                  .arg(jamError.isEmpty() ? QStringLiteral("ok") : jamError).arg(fxBefore).arg(fxAfter).arg(patched.join(QStringLiteral(", ")))
                  .arg(fxBypassed).arg(loopError).arg(jamMs, 0, 'f', 1));
    }

    {   // The tempo map: set through the command (as a plugin or AI Control would), the grid snaps to its beats, the lane shows it.
        fresh();
        {   // Enable Tempo Map is the switch: a new project has none; on makes one (120 BPM from 0) and shows its lane.
            auto* toggle = findChild<QAction*>(QStringLiteral("tempoEnabled"));
            auto* lane = findChild<QWidget*>(QStringLiteral("tempoLane"));
            const bool none = toggle && !toggle->isChecked() && m_project->timeline().tempo.empty() && lane && !lane->isVisibleTo(this);
            if (toggle)
                toggle->trigger();
            const TempoMap made = m_project->timeline().tempo;
            const bool shown = lane && lane->isVisibleTo(this) && toggle->isChecked();
            // The beat lamp next to it flashes on the beats while the timeline plays (the 1 of the bar its own colour), not stopped.
            auto* dot = findChild<QLabel*>(QStringLiteral("tempoBeat"));
            const QString idle = dot ? dot->styleSheet() : QString();
            QStringList flashes;
            QString seen = idle;
            const QMetaObject::Connection watch = connect(m_engine, &PlaybackEngine::positionChanged, this, [&](TimeUs) {
                if (dot && dot->styleSheet() != seen && (seen = dot->styleSheet()) != idle)
                    flashes << seen;
            });
            seekTo(0);
            togglePlay();
            QElapsedTimer played;
            played.start();
            while (played.elapsed() < 2300) // (past bar 2, at 2 s)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            stopPlayback(false);
            const int lit = int(flashes.size());
            QStringList kinds = flashes;
            kinds.removeDuplicates();
            const bool twoColours = kinds.size() == 2;
            played.restart();
            while (played.elapsed() < 300)
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            const bool quiet = dot && dot->styleSheet() == idle && flashes.size() == lit;
            disconnect(watch);
            // Tempo Map > A Bar Starts at the Cursor: bar 1 moves onto the beat nearest the cursor (1.5 s), undoable.
            m_timeline->setCursorTime(TimeUs(1.52 * kUsPerSecond));
            if (auto* barHere = findChild<QAction*>(QStringLiteral("barStartsAtCursor")))
                barHere->trigger();
            const TimeUs barAt = m_project->timeline().tempo.points.front().time;
            // Again further on (5.02 s): a second downbeat of its own, bar 1 left where it is.
            m_timeline->setCursorTime(TimeUs(5.02 * kUsPerSecond));
            if (auto* barHere = findChild<QAction*>(QStringLiteral("barStartsAtCursor")))
                barHere->trigger();
            const TempoMap twice = m_project->timeline().tempo;
            m_project->undoStack()->undo();
            m_project->undoStack()->undo();
            check(barAt == TimeUs(1.5 * kUsPerSecond) && twice.points.size() == 2 && twice.points[0].time == barAt && twice.points[1].bar
                      && twice.points[1].time == 5 * kUsPerSecond && m_project->timeline().tempo.points.size() == 1
                      && m_project->timeline().tempo.points.front().time == 0,
                  QStringLiteral("A Bar Starts at the Cursor puts bar 1 on the nearest beat (%1 s); further on it adds a downbeat of its own; undo takes both back")
                      .arg(double(barAt) / kUsPerSecond));
            check(dot && lit >= 4 && lit <= 6 && twoColours && quiet,
                  QStringLiteral("the beat lamp by Enable Tempo Map flashes on the beats while playing (%1 in 2.3 s at 120 BPM), the 1 in its own colour, "
                                 "and stays dark stopped").arg(lit));
            if (toggle)
                toggle->trigger();
            const bool hidden = lane && !lane->isVisibleTo(this) && m_project->timeline().tempo.points == made.points;
            m_project->undoStack()->undo();
            m_project->undoStack()->undo();
            check(none && made.points.size() == 1 && made.points.front().time == 0 && made.points.front().bpm == 120 && shown && hidden
                      && m_project->timeline().tempo.empty(),
                  QStringLiteral("Enable Tempo Map: a new project has none; on makes one at 120 BPM and shows its lane, off hides it and "
                                 "keeps the map, undo takes it away"));
        }
        const QJsonObject set = call(QStringLiteral("tempo_map"), {{QStringLiteral("action"), QStringLiteral("set")},
                                                                  {QStringLiteral("points"), QJsonArray{QJsonObject{{QStringLiteral("time"), 1.0}, {QStringLiteral("bpm"), 120}, {QStringLiteral("ramp"), true}},
                                                                                                        QJsonObject{{QStringLiteral("time"), 3.0}, {QStringLiteral("bpm"), 240}}}},
                                                                  {QStringLiteral("beats_per_bar"), 3}, {QStringLiteral("at"), 3.0}});
        m_timeline->setGrid(TimelineWidget::Grid::Beats);
        m_timeline->setSnapping(true);
        // (beat 6 is at 3 s: 2 s ramping from 120 to 240 is 6 beats; a time just off it snaps onto it)
        const TimeUs snappedTo = m_timeline->snapped(3 * kUsPerSecond + kUsPerSecond / 100, Qt::NoModifier);
        {   // Enable Tempo Map off: the map is kept, the grid ignores it (the plain beat grid), the lane hides; on again, undone.
            auto* toggle = findChild<QAction*>(QStringLiteral("tempoEnabled"));
            const bool shown = toggle && toggle->isEnabled() && toggle->isChecked();
            const bool fresh = !m_project->timeline().tempo.off;
            const TimeUs beat1 = m_project->timeline().tempo.timeAtBeat(1); // (1.449 s, in the ramp: off any steady grid)
            const TimeUs onSnap = m_timeline->snapped(beat1 + kUsPerSecond / 200, Qt::NoModifier);
            if (toggle)
                toggle->trigger();
            const TimeUs offSnap = m_timeline->snapped(beat1 + kUsPerSecond / 200, Qt::NoModifier);
            const bool off = toggle && !toggle->isChecked() && m_project->timeline().tempo.off && m_project->timeline().tempo.points.size() == 2;
            const QJsonObject got = call(QStringLiteral("tempo_map"), {{QStringLiteral("action"), QStringLiteral("get")}});
            m_project->undoStack()->undo();
            check(fresh && shown && off && onSnap == beat1 && offSnap != beat1 && !got[QStringLiteral("enabled")].toBool() && toggle->isChecked()
                      && !m_project->timeline().tempo.off,
                  QStringLiteral("Enable Tempo Map: off keeps the map but the grid stops following it (snaps to %1 s), and undo turns it on")
                      .arg(double(offSnap) / kUsPerSecond));
        }
        const QJsonObject at = call(QStringLiteral("tempo_map"), {{QStringLiteral("action"), QStringLiteral("get")}, {QStringLiteral("at"), 3.0}})[QStringLiteral("at")].toObject();
        auto* lane = findChild<QWidget*>(QStringLiteral("tempoLane"));
        if (lane)
            lane->setVisible(true);
        QCoreApplication::processEvents();
        const QImage drawn = lane ? lane->grab().toImage() : QImage();
        if (lane) // (pictures of it, to look at: the lane, and the timeline's ruler and grid in bars and beats)
            lane->grab().save(work.filePath(QStringLiteral("plugins/tempo-lane.png")));
        m_timeline->grab().save(work.filePath(QStringLiteral("plugins/tempo-timeline.png")));
        if (lane)
            lane->setVisible(false);
        // With follow on, halving the tempo puts the second event (at 10 s) where its beat now falls.
        auto startOf = [&](int index) {
            for (const QJsonValue t : tracks())
                if (t[QStringLiteral("type")].toString() == QLatin1String("video"))
                    return t[QStringLiteral("events")].toArray().at(index)[QStringLiteral("start")].toDouble();
            return -1.0;
        };
        call(QStringLiteral("tempo_map"), {{QStringLiteral("action"), QStringLiteral("set")}, {QStringLiteral("points"), QJsonArray{QJsonObject{{QStringLiteral("time"), 0}, {QStringLiteral("bpm"), 120}}}}});
        const double was = startOf(1);
        const QJsonObject halved = call(QStringLiteral("tempo_map"), {{QStringLiteral("action"), QStringLiteral("set")}, {QStringLiteral("follow"), true},
                                                                     {QStringLiteral("points"), QJsonArray{QJsonObject{{QStringLiteral("time"), 0}, {QStringLiteral("bpm"), 60}}}}});
        const double now = startOf(1);
        check(halved[QStringLiteral("follow")].toBool() && std::abs(now - 2 * was) < 0.01,
              QStringLiteral("clips follow the tempo: halved, the event at %1 s goes to %2 s").arg(was).arg(now));
        const QJsonObject cleared = call(QStringLiteral("tempo_map"), {{QStringLiteral("action"), QStringLiteral("clear")}});
        m_timeline->setGrid(TimelineWidget::Grid::Off);
        check(set[QStringLiteral("points")].toArray().size() == 2 && snappedTo == 3 * kUsPerSecond && std::abs(at[QStringLiteral("beat")].toDouble() - 6) < 1e-3
                  && at[QStringLiteral("bar_beat")].toString() == QLatin1String("3.1") && !drawn.isNull() && cleared[QStringLiteral("points")].toArray().isEmpty(),
              QStringLiteral("tempo map: set with a ramp, the grid snaps to its beat at 3 s (%1), bar.beat %2, the lane draws, cleared")
                  .arg(double(snappedTo) / kUsPerSecond).arg(at[QStringLiteral("bar_beat")].toString()));
    }

    {   // Right-click an audio event > Tempo From This Music: the map from that event alone (a 128 BPM click track at 3 s).
        fresh();
        const int rate = 48000, seconds = 20;
        QByteArray pcm(rate * seconds * 2, 0);
        auto* s = reinterpret_cast<qint16*>(pcm.data());
        for (int beat = 0; beat * 60.0 / 128 < seconds - 1; ++beat) {
            const int at = int((0.5 + beat * 60.0 / 128) * rate);
            for (int i = 0; i < rate / 50 && at + i < rate * seconds; ++i) // (a 20 ms burst, louder on the bar)
                s[at + i] = qint16((beat % 4 ? 9000 : 20000) * std::sin(i * 0.6) * (1.0 - double(i) / (rate / 50)));
        }
        auto le = [](quint32 v, int n) { QByteArray b; for (int i = 0; i < n; ++i) b.append(char((v >> (8 * i)) & 0xff)); return b; };
        QByteArray wav = "RIFF" + le(36 + pcm.size(), 4) + "WAVEfmt " + le(16, 4) + le(1, 2) + le(1, 2) + le(rate, 4) + le(rate * 2, 4)
                         + le(2, 2) + le(16, 2) + "data" + le(pcm.size(), 4) + pcm;
        const QString clicks = work.filePath(QStringLiteral("plugins/clicks-128.wav"));
        QFile f(clicks);
        const bool written = f.open(QIODevice::WriteOnly) && f.write(wav) == wav.size();
        f.close();
        importFiles({clicks}, 3 * kUsPerSecond, -1, true);
        int clipId = 0;
        for (const Track& t : m_project->timeline().tracks)
            for (const Clip& c : t.clips)
                if (t.type == TrackType::Audio && c.start == 3 * kUsPerSecond)
                    clipId = c.id;
        const bool found = clipId && tempoFromMusic(clipId);
        const TempoMap map = m_project->timeline().tempo;
        const double bpm = map.empty() ? 0 : map.points.front().bpm, bar1 = map.empty() ? 0 : double(map.points.front().time) / kUsPerSecond;
        check(written && found && map.active() && std::abs(bpm - 128) < 1 && std::abs(bar1 - 3.5) < 0.03,
              QStringLiteral("Tempo From This Music (an audio event's right-click): %1 BPM, bar 1 at %2 s (128 from 3.5 s)")
                  .arg(bpm, 0, 'f', 2).arg(bar1, 0, 'f', 3));
        m_project->undoStack()->undo();
    }

    // ---- The sandbox, with a plugin of the test's own in the plugins folder ----
    const QString folder = QDir(plugins::userFolder()).filePath(QStringLiteral("sandbox-test"));
    QDir(folder).removeRecursively();
    QDir().mkpath(folder);
    auto put = [](const QString& path, const QByteArray& text) {
        QFile f(path);
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.write(text);
    };
    put(QDir(folder).filePath(QStringLiteral("plugin.json")),
        R"({"id": "sandbox-test", "name": "Sandbox", "commands": [{"label": "Try", "script": "main.js", "fields": [{"id": "what", "type": "text"}, {"id": "path", "type": "text"}]}]})");
    put(QDir(folder).filePath(QStringLiteral("main.js")), R"(
        const a = mvp.args;
        if (a.what === "read") mvp.readText(a.path);
        if (a.what === "list") mvp.listFolder(a.path);
        if (a.what === "write") mvp.writeText(a.path, "written");
        if (a.what === "loop") for (;;) {}
        if (a.what === "undo") mvp.call("undo");
        if (a.what === "open") mvp.call("open_project", { path: a.path });
        if (a.what === "rollback") {
            mvp.call("add_marker", { time: 1, name: "gone" });
            mvp.rollback();
            mvp.call("add_marker", { time: 2, name: "kept" });
        }
        if (a.what === "tools") mvp.log(String(mvp.tools().length));
        if (a.what === "throw") throw new Error("on purpose");
        if (a.what === "call") mvp.call(a.path.split(" ")[0], JSON.parse(a.path.slice(a.path.indexOf(" ") + 1)));
        if (a.what === "qobject") mvp.log([typeof mvp.deleteLater, typeof mvp.destroyed, typeof mvp.objectName, typeof mvp.call].join(","));
    )");
    QDir().mkpath(QDir(plugins::userFolder()).filePath(QStringLiteral("broken")));
    put(QDir(plugins::userFolder()).filePath(QStringLiteral("broken/plugin.json")), "{ not json");
    auto sandbox = [&](const QString& what, const QString& path, const plugins::Access& access, QString* log = nullptr) {
        return run(QStringLiteral("sandbox-test"), {{QStringLiteral("what"), what}, {QStringLiteral("path"), path}}, access, log);
    };
    fresh();
    const QString chosenDir = work.filePath(QStringLiteral("plugins/photos")), secret = write(QStringLiteral("plugins/secret.txt"), "secret");
    const QString inFolder = sandbox(QStringLiteral("read"), chosenDir + QStringLiteral("/notes.txt"), {{}, {chosenDir}, {}});
    const QString outside = sandbox(QStringLiteral("read"), secret, {{}, {chosenDir}, {}});
    const QString escape = sandbox(QStringLiteral("read"), chosenDir + QStringLiteral("/../secret.txt"), {{}, {chosenDir}, {}});
    const QString listOther = sandbox(QStringLiteral("list"), work.absolutePath(), {{}, {chosenDir}, {}});
    const QString target = work.filePath(QStringLiteral("plugins/out.txt"));
    QFile::remove(target);
    const QString writeOk = sandbox(QStringLiteral("write"), target, {{}, {}, {target}});
    const QString writeOther = sandbox(QStringLiteral("write"), secret, {{}, {}, {target}});
    QFile secretFile(secret);
    secretFile.open(QIODevice::ReadOnly);
    check(inFolder.isEmpty() && outside.contains(QStringLiteral("only a file chosen")) && escape.contains(QStringLiteral("only a file chosen"))
              && listOther.contains(QStringLiteral("only a folder chosen")) && writeOk.isEmpty() && QFileInfo::exists(target)
              && writeOther.contains(QStringLiteral("only the file a save field names")) && secretFile.readAll() == "secret",
          QStringLiteral("a script reads only chosen files and files in chosen folders (%1; outside: %2; ../: %3), lists only chosen folders (%4), "
                         "writes only the save field's file (%5; another: %6)")
              .arg(ok(inFolder), ok(outside), ok(escape), ok(listOther), ok(writeOk), ok(writeOther)));
    const QString undo = sandbox(QStringLiteral("undo"), {}, {});
    const QString open = sandbox(QStringLiteral("open"), work.filePath(QStringLiteral("x.mvp")), {});
    QString toolsLog;
    sandbox(QStringLiteral("tools"), {}, {}, &toolsLog);
    const QString thrown = sandbox(QStringLiteral("throw"), {}, {});
    check(undo.contains(QStringLiteral("isn't available to plugins")) && open.contains(QStringLiteral("isn't available to plugins"))
              && toolsLog.toInt() == int(McpServer::toolList().size()) && thrown.contains(QStringLiteral("main.js:")) && thrown.contains(QStringLiteral("on purpose")),
          QStringLiteral("plugins can't undo or open projects (%1; %2), mvp.tools() lists the %3 commands, a thrown error says where (%4)")
              .arg(undo, open, toolsLog, thrown));
    const int before = m_project->undoStack()->index();
    const QString rolled = sandbox(QStringLiteral("rollback"), {}, {});
    QStringList marks;
    for (const QJsonValue m : call(QStringLiteral("get_project"))[QStringLiteral("markers")].toArray())
        marks << m[QStringLiteral("name")].toString();
    m_project->undoStack()->undo();
    const int afterUndo = call(QStringLiteral("get_project"))[QStringLiteral("markers")].toArray().size();
    check(rolled.isEmpty() && marks == QStringList{QStringLiteral("kept")} && m_project->undoStack()->index() == before && afterUndo == 0,
          QStringLiteral("mvp.rollback() takes back what the run did before it (markers: %1), and the rest is still one undo step (%2 left after it)")
              .arg(marks.join(QStringLiteral(", ")))
              .arg(afterUndo));
    QElapsedTimer clock;
    clock.start();
    const QString loop = sandbox(QStringLiteral("loop"), {}, {});
    const qint64 ms = clock.elapsed();
    QStringList loadProblems;
    plugins::load(&loadProblems);
    check(loop.contains(QStringLiteral("stopped after")) && ms > 15000 && ms < 40000
              && loadProblems.join(QLatin1Char(' ')).contains(QStringLiteral("broken")),
          QStringLiteral("a script that never ends is stopped (%1 s: %2); a broken plugin.json is reported (%3)")
              .arg(ms / 1000.0, 0, 'f', 1).arg(loop, loadProblems.join(QStringLiteral("; "))));

    // ---- What a script passes to commands: the same limits as its own file tools ----
    auto refused = [&](const QString& tool, const QJsonObject& a, const plugins::Access& access = {}) {
        return sandbox(QStringLiteral("call"), tool + QLatin1Char(' ') + QString::fromUtf8(QJsonDocument(a).toJson(QJsonDocument::Compact)), access);
    };
    const QString mayOpen = QStringLiteral("isn't a file this plugin may open"), saveOnly = QStringLiteral("only the file a save field names");
    const QString picture = work.filePath(QStringLiteral("plugins/picture.png"));
    QImage(64, 36, QImage::Format_RGB32).save(picture);
    const QString importOther = refused(QStringLiteral("import_media"), {{QStringLiteral("paths"), QJsonArray{picture}}});
    const QString importChosen = refused(QStringLiteral("import_media"), {{QStringLiteral("paths"), QJsonArray{picture}}}, {{picture}, {}, {}});
    const QString startup = work.filePath(QStringLiteral("plugins/startup.bat"));
    const QString captionsOut = refused(QStringLiteral("captions"), {{QStringLiteral("action"), QStringLiteral("export")}, {QStringLiteral("path"), startup}});
    const QString renderOut = refused(QStringLiteral("render"), {{QStringLiteral("path"), startup}, {QStringLiteral("overwrite"), true}});
    const QString frameOut = refused(QStringLiteral("get_frame"), {{QStringLiteral("save_to"), work.filePath(QStringLiteral("plugins/x.png"))}});
    const QString dll = QStringLiteral("C:/Windows/System32/kernel32.dll");
    const QString vst = refused(QStringLiteral("add_effect"), {{QStringLiteral("effect"), QStringLiteral("a_vst3")},
                                                              {QStringLiteral("params"), QJsonObject{{QStringLiteral("plugin"), dll}}}});
    QElapsedTimer netClock;
    netClock.start();
    const QString unc = refused(QStringLiteral("import_media"), {{QStringLiteral("paths"), QJsonArray{QStringLiteral("\\\\192.0.2.1\\share\\x.png")}}});
    const QString uncRead = sandbox(QStringLiteral("read"), QStringLiteral("//192.0.2.1/share/x.txt"), {});
    const qint64 netMs = netClock.elapsed();
    check(importOther.contains(mayOpen) && !importChosen.contains(mayOpen) && captionsOut.contains(saveOnly) && renderOut.contains(saveOnly)
              && frameOut.contains(saveOnly) && vst.contains(mayOpen) && unc.contains(mayOpen) && uncRead.contains(QStringLiteral("only a file chosen"))
              && netMs < 3000 && !QFileInfo::exists(startup),
          QStringLiteral("commands open only what the form chose (other: %1; chosen: %2), write only the save file (captions: %3; render: %4; "
                         "frame: %5), load no DLL (%6) and never touch a network path (%7; readText: %8; %9 ms)")
              .arg(ok(importOther), ok(importChosen), ok(captionsOut), ok(renderOut), ok(frameOut), ok(vst), ok(unc), ok(uncRead))
              .arg(netMs));
    QStringList closed;
    for (const auto& [tool, a] : std::vector<std::pair<QString, QJsonObject>>{
             {QStringLiteral("youtube_clip"), {{QStringLiteral("url"), QStringLiteral("https://example.com/?data=secret")}}},
             {QStringLiteral("ai_components"), {{QStringLiteral("action"), QStringLiteral("install")}}},
             {QStringLiteral("collect_project"), {{QStringLiteral("destination"), work.filePath(QStringLiteral("plugins/copy"))}}},
             {QStringLiteral("set_live_source"), {{QStringLiteral("video"), QStringLiteral("camera")}}},
             {QStringLiteral("live_action"), {{QStringLiteral("action"), QStringLiteral("record")}}},
             {QStringLiteral("live_switcher"), {{QStringLiteral("inputs"), QJsonArray{QStringLiteral("camera")}}}},
             {QStringLiteral("render_queue"), {{QStringLiteral("action"), QStringLiteral("add")}, {QStringLiteral("project_file"), picture}}},
             {QStringLiteral("deliver"), {{QStringLiteral("action"), QStringLiteral("outputs")}, {QStringLiteral("folder"), work.absolutePath()}}},
             {QStringLiteral("presets"), {{QStringLiteral("action"), QStringLiteral("remove")}, {QStringLiteral("preset"), QStringLiteral("x")}}},
             {QStringLiteral("node_effect"), {{QStringLiteral("action"), QStringLiteral("save")}, {QStringLiteral("overwrite"), true}}}})
        if (!refused(tool, a).contains(QStringLiteral("available to plugins")))
            closed << tool;
    QString seen;
    sandbox(QStringLiteral("qobject"), {}, {}, &seen);
    QString vstError;
    vst3EffectClasses(dll, &vstError);
    check(closed.isEmpty() && seen == QStringLiteral("undefined,undefined,undefined,function")
#ifdef _WIN32
              && vstError.contains(QStringLiteral("isn't in a VST3 folder"))
#endif
              ,
          QStringLiteral("plugins can't go online, copy the project out, turn on a camera, open other projects, delete presets or "
                         "overwrite saved effects (allowed: %1); mvp is a plain object (%2); a_vst3 loads only installed plugins (%3)")
              .arg(closed.join(QStringLiteral(", ")), seen, vstError));
    QDir(folder).removeRecursively();
    QDir(QDir(plugins::userFolder()).filePath(QStringLiteral("broken"))).removeRecursively();
    call(QStringLiteral("new_project"), {{QStringLiteral("discard"), true}});
}
