// SPDX-License-Identifier: GPL-3.0-only
#include "analyzer.hpp"
#include <cstdio>
using namespace deep::dsp;
int main() {
    auto storage = std::make_unique<Tap>();
    auto& tap = *storage;
    Analysis a;
    float l[fftSize], r[fftSize];
    for (int k = 0; k < 70; k++) {
        for (unsigned i = 0; i < fftSize; i++) {
            l[i] = .5 * sin(2 * M_PI * 80 * i / fftSize);
            r[i] = (k % 2 ? 1 : -1) * l[i];
        }
        tap.push(l, r, fftSize);
        if (!a.update(tap) || fabs(a.db[80] + 6.0206) > .001 ||
            fabs(a.correlation - (k % 2 ? 1 : -1)) > 1e-5 || a.update(tap))
            return 1;
    }
    puts("FFT, correlation +/-1, ring wrap and idle OK");
}
