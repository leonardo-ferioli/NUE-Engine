// The front end of the 3D class, 0x97: takes its methods one after the other, keeps the state, puts batches together, and asks the renderer. Everything here runs where the
// FIFO runs. What it needs of the chip around it comes through FrontEndLinks, so that it knows neither registers nor instance memory.
#pragma once
#include "kelvin/state.hpp"
#include "nue_legacy/xbox/device.hpp"

namespace nue::legacy::xbox::gfx {

inline constexpr uint32_t kNoObject = ~0u;

class FrontEndLinks {
public:
    virtual ~FrontEndLinks() = default;
    virtual PhysicalMemory& memory() = 0;
    virtual Renderer& draws() = 0;
    virtual uint32_t find_object(uint32_t handle) = 0;                              // its place in instance memory, or kNoObject
    virtual KelvinState::Dma memory_object(uint32_t instance) = 0;                  // the memory it names, as instance memory has it now
    virtual uint32_t instance_version() = 0;                                        // grows with every store to instance memory
    // kNop with a parameter: interrupt, and the FIFO stops behind this method until the game has acknowledged it.
    virtual void software_interrupt(uint32_t method, uint32_t parameter) = 0;
    virtual void flip_counter(uint32_t method, uint32_t value) = 0;                 // kFlipRead, kFlipWrite, kFlipModulo
    virtual void flip_increment() = 0;
    virtual void flip_stall() = 0;
    virtual void clear_value(uint32_t method, uint32_t value) = 0;                  // the game reads these two back from a register
    virtual void unknown_method(uint32_t method) = 0;
    virtual void say_once(const std::string& text) = 0;
};

// Memory that the renderer has drawn into: there the newest pixels may be in the host's GPU, so a copy goes through the renderer and not from memory to memory.
class DrawnMemory {
public:
    void add(uint32_t base, uint32_t bytes);
    bool overlaps(uint32_t base, uint32_t bytes) const;
    size_t ranges() const { return ranges_.size(); }
private:
    struct Range { uint32_t first, end; };
    std::vector<Range> ranges_;                                                     // in order, apart from each other
    Range last_[2]{};                                                               // colour and depth of the last draw: nearly every draw repeats them
};
// Where the surfaces that the state names lie, by their format, pitch, clip rectangle and anti-aliasing. 0 bytes: none.
struct SurfaceSpan { uint32_t base = 0, bytes = 0; };
SurfaceSpan color_span(const KelvinState& state);
SurfaceSpan zeta_span(const KelvinState& state);

class FrontEnd {
public:
    explicit FrontEnd(FrontEndLinks& links) : links_(links) {}
    void method(uint32_t method, uint32_t value);
    const KelvinState& state() const { return state_; }
    void reset();                                                                   // as after the block was switched off and on
    // Memory objects that nothing was bound to become this: for words without a game around them.
    void default_memory(KelvinState::Dma all);
    DrawnMemory& drawn() { return drawn_; }

    // The two memories of the vertex engine, from wherever they are written: methods, the register window, a loaded context.
    void set_constant(uint32_t row, uint32_t component, uint32_t bits);
    void set_program_word(uint32_t slot, uint32_t word, uint32_t value);

private:
    enum class Fill { None, Arrays, Elements, Inline, Vertices };                   // what the open batch has so far

    // front_end.cpp
    void bind_memory(uint32_t method, uint32_t handle);
    void refresh_memory();                                                          // memory objects are looked at again when instance memory has changed since
    void release_semaphore(uint32_t value);
    void get_report(uint32_t value);
    KelvinState::Dma& memory_of(uint32_t slot);
    // front_end_program.cpp
    void run_program(uint32_t start);
    // front_end_vertex.cpp
    void vertex_data(uint32_t method, uint32_t value);
    // batch.cpp
    void begin_end(uint32_t value);
    void draw_arrays(uint32_t value);
    void element(uint32_t index);
    void inline_word(uint32_t value);
    void vertex_done();
    bool fill_with(Fill what);
    void hand_over();
    void mark_drawn();

    FrontEndLinks& links_;
    KelvinState state_;
    Batch batch_;
    Fill fill_ = Fill::None;
    bool open_ = false;                                                             // between kBeginEnd with a primitive and kBeginEnd with 0
    uint32_t program_load_ = 0, constant_load_ = 0;                                 // the next slot and row an upload goes to
    static constexpr uint32_t kMemoryObjects = 11;                                  // kDmaNotify to kDmaReport, 0x18C included
    struct Bound { bool set; uint32_t instance; };
    std::array<Bound, kMemoryObjects> bound_{};
    KelvinState::Dma unused_;
    uint32_t seen_version_ = 0;
    DrawnMemory drawn_;
};

}  // namespace nue::legacy::xbox::gfx
