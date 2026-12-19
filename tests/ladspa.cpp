// SPDX-License-Identifier: GPL-3.0-only
#include "../plugins/ladspa/processor.hpp"
#include <cstdio>
using namespace rdu;
int main() {
    Processor p;
    if (p.prepare(0))
        return 1;
    for (int sr : {44100, 48000, 96000}) {
        if (!p.prepare(sr))
            return 2;
        float l[257], r[257], a[257], b[257], ctrl[numControls];
        p.port[0] = l;
        p.port[1] = r;
        p.port[2] = a;
        p.port[3] = b;
        for (int i = 0; i < numControls; i++) {
            ctrl[i] = ports[i].low + defaults[i] * (ports[i].high - ports[i].low);
            p.port[i + 4] = ctrl + i;
        }
        auto expected = defaults;
        for (int pass = 0; pass < 3; pass++) {
            if (pass == 1) {
                ctrl[34] = 65;
                ctrl[12] = 1;
                ctrl[13] = -2;
                expected[34] = .65;
                expected[12] = 1;
                expected[13] = 4. / 6;
            }
            if (pass == 2) {
                ctrl[5] = 1;
                expected[5] = 1;
            }
            Bridge ref;
            deep::Dynamics dyn;
            ref.prepare(sr, 257);
            ref.restore(expected);
            dyn.prepare(sr);
            p.activate();
            std::array<Change*, numControls> empty{};
            for (int j = 0; j < 90; j++) {
                for (int i = 0; i < 257; i++) {
                    l[i] = .4 * sin(.05 * (j * 257 + i));
                    r[i] = .2 * cos(.13 * (j * 257 + i));
                }
                p.run(257);
                ref.process(l, r, l, r, 257, empty, &dyn);
                for (int i = 0; i < 257; i++)
                    if (a[i] != l[i] || b[i] != r[i])
                        return 3;
            }
        }
        printf("%d Hz: neutral, Lazer FM and bypass match DSP reference\n", sr);
    }
}
