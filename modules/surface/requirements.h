#pragma once
#include "graph.h"

namespace surface {
// Only the rendering adapter is optional. Once selected, the graph must
// still reject any missing types, properties, relationships or units.
inline bool offered(const graph::Module& module, const std::vector<graph::Requirement>& needs) {
    for (const auto& need : needs)
        if (need.type == graph::Requirement::Capability &&
            !module.supports(need.kind, need.name, need.fields)) return false;
    return true;
}
} // namespace surface
