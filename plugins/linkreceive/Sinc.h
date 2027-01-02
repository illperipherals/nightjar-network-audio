// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cmath>
#include <cstddef>

// The type that the filter is worked out in. esp32/ takes float: its processor has no double.
#ifndef NIGHTJAR_SINC_REAL
#define NIGHTJAR_SINC_REAL double
#endif

namespace linkreceive {

/// The filter that both Playout and Catch use to read between two frames: a windowed sinc in 512 phases.
struct Sinc
{
    static constexpr int kTaps = 32, kPhases = 512;
    using Real = NIGHTJAR_SINC_REAL;
    using Table = std::array<float, (kPhases + 1) * kTaps>;

    static Real bessel(Real x)
    {
        Real sum = 1, term = 1;
        for (int k = 1; k < 40; ++k) {
            term *= (x / 2 / k) * (x / 2 / k);
            sum += term;
        }
        return sum;
    }

    static void design(Table &table, Real cutoff)
    {
        for (int p = 0; p <= kPhases; ++p) {
            Real sum = 0;
            std::array<Real, kTaps> h;
            for (int k = 0; k < kTaps; ++k) {
                const Real x = k - (kTaps / 2 - 1) - static_cast<Real>(p) / kPhases;
                const Real w = x / (kTaps / 2);
                const Real a = static_cast<Real>(M_PI) * x * cutoff;
                h[k] = (std::fabs(a) < Real(1e-12) ? Real(1) : std::sin(a) / a)
                       * (std::fabs(w) >= Real(1) ? Real(0) : bessel(Real(7) * std::sqrt(Real(1) - w * w)));
                sum += h[k];
            }
            for (int k = 0; k < kTaps; ++k)
                table[static_cast<size_t>(p * kTaps + k)] = static_cast<float>(h[k] / sum);
        }
    }
};

} // namespace linkreceive
