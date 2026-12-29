#include "writer.hpp"

#include <cstring>
#include <utility>

namespace nue::legacy::raster::spirv {

Writer::Writer() { functions_ = id(); }

void Writer::put(Words& to, Code code, const uint32_t* operands, size_t count) {
    to.push_back(uint32_t(count + 1) << 16 | uint32_t(code));
    to.insert(to.end(), operands, operands + count);
}

// Text is packed four bytes to a word, the first in the low ones, and always ends in at least one zero byte.
void Writer::put_text(Words& to, Code code, std::initializer_list<uint32_t> first, std::string_view text, const std::vector<uint32_t>& last) {
    Words operands(first);
    const size_t start = operands.size();
    operands.resize(start + text.size() / 4 + 1);
    for (size_t n = 0; n < text.size(); ++n) operands[start + n / 4] |= uint32_t(uint8_t(text[n])) << (8 * (n % 4));
    operands.insert(operands.end(), last.begin(), last.end());
    put(to, code, operands.data(), operands.size());
}

// Types have their result first, constants their type and then the result.
Id Writer::declared(Code code, Id type, const uint32_t* operands, size_t count) {
    Words key = {uint32_t(code), type};
    key.insert(key.end(), operands, operands + count);
    const auto [it, fresh] = known_.try_emplace(std::move(key), 0);
    if (!fresh) return it->second;
    it->second = id();
    Words all;
    if (type) all.push_back(type);
    all.push_back(it->second);
    all.insert(all.end(), operands, operands + count);
    put(globals_, code, all.data(), all.size());
    return it->second;
}

Id Writer::real(float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    return declared(Code::constant, type_float(), &bits, 1);
}
Id Writer::reals(float x, float y, float z, float w) {
    const uint32_t parts[4] = {real(x), real(y), real(z), real(w)};
    return declared(Code::constant_composite, type_floats(4), parts, 4);
}
Id Writer::reals(float all, uint32_t count) {
    if (count == 1) return real(all);
    const uint32_t one = real(all), parts[4] = {one, one, one, one};
    return declared(Code::constant_composite, type_floats(count), parts, count);
}
Id Writer::uint_value(uint32_t v) { return declared(Code::constant, type_uints(1), &v, 1); }
Id Writer::uint_values(uint32_t v, uint32_t count) {
    if (count == 1) return uint_value(v);
    const uint32_t one = uint_value(v), parts[4] = {one, one, one, one};
    return declared(Code::constant_composite, type_uints(count), parts, count);
}
Id Writer::int_value(int32_t v) {
    const uint32_t bits = uint32_t(v);
    return declared(Code::constant, type_ints(1), &bits, 1);
}

Id Writer::variable(Storage storage, Id type, std::string_view text) {
    const Id pointer = type_pointer(storage, type), made = id();
    const uint32_t operands[] = {pointer, made, uint32_t(storage)};
    put(globals_, Code::variable, operands, 3);
    name(made, text);
    if (storage == Storage::input || storage == Storage::output) interface_.push_back(made);
    return made;
}
Id Writer::built_in(Storage storage, Id type, BuiltIn what, std::string_view text) {
    const Id made = variable(storage, type, text);
    decorate(made, Decoration::built_in, {uint32_t(what)});
    return made;
}
Id Writer::located(Storage storage, Id type, uint32_t location, std::string_view text) {
    const Id made = variable(storage, type, text);
    decorate(made, Decoration::location, {location});
    return made;
}

Id Writer::block(uint32_t binding, uint32_t count, std::string_view text) {
    const Id array = type(Code::type_array, {type_floats(4), uint_value(count)}), all = type(Code::type_struct, {array});
    decorate(array, Decoration::array_stride, {16});
    decorate(all, Decoration::block);
    const uint32_t offset[] = {all, 0, uint32_t(Decoration::offset), 0};
    put(decorations_, Code::member_decorate, offset, 4);
    name(all, text);
    put_text(names_, Code::member_name, {all, 0}, text);
    const Id made = variable(Storage::uniform, all, "block");
    decorate(made, Decoration::descriptor_set, {0});
    decorate(made, Decoration::binding, {binding});
    return made;
}
Id Writer::block_vector(Id block, uint32_t index) {
    const Id place = value(Code::access_chain, type_pointer(Storage::uniform, type_floats(4)), {block, int_value(0), int_value(int32_t(index))});
    return load(type_floats(4), place);
}

void Writer::name(Id what, std::string_view text) { put_text(names_, Code::name, {what}, text); }
void Writer::decorate(Id what, Decoration decoration, std::initializer_list<uint32_t> operands) {
    Words all = {what, uint32_t(decoration)};
    all.insert(all.end(), operands);
    put(decorations_, Code::decorate, all.data(), all.size());
}

Id Writer::value(Code code, Id type, const std::vector<uint32_t>& operands) {
    const Id made = id();
    Words all = {type, made};
    all.insert(all.end(), operands.begin(), operands.end());
    put(body_, code, all.data(), all.size());
    return made;
}
Id Writer::value(Code code, Id type, std::initializer_list<uint32_t> operands) { return value(code, type, std::vector<uint32_t>(operands)); }
Id Writer::call(Function function, Id type, std::initializer_list<uint32_t> operands) {
    std::vector<uint32_t> all = {functions_, uint32_t(function)};
    all.insert(all.end(), operands);
    return value(Code::ext_inst, type, all);
}
void Writer::act(Code code, std::initializer_list<uint32_t> operands) { put(body_, code, operands.begin(), operands.size()); }

Words Writer::finish(Model model, std::initializer_list<Mode> modes) {
    act(Code::return_void, {});
    act(Code::function_end, {});
    const Id nothing = type(Code::type_void, {}), signature = type(Code::type_function, {nothing}), main = id(), first = id();

    Words all = {kMagic, kVersion, 0, 0, 0};
    auto one = [&](Code code, std::initializer_list<uint32_t> operands) { put(all, code, operands.begin(), operands.size()); };
    one(Code::capability, {1});                                // Shader
    put_text(all, Code::ext_inst_import, {functions_}, "GLSL.std.450");
    one(Code::memory_model, {0, 1});                           // Logical, GLSL450
    put_text(all, Code::entry_point, {uint32_t(model), main}, "main", interface_);
    for (Mode mode : modes) one(Code::execution_mode, {main, uint32_t(mode)});
    name(main, "main");
    all.insert(all.end(), names_.begin(), names_.end());
    all.insert(all.end(), decorations_.begin(), decorations_.end());
    all.insert(all.end(), globals_.begin(), globals_.end());
    one(Code::function, {nothing, main, 0, signature});
    one(Code::label, {first});
    all.insert(all.end(), body_.begin(), body_.end());
    all[3] = next_;                                            // every id is below this
    return all;
}

}  // namespace nue::legacy::raster::spirv
