// One fragment program -> SPIR-V. Its choices and loops are nested already, as SPIR-V wants them; its subroutines become functions. main() runs it and does what stands
// behind it on the console: the alpha test, planes, depth and colours.
#pragma once
#include "nue_legacy/ps3/gfx/shaders.hpp"
#include "shaders/emit/maths.hpp"
#include "shaders/emit/writer.hpp"
#include "shaders/fragment/registers.hpp"
#include "shaders/isa/fragment.hpp"

#include <array>
#include <map>
#include <set>
#include <vector>

namespace nue::legacy::ps3::rsx::shaders::fragment {

class Translator {
public:
    Translator(const FragmentKey& key, const FragmentSource& source, d3d11x::TranslatedShader& shader)
        : key_(key), source_(source), shader_(shader), resources_(w_, shader), registers_(w_) {}
    void run();

private:
    // flow (control.cpp)
    struct Loop { Id leave = 0, onward = 0; };
    void routine(uint32_t slot, Id function);
    bool range(uint32_t from, uint32_t to, const Loop* loop);              // the slots [from, to). False: nothing goes on behind it
    void choice(const Instruction& in, uint32_t end, const Loop* loop, bool& goes_on);
    void loop(const Instruction& in, uint32_t end);
    void call(const Instruction& in);
    void check_calls(uint32_t slot, std::set<uint32_t>& open);             // a routine that calls itself has no function
    const Instruction& at(uint32_t slot) const;
    Id taken(const Instruction& in);                                       // one bool, or 0 when it always goes

    // operands (operands.cpp)
    Id source(const Instruction& in, uint32_t n);
    Id source_bits(const Instruction& in, uint32_t n);                     // one word: the first component of an unpacked source
    Id condition(const Instruction& in);                                   // four bools
    Id adjust(const Instruction& in, Id value);                            // scale, saturation, precision
    void write(const Instruction& in, Id value, Id pass);
    Id condition_register(uint32_t n);

    // operations (operations.cpp, pack.cpp, textures.cpp)
    void operate(const Instruction& in);
    Id compute(const Instruction& in);
    Id pack(const Instruction& in);                                        // one word
    Id unpack(const Instruction& in);
    Id lookup(const Instruction& in);
    Id finish_texel(uint32_t unit, uint32_t kind, Id texel);
    Id depth_bytes(Id depth);
    Id remap(Id control, Id texel);
    Id convert(Id control, Id texel);
    void kill(Id when);                                                    // when: one bool

    // what the rasteriser hands in (inputs.cpp)
    Id input(const Instruction& in);
    Id varying(uint32_t location);
    Id builtin(uint32_t which, Id type);
    Id color(uint32_t n);
    Id fog();
    Id coordinate(uint32_t n);
    Id chosen_coordinate(const Instruction& in);

    // behind the program (epilogue.cpp)
    void hand_out();
    void alpha_test(Id alpha);
    void clip();

    enum Field : uint32_t { Window, Fog, Units, Constants };

    const FragmentKey& key_;
    const FragmentSource& source_;
    d3d11x::TranslatedShader& shader_;
    Writer w_;
    Resources resources_;
    Registers registers_;
    std::vector<Instruction> program_;
    std::map<uint32_t, uint32_t> by_slot_, constants_;                     // slot -> place in program_, slot of a constant -> its number
    std::map<uint32_t, Id> functions_;                                     // by slot
    std::vector<uint32_t> to_write_;                                       // routines that were called and are not written yet
    std::map<uint32_t, Id> varyings_, builtins_;
    std::array<Id, 2> condition_{};
    Id killed_ = 0, over_ = 0, counter_ = 0;                               // over_: the program came to its end inside a subroutine. counter_: aL
    bool in_routine_ = false, ends_in_routine_ = false;
};

}  // namespace nue::legacy::ps3::rsx::shaders::fragment
