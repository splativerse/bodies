#include "delivery.h"
#include <set>

int main() {
    std::vector<life::Entity> items;
    for (int i=0;i<40000;++i)
        items.push_back({std::to_string(i),"line",i<200 ? "" : std::to_string(i%200),
                         life::Form::Tuft,life::Stratum::Ground,0,0,0,.3,false});
    auto reverse=items;
    std::reverse(reverse.begin(),reverse.end());
    auto check=[](auto& population) {
        if (looks::limitDelivery(population)!=7232 || population.size()!=32768 || looks::limitDelivery(population))
            throw std::runtime_error("Wrong delivery budget");
        std::set<std::string> keys;
        for (const auto& e : population) {
            if (e.parentId.empty()!=(keys.size()<200) || (!e.parentId.empty() && !keys.count(e.parentId)))
                throw std::runtime_error("Shoot without a primary");
            keys.insert(e.id);
        }
        return keys;
    };
    return check(items)!=check(reverse);
}
