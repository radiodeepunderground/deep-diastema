// SPDX-License-Identifier: GPL-3.0-only
#include "live.hpp"
#include <iostream>
int main() {
    auto a = rdu::address();
    for (;;) {
        int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        if (fd < 0 || connect(fd, (sockaddr*)&a, sizeof a) || !rdu::sameUser(fd))
            return 2;
        if (send(fd, "meters", 6, MSG_NOSIGNAL) < 0)
            return 3;
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, 1800) <= 0)
            return 4;
        char buf[8192];
        auto n = recv(fd, buf, sizeof buf, MSG_TRUNC);
        close(fd);
        if (n <= 0 || n >= 8192)
            return 5;
        std::cout.write(buf, n) << std::endl;
        usleep(100000);
    }
}
