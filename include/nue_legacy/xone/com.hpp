// COM objects made by the host and used by the guest.
//
// An interface pointer is the address of a word that points to a table of functions. An object is a C++ class that derives from one `Interface<Tag>` per
// interface it has; `vtable<Interface<Tag>, &Object::QueryInterface, ...>()` is the table, in the order of the interface's declaration:
//
//   struct IBuffer;                                                    // only a name
//   class Buffer final : public Object<Buffer, Interface<IBuffer>> {
//   public:
//       static constexpr Guid kIids[] = {{0x..., 0x..., 0x..., {...}}};
//       Buffer() { vtable = xone::vtable<Interface<IBuffer>, NUE_XONE_IUNKNOWN(Buffer), &Buffer::Map, &Buffer::GetDesc>(); }
//       int32_t Map(uint32_t flags, void** data);                      // `this` is implied; X64Context& as first parameter if it calls the guest
//       void GetDesc(BufferDesc* out);
//   };
//   *out = make<Buffer>()->guest();                                    // one reference, as COM wants
//
// Destroying the last reference deletes the object. Methods are called from any guest thread.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

#include <new>

namespace nue::legacy::xone {

struct Guid {
    uint32_t a; uint16_t b, c; uint8_t d[8];
    friend bool operator==(const Guid& x, const Guid& y) { return std::memcmp(&x, &y, 16) == 0; }
    friend bool operator!=(const Guid& x, const Guid& y) { return !(x == y); }
};
inline constexpr Guid kIidUnknown{0x00000000, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

using HResult = int32_t;
inline constexpr HResult S_Ok = 0, S_False = 1;
inline constexpr HResult E_NotImpl = int32_t(0x80004001), E_NoInterface = int32_t(0x80004002), E_Pointer = int32_t(0x80004003), E_Abort = int32_t(0x80004004),
    E_Fail = int32_t(0x80004005), E_Unexpected = int32_t(0x8000FFFF), E_AccessDenied = int32_t(0x80070005), E_OutOfMemory = int32_t(0x8007000E), E_InvalidArg = int32_t(0x80070057),
    E_Bounds = int32_t(0x8000000B), E_ChangedState = int32_t(0x8000000C), E_IllegalMethodCall = int32_t(0x8000000E), Rpc_E_Disconnected = int32_t(0x80010108),
    RegDb_E_ClassNotReg = int32_t(0x80040154), Class_E_NoAggregation = int32_t(0x80040110);
constexpr HResult hresult_from_win32(uint32_t error) { return error ? int32_t((error & 0xFFFF) | 0x80070000u) : S_Ok; }

template <class Tag> struct Interface {
    const uint64_t* vtable = nullptr;
    uint64_t address() const { return reinterpret_cast<uint64_t>(this); }
    void* guest() { return this; }
};

// The table of functions of one interface. The methods may belong to different classes of the same object. One table per combination, made the first time.
template <class I, auto... Methods> const uint64_t* vtable() {
    static const uint64_t table[] = {bridge::add_host(&detail::Method<I, Methods>::run, "COM method")...};
    return table;
}
// The same with a name for the logs: vtable_named<Interface<IBuffer>, ...>("IBuffer").
template <class I, auto... Methods> const uint64_t* vtable_named(const char* name) {
    static const uint64_t table[] = {bridge::add_host(&detail::Method<I, Methods>::run, name)...};
    return table;
}

// Reference count and QueryInterface. First is the interface the object is known by (its identity: IUnknown).
template <class Self, class First, class... More> class Object : public First, public More... {
public:
    using Primary = First;

    uint32_t AddRef() { return references_.fetch_add(1, std::memory_order_relaxed) + 1; }
    bool AddRefIfAlive() {                                      // for weak references: false once the last reference went
        uint32_t n = references_.load(std::memory_order_relaxed);
        while (n) if (references_.compare_exchange_weak(n, n + 1, std::memory_order_acq_rel)) return true;
        return false;
    }
    uint32_t Release() {
        const uint32_t left = references_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (left == 0) delete static_cast<Self*>(this);
        return left;
    }
    HResult QueryInterface(const Guid* iid, void** out) {
        if (!out) return E_Pointer;
        *out = static_cast<Self*>(this)->query(*iid);
        if (!*out) return E_NoInterface;
        AddRef();
        return S_Ok;
    }
    // Self::kIids[i] is the identifier of the i-th interface. An object with other rules (several identifiers for one table) hides this with its own.
    void* query(const Guid& iid) {
        if (iid == kIidUnknown) return static_cast<First*>(this);
        void* found = nullptr;
        unsigned i = 0;
        const auto test = [&](void* pointer) { if (!found && Self::kIids[i] == iid) found = pointer; ++i; };
        test(static_cast<First*>(this));
        (test(static_cast<More*>(this)), ...);
        return found;
    }
    void* guest() { return static_cast<First*>(this); }

protected:
    Object() = default;
    ~Object() = default;
    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;

private:
    std::atomic<uint32_t> references_{1};
};
#define NUE_XONE_IUNKNOWN(T) &T::QueryInterface, &T::AddRef, &T::Release

template <class T, class... A> T* make(A&&... args) { return new T(std::forward<A>(args)...); }

// ---- Interfaces that belong to the guest
template <class R = HResult, class... A> R call_method(X64Context& c, void* object, unsigned slot, A... args) {
    const uint64_t* table = *static_cast<const uint64_t* const*>(object);
    return call_guest<R>(c, table[slot], object, args...);
}
inline void add_ref(X64Context& c, void* object) { if (object) call_method<uint32_t>(c, object, 1); }
inline void release(X64Context& c, void* object) { if (object) call_method<uint32_t>(c, object, 2); }
inline HResult query_interface(X64Context& c, void* object, const Guid& iid, void** out) { return call_method<HResult>(c, object, 0, &iid, out); }

// Holds a reference to an interface of either side. Released on the thread that destroys it.
class GuestRef {
public:
    GuestRef() = default;
    static GuestRef share(void* object) { if (object) add_ref(current(), object); return GuestRef(object); }
    static GuestRef take(void* object) { return GuestRef(object); }        // the caller's reference passes to it
    GuestRef(const GuestRef& other) : object_(other.object_) { if (object_) add_ref(current(), object_); }
    GuestRef(GuestRef&& other) noexcept : object_(std::exchange(other.object_, nullptr)) {}
    GuestRef& operator=(GuestRef other) noexcept { std::swap(object_, other.object_); return *this; }
    ~GuestRef() { reset(); }
    void reset() { if (void* o = std::exchange(object_, nullptr)) release(current(), o); }
    void* get() const { return object_; }
    void* detach() { return std::exchange(object_, nullptr); }
    explicit operator bool() const { return object_ != nullptr; }
private:
    explicit GuestRef(void* object) : object_(object) {}
    void* object_ = nullptr;
};

}  // namespace nue::legacy::xone
