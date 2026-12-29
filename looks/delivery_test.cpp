#include "delivery.h"
#include <set>

int main() {
    std::vector<life::Entity> items;
    for (int i=0;i<40000;++i)
        items.push_back({std::to_string(i),"line",i<200 ? "" : std::to_string(i%200),
                         life::Form::Tuft,life::Stratum::Ground,0,0,0,.3,false});
    auto reverse=items;
    std::reverse(reverse.begin(),reverse.end());
    auto check=[](const auto& population, size_t reserved) {
        std::set<std::string> keys;
        const auto omitted=looks::deliver(population,reserved,[&](const auto& e) {
            if (&e<population.data() || &e>=population.data()+population.size())
                throw std::runtime_error("Copied entity");
            if (e.parentId.empty()!=(keys.size()<200) || (!e.parentId.empty() && !keys.count(e.parentId)))
                throw std::runtime_error("Shoot without a primary");
            keys.insert(e.id);
        });
        if (omitted!=7232+reserved || keys.size()!=32768-reserved || population.size()!=40000)
            throw std::runtime_error("Wrong delivery budget");
        return keys;
    };
    return check(items,0)!=check(reverse,0) || check(items,100)!=check(reverse,100);
}
