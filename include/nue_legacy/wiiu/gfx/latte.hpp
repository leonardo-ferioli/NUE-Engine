// The console's graphics processor (AMD R700 class): a register file and packets that write it, draw and synchronise. The packets are what GX2 writes into the game's
// memory: display lists, traces and tests are made of them.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace nue::legacy::wiiu::latte {

// Registers by their byte address / 4, in the spaces of the packets.
struct Registers {
    std::array<uint32_t, 0xB00> config{};                        // 0x08000
    std::array<uint32_t, 0x400> context{};                       // 0x28000
    std::array<uint32_t, 0x800> constants{};                     // 0x30000: 256 pixel, 256 vertex registers of four floats
    std::array<uint32_t, 0xD9E> resources{};                     // 0x38000: 7 words each. Pixel textures 0, vertex textures 0xA0, attribute buffers 0x140, geometry 0x150 ...
    std::array<uint32_t, 0xA2> samplers{};                       // 0x3C000: 3 words each, 18 a stage: pixel, vertex, geometry
    std::array<uint32_t, 2> control{};                           // 0x3CFF0: base vertex, start instance
    std::array<uint32_t, 0x60> loops{};                          // 0x3E200
    uint32_t get(uint32_t address) const;                        // by byte address; 0 outside of the spaces
    void set(uint32_t address, uint32_t value);
};

enum Packet : uint32_t {                                         // type 3 opcodes
    Nop = 0x10, SetPredication = 0x20, DrawIndex2 = 0x27, ContextControl = 0x28, IndexType = 0x2A, DrawIndexAuto = 0x2D, DrawIndexImmediate = 0x2E, NumInstances = 0x2F, IndirectBuffer = 0x32,
    StreamOutUpdate = 0x34, MemSemaphore = 0x39, WaitRegMem = 0x3C, MemWrite = 0x3D, SurfaceSync = 0x43, EventWrite = 0x46, EventWriteEop = 0x47, LoadConfig = 0x60, LoadContext = 0x61,
    LoadConstants = 0x62, LoadBool = 0x63, LoadLoop = 0x64, LoadResource = 0x65, LoadSampler = 0x66, LoadControl = 0x67, SetConfig = 0x68, SetContext = 0x69, SetConstants = 0x6A, SetBool = 0x6B,
    SetLoop = 0x6C, SetResource = 0x6D, SetSampler = 0x6E, SetControl = 0x6F, StreamOutBase = 0x72, SetAllContexts = 0x74,
    // what the console does with shaders of its own, as packets of this layer
    CopyToScan = 0x01, Swap = 0x02, ClearColor = 0x03, ClearDepth = 0x04, CopySurface = 0x05, ResolveColor = 0x06, FlipScreen = 0x07,
};
class PacketWriter {                                             // big-endian words, as they lie in the game's memory
public:
    explicit PacketWriter(std::vector<uint8_t>& out) : out_(out) {}
    void packet(Packet op, std::span<const uint32_t> payload);
    void set(uint32_t address, std::span<const uint32_t> values);                            // the packet of the space the register is in
private:
    std::vector<uint8_t>& out_;
};

struct ProcessorDesc {
    d3d11x::Gpu* gpu = nullptr;                                  // null: packets are read and answered, nothing is drawn
    std::function<uint8_t*(uint32_t address, uint32_t bytes)> memory;                        // guest memory; null when it is not mapped
    uint32_t scale = 1;
    std::function<uint64_t()> clock;                             // the console's GPU clock, for time stamps
    std::function<void(uint32_t scan_target, d3d11x::ResourceId image, uint32_t width, uint32_t height)> scan;         // 1 TV, 4 GamePad
    std::function<void()> swap;
};
class Processor {
public:
    static std::unique_ptr<Processor> create(const ProcessorDesc& desc);
    virtual ~Processor() = default;
    virtual void run(std::span<const uint8_t> packets) = 0;      // from one thread
    virtual const Registers& registers() const = 0;
    virtual void invalidate(uint32_t mode, uint32_t address, uint32_t bytes) = 0;            // GX2Invalidate, from the game's thread
    virtual void present(uint32_t scan_target) = 0;
};

}  // namespace nue::legacy::wiiu::latte
