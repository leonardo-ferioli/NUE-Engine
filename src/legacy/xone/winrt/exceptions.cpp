// Platform::Exception and its classes. The program reads the object: its result code is at 0x40, and before the object there is the address of what
// _CxxThrowException needs to know, which is inside it.
#include "crt/crt.hpp"
#include "cxx/types.hpp"
#include "winrt/platform.hpp"

#include <array>
#include <iterator>

namespace nue::legacy::xone::platform {
namespace {
constexpr uint64_t kBefore = 16;                                // room for that address, and the alignment of the object

struct Kind { HResult code; const char *name, *type, *handle; };
#define PLATFORM_EXCEPTION(code, name) {int32_t(code), "Platform." #name "Exception", ".?AV" #name "Exception@Platform@@", ".PE$AAV" #name "Exception@Platform@@"}
constexpr Kind kKinds[] = {
    PLATFORM_EXCEPTION(0x80004005, COM),                        // any other code
    PLATFORM_EXCEPTION(0x80004001, NotImplemented), PLATFORM_EXCEPTION(0x80004002, InvalidCast), PLATFORM_EXCEPTION(0x80004003, NullReference), PLATFORM_EXCEPTION(0x80004004, OperationCanceled),
    PLATFORM_EXCEPTION(0x80004005, Failure), PLATFORM_EXCEPTION(0x80070005, AccessDenied), PLATFORM_EXCEPTION(0x8007000E, OutOfMemory), PLATFORM_EXCEPTION(0x80070057, InvalidArgument),
    PLATFORM_EXCEPTION(0x8000000B, OutOfBounds), PLATFORM_EXCEPTION(0x8000000C, ChangedState), PLATFORM_EXCEPTION(0x80040154, ClassNotRegistered), PLATFORM_EXCEPTION(0x8001010E, WrongThread),
    PLATFORM_EXCEPTION(0x80010108, Disconnected), PLATFORM_EXCEPTION(0x80000013, ObjectDisposed),
};
constexpr uint32_t kCom = 0;
uint32_t kind_of(HResult code) { for (uint32_t i = 1; i < std::size(kKinds); ++i) if (kKinds[i].code == code) return i; return kCom; }

class Exception : public Interface<IObject>, public Interface<IPrintable>, public Interface<IEquatable>, public Interface<IClosable> {
public:
    struct Information {                                        // public: the runtime's throw reads it
        uint64_t description, restricted_text, restricted_reference, capability;
        HResult code; uint32_t unused;
        uint64_t restricted;
        const cxx::ThrowInfo* throw_info;
        uint32_t size, unused2;
        uint64_t prepare;                                       // a function to call before throwing; none
    } information{};

