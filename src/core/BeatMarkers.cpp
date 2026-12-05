#include "core/BeatMarkers.h"

#include "core/AudioMixer.h"
#include "core/Fft.h"
#include "core/TimelineOps.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

BeatScan scanBeats(const ProjectSnapshot& snap, TimeUs from, TimeUs to, const std::set<int>& onlyClips, const BeatSettings& settings,
                   const std::function<bool(double)>& progress)
{
    BeatScan out;
    if (to <= from)
        return out;
    // Just the chosen events' sound (other audio events left out), or the whole mix.
    ProjectSnapshot s = snap;
    if (!onlyClips.empty())
        for (Track& t : s.timeline.tracks)
            if (t.type == TrackType::Audio) {
                std::erase_if(t.clips, [&](const Clip& c) { return !onlyClips.count(c.id); });
                t.muted = false;
                t.solo = false;
            }
    // Nothing to hear after the last audio event; and at most kMaxScan at a time
    // (an event far out on the timeline would otherwise mean hours of mixing).
    constexpr TimeUs kMaxScan = 4 * 3600 * kUsPerSecond;
    to = std::min({to, s.timeline.soundEnd(), from + kMaxScan});
    if (to <= from)
        return out;
    constexpr int kRate = 48000, kChunk = 4800;
    AudioMixer mixer(kRate);
    BeatTracker tracker(kRate);
    BeatSettings bs = settings;
    bs.locked = true;
    bs.latencyMs = 0;
    tracker.setSettings(bs);
    std::vector<float> buf(size_t(kChunk) * 2);
    const int64_t first = int64_t(double(from) * kRate / 1e6), last = int64_t(double(to) * kRate / 1e6);
    std::vector<double> locked; // beats of the tempo grid (seconds)
    double heard = -1;          // when the sound starts (seconds): no beats in the silence before it
    // The onsets: how much louder the spectrum gets (log magnitudes, summed rises) from one 1024-sample window to
    // the next, a hop apart; each at its window's middle.
    constexpr int kHop = kRate / BeatScan::kOnsetRate, kWindow = 1024;
    std::vector<float> wave(size_t(kWindow) + size_t(kChunk)), hann(kWindow), mags(kWindow / 2, 0.0f);
    std::vector<std::complex<float>> spectrum(kWindow);
    for (int i = 0; i < kWindow; ++i)
        hann[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * std::numbers::pi * i / kWindow));
    out.onsetsFrom = from + TimeUs((kHop - kWindow / 2) * 1e6 / kRate);
    for (int64_t pos = first; pos < last; pos += kChunk) {
        const int n = int(std::min<int64_t>(kChunk, last - pos));
        std::fill(buf.begin(), buf.end(), 0.0f);
        mixer.mix(s, pos, n, buf.data());
        for (int i = 0; heard < 0 && i < n; ++i)
            if (std::max(std::abs(buf[size_t(i) * 2]), std::abs(buf[size_t(i) * 2 + 1])) > 0.01f) // (-40 dB)
                heard = double(pos + i) / kRate;
        for (int i = 0; i < n; ++i)
            wave[size_t(kWindow + i)] = 0.5f * (buf[size_t(i) * 2] + buf[size_t(i) * 2 + 1]);
        for (int end = kHop; end <= n; end += kHop) { // (wave holds the last window's worth before this chunk, then it)
            for (int i = 0; i < kWindow; ++i)
                spectrum[size_t(i)] = wave[size_t(end + i)] * hann[size_t(i)];
            fftInPlace(spectrum);
            float flux = 0;
            for (int k = 1; k < kWindow / 2; ++k) {
                const float mag = std::log1p(10 * std::abs(spectrum[size_t(k)]));
                flux += std::max(0.0f, mag - mags[size_t(k)]);
                mags[size_t(k)] = mag;
            }
            out.onsets.push_back(flux);
        }
        std::copy(wave.begin() + n, wave.begin() + n + kWindow, wave.begin());
        const bool hadTempo = tracker.bpm() > 0;
        tracker.process(buf.data(), n, double(pos) / kRate);
        for (double b : tracker.takeBeats())
            if (hadTempo) // (before the tempo is found it reports every hit)
                locked.push_back(b);
        if (progress && !progress(double(pos - first) / double(last - first)))
            return out;
    }
    out.bpm = tracker.bpm();
    out.confidence = tracker.confidence();
    out.heard = TimeUs(std::llround(std::max(0.0, heard) * 1e6));
    if (locked.empty() || out.bpm <= 0)
        return out;
    // The tracker needs a few seconds to find the tempo: carry the grid back to the start, or to where the sound starts
    // (less a little: a beat lands a moment before its hit is loud).
    const double period = 60.0 / out.bpm, start = std::max(double(from) / 1e6, heard - period / 4);
    std::vector<double> beats;
    for (double b = locked.front() - period; b >= start - 1e-6; b -= period)
        beats.push_back(b);
    std::reverse(beats.begin(), beats.end());
    beats.insert(beats.end(), locked.begin(), locked.end());
    for (double b : beats)
        if (b >= start - 1e-6 && b < double(to) / 1e6)
            out.beats.push_back(TimeUs(std::llround(b * 1e6)));
    return out;
}

