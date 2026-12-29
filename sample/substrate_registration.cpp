#include "frames.h"
#include "checks.h"
#include "../modules/substrate/providers.h"
#include <cmath>

int main() {
    using checks::check;
    for (const auto conflict : {"bodies.substrate-material","bodies.substrate-phase",
                                "bodies.substrate-slope","bodies.substrate-cover"}) {
        auto module = frames::world();
        graph::Providers providers;
        providers.add({conflict,"",stars::Planet,[](auto&,auto&) { return graph::Observation("original"); }});
        try {
            substrate::registerProviders(module,providers,frames::radialSite);
            check(false,"accepted a duplicate substrate provider");
        } catch (const std::invalid_argument&) {}
        check(!module.extensions.count("bodies.sample.substrate"),"left a partial substrate extension");
        check(providers.registered().size() == 1 && providers.find(conflict) &&
              providers.find(conflict)->kinds == stars::Planet,"changed the existing provider registry");
    }
    using graph::Observation, graph::Status;
    auto module = frames::world();
    graph::Providers providers;
    substrate::registerProviders(module,providers,frames::radialSite);
    for (const auto& unit : {"", "m"}) {
        graph::Providers substitute;
        if (*unit)
            substitute.add({"bodies.substrate-cover",unit,stars::Planet | stars::Moon,
                            [](auto&,auto&) { return Observation(0.); },true,true});
        try {
            substrate::registerFragmentPlacement(module,substitute);
            check(false,"accepted placement without valid cover");
        } catch (const std::invalid_argument&) {}
        check(!module.extensions.count("bodies.surface.bank-profile") &&
              !substitute.find("bodies.bank-profile"),"published an incomplete placement provider");
        try {
            substrate::registerFragmentArea(module,substitute);
            check(false,"accepted a missing or dimensional cover source");
        } catch (const std::invalid_argument&) {}
        check(!module.extensions.count("bodies.sample.fragment-area") &&
              !substitute.find("bodies.fragment-area"),"published an incomplete area provider");
    }
    for (const auto& unit : {"", "kg"}) {
        auto inputs=frames::world();
        inputs.extend("bodies.surface.bank-profile",{},[](auto&){});
        graph::Providers samples;
        if (*unit) samples.add({"bodies.bank-profile",unit,stars::Planet | stars::Moon,
                                [](auto&,auto&){return Observation(1.);},true,true});
        try {
            substrate::registerBankRise(inputs,samples);
            check(false,"accepted missing or non-metre profile");
        } catch (const std::invalid_argument&) {}
        check(!inputs.extensions.count("bodies.sample.bank-rise") && !samples.find("bodies.bank-rise"),
              "invalid profile left a partial extension");
    }
    Observation cover = std::vector<double>{.25,.25,.5,0,0};
    cover.resolutionM = 2.;
    cover.uncertainty = .01;
    const auto projected = substrate::fragmentArea(cover,2.);
    check(projected.value.list == std::vector<double>{2*M_PI,0,0} &&
          projected.resolutionM == 2. && projected.uncertainty == .04*M_PI,
          "lost zero shares, filter width or absolute uncertainty");
    for (const auto& malformed : std::vector<std::vector<double>>{
             {1,0,0}, {0,0,0,0,0}, {.5,.5,0,-.5,.5}, {NAN,0,0,0,1}})
        check(substrate::fragmentArea(malformed,2.).status == Status::Unknown,
              "accepted an invalid cover partition");
    check(substrate::fragmentArea(cover,-1).status == Status::Unsupported,
          "accepted a negative radius");
    return checks::bad ? 1 : 0;
}
