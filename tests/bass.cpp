// SPDX-License-Identifier: GPL-3.0-only
#include "spatial.hpp"
#include <cstdio>
#include <cstdlib>
double measure(int sr, int freq, int bass, float width) {
    deep::Spatial d;
    if (!d.prepare(sr, 1, {width, float(bass), 0, 0, true}))
        std::abort();
    double input = 0, output = 0;
    for (int i = 0; i < sr; ++i) {
        double t = 2 * std::numbers::pi * i / sr;
        float mid = .3 * sin(500 * t), side = .1 * sin(freq * t), l = mid + side, r = mid - side, a, b;
        d.process(&l, &r, &a, &b, 1);
        if (std::abs(a + b - l - r) > 1e-6)
            std::abort();
        if (i >= sr / 2) {
            input += side * side;
            output += (a - b) * (a - b) * .25;
        }
    }
    return 10 * log10(output / input);
}
int main() {
    for (int sr : {44100, 48000, 96000, 192000}) {
        if (measure(sr, 40, 100, 129.9) > -14 || measure(sr, 60, 100, 129.9) > -9 ||
            measure(sr, 60, 160, 129.9) > -15 || measure(sr, 4000, 100, 129.9) < 2 ||
            std::abs(measure(sr, 40, 0, 100)) > .001)
            return 1;
    }
    for (int f : {20, 40, 60, 100, 160, 4000})
        printf("Side %d Hz, width 129.9%%: OFF %.2f / 100 %.2f / 160 %.2f dB\n", f,
               measure(48000, f, 0, 129.9), measure(48000, f, 100, 129.9),
               measure(48000, f, 160, 129.9));
}
