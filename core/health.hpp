#pragma once
#include "protocol.hpp"
#include <algorithm>
#include <deque>
#include <sstream>

namespace ecu {
struct Event {
    uint64_t number;
    int64_t time_ms, uptime_ms;
    std::string ecu, level, message;
};
struct Trial {
    int id;
    std::string action, expected;
    int64_t start, detected = 0, reset = 0, recovered = 0;
};
struct Unit {
    int pid = 0, streak = 0;
    Mode mode = Mode::normal;
    bool frozen = false;
    std::string status = "Starting", fault;
    int64_t launched = 0, last = 0, arrival = 0;
    Beat beat{};
    uint64_t misses = 0, gaps = 0, samples = 0;
    std::deque<double> latency;
};
struct Health {
    int64_t start = now();
    std::array<Unit, count> units{};
    std::deque<Event> events;
    std::deque<Trial> reports;
    uint64_t serial = 0;

    void log(int id, std::string level, std::string message, int64_t t) {
        auto wall = std::chrono::system_clock::now().time_since_epoch();
        events.push_back({++serial, std::chrono::duration_cast<std::chrono::milliseconds>(wall).count(),
                          (t-start)/ms, id < 0 ? "system" : specs[id].name, level, message});
        if (events.size() > 256) events.pop_front();
    }
    Trial* active(int id) {
        for (auto it = reports.rbegin(); it != reports.rend(); ++it)
            if (it->id == id && !it->recovered) return &*it;
        return nullptr;
    }
    void begin(int id, const std::string& action, int64_t t) {
        std::string expected = "Heartbeat timeout";
        if (action == "delay") expected = "Deadline missed";
        if (action == "anomaly") expected = "Sensor range";
        if (action == "loss") expected = "Sequence gap";
        if (reports.size() >= 100) {
            auto it = std::find_if(reports.begin(), reports.end(), [](const Trial& r){return r.recovered != 0;});
            if (it != reports.end()) reports.erase(it);
        }
        reports.push_back({id, action, expected, t});
        log(id, "COMMAND", "Injected " + action, t);
    }
    void fault(int id, const std::string& reason, int64_t t) {
        auto& u = units[id];
        u.streak = 0;
        auto* r = active(id);
        if (r && !r->detected && !r->reset && r->expected == reason) r->detected = t;
        if (u.fault != reason) log(id, "FAULT", reason, t);
        u.fault = reason;
        u.status = reason == "Heartbeat timeout" ? "Offline" : "Degraded";
    }
    void clean(int id, int64_t t) {
        auto& u = units[id];
        if (u.streak < 3) ++u.streak;
        if (u.streak < 3) {
            if (u.status == "Offline") u.status = "Recovering";
            return;
        }
        auto* r = active(id);
        if (r && r->reset && !r->recovered) r->recovered = t;
        if (u.status != "Healthy") log(id, "INFO", "Three valid heartbeats • healthy", t);
        u.status = "Healthy";
        u.fault.clear();
    }
    void observe(const Beat& b, int64_t t) {
        auto& u = units[b.id];
        const auto& s = specs[b.id];
        bool gap = u.beat.sequence && b.sequence > u.beat.sequence + 1;
        if (gap) u.gaps += b.sequence - u.beat.sequence - 1;
        u.arrival = u.last ? t-u.last : 0;
        u.last = t;
        u.beat = b;
        ++u.samples;
        bool late = b.previous_job > s.period * ms;
        if (late) ++u.misses;
        if (b.previous_rtt) {
            u.latency.push_back(double(b.previous_rtt)/ms);
            if (u.latency.size() > 240) u.latency.pop_front();
        }
        for (int k = 0; k < 3; ++k) {
            if (!std::isfinite(b.values[k]) || b.values[k] < s.low[k] || b.values[k] > s.high[k]) {
                fault(b.id, "Sensor range", t);
                return;
            }
        }
        if (gap) fault(b.id, "Sequence gap", t);
        else if (late) fault(b.id, "Deadline missed", t);
        else clean(b.id, t);
    }
    void watchdog(int64_t t) {
        for (int i = 0; i < count; ++i) {
            auto& u = units[i];
            // Initial process loading has its own budget before periodic monitoring begins.
            const int64_t timeout = u.last ? 3 * specs[i].period * ms : 2000 * ms;
            if (t - (u.last ? u.last : u.launched) >= timeout)
                fault(i, "Heartbeat timeout", t);
        }
    }
};
}
