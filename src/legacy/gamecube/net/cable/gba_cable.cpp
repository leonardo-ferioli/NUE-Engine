// The cable to a Game Boy Advance: a device of the serial interface that hands four commands to whoever is at the other end, and answers for nobody when nobody is.
#include "nue_legacy/gamecube/net/net.hpp"
#include "seen.hpp"

#include <algorithm>

namespace nue::legacy::gamecube {
namespace {
enum Command : uint8_t { kStatus = 0x00, kRead = 0x14, kWrite = 0x15, kReset = 0xFF };
struct Shape { uint32_t command, reply; };                   // bytes each way
constexpr Shape shape(uint8_t command) {
    switch (command) {
    case kStatus: case kReset: return {1, 3};                // 00 04: what it is; then its status
    case kRead: return {1, 5};                               // a word, and the status
    case kWrite: return {5, 1};                              // the status
    default: return {0, 0};
    }
}

class GbaCable final : public dol::SiDevice {
public:
    explicit GbaCable(JoyBus& other_end) : other_end_(other_end) {}

    uint32_t transfer(std::span<const uint8_t> command, std::span<uint8_t> reply) override {
        if (command.empty()) return 0;
        const Shape s = shape(command[0]);
        if (!s.command || command.size() < s.command) {
            if (seen_.first(command[0])) GAMECUBE_NET_LOG(NUE_LOG_WARN, "Game Boy Advance cable: command %02X with %u bytes is none that a Game Boy Advance answers", unsigned(command[0]), unsigned(command.size()));
            return 0;
        }
        uint8_t answer[8] = {};
        const uint32_t n = other_end_.exchange(command.first(s.command), std::span<uint8_t>(answer, s.reply));
        if (!n) return 0;                                    // switched off, or not listening to the cable
        if (n != s.reply && seen_.first(0x100 | command[0])) GAMECUBE_NET_LOG(NUE_LOG_WARN, "Game Boy Advance cable: the other end answered command %02X with %u bytes, not %u", unsigned(command[0]), unsigned(n), unsigned(s.reply));
        const size_t given = std::min<size_t>({n, s.reply, reply.size()});
        std::copy_n(answer, given, reply.begin());
        return uint32_t(given);
    }

    // The hardware's own polling asks with a controller's command (40), and a Game Boy Advance does not know that one.
    bool poll(uint32_t, uint32_t&, uint32_t&) override { return false; }
private:
    JoyBus& other_end_;
    Seen seen_;
};
}  // namespace

std::unique_ptr<dol::SiDevice> make_gba_cable(JoyBus& other_end) { return std::make_unique<GbaCable>(other_end); }

// The console sends 200,000 bits a second and stops for 6.5 us; the Game Boy Advance 250,000, and 14 us.
uint64_t gba_cable_ticks(uint32_t command_bytes, uint32_t reply_bytes, uint64_t rate) {
    const uint64_t nanoseconds = uint64_t(command_bytes) * 8 * 5000 + 6500 + (reply_bytes ? uint64_t(reply_bytes) * 8 * 4000 + 14000 : 0);
    return nanoseconds * rate / 1000000000;
}

}  // namespace nue::legacy::gamecube
