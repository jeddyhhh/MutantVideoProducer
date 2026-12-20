// MutantVideoProducer --profile-ui <project.mvp> <log file>: where the editor itself is slow with a big project, timed
// in the real window (on screen, sound on): starting and opening, the background work after opening, drawing the
// timeline, jumping and dragging the playhead, editing many events at once, and playing for a while (memory, threads).
// MVP_PROFILE_SOAK: seconds to play for (default 120). MVP_PROFILE_SECTIONS: which to run (comma separated: background,
// timeline, playhead, editing, playing; default all). MVP_PROFILE_PRERENDER=0: with pre-rendering off; MVP_PROFILE_HWDEC=0: hardware decoding.

#include "core/Hardware.h"
#include "core/Project.h"
#include "engine/PlaybackEngine.h"
#include "ui/MainWindow.h"
#include "ui/TimelineWidget.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QMouseEvent>
#include <QScrollBar>
#include <QThread>
#include <QUndoStack>
#include <algorithm>
#include <functional>
#include <random>

#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#endif

namespace {

struct ProcStats {
    double privateMb = 0, workingMb = 0, cpuSeconds = 0;
    int threads = 0, handles = 0;
};

ProcStats procStats()
{
    ProcStats s;
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS_EX mem{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem), sizeof mem)) {
        s.privateMb = mem.PrivateUsage / 1048576.0;
        s.workingMb = mem.WorkingSetSize / 1048576.0;
    }
    FILETIME created, exited, kernel, user;
    if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
        auto secs = [](const FILETIME& f) { return (double(f.dwHighDateTime) * 4294967296.0 + f.dwLowDateTime) / 1e7; };
        s.cpuSeconds = secs(kernel) + secs(user);
    }
    DWORD handles = 0;
    if (GetProcessHandleCount(GetCurrentProcess(), &handles))
        s.handles = int(handles);
    if (HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); snap != INVALID_HANDLE_VALUE) {
        THREADENTRY32 te{};
        te.dwSize = sizeof te;
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te))
            s.threads += te.th32OwnerProcessID == GetCurrentProcessId();
        CloseHandle(snap);
    }
#endif
    return s;
}

// Milliseconds since the process started.
double sinceStart()
{
#ifdef Q_OS_WIN
    FILETIME created, exited, kernel, user, now;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user))
        return 0;
    GetSystemTimeAsFileTime(&now);
    auto v = [](const FILETIME& f) { return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
    return double(v(now) - v(created)) / 1e4;
#else
    return 0;
#endif
}

double median(std::vector<double> v)
{
    if (v.empty())
        return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

double slowest(const std::vector<double>& v)
{
    return v.empty() ? 0 : *std::max_element(v.begin(), v.end());
}

} // namespace

