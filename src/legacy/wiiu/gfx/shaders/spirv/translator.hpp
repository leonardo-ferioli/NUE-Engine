// One program on its way to SPIR-V. A pixel or a vertex of the console is one invocation here, so that the console's masks of active pixels are booleans of that invocation. The
// parts are in files by subject:
//
//   scan.*          what the program uses, before anything is written
//   registers.cpp   the register file, temporaries, indexed access
//   operands.cpp    operands of arithmetic, windows of uniform blocks, uniform registers
//   alu*.cpp        groups; the operations of two and three operands, reductions, transcendental ones
//   flow*.cpp       clauses under the active mask, the stack, loops, subroutines
//   textures*.cpp   texture instructions;  buffers.cpp, unpack.cpp  vertex fetches and formats
//   vertex_*.cpp, pixel_*.cpp, exports.cpp        what comes in and what goes out
//   geometry.cpp, stream.cpp                      rings, stream-out
//   resources.cpp   what is bound where
#pragma once
#include "nue_legacy/wiiu/gfx/shaders.hpp"
#include "shaders/fetch/formats.hpp"
#include "shaders/microcode/program.hpp"
#include "shaders/spirv/code.hpp"
#include "shaders/spirv/scan.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace nue::legacy::wiiu::latte::translation {
using namespace microcode;
using d3d11x::BindingKind;
using d3d11x::Stage;

using Four = std::array<Id, 4>;                            // components, 0 where there is none

class Translator {
public:
    Translator(const ShaderKey& key, const d3d11x::TranslateOptions& options, Translated& out);
    void run();

private:
    const ShaderKey& key_;
    const d3d11x::TranslateOptions options_;
    Translated& out_;
    Code c_;
    Program program_, copy_;
    const Program* running_ = nullptr;                     // the program whose instructions are being translated
    bool is_pixel() const { return key_.stage == Stage::Pixel; }
    bool is_geometry() const { return key_.stage == Stage::Geometry; }
    bool is_stream() const { return key_.stage == Stage::Compute; }
    bool feeds_geometry() const { return key_.stage == Stage::Vertex && key_.rings.vertex_item != 0; }
    bool is_points() const { return key_.primitive == 1; }

    Uses uses_;                                            // of both programs

    // ---- registers.cpp
    using Registers = std::array<std::array<Cell, 4>, 128>;
    Registers registers_, copy_registers_;                 // the second: of the program that copies what a geometry program wrote
    std::array<Cell, 4> address_;                          // AR, as ints in uints
    std::array<Id, 4> reader_{}, writer_{};                // functions for registers chosen at run time, by channel
    uint32_t register_limit() const { return key_.registers ? std::min<uint32_t>(key_.registers, kFirstTemporary) : kFirstTemporary; }
    void make_registers();
    Id read_register(uint32_t n, uint32_t channel);
    void write_register(uint32_t n, uint32_t channel, Id value);
    Id read_indexed(uint32_t base, Id offset, uint32_t channel);             // offset: an int
    void write_indexed(uint32_t base, Id offset, uint32_t channel, Id value);
    Id read_maybe(uint32_t n, bool relative, uint32_t channel) { return relative ? read_indexed(n, loop_index(), channel) : read_register(n, channel); }      // plus aL
    void write_maybe(uint32_t n, bool relative, uint32_t channel, Id value) { if (relative) write_indexed(n, loop_index(), channel, value); else write_register(n, channel, value); }
    Id reader(uint32_t channel);
    Id writer(uint32_t channel);

    // ---- operands.cpp
    std::array<Id, 4> pv_{};                               // of the group before, 0 where a unit did nothing
    Id ps_ = 0;
    Id predicate_ = 0;                                     // bool: set by the groups before, in this clause. 0: all true
    const AluClause* clause_ = nullptr;
    Id raw_operand(const Alu& i, uint32_t n);              // without its sign
    Id operand_u(const Alu& i, uint32_t n);
    Id operand_f(const Alu& i, uint32_t n);
    Id operand_i(const Alu& i, uint32_t n) { return c_.as_i(operand_u(i, n)); }
    Id index_of(const Alu& i);                             // what its relative operands add: an int
    Id window(const Kcache& k, uint32_t n, uint32_t channel, Id offset);
    Id uniform_register(uint32_t n, uint32_t channel, Id offset);
    static bool plain_number(const Alu& i, uint32_t n);    // a constant that is neither 0, infinite nor NaN

