// Relocations (nue_legacy/ps4/loader/linker.hpp), as the console's linker does them: B is where the image is minus where it was linked, S the address of the symbol, A the
// addend, P the place. Every import is bound here; the console does those of functions when they are first called.
#include "bytes.hpp"
#include "nue_legacy/ps4/loader/linker.hpp"

namespace nue::legacy::ps4::loader {
namespace {

constexpr uint8_t kLocal = 0, kWeak = 2;

class Linker {
public:
    Linker(const ModuleFile& module, const Placement& placement, const Resolver& resolver, std::string& error)
        : m_(module), at_(placement), resolver_(resolver), error_(error), delta_(placement.base - module.lowest), addresses_(module.symbols.size()), known_(module.symbols.size()) {}

    bool apply(const Relocation& r) {
        switch (r.type) {
        case kRelocationNone: return true;
        case kRelocationCopy: return wrong(r, "copies a variable of another image into this one (R_X86_64_COPY), which the console does not do");
        case kRelocationTlsModule64: case kRelocationTlsOffset64: case kRelocationTlsOffset32: case kRelocationThreadOffset64: case kRelocationThreadOffset32: return thread_local_(r);
        case kRelocationRelative: {
            const uint64_t value = delta_ + uint64_t(r.addend);
            return inside(value) ? write<uint64_t>(r, value) : wrong(r, "points outside the image");
        }
        case kRelocation64: case kRelocationPc32: case kRelocationGlobalData: case kRelocationJumpSlot: break;
        default: return fail(error_, name(), "relocation of type %u at 0x%llx: the console has none like it", r.type, ull(r.offset));
        }
        uint64_t value = 0;
        if (!address(r.symbol, value)) return false;
        const uint64_t symbol = value;
        if (r.type != kRelocationGlobalData) value += uint64_t(r.addend);
        // the addend of a distance also makes up for the bytes up to the end of the instruction: a call of a function at the image's start gives 4 bytes before it, and is right
        if (own(m_.symbols[r.symbol]) && !inside(value) && !(r.type == kRelocationPc32 && inside(symbol))) return wrong(r, "points outside the image");
        if (r.type != kRelocationPc32) return write<uint64_t>(r, value);
        const int64_t distance = int64_t(value - (delta_ + r.offset));
        return distance == int32_t(distance) ? write<int32_t>(r, int32_t(distance)) : wrong(r, "is further from what it points to than 32 bits can say");
    }

private:
    const std::string& name() const { static const std::string none = "the image"; return m_.path.empty() ? none : m_.path; }
    bool wrong(const Relocation& r, const char* what) {
        const Symbol& s = m_.symbols[r.symbol];
        return fail(error_, name(), "the relocation at 0x%llx (%s) %s", ull(r.offset), r.symbol ? described(s).c_str() : "no symbol", what);
    }
    static std::string described(const Symbol& s) { return s.library.empty() ? s.nid : s.library + "!" + s.nid; }

    bool own(const Symbol& s) const { return s.defined || s.binding == kLocal; }          // the null symbol too: it stands for the image
    bool inside(uint64_t address) const { return address - at_.base <= m_.extent; }        // the end is a place that programs point to

    template <class T> uint8_t* place(const Relocation& r) {
        if (!last_ || !last_->has(r.offset, sizeof(T))) last_ = m_.segment_at(r.offset, sizeof(T));
        return last_ ? reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(delta_ + r.offset)) : nullptr;
    }
    template <class T> bool write(const Relocation& r, T value) {
        uint8_t* p = place<T>(r);
        if (!p) return wrong(r, "is outside the image");
        std::memcpy(p, &value, sizeof value);
        return true;
    }

    bool address(uint32_t index, uint64_t& out) {
        const Symbol& s = m_.symbols[index];
        if (own(s)) { out = delta_ + s.value; return true; }
        if (!known_[index]) {
            addresses_[index] = resolver_.address ? resolver_.address(s) : 0;
            if (!addresses_[index] && s.binding != kWeak) return fail(error_, name(), "nobody provides %s", described(s).c_str());
            known_[index] = 1;
        }
        out = addresses_[index];
        return true;
    }

    bool thread_local_(const Relocation& r) {
        const Symbol& s = m_.symbols[r.symbol];
        TlsPlace t;
        if (own(s)) {
            if (m_.tls_memory_bytes && !at_.tls_module) return wrong(r, "needs the number of the image's thread-local storage, and it was given none");
            t = {at_.tls_module, s.value, at_.tls_offset};
        } else if (!resolver_.tls || !resolver_.tls(s, t)) {
            if (s.binding != kWeak) return fail(error_, name(), "nobody has the thread-local variable %s", described(s).c_str());
            t = {};
        }
        const bool narrow = r.type == kRelocationTlsOffset32 || r.type == kRelocationThreadOffset32;
        uint64_t value = 0;
        if (r.type == kRelocationTlsModule64) value = t.module;
        else value = t.offset + uint64_t(r.addend) - (r.type == kRelocationThreadOffset64 || r.type == kRelocationThreadOffset32 ? t.below : 0);
        if (r.type == kRelocationTlsModule64 || r.type == kRelocationTlsOffset64 || r.type == kRelocationTlsOffset32) {       // these add to what is there
            const uint8_t* p = narrow ? place<uint32_t>(r) : place<uint64_t>(r);
            if (!p) return wrong(r, "is outside the image");
            uint64_t before = 0;
            std::memcpy(&before, p, narrow ? 4 : 8);
            value += narrow ? uint64_t(int64_t(int32_t(uint32_t(before)))) : before;
        }
        if (!narrow) return write<uint64_t>(r, value);
        return int64_t(value) == int32_t(int64_t(value)) ? write<int32_t>(r, int32_t(int64_t(value))) : wrong(r, "has an offset that 32 bits cannot say");
    }

    const ModuleFile& m_;
    const Placement& at_;
    const Resolver& resolver_;
    std::string& error_;
    const uint64_t delta_;
    std::vector<uint64_t> addresses_;                  // of the imports asked for so far
    std::vector<uint8_t> known_;
    const Segment* last_ = nullptr;                    // relocations come in the order of their places
};

}  // namespace

bool relocate(const ModuleFile& module, const Placement& placement, const Resolver& resolver, std::string& error) {
    const std::string name = module.path.empty() ? "the image" : module.path;
    if (!placement.base || (placement.base - module.lowest) % kImagePage) return fail(error, name, "it cannot be at 0x%llx", ull(placement.base));
    if (module.fixed() && placement.base != module.lowest)
        return fail(error, name, "it only works at 0x%llx, where it was linked, and is at 0x%llx", ull(module.lowest), ull(placement.base));
    Linker linker(module, placement, resolver, error);
    for (const Relocation& r : module.relocations) {
        if (r.symbol >= module.symbols.size()) return fail(error, name, "the relocation at 0x%llx names symbol %u of %zu", ull(r.offset), r.symbol, module.symbols.size());
        if (!linker.apply(r)) return false;
    }
    return true;
}

}  // namespace nue::legacy::ps4::loader
