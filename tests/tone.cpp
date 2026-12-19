// SPDX-License-Identifier: GPL-3.0-only
#include "spatial.hpp"
#include <cstdio>
#include <cstdlib>
using namespace deep;
static void check(bool b) {
    if (!b)
        std::abort();
}
static double response(Params p, int frequency, bool side = false) {
    Spatial dsp;
    check(dsp.prepare(48000, 1, p));
    double in = 0, out = 0;
    for (int i = 0; i < 9600; i++) {
        float l = .25 * sin(2 * std::numbers::pi * frequency * i / 48000), r = side ? -l : l;
        float a, b;
        dsp.process(&l, &r, &a, &b, 1);
        check(std::isfinite(a) && (side ? a == -b : a == b));
        if (p.bypass)
            check(l == a && r == b);
        if (i >= 4800) {
            in += l * l;
            out += a * a;
        }
    }
    return 10 * log10(out / in);
}
int main() {
    Params p;
    p.bassDb = 6;
    check(response(p, 30) > 5 && response(p, 12000) < .1);
    p = {};
    p.midDb = 6;
    check(response(p, 900) > 5 && response(p, 20) < 1);
    p = {};
    p.trebleDb = 6;
    check(response(p, 15000) > 5 && response(p, 30) < .1);
    p = {};
    p.warmth = 100;
    check(response(p, 40) > 1 && response(p, 15000) < -.8);
    p = {};
    p.depth = 100;
    p.guard = false;
    check(response(p, 900, true) > 1 && fabs(response(p, 900)) < 1e-6);
    p.bassDb = 6;
    p.midDb = -6;
    p.trebleDb = 6;
    p.warmth = 100;
    p.bypass = true;
    response(p, 900, true);
    response(p, 900);
    puts("EQ selectivity, warmth, depth, mono and full bypass OK");
}
