// What armajitto's arm7tdmi.hpp includes of the emulator that it was written for (advanDS, which is not public): as much of it as the names in that file need. Written from
// how they are used there. Breakpoints and hooks do nothing.
#pragma once
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

// How the emulator makes its handlers fast costs more to compile than all that runs here.
#define ALWAYS_INLINE inline
#define flatten unused

namespace interp::arm { union PSR; }

namespace advanDS::core { using cycles_t = uint64_t; }
namespace advanDS::cpu { enum class Model { ARM7TDMI }; }
namespace advanDS::cpu::interp {
namespace arm = ::interp::arm;
using ::interp::arm::PSR;
}  // namespace advanDS::cpu::interp

namespace advanDS::cpu::hooks {
enum class CPU { ARM7 };
enum class InstrType { ARM, Thumb };
using ExecHookFn = void (*)(void* context, uint32_t address, uint32_t instruction, CPU, InstrType);
struct ExecHook {
    void* context = nullptr;
    ExecHookFn fn = nullptr;
    explicit operator bool() const { return fn != nullptr; }
};
struct ExecHookRegistry {
    void SetHook(void*, uint32_t, ExecHookFn) {}
    void SetHookRange(void*, uint32_t, uint32_t, ExecHookFn) {}
    void Clear() {}
    ExecHook operator[](uint32_t) const { return {}; }
};
}  // namespace advanDS::cpu::hooks

namespace advanDS::util {
template <class Address, size_t kAddressBits, size_t kPageBits> struct DynamicBitmap { bool Test(Address) const { return false; } };
template <unsigned kBits, class T = int32_t, class U> constexpr T SignExtend(U value) {
    constexpr unsigned kUnused = sizeof(T) * 8 - kBits;
    return T(T(std::make_unsigned_t<T>(value) << kUnused) >> kUnused);
}
namespace detail {
template <class F, size_t... kNumbers> constexpr void each(F&& f, std::index_sequence<kNumbers...>) { (f(std::integral_constant<size_t, kNumbers>{}), ...); }
}  // namespace detail
template <size_t kCount, class F> constexpr void constexpr_for(F&& f) { detail::each(std::forward<F>(f), std::make_index_sequence<kCount>()); }
}  // namespace advanDS::util

namespace advanDS::debug {
enum class CPU { ARM7 };
struct InstructionBreakpointInfo {
    static InstructionBreakpointInfo ARM(CPU, uint32_t, uint32_t) { return {}; }
    static InstructionBreakpointInfo Thumb(CPU, uint32_t, uint32_t) { return {}; }
    bool operator!=(const InstructionBreakpointInfo&) const { return false; }
};
struct MemoryBreakpointInfo {
    enum class Size { Byte, Half, Word };
    static MemoryBreakpointInfo Read(CPU, uint32_t, Size, uint32_t) { return {}; }
    static MemoryBreakpointInfo Write(CPU, uint32_t, Size, uint32_t) { return {}; }
};
struct ARMCommon {
    using Map = util::DynamicBitmap<uint32_t, 32, 16>;
    Map& GetInstructionBreakpointMap() { return map; }
    Map& GetMemoryReadBreakpointMap() { return map; }
    Map& GetMemoryWriteBreakpointMap() { return map; }
    Map map;
};
struct DebugContext {
    ARMCommon& GetARM7Common() { return common; }
    void InvokeInstructionBreakpointCallback(const InstructionBreakpointInfo&) {}
    void InvokeMemoryBreakpointCallback(const MemoryBreakpointInfo&) {}
    ARMCommon common;
};
}  // namespace advanDS::debug

namespace advanDS::snapshot { struct CP15 {}; }

namespace advanDS::sys {
enum class AccessBus { Code, Data };
enum class AccessType { NonSequential, Sequential };
enum class AccessSize { Byte, Half, Word };
struct MemoryInterface {};
}  // namespace advanDS::sys
