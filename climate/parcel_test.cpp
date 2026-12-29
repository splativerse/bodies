#include "site.h"
#include "../modules/weather/season.h"
#include "../system/stars.h"
#include "checks.h"

using checks::check;

namespace {
void unavailable(int seed, const char* id, const char* statement = nullptr) {
    graph::Read input;
    const auto& module = stars::systems();
    if (statement) graph::state(module, input, statement);
    graph::Graph world(module, seed, input.statements);
    world.parts.insert("climate");
    std::string reason;
    const auto season = climate::parcelSeason(world, *world.find(id), 0, reason);
    check(!season && !reason.empty(), std::string(id) + " missing seasonal evidence");
}

void survey(int seed, const char* id, int latitude, int supported, int sourceFrost, int liftFrost, double maxIce) {
    graph::Graph world(stars::systems(), seed);
    world.parts.insert("climate");
    auto& host = *world.find(id);
    std::string reason;
    const auto season = climate::parcelSeason(world, host, latitude, reason);
    check(season && reason.empty(), std::to_string(seed) + " has seasonal inputs: " + reason);
    if (!season) return;
    const auto& year = *season;
    const auto& solved = *static_cast<const climate::Climate*>(world.get(host, "settled").whole.get());
    check(year.latitudeDeg == latitude && year.resolutionM > 0 && std::abs(year.pressurePa - solved.pressure * 1e5) < 1e-9,
          "The solved pressure belongs to the requested climatic latitude");
    if (seed == 276) {
        check(std::abs(year.pressurePa - 1448.76) < .01 && std::abs(year.molarMassG - 28.4753) < .0001 &&
              std::abs(year.heatJkgK - 1028.753) < .001, "Climate-adjusted pressure, carrier and heat capacity");
    }
    for (int i = 0; i < 12; ++i) {
        const auto mean = .5 * (year.starts[2*i].temperatureK + year.starts[2*i+1].temperatureK);
        check(float(mean) == solved.months[(latitude+90)/10][0][i], "Starts recover monthly sea-level land temperatures");
    }
    std::map<std::string,int> counts;
    double most = 0;
    int peak = -1;
    for (int i = 0; i < 24; ++i) {
        // Independent interpolation of the solver's half-kelvin vapour table.
        const auto& start = year.starts[i];
        const double low = std::floor(2 * start.temperatureK) / 2, weight = 2 * (start.temperatureK - low);
        const double vapor = .8 * ((1-weight) * climate::water.full(low) + weight * climate::water.full(low+.5));
        check(std::abs(start.waterPa / vapor - 1) < 1e-12, "Humidity uses each step before averaging");
        const auto parcel = weather::seasonalIce(year, i, reason);
        if (!parcel) {
            check(!reason.empty(), "Rejected lift needs an explanation");
            ++counts[reason];
            continue;
        }
        ++counts["supported"];
        check(reason.empty() && parcel->startK == start.temperatureK &&
              parcel->startMoleFraction == start.waterPa / year.pressurePa, "Temperature and water stay paired");
        const double x = parcel->startMoleFraction;
        const double water = .5 * year.pressurePa / year.gravity * (18.01528 * x) /
                             (year.molarMassG * (1-x) + 18.01528 * x);
        check(water > 0 && std::abs(parcel->waterKgM2 / water - 1) < 1e-12 &&
              parcel->iceKgM2 >= 0 && parcel->iceKgM2 <= parcel->waterKgM2, "Closed parcel conserves water");
        if (parcel->iceKgM2 > most) most = parcel->iceKgM2, peak = i;
    }
    check(counts["supported"] == supported &&
          counts["Carbon dioxide frost at the parcel source"] == sourceFrost &&
          counts["Dry lift reaches carbon dioxide frost"] == liftFrost &&
          counts["Dry lift requires at most 1% water vapour by mole"] == 24 - supported - sourceFrost - liftFrost,
          "Count supported trials separately from frost and excessive water");
    check(std::abs(most - maxIce) < 1e-6, "Maximum retained trial among supported steps");
    std::printf("%d/%s %d deg, %.8g Pa, %.7g g/mol, %.7g J/(kg K)\n", seed,id,latitude,
                year.pressurePa, year.molarMassG, year.heatJkgK);
    for (const auto& [name,count] : counts) if (count) std::printf("  %d %s\n",count,name.c_str());
    if (peak >= 0) {
        const auto parcel = weather::seasonalIce(year,peak,reason);
        std::printf("  Max retained trial step %d, %.7g K, %.7g Pa water, %.7g kg/m2 water, %.7g kg/m2 ice\n",
                    peak, parcel->startK, year.starts[peak].waterPa, parcel->waterKgM2, most);
        auto dry = year;
        dry.starts[peak].waterPa = 0;
        const auto empty = weather::seasonalIce(dry, peak, reason);
        check(empty && !empty->waterKgM2 && !empty->iceKgM2, "Known zero water yields zero ice");
        auto grid = climate::parcelGrid(world,host,reason);
        check(bool(grid), "Grid for the same seasonal solution");
        const int index = (latitude+90)/10;
        (*grid)[index] = dry;
        const int adjacent = index ? index-1 : 1;
        (*grid)[adjacent].starts[peak].carbonFrost = true;
        const auto zones = weather::regionalIce(*grid,peak);
        check(zones[index].latitudeDeg == latitude && zones[index].parcel &&
              !zones[index].parcel->iceKgM2 && !zones[index].parcel->waterKgM2 &&
              zones[index].reason.empty(), "A supported dry zone remains available");
        check(!zones[adjacent].parcel && zones[adjacent].reason.find("Carbon dioxide frost") != std::string::npos,
              "No ice estimate across an unsupported boundary");
        dry.starts[peak].waterPa = NAN;
        check(!weather::seasonalIce(dry, peak, reason), "Unknown water is not a dry parcel");
    }
    for (int step : {-1,24}) check(!weather::seasonalIce(year,step,reason), "Do not wrap invalid steps");
    for (double offGrid : {70.1, -100., 91.})
        check(!climate::parcelSeason(world, host, offGrid, reason), "Do not round latitude to a different grid point");
}

void solverIdentity() {
    auto module = stars::systems();
    for (auto& rule : module.rules) if (rule.name == "settled")
        rule.work = [](graph::Ask&) {
            graph::Value foreign("yes");
            foreign.whole = std::make_shared<int>(1);
            return foreign;
        };
    graph::Graph world(module, 276);
    std::string reason;
    check(!climate::parcelSeason(world, *world.find("p1"), 70, reason), "Reject a foreign solver payload");
}
}

