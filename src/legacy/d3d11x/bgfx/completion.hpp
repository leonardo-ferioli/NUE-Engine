// Writes numbers into memory when the GPU gets there: a thread that waits, because the game only looks at the memory.
#pragma once
#include <bgfx/nue_d3d.h>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace nue::d3d11x {
class Completion {
public:
    ~Completion();   // finishes what is queued
    void add(::bgfx::nue::d3d::Serial after, void* where, uint64_t value, uint32_t bytes);
private:
    struct Item { ::bgfx::nue::d3d::Serial after; void* where; uint64_t value; uint32_t bytes; };
    void run();
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Item> items_;
    bool stop_ = false;
    std::thread thread_;   // started with the first item
};
}  // namespace nue::d3d11x
