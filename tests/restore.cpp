// SPDX-License-Identifier: GPL-3.0-only
#include <numbers>
#include "restore.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
using namespace deep;
using Buffer = std::array<float, 16384>;
#define REQUIRE(x)                                                                                      \
    do {                                                                                                \
        if (!(x)) {                                                                                     \
            std::fprintf(stderr, "Restore check failed at %d\n", __LINE__);                             \
            std::abort();                                                                               \
        }                                                                                               \
    } while (false)
int main() {
    for (int sr : {44100, 48000, 96000, 192000}) {
        Buffer original{}, clipped{};
        for (int i = 0; i < int(original.size()); i++) {
            original[i] = float(1.05 * std::sin(2 * std::numbers::pi * 1000 * i / sr));
            clipped[i] = std::clamp(original[i], -.9f, .9f);
        }
        auto render = [](Buffer x, int block, bool on, double mix, bool detect) {
            Restore d;
            Buffer y = x;
            for (int i = 0; i < int(x.size()); i += block) {
                int n = std::min(block, int(x.size()) - i);
                d.process(x.data() + i, y.data() + i, x.data() + i, y.data() + i, n, on, -1.5, .4, .5,
                          mix);
            }
            REQUIRE(x == y);
            REQUIRE((d.detected() > 0) == detect);
            return x;
        };
        auto dry = render(clipped, 64, false, 1, true);
        auto wet = render(clipped, 127, true, 1, true);
        REQUIRE(wet == render(clipped, 1, true, 1, true));
        REQUIRE(dry == render(clipped, 512, true, 0, true));
        auto clean = render(original, 33, true, 1, false);
        double before = 0, after = 0;
        for (int i = Restore::latency; i < int(wet.size()); i++) {
            int j = i - Restore::latency;
            REQUIRE(dry[i] == clipped[j] && clean[i] == original[j]);
            if (std::abs(original[j]) < .9)
                REQUIRE(wet[i] == dry[i]);
            before += std::pow(dry[i] - original[j], 2);
            after += std::pow(wet[i] - original[j], 2);
        }
        REQUIRE(after < before);
        std::printf("Restore %d Hz: RMS error change %.2f dB; clean, dry and block boundaries OK\n", sr,
                    10 * std::log10(after / before));
    }
}
