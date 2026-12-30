#include "region_population.h"
#include "../system/biosphere.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <set>
#include <stdexcept>
#include <unordered_map>

#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

namespace {
constexpr int n = 65536*8;
using Home = std::array<int,3>;
void addresses() {
    for (int face=0; face<6; ++face) {
        CHECK(!land::cellAddress(face,-1,-1) && !land::cellAddress(face,n,n));
        for (int edge=0; edge<4; ++edge) for (int u : {1,1723,n-2}) {
            const int beyond = edge%2 ? n : -1;
            const int x = edge<2 ? beyond : u, z = edge<2 ? u : beyond;
            const auto to = land::cellAddress(face,x,z).value();
            const auto across = [](int a) { return a==0 ? -1 : a==n-1 ? n : a; };
            const auto back = land::cellAddress(to.face,across(to.x),across(to.z)).value();
            CHECK(to.face!=face && back.face==face && (to.turns+back.turns)%4==0);
            CHECK(back.x==std::clamp(x,0,n-1) && back.z==std::clamp(z,0,n-1));
        }
    }
}

// Neighbouring regions of dry land, wet outside. Directions are
// computed in the owner chart, independent of which region requested them.
int revision = life::placementRevision;

land::Region survey(Home home, const std::set<Home>& dry) {
    land::Region out{home[0],home[1],home[2],6371000.,{}};
    out.placementRevision = revision;
    auto& ring = out.halo.emplace();
    int edge = 0;
    for (int z=-1; z<=8; ++z) for (int x=-1; x<=8; ++x) {
        auto& cell = x>=0 && x<8 && z>=0 && z<8 ? out.cells[z*8+x] : ring.at(edge++);
        const auto owner = land::cellAddress(home[0],home[1]*8+x,home[2]*8+z);
        if (!owner) continue;
        const auto& p = *owner;
        const auto slope = [](int a){ return std::tan(((a+.5)/n-.5)*std::numbers::pi/2); };
        const double u = slope(p.x), v = slope(p.z), r = std::hypot(u,v,1.);
        const std::array<double,3> directions[] = {
            {1./r,-v/r,-u/r},{-1./r,-v/r,u/r},{u/r,1./r,v/r},
            {u/r,-1./r,-v/r},{u/r,-v/r,1./r},{-u/r,-v/r,-1./r}};
        const Home address{p.face,p.x/8,p.z/8};
        const bool water = !dry.contains(address);
        cell = {directions[p.face],water ? -1.:5.,0.,.1,water ? 1.:0.};
    }
    CHECK(edge==36);
    return out;
}

void seam(graph::Graph& world, graph::Entry& host, Home a, Home b, bool rotated, bool legacyOverlap=false) {
    const auto first = survey(a,{a,b}), next = survey(b,{a,b});
    const auto run = [&](const land::Region& r, double seconds=0.) {
        return land::resolveRegion(world,host,r,"17305","1",seconds);
    };
    const auto left = run(first);
    const auto start = std::chrono::steady_clock::now();
    const auto right = run(next);
    const auto replay = run(first,-600);
    const auto elapsed = std::chrono::steady_clock::now()-start;
    CHECK(left.population && right.population && replay.population);
    CHECK(left.mat==replay.mat && left.fines==replay.fines && left.key==replay.key && left.key!=right.key);
    CHECK(left.population->externalParents.size()==replay.population->externalParents.size());
    for (const auto& [id,link] : left.population->externalParents)
        CHECK(link.owner==replay.population->externalParents.at(id).owner);
    CHECK(left.entities().size()==replay.entities().size());
    CHECK(left.entities().size()<=32768 && right.entities().size()<=32768);
    for (size_t i=0; i<left.entities().size(); ++i) {
        const auto &p=left.entities()[i], &q=replay.entities()[i];
        CHECK(p.id==q.id && p.parentId==q.parentId && p.eastM==q.eastM && p.northM==q.northM && p.heightM==q.heightM);
    }

    // Unfold both owners onto a single chart. Every cross-border shoot
    // must name exactly one established parent within its dispersal reach.
    using XY = std::array<double,2>;
    std::unordered_map<std::string,XY> points;
    auto add = [&](const life::Entity& e, bool neighbor) {
        const double x=e.eastM, z=-e.northM;
        CHECK(x>=0 && x<128 && z>=0 && z<128);
        CHECK(points.emplace(e.id,!neighbor ? XY{x,z} : rotated ? XY{128-z,x-128} : XY{128+x,z}).second);
    };
    for (const auto& e : left.entities()) add(e,false);
    for (const auto& e : right.entities()) add(e,true);
    // Check all primary pairs, including those on interior cell edges.
    std::vector<life::RootContact> primary;
    for (const auto* page : {&left,&right}) for (const auto& root : page->entities())
        if (root.parentId.empty()) {
            const auto& xy = points.at(root.id);
            primary.push_back({root.id,root.stratum,xy[0],xy[1]});
        }
    const auto excluded = life::excludedRoots(primary);
    CHECK(std::find(excluded.begin(),excluded.end(),true)==excluded.end());
    auto dist = [&](XY pos) { return rotated ? pos[1] : pos[0]-128; };
    for (const auto& p : left.entities()) {
        const auto& x = points.at(p.id);
        if (std::abs(dist(x))>.18) continue;
        for (const auto& q : right.entities()) {
            const auto& y = points.at(q.id);
            const auto gap = p.parentId.empty() && q.parentId.empty() ? life::stemGapM : .18;
            CHECK(std::hypot(x[0]-y[0],x[1]-y[1])>=gap);
        }
    }
    if (legacyOverlap) {
        auto oldA = first, oldB = next;
        oldA.rootContact = oldB.rootContact = false;
        const auto previousA = run(oldA), previousB = run(oldB);
        size_t contacts = 0;
        for (const auto& p : previousA.entities()) {
            if (!p.parentId.empty() || std::abs(dist({p.eastM,-p.northM}))>life::stemGapM) continue;
            for (const auto& q : previousB.entities()) if (q.parentId.empty()) {
                const auto peer = rotated ? XY{128+q.northM,q.eastM-128} : XY{128+q.eastM,-q.northM};
                if (std::hypot(p.eastM-peer[0],-p.northM-peer[1])>=life::stemGapM) continue;
                CHECK(points.contains(p.id)!=points.contains(q.id));
                ++contacts;
            }
        }
        // The new spacing leaves one side of the same-face pair open.
        CHECK(contacts == (revision==life::habitatPlacementRevision && !rotated ? 0u : 1u));
    }
    auto verify = [&](const land::RegionPopulation& tile, const land::RegionPopulation& peer) {
        size_t borrowed = 0;
        for (const auto& e : tile.entities()) if (!e.parentId.empty()) {
            const auto& p = points.at(e.parentId);
            const auto& q = points.at(e.id);
            CHECK(std::hypot(p[0]-q[0],p[1]-q[1])<=1.65);
            const auto* parent = tile.population->find(e.parentId);
            if (!parent) {
                const auto& link = tile.population->externalParents.at(e.parentId);
                CHECK(link.owner==peer.key);
                parent = peer.population->find(e.parentId);
                ++borrowed;
            }
            CHECK(parent && parent->parentId.empty() && parent->lineageId==e.lineageId &&
                  parent->form==e.form && parent->stratum==e.stratum);
        }
        return borrowed;
    };
    const auto crossings = verify(left,right)+verify(right,left);
    std::cout << (rotated ? "rotated" : "same-face") << " seam, " << points.size() << " unique entities, "
              << crossings << " shoots across boundary, mean " << std::chrono::duration<double,std::milli>(elapsed).count()/2
              << " ms per region\n";
    CHECK(crossings>0);
    const auto coarse = land::resolveRegion(world,host,first,"17305","1",0.,true);
    std::size_t canopy = 0;
    for (const auto& e : left.entities()) if (e.stratum==life::Stratum::Canopy)
        CHECK(coarse.entities().at(canopy++).id==e.id);
    CHECK(canopy==coarse.entities().size());
    const auto wetEdge = run(survey(a,{a}));
    CHECK(wetEdge.population->externalParents.empty() && wetEdge.fines!=left.fines && wetEdge.mat!=left.mat);
}

void vertices(int seed, const std::string& body) {
    graph::Graph world(stars::withBiosphere(),seed);
    world.parts.insert("climate");
    world.parts.insert("biosphere");
    auto& host = *world.find(body);
    std::size_t crossings = 0;
    for (int x : {-1,1}) for (int y : {-1,1}) for (int z : {-1,1}) {
        // Every real neighbour is present. The dry area ends at the
        // outer edges of the three pages so every parent must be here.
        auto end = [](int sign) { return sign>0 ? 65535 : 0; };
        const std::set<Home> dry{
            {x>0 ? 0 : 1,end(-x*z),end(-y)},
            {y>0 ? 2 : 3,end(x),end(y*z)},
            {z>0 ? 4 : 5,end(x*z),end(-y)}};
        std::unordered_map<std::string,std::string> roots;
        std::vector<std::pair<std::string,std::string>> borrowed;
        for (const auto& home : dry) {
            const auto page = land::resolveRegion(world,host,survey(home,dry),std::to_string(seed),"1",0.);
            for (const auto& e : page.entities())
                if (e.parentId.empty()) CHECK(roots.emplace(e.id,page.key).second);
            for (const auto& [id,link] : page.population->externalParents) {
                CHECK(link.owner!=page.key);
                borrowed.emplace_back(id,link.owner);
            }
        }
        for (const auto& [id,home] : borrowed) {
            if (!roots.contains(id)) throw std::runtime_error("Missing vertex parent "+id);
            CHECK(roots.at(id)==home);
        }
        crossings += borrowed.size();
    }
    std::cout << seed << "/" << body << " verified " << crossings << " cross-face parents at eight vertices\n";
    CHECK(crossings>0);
}
} // namespace

int main(int argc, char**) try {
    if (argc > 1) revision = life::habitatPlacementRevision;
    addresses();
    graph::Graph world(stars::withBiosphere(),17305);
    world.parts.insert("climate");
    world.parts.insert("biosphere");
    auto& host = *world.find("p2");
    seam(world,host,{4,54613,32768},{4,54614,32768},false);
    seam(world,host,{0,32768,0},{2,65535,32767},true);
    seam(world,host,{0,32807,0},{0,32808,0},false,true);
    seam(world,host,{0,32830,0},{2,65535,32705},true,true);
    vertices(17305,"p2");
    vertices(5158,"p3");
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
