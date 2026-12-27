// What the modules of the Nintendo 64 agree on. Only declarations: a module that includes this links none of the others.
//
// A cartridge has no imports and the console no kernel: the operating system (libultra) is linked into the game. The project that recompiles a game says where libultra's functions are (its symbols),
// and the recompiler turns calls to them into calls of the host, by name (`[host] functions` of its configuration, library "libultra"). So each module offers functions by name. Guest memory
// is big-endian, byte for byte as on the console.
#pragma once

#include "nue_legacy/mips/abi.hpp"
#include "nue_legacy/mips/bus.hpp"
#include "nue_legacy/mips/device.hpp"

#include <span>
#include <string_view>

namespace nue::legacy::n64 {

using Context = mips::Vr4300Context;
template <class T> using be = mips::be<T>;

inline constexpr uint64_t kClock = 93750000;               // guest time (mips::Clock): cycles of the CPU
inline constexpr uint64_t kCountDivider = 2;               // osGetCount and osGetTime count half of them: 46,875,000 a second
inline constexpr uint32_t kRdram = 0x00000000, kDmem = 0x04000000, kImem = 0x04001000, kSram = 0x08000000, kRom = 0x10000000, kLayerMemory = 0x00800000;
enum class Region : uint8_t { pal = 0, ntsc = 1, mpal = 2 };      // osTvType
inline constexpr uint32_t video_clock(Region r) { return r == Region::pal ? 49656530u : r == Region::ntsc ? 48681812u : 48628316u; }

// Guest memory: physical addresses are offsets in the arena. RDRAM, the signal processor's memories, the cartridge (readable, not writable) and SRAM are memory. The hardware's registers are not: a program
// whose libultra is replaced does not touch them, and the ones that do reach Host::device_read and device_write.
struct Memory {
    static constexpr bool big_endian = true;
    static constexpr bool has_devices = true;
    static constexpr uint32_t code_mask = 0x1FFFFFFFu;
    static constexpr uint32_t fold(uint32_t a) { return a & 0x1FFFFFFFu; }
    static constexpr bool is_device(uint32_t a) { return (a & 0x1FFFFFFFu) - 0x04040000u < 0x00FC0000u; }
};
struct Env { using Context = n64::Context; using Memory = n64::Memory; static constexpr mips::Abi abi = mips::Abi::o32; };

// A function that replaces one of the game's. In a module:
//     static const HostFunction kFunctions[] = { {"osAiSetFrequency", &mips::guest_function<Env, &ai_set_frequency>}, ... };
struct HostFunction { const char* name; mips::Function<Context>* function; };

enum Service : unsigned { kMachine, kOs, kVideo, kAudio, kInput, kSaves, kUserService = 8, kServiceCount = 16 };

// libultra's events (osSetEventMesg).
enum Event : unsigned { kEventSp = 4, kEventSi = 5, kEventAi = 6, kEventVi = 7, kEventPi = 8, kEventDp = 9, kEventPreNmi = 14, kEventCount = 15 };

// What the operating system does for the other modules (implemented by n64/system). One host thread.
class Os {
public:
    virtual ~Os() = default;
    virtual mips::Clock& clock() = 0;
    // The interrupt of this event happened: its message goes to the queue that the game chose, now or `cycles` from now. Without a queue nothing happens.
    virtual void signal(Event event, uint64_t cycles = 0) = 0;
    // osSendMesg without blocking, from the host.
    virtual bool send(uint32_t queue, uint32_t message) = 0;
};

// An RSP task as the game describes it, already read from its memory (OSTask).
struct Task {
    uint32_t type = 0;                                     // 1 graphics, 2 audio, 4 JPEG, ...
    uint32_t flags = 0, boot = 0, boot_size = 0, microcode = 0, microcode_size = 0, microcode_data = 0, microcode_data_size = 0, stack = 0, stack_size = 0, output = 0, output_size = 0, data = 0, data_size = 0, yield = 0, yield_size = 0;
};
inline constexpr uint32_t kTaskGraphics = 1, kTaskAudio = 2;

// Runs the tasks of one type: the graphics module, the audio module, or the game's port for the rest. The system gives it the task when the game starts it and signals SP and DP when it is told.
class TaskRunner {
public:
    virtual ~TaskRunner() = default;
    struct Result { uint64_t sp_cycles = 0, dp_cycles = 0; bool uses_dp = false; };        // how long the console would have taken: when the events come
    virtual Result run(const Task& task) = 0;
};

// The video interface's 14 registers as they stand for the coming field, from osViSetMode, osViSwapBuffer and their relatives (n64/system). Given to the graphics module at every retrace.
struct VideoState {
    uint32_t control = 0, origin = 0, width = 0, interrupt_line = 0, current = 0, burst = 0, v_total = 0, h_total = 0, leap = 0, h_video = 0, v_video = 0, v_burst = 0, x_scale = 0, y_scale = 0;
    bool blank = true;
};
class VideoOutput {
public:
    virtual ~VideoOutput() = default;
    virtual void retrace(const VideoState& state, bool odd_field) = 0;
};

// The cartridge's own memory (SRAM, FlashRAM) and EEPROM, as bytes that survive.
enum class SaveKind : uint8_t { none, eeprom_4k, eeprom_16k, sram, flash };                   // the port knows which one its game has
class SaveStore {
public:
    virtual ~SaveStore() = default;
    virtual std::span<uint8_t> bytes() = 0;                // 512, 2048, 32768 or 131072
    virtual void changed() = 0;                            // written: keep it soon
};

}  // namespace nue::legacy::n64