TempoMap tempoFromScan(const BeatScan& scan, int beatsPerBar)
{
    TempoMap m = tempoFromBeats(scan.beats, beatsPerBar);
    const std::vector<float>& e = scan.onsets;
    constexpr double rate = BeatScan::kOnsetRate;
    if (m.empty() || e.size() < size_t(4 * rate))
        return m;
    const double from = double(scan.onsetsFrom) / 1e6, end = from + double(e.size()) / rate;
    // A stretch's onsets against a comb at each tempo within 2% of `length` (a beat a turn): the hits line up best
    // at the music's tempo (`strength`), and their angle there is where its beats fall.
    struct Fit {
        double strength = 0, length = 0, angle = 0;
    };
    auto fit = [&](double a, double b, double length) {
        Fit best{0, length, 0};
        const size_t i0 = size_t(std::clamp((a - from) * rate, 0.0, double(e.size())));
        const size_t i1 = size_t(std::clamp((b - from) * rate, 0.0, double(e.size())));
        if (i1 < i0 + size_t(2 * rate))
            return best; // (too short to tell)
        double mean = 0;
        for (size_t i = i0; i < i1; ++i)
            mean += e[i];
        mean /= double(i1 - i0);
        for (int step = -100; step <= 100; ++step) {
            const double p = length * (1 + step * 0.0002);
            const std::complex<double> turn = std::polar(1.0, 2 * std::numbers::pi / (p * rate));
            std::complex<double> z = std::polar(1.0, 2 * std::numbers::pi * (from + double(i0) / rate) / p), sum = 0;
            for (size_t i = i0; i < i1; ++i, z *= turn)
                sum += (double(e[i]) - mean) * z;
            if (std::abs(sum) > best.strength)
                best = {std::abs(sum), p, std::arg(sum)};
        }
        return best;
    };
    // The beats' stretches, fitted; two next to each other become one where one tempo fits both about as well
    // (a tracker's stray stretch, or a tempo that didn't really change).
    std::vector<double> t;
    std::vector<Fit> fits;
    for (const TempoPoint& p : m.points)
        t.push_back(double(p.time) / 1e6);
    auto until = [&](size_t k) { return k + 1 < t.size() ? t[k + 1] : end; };
    for (size_t k = 0; k < t.size(); ++k)
        fits.push_back(fit(t[k], until(k), 60.0 / m.points[k].bpm));
    for (size_t k = 0; k + 1 < t.size();) {
        const bool longer = until(k + 1) - t[k + 1] > t[k + 1] - t[k];
        const Fit both = fit(t[k], until(k + 1), fits[k + (longer ? 1 : 0)].length);
        if (both.strength < 0.9 * (fits[k].strength + fits[k + 1].strength)) {
            ++k;
            continue;
        }
        fits[k] = both;
        t.erase(t.begin() + std::ptrdiff_t(k + 1));
        fits.erase(fits.begin() + std::ptrdiff_t(k + 1));
    }
    // Each starts on the hits, at the beat nearest the beats' start (bar 1 not before the sound starts); each point
    // is held for a whole number of its beats.
    for (size_t k = 0; k < t.size(); ++k) {
        const Fit& f = fits[k];
        if (f.strength <= 0)
            continue;
        double first = t[k] + std::remainder(f.angle / (2 * std::numbers::pi) * f.length - t[k], f.length);
        if (k == 0)
            while (first < double(scan.heard) / 1e6 - f.length / 4)
                first += f.length;
        if (k == 0 || first > t[k - 1] + f.length)
            t[k] = first;
    }
    std::vector<TempoPoint> points;
    for (size_t k = 0; k < t.size(); ++k) {
        const double length = fits[k].length;
        const double beats = k + 1 < t.size() ? std::max(1.0, std::round((t[k + 1] - t[k]) / length)) : 0;
        points.push_back({TimeUs(std::llround(t[k] * 1e6)), beats > 0 ? 60.0 * beats / (t[k + 1] - t[k]) : 60.0 / length, false});
    }
    m.points = points;
    m.tidy();
    return m;
}

