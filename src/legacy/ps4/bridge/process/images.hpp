// The images of a title as process/ keeps them. Nothing here leaves the folder: others see Module (process.hpp).
//
//   load.cpp         a file becomes an image in the window, with its recompiled functions
//   unwind.cpp       where its .eh_frame is
//   exports.cpp      who has which name
//   link.cpp         imports, thread-local storage, relocations, protections; who needs whom
//   lookup.cpp       the questions of process.hpp
//   parameters.cpp   what the program says about itself
//   start.cpp        a module started, stopped, unloaded
//   entry_block.cpp  the arguments of the program, as its entry point wants them
//   title.cpp        the title's main thread, and its end
#pragma once
#include "nue_legacy/ps4/bridge/process.hpp"
#include "nue_legacy/ps4/loader/module_file.hpp"

#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace nue::legacy::ps4::process {

using ull = unsigned long long;                                         // for printf

enum class Stage : uint8_t { Waiting, Busy, Started };                  // Busy: its start or its end is running

struct Image : Module {
    loader::ModuleFile file;                                            // its name in Image::file.name is the one inside the file: "libc"
    const X64Module* code = nullptr;
    bool linked = false;
    std::string broken;                                                 // why it could not be linked; it is not tried again
    std::vector<Image*> needs;                                          // of the title's own, in the order of the file
    uint64_t module_start = 0, module_stop = 0;                         // exports that DT_INIT and DT_FINI get the address of

    Stage stage = Stage::Waiting;
    std::thread::id busy;                                               // who runs its start or its end
    int32_t answer = 0;                                                 // of its start
    bool in_use = false;                                                // started, and not unloaded yet
    bool used = false;                                                  // it has run: its data is not as loaded any more
    struct Data { uint64_t address = 0, memory_bytes = 0; std::vector<uint8_t> bytes; };      // zeros behind `bytes`
    std::vector<Data> fresh;                                            // its writable segments as linked, of a module that may be loaded again

    uint64_t at(uint64_t vaddr) const { return vaddr - file.lowest + base; }
    // Bytes of the image that are there, whatever the title wrote into the pointer.
    bool has(uint64_t address, uint64_t bytes) const { return address - base < size && file.segment_at(address - base + file.lowest, bytes); }
    template <class T> bool read(uint64_t address, T& out) const {
        if (!has(address, sizeof(T))) return false;
        std::memcpy(&out, reinterpret_cast<const void*>(static_cast<uintptr_t>(address)), sizeof(T));
        return true;
    }
};

struct Offer { Image* image = nullptr; uint32_t symbol = 0; };          // in Image::file.symbols
struct Images {
    std::mutex mutex;                                                   // for everything here and what changes in an Image after it is linked. Not held while the guest runs
    std::condition_variable changed;                                    // a Stage
    std::vector<std::unique_ptr<Image>> list;                           // in the order they were loaded; none ever goes
    Image* program = nullptr;
    std::vector<Image*> started;                                        // modules, in that order
    std::unordered_map<std::string, std::vector<Offer>> exports;        // by NID

    Image* known(const Module& m) const { for (const auto& i : list) if (static_cast<const Module*>(i.get()) == &m) return i.get(); return nullptr; }
};
Images& images();

// "/app0/eboot.bin: <what>", and false.
#if defined(__clang__) || defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
bool fail(std::string& error, const Module& module, const char* format, ...);

bool find_unwind(Image& m);                                             // fills eh_frame and eh_frame_bytes; the image is in memory, whole. False: it has a header that leads nowhere

// ---- with Images::mutex held
void add_exports(Images& all, Image& m);
// Who provides an import: the module it names if that has the name, else any module that has it in a library of that name. Null: nobody.
const loader::Symbol* find_provider(const Images& all, const loader::Symbol& import, Image*& provider);
const loader::Symbol* find_own(const Images& all, const Image& m, std::string_view nid);        // a name in one image, in any of its libraries
Image* named(const Images& all, std::string_view name);
std::vector<Image*> start_order(Image& root);                           // what `root` needs and at the end itself, every module behind those it needs

// ---- without it
int32_t start_one(X64Context& c, Image& m, uint64_t arguments, uint64_t pointer);        // m alone
int32_t stop_one(X64Context& c, Image& m, uint64_t arguments, uint64_t pointer);
// Writes argc, argv, environment and auxiliary values at the top of the stack that `c` has, moves its stack pointer below them, and says where argc is.
uint64_t write_entry_block(X64Context& c, const Module& program, const std::vector<std::string>& arguments);
uint64_t entry_block_bytes(const Module& program, const std::vector<std::string>& arguments);       // at most

}  // namespace nue::legacy::ps4::process
