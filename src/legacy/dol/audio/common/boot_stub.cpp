// The stub that the console's operating system runs once at its start (__OSInitAudioSystem): it goes over the DSP's memories, sends one mail, "TCH" with a T before it, and
// halts. The system waits for exactly that mail. The program is known by the two instructions that send it.
#include "common/programs.hpp"
#include "nue_legacy/ppc/big_endian.hpp"

#include <utility>

namespace nue::legacy::dol::audio {
namespace {
constexpr uint32_t kReady = 0x00544348;

class BootStub final : public DspProgram {
public:
    explicit BootStub(DspPort port) : port_(std::move(port)) {}
    void start() override { port_.mail(kReady); }                   // without an interrupt: the system looks at the mailbox
    void mail(uint32_t) override {}
private:
    DspPort port_;
};
}  // namespace

std::unique_ptr<DspProgram> make_boot_stub(std::span<const uint8_t> code, DspPort port) {
    constexpr uint32_t kStoreHigh = 0x16FC0000 | kReady >> 16, kStoreLow = 0x16FD0000 | (kReady & 0xFFFF);      // a word into the upper, then the lower half of the mailbox
    for (size_t at = 0; at + 8 <= code.size(); at += 2)
        if (ppc::from_be<uint32_t>(&code[at]) == kStoreHigh && ppc::from_be<uint32_t>(&code[at + 4]) == kStoreLow) return std::make_unique<BootStub>(std::move(port));
    return nullptr;
}

}  // namespace nue::legacy::dol::audio