    // ---- alu.cpp
    struct Result { Id value = 0; bool number = false; };  // number: value is a float, which modifiers of the result are for
    void clause_begin(const AluClause& a);
    void group(const Group& g);
    Result reduce(const Group& g, uint32_t op, uint32_t channel);
    Id modified(const Alu& i, const Result& r);            // as bits
    Id pending_ = 0;                                       // bool: which pixels go on after the clause. 0: all
    std::vector<std::pair<uint32_t, Id>> next_address_;    // MOVA of this group
    Id next_predicate_ = 0;
    Id applies(const Alu& i);                              // bool by the predicate, 0: always
    // alu_two.cpp, alu_test.cpp, alu_scalar.cpp, alu_three.cpp
    Result two(const Alu& i);
    std::optional<Result> test(const Alu& i);              // comparisons: SET, PRED_SET, KILL
    std::optional<Result> scalar(const Alu& i);            // what only the fifth unit knows
    Result three(const Alu& i);
    Result move_address(const Alu& i);
    Id product(Id a, Id b, bool plain);                    // 0 times anything is 0
    Id product(const Alu& i, uint32_t a, uint32_t b);
    Id finite(Id number, uint32_t largest);                // infinities become +-largest (bits)

    // ---- flow.cpp
    struct Level { Cell state; bool certain = false; };
    struct Loop { Id merge = 0, next = 0; Cell index; bool has_index = false; };
    struct Frame { size_t depth = 0, loops = 0; uint32_t target = 0, regions = 0; };      // of a subroutine
    std::vector<Level> stack_;                             // levels are kept when they are popped: their variables are used again
    size_t depth_ = 0;
    Cell active_;
    bool certain_ = true;                                  // active_ is true for whoever comes here
    std::vector<Loop> loops_;
    std::vector<Frame> frames_;
    Code::If guard_;
    bool guarded_ = false, finished_ = false, returned_ = false;
    uint32_t regions_ = 0;                                 // how many conditional jumps are around
    void enter_guard();                                    // what follows runs for active pixels only
    void leave_guard();
    void push();
    void pop(uint32_t count);
    void otherwise(uint32_t count, Id condition);          // ELSE
    void keep_active(Id condition);                        // active = active and condition
    void check_same_level(size_t depth, const char* what) const;
    Id passes(const Cf& c);                                // the test of a condition: a bool, 0 when all active pixels pass
    Id loop_index();                                       // aL, an int
    size_t run_range(size_t at, size_t end);               // positions in running_->cf
    size_t flow(size_t at, size_t end);                    // one instruction; gives the place of the next
    void alu_clause(const Cf& c);
    void memory(const Cf& c);                              // exports and rings
    size_t position(uint32_t index) const;                 // of a control flow instruction
    // flow_loops.cpp
    size_t loop(size_t at, size_t end);
    void leave_loop(const Cf& c, bool goes_on);
    size_t jump(size_t at, size_t end, uint32_t pops);
    void call(const Cf& c);
    void give_back(const Cf& c);                           // RETURN
    Id loop_constant(uint32_t n);

    // ---- resources.cpp
    struct Block { Id variable = 0; uint32_t vec4s = 0; ConstantUse::Kind kind = ConstantUse::UniformBlock; uint32_t index = 0; };
    struct Texture { Id variable = 0, type = 0; uint32_t unit = 0, dimension = 0, number = 0; bool comparison = false; };
    struct Sampler { Id variable = 0; uint32_t sampler = 0; bool comparison = false; };
    struct Raw { Id variable = 0; BufferUse::Kind kind = BufferUse::Attributes; uint32_t index = 0; };
    std::map<uint32_t, Block> blocks_;                     // by kind << 8 | index
    std::map<uint32_t, Texture> textures_;
    std::map<uint32_t, Sampler> samplers_;                 // by comparison << 8 | sampler
    std::map<uint32_t, Raw> raws_;                         // by kind << 8 | index
    Block& block(ConstantUse::Kind kind, uint32_t index, uint32_t vec4s);
    Id block_word(Block& b, Id vec4, uint32_t channel);    // vec4: a uint
    Id layer(uint32_t word);                               // of LayerConstants
    Texture& texture(uint32_t unit);
    Id sampler(uint32_t n, bool comparison);
    Raw& raw(BufferUse::Kind kind, uint32_t index);
    Id raw_word(Raw& r, Id word);
    void finish_bindings();
    void bind(Id variable, uint32_t binding);
    Id buffer_variable(Id array, bool uniform, bool read_only);

    // ---- textures.cpp, textures_query.cpp
    std::array<std::array<Cell, 3>, 2> gradients_;         // horizontal, vertical: SET_GRADIENTS
    struct Shape { uint8_t coordinates, spatial; bool array, cube, samples; };       // coordinates: with the layer, and the face of a cube
    static const Shape& shape(const Texture& x);
    Four coordinates(const TextureFetch& t);               // as bits
    Four numbers(const Four& bits);                        // as floats
    Id image(const Texture& x);
    Id sampled(const Texture& x, uint32_t sampler_number, bool comparison);
    Id image_size(const Texture& x, Id level);             // a vector of ints: width, height, depth or layers
    uint32_t size_count(const Texture& x) const;
    Id place(const TextureFetch& t, const Texture& x, const Four& from, bool with_layer);        // the vector that an image instruction takes
    Id cube_direction(const Four& from);
    void image_offset(const TextureFetch& t, const Texture& x, uint32_t& flags, Module::Words& words);
    void texture_instruction(const TextureFetch& t);
    void sample(const TextureFetch& t);
    void gather(const TextureFetch& t);
    void load_texel(const TextureFetch& t);
    void size_query(const TextureFetch& t);
    void level_query(const TextureFetch& t);
    void gradients(const TextureFetch& t);
    void write_result(uint32_t target, bool relative, const std::array<uint8_t, 4>& select, const Four& bits, bool integer_one);
    Four apart(Id vector, const Texture& x);               // the components of a texel, as bits

