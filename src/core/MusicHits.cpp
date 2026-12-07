#include "core/MusicHits.h"

#include "core/AudioMixer.h"
#include "core/Fft.h"
#include "core/Project.h"
#include "core/TempoMap.h"

#include <QJsonArray>
#include <QObject>
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

bool MusicHits::empty() const
{
    return std::all_of(bands.begin(), bands.end(), [](const auto& b) { return b.empty(); });
}

QString hitBandId(int band)
{
    static const char* ids[] = {"kick", "snare", "hats"};
    return QLatin1String(ids[std::clamp(band, 0, MusicHits::kBands - 1)]);
}

QString hitBandName(int band)
{
    switch (band) {
    case MusicHits::Kick: return QObject::tr("Kick");
    case MusicHits::Snare: return QObject::tr("Snare");
    default: return QObject::tr("Hi-hat");
    }
}

QJsonObject MusicHits::toJson() const
{
    QJsonObject o;
    for (int b = 0; b < kBands; ++b) {
        QJsonArray list;
        for (const Hit& h : bands[size_t(b)])
            list.append(QJsonArray{qint64(std::llround(double(h.time) / 1000.0)), int(std::lround(h.strength * 100))});
        if (!list.isEmpty())
            o[hitBandId(b)] = list;
    }
    if (!onBeat)
        o[QStringLiteral("onBeat")] = false;
    return o;
}

MusicHits MusicHits::fromJson(const QJsonObject& o)
{
    MusicHits h;
    h.onBeat = o[QStringLiteral("onBeat")].toBool(true);
    for (int b = 0; b < kBands; ++b) {
        for (const auto& v : o[hitBandId(b)].toArray()) {
            const QJsonArray a = v.toArray();
            if (a.size() >= 2)
                h.bands[size_t(b)].push_back({TimeUs(a[0].toDouble()) * 1000, float(std::clamp(a[1].toDouble() / 100.0, 0.0, 1.0))});
        }
        std::sort(h.bands[size_t(b)].begin(), h.bands[size_t(b)].end(), [](const Hit& x, const Hit& y) { return x.time < y.time; });
    }
    return h;
}

MusicHits hitsInUse(const MusicHits& hits, const TempoMap& tempo)
{
    if (!hits.onBeat || !tempo.active())
        return hits;
    MusicHits out = hits;
    for (auto& list : out.bands) {
        for (Hit& h : list) {
            const double beat = tempo.beatAt(h.time);
            for (int per : {4, 6}) { // (straight 16ths first, then the triplet ones: sixths of a beat, the 8th triplets among them)
                const double q = std::round(beat * per) / per;
                const TimeUs grid = tempo.timeAtBeat(q), step = std::abs(tempo.timeAtBeat(q + 1.0 / per) - grid);
                if (std::abs(grid - h.time) <= std::min<TimeUs>(35000, step / 3)) {
                    h.time = grid;
                    break;
                }
            }
        }
        std::stable_sort(list.begin(), list.end(), [](const Hit& x, const Hit& y) { return x.time < y.time; });
        std::vector<Hit> kept;
        for (const Hit& h : list)
            if (!kept.empty() && kept.back().time == h.time)
                kept.back().strength = std::max(kept.back().strength, h.strength);
            else
                kept.push_back(h);
        list = std::move(kept);
    }
    return out;
}

