// Who says what an instruction does: this machine's processor, or, on a host that is not x86-64, what one said before (a file per family that the test writes with
// NUE_X64_RECORD=<folder> and reads with NUE_X64_RECORDED=<folder>). Both runs make the same states, so the file only has what each instruction changed.
#pragma once
#include "native.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace nue::x64test {

inline constexpr size_t kMemory = 8192;                // what a case may touch
// Bytes of that memory that say something about this program and not about the instruction (fnstenv stores where the last one was): they count as 0.
struct Apart { size_t at = 0, bytes = 0; };
uint64_t hash_of(const uint8_t* memory, Apart apart = {});

class Judge {
public:
    // `family` names the file. False: `why` says what is missing.
    bool open(const char* family, std::string& why);
    ~Judge();                                          // writes the file
    bool recorded() const { return reading_; }
    bool keeps() const { return reading_ || writing_; }        // states must be the same in every run: memory at a fixed address

    void load(const uint8_t* code, size_t bytes) { if (!reading_) native_.load(code, bytes); }
    // Whether the case can be judged. `here`: this processor has the instruction (asked only when the processor is the judge).
    bool begin_case(bool here);
    // The translation stopped with a divide error, as the processor would. False: the judge remembers it otherwise.
    bool trapped(bool ours);
    // From the start state to what the instruction makes of it. `memory` holds the bytes before, and after a native run the bytes after; returns their hash.
    uint64_t run(const X64Context& start, X64Context& c, uint8_t* memory, Apart apart = {});

private:
    template <class T> void put(const T& v) { const auto* p = reinterpret_cast<const uint8_t*>(&v); data_.insert(data_.end(), p, p + sizeof v); }
    void put_x87(const X64Context& start, const X64Context& c);
    void take_x87(X64Context& c);
    template <class T> T take() { T v{}; if (at_ + sizeof v <= data_.size()) std::memcpy(&v, data_.data() + at_, sizeof v); else short_ = true; at_ += sizeof v; return v; }
    Native native_;
    bool reading_ = false, writing_ = false, short_ = false;
    std::string path_;
    std::vector<uint8_t> data_;
    size_t at_ = 0;
public:
    bool complete() const { return !reading_ || (!short_ && at_ == data_.size()); }     // the file was of this list of cases
};

}  // namespace nue::x64test
