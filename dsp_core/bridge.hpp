// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "spatial.hpp"
#include "dynamics.hpp"
#include "lazer.hpp"
#include "presence.hpp"
#include "restore.hpp"
#include <array>
#include <cstdint>

namespace deep::dsp {
constexpr int numControls = 35;
using Values = std::array<double, numControls>;
constexpr Values defaults{2. / 3, 0,   2. / 3, 2. / 3, 1, 0,  .5,     .5,       .5,     0,  0, 0,
                          0,      .75, .3,     .5,     0, .5, 1. / 6, 20. / 55, 1. / 3, 0,  0, 0,
                          0,      1,   .6,     0,      0, 0,  .875,   .4,       .5,     .5, 0};
inline Params physical(const Values& v) noexcept {
    int bass = int(std::round(v[1] * 81));
    return {float(v[0] * 150),
            float(bass ? 79 + bass : 0),
            float(v[2] * 18 - 12),
            float(v[3] * 18 - 12),
            v[4] >= .5,
            v[5] >= .5,
            float(v[6] * 12 - 6),
            float(v[7] * 12 - 6),
            float(v[8] * 12 - 6),
            float(v[9] * 100),
            float(v[10] * 100),
            float(v[15] * 6 - 3),
            float(v[16]),
            float(v[23])};
}
class Bridge {
    Spatial dsp;
    Presence presence;
    Restore repair;
    Lazer lazer;
    Values values = defaults;
    bool fullChain = false;
    Params spatialParams() const noexcept {
        auto p = physical(values);
        if (fullChain) {
            // The final dynamics stage owns the output trim and global bypass.
            p.outputDb = 0;
            p.bypass = false;
        }
        return p;
    }
    double render(const float* l, const float* r, float* a, float* b, int n, Dynamics& dyn) noexcept {
        // Preserve the dry inputs before any in-place write. Scratch space is
        // bounded independently of the block size supplied by the host.
        constexpr int chunk = 256;
        float dryL[chunk], dryR[chunk];
        double peak = 0;
        for (int pos = 0; pos < n;) {
            const int count = std::min(chunk, n - pos);
            std::copy_n(l + pos, count, dryL);
            std::copy_n(r + pos, count, dryR);
            float* left = a + pos;
            float* right = b + pos;
            repair.process(dryL, dryR, left, right, count, values[29] >= .5, 12 * values[30] - 12,
                           values[31], values[32], values[33]);
            dsp.process(left, right, left, right, count);
            peak = std::max(peak, dsp.metrics().peak);
            presence.process(left, right, count, values[24] >= .5, 6 * values[25], -20 + 10 * values[26],
                             values[27], values[28], values[12] >= .5 ? 6 * values[13] - 6 : -1., false);
            lazer.process(left, right, count, values[34], false);
            dyn.process(left, right, count, values[11], values[12] >= .5, 6 * values[13] - 6,
                        values[5] >= .5, std::round(values[14] * 20) * .5, -36 + 36 * values[17],
                        1 + 3 * values[18], 5 + 55 * values[19], 50 + 450 * values[20], values[21],
                        values[22], 18 * values[3] - 12, dryL, dryR, Restore::latency);
            pos += count;
        }
        return peak;
    }

  public:
    const Values& current() const noexcept { return values; }
    std::uint64_t detected() const noexcept { return repair.detected(); }
    double applied() const noexcept { return presence.applied(); }
    bool prepare(double sr, int n) noexcept {
        if (n <= 0 || !dsp.prepare(sr, n, spatialParams()))
            return false;
        repair.reset();
        presence.prepare(sr);
        lazer.prepare(sr);
        return true;
    }
    void reset() noexcept {
        dsp.set(spatialParams());
        dsp.reset();
        presence.reset();
        lazer.reset();
        repair.reset();
    }
    void restore(const Values& v) noexcept {
        values = v;
        reset();
    }

    // One sorted queue per parameter. Consume simultaneous changes before rendering.
    template <class Queue>
    Metrics process(const float* l, const float* r, float* a, float* b, int n,
                    const std::array<Queue*, numControls>& queues, Dynamics* dyn = nullptr) noexcept {
        if (n > 0 && fullChain != (dyn != nullptr)) {
            fullChain = dyn != nullptr;
            dsp.set(spatialParams());
            dsp.reset();
        }
        struct Cursor {
            int index = 0, offset = -1;
            double value = 0;
        };
        Cursor cursors[numControls]{};
        int pos = 0;
        Metrics result{};
        do {
            int next = n;
            bool changed = false;
            for (unsigned id = 0; id < numControls; ++id) {
                auto* q = queues[id];
                if (!q)
                    continue;
                auto& c = cursors[id];
                while (true) {
                    if (c.offset < 0) {
                        if (c.index >= q->getPointCount())
                            break;
                        int offset = 0;
                        if (q->getPoint(c.index++, offset, c.value) != 0 || offset < pos ||
                            offset >= std::max(n, 1) || !std::isfinite(c.value))
                            continue;
                        c.offset = offset;
                    }
                    if (c.offset > pos) {
                        next = std::min(next, c.offset);
                        break;
                    }
                    values[id] = std::clamp(c.value, 0., 1.);
                    changed = true;
                    c.offset = -1;
                }
            }
            if (changed)
                dsp.set(spatialParams());
            if (next > pos) {
                if (dyn)
                    result.peak = std::max(result.peak,
                                           render(l + pos, r + pos, a + pos, b + pos, next - pos, *dyn));
                else {
                    dsp.process(l + pos, r + pos, a + pos, b + pos, next - pos);
                    presence.process(a + pos, b + pos, next - pos, values[24] >= .5, 6 * values[25],
                                     -20 + 10 * values[26], values[27], values[28],
                                     values[12] >= .5 ? 6 * values[13] - 6 : -1., values[5] >= .5);
                }
                auto m = dsp.metrics();
                result = {m.correlation, std::max(result.peak, m.peak), m.protection};
            }
            pos = next;
        } while (pos < n);
        return result;
    }
};
} // namespace deep::dsp
