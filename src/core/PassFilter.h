#pragma once

// A second-order low- or high-pass filter (RBJ cookbook), run a sample at a time: the music analysis's bands (Find
// Hits, the beat's drums).

#include <cmath>
#include <numbers>

struct PassFilter {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    PassFilter(bool high, double freq, double rate)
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
