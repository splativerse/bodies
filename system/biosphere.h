#pragma once
#include "graph.h"

namespace stars {
// Explicit CLI profile. Never mutate the shared systems() module.
const graph::Module& withBiosphere();
}
