// What is known about the code memory: instructions that were taken apart, and for each start whether a translation stands for the program.
#include "nue_legacy/mips/module.hpp"
#include "nue_legacy/ps2/vu/reach.hpp"
#include "program/interpreter.hpp"

namespace nue::legacy::ps2::vu {

void Interpreter::prepare() {
    if (!steps_.empty()) return;
    const std::span<uint8_t> code = unit_.code();
    steps_.resize(code.size() / 8);
    known_.resize(code.size() / 8, Known::nothing);
    functions_.resize(code.size() / 8, nullptr);
    copy_.assign(code.begin(), code.end());
    nobody_.vf[0].f32[3] = 1.0f;
}

void Interpreter::changed(uint32_t address, uint32_t bytes) {
    if (steps_.empty() || bytes == 0) return;
    const std::span<uint8_t> code = unit_.code();
    const size_t size = code.size(), first = address & ~7u, end = size_t(address) + bytes;
    bool different = false;
    for (size_t place = first; place < end && place < first + size; place += 8) {
        const size_t at = place & (size - 1);
        if (std::memcmp(copy_.data() + at, code.data() + at, 8) == 0) continue;                 // games upload the same programs in every frame
        std::memcpy(copy_.data() + at, code.data() + at, 8);
        steps_[at / 8].ready = false;
        different = true;
    }
    if (different) known_.assign(known_.size(), Known::nothing);
}

NativeFunction Interpreter::native(std::span<const VectorUnit::Native> natives, uint32_t start) {
    prepare();
    if (natives_seen_ != natives.size()) {
        natives_seen_ = natives.size();
        known_.assign(known_.size(), Known::nothing);
    }
    Known& known = known_[start >> 3];
    if (known == Known::nothing) {
        const std::span<const uint8_t> code = unit_.code();
        known = Known::interpreted;
        for (const VectorUnit::Native& n : natives) {
            if (n.start != start || !n.function || size_t(n.begin) + n.bytes > code.size() || mips::code_hash(code.data() + n.begin, n.bytes) != n.hash) continue;
            known = Known::translated;
            functions_[start >> 3] = n.function;
            break;
        }
    }
    if (known == Known::translated) return functions_[start >> 3];
    if (known == Known::interpreted && unit_.met) {
        known = Known::told;
        tell(start);
    }
    return nullptr;
}

void Interpreter::tell(uint32_t start) {
    const Reach reach = reachable(unit_.code(), start);
    const std::span<const uint8_t> code = unit_.code().subspan(reach.begin, reach.bytes);
    const uint64_t hash = mips::code_hash(code.data(), reach.bytes), key = (hash ^ start) * 0x100000001B3ull ^ reach.begin;
    if (told_.insert(key).second) unit_.met(start, reach.begin, code);
}

}  // namespace nue::legacy::ps2::vu
