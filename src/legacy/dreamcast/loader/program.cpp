// Programs out of bytes: what needs neither a disc nor its file system.
#include "nue_legacy/dreamcast/loader/program.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

namespace nue::legacy::dreamcast {
namespace {

constexpr uint32_t kProgramRoom = kStackTop - kProgram;

std::string hexadecimal(uint64_t v, int digits) {
    char text[24];
    std::snprintf(text, sizeof text, "%0*llX", digits, static_cast<unsigned long long>(v));
    return text;
}

// The address of main memory in the view that programs run in. False for anything else: other memory, the cache, the translated view of the MMU.
bool in_memory(uint32_t address, uint32_t* out) {
    if (address >> 29 > 5 || (address & 0x1C000000) != 0x0C000000) return false;
    *out = kRam | (address & (kRamBytes - 1));
    return true;
}

// Whether the code of the translation is the one in the boot file. A section of the program that the boot file does not hold is somebody else's to compare.
bool same_code(const sh::CodeModule& module, const std::vector<uint8_t>& bytes, std::string* error) {
    for (uint32_t i = 0; i < module.section_count; ++i) {
        const sh::CodeSection& s = module.sections[i];
        if (!s.resident || s.address < kProgram || s.address - kProgram >= bytes.size()) continue;
        const uint32_t offset = s.address - kProgram;
        bool same = s.size <= bytes.size() - offset;
        for (uint32_t r = 0; r < s.checked_count; ++r) same = same && s.checked[r].offset <= s.size && s.checked[r].size <= s.size - s.checked[r].offset;
        if (same && sh::code_hash(bytes.data() + offset, s.size, s.checked, s.checked_count) == s.hash) continue;
        *error = std::string("the program of this disc is not the one that was translated: the code of ") + s.name + " is different";
        return false;
    }
    return true;
}

}  // namespace

sh::Program make_program(const std::string& name, const std::string& boot_name, std::vector<uint8_t> boot_file) {
    sh::Program program;
    program.profile = sh::Profile::sh4;
    program.name = name;
    program.entry = kProgram;
    sh::ProgramSection section;
    section.name = boot_name;
    section.address = kProgram;
    section.bytes = std::move(boot_file);
    section.resident = true;
    program.sections.push_back(std::move(section));
    return program;
}

bool add_file(sh::Program* program, const ProgramFile& file, const std::vector<uint8_t>& contents, std::string* error) {
    const auto fail = [&](const std::string& message) { if (error) *error = file.name + ": " + message; return false; };
    sh::ProgramSection section;
    if (!in_memory(file.address, &section.address)) return fail("0x" + hexadecimal(file.address, 8) + " is not an address of main memory");
    if (file.code && section.address % 2) return fail("code does not begin at an odd address");
    if (file.offset >= contents.size() || file.size > contents.size() - file.offset) return fail("the file has " + std::to_string(contents.size()) + " bytes, fewer than the part that is wanted");
    const size_t size = file.size ? file.size : contents.size() - file.offset;
    if (size > kRamBytes - (section.address - kRam)) return fail("it does not fit in main memory at 0x" + hexadecimal(section.address, 8));
    section.name = file.section.empty() ? file.name.substr(file.name.find_last_of("/\\") + 1) : file.section;
    section.code = file.code;
    section.resident = file.resident;
    for (const sh::ProgramSection& other : program->sections) {
        if (other.name == section.name) return fail("the program has a section " + section.name + " already: the project has to give this one another name");
        if (other.resident && section.resident && other.address < section.address + size && section.address < other.address + other.bytes.size()) return fail("it is to stay in the same memory as " + other.name + ", which stays as well");
    }
    section.bytes.assign(contents.begin() + std::ptrdiff_t(file.offset), contents.begin() + std::ptrdiff_t(file.offset + size));
    program->sections.push_back(std::move(section));
    return true;
}

bool load(GdDisc& disc, const BootFile& file, uint8_t* memory, const LoadCheck& check, Loaded* out, std::string* error) {
    const auto fail = [&](const std::string& message) { if (error) *error = message; return false; };
    if (file.bytes.empty()) return fail("the boot file is empty");
    if (file.bytes.size() > kProgramRoom) return fail("the boot file is longer than the memory behind its address");
    if (check.hash && check.hash != file.hash)
        return fail("the program of this disc is not the one that was translated: its hash is " + hexadecimal(file.hash, 16) + " and the translation's " + hexadecimal(check.hash, 16));
    std::string different;
    if (check.module && !same_code(*check.module, file.bytes, &different)) return fail(different);

    std::vector<uint8_t> area(size_t(kBootSectors) * disc::kDataBytes);
    for (uint32_t i = 0; i < kBootSectors; ++i)
        if (!disc.read_data(disc.boot_area() + i, area.data() + size_t(i) * disc::kDataBytes)) return fail("sector " + std::to_string(i) + " of the boot area cannot be read");
    Loaded loaded;
    std::string wrong;
    if (!parse_boot_info(area.data(), area.size(), &loaded.info, &wrong)) return fail(wrong);
    loaded.entry = kProgram;
    loaded.bytes = uint32_t(file.bytes.size());
    loaded.hash = file.hash;
    static_assert(kSystemArea + kBootSectors * disc::kDataBytes == kProgram);
    std::memcpy(memory + (kSystemArea - kRam), area.data(), area.size());
    std::memcpy(memory + (kProgram - kRam), file.bytes.data(), file.bytes.size());
    if (out) *out = loaded;
    return true;
}

bool load(const sh::Program& program, uint8_t* memory, std::string* error) {
    const auto fail = [&](const std::string& message) { if (error) *error = message; return false; };
    if (program.profile != sh::Profile::sh4) return fail("the program is not one for the processor of the Dreamcast");
    uint32_t address = 0;
    bool any = false;
    for (const sh::ProgramSection& s : program.sections) {
        if (!s.resident) continue;
        if (!in_memory(s.address, &address) || s.bytes.size() > kRamBytes - (address - kRam)) return fail("the section " + s.name + " is not in main memory");
        any = true;
    }
    if (!any) return fail("the program has no section that is there from the start");
    for (const sh::ProgramSection& s : program.sections)
        if (s.resident && !s.bytes.empty() && in_memory(s.address, &address)) std::memcpy(memory + (address - kRam), s.bytes.data(), s.bytes.size());
    return true;
}

}  // namespace nue::legacy::dreamcast