std::vector<Hit> pickHits(const std::vector<float>& flux, TimeUs first, TimeUs step, TimeUs minGap)
{
    std::vector<Hit> out;
    const int n = int(flux.size());
    if (n < 3 || step <= 0)
        return out;
    // The music around each moment: the mean over a quarter second either side.
    const int w = std::max(1, int(250000 / step)), g = std::max(1, int(minGap / step));
    std::vector<double> sum(size_t(n) + 1, 0.0);
    for (int i = 0; i < n; ++i)
        sum[size_t(i) + 1] = sum[size_t(i)] + flux[size_t(i)];
    std::vector<float> sorted(flux);
    std::nth_element(sorted.begin(), sorted.begin() + n * 95 / 100, sorted.end());
    const double floor = 0.15 * sorted[size_t(n * 95 / 100)];
    std::vector<std::pair<int, float>> peaks;
    for (int i = 0; i < n; ++i) {
        const float v = flux[size_t(i)];
        const int a = std::max(0, i - w), b = std::min(n, i + w + 1);
        const double mean = (sum[size_t(b)] - sum[size_t(a)]) / (b - a);
        if (v <= 1.4 * mean + floor)
            continue;
        bool top = true; // (the highest within the gap either side; the first of equals)
        for (int j = std::max(0, i - g); j <= std::min(n - 1, i + g) && top; ++j)
            top = j == i || flux[size_t(j)] < v || (flux[size_t(j)] == v && j > i);
        if (top)
            peaks.emplace_back(i, v);
    }
    if (peaks.empty())
        return out;
    // How hard: against the band's hard hits (the 90th percentile of the peaks).
    std::vector<float> values;
    for (const auto& pk : peaks)
        values.push_back(pk.second);
    std::nth_element(values.begin(), values.begin() + values.size() * 9 / 10, values.end());
    const double ref = std::max(1e-9, double(values[values.size() * 9 / 10]));
    for (const auto& [i, v] : peaks)
        if (const double s = std::min(1.0, v / ref); s >= 0.3) // (softer: the ring of a hit, not another)
            out.push_back({first + TimeUs(i) * step, float(s)});
    return out;
}

namespace {
// A second-order filter (RBJ cookbook), for the kick band's waveform.
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    Biquad(bool high, double freq, double rate)
    {
        const double w = 2 * std::numbers::pi * freq / rate, alpha = std::sin(w) / std::numbers::sqrt2, c = std::cos(w);
        const double a0 = 1 + alpha;
        b0 = (high ? (1 + c) / 2 : (1 - c) / 2) / a0;
        b1 = (high ? -(1 + c) : 1 - c) / a0;
        b2 = b0;
        a1 = -2 * c / a0;
        a2 = (1 - alpha) / a0;
    }
    double operator()(double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};
} // namespace

