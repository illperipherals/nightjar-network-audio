// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cmath>
#include <cstddef>

namespace linkreceive {

/// The filter that both Playout and Catch use to read between two frames: a windowed sinc in 512 phases.
struct Sinc
{
    static constexpr int kTaps = 32, kPhases = 512;
    using Table = std::array<float, (kPhases + 1) * kTaps>;

    static double bessel(double x)
    {
        double sum = 1.0, term = 1.0;
        for (int k = 1; k < 40; ++k) {
            term *= (x / 2 / k) * (x / 2 / k);
            sum += term;
        }
        return sum;
    }

    static void design(Table &table, double cutoff)
    {
        for (int p = 0; p <= kPhases; ++p) {
            double sum = 0.0;
            std::array<double, kTaps> h;
            for (int k = 0; k < kTaps; ++k) {
                const double x = k - (kTaps / 2 - 1) - static_cast<double>(p) / kPhases;
                const double w = x / (kTaps / 2);
                const double a = M_PI * x * cutoff;
                h[k] = (std::fabs(a) < 1e-12 ? 1.0 : std::sin(a) / a)
                       * (std::fabs(w) >= 1.0 ? 0.0 : bessel(7.0 * std::sqrt(1.0 - w * w)));
                sum += h[k];
            }
            for (int k = 0; k < kTaps; ++k)
                table[static_cast<size_t>(p * kTaps + k)] = static_cast<float>(h[k] / sum);
        }
    }
};

} // namespace linkreceive
