#pragma once
#include "../modules/weather/regional.h"

namespace frames::patterns {
// Only the distribution and wisp pixels are reusable. The caller still
// resolves the physical source, orientation and probe for each observation.
bool regional(weather::Sheet&, uint64_t key, double bands, const weather::RegionalDepths&);
void detail(weather::Sheet&, uint64_t key, std::optional<double> angularWidth);
}
