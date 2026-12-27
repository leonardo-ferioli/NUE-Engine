#include "passes/registers.hpp"

#include <fmt/format.h>

namespace nue::legacy::ppc::tool::passes {
namespace {

// One bit of a variable that has several: the fields it stands for.
std::string part(const std::string& to, const std::string& from, uint32_t bit) {
    if (bit == kXerSo) return fmt::format("{0}.so = {1}.so; {0}.ov = {1}.ov; {0}.count = {1}.count; ", to, from);
    if (bit == kXerCa) return fmt::format("{}.ca = {}.ca; ", to, from);
    return fmt::format("{0}.{2} = {1}.{2}; ", to, from, bit >= kHalf ? "ps1" : "f64");
}
std::string copy(const std::string& to, const std::string& from, const Regs& whole, const Regs& wanted) {
    if (wanted.holds(whole)) return fmt::format("{} = {}; ", to, from);
    std::string text;
    each(whole & wanted, [&](uint32_t bit) { text += part(to, from, bit); });
    return text;
}
}  // namespace

Abi abi(const Profile& cpu) {
    Abi a;
    const auto both = [&](uint32_t first, uint32_t last) { return cpu.paired ? range(kFpr + first, kFpr + last) | range(kHalf + first, kHalf + last) : range(kFpr + first, kFpr + last); };
    const Regs vectors = cpu.altivec ? range(kVr, kVr + 31) : Regs{};
    a.all = (range(kGpr, kGpr + 31) - one(1) - one(2) - one(13)) | both(0, 31) | vectors | range(kCr, kCr + 7) | one(kXerSo) | one(kXerCa) | one(kCtr);
    a.kept = range(kGpr + 14, kGpr + 31) | both(14, 31) | range(kCr + 2, kCr + 4);
    if (cpu.altivec) a.kept |= range(kVr + cpu.first_saved_vr, kVr + 31);
    a.arguments = range(kGpr + 3, kGpr + 11) | both(1, cpu.altivec ? 13 : 8) | one(kCr + 1);                    // r11: the environment of a function pointer
    a.results = one(kGpr + 3) | one(kGpr + 4) | both(1, cpu.altivec ? 2 : 1);
    if (cpu.altivec) { a.arguments |= range(kVr + 2, kVr + 13); a.results |= one(kVr + 2); }
    return a;
}

Regs chosen(const Unit& unit) {
    const Options& o = unit.options;
    const Abi a = abi(*unit.cpu);
    const Regs flags = range(kCr, kCr + 7), numbers = a.all - flags - one(kXerSo) - one(kXerCa) - one(kCtr);
    Regs s;
    if (o.volatile_as_local) s |= numbers - a.kept;
    if (o.non_volatile_as_local) s |= numbers & a.kept;
    if (o.cr_as_local) s |= flags;
    if (o.xer_as_local) s |= one(kXerSo) | one(kXerCa);
    if (o.ctr_as_local) s |= one(kCtr);
    return s;
}

std::string copies(const Profile& cpu, const Regs& set, std::string_view to, std::string_view from) {
    std::string text;
    variables(cpu, set, [&](const char*, const std::string& name, const Regs& whole) { text += copy(std::string(to) + name, std::string(from) + name, whole, set); });
    return text;
}

std::string declarations(const Profile& cpu, const Regs& set, const Regs& loaded) {
    std::string text;
    variables(cpu, set, [&](const char* type, const std::string& name, const Regs& whole) {
        if (loaded.holds(whole)) text += fmt::format("\t[[maybe_unused]] {0} {1} = ctx.{1};\n", type, name);
        else text += fmt::format("\t[[maybe_unused]] {} {}{{}};\n", type, name);
        if (!loaded.holds(whole) && (loaded & whole).any()) text += "\t" + copy(name, "ctx." + name, whole, loaded) + "\n";
    });
    return text;
}

std::string names(const Profile& cpu, const Regs& set) {
    std::string text;
    variables(cpu, set, [&](const char*, const std::string& name, const Regs&) { text += (text.empty() ? "" : " ") + name; });
    if (set.has(kLr)) text += text.empty() ? "lr" : " lr";
    return text;
}

}  // namespace nue::legacy::ppc::tool::passes
