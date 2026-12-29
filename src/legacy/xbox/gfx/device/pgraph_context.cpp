// The context of a channel: PGRAPH reads it from instance memory and writes it back when the game's context switch routine says so. Of its 0x3700 bytes this chip knows the
// first word and the two memories of the vertex engine, which programs without the SDK fill there before the first load. The registers of the 3D class have places in it
// that nobody has written down; they stay as they are.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

constexpr uint32_t kPrograms = 0x1A9C, kConstants = 0x231C;         // both with the four words of a row backwards
uint32_t context_address(const Chip& chip) { return (chip.pgraph.get(kGraphContextPointer) & 0xFFFF) << 4; }

}  // namespace

void context_load(Chip& chip) {
    const uint32_t at = context_address(chip), user = chip.pramin.get(at);
    chip.pgraph.set(kGraphContextUser, user);
    if (!(user & 1)) return;                                        // no 3D object in this channel
    for (uint32_t n = 0; n < 136 * 4; ++n) chip.front_end.set_program_word(n / 4, 3 - n % 4, chip.pramin.get(at + kPrograms + 4 * n));
    for (uint32_t n = 0; n < 192 * 4; ++n) chip.front_end.set_constant(n / 4, 3 - n % 4, chip.pramin.get(at + kConstants + 4 * n));
}

void context_store(Chip& chip) {
    const uint32_t at = context_address(chip), user = chip.pgraph.get(kGraphContextUser);
    const KelvinState& state = chip.front_end.state();
    chip.pramin.set(at, user);
    if (user & 1) {
        for (uint32_t n = 0; n < 136 * 4; ++n) chip.pramin.set(at + kPrograms + 4 * n, state.program[n / 4][3 - n % 4]);
        for (uint32_t n = 0; n < 192 * 4; ++n) {
            uint32_t bits;
            std::memcpy(&bits, &state.constants[n / 4][3 - n % 4], 4);
            chip.pramin.set(at + kConstants + 4 * n, bits);
        }
    }
    chip.instance_changes.fetch_add(1, std::memory_order_acq_rel);
}

}  // namespace nue::legacy::xbox::gfx
