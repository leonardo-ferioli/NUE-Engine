#include "check.hpp"

#include <map>
#include <set>
#include <utility>

namespace nue::legacy::raster::spirv {

namespace {

enum class Kind { type, constant, variable, value, label, function, functions };       // `functions`: an imported instruction set

struct Type {
    Code code = Code::type_void;
    uint32_t count = 1;                                        // lanes of a vector, elements of an array
    bool is_signed = false;
    Id of = 0;                                                 // of a vector, an array, a pointer or a sampled image
    Storage storage = Storage::uniform_constant;
    std::vector<Id> members;
};
struct Entry { Kind kind = Kind::value; Id type = 0; };

class Checker {
public:
    explicit Checker(const Words& words) : words_(words) {}

    std::string run() {
        if (words_.size() < 5 || words_[0] != kMagic) return "no SPIR-V";
        if (words_[1] != kVersion) return "another version than 1.0";
        bound_ = words_[3];
        for (at_ = 5; at_ < words_.size();) {
            const uint32_t length = words_[at_] >> 16;
            if (length == 0 || at_ + length > words_.size()) return wrong("an instruction longer than the module");
            operands_ = words_.data() + at_ + 1;
            count_ = length - 1;
            one(Code(words_[at_] & 0xFFFF));
            if (!found_.empty()) return found_;
            at_ += length;
        }
        whole();
        return found_;
    }

private:
    std::string wrong(const std::string& what) {
        if (found_.empty()) found_ = "word " + std::to_string(at_) + ", instruction " + std::to_string(words_[at_] & 0xFFFF) + ": " + what;
        return found_;
    }
    bool need(bool ok, const char* what) {
        if (!ok) wrong(what);
        return ok;
    }

    void define(Id id, Kind kind, Id type) {
        if (id == 0 || id >= bound_) return void(wrong("an id that is not below the bound"));
        if (!known_.try_emplace(id, Entry{kind, type}).second) wrong("an id for the second time");
    }
    const Type* type(Id id) {
        const auto it = types_.find(id);
        if (it != types_.end()) return &it->second;
        wrong("a type that is not declared");
        return &nothing_;
    }
    // The type of a value that exists already.
    Id type_id(Id id) {
        const auto it = known_.find(id);
        if (it != known_.end() && (it->second.kind == Kind::constant || it->second.kind == Kind::value || it->second.kind == Kind::variable)) return it->second.type;
        wrong("uses an id that is no value yet");
        return 0;
    }
    const Type* type_of(Id id) {
        const Id t = type_id(id);
        return t ? type(t) : &nothing_;
    }

    static bool vector(const Type& t) { return t.code == Code::type_vector; }
    // What the lanes are, and how many: a vector or one.
    Code lane_code(const Type& t) { return vector(t) ? type(t.of)->code : t.code; }
    bool lane_signed(const Type& t) { return vector(t) ? type(t.of)->is_signed : t.is_signed; }
    static uint32_t lanes(const Type& t) { return vector(t) ? t.count : 1; }
    bool lanes_are(const Type& t, Code code) { return lane_code(t) == code; }

    void one(Code code) {
        if (!order(code)) return;
        switch (code) {
            case Code::capability: need(count_ == 1 && operands_[0] == 1, "a capability other than Shader"); break;
            case Code::ext_inst_import: define(operands_[0], Kind::functions, 0); break;
            case Code::memory_model: need(count_ == 2 && operands_[0] == 0 && operands_[1] == 1, "another memory model"); break;
            case Code::entry_point: entry(); break;
            case Code::execution_mode: need(count_ == 2 && operands_[0] == main_, "a mode of something else than main"); break;
            case Code::name: case Code::member_name: named_.push_back(operands_[0]); break;
            case Code::decorate: decoration(); break;
            case Code::member_decorate: need(count_ == 4 && operands_[2] == uint32_t(Decoration::offset), "an unknown decoration of a member"); named_.push_back(operands_[0]); offsets_.insert(operands_[0]); break;
            case Code::type_void: case Code::type_bool: case Code::type_int: case Code::type_float: case Code::type_vector: case Code::type_image: case Code::type_sampler: case Code::type_sampled_image:
            case Code::type_array: case Code::type_struct: case Code::type_pointer: case Code::type_function: declare(code); break;
            case Code::constant: constant(); break;
            case Code::constant_composite: composite_constant(); break;
            case Code::variable: variable(); break;
            case Code::function: case Code::function_end: case Code::label: case Code::selection_merge: case Code::branch: case Code::branch_conditional: case Code::kill: case Code::return_void: flow(code); break;
            default: body(code); break;
        }
    }

