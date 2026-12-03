#pragma once

#include "core/Time.h"

#include <QJsonObject>
#include <QString>
#include <vector>

// The project's tempo: a pulse in BPM that can change over the edit, which the timeline's ruler (bars and beats), its
// beat grid and snapping follow. Each point sets the tempo from its time on: held until the next point, or ramping
// to it (`ramp`). The first point is where bar 1 begins; before it the first tempo runs backwards.
struct TempoPoint {
    TimeUs time = 0;
    double bpm = 120;
    bool ramp = false; // to the next point's tempo, evenly (no next point: held)
    bool operator==(const TempoPoint&) const = default;
};

struct TempoMap {
    std::vector<TempoPoint> points; // by time
    int beatsPerBar = 4;
    bool follow = false; // the clips follow a change of tempo, keeping their beats (ops::followTempo)

    bool empty() const { return points.empty(); }
    // The tempo at a time (BPM); 0 with no points.
    double bpmAt(TimeUs t) const;
    // Beats since bar 1 began (the first point) at a time, fractions included; negative before it.
    double beatAt(TimeUs t) const;
    // The time of a beat (beatAt's inverse).
    TimeUs timeAtBeat(double beat) const;
    // The beats from `from` to `to` (every `every`th one, counted from bar 1), with their numbers.
    std::vector<std::pair<TimeUs, long long>> beatsBetween(TimeUs from, TimeUs to, int every = 1) const;
    // "12.3": bar 12, beat 3 (from 1).
    QString barBeat(TimeUs t) const;
    // Sorted, tempi within 20..400, at least one beat in a bar, and no two points at one time.
    void tidy();

    QJsonObject toJson() const;
    static TempoMap fromJson(const QJsonObject& o);
    bool operator==(const TempoMap&) const = default;
};

// A tempo map from beat times (detected in music), bar 1 at the first beat: a new point at a bar wherever the tempo in
// force would put that bar more than about 15 ms (`tolerance` 1) off the music's, so the grid stays on the music.
TempoMap tempoFromBeats(const std::vector<TimeUs>& beats, int beatsPerBar = 4, double tolerance = 1.0);
