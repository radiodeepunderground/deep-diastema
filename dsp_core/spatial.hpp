// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace deep {
struct Params {
    float width = 100, bassHz = 0, inputDb = 0, outputDb = 0;
    bool guard = true, bypass = false;
    float bassDb = 0, midDb = 0, trebleDb = 0, warmth = 0, depth = 0, airDb = 0, drive = 0, clarity = 0;
};
struct Metrics {
    double correlation = 0, peak = 0, protection = 0;
};
class Spatial {
    struct Controls {
        double width, bass, cut, inputGain, outputGain, guard, wet, bassDb, midDb, trebleDb, warmth,
            depth, air, drive, clarity;
    };
    // Complementary low, middle and high bands with shared cutoff frequencies.
    struct Split {
        double lo = 0, hi = 0, air = 0;
        double step(double x, double& state, double k) noexcept {
            double delta = (x - state) * k;
            double out = state + delta;
            state = clean(out + delta);
            return out;
        }
    } midSplit, sideSplit;
    double kLow = 0, kHigh = 0, kAir = 0;
    Controls now{}, target{};
    double rate = 48000, smooth = 0, meter = 0, attack = 0, release = 0;
    double low2 = 0, low = 0, ll = 0, rr = 0, lr = 0, risk = 0, peak = 0;
    static double bound(double x, double def, double a, double b) noexcept {
        return std::isfinite(x) ? std::clamp(x, a, b) : def;
    }
    static double clean(double x) noexcept { return std::isfinite(x) && std::abs(x) > 1e-30 ? x : 0.; }
    double pole(double seconds) const noexcept { return -std::expm1(-1 / (rate * seconds)); }
    double corr() const noexcept {
        return ll > 1e-16 && rr > 1e-16 ? std::clamp(lr / std::sqrt(ll * rr), -1., 1.) : 0.;
    }

  public:
    bool prepare(double sr, std::size_t maxBlock, Params p = {}) noexcept {
        if (!std::isfinite(sr) || sr < 8000 || sr > 192000 || !maxBlock)
            return false;
        rate = sr;
        smooth = pole(.010);
        meter = pole(.100);
        attack = pole(.080);
        release = pole(.400);
        auto cutoff = [&](double hz) {
            double t = std::tan(std::numbers::pi * std::min(hz / rate, .42));
            return t / (1 + t);
        };
        kLow = cutoff(180);
        kHigh = cutoff(4200);
        kAir = cutoff(10000);
        set(p);
        reset();
        return true;
    }
    // Call from the audio thread at block boundaries, never concurrently.
    void set(Params p) noexcept {
        double f = bound(p.bassHz, 0, 0, 160);
        auto gain = [](double db) { return std::pow(10., bound(db, 0, -12, 6) / 20); };
        auto delta = [](double db) { return std::pow(10., bound(db, 0, -6, 6) / 20) - 1; };
        target = {bound(p.width, 100, 0, 150) / 100,
                  double(f > 0),
                  -std::expm1(-2 * std::numbers::pi * std::max(80., f > 0 ? f : 100.) / rate),
                  gain(p.inputDb),
                  gain(p.outputDb),
                  double(p.guard),
                  double(!p.bypass),
                  delta(p.bassDb),
                  delta(p.midDb),
                  delta(p.trebleDb),
                  bound(p.warmth, 0, 0, 100) / 100,
                  bound(p.depth, 0, 0, 100) / 100,
                  delta(p.airDb),
                  bound(p.drive, 0, 0, 1),
                  bound(p.clarity, 0, 0, 1)};
    }
    void reset() noexcept {
        midSplit = {};
        sideSplit = {};
        now = target;
        low2 = low = ll = rr = lr = risk = peak = 0;
    }
    Metrics metrics() const noexcept { return {corr(), peak, risk * now.guard}; }
    void process(const float* l, const float* r, float* a, float* b, std::size_t n) noexcept {
        if (!n)
            return;
        peak = 0;
        for (std::size_t i = 0; i < n; ++i) {
            auto move = [&](double& x, double to) { x = clean(x + smooth * (to - x)); };
            move(now.width, target.width);
            move(now.bass, target.bass);
            move(now.cut, target.cut);
            move(now.inputGain, target.inputGain);
            move(now.outputGain, target.outputGain);
            move(now.guard, target.guard);
            move(now.wet, target.wet);
            double x = bound(clean(l[i]), 0, -16, 16), y = bound(clean(r[i]), 0, -16, 16);
            double m = (x + y) * .5 * now.inputGain, s = (x - y) * .5 * now.inputGain;
            low = clean(low + now.cut * (s - low));
            // Keep the second high-pass warm even while Bass Mono is off.
            double high = s - low;
            low2 = clean(low2 + now.cut * (high - low2));
            double protectedSide = high - now.bass * low2;
            double side = protectedSide * now.width + low * (1 - now.bass) * std::min(1., now.width);
            auto avg = [&](double& z, double v) { z = clean(z + meter * (v - z)); };
            avg(ll, x * x);
            avg(rr, y * y);
            avg(lr, x * y);
            double danger = std::clamp((-corr() - .1) / .6, 0., 1.);
            risk = clean(risk + (danger > risk ? attack : release) * (danger - risk));
            // Only retract added width, never suppress original anti-phase content.
            side -= now.guard * risk * std::max(0., now.width - 1) * protectedSide;
            move(now.bassDb, target.bassDb);
            move(now.midDb, target.midDb);
            move(now.trebleDb, target.trebleDb);
            move(now.warmth, target.warmth);
            move(now.depth, target.depth);
            move(now.air, target.air);
            move(now.drive, target.drive);
            move(now.clarity, target.clarity);
            // Warmth is a gentle tilt. Depth lifts only existing Side mids.
            auto tone = [&](double u, Split& state, double depth) {
                double bass = state.step(u, state.lo, kLow);
                double body = state.step(u, state.hi, kHigh);
                double air = state.step(u, state.air, kAir);
                return u + (u - air) * now.air + bass * (now.bassDb + .15 * now.warmth) +
                       (body - bass) * (now.midDb + depth) +
                       (u - body) * (now.trebleDb - .12 * now.warmth + .22 * now.clarity);
            };
            m = tone(m, midSplit, 0);
            side = tone(side, sideSplit, .22 * now.depth * (1 - now.guard * risk));
            if (now.drive > 0) {
                m += now.drive * (std::tanh(1.6 * m) / 1.6 - m);
                side += now.drive * (std::tanh(1.6 * side) / 1.6 - side);
            }
            auto mix = [&](double dry, double wet) {
                double out = clean(dry + now.wet * (wet * now.outputGain - dry));
                peak = std::max(peak, std::abs(out));
                return float(out);
            };
            a[i] = mix(x, m + side);
            b[i] = mix(y, m - side);
        }
    }
};
} // namespace deep
