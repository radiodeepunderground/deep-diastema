// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <fcntl.h>
#include <sys/stat.h>
#include <cstdlib>
#include <cerrno>

namespace rdu {
// Called only during initialization or on the control worker, never from run().
struct Startup {
    static std::string path() {
        const char* dir = std::getenv("RDU_DIASTEMA_TEST_DIR");
#ifdef RDU_SERVER
        return std::string(dir ? dir : RDU_CONFIG_DIR) + "/startup-016";
#else
        return dir ? std::string(dir) + "/.rdu-startup-015" : std::string{};
#endif
    }
    static bool parse(std::istream& in, Frame& values) {
        Frame v{};
        std::string extra;
        for (auto& x : v)
            if (!(in >> x))
                return false;
        if (in >> extra || !validFrame(v) || v[5] != 0)
            return false;
        values = v;
        return true;
    }
    static std::string encode(const Frame& v) {
        std::ostringstream s;
        s.imbue(std::locale::classic());
        s << "RDU015" << std::setprecision(9);
        for (float x : v)
            s << " " << x;
        return s.str() + "\n";
    }
    static bool load(Frame& v) {
        int fd = open(path().c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            return false;
        struct stat st{};
        char text[2048];
        bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == geteuid() &&
                  st.st_size > 0 && st.st_size < 2048;
        auto n = ok ? read(fd, text, sizeof text) : -1;
        close(fd);
        if (n <= 0 || n != st.st_size)
            return false;
        std::string raw(text, n), tag;
        std::istringstream in(raw);
        in.imbue(std::locale::classic());
        Frame tmp;
        if (!(in >> tag) || tag != "RDU015" || !parse(in, tmp) || encode(tmp) != raw)
            return false;
        v = tmp;
        return true;
    }
    static bool save(const Frame& v, bool createOnly = false) {
        if (!validFrame(v) || v[5] != 0)
            return false;
        if (path().empty())
            return false;
        auto name = path(), temp = name + ".XXXXXX", data = encode(v);
        int fd = mkstemp(temp.data());
        if (fd < 0)
            return false;
        bool ok = write(fd, data.data(), data.size()) == ssize_t(data.size()) && fsync(fd) == 0;
        if (close(fd))
            ok = false;
        if (ok)
            ok = (createOnly ? link(temp.c_str(), name.c_str()) : rename(temp.c_str(), name.c_str())) ==
                 0;
        unlink(temp.c_str());
        if (!ok)
            return false;
        int dir = open(name.substr(0, name.rfind('/')).c_str(), O_RDONLY | O_DIRECTORY);
        if (dir >= 0) {
            fsync(dir);
            close(dir);
        }
        Frame check;
        return load(check) && check == v;
    }
};
} // namespace rdu
