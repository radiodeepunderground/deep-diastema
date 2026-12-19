// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "processor.hpp"
#ifdef RDU_METERS
#include "telemetry.hpp"
#endif
#include <atomic>
#include <thread>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/file.h>
#include <poll.h>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <string>

namespace rdu {
using Frame = std::array<float, numControls>;
inline bool validFrame(const Frame& f) {
    for (int i = 0; i < numControls; ++i) {
        auto x = f[i];
        auto s = ports[i];
        if (!std::isfinite(x) || x < s.low || x > s.high)
            return false;
        if (s.high == 1 && x != 0 && x != 1)
            return false;
        if (i == 1 && (x != std::round(x) || (x > 0 && x < 80)))
            return false;
        if (i == 14 && std::round(x * 2) != x * 2)
            return false;
    }
    return true;
}
} // namespace rdu
#ifdef RDU_STARTUP
#include "startup.hpp"
#endif
namespace rdu {
#ifdef __linux__
// Abstract socket lives only in this container's network namespace.
inline sockaddr_un address() {
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
#ifdef RDU_SERVER
    const char* dir = std::getenv("RDU_DIASTEMA_TEST_DIR");
    std::snprintf(a.sun_path, sizeof a.sun_path, "%s/control.sock", dir ? dir : RDU_CONFIG_DIR);
#elif defined(RDU_STARTUP)
    std::strcpy(a.sun_path + 1, "rdu.diastema.preview.015");
#elif defined(RDU_METERS)
    std::strcpy(a.sun_path + 1, "rdu.diastema.preview.013");
#else
    std::strcpy(a.sun_path + 1, "rdu.diastema.preview.012");
#endif
    return a;
}
inline bool sameUser(int fd) {
    ucred cred{};
    socklen_t n = sizeof cred;
    return !getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &n) && cred.uid == geteuid();
}
#endif

