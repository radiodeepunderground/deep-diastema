// SPDX-License-Identifier: GPL-3.0-only
#include "bridge.hpp"
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <new>
#include <chrono>
using namespace deep::dsp;
static thread_local bool audio = false;
void* operator new(std::size_t n) {
    if (audio)
        std::abort();
    if (auto p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc{};
}
void operator delete(void* p) noexcept {
    std::free(p);
}
struct Queue {
    int id;
    int getPointCount() const { return 2; }
    int getPoint(int j, int& sample, double& value) const {
        sample = j * 31;
        value = (id + j) % 3 == 0 ? 1. : .77;
        return 0;
    }
};
int main() {
    Bridge bridge;
    deep::Dynamics dyn;
    std::array<Queue, numControls> queues{};
    std::array<Queue*, numControls> active{}, empty{};
    for (int i = 0; i < numControls; i++) {
        queues[i].id = i;
        if (i != 5)
            active[i] = &queues[i];
    }
    float l[128], r[128];
    for (int rate : {44100, 48000, 96000, 192000}) {
        dyn.prepare(rate);
        if (!bridge.prepare(rate, 128))
            return 1;
        auto settings = defaults;
        settings.fill(.65);
        settings[5] = 0;
        settings[12] = 1;
        settings[29] = 1;
        bridge.restore(settings);
        auto start = std::chrono::steady_clock::now();
        for (int j = 0; j < 2000; j++) {
            for (int i = 0; i < 128; i++) {
                l[i] = float(std::sin(i * .18));
                r[i] = float(std::cos(i * .31));
            }
            if (j % 11 == 0) {
                l[4] = NAN;
                r[30] = INFINITY;
                l[100] = 1e30f;
            }
            audio = true;
            bridge.process(l, r, l, r, 128, j % 10 == 0 ? active : empty, &dyn);
            audio = false;
            for (int i = 0; i < 128; i++)
                if (!(fabs(l[i]) <= 1 && fabs(r[i]) <= 1))
                    return 2;
        }
        double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("Stress %d Hz all stages, 128 frames, %.2fx real time\n", rate,
                    256000. / rate / elapsed);
    }
}
