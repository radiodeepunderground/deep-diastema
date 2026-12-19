// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "analyzer.hpp"
namespace deep::dsp {
// Runs on the control worker only. All audio comes from the post-DSP ring.
struct Meters {
    struct Filter {
        double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
        double run(double x) {
            double y = x * b0 + z1;
            z1 = x * b1 - y * a1 + z2;
            z2 = x * b2 - y * a2;
            return y;
        }
    };
    struct Channel {
        Filter shelf{}, highpass{};
        double history[24]{}, peak = 0;
    } ch[2]{};
    double kernel[3][24]{};
    double powers[30]{}, energy = 0, maximum = 0;
    double integrated = -INFINITY, momentary = -INFINITY, shortTerm = -INFINITY;
    struct Bin {
        double sum = 0;
        Word count = 0;
    };
    std::array<Bin, 1101> histogram{};
    // Held in audio time, independent of dashboard polling and lifetime maximum.
    Word sampleUntil = 0, trueUntil = 0;
    Word position = 0, rate = 0, blocks = 0;
    unsigned count = 0, index = 0;
    bool interrupted = false;
    static double level(double power) { return power > 0 ? 10 * log10(power) - .691 : -INFINITY; }
    void reset(Word sr, Word pos) {
        *this = Meters{};
        rate = sr;
        position = pos;
        for (auto& c : ch) {
            double k = tan(M_PI * 1681.974450955533 / sr), q = .7071752369554196;
            double h = pow(10., 3.999843853973347 / 20), b = pow(h, .4996667741545416);
            double d = 1 + k / q + k * k;
            c.shelf = {(h + b * k / q + k * k) / d, 2 * (k * k - h) / d, (h - b * k / q + k * k) / d,
                       2 * (k * k - 1) / d, (1 - k / q + k * k) / d};
            k = tan(M_PI * 38.13547087602444 / sr);
            q = .5003270373238773;
            d = 1 + k / q + k * k;
            c.highpass = {1, -2, 1, 2 * (k * k - 1) / d, (1 - k / q + k * k) / d};
        }
        // Three intermediate samples plus the original, Blackman-windowed sinc.
        for (int p = 0; p < 3; p++) {
            double sum = 0;
            for (int j = 0; j < 24; j++) {
                double x = M_PI * (j - 11 - (p + 1) * .25);
                sum += kernel[p][j] = sin(x) / x * (.42 + .5 * cos(x / 12) + .08 * cos(x / 6));
            }
            for (double& a : kernel[p])
                a /= sum;
        }
    }
    void finishBlock() {
        powers[blocks++ % 30] = energy / count;
        energy = 0;
        count = 0;
        if (blocks < 4)
            return;
        double sum = 0;
        for (int i = 1; i <= 4; i++)
            sum += powers[(blocks - i) % 30];
        momentary = level(sum / 4);
        if (blocks >= 30) {
            double total = 0;
            for (double x : powers)
                total += x;
            shortTerm = level(total / 30);
        }
        if (momentary < -70)
            return;
        auto& bin = histogram[std::clamp(int((momentary + 70) * 10), 0, 1100)];
        bin.count++;
        bin.sum += sum / 4;
        Bin all{}, gated{};
        for (auto x : histogram) {
            all.count += x.count;
            all.sum += x.sum;
        }
        double threshold = all.sum / all.count * .1;
        for (auto x : histogram)
            if (x.count && x.sum >= threshold * x.count) {
                gated.sum += x.sum;
                gated.count += x.count;
            }
        if (gated.count)
            integrated = level(gated.sum / gated.count);
    }
    bool read(const Tap& tap) {
        Word end = tap.end.load(), sr = tap.rate.load();
        if (rate != sr || position > end)
            reset(sr, end);
        if (end - position > tap.samples.size()) {
            reset(sr, end);
            interrupted = true;
            return true;
        }
        if (position == end)
            return false;
        const auto start = position;
        double decay = exp(-3.45 * (end - position) / sr);
        for (auto& c : ch)
            c.peak *= decay;
        while (position < end) {
            auto pair = std::bit_cast<std::array<float, 2>>(
                tap.samples[position++ % tap.samples.size()].load(std::memory_order_relaxed));
            for (int i = 0; i < 2; i++) {
                auto& c = ch[i];
                double x = pair[i];
                if (fabs(x) >= 1.)
                    sampleUntil = trueUntil = position + 3 * rate;
                c.peak = std::max(c.peak, fabs(x));
                maximum = std::max(maximum, c.peak);
                c.history[index] = x;
                for (auto& phase : kernel) {
                    double y = 0;
                    for (unsigned j = 0; j < 24; j++)
                        y += phase[j] * c.history[(index + j + 1) % 24];
                    if (fabs(y) >= 1.)
                        trueUntil = position + 3 * rate;
                    maximum = std::max(maximum, fabs(y));
                }
                double y = c.highpass.run(c.shelf.run(x));
                energy += y * y;
            }
            index = (index + 1) % 24;
            if (++count >= rate / 10)
                finishBlock();
        }
        auto latest = tap.end.load();
        if (latest - start > tap.samples.size()) {
            reset(sr, latest);
            interrupted = true;
        }
        return true;
    }
};
} // namespace deep::dsp