MusicHits scanHits(const ProjectSnapshot& snap, TimeUs from, TimeUs to, const std::function<bool(double)>& progress)
{
    MusicHits out;
    constexpr TimeUs kMaxScan = 4 * 3600 * kUsPerSecond;
    to = std::min({to, snap.timeline.duration(), from + kMaxScan});
    if (to <= from)
        return out;
    // Each band's onsets: how much louder its part of the spectrum gets from one 2048-sample
    // window to the next, 10 ms apart (as scanBeats, with a longer window for the kick's low notes).
    constexpr int kRate = 48000, kChunk = 4800, kHop = kRate / 100, kWindow = 2048;
    constexpr double kBin = double(kRate) / kWindow;
    const int lo[MusicHits::kBands] = {int(35 / kBin), int(1200 / kBin), int(7000 / kBin)};
    const int hi[MusicHits::kBands] = {int(150 / kBin) + 1, int(5000 / kBin) + 1, int(16000 / kBin) + 1};
    AudioMixer mixer(kRate);
    std::vector<float> buf(size_t(kChunk) * 2), wave(size_t(kWindow) + size_t(kChunk)), hann(kWindow);
    float before[MusicHits::kBands] = {0, 0, 0};
    // The kick band's waveform, its power every millisecond: the long window finds a kick but can't time it (a sustained
    // 808 dips where two notes meet and rises again tens of milliseconds late), so each kick is moved to where this rises
    // fastest (below).
    Biquad lowPass(false, 150, kRate), highPass(true, 35, kRate);
    std::vector<float> lowMs;
    double lowSum = 0;
    int lowCount = 0;
    std::vector<std::complex<float>> spectrum(kWindow);
    for (int i = 0; i < kWindow; ++i)
        hann[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * std::numbers::pi * i / kWindow));
    std::array<std::vector<float>, MusicHits::kBands> flux;
    const TimeUs firstAt = from + TimeUs((kHop - kWindow / 2) * 1e6 / kRate), step = kUsPerSecond / 100;
    const int64_t first = int64_t(double(from) * kRate / 1e6), last = int64_t(double(to) * kRate / 1e6);
    for (int64_t pos = first; pos < last; pos += kChunk) {
        const int n = int(std::min<int64_t>(kChunk, last - pos));
        std::fill(buf.begin(), buf.end(), 0.0f);
        mixer.mix(snap, pos, n, buf.data());
        for (int i = 0; i < n; ++i) {
            wave[size_t(kWindow + i)] = 0.5f * (buf[size_t(i) * 2] + buf[size_t(i) * 2 + 1]);
            const double low = highPass(lowPass(wave[size_t(kWindow + i)]));
            lowSum += low * low;
            if (++lowCount == kRate / 1000) {
                lowMs.push_back(float(lowSum / lowCount));
                lowSum = 0;
                lowCount = 0;
            }
        }
        for (int end = kHop; end <= n; end += kHop) {
            for (int i = 0; i < kWindow; ++i)
                spectrum[size_t(i)] = wave[size_t(end + i)] * hann[size_t(i)];
            fftInPlace(spectrum);
            // Each band's loudness (the root of its power) and how much it rose. Linear, not log: a snare's noise reaching
            // into the quiet lows is a big rise in log terms but next to nothing beside a kick.
            for (int b = 0; b < MusicHits::kBands; ++b) {
                double power = 0;
                for (int k = lo[b]; k < hi[b]; ++k)
                    power += std::norm(spectrum[size_t(k)]);
                const float level = float(std::sqrt(power / (hi[b] - lo[b])));
                flux[size_t(b)].push_back(std::max(0.0f, level - before[b]));
                before[b] = level;
            }
        }
        std::copy(wave.begin() + n, wave.begin() + n + kWindow, wave.begin());
        if (progress && !progress(double(pos - first) / double(last - first)))
            return {};
    }
    const TimeUs gaps[MusicHits::kBands] = {90000, 90000, 60000};
    for (int b = 0; b < MusicHits::kBands; ++b)
        out.bands[size_t(b)] = pickHits(flux[size_t(b)], firstAt, step, gaps[b]);
    // Each kick where its low band rises fastest (5 ms RMS, a millisecond apart) from 70 ms before it to 20 ms after.
    const int m = int(lowMs.size());
    std::vector<float> env(size_t(m), 0.0f);
    for (int j = 0; j < m; ++j) {
        double s = 0;
        int c = 0;
        for (int k = std::max(0, j - 2); k <= std::min(m - 1, j + 2); ++k, ++c)
            s += lowMs[size_t(k)];
        env[size_t(j)] = float(std::sqrt(s / c));
    }
    std::vector<Hit>& kicks = out.bands[MusicHits::Kick];
    for (Hit& h : kicks) {
        const int a = std::max(1, int((h.time - from) / 1000) - 70), z = std::min(m - 1, int((h.time - from) / 1000) + 20);
        int best = -1;
        for (int j = a; j <= z; ++j)
            if (best < 0 || env[size_t(j)] - env[size_t(j) - 1] > env[size_t(best)] - env[size_t(best) - 1])
                best = j;
        if (best > 0)
            h.time = from + TimeUs(best) * 1000;
    }
    std::sort(kicks.begin(), kicks.end(), [](const Hit& x, const Hit& y) { return x.time < y.time; });
    kicks.erase(std::unique(kicks.begin(), kicks.end(), [](const Hit& x, const Hit& y) { return y.time - x.time < 30000; }), kicks.end());
    return out;
}

std::vector<Keyframe> hitKeys(const std::vector<Hit>& hits, TimeUs from, TimeUs to, TimeUs origin, double rest, double peak,
                              TimeUs fall, bool byStrength)
{
    std::vector<Keyframe> keys;
    auto key = [&](TimeUs t, double v, Keyframe::Interp interp) {
        Keyframe k;
        k.time = t - origin;
        k.value = v;
        k.interp = interp;
        keys.push_back(k);
    };
    key(from, rest, Keyframe::Interp::Hold);
    fall = std::max<TimeUs>(fall, 10000);
    auto it = std::lower_bound(hits.begin(), hits.end(), from, [](const Hit& h, TimeUs t) { return h.time < t; });
    for (; it != hits.end() && it->time < to; ++it) {
        const TimeUs next = std::next(it) != hits.end() && std::next(it)->time < to ? std::next(it)->time : to;
        if (keys.back().time >= it->time - origin) // (a hit at the very start)
            keys.pop_back();
        key(it->time, rest + (peak - rest) * (byStrength ? it->strength : 1.0f), Keyframe::Interp::EaseOut);
        // Back to rest by the next hit at the latest (three quarters of the way there).
        const TimeUs back = std::min(it->time + fall, it->time + (next - it->time) * 3 / 4);
        if (back > it->time)
            key(back, rest, Keyframe::Interp::Hold);
    }
    return keys;
}
