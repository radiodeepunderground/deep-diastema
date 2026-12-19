// SPDX-License-Identifier: GPL-3.0-only
#include "spatial.hpp"
#include <cstdio>
#include <cstdlib>
#include <bit>
int main(int argc, char** argv) {
    static_assert(std::endian::native == std::endian::little && sizeof(float) == 4);
    if (argc != 8) {
        std::fprintf(stderr, "rate width bassHz inputDb outputDb guard bypass\n");
        return 2;
    }
    float v[7];
    for (int i = 0; i < 7; i++) {
        char* end = nullptr;
        v[i] = std::strtof(argv[i + 1], &end);
        if (end == argv[i + 1] || *end || !std::isfinite(v[i]))
            return 2;
    }
    if (v[1] < 0 || v[1] > 150 || (v[2] != 0 && (v[2] < 80 || v[2] > 160)) || v[3] < -12 || v[3] > 6 ||
        v[4] < -12 || v[4] > 6 || (v[5] != 0 && v[5] != 1) || (v[6] != 0 && v[6] != 1))
        return 2;
    deep::Spatial dsp;
    if (!dsp.prepare(v[0], 1024, {v[1], v[2], v[3], v[4], bool(v[5]), bool(v[6])}))
        return 2;
    float buf[2048], l[1024], r[1024];
    double peak = 0;
    while (auto bytes = std::fread(buf, 1, sizeof buf, stdin)) {
        if (bytes % 8)
            return 3;
        auto n = bytes / 8;
        for (size_t i = 0; i < n; ++i) {
            l[i] = buf[i * 2];
            r[i] = buf[i * 2 + 1];
        }
        dsp.process(l, r, l, r, n);
        peak = std::max(peak, dsp.metrics().peak);
        for (size_t i = 0; i < n; ++i) {
            buf[i * 2] = l[i];
            buf[i * 2 + 1] = r[i];
        }
        if (std::fwrite(buf, 1, bytes, stdout) != bytes)
            return 3;
    }
    std::fprintf(stderr, "peak=%.8f correlation_in_end=%.5f%s\n", peak, dsp.metrics().correlation,
                 peak > 1 ? " WARNING: over 0 dBFS" : "");
    return std::ferror(stdin) || std::fflush(stdout) ? 3 : 0;
}
