#define UNIT_TEST
#include "memfloor.cpp"
#include <cassert>

int main() {
    Memory m;
    for (const char* bad : {"", "MemTotal: 123 kB", "MemTotal: 0 kB\nMemAvailable: 0 kB",
                            "MemTotal: 9 kB\nMemAvailable: 10 kB", "MemAvailable: -1 kB",
                            "MemTotal: 42 MB\nMemAvailable: 0 kB"}) {
        std::istringstream s(bad);
        assert(!read_memory(s, m));
    }
    std::istringstream s("MemTotal: 25165824 kB\nCached: 9 kB\nMemAvailable: 23068672 kB");
    assert(read_memory(s, m) && desired_chunks(m, 0) == 4096);
    for (KiB total : {65536LL, 100001LL, 25165824LL}) {
        m.total = total;
        for (KiB external = 0; external <= total; external += 997) {
            for (KiB held : {0LL, 1LL, 8LL, 16LL}) {
                m.available = total - external - held * chunk;
                if (m.available < 0) continue;
                KiB n = desired_chunks(m, held);
                assert(n >= 0 && 4 * (external + n * chunk) >= total);
                assert(!n || 4 * (external + (n-1) * chunk) < total);
                m.available = total - external - n * chunk;
                assert(desired_chunks(m, n) == n);
            }
        }
    }
}