    Exception(uint32_t kind, HResult code);
    HResult QueryInterface(const Guid* iid, void** out) {
        if (!out) return E_Pointer;
        *out = *iid == kIidUnknown || *iid == kIidInspectable || *iid == kIidAgileObject ? static_cast<Interface<IObject>*>(this) : *iid == kIidPrintable ? static_cast<void*>(static_cast<Interface<IPrintable>*>(this))
            : *iid == kIidEquatable ? static_cast<void*>(static_cast<Interface<IEquatable>*>(this)) : *iid == kIidClosable ? static_cast<void*>(static_cast<Interface<IClosable>*>(this)) : nullptr;
        if (!*out) return E_NoInterface;
        AddRef();
        return S_Ok;
    }
    uint32_t AddRef() { return references_.fetch_add(1, std::memory_order_relaxed) + 1; }
    uint32_t Release() {
        const uint32_t left = references_.fetch_sub(1, std::memory_order_acq_rel) - 1;
        if (!left) crt::release(reinterpret_cast<uint8_t*>(this) - kBefore);
        return left;
    }
    HResult GetIids(uint32_t* count, Guid** out) { return give_iids(nullptr, 0, count, out); }
    HResult GetRuntimeClassName(HString* out) { if (!out) return E_Pointer; *out = make_string(std::string_view(kKinds[kind_].name)); return S_Ok; }
    HResult GetTrustLevel(int32_t* out) { if (!out) return E_Pointer; *out = 0; return S_Ok; }
    HResult ToStringRuntime(HString* out) { if (!out) return E_Pointer; *out = Message(); return S_Ok; }
    HString Message() { const std::string_view text = error_text(information.code); return text.empty() ? nullptr : make_string(std::string(text) + "\r\n"); }
    HResult EqualsRuntime(void* other, bool* out) { if (!out) return E_Pointer; *out = Equals(other); return S_Ok; }
    HResult HashRuntime(int32_t* out) { if (!out) return E_Pointer; *out = Hash(); return S_Ok; }
    bool Equals(void* other) { return other == static_cast<Interface<IObject>*>(this); }
    int32_t Hash() { const uint64_t a = reinterpret_cast<uint64_t>(this) >> 4; return int32_t(uint32_t(a) ^ uint32_t(a >> 32)); }
    HResult CloseRuntime() { return S_Ok; }
    void Close() {}
private:
    std::atomic<uint32_t> references_{1};
    uint32_t kind_;
};
static_assert(sizeof(Interface<IObject>) == 8 && sizeof(Exception) <= 0x88);            // what a program asks memory for

struct Tables {
    struct { const uint64_t* functions[4]; const cxx::ThrowInfo* throwing; } kinds[std::size(kKinds)];
    Tables() {
        using E = Exception;
        const uint64_t* object = vtable_named<Interface<IObject>, NUE_XONE_IINSPECTABLE(E)>("Platform::Exception");
        const uint64_t* printable = vtable_named<Interface<IPrintable>, NUE_XONE_IINSPECTABLE(E), &E::ToStringRuntime, &E::Message>("Platform::Exception (IPrintable)");
        const uint64_t* equatable = vtable_named<Interface<IEquatable>, NUE_XONE_IINSPECTABLE(E), &E::EqualsRuntime, &E::HashRuntime, &E::Equals, &E::Hash>("Platform::Exception (IEquatable)");
        const uint64_t* closable = vtable_named<Interface<IClosable>, NUE_XONE_IINSPECTABLE(E), &E::CloseRuntime, &E::Close>("Platform::Exception (IDisposable)");
        constexpr const char *kBase = ".?AVException@Platform@@", *kObject = ".?AVObject@Platform@@", *kPrintable = ".?AUIPrintable@Details@Platform@@", *kEquatable = ".?AUIEquatable@Details@Platform@@", *kClosable = ".?AUIDisposable@Platform@@";
        const auto with = [](const cxx::Locator* l, const uint64_t* t, unsigned n) {
            return n == 6 ? cxx::functions(l, {t[0], t[1], t[2], t[3], t[4], t[5]}) : n == 8 ? cxx::functions(l, {t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7]}) : cxx::functions(l, {t[0], t[1], t[2], t[3], t[4], t[5], t[6], t[7], t[8], t[9]});
        };
        for (size_t i = 0; i < std::size(kKinds); ++i) {
            const Kind& k = kKinds[i];
            const auto at = [&](uint32_t offset) { return cxx::locator({{k.type, 0}, {".?AVCOMException@Platform@@", 0}, {kBase, 0}, {kObject, 0}, {kPrintable, 8}, {kEquatable, 16}, {kClosable, 24}}, offset); };
            kinds[i].functions[0] = with(at(0), object, 6); kinds[i].functions[1] = with(at(8), printable, 8);
            kinds[i].functions[2] = with(at(16), equatable, 10); kinds[i].functions[3] = with(at(24), closable, 8);
            constexpr uint32_t kProperties = cxx::kSimple | cxx::kHandle;
            const cxx::CatchAs all[] = {
                {k.handle, kProperties, 0, 8, 0}, {".PE$AAVCOMException@Platform@@", kProperties, 0, 8, 0}, {".PE$AAVException@Platform@@", kProperties, 0, 8, 0}, {".PE$AAVObject@Platform@@", kProperties, 0, 8, 0},
                {".PE$AAUIPrintable@Details@Platform@@", kProperties, 8, 8, 0}, {".PE$AAVObject@Platform@@", kProperties, 8, 8, 0}, {".PE$AAUIEquatable@Details@Platform@@", kProperties, 16, 8, 0},
                {".PE$AAVObject@Platform@@", kProperties, 16, 8, 0}, {".PE$AAUIDisposable@Platform@@", kProperties, 24, 8, 0}, {".PE$AAVObject@Platform@@", kProperties, 24, 8, 0}, {".PEAX", cxx::kSimple, 0, 8, 0},
            };
            kinds[i].throwing = i == kCom ? cxx::throw_info(cxx::kWindowsRuntime, 0, all + 1, uint32_t(std::size(all)) - 1) : cxx::throw_info(cxx::kWindowsRuntime, 0, all, uint32_t(std::size(all)));
        }
    }
};
const Tables& tables() { static const auto* t = new Tables; return *t; }

Exception::Exception(uint32_t kind, HResult code) : kind_(kind) {
    const auto& k = tables().kinds[kind];
    Interface<IObject>::vtable = k.functions[0]; Interface<IPrintable>::vtable = k.functions[1]; Interface<IEquatable>::vtable = k.functions[2]; Interface<IClosable>::vtable = k.functions[3];
    information.code = code;
    information.throw_info = k.throwing;
    information.size = 0x40;
    const void* where = &information;
    std::memcpy(reinterpret_cast<uint8_t*>(this) - 8, &where, 8);
}

void* allocate_exception(uint64_t bytes) {
    auto* p = static_cast<uint8_t*>(crt::allocate(bytes + kBefore));
    if (p) std::memset(p, 0, bytes + kBefore);
    if (!p) fatal("xone: no memory left for an exception");
    std::memset(p, 0, kBefore);
    return p + kBefore;
}
void free_exception(void* p) { if (p) crt::release(static_cast<uint8_t*>(p) - kBefore); }

Exception* make_kind(uint32_t kind, HResult code) { return new (allocate_exception(sizeof(Exception))) Exception(kind, code); }
[[noreturn]] void raise_kind(X64Context& c, uint32_t kind, HResult code) {
    void* handle = static_cast<Interface<IObject>*>(make_kind(kind, code));          // its reference goes with the throw
    cxx::raise(c, &handle, tables().kinds[kind].throwing);
}

void* create(X64Context& c, HResult code) {
    if (code >= 0) raise(c, E_InvalidArg);
    return static_cast<Interface<IObject>*>(make_kind(kind_of(code), code));
}
HResult code_of(void* exception) { return static_cast<Exception*>(static_cast<Interface<IObject>*>(exception))->information.code; }
HString message(void* exception) { return static_cast<Exception*>(static_cast<Interface<IObject>*>(exception))->Message(); }

// The constructors get the memory from the program (Heap::AllocateException).
template <HResult Code> void* construct(void* place) { return static_cast<Interface<IObject>*>(new (place) Exception(kind_of(Code), Code)); }
void* construct_com(X64Context& c, void* place, HResult code) { if (code >= 0) raise(c, E_InvalidArg); return static_cast<Interface<IObject>*>(new (place) Exception(kCom, code)); }
template <HResult Code> void raise_code(X64Context& c) { raise_kind(c, kind_of(Code), Code); }
void raise_com(X64Context& c, HResult code) { if (code >= 0) raise(c, E_InvalidArg); raise_kind(c, kCom, code); }

#define RAISE(name, code) NUE_VCC("?__abi_WinRTraise" name "Exception@@YAXXZ", raise_code<int32_t(code)>)
#define CONSTRUCT(name, code) NUE_VCC("??0" name "Exception@Platform@@QE$AAA@XZ", construct<int32_t(code)>)
const Export kExports[] = {
    NUE_VCC("?AllocateException@Heap@Details@Platform@@SAPEAX_K@Z", allocate_exception), NUE_VCC("?FreeException@Heap@Details@Platform@@SAXPEAX@Z", free_exception),
    NUE_VCC("?CreateException@Exception@Platform@@SAPE$AAV12@H@Z", create), NUE_VCC_AS("?ReCreateException@Exception@Platform@@SAPE$AAV12@H@Z", create, Done, "without the text that came with the error"),
    NUE_VCC_AS("?ReCreateFromException@Details@Platform@@YAJPE$AAVException@2@@Z", code_of, Done, "without the text that came with the error"),
    NUE_VCC_AS("?get@Message@Exception@Platform@@QE$AAAPE$AAVString@3@XZ", message, Done, "in English, for the usual codes"),
    NUE_VCC("??0COMException@Platform@@QE$AAA@H@Z", construct_com), CONSTRUCT("ChangedState", 0x8000000C), CONSTRUCT("Disconnected", 0x80010108), CONSTRUCT("Failure", 0x80004005), CONSTRUCT("InvalidArgument", 0x80070057),
    CONSTRUCT("NotImplemented", 0x80004001), CONSTRUCT("NullReference", 0x80004003), CONSTRUCT("OutOfBounds", 0x8000000B), CONSTRUCT("OutOfMemory", 0x8007000E), CONSTRUCT("AccessDenied", 0x80070005), CONSTRUCT("InvalidCast", 0x80004002),
    CONSTRUCT("OperationCanceled", 0x80004004), CONSTRUCT("ClassNotRegistered", 0x80040154), CONSTRUCT("WrongThread", 0x8001010E), CONSTRUCT("ObjectDisposed", 0x80000013),
    NUE_VCC("?__abi_WinRTraiseCOMException@@YAXJ@Z", raise_com), RAISE("AccessDenied", 0x80070005), RAISE("ChangedState", 0x8000000C), RAISE("ClassNotRegistered", 0x80040154), RAISE("Disconnected", 0x80010108),
    RAISE("Failure", 0x80004005), RAISE("InvalidArgument", 0x80070057), RAISE("InvalidCast", 0x80004002), RAISE("NotImplemented", 0x80004001), RAISE("NullReference", 0x80004003), RAISE("ObjectDisposed", 0x80000013),
    RAISE("OperationCanceled", 0x80004004), RAISE("OutOfBounds", 0x8000000B), RAISE("OutOfMemory", 0x8007000E), RAISE("WrongThread", 0x8001010E),
};
}  // namespace

void raise(X64Context& c, HResult why) { raise_kind(c, kind_of(why), why); }
void add_exceptions() { add_library("vccorlib110.dll", kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::platform
