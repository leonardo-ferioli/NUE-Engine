#include "common/programs.hpp"

namespace nue::legacy::dol {

std::span<const MakeProgram> common_programs() {
    static constexpr MakeProgram kMakers[] = {audio::make_boot_stub, audio::make_card_unlock, audio::make_gba_handshake};
    return kMakers;
}

}  // namespace nue::legacy::dol
