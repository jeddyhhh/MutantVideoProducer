#include "core/TempoMap.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace {
constexpr double kMinBpm = 20, kMaxBpm = 400;
double seconds(TimeUs t) { return double(t) / kUsPerSecond; }

// One stretch of the map: from point i to the next (or on for ever), as the beats it holds over `length` seconds and
// the time `beats` into it takes.
struct Stretch {
    double b0, b1, length; // tempo at its start and end (equal unless it ramps), seconds (infinite for the last)
    double beatsIn(double s) const
    {
        if (b1 == b0 || !std::isfinite(length))
            return b0 * s / 60;
        return (b0 * s + (b1 - b0) * s * s / (2 * length)) / 60;
    }
    double secondsFor(double beats) const
    {
        if (b1 == b0 || !std::isfinite(length))
            return beats * 60 / b0;
        const double a = (b1 - b0) / (2 * length), c = -60 * beats; // a s^2 + b0 s + c = 0
        return (-b0 + std::sqrt(std::max(0.0, b0 * b0 - 4 * a * c))) / (2 * a);
    }
};
Stretch stretchOf(const std::vector<TempoPoint>& p, size_t i)
{
    const bool last = i + 1 >= p.size();
    const double length = last ? INFINITY : seconds(p[i + 1].time - p[i].time);
    return {p[i].bpm, !last && p[i].ramp ? p[i + 1].bpm : p[i].bpm, length};
}
} // namespace

double TempoMap::bpmAt(TimeUs t) const
{
    if (points.empty())
        return 0;
    if (t <= points.front().time)
        return points.front().bpm;
    size_t i = 0;
    while (i + 1 < points.size() && points[i + 1].time <= t)
        ++i;
    const Stretch s = stretchOf(points, i);
    return std::isfinite(s.length) && s.length > 0 ? s.b0 + (s.b1 - s.b0) * seconds(t - points[i].time) / s.length : s.b0;
}

double TempoMap::beatAt(TimeUs t) const
{
    if (points.empty())
        return 0;
    if (t <= points.front().time)
        return -seconds(points.front().time - t) * points.front().bpm / 60;
    double beats = 0;
    for (size_t i = 0; i < points.size(); ++i) {
        beats = barFrom(i, beats);
        const Stretch s = stretchOf(points, i);
        const double into = seconds(t - points[i].time);
        if (!std::isfinite(s.length) || into < s.length)
            return beats + s.beatsIn(into);
        beats += s.beatsIn(s.length);
    }
    return beats;
}

double TempoMap::barFrom(size_t i, double beats) const
{
    const int bpb = std::max(1, beatsPerBar);
    return i > 0 && points[i].bar ? std::ceil(beats / bpb - 1e-6) * bpb : beats;
}

TimeUs TempoMap::timeAtBeat(double beat) const
{
    if (points.empty())
        return 0;
    if (beat <= 0)
        return points.front().time + TimeUs(std::llround(beat * 60 / points.front().bpm * kUsPerSecond));
    double beats = 0;
    for (size_t i = 0; i < points.size(); ++i) {
        beats = barFrom(i, beats);
        if (beat < beats) // (a number a bar cut short skipped: its downbeat)
            return points[i].time;
        const Stretch s = stretchOf(points, i);
        const double here = std::isfinite(s.length) ? s.beatsIn(s.length) : INFINITY;
        if (beat - beats <= here)
            return points[i].time + TimeUs(std::llround(s.secondsFor(beat - beats) * kUsPerSecond));
        beats += here;
    }
    return points.back().time;
}

std::vector<std::pair<TimeUs, long long>> TempoMap::beatsBetween(TimeUs from, TimeUs to, int every) const
{
    std::vector<std::pair<TimeUs, long long>> out;
    if (points.empty() || to < from)
        return out;
    every = std::max(1, every);
    long long n = (long long)std::floor(beatAt(from) / every) * every;
    for (int guard = 0; guard < 100000; ++guard, n += every) {
        const TimeUs t = timeAtBeat(double(n));
        if (t > to)
            break;
        if (t >= from && !out.empty() && out.back().first == t)
            out.back().second = n; // (numbers a bar cut short skipped all land on its downbeat)
        else if (t >= from)
            out.emplace_back(t, n);
    }
    return out;
}

QString TempoMap::barBeat(TimeUs t) const
{
    const long long beat = (long long)std::floor(beatAt(t) + 1e-6), bar = beatsPerBar > 0 ? beat / beatsPerBar : 0;
    const long long within = beat - bar * beatsPerBar;
    if (within < 0)
        return QStringLiteral("%1.%2").arg(bar).arg(within + beatsPerBar + 1);
    return QStringLiteral("%1.%2").arg(bar + 1).arg(within + 1);
}

