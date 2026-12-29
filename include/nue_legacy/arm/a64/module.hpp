// What the recompiler writes about a 64-bit module, `extern const A64Module <name>_module;`, and the table that finds the function of an address.
#pragma once
#include "nue_legacy/arm/a64/context.h"
#include "nue_legacy/arm/program.hpp"

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::arm {

inline constexpr uint32_t kA64CodeVersion = 1;

struct A64Entry { uint32_t offset; A64Function function; };                 // from the start of the image, sorted
struct A64ResumePoint { uint32_t offset, function; };                       // a place in the middle of the function that begins at `function`: sorted by offset

struct A64Module {
    uint32_t version;                   // kA64CodeVersion
    const char* name;                   // Program::name
    uint64_t code_hash;                 // code_hash() of the program
    const uint8_t* id;                  // Program::id: the build id of an NSO or NRO
    uint32_t id_bytes;
    uint32_t image_bytes;
    const A64Entry* entries;
    uint32_t entry_count;
    const A64ResumePoint* resume_points;
    uint32_t resume_count;
    uint64_t* image;                    // <name>_image, which the generated code adds to every address of its module: the loader writes it before any of it runs
};

// The functions of a process: those of its modules, each where the loader put it, and those that the host gives it.
//
// Any thread may ask at any time: find(), resume_point() and module_at() take no lock and wait for nobody, also while another thread attaches, detaches or sets something.
// They answer as things were before that or as they are after it, never a mixture. What detach() cannot see to is a thread that is still in the code of the module, or on
// its way there with an answer from before: as on the console, whoever unloads a module knows that nobody uses it.
//
// Each thread keeps the answers of find() that it had last, until anything here changes: all host functions belong into the table before the guest starts.
//
// One module is at one address at a time, in the whole program: its code has one <name>_image.
class A64Code {
public:
    A64Code();
    ~A64Code();
    A64Code(const A64Code&) = delete;
    A64Code& operator=(const A64Code&) = delete;
    void attach(const A64Module& module, uint64_t image);       // writes *module.image. A module that is attached already moves. Two at one address are a stop
    void detach(const A64Module& module);
    // A host function at an address: outside every image, or in place of a guest's. Then what goes through a pointer reaches it, and calls from other modules; a direct call
    // inside the module is a C++ call, which asks nobody. null: takes it away, and the guest's own answers again.
    void set(uint64_t address, A64Function function);
    // What describe() calls an address, and so every stop there. For an import that nobody has: give it an address of its own, name it and set nothing.
    void name(uint64_t address, std::string_view text);
    A64Function find(uint64_t address) const;                   // null: none
    bool resume_point(uint64_t address) const;                  // the middle of a function that can go on there
    const A64Module* module_at(uint64_t address, uint64_t* offset = nullptr) const;
    std::string describe(uint64_t address) const;               // its name(), or "main+0x1234", or "0x7f0000001000": for messages
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::arm
