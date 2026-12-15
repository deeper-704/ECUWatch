#include "transport.hpp"
#include <cstdlib>
#include <iostream>
#include <thread>
using namespace ecu;

int main(int argc, char** argv) {
    if (argc != 5 || std::string(argv[1]) != "--type") {
        std::cerr << "Start the ECUWatch monitor to launch managed ECU processes.\n";
        return 2;
    }
    int id = index(argv[2]), parent = std::atoi(argv[3]);
    if (id < 0 || parent <= 1 || getppid() != parent) return 2;
    int fd = client_connect(parent, std::atoi(argv[4]));
    if (fd < 0) { perror("ECU connection"); return 1; }
    const auto& s = specs[id];
    Beat b{};
    b.id = id;
    b.pid = getpid();
    Ack ack{};
    int64_t period = s.period * ms, next = now();
    while (getppid() == parent) {
        auto remaining = next - now();
        if (remaining > 0) std::this_thread::sleep_for(std::chrono::nanoseconds(remaining));
        ++b.sequence;
        b.release = next;
        next += period;
        if (ack.mode == Mode::loss && b.sequence % 2 == 0) continue;
        if (ack.mode == Mode::delay)
            std::this_thread::sleep_for(std::chrono::milliseconds(s.period + 5));
        double seconds = double(now() % (3600LL * 1000000000)) / 1e9;
        for (int k = 0; k < 3; ++k)
            b.values[k] = s.base[k] + s.amplitude[k] * std::sin(seconds * (0.6 + 0.2*k) + id);
        if (ack.mode == Mode::anomaly) b.values[1] = s.high[1] + 30;
        b.sent = now();
        if (!exchange(fd, b, ack)) return 1;
        int64_t end = now();
        b.previous_rtt = end - b.sent;
        b.previous_job = end - b.release;
        if (end >= next) next += ((end - next) / period + 1) * period;
    }
}