bool TempoMap::barStartsAt(TimeUs t)
{
    if (points.empty())
        return false;
    const int bpb = std::max(1, beatsPerBar);
    const long long beat = std::llround(beatAt(t));
    const long long shift = (beat % bpb + bpb) % bpb;
    if (shift == 0)
        return false;
    // The nearest downbeat set (bar 1's, or a later one) within a bar moves; none, a new one starts the bars again.
    const TimeUs on = timeAtBeat(double(beat));
    size_t near = 0;
    double nearest = INFINITY;
    for (size_t i = 0; i < points.size(); ++i)
        if (i == 0 || points[i].bar)
            if (const double d = std::abs(double(beat) - beatAt(points[i].time)); d < nearest) {
                nearest = d;
                near = i;
            }
    auto mark = [&] {
        auto at = std::lower_bound(points.begin(), points.end(), on, [](const TempoPoint& p, TimeUs time) { return p.time < time; });
        if (at != points.end() && at->time == on)
            at->bar = true;
        else
            points.insert(at, {on, bpmAt(on), std::prev(at)->ramp, true}); // (in a ramp, a point on it: the ramp unchanged)
        return true;
    };
    if (nearest >= bpb && on > points.front().time)
        return mark();
    if (near > 0 && on > points.front().time) {
        // That downbeat taken away (its point too, when it only marked the bar), and one put here.
        const TempoPoint& was = points[near];
        if (!was.ramp && !points[near - 1].ramp && was.bpm == points[near - 1].bpm)
            points.erase(points.begin() + std::ptrdiff_t(near));
        else
            points[near].bar = false;
        return mark();
    }
    // Back to the bar's 1 before it (before the first point the first tempo runs on), or on to the one after when
    // that'd be before the start.
    TimeUs start = timeAtBeat(double(shift - bpb));
    if (start < 0)
        start = timeAtBeat(double(shift));
    TempoPoint& first = points.front();
    if (start < first.time && first.ramp) {
        points.insert(points.begin(), {start, first.bpm, false}); // (held up to the ramp, as before it)
        return true;
    }
    if (first.ramp || (points.size() > 1 && start >= points[1].time))
        return false;
    first.time = start;
    return true;
}

void TempoMap::tidy()
{
    beatsPerBar = std::clamp(beatsPerBar, 1, 32);
    for (TempoPoint& p : points)
        p.bpm = std::isfinite(p.bpm) ? std::clamp(p.bpm, kMinBpm, kMaxBpm) : 120.0;
    std::stable_sort(points.begin(), points.end(), [](const TempoPoint& a, const TempoPoint& b) { return a.time < b.time; });
    points.erase(std::unique(points.begin(), points.end(), [](const TempoPoint& a, const TempoPoint& b) { return a.time == b.time; }),
                 points.end());
}

QJsonObject TempoMap::toJson() const
{
    QJsonArray list;
    for (const TempoPoint& p : points) {
        QJsonObject o{{QStringLiteral("time"), QString::number(p.time)}, {QStringLiteral("bpm"), p.bpm}};
        if (p.ramp)
            o[QStringLiteral("ramp")] = true;
        if (p.bar)
            o[QStringLiteral("bar")] = true;
        list.append(o);
    }
    QJsonObject o{{QStringLiteral("points"), list}, {QStringLiteral("beatsPerBar"), beatsPerBar}};
    if (follow)
        o[QStringLiteral("follow")] = true;
    if (off)
        o[QStringLiteral("off")] = true;
    return o;
}

TempoMap TempoMap::fromJson(const QJsonObject& o)
{
    TempoMap m;
    m.beatsPerBar = o[QStringLiteral("beatsPerBar")].toInt(4);
    m.follow = o[QStringLiteral("follow")].toBool(false);
    m.off = o[QStringLiteral("off")].toBool(false);
    for (const QJsonValue v : o[QStringLiteral("points")].toArray()) {
        TempoPoint p;
        p.time = std::max<TimeUs>(0, v[QStringLiteral("time")].toString().toLongLong());
        p.bpm = v[QStringLiteral("bpm")].toDouble(120);
        p.ramp = v[QStringLiteral("ramp")].toBool(false);
        p.bar = v[QStringLiteral("bar")].toBool(false);
        m.points.push_back(p);
    }
    m.tidy();
    return m;
}

