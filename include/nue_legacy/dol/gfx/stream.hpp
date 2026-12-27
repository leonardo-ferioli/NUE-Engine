// Level A of GX: the byte stream that a game sends, decoded into calls. A recorded trace is these calls, or the bytes themselves.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"
#include "nue_legacy/dol/gfx/state.hpp"

#include <array>
#include <span>

namespace nue::legacy::dol::gx {

struct Draw {
    uint32_t primitive = 0;                     // 0 and 1 quads, 2 triangles, 3 strip, 4 fan, 5 lines, 6 line strip, 7 points
    uint32_t format = 0;                        // 0-7
    uint32_t count = 0;                         // vertices
    std::span<const uint8_t> vertices;          // as in the stream: big-endian, indices for the attributes that are indexed
};
class StreamSink {
public:
    virtual ~StreamSink() = default;
    virtual void changed(State& state, uint32_t change) = 0;                    // registers were written, already in `state`
    virtual void command(State& state, uint32_t bp, uint32_t value) = 0;        // BP writes that do something: 0x45 done, 0x47 0x48 token, 0x52 copy, 0x55 0x56 bounding box, 0x64 0x65 palette, 0x66 invalidate, 0x60-0x63 preload
    virtual void draw(State& state, const Draw& draw) = 0;
};

class Decoder {
public:
    Decoder(Memory& memory, StreamSink& sink) : memory_(memory), sink_(sink) {}
    // Takes what has arrived. An unfinished command stays until the rest comes; the bytes of a draw are handed over in one piece.
    void write(std::span<const uint8_t> bytes);
    bool idle() const { return pending_ == 0; }
    State& state() { return state_; }
    uint64_t unknown() const { return unknown_; }           // bytes that were no command: the stream is lost there, and the log says where
private:
    size_t run(std::span<const uint8_t> bytes, bool list);
    Memory& memory_;
    StreamSink& sink_;
    State state_;
    std::array<uint8_t, 4096> small_{};
    size_t pending_ = 0;
    uint64_t unknown_ = 0;
    uint32_t mask_ = 0xFFFFFF;                              // BP 0xFE, for one write
};
uint32_t vertex_bytes(const State& state, uint32_t format);         // in the stream

}  // namespace nue::legacy::dol::gx
