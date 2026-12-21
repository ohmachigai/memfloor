#include <cstddef>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

using KiB = long long;
constexpr KiB chunk = 1024;
constexpr size_t bytes = chunk * 1024;

struct Memory {
    KiB total = 0, available = -1;
};

bool read_memory(std::istream& in, Memory& m) {
    m = Memory{};
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        std::string key, unit;
        row >> key;
        if (key != "MemTotal:" && key != "MemAvailable:") continue;
        KiB value;
        if (!(row >> value >> unit) || unit != "kB" || value < 0) return false;
        (key == "MemTotal:" ? m.total : m.available) = value;
        if (m.total && m.available >= 0)
            return m.available <= m.total && m.total <= (1LL << 50);
    }
    return false;
}

KiB desired_chunks(const Memory& m, KiB held) {
    const KiB goal = (m.total + 3) / 4;
    const KiB deficit = goal - (m.total - m.available);
    // Round upward so the quantization error stays on the high side.
    const KiB wanted = std::max<KiB>(0, held * chunk + deficit);
    return (std::min(goal, wanted) + chunk - 1) / chunk;
}

class Reserve {
    std::vector<void*> blocks;
public:
    KiB count() const { return static_cast<KiB>(blocks.size()); }
    bool resize_to(KiB n, size_t page) {
        while (count() > n) {
            if (munmap(blocks.back(), bytes)) return false;
            blocks.pop_back();
        }
        while (count() < n) {
            void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (p == MAP_FAILED) return false;
            blocks.push_back(p);
            for (size_t i = 0; i < bytes; i += page)
                static_cast<volatile unsigned char*>(p)[i] = 1;
        }
        return true;
    }
};

bool heartbeat() {
    const char* path = std::getenv("NOTIFY_SOCKET");
    if (!path) return true;
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const size_t len = std::strlen(path);
    if (!len || len >= sizeof(addr.sun_path)) return false;
    std::memcpy(addr.sun_path, path, len);
    if (*path == '@') addr.sun_path[0] = 0;
    int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    if (fd < 0) return false;
    const char msg[] = "WATCHDOG=1";
    auto sent = sendto(fd, msg, sizeof(msg)-1, 0, reinterpret_cast<sockaddr*>(&addr),
                       offsetof(sockaddr_un, sun_path) + len);
    close(fd);
    return sent == sizeof(msg)-1;
}

#ifndef UNIT_TEST
int main(int argc, char** argv) {
    bool check = argc == 2 && std::strcmp(argv[1], "--check") == 0;
    if (argc != 1 && !check) {
        std::fprintf(stderr, "usage: memfloor [--check]\n");
        return 2;
    }
    const long page = sysconf(_SC_PAGESIZE);
    if (page <= 0 || bytes % page) return 1;
    Reserve reserve;
    bool first = true;
    for (;;) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
#ifdef TEST_INPUT
        std::ifstream in("fixture");
#else
        std::ifstream in("/proc/meminfo");
#endif
        Memory m;
        if (!read_memory(in, m)) {
            std::fprintf(stderr, "invalid or unavailable memory statistics\n");
            return 1;
        }
        const auto n = desired_chunks(m, reserve.count());
        if (first || check || std::getenv("MEMFLOOR_VERBOSE"))
            std::fprintf(stderr, "used=%.3f%% held=%lld MiB target=%lld MiB\n",
                         100.0 * (m.total - m.available) / m.total, reserve.count(), n);
        if (check) return 0;
        first = false;
        if (!reserve.resize_to(n, page)) {
            std::perror("mmap/munmap");
            return 1;
        }
        if (!heartbeat()) std::fprintf(stderr, "watchdog notification failed\n");
#ifdef TEST_INPUT
        std::puts("ready");
        std::fflush(stdout);
#endif
        std::this_thread::sleep_until(deadline);
    }
}
#endif
