// The program that the card library sends when it mounts a memory card. A card keeps its contents locked until it is given an address worked out from what it said first; the
// working out is a cipher in the DSP's ROM, for which the program is only the way in: it gets 0xFF000000 and the address of four words (where the input lies, how many bytes,
// a place in ARAM for the ROM's use, where the answer goes) and writes the answer, one word.
//
// The cipher is firmware, so there is no answer to give: the word becomes 0. The library makes an address of it, reads there twice and asks the card whether it is open.
// NUE's cards (dol/system) always are.
#include "common/note.hpp"
#include "common/programs.hpp"
#include "nue_legacy/ppc/big_endian.hpp"

#include <utility>

namespace nue::legacy::dol::audio {
namespace {
class CardUnlock final : public DspProgram {
public:
    explicit CardUnlock(DspPort port) : port_(std::move(port)) {}
    void start() override { port_.mail(kTaskReady); port_.interrupt(); }
    void mail(uint32_t value) override {
        switch (state_) {
            case State::Waits:
                if (value >> 16 == 0xFF00) state_ = State::Address;                    // the program looks at the upper half only, and reads on until it comes
                break;
            case State::Address:
                answer(value);
                state_ = State::Done;
                port_.mail(kTaskDone);
                port_.interrupt();
                break;
            case State::Done: break;                                                   // it listens to 0xCDD1xxxx only, which the device takes
        }
    }
private:
    void answer(uint32_t address) {
        uint8_t* words = port_.machine.memory.at(address, 16);
        uint8_t* key = words ? port_.machine.memory.at(ppc::from_be<uint32_t>(words + 12), 4) : nullptr;
        if (key) ppc::to_be<uint32_t>(key, 0);
        else DOL_AUDIO_LOG(NUE_LOG_WARN, "a memory card is to be unlocked with something that is not in memory (%08X)", unsigned(address));
    }
    enum class State { Waits, Address, Done };
    DspPort port_;
    State state_ = State::Waits;
};
}  // namespace

std::unique_ptr<DspProgram> make_card_unlock(std::span<const uint8_t> code, DspPort port) {
    const uint32_t hash = program_hash(code);
    if (hash != 0x65D6CC6F && hash != 0x65DA0C63) return nullptr;                      // for the GameCube; as libogc has it for the Wii, whose addresses are longer
    return std::make_unique<CardUnlock>(std::move(port));
}

}  // namespace nue::legacy::dol::audio