    // The sections of a module follow each other.
    bool order(Code code) {
        int section = 7;
        switch (code) {
            case Code::capability: section = 0; break;
            case Code::ext_inst_import: section = 1; break;
            case Code::memory_model: section = 2; break;
            case Code::entry_point: section = 3; break;
            case Code::execution_mode: section = 4; break;
            case Code::name: case Code::member_name: section = 5; break;
            case Code::decorate: case Code::member_decorate: section = 6; break;
            case Code::function: in_functions_ = true; section = 8; break;
            default: if (in_functions_) section = 8; break;
        }
        if (section < section_) return need(false, "in the wrong section");
        section_ = section;
        return true;
    }

    void entry() {
        if (!need(count_ >= 4 && main_ == 0, "a second entry point")) return;
        main_ = operands_[1];
        size_t n = 2;
        while (n < count_ && (operands_[n] >> 24) != 0) ++n;       // the name ends in the word whose last byte is 0
        for (++n; n < count_; ++n) listed_.insert(operands_[n]);
    }

    void decoration() {
        const Id what = operands_[0];
        named_.push_back(what);
        switch (Decoration(operands_[1])) {
            case Decoration::block: blocks_.insert(what); return;
            case Decoration::array_stride: need(count_ == 3 && operands_[2] == 16, "a stride other than 16"); strides_.insert(what); return;
            case Decoration::built_in: case Decoration::location: places_.insert(what); return;
            case Decoration::binding: if (!bindings_.insert(operands_[2]).second) wrong("two at one binding"); bound_ids_.insert(what); return;
            case Decoration::descriptor_set: need(operands_[2] == 0, "a set other than 0"); sets_.insert(what); return;
            case Decoration::offset: break;
        }
        wrong("an unknown decoration");
    }

    void declare(Code code) {
        Type t;
        t.code = code;
        const Id made = operands_[0];
        switch (code) {
            case Code::type_int: need(count_ == 3 && operands_[1] == 32, "a width other than 32"); t.is_signed = operands_[2] != 0; break;
            case Code::type_float: need(count_ == 2 && operands_[1] == 32, "a width other than 32"); break;
            case Code::type_vector: {
                if (!need(count_ == 3 && operands_[2] >= 2 && operands_[2] <= 4, "a vector of an impossible size")) return;
                t.of = operands_[1];
                t.count = operands_[2];
                const Code lane = type(t.of)->code;
                need(lane == Code::type_float || lane == Code::type_int || lane == Code::type_bool, "a vector of something that is no number");
                break;
            }
            case Code::type_image: need(count_ == 8 && type(operands_[1])->code == Code::type_float && operands_[2] == 1 && operands_[4] == 0 && operands_[5] == 0 && operands_[6] == 1, "an image that is not a sampled one of two dimensions"); break;
            case Code::type_sampled_image: t.of = operands_[1]; need(count_ == 2 && type(t.of)->code == Code::type_image, "sampled, but no image"); break;
            case Code::type_array: {
                if (!need(count_ == 3, "an array without a length")) return;
                t.of = operands_[1];
                type(t.of);
                const auto length = lengths_.find(operands_[2]);
                if (!need(length != lengths_.end() && length->second > 0, "an array whose length is no constant")) return;
                t.count = length->second;
                break;
            }
            case Code::type_struct: for (uint32_t n = 1; n < count_; ++n) { type(operands_[n]); t.members.push_back(operands_[n]); } break;
            case Code::type_pointer: if (!need(count_ == 3, "a pointer to nothing")) return; t.storage = Storage(operands_[1]); t.of = operands_[2]; type(t.of); break;
            case Code::type_function: need(count_ == 2 && type(operands_[1])->code == Code::type_void, "a function with parameters or a result"); break;
            default: need(count_ == 1, "too many operands"); break;
        }
        define(made, Kind::type, 0);
        types_[made] = std::move(t);
    }

