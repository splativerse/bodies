#pragma once
#include "graph.h"
#include <stdexcept>

namespace history {
// A snapshot query has one observer epoch and one supplied lookback time.
// Both are independent of where the observer is placed.
inline void install(graph::Module& m) {
    using namespace graph;
    const auto root = m.kinds.front().bit;
    Kinds objects = 0;
    for (const auto& k : m.kinds) if (k.bit != root) objects |= k.bit;
    for (const auto key : {"epoch", "lookback", "began", "duration", "ended", "age", "emission"})
        m.ranges[key] = {0, HUGE_VAL};
    m.rules.push_back({"epoch", "Gyr", root, "observer time since the start", [](Ask&) { return 13.8; }});
    m.rules.push_back({"lookback", "Gyr", root, "time between emission and observation", [](Ask&) { return 0.; }});
    m.rules.push_back({"emission", "Gyr", root, "epoch minus lookback", [](Ask& a) -> Value {
        if (!a.value("epoch").is() || !a.value("lookback").is()) return Value::nothing("unknown time");
        auto time = a("epoch") - a("lookback");
        return time < 0 ? Value::nothing("before time zero") : Value(time);
    }});
    const auto unknown = [](Ask&) { return Value::nothing("unspecified"); };
    m.rules.push_back({"began", "Gyr", objects, "time formation started", unknown});
    m.rules.push_back({"duration", "Gyr", objects, "time required to form", unknown});
    m.rules.push_back({"ended", "Gyr", objects, "time this identity ended", unknown});
    m.rules.push_back({"age", "Gyr", objects, "time since formation began at emission", [](Ask& a) -> Value {
        const auto& t = a.rootValue("emission");
        if (!t.is()) return Value::nothing(t.none);
        if (!a.value("began").is()) return Value::nothing("unknown start");
        const auto start = a("began");
        if (a.value("ended").is() && a("ended") < start) throw std::invalid_argument("end precedes start");
        if (t.number < start) return Value::nothing("not yet forming");
        if (a.value("ended").is() && t.number >= a("ended")) return Value::nothing("ended");
        return t.number - start;
    }});
    m.rules.push_back({"phase", "", objects, "formation phase at emission", [](Ask& a) -> Value {
        const auto& age = a.value("age");
        if (!age.is()) return Value::nothing(age.none);
        if (!a.value("duration").is()) return Value::nothing("unknown formation duration");
        return age.number < a("duration") ? "forming" : "formed";
    }});
}
} // namespace history
