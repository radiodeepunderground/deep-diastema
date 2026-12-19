// SPDX-License-Identifier: GPL-3.0-only
#include "live.hpp"
#include <iostream>
int main(int argc, [[maybe_unused]] char** argv) {
#ifndef RDU_STARTUP
    (void)argc;
#endif
    std::string line;
    if (!std::getline(std::cin, line) || line.size() >= 2048)
        return 1;
#ifdef RDU_STARTUP
    if (argc == 2 && std::string(argv[1]) == "seed") {
        rdu::Frame v{};
        if (rdu::Startup::load(v)) {
            std::cout << "Preset existant conservé" << std::endl;
            return 0;
        }
        std::istringstream in(line);
        in.imbue(std::locale::classic());
        std::string status;
        unsigned long long session;
        unsigned revision;
        if (!(in >> status >> session >> revision) || status != "ok" || !rdu::Startup::parse(in, v) ||
            !rdu::Startup::save(v, true))
            return 6;
        std::cout << "Démarrage enregistré depuis le moteur actif. Lazer " << v[34] << " %, chaleur "
                  << v[9] << " %, clarté " << v[23] << " %" << std::endl;
        return 0;
    }
#endif
    auto a = rdu::address();
    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd < 0 || connect(fd, (sockaddr*)&a, sizeof a) || !rdu::sameUser(fd))
        return 2;
    if (send(fd, line.data(), line.size(), MSG_NOSIGNAL) < 0)
        return 3;
    pollfd p{fd, POLLIN, 0};
    if (poll(&p, 1, 1800) <= 0)
        return 4;
    char buf[2048];
    auto n = recv(fd, buf, sizeof buf, 0);
    if (n <= 0)
        return 5;
    std::cout.write(buf, n) << std::endl;
}
