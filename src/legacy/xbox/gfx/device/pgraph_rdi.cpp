// The register window of PGRAPH, 0x400750 and 0x400754: an index and the data behind it, for memories inside the engine that have no address of their own. The index moves on
// by one word with every access. The vertex constants are the only one of them that this chip has; the others are remembered.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

bool is_constants(uint32_t index) { const uint32_t memory = index >> 16 & 0x1FF; return memory == 0x17 || memory == 0xCC; }

uint32_t advance(Chip& chip) {
    const uint32_t index = chip.pgraph.get(kGraphRdiIndex);
    chip.pgraph.set(kGraphRdiIndex, (index & ~0x1FFCu) | ((index + 4) & 0x1FFC));
    return index & 0x01FF1FFC;
}

}  // namespace

// A row of the constants lies backwards: w first.
uint32_t rdi_read(Chip& chip) {
    const uint32_t index = advance(chip);
    if (!is_constants(index)) { const auto it = chip.rdi.find(index); return it == chip.rdi.end() ? 0 : it->second; }
    const uint32_t word = (index & 0x1FFC) / 4;
    uint32_t bits = 0;
    if (word / 4 < 192) chip.fifo.call([&] { std::memcpy(&bits, &chip.front_end.state().constants[word / 4][3 - word % 4], 4); });
    return bits;
}

void rdi_write(Chip& chip, uint32_t value) {
    const uint32_t index = advance(chip);
    if (!is_constants(index)) { chip.rdi[index] = value; return; }
    const uint32_t word = (index & 0x1FFC) / 4;
    chip.fifo.call([&] { chip.front_end.set_constant(word / 4, 3 - word % 4, value); });
}

}  // namespace nue::legacy::xbox::gfx