TempoMap tempoFromBeats(const std::vector<TimeUs>& beats, int beatsPerBar, double tolerance)
{
    TempoMap m;
    m.beatsPerBar = std::max(1, beatsPerBar);
    const long bpb = m.beatsPerBar;
    std::vector<double> t;
    for (TimeUs b : beats)
        if (t.empty() || seconds(b) > t.back() + 0.05)
            t.push_back(seconds(b));
    if (t.size() < size_t(bpb) + 2)
        return m;
    auto median = [](std::vector<double> v) {
        std::nth_element(v.begin(), v.begin() + std::ptrdiff_t(v.size() / 2), v.end());
        return v[v.size() / 2];
    };
    // The length of a beat. A beat tracker skips beats, or counts at half (or double) speed for a while, and its beats
    // wander by a few hundredths: the gaps folded into one octave (100-200 BPM) give the beat. The quicker octave is
    // used when the music shows it often (the slower one's gaps are then two beats each), else the one it shows more.
    std::vector<double> gaps, folded;
    for (size_t i = 0; i + 1 < t.size(); ++i) {
        double g = t[i + 1] - t[i];
        gaps.push_back(g);
        while (g >= 0.6)
            g /= 2;
        while (g < 0.3)
            g *= 2;
        folded.push_back(g);
    }
    double beat = median(folded);
    auto near = [&](double length) { return std::count_if(gaps.begin(), gaps.end(), [&](double g) { return std::abs(g / length - 1) < 0.08; }); };
    if (near(beat) < std::ptrdiff_t(gaps.size()) * 15 / 100 && near(2 * beat) > near(beat))
        beat *= 2;
    // Beats within a quarter of a beat of the line count (so a slightly wrong tempo is corrected as they come); the
    // off-beat, half a beat away, doesn't.
    const double gate = 0.25 * tolerance;

    // Stretches of steady tempo: each beat numbered (gaps are whole beats) and a straight line fitted through them;
    // beats off the line are left out (a stray hit, a stretch on the off-beat), and only beats that keep drifting
    // away from it, more and more, start a new stretch at a bar: a change of tempo.
    struct Stretch {
        long n0;   // its first beat's number (from bar 1)
        double t0; // and time
        double length; // of a beat
    };
    std::vector<Stretch> stretches;
    long n0 = 0;
    double t0 = t[0], length = beat;
    double sx = 0, sy = 0, sxx = 0, sxy = 0, count = 0;
    auto add = [&](long n, double time) {
        const double x = double(n - n0), y = time - t0;
        sx += x, sy += y, sxx += x * x, sxy += x * y, count += 1;
    };
    auto line = [&](double& a, double& b) { // time = t0 + a + b * (n - n0)
        const double det = count * sxx - sx * sx;
        if (count >= 4 && det > 1e-9) {
            b = (count * sxy - sx * sy) / det;
            a = (sy - b * sx) / count;
        } else {
            a = 0;
            b = length;
        }
    };
    add(0, t[0]);
    long lastN = 0, prevN = 0; // the last beat on the line's number, and the last beat's
    std::vector<size_t> off;   // the beats off the line since the last one on it
    size_t restarted = 0;      // (where the last stretch was started from: never twice from one beat)
    for (size_t i = 1; i < t.size(); ++i) {
        double a, b;
        line(a, b);
        auto away = [&](long n) { return std::abs(t[i] - (t0 + a + b * double(n - n0))); };
        // Numbered from the line; but once off it, from the gap to the last beat, so beats drifting away (a new
        // tempo) keep drifting rather than coming round to the next beat's place on the line.
        const long n = off.empty() ? std::max(n0 + std::lround((t[i] - t0 - a) / b), lastN + 1)
                                   : prevN + std::max(1L, std::lround((t[i] - t[i - 1]) / b));
        prevN = n;
        if (away(n) <= gate * b) {
            add(n, t[i]);
            lastN = n;
            off.clear();
            continue;
        }
        off.push_back(i);
        if (off.size() >= 6 && off[0] <= restarted)
            off.erase(off.begin()); // (the beat a stretch was started from isn't one again; those after it still can be)
        if (off.size() < 6)
            continue;
        // Six in a row off the line: the same tempo shifted (the off-beat) is left out; a new tempo starts a stretch.
        std::vector<double> steps;
        for (size_t k = 0; k + 1 < off.size(); ++k)
            steps.push_back((t[off[k + 1]] - t[off[k]]) / std::max(1L, std::lround((t[off[k + 1]] - t[off[k]]) / b)));
        const double newLength = median(steps);
        if (std::abs(newLength / b - 1) < 0.02) {
            off.clear(); // (and the next beat numbered from the line again)
            continue;
        }
        // It starts at the last bar before the first beat off the line (at least a bar into this stretch).
        const long firstOff = std::max(lastN + 1, n0 + std::lround((t[off[0]] - t0 - a) / b));
        long bar = (firstOff - 1) / bpb * bpb;
        if (bar <= n0)
            bar = std::max(lastN, n0 + 1);
        stretches.push_back({n0, t0 + a, b});
        t0 = t0 + a + b * double(bar - n0);
        n0 = bar;
        length = newLength;
        sx = sy = sxx = sxy = count = 0;
        add(n0, t0);
        lastN = prevN = n0;
        restarted = off[0];
        i = off[0] - 1; // (those beats again, against the new stretch)
        off.clear();
    }
    double a, b;
    line(a, b);
    stretches.push_back({n0, t0 + a, b});
    // A point for each, held for exactly its beats (so the bars after it stay on the music's).
    for (size_t k = 0; k < stretches.size(); ++k) {
        const Stretch& s = stretches[k];
        const double bpm = k + 1 < stretches.size()
                               ? 60.0 * double(stretches[k + 1].n0 - s.n0) / (stretches[k + 1].t0 - s.t0)
                               : 60.0 / s.length;
        m.points.push_back({TimeUs(std::llround(s.t0 * kUsPerSecond)), bpm, false});
    }
    m.tidy();
    return m;
}
