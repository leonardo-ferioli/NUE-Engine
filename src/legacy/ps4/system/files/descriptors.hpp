// The numbers. 0 to 2 are the console, which a title cannot close; the others are given out from 3 on, the lowest free one first, as FreeBSD does.
#pragma once
#include "files/file.hpp"

#include <array>
#include <cstdint>
#include <shared_mutex>
#include <string>
#include <vector>

namespace nue::legacy::ps4::system::files {

class Descriptors {
public:
    Descriptors();
    FileRef get(int32_t number) const;                                   // null: nobody has it
    int32_t add(FileRef file, int32_t from = 3, bool close_on_exec = false);                  // the number, or -kEMFILE
    int32_t put(FileRef file, int32_t number, bool close_on_exec = false);                    // over whatever was there. The number, or -kEBADF
    int32_t close(int32_t number);                                       // 0, -kEBADF, or -kEPERM: the console's
    int32_t close_on_exec(int32_t number) const;                         // 0 or 1, or -kEBADF
    int32_t set_close_on_exec(int32_t number, bool value);
    FileRef forget(int32_t number, bool& last);                          // what was there; `last`: no other number leads to it. 0 to 2 stay
    std::vector<FileRef> all() const;
    std::vector<int32_t> numbers_of(const std::string& guest) const;     // those that lead to this file, by any way it was opened

private:
    struct Slot { FileRef file; bool close_on_exec = false; };
    static bool possible(int32_t number) { return number >= 0 && number < kMaxDescriptors; }
    mutable std::shared_mutex mutex_;
    std::array<Slot, size_t(kMaxDescriptors)> slots_;
};
Descriptors& descriptors();

// Services: how sockets get a number, and what is behind one.
int32_t add_descriptor(const Descriptor& descriptor);
bool find_descriptor(int32_t number, Descriptor& out);
void remove_descriptor(int32_t number);

}  // namespace nue::legacy::ps4::system::files