int main() {
    solverIdentity();
    for (double period : {0., -1., double(INFINITY), double(NAN)}) {
        climate::Body invalid;
        invalid.period = period;
        check(!climate::climateOf(invalid).outside.empty(), "Reject invalid orbital period before numerical integration");
    }
    survey(276, "p1", 70, 6, 8, 1, .06808477);
    survey(276, "p1", 0, 0, 0, 0, 0);
    survey(704, "p2", 80, 24, 0, 0, .347795);
    survey(704, "p2", 0, 0, 0, 0, 0);
    survey(663, "p9", 70, 16, 0, 0, .527567);
    survey(528, "p15", 0, 12, 9, 3, .004959167);
    unavailable(10, "p9");      // airless
    unavailable(10, "p13");     // no converged climate on the frozen ocean
    unavailable(6675, "p1");    // frozen classification, zero sea
    unavailable(685713, "p2");  // methane inventory unresolved
    unavailable(278, "p15");    // unconverged
    unavailable(5775, "p5");    // no ground
    unavailable(276, "p1", "p1.settled=yes");
    unavailable(276, "p1", "p1.sea=1");
    unavailable(276, "p1", "p1.air-weight=2 g/mol");
    unavailable(276, "p1", "p1.climate-pressure=1 bar");
    unavailable(276, "p1", "p1.climate-carbon-dioxide=0 bar");
    return checks::bad ? 1 : 0;
}
