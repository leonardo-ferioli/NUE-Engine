// What the program says about itself (process.hpp: ProgramParameters). The structure is longer in newer programs: its first word says how much of it there is, and a pointer
// that is zero says nothing.
#include "images.hpp"

#include "nue_legacy/ps4/loader/elf.hpp"

#include <cstddef>

namespace nue::legacy::ps4 {
namespace {

using process::Image;

class Reader {
public:
    Reader(const Image& m, uint64_t address, uint64_t bytes) : m_(m), at_(address), bytes_(bytes) {}
    uint64_t pointer(size_t offset) const {
        uint64_t p = 0;
        return offset + 8 <= bytes_ && m_.read(at_ + offset, p) ? p : 0;
    }
    template <class T> T behind(size_t offset, T otherwise) const {                         // what it points to
        T v{};
        const uint64_t p = pointer(offset);
        return p && m_.read(p, v) ? v : otherwise;
    }
    std::string text(size_t offset) const {
        std::string s;
        const uint64_t p = pointer(offset);
        for (char c = 0; p && s.size() < 255 && m_.read(p + s.size(), c) && c;) s += c;
        return s;
    }
private:
    const Image& m_;
    uint64_t at_, bytes_;
};

}  // namespace

ProgramParameters program_parameters() {
    process::Images& all = process::images();
    std::lock_guard lock(all.mutex);
    ProgramParameters out;
    const Image* m = all.program;
    struct { uint64_t size; uint32_t magic, entries; } head{};
    if (!m || !m->linked || !m->process_param || !m->read(m->process_param, head) || head.magic != loader::kProcessParamMagic) return out;
    const Reader p(*m, m->process_param, head.size);
    out.process_name = p.text(offsetof(loader::ProcessParam, process_name));
    out.main_thread_name = p.text(offsetof(loader::ProcessParam, main_thread_name));
    out.main_thread_priority = static_cast<int32_t>(p.behind(offsetof(loader::ProcessParam, main_thread_priority), static_cast<uint32_t>(out.main_thread_priority)));
    out.main_thread_stack = p.behind(offsetof(loader::ProcessParam, main_thread_stack_size), uint32_t(0));
    if (const uint64_t memory = p.pointer(offsetof(loader::ProcessParam, memory_param))) {
        uint64_t bytes = 0;
        if (m->read(memory, bytes)) out.flexible_memory = Reader(*m, memory, bytes).behind(offsetof(loader::MemoryParam, flexible_memory_size), uint64_t(0));
    }
    return out;
}

}  // namespace nue::legacy::ps4
