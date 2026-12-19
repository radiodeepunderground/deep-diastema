// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "meters.hpp"
#include <sstream>
#include <iomanip>
namespace rdu {
// Audio writes only the final stereo pair and the limiter coefficient.
// Analysis and JSON serialization belong exclusively to the socket worker.
struct Telemetry {
    deep::dsp::Tap tap;
    deep::dsp::Analysis analysis;
    deep::dsp::Meters meters;
    std::atomic<float> coefficient{1};
    static_assert(std::atomic<float>::is_always_lock_free);
    void prepare(unsigned long sr) {
        tap.rate = sr;
        meters.reset(sr, 0);
    }
    void capture(float* l, float* r, int n, double g) noexcept {
        coefficient.store(float(g), std::memory_order_relaxed);
        tap.push(l, r, n);
    }
    void tick() { meters.read(tap); }
    static double db(double x) { return 20 * std::log10(std::max(1e-6, x)); }
    std::string snapshot() {
        tick();
        if (!analysis.update(tap))
            return "{}";
        auto& a = analysis;
        std::ostringstream s;
        s.imbue(std::locale::classic());
        s << std::fixed << std::setprecision(3);
        s << "{\"frame\":" << a.last << ",\"rate\":" << meters.rate
          << ",\"sampleOver\":" << (meters.position < meters.sampleUntil ? "true" : "false")
          << ",\"trueOver\":" << (meters.position < meters.trueUntil ? "true" : "false")
          << ",\"left\":" << db(meters.ch[0].peak) << ",\"right\":" << db(meters.ch[1].peak)
          << ",\"gr\":" << -db(coefficient.load()) << ",\"corr\":";
        if (a.peak > 1e-7)
            s << a.correlation;
        else
            s << "null";
        auto metric = [&](const char* key, double x) {
            s << ",\"" << key << "\":";
            if (std::isfinite(x) && x > -120)
                s << x;
            else
                s << "null";
        };
        metric("tp", db(meters.maximum));
        metric("i", meters.integrated);
        metric("m", meters.momentary);
        metric("s", meters.shortTerm);
        s << ",\"seconds\":" << meters.blocks / 10 << ",\"fft\":[";
        for (int j = 0; j < 96; j++) {
            auto bin = [&](int k) {
                return int(std::round(20 * std::pow(1000., k / 96.) * deep::dsp::fftSize / a.rate));
            };
            int start = std::max(1, bin(j)), end = std::max(start + 1, bin(j + 1));
            double peak = -120;
            for (int k = start; k < end && k < int(a.db.size()); k++)
                peak = std::max(peak, a.db[k]);
            if (j)
                s << ',';
            s << int(std::round(peak));
        }
        // Unordered density only. No PCM or time-ordered waveform leaves the plugin.
        int grid[41 * 41]{};
        double scale = 19 / std::max(.03, a.peak);
        for (auto pair : a.signal) {
            double l = pair.real(), r = pair.imag();
            auto cell = [&](double v) { return std::clamp(20 + int(std::round(v * scale)), 0, 40); };
            grid[cell(-(l + r) * .5) * 41 + cell((l - r) * .5)]++;
        }
        s << "],\"scope\":\"";
        for (int n : grid)
            s << "0123456789abcdef"[std::min(15, int(2 * std::log2(1 + n)))];
        s << "\"}";
        return s.str();
    }
};
} // namespace rdu
