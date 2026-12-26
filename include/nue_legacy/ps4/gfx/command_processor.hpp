// The front of the GPU: reads the command streams of a title and tells a Backend what they ask for. pm4/ has the processor, render/ the backend that draws, tests one
// that writes down what it is told. Guest addresses are host addresses.
#pragma once
#include "nue_legacy/ps4/gfx/registers.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace nue::legacy::ps4::gpu {

struct DrawCall {
    enum Kind : uint8_t { Auto, Indexed, Indirect, IndexedIndirect } kind = Auto;
    uint32_t count = 0;                                  // vertices or indices
    uint32_t instances = 1;
    uint32_t first_index = 0;                            // from the start of the index buffer
    uint64_t index_address = 0;
    uint32_t index_limit = 0;                            // indices the buffer has
    bool index_32 = false;
    uint64_t arguments = 0;                              // Indirect: address of the arguments, laid out as Direct3D 11's
    uint32_t draws = 1, stride = 0;                      // Indirect, multi
    uint64_t draw_count = 0;                             // Indirect, count in memory: its address; 0: `draws`
    uint32_t base_vertex_register = 0, start_instance_register = 0;       // user data registers that receive them; 0: none
};

class Backend {
public:
    virtual ~Backend() = default;
    // The registers are the state at that moment; they change as soon as the call returns.
    virtual void draw(const Registers& r, const DrawCall& call) = 0;
    virtual void dispatch(const Registers& r, uint32_t x, uint32_t y, uint32_t z) = 0;
    virtual void dispatch_indirect(const Registers& r, uint64_t arguments) = 0;
    // When everything before it has finished: writes `bytes` (0, 4 or 8) of `value` at `address`, then calls `then` (an interrupt for the title, a waiting queue to go on).
    virtual void at_end(uint64_t address, uint64_t value, uint32_t bytes, std::function<void()> then) = 0;
    virtual void copy(uint64_t to, uint64_t from, uint64_t bytes) = 0;    // CP DMA; in order with the draws
    virtual void fill(uint64_t to, uint32_t value, uint64_t bytes) = 0;
    // Caches: the title wrote memory the GPU will read. bytes 0: anywhere.
    virtual void memory_changed(uint64_t address, uint64_t bytes) = 0;
    virtual void occlusion_query(uint64_t address, bool begin) { (void)address; (void)begin; }
    virtual void submitted() = 0;                                         // the end of a submission: send what is waiting
    virtual void missing(const std::string& what) = 0;                    // a packet or an event that is not interpreted; said once each
};

struct Submission {
    struct Stream { const uint32_t* words; uint32_t count; };
    std::vector<Stream> draw, constant;                  // run in order; constant[i] belongs to draw[i] and may be empty
    std::function<void()> done;                          // after the last packet, on the processor's thread: the flip of sceGnmSubmitAndFlipCommandBuffers
};

class CommandProcessor {
public:
    virtual ~CommandProcessor() = default;               // waits for what was submitted
    virtual void submit(Submission s) = 0;               // any thread. The streams are the title's memory: it may patch what has not run yet (REWIND, labels)
    // A compute queue is a ring in the title's memory; `read_pointer` is where the processor says how far it is.
    virtual uint32_t map_compute_queue(uint32_t pipe, uint32_t queue, uint32_t* ring, uint32_t ring_words, uint32_t* read_pointer) = 0;       // its number, 0: refused
    virtual void unmap_compute_queue(uint32_t queue) = 0;
    virtual void ring_doorbell(uint32_t queue, uint32_t next_word) = 0;   // sceGnmDingDong
    virtual void wait_idle() = 0;
    // Words the layer's own functions put into the title's buffers (draws, default state...): a NOP whose first word is one of these. pm4/private_packets.hpp.
};
struct ProcessorConfig {
    Backend* backend = nullptr;
    bool thread = true;                                  // false: submit() runs the streams before it returns
    std::function<void(uint32_t queue)> interrupt;       // end of pipe, with the interrupt bit: 0 the draw queue, else a compute queue. Any thread
};
std::unique_ptr<CommandProcessor> create_command_processor(const ProcessorConfig& config);         // pm4/

}  // namespace nue::legacy::ps4::gpu
