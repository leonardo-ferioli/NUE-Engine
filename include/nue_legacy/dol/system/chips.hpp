// The small register blocks of the graphics chip that every program needs before main: processor interface, video, memory protection; and what lies in the boot ROM.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"
#include "nue_legacy/dol/system/expansion.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>

namespace nue::legacy::dol {

// 0x0C003000: causes and mask of the interrupts, the FIFO of the processor side, reset. `cause` and `set_mask` are the bridge's.
struct InterruptView { std::function<uint32_t()> cause; std::function<void(uint32_t)> set_mask; };
class ProcessorInterface : public Device {
public:
    static std::unique_ptr<ProcessorInterface> create(Machine machine, InterruptView view, bool wii);
    static constexpr uint32_t kBase = 0x0C003000, kBytes = 0x100;
    virtual uint32_t fifo_base() const = 0;                   // physical; the write-gather pipe writes to memory there when it is not linked to the graphics processor
    virtual uint32_t fifo_end() const = 0;
    virtual uint32_t fifo_write() const = 0;
    virtual void set_fifo_write(uint32_t address) = 0;
    virtual void press_reset(bool down) = 0;
};

// 0x0C002000: timing, the picture's address, the four line interrupts. It fires at the console's field rate, whatever the display of the host does.
struct Picture { uint32_t address, second_address; uint32_t width, height, stride; bool interlaced, progressive; };
class VideoInterface : public Device {
public:
    static std::unique_ptr<VideoInterface> create(Machine machine, bool pal);
    static constexpr uint32_t kBase = 0x0C002000, kBytes = 0x100;
    virtual void on_field(std::function<void(const Picture&, uint64_t field)> show) = 0;      // at the start of each field: what the console would scan out
    virtual uint64_t fields() const = 0;
};

// 0x0C004000: accepted, and nothing is protected.
std::unique_ptr<Device> make_memory_interface();

// Channel 0, slot 1 of EXI: clock, the 64 bytes of settings, the fonts, a serial line that programs print to.
struct ConsoleSettings { uint32_t language = 0; bool stereo = true, progressive = false; int32_t counter_bias = 0; int8_t horizontal_offset = 0; };
std::unique_ptr<ExiDevice> make_boot_rom(Clock& clock, const ConsoleSettings& settings, std::function<void(std::string_view)> print);

// A memory card in a raw image of `blocks` blocks (59, 123, 251, 507, 1019 or 2043), kept in a file that Dolphin can read.
std::unique_ptr<ExiDevice> make_memory_card(Machine machine, const std::string& path, uint32_t blocks, std::string* error);

}  // namespace nue::legacy::dol
