#pragma once
#include <life/entity.h>
#include <algorithm>
#include <stdexcept>

namespace looks {
// Bound only the delivery copy. Census, competition and deposition have
// already used every root. The primary budget is <= 64*(6+128) per tile.
inline size_t limitDelivery(std::vector<life::Entity>& items, size_t reserved=0) {
    if (reserved>32768) throw std::runtime_error("Surface record limit exceeded");
    const size_t limit=32768-reserved;
    if (items.size()<=limit) return 0;
    const auto removed=items.size()-limit;
    auto shoots=std::stable_partition(items.begin(),items.end(),[](const auto& e){ return e.parentId.empty(); });
    if (size_t(shoots-items.begin())>limit) throw std::runtime_error("Surface primary budget exceeded");
    std::vector<std::pair<uint64_t,size_t>> ranks;
    ranks.reserve(items.end()-shoots);
    for (auto i=shoots;i!=items.end();++i)
        ranks.emplace_back(graph::keyed(1,i->id),i-items.begin());
    const auto keep=ranks.size()-removed;
    std::nth_element(ranks.begin(),ranks.begin()+keep,ranks.end(),[&](auto a,auto b) {
        return a.first!=b.first ? a.first<b.first : items[a.second].id<items[b.second].id;
    });
    // Preserve original record order among the survivors.
    std::vector<bool> won(items.size());
    for (size_t i=0;i<keep;++i) won[ranks[i].second]=true;
    auto next=shoots;
    for (auto i=shoots;i!=items.end();++i) if (won[i-items.begin()]) {
        if (i!=next) *next=std::move(*i);
        ++next;
    }
    items.erase(next,items.end());
    return removed;
}
}
