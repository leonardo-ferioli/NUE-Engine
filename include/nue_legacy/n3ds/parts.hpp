// Nintendo 3DS: the pieces that the console is put together from. Graphics, audio, input and network are modules that know neither processor nor bridge nor service
// messages: they implement an interface of this file. The services of the system module (gsp::Gpu, dsp::DSP, hid:USER, soc:U ...) translate for them, and the program that
// runs a title makes the pieces it wants and hands them over (n3ds/system/system.hpp). A piece that is null has a silent stand-in in the system module.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::n3ds {

// Guest time: ticks of the processor of an Old 3DS, what svcGetSystemTick counts.
using Tick = uint64_t;
inline constexpr uint64_t kTicksPerSecond = 268111856, kTicksPerPicture = 4481136, kTicksPerAudioFrame = 160 * 8192;          // 59.83 Hz; 160 samples at 32728.5 Hz

// Memory by physical address: 0x18000000 VRAM (6 MiB), 0x1FF00000 DSP memory, 0x20000000 the application's linear heap. What GPU commands and audio buffers name.
class PhysicalMemory {
public:
    virtual ~PhysicalMemory() = default;
    virtual uint8_t* host(uint32_t physical, uint32_t bytes) = 0;                           // null: not there, or not all of it
};

// ---- graphics
enum class GpuInterrupt : uint8_t { Fill0, Fill1, VBlankTop, VBlankBottom, Transfer, CommandList, Dma };           // the numbers of the interrupt queue
enum Screen : uint32_t { kTop = 0, kBottom = 1 };
struct FrameBuffer {                            // what the game asks a screen to show
    uint32_t active = 0;                        // which of the console's two registers
    uint32_t left = 0, right = 0;               // physical addresses; right: the other eye, or the same
    uint32_t stride = 0, format = 0, select = 0;                                            // format: 0 RGBA8, 1 BGR8, 2 RGB565, 3 RGB5A1, 4 RGBA4 in bits 0 to 2
};
struct GpuFill { uint32_t start = 0, end = 0, value = 0; uint16_t control = 0; };           // control: bits 8 and 9 width: 0 16, 1 24, 2 32 bits
struct GpuTransfer { uint32_t input = 0, output = 0, input_size = 0, output_size = 0, flags = 0; };                 // sizes: height << 16 | width
struct GpuCopy { uint32_t input = 0, output = 0, bytes = 0, input_line = 0, output_line = 0, flags = 0; };          // lines: gap << 16 | width, in units of 16 bytes
class GpuDevice {
public:
    virtual ~GpuDevice() = default;
    // Work is done, or queued in order, when a call returns; `done` is called for each piece that ends with an interrupt, on the thread that called.
    virtual void attach(PhysicalMemory& memory, std::function<void(GpuInterrupt)> done) = 0;
    virtual void write_register(uint32_t offset, uint32_t value, uint32_t mask) = 0;        // from physical 0x10400000, what WriteHWRegs reaches: LCD, PICA registers
    virtual uint32_t read_register(uint32_t offset) = 0;
    virtual void command_list(uint32_t physical, uint32_t bytes) = 0;
    virtual void fill(uint32_t unit, const GpuFill& fill) = 0;
    virtual void transfer(const GpuTransfer& transfer) = 0;
    virtual void copy(const GpuCopy& copy) = 0;
    virtual void cpu_wrote(uint32_t physical, uint32_t bytes) = 0;                          // the game flushed its cache there: a hint, not a promise that nothing else changed
    virtual void cpu_reads(uint32_t physical, uint32_t bytes) = 0;                          // it is about to read: bring back what was drawn there
    virtual void set_frame_buffer(Screen screen, const FrameBuffer& buffer) = 0;
    virtual void vblank() = 0;                                                              // shows both screens
};

