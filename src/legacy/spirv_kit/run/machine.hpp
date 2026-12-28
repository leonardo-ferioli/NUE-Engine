// One invocation on its way through a program. It stops at the end, and where it needs to know how a value changes from pixel to pixel: whoever runs it answers with
// resume() (evaluate.cpp).
//
// Memory. Global variables and the variables of the functions that are active are objects; what they hold lies in `memory_`, one after the other, as the words of the
// value. A buffer is an object too, whose bytes are the caller's.
#pragma once
#include "load/program.hpp"
#include "nue_legacy/spirv_kit/evaluate.hpp"

#include <bit>

namespace nue::legacy::spirv::detail {

inline float as_float(uint32_t bits) { return std::bit_cast<float>(bits); }
inline uint32_t as_bits(float value) { return std::bit_cast<uint32_t>(value); }

class Machine {
public:
    Machine(const Program& p, Invocation& io);
    enum class State { Derivative, Done };
    State run();
    void finish();                                            // hands the outputs over; after Done
    bool ended() const { return ended_; }

    // At State::Derivative: the values whose changes are wanted, where the machine is (the same for two machines that stand at the same instruction, in the same calls
    // and in the same turn of the loops around it; a smaller one is one that is behind), and which pixels give the difference.
    std::span<const float> wanted() const { return {wanted_.data(), wanted_count_}; }
    std::vector<uint32_t> position() const;
    bool fine() const;                                        // OpDPdxFine and its relatives: between the two pixels of the own row or column
    enum class Changes { Known, Apart, Alone };               // the four pixels gave them; they did not come here together; there are no others
    void resume(const Vec4& dx, const Vec4& dy, Changes changes);

private:
    struct Object {
        uint32_t first = 0;                                   // in memory_
        const Variable* variable = nullptr;                   // nullptr: of a function
        bool buffer = false;
        std::vector<std::byte>* bytes = nullptr;              // nullptr: the caller did not give this buffer
    };
    struct Loop { uint32_t header = 0, turns = 0; };          // block; how often it came back
    struct Frame {
        const Routine* routine = nullptr;
        uint32_t block = 0, next = 0;                         // instruction to come
        size_t base = 0;                                      // in registers_
        size_t objects = 0, memory = 0;                       // to go back to
        std::vector<Loop> loops;                              // it is in, the outermost first
    };

    // machine.cpp
    void step(const Instruction& in);
    void enter(const Routine& r);
    bool flow(const Instruction& in);
    void jump(const Instruction& from, Id label);
    void call(const Instruction& in);
    void leave(const Instruction& in, const uint32_t* returned);
    void note(const Instruction& in, const std::string& text);
    bool stop_for_changes(const float* values, uint32_t count);
    // stages.cpp
    void take_inputs();
    // values
    const uint32_t* value(Id id) const {
        const IdInfo& info = p_.ids[id];
        return info.what == What::Value ? registers_.data() + frames_.back().base + info.slot : p_.constants.data() + info.slot;
    }
    const uint32_t* arg(const Instruction& in, uint32_t n) const { return value(in.args[n - 1]); }      // counted from 1, as in check/
    uint32_t* out(const Instruction& in) { return registers_.data() + frames_.back().base + p_.ids[in.result].slot; }
    uint32_t width(Id type) const { return p_.type(type).words; }
    // float.cpp, integer.cpp, logic.cpp, composite.cpp, matrix.cpp, glsl.cpp, glsl_vectors.cpp, glsl_matrices.cpp, pack.cpp
    bool floats(const Instruction& in);
    bool derivative(const Instruction& in);
    bool integers(const Instruction& in);
    bool wide(const Instruction& in);
    bool bits(const Instruction& in);
    bool logic(const Instruction& in);
    bool composite(const Instruction& in);
    bool matrix(const Instruction& in);
    bool extended(const Instruction& in);
    bool extended_integers(const Instruction& in, uint32_t function);
    bool extended_vectors(const Instruction& in, uint32_t function);
    void split(const Instruction& in, uint32_t function);
    bool extended_matrices(const Instruction& in, uint32_t function);
    bool packed(const Instruction& in, uint32_t function);
    void quantize(const Instruction& in);
    uint32_t part(uint32_t type, uint32_t index) const;       // the first word of part `index` in a value of a type
    // memory.cpp, atomic.cpp
    bool memory(const Instruction& in);
    bool atomic(const Instruction& in);
    void access_chain(const Instruction& in);
    void read(const Instruction& in, const uint32_t* pointer, Id type, uint32_t* to);
    void write(const Instruction& in, const uint32_t* pointer, Id type, const uint32_t* from);
    std::byte* bytes_at(const Instruction& in, const Object& object, uint64_t at, bool writing);        // nullptr: outside, and the caller wants it to do nothing
    // images.cpp
    bool image(const Instruction& in);
    void sample(const Instruction& in);
    void gather(const Instruction& in);
    void texel_access(const Instruction& in);
    void query(const Instruction& in);
    SampleRequest request(const uint32_t* image, const uint32_t* sampler, const Type& type) const;
    const uint32_t* image_operands(const Instruction& in, uint32_t n, const Type& type, SampleRequest& r) const;      // the four offsets of ConstOffsets, or nullptr
    Bits4 texel(const Type& type, const SampleRequest& r) const;
    void put_texel(const Instruction& in, const Type& type, const SampleRequest& r);
    const ImageSize& size_of(const Instruction& in, const uint32_t* image) const;

    const Program& p_;
    Invocation& io_;
    std::vector<uint32_t> registers_, memory_;
    std::vector<uint8_t> stored_;                             // for each word of the global variables: whether an instruction wrote it
    std::vector<Object> objects_;
    std::vector<Frame> frames_;
    uint64_t steps_ = 0;
    bool ended_ = false, helper_ = false;                     // helper_: demoted, writes no memory any more
    std::set<uint32_t> noted_;                                // words of instructions with an entry in Invocation::undefined
    std::vector<uint32_t> scratch_;

    std::array<float, 4> wanted_{};
    uint32_t wanted_count_ = 0;
    bool waiting_ = false, answered_ = false, changes_known_ = false;
    Vec4 dx_{}, dy_{};
};

}  // namespace nue::legacy::spirv::detail
