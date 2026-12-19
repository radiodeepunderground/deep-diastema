// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "bridge.hpp"
#include <climits>
namespace rdu {
using namespace deep::dsp;
struct Spec {
    const char* key;
    double low, high;
};
constexpr Spec ports[] = {{"width_pct", 0, 150},
                          {"bass_mono_hz", 0, 160},
                          {"input_gain_db", -12, 6},
                          {"output_gain_db", -12, 6},
                          {"phase_guard", 0, 1},
                          {"bypass", 0, 1},
                          {"bass_db", -6, 6},
                          {"mid_db", -6, 6},
                          {"treble_db", -6, 6},
                          {"warmth_pct", 0, 100},
                          {"depth_pct", 0, 100},
                          {"multiband_pct", 0, 100},
                          {"limiter", 0, 1},
                          {"ceiling_dbtp", -6, 0},
                          {"lookahead_ms", 0, 10},
                          {"air_db", -3, 3},
                          {"drive_pct", 0, 100},
                          {"threshold_db", -36, 0},
                          {"ratio", 1, 4},
                          {"attack_ms", 5, 60},
                          {"release_ms", 50, 500},
                          {"low_band_pct", 0, 100},
                          {"high_band_pct", 0, 100},
                          {"clarity_pct", 0, 100},
                          {"auto_gain", 0, 1},
                          {"max_gain_db", 0, 6},
                          {"target_lufs", -20, -10},
                          {"punch_pct", 0, 100},
                          {"body_pct", 0, 100},
                          {"restore", 0, 1},
                          {"detection_dbfs", -12, 0},
                          {"sensitivity_pct", 0, 100},
                          {"declip_pct", 0, 100},
                          {"restore_mix_pct", 0, 100},
                          {"lazer_pct", 0, 100}};
static_assert(std::size(ports) == numControls);
constexpr int count = numControls + 4;
struct Change {
    double value = 0;
    int getPointCount() const noexcept { return 1; }
    int getPoint(int, int& pos, double& x) const noexcept {
        pos = 0;
        x = value;
        return 0;
    }
};
struct Processor {
    Bridge bridge;
    deep::Dynamics dyn;
    float* port[count]{};
    bool first = true;
    bool prepare(unsigned long sr) noexcept {
        if (!bridge.prepare(sr, 4096))
            return false;
        dyn.prepare(sr);
        first = true;
        return true;
    }
    void activate() noexcept {
        first = true;
        dyn.reset();
    }
    Values parameters() const noexcept {
        Values v = defaults;
        for (int i = 0; i < numControls; i++) {
            const auto& spec = ports[i];
            if (!port[i + 4] || !std::isfinite(*port[i + 4]))
                continue;
            double x = std::clamp(double(*port[i + 4]), spec.low, spec.high);
            if (i == 1)
                v[i] = x <= 0 ? 0 : (std::max(80., std::round(x)) - 79) / 81;
            else
                v[i] = (x - spec.low) / (spec.high - spec.low);
        }
        return v;
    }
    void run(unsigned long frames) noexcept {
        if (!frames || frames > INT_MAX || !port[2] || !port[3])
            return;
        if (!port[0] || !port[1]) {
            std::fill_n(port[2], frames, 0.f);
            std::fill_n(port[3], frames, 0.f);
            return;
        }
        const Values v = parameters();
        if (first) {
            bridge.restore(v);
            first = false;
        }
        std::array<Change, numControls> changes{};
        std::array<Change*, numControls> queues{};
        for (int i = 0; i < numControls; i++)
            if (v[i] != bridge.current()[i]) {
                changes[i].value = v[i];
                queues[i] = &changes[i];
            }
        bridge.process(port[0], port[1], port[2], port[3], int(frames), queues, &dyn);
    }
};
} // namespace rdu
