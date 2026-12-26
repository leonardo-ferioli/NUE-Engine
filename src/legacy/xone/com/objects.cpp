// COM's own services. There is one apartment, free-threaded: a title's threads share every object, so a context is only something to call back through and a
// marshalled interface is the interface.
#include "com/com_internal.hpp"
#include "kernel/api.hpp"

#include <iterator>
#include <mutex>
#include <vector>

namespace nue::legacy::xone {
namespace {
constexpr Guid kIidMarshal{0x00000003, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}}, kIidContextCallback{0x000001DA, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}}, kIidObjectContext{0x000001C6, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}},
    kIidStream{0x0000000C, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}}, kIidSequentialStream{0x0C733A30, 0x2A1C, 0x11CE, {0xAD, 0xE5, 0x00, 0xAA, 0x00, 0x44, 0x77, 0x3D}};
struct IMarshal; struct IContextCallback; struct IStream;

struct Classes { std::mutex mutex; std::vector<std::pair<Guid, ClassFactory>> list; };
Classes& classes() { static auto* c = new Classes; return *c; }

// ---- the free-threaded marshaler: part of another object, whose IUnknown its IMarshal uses
class Marshaler final : public Object<Marshaler, Interface<Marshaler>, Interface<IMarshal>> {
public:
    static constexpr Guid kIids[] = {kIidUnknown, kIidMarshal};
    explicit Marshaler(void* outer) : outer_(outer) {
        Interface<Marshaler>::vtable = xone::vtable<Interface<Marshaler>, NUE_XONE_IUNKNOWN(Marshaler)>();
        Interface<IMarshal>::vtable = xone::vtable<Interface<IMarshal>, &Marshaler::OuterQuery, &Marshaler::OuterAddRef, &Marshaler::OuterRelease, &Marshaler::GetUnmarshalClass, &Marshaler::GetMarshalSizeMax,
            &Marshaler::MarshalInterface, &Marshaler::UnmarshalInterface, &Marshaler::ReleaseMarshalData, &Marshaler::DisconnectObject>();
    }
    HResult QueryInterface(X64Context& c, const Guid* iid, void** out) {
        if (!out) return E_Pointer;
        *out = query(*iid);
        if (!*out) return E_NoInterface;
        if (*iid == kIidMarshal) OuterAddRef(c); else AddRef();
        return S_Ok;
    }
    HResult OuterQuery(X64Context& c, const Guid* iid, void** out) { return outer_ ? call_method<HResult>(c, outer_, 0, iid, out) : QueryInterface(c, iid, out); }
    uint32_t OuterAddRef(X64Context& c) { return outer_ ? call_method<uint32_t>(c, outer_, 1) : AddRef(); }
    uint32_t OuterRelease(X64Context& c) { return outer_ ? call_method<uint32_t>(c, outer_, 2) : Release(); }
    HResult GetUnmarshalClass(const Guid*, void*, uint32_t, void*, uint32_t, Guid*) { return E_NotImpl; }        // between processes: nobody to talk to
    HResult GetMarshalSizeMax(const Guid*, void*, uint32_t, void*, uint32_t, uint32_t*) { return E_NotImpl; }
    HResult MarshalInterface(void*, const Guid*, void*, uint32_t, void*, uint32_t) { return E_NotImpl; }
    HResult UnmarshalInterface(void*, const Guid*, void**) { return E_NotImpl; }
    HResult ReleaseMarshalData(void*) { return S_Ok; }
    HResult DisconnectObject(uint32_t) { return S_Ok; }
private:
    void* outer_;                                              // without a reference: it holds this object
};

class Context final : public Object<Context, Interface<IContextCallback>> {
public:
    static constexpr Guid kIids[] = {kIidContextCallback};
    Context() { vtable = xone::vtable<Interface<IContextCallback>, NUE_XONE_IUNKNOWN(Context), &Context::ContextCallback>(); }
    HResult ContextCallback(X64Context& c, uint64_t callback, void* data, const Guid*, int32_t, void*) { return call_guest<HResult>(c, callback, data); }
};

