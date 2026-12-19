// SPDX-License-Identifier: GPL-3.0-only
#include "spatial.hpp"
#include <vector>
#include <cstdio>
#include <cstdlib>
using namespace deep;
void check(bool ok, int line) {
    if (!ok) {
        std::fprintf(stderr, "FAIL line %d\n", line);
        std::exit(1);
    }
}
#define TEST(x) check((x), __LINE__)
int main() {
    Spatial d;
    TEST(!d.prepare(0, 512));
    TEST(!d.prepare(48000, 0));
    double err = 0, mid = 0;
    for (int sr : {44100, 48000, 88200, 96000}) {
        std::vector<float> l(sr), r(sr), a(sr), b(sr), u(sr), v(sr);
        for (int i = 0; i < sr; i++) {
            l[i] = .45 * std::sin(i * .28) + .18 * std::cos(i * .003);
            r[i] = .32 * std::cos(i * .19) - .18 * std::cos(i * .003);
        }
        Params wide{130, 100};
        TEST(d.prepare(sr, sr, wide));
        d.process(l.data(), r.data(), u.data(), v.data(), sr);
        for (int size : {16, 31, 64, 127, 256, 512, 1024, 2048}) {
            for (auto p : {Params{}, Params{130, 100, 6, -3, true, true}, wide}) {
                TEST(d.prepare(sr, size, p));
                d.process(nullptr, nullptr, nullptr, nullptr, 0);
                for (int i = 0; i < sr; i += size)
                    d.process(&l[i], &r[i], &a[i], &b[i], std::min(size, sr - i));
                for (int i = 0; i < sr; i++) {
                    TEST(std::isfinite(a[i]) && std::isfinite(b[i]));
                    if (p.width == 100 || p.bypass)
                        err = std::max(
                            {err, std::abs(double(a[i]) - l[i]), std::abs(double(b[i]) - r[i])});
                    else {
                        TEST(a[i] == u[i] && b[i] == v[i]);
                        mid = std::max(mid, std::abs((double(a[i]) + b[i] - l[i] - r[i]) * .5));
                    }
                }
            }
        }
        d.reset();
        d.process(l.data(), l.data(), a.data(), b.data(), sr);
        TEST(a == l && b == l && d.metrics().correlation > .999);
    }
    TEST(err <= 1e-6 && mid <= 1e-6);
    std::printf(
        "4 rates x 8 block sizes: identity/bypass max %.9g, mid max %.9g; invariant blocks, mono OK\n",
        err, mid);
    auto ratio = [&](int hz, bool guard, float bass) {
        TEST(d.prepare(48000, 1, {130, bass, 0, 0, guard}));
        double in = 0, out = 0;
        for (int i = 0; i < 96000; ++i) {
            float x = .5 * std::sin(i * hz * (2 * std::numbers::pi / 48000)), y = -x;
            if (i >= 48000)
                in += x * x;
            d.process(&x, &y, &x, &y, 1);
            TEST(x == -y);
            if (i >= 48000)
                out += x * x;
        }
        TEST(d.metrics().correlation < -.999);
        return std::sqrt(out / in);
    };
    double low = ratio(20, false, 100), high = ratio(4000, false, 100);
    double safe = ratio(4000, true, 0), raw = ratio(4000, false, 0);
    std::printf("Side RMS x: 20Hz %.5f, 4kHz %.5f (bass=100); 4kHz guard off/on %.5f/%.5f (bass off)\n",
                low, high, raw, safe);
    TEST(low < .3 && high > 1.25 && high < 1.31 && safe < 1.01 && raw > 1.27);
    d.prepare(48000, 1);
    float x = 0, y = 0;
    d.process(&x, &y, &x, &y, 1);
    TEST(x == 0 && y == 0 && d.metrics().correlation == 0);
    x = NAN;
    y = INFINITY;
    d.set({NAN, INFINITY, -INFINITY, NAN});
    d.process(&x, &y, &x, &y, 1);
    TEST(x == 0 && y == 0);
    x = 1e-40f;
    y = 1e30f;
    d.process(&x, &y, &x, &y, 1);
    TEST(std::isfinite(y) && std::abs(y) <= 16);
    d.prepare(48000, 1);
    double last = .25, jump = 0;
    for (int i = 0; i < 48000; i++) {
        if (i % 3000 == 0)
            d.set({140, 100, -6, 0, true, (i / 3000) % 2 == 1});
        x = .25;
        y = -.25;
        d.process(&x, &y, &x, &y, 1);
        jump = std::max(jump, std::abs(x - last));
        last = x;
    }
    TEST(jump < .005);
    std::printf("Transitions max step %.8f; silence, NaN, Inf, overload OK\n", jump);
}
