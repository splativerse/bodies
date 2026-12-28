#pragma once
#include <fines.h>
#include <life/placement.h>
#include <life/entity.h>

namespace land {

// Revision 2 of the bounded coast population. The fine soil survey and
// accepted roots precede viewer budgets, mesh choices and visibility tests.
struct Root {
    std::string id;
    life::GrowthShape shape;
    int x, north;
    double eastM, northM, turnDeg, heightM, tuftCover;
};
struct Cover {
    std::vector<std::uint8_t> fine, mat;
    std::vector<Root> roots;
    std::vector<life::Shoot> shoots; // parent indexes roots
    int primaryRejected = 0, secondaryRejected = 0;
};
struct Plot {
    int x, north;
    std::string id;
    std::shared_ptr<const life::GrowthReport> growth;
};
Cover resolveCover(const soil::FinePatch&, std::uint64_t seed, const std::vector<Plot>&);

std::shared_ptr<const life::Population> resolvePopulation(const Cover&, const graph::Point&,
                                                         const std::string& pool, const std::string& patchId);
} // namespace land
