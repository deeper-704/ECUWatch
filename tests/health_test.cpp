#include "../core/health.hpp"
#include <cassert>
#include <limits>
using namespace ecu;

int main() {
    Health h;
    int64_t t = now();
    Beat b{};
    b.release = b.sent = t;
    b.id = 2;
    b.pid = 42;
    b.sequence = 1;
    b.values = specs[b.id].base;
    assert(valid(b,42,t));
    assert(!valid(b,43,t));
    b.protocol++;
    assert(!valid(b,42,t));
    b.protocol = version;
    b.sent++;
    assert(!valid(b,42,t));
    b.sent = t;
    auto& u = h.units[b.id];
    u.launched = t;
    h.watchdog(t+500*ms);
    assert(u.status=="Starting");
    for (int i = 0; i < 3; ++i) {
        ++b.sequence;
        h.observe(b,t+=100*ms);
    }
    assert(u.status=="Healthy");
    h.watchdog(t+299*ms);
    assert(u.status=="Healthy");
    h.watchdog(t+300*ms);
    assert(u.status=="Offline");
    t += 300*ms;
    for (int i = 0; i < 2; ++i) {
        ++b.sequence;
        h.observe(b,t+=100*ms);
        assert(u.status=="Recovering");
    }
    ++b.sequence;
    h.observe(b,t+=100*ms);
    assert(u.status=="Healthy");
    b.values[1]=std::numeric_limits<double>::quiet_NaN();
    ++b.sequence;
    h.observe(b,t+=100*ms);
    assert(u.fault=="Sensor range");
}
