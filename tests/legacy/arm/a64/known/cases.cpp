#include "cases.hpp"

#include <initializer_list>
#include <span>
#include <utility>

namespace known_test {
namespace {

struct Row { uint32_t a, b, fmax, fmaxnm, fmin, fminnm; };              // two single-precision numbers and what four instructions make of them

constexpr uint64_t kFlushToZero = 1 << 24, kDefaultNaN = 1 << 25;
bool is_nan(uint32_t v) { return (v & 0x7FFFFFFF) > 0x7F800000; }

}  // namespace

Cases::Cases() {
    const auto program = [&](const char* name, std::initializer_list<uint32_t> words) { programs.push_back({name, words, {}}); };
    const auto run = [&](const char* name = "") -> Run& { programs.back().runs.push_back({name, {}, {}}); return programs.back().runs.back(); };
    const auto left_out = [&](const char* name, uint32_t count, const char* why) { this->left_out.push_back({name, count, why}); };
    const auto where_it_ended = [&](uint32_t count) { places = count; };
    // fp_min_max.cpp: s1 and s2, or the lanes of v1 and v2, in the four modes that matter to these instructions.
    const auto smaller_or_larger = [&](std::span<const Row> both_ways, std::span<const Row> one_way, uint32_t Row::* result) {
        const auto one = [&](uint32_t a, uint32_t b, uint32_t wanted, uint64_t mode) {
            run().v(0, 42, 0).v(1, a, 0).v(2, b, 0).fpcr(mode).want_v(0, mode & kDefaultNaN && is_nan(wanted) ? 0x7FC00000 : wanted, 0);
        };
        for (const uint64_t mode : {uint64_t(0), kDefaultNaN, kFlushToZero, kFlushToZero | kDefaultNaN}) {
            for (const Row& r : both_ways) one(r.a, r.b, r.*result, mode), one(r.b, r.a, r.*result, mode);
            for (const Row& r : one_way) one(r.a, r.b, r.*result, mode);
        }
    };
#include "cases.inc"
}

}  // namespace known_test
