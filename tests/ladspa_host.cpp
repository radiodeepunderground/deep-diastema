// SPDX-License-Identifier: GPL-3.0-only
#include <ladspa.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../plugins/ladspa/processor.hpp"
int main() {
    void* lib = dlopen("./deepdiastema.so", RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
        puts(dlerror());
        return 1;
    }
    auto get = reinterpret_cast<LADSPA_Descriptor_Function>(dlsym(lib, "ladspa_descriptor"));
    if (!get || get(1))
        return 2;
    auto d = get(0);
    if (!d || d->PortCount != rdu::count || strcmp(d->Label, "deepdiastema"))
        return 3;
    auto h = d->instantiate(d, 48000);
    if (!h)
        return 4;
    float l[2048]{}, r[2048]{}, ctrl[rdu::numControls];
    for (int i = 0; i < 4; i++)
        d->connect_port(h, i, i % 2 ? r : l);
    for (int i = 0; i < rdu::numControls; i++) {
        auto s = rdu::ports[i];
        ctrl[i] = s.low + rdu::defaults[i] * (s.high - s.low);
        d->connect_port(h, i + 4, ctrl + i);
    }
    const int delay = 480 + 12 + deep::Restore::latency;
    l[0] = .25;
    r[0] = -.125;
    d->activate(h);
    d->run(h, 2048);
    for (int i = 0; i < 2048; i++)
        if (l[i] != (i == delay ? .25 : 0.) || r[i] != (i == delay ? -.125 : 0.))
            return 5;
    ctrl[34] = 65;
    ctrl[12] = 1;
    ctrl[13] = -2;
    d->activate(h);
    for (int i = 0; i < 2048; i++)
        l[i] = r[i] = .6 * std::sin(.1 * i);
    d->run(h, 2048);
    double peak = 0;
    for (int i = 0; i < 2048; i++) {
        if (!std::isfinite(l[i]) || l[i] != r[i])
            return 6;
        peak = std::max(peak, std::abs(double(l[i])));
    }
    if (peak < .01 || peak > .8)
        return 7;
    d->cleanup(h);
    dlclose(lib);
    printf("LADSPA loaded, stereo in-place OK, delay %d frames, Lazer peak %.4f\n", delay, peak);
}
