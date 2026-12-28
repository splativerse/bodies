#include "site.h"
#include "climate.h"
#include "../system/stars.h"
#include "../system/physics.h"
#include "checks.h"

using checks::check;
using graph::Status;

static void radiation() {
    // A cloudless circular orbit without tilt admits an analytic daily mean.
    // Keep the ground albedo constant even if the model produces snow.
    climate::Causes c;
    c.round = c.tilt = 0;
    climate::Constants k;
    k.white = k.landDark;
    k.cloudShare = 0;
    std::vector<double> incident;
    auto result = climate::Model(c, k, 3, 24).run(400, &incident);
    const double sky = k.clear / (1 + k.clear);
    const double down = c.light / stars::physics::pi * (1 - sky) / (1 - sky * k.landDark);
    check(result.settled && incident.size() == 72, "Analytic control settled");
    check(std::abs(incident.at(24) - down) < 1e-9, "Incident light includes night and sky-ground reflections");
    check(std::abs(incident.at(0) - down * .5) < 1e-9, "Cosine projection at 60 degrees south");
}

static void unknown(const climate::Season& s) {
    for (const auto* o : {&s.temperatureK, &s.lightWm2, &s.liquidFraction, &s.precipitationKgM2Day})
        check(o->status == Status::Unknown && !o->value.is() && !o->resolutionM, "Unknown seasonal evidence stays absent");
}

int main() {
    radiation();
    const auto& module = stars::systems();
    graph::Graph g(module, 17305);
    auto& p = *g.find("p2");
    const auto shore = climate::landSeason(g, p, 0, 0);
    const double width = g.get(p, "radius").number * stars::physics::earthRadius * stars::physics::pi / 18;
    for (const auto* o : {&shore.temperatureK, &shore.lightWm2, &shore.liquidFraction, &shore.precipitationKgM2Day})
        check(o->status == Status::Available && o->resolutionM == width && !o->uncertainty && !o->validity.empty(),
              "Coarse native width and provenance on each estimate");
    check(shore.liquidFraction.value.number == 1 && std::abs(shore.temperatureK.value.number - 289.68) < .1,
          "Low equatorial land admits liquid all year");
    check(std::abs(shore.lightWm2.value.number - 248.06) < .1 && std::abs(shore.precipitationKgM2Day.value.number - 1.626) < .005,
          "Shortwave and potential daily precipitation at that site");

    const auto solved = g.get(p, "settled").whole;
    const auto hill = climate::landSeason(g, p, 0, 2000);
    check(hill.liquidFraction.value.number == 8 / 12. && std::abs(hill.temperatureK.value.number - 280.54) < .1 &&
          std::abs(hill.lightWm2.value.number - 313.25) < .1,
          "Means use the same eight eligible months at higher elevation");
    const auto ice = climate::landSeason(g, p, 0, 6000);
    check(ice.liquidFraction.status == Status::Available && ice.liquidFraction.value.number == 0,
          "A solved cold site can have zero liquid months");
    for (const auto* o : {&ice.temperatureK, &ice.lightWm2, &ice.precipitationKgM2Day})
        check(o->status == Status::Inapplicable && !o->value.is(), "Empty seasonal means stay absent");
    check(climate::landSeason(g, p, 90, 12000).liquidFraction.status == Status::Available, "Upper grid boundary");
    check(solved && solved == g.get(p, "settled").whole, "One shared climate solution");

    unknown(climate::landSeason(g, p, 91, 0));
    unknown(climate::landSeason(g, p, NAN, 0));
    unknown(climate::landSeason(g, p, 0, -.01));
    unknown(climate::landSeason(g, p, 0, 12001));
    unknown(climate::landSeason(g, *g.find("p3"), 0, 0)); // vacuum
    unknown(climate::landSeason(g, g.root(), 0, 0));
    for (const auto& statement : {"p2.settled=yes", "p2.sea=1", "p2.climate-pressure=0.01"}) {
        graph::Read input;
        graph::state(module, input, statement);
        graph::Graph changed(module, 17305, input.statements);
        unknown(climate::landSeason(changed, *changed.find("p2"), 0, 0));
    }
    return checks::bad ? 1 : 0;
}
