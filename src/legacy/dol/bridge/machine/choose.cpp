// Which exception is served next. The processor interface has one line for each group of devices; the SDK's dispatcher asks the devices for the rest and gives every
// reason a number of its own, 0 to 27, under which the program registers its handlers. This is what __OSDispatchInterrupt does, up to the call.
#include "guest_impl.hpp"
#include "machine/numbers.hpp"

#include <bit>
#include <cstddef>

namespace nue::legacy::dol::bridge {
namespace {

enum Number : uint32_t {
    // 0 to 3: the ranges that the memory interface watches; 4: an address outside memory. 9 to 16: EXI, TC and EXT of each channel, and the third has no EXT
    kDspAudio = 5, kDspAram = 6, kDspMail = 7, kStreaming = 8, kExi = 9, kExiLast = 16, kCommand = 17, kToken = 18, kFinish = 19, kSerial = 20, kDisc = 21,
    kResetSwitch = 22, kError = 23, kVideo = 24, kDebug = 25, kHighSpeed = 26, kHollywood = 27,
};
constexpr uint32_t bit(uint32_t number) { return 0x80000000u >> number; }
constexpr uint32_t bits(uint32_t first, uint32_t last) { return (0xFFFFFFFFu >> first) & ~uint32_t(0x7FFFFFFFull >> last); }

// The order in which waiting numbers are served; inside a group the lowest number is first. Both consoles have the same order, and the GameCube has no Hollywood.
constexpr uint32_t kOrder[] = {
    bit(kError), bit(kDebug), bits(0, 4), bit(kResetSwitch), bit(kVideo), bit(kHollywood), bit(kToken) | bit(kFinish), bit(kHighSpeed),
    bits(kDspAram, kExiLast) | bit(kSerial) | bit(kDisc), bit(kDspAudio), bit(kCommand),
};

struct Reason { uint32_t status; Number number; };              // a bit of a device's register

template <size_t N> uint32_t reasons(uint32_t status, const Reason (&list)[N], uint32_t further = 0) {
    uint32_t set = 0;
    for (const Reason& r : list) if (status & r.status) set |= bit(r.number + further);
    return set;
}
constexpr Reason kFromMemory[] = {{0x01, Number(0)}, {0x02, Number(1)}, {0x04, Number(2)}, {0x08, Number(3)}, {0x10, Number(4)}};
constexpr Reason kFromDsp[] = {{0x08, kDspAudio}, {0x20, kDspAram}, {0x80, kDspMail}};
constexpr Reason kFromStreaming[] = {{0x08, kStreaming}};
constexpr Reason kFromExi[] = {{0x002, kExi}, {0x008, Number(kExi + 1)}, {0x800, Number(kExi + 2)}};
constexpr uint32_t line(Interrupt which) { return 1u << uint32_t(which); }
constexpr Reason kFromLines[] = {
    {line(Interrupt::Error), kError}, {line(Interrupt::Reset), kResetSwitch}, {line(Interrupt::Disc), kDisc}, {line(Interrupt::Serial), kSerial}, {line(Interrupt::Video), kVideo},
    {line(Interrupt::Token), kToken}, {line(Interrupt::Finish), kFinish}, {line(Interrupt::Command), kCommand}, {line(Interrupt::Debug), kDebug},
    {line(Interrupt::HighSpeed), kHighSpeed}, {line(Interrupt::Hollywood), kHollywood},
};

}  // namespace

uint32_t GuestImpl::raised(uint32_t cause) {
    // The registers of EXI and of the streaming are at 0x0D006000 on the Wii; at 0x0C006000 it shows them a second time.
    const uint32_t outside = desc_.wii ? 0x0D006000 : 0x0C006000;
    uint32_t set = reasons(cause, kFromLines);
    if (cause & line(Interrupt::Memory)) set |= reasons(bus_.read(0x0C00401E, 2), kFromMemory);
    if (cause & line(Interrupt::Dsp)) set |= reasons(bus_.read(0x0C00500A, 2), kFromDsp);
    if (cause & line(Interrupt::Streaming)) set |= reasons(bus_.read(outside + 0xC00, 4), kFromStreaming);
    if (cause & line(Interrupt::Expansion)) {
        set |= reasons(bus_.read(outside + 0x800, 4), kFromExi);
        set |= reasons(bus_.read(outside + 0x814, 4), kFromExi, 3);
        set |= reasons(bus_.read(outside + 0x828, 4) & ~0x800u, kFromExi, 6);       // nothing can be plugged into the third channel
    }
    return set;
}

bool GuestImpl::choose(Exception& next) {
    if (lines_.pending()) {
        uint32_t waiting = raised(lines_.cause()) & ~(word(kUserMask) | word(kSystemMask));
        for (const uint32_t group : kOrder) {
            while (const uint32_t set = waiting & group) {
                const uint32_t number = uint32_t(std::countl_zero(set)), handler = word(kInterruptHandlers + 4 * number);
                if (handler) { next = {handler, number, true}; return true; }
                if (numbers_.first(number)) DOL_BRIDGE_LOG(NUE_LOG_WARN, "interrupt %u waits, and the program has no handler for it", number);
                waiting &= ~bit(number);
            }
        }
    }
    if (decrementer_passed_) {
        const uint32_t handler = word(kExceptionHandlers + 4 * kDecrementerException);
        if (handler) { next = {handler, kDecrementerException, false}; return true; }
        if (numbers_.first(0x100)) DOL_BRIDGE_LOG(NUE_LOG_WARN, "the decrementer passed zero, and the program has no handler for it");
    }
    return false;
}

}  // namespace nue::legacy::dol::bridge
