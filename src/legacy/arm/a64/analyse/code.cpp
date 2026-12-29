#include "a64/analyse/code.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <thread>

namespace nue::legacy::arm::tool::a64::find {
namespace {

Flow flow_of(uint32_t offset, uint32_t word) {
    const Insn i = decode(offset, word);
    switch (i.op()) {
        case A64Op::B_uncond: return Flow::Branch;
        case A64Op::B_cond: case A64Op::CBZ: case A64Op::CBNZ: case A64Op::TBZ: case A64Op::TBNZ: return Flow::Either;
        case A64Op::BL: return Flow::Call;
        case A64Op::BLR: return Flow::CallBy;
        case A64Op::BR: return Flow::Jump;
        case A64Op::RET: return Flow::Return;
        case A64Op::BRK: case A64Op::UDF: return Flow::Stop;
        default: return i.valid() ? Flow::Next : Flow::Bad;
    }
}

}  // namespace

Code::Code(const Program& program, const std::map<uint64_t, uint64_t>& data) {
    for (const Segment& s : program.segments) {
        if (!s.execute || s.bytes.size() < 4 || s.address > 0xFFFFFFF0u) continue;
        Region r;
        r.begin = uint32_t((s.address + 3) & ~uint64_t(3));
        const size_t skip = r.begin - s.address, count = std::min<uint64_t>(s.bytes.size() - skip, 0xFFFFFFF0u - r.begin) / 4;
        if (!count) continue;
        r.end = r.begin + uint32_t(count * 4);
        r.first = count_;
        r.words.resize(count);
        r.flows.resize(count);
        for (size_t k = 0; k < count; ++k) {
            const uint8_t* const b = s.bytes.data() + skip + k * 4;
            r.words[k] = uint32_t(b[0]) | uint32_t(b[1]) << 8 | uint32_t(b[2]) << 16 | uint32_t(b[3]) << 24;
        }
        count_ += count;
        regions_.push_back(std::move(r));
    }
    std::sort(regions_.begin(), regions_.end(), [](const Region& a, const Region& b) { return a.begin < b.begin; });
    count_ = 0;
    for (Region& r : regions_) { r.first = count_; count_ += r.words.size(); }

    table();                                                            // made before the threads ask for it
    constexpr size_t kPiece = 1 << 16;
    std::vector<std::pair<Region*, size_t>> pieces;
    for (Region& r : regions_) for (size_t k = 0; k < r.words.size(); k += kPiece) pieces.push_back({&r, k});
    parallel(pieces.size(), [&](size_t index, unsigned) {
        Region& r = *pieces[index].first;
        for (size_t k = pieces[index].second, end = std::min(k + kPiece, r.words.size()); k < end; ++k) r.flows[k] = flow_of(r.begin + uint32_t(k * 4), r.words[k]);
    });

    const auto mark = [&](uint64_t address, uint64_t size) {
        for (Region& r : regions_) {
            const uint64_t from = std::max<uint64_t>(address & ~uint64_t(3), r.begin), to = std::min<uint64_t>(size > r.end ? r.end : address + size, r.end);
            for (uint64_t o = from; o < to; o += 4) r.flows[(o - r.begin) / 4] = Flow::Data;
        }
    };
    for (const Range& d : program.data) mark(d.address, d.size);
    for (const auto& [address, size] : data) mark(address, size);
}

int64_t branch_target(uint32_t offset, uint32_t word) {
    const auto field = [word](uint32_t low, uint32_t bits) { return int64_t(uint64_t(word >> low) << (64 - bits)) >> (64 - bits); };
    if ((word & 0x7C000000) == 0x14000000) return int64_t(offset) + field(0, 26) * 4;               // b, bl
    if ((word & 0x7E000000) == 0x36000000) return int64_t(offset) + field(5, 14) * 4;               // tbz, tbnz
    return int64_t(offset) + field(5, 19) * 4;                                                      // b.cond, cbz, cbnz
}

bool padding(uint32_t word) { return word == 0 || word == 0xD503201F || word == 0xE7FFDEFE || (word & 0xFFE0001F) == 0xD4200000; }

unsigned workers() {
    static const unsigned n = std::clamp(std::thread::hardware_concurrency(), 1u, 32u);
    return n;
}

void parallel(size_t count, const std::function<void(size_t, unsigned)>& work) {
    const unsigned threads = unsigned(std::min<size_t>(workers(), count / 16 + 1));                 // a handful of functions is done before a thread has started
    if (threads <= 1) {
        for (size_t k = 0; k < count; ++k) work(k, 0);
        return;
    }
    std::atomic<size_t> next{0};
    std::exception_ptr failure;
    std::mutex guard;
    const size_t step = std::clamp<size_t>(count / (threads * 16), 1, 64);
    const auto run = [&](unsigned worker) {
        try {
            for (;;) {
                const size_t from = next.fetch_add(step);
                if (from >= count) return;
                for (size_t k = from; k < std::min(from + step, count); ++k) work(k, worker);
            }
        } catch (...) {
            const std::lock_guard lock(guard);
            if (!failure) failure = std::current_exception();
            next = count;
        }
    };
    std::vector<std::thread> pool;
    for (unsigned t = 1; t < threads; ++t) pool.emplace_back(run, t);
    run(0);
    for (std::thread& t : pool) t.join();
    if (failure) std::rethrow_exception(failure);
}

}  // namespace nue::legacy::arm::tool::a64::find