// ---- audio
class DspDevice {
public:
    virtual ~DspDevice() = default;
    // `dsp_memory`: the 512 KiB at 0x1FF00000. `interrupt`: (interrupt, channel) as the game registered events for; channel 2 is the pipe of the sound library.
    virtual void attach(PhysicalMemory& memory, uint8_t* dsp_memory, std::function<void(uint32_t, uint32_t)> interrupt) = 0;
    virtual void load_component(std::span<const uint8_t> component) = 0;
    virtual void unload_component() = 0;
    virtual void write_pipe(uint32_t pipe, std::span<const uint8_t> bytes) = 0;
    virtual uint32_t pipe_readable(uint32_t pipe) = 0;
    virtual std::vector<uint8_t> read_pipe(uint32_t pipe, uint32_t bytes) = 0;
    virtual uint32_t receive(uint32_t reg, bool& ready) = 0;                                // RecvData
    virtual void set_semaphore(uint16_t value) = 0;
    virtual void frame() = 0;                                                               // one audio frame of guest time passed: 160 samples are made, the event is due
    virtual size_t take(std::span<int16_t> interleaved) = 0;                                // stereo frames made and not taken yet
};
// The sound channels beside the DSP, as the service csnd:SND drives them: by lists of commands in a block that the title shares with it.
class CsndDevice {
public:
    virtual ~CsndDevice() = default;
    virtual void attach(PhysicalMemory& memory) = 0;                                        // the samples of the channels
    virtual void reset() = 0;
    // Where in the shared block the service writes: the channels' semaphores, their 32 states of 12 bytes, the two captures of 8 bytes, one more that nobody is known to use.
    virtual void initialize(const std::array<uint32_t, 4>& offsets) = 0;
    virtual uint32_t acquire_channels() = 0;                                                // a mask: those that a title may use
    virtual void release_channels() = 0;
    virtual bool acquire_capture(uint32_t& unit) = 0;                                       // false: both are taken
    virtual void release_capture(uint32_t unit) = 0;
    // `block`: the shared block where it is now. The list begins at `offset`; every command is marked as done there.
    virtual void execute(std::span<uint8_t> block, uint32_t offset) = 0;
    virtual void frame(std::span<uint8_t> block) = 0;                                       // one audio frame passed, as DspDevice::frame(): 160 samples, the states in the block
    virtual size_t take(std::span<int16_t> interleaved) = 0;                                // the same rate as the DSP's: the program adds both. 0 when every channel is off
};

// ---- input
struct HidState {
    uint32_t buttons = 0;                       // A B Select Start Right Left Up Down R L X Y in bits 0 to 11, ZL 14, ZR 15
    int16_t circle_x = 0, circle_y = 0;         // -156 to 156
    int16_t stick_x = 0, stick_y = 0;           // the C-stick, the same range
    bool touching = false;
    uint16_t touch_x = 0, touch_y = 0;          // 320 x 240
    std::array<float, 3> acceleration{0, -1, 0};                                            // g
    std::array<float, 3> rotation{};            // degrees per second
    float slider_3d = 0, volume = 1;            // 0 to 1
};
class HidSource {
public:
    virtual ~HidSource() = default;
    virtual HidState state() = 0;                                                           // asked once a picture
    // The software keyboard: false while the player is still typing. `text` comes back with what was typed, `cancelled` when it was closed.
    virtual bool keyboard(const std::u16string& hint, uint32_t longest, std::u16string& text, bool& cancelled) { (void)hint; (void)longest; (void)text; cancelled = true; return true; }
    virtual size_t microphone(std::span<int16_t> samples, uint32_t rate) { (void)samples; (void)rate; return 0; }
};

// ---- network. Numbers of families, types, options and errors are those of the console's sockets
struct SocketAddress { uint16_t family = 2; uint16_t port = 0; uint32_t address = 0; };     // in host order
class SocketProvider {
public:
    virtual ~SocketProvider() = default;
    virtual bool online() = 0;                  // what ac:u and the others say
    virtual int32_t socket(int32_t family, int32_t type, int32_t protocol) = 0;             // >= 0, or an error as a negative number
    virtual int32_t close(int32_t s) = 0;
    virtual int32_t bind(int32_t s, const SocketAddress& a) = 0;
    virtual int32_t connect(int32_t s, const SocketAddress& a) = 0;
    virtual int32_t listen(int32_t s, int32_t backlog) = 0;
    virtual int32_t accept(int32_t s, SocketAddress& from) = 0;
    virtual int32_t send(int32_t s, std::span<const uint8_t> bytes, int32_t flags, const SocketAddress* to) = 0;
    virtual int32_t receive(int32_t s, std::span<uint8_t> bytes, int32_t flags, SocketAddress* from) = 0;
    virtual int32_t shutdown(int32_t s, int32_t how) = 0;
    virtual int32_t local_address(int32_t s, SocketAddress& a) = 0;
    virtual int32_t peer_address(int32_t s, SocketAddress& a) = 0;
    virtual int32_t get_option(int32_t s, int32_t level, int32_t name, std::vector<uint8_t>& value) = 0;
    virtual int32_t set_option(int32_t s, int32_t level, int32_t name, std::span<const uint8_t> value) = 0;
    struct Poll { int32_t socket = -1; int32_t wanted = 0, ready = 0; };
    virtual int32_t poll(std::span<Poll> sockets, int32_t milliseconds) = 0;
    virtual int32_t control(int32_t s, int32_t command, int32_t argument) = 0;              // fcntl
    virtual int32_t resolve(const std::string& name, std::vector<uint32_t>& addresses) = 0;
};

}  // namespace nue::legacy::n3ds