int addBeatMarkers(Timeline& tl, const std::vector<TimeUs>& beats, int every, bool replace, TimeUs from, TimeUs to)
{
    every = std::max(1, every);
    if (replace)
        std::erase_if(tl.markers, [&](const Marker& m) { return !m.isRegion() && m.time >= from && m.time < to; });
    int added = 0;
    for (size_t i = 0; i < beats.size(); i += size_t(every)) {
        Marker m;
        m.id = tl.allocId();
        m.time = beats[i];
        const bool bar = i % 4 == 0;
        if (bar)
            m.name = QString::number(i / 4 + 1); // bar numbers
        m.color = bar ? 1 : 4;
        tl.markers.push_back(m);
        ++added;
    }
    tl.sortMarkers();
    return added;
}

namespace ops {

std::vector<int> beatMontage(Timeline& tl, const std::vector<std::shared_ptr<const MediaItem>>& media, const std::vector<TimeUs>& cuts,
                             bool shuffle, uint32_t seed)
{
    std::vector<int> ids;
    std::vector<std::shared_ptr<const MediaItem>> usable;
    for (const auto& m : media)
        if (m && m->info.hasVideo())
            usable.push_back(m);
    if (usable.empty() || cuts.size() < 2)
        return ids;
    const int index = addTrack(tl, TrackType::Video, 0); // on top
    if (index < 0 || index >= int(tl.tracks.size()))
        return ids;
    Track* t = &tl.tracks[size_t(index)];
    t->name = QStringLiteral("Beat montage");
    std::mt19937 rng(seed);
    std::vector<size_t> order(usable.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    for (size_t i = 0; i + 1 < cuts.size(); ++i) {
        if (shuffle && i % order.size() == 0)
            std::shuffle(order.begin(), order.end(), rng);
        const auto& m = usable[order[i % order.size()]];
        const TimeUs length = cuts[i + 1] - cuts[i];
        if (length <= 0)
            continue;
        Clip c;
        c.id = tl.allocId();
        c.mediaId = m->id;
        c.streamIndex = m->info.video.front().index;
        c.start = cuts[i];
        c.length = length;
        // A random part of the file: of its marked part, when it has one (Mark In / Out in Project Media).
        const bool marked = m->markOut > m->markIn;
        const TimeUs from = marked ? m->markIn : 0, to = marked ? std::min(m->markOut, m->info.duration) : m->info.duration;
        if (!m->info.isStill && to - from > length)
            c.sourceIn = from + TimeUs(std::uniform_int_distribution<int64_t>(0, to - from - length)(rng));
        else if (!m->info.isStill) {
            c.sourceIn = from;
            c.length = std::max<TimeUs>(1, std::min(length, to - from));
        }
        t->clips.push_back(c);
        ids.push_back(c.id);
    }
    tl.sortClips();
    return ids;
}

std::vector<int> splitAtMarkers(Timeline& tl, const std::set<int>& ids)
{
    std::vector<int> pieces;
    std::set<int> current = ids;
    for (const Marker& m : tl.markers) {
        std::set<int> hit;
        for (const Track& t : tl.tracks)
            for (const Clip& c : t.clips)
                if (current.count(c.id) && m.time > c.start && m.time < c.end())
                    hit.insert(c.id);
        if (hit.empty())
            continue;
        for (int id : splitClips(tl, hit, m.time)) { // the new right-hand pieces carry on being split
            current.insert(id);
            pieces.push_back(id);
        }
    }
    return pieces;
}

} // namespace ops
