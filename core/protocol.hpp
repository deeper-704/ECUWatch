#pragma once

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>
#include <time.h>

namespace ecu {
constexpr int count = 4;
constexpr int version = 1;
constexpr int64_t ms = 1000000;
inline int64_t now() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}

struct Spec {
    const char* name;
    int period;
    std::array<const char*, 3> labels, units;
    std::array<double, 3> base, amplitude, low, high;
};
inline constexpr Spec specs[] = {
    {"engine", 50, {"Speed", "Coolant", "Load"}, {"rpm", "°C", "%"},
     {2450, 89, 48}, {450, 3, 12}, {600, 20, 0}, {6500, 115, 100}},
    {"brake", 20, {"Pressure", "Pedal", "Disc temp."}, {"bar", "%", "°C"},
     {36, 28, 71}, {9, 8, 5}, {0, 0, 0}, {120, 100, 320}},
    {"battery", 100, {"Voltage", "Temperature", "Charge"}, {"V", "°C", "%"},
     {392, 32, 76}, {3, 2, 1}, {300, -10, 0}, {450, 55, 100}},
    {"steering", 20, {"Angle", "Assist", "Torque"}, {"°", "%", "Nm"},
     {0, 58, 3}, {18, 7, 1}, {-180, 0, -12}, {180, 100, 12}}
};
inline int index(const std::string& name) {
    for (int i = 0; i < count; ++i) if (name == specs[i].name) return i;
    return -1;
}

enum class Mode : int32_t { normal, delay, anomaly, loss };
struct Beat {
    int32_t protocol = version, id = 0, pid = 0;
    uint64_t sequence = 0;
    int64_t release = 0, sent = 0, previous_rtt = 0, previous_job = 0;
    std::array<double, 3> values{};
};
struct Ack { int32_t protocol = version; Mode mode = Mode::normal; };
inline bool valid(const Beat& b, int pid, int64_t t) {
    return b.protocol == version && b.id >= 0 && b.id < count && pid > 0 &&
        b.pid == pid && b.sequence > 0 && b.release > 0 && b.release <= b.sent &&
        b.sent <= t && b.previous_rtt >= 0 && b.previous_job >= b.previous_rtt;
}
}
