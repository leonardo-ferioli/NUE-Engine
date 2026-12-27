// armajitto's ARM946E-S, one instruction at a time. Its pipeline is inside: the first three things it reads are the instruction and the two behind it, and what it reads
// once r15 has moved are the two where it goes on. Everything between is data.
#include "suites/a32/oracle/oracle.hpp"
#include "suites/a32/oracle/registers.hpp"

#include "armajitto/interp/arm946es.hpp"

namespace arm_suite {

struct V5teMemory final : armajitto::ISystem {
    class V5te* owner = nullptr;
    uint32_t read(uint32_t address, uint32_t bytes);
    void write(uint32_t address, uint32_t bytes, uint32_t value);
    uint8_t MemReadByte(uint32_t a) final { return uint8_t(read(a, 1)); }
    uint16_t MemReadHalf(uint32_t a) final { return uint16_t(read(a, 2)); }
    uint32_t MemReadWord(uint32_t a) final { return read(a, 4); }
    void MemWriteByte(uint32_t a, uint8_t v) final { write(a, 1, v); }
    void MemWriteHalf(uint32_t a, uint16_t v) final { write(a, 2, v); }
    void MemWriteWord(uint32_t a, uint32_t v) final { write(a, 4, v); }
};

class V5te final : public Oracle {
public:
    explicit V5te(Memory& memory) : Oracle(memory, true), processor_(bus_) { bus_.owner = this; }
    uint32_t coprocessor_read(uint32_t number) override { return processor_.CP15Read(uint16_t(number)); }
    void coprocessor_write(uint32_t number, uint32_t value) override { processor_.CP15Write(uint16_t(number), value); }

    uint32_t read(uint32_t address, uint32_t bytes) {
        if (fetches_ < 3) return fetches_++ ? 0 : word_;
        return processor_.GetRegisters().r15 == start_ ? data_read(address, bytes) : 0;
    }
    using Oracle::data_write;

private:
    void execute(State& s, uint32_t word) override {
        ::interp::arm::Registers& regs = processor_.GetRegisters();
        load(regs, s);
        processor_.SetMode(regs.cpsr.mode);                 // which saved status register is meant
        word_ = word;
        fetches_ = 0;
        processor_.FillPipeline();
        start_ = regs.r15;
        processor_.Run();
        regs.r15 -= regs.cpsr.t ? 4 : 8;                    // one instruction further, or where a jump went
        save(regs, s);
    }

    uint32_t word_ = 0, fetches_ = 0, start_ = 0;
    V5teMemory bus_;
    ::interp::arm946es::ARM946ES<V5teMemory> processor_;
};

uint32_t V5teMemory::read(uint32_t address, uint32_t bytes) { return owner->read(address, bytes); }
void V5teMemory::write(uint32_t address, uint32_t bytes, uint32_t value) { owner->data_write(address, bytes, value); }

std::unique_ptr<Oracle> interpreter_v5te(Memory& memory) { return std::make_unique<V5te>(memory); }

}  // namespace arm_suite
