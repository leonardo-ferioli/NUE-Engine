// The puller: gives each method to the object that is bound to its subchannel. The methods below 0x100 are its own.
#include "device/chip.hpp"
#include "device/names.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

bool is_class(uint32_t number) {
    switch (number) {
        case 0x97: case 0x62: case 0x9F: case 0x39: case 0x12: case 0x19: case 0x43: case 0x44: case 0x4A: case 0x72: return true;
        default: return false;
    }
}

}  // namespace

void Fifo::hold(uint32_t interrupt) { held_ |= interrupt; stopped_ = true; }
void Fifo::stall() { stalled_ = stopped_ = true; }

void Fifo::method(uint32_t subchannel, uint32_t method, uint32_t value) {
    subchannel_ = subchannel;
    if (method < 0x100) {
        if (method == 0x000) return bind(subchannel, value, direct_);
        if (method == 0x050) return chip_.pfifo.set(kFifoReference, value);        // the counter that a program reads at USER + 0x48
        return chip_.unknowns.method(0, method);
    }
    const uint32_t klass = objects_[subchannel].klass;
    if (klass == 0x97) return chip_.front_end.method(method, value);
    // The fence of the game's Direct3D: the first colour of the pattern on subchannel 5, whose register it reads back. Taken whatever pattern object lies there.
    if (subchannel == 5 && method == 0x310 && klass != 0x39 && klass != 0x44) return chip_.two_d.latch_fence(value);
    chip_.two_d.method(klass, method, value);
}

void Fifo::bind(uint32_t subchannel, uint32_t handle, bool asked) {
    uint32_t context = 0;
    Object object{handle, 0, 0};
    if (find_handle(handle, context)) {
        object.instance = (context & 0xFFFF) << 4;
        object.klass = chip_.pramin.get(object.instance) & 0xFF;
        const uint32_t engine = context >> 16 & 3;
        chip_.pfifo.set_bits(kFifoEngine, 3u << 4 * subchannel, engine << 4 * subchannel);
        chip_.pfifo.set_bits(kFifoPull1, 3, engine);
        if (engine != 1) {
            chip_.unknowns.once("an object that is not the graphics engine's was bound: its methods are not done");
            object.klass = 0;
        }
        // A graphics object of a channel whose context is not the one in PGRAPH: the game has to bring it in first. It does so in its interrupt routine, and the object is
        // bound when it has acknowledged and lets the FIFO run again.
        const uint32_t channel = chip_.pfifo.get(kFifoPush1) & 0x1F, control = chip_.pgraph.get(kGraphContextControl), user = chip_.pgraph.get(kGraphContextUser);
        if (!asked && engine == 1 && (!(control & 1u << 16) || (user >> 24 & 0x1F) != channel)) {
            bind_waits_ = true;
            waiting_subchannel_ = subchannel;
            waiting_handle_ = handle;
            chip_.pgraph.set(kGraphTrappedAddress, channel << 20 | subchannel << 16);
            chip_.pgraph.set(kGraphTrappedData, handle);
            hold(kContextSwitch);
            return chip_.raise(chip_.pgraph, kContextSwitch);
        }
    } else if (direct_ && is_class(handle)) {
        object.klass = handle;                                      // words without a game around them name the class itself
    } else if (handle) {
        chip_.unknowns.once("an object was bound that is not in the table of handles");
    }
    objects_[subchannel] = object;
    show_object(subchannel);
}

// The registers in which an interrupt routine finds the object it has to do with: the present one and one cached per subchannel.
void Fifo::show_object(uint32_t subchannel) {
    const uint32_t at = objects_[subchannel].instance;
    const uint32_t words[5] = {chip_.pramin.get(at), chip_.pramin.get(at + 4), chip_.pramin.get(at + 8), 0, 0};
    if (direct_ && !at) return;
    for (uint32_t n = 0; n < 5; ++n) {
        const uint32_t word = n == 3 ? at >> 4 : words[n];
        chip_.pgraph.set(kGraphContextSwitch + 4 * n, word);
        chip_.pgraph.set(kGraphContextCache + 0x20 * n + 4 * subchannel, word);
    }
    chip_.pgraph.set_bits(kGraphContextUser, 7u << 13, subchannel << 13);
}

}  // namespace nue::legacy::xbox::gfx
