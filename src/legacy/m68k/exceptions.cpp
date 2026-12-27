// What takes the processor away from its program: traps, refused instructions, interrupts, address errors.
#include "processor.hpp"

namespace nue::legacy::m68k {

void Processor::set_sr(uint32_t value) {
    value &= kStatusBits;
    if ((value ^ sr_) & kSupervisor) {
        const uint32_t used = a_[7];
        a_[7] = other_stack_;
        other_stack_ = used;
    }
    sr_ = uint16_t(value);
}

void Processor::jump(uint32_t target, uint32_t stacked) {
    clocks_ += 4;
    if (target & 1) throw AddressFault{target, stacked, true, true};
    pc_ = target;
}

// Six bytes on the supervisor's stack, in the order in which the chip writes them, and on through the vector.
void Processor::exception(unsigned vector, int idle_clocks, uint32_t pc, unsigned level) {
    const uint16_t before = sr_;
    entering_ = true;
    program_ = false;
    state_ = State::running;
    uint32_t status = (before | kSupervisor) & ~uint32_t(kTrace);
    if (level) status = (status & ~uint32_t(kInterruptMask)) | level << 8;
    set_sr(status);
    idle(idle_clocks);
    const uint32_t frame = a_[7] -= 6;
    write16(frame + 4, pc);
    write16(frame, before);
    write16(frame + 2, pc >> 16);
    jump(read32(vector * 4), pc);
    idle(2);
    entering_ = false;
}

void Processor::refuse(unsigned vector) {
    trace_ = false;                                                 // it did not run
    if (vector != kPrivilege) complain(told_illegal_, "is no instruction of a 68000");
    exception(vector, 4, start_);
}

bool Processor::privileged() {
    if (sr_ & kSupervisor) return true;
    refuse(kPrivilege);
    return false;
}

// Fourteen bytes: besides the six the instruction, the address, and a word that says what was tried: read (bit 4), entering an exception (bit 3), whose memory and whether the program or data (bits 2 to 0). The upper
// bits of that word are what the chip leaves there, the instruction's. An address error while this is written cannot be helped any more: the processor halts.
void Processor::address_error(const AddressFault& fault) {
    complain(told_address_, fault.read ? "reads 16 bits at an odd address" : "writes 16 bits at an odd address");
    const uint16_t before = sr_;
    const uint32_t tried = (opcode_ & 0xFFE0u) | (fault.read ? 0x10u : 0u) | (entering_ ? 0x08u : 0u) | (before & kSupervisor ? 0x04u : 0u) | (fault.program ? 0x02u : 0x01u);
    trace_ = false;
    entering_ = true;
    program_ = false;
    state_ = State::running;
    set_sr((before | kSupervisor) & ~uint32_t(kTrace));
    idle(8);
    const uint32_t frame = a_[7] - 14;
    aligned(frame, false);
    a_[7] = frame;
    write16(frame + 12, fault.pc);
    write16(frame + 8, before);
    write16(frame + 10, fault.pc >> 16);
    write16(frame + 6, opcode_);
    write16(frame + 4, fault.address);
    write16(frame, tried);
    write16(frame + 2, fault.address >> 16);
    jump(read32(kAddressError * 4), fault.pc);
    idle(2);
    entering_ = false;
}

}  // namespace nue::legacy::m68k
