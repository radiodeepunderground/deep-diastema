// SPDX-License-Identifier: GPL-3.0-only
#include "../plugins/ladspa/live.hpp"
#include <cassert>
#include <iostream>
#include <fstream>
using namespace rdu;
int main(int argc, char** argv) {
    assert(argc == 2);
    setenv("RDU_DIASTEMA_TEST_DIR", argv[1], 1);
    Frame v{};
    for (int i = 0; i < numControls; i++)
        v[i] = ports[i].low + defaults[i] * (ports[i].high - ports[i].low);
    v[9] = 32;
    v[23] = 54;
    v[34] = 100;
    v[12] = 1;
    v[13] = -2;
    assert(Startup::save(v, true));
    assert(!Startup::save(v, true));
    auto invalid = v;
    invalid[5] = 1;
    assert(!Startup::save(invalid));
    invalid = v;
    invalid[1] = 79;
    assert(!Startup::save(invalid));
    auto p = std::make_unique<LiveProcessor>();
    assert(p->prepare(48000));
    float l[512]{}, r[512]{};
    p->port[0] = p->port[2] = l;
    p->port[1] = p->port[3] = r;
    p->run(512);
    assert(p->initial == v && p->active == v && p->bridge.current()[34] == 1);
    std::atomic<bool> stop = false;
    std::thread audio([&] {
        while (!stop) {
            p->run(512);
            usleep(1000);
        }
    });
    auto id = std::to_string(p->session);
    assert(p->command("get").ends_with(" saved"));
    v[34] = 47;
    assert(p->command("set " + id + " 0" + Startup::encode(v).substr(6)).ends_with(" different"));
    Frame file{};
    assert(Startup::load(file) && file[34] == 100);
    assert(p->command("pin " + id + " 0") == "stale");
    assert(p->command("pin " + id + " 1").ends_with(" saved"));
    stop = true;
    audio.join();
    p.reset();
    p = std::make_unique<LiveProcessor>();
    assert(p->prepare(48000) && p->active == v);
    std::ofstream(Startup::path()) << "RDU015 20 100";
    assert(!Startup::load(file));
    p = std::make_unique<LiveProcessor>();
    assert(p->prepare(44100) && !p->overridden);
    unlink(Startup::path().c_str());
    std::cout << "OK startup, recall, stale pin, bypass, corruption fallback" << std::endl;
}
