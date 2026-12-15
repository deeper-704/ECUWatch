#pragma once
#include "health.hpp"
#include "transport.hpp"
#include <iomanip>
#include <vector>

namespace ecu {
// Strings in the wire format are generated here from the fixed ECU catalog.
inline std::string quote(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + '"';
}
inline std::string event_json(const Event& e) {
    std::ostringstream o;
    o << "{\"id\":" << e.number << ",\"timestamp\":" << e.time_ms
      << ",\"uptime_ms\":" << e.uptime_ms << ",\"ecu\":" << quote(e.ecu)
      << ",\"level\":" << quote(e.level) << ",\"message\":" << quote(e.message) << '}';
    return o.str();
}
inline std::string duration(int64_t end, int64_t begin) {
    return end && begin ? std::to_string(double(end-begin)/ms) : "null";
}
inline std::string snapshot(const Health& h, int64_t t) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(4);
    o << "{\"platform\":" << quote(platform) << ",\"transport\":" << quote(transport)
      << ",\"uptime_ms\":" << (t-h.start)/ms << ",\"ecus\":[";
    for (int i = 0; i < count; ++i) {
        if (i) o << ',';
        const auto& u = h.units[i];
        const auto& s = specs[i];
        o << "{\"id\":" << quote(s.name) << ",\"pid\":" << u.pid
          << ",\"status\":" << quote(u.status) << ",\"fault\":" << quote(u.fault)
          << ",\"period_ms\":" << s.period << ",\"sequence\":" << u.beat.sequence
          << ",\"samples\":" << u.samples << ",\"age_ms\":" << duration(t,u.last)
          << ",\"arrival_ms\":" << double(u.arrival)/ms << ",\"rtt_ms\":" << double(u.beat.previous_rtt)/ms
          << ",\"misses\":" << u.misses << ",\"gaps\":" << u.gaps << ",\"latency\":[";
        for (size_t k = 0; k < u.latency.size(); ++k) { if (k) o << ','; o << u.latency[k]; }
        o << "],\"signals\":[";
        for (int k = 0; k < 3; ++k) {
            if (k) o << ',';
            o << "{\"label\":" << quote(s.labels[k]) << ",\"unit\":" << quote(s.units[k])
              << ",\"value\":";
            if (u.last && std::isfinite(u.beat.values[k])) o << u.beat.values[k]; else o << "null";
            o << ",\"min\":" << s.low[k] << ",\"max\":" << s.high[k] << '}';
        }
        o << "]}";
    }
    o << "],\"events\":[";
    for (size_t k = 0; k < h.events.size(); ++k) { if (k) o << ','; o << event_json(h.events[k]); }
    o << "],\"reports\":[";
    for (size_t k = 0; k < h.reports.size(); ++k) {
        if (k) o << ',';
        const auto& r = h.reports[k];
        o << "{\"ecu\":" << quote(specs[r.id].name) << ",\"action\":" << quote(r.action)
          << ",\"detection_ms\":" << duration(r.detected,r.start)
          << ",\"recovery_ms\":" << duration(r.recovered,r.reset)
          << ",\"reset\":" << (r.reset ? "true" : "false")
          << ",\"complete\":" << (r.recovered ? "true" : "false") << '}';
    }
    return o.str() + "]}\n";
}
}
