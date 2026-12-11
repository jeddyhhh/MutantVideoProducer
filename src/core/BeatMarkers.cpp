#include "core/BeatMarkers.h"

#include "core/AudioMixer.h"
#include "core/Fft.h"
#include "core/PassFilter.h"
#include "core/TimelineOps.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace {
// Each value less the mean of the `half` values either side (never below 0), scaled so the whole averages 1.
std::vector<float> standOut(const std::vector<float>& v, int half)
{
    const int n = int(v.size());
    std::vector<double> sum(size_t(n) + 1, 0.0);
    for (int i = 0; i < n; ++i)
        sum[size_t(i) + 1] = sum[size_t(i)] + v[size_t(i)];
    std::vector<float> out(size_t(n), 0.0f);
    double total = 0;
    for (int i = 0; i < n; ++i) {
        const int a = std::max(0, i - half), b = std::min(n, i + half + 1);
        out[size_t(i)] = float(std::max(0.0, v[size_t(i)] - (sum[size_t(b)] - sum[size_t(a)]) / (b - a)));
        total += out[size_t(i)];
    }
    const double mean = total / std::max(1, n);
    if (mean > 0)
        for (float& x : out)
            x = float(x / mean);
    return out;
}

// The strongest of `v` within `r` frames of `at`.
float peakNear(const std::vector<float>& v, double at, int r)
{
    float best = 0;
    for (int i = std::max(0, int(std::lround(at)) - r); i <= std::min(int(v.size()) - 1, int(std::lround(at)) + r); ++i)
        best = std::max(best, v[size_t(i)]);
    return best;
}

// The beats of a whole song at once (not as it plays, like BeatTracker, which needs a few seconds to find the tempo):
// the onsets (`e`, kOnsetRate a second) give each 8-second stretch's tempo (how well the onsets repeat at each beat
// length, and at two and four of them), a path through those keeps the tempo steady unless the music clearly
// changes it, and dynamic programming then picks the beats: on strong onsets, a beat length apart (the path's) give
// or take a little (Ellis 2007). `factor` scales the tempo path (the octave, chosen by the caller). Frames; and the
// path's tempo (BPM) each frame.
struct Tracked {
    std::vector<double> beats; // frames (fractions: each on its onset's peak)
    std::vector<double> bpm;   // the path's tempo at each frame
    double confidence = 0;
};

