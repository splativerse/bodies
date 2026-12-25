// The climate as rows of a module of latentverse, printed with --with climate.
#pragma once
#include "graph.h"
// Adds them to these kinds. They know a body only by the names of its properties,
// which are those of system.
void addClimate(graph::Module& to, graph::Kinds kinds);
