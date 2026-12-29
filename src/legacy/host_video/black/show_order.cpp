#include "black/show_order.hpp"

#include <algorithm>

namespace nue::legacy::host_video {
namespace {
bool counted(const std::vector<Held>& held) {
    for (size_t i = 0; i < held.size(); ++i) {
        if (!held[i].count) return false;
        for (size_t j = 0; j < i; ++j)
            if (held[j].count == held[i].count) return false;       // two pictures in one place: these numbers say nothing
    }
    return true;
}
}  // namespace

Held ShowOrder::take() {
    auto first = held_.begin();
    if (counted(held_)) first = std::min_element(held_.begin(), held_.end(), [](const Held& a, const Held& b) { return *a.count < *b.count; });
    else if (std::all_of(held_.begin(), held_.end(), [](const Held& p) { return p.time != no_time; }))
        first = std::min_element(held_.begin(), held_.end(), [](const Held& a, const Held& b) { return a.time < b.time; });
    const Held picture = *first;
    held_.erase(first);
    return picture;
}

}  // namespace nue::legacy::host_video
