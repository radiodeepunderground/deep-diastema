// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace deep {
// FM-4 inspired parallel path. No FM pre-emphasis, clipping or added delay.
// One gain per stereo pair in each band, including the final peak stage.
class Lazer {
    struct Frame {
        double l = 0, r = 0;
        Frame operator-(Frame x) const noexcept { return {l - x.l, r - x.r}; }
        Frame operator+(Frame x) const noexcept { return {l + x.l, r + x.r}; }
        Frame operator*(double k) const noexcept { return {l * k, r * k}; }
        double peak() const noexcept { return std::max(std::abs(l), std::abs(r)); }
    };
    static double clean(double x) noexcept { return std::abs(x) < 1e-28 ? 0 : x; }
    // Bilinear first-order low pass. Differences of adjacent outputs
    // reconstruct the input at unity, including with a parallel dry signal.
    struct Split {
        Frame state{};
        Frame low(Frame x, double k) noexcept {
            Frame d = (x - state) * k;
            Frame y = state + d;
            state = {clean(y.l + d.l), clean(y.r + d.r)};
            return y;
        }
    };
    struct Level {
        double energy = 0, gain = 1;
        double follow(double peak, double k) noexcept {
            energy = clean(energy + k * (peak * peak - energy));
            return std::sqrt(energy);
        }
    };
    struct State {
        Split input, bass, mid, high;
        Level agc[2], dep[4];
        double gate = 0, peak = 0, mix = 0;
        bool first = true;
    } s;
    double prep = 0, lo = 0, mid = 0, hi = 0, step = 0;
    double rms = 0, down = 0, up = 0, gateRelease = 0;
    double attack[4]{}, release[4]{}, peakAttack = 0, peakRelease = 0;

    Frame level(Frame x, int i) noexcept {
        auto& control = s.agc[i];
        double p = control.follow(x.peak(), rms);
        // Modest bidirectional gain riding. Avoid lifting empty bands or noise.
        double ref = i == 0 ? .14 : .11;
        double goal = std::clamp(std::sqrt(ref / std::max(p, .001)), .60, 1.30);
        if (p < .01 || s.gate < .01)
            goal = 1;
        control.gain += (goal - control.gain) * (goal < control.gain ? down : up);
        return x * control.gain;
    }
    Frame compress(Frame x, int i) noexcept {
        constexpr double threshold[] = {.125, .10, .0794, .0501};
        auto& control = s.dep[i];
        double p = control.follow(x.peak(), rms);
        if (s.gate >= .01) {
            double goal = std::sqrt(threshold[i] / std::max(p, threshold[i]));
            // Release faster after shallow reduction. Hold gain through gaps.
            double k = goal < control.gain ? attack[i] : release[i] * (.5 + .5 * control.gain);
            control.gain += k * (goal - control.gain);
        }
        return x * control.gain;
    }
    Frame wet(Frame x) noexcept {
        double p = x.peak();
        s.gate = std::max(p, clean(s.gate * (1 - gateRelease)));
        Frame a = s.input.low(x, prep);
        Frame y = level(a, 0) + level(x - a, 1);
        Frame b = s.bass.low(y, lo), c = s.mid.low(y, mid), d = s.high.low(y, hi);
        Frame z = compress(b, 0) + compress(c - b, 1) + compress(d - c, 2) + compress(y - d, 3);
        // Gentle broadband peak compression. The downstream limiter owns the ceiling.
        p = z.peak();
        s.peak = clean(s.peak + (p - s.peak) * (p > s.peak ? peakAttack : peakRelease));
        return z * (s.peak > .65 ? std::max(.5012, std::sqrt(.65 / s.peak)) : 1.);
    }

  public:
    void reset() noexcept { s = {}; }
    void prepare(double rate) noexcept {
        reset();
        auto cutoff = [rate](double hz) {
            double t = std::tan(std::numbers::pi * std::min(hz / rate, .42));
            return t / (1 + t);
        };
        auto pole = [rate](double ms) { return -std::expm1(-1000 / (rate * ms)); };
        prep = cutoff(400);
        lo = cutoff(100);
        mid = cutoff(700);
        hi = cutoff(5000);
        rms = pole(15);
        down = pole(100);
        up = pole(950);
        gateRelease = pole(40);
        constexpr double times[] = {30, 18, 10, 6};
        for (int i = 0; i < 4; i++) {
            attack[i] = pole(times[i]);
            release[i] = pole(120 + 7 * times[i]);
        }
        peakAttack = pole(.8);
        peakRelease = pole(90);
        step = 1 / (.010 * rate);
    }
    void process(float* l, float* r, int n, double amount, bool bypass) noexcept {
        if (n <= 0)
            return;
        double target = std::isfinite(amount) ? std::clamp(amount, 0., 1.) : 0.;
        if (bypass) {
            if (s.mix > 0)
                reset();
            s.first = false;
            return;
        }
        if (s.first) {
            s.mix = target;
            s.first = false;
        }
        for (int i = 0; i < n; i++) {
            if (s.mix == 0 && target == 0)
                return;
            s.mix += std::clamp(target - s.mix, -step, step);
            if (s.mix == 0) {
                reset();
                s.first = false;
                return;
            }
            auto input = [](float v) { return std::isfinite(v) ? double(v) : 0.; };
            Frame x{input(l[i]), input(r[i])};
            Frame z = x + (wet(x) - x) * s.mix;
            l[i] = float(z.l);
            r[i] = float(z.r);
        }
    }
};
} // namespace deep
