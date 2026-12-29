// An executable in memory with its recompiled code, for a test: what a console's loader does, as little of it as a program without modules needs. The file is
// read by the recompiler's own readers (nue_x64_recomp_core); the consoles' loaders have tests of their own.
#pragma once
#include "image/image.h"
#include "nue_legacy/ps4/bridge/nid.hpp"
#include "nue_legacy/x64/runtime.hpp"

#include <cstdio>
#include <cstring>
#include <map>
#include <new>
#include <string>
#include <string_view>

namespace nue::x64test {

class LoadedImage {
public:
    LoadedImage() = default;
    LoadedImage(const LoadedImage&) = delete;
    LoadedImage& operator=(const LoadedImage&) = delete;
    ~LoadedImage() {
        if (!memory_) return;
        legacy::x64::remove_image(base());
        ::operator delete(memory_, std::align_val_t(kAlignment));
    }

    // `imports`: the address for each name the file asks for. One that is not there gets the address of an export of the image itself with the name + "_here",
    // which is how these programs have a setjmp of their own.
    bool load(const std::string& path, const X64Module& module, const std::map<std::string, uint64_t>& imports) {
        std::string error;
        if (!x64recomp::read_image(path, false, image_, error)) return failed(error);
        const size_t bytes = (image_.memory.size() + kAlignment - 1) / kAlignment * kAlignment;
        memory_ = static_cast<uint8_t*>(::operator new(bytes, std::align_val_t(kAlignment)));
        std::memset(memory_, 0, bytes);
        std::memcpy(memory_, image_.memory.data(), image_.memory.size());
        for (const auto& p : image_.pointers) write(p.slot, base() + p.target);
        for (const auto& i : image_.imports) {
            uint64_t address = 0;
            for (const auto& [name, a] : imports) if (same(i.name, name)) address = a;
            for (const auto& e : image_.exports) if (!address && (same(e.name, i.name + "_here"))) address = base() + e.rva;
            if (!address) return failed("nobody has the import " + i.name);
            write(i.slot, address);
        }
        *module.image = base();
        if (!legacy::x64::add_image(module.name, base(), bytes, module.functions, *module.function_count)) return failed("the table of functions is wrong");
        if (image_.abi == x64recomp::Abi::Win64) x64_register(module); else legacy::x64::register_module(module, bytes);
        return true;
    }

    uint64_t address_of(const std::string& name) const {                         // of an export; 0: there is none
        for (const auto& e : image_.exports) if (same(e.name, name)) return base() + e.rva;
        return 0;
    }
    legacy::x64::Abi abi() const { return image_.abi == x64recomp::Abi::Win64 ? legacy::x64::Abi::Win64 : legacy::x64::Abi::SysV; }
    uint64_t base() const { return reinterpret_cast<uint64_t>(memory_); }

private:
    static constexpr size_t kAlignment = 0x10000;
    static bool same(const std::string& in_file, const std::string& name) {      // PlayStation 4's files have a hash of the name
        return in_file == name || in_file == std::string_view(legacy::ps4::nid_of(name));
    }
    static bool failed(const std::string& why) { std::printf("  %s\n", why.c_str()); return false; }
    void write(uint64_t rva, uint64_t value) { std::memcpy(memory_ + rva, &value, 8); }

    x64recomp::Image image_;
    uint8_t* memory_ = nullptr;
};

}  // namespace nue::x64test