// One producer on the control thread, one consumer in LADSPA run().
// The producer never reuses pending before the processed block is acknowledged.
struct LiveProcessor : Processor {
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> sent{0}, done{0}, heartbeat{0};
#ifdef RDU_METERS
    Telemetry telemetry;
    bool prepare(unsigned long sr) noexcept {
        if (!Processor::prepare(sr))
            return false;
        telemetry.prepare(sr);
#ifdef RDU_STARTUP
        try {
            overridden = Startup::load(active);
        } catch (...) {
            overridden = false;
        }
#endif
        return true;
    }
#endif
    Frame pending{}, active{}, initial{};
    bool overridden = false;
    std::atomic<bool> stop{false};
    std::thread worker;
    unsigned long long session = std::chrono::steady_clock::now().time_since_epoch().count();
    void run(unsigned long frames) noexcept {
        if (!frames || frames > INT_MAX || !port[0] || !port[1] || !port[2] || !port[3])
            return;
        if (!heartbeat.load(std::memory_order_relaxed)) {
            for (int i = 0; i < numControls; i++) {
                auto s = ports[i];
                initial[i] = overridden    ? active[i]
                             : port[i + 4] ? *port[i + 4]
                                           : float(s.low + defaults[i] * (s.high - s.low));
            }
        }
        const unsigned seq = sent.load(std::memory_order_acquire);
        if (seq != done.load(std::memory_order_relaxed)) {
            active = pending;
            overridden = true;
        }
        float* saved[numControls];
        if (overridden)
            for (int i = 0; i < numControls; i++) {
                saved[i] = port[i + 4];
                port[i + 4] = &active[i];
            }
        Processor::run(frames);
#ifdef RDU_METERS
        telemetry.capture(port[2], port[3], int(frames), dyn.limiterGain());
#endif
        if (overridden)
            for (int i = 0; i < numControls; i++)
                port[i + 4] = saved[i];
        done.store(seq, std::memory_order_release);
        heartbeat.fetch_add(1, std::memory_order_release);
    }
    std::string command(const std::string& line) {
#ifdef RDU_METERS
        if (line == "meters")
            return telemetry.snapshot();
#endif
        using namespace std::chrono_literals;
        std::istringstream in(line);
        in.imbue(std::locale::classic());
        std::string verb, extra;
        in >> verb;
        auto seq = sent.load();
        const auto beat = heartbeat.load();
        if (seq != done.load() || !beat)
            return "offline";
        if (verb == "set") {
            unsigned long long id;
            unsigned expected;
            Frame next;
            if (!(in >> id >> expected) || id != session || expected != seq)
                return "stale";
            for (auto& x : next)
                if (!(in >> x))
                    return "invalid";
            if (in >> extra || !validFrame(next))
                return "invalid";
            pending = next;
            sent.store(++seq, std::memory_order_release);
#ifdef RDU_STARTUP
        } else if (verb == "pin") {
            unsigned long long id;
            unsigned expected;
            if (!(in >> id >> expected) || id != session || expected != seq || in >> extra)
                return "stale";

#endif
        } else if (verb != "get" || in >> extra)
            return "invalid";
        for (int i = 0; i < 150 && !stop.load(); i++) {
            if (heartbeat.load() != beat && done.load() == seq) {
#ifdef RDU_STARTUP
                const auto& confirmed = seq ? pending : initial;
                if (verb == "pin" && !Startup::save(confirmed))
                    return "write_failed";
                Frame pinned{};
                bool stored = Startup::load(pinned);
#endif
                std::ostringstream result;
                result.imbue(std::locale::classic());
                result << "ok " << session << " " << seq << std::setprecision(9);
                for (auto x : seq ? pending : initial)
                    result << " " << x;
#ifdef RDU_STARTUP
                result << " " << (stored ? (confirmed == pinned ? "saved" : "different") : "fallback");
#endif
                return result.str();
            }
            std::this_thread::sleep_for(5ms);
        }
        return "timeout";
    }
    void start() noexcept {
#ifdef __linux__
        try {
            worker = std::thread([this] {
                int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
                if (fd < 0)
                    return;
                auto a = address();
#ifdef RDU_SERVER
                // A station-private lock prevents a replacement from unlinking a running instance.
                std::string guard = std::string(a.sun_path) + ".lock";
                int held = open(guard.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
                if (held < 0) {
                    close(fd);
                    return;
                }
                while (!stop && flock(held, LOCK_EX | LOCK_NB))
                    usleep(100000);
                if (stop) {
                    close(held);
                    close(fd);
                    return;
                }
                unlink(a.sun_path);
#endif
                while (!stop && bind(fd, (sockaddr*)&a, sizeof a) < 0)
                    usleep(100000);
                if (stop || listen(fd, 4)) {
#ifdef RDU_SERVER
                    unlink(a.sun_path);
                    close(held);
#endif
                    close(fd);
                    return;
                }
                while (!stop) {
#ifdef RDU_METERS
                    telemetry.tick();
#endif
                    pollfd p{fd, POLLIN, 0};
                    if (poll(&p, 1, 100) <= 0)
                        continue;
                    int client = accept4(fd, nullptr, nullptr, SOCK_CLOEXEC);
                    if (client < 0)
                        continue;
                    pollfd c{client, POLLIN, 0};
                    if (sameUser(client) && poll(&c, 1, 250) > 0) {
                        char buf[2048];
                        auto n = recv(client, buf, sizeof buf, MSG_TRUNC);
                        if (n > 0 && n < 2048)
                            try {
                                auto out = command(std::string(buf, n));
                                send(client, out.data(), out.size(), MSG_NOSIGNAL);
                            } catch (...) {
                            }
                    }
                    close(client);
                }
                close(fd);
#ifdef RDU_SERVER
                unlink(a.sun_path);
                close(held);
#endif
            });
        } catch (...) {
        }
#endif
    }
    ~LiveProcessor() {
        stop = true;
        if (worker.joinable())
            worker.join();
    }
};
} // namespace rdu
