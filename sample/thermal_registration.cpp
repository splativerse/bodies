#include "thermal.h"
#include "checks.h"
#include "scene/scene.h"

using namespace graph;
using checks::check;

int main() {
    Module absent;
    Providers missing;
    frames::registerThermal(absent,missing);
    check(absent.extensions.empty() && missing.registered().empty(),"registered without a thermal model");

    auto module = stars::systems();
    constexpr auto kinds = stars::Star | stars::Planet | stars::Moon;
    attachScenes(module,frames::Scene,kinds,"au");
    const auto offset = [](Sample&, Entry& e) -> Observation {
        return e.kind == stars::Star ? std::vector<double>{2,4,0} : std::vector<double>{-1,0,0};
    };
    for (const auto unit : {"", "km"}) {
        Providers incompatible;
        if (*unit) incompatible.add({"bodies.offset",unit,kinds,offset});
        try {
            frames::registerThermal(module,incompatible);
            check(false,"registered without offsets in metres");
        } catch (const std::invalid_argument&) {}
        check(!module.extensions.count("bodies.sample.thermal") && !incompatible.find("bodies.thermal-flux"),
              "a failed registration left a partial model");
    }

    Providers providers;
    providers.add({"bodies.offset","m",kinds,offset});
    frames::registerThermal(module,providers);
    Graph world(module,109,{});
    world.parts.insert("climate");
    Sample point(world,providers,{"p4",{1,0,0}});
    const auto& cosine = point.get("p4","bodies.thermal-incidence");
    // Host to star is (3,4,0). The point-to-star ray gives a different angle.
    check(cosine.is() && std::abs(cosine.number-.6) < 1e-12,"ignored the supplied frame offsets");
    return checks::bad ? 1 : 0;
}