int MainWindow::runProfileUi(const QString& path, const QString& logPath)
{
    QFile logFile(logPath);
    logFile.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate);
    auto say = [&](const QString& line) {
        logFile.write(line.toUtf8() + "\n");
        logFile.flush();
    };
    // Lets the window work (paint, timers, the engine's frames) until `done` or `ms` pass; false on timing out.
    auto waitFor = [](const std::function<bool()>& done, int ms) {
        QElapsedTimer t;
        t.start();
        while (!done()) {
            if (t.elapsed() > ms)
                return false;
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            QThread::msleep(1);
        }
        return true;
    };
    auto settle = [&](int ms) { waitFor([] { return false; }, ms); };
    auto took = [](const std::function<void()>& f) {
        QElapsedTimer e;
        e.start();
        f();
        return e.nsecsElapsed() / 1e6;
    };
    const int cores = std::max(1, QThread::idealThreadCount());
    const QStringList only = qEnvironmentVariable("MVP_PROFILE_SECTIONS").split(QLatin1Char(','), Qt::SkipEmptyParts);
    auto wanted = [&](const char* section) { return only.isEmpty() || only.contains(QLatin1String(section)); };
    if (qEnvironmentVariable("MVP_PROFILE_PRERENDER") == QLatin1String("0"))
        m_engine->setPreRender(false);
    if (qEnvironmentVariable("MVP_PROFILE_HWDEC") == QLatin1String("0"))
        hw::settings().hardwareDecoding = false;

    // The preview's pictures as they arrive.
    QObject ctx;
    int frames = 0;
    TimeUs lastFrame = -1;
    connect(m_engine, &PlaybackEngine::frameReady, &ctx, [&](const QImage&, TimeUs t) {
        ++frames;
        lastFrame = t;
    });
    // Asks for the frame at t (as moving the cursor does) and waits for it: ms, or -1 if it never came.
    auto frameAt = [&](TimeUs t, int timeoutMs = 10000) {
        const int before = frames;
        QElapsedTimer e;
        e.start();
        m_timeline->setCursorTime(t);
        m_engine->requestFrame(t);
        return waitFor([&] { return frames > before && lastFrame == t; }, timeoutMs) ? e.nsecsElapsed() / 1e6 : -1.0;
    };

    // ---- Starting and opening ----
    const double ready = sinceStart();
    const ProcStats empty = procStats();
    double openMs = took([&] { openProject(path); });
    const double firstFrame = frameAt(0);
    say(QStringLiteral("STARTUP  window ready %1 ms after the process started (%2 threads, %3 MB); opening the project %4 ms; "
                       "its first frame %5 ms after that")
            .arg(ready, 0, 'f', 0).arg(empty.threads).arg(empty.privateMb, 0, 'f', 0).arg(openMs, 0, 'f', 0).arg(firstFrame, 0, 'f', 0));

    const FrameRate fps = m_project->settings().fps;
    const TimeUs duration = m_project->timeline().duration();
    auto frameTime = [&](int64_t f) { return fps.timeOf(f); };

    // ---- Background work after opening: the window left alone for 30 s ----
    if (wanted("background")) {
        QStringList line;
        ProcStats last = procStats();
        QElapsedTimer wall;
        wall.start();
        double lastWall = 0;
        int64_t f = fps.frameAt(kUsPerSecond * 5);
        for (int i = 0; i < 15; ++i) {
            settle(1500);
            const double preview = frameAt(frameTime(f += 7)); // (a new frame: drawn, not remembered)
            const ProcStats now = procStats();
            const double secs = wall.elapsed() / 1000.0;
            line << QStringLiteral("%1s cpu %2% preview %3ms %4 threads %5 MB")
                        .arg(secs, 0, 'f', 0)
                        .arg(100.0 * (now.cpuSeconds - last.cpuSeconds) / std::max(0.001, (secs - lastWall) * cores), 0, 'f', 0)
                        .arg(preview, 0, 'f', 0).arg(now.threads).arg(now.privateMb, 0, 'f', 0);
            last = now;
            lastWall = secs;
        }
        say(QStringLiteral("AFTER OPENING (left alone; cpu = share of all %1 cores):\n    %2\n    proxy status: %3")
                .arg(cores).arg(line.join(QStringLiteral("\n    ")), m_proxyStatus ? m_proxyStatus->text() : QString()));
    }

    // ---- Drawing the timeline ----
    if (wanted("timeline")) {
        QWidget* view = m_timeline->viewport();
        auto paints = [&](int n = 9) {
            std::vector<double> v;
            for (int i = 0; i < n; ++i)
                v.push_back(took([&] { view->repaint(); }));
            return median(v);
        };
        m_timeline->zoomToFit();
        settle(200);
        const double fit = paints();
        std::vector<double> scrolls;
        QScrollBar* h = m_timeline->horizontalScrollBar();
        for (int z = 0; z < 6; ++z)
            m_timeline->zoomIn();
        settle(200);
        const double zoomed = paints();
        for (int i = 0; i < 20; ++i)
            scrolls.push_back(took([&] {
                h->setValue(h->value() + std::max(1, h->pageStep() / 10));
                view->repaint();
            }));
        QScrollBar* v = m_timeline->verticalScrollBar();
        std::vector<double> vscrolls;
        for (int i = 0; i < 20; ++i)
            vscrolls.push_back(took([&] {
                v->setValue(v->value() + std::max(1, v->singleStep() * 3));
                view->repaint();
            }));
        std::vector<double> hovers;
        for (int i = 0; i < 40; ++i) {
            const QPointF at(view->width() * (0.1 + 0.02 * i), view->height() * (0.2 + 0.015 * i));
            hovers.push_back(took([&] {
                QMouseEvent move(QEvent::MouseMove, at, view->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(view, &move);
                QCoreApplication::processEvents(); // (the repaint it asked for)
            }));
        }
        m_timeline->zoomToFit();
        settle(300);
        const double selectAllMs = took([&] { m_timeline->selectAll(); });
        const double selectAllAfter = took([] { QCoreApplication::processEvents(); });
        const double fitSelected = paints();
        m_timeline->selectClips({});
        settle(100);
        say(QStringLiteral("TIMELINE DRAWING (ms)  whole project %1; zoomed in %2; scrolling sideways median %3 slowest %4; "
                           "scrolling down median %5 slowest %6; mouse over it median %7 slowest %8; Select All %9 + %11 for the window after it; whole project, all selected %10")
                .arg(fit, 0, 'f', 1).arg(zoomed, 0, 'f', 1).arg(median(scrolls), 0, 'f', 1).arg(slowest(scrolls), 0, 'f', 1)
                .arg(median(vscrolls), 0, 'f', 1).arg(slowest(vscrolls), 0, 'f', 1).arg(median(hovers), 0, 'f', 1)
                .arg(slowest(hovers), 0, 'f', 1).arg(selectAllMs, 0, 'f', 0).arg(fitSelected, 0, 'f', 1).arg(selectAllAfter, 0, 'f', 0));
    }

    // ---- Jumping and dragging the playhead ----
    if (wanted("playhead")) {
        std::mt19937 rng(11);
        const ProcStats beforeJumps = procStats();
        std::vector<double> jumps;
        int lost = 0;
        for (int i = 0; i < 25; ++i) {
            const int64_t f = fps.frameAt(TimeUs(std::uniform_real_distribution<double>(0, double(std::max<TimeUs>(1, duration - kUsPerSecond)))(rng)));
            const double ms = frameAt(frameTime(f));
            if (ms < 0)
                ++lost;
            else
                jumps.push_back(ms);
        }
        const ProcStats afterJumps = procStats();
        // Dragging: the cursor moved a frame every 16 ms (a 60 Hz mouse) for 3 s; how many pictures the preview showed.
        const int before = frames;
        int64_t f = fps.frameAt(kUsPerSecond * 8);
        QElapsedTimer drag;
        drag.start();
        int moves = 0;
        while (drag.elapsed() < 3000) {
            m_timeline->setCursorTime(frameTime(++f));
            m_engine->requestFrame(frameTime(f));
            ++moves;
            settle(16);
        }
        waitFor([&] { return lastFrame == frameTime(f); }, 10000);
        const double catchUp = drag.elapsed() - 3000.0;
        const ProcStats afterDrag = procStats();
        say(QStringLiteral("PLAYHEAD  jumping to 25 random places: median %1 ms, slowest %2 ms%3; dragging 3 s (%4 moves): %5 pictures shown "
                           "(%6 a second), the last %7 ms after letting go; memory %8 MB before jumping, %9 after, %10 after dragging; threads %11, %12, %13")
                .arg(median(jumps), 0, 'f', 0).arg(slowest(jumps), 0, 'f', 0).arg(lost ? QStringLiteral(", %1 never came").arg(lost) : QString())
                .arg(moves).arg(frames - before).arg((frames - before) / 3.0, 0, 'f', 1).arg(catchUp, 0, 'f', 0)
                .arg(beforeJumps.privateMb, 0, 'f', 0).arg(afterJumps.privateMb, 0, 'f', 0).arg(afterDrag.privateMb, 0, 'f', 0)
                .arg(beforeJumps.threads).arg(afterJumps.threads).arg(afterDrag.threads));
    }

    // ---- Editing many events at once ----
    if (wanted("editing")) {
        std::set<int> ids;
        for (const Track& t : m_project->timeline().tracks)
            for (const Clip& c : t.clips)
                if (ids.size() < 1000 && !t.locked)
                    ids.insert(c.id);
        auto step = [&](const std::function<void()>& f) {
            return took([&] {
                f();
                QCoreApplication::processEvents(); // (the panels and preview that follow it)
            });
        };
        const double select = step([&] { m_timeline->selectClips(ids); });
        const double nudge = step([&] { m_timeline->nudgeSelection(1); });
        const double copy = step([&] { m_timeline->copySelection(); });
        m_timeline->setCursorTime(duration);
        const double paste = step([&] { m_timeline->paste(); });
        const double del = step([&] { m_timeline->deleteSelection(false); });
        std::vector<double> undos;
        for (int i = 0; i < 3; ++i)
            undos.push_back(step([&] { m_project->undoStack()->undo(); }));
        // The event with the most keyframes, shown in the panels.
        int busiest = 0;
        size_t most = 0;
        for (const Track& t : m_project->timeline().tracks)
            for (const Clip& c : t.clips) {
                size_t keys = 0;
                for (const EffectInstance& e : c.effects)
                    for (const auto& [name, v] : e.params)
                        keys += v.keys.size();
                if (keys > most)
                    most = keys, busiest = c.id;
            }
        const double inspect = step([&] { m_timeline->selectClips({busiest}); });
        settle(300);
        say(QStringLiteral("EDITING %1 EVENTS (ms, with the window's updates)  select %2; nudge a frame %3; copy %4; paste %5; delete %6; "
                           "undo %7 / %8 / %9; selecting the event with the most keyframes (%10) %11")
                .arg(ids.size()).arg(select, 0, 'f', 0).arg(nudge, 0, 'f', 0).arg(copy, 0, 'f', 0).arg(paste, 0, 'f', 0).arg(del, 0, 'f', 0)
                .arg(undos[0], 0, 'f', 0).arg(undos[1], 0, 'f', 0).arg(undos[2], 0, 'f', 0).arg(most).arg(inspect, 0, 'f', 0));
        while (m_project->undoStack()->canUndo())
            m_project->undoStack()->undo();
        m_timeline->selectClips({});
    }

    // ---- Playing for a while ----
    if (wanted("playing")) {
        const int soak = qEnvironmentVariableIsSet("MVP_PROFILE_SOAK") ? qEnvironmentVariableIntValue("MVP_PROFILE_SOAK") : 120;
        QStringList line;
        m_timeline->setCursorTime(0);
        settle(300);
        const ProcStats start = procStats();
        ProcStats last = start;
        int lastFrames = frames, lastDropouts = m_engine->mixDropouts();
        m_engine->play(0);
        QElapsedTimer wall;
        wall.start();
        double lastWall = 0;
        while (wall.elapsed() < soak * 1000LL) {
            settle(10000);
            const ProcStats now = procStats();
            const double secs = wall.elapsed() / 1000.0;
            line << QStringLiteral("%1s at %2s: %3 fps, %4 sound dropouts, cpu %5%, %6 threads, %7 handles, %8 MB")
                        .arg(secs, 0, 'f', 0).arg(double(m_engine->position()) / kUsPerSecond, 0, 'f', 0)
                        .arg((frames - lastFrames) / std::max(0.001, secs - lastWall), 0, 'f', 1).arg(m_engine->mixDropouts() - lastDropouts)
                        .arg(100.0 * (now.cpuSeconds - last.cpuSeconds) / std::max(0.001, (secs - lastWall) * cores), 0, 'f', 0)
                        .arg(now.threads).arg(now.handles).arg(now.privateMb, 0, 'f', 0);
            last = now;
            lastWall = secs;
            lastFrames = frames;
            lastDropouts = m_engine->mixDropouts();
            if (!m_engine->isPlaying()) // (the end)
                m_engine->play(0);
        }
        m_engine->stop();
        settle(3000);
        const ProcStats after = procStats();
        say(QStringLiteral("PLAYING %1 s (the project wants %2 fps):\n    %3\n    3 s after stopping: %4 threads (%5 before playing), %6 MB (%7 before)")
                .arg(soak).arg(fps.toDouble(), 0, 'f', 2).arg(line.join(QStringLiteral("\n    ")))
                .arg(after.threads).arg(start.threads).arg(after.privateMb, 0, 'f', 0).arg(start.privateMb, 0, 'f', 0));
    }
    say(QStringLiteral("DONE"));
    return 0;
}
