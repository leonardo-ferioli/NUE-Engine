// armajitto's ARM7TDMI, without its pipeline: one instruction is handed to it, and what it reads and writes is data.
#include "suites/a32/oracle/oracle.hpp"
#include "suites/a32/oracle/registers.hpp"

#include "armajitto/interp/arm7tdmi.hpp"

namespace arm_suite {

struct V4tMemory final : advanDS::sys::MemoryInterface {
    using cycles_t = advanDS::core::cycles_t;
    class V4t* owner = nullptr;
    uint32_t instruction = 0;
    uint32_t read(uint32_t address, uint32_t bytes);
    void write(uint32_t address, uint32_t bytes, uint32_t value);
    uint8_t ReadByte(uint32_t a) { return uint8_t(read(a, 1)); }
    uint16_t ReadHalf(uint32_t a) { return uint16_t(read(a, 2)); }
    uint32_t ReadWord(uint32_t a) { return read(a, 4); }
    uint8_t PeekByte(uint32_t a) { return ReadByte(a); }
    uint16_t PeekHalf(uint32_t a) { return ReadHalf(a); }
    uint32_t PeekWord(uint32_t a) { return ReadWord(a); }
    void WriteByte(uint32_t a, uint8_t v) { write(a, 1, v); }
    void WriteHalf(uint32_t a, uint16_t v) { write(a, 2, v); }
    void WriteWord(uint32_t a, uint32_t v) { write(a, 4, v); }
    void PokeByte(uint32_t a, uint8_t v) { WriteByte(a, v); }
    void PokeHalf(uint32_t a, uint16_t v) { WriteHalf(a, v); }
    void PokeWord(uint32_t a, uint32_t v) { WriteWord(a, v); }
    uint32_t TranslateAddress(uint32_t a) { return a; }
    cycles_t AccessCycles(uint32_t, advanDS::sys::AccessBus, advanDS::sys::AccessType, advanDS::sys::AccessSize) { return 0; }
};

}  // namespace arm_suite

namespace advanDS::cpu::interp::arm7tdmi {

// In place of armajitto's own executor, which fetches: that would not be told apart from the data that the instruction reads. Its name is what the processor's class
// lets in to its tables.
template <> class UncachedExecutor<::arm_suite::V4tMemory> final : public Executor {
public:
    using Processor = ARM7TDMI<::arm_suite::V4tMemory, UncachedExecutor<::arm_suite::V4tMemory>>;
    explicit UncachedExecutor(Processor& processor) : processor_(processor) {}
    core::cycles_t Run(bool, bool, bool) final;
    void Reset() final {}
    void FillPipeline() final {}
    void ReloadPipelineARM() final {}
    void ReloadPipelineTHUMB() final {}
    void Stall() final {}
    void HitBreakpoint() final {}
    void ChangeExecState(::interp::arm::ExecState) final {}
    void ClearCache() final {}
    void InvalidateCache() final {}
    void InvalidateCacheAddress(uint32_t) final {}
    void InvalidateCacheRange(uint32_t, uint32_t) final {}
    uint32_t GetPipelineFetchSlotOpcode() final { return 0; }
    uint32_t GetPipelineDecodeSlotOpcode() final { return 0; }
private:
    Processor& processor_;
};

core::cycles_t UncachedExecutor<::arm_suite::V4tMemory>::Run(bool, bool, bool) {
    const uint32_t w = processor_.m_mem.instruction;
    if (processor_.m_regs.cpsr.t) return processor_.s_thumbTable[w >> 6](processor_, uint16_t(w));
    return processor_.s_armTable[(w >> 16 & 0xFF0) | (w >> 4 & 15)](processor_, w);
}

}  // namespace advanDS::cpu::interp::arm7tdmi

namespace arm_suite {

class V4t final : public Oracle {
public:
    explicit V4t(Memory& memory) : Oracle(memory, false), bus_(link(this)), processor_(bus_, debug_) {}
    using Oracle::data_read;
    using Oracle::data_write;
private:
    using Processor = advanDS::cpu::interp::arm7tdmi::ARM7TDMI<V4tMemory, advanDS::cpu::interp::arm7tdmi::UncachedExecutor<V4tMemory>>;
    static V4tMemory link(V4t* owner) { V4tMemory m; m.owner = owner; return m; }
    void execute(State& s, uint32_t word) override {
        ::interp::arm::Registers& regs = processor_.GetRegisters();
        load(regs, s);
        processor_.SetMode(regs.cpsr.mode);                 // which saved status register is meant
        regs.r15 += thumb(s) ? 4 : 8;
        bus_.instruction = word;
        processor_.Run<false, false, false>();
        regs.r15 -= regs.cpsr.t ? 4 : 8;                    // one instruction further, or where a jump went
        save(regs, s);
    }
    V4tMemory bus_;
    advanDS::debug::DebugContext debug_;
    Processor processor_;
};

uint32_t V4tMemory::read(uint32_t address, uint32_t bytes) { return owner->data_read(address, bytes); }
void V4tMemory::write(uint32_t address, uint32_t bytes, uint32_t value) { owner->data_write(address, bytes, value); }

std::unique_ptr<Oracle> interpreter_v4t(Memory& memory) { return std::make_unique<V4t>(memory); }

}  // namespace arm_suite
