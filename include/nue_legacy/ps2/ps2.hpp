// What the modules of the PlayStation 2 agree on. Only declarations: a module that includes this links none of the others.
//
// The console is two computers. The Emotion Engine (EE) runs the game's ELF, and drives the graphics; the I/O processor (IOP) runs driver modules that the game brings, and has the disc, the pads and
// the sound. They talk through SIF. A program reaches the system in three ways: `syscall`, device registers, and calls to services on the IOP by number (RPC). Sony's libraries are
// inside the ELF and are recompiled with it.
#pragma once

#include "nue_legacy/mips/abi.hpp"
#include "nue_legacy/mips/bus.hpp"
#include "nue_legacy/mips/device.hpp"

#include <span>

namespace nue::legacy::ps2 {

using EeContext = mips::R5900Context;
using IopContext = mips::R3000Context;

inline constexpr uint64_t kEeClock = 294912000, kBusClock = 147456000, kIopClock = 36864000;       // cycles a second. EE time is the machine's time: 8 EE cycles are one of the IOP
inline constexpr uint32_t kEeRamBytes = 32u << 20, kIopRamBytes = 2u << 20, kScratchpad = 0x70000000, kScratchpadBytes = 0x4000;

// The EE's memory. Main memory is seen at 0x00000000, 0x20000000, 0x30000000, 0x80000000 and 0xA0000000; the scratchpad only at 0x70000000. Registers: 0x10000000 to 0x1000FFFF and 0x12000000 to 0x12001FFF.
struct EeMemory {
    static constexpr bool big_endian = false;
    static constexpr bool has_devices = true;
    static constexpr uint32_t code_mask = 0x01FFFFFFu;
    static constexpr uint32_t fold(uint32_t a) {
        constexpr uint32_t masks[16] = {0x1FFFFFFF, 0x1FFFFFFF, 0x01FFFFFF, 0x01FFFFFF, 0x1FFFFFFF, 0x1FFFFFFF, 0x1FFFFFFF, 0x70003FFF, 0x1FFFFFFF, 0x1FFFFFFF, 0x1FFFFFFF, 0x1FFFFFFF, 0x1FFFFFFF, 0x1FFFFFFF, 0x1FFFFFFF, 0x1FFFFFFF};
        return a & masks[a >> 28];
    }
    static constexpr bool is_device(uint32_t a) { return (a & 0x5FFFFFFFu) - 0x10000000u < 0x10000u || (a & 0x5FFFFFFFu) - 0x12000000u < 0x2000u; }
};
// The IOP's memory: 2 MiB, its registers at 0x1F8xxxxx, 0x1F9xxxxx, 0x1D0xxxxx and the expansion bay at 0x10000000.
struct IopMemory {
    static constexpr bool big_endian = false;
    static constexpr bool has_devices = true;
    static constexpr uint32_t code_mask = 0x001FFFFFu;
    static constexpr uint32_t fold(uint32_t a) { return a & 0x001FFFFFu; }
    static constexpr bool is_device(uint32_t a) { return (a & 0x1FFFFFFFu) >= 0x10000000u; }
};
struct EeEnv { using Context = EeContext; using Memory = EeMemory; static constexpr mips::Abi abi = mips::Abi::eabi64; };
struct IopEnv { using Context = IopContext; using Memory = IopMemory; static constexpr mips::Abi abi = mips::Abi::o32; };

// Interrupt lines of the EE: bits of I_STAT (0x1000F000).
enum Intc : unsigned { kIntcGs = 0, kIntcSbus = 1, kIntcVBlankStart = 2, kIntcVBlankEnd = 3, kIntcVif0 = 4, kIntcVif1 = 5, kIntcVu0 = 6, kIntcVu1 = 7, kIntcIpu = 8, kIntcTimer0 = 9, kIntcSfifo = 13, kIntcVu0Watchdog = 14 };
// DMA channels of the EE, and their interrupt causes (bits of D_STAT).
enum Dma : unsigned { kDmaVif0 = 0, kDmaVif1 = 1, kDmaGif = 2, kDmaFromIpu = 3, kDmaToIpu = 4, kDmaSif0 = 5, kDmaSif1 = 6, kDmaSif2 = 7, kDmaFromScratchpad = 8, kDmaToScratchpad = 9, kDmaChannels = 10 };
// Interrupt lines of the IOP.
enum IopIrq : unsigned { kIopIrqVBlank = 0, kIopIrqSbus = 1, kIopIrqCdvd = 2, kIopIrqDma = 3, kIopIrqTimer0 = 4, kIopIrqSpu2 = 9, kIopIrqVBlankEnd = 11, kIopIrqDev9 = 13, kIopIrqSio2 = 17, kIopIrqUsb = 22, kIopIrqIlink = 24 };

using Quad = mips::Reg128;            // 16 bytes: what the EE's DMA moves

// The device at the other end of an EE DMA channel. The controller (ps2/system) walks the chain in guest memory and hands over runs of quadwords; the graphics module takes channels 0 to 2.
class EeDmaPort {
public:
    virtual ~EeDmaPort() = default;
    // Memory -> device. Returns how many quadwords were taken: fewer when the device is busy (a VIF that waits); the controller offers the rest again when the device calls
    // DmaController::resume (ps2/system/parts.hpp).
    // `tag`: the upper half of the chain tag that brought this run, when the channel sends tags along (TTE), or null.
    virtual uint32_t dma_write(std::span<const Quad> quads, const uint64_t* tag) = 0;
    virtual uint32_t dma_read(std::span<Quad> quads) { (void)quads; return 0; }          // device -> memory
};

// The device at the other end of an IOP DMA channel: 4 and 7 are the two cores of the sound chip, 11 and 12 the way to and from SIO2 (pads, cards). The IOP's kernel (`dmacman` in ps2/iop) starts the transfers of
// the game's modules; the sound library may use its own port directly.
class IopDmaPort {
public:
    virtual ~IopDmaPort() = default;
    // How many words were taken or given: fewer when the device has no room or no data now. The rest is offered again a little later in guest time.
    virtual uint32_t dma_write(std::span<const uint32_t> words) = 0;                       // IOP memory -> device
    virtual uint32_t dma_read(std::span<uint32_t> words) = 0;                              // device -> IOP memory
};

// A service on the IOP that the layer answers itself, with no IOP code: the game's sceSifBindRpc and sceSifCallRpc end here. Registered by its 32-bit id (ps2/system owns the wire).
struct RpcCall {
    uint32_t function = 0;
    std::span<const uint8_t> send;                        // what the game sent
    std::span<uint8_t> receive;                           // where the answer goes: EE memory
    uint8_t* ee = nullptr;                                // base of the EE's memory, for services that write elsewhere in it (EeMemory::fold)
};
class RpcServer {
public:
    virtual ~RpcServer() = default;
    enum class Answer : uint8_t { done, later };          // later: the game goes on waiting until RpcServices::finish is called with the call's ticket
    virtual Answer call(const RpcCall& call, uint64_t ticket) = 0;
};
class RpcServices {
public:
    virtual ~RpcServices() = default;
    virtual void add_server(uint32_t id, RpcServer& server, const char* name) = 0;
    virtual void finish(uint64_t ticket) = 0;
    // Calls a server that the game registered on the EE (sceSifRegisterRpc), as memory cards and sound drivers do.
    virtual void call_ee(uint32_t id, uint32_t function, std::span<const uint8_t> send) = 0;
};

// A library of the IOP that the layer provides to the game's own modules: what an import of (name, ordinal) finds. The IOP's kernel (ps2/iop) keeps the table; audio and network add theirs.
struct IopFunction { uint32_t ordinal; const char* name; mips::Function<IopContext>* function; };
struct IopLibrary { const char* name; const IopFunction* functions; uint32_t count; };
class IopLibraries {
public:
    virtual ~IopLibraries() = default;
    virtual void add_library(const IopLibrary& library) = 0;
};

// What host functions of a library may ask of the IOP's kernel while a guest thread is inside them.
class IopKernelInterface {
public:
    virtual ~IopKernelInterface() = default;
    virtual void call_later(uint32_t function, uint32_t a0, uint32_t a1, uint32_t a2) = 0;      // an interrupt handler of the guest, run as one
    virtual bool in_interrupt() const = 0;
    virtual void sleep_until(uint64_t ee_time) = 0;                                             // the calling guest thread waits
};

// Objects that host functions find through ctx.services.
enum EeService : unsigned { kEeMachine, kEeKernel, kEeSif, kEeUserService = 8, kEeServiceCount = 16 };
enum IopService : unsigned { kIopMachine, kIopKernel, kIopSound, kIopNet, kIopUsb, kIopUserService = 8, kIopServiceCount = 16 };

// Where the picture is taken from, given to the graphics module at every vertical blank by the kernel's side.
struct FieldInfo { bool interlaced = false, odd = false, pal = false; };

}  // namespace nue::legacy::ps2
