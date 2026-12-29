#pragma once
#include <fines.h>
#include <life/placement.h>
#include <life/entity.h>

namespace land {

// Clearance includes the mature tuft's spreading margin. Use the original
// growth report for stage height, including Life's woody size distribution.
life::GrowthReport forPlacement(const life::GrowthReport& growth, double& tuftCover);
double stageHeight(const life::GrowthReport&, const life::GrowthShape&, const std::string& id);
double matRadiusM(double heightM);

// Revision 3 of the bounded coast population. The fine soil survey and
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
    int primaryRejected = 0, secondaryRejected = 0, contactRejected = 0;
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
