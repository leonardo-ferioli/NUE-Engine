// The files (output.h).
#include "output.h"
#include "../analyse/uses.h"
#include "locals.h"

#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <thread>
#include <unordered_map>
#include <utility>

namespace nue::x64recomp {

bool write_if_changed(const std::string& path, const std::string& content, std::string& error) {
    {
        std::ifstream old(path, std::ios::binary);
        if (old && std::string(std::istreambuf_iterator<char>(old), {}) == content) return true;
    }
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
    f.close();
    if (!f) { error = "cannot write " + path; return false; }
    return true;
}

bool write_code(const Program& program, std::vector<std::string>& problems, std::string& error) {
    const std::string& name = program.image.name;
    std::error_code failed;
    std::filesystem::create_directories(program.config.out_dir, failed);
    const std::string folder = program.config.out_dir + "/";
    const char* note = "// Written by nue_x64_recomp. Do not edit: run it again.\n";

    std::vector<const Function*> functions;
    for (const auto& [rva, f] : program.functions) if (f.host_symbol.empty()) functions.push_back(&f);
    std::vector<Output> texts(functions.size());
    std::optional<CalleeChanges> changes;
    if (program.config.registers_in_locals) changes.emplace(program);
    std::atomic<size_t> next{0};
    const auto work = [&] {
        for (size_t i; (i = next.fetch_add(1)) < functions.size();) emit_function(program, *functions[i], changes ? &*changes : nullptr, texts[i]);
    };
    std::vector<std::thread> helpers;
    for (unsigned i = 1; i < std::min<size_t>(program.config.jobs, functions.size()); ++i) helpers.emplace_back(work);
    work();
    for (std::thread& t : helpers) t.join();
    for (const Output& o : texts) problems.insert(problems.end(), o.problems.begin(), o.problems.end());

    std::string header = std::string(note) + "#pragma once\n#include \"x64_context.h\"\n\nextern uint64_t " + name + "_image;                // where the image is; the loader writes it\n"
                       + "extern const X64Entry " + name + "_functions[];\nextern const uint32_t " + name + "_function_count;\nextern const X64Module " + name + "_module;\n\n";
    std::string table = std::string(note) + "#include \"" + name + ".h\"\n\nuint64_t " + name + "_image = 0;\nextern const X64Entry " + name + "_functions[] = {\n";
    for (const auto& [rva, f] : program.functions) {
        const std::string symbol = program.symbol(rva);
        header += "X64_EXTERN_FUNC(" + symbol + ");\n";
        char line[64];
        std::snprintf(line, sizeof line, "    {0x%" PRIx64 ", &", rva);
        table += line + symbol + "},\n";
    }
    if (program.functions.empty()) table += "    {0, nullptr},\n";
    table += "};\nextern const uint32_t " + name + "_function_count = " + std::to_string(program.functions.size()) + ";\n"
           + "extern const X64Module " + name + "_module = {" + name + "_functions, &" + name + "_function_count, &" + name + "_image, \"" + name + "\"};\n";
    if (!write_if_changed(folder + name + ".h", header, error) || !write_if_changed(folder + name + "_table.cpp", table, error)) return false;

    std::string list = name + "_table.cpp\n";
    unsigned files = 0;
    for (size_t i = 0; i < functions.size() || files == 0;) {
        std::string text = std::string(note) + "#include \"" + name + ".h\"\n";
        const uint64_t part = i < functions.size() ? functions[i]->rva / program.config.chunk_bytes : 0;
        for (; i < functions.size() && functions[i]->rva / program.config.chunk_bytes == part; ++i) { text += "\n"; text += texts[i].text; }
        char file[32];
        std::snprintf(file, sizeof file, "_%04u.cpp", files++);
        if (!write_if_changed(folder + name + file, text, error)) return false;
        list += name + file + "\n";
    }
    // files of an earlier run that had more of them would still be compiled by a build that takes what it finds
    for (unsigned i = files;; ++i) {
        char file[32];
        std::snprintf(file, sizeof file, "_%04u.cpp", i);
        if (!std::filesystem::remove(folder + name + file, failed)) break;
    }
    return write_if_changed(folder + name + "_files.txt", list, error);
}

// ---- what the functions have to know of each other before one is written (locals.h)

namespace {

constexpr uint64_t kRbp = 1u << 5, kVectorRegisters = 0xFFFF0000;

struct Facts {
    uint64_t written = 0, saved = 0, restored = 0;       // of the registers a function has to give back
    bool mode = false;
    std::vector<std::pair<size_t, bool>> uses;           // functions of the image; true: a jump, in whose place that one returns
};

Facts facts_of(const Program& program, const Function& f, const std::unordered_map<uint64_t, size_t>& places) {
    Facts facts;
    const uint64_t kept = kept_by(program.image.abi);
    Decoded d;
    for (const Step& s : f.steps) {
        if (!decode(program.image, s.rva, d)) continue;
        uint64_t written = 0;
        for (unsigned i = 0; i < d.info.operand_count; ++i) if (d.operands[i].actions & ZYDIS_OPERAND_ACTION_MASK_WRITE) written |= register_of(d.operands[i]);
        // A register on its way to memory or back whole; whether to its place in the frame does not matter as long as nothing was written to it before.
        const auto whole = [&](unsigned i) -> uint64_t {
            const uint64_t r = i < d.info.operand_count ? register_of(d.operands[i]) : 0;
            return r != 0 && d.operands[i].size >= ((r & kVectorRegisters) != 0 ? 128 : 64) ? r : 0;
        };
        const auto memory = [&](unsigned i) { return i < d.info.operand_count && d.operands[i].type == ZYDIS_OPERAND_TYPE_MEMORY; };
        switch (d.info.mnemonic) {
        case ZYDIS_MNEMONIC_PUSH: facts.saved |= whole(0) & ~facts.written; break;
        case ZYDIS_MNEMONIC_POP: facts.restored |= whole(0); break;
        case ZYDIS_MNEMONIC_ENTER: facts.saved |= kRbp & ~facts.written; break;
        case ZYDIS_MNEMONIC_LEAVE: facts.restored |= kRbp; break;
        case ZYDIS_MNEMONIC_MOV:
        case ZYDIS_MNEMONIC_MOVAPS: case ZYDIS_MNEMONIC_MOVUPS: case ZYDIS_MNEMONIC_MOVAPD: case ZYDIS_MNEMONIC_MOVUPD: case ZYDIS_MNEMONIC_MOVDQA:
        case ZYDIS_MNEMONIC_MOVDQU: case ZYDIS_MNEMONIC_VMOVAPS: case ZYDIS_MNEMONIC_VMOVUPS: case ZYDIS_MNEMONIC_VMOVAPD: case ZYDIS_MNEMONIC_VMOVUPD:
        case ZYDIS_MNEMONIC_VMOVDQA: case ZYDIS_MNEMONIC_VMOVDQU:
            if (memory(0)) facts.saved |= whole(1) & ~facts.written;
            if (memory(1)) facts.restored |= whole(0);
            break;
        case ZYDIS_MNEMONIC_LDMXCSR: case ZYDIS_MNEMONIC_VLDMXCSR: case ZYDIS_MNEMONIC_FXRSTOR: case ZYDIS_MNEMONIC_FXRSTOR64: case ZYDIS_MNEMONIC_XRSTOR:
        case ZYDIS_MNEMONIC_XRSTOR64: case ZYDIS_MNEMONIC_SYSCALL: facts.mode = true; break;
        default: break;
        }
        facts.written |= written & kept;
        if (s.flow == Flow::CallIndirect || s.flow == Flow::TailIndirect) facts.mode = true;            // whoever that is
    }
    each_use(f, [&](uint64_t rva, const Step& s) {
        const Function* g = program.function_at(rva);
        if (!g || !g->host_symbol.empty()) facts.mode = true;
        else facts.uses.push_back({places.at(rva), s.flow != Flow::Call});
    });
    return facts;
}

}  // namespace

CalleeChanges::CalleeChanges(const Program& program) {
    std::vector<const Function*> functions;
    std::unordered_map<uint64_t, size_t> places;
    for (const auto& [rva, f] : program.functions) { places.emplace(rva, functions.size()); functions.push_back(&f); }
    std::vector<Facts> facts(functions.size());
    std::atomic<size_t> next{0};
    const auto work = [&] { for (size_t i; (i = next.fetch_add(1)) < functions.size();) facts[i] = facts_of(program, *functions[i], places); };
    std::vector<std::thread> helpers;
    for (unsigned i = 1; i < std::min<size_t>(program.config.jobs, functions.size()); ++i) helpers.emplace_back(work);
    work();
    for (std::thread& t : helpers) t.join();

    // A part of a function that a compiler moved away restores what the function saved: it gives back registers that it never saved itself.
    const auto gives_back = [&](size_t i) { return facts[i].restored & ~facts[i].saved; };
    std::vector<uint64_t> changed(functions.size());
    for (size_t i = 0; i < functions.size(); ++i) {
        for (const auto& [used, jump] : facts[i].uses) if (jump) facts[i].restored |= gives_back(used) & facts[i].saved;
        changed[i] = (facts[i].written & ~(facts[i].saved & facts[i].restored)) | (facts[i].mode ? kMode : 0);
    }
    for (bool again = true; again;) {
        again = false;
        for (size_t i = functions.size(); i-- != 0;) {
            uint64_t all = changed[i];
            for (const auto& [used, jump] : facts[i].uses) all |= changed[used] & ~(facts[i].saved & (jump ? gives_back(used) : facts[i].restored));
            again = again || all != changed[i];
            changed[i] = all;
        }
    }
    for (size_t i = 0; i < functions.size(); ++i) if (changed[i]) changed_.emplace(functions[i]->rva, changed[i]);
}

}  // namespace nue::x64recomp