    void constant() {
        if (!need(count_ == 3, "a constant of more than one word")) return;
        const Code code = type(operands_[0])->code;
        need(code == Code::type_float || code == Code::type_int, "a constant that is no number");
        define(operands_[1], Kind::constant, operands_[0]);
        if (code == Code::type_int) lengths_[operands_[1]] = operands_[2];
    }
    void composite_constant() {
        const Type& t = *type(operands_[0]);
        if (!need(vector(t) && count_ == t.count + 2, "a composite whose parts do not fill it")) return;
        for (uint32_t n = 2; n < count_; ++n) need(type_id(operands_[n]) == t.of && known_[operands_[n]].kind == Kind::constant, "a part of another type");
        define(operands_[1], Kind::constant, operands_[0]);
    }
    void variable() {
        if (!need(count_ == 3 && !in_functions_, "a variable inside the function")) return;
        const Type& t = *type(operands_[0]);
        need(t.code == Code::type_pointer && uint32_t(t.storage) == operands_[2], "a variable whose type points somewhere else");
        define(operands_[1], Kind::variable, operands_[0]);
        variables_.push_back(operands_[1]);
    }

    void flow(Code code) {
        switch (code) {
            case Code::function: need(count_ == 4 && operands_[1] == main_ && type(operands_[0])->code == Code::type_void && type(operands_[3])->code == Code::type_function, "not the function main"); define(operands_[1], Kind::function, 0); return;
            case Code::function_end: need(!open_, "the function ends inside a block"); ended_ = true; return;
            case Code::label: need(!open_ && !ended_, "a label inside a block"); define(operands_[0], Kind::label, 0); open_ = true; return;
            case Code::selection_merge: need(open_ && merge_ == 0, "a merge outside of a block"); merge_ = operands_[0]; targets_.push_back(merge_); return;
            case Code::branch: targets_.push_back(operands_[0]); break;
            case Code::branch_conditional: need(count_ == 3 && type_of(operands_[0])->code == Code::type_bool, "a branch on something else than a truth"); need(merge_ != 0, "a branch without a merge before it"); targets_.push_back(operands_[1]); targets_.push_back(operands_[2]); break;
            default: break;
        }
        need(open_, "the end of a block that has not begun");
        need(merge_ == 0 || code == Code::branch_conditional, "a merge without a branch after it");
        open_ = false;
        merge_ = 0;
    }

    // ---- instructions with a result, and store

