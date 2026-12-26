// The RSX as a machine: registers, a FIFO of methods in memory, draws. Addresses are offsets in one of its two memories, as in the methods; what they mean in the
// process is the owner's business (RsxMemory).
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace nue::legacy::ps3::rsx {

enum class Location : uint32_t { Local = 0, Main = 1 };
class RsxMemory {
public:
    virtual ~RsxMemory() = default;
    virtual uint8_t* at(Location location, uint32_t offset, uint32_t bytes) = 0;             // null: not mapped
    // The three words the game and the RSX share (big-endian): put, get, ref. And the area of semaphores, notifies and reports.
    virtual uint8_t* control() = 0;
    virtual uint8_t* reports(uint32_t offset, uint32_t bytes) = 0;
};

// Every register as the methods wrote it: 0x0000-0x1FFC the 3D class NV4097, then one block of 0x2000 bytes for each other class.
struct State {
    std::array<uint32_t, 0x4000> registers{};                                                 // by offset / 4
    std::array<std::array<uint32_t, 4>, 512> vertex_program{};
    std::array<std::array<float, 4>, 468> constants{};
    uint32_t operator[](uint32_t method) const { return registers[method >> 2 & 0x3FFF]; }
};
enum Method : uint32_t {
    SetReference = 0x50, SemaphoreOffset = 0x64, SemaphoreAcquire = 0x68, SemaphoreRelease = 0x6C, SurfaceClipHorizontal = 0x200, SurfaceFormat = 0x208, ColorTarget = 0x220, VertexProgramWord = 0xB80,
    FragmentProgram = 0x8E4, Texture0 = 0x1A00, BeginEnd = 0x1808, DrawArrays = 0x1814, InlineArray = 0x1818, IndexArrayAddress = 0x181C, DrawIndexed = 0x1824, VertexArrayFormat = 0x1740,
    VertexArrayOffset = 0x1680, ShaderControl = 0x1D60, ClearSurface = 0x1D94, UploadProgramSlot = 0x1E9C, ProgramStart = 0x1EA0, UploadConstantSlot = 0x1EFC, VertexConstants = 0x1F00,
    BlitClass = 0xC000, CopyClass = 0x2000, ImageClass = 0xA000, SurfaceClass2D = 0x6000, SwizzledClass = 0x8000, Flip = 0xFEAC, UserCommand = 0xEB00,
};

struct ProcessorDesc {
    RsxMemory* memory = nullptr;
    d3d11x::Gpu* gpu = nullptr;                                                              // null: methods are read and answered, nothing is drawn
    uint32_t scale = 1;
    std::function<uint64_t()> timestamp;                                                     // nanoseconds, for reports
    std::function<void(uint32_t buffer)> flip;                                               // the method 0xFEAC
    std::function<void(uint32_t cause)> user_command;                                        // 0xEB00
};
class Processor {
public:
    static std::unique_ptr<Processor> create(const ProcessorDesc& desc);
    virtual ~Processor() = default;
    // Reads methods from get to put; returns when they are equal, or at a semaphore that does not hold its value yet (true: there is more to do later).
    virtual bool run() = 0;
    virtual void method(uint32_t offset, std::span<const uint32_t> arguments) = 0;           // one method with native arguments: tests, and packets sent by the kernel
    virtual const State& state() const = 0;
    struct DisplayBuffer { uint32_t offset = 0, pitch = 0, width = 0, height = 0; };
    virtual void present(const DisplayBuffer& buffer) = 0;                                    // the picture in local memory, or the target that was drawn there
    virtual void read_back(Location location, uint32_t offset, uint32_t bytes) = 0;           // targets that lie there go to memory now
    virtual void written(Location location, uint32_t offset, uint32_t bytes) = 0;             // the owner knows that the game wrote there: caches look again
};

}  // namespace nue::legacy::ps3::rsx
