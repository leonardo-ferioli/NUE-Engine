// The table of descriptors (descriptors.hpp). What a number leads to is let go outside the lock: closing may take time, and may call another part of the
// console.
#include "files/descriptors.hpp"
#include "files/devices.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace nue::legacy::ps4::system::files {

Descriptors::Descriptors() {
    const FileRef console = open_console();
    for (int32_t n = 0; n < 3; ++n) slots_[size_t(n)].file = console;
}

FileRef Descriptors::get(int32_t number) const {
    if (!possible(number)) return nullptr;
    std::shared_lock lock(mutex_);
    return slots_[size_t(number)].file;
}

int32_t Descriptors::add(FileRef file, int32_t from, bool close_on_exec) {
    std::unique_lock lock(mutex_);
    for (int32_t n = std::max(from, 0); n < kMaxDescriptors; ++n) {
        Slot& slot = slots_[size_t(n)];
        if (slot.file) continue;
        slot = {std::move(file), close_on_exec};
        return n;
    }
    return -kEMFILE;
}

int32_t Descriptors::put(FileRef file, int32_t number, bool close_on_exec) {
    if (!possible(number)) return -kEBADF;
    Slot before{std::move(file), close_on_exec};
    std::unique_lock lock(mutex_);
    std::swap(slots_[size_t(number)], before);
    lock.unlock();
    return number;
}

int32_t Descriptors::close(int32_t number) {
    if (!possible(number)) return -kEBADF;
    if (number < 3) return -kEPERM;
    Slot before;
    std::unique_lock lock(mutex_);
    std::swap(slots_[size_t(number)], before);
    lock.unlock();
    return before.file ? 0 : -kEBADF;
}

int32_t Descriptors::close_on_exec(int32_t number) const {
    if (!possible(number)) return -kEBADF;
    std::shared_lock lock(mutex_);
    const Slot& slot = slots_[size_t(number)];
    return slot.file ? int32_t(slot.close_on_exec) : -kEBADF;
}

int32_t Descriptors::set_close_on_exec(int32_t number, bool value) {
    if (!possible(number)) return -kEBADF;
    std::unique_lock lock(mutex_);
    Slot& slot = slots_[size_t(number)];
    if (!slot.file) return -kEBADF;
    slot.close_on_exec = value;
    return 0;
}

FileRef Descriptors::forget(int32_t number, bool& last) {
    last = false;
    if (!possible(number) || number < 3) return nullptr;
    std::unique_lock lock(mutex_);
    FileRef file = std::exchange(slots_[size_t(number)], Slot{}).file;
    last = file && std::none_of(slots_.begin(), slots_.end(), [&](const Slot& other) { return other.file == file; });
    return file;
}

std::vector<FileRef> Descriptors::all() const {
    std::vector<FileRef> files;
    std::shared_lock lock(mutex_);
    for (const Slot& slot : slots_) if (slot.file) files.push_back(slot.file);
    return files;
}

std::vector<int32_t> Descriptors::numbers_of(const std::string& guest) const {
    std::vector<int32_t> numbers;
    std::shared_lock lock(mutex_);
    for (size_t n = 3; n < slots_.size(); ++n) if (slots_[n].file && same_file(slots_[n].file->guest(), guest)) numbers.push_back(int32_t(n));
    return numbers;
}

Descriptors& descriptors() { static auto* d = new Descriptors; return *d; }

}  // namespace nue::legacy::ps4::system::files
