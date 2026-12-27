// A processor for the guests of this folder and its neighbours: the program's bytes at 0x08000000, memory at 0x03000000, and a stop that a test can look at. In pages for the
// ARM7 and the ARM9, in one piece for the ARM11.
#pragma once
#include "nue_legacy/arm/a32/run.hpp"
#include "nue_legacy/guest_memory.hpp"
#include "nue_test.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <vector>

namespace guest_test {
using namespace nue::legacy::arm;

struct Stopped { A32Stop why; uint32_t address; };

struct Machine {
    std::vector<uint8_t> image, ram;
    std::vector<uint8_t*> reads, writes;
    A32Code code;
    A32Host host;
    std::unique_ptr<A32Core> core;
    std::unique_ptr<nue::legacy::ArenaMemory> flat;
    static constexpr uint32_t kStack = 0x03003F00;

    Machine(const Program& p, const A32Module& module) : ram(kA32PageBytes), reads(kA32Pages), writes(kA32Pages), host(a32_default_host()) {
        for (const Segment& s : p.segments) if (!s.write) image.resize(std::max(image.size(), (size_t(s.address - 0x08000000 + s.size) + kA32PageBytes - 1) & ~size_t(kA32PageBytes - 1)));
        for (const Segment& s : p.segments) std::copy(s.bytes.begin(), s.bytes.end(), s.write ? ram.begin() + std::ptrdiff_t(s.address & (kA32PageBytes - 1)) : image.begin() + std::ptrdiff_t(s.address - 0x08000000));
        for (size_t n = 0; n < image.size() / kA32PageBytes; ++n) reads[(0x08000000 >> kA32PageShift) + n] = image.data() + n * kA32PageBytes;
        for (uint32_t a = 0x03000000; a < 0x04000000; a += kA32PageBytes) reads[a >> kA32PageShift] = writes[a >> kA32PageShift] = ram.data();
        if (module.isa == Isa::V6K) {
            nue::legacy::ArenaConfig config;
            config.arena_size = 0x40000000;
            config.alloc_begin = 0x20000000;
            config.alloc_end = 0x30000000;
            flat = nue::legacy::ArenaMemory::create(config);
            CHECK(flat != nullptr);
            CHECK_EQ(flat->commit(0x08000000, uint32_t(image.size()), nue::legacy::kPageReadWrite), NUE_OK);
            CHECK_EQ(flat->commit(0x03000000, kA32PageBytes, nue::legacy::kPageReadWrite), NUE_OK);
            std::copy(image.begin(), image.end(), flat->base() + 0x08000000);
            std::copy(ram.begin(), ram.end(), flat->base() + 0x03000000);
        }
        code.attach(module);
        host.stop = [](A32Context&, A32Stop why, uint32_t address, uint32_t) { throw Stopped{why, address}; };
        host.miss = [](A32Context&, uint8_t*, uint32_t key) { throw Stopped{A32Stop::NoFunction, key}; };
        fresh();
    }
    void fresh() {
        core = std::make_unique<A32Core>(host);
        A32Context& c = core->c;
        c.code = &code;
        c.read_pages = reads.data();
        c.write_pages = writes.data();
        c.r[13] = kStack;
        for (uint32_t n = 4; n < 12; ++n) c.r[n] = 0x100 + n;
    }
    std::optional<Stopped> stopped;                             // by the last call
    uint32_t call(uint32_t key, std::initializer_list<uint32_t> arguments) {
        stopped.reset();
        try {
            const uint32_t answer = a32_call(core->c, flat ? flat->base() : nullptr, key, arguments);
            CHECK_EQ(core->c.depth, 0u);
            CHECK_EQ(core->c.r[13], kStack);
            for (uint32_t n = 4; n < 12; ++n) CHECK_EQ(core->c.r[n], 0x100 + n);
            return answer;
        } catch (const Stopped& s) {
            stopped = s;
            fresh();                                            // its frames are gone
            return 0;
        }
    }
};

}  // namespace guest_test
