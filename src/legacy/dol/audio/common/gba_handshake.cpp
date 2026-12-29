// The program with which a game answers the boot ROM of a Game Boy Advance, before it sends it a program over the cable: the ROM says a random number, and wants to hear a
// word that only a licensed game can work out. It gets 0xABBA0000 and the address of five words: the number as it came over the cable, the logo's colour (0 to 6) and the
// speed at which it changes (-4 to 4), the length of the program, and where the two words of the answer go: the key for the program that follows, and the word for the ROM.
//
// Without a cable the game never gets here: the serial interface tells it that nobody is there.
#include "common/note.hpp"
#include "common/programs.hpp"
#include "common/third_party/fix94/joyboot_key.hpp"
#include "nue_legacy/ppc/big_endian.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::dol::audio {
namespace {
// As the boot ROM has them (GBATEK, "palette_data" of the multiplayer boot, without its first and last bit): colour, direction, speed; or 7 and a colour that stays.
uint32_t logo(uint32_t colour, int32_t speed) {
    colour = std::min(colour, 6u);
    speed = std::clamp(speed, -4, 4);
    if (!speed) return 7 << 3 | colour;
    return colour << 3 | (speed < 0 ? 4u : 0u) | uint32_t(speed < 0 ? -speed : speed) - 1;
}

class GbaHandshake final : public DspProgram {
public:
    explicit GbaHandshake(DspPort port) : port_(std::move(port)) {}
    void start() override { port_.mail(kTaskReady); port_.interrupt(); }
    void mail(uint32_t value) override {
        switch (state_) {
            case State::Waits:
                if (value >> 16 == 0xABBA) state_ = State::Address;
                break;
            case State::Address:
                answer(value);
                state_ = State::Done;
                port_.mail(kTaskDone);
                port_.interrupt();
                break;
            case State::Done: break;
        }
    }
private:
    void answer(uint32_t address) {
        Memory& memory = port_.machine.memory;
        const uint8_t* words = memory.at(address, 20);
        uint8_t* to = words ? memory.at(ppc::from_be<uint32_t>(words + 16), 8) : nullptr;
        if (!to) { DOL_AUDIO_LOG(NUE_LOG_WARN, "a Game Boy Advance is to be answered with something that is not in memory (%08X)", unsigned(address)); return; }
        const uint32_t said = uint32_t(words[0]) | uint32_t(words[1]) << 8 | uint32_t(words[2]) << 16 | uint32_t(words[3]) << 24;      // the cable's order: lowest first
        const uint32_t colours = logo(ppc::from_be<uint32_t>(words + 4), int8_t(words[11]));
        const uint32_t bytes = (ppc::from_be<uint32_t>(words + 12) + 7) & ~7u;                                                        // sent in pairs of words
        ppc::to_be<uint32_t>(to, said ^ 0x6F646573);
        ppc::to_be<uint32_t>(to + 4, joyboot_key(bytes, colours));
    }
    enum class State { Waits, Address, Done };
    DspPort port_;
    State state_ = State::Waits;
};
}  // namespace

std::unique_ptr<DspProgram> make_gba_handshake(std::span<const uint8_t> code, DspPort port) {
    if (program_hash(code) != 0xDD7E72D5) return nullptr;
    return std::make_unique<GbaHandshake>(std::move(port));
}

}  // namespace nue::legacy::dol::audio
