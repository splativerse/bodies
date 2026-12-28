#pragma once
#include "sample.h"

namespace substrate {
using Project = graph::Observation (*)(graph::Sample&, graph::Entry&);
void registerProviders(graph::Module&, graph::Providers&, Project);
} // namespace substrate
