#pragma once

// Hits in the music (Tools > Find Hits): the kicks, snares and hi-hats of the timeline's sound, each with how hard it
// hits. The ruler shows them, cuts snap to them, the cursor jumps between them, and Follow Audio can punch a setting on
// each one (hitKeys).

#include "core/Effects.h"

#include <QJsonObject>
#include <array>
#include <functional>
#include <vector>

struct Hit {
    TimeUs time = 0;
    float strength = 1; // 0..1: how hard, against the band's hard hits
    bool operator==(const Hit&) const = default;
};

struct MusicHits {
    enum Band { Kick, Snare, Hats };
    static constexpr int kBands = 3;
    std::array<std::vector<Hit>, kBands> bands; // each sorted by time, as heard
    bool onBeat = true; // used on the tempo map's 16ths or triplets where they're close (hitsInUse); the times above stay as heard

    bool empty() const;
    QJsonObject toJson() const; // {"kick": [[ms, strength %], ...], "snare": ..., "hats": ..., "onBeat": false if off}
    static MusicHits fromJson(const QJsonObject& o);
    bool operator==(const MusicHits&) const = default;
};
QString hitBandName(int band); // "Kick"
QString hitBandId(int band);   // "kick"

struct TempoMap;
// The hits as the timeline uses them (the ruler, snapping, Shift+[ ], Follow Audio): with onBeat and an active tempo map,
// each hit within 35 ms (a third of a step at fast tempos) of one of the map's 16ths moves onto it, else onto a triplet
// 16th (a sixth of a beat) the same way; the rest (swing, fills, a bass note between the beats) stay where they were
// heard. Two that land together: the harder.
MusicHits hitsInUse(const MusicHits& hits, const TempoMap& tempo);

struct ProjectSnapshot;
// Mixes the timeline's sound from `from` to `to` and finds its hits: kicks in the lows (35-150 Hz), snares and claps in
// the mids (1.2-5 kHz), hi-hats in the highs (7-16 kHz). `progress` gets 0..1 and can stop it (return false).
MusicHits scanHits(const ProjectSnapshot& snap, TimeUs from, TimeUs to, const std::function<bool(double)>& progress = {});

// The hits in one band's onset strengths (`flux`, a value every `step`, the first at `first`): peaks standing out from
// the music around them, at least `minGap` apart.
std::vector<Hit> pickHits(const std::vector<float>& flux, TimeUs first, TimeUs step, TimeUs minGap);

// Keyframes that punch a setting on each hit from `from` to `to`: `rest` between hits, `peak` on a hit (scaled by how
// hard it hits with `byStrength`), falling back to rest over `fall`. Times less `origin` (event FX: the event's start).
std::vector<Keyframe> hitKeys(const std::vector<Hit>& hits, TimeUs from, TimeUs to, TimeUs origin, double rest, double peak,
                              TimeUs fall, bool byStrength);
