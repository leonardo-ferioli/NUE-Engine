// The SPUs of a process: thread groups of the kernel, their channels and DMA, raw SPUs behind their registers. The programs run in src/legacy/cell_spu.
#pragma once
#include "nue_legacy/ps3/bridge/runtime.hpp"
#include "nue_legacy/cell_spu/runtime.hpp"

#include <functional>
#include <memory>

namespace nue::legacy::ps3 {

class Spus {
public:
    static std::unique_ptr<Spus> create(Runtime& runtime);        // adds its system calls (150-199, 230-260) and the sys_spu_* functions of sysPrxForUser
    virtual ~Spus() = default;
    // A thread of an SPU that the host starts itself, outside of any group: SPURS runs on these. `run` is the whole life of the thread; the context, its local store
    // and its channels are ready.
    struct Worker;
    virtual Worker* start_worker(uint32_t number, std::function<void(cell_spu::SPUContext& ctx)> run) = 0;
    virtual void stop_worker(Worker* worker) = 0;
    // A DMA command as a program would send it, for host code that stands in for one.
    virtual void dma(cell_spu::SPUContext& ctx, uint32_t command, uint32_t ls_address, uint32_t effective_address, uint32_t bytes, uint32_t tag) = 0;
};
Spus& spus();

}  // namespace nue::legacy::ps3