Tracked trackBeats(const std::vector<float>& e, double minBpm, double maxBpm, const std::vector<double>* path = nullptr)
{
    constexpr double rate = BeatScan::kOnsetRate;
    Tracked out;
    const int n = int(e.size());
    if (n < int(3 * rate))
        return out;
    if (path) {
        out.bpm = *path;
    } else {
        // Tempi half a percent apart across the range; each window's scores, then the steadiest strong path.
        std::vector<double> tempi;
        for (double t = minBpm; t <= maxBpm * 1.0001; t *= 1.005)
            tempi.push_back(t);
        const int states = int(tempi.size()), window = int(8 * rate), hop = int(rate);
        const int maxLag = int(std::ceil(4 * 60 * rate / minBpm)) + 2;
        std::vector<std::vector<float>> score;
        std::vector<double> centre, ratio;
        for (int w0 = 0; w0 == 0 || w0 + window <= n; w0 += hop) {
            const int w1 = std::min(n, w0 + window);
            std::vector<double> ac(size_t(maxLag) + 1, 0.0);
            for (int lag = 1; lag <= maxLag; ++lag)
                for (int i = w0; i + lag < w1; ++i)
                    ac[size_t(lag)] += double(e[size_t(i)]) * e[size_t(i + lag)];
            auto at = [&](double lag) {
                const int a = int(lag);
                if (a + 1 > maxLag)
                    return 0.0;
                return ac[size_t(a)] + (ac[size_t(a) + 1] - ac[size_t(a)]) * (lag - a);
            };
            std::vector<float> sc(static_cast<size_t>(states));
            double best = 0, sum = 0;
            for (int k = 0; k < states; ++k) {
                const double lag = 60 * rate / tempi[size_t(k)];
                // (its beat, its eighths, two and four beats; a mild leaning to 80-160 BPM, where most music is counted)
                const double octave = std::log2(tempi[size_t(k)] / 115) / 1.5;
                const double v = (at(lag) + 0.5 * at(lag / 2) + 0.5 * at(2 * lag) + 0.25 * at(4 * lag)) * std::exp(-0.5 * octave * octave);
                sc[size_t(k)] = float(v);
                best = std::max(best, v);
                sum += v;
            }
            ratio.push_back(best > 0 ? best / (sum / states) : 1);
            for (float& v : sc)
                v = best > 0 ? float(v / best) : 0.0f;
            score.push_back(std::move(sc));
            centre.push_back((w0 + w1) / 2.0);
            if (w1 == n)
                break;
        }
        // The path: each step to another tempo costs (a big jump more, up to a whole window's score).
        const int windows = int(score.size());
        std::vector<std::vector<int>> back(size_t(windows), std::vector<int>(size_t(states), 0));
        std::vector<double> total(score[0].begin(), score[0].end()), next(static_cast<size_t>(states));
        for (int w = 1; w < windows; ++w) {
            const int top = int(std::max_element(total.begin(), total.end()) - total.begin());
            for (int k = 0; k < states; ++k) {
                // (nearby tempi cost a little a step; any other, a whole window's score: a new song)
                double best = total[size_t(top)] - 1.0;
                int from = top;
                for (int j = std::max(0, k - 40); j <= std::min(states - 1, k + 40); ++j) {
                    const double v = total[size_t(j)] - std::min(1.0, 0.04 * std::abs(j - k));
                    if (v > best)
                        best = v, from = j;
                }
                next[size_t(k)] = best + score[size_t(w)][size_t(k)];
                back[size_t(w)][size_t(k)] = from;
            }
            total = next;
        }
        std::vector<int> chosen(static_cast<size_t>(windows));
        chosen.back() = int(std::max_element(total.begin(), total.end()) - total.begin());
        for (int w = windows - 1; w > 0; --w)
            chosen[size_t(w) - 1] = back[size_t(w)][size_t(chosen[size_t(w)])];
        double sure = 0;
        for (double r : ratio)
            sure += r;
        out.confidence = std::clamp((sure / windows - 1) / 2, 0.0, 1.0);
        // The tempi are half a percent apart: each stretch the path holds one is fitted finely (a hundredth of a
        // percent) to its onsets, or the beats drift off the music (141 for a 140.7 song is a beat out in 2 minutes).
        std::vector<double> fitted(static_cast<size_t>(windows));
        for (int a = 0; a < windows;) {
            int b = a;
            while (b + 1 < windows && chosen[size_t(b) + 1] == chosen[size_t(a)])
                ++b;
            const double lag = 60 * rate / tempi[size_t(chosen[size_t(a)])];
            double bestLag = lag, best = -1;
            const int i0 = std::clamp(int(centre[size_t(a)]) - window / 2, 0, n), i1 = std::clamp(int(centre[size_t(b)]) + window / 2, 0, n);
            // (the onsets less their mean against the beat, its eighths and its sixteenths together: the hats and
            // snares lock in where a kick pattern alone might not; at the edge of the search, no fit: kept)
            if (i1 - i0 >= window) {
                double mean = 0;
                for (int i = i0; i < i1; ++i)
                    mean += e[size_t(i)];
                mean /= i1 - i0;
                int bestStep = 0;
                for (int step = -40; step <= 40; ++step) {
                    const double p = lag * (1 + step * 0.0001);
                    double v = 0;
                    for (int harmonic : {1, 2, 4}) {
                        const std::complex<double> turn = std::polar(1.0, 2 * std::numbers::pi * harmonic / p);
                        std::complex<double> z = 1, sum = 0;
                        for (int i = i0; i < i1; ++i, z *= turn)
                            sum += (double(e[size_t(i)]) - mean) * z;
                        v += std::abs(sum);
                    }
                    if (v > best)
                        best = v, bestLag = p, bestStep = step;
                }
                if (std::abs(bestStep) == 40)
                    bestLag = lag;
            }
            for (int w = a; w <= b; ++w)
                fitted[size_t(w)] = 60 * rate / bestLag;
            a = b + 1;
        }
        out.bpm.assign(size_t(n), 0.0);
        for (int i = 0; i < n; ++i) {
            // (between the windows' centres, their tempi in turn)
            auto it = std::upper_bound(centre.begin(), centre.end(), double(i));
            const int w = std::clamp(int(it - centre.begin()) - (it != centre.begin() && (it == centre.end() || double(i) - *(it - 1) < *it - double(i)) ? 1 : 0), 0, windows - 1);
            out.bpm[size_t(i)] = fitted[size_t(w)];
        }
    }
    // The beats: each frame's best chain of beats ending there.
    constexpr double tightness = 400; // (how dear a beat off the tempo is: syncopated kicks and swing mustn't pull them)
    std::vector<double> chain(static_cast<size_t>(n));
    std::vector<int> prev(size_t(n), -1);
    for (int t = 0; t < n; ++t) {
        const double period = 60 * rate / out.bpm[size_t(t)];
        double best = 0;
        for (int u = std::max(0, t - int(std::lround(2 * period))); u <= t - int(std::lround(period / 2)); ++u) {
            const double l = std::log((t - u) / period);
            const double v = chain[size_t(u)] - tightness * l * l;
            if (prev[size_t(t)] < 0 || v > best)
                best = v, prev[size_t(t)] = u;
        }
        chain[size_t(t)] = e[size_t(t)] + std::max(0.0, best);
        if (best <= 0)
            prev[size_t(t)] = -1; // (a chain starts here)
    }
    const int lastPeriod = int(60 * rate / out.bpm.back());
    int t = n - 1;
    for (int u = std::max(0, n - lastPeriod); u < n; ++u)
        if (chain[size_t(u)] > chain[size_t(t)] || t == n - 1)
            t = u;
    for (; t >= 0; t = prev[size_t(t)]) {
        // (on the onset's peak, between frames)
        double at = t;
        if (t > 0 && t + 1 < n) {
            const double a = e[size_t(t) - 1], b = e[size_t(t)], c = e[size_t(t) + 1];
            if (b >= a && b >= c && a - 2 * b + c < 0)
                at += std::clamp(0.5 * (a - c) / (a - 2 * b + c), -0.5, 0.5);
        }
        out.beats.push_back(at);
    }
    std::reverse(out.beats.begin(), out.beats.end());
    return out;
}

