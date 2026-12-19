// SPDX-License-Identifier: GPL-3.0-only
#include "bridge.hpp"
#include <cstdio>
#include <cstdlib>
using namespace deep::dsp;
#define check(ok)                                                                                       \
    do {                                                                                                \
        if (!(ok)) {                                                                                    \
            std::fprintf(stderr, "failed at %d\n", __LINE__);                                           \
            std::abort();                                                                               \
        }                                                                                               \
    } while (false)
struct Queue {
    struct Point {
        int offset;
        double value;
    };
    Point points[4];
    int count;
    int getPointCount() const { return count; }
    int getPoint(int i, int& offset, double& value) const {
        offset = points[i].offset;
        value = points[i].value;
        return 0;
    }
};
int main() {
    Bridge bridge;
    check(!bridge.prepare(48000, -1) && bridge.prepare(48000, 64));
    Values v = defaults;
    for (int i = 0; i <= 81; ++i) {
        v[1] = i / 81.;
        check(physical(v).bassHz == (i ? 79 + i : 0));
    }
    Queue width{{{-1, 0}, {9, .1}, {9, 1}, {64, 0}}, 4};
    Queue gain{{{9, 0}, {32, NAN}, {63, 1}}, 3};
    std::array<Queue*, numControls> qs{&width, nullptr, nullptr, &gain};
    std::array<float, 64> l{}, r{}, a{}, b{};
    l.fill(.3f);
    r.fill(-.15f);
    l[0] = 1;
    a = l;
    b = r;
    auto m = bridge.process(a.data(), b.data(), a.data(), b.data(), 64, qs);
    check(std::abs(m.peak - 1) < 1e-12);
    deep::Spatial ref;
    check(ref.prepare(48000, 64));
    ref.process(l.data(), r.data(), l.data(), r.data(), 9);
    v = defaults;
    v[0] = 1;
    v[3] = 0;
    ref.set(physical(v));
    ref.process(l.data() + 9, r.data() + 9, l.data() + 9, r.data() + 9, 54);
    v[3] = 1;
    ref.set(physical(v));
    ref.process(l.data() + 63, r.data() + 63, l.data() + 63, r.data() + 63, 1);
    check(a == l && b == r && bridge.current() == v);
    Queue bypass{{{0, 1}}, 1};
    qs = {};
    qs[5] = &bypass;
    bridge.process(nullptr, nullptr, nullptr, nullptr, 0, qs);
    v = bridge.current();
    check(v[5] == 1);
    Bridge recalled;
    check(recalled.prepare(44100, 64));
    recalled.restore(v);
    qs = {};
    recalled.process(l.data(), r.data(), a.data(), b.data(), 64, qs);
    check(l == a && r == b);
    std::puts("DSP bridge: automation, peak, in-place, flush and bypass OK");
}
