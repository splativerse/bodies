#include "region_population.h"
#include "../system/biosphere.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <unordered_set>

#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

namespace {
// A shallow bank near 30 degrees east. Chart coordinates are continuous
// across the boundary to the next region on the +Z face.
land::Region bank(int column) {
    land::Region region{4,column,32768,6371000.,{}};
    for (int i=0; i<64; ++i) {
        auto tangent = [](int tile, int cell) {
            return std::tan((tile-32768+(cell+.5)/8)*std::numbers::pi/131072);
        };
        const double x = tangent(column,i%8), y = -tangent(region.z,i/8);
        const double n = std::hypot(x,y,1.);
        const bool wet = i/8==7;
        region.cells[i] = {{x/n,y/n,1./n},wet ? -1.:4.,0.,.05,wet ? 1.:0.};
    }
    return region;
}
} // namespace

int main() try {
    graph::Graph world(stars::withBiosphere(),17305);
    world.parts.insert("climate");
    world.parts.insert("biosphere");
    auto* host = world.find("p2");
    CHECK(host && world.get(*host,"biosphere").text=="established");
    const auto run = [&](const land::Region& input, double seconds=0.) {
        return land::resolveRegion(world,*host,input,"17305","1",seconds);
    };
    const auto west = bank(54613);
    std::weak_ptr<const life::Population> released;
    std::vector<std::string> expected;
    {
        const auto page = run(west);
        CHECK(page.population && page.canopy.empty());
        const auto& patch = *page.population;
        const auto& at = patch.origin;
        CHECK(at.frame==host->id && at.reality=="17305" && at.revision=="1" && at.seconds==0.);
        CHECK(at.radius==64. && at.resolutionM==16.);
        CHECK(std::abs(std::hypot(at.metres[0],at.metres[1],at.metres[2])-west.radiusM)<1e-6);
        CHECK(at.metres[0]>0 && at.metres[1]<0 && at.metres[2]>0);
        CHECK(patch.poolId==life::Pool::generate(host->id,"1",host->seed).id);
        CHECK(&page.entities()==&patch.entities());
        for (const auto& e : page.entities()) {
            CHECK(patch.find(e.id)==&e);
            expected.push_back(e.id);
        }
        released=page.population;
    }
    CHECK(released.expired());
    // A decision record owns its facts, never the population it explains.
    auto traced = west;
    traced.halo.emplace().fill(west.cells[0]);
    land::RegionTrace trace{64,64,16,256};
    const auto replay = [&] {
        const auto page = land::resolveRegion(world,*host,traced,"17305","1",0.,false,&trace);
        released = page.population;
        CHECK(page.population && trace.considered>0 && !trace.decisions.empty());
        std::vector<std::string> ids;
        for (const auto& d : trace.decisions) {
            CHECK(trace.contains(d.x,d.z));
            CHECK((page.population->find(d.id)!=nullptr)==(d.outcome=="established"));
            ids.push_back(d.id);
        }
        return ids;
    };
    const auto prior = replay();
    CHECK(released.expired());
    run(bank(west.x+1));
    CHECK(prior==replay() && released.expired());
    const auto first = run(west);
    const auto start = std::chrono::steady_clock::now();
    const auto east = run(bank(west.x+1));
    const auto back = run(west,-720.);
    const auto time = std::chrono::steady_clock::now()-start;
    std::cout << first.entities().size() << " and " << east.entities().size()
              << " members, mean warm region " << std::chrono::duration<double,std::milli>(time).count()/2 << " ms\n";
    CHECK(!first.entities().empty() && !east.entities().empty());
    CHECK(expected.size()==first.entities().size());
    CHECK(first.population->origin.metres!=east.population->origin.metres);
    CHECK(first.population->origin.metres==back.population->origin.metres && back.population->origin.seconds==-720.);
    CHECK(first.mat==back.mat && first.fines==back.fines && first.entities().size()==back.entities().size());
    CHECK(first.fines!=east.fines);
    std::unordered_set<std::string> ids;
    for (const auto& e : east.entities()) CHECK(ids.insert(e.id).second);
    std::size_t shoots = 0;
    const auto& patch = *first.population;
    for (std::size_t i=0; i<first.entities().size(); ++i) {
        const auto& e = first.entities()[i];
        CHECK(e.id==expected[i]);
        const auto& again = back.entities()[i];
        CHECK(ids.insert(e.id).second);
        CHECK(e.id==again.id && e.lineageId==again.lineageId && e.parentId==again.parentId &&
              e.eastM==again.eastM && e.northM==again.northM && e.turnDeg==again.turnDeg &&
              e.heightM==again.heightM && e.dense==again.dense);
        CHECK(e.eastM>=0 && e.eastM<128 && e.northM<=0 && e.northM> -112);
        if (!e.parentId.empty()) {
            ++shoots;
            CHECK(patch.find(e.parentId)->lineageId==e.lineageId);
        }
    }
    CHECK(shoots>0);
    const auto coarseStart = std::chrono::steady_clock::now();
    const auto coarse = land::resolveRegion(world,*host,west,"17305","1",0.,true);
    CHECK(!coarse.population);
    const auto coarseTime = std::chrono::steady_clock::now()-coarseStart;
    std::cout << coarse.entities().size() << " canopy members in "
              << std::chrono::duration<double,std::milli>(coarseTime).count() << " ms\n";
    std::size_t trees = 0;
    for (const auto& e : first.entities()) if (e.stratum==life::Stratum::Canopy) {
        const auto& tree = coarse.entities().at(trees++);
        CHECK(e.id==tree.id && e.form==tree.form && e.lineageId==tree.lineageId &&
              e.eastM==tree.eastM && e.northM==tree.northM && e.turnDeg==tree.turnDeg &&
              e.heightM==tree.heightM);
    }
    CHECK(trees>0 && trees==coarse.entities().size());
    CHECK(*std::max_element(first.mat.begin(),first.mat.end())>0);
    for (int i=0; i<64; ++i) {
        CHECK(first.fines[i]>=0 && first.fines[i]<=1 && first.mat[i]>=0 && first.mat[i]<=1);
        if (i>=56) CHECK(first.fines[i]==0 && first.mat[i]==0);
    }
    auto sea = west;
    for (auto& c : sea.cells) c.seaLevelM = 5;
    const auto flooded = run(sea);
    CHECK(flooded.population && flooded.entities().empty() && flooded.key==first.key);
    CHECK(flooded.population->origin.metres==first.population->origin.metres);
    auto summit = west;
    for (auto& c : summit.cells) { c.groundM = 10000.; c.wetShare = 0.; }
    const auto empty = run(summit);
    CHECK(empty.population && empty.entities().empty() && empty.population->poolId==patch.poolId);
    // Above the climate grid, missing growth evidence cannot establish zero.
    summit.cells[0].groundM = 15000.;
    bool unresolved = false;
    try { run(summit); } catch (const std::runtime_error&) { unresolved = true; }
    CHECK(unresolved);
    // A sterile control cannot supply a pool even on a dry bank.
    graph::Graph sterile(stars::withBiosphere(),9354);
    sterile.parts.insert("climate");
    sterile.parts.insert("biosphere");
    auto& bare = *sterile.find("p6");
    CHECK(sterile.get(bare,"biosphere").text=="sterile");
    const auto dry = land::resolveRegion(sterile,bare,west,"9354","1",0.);
    CHECK(!dry.population && dry.entities().empty());
    // At every displayed scale sample 64 normal plots. No request may
    // expand to all of the finer pages it represents.
    for (int level : {2, 5, 9}) {
        auto far = west;
        far.x >>= level;
        far.z >>= level;
        far.surveyLevel = level;
        auto survey = [&]() { return land::resolveRegion(world,*host,far,"17305","1",0.,true); };
        const auto out = survey();
        CHECK(!out.population);
        const auto again = survey();
        CHECK(!out.entities().empty() && out.entities().size() <= 64*6);
        CHECK(out.entities().size()==again.entities().size());
        for (size_t i=0; i<out.entities().size(); ++i) {
            const auto& e = out.entities()[i];
            CHECK(e.stratum==life::Stratum::Canopy && e.id==again.entities()[i].id);
            CHECK(e.eastM>=0 && e.eastM<128 && e.northM<=0 && e.northM>-112);
        }
        for (auto& c : far.cells) c.seaLevelM = 5;
        CHECK(survey().entities().empty());
        far.x = 65536 >> level;
        try { survey(); CHECK(false); } catch (const std::invalid_argument&) {}
    }
    auto invalid = [&](auto change) {
        auto broken = west;
        change(broken);
        try { run(broken); CHECK(false); } catch (const std::invalid_argument&) {}
    };
    invalid([](auto& r){ r.cells[7].wetShare = 1.01; });
    invalid([](auto& r){ r.cells[0].up = {}; });
    invalid([](auto& r){ r.x = 65536; });
    invalid([](auto& r){ r.surveyLevel = 1; });
    invalid([](auto& r){ r.face = -1; });
    invalid([](auto& r){ r.radiusM = 0.; });
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
