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
        const Stretch s = stretchOf(points, i);
        const double into = seconds(t - points[i].time);
        if (!std::isfinite(s.length) || into <= s.length)
            return beats + s.beatsIn(into);
        beats += s.beatsIn(s.length);
    }
    return beats;
}

TimeUs TempoMap::timeAtBeat(double beat) const
{
    if (points.empty())
        return 0;
    if (beat <= 0)
        return points.front().time + TimeUs(std::llround(beat * 60 / points.front().bpm * kUsPerSecond));
    double beats = 0;
    for (size_t i = 0; i < points.size(); ++i) {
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
        if (t >= from)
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
        list.append(o);
    }
    QJsonObject o{{QStringLiteral("points"), list}, {QStringLiteral("beatsPerBar"), beatsPerBar}};
    if (follow)
        o[QStringLiteral("follow")] = true;
    return o;
}

TempoMap TempoMap::fromJson(const QJsonObject& o)
{
    TempoMap m;
    m.beatsPerBar = o[QStringLiteral("beatsPerBar")].toInt(4);
    m.follow = o[QStringLiteral("follow")].toBool(false);
    for (const QJsonValue v : o[QStringLiteral("points")].toArray()) {
        TempoPoint p;
        p.time = std::max<TimeUs>(0, v[QStringLiteral("time")].toString().toLongLong());
        p.bpm = v[QStringLiteral("bpm")].toDouble(120);
        p.ramp = v[QStringLiteral("ramp")].toBool(false);
        m.points.push_back(p);
    }
    m.tidy();
    return m;
}

TempoMap tempoFromBeats(const std::vector<TimeUs>& beats, int beatsPerBar, double tolerance)
{
    TempoMap m;
    m.beatsPerBar = std::max(1, beatsPerBar);
    const size_t bpb = size_t(m.beatsPerBar);
    if (beats.size() < bpb + 1)
        return m;
    // The bars as the music has them (every beatsPerBar-th beat), each with its own tempo.
    std::vector<TimeUs> bars;
    for (size_t i = 0; i < beats.size(); i += bpb)
        bars.push_back(beats[i]);
    auto barBpm = [&](size_t k) { return 60.0 * double(bpb) / seconds(bars[k + 1] - bars[k]); };
    // A tempo holds while the bars it lays down land within `tolerance` hundredths of a second of the music's (and its
    // own tempo stays near); then a new point starts, on that bar, so the grid never drifts off the music.
    size_t start = 0;
    m.points.push_back({bars[0], std::round(barBpm(0) * 100) / 100, false});
    for (size_t k = 1; k + 1 < bars.size(); ++k) {
        const double bpm = m.points.back().bpm;
        const double predicted = seconds(bars[start]) + double(k - start) * 60.0 * double(bpb) / bpm;
        if (std::abs(predicted - seconds(bars[k])) > tolerance / 100 * 1.5 || std::abs(barBpm(k) - bpm) > 8 * tolerance) {
            start = k;
            m.points.push_back({bars[k], std::round(barBpm(k) * 100) / 100, false});
        }
    }
    m.tidy();
    return m;
}