// ---- a stream in memory; also what carries an interface to another thread
class Stream final : public Object<Stream, Interface<IStream>> {
public:
    static constexpr Guid kIids[] = {kIidStream};
    Stream() {
        vtable = xone::vtable<Interface<IStream>, NUE_XONE_IUNKNOWN(Stream), &Stream::Read, &Stream::Write, &Stream::Seek, &Stream::SetSize, &Stream::CopyTo, &Stream::Commit, &Stream::Revert, &Stream::LockRegion, &Stream::UnlockRegion,
            &Stream::Stat, &Stream::Clone>();
    }
    void* query(const Guid& iid) { return iid == kIidUnknown || iid == kIidStream || iid == kIidSequentialStream ? static_cast<Interface<IStream>*>(this) : nullptr; }
    HResult Read(void* out, uint32_t bytes, uint32_t* read) {
        std::lock_guard lock(mutex_);
        const uint64_t n = at_ < data_.size() ? std::min<uint64_t>(bytes, data_.size() - at_) : 0;
        if (n) std::memcpy(out, data_.data() + at_, size_t(n));
        at_ += n;
        if (read) *read = uint32_t(n);
        return S_Ok;
    }
    HResult Write(const void* in, uint32_t bytes, uint32_t* written) {
        std::lock_guard lock(mutex_);
        if (at_ + bytes > data_.size()) data_.resize(size_t(at_ + bytes));
        if (bytes) std::memcpy(data_.data() + at_, in, bytes);
        at_ += bytes;
        if (written) *written = bytes;
        return S_Ok;
    }
    HResult Seek(int64_t distance, uint32_t from, uint64_t* position) {
        std::lock_guard lock(mutex_);
        const int64_t base = from == 0 ? 0 : from == 1 ? int64_t(at_) : int64_t(data_.size());
        if (from > 2 || base + distance < 0) return int32_t(0x80030001);          // STG_E_INVALIDFUNCTION
        at_ = uint64_t(base + distance);
        if (position) *position = at_;
        return S_Ok;
    }
    HResult SetSize(uint64_t size) { std::lock_guard lock(mutex_); data_.resize(size_t(size)); return S_Ok; }
    HResult CopyTo(X64Context& c, void* to, uint64_t bytes, uint64_t* read, uint64_t* written) {
        std::vector<uint8_t> part;
        {
            std::lock_guard lock(mutex_);
            const uint64_t n = at_ < data_.size() ? std::min<uint64_t>(bytes, data_.size() - at_) : 0;
            part.assign(data_.begin() + std::ptrdiff_t(at_), data_.begin() + std::ptrdiff_t(at_ + n));
            at_ += n;
        }
        uint32_t done = 0;
        const HResult r = part.empty() ? S_Ok : call_method<HResult>(c, to, 4, static_cast<const uint8_t*>(part.data()), uint32_t(part.size()), &done);
        if (read) *read = part.size();
        if (written) *written = done;
        return r;
    }
    HResult Commit(uint32_t) { return S_Ok; }
    HResult Revert() { return S_Ok; }
    HResult LockRegion(uint64_t, uint64_t, uint32_t) { return int32_t(0x80030001); }
    HResult UnlockRegion(uint64_t, uint64_t, uint32_t) { return int32_t(0x80030001); }
    struct Status { char16_t* name; uint32_t type; uint64_t size, modified, created, accessed; uint32_t mode, locks; Guid id; uint32_t state, unused; };
    static_assert(sizeof(Status) == 80);
    HResult Stat(Status* out, uint32_t) { std::lock_guard lock(mutex_); *out = {}; out->type = 2; out->size = data_.size(); out->mode = 2; return S_Ok; }
    HResult Clone(void**) { return E_NotImpl; }

    GuestRef carried;
private:
    std::mutex mutex_;
    std::vector<uint8_t> data_;
    uint64_t at_ = 0;
};

