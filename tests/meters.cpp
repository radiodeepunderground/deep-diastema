// SPDX-License-Identifier: GPL-3.0-only
#include "meters.hpp"
#include <cstdio>
using namespace deep::dsp;
int main() {
    auto storage = std::make_unique<Tap>();
    auto& t = *storage;
    for (unsigned sr : {44100, 48000, 96000, 192000}) {
        t.rate = sr;
        Meters m;
        m.reset(sr, t.end);
        float a[256];
        for (unsigned n = 0; n < sr * 4; n += 256) {
            for (int i = 0; i < 256; i++)
                a[i] = .1 * sin(2 * M_PI * 1000 * (n + i) / sr);
            t.push(a, a, 256);
            m.read(t);
        }
        printf("%u Hz: %.3f LUFS-I, %.3f dBTP\n", sr, m.integrated, 20 * log10(m.maximum));
        if (!(fabs(m.integrated + 20) < .15 && fabs(m.shortTerm + 20) < .15 &&
              fabs(m.maximum - .1) < .002))
            return 1;
        m.reset(sr, t.end);
        for (int i = 0; i < 256; i++)
            a[i] = .8 * sin(M_PI * i / 2 + M_PI / 4);
        t.push(a, a, 256);
        m.read(t);
        if (!(m.maximum > .79 && m.maximum < .86 && m.ch[0].peak < .57))
            return 2;
        for (unsigned i = 0; i < sr / 256; i++)
            t.push(a, a, 256);
        m.read(t);
        if (m.interrupted || m.position != t.end.load())
            return 4;
        for (unsigned i = 0; i <= t.samples.size() / 256; i++)
            t.push(a, a, 256);
        m.read(t);
        if (!m.interrupted || std::isfinite(m.integrated))
            return 3;
    }
}