    void body(Code code) {
        if (!need(open_ && merge_ == 0, "an instruction outside of a block, or unknown")) return;
        if (code == Code::store) {
            const Type& pointer = *type_of(operands_[0]);
            need(count_ == 2 && pointer.code == Code::type_pointer && pointer.storage == Storage::output && pointer.of == type_id(operands_[1]), "stores one type in another, or not in an output");
            return;
        }
        if (!need(count_ >= 3, "too short")) return;
        const Id result = operands_[0];
        const Type& t = *type(result);
        const uint32_t* o = operands_ + 2;
        const uint32_t given = count_ - 2;
        auto same = [&](uint32_t n) { return given > n && type_id(o[n]) == result; };
        auto pair = [&](Code lane) {                               // a comparison: two of one type, as many lanes as the result has
            if (given != 2 || type_id(o[0]) != type_id(o[1])) return false;
            const Type& a = *type_of(o[0]);
            return lanes_are(a, lane) && lanes_are(t, Code::type_bool) && lanes(a) == lanes(t);
        };
        bool ok = false;
        switch (code) {
            case Code::f_add: case Code::f_sub: case Code::f_mul: case Code::f_div: ok = given == 2 && lanes_are(t, Code::type_float) && same(0) && same(1); break;
            case Code::f_negate: ok = given == 1 && lanes_are(t, Code::type_float) && same(0); break;
            case Code::logical_and: case Code::logical_or: ok = given == 2 && lanes_are(t, Code::type_bool) && same(0) && same(1); break;
            case Code::bitwise_and: case Code::bitwise_or: case Code::bitwise_xor: case Code::shift_left_logical: case Code::shift_right_logical: case Code::shift_right_arithmetic:
                ok = given == 2 && lanes_are(t, Code::type_int) && same(0) && same(1);
                break;
            case Code::f_ord_equal: case Code::f_unord_not_equal: case Code::f_ord_less_than: case Code::f_ord_less_than_equal: ok = pair(Code::type_float); break;
            case Code::u_less_than: ok = pair(Code::type_int) && !lane_signed(*type_of(o[0])); break;
            case Code::s_less_than: case Code::s_greater_than_equal: ok = pair(Code::type_int) && lane_signed(*type_of(o[0])); break;
            case Code::convert_f_to_u: case Code::convert_f_to_s: ok = given == 1 && lanes_are(t, Code::type_int) && lane_signed(t) == (code == Code::convert_f_to_s) && lanes_are(*type_of(o[0]), Code::type_float) && lanes(*type_of(o[0])) == lanes(t); break;
            case Code::convert_u_to_f: ok = given == 1 && lanes_are(t, Code::type_float) && lanes_are(*type_of(o[0]), Code::type_int) && !lane_signed(*type_of(o[0])) && lanes(*type_of(o[0])) == lanes(t); break;
            case Code::select: ok = given == 3 && lanes_are(*type_of(o[0]), Code::type_bool) && lanes(*type_of(o[0])) == lanes(t) && same(1) && same(2); break;
            case Code::dot: ok = given == 2 && t.code == Code::type_float && type_id(o[0]) == type_id(o[1]) && vector(*type_of(o[0])) && lanes_are(*type_of(o[0]), Code::type_float); break;
            case Code::composite_construct: ok = vector(t) && given == t.count; for (uint32_t n = 0; ok && n < given; ++n) ok = type_id(o[n]) == t.of; break;
            case Code::composite_extract: ok = given == 2 && vector(*type_of(o[0])) && o[1] < type_of(o[0])->count && type_of(o[0])->of == result; break;
            case Code::vector_shuffle: {
                if (given < 2) break;
                const Type &a = *type_of(o[0]), &b = *type_of(o[1]);
                ok = vector(t) && vector(a) && vector(b) && a.of == t.of && b.of == t.of && given == t.count + 2;
                for (uint32_t n = 2; ok && n < given; ++n) ok = o[n] < a.count + b.count;
                break;
            }
            case Code::load: ok = given == 1 && type_of(o[0])->code == Code::type_pointer && type_of(o[0])->of == result && type_of(o[0])->storage != Storage::output; break;
            case Code::access_chain: ok = chain(t, o, given); break;
            case Code::sampled_image: ok = given == 2 && t.code == Code::type_sampled_image && type_id(o[0]) == t.of && type_of(o[1])->code == Code::type_sampler; break;
            case Code::image_sample_implicit_lod: ok = given == 2 && four_floats(t) && type_of(o[0])->code == Code::type_sampled_image && two(*type_of(o[1]), Code::type_float); break;
            case Code::image_sample_explicit_lod: ok = given == 4 && four_floats(t) && type_of(o[0])->code == Code::type_sampled_image && two(*type_of(o[1]), Code::type_float) && o[2] == kImageOperandLod && type_of(o[3])->code == Code::type_float; break;
            case Code::image_fetch: ok = given == 4 && four_floats(t) && type_of(o[0])->code == Code::type_image && two(*type_of(o[1]), Code::type_int) && o[2] == kImageOperandLod && type_of(o[3])->code == Code::type_int; break;
            case Code::ext_inst: ok = function(t, o, given) && same(2) && (given == 3 || same(3)); break;
            default: wrong("unknown"); return;
        }
        need(ok, "the types do not agree");
        define(operands_[1], Kind::value, result);
    }
    bool four_floats(const Type& t) { return vector(t) && t.count == 4 && lanes_are(t, Code::type_float); }
    bool two(const Type& t, Code lane) { return vector(t) && t.count == 2 && lanes_are(t, lane); }

