#include "ground_cover.h"
#include <algorithm>
#include <cmath>

namespace land {

life::GrowthReport forPlacement(const life::GrowthReport& growth, double& tuftCover) {
    tuftCover = 0;
    life::GrowthReport population{growth.viable,growth.shapes,{},growth.site};
    for (auto& shape : population.shapes)
        if (shape.form == life::Form::Tuft) {
            tuftCover += shape.fraction;
            // Mature clump plus its spreading margin. The dimensions
            // are ecological assumptions independent of mesh bounds.
            shape.crownRadiusM = std::max(shape.crownRadiusM,1.1*shape.heightM);
        }
    return population;
}

double stageHeight(const life::GrowthReport& growth, const life::GrowthShape& shape, const std::string& id) {
    if (shape.form != life::Form::Tuft) return life::woodyHeight(growth,shape,id);
    // Retain the tuft stages used by spreading and organic deposition.
    const auto draw = graph::keyed(0,id) % 6;
    const double aim = shape.heightM * (draw == 0 ? .5 : draw <= 2 ? .75 : 1.);
    auto chosen = shape.heightM;
    for (const auto& trial : growth.trials)
        if (trial.check.lineageId == shape.lineageId && trial.check.supported.value.is()
            && trial.check.supported.value.number == 1 && std::abs(trial.plant.heightM-aim) < std::abs(chosen-aim))
            chosen = trial.plant.heightM;
    return chosen;
}

double matRadiusM(double heightM) { return std::clamp(.24+.45*heightM,.28,.60); }

namespace {
using Grid = soil::FinePatch;
// Estimate organic ground cover from the establishments, before any
// rendering limits. A short falloff around each root includes fallen
// material. Overlap saturates instead of adding coverage beyond one.
void deposit(std::vector<double>& layer, double east, double north, double height) {
    const double radius = matRadiusM(height);
    const double x = (east+Grid::halfWidthM)/Grid::spacingM;
    const double z = (north+Grid::halfWidthM)/Grid::spacingM;
    const double width = radius/Grid::spacingM;
    for (int j = std::max(0,int(z)-3); j <= std::min(Grid::side-1,int(z)+3); ++j)
        for (int i = std::max(0,int(x)-3); i <= std::min(Grid::side-1,int(x)+3); ++i) {
            const double d2 = (i-x)*(i-x)+(j-z)*(j-z);
            if (d2 <= 6.25*width*width)
                layer[j*Grid::side+i] += std::exp(-.5*d2/(width*width));
        }
}
} // namespace

Cover resolveCover(const Grid& survey, std::uint64_t seed, const std::vector<Plot>& plots) {
    Cover out;
    out.fine = survey.resolve(seed);
    std::vector<double> layer(out.fine.size());
    std::vector<life::Stem> stems;
    auto established = [&](double x, double z, const std::string& id) {
        return life::establishTuft(Grid::at(out.fine,x,z),id);
    };
    for (const auto& plot : plots) {
        const auto& growth = *plot.growth;
        double cover = 0;
        const auto population = forPlacement(growth,cover);
        for (const auto& plant : life::place(population,plot.id,Grid::pitchM,6,128)) {
            const auto& shape = growth.shapes.at(plant.shape);
            const bool tuft = shape.form == life::Form::Tuft;
            const double x = plot.x*Grid::pitchM+plant.eastM, z = plot.north*Grid::pitchM+plant.northM;
            if (tuft && !established(x,z,plant.id)) { ++out.primaryRejected; continue; }
            const double height = stageHeight(growth,shape,plant.id);
            out.roots.push_back({plant.id,shape,plot.x,plot.north,x,z,plant.turnDeg,height,std::min(1.,cover)});
        }
    }
    // Resolve cell-edge contacts before assigning parent indices or
    // depositing any organic material. Keep the surviving order intact.
    std::vector<life::RootContact> contacts;
    for (const auto& r : out.roots)
        contacts.push_back({r.id,r.shape.stratum,r.eastM,r.northM});
    const auto excluded = life::excludedRoots(contacts);
    size_t kept = 0;
    for (size_t i=0; i<out.roots.size(); ++i) {
        if (excluded[i]) { ++out.contactRejected; continue; }
        if (i!=kept) out.roots[kept] = std::move(out.roots[i]);
        const auto& r = out.roots[kept++];
        const bool tuft = r.shape.form==life::Form::Tuft;
        if (tuft) deposit(layer,r.eastM,r.northM,r.heightM);
        stems.push_back({r.id,r.eastM,r.northM,tuft ? r.heightM : 0.,tuft ? r.shape.fraction : 0.});
    }
    out.roots.resize(kept);
    for (auto& shoot : life::spread(stems,2*Grid::halfWidthM,8*stems.size())) {
        if (!established(shoot.eastM,shoot.northM,shoot.id)) { ++out.secondaryRejected; continue; }
        deposit(layer,shoot.eastM,shoot.northM,shoot.heightM);
        out.shoots.push_back(std::move(shoot));
    }
    out.mat.reserve(layer.size());
    for (size_t i=0; i<layer.size(); ++i)
        out.mat.push_back(std::uint8_t(255*(1.-std::exp(-1.4*layer[i]))*std::min(1.,out.fine[i]/104.)));
    return out;
}
std::shared_ptr<const life::Population> resolvePopulation(const Cover& cover, const graph::Point& origin,
                                                         const std::string& pool, const std::string& patchId) {
    std::vector<life::Entity> members;
    members.reserve(cover.roots.size()+cover.shoots.size());
    for (const auto& r : cover.roots)
        members.push_back({r.id,r.shape.lineageId,{},r.shape.form,r.shape.stratum,
                           r.eastM,r.northM,r.turnDeg,r.heightM,r.shape.form == life::Form::Tuft});
    for (const auto& s : cover.shoots) {
        const auto& r = cover.roots.at(s.parent);
        const auto stand = life::stand(s,patchId,r.shape.heightM,r.tuftCover);
        members.push_back({s.id,r.shape.lineageId,r.id,r.shape.form,r.shape.stratum,
                           s.eastM,s.northM,s.turnDeg,stand.heightM,stand.dense});
    }
    return std::make_shared<const life::Population>(origin,pool,std::move(members));
}
} // namespace land
