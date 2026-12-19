// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace deep {
// A bounded declipper for short, hard flat tops only. Detection always
// examines original samples, never a previous reconstruction.
class Restore {
    struct Channel {
        float raw[64]{}, delta[64]{};
        int run = 0;
        double anchor = 0;
        float tick(int pos, float in, double threshold, double sensitivity, double strength, double mix,
                   bool enabled, std::uint64_t& hits) noexcept {
            const int out = (pos + 64 - latency) % 64;
            raw[pos] = std::isfinite(in) ? in : 0;
            delta[pos] = 0;
            auto at = [&](int back) { return double(raw[(pos + 64 - back) % 64]); };
            // Evaluate the point two samples behind the write cursor.
            const double x = at(2);
            const double tol = std::abs(anchor) * (1e-7 + 2e-5 * sensitivity * sensitivity);
            if (run && std::abs(x - anchor) <= tol) {
                run = std::min(run + 1, latency);
            } else {
                const int n = run;
                if (n >= (sensitivity > .8 ? 3 : 4) && n <= latency - 3 &&
                    std::abs(anchor) >= threshold) {
                    const double sign = anchor > 0 ? 1. : -1.;
                    const double a = sign * at(n + 3), b = sign * x;
                    const double left = a - sign * at(n + 4), right = b - sign * at(1);
                    const double top = std::abs(anchor);
                    const double minSlope = top * (.0001 + (1 - sensitivity) * .0004);
                    // Require incoming and outgoing slopes of the same sign
                    // after reflection. Reject steps, square waves and DC.
                    if (a > top * .5 && b > top * .5 && a < top && b < top && left > minSlope &&
                        right > minSlope && std::max(left, right) < 4 * std::min(left, right) &&
                        top - a < 1.5 * left && top - b < 1.5 * right) {
                        ++hits;
                        const double span = n + 1;
                        for (int j = 1; j <= n; j++) {
                            const double t = j / span, u = 1 - t;
                            const double curve = a * u * u * (1 + 2 * t) + b * t * t * (1 + 2 * u) +
                                                 span * t * u * (left * u + right * t);
                            const int slot = (pos + 64 - 3 - n + j) % 64;
                            delta[slot] =
                                float(sign * std::clamp(curve - sign * raw[slot], 0., .25 * top));
                        }
                    }
                }
                anchor = x;
                run = std::abs(x) >= threshold ? 1 : 0;
            }
            return enabled ? float(raw[out] + strength * mix * delta[out]) : raw[out];
        }
    } channels[2];
    int pos = 0;
    std::uint64_t count = 0;

  public:
    static constexpr int latency = 48;
    void reset() noexcept { *this = Restore{}; }
    std::uint64_t detected() const noexcept { return count; }
    void process(const float* l, const float* r, float* a, float* b, int n, bool enabled, double db,
                 double sensitivity, double strength, double mix) noexcept {
        const double threshold = std::pow(10., db / 20);
        for (int i = 0; i < n; ++i) {
            const float x = l[i], y = r[i];
            a[i] = channels[0].tick(pos, x, threshold, sensitivity, strength, mix, enabled, count);
            b[i] = channels[1].tick(pos, y, threshold, sensitivity, strength, mix, enabled, count);
            pos = (pos + 1) % 64;
        }
    }
};
} // namespace deep
