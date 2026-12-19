// SPDX-License-Identifier: GPL-3.0-only
#include "../plugins/ladspa/live.hpp"
#include <cassert>
#include <iostream>
int main(int argc, char**) {
    rdu::LiveProcessor p;
    assert(p.prepare(48000));
    float l[512]{}, r[512]{};
    p.port[0] = p.port[2] = l;
    p.port[1] = p.port[3] = r;
    rdu::Frame f{};
    for (int i = 0; i < rdu::numControls; i++) {
        auto s = rdu::ports[i];
        f[i] = s.low + rdu::defaults[i] * (s.high - s.low);
        p.port[i + 4] = &f[i];
    }
    f[13] = -2;
    f[12] = 1;
    f[34] = 65;
    p.run(512);
    std::atomic<bool> end{false};
    std::thread audio([&] {
        while (!end) {
            p.run(512);
            usleep(1000);
        }
    });
    if (argc > 1) {
        std::string line;
        while (std::getline(std::cin, line))
            std::cout << p.command(line) << std::endl;
        end = true;
        audio.join();
        return 0;
    }
    auto cmd = [&](int revision) {
        std::ostringstream s;
        s << "set " << p.session << " " << revision;
        for (auto v : f)
            s << " " << v;
        return s.str();
    };
    assert(p.command("get").starts_with("ok "));
    // Do not change host ports while rendering. Build a separate request.
    auto request = cmd(0);
    request.replace(request.rfind(' ') + 1, 2, "30");
    assert(p.command(request).ends_with(" 30"));
    assert(p.command(request) == "stale");
    auto bad = cmd(1);
    bad.replace(bad.rfind(' ') + 1, 2, "101");
    assert(p.command(bad) == "invalid");
    end = true;
    audio.join();
    assert(std::abs(p.bridge.current()[34] - .3) < 1e-6);
    assert(p.command("get") == "timeout");
    std::cout << "Audio block acknowledged, stale and invalid writes rejected, stopped audio detected\n";
}
