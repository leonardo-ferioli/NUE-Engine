// The sizes come out of one sum: what a game has in all, less its flexible part, is direct memory. 64 MiB of the flexible part are the system's own.
#include "memory/limits.hpp"
#include "memory/types.hpp"

#include "module.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/loader/elf.hpp"

#include "nue/core.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>

namespace nue::legacy::ps4::system::memory {
namespace {

constexpr uint64_t kGame = 5248 * kMiB, kGameNeo = 5888 * kMiB;
constexpr uint64_t kFlexible = 448 * kMiB, kSystemPart = 64 * kMiB;

// A value of the program's own memory: false when it is not in one of its segments, whatever the pointer says.
template <class T> bool read(const Module& m, uint64_t address, T& out) {
    for (const ModuleSegment& s : m.segments) {
        if (address < s.address || address - s.address > s.bytes || s.bytes - (address - s.address) < sizeof(T)) continue;
        std::memcpy(&out, reinterpret_cast<const void*>(static_cast<uintptr_t>(address)), sizeof(T));
        return true;
    }
    return false;
}
// The structure grew with the years: its first word says how much of it there is.
bool memory_param(const Module& m, loader::MemoryParam& out) {
    loader::ProcessParam p{};
    struct { uint64_t size; uint32_t magic, entries; } head{};
    if (!m.process_param || !read(m, m.process_param, head) || head.magic != loader::kProcessParamMagic) return false;
    constexpr uint64_t kAt = offsetof(loader::ProcessParam, memory_param);
    if (head.size < kAt + 8 || !read(m, m.process_param + kAt, p.memory_param) || !p.memory_param) return false;
    uint64_t size = 0;
    if (!read(m, p.memory_param, size)) return false;
    uint64_t words[sizeof(loader::MemoryParam) / 8] = {};
    for (size_t i = 0; i < std::size(words) && (i + 1) * 8 <= size; ++i) if (!read(m, p.memory_param + i * 8, words[i])) break;
    std::memcpy(&out, words, sizeof out);
    return true;
}

}  // namespace

uint32_t sdk_version() {
    const Module* program = module_by_handle(0);
    return program && program->sdk_version ? program->sdk_version : ~0u;
}

Limits limits() {
    const bool neo = system_configuration().neo;
    uint64_t game = neo ? kGameNeo : kGame, flexible = kFlexible;
    bool extended = true;                                               // the last part of it is an extra: 256 MiB of a Neo, 128 of a base console. From 5.00 on everybody has it
    loader::MemoryParam p{};
    if (const Module* program = module_by_handle(0); program && memory_param(*program, p)) {
        uint64_t asked = 0;
        if (p.flexible_memory_size && read(*program, p.flexible_memory_size, asked) && asked != ~0ull) {
            if (asked <= kFlexible && whole(asked)) flexible = asked;
            else {
                static std::atomic<bool> told{false};
                if (!told.exchange(true)) NUE_LOGW("ps4", "the program asks for %llu bytes of flexible memory, and a title can have at most 448 MiB of it, in pages of 16 KiB: it gets those", ull(asked));
            }
        }
        if (sdk_version() < 0x05000000) {
            uint8_t on = 0;
            const uint64_t flag = neo ? p.extended_memory_1 : p.extended_memory_2;
            extended = flag && read(*program, flag, on) && on == 1;
        }
    }
    if (!extended) game -= neo ? 256 * kMiB : 128 * kMiB;
    Limits out{game - flexible - kSystemPart, flexible};
    if (const uint64_t there = space().physical_bytes; space().size && out.direct > there) {
        static std::atomic<bool> told{false};
        if (!told.exchange(true)) NUE_LOGW("ps4", "the title may have %llu MiB of direct memory, and its window was made with %llu: it gets those", ull(out.direct / kMiB), ull(there / kMiB));
        out.direct = down(there, kPage);
    }
    return out;
}

}  // namespace nue::legacy::ps4::system::memory
