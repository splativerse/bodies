#pragma once
#include <life/entity.h>
#include <algorithm>
#include <stdexcept>

namespace looks {
// Preserve the entire census for inspection and ground exclusions. Visit
// records by reference, allocating a selection only for oversized pages.
template<class Visit>
size_t deliver(const std::vector<life::Entity>& items, size_t reserved, Visit visit) {
    if (reserved>32768) throw std::runtime_error("Surface record limit exceeded");
    const size_t limit=32768-reserved;
    if (items.size()<=limit) {
        for (const auto& item : items) visit(item);
        return 0;
    }
    const auto removed=items.size()-limit;
    std::vector<std::pair<uint64_t,size_t>> ranks;
    ranks.reserve(items.size());
    for (size_t i=0;i<items.size();++i) if (!items[i].parentId.empty())
        ranks.emplace_back(graph::keyed(1,items[i].id),i);
    if (ranks.size()<removed) throw std::runtime_error("Surface primary budget exceeded");
    const auto keep=ranks.size()-removed;
    std::nth_element(ranks.begin(),ranks.begin()+keep,ranks.end(),[&](auto a,auto b) {
        return a.first!=b.first ? a.first<b.first : items[a.second].id<items[b.second].id;
    });
    // Primaries precede shoots. Preserve input order within each group.
    std::vector<bool> won(items.size());
    for (size_t i=0;i<keep;++i) won[ranks[i].second]=true;
    for (const auto& item : items) if (item.parentId.empty()) visit(item);
    for (size_t i=0;i<items.size();++i) if (won[i]) visit(items[i]);
    return removed;
}
}
