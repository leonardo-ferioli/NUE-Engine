#include "cxx/std_exceptions.hpp"
#include "crt/crt.hpp"

#include <array>
#include <mutex>

namespace nue::legacy::xone::cxx {
namespace {
struct Class { const char* raw; Std base; uint32_t size; };
#define STD_CLASS(name) ".?AV" #name "@std@@"
constexpr Class kClasses[] = {
    {STD_CLASS(exception), Std::count, 24}, {STD_CLASS(bad_exception), Std::exception, 24}, {STD_CLASS(bad_alloc), Std::exception, 24}, {STD_CLASS(bad_cast), Std::exception, 24}, {STD_CLASS(bad_typeid), Std::exception, 24},
    {STD_CLASS(bad_function_call), Std::exception, 24}, {STD_CLASS(logic_error), Std::exception, 24}, {STD_CLASS(length_error), Std::logic_error, 24}, {STD_CLASS(out_of_range), Std::logic_error, 24},
    {STD_CLASS(invalid_argument), Std::logic_error, 24}, {STD_CLASS(runtime_error), Std::exception, 24}, {STD_CLASS(overflow_error), Std::runtime_error, 24}, {STD_CLASS(regex_error), Std::runtime_error, 32},
    {STD_CLASS(system_error), Std::runtime_error, 40}, {".?AVfailure@ios_base@std@@", Std::system_error, 40}, {".?AVinvalid_operation@Concurrency@@", Std::exception, 24}, {".?AVtask_canceled@Concurrency@@", Std::exception, 24},
    {".?AVinvalid_multiple_scheduling@Concurrency@@", Std::exception, 24},
};
static_assert(std::size(kClasses) == size_t(Std::count));
const Class& description(Std which) { return kClasses[size_t(which)]; }

const char* what(const Exception* e) { return e->text ? e->text : "Unknown exception"; }
const char* what_no_function(const Exception*) { return "bad function call"; }       // this class writes no text in the object
Exception* remove(Exception* e, uint32_t flags) { destroy(e); if (flags & 1) crt::release(e); return e; }

template <Std W> Exception* copy_as(Exception* e, const Exception* from) { return copy(e, W, from); }
template <size_t... I> std::array<uint64_t, sizeof...(I)> make_copies(std::index_sequence<I...>) { return {host<&copy_as<Std(I)>>("copy constructor of an exception")...}; }

struct Tables {
    const uint64_t* functions[size_t(Std::count)];
    const ThrowInfo* throwing[size_t(Std::count)];
    Tables() {
        const auto copies = make_copies(std::make_index_sequence<size_t(Std::count)>{});
        const uint64_t deleter = host<&remove>("std::exception::~exception"), text = host<&what>("std::exception::what");
        for (size_t i = 0; i < size_t(Std::count); ++i) {
            CatchAs as[5];
            uint32_t n = 0;
            for (Std w = Std(i); w != Std::count; w = description(w).base) as[n++] = {description(w).raw, 0, 0, description(w).size, copies[size_t(w)]};
            throwing[i] = throw_info(0, host<&destroy>("std::exception::~exception"), as, n);
            const Locator* l = n == 1 ? locator({{as[0].raw, 0}}) : n == 2 ? locator({{as[0].raw, 0}, {as[1].raw, 0}}) : n == 3 ? locator({{as[0].raw, 0}, {as[1].raw, 0}, {as[2].raw, 0}})
                                                                                                                                  : locator({{as[0].raw, 0}, {as[1].raw, 0}, {as[2].raw, 0}, {as[3].raw, 0}});
            functions[i] = cxx::functions(l, {deleter, Std(i) == Std::bad_function_call ? host<&what_no_function>("std::bad_function_call::what") : text});
        }
    }
};
const Tables& tables() { static const auto* t = new Tables; return *t; }
}  // namespace

const uint64_t* table_of(Std which) { return tables().functions[size_t(which)]; }
Exception* construct_static(Exception* e, Std which, const char* text) { e->vtable = table_of(which); e->text = text; e->owned = false; return e; }
Exception* construct(Exception* e, Std which, const char* text) {
    construct_static(e, which, nullptr);
    if (!text) return e;
    const size_t n = std::strlen(text) + 1;
    if (auto* mine = static_cast<char*>(crt::allocate(n))) { std::memcpy(mine, text, n); e->text = mine; e->owned = true; }
    return e;
}
Exception* copy(Exception* e, Std which, const Exception* from) {
    if (const uint32_t more = description(which).size - uint32_t(sizeof(Exception))) std::memcpy(static_cast<void*>(e + 1), from + 1, more);
    return from->owned ? construct(e, which, from->text) : construct_static(e, which, from->text);
}
void destroy(Exception* e) { if (e->owned) crt::release(const_cast<char*>(e->text)); e->text = nullptr; e->owned = false; }

void raise(X64Context& c, Std which, const char* text) {
    Exception e;
    // The library's own constants are not copied: only the classes that take a std::string do.
    if (which == Std::bad_alloc || !text) construct_static(&e, which, text);
    else construct(&e, which, text);
    raise(c, &e, tables().throwing[size_t(which)]);
}
void raise_regex(X64Context& c, int32_t code, const char* text) { RegexError e{}; construct(&e, Std::regex_error, text); e.code = code; raise(c, &e, tables().throwing[size_t(Std::regex_error)]); }
void raise_failure(X64Context& c, const char* text, const ErrorCode& code) { SystemError e{}; construct(&e, Std::failure, text); e.code = code; raise(c, &e, tables().throwing[size_t(Std::failure)]); }
}  // namespace nue::legacy::xone::cxx
