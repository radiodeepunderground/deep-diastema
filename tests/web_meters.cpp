// SPDX-License-Identifier: GPL-3.0-only
#include "../plugins/ladspa/live.hpp"
#include <cassert>
#include <iostream>
int main() {
    auto engine = std::make_unique<rdu::LiveProcessor>();
    assert(engine->prepare(48000));
    float l[480], r[480], ctrl[rdu::numControls];
    auto& p = *engine;
    p.port[0] = p.port[2] = l;
    p.port[1] = p.port[3] = r;
    for (int i = 0; i < rdu::numControls; i++) {
        auto s = rdu::ports[i];
        ctrl[i] = s.low + rdu::defaults[i] * (s.high - s.low);
        p.port[i + 4] = ctrl + i;
    }
    for (int mode = 0; mode < 4; mode++) {
        for (int j = 0; j < 400; j++) {
            if (mode == 3) {
                ctrl[12] = 1;
                ctrl[13] = -6;
            }
            for (int i = 0; i < 480; i++) {
                l[i] = float((mode == 0 ? 0 : mode == 3 ? .98 : .1) * sin(i * M_PI / 24));
                r[i] = mode == 2 ? -l[i] : l[i];
            }
            p.run(480);
            if (j % 10 == 0)
                p.telemetry.tick();
        }
        std::cout << p.command("meters") << std::endl;
        assert(p.command("meters") == "{}");
    }
}