    // ---- buffers.cpp, unpack.cpp
    void buffer_instruction(const VertexFetch& f);
    Four swapped(const Four& words, uint32_t endian);
    struct Numbers { uint8_t number = 0; bool is_signed = false, no_zero = false; };
    Four unpack(const VertexFormat& format, const Numbers& n, const Four& words);            // the words of an element -> bits of its four components
    Id unpack_field(uint32_t width, bool is_float, const Numbers& n, Id bits);

    // ---- vertex_input.cpp
    void vertex_begin();
    void first_registers();                                // R0 from the two numbers below
    void fetch_attributes();                               // CALL_FS
    Four attribute_words(const Fetch& f, const VertexFormat& format);        // from an input of the vertex program
    std::map<const Fetch*, std::pair<Id, uint32_t>> attributes_;             // variable, and bytes of one of its components
    uint32_t step_rate(uint32_t step) const { return step == 1 || step == 2 ? std::max(key_.step_rates[step - 1], 1u) : 1; }
    Id vertex_index_ = 0, instance_index_ = 0;             // uints, counted as the console does

    // ---- pixel_input.cpp
    void pixel_begin();
    void interpolants(uint32_t count);
    Four interpolant(uint32_t location, uint32_t control);
    Four point_coordinate();                               // s, t, 0, 1, or what SPI_INTERP_CONTROL_0 puts in their place
    std::map<uint32_t, std::pair<Id, uint32_t>> inputs_;   // by location: variable, and the bits of SPI_PS_INPUT_CNTL that say how it is interpolated
    std::optional<uint32_t> parameter_of(uint32_t semantic) const;

    // ---- exports.cpp, vertex_output.cpp, pixel_output.cpp
    using Exported = std::map<uint32_t, std::array<Cell, 4>>;
    Exported colors_, positions_, parameters_;             // what was exported, by number
    std::array<Cell, 4> depth_export_;
    bool exports_depth_ = false;
    Cell killed_;
    bool kills_ = false;
    std::array<Cell, 4>& exported(Exported& of, uint32_t n, uint32_t last);
    void export_registers(const Export& e);
    void kill(Id condition);
    struct Outputs { Id position = 0, point_size = 0, layer = 0, viewport = 0, clip = 0, cull = 0; std::map<uint32_t, Id> parameters; };
    Outputs outputs_;
    std::array<Cell, 4>* position_vector(uint32_t enabled_by);               // the one of the position exports that PA_CL_VS_OUT_CNTL gives this meaning
    std::vector<uint32_t> declared_parameters() const;
    void prepare_vertex_outputs();
    void write_position();
    void write_distances(uint32_t enabled, Id& output, uint32_t builtin_number);
    void write_parameters();
    void vertex_end();
    void pixel_end();
    void alpha_test();
    void write_colors();
    void write_depth();
    Id builtin(uint32_t storage, uint32_t which, Id type);
    Id vector_of(std::array<Cell, 4>& from);               // four floats

    // ---- geometry.cpp
    void ring_write(const Export& e);
    void vertex_ring_end();
    void geometry_begin();
    void ring_read(const VertexFetch& f);
    void emit(bool vertex, bool cut);
    void run_copy();
    uint32_t input_vertices() const;
    std::vector<std::array<Cell, 4>> ring_out_;            // of a vertex program: its item of the ring, by vec4
    std::vector<Id> ring_inputs_;                          // of a geometry program: the same items, an array over the vertices of what comes in for each vec4
    Id ring_item_ = 0;                                     // the vertex that a geometry program is writing: an array of words
    bool copying_ = false;                                 // inside of the second program

    // ---- scratch.cpp
    void scratch_export(const Export& e);
    void memory_read(const MemoryRead& r);
    Id scratch_load(Id vec4, uint32_t channel);            // 0 behind the end
    Id scratch_word(Id vec4, uint32_t channel);            // where it is; the last place for all that are behind the end
    Id scratch_ = 0;                                       // the array

    // ---- stream.cpp
    void stream_begin();
    Four stream_attribute(const Fetch& f, const VertexFormat& format);       // the same as attribute_words, from a buffer
    Id stream_input_word(Raw& from, Id byte, bool aligned);
    void stream_write(const Export& e);
    Id stream_place_ = 0;                                  // of this vertex among those that are written
};

}  // namespace nue::legacy::wiiu::latte::translation
