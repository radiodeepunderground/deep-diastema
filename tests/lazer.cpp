// SPDX-License-Identifier: GPL-3.0-only
#include "bridge.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>

#define check(x)                                                                                        \
    do {                                                                                                \
        if (!(x)) {                                                                                     \
            std::fprintf(stderr, "Lazer test failed: %d\n", __LINE__);                                  \
            std::abort();                                                                               \
        }                                                                                               \
    } while (false)
using namespace deep;
struct Queue {
    int getPointCount() const { return 1; }
    int getPoint(int, int& pos, double& value) const {
        pos = 777;
        value = .65;
        return 0;
    }
};
static double measure(int frequency, float amplitude) {
    Lazer dsp;
    dsp.prepare(48000);
    double before = 0, after = 0;
    for (int i = 0; i < 144000; i++) {
        float x = amplitude * std::sin(2 * std::numbers::pi * frequency * i / 48000);
        float l = x, r = x;
        dsp.process(&l, &r, 1, .65, false);
        check(l == r);
        if (i >= 96000) {
            before += x * x;
            after += l * l;
        }
    }
    return 10 * std::log10(after / before);
}
int main() {
    for (double rate : {8000, 44100, 48000, 96000, 192000}) {
        Lazer dsp;
        dsp.prepare(rate);
        constexpr int n = 8192;
        std::array<float, n> x{}, a{}, b{};
        for (int i = 0; i < n; i++)
            x[i] = float(.75 * std::sin(i * .1) + .15 * std::cos(i * 1.6));
        a = b = x;
        dsp.process(a.data(), b.data(), n, 0, false);
        check(a == x && b == x);
        dsp.reset();
        dsp.process(a.data(), b.data(), n, .65, false);
        check(a == b && a != x);
        auto ref = a;
        for (float ratio : {-1.f, 0.f, .5f, 1.f}) {
            dsp.reset();
            a = x;
            for (int i = 0; i < n; i++)
                b[i] = x[i] * ratio;
            for (int i = 0; i < n; i += 97)
                dsp.process(&a[i], &b[i], std::min(n - i, 97), .65, false);
            check(a == ref);
            for (int i = 0; i < n; i++)
                check(b[i] == a[i] * ratio);
        }
        a = b = x;
        dsp.process(a.data(), b.data(), n, 0, false);
        for (int i = int(rate * .011); i < n; i++)
            check(a[i] == x[i] && b[i] == x[i]);
        dsp.reset();
        a = b = x;
        dsp.process(a.data(), b.data(), n, 1, true);
        check(a == x && b == x);
        a.fill(0);
        b.fill(0);
        dsp.process(a.data(), b.data(), n, 1, false);
        for (int i = 0; i < n; i++)
            check(a[i] == 0 && b[i] == 0);
        a[17] = NAN;
        b[54] = INFINITY;
        dsp.process(a.data(), b.data(), n, 1, false);
        for (int i = 0; i < n; i++)
            check(std::isfinite(a[i]) && std::isfinite(b[i]));

        dsp::Bridge bridge;
        Dynamics dyn;
        check(bridge.prepare(rate, n));
        dyn.prepare(rate);
        auto v = dsp::defaults;
        std::array<Queue*, dsp::numControls> qs{};
        Queue change;
        qs[34] = &change;
        bridge.process(x.data(), x.data(), a.data(), b.data(), n, qs, &dyn);
        int delay = Restore::latency + dyn.latency();
        check(delay == 60 + int(std::round(.01 * rate)));
        check(a == b && bridge.current()[34] == .65);
        // The automation point is consumed after Restore's 48-sample FIFO.
        const int changeOut = 777 + dyn.latency();
        for (int i = 0; i < changeOut; i++)
            check(a[i] == (i < delay ? 0 : x[i - delay]));
        check(!std::equal(a.begin() + changeOut, a.end(), x.begin() + changeOut - delay));
        qs = {};
        v[34] = .65;
        v[12] = 1;
        v[13] = 4. / 6.;
        for (int bypass : {0, 1}) {
            v[5] = bypass;
            bridge.restore(v);
            dyn.reset();
            for (int i = 0; i < n; i++)
                a[i] = b[i] = x[i] * 2;
            bridge.process(a.data(), b.data(), a.data(), b.data(), n, qs, &dyn);
            check(a == b);
            for (int i = 0; i < n; i++) {
                if (bypass)
                    check(a[i] == (i < delay ? 0 : 2 * x[i - delay]));
                else
                    check(std::abs(a[i]) <= std::pow(10., -2. / 20));
            }
        }
    }
    for (int hz : {60, 300, 2000, 9000, 18000}) {
        double soft = measure(hz, .05f), loud = measure(hz, .80f);
        std::printf("Lazer 65%% %d Hz, RMS change (0.05 / 0.80 peak): %+.2f / %+.2f dB\n", hz, soft,
                    loud);
        check(soft > 0 && soft < 1.6 && loud < -1. && loud > -9.);
    }
    std::puts("Lazer: neutral, mono, stereo link, block size, silence, automation, latency, ceiling and "
              "bypass OK");
}
