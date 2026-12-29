#include "placement.h"
#include "providers.h"
#include "../../sample/frames.h"
#include <fstream>
#include <iostream>
#include <numeric>

using namespace substrate;
using graph::Status;
#define CHECK(cond) do { if (!(cond)) throw std::runtime_error(#cond); } while (false)

namespace {
SurfaceEstimate contact(const std::string& source, const std::string& target, double seconds = 0,
                        std::optional<double> grade = {}) {
    auto module = frames::world();
    graph::Providers providers;
    registerProviders(module,providers,frames::radialSite);
    auto data = graph::fromLines(module,source);
    graph::Graph world(module,data.seed,std::move(data.statements),data.kept);
    world.parts.insert("climate");
    graph::Point point{target,{0,0,1},seconds,8,1,"catalog","one"};
    if (grade) return estimateAtGrade(world,providers,point,*grade);
    graph::Sample sample(world,providers,point);
    return estimate(sample,target);
}

bool same(const Fragment& a, const Fragment& b) {
    return a.id == b.id && a.layer == b.layer && a.axesM == b.axesM && a.burialM == b.burialM
        && a.eastM == b.eastM && a.northM == b.northM && a.turnDeg == b.turnDeg;
}

const Cell cell{"grid-16/face-z/0/0",16};
const auto rules = exampleScenario();
const Limits limits{6,13,16};

void verify(const SurfaceEstimate& site, Support support, const FragmentScenario& rules) {
    const auto result = place(cell,site,rules,limits);
    CHECK(result.support==support && result.count.status==Status::Available && result.residualCover);
    CHECK(result.count.value.number==result.fragments.size() && result.count.resolutionM==1.);
    const auto sparse = place(cell,site,rules,{0,3,16});
    const auto hidden = place(cell,site,rules,{0,0,0});
    CHECK(hidden.count.value.is() && hidden.count.value.number==0 && hidden.fragments.empty());
    const auto other = place({"grid-16/face-z/0/1",16},site,rules,limits);
    CHECK(!other.fragments.empty() && !result.fragments.empty() && other.fragments[0].id!=result.fragments[0].id);
    auto area = *result.residualCover;
    std::array<int,3> tally{};
    size_t j=0;
    for (const auto& r : result.fragments) {
        const auto i = size_t(r.layer);
        ++tally[i];
        if (r.layer==Layer::Grain || (r.layer==Layer::Chip && tally[i]<=3))
            CHECK(same(sparse.fragments.at(j++),r));
        CHECK(r.eastM>=-8 && r.eastM<8 && r.northM>=-8 && r.northM<8);
        CHECK(r.axesM[0]>=r.axesM[1] && r.axesM[1]>=r.axesM[2]);
        const auto fraction = r.axesM[0]*r.axesM[1]/std::pow(rules.diameterM[i],2);
        CHECK(std::abs(fraction-1) <= (i==0 ? rules.blockAreaSpread : 0.) + 1e-12);
        CHECK(r.burialM>0 && r.burialM<r.axesM[2] && r.turnDeg>=0 && r.turnDeg<360);
        area[i+2] += M_PI/4 * r.axesM[0]*r.axesM[1]/(cell.widthM*cell.widthM);
        for (const auto& b : result.fragments) if (&b!=&r)
            CHECK(b.id!=r.id && std::hypot(r.eastM-b.eastM,r.northM-b.northM)>=(r.axesM[0]+b.axesM[0])/2);
    }
    CHECK(tally[0]==6 && tally[1]==13 && tally[2]==16 && j==sparse.fragments.size());
    for (size_t i=0;i<5;++i) {
        CHECK((*result.residualCover)[i]>=0 && (*hidden.residualCover)[i]==site.cover.value.list[i]);
        CHECK(std::abs(area[i]-site.cover.value.list[i])<1e-12);
    }
}

void checkRelief(const SurfaceEstimate& rock, const SurfaceEstimate& ice) {
    const auto blocks = [&](const SurfaceEstimate& site, Cell square) {
        auto result = place(square,site,rules,{6,0,0});
        double fraction = result.residualCover->at(2);
        for (const auto& f : result.fragments)
            fraction += M_PI/4*f.axesM[0]*f.axesM[1]/(square.widthM*square.widthM);
        CHECK(std::abs(fraction-site.cover.value.list[2])<1e-12);
        return result.fragments;
    };
    auto square = cell;
    square.relief = Relief{-5.,{-7.,-7.,-7.,-7.}};
    CHECK(blocks(rock,square).empty());
    const auto frozen = blocks(ice,square), legacy = blocks(ice,cell);
    CHECK(std::equal(frozen.begin(),frozen.end(),legacy.begin(),legacy.end(),same));
    square.relief = Relief{-5.,{-3.,-3.,-3.,-3.}};
    const auto below = blocks(rock,square);
    CHECK(!below.empty());
    square.relief = Relief{5.,{7.,7.,7.,7.}};
    const auto above = blocks(rock,square);
    CHECK(std::equal(above.begin(),above.end(),below.begin(),below.end(),same));

    // Rotate a uniform slope. The more exposed side must follow the bank.
    for (int axis=0; axis<4; ++axis) {
        square.relief = Relief{0.,{}};
        square.relief->edgesM[axis] = .8;
        square.relief->edgesM[axis^1] = -.8;
        double bias = 0;
        for (int n=0; n<128; ++n) {
            square.id = std::to_string(n);
            for (const auto& f : blocks(rock,square))
                bias += (axis%2 ? 1 : -1)*(axis<2 ? f.eastM : f.northM);
        }
        CHECK(bias>0);
    }
}
} // namespace

