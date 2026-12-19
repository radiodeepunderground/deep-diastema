// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>
namespace deep {
// Linked stereo dynamics. Fixed delay even on dry paths for host compensation.
class Dynamics {
    struct Frame {
        double l = 0, r = 0;
    };
    static constexpr int size = 2048;
    int delay = 492;
    double sampleRate = 48000;
    struct Event {
        double value = 0;
        int advance = 0;
    };
    Event pending[size]{};
    Frame line[size]{}, low{}, body{};
    // Keep an independent, latency-matched copy of the input. The wet path
    // stays primed even in bypass so neither transition releases queued peaks.
    Frame dry[size]{};
    double wet = 1, fadeStep = 0, outputGain = 1;
    int head = 0, hold = 0;
    double env[3]{}, fir[3][24]{}, gain = 1, goal = 1, slope = 0, amount = 0;
    double attack = 0, release = 0, smooth = 0, lo = 0, hi = 0;
    bool first = true, limiting = false;
    static double clean(double x) noexcept { return std::abs(x) < 1e-28 ? 0 : x; }
    static Frame split(Frame x, Frame& s, double k) noexcept {
        s.l = clean(s.l + k * (x.l - s.l));
        s.r = clean(s.r + k * (x.r - s.r));
        return s;
    }
    static double peak(Frame x) noexcept { return std::max(std::abs(x.l), std::abs(x.r)); }
    double detect() const noexcept {
        double p = peak(line[(head + size - 12) % size]);
        for (auto& phase : fir) {
            Frame y{};
            for (int j = 0; j < 24; j++) {
                auto x = line[(head - j + size) % size];
                y.l += phase[j] * x.l;
                y.r += phase[j] * x.r;
            }
            p = std::max(p, peak(y));
        }
        return p;
    }