    // Of a block: member 0, and an element of its array by a constant that lies inside.
    bool chain(const Type& t, const uint32_t* o, uint32_t given) {
        const Type& base = *type_of(o[0]);
        if (given != 3 || base.code != Code::type_pointer || t.code != Code::type_pointer || t.storage != base.storage) return false;
        const Type& all = *type(base.of);
        const auto member = lengths_.find(o[1]), element = lengths_.find(o[2]);
        if (all.code != Code::type_struct || member == lengths_.end() || element == lengths_.end() || member->second >= all.members.size()) return false;
        const Type& array = *type(all.members[member->second]);
        return array.code == Code::type_array && element->second < array.count && array.of == t.of;
    }
    bool function(const Type& t, const uint32_t* o, uint32_t given) {
        const auto set = known_.find(o[0]);
        if (given < 3 || set == known_.end() || set->second.kind != Kind::functions) return false;
        switch (Function(o[1])) {
            case Function::round_even: case Function::absolute: case Function::floor: case Function::exp2: case Function::log2: case Function::sqrt: return given == 3 && lanes_are(t, Code::type_float);
            case Function::n_min: case Function::n_max: return given == 4 && lanes_are(t, Code::type_float);
            case Function::s_min: case Function::s_max: return given == 4 && lanes_are(t, Code::type_int) && lane_signed(t);
        }
        return false;
    }

    // What can be said only at the end.
    void whole() {
        at_ = 5;
        need(ended_ && !open_, "the function has no end");
        for (Id id : named_) need(known_.count(id) != 0, "a name or a decoration of something that is not there");
        for (Id id : targets_) need(known_.count(id) != 0 && known_[id].kind == Kind::label, "a branch to nowhere");
        for (Id id : listed_) need(known_.count(id) != 0 && known_[id].kind == Kind::variable, "the entry point lists something that is no variable");
        for (Id id : variables_) {
            const Type& pointer = *type(known_[id].type);
            const bool passes = pointer.storage == Storage::input || pointer.storage == Storage::output;
            need(passes == (listed_.count(id) != 0), "an input or an output that the entry point does not list");
            if (passes) need(places_.count(id) != 0, "an input or an output without a place");
            else need(bound_ids_.count(id) != 0 && sets_.count(id) != 0, "a resource without a binding");
            if (pointer.storage != Storage::uniform) continue;
            const Type& all = *type(pointer.of);
            need(all.code == Code::type_struct && blocks_.count(pointer.of) != 0 && offsets_.count(pointer.of) != 0, "a uniform that is no block");
            for (Id member : all.members) need(type(member)->code == Code::type_array && strides_.count(member) != 0, "a block with something else than an array in it");
        }
    }

    const Words& words_;
    size_t at_ = 0;
    const uint32_t* operands_ = nullptr;
    uint32_t count_ = 0, bound_ = 0;
    std::string found_;
    int section_ = 0;
    bool in_functions_ = false, open_ = false, ended_ = false;
    Id main_ = 0, merge_ = 0;
    std::map<Id, Entry> known_;
    std::map<Id, Type> types_;
    std::map<Id, uint32_t> lengths_;                           // the constants that are whole numbers
    std::vector<Id> named_, targets_, variables_;
    std::set<Id> listed_, blocks_, offsets_, strides_, places_, bound_ids_, sets_;
    std::set<uint32_t> bindings_;
    const Type nothing_{};
};

}  // namespace

std::string check(const Words& module) { return Checker(module).run(); }

}  // namespace nue::legacy::raster::spirv
