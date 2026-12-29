#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>

namespace substrate { struct SurfaceEstimate; }

namespace looks {

// Shared shape input for a uniform dry surface or a complete frozen sea.
// The generic dry ice observation leaves the constituent unresolved.
struct FragmentReference {
    static constexpr int level = 2;
    std::uint64_t bodySeed;
    bool frozenWater;
    const char* assumptions() const;
};
std::optional<FragmentReference> fragmentReference(const substrate::SurfaceEstimate& site);

struct FragmentResource {
    std::string obj, mtl;
    double radiusM, heightM;
    std::uint32_t seed;
};

// Full prototype spans in major, minor, thickness order. The radius limit
// is the smallest reserved plan disk in this aspect bin, before scaling.
FragmentResource fragmentResource(const FragmentReference&, const std::string& tag,
                                  const std::array<double,3>& axesM, double burialM,
                                  double radiusLimitM, const std::array<double,3>& albedo);
} // namespace looks