// Which octave of the tracked tempo is the music's: the snare (`mid`) and the kick (`low`) decide, beat by beat (not
// by counting the beats from the start: one skipped would turn the count). Backbeats land two beats apart; two snares
// four beats apart and none between means the beats are twice too quick (or a half-time feel, as easily counted
// slower); snares on every point halfway between the beats instead, with kicks on every other beat, twice too slow.
// 0.5, 1 or 2.
double octaveOf(const std::vector<double>& beats, const std::vector<float>& low, const std::vector<float>& mid, double bpm,
                double minBpm, double maxBpm)
{
    if (beats.size() < 16 || mid.empty())
        return 1;
    std::vector<double> on, half, kick;
    for (size_t i = 0; i + 1 < beats.size(); ++i) {
        on.push_back(peakNear(mid, beats[i], 2));
        half.push_back(peakNear(mid, (beats[i] + beats[i + 1]) / 2, 2));
        kick.push_back(peakNear(low, beats[i], 2));
    }
    auto lagged = [](const std::vector<double>& v, int lag) { // (how alike `lag` beats apart, against itself)
        double a = 0, self = 0;
        for (size_t i = 0; i < v.size(); ++i) {
            self += v[i] * v[i];
            if (i + size_t(lag) < v.size())
                a += v[i] * v[i + size_t(lag)];
        }
        return self > 0 ? a / self : 0.0;
    };
    double onSum = 0, halfSum = 0;
    for (size_t i = 0; i < on.size(); ++i)
        onSum += on[i], halfSum += half[i];
    const double on1 = lagged(on, 1), on2 = lagged(on, 2), on4 = lagged(on, 4);
    const double half1 = lagged(half, 1), half2 = lagged(half, 2), kick1 = lagged(kick, 1), kick2 = lagged(kick, 2);
    if (onSum > halfSum && on4 > 0.5 && on2 < 0.6 * on4 && on1 < 0.6 * on4 && bpm / 2 >= minBpm * 0.98)
        return 0.5;
    if (halfSum > 1.5 * onSum && half1 > 0.6 * half2 && kick1 < 0.6 * kick2 && bpm * 2 <= maxBpm * 1.02)
        return 2;
    return 1;
}
} // namespace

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
    std::vector<float> buf(size_t(kChunk) * 2);
    const int64_t first = int64_t(double(from) * kRate / 1e6), last = int64_t(double(to) * kRate / 1e6);
    double heard = -1; // when the sound starts (seconds): no beats in the silence before it
    // The onsets: how much louder the spectrum gets (log magnitudes, summed rises) from one 1024-sample window to
    // the next, a hop apart; each at its window's middle. And the kick's and the snare's (how much louder their parts
    // of the spectrum get), and the sound's colour (its loudness in 12 bands, 100 Hz to 5 kHz: chords change on bars).
    constexpr int kHop = kRate / BeatScan::kOnsetRate, kWindow = 1024;
    constexpr double kBin = double(kRate) / kWindow;
    const int lowBins[2] = {1, int(150 / kBin) + 1}, midBins[2] = {int(1200 / kBin), int(5000 / kBin) + 1};
    int toneBins[BeatScan::kTones + 1];
    for (int b = 0; b <= BeatScan::kTones; ++b)
        toneBins[b] = int(100 / kBin * std::pow(50.0, double(b) / BeatScan::kTones));
    std::vector<float> wave(size_t(kWindow) + size_t(kChunk)), hann(kWindow), mags(kWindow / 2, 0.0f);
    std::vector<std::complex<float>> spectrum(kWindow);
    for (int i = 0; i < kWindow; ++i)
        hann[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * std::numbers::pi * i / kWindow));
    out.onsetsFrom = from + TimeUs((kHop - kWindow / 2) * 1e6 / kRate);
    float lowBefore = 0, midBefore = 0;
    std::vector<float> lowRise, midRise;
    PassFilter drumFilters[2][2] = {{PassFilter(false, 150, kRate), PassFilter(true, 35, kRate)},
                                    {PassFilter(false, 5000, kRate), PassFilter(true, 1200, kRate)}};
    double kickPower = 0, snarePower = 0;
    int drumCount = 0;
    out.drumMsFrom = from;
    for (int64_t pos = first; pos < last; pos += kChunk) {
        const int n = int(std::min<int64_t>(kChunk, last - pos));
        std::fill(buf.begin(), buf.end(), 0.0f);
        mixer.mix(s, pos, n, buf.data());
        for (int i = 0; heard < 0 && i < n; ++i)
            if (std::max(std::abs(buf[size_t(i) * 2]), std::abs(buf[size_t(i) * 2 + 1])) > 0.01f) // (-40 dB)
                heard = double(pos + i) / kRate;
        for (int i = 0; i < n; ++i) {
            const float x = 0.5f * (buf[size_t(i) * 2] + buf[size_t(i) * 2 + 1]);
            wave[size_t(kWindow + i)] = x;
            const double kick = drumFilters[0][1](drumFilters[0][0](x)), snare = drumFilters[1][1](drumFilters[1][0](x));
            kickPower += kick * kick;
            snarePower += snare * snare;
            if (++drumCount == kRate / 1000) {
                out.kickMs.push_back(float(kickPower / drumCount));
                out.snareMs.push_back(float(snarePower / drumCount));
                kickPower = snarePower = 0;
                drumCount = 0;
            }
        }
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
            auto level = [&](const int* bins) {
                double power = 0;
                for (int k = bins[0]; k < bins[1]; ++k)
                    power += std::norm(spectrum[size_t(k)]);
                return float(std::sqrt(power / (bins[1] - bins[0])));
            };
            const float low = level(lowBins), mid = level(midBins);
            lowRise.push_back(std::max(0.0f, low - lowBefore));
            midRise.push_back(std::max(0.0f, mid - midBefore));
            lowBefore = low;
            midBefore = mid;
            std::array<float, BeatScan::kTones> tone;
            for (int b = 0; b < BeatScan::kTones; ++b) {
                double power = 0;
                for (int k = toneBins[b]; k < std::max(toneBins[b] + 1, toneBins[b + 1]); ++k)
                    power += std::norm(spectrum[size_t(k)]);
                tone[size_t(b)] = float(std::log1p(1000 * power));
            }
            out.tones.push_back(tone);
        }
        std::copy(wave.begin() + n, wave.begin() + n + kWindow, wave.begin());
        if (progress && !progress(0.9 * double(pos - first) / double(last - first)))
            return out;
    }
    out.heard = TimeUs(std::llround(std::max(0.0, heard) * 1e6));
    out.low = standOut(lowRise, BeatScan::kOnsetRate / 2);
    out.mid = standOut(midRise, BeatScan::kOnsetRate / 2);
    // What the beats are picked on: all the onsets, and the kick's and the snare's counting extra (the drums mark the
    // beats; open hi-hats and stabs on the off-beats shouldn't pull them there).
    const std::vector<float> all = standOut(out.onsets, BeatScan::kOnsetRate / 2);
    std::vector<float> e(all.size());
    for (size_t i = 0; i < e.size(); ++i)
        e[i] = all[i] + 0.7f * out.low[i] + 0.4f * out.mid[i];
    Tracked tracked = trackBeats(e, settings.minBpm, settings.maxBpm);
    if (tracked.beats.size() < 4)
        return out;
    // The beats' own tempo (from their gaps: the picks can settle on twice the path's), then the octave the snare
    // says, if another (then the beats again, on that tempo).
    const double pathBpm = [&] {
        std::vector<double> v = tracked.bpm;
        std::nth_element(v.begin(), v.begin() + std::ptrdiff_t(v.size() / 2), v.end());
        return v[v.size() / 2];
    }();
    const double median = [&] {
        std::vector<double> gaps;
        for (size_t i = 1; i < tracked.beats.size(); ++i)
            gaps.push_back(tracked.beats[i] - tracked.beats[i - 1]);
        std::nth_element(gaps.begin(), gaps.begin() + std::ptrdiff_t(gaps.size() / 2), gaps.end());
        const double bpm = 60.0 * BeatScan::kOnsetRate / std::max(1.0, gaps[gaps.size() / 2]);
        return std::abs(bpm / pathBpm - 1) < 0.15 ? pathBpm : bpm; // (the path's, finer, when it's the same)
    }();
    const double factor = octaveOf(tracked.beats, out.low, out.mid, median, settings.minBpm, settings.maxBpm);
    out.otherBpm = factor != 1 ? median : median * (median < 100 ? 2 : 0.5);
    if (factor != 1) {
        std::vector<double> path = tracked.bpm;
        for (double& b : path)
            b *= factor * median / pathBpm;
        const double confidence = tracked.confidence;
        tracked = trackBeats(e, settings.minBpm, settings.maxBpm, &path);
        tracked.confidence = confidence;
    }
    out.confidence = tracked.confidence;
    // From where the sound starts (less a little: a beat lands a moment before its hit is loud).
    const double frameFrom = double(out.onsetsFrom) / 1e6;
    const double period = 60.0 / (median * factor), start = std::max(double(from) / 1e6, heard - period / 4);
    for (double f : tracked.beats) {
        const double b = frameFrom + f / BeatScan::kOnsetRate;
        if (b >= start - 1e-6 && b < double(to) / 1e6)
            out.beats.push_back(TimeUs(std::llround(b * 1e6)));
    }
    // The tempo: a straight line through the beats (numbered by the path's beat length: one skipped counts).
    if (out.beats.size() >= 2) {
        double sx = 0, sy = 0, sxx = 0, sxy = 0, x = 0;
        const double nb = double(out.beats.size());
        for (size_t i = 0; i < out.beats.size(); ++i) {
            if (i > 0)
                x += std::max(1.0, std::round(double(out.beats[i] - out.beats[i - 1]) / 1e6 / period));
            const double y = double(out.beats[i]) / 1e6;
            sx += x, sy += y, sxx += x * x, sxy += x * y;
        }
        const double slope = (nb * sxy - sx * sy) / std::max(1e-12, nb * sxx - sx * sx);
        out.bpm = slope > 0 ? 60.0 / slope : 0;
    }
    if (progress)
        progress(1.0);
    return out;
}

