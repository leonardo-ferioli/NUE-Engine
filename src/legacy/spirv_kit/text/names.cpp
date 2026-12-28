#include "text/names.hpp"

#include "isa/opcodes.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace nue::legacy::spirv::text {
namespace {

constexpr size_t kLongest = 60;                               // of a name: types that are made of others would grow with each

std::string hex(uint32_t v) {
    char s[16];
    std::snprintf(s, sizeof s, "0x%08x", unsigned(v));
    return s;
}

bool is_letter_or_digit(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }

// What may follow a %: other signs would end the name.
std::string as_name(const std::string& text) {
    std::string s;
    for (const char c : text) s += is_letter_or_digit(c) ? c : '_';
    if (!s.empty() && s[0] >= '0' && s[0] <= '9') s.insert(0, "_");      // %12 is the id 12
    return s;
}

// The same of a number: %float_n0_25, %float_1e10.
std::string number_name(const std::string& type, const std::string& value) {
    std::string s = type + "_";
    for (const char c : value) if (c != '+') s += c == '-' ? 'n' : c;
    return as_name(s);
}

std::string table_name(char kind, uint32_t value) {
    const char* name = isa::name_of(kind, value);
    return name ? name : std::to_string(value);
}

}  // namespace

std::string float_text(uint32_t bits) {
    const float v = std::bit_cast<float>(bits);
    if (std::isnan(v)) return "nan(" + hex(bits) + ")";
    if (std::isinf(v)) return v < 0 ? "-inf" : "inf";
    char s[40];
    for (int digits = 1; digits <= 9; ++digits) {
        std::snprintf(s, sizeof s, "%.*g", digits, double(v));
        if (std::bit_cast<uint32_t>(std::strtof(s, nullptr)) == bits) break;
    }
    return s;
}

std::string Names::plain(Id id) const {
    const auto it = names_.find(id);
    return it == names_.end() ? std::to_string(id) : it->second;
}

void Names::give(Id id, std::string name) {
    if (name.empty() || names_.contains(id)) return;
    if (name.size() > kLongest) name = name.substr(0, kLongest) + "_" + std::to_string(id);
    if (!taken_.insert(name).second) {
        name += "_" + std::to_string(id);
        taken_.insert(name);
    }
    names_.emplace(id, std::move(name));
}

std::string Names::number(Id type, std::span<const uint32_t> words) const {
    const auto it = numbers_.find(type);
    if (words.size() == 1 && (it == numbers_.end() || it->second.bits <= 32)) {
        if (it == numbers_.end()) return hex(words[0]);
        if (it->second.is_float) return it->second.bits == 32 ? float_text(words[0]) : hex(words[0]);
        return it->second.is_signed ? std::to_string(int32_t(words[0])) : std::to_string(words[0]);
    }
    std::string s;
    for (const uint32_t w : words) s += (s.empty() ? "" : " ") + hex(w);
    return s;
}

void Names::name_type(uint32_t op, Id id, std::span<const uint32_t> args) {
    const auto with_bits = [](const char* usual, uint32_t bits) { return std::string(usual) + (bits == 32 ? "" : std::to_string(bits)); };
    switch (op) {
        case OpTypeVoid: give(id, "void"); break;
        case OpTypeBool: give(id, "bool"); break;
        case OpTypeInt: numbers_[id] = {false, args[1] != 0, args[0]}; give(id, with_bits(args[1] ? "int" : "uint", args[0])); break;
        case OpTypeFloat: numbers_[id] = {true, true, args[0]}; give(id, with_bits("float", args[0])); break;
        case OpTypeVector: give(id, "v" + std::to_string(args[1]) + plain(args[0])); break;
        case OpTypeMatrix: give(id, "mat" + std::to_string(args[1]) + plain(args[0])); break;
        case OpTypeImage:
            give(id, std::string(args[5] == 2 ? "storage_" : "") + "image_" + table_name('d', args[1]) + (args[3] ? "_array" : "") + (args[4] ? "_ms" : "") + "_" + plain(args[0]));
            break;
        case OpTypeSampler: give(id, "sampler"); break;
        case OpTypeSampledImage: give(id, "sampled_" + plain(args[0])); break;
        case OpTypeArray: {
            const auto length = lengths_.find(args[1]);
            give(id, "arr_" + plain(args[0]) + "_" + (length == lengths_.end() ? plain(args[1]) : length->second));
            break;
        }
        case OpTypeRuntimeArray: give(id, "arr_" + plain(args[0])); break;
        case OpTypeStruct: give(id, "struct_" + std::to_string(id)); break;
        case OpTypePointer: give(id, "ptr_" + table_name('S', args[0]) + "_" + plain(args[1])); break;
        case OpTypeFunction: {
            std::string name = "fn_" + plain(args[0]);
            for (const uint32_t parameter : args.subspan(1)) name += "_" + plain(parameter);
            give(id, name);
            break;
        }
        default: break;
    }
}

// The caller only comes with instructions whose operands are all there.
void Names::learn(uint32_t op, Id type, Id result, std::span<const uint32_t> args) {
    switch (op) {
        case OpName: give(args[0], as_name(isa::read_text(args.subspan(1)))); break;
        case OpExtInstImport:
            if (isa::read_text(args) == "GLSL.std.450") { glsl_ = result; give(result, "glsl"); }
            break;
        case OpConstantTrue: give(result, "true"); break;
        case OpConstantFalse: give(result, "false"); break;
        case OpConstantNull: give(result, "null_" + plain(type)); break;
        case OpConstant: {
            const std::string value = number(type, args);
            lengths_[result] = value;
            give(result, number_name(plain(type), value));
            break;
        }
        default:
            if (op >= OpTypeVoid && op <= OpTypeFunction) name_type(op, result, args);
            break;
    }
}

}  // namespace nue::legacy::spirv::text
