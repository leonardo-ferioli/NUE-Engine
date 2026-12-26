// How the parts of the PSP's system use each other: threads (system/threads), memory, files and modules (system/io, system/modules), dialogs and saves (system/utility). Other modules only see psp::Kernel and psp::Files.
#pragma once

#include "nue_legacy/psp/bridge/machine.hpp"

namespace nue::legacy::psp {

// The kernel in full (implemented by system/threads).
class Threads : public Kernel {
public:
    // sceKernelCreateThread and sceKernelStartThread for the host: the module loader starts a program with them. Ids are the program's (SceUID). Negative: an error.
    virtual int32_t create_thread(const char* name, uint32_t entry, int32_t priority, uint32_t stack_bytes, uint32_t attributes, uint32_t gp) = 0;
    virtual int32_t start_thread(int32_t id, std::span<const uint8_t> argument) = 0;
    virtual int32_t wait_thread_end(Context& ctx, int32_t id, uint64_t timeout_us) = 0;
    // Runs guest threads until the program ends (sceKernelExitGame) or nothing can ever run again, or until guest time reaches `until`. Returns whether the program is still alive. Called by the host's program.
    virtual bool run(uint64_t until) = 0;
    virtual void exit_game(int32_t status) = 0;
    virtual void request_exit() = 0;                                        // the HOME button: the program's exit callback
    // One numbering for every kind of object. `kind` keeps files, blocks and modules apart from threads and semaphores.
    virtual int32_t new_id(void* object, uint32_t kind) = 0;
    virtual void* object(int32_t id, uint32_t kind) const = 0;
    virtual void free_id(int32_t id) = 0;
};
enum IdKind : uint32_t { kIdThread = 1, kIdCallback, kIdSema, kIdEventFlag, kIdMutex, kIdLwMutex, kIdMailbox, kIdMessagePipe, kIdVpl, kIdFpl, kIdAlarm, kIdVTimer, kIdMemoryBlock, kIdModule, kIdTls };

// The partitions of guest memory (implemented by system/memory; the kernel takes stacks from it).
class Partitions {
public:
    virtual ~Partitions() = default;
    enum class Place : uint8_t { low, high, at };
    virtual uint32_t allocate(unsigned partition, uint32_t bytes, uint32_t align, Place place, uint32_t address, const char* name) = 0;       // 0: none left
    virtual void release(uint32_t address) = 0;
    virtual uint32_t largest_free(unsigned partition) const = 0;
    virtual uint32_t total_free(unsigned partition) const = 0;
};

}  // namespace nue::legacy::psp