TempoMap tempoFromScan(const BeatScan& scan, int beatsPerBar, bool perBar)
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
    auto fit = [&](double a, double b, double length, int within = 100) { // (within: the steps of 0.02% tried each way)
        Fit best{0, length, 0};
        const size_t i0 = size_t(std::clamp((a - from) * rate, 0.0, double(e.size())));
        const size_t i1 = size_t(std::clamp((b - from) * rate, 0.0, double(e.size())));
        if (i1 < i0 + size_t(2 * rate))
            return best; // (too short to tell)
        double mean = 0;
        for (size_t i = i0; i < i1; ++i)
            mean += e[i];
        mean /= double(i1 - i0);
        for (int step = -within; step <= within; ++step) {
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
    // A stretch the song's main tempo (its strongest stretch's) fits at least half as well as its own is in that tempo:
    // a tracker wandering where there are no drums (an intro, a break), not a change of tempo (where the main tempo's
    // comb, out of step, finds next to nothing).
    size_t strongest = 0;
    for (size_t k = 0; k < fits.size(); ++k)
        if (fits[k].strength > fits[strongest].strength)
            strongest = k;
    for (size_t k = 0; k < t.size(); ++k)
        if (k != strongest)
            if (fit(t[k], until(k), fits[strongest].length).strength >= 0.5 * fits[k].strength)
                fits[k].length = fits[strongest].length; // (a mark: those next to each other become one)
    for (size_t k = 0; k < t.size(); ++k) {
        const size_t run = k;
        while (k + 1 < t.size() && fits[k + 1].length == fits[run].length)
            ++k;
        if (k > run) {
            t.erase(t.begin() + std::ptrdiff_t(run + 1), t.begin() + std::ptrdiff_t(k + 1));
            fits.erase(fits.begin() + std::ptrdiff_t(run + 1), fits.begin() + std::ptrdiff_t(k + 1));
            fits[run] = fit(t[run], until(run), fits[run].length, 0); // (at the main stretch's tempo: over a whole song the
            // comb's peak is broad, and drumless parts can pull it a fraction of a BPM off, a beat or so by the end)
            k = run;
        }
    }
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
    // Each starts on its beats (where they fall in the fitted beat length; with the drums, a straight line through the
    // kicks and snares on them), at the beat nearest the beats' start (bar 1 not before the sound starts); each point
    // is held for a whole number of its beats.
    const bool drums = scan.low.size() == e.size() && scan.mid.size() == e.size(); // (scanBeats' bands: with them, the hits)
    auto frameOf = [&](double time) { return (time - from) * rate; };
    // (the drums' loudness a millisecond at a time: the kick's over 11 ms, as a low note's power ripples twice a
    // cycle (an 808's every 11 ms or so: each ripple would look like a hit); the snare's, quieter, over 3 ms and doubled)
    const double msFrom = double(scan.drumMsFrom) / 1e6;
    auto loudness = [](const std::vector<float>& power, size_t j, size_t half) {
        double sum = 0;
        size_t c = 0;
        for (size_t k = j >= half ? j - half : 0; k <= std::min(power.size() - 1, j + half); ++k, ++c)
            sum += power[k];
        return std::sqrt(sum / double(c));
    };
    std::vector<float> ms(std::min(scan.kickMs.size(), scan.snareMs.size()), 0.0f);
    for (size_t j = 0; j < ms.size(); ++j)
        ms[j] = float(loudness(scan.kickMs, j, 5) + 2 * loudness(scan.snareMs, j, 1));
    std::vector<float> rise(ms.size(), 0.0f); // (how fast it rises there)
    for (size_t j = 1; j < ms.size(); ++j)
        rise[j] = std::max(0.0f, ms[j] - ms[j - 1]);
    // The kick or snare nearest `time` (within 35 ms) on it, else `time`.
    auto onDrum = [&](double time) {
        if (!drums)
            return time;
        const int c = int(std::lround(frameOf(time)));
        int best = -1;
        for (int i = std::max(1, c - 3); i <= std::min(int(e.size()) - 2, c + 3); ++i)
            if (scan.low[size_t(i)] + scan.mid[size_t(i)] > 2.0f
                && (best < 0 || scan.low[size_t(i)] + scan.mid[size_t(i)] > scan.low[size_t(best)] + scan.mid[size_t(best)]))
                best = i;
        if (best < 0)
            return time;
        const double a = scan.low[size_t(best) - 1] + scan.mid[size_t(best) - 1], b = scan.low[size_t(best)] + scan.mid[size_t(best)],
                     c2 = scan.low[size_t(best) + 1] + scan.mid[size_t(best) + 1];
        const double shift = a - 2 * b + c2 < 0 ? std::clamp(0.5 * (a - c2) / (a - 2 * b + c2), -0.5, 0.5) : 0.0;
        const double framed = from + (best + shift) / rate;
        // (then where the drums' power rises fastest, a millisecond at a time: the frame's peak comes late on a soft
        // attack, up to 40 ms)
        const int m = int(ms.size()), at = int(std::lround((framed - msFrom) * 1000));
        int fastest = -1;
        for (int j = std::max(1, at - 40); j <= std::min(m - 1, at + 15); ++j)
            if (fastest < 0 || ms[size_t(j)] - ms[size_t(j) - 1] > ms[size_t(fastest)] - ms[size_t(fastest) - 1])
                fastest = j;
        return fastest > 0 ? msFrom + fastest / 1000.0 : framed;
    };
    for (size_t k = 0; k < t.size(); ++k) {
        Fit& f = fits[k];
        if (f.strength <= 0)
            continue;
        std::vector<double> mine;
        for (TimeUs b : scan.beats)
            if (double(b) / 1e6 >= t[k] - f.length / 2 && double(b) / 1e6 < until(k))
                mine.push_back(double(b) / 1e6);
        double first;
        if (drums && mine.size() >= 4 && rise.size() > 2) { // (without the drum bands: the onsets' comb, not a tracker's beats)
            // The beats' phase: where in the beat the drums' onsets (their power rising, a millisecond at a time) land
            // most over the stretch. The kicks and snares are on the beats: not the eighths between, which a
            // tracker's beats can lock onto, nor the onsets' frames, which peak late on a soft kick.
            const double a = t[k] - f.length / 2, z = until(k);
            const int span = std::max(1, int(f.length * 1000));
            auto riseAt = [&](double time) { // (the biggest rise within a millisecond of `time`)
                const int j = int(std::lround((time - msFrom) * 1000));
                double v = 0;
                for (int d = -1; d <= 1; ++d)
                    if (j + d >= 0 && j + d < int(rise.size()))
                        v = std::max(v, double(rise[size_t(j + d)]));
                return v;
            };
            int bestShift = 0;
            double bestSum = -1;
            for (int shift = 0; shift < span; ++shift) {
                double sum = 0;
                for (double b = a + shift / 1000.0; b < z; b += f.length)
                    sum += riseAt(b);
                if (sum > bestSum)
                    bestSum = sum, bestShift = shift;
            }
            first = a + bestShift / 1000.0;
            // (then a straight line through the drum hits on those beats: where the power rises fastest within 10 ms of
            // each, the clear ones)
            std::vector<std::pair<double, double>> on; // (beat number, time)
            std::vector<double> sizes;
            for (double x = 0; first + x * f.length < z; x += 1) {
                const double want = first + x * f.length;
                const int j0 = int(std::lround((want - msFrom) * 1000));
                int fastest = -1;
                for (int j = std::max(0, j0 - 10); j <= std::min(int(rise.size()) - 1, j0 + 10); ++j)
                    if (fastest < 0 || rise[size_t(j)] > rise[size_t(fastest)])
                        fastest = j;
                if (fastest >= 0) {
                    on.emplace_back(x, msFrom + fastest / 1000.0);
                    sizes.push_back(rise[size_t(fastest)]);
                }
            }
            if (on.size() >= 8) {
                std::vector<double> sorted = sizes;
                std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(sorted.size() / 2), sorted.end());
                const double clear = sorted[sorted.size() / 2];
                double sx = 0, sy = 0, sxx = 0, sxy = 0, count = 0;
                for (size_t q = 0; q < on.size(); ++q)
                    if (sizes[q] >= clear) {
                        const auto [x, y] = on[q];
                        sx += x, sy += y, sxx += x * x, sxy += x * y, count += 1;
                    }
                const double det = count * sxx - sx * sx;
                if (count >= 8 && det > 1e-9) {
                    const double slope = (count * sxy - sx * sy) / det, at = (sy - slope * sx) / count;
                    if (std::abs(slope / f.length - 1) < 0.004 && std::abs(at - first) < 0.03) {
                        first = at;
                        f.length = slope;
                    }
                }
            }
        } else {
            first = t[k] + std::remainder(f.angle / (2 * std::numbers::pi) * f.length - t[k], f.length);
        }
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
    if (!drums || m.empty())
        return m;
    // Bar 1: on the beat a bar starts on, by the kicks (on the 1), the sound's colour changing (chords change on the
    // bar) and, in 4, the snares (on the 2 and the 4, not the 1).
    const int bpb = std::max(1, m.beatsPerBar);
    const auto beats = m.beatsBetween(m.points.front().time, TimeUs(end * 1e6));
    if (beats.size() >= size_t(4 * bpb)) {
        const double beat = 60.0 / m.points.front().bpm;
        auto colour = [&](double a, double b) { // (the mean colour from a to b)
            std::array<double, BeatScan::kTones> sum{};
            int count = 0;
            for (int i = std::max(0, int(frameOf(a))); i < std::min(int(scan.tones.size()), int(frameOf(b))); ++i, ++count)
                for (int c = 0; c < BeatScan::kTones; ++c)
                    sum[size_t(c)] += scan.tones[size_t(i)][size_t(c)];
            for (double& v : sum)
                v /= std::max(1, count);
            return sum;
        };
        std::vector<double> kick, snare, change;
        for (const auto& [time, n] : beats) {
            const double at = double(time) / 1e6;
            kick.push_back(peakNear(scan.low, frameOf(at), 3));
            snare.push_back(peakNear(scan.mid, frameOf(at), 3));
            const auto before = colour(at - 2 * beat, at), after = colour(at, at + 2 * beat);
            double d = 0;
            for (int c = 0; c < BeatScan::kTones; ++c)
                d += (after[size_t(c)] - before[size_t(c)]) * (after[size_t(c)] - before[size_t(c)]);
            change.push_back(std::sqrt(d));
        }
        auto scaled = [](std::vector<double>& v) {
            double mean = 0;
            for (double x : v)
                mean += x;
            mean /= double(v.size());
            if (mean > 0)
                for (double& x : v)
                    x /= mean;
        };
        scaled(kick), scaled(snare), scaled(change);
        // (the snares only where they clearly alternate, beat by beat: a backbeat; else hi-hats spilling into their
        // band, or a pattern like dembow's, say nothing of the bar)
        bool backbeat = false;
        if (bpb == 4) {
            double alt[2] = {0, 0};
            for (size_t i = 0; i < beats.size(); ++i)
                alt[beats[i].second % 2 == 0 ? 0 : 1] += snare[i];
            backbeat = std::max(alt[0], alt[1]) > 0.75 * (alt[0] + alt[1]);
        }
        int bestPhase = 0;
        double bestScore = -1e300;
        for (int phase = 0; phase < bpb; ++phase) {
            double score = 0;
            for (size_t i = 0; i < beats.size(); ++i) {
                const long long in = ((beats[i].second - phase) % bpb + bpb) % bpb;
                if (in == 0)
                    score += kick[i] + 1.5 * change[i] - (backbeat ? snare[i] : 0);
                else if (backbeat && (in == 1 || in == 3))
                    score += 0.5 * snare[i];
            }
            if (score > bestScore)
                bestScore = score, bestPhase = phase;
        }
        if (bestPhase != 0)
            m.barStartsAt(m.timeAtBeat(bestPhase));
    }
    if (!perBar)
        return m;
    // Following a live drummer: a point at each bar's 1, on its drum hit, each bar's tempo as played.
    std::vector<double> bars;
    for (const auto& [time, n] : m.beatsBetween(m.timeAtBeat(0), TimeUs(end * 1e6), bpb))
        bars.push_back(onDrum(double(time) / 1e6));
    if (bars.size() < 3)
        return m;
    std::vector<TempoPoint> each;
    for (size_t i = 0; i + 1 < bars.size(); ++i)
        if (bars[i + 1] > bars[i])
            each.push_back({TimeUs(std::llround(bars[i] * 1e6)), 60.0 * bpb / (bars[i + 1] - bars[i]), false});
    if (!each.empty())
        each.push_back({TimeUs(std::llround(bars.back() * 1e6)), each.back().bpm, false});
    m.points = each;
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
