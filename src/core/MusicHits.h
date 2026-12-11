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
    // Kicks, snares and claps, hi-hats, crash cymbals (bright and ringing on), and drops (the music coming back in big
    // after a quieter part: the moments for a big cut).
    enum Band { Kick, Snare, Hats, Crash, Drop };
    static constexpr int kBands = 5;
    std::array<std::vector<Hit>, kBands> bands; // each sorted by time, as heard
    bool onBeat = true; // used on the tempo map's 16ths or triplets where they're close (hitsInUse); the times above stay as heard
    // Where the off-beat eighths fall in a beat (0.5 straight; 0.67 a triplet shuffle): found with the tempo map
    // (swingOf), and hitsInUse puts hits on that swung grid.
    float swing = 0.5f;

    bool empty() const;
    QJsonObject toJson() const; // {"kick": [[ms, strength %], ...], "snare", "hats", "crash", "drop", "onBeat": false if off, "swing": %}
    static MusicHits fromJson(const QJsonObject& o);
    bool operator==(const MusicHits&) const = default;
};
QString hitBandName(int band); // "Kick"
QString hitBandId(int band);   // "kick"

// How readily each band's hits are found, 0..1 (higher: quieter ones too, and more false ones); 0.5 by default.
using HitSensitivity = std::array<double, MusicHits::kBands>;
constexpr HitSensitivity kDefaultHitSensitivity{0.5, 0.5, 0.5, 0.5, 0.5};

struct TempoMap;
// The hits as the timeline uses them (the ruler, snapping, Shift+[ ], Follow Audio): with onBeat and an active tempo map,
// each hit within 35 ms (a third of a step at fast tempos) of one of the map's 16ths (swung by `swing`) moves onto it,
// else onto a triplet 16th (a sixth of a beat) the same way; the rest (fills, a bass note between the beats) stay where
// they were heard. Two that land together: the harder. Drops stay as heard.
MusicHits hitsInUse(const MusicHits& hits, const TempoMap& tempo);
// The swing of the hits against the tempo map: where most off-beat eighths land in their beat, up to 0.72 (0.5 straight).
float swingOf(const MusicHits& hits, const TempoMap& tempo);

struct ProjectSnapshot;
// What listenForHits heard, every `step` from `first`: how much the kick's lows (35-150 Hz), the snare's mids
// (1.2-5 kHz) and the hats' highs (7-16 kHz) rise, the lows' pitch, the mids' and highs' loudness and the whole's
// (dB); and each of the three parts' power every millisecond from `from` (to time the hits). Kept, so the hits can be
// picked again at other sensitivities at once (Find Hits' sliders).
struct HitScan {
    TimeUs from = 0, first = 0, step = 10000;
    std::array<std::vector<float>, 3> rise, level, envelope;
    std::vector<float> pitch, loudness, noise; // (noise: how noisy the mids are, 0..1)
    bool empty() const { return rise[0].empty(); }
};
// Mixes the timeline's sound from `from` to `to` and listens for its hits. `progress` gets 0..1 and can stop it
// (return false: an empty scan).
HitScan listenForHits(const ProjectSnapshot& snap, TimeUs from, TimeUs to, const std::function<bool(double)>& progress = {});
// The hits in a scan: kicks (a low thump whose pitch falls, or with a click: not a bass note or a tom), snares and
// claps (a noisy burst in the mids, not only a hi-hat's highs reaching down), hi-hats (short, bright), crashes (bright
// and ringing on), each where its part rises fastest; drops (the sound at least 6 dB louder for two seconds than the
// four before, on its kick: 5 dB at sensitivity 0.5).
MusicHits pickHits(const HitScan& scan, const HitSensitivity& sensitivity = kDefaultHitSensitivity);
// listenForHits then pickHits.
MusicHits scanHits(const ProjectSnapshot& snap, TimeUs from, TimeUs to, const std::function<bool(double)>& progress = {});

// The hits in one band's onset strengths (`flux`, a value every `step`, the first at `first`): peaks standing out from
// the music around them, at least `minGap` apart; `sensitivity` as above.
std::vector<Hit> pickHits(const std::vector<float>& flux, TimeUs first, TimeUs step, TimeUs minGap, double sensitivity = 0.5);

// Keyframes that punch a setting on each hit from `from` to `to`: `rest` between hits, `peak` on a hit (scaled by how
// hard it hits with `byStrength`), falling back to rest over `fall`. Times less `origin` (event FX: the event's start).
std::vector<Keyframe> hitKeys(const std::vector<Hit>& hits, TimeUs from, TimeUs to, TimeUs origin, double rest, double peak,
                              TimeUs fall, bool byStrength);
