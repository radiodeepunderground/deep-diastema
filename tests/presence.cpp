// SPDX-License-Identifier: GPL-3.0-only
#include "presence.hpp"
#include <cstdio>
#include <cstdlib>
using deep::Presence;
#define check(b)                                                                                        \
    if (!(b)) {                                                                                         \
        std::fprintf(stderr, "failed %d\n", __LINE__);                                                  \
        std::abort();                                                                                   \
    }
int main() {
    for (int sr : {44100, 48000, 96000, 192000}) {
        Presence stage;
        stage.prepare(sr);
        auto tone = [&](double db, int seconds, double max = 6., int duty = 100) {
            double amplitude = pow(10., db / 20);
            for (int j = 0; j < seconds * sr; j++) {
                float a = j % (sr / 10) < sr * duty / 1000
                              ? amplitude * sin(2 * std::numbers::pi * 1000 * j / sr)
                              : 0;
                float b = a;
                stage.process(&a, &b, 1, true, max, -14, 0, 0, -1.5, false);
                check(a == b && fabs(a) <= std::max(amplitude, .8414) + 1e-6);
            }
            return 20 * log10(stage.applied());
        };
        double quiet = tone(-20, 10), strong = tone(-4, 3);
        check(quiet > 5.9 && quiet <= 6.001 && strong == 0);
        stage.reset();
        double sparse = tone(-4, 10, 6, 3);
        check(sparse > 1 && sparse <= 2.51);
        double silent = tone(-160, 2);
        check(silent < .001);
        stage.reset();
        check(tone(-25, 8, 2) > 1.95 && stage.applied() <= pow(10., 2. / 20));
        float a = .25, b = -.125;
        stage.process(&a, &b, 1, true, 6, -14, 1, 1, -1.5, true);
        check(a == .25 && b == -.125);
        stage.reset();
        float l[128]{}, r[128]{};
        for (int i = 0; i < sr / 128; i++)
            stage.process(l, r, 128, false, 6, -14, 1, 0, -1.5, false);
        for (int i = 0; i < 128; i++)
            l[i] = r[i] = .25;
        stage.process(l, r, 128, false, 6, -14, 1, 0, -1.5, false);
        check(l[64] > .30 && l[64] == r[64]);
        stage.reset();
        for (int i = 0; i < sr / 2; i++) {
            a = b = .2;
            stage.process(&a, &b, 1, false, 6, -14, 0, 1, -1.5, false);
        }
        check(a > .245 && a == b);
        printf("%d Hz: quiet %+.2f dB; dense -4 dBFS %+.2f; sparse -4 dBFS %+.2f; silence %+.2f\n", sr,
               quiet, strong, sparse, silent);
    }
}
