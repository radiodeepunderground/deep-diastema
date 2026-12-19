// SPDX-License-Identifier: GPL-3.0-only
#include "../plugins/ladspa/processor.hpp"
#include <array>
#include <cstdlib>
#include <cstdio>

namespace {
using Controls = std::array<float, rdu::numControls>;
constexpr int start = 8192, frames = 20000;
using Wave = std::array<float, frames>;

void require(bool condition) {
    if (!condition)
        std::abort();
}
Controls neutral() {
    Controls c{};
    for (int i = 0; i < rdu::numControls; i++) {
        auto s = rdu::ports[i];
        c[i] = s.low + rdu::defaults[i] * (s.high - s.low);
    }
    return c;
}
Wave render(Controls c, const Wave& src, int rate, int block, bool toggle, bool opposed) {
    rdu::Processor processor;
    require(processor.prepare(rate));
    Wave left = src, right = src;
    if (opposed)
        for (float& x : right)
            x = -x;
    for (int i = 0; i < rdu::numControls; i++)
        processor.port[i + 4] = &c[i];
    int pos = 0;
    for (int end : {start, start + 100, start + 170, start + 4800, frames}) {
        if (toggle && pos)
            c[5] = 1 - c[5];
        while (pos < end) {
            int count = std::min(block, end - pos);
            processor.port[0] = processor.port[2] = left.data() + pos;
            processor.port[1] = processor.port[3] = right.data() + pos;
            processor.run(count);
            pos += count;
        }
    }
    for (int i = 0; i < frames; i++)
        require(left[i] == (opposed ? -right[i] : right[i]));
    return left;
}
} // namespace
int main() {
    const Controls signature = {116, 105,   2,   -6.1f, 1,  0,   .4f,   .3f, .7f, 45, 60, 38,
                                1,   -2.7f, 3,   .7f,   0,  -18, 1.5f,  32,  160, 0,  0,  48,
                                0,   6,     -14, 32,    62, 0,   -1.5f, 40,  50,  50, 0};
    auto boosted = neutral();
    boosted[2] = 6;
    boosted[12] = 1;
    boosted[13] = -2.7f;
    for (int sr : {44100, 48000, 96000, 192000}) {
        Wave tone{};
        int delay = 60 + int(std::round(.01 * sr));
        for (auto c : {signature, boosted}) {
            const bool opposed = c == signature;
            const int begin = opposed ? start - 384 : 0;
            for (int i = 0; i < frames; i++)
                tone[i] = i < begin
                              ? 0.f
                              : float(.99 * std::sin(2 * std::numbers::pi * 1000 * (i - begin) / sr));
            auto out = render(c, tone, sr, 256, true, opposed);
            auto wet = render(c, tone, sr, 256, false, opposed);
            require(out == render(c, tone, sr, 97, true, opposed));
            float peak = 0;
            for (int i = 0; i < frames; i++) {
                peak = std::max(peak, std::abs(out[i]));
                require(std::isfinite(out[i]) && std::abs(out[i]) <= .990001f);
                if (i >= start + 170 + sr / 200 + 2 && i < start + 4800)
                    require(out[i] == tone[i - delay]);
                if (i > start + 4800 + sr / 200 + 2)
                    require(out[i] == wet[i]);
            }
            std::printf("%d Hz, %s, bypass peak %.3f dBFS\n", sr, opposed ? "Signature" : "Input +6",
                        20 * std::log10(peak));
        }
    }
    for (int stage : {11, 16}) {
        auto a = neutral();
        a[stage] = 100;
        auto b = a;
        b[2] = 6;
        b[3] = -6;
        Wave tone{};
        for (int i = 0; i < frames; i++)
            tone[i] = .6 * std::sin(i * .1);
        auto ref = render(a, tone, 48000, 511, false, false);
        auto test = render(b, tone, 48000, 511, false, false);
        double diff = 0;
        for (int i = frames / 2; i < frames; i++)
            diff += std::abs(ref[i] - test[i]);
        require(diff > 10);
    }
    auto c = neutral();
    c[3] = 6;
    c[12] = 1;
    c[13] = -3;
    Wave dc{};
    dc.fill(.98f);
    for (float sample : render(c, dc, 48000, 127, false, false))
        require(std::abs(sample) < .708);
    puts("Input drives nonlinear stages, output trim stays before limiter");
}