int32_t& initialized() { thread_local int32_t count = 0; return count; }
HResult CoInitializeEx(void*, uint32_t) { return initialized()++ ? S_False : S_Ok; }
void CoUninitialize() { if (initialized() > 0) --initialized(); }
HResult CoGetApartmentType(int32_t* type, int32_t* qualifier) {
    if (!type || !qualifier) return E_InvalidArg;
    *type = 1; *qualifier = 0;                                  // APTTYPE_MTA
    return S_Ok;
}
Context& context() { static auto* c = make<Context>(); return *c; }
HResult CoGetContextToken(uint64_t* token) { if (!token) return E_Pointer; *token = reinterpret_cast<uint64_t>(context().guest()); return S_Ok; }
HResult CoGetObjectContext(const Guid* iid, void** out) { if (!out) return E_Pointer; return context().QueryInterface(*iid == kIidObjectContext ? &kIidUnknown : iid, out); }
HResult CoCreateFreeThreadedMarshaler(void* outer, void** out) {
    if (!out) return E_InvalidArg;
    *out = static_cast<Interface<Marshaler>*>(make<Marshaler>(outer));
    return S_Ok;
}
HResult CoCreateGuid(Guid* out) {
    if (!out) return E_InvalidArg;
    com::random_bytes(out, sizeof *out);
    out->c = uint16_t((out->c & 0x0FFF) | 0x4000);
    out->d[0] = uint8_t((out->d[0] & 0x3F) | 0x80);
    return S_Ok;
}
HResult CoCreateInstance(X64Context& c, const Guid* id, void* outer, uint32_t, const Guid* iid, void** out) {
    if (!out) return E_Pointer;
    *out = nullptr;
    ClassFactory factory = nullptr;
    { Classes& k = classes(); std::lock_guard lock(k.mutex); for (const auto& e : k.list) if (e.first == *id) factory = e.second; }
    if (factory) return factory(c, outer, *iid, out);
    NUE_LOGW("xone", "CoCreateInstance: class %s is not registered", text_of(*id).c_str());
    return RegDb_E_ClassNotReg;
}
void* CoTaskMemAlloc(uint64_t bytes) { return kernel::HeapAlloc(kernel::GetProcessHeap(), 0, bytes); }
void* CoTaskMemRealloc(void* p, uint64_t bytes) {
    if (!p) return CoTaskMemAlloc(bytes);
    if (!bytes) { kernel::HeapFree(kernel::GetProcessHeap(), 0, p); return nullptr; }
    return kernel::HeapReAlloc(kernel::GetProcessHeap(), 0, p, bytes);
}
void CoTaskMemFree(void* p) { if (p) kernel::HeapFree(kernel::GetProcessHeap(), 0, p); }
HResult CreateStreamOnHGlobal(void* memory, int32_t, void** out) {
    if (!out) return E_InvalidArg;
    if (memory) { NUE_LOGW("xone", "CreateStreamOnHGlobal: only with new memory"); return E_InvalidArg; }
    *out = make<Stream>()->guest();
    return S_Ok;
}
HResult CoMarshalInterThreadInterfaceInStream(X64Context& c, const Guid* iid, void* object, void** out) {
    if (!out) return E_InvalidArg;
    *out = nullptr;
    if (!object) return E_InvalidArg;
    void* found = nullptr;
    if (const HResult r = query_interface(c, object, *iid, &found); r < 0) return r;
    auto* s = make<Stream>();
    s->carried = GuestRef::take(found);
    *out = s->guest();
    return S_Ok;
}
HResult CoGetInterfaceAndReleaseStream(X64Context& c, void* stream, const Guid* iid, void** out) {
    if (!stream || !out) return E_InvalidArg;
    auto* s = static_cast<Stream*>(static_cast<Interface<IStream>*>(stream));
    const HResult r = s->carried ? query_interface(c, s->carried.get(), *iid, out) : E_InvalidArg;
    s->Release();
    return r;
}

#define E1(name) NUE_XONE_EXPORT("combase.dll", name)
const Export kExports[] = {
    E1(CoInitializeEx), E1(CoUninitialize), NUE_XONE_EXPORT_AS("combase.dll", "CoGetApartmentType", CoGetApartmentType, Done, "always the free-threaded apartment"), E1(CoGetContextToken), E1(CoGetObjectContext), E1(CoCreateFreeThreadedMarshaler),
    E1(CoCreateGuid), NUE_XONE_EXPORT_AS("combase.dll", "CoCreateInstance", CoCreateInstance, Done, "the classes the layer's parts add (add_com_class); others are \"not registered\""), E1(CoTaskMemAlloc), E1(CoTaskMemRealloc), E1(CoTaskMemFree),
    NUE_XONE_EXPORT_AS("combase.dll", "CreateStreamOnHGlobal", CreateStreamOnHGlobal, Done, "only with new memory"), NUE_XONE_EXPORT_AS("combase.dll", "CoMarshalInterThreadInterfaceInStream", CoMarshalInterThreadInterfaceInStream, Done, "the interface itself"),
    E1(CoGetInterfaceAndReleaseStream),
};
}  // namespace

void add_com_class(const Guid& id, ClassFactory factory) { Classes& k = classes(); std::lock_guard lock(k.mutex); k.list.emplace_back(id, factory); }
std::string text_of(const Guid& g) {
    char t[48];
    std::snprintf(t, sizeof t, "{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", g.a, g.b, g.c, g.d[0], g.d[1], g.d[2], g.d[3], g.d[4], g.d[5], g.d[6], g.d[7]);
    return t;
}
void* com::task_memory(uint64_t bytes) { return CoTaskMemAlloc(bytes); }
void* com::object_context() { context().AddRef(); return context().guest(); }
void com::add_objects() { add_library("combase.dll", kExports, std::size(kExports)); add_library("ole32.dll", kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone
