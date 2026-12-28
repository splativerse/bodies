#include "frames.h"
#include "checks.h"
#include "../modules/substrate/providers.h"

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
    return checks::bad ? 1 : 0;
}
