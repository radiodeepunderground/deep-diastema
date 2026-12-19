// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>
namespace deep {
// Linked, boost-only loudness rider. Measurement precedes our own correction.
class Presence {
    struct Filter {
        double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double run(double x) noexcept {
            double y = x * b0 + z1;
            z1 = clean(x * b1 - y * a1 + z2);
            z2 = clean(x * b2 - y * a2);
            return y;
        }
    };
    struct Channel {
        Filter shelf, hp;
        double low = 0;
    } ch[2];
    double energy[30]{}, sum = 0, partial = 0, fast = 0, slow = 0, peak = 0;
    double rise = 0, fall = 0, smooth = 0, lowK = 0, quick = 0, average = 0, decay = 0;
    int peakHold = 0, tick = 0, length = 1, index = 0, filled = 0;
    double gain = 1, request = 1, punch = 0, body = 0, level = -160;
    static double clean(double x) noexcept { return std::abs(x) < 1e-28 ? 0 : x; }

  public:
    double applied() const noexcept { return gain; }
    void reset() noexcept {
        for (auto& c : ch) {
            c.low = c.shelf.z1 = c.shelf.z2 = c.hp.z1 = c.hp.z2 = 0;
        }
        for (auto& e : energy)
            e = 0;
        peakHold = tick = index = filled = 0;
        sum = partial = fast = slow = peak = punch = body = 0;
        gain = request = 1;
        level = -160;
    }
    void prepare(double sr) noexcept {
        reset();
        auto pole = [&](double t) { return -std::expm1(-1 / (sr * t)); };
        rise = pole(1.8);
        fall = pole(.045);
        smooth = pole(.01);
        quick = pole(.001);
        average = pole(.055);
        decay = 1 - pole(1.5);
        lowK = -std::expm1(-2 * std::numbers::pi * 160 / sr);
        length = int(std::round(sr / 10));
        for (auto& c : ch) {
            double k = std::tan(std::numbers::pi * 1681.974450955533 / sr), q = .7071752369554196;
            double h = std::pow(10., 3.999843853973347 / 20), b = std::pow(h, .4996667741545416);
            double d = 1 + k / q + k * k;
            c.shelf = {(h + b * k / q + k * k) / d, 2 * (k * k - h) / d, (h - b * k / q + k * k) / d,
                       2 * (k * k - 1) / d, (1 - k / q + k * k) / d};
            k = std::tan(std::numbers::pi * 38.13547087602444 / sr);
            q = .5003270373238773;
            d = 1 + k / q + k * k;
            c.hp = {1, -2, 1, 2 * (k * k - 1) / d, (1 - k / q + k * k) / d};
        }
    }
    void process(float* l, float* r, int n, bool enabled, double maxDb, double target, double punchMix,
                 double bodyMix, double ceiling, bool bypass) noexcept {
        const double cap = std::pow(10., maxDb / 20), headroom = std::pow(10., ceiling / 20);
        for (int i = 0; i < n; i++) {
            double x[2] = {l[i], r[i]}, power = 0;
            for (int j = 0; j < 2; j++) {
                auto& c = ch[j];
                double y = c.hp.run(c.shelf.run(x[j]));
                power += y * y;
                c.low = clean(c.low + lowK * (x[j] - c.low));
            }
            partial += power;
            if (++tick == length) {
                double recent = partial / length;
                sum += recent - energy[index];
                energy[index] = recent;
                index = (index + 1) % 30;
                filled = std::min(30, filled + 1);
                tick = 0;
                partial = 0;
                level = -.691 + 10 * std::log10(std::max(1e-16, sum / filled));
                // No upward riding in fades, gaps or clearly loud passages.
                double shortLevel = -.691 + 10 * std::log10(std::max(1e-16, recent));
                request = filled >= 4 && shortLevel > -45 && level > -45 && shortLevel < target + 3
                              ? std::pow(10., std::clamp(target - level, 0., maxDb) / 20)
                              : 1;
            }
            double p = std::max(std::abs(x[0]), std::abs(x[1]));
            fast = clean(fast + quick * (p - fast));
            slow = clean(slow + average * (p - slow));
            double onset = std::clamp((fast - 1.6 * slow) / (fast + .003), 0., 1.);
            punch = clean(punch + smooth * (punchMix - punch));
            body = clean(body + smooth * (bodyMix - body));
            if (!bypass)
                for (int j = 0; j < 2; j++)
                    x[j] = (x[j] + .24 * body * ch[j].low) * (1 + .45 * punch * onset);
            double current = std::max(std::abs(x[0]), std::abs(x[1]));
            if (current >= peak) {
                peak = current;
                peakHold = 5 * length;
            } else if (peakHold)
                --peakHold;
            else
                peak = clean(peak * decay);
            double safe = std::max(1., headroom / std::max(peak, 1e-9));
            double goal = enabled && !bypass ? std::min({safe, cap, request}) : 1.;
            gain += (goal > gain ? rise : fall) * (goal - gain);
            gain = std::min(gain, safe);
            if (!enabled || bypass || gain < 1.00000001)
                gain = 1;
            l[i] = float(x[0] * gain);
            r[i] = float(x[1] * gain);
        }
    }
};
} // namespace deep
