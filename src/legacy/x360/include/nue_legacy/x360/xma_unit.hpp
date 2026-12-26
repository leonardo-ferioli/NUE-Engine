// nue::legacy::x360::XmaUnit - the console's XMA hardware as a recompiled game sees it: contexts of 64 bytes in guest memory plus the registers at 0x7FEA0000.
//
// The game fills a context (two input buffers of XMA packets, a ring for the PCM, loop points), then "kicks" it. The unit decodes into the ring until it is full
// or the input ends, and reports its progress in the same context. Before it changes a context the game "locks" it. This class does the unit's part:
// everything it needs to know about guest memory is one host pointer. Library: nue::legacy_x360_xma. Guide: docs/LEGACY_X360.md, "XMA unit".
//
//   XmaUnit::Desc d;
//   d.physical = base + 0xA0000000;                         // host address of physical address 0
//   auto unit = XmaUnit::create(d);
//   unit->set_context_array(array & 0x1FFFFFFF);            // where XMACreateContext takes its contexts from
//   std::thread worker([&] { while (running) if (!unit->work()) unit->wait(5); });
//   // in the hook for stores to hardware registers (PPC_MM_STORE_U32), after or instead of the plain store:
//   unit->write_register(address, value);
//
// Threads: ONE thread calls work() and wait(). Everything else may be called from any thread at any time. lock() and clear() return only when the unit is not
// touching those contexts (at worst the time of one frame, some tens of microseconds), and it does not touch them again until the next kick(). work() never
// blocks and takes no lock a game thread could hold. It allocates (about 10 KB) only when more contexts play at the same time than ever before.
//
// Wake-ups: a kick wakes the thread when its context is new or has less left than half a ring or than the game takes in three kicks. Otherwise it
// only leaves a mark, and the next wake-up does the work of all marked contexts in one go.
#pragma once

#include <cstdint>
#include <memory>

namespace nue::legacy::x360 {

// Physical addresses are what the console's devices see: guest address & 0x1FFFFFFF.
class XmaUnit {
public:
    static constexpr uint32_t kContextBytes = 64, kGroups = 10, kContextsPerGroup = 32, kMaxContexts = kGroups * kContextsPerGroup;

    // Registers (guest addresses). The three groups are 10 words each, one bit per context.
    static constexpr uint32_t kRegisterBase = 0x7FEA0000, kRegisterBytes = 0x10000;
    static constexpr uint32_t kRegContextArray = 0x7FEA1800, kRegCurrentContext = 0x7FEA1818;
    static constexpr uint32_t kRegKick = 0x7FEA1940, kRegLock = 0x7FEA1A40, kRegClear = 0x7FEA1A80;

    struct Desc {
        uint8_t* physical = nullptr;                // host address of physical address 0; [physical, physical + physical_bytes) must be readable where the game
        uint64_t physical_bytes = 0x20000000;       //   puts contexts and input, writable where it puts contexts and output
        uint32_t context_array = 0;                 // physical address of context 0; 0 = given later
        uint32_t context_count = kMaxContexts;
    };
    struct Stats {
        uint64_t frames;                            // decoded, 512 samples each
        uint64_t corrupt_frames;                    // of those, replaced by silence
        uint64_t loops;                             // jumps back to a loop start
        uint64_t bad_contexts;                      // buffers dropped because their address or size made no sense
        uint64_t wakes;                             // times a kick or wake() found the thread asleep and woke it
        uint64_t voices;                            // contexts' worth of decoder memory allocated: the most that played at the same time
    };

    static std::unique_ptr<XmaUnit> create(const Desc& desc);          // nullptr: bad description or no memory
    ~XmaUnit();
    XmaUnit(const XmaUnit&) = delete;
    XmaUnit& operator=(const XmaUnit&) = delete;

    // The physical address as a plain number (the register holds it little-endian). 0 means "no array yet": kicks do nothing until there is an address, so the array must not be at physical address 0.
    void set_context_array(uint32_t physical_address);

    // `bits`: bit n = context 32 * group + n.
    void kick(uint32_t group, uint32_t bits);       // let the unit work on these contexts
    void lock(uint32_t group, uint32_t bits);       // take them away from it; the context in memory is up to date on return
    void clear(uint32_t group, uint32_t bits);      // lock, then empty: input and output invalid, offsets at the start, decoder reset

    // The registers as the recompiled code accesses them. `value` is what PPC_MM_STORE_U32 receives (before its byte swap); read_register returns what
    // PPC_MM_LOAD_U32 should return. All of them are little-endian for the console (stwbrx, lwbrx); this is handled here.
    bool write_register(uint32_t address, uint32_t value);             // false: not a register of the unit that does something
    uint32_t read_register(uint32_t address) const;                    // 0 for everything but the context array: the unit is never busy with a locked context

    // Decode for every kicked context until its ring is full or its input ends, a few frames at a time. true: something was decoded or delivered, call again.
    bool work();
    // Sleep until a kick that came after the last work() began, wake(), or the timeout. true: woken.
    bool wait(uint32_t milliseconds);
    void wake();

    Stats stats() const;

private:
    struct Impl;
    explicit XmaUnit(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::x360
