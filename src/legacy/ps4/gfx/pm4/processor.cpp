// gfx/pm4: the command processor (nue_legacy/ps4/gfx/command_processor.hpp). Package ps4-gfx-pm4. Until it is written a submission does nothing but end.
#include "pm4/private_packets.hpp"

#include "nue_legacy/ps4/gfx/command_processor.hpp"

namespace nue::legacy::ps4::gpu {
namespace {

class Processor final : public CommandProcessor {
public:
    explicit Processor(const ProcessorConfig& config) : config_(config) {}
    void submit(Submission s) override {
        config_.backend->missing("command streams are not interpreted yet");
        config_.backend->submitted();
        if (s.done) s.done();
    }
    uint32_t map_compute_queue(uint32_t, uint32_t, uint32_t*, uint32_t, uint32_t*) override { return 0; }
    void unmap_compute_queue(uint32_t) override {}
    void ring_doorbell(uint32_t, uint32_t) override {}
    void wait_idle() override {}
private:
    ProcessorConfig config_;
};

}  // namespace

std::unique_ptr<CommandProcessor> create_command_processor(const ProcessorConfig& config) { return std::make_unique<Processor>(config); }

}  // namespace nue::legacy::ps4::gpu
