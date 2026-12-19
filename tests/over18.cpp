// SPDX-License-Identifier: GPL-3.0-only
#include "../plugins/ladspa/telemetry.hpp"
#include <cassert>
#include <cstdio>
int main() {
    auto m = std::make_unique<rdu::Telemetry>();
    float x[4800]{}, z[4800]{};
    for (int sr : {44100, 48000, 96000}) {
        m->prepare(sr);
        m->meters.reset(sr, m->tap.end);
        for (int i = 0; i < 4800; ++i)
            x[i] = 1.15 * sin(M_PI * i / 2 + M_PI / 4);
        m->capture(x, z, 4800, 1);
        auto s = m->snapshot();
        printf("%d Hz: %.2f dBFS / %.2f dBTP\n", sr, m->db(m->meters.ch[0].peak),
               m->db(m->meters.maximum));
        assert(s.find("\"sampleOver\":false,\"trueOver\":true") != s.npos);
        for (int i = 0; i < sr * 3 / 4800 + 2; ++i) {
            m->capture(z, z, 4800, 1);
            m->tick();
        }
        s = m->snapshot();
        assert(m->meters.maximum > 1 && s.find("\"sampleOver\":false,\"trueOver\":false") != s.npos);
        z[0] = -1;
        m->capture(z, z, 4800, 1);
        z[0] = 0;
        s = m->snapshot();
        assert(s.find("\"sampleOver\":true,\"trueOver\":true") != s.npos);
    }
}
