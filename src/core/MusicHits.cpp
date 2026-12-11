#include "core/MusicHits.h"
#include "core/PassFilter.h"

#include "core/AudioMixer.h"
#include "core/Fft.h"
#include "core/Project.h"
#include "core/TempoMap.h"

#include <QJsonArray>
#include <QObject>
#include <algorithm>
#include <limits>
#include <cstdio>
#include <cmath>
#include <complex>
#include <numbers>

bool MusicHits::empty() const
{
    return std::all_of(bands.begin(), bands.end(), [](const auto& b) { return b.empty(); });
}

QString hitBandId(int band)
{
    static const char* ids[] = {"kick", "snare", "hats", "crash", "drop"};
    return QLatin1String(ids[std::clamp(band, 0, MusicHits::kBands - 1)]);
}

QString hitBandName(int band)
{
    switch (band) {
    case MusicHits::Kick: return QObject::tr("Kick");
    case MusicHits::Snare: return QObject::tr("Snare");
    case MusicHits::Crash: return QObject::tr("Crash");
    case MusicHits::Drop: return QObject::tr("Drop");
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
    if (std::abs(swing - 0.5f) > 0.005f)
        o[QStringLiteral("swing")] = int(std::lround(swing * 100));
    return o;
}

MusicHits MusicHits::fromJson(const QJsonObject& o)
{
    MusicHits h;
    h.onBeat = o[QStringLiteral("onBeat")].toBool(true);
    h.swing = float(std::clamp(o[QStringLiteral("swing")].toDouble(50) / 100.0, 0.5, 0.8));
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
    const double sw = std::clamp(double(hits.swing), 0.5, 0.8);
    // A beat's 16ths: straight, or swung (the off-beat eighth at `sw`, each half of the beat in two).
    const double sixteenths[5] = {0, sw / 2, sw, sw + (1 - sw) / 2, 1};
    for (int b = 0; b < MusicHits::kBands; ++b) {
        if (b == MusicHits::Drop)
            continue;
        for (Hit& h : out.bands[size_t(b)]) {
            const double beat = tempo.beatAt(h.time), whole = std::floor(beat);
            // (the 16ths first, then the triplet ones: sixths of a beat, the 8th triplets among them)
            double best = 0;
            for (double q : sixteenths)
                if (std::abs(whole + q - beat) < std::abs(whole + best - beat))
                    best = q;
            const double t6 = std::round(beat * 6) / 6;
            const double grids[2][2] = {{whole + best, 0.25}, {t6, 1.0 / 6}};
            for (const auto& [q, per] : grids) {
                const TimeUs grid = tempo.timeAtBeat(q), step = std::abs(tempo.timeAtBeat(q + per) - grid);
                if (std::abs(grid - h.time) <= std::min<TimeUs>(35000, step / 3)) {
                    h.time = grid;
                    break;
                }
            }
        }
    }
    for (auto& list : out.bands) {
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

float swingOf(const MusicHits& hits, const TempoMap& tempo)
{
    if (!tempo.active())
        return 0.5f;
    std::vector<double> off;
    int all = 0;
    for (int b : {MusicHits::Kick, MusicHits::Snare, MusicHits::Hats})
        for (const Hit& h : hits.bands[size_t(b)]) {
            const double beat = tempo.beatAt(h.time), f = beat - std::floor(beat);
            ++all;
            if (f > 0.45 && f < 0.72) // (not 0.75: a straight 16th)
                off.push_back(f);
        }
    if (off.size() < 16 || off.size() * 10 < size_t(all))
        return 0.5f;
    std::nth_element(off.begin(), off.begin() + std::ptrdiff_t(off.size() / 2), off.end());
    const double m = off[off.size() / 2];
    return m < 0.56 ? 0.5f : float(m);
}

std::vector<Hit> pickHits(const std::vector<float>& flux, TimeUs first, TimeUs step, TimeUs minGap, double sensitivity)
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
    // (sensitivity 0.5: standing 1.4 times above the music around and at least 0.3 as hard as the hard hits; each 0.25
    // more halves... less asks 1.4 times more of both)
    const double ask = std::pow(2.0, (0.5 - std::clamp(sensitivity, 0.0, 1.0)) * 2);
    std::vector<std::pair<int, float>> peaks;
    std::vector<float> values; // (the peaks as found by default: what "hard" is measured against)
    for (int i = 0; i < n; ++i) {
        const float v = flux[size_t(i)];
        const int a = std::max(0, i - w), b = std::min(n, i + w + 1);
        const double mean = (sum[size_t(b)] - sum[size_t(a)]) / (b - a);
        if (v <= std::min(1.0, ask) * 1.4 * mean + floor)
            continue;
        bool top = true; // (the highest within the gap either side; the first of equals)
        for (int j = std::max(0, i - g); j <= std::min(n - 1, i + g) && top; ++j)
            top = j == i || flux[size_t(j)] < v || (flux[size_t(j)] == v && j > i);
        if (!top)
            continue;
        if (v > 1.4 * mean + floor)
            values.push_back(v);
        if (v > ask * 1.4 * mean + floor)
            peaks.emplace_back(i, v);
    }
    if (peaks.empty())
        return out;
    // How hard: against the band's hard hits (the 90th percentile of the peaks).
    if (values.empty())
        for (const auto& pk : peaks)
            values.push_back(pk.second);
    std::nth_element(values.begin(), values.begin() + values.size() * 9 / 10, values.end());
    const double ref = std::max(1e-9, double(values[values.size() * 9 / 10]));
    for (const auto& [i, v] : peaks)
        if (const double s = std::min(1.0, v / ref); s >= 0.3 * ask) // (softer: the ring of a hit, not another)
            out.push_back({first + TimeUs(i) * step, float(s)});
    return out;
}

HitScan listenForHits(const ProjectSnapshot& snap, TimeUs from, TimeUs to, const std::function<bool(double)>& progress)
{
    HitScan out;
    constexpr TimeUs kMaxScan = 4 * 3600 * kUsPerSecond;
    to = std::min({to, snap.timeline.duration(), from + kMaxScan});
    if (to <= from)
        return out;
    // Each band's onsets: how much louder its part of the spectrum gets from one 2048-sample window to the next, 10 ms
    // apart (as scanBeats, with a longer window for the kick's low notes).
    constexpr int kRate = 48000, kChunk = 4800, kHop = kRate / 100, kWindow = 2048;
    constexpr double kBin = double(kRate) / kWindow;
    const int lo[3] = {int(35 / kBin), int(1200 / kBin), int(7000 / kBin)};
    const int hi[3] = {int(150 / kBin) + 1, int(5000 / kBin) + 1, int(16000 / kBin) + 1};
    const int pitchBins[2] = {1, int(250 / kBin) + 1};
    AudioMixer mixer(kRate);
    std::vector<float> buf(size_t(kChunk) * 2), wave(size_t(kWindow) + size_t(kChunk)), hann(kWindow);
    float before[3] = {0, 0, 0};
    // Each part's waveform, its power every millisecond: the long window finds a hit but can't time it (a sustained 808
    // dips where two notes meet and rises again tens of milliseconds late), so each is moved to where this rises fastest.
    PassFilter filters[3][2] = {{PassFilter(false, 150, kRate), PassFilter(true, 35, kRate)},
                                {PassFilter(false, 5000, kRate), PassFilter(true, 1200, kRate)},
                                {PassFilter(false, 16000, kRate), PassFilter(true, 7000, kRate)}};
    double power[3] = {0, 0, 0};
    int count = 0;
    std::vector<std::complex<float>> spectrum(kWindow);
    for (int i = 0; i < kWindow; ++i)
        hann[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * std::numbers::pi * i / kWindow));
    out.from = from;
    out.first = from + TimeUs((kHop - kWindow / 2) * 1e6 / kRate);
    out.step = kUsPerSecond / 100;
    const int64_t first = int64_t(double(from) * kRate / 1e6), last = int64_t(double(to) * kRate / 1e6);
    for (int64_t pos = first; pos < last; pos += kChunk) {
        const int n = int(std::min<int64_t>(kChunk, last - pos));
        std::fill(buf.begin(), buf.end(), 0.0f);
        mixer.mix(snap, pos, n, buf.data());
        for (int i = 0; i < n; ++i) {
            const double x = 0.5f * (buf[size_t(i) * 2] + buf[size_t(i) * 2 + 1]);
            wave[size_t(kWindow + i)] = float(x);
            for (int b = 0; b < 3; ++b) {
                const double y = filters[b][1](filters[b][0](x));
                power[b] += y * y;
            }
            if (++count == kRate / 1000) {
                for (int b = 0; b < 3; ++b) {
                    out.envelope[size_t(b)].push_back(float(power[b] / count));
                    power[b] = 0;
                }
                count = 0;
            }
        }
        for (int end = kHop; end <= n; end += kHop) {
            for (int i = 0; i < kWindow; ++i)
                spectrum[size_t(i)] = wave[size_t(end + i)] * hann[size_t(i)];
            fftInPlace(spectrum);
            // Each band's loudness (the root of its power) and how much it rose. Linear, not log: a snare's noise reaching
            // into the quiet lows is a big rise in log terms but next to nothing beside a kick.
            for (int b = 0; b < 3; ++b) {
                double p = 0;
                for (int k = lo[b]; k < hi[b]; ++k)
                    p += std::norm(spectrum[size_t(k)]);
                const float level = float(std::sqrt(p / (hi[b] - lo[b])));
                out.rise[size_t(b)].push_back(std::max(0.0f, level - before[b]));
                out.level[size_t(b)].push_back(level);
                before[b] = level;
            }
            // (the mids' flatness: the geometric mean of their power over the mean; noise near 1, notes near 0)
            double logSum = 0, linSum = 0;
            for (int k = lo[1]; k < hi[1]; ++k) {
                const double pw = std::norm(spectrum[size_t(k)]) + 1e-20;
                logSum += std::log(pw);
                linSum += pw;
            }
            out.noise.push_back(float(std::exp(logSum / (hi[1] - lo[1])) / (linSum / (hi[1] - lo[1]))));
            double weighted = 0, total = 0, all = 0;
            for (int k = pitchBins[0]; k < pitchBins[1]; ++k) {
                weighted += k * std::norm(spectrum[size_t(k)]);
                total += std::norm(spectrum[size_t(k)]);
            }
            for (int k = 1; k < kWindow / 2; ++k)
                all += std::norm(spectrum[size_t(k)]);
            out.pitch.push_back(total > 0 ? float(weighted / total * kBin) : 0.0f);
            out.loudness.push_back(float(10 * std::log10(all / kWindow + 1e-10)));
        }
        std::copy(wave.begin() + n, wave.begin() + n + kWindow, wave.begin());
        if (progress && !progress(double(pos - first) / double(last - first)))
            return {};
    }
    return out;
}

MusicHits pickHits(const HitScan& scan, const HitSensitivity& sensitivity)
{
    MusicHits out;
    if (scan.empty())
        return out;
    const int n = int(scan.rise[0].size());
    auto frame = [&](TimeUs t) { return std::clamp(int((t - scan.first + scan.step / 2) / scan.step), 0, n - 1); };
    auto at = [&](const std::vector<float>& v, int i) { return v[size_t(std::clamp(i, 0, int(v.size()) - 1))]; };
    // Each hit where its part rises fastest (its power over 5 ms, a millisecond apart) from `before` ms to `after` ms.
    // (the kick's power over 11 ms: a low note's power ripples twice a cycle, an 808's every 11 ms or so, and each
    // ripple would look like a hit starting)
    auto time = [&](std::vector<Hit>& hits, int part, int before, int after) {
        const std::vector<float>& ms = scan.envelope[size_t(part)];
        const int m = int(ms.size()), half = part == 0 ? 5 : 2;
        std::vector<float> env(size_t(m), 0.0f);
        for (int j = 0; j < m; ++j) {
            double s = 0;
            int c = 0;
            for (int k = std::max(0, j - half); k <= std::min(m - 1, j + half); ++k, ++c)
                s += ms[size_t(k)];
            env[size_t(j)] = float(std::sqrt(s / c));
        }
        for (Hit& h : hits) {
            const int a = std::max(1, int((h.time - scan.from) / 1000) - before), z = std::min(m - 1, int((h.time - scan.from) / 1000) + after);
            int best = -1;
            for (int j = a; j <= z; ++j)
                if (best < 0 || env[size_t(j)] - env[size_t(j) - 1] > env[size_t(best)] - env[size_t(best) - 1])
                    best = j;
            if (best > 0)
                h.time = scan.from + TimeUs(best) * 1000;
        }
        std::sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) { return x.time < y.time; });
        hits.erase(std::unique(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) { return y.time - x.time < 30000; }), hits.end());
    };
    // Kicks: the lows' pitch falls (a kick's sweep): not a bass note or a tom.
    for (const Hit& h : pickHits(scan.rise[0], scan.first, scan.step, 90000, sensitivity[MusicHits::Kick])) {
        const int i = frame(h.time);
        const float p0 = std::max({at(scan.pitch, i), at(scan.pitch, i + 1)}), p1 = at(scan.pitch, i + 4);
        const bool falls = p0 > 0 && p1 > 0 && p1 < 0.88f * p0;
        if (falls)
            out.bands[MusicHits::Kick].push_back(h);
    }
    // Snares and claps: a noisy burst (not a note: a pluck, a stab) whose mids rise at least half as much as the highs
    // (a hi-hat's noise is mostly highs).
    for (const Hit& h : pickHits(scan.rise[1], scan.first, scan.step, 90000, sensitivity[MusicHits::Snare])) {
        const int i = frame(h.time);
        const float mid = std::max(at(scan.rise[1], i), at(scan.rise[1], i + 1)), high = std::max(at(scan.rise[2], i), at(scan.rise[2], i + 1));
        const float noise = std::max({at(scan.noise, i), at(scan.noise, i + 1), at(scan.noise, i + 2)});
        if (mid >= 0.5f * high && noise > 0.25f)
            out.bands[MusicHits::Snare].push_back(h);
    }
    // The highs: hi-hats (open ones too) die away, a crash rings on: the quietest the highs get from 0.2 to 0.7 s
    // after it (hits between come and go; a crash holds the floor up) twice the usual level of the half second before.
    const std::vector<float>& L = scan.loudness;
    std::vector<float> sorted(L);
    std::nth_element(sorted.begin(), sorted.begin() + n / 2, sorted.end());
    const double median = sorted[size_t(n / 2)];
    int heard = 0; // (where the sound starts: nothing rings out of the silence before it, and drops are 4 s on)
    while (heard < n && L[size_t(heard)] < median - 20)
        ++heard;
    auto rings = [&](const Hit& h) {
        const int i = frame(h.time);
        if (i - 55 < heard)
            return false;
        float floorAfter = std::numeric_limits<float>::max();
        for (int k = 20; k < 70; ++k)
            floorAfter = std::min(floorAfter, at(scan.level[2], i + k));
        std::vector<float> prior;
        for (int k = 5; k < 55; ++k)
            prior.push_back(at(scan.level[2], i - k));
        std::nth_element(prior.begin(), prior.begin() + std::ptrdiff_t(prior.size() / 2), prior.end());
        return floorAfter > 2.0f * prior[prior.size() / 2] + 1e-9f;
    };
    // (from the highs' rise less the mids': a snare's noise rises in both, a cymbal's mostly in the highs)
    std::vector<float> bright(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
        bright[size_t(i)] = std::max(0.0f, scan.rise[2][size_t(i)] - 1.5f * scan.rise[1][size_t(i)]);
    for (const Hit& h : pickHits(bright, scan.first, scan.step, 60000, sensitivity[MusicHits::Hats]))
        if (!rings(h))
            out.bands[MusicHits::Hats].push_back(h);
    for (const Hit& h : pickHits(bright, scan.first, scan.step, 300000, sensitivity[MusicHits::Crash]))
        if (rings(h))
            out.bands[MusicHits::Crash].push_back(h);
    time(out.bands[MusicHits::Kick], 0, 70, 20);
    time(out.bands[MusicHits::Snare], 1, 40, 15);
    time(out.bands[MusicHits::Hats], 2, 30, 10);
    time(out.bands[MusicHits::Crash], 2, 30, 10);
    // Drops: the two seconds from here louder than the four before by at least 6 dB (sensitivity 0.5), and loud for
    // the song; the biggest within 8 seconds, on the kick (or crash) there.
    std::vector<double> sum(size_t(n) + 1, 0.0);
    for (int i = 0; i < n; ++i)
        sum[size_t(i) + 1] = sum[size_t(i)] + L[size_t(i)];
    const double need = 5 * std::pow(2.0, (0.5 - std::clamp(sensitivity[MusicHits::Drop], 0.0, 1.0)) * 2);
    std::vector<double> jump(size_t(n), 0.0);
    for (int i = heard + 400; i + 200 <= n; ++i) {
        const double after = (sum[size_t(i) + 200] - sum[size_t(i)]) / 200, prior = (sum[size_t(i)] - sum[size_t(i) - 400]) / 400;
        if (after >= median - 3)
            jump[size_t(i)] = after - prior;
    }
    for (int i = 0; i < n; ++i) {
        if (jump[size_t(i)] < need)
            continue;
        bool top = true;
        for (int j = std::max(0, i - 800); j <= std::min(n - 1, i + 800) && top; ++j)
            top = j == i || jump[size_t(j)] < jump[size_t(i)] || (jump[size_t(j)] == jump[size_t(i)] && j > i);
        if (!top)
            continue;
        Hit d{scan.first + TimeUs(i) * scan.step, float(std::min(1.0, jump[size_t(i)] / 12))};
        TimeUs best = -1;
        for (int b : {MusicHits::Kick, MusicHits::Crash})
            for (const Hit& h : out.bands[size_t(b)])
                if (std::abs(h.time - d.time) <= 150000 && (best < 0 || std::abs(h.time - d.time) < std::abs(best - d.time)))
                    best = h.time;
        if (best >= 0)
            d.time = best;
        out.bands[MusicHits::Drop].push_back(d);
    }
    return out;
}

MusicHits scanHits(const ProjectSnapshot& snap, TimeUs from, TimeUs to, const std::function<bool(double)>& progress)
{
    return pickHits(listenForHits(snap, from, to, progress));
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
