// Identifiers and class names of the Windows Runtime (winrt.hpp).
#include "com/com_internal.hpp"
#include "kernel/kernel.hpp"
#include "loader/modules.hpp"
#include "nue_legacy/xone/winrt.hpp"

#include <algorithm>
#include <array>
#include <mutex>
#include <set>
#include <vector>

namespace nue::legacy::xone {
namespace {
struct Classes { std::mutex mutex; std::vector<std::pair<std::string, RuntimeClassFactory>> list; std::set<std::string> missed; };
Classes& classes() { static auto* c = new Classes; return *c; }

std::array<uint8_t, 20> sha1(const std::vector<uint8_t>& data) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    std::vector<uint8_t> m = data;
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; --i) m.push_back(uint8_t((uint64_t(data.size()) * 8) >> (8 * i)));
    const auto turn = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
    for (size_t at = 0; at < m.size(); at += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i) w[i] = uint32_t(m[at + 4 * i]) << 24 | uint32_t(m[at + 4 * i + 1]) << 16 | uint32_t(m[at + 4 * i + 2]) << 8 | m[at + 4 * i + 3];
        for (int i = 16; i < 80; ++i) w[i] = turn(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            const uint32_t f = i < 20 ? ((b & c) | (~b & d)) + 0x5A827999 : i < 40 ? (b ^ c ^ d) + 0x6ED9EBA1 : i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDC : (b ^ c ^ d) + 0xCA62C1D6;
            const uint32_t t = turn(a, 5) + f + e + w[i];
            e = d; d = c; c = turn(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::array<uint8_t, 20> r;
    for (int i = 0; i < 20; ++i) r[size_t(i)] = uint8_t(h[i / 4] >> (24 - 8 * (i % 4)));
    return r;
}
}  // namespace

Guid generic_iid(std::string_view signature) {
    std::vector<uint8_t> text = {0x11, 0xF4, 0x7A, 0xD5, 0x7B, 0x73, 0x42, 0xC0, 0xAB, 0xAE, 0x87, 0x8B, 0x1E, 0x16, 0xAD, 0xEE};
    text.insert(text.end(), signature.begin(), signature.end());
    const auto h = sha1(text);
    Guid g{uint32_t(h[0]) << 24 | uint32_t(h[1]) << 16 | uint32_t(h[2]) << 8 | h[3], uint16_t(h[4] << 8 | h[5]), uint16_t(((h[6] << 8 | h[7]) & 0x0FFF) | 0x5000), {}};
    std::memcpy(g.d, h.data() + 8, 8);
    g.d[0] = uint8_t((g.d[0] & 0x3F) | 0x80);
    return g;
}

HResult give_iids(const Guid* iids, uint32_t count, uint32_t* out_count, Guid** out) {
    if (!out_count || !out) return E_Pointer;
    *out_count = 0;
    *out = nullptr;
    if (!count) return S_Ok;
    *out = static_cast<Guid*>(com::task_memory(sizeof(Guid) * count));
    if (!*out) return E_OutOfMemory;
    std::memcpy(*out, iids, sizeof(Guid) * count);
    *out_count = count;
    return S_Ok;
}

WeakReference::WeakReference(void* target, Resolver resolver) : target_(target), resolver_(resolver) { vtable = vtable_named<Interface<IWeakReference>, NUE_XONE_IUNKNOWN(WeakReference), &WeakReference::Resolve>("IWeakReference"); }
HResult WeakReference::Resolve(const Guid* iid, void** out) {
    if (!out) return E_Pointer;
    *out = nullptr;
    // With the lock the target's memory stays: its destructor waits for it in forget(). A reference that is let go here is never the last one of a live object
    // whose destructor would wait for this same lock, except when the owner lets go at the same time; then the destructor runs in the resolver, hence recursive.
    std::lock_guard lock(mutex_);
    return target_ ? resolver_(target_, iid, out) : S_Ok;
}

void add_runtime_class(const char* name, RuntimeClassFactory factory) { Classes& k = classes(); std::lock_guard lock(k.mutex); k.list.emplace_back(name, factory); }

HResult get_activation_factory(X64Context& c, std::u16string_view name, const Guid& iid, void** out) {
    if (!out) return E_Pointer;
    *out = nullptr;
    const std::string wanted = kernel::utf8(name.data(), name.size());
    RuntimeClassFactory factory = nullptr;
    { Classes& k = classes(); std::lock_guard lock(k.mutex); for (const auto& e : k.list) if (e.first == wanted) factory = e.second; }
    if (factory) return factory(c, iid, out);
    // The libraries that came with the title say for themselves which classes they have.
    for (const uint64_t f : exports_of_title("DllGetActivationFactory")) {
        const HString text = make_string(name);
        void* made = nullptr;
        const HResult r = call_guest<HResult>(c, f, text, &made);
        drop_string(text);
        if (r < 0 || !made) continue;
        const GuestRef owned = GuestRef::take(made);
        return query_interface(c, made, iid, out);
    }
    { Classes& k = classes(); std::lock_guard lock(k.mutex); if (!k.missed.insert(wanted).second) return RegDb_E_ClassNotReg; }      // said once: some ask all the time
    NUE_LOGW("xone", "the title asked for the class %s, which is not there", wanted.c_str());
    return RegDb_E_ClassNotReg;
}
}  // namespace nue::legacy::xone
