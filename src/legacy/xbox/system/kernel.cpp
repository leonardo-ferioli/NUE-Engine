#include "kernel.hpp"

#include "nue/core.h"

#include <cstdio>
#include <cstring>

namespace nue::legacy::xbox::system {
namespace {

// The variables that name the types of objects. A title passes the address of one, as ObReferenceObjectByHandle wants it; what is in them is the kernel's business, and of
// the procedures only those have an address that are exports. Default: where a wait finds the DISPATCHER_HEADER, from the object on, or a whole object that is always there.
struct ObjectTypeBody { uint32_t Allocate, Free, Close, Delete, Parse, Default, Tag; };
constexpr uint32_t kAlways = 0xFFFFFFFF;
constexpr struct { ObjectType type; const char* tag; uint32_t header; } kTypes[] = {
    {ObjectType::Event, "Evev", 0},      {ObjectType::Mutant, "Muta", 0},    {ObjectType::Semaphore, "Sema", 0},       {ObjectType::Timer, "Time", 0},
    {ObjectType::IoCompletion, "Comp", 0}, {ObjectType::Device, "Devi", kAlways}, {ObjectType::File, "File", uint32_t(offsetof(FileObject, Event))},
    {ObjectType::Directory, "Dire", kAlways}, {ObjectType::SymbolicLink, "Symb", kAlways}, {ObjectType::Thread, "Thre", 0},
};
constexpr uint32_t kAllocateWithTag = 15, kFreePool = 17;           // ExAllocatePoolWithTag, ExFreePool

void add_object_types(Kernel& k) {
    const uint32_t always = k.allocate(sizeof(KEvent));
    *k.ptr<KEvent>(always) = {{kNotificationEvent, 0, sizeof(KEvent) / 4, 0, 1, {always + 8, always + 8}}};
    for (const auto& t : kTypes) {
        ObjectTypeBody& body = *k.ptr<ObjectTypeBody>(k.add_variable(uint32_t(t.type), sizeof(ObjectTypeBody)));
        body.Allocate = k.bridge.exports().address(kAllocateWithTag);
        body.Free = k.bridge.exports().address(kFreePool);
        body.Default = t.header == kAlways ? always : t.header;
        for (unsigned n = 0; n < 4; ++n) body.Tag |= uint32_t(uint8_t(t.tag[n])) << 8 * n;
    }
}
}  // namespace

Kernel::Kernel(Bridge& b, SystemConfig c) : bridge(b), config(std::move(c)), objects(*this), dispatcher(*this), virtual_memory(*this) {
    bridge.kernel = this;
    // 1601 to 1970 in seconds, then in units of 100 ns. A stepped clock starts at a fixed date, so that a test's run is the same every time.
    const uint64_t unix_ms = bridge.clock().stepped() ? 1'000'000'000'000ull : uint64_t(nue_time_unix_ms());
    system_time_at_start = (11'644'473'600'000ull + unix_ms) * 10'000 - interrupt_time();
    add_object_types(*this);
    for (const auto add : {add_ob, add_dbg, add_hal, add_ex, add_xe, add_av, add_mm, add_ke, add_ps, add_io, add_rtl, add_seh, add_xc}) add(*this);
}
Kernel::~Kernel() { bridge.kernel = nullptr; }

uint32_t Kernel::add_variable(uint32_t ordinal, uint32_t bytes) {
    const uint32_t address = allocate(bytes);
    bridge.exports().provide_data(ordinal, address);
    return address;
}

void Kernel::add_text(uint32_t ordinal, std::string_view text) {
    const uint32_t bytes = uint32_t(text.size()) + 1, buffer = allocate(bytes);     // with a zero that Length does not count
    std::memcpy(ptr<char>(buffer), text.data(), text.size());
    *ptr<AnsiString>(add_variable(ordinal, sizeof(AnsiString))) = {uint16_t(text.size()), uint16_t(bytes), buffer};
}

std::string Kernel::text_at(uint32_t address, uint32_t most) {
    std::string s;
    for (; address && s.size() < most && memory().mapped(address); ++address) {
        const char c = *ptr<char>(address);
        if (!c) break;
        s += c;
    }
    return s;
}
std::string Kernel::hex(uint32_t value, int digits) {
    char text[16];
    std::snprintf(text, sizeof(text), "%0*X", digits, unsigned(value));
    return text;
}

System::System(Bridge& bridge, SystemConfig config) : kernel_(std::make_unique<Kernel>(bridge, std::move(config))) {}
System::~System() = default;

}  // namespace nue::legacy::xbox::system
