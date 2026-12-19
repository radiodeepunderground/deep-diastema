// SPDX-License-Identifier: GPL-3.0-only
#include "dynamics.hpp"
#include <cstdio>
#include <array>
using deep::Dynamics;
int main(int argc, char** argv) {
    Dynamics d;
    for (int rate : {44100, 48000, 96000, 192000}) {
        d.prepare(rate);
        for (double ms : {0., 3., 10.}) {
            d.reset();
            int first = -1;
            for (int i = 0; i < 6000; i++) {
                float a = i == 3000 ? 1.5f : .1f, b = a;
                d.process(&a, &b, 1, 0, true, -1.5, false, ms);
                if (i > 2200 && a < .09999f && first < 0)
                    first = i;
                if (a > .85f || a != b)
                    return 4;
            }
            int measured = 3000 + d.latency() - first;
            if (std::abs(measured - int(std::round(rate * .001 * ms))) > 10)
                return 5;
            if (rate == 48000 && argc == 1)
                std::printf("%.1f ms: reduction starts %d samples before transient\n", ms, measured);
        }
        d.reset();
        float impulse = 2, other = 2;
        d.process(&impulse, &other, 1, 0, false, 0, false);
        for (int i = 1; i <= d.latency(); i++) {
            impulse = other = 0;
            d.process(&impulse, &other, 1, 0, true, -3, false);
            if (impulse > .708 || impulse != other)
                return 6;
        }
        d.reset();
        float l[2048]{}, r[2048]{};
        l[0] = 1;
        r[0] = -.5;
        d.process(l, r, 2048, 1, true, -1.5, true);
        for (int i = 0; i < 2048; i++)
            if (l[i] != (i == d.latency() ? 1 : 0) || r[i] != -.5 * l[i])
                return 1;
        d.reset();
        for (int j = 0; j < 200; j++) {
            for (int i = 0; i < 512; i++)
                l[i] = r[i] = .8;
            d.process(l, r, 512, 1, false, -1.5, false);
        }
        if (!(l[511] > .30 && l[511] < .34 && l[511] == r[511]))
            return 2;
        d.reset();
        for (int j = 0; j < 128; j++) {
            for (int i = 0; i < 512; i++)
                l[i] = r[i] = 1.2 * std::sin(std::numbers::pi * (i * .5 + .25));
            d.process(l, r, 512, 0, true, -1.5, false);
            for (int i = 0; i < 512; i++)
                if (std::abs(l[i]) > .6 || l[i] != r[i])
                    return 3;
            if (rate == 48000 && argc > 1)
                std::fwrite(l, sizeof(float), 512, stdout);
        }
    }
    if (argc == 1)
        std::puts("Dynamics: bypass alignment, linked compression and intersample limiting OK");
    (void)argv;
}
