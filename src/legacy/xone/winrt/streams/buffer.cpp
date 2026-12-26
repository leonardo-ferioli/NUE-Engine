// Windows.Storage.Streams.Buffer.
#include "nue_legacy/xone/winrt_buffer.hpp"

#include <new>

namespace nue::legacy::xone {
namespace {
struct IBuffer; struct IBufferByteAccess; struct IBufferFactory;

class Buffer final : public RuntimeObject<Buffer, Interface<IBuffer>, Interface<IBufferByteAccess>> {
public:
    static constexpr const char* kName = "Windows.Storage.Streams.Buffer";
    static constexpr Guid kIids[] = {kIidBuffer, kIidBufferByteAccess};
    explicit Buffer(uint32_t capacity) : bytes_(capacity) {
        Interface<IBuffer>::vtable = vtable_named<Interface<IBuffer>, NUE_XONE_IINSPECTABLE(Buffer), &Buffer::get_Capacity, &Buffer::get_Length, &Buffer::put_Length>("IBuffer");
        Interface<IBufferByteAccess>::vtable = vtable_named<Interface<IBufferByteAccess>, NUE_XONE_IUNKNOWN(Buffer), &Buffer::get_Buffer>("IBufferByteAccess");
    }
    HResult get_Capacity(uint32_t* out) { if (!out) return E_Pointer; *out = uint32_t(bytes_.size()); return S_Ok; }
    HResult get_Length(uint32_t* out) { if (!out) return E_Pointer; *out = length_.load(); return S_Ok; }
    HResult put_Length(uint32_t length) { if (length > bytes_.size()) return E_InvalidArg; length_ = length; return S_Ok; }
    HResult get_Buffer(uint8_t** out) { if (!out) return E_Pointer; *out = bytes_.data(); return S_Ok; }
    HResult GetIids(uint32_t* count, Guid** out) { return give_iids(kIids, 1, count, out); }
private:
    std::vector<uint8_t> bytes_;
    std::atomic<uint32_t> length_{0};
};

class BufferFactory final : public RuntimeObject<BufferFactory, Interface<IBufferFactory>> {
public:
    static constexpr const char* kName = "Windows.Storage.Streams.Buffer";
    static constexpr Guid kIids[] = {{0x71AF914D, 0xC10F, 0x484B, {0xBC, 0x50, 0x14, 0xBC, 0x62, 0x3B, 0x3A, 0x27}}};
    BufferFactory() { Interface<IBufferFactory>::vtable = vtable_named<Interface<IBufferFactory>, NUE_XONE_IINSPECTABLE(BufferFactory), &BufferFactory::Create>("IBufferFactory"); }
    HResult Create(uint32_t capacity, void** out) {
        if (!out) return E_Pointer;
        *out = nullptr;
        try { *out = make<Buffer>(capacity)->guest(); } catch (const std::bad_alloc&) { return E_OutOfMemory; }
        return S_Ok;
    }
};
}  // namespace

void* make_buffer(const void* data, size_t size) {
    auto* b = make<Buffer>(uint32_t(size));
    uint8_t* to = nullptr;
    b->get_Buffer(&to);
    if (size) std::memcpy(to, data, size);
    b->put_Length(uint32_t(size));
    return b->guest();
}
HResult read_buffer(X64Context& c, void* buffer, std::vector<uint8_t>& out) {
    out.clear();
    if (!buffer) return E_Pointer;
    void *bytes = nullptr, *whole = nullptr;
    if (const HResult r = query_interface(c, buffer, kIidBuffer, &whole); r < 0) return r;
    const GuestRef first = GuestRef::take(whole);
    if (const HResult r = query_interface(c, buffer, kIidBufferByteAccess, &bytes); r < 0) return r;
    const GuestRef second = GuestRef::take(bytes);
    uint32_t length = 0;
    const uint8_t* from = nullptr;
    if (const HResult r = call_method<HResult>(c, whole, 7, &length); r < 0) return r;
    if (!length) return S_Ok;
    if (const HResult r = call_method<HResult>(c, bytes, 3, &from); r < 0) return r;
    if (!from) return E_Pointer;
    out.assign(from, from + length);
    return S_Ok;
}

namespace streams {
void add_buffer() { add_runtime_class(BufferFactory::kName, [](X64Context&, const Guid& iid, void** out) -> HResult { static auto* f = make<BufferFactory>(); return f->QueryInterface(&iid, out); }); }
}  // namespace streams
}  // namespace nue::legacy::xone
