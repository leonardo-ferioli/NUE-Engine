#include "tool/parallel.hpp"

#include <algorithm>
#include <atomic>
#include <thread>
#include <vector>

namespace nue::legacy::arm::tool {

void in_parallel(size_t count, const std::function<void(size_t)>& one) {
    std::atomic<size_t> next{0};
    const auto work = [&] { for (size_t i = next.fetch_add(1); i < count; i = next.fetch_add(1)) one(i); };
    std::vector<std::thread> helpers;
    const size_t most = std::min<size_t>({count, std::max(1u, std::thread::hardware_concurrency()), 64});
    for (size_t k = 1; k < most; ++k) helpers.emplace_back(work);
    work();
    for (std::thread& t : helpers) t.join();
}

}  // namespace nue::legacy::arm::tool