  public:
    double limiterGain() const noexcept { return 1. + wet * (gain - 1.); }
    int latency() const noexcept { return delay; }
    void reset() noexcept {
        for (auto& x : line)
            x = {};
        for (auto& x : dry)
            x = {};
        for (auto& x : env)
            x = 0;
        for (auto& event : pending)
            event = {};
        head = hold = 0;
        low = body = {};
        gain = goal = 1;
        slope = 0;
        amount = 0;
        first = true;
        limiting = false;
    }
    void prepare(double rate) noexcept {
        reset();
        sampleRate = std::clamp(rate, 8000., 192000.);
        fadeStep = 1. / std::round(sampleRate * .005);
        delay = 12 + int(std::round(sampleRate * .010));
        auto pole = [&](double hz) { return -std::expm1(-hz / rate); };
        lo = pole(2 * std::numbers::pi * 180);
        hi = pole(2 * std::numbers::pi * 4200);
        attack = pole(1 / .012);
        release = pole(1 / .18);
        smooth = pole(100);
        for (int p = 0; p < 3; p++) {
            double sum = 0;
            for (int j = 0; j < 24; j++) {
                double x = std::numbers::pi * (j - 11 - .25 * (p + 1));
                sum += fir[p][j] =
                    std::sin(x) / x * (.42 + .5 * std::cos(x / 12) + .08 * std::cos(x / 6));
            }
            for (double& v : fir[p])
                v /= sum;
        }
    }
    void process(float* l, float* r, int n, double compression, bool limit, double ceilingDb,
                 bool bypass, double lookaheadMs = 3, double thresholdDb = -18, double ratio = 2,
                 double attackMs = 12, double releaseMs = 180, double lowMix = 0, double highMix = 0,
                 double outputDb = 0, const float* originalL = nullptr, const float* originalR = nullptr,
                 int upstreamDelay = 0) noexcept {
        if (n <= 0)
            return;
        const double trim = std::pow(10., outputDb / 20);
        const int dryDelay = delay + std::clamp(upstreamDelay, 0, size - 1 - delay);
        const double targetWet = bypass ? 0. : 1.;
        const double threshold = std::pow(10., thresholdDb / 20.);
        const double attackK = -std::expm1(-1000 / (sampleRate * attackMs));
        const double releaseK = -std::expm1(-1000 / (sampleRate * releaseMs));
        const int ahead = int(std::round(sampleRate * .001 * std::clamp(lookaheadMs, 0., 10.)));
        const double ceiling = std::pow(10., (ceilingDb - .15) / 20.);
        double target = compression;
        if (limiting && !limit) {
            // Invalidate queued gain events on disable, including quick off/on.
            for (auto& slot : pending)
                slot = {};
        }
        limiting = limit;
        if (first) {
            amount = target;
            wet = targetWet;
            outputGain = trim;
            first = false;
        }
        for (int i = 0; i < n; i++) {
            Frame x{l[i], r[i]};
            auto safe = [](double v) { return std::isfinite(v) ? std::clamp(v, -16., 16.) : 0.; };
            dry[head] = {safe(originalL ? originalL[i] : x.l), safe(originalR ? originalR[i] : x.r)};
            const Frame direct = dry[(head + size - dryDelay) % size];
            Frame a = split(x, low, lo), b = split(x, body, hi);
            Frame bands[] = {a, {b.l - a.l, b.r - a.r}, {x.l - b.l, x.r - b.r}};
            amount = clean(amount + smooth * (target - amount));
            for (int j = 0; j < 3; j++) {
                double p = peak(bands[j]);
                env[j] = clean(env[j] + (p > env[j] ? attackK : releaseK) * (p - env[j]));
                // Band mix supplements the global parallel compression.
                double mix = amount + (1 - amount) * (j == 0 ? lowMix : j == 2 ? highMix : 0);
                if (env[j] > threshold && mix > 0) {
                    double delta = mix * (std::pow(threshold / env[j], 1 - 1 / ratio) - 1);
                    x.l += bands[j].l * delta;
                    x.r += bands[j].r * delta;
                }
            }
            // Output trim follows compression but never bypasses peak protection.
            outputGain += smooth * (trim - outputGain);
            line[head] = {x.l * outputGain, x.r * outputGain};
            // The FIR detector is centred 12 samples behind the input.
            // Schedule each peak once, even when automation moves the horizon.
            if (limit) {
                auto& slot = pending[(head + delay - 12 - ahead) % size];
                double detected = detect();
                slot.value = std::max(slot.value, detected);
                slot.advance = slot.advance ? std::min(slot.advance, ahead + 1) : ahead + 1;
            }
            auto event = pending[head];
            pending[head] = {};
            if (limit) {
                double required = event.value > ceiling ? ceiling / event.value : 1.;
                if (required < 1.) {
                    hold = std::max(hold, event.advance + 24);
                    goal = std::min(goal, required);
                    slope = std::max(slope, (gain - required) / event.advance);
                }
                if (gain > goal) {
                    gain = std::max(goal, gain - slope);
                    if (gain == goal)
                        slope = 0;
                } else if (hold > 0)
                    --hold;
                else {
                    gain += release * (1 - gain);
                    goal = gain;
                }
            } else {
                gain = goal = 1;
                slope = 0;
                hold = 0;
            }
            auto delayed = line[(head + size - delay) % size];
            // Also cover samples already in the delay when the limiter was
            // enabled or its ceiling lowered after detection.
            if (limiting && peak(delayed) * gain > ceiling) {
                gain = ceiling / peak(delayed);
                goal = std::min(goal, gain);
                hold = std::max(hold, 24);
            }
            head = (head + 1) % size;
            wet += std::clamp(targetWet - wet, -fadeStep, fadeStep);
            l[i] = float(wet * delayed.l * gain + (1 - wet) * direct.l);
            r[i] = float(wet * delayed.r * gain + (1 - wet) * direct.r);
        }
    }
};
} // namespace deep
