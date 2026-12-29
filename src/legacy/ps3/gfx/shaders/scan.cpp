// Finding programs: where they end, which of their words are constants, which slots of the vertex instruction memory are reached.
#include "nue_legacy/ps3/gfx/shaders.hpp"
#include "shaders/isa/fragment.hpp"
#include "shaders/isa/vertex.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::ps3::rsx {
using namespace shaders;

// Two programs that differ in their constants only must give the same words: games change them in place, a hundred times each frame.
bool scan_fragment_program(std::span<const uint8_t> memory, FragmentSource& source, std::vector<uint32_t>& masked) {
    source = {};
    masked.clear();
    std::vector<fragment::Instruction> program;
    std::string error;
    const auto read = [&](uint32_t slot, fragment::Words& to) {
        if ((uint64_t(slot) + 1) * 16 > memory.size()) return false;
        to = fragment::read_slot(memory.data() + size_t(slot) * 16);
        return true;
    };
    if (!fragment::walk(read, program, error)) return false;
    for (const fragment::Instruction& in : program) {
        const fragment::Words words = fragment::read_slot(memory.data() + size_t(in.slot) * 16);
        masked.insert(masked.end(), words.begin(), words.end());
        if (in.constant_slot == fragment::kNone) continue;
        source.constant_offsets.push_back(in.constant_slot * 16);
        masked.resize(masked.size() + 4);
    }
    source.bytes = uint32_t(masked.size() * 4);
    return true;
}

void read_fragment_constants(std::span<const uint8_t> memory, const FragmentSource& source, std::span<std::byte> to) {
    for (size_t i = 0; i < source.constant_offsets.size() && (i + 1) * 16 <= to.size(); ++i) {
        fragment::Words value{};
        if (size_t(source.constant_offsets[i]) + 16 <= memory.size()) value = fragment::read_slot(memory.data() + source.constant_offsets[i]);
        std::memcpy(to.data() + i * 16, value.data(), 16);
    }
}

bool scan_vertex_program(std::span<const std::array<uint32_t, 4>> memory, uint32_t start, VertexKey& key) {
    key.program.clear();
    key.first = key.start = start;
    const uint32_t slots = uint32_t(std::min<size_t>(memory.size(), vertex::kSlots));
    std::vector<uint8_t> reached(slots);
    std::vector<uint32_t> open{start};
    bool ends = false, anywhere = false;
    while (!open.empty()) {
        const uint32_t at = open.back();
        open.pop_back();
        if (at >= slots) return false;
        if (reached[at]) continue;
        reached[at] = 1;
        const vertex::Instruction in = vertex::decode(memory[at]);
        const vertex::Flow flow = vertex::flow(in);
        const bool goes = flow != vertex::Flow::None && !vertex::never_taken(in);
        if (goes && (flow == vertex::Flow::Jump || flow == vertex::Flow::Call)) open.push_back(in.target);
        anywhere |= goes && flow == vertex::Flow::ComputedJump;                     // no telling where: all of the memory belongs to it
        ends |= in.end || (goes && flow == vertex::Flow::Return);
        const bool goes_on = !in.end && (!goes || flow == vertex::Flow::Call || vertex::is_conditional(in));
        if (goes_on) open.push_back(at + 1);
    }
    if (anywhere) {
        std::fill(reached.begin(), reached.end(), uint8_t(1));
        for (uint32_t i = 0; i < slots; ++i) ends |= vertex::decode(memory[i]).end;
    }
    if (!ends) return false;
    const auto lowest = uint32_t(std::find(reached.begin(), reached.end(), 1) - reached.begin());
    const auto highest = uint32_t(reached.rend() - std::find(reached.rbegin(), reached.rend(), 1));
    key.first = lowest;
    key.program.assign(memory.begin() + lowest, memory.begin() + highest);
    for (uint32_t i = lowest; i < highest; ++i) if (!reached[i]) key.program[i - lowest] = {};
    return true;
}

}  // namespace nue::legacy::ps3::rsx