int main(int argc, char** argv) try {
    CHECK(argc==2);
    std::ifstream stream(argv[1]);
    const std::string kept{std::istreambuf_iterator<char>(stream),{}};
    const auto rock = contact(kept,"p5");
    const auto dryIce = contact(kept,"p4.m1");
    auto frozen = contact(R"({"id":"star","seed":10})","p13");
    CHECK(rock.material.value.text=="mineral" && dryIce.material.value.text=="ice");
    CHECK(frozen.material.value.text=="water" && frozen.slope.status==Status::Unknown);
    for (const auto* site : {&rock,&dryIce}) {
        const auto flat = contact(kept,site->host,0,0.);
        const auto steep = contact(kept,site->host,0,1.);
        CHECK(steep.slope.value.number==site->slope.value.number && steep.slope.resolutionM==site->slope.resolutionM);
        CHECK(steep.cover.resolutionM==site->cover.resolutionM);
        const auto& a = flat.cover.value.list;
        const auto& b = steep.cover.value.list;
        CHECK(a.size()==5 && b.size()==5 && b[0]>a[0] && b[1]>a[1]);
        CHECK(std::abs(std::accumulate(b.begin(),b.end(),0.)-1.) < 1e-12);
        for (int i=2;i<5;++i) CHECK(a[i]>0 && std::abs(a[i]-2*b[i])<1e-12);
        CHECK(contact(kept,site->host,0,-1.).cover.status==Status::Unknown);
    }
    CHECK(contact(R"({"id":"star","seed":10})","p13",0,1.).cover.value.list==frozen.cover.value.list);
    checkRelief(rock,dryIce);
    verify(rock,Support::Ground,rules);
    verify(dryIce,Support::Ground,rules);
    verify(frozen,Support::FrozenSea,rules);
    auto mixed = rules;
    mixed.revision = "mixed";
    mixed.blockAreaSpread = .70;
    verify(rock,Support::Ground,mixed);
    verify(frozen,Support::FrozenSea,mixed);
    const auto back = place(cell,contact(kept,"p5",-43200),rules,limits);
    const auto now = place(cell,rock,rules,limits);
    CHECK(std::equal(now.fragments.begin(),now.fragments.end(),back.fragments.begin(),back.fragments.end(),same));
    const auto missing = [&](const SurfaceEstimate& site, Status status) {
        const auto result = place(cell,site,rules,limits);
        CHECK(result.count.status==status && !result.count.value.is() && !result.residualCover);
        CHECK(result.fragments.empty() && result.support==Support::None);
    };
    missing(contact(kept,"p12"),Status::Unknown); // partial sea
    missing(contact(kept,"p12",0,.4),Status::Unknown);
    missing(contact(kept,"p4",0,.4),Status::Inapplicable);
    // The same world can have local evidence in a ground survey.
    const graph::Point point{"p12",{0,0,6371000},0,8,16,"kept","plates"};
    const auto here = site(0,0,6371000,42);
    const auto shore = shoreHost("rock",.6,.11,"water","liquid");
    CHECK(!exposedMineral(ShoreHost{},point,here,{22.,15.,.3,0,0,0}));
    CHECK(!exposedMineral(shore,point,here,{15.,15.,.3,0,0,0}));
    CHECK(!exposedMineral(shore,point,here,{22.,15.,.3,.2,0,0}));
    const auto open = exposedMineral(shore,point,here,{22.,15.,.3,0,0,0});
    const auto soil = exposedMineral(shore,point,here,{22.,15.,.3,0,.5,.5});
    CHECK(open && soil && open->cover.resolutionM==16 && open->slope.value.number==.3);
    CHECK(open->cover.value.list[2] > soil->cover.value.list[2]);
    const auto fragments = place(cell,*open,rules,limits);
    CHECK(fragments.support==Support::Ground && !fragments.fragments.empty());
    const auto buried = exposedMineral(shore,point,here,{22.,15.,.3,0,1,0});
    CHECK(buried && place(cell,*buried,rules,limits).fragments.empty());
    missing(contact(kept,"p4"),Status::Inapplicable); // envelope
    frozen.phase = "liquid";
    missing(frozen,Status::Inapplicable); // even with stale solid cover
    auto dry = rock;
    dry.slope = frozen.slope;
    missing(dry,Status::Unknown);
    dry = rock;
    dry.cover.value.list[0] = 1.;
    missing(dry,Status::Unknown);
    dry.cover = graph::Observation::absent(Status::Missing,"missing area provider");
    missing(dry,Status::Missing);
    dry.cover = std::vector<double>{1,0,0,0,0};
    CHECK(place(cell,dry,rules,limits).count.value.number==0);
    bool refused = false;
    try { place({"wrong-width",32},rock,rules,limits); }
    catch (const std::invalid_argument&) { refused=true; }
    CHECK(refused);
    mixed.blockAreaSpread = .999; // smallest block would be smaller than a chip
    refused = false;
    try { place(cell,rock,mixed,limits); }
    catch (const std::invalid_argument&) { refused=true; }
    CHECK(refused);
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
