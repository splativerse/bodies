// system: a star with its planets and moons from one number.
#include "stars.h"

#ifdef BODIES_HAS_LIFE
#include "biosphere.h"
#include <string_view>
#endif

int main(int count, char** given) {
#ifdef BODIES_HAS_LIFE
    for (int i = 1; i + 1 < count; ++i) {
        if (std::string_view(given[i]) != "--with" || std::string_view(given[i+1]) != "biosphere") continue;
        const auto& module = stars::withBiosphere();
        // Latentverse accepts --schema as a single argument on the selected profile.
        if (count == 4 && std::string_view(given[i == 1 ? 3 : 1]) == "--schema") {
            char* args[] = {given[0], given[i == 1 ? 3 : 1], nullptr};
            return graph::run(module, 2, args);
        }
        return graph::run(module, count, given);
    }
#endif
    return graph::run(stars::systems(), count, given);
}
