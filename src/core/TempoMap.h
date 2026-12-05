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
    bool bar = false;  // a bar starts here (its downbeat): the count goes on to the next bar's 1, the bar before cut short
    bool operator==(const TempoPoint&) const = default;
};

struct TempoMap {
    std::vector<TempoPoint> points; // by time
    int beatsPerBar = 4;
    bool follow = false; // the clips follow a change of tempo, keeping their beats (ops::followTempo)
    bool off = false;    // switched off (Enable Tempo Map): kept, but the ruler, the grid, snapping and following ignore it

    bool empty() const { return points.empty(); }
    bool active() const { return !off && !points.empty(); }
    // The tempo at a time (BPM); 0 with no points.
    double bpmAt(TimeUs t) const;
    // Beats since bar 1 began (the first point) at a time, fractions included; negative before it.
    double beatAt(TimeUs t) const;
    // The time of a beat (beatAt's inverse).
    TimeUs timeAtBeat(double beat) const;
    // The beats from `from` to `to` (every `every`th one, counted from bar 1), with their numbers.
    std::vector<std::pair<TimeUs, long long>> beatsBetween(TimeUs from, TimeUs to, int every = 1) const;
    // The beat count going into point i (bar: on to the next bar's 1).
    double barFrom(size_t i, double beats) const;
    // "12.3": bar 12, beat 3 (from 1).
    QString barBeat(TimeUs t) const;
    // Sorted, tempi within 20..400, at least one beat in a bar, and no two points at one time.
    void tidy();
    // The beat nearest `t` made the 1 of a bar (its downbeat); every beat and the tempo stay where they are. Within a
    // bar of where bar 1 or a later downbeat is, that one moves there (bar 1 by whole beats); further on, a new
    // downbeat starts the bars again from there. False when it already is a 1 (or bar 1 can't move past a ramp or
    // the next point).
    bool barStartsAt(TimeUs t);

    QJsonObject toJson() const;
    static TempoMap fromJson(const QJsonObject& o);
    bool operator==(const TempoMap&) const = default;
};

// A tempo map from beat times (detected in music), bar 1 at the first beat. The beats may skip, double up, wander by a
// few hundredths or sit on the off-beat for a while (as a beat tracker's do): a steady tempo is fitted through them, and
// a new point starts at a bar only where the beats keep drifting away from it (`tolerance` 1: a quarter of a beat).
TempoMap tempoFromBeats(const std::vector<TimeUs>& beats, int beatsPerBar = 4, double tolerance = 1.0);
